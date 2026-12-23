#include "ToolFlyout.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "ModernStyle.h"

#include <QApplication>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>

QPointer<ToolFlyout> ToolFlyout::s_open;

namespace {

/** The slot's corner mark (JAN-976), painted over the slot by a child that
 *  takes no input. The slot has no menu since JAN-996, so Qt no longer asks
 *  the style for the arrow that `ModernStyle` drew the mark as. */
class CornerMark : public QWidget
{
public:
    explicit CornerMark(QToolButton *slot) : QWidget(slot), m_slot(slot)
    {
        setObjectName(QStringLiteral("flyoutMark"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        slot->installEventFilter(this);
        setGeometry(slot->rect());
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            setGeometry(m_slot->rect());
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        QStyle::State state;
        if (m_slot->isEnabled())
            state |= QStyle::State_Enabled;
        if (m_slot->underMouse())
            state |= QStyle::State_MouseOver;
        if (m_slot->isDown())
            state |= QStyle::State_Sunken;
        QPainter p(this);
        ModernStyle::drawCornerMark(&p, rect(), state);
    }

private:
    QToolButton *m_slot;
};

/** Hands the application's events to the open row. Its own object, because
 *  the row already filters its slot's events and an application filter sees
 *  those too — one object doing both would handle each of them twice. */
class AppWatch : public QObject
{
public:
    AppWatch(ToolFlyout *row, bool (ToolFlyout::*handler)(QObject *, QEvent *))
        : QObject(row), m_row(row), m_handler(handler)
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        return (m_row->*m_handler)(watched, event);
    }

private:
    ToolFlyout *m_row;
    bool (ToolFlyout::*m_handler)(QObject *, QEvent *);
};

} // namespace

ToolFlyout::ToolFlyout(QToolButton *slot, const QVector<Item> &items, QWidget *window)
    : QFrame(window), m_slot(slot), m_window(window), m_grid(new QGridLayout(this))
{
    setObjectName(QStringLiteral("flyout:%1").arg(slot->objectName().section(u':', 1)));
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::NoFocus);
    const int pad = Tokens::px(QStringLiteral("space-1"), 2);
    m_grid->setContentsMargins(pad, pad, pad, pad);
    m_grid->setSpacing(0);

    // Each member the size and look of the slot it hangs off, so the row reads
    // as more of the rail and not as a menu (JAN-996, after JAN-991's icons).
    for (const Item &item : items) {
        auto *b = new QToolButton(this);
        b->setObjectName(QStringLiteral("flyout-item:%1").arg(item.id));
        b->setCheckable(true);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::StrongFocus);
        b->setFixedSize(slot->size());
        b->setIconSize(slot->iconSize());
        const QIcon icon = Icons::icon(item.icon);
        if (icon.isNull())
            b->setText(item.label.left(1));
        else
            b->setIcon(icon);
        // The hint tip Jan asked for: an icon on its own does not say which of
        // 24 shapes it is, so the name comes first, then its key if it has
        // one, then the sentence the menu item used to carry — and the key last,
        // where the slot's own tip has it ("… (P)"). Not "Pointer (P)" on the
        // first line: that is the name-and-shortcut tip JAN-770 retired, and
        // Hints::restatesLabel() still refuses it.
        QString tip = item.label;
        if (!item.hint.isEmpty() && item.hint != item.label)
            tip += u'\n' + item.hint;
        if (!item.key.isEmpty())
            tip += QStringLiteral(" (%1)").arg(item.key);
        Hints::seat(b, item.label, item.hint);
        b->setToolTip(tip);
        b->setEnabled(item.enabled);
        const QString id = item.id;
        connect(b, &QToolButton::clicked, this, [this, id] {
            dismiss();
            Q_EMIT chosen(id);
        });
        b->installEventFilter(this);
        m_buttons << b;
    }

    m_openTimer.setSingleShot(true);
    m_openTimer.setInterval(kOpenDelayMs);
    connect(&m_openTimer, &QTimer::timeout, this, [this] {
        if (m_inSlot)
            open(false);
    });
    m_closeTimer.setSingleShot(true);
    m_closeTimer.setInterval(kCloseGraceMs);
    connect(&m_closeTimer, &QTimer::timeout, this, [this] {
        if (!m_inSlot && !m_inRow)
            dismiss();
    });
    m_longPress.setSingleShot(true);
    m_longPress.setInterval(kLongPressMs);
    connect(&m_longPress, &QTimer::timeout, this, [this] {
        m_longPressed = true;
        open(true);
    });

    m_appWatch = new AppWatch(this, &ToolFlyout::appEvent);
    slot->installEventFilter(this);
    new CornerMark(slot);
    hide();
}

QToolButton *ToolFlyout::itemButton(const QString &id) const
{
    return findChild<QToolButton *>(QStringLiteral("flyout-item:%1").arg(id),
                                    Qt::FindDirectChildrenOnly);
}

void ToolFlyout::setCurrent(const QString &id)
{
    for (QToolButton *b : std::as_const(m_buttons))
        b->setChecked(b->objectName().section(u':', 1) == id);
}

void ToolFlyout::open(bool focusRow)
{
    m_openTimer.stop();
    m_closeTimer.stop();
    if (!m_slot->isEnabled())
        return;
    if (s_open && s_open != this)
        s_open->dismiss();
    s_open = this;
    place();
    show();
    raise();
    qApp->installEventFilter(m_appWatch);
    if (focusRow) {
        int current = 0;
        for (int i = 0; i < m_buttons.size(); ++i) {
            if (m_buttons[i]->isChecked())
                current = i;
        }
        focusItem(current);
    }
}

void ToolFlyout::dismiss()
{
    m_openTimer.stop();
    m_closeTimer.stop();
    m_longPress.stop();
    qApp->removeEventFilter(m_appWatch);
    if (s_open == this)
        s_open = nullptr;
    if (!isVisible())
        return;
    const bool hadFocus = isAncestorOf(QApplication::focusWidget());
    hide();
    m_inRow = false;
    if (hadFocus)
        m_slot->setFocus(Qt::OtherFocusReason);
}

void ToolFlyout::place()
{
    // Right of the slot, its first icon level with the slot's — then as many
    // columns as fit before the window's edge, so Smart Shapes' 24 wrap onto a
    // second row on a narrow window rather than running off it.
    const int margin = m_grid->contentsMargins().left();
    const QPoint at = m_slot->mapTo(m_window, QPoint(m_slot->width(), 0));
    const int room = qMax(m_slot->width(), m_window->width() - at.x() - 2 * margin);
    const int columns = qBound(1, room / qMax(1, m_slot->width()), int(m_buttons.size()));
    if (columns != m_columns || m_grid->count() != m_buttons.size()) {
        m_columns = columns;
        for (int i = 0; i < m_buttons.size(); ++i)
            m_grid->addWidget(m_buttons[i], i / columns, i % columns);
    }
    adjustSize();
    QPoint topLeft(at.x(), at.y() - margin);
    topLeft.setY(qBound(0, topLeft.y(), qMax(0, m_window->height() - height())));
    move(topLeft);
}

void ToolFlyout::focusItem(int index)
{
    if (m_buttons.isEmpty())
        return;
    const int n = int(m_buttons.size());
    index = qBound(0, index, n - 1);
    // Skip disabled members in the direction of travel's absence: the nearest
    // live one after, else before.
    for (int i = index; i < n; ++i) {
        if (m_buttons[i]->isEnabled())
            return m_buttons[i]->setFocus(Qt::TabFocusReason);
    }
    for (int i = index; i >= 0; --i) {
        if (m_buttons[i]->isEnabled())
            return m_buttons[i]->setFocus(Qt::TabFocusReason);
    }
}

void ToolFlyout::closeSoon()
{
    m_openTimer.stop();
    if (isVisible())
        m_closeTimer.start();
}

bool ToolFlyout::onCornerMark(const QPoint &pos) const
{
    // A finger's worth of the slot's bottom-right corner, not the 5px the mark
    // is drawn at: the mark is the touch target for opening the row.
    const int side = qMax(8, m_slot->height() / 3);
    return pos.x() >= m_slot->width() - side && pos.y() >= m_slot->height() - side;
}

bool ToolFlyout::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::Enter:
        m_inRow = true;
        m_closeTimer.stop();
        break;
    case QEvent::Leave:
        m_inRow = false;
        closeSoon();
        break;
    default:
        break;
    }
    return QFrame::event(event);
}

void ToolFlyout::keyPressEvent(QKeyEvent *event)
{
    const int at = int(m_buttons.indexOf(qobject_cast<QToolButton *>(QApplication::focusWidget())));
    switch (event->key()) {
    case Qt::Key_Left:
        if (at > 0)
            focusItem(at - 1);
        return;
    case Qt::Key_Right:
        focusItem(at + 1);
        return;
    case Qt::Key_Up:
        if (at >= m_columns)
            focusItem(at - m_columns);
        return;
    case Qt::Key_Down:
        focusItem(at + m_columns);
        return;
    case Qt::Key_Home:
        focusItem(0);
        return;
    case Qt::Key_End:
        focusItem(int(m_buttons.size()) - 1);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (at >= 0)
            m_buttons[at]->click();
        return;
    default:
        QFrame::keyPressEvent(event);
    }
}

bool ToolFlyout::appEvent(QObject *watched, QEvent *event)
{
    // While open, the whole application: Esc closes the row wherever the focus
    // is, and a press anywhere but the slot or the row closes it too.
    if (event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        dismiss();
        return true;
    }
    if (event->type() == QEvent::MouseButtonPress && watched->isWidgetType()) {
        auto *w = static_cast<QWidget *>(watched);
        if (w != this && w != m_slot && !isAncestorOf(w))
            dismiss();
    }
    return false;
}

bool ToolFlyout::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_slot)
        return false; // a member: its own clicks and keys, keys bubbling to us

    switch (event->type()) {
    case QEvent::Enter:
        m_inSlot = true;
        m_closeTimer.stop();
        if (!isVisible()) {
            if (s_open && s_open != this)
                open(false); // running down the rail: no second wait
            else
                m_openTimer.start();
        }
        break;
    case QEvent::Leave:
        m_inSlot = false;
        closeSoon();
        break;
    case QEvent::MouseButtonPress: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton)
            break;
        m_openTimer.stop();
        m_longPressed = false;
        if (onCornerMark(me->position().toPoint())) {
            if (isVisible())
                dismiss();
            else
                open(false);
            return true;
        }
        m_longPress.start();
        break;
    }
    case QEvent::MouseButtonRelease:
        m_longPress.stop();
        if (m_longPressed) {
            // The hold opened the row; letting the release through would also
            // click the slot and pick its tool under the row just opened.
            m_longPressed = false;
            m_slot->setDown(false);
            return true;
        }
        break;
    case QEvent::KeyPress:
        switch (static_cast<QKeyEvent *>(event)->key()) {
        case Qt::Key_Down:
        case Qt::Key_Right:
        case Qt::Key_Return:
        case Qt::Key_Enter:
            open(true);
            return true;
        default:
            break;
        }
        break;
    default:
        break;
    }
    return false;
}

#include "Presenter.h"

#include "Render.h"
#include "doc/Publication.h"

#include <QApplication>
#include <QBoxLayout>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QTextBrowser>
#include <QTime>
#include <QTimer>
#include <QWindow>

/** One page, as large as it fits, centred on black. What the audience sees,
 *  and also the presenter window's "this page" and "next page". With
 *  `notes` set it lays the speaker's notes over the foot of the page — the
 *  one-screen case, where there is nowhere else to put them. */
class SlideView : public QWidget
{
public:
    explicit SlideView(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setMinimumSize(80, 60);
    }

    void setPage(const Doc::Publication *publication, int page)
    {
        m_publication = publication;
        m_page = page;
        m_image = QImage();
        update();
    }
    int page() const { return m_page; }

    void setNotes(const QString &notes, bool shown)
    {
        m_notes = notes;
        m_notesShown = shown;
        update();
    }
    bool notesShown() const { return m_notesShown; }
    /** Shown when there is no page — after the last one. */
    void setEmptyText(const QString &text) { m_empty = text; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        const bool hasPage = m_publication && m_page >= 0 && m_page < m_publication->pageCount();
        if (!hasPage) {
            p.setPen(QColor(170, 170, 170));
            p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, m_empty);
            return;
        }
        const qreal dpr = devicePixelRatioF();
        const QSize want = (QSizeF(size()) * dpr).toSize();
        if (m_image.isNull() || m_imageFor != want) {
            m_image = Render::slide(m_publication, m_page, want);
            m_image.setDevicePixelRatio(dpr);
            m_imageFor = want;
        }
        const QSizeF shown = QSizeF(m_image.size()) / dpr;
        const QPointF at((width() - shown.width()) / 2.0, (height() - shown.height()) / 2.0);
        p.drawImage(at, m_image);

        if (m_notesShown) {
            const QString text = m_notes.isEmpty() ? QStringLiteral("No notes for this page.")
                                                   : m_notes;
            QFont f = font();
            f.setPointSizeF(qMax(12.0, height() / 40.0));
            p.setFont(f);
            const int pad = qMax(12, height() / 60);
            const QRect area(pad, height() * 2 / 3, width() - 2 * pad, height() / 3 - pad);
            const QRect used = p.boundingRect(area.adjusted(pad, pad, -pad, -pad),
                                              Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap,
                                              text);
            const QRect band(area.left(), qMax(area.top(), used.top() - pad), area.width(),
                             area.bottom() - qMax(area.top(), used.top() - pad));
            p.fillRect(band, QColor(0, 0, 0, 200));
            p.setPen(Qt::white);
            p.drawText(band.adjusted(pad, pad, -pad, -pad),
                       Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, text);
        }
    }

private:
    const Doc::Publication *m_publication = nullptr;
    int m_page = -1;
    QImage m_image;
    QSize m_imageFor;
    QString m_notes;
    bool m_notesShown = false;
    QString m_empty;
};

namespace {

QLabel *readout(const QString &name, QWidget *parent, double scale = 1.0)
{
    auto *label = new QLabel(parent);
    label->setObjectName(name);
    QFont f = label->font();
    f.setPointSizeF(f.pointSizeF() * 1.6 * scale);
    label->setFont(f);
    label->setStyleSheet(QStringLiteral("color: #f0f0f0;"));
    return label;
}

QPushButton *button(const QString &name, const QString &text, QWidget *parent)
{
    auto *b = new QPushButton(text, parent);
    b->setObjectName(name);
    // The keys are the presentation's, so no button may take Space or Return.
    b->setFocusPolicy(Qt::NoFocus);
    return b;
}

} // namespace

Presenter::Presenter(Doc::Publication *publication, int startPage, QWidget *owner)
    : QObject(owner)
    , m_publication(publication)
    , m_owner(owner)
    , m_page(publication ? qBound(0, startPage, qMax(0, publication->pageCount() - 1)) : 0)
{
}

Presenter::~Presenter()
{
    delete m_slide;
    delete m_presenter;
}

QWidget *Presenter::slideWindow() const
{
    return m_slide;
}

QWidget *Presenter::presenterWindow() const
{
    return m_presenter;
}

bool Presenter::notesShown() const
{
    return m_slide && m_slide->notesShown();
}

void Presenter::start(QScreen *audience, Layout layout)
{
    QScreen *own = m_owner && m_owner->screen() ? m_owner->screen() : QGuiApplication::primaryScreen();
    if (!audience) {
        for (QScreen *s : QGuiApplication::screens()) {
            if (s != own) {
                audience = s;
                break;
            }
        }
    }
    bool twoScreens = audience && audience != own;
    if (!audience)
        audience = own;
    if (layout != Layout::Auto)
        twoScreens = layout == Layout::TwoScreens;

    const QString title = m_publication ? m_publication->name() : QString();

    m_slide = new SlideView;
    m_slide->setObjectName(QStringLiteral("presentSlide"));
    m_slide->setWindowTitle(QStringLiteral("%1 — Present").arg(title));
    m_slide->setEmptyText(QStringLiteral("End of presentation. Press Esc to leave."));
    m_slide->setCursor(Qt::BlankCursor);
    m_slide->installEventFilter(this);

    if (twoScreens) {
        m_presenter = new QWidget;
        m_presenter->setObjectName(QStringLiteral("presenterWindow"));
        m_presenter->setWindowTitle(QStringLiteral("%1 — Presenter View").arg(title));
        m_presenter->setAutoFillBackground(true);
        QPalette pal = m_presenter->palette();
        pal.setColor(QPalette::Window, QColor(28, 28, 30));
        m_presenter->setPalette(pal);
        // The window is dark whatever the theme is, so a speaker in a dim
        // room is not lit up by it; the app's buttons are drawn for the
        // theme's own background and would vanish on this one.
        m_presenter->setStyleSheet(QStringLiteral(
            "QPushButton { color: #f0f0f0; background: #3a3a3c; border: 1px solid #5a5a5e;"
            " border-radius: 4px; padding: 6px 14px; }"
            "QPushButton:hover { background: #4a4a4e; }"
            "QPushButton:pressed { background: #2a2a2c; }"));
        m_presenter->installEventFilter(this);

        m_current = new SlideView(m_presenter);
        m_current->setObjectName(QStringLiteral("presenterCurrent"));
        m_current->installEventFilter(this);
        m_next = new SlideView(m_presenter);
        m_next->setObjectName(QStringLiteral("presenterNext"));
        m_next->setEmptyText(QStringLiteral("End of presentation"));
        m_next->installEventFilter(this);
        m_nextLabel = readout(QStringLiteral("presenterNextLabel"), m_presenter, 0.7);
        m_nextLabel->setText(QStringLiteral("Next"));

        m_notes = new QTextBrowser(m_presenter);
        m_notes->setObjectName(QStringLiteral("presenterNotes"));
        m_notes->setFocusPolicy(Qt::NoFocus);
        m_notes->setFrameShape(QFrame::NoFrame);
        m_notes->setStyleSheet(QStringLiteral("QTextBrowser { background: #1c1c1e; color: #f5f5f5; }"));
        QFont nf = m_notes->font();
        nf.setPointSizeF(nf.pointSizeF() * 1.8);
        m_notes->setFont(nf);
        auto *notesLabel = readout(QStringLiteral("presenterNotesLabel"), m_presenter, 0.7);
        notesLabel->setText(QStringLiteral("Notes"));

        m_position = readout(QStringLiteral("presenterPosition"), m_presenter);
        m_elapsed = readout(QStringLiteral("presenterElapsed"), m_presenter, 1.4);
        m_elapsed->setToolTip(QStringLiteral("Time since the presentation started"));
        m_clock = readout(QStringLiteral("presenterClock"), m_presenter, 1.4);
        m_clock->setToolTip(QStringLiteral("The time now"));

        QPushButton *prev = button(QStringLiteral("presenterPrevious"), QStringLiteral("Previous"), m_presenter);
        QPushButton *next = button(QStringLiteral("presenterNextPage"), QStringLiteral("Next"), m_presenter);
        QPushButton *reset = button(QStringLiteral("presenterResetTimer"), QStringLiteral("Reset Timer"), m_presenter);
        QPushButton *stop = button(QStringLiteral("presenterEnd"), QStringLiteral("End Show"), m_presenter);
        connect(prev, &QPushButton::clicked, this, &Presenter::previous);
        connect(next, &QPushButton::clicked, this, &Presenter::next);
        connect(reset, &QPushButton::clicked, this, [this] {
            m_started.restart();
            tick();
        });
        connect(stop, &QPushButton::clicked, this, &Presenter::end);

        auto *side = new QVBoxLayout;
        side->addWidget(m_nextLabel);
        side->addWidget(m_next, 2);
        side->addSpacing(12);
        side->addWidget(notesLabel);
        side->addWidget(m_notes, 3);

        auto *top = new QHBoxLayout;
        top->addWidget(m_current, 3);
        top->addSpacing(16);
        top->addLayout(side, 2);

        auto *bar = new QHBoxLayout;
        bar->addWidget(m_position);
        bar->addSpacing(24);
        bar->addWidget(prev);
        bar->addWidget(next);
        bar->addStretch(1);
        bar->addWidget(m_elapsed);
        bar->addWidget(reset);
        bar->addSpacing(24);
        bar->addWidget(m_clock);
        bar->addSpacing(24);
        bar->addWidget(stop);

        auto *layout = new QVBoxLayout(m_presenter);
        layout->setContentsMargins(20, 20, 20, 16);
        layout->addLayout(top, 1);
        layout->addSpacing(12);
        layout->addLayout(bar);

        m_presenter->setScreen(own);
        m_presenter->setGeometry(own->availableGeometry());
        m_presenter->showFullScreen();
    }

    // The audience's window goes on its screen before it is shown: a
    // Wayland compositor puts a full-screen surface on the output its window
    // names, and it will not move it afterwards.
    m_slide->setScreen(audience);
    m_slide->setGeometry(audience->geometry());
    m_slide->showFullScreen();
    if (!m_presenter) {
        m_slide->raise();
        m_slide->activateWindow();
    }

    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &Presenter::tick);
    m_timer->start();
    m_started.start();

    if (m_publication)
        connect(m_publication, &Doc::Publication::changed, this, &Presenter::refresh);
    refresh();
    tick();
}

QString Presenter::elapsedText() const
{
    const qint64 s = m_started.isValid() ? m_started.elapsed() / 1000 : 0;
    return QStringLiteral("%1:%2:%3")
        .arg(s / 3600, 2, 10, QLatin1Char('0'))
        .arg((s / 60) % 60, 2, 10, QLatin1Char('0'))
        .arg(s % 60, 2, 10, QLatin1Char('0'));
}

void Presenter::tick()
{
    if (m_elapsed)
        m_elapsed->setText(elapsedText());
    if (m_clock)
        m_clock->setText(QTime::currentTime().toString(QStringLiteral("HH:mm")));
}

void Presenter::refresh()
{
    if (!m_slide)
        return;
    const int count = m_publication ? m_publication->pageCount() : 0;
    // One past the last page is the black "end of presentation" slide, the
    // way a slideshow gives the speaker a moment before the lights go up.
    const int shown = m_page < count ? m_page : -1;
    const QString notes = shown >= 0 ? m_publication->page(shown).notes : QString();
    m_slide->setPage(m_publication, shown);
    m_slide->setNotes(notes, m_slide->notesShown());
    if (m_presenter) {
        m_current->setPage(m_publication, shown);
        m_next->setPage(m_publication, m_page + 1 < count ? m_page + 1 : -1);
        m_notes->setPlainText(notes);
        m_position->setText(shown >= 0 ? QStringLiteral("Page %1 of %2").arg(m_page + 1).arg(count)
                                       : QStringLiteral("End"));
    }
}

void Presenter::go(int page)
{
    if (m_ended || !m_publication)
        return;
    const int count = m_publication->pageCount();
    page = qBound(0, page, count); // `count` is the end slide
    if (page == m_page)
        return;
    m_page = page;
    refresh();
    Q_EMIT pageChanged(m_page);
}

void Presenter::next()
{
    go(m_page + 1);
}

void Presenter::previous()
{
    go(m_page - 1);
}

void Presenter::toggleNotes()
{
    // With a presenter window the notes are on it, and the audience's screen
    // must never show them.
    if (!m_slide || m_presenter)
        return;
    m_slide->setNotes(m_slide->page() >= 0 ? m_publication->page(m_slide->page()).notes
                                           : QString(),
                      !m_slide->notesShown());
}

void Presenter::end()
{
    if (m_ended)
        return;
    m_ended = true;
    if (m_timer)
        m_timer->stop();
    if (m_slide)
        m_slide->hide();
    if (m_presenter)
        m_presenter->hide();
    const int count = m_publication ? m_publication->pageCount() : 0;
    Q_EMIT finished(qBound(0, m_page, qMax(0, count - 1)));
}

bool Presenter::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        const auto *key = static_cast<QKeyEvent *>(event);
        switch (key->key()) {
        case Qt::Key_Right:
        case Qt::Key_Down:
        case Qt::Key_PageDown:
        case Qt::Key_Space:
        case Qt::Key_Return:
        case Qt::Key_Enter:
            next();
            return true;
        case Qt::Key_Left:
        case Qt::Key_Up:
        case Qt::Key_PageUp:
        case Qt::Key_Backspace:
            previous();
            return true;
        case Qt::Key_Home:
            go(0);
            return true;
        case Qt::Key_End:
            go(m_publication ? m_publication->pageCount() - 1 : 0);
            return true;
        case Qt::Key_N:
            toggleNotes();
            return true;
        case Qt::Key_Escape:
            end();
            return true;
        default:
            break;
        }
        break;
    }
    case QEvent::MouseButtonPress: {
        // A click on a page: the audience's, or this page on the presenter
        // window. A click on the next page goes there too.
        if (watched != m_slide && watched != m_current && watched != m_next)
            break;
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton)
            next();
        else if (mouse->button() == Qt::RightButton)
            previous();
        return true;
    }
    case QEvent::Close:
        // The compositor's close, or Alt+F4: the show is over either way.
        if (watched == m_slide || watched == m_presenter) {
            end();
            return false;
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

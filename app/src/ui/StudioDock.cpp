#include "ui/StudioDock.h"

#include "IconLoader.h"
#include "app/Build.h"
#include "app/Glass.h"
#include "Tokens.h"
#include "UiSpec.h"

#include <QDockWidget>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPair>
#include <QPen>
#include <QResizeEvent>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

int tk(const char *name, int fallback)
{
    return Tokens::px(QLatin1String(name), fallback);
}

/** The height of a panel title bar.
 *
 *  Derived rather than its own token: it is exactly a panel-header button with
 *  the surrounding air the token table already names, so a change to `--btn-sm`
 *  moves the bar with it instead of leaving the two to drift apart.
 *  `--space-1` is the 2px the `--btn-sm` note already describes. */
int titleBarHeight()
{
    return tk("btn-sm", 20) + 2 * tk("space-1", 2);
}

/** The band JAN-270 draws round each group, so one section can be told from the
 *  next — a `--region-seam` since JAN-461, where a hairline of a tone step
 *  turned out not to be an edge anybody could see, and in the icon bars' own
 *  grey since JAN-361, where Jan asked for the two to match. Qt reserves no
 *  layout space for a stylesheet border on a plain QWidget — the floating panel
 *  is spelled the same way, a layout margin with the paint in `app.qss` — so
 *  the chrome heights here have to carry it. */
int groupEdge()
{
    return tk("region-seam", 4);
}

/** The margin inside a floating panel's edge that resizes rather than does
 *  nothing. Four pixels is a splitter's hit area halved, which is as thin as a
 *  frameless edge can be and still be catchable. */
constexpr int kResizeMargin = 4;

/** What UI-SPEC's own tables put between the panel names of a group, so the
 *  header reads the way §11.1 reads. */
QString join()
{
    return QStringLiteral(" · ");
}

/** §12.1's floor for a float: small enough to park a tool column in a corner,
 *  big enough that the title bar is not the whole panel. */
constexpr int kFloatMinWidth = 180;
constexpr int kFloatMinHeight = 140;

QToolButton *headerButton(const QString &iconId, const QString &tip, QWidget *parent)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(QStringLiteral("panelHeaderButton"));
    const int side = tk("btn-sm", 20);
    b->setFixedSize(side, side);
    b->setToolTip(tip);
    b->setIcon(Icons::icon(iconId));
    // A 16px icon in a 20px button, which is the 2px of air `--btn-sm`'s own
    // note describes. Without this the button takes the style's default icon
    // size and the glyph is clipped by the fixed square above.
    const int icon = tk("icon", 16);
    b->setIconSize(QSize(icon, icon));
    b->setAutoRaise(true);
    return b;
}

QLabel *headerTitle(const QString &text, QWidget *parent)
{
    auto *title = new QLabel(text, parent);
    title->setObjectName(QStringLiteral("panelTitle"));
    // A label's own minimum is its text, which would stop a narrow float from
    // closing at all. The buttons are the part of the bar that must always fit.
    title->setMinimumWidth(0);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    return title;
}

/** StudioTabs' bar: every tab as long as its label is in bold.
 *
 *  The bold is the stylesheet's, on the current tab only, and Qt sizes a tab
 *  from the bar's own font — so without this the current tab's name would be
 *  a few pixels longer than the tab it is drawn in and lose its last letter,
 *  and each tab would grow and shrink as the selection moved past it. Sized
 *  for bold whichever is current, the column stands still and no name is cut. */
class StudioTabBar : public QTabBar
{
public:
    explicit StudioTabBar(QWidget *parent)
        : QTabBar(parent)
    {
        setProperty("studioTabs", true);
        setElideMode(Qt::ElideNone); // a whole label or the scroll arrows, never "Transp…"
        setExpanding(false);         // tabs as long as their labels, from the top
        setDrawBase(false);
        setUsesScrollButtons(true);  // only when the group is too short for them all
    }

protected:
    bool vertical() const
    {
        return shape() == RoundedWest || shape() == RoundedEast || shape() == TriangularWest
               || shape() == TriangularEast;
    }

    /** Up and Down walk a column. QTabBar answers only Left and Right, which
     *  on a strip standing on its end point nowhere a person would guess. */
    void keyPressEvent(QKeyEvent *e) override
    {
        if (vertical() && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
            QKeyEvent across(e->type(),
                             e->key() == Qt::Key_Up ? Qt::Key_Left : Qt::Key_Right,
                             e->modifiers());
            QTabBar::keyPressEvent(&across);
            e->setAccepted(across.isAccepted());
            return;
        }
        QTabBar::keyPressEvent(e);
    }

    QSize tabSizeHint(int index) const override
    {
        QSize size = QTabBar::tabSizeHint(index);
        QFont bold = font();
        bold.setBold(true);
        const QString text = tabText(index);
        const int extra = QFontMetrics(bold).horizontalAdvance(text)
                          - fontMetrics().horizontalAdvance(text);
        if (extra <= 0)
            return size;
        if (vertical())
            size.rheight() += extra;
        else
            size.rwidth() += extra;
        return size;
    }
};

/** The gap between two docked Studio groups in one column, as a handle.
 *  `StudioDock::enableSeparatorResize()` says why this exists. */
class SeparatorDrag : public QObject
{
public:
    explicit SeparatorDrag(QMainWindow *window)
        : QObject(window)
        , m_window(window)
    {
        // Moves over the gap with no button down reach the window only if it
        // tracks the mouse; that is how the cursor can say "drag me".
        window->setMouseTracking(true);
        window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *e) override
    {
        if (watched != m_window)
            return false;
        switch (e->type()) {
        case QEvent::MouseButtonPress: {
            auto *me = static_cast<QMouseEvent *>(e);
            if (me->button() != Qt::LeftButton)
                return false;
            const auto pair = gapAt(me->position().toPoint());
            if (!pair.first)
                return false;
            m_upper = pair.first;
            m_lower = pair.second;
            m_grabY = me->position().toPoint().y();
            m_upperStart = m_upper->height();
            m_total = m_upper->height() + m_lower->height();
            return true;
        }
        case QEvent::MouseMove: {
            auto *me = static_cast<QMouseEvent *>(e);
            const QPoint at = me->position().toPoint();
            if (!m_upper) {
                // Hover: say the gap can be dragged, and stop saying so off it.
                const bool over = gapAt(at).first != nullptr;
                if (over && !m_cursorSet) {
                    m_window->setCursor(Qt::SplitVCursor);
                    m_cursorSet = true;
                } else if (!over && m_cursorSet) {
                    m_window->unsetCursor();
                    m_cursorSet = false;
                }
                return false;
            }
            const int floorUpper = qMax(m_upper->minimumSizeHint().height(),
                                        m_upper->minimumHeight());
            const int floorLower = qMax(m_lower->minimumSizeHint().height(),
                                        m_lower->minimumHeight());
            const int want = qBound(floorUpper, m_upperStart + at.y() - m_grabY,
                                    qMax(floorUpper, m_total - floorLower));
            m_window->resizeDocks({m_upper, m_lower}, {want, m_total - want}, Qt::Vertical);
            return true;
        }
        case QEvent::MouseButtonRelease:
            if (!m_upper || static_cast<QMouseEvent *>(e)->button() != Qt::LeftButton)
                return false;
            m_upper = nullptr;
            m_lower = nullptr;
            return true;
        case QEvent::Leave:
            if (m_cursorSet && !m_upper) {
                m_window->unsetCursor();
                m_cursorSet = false;
            }
            return false;
        default:
            return false;
        }
    }

private:
    /** The two groups either side of the gap under @a p, top one first, or a
     *  pair of nulls. Only visible, docked Studio groups in the same column,
     *  stacked one above the other, count. */
    QPair<QDockWidget *, QDockWidget *> gapAt(const QPoint &p) const
    {
        QList<QDockWidget *> docks;
        for (QDockWidget *d : m_window->findChildren<QDockWidget *>(Qt::FindDirectChildrenOnly)) {
            if (d->objectName().startsWith(QLatin1String("studio:")) && d->isVisible()
                && !d->isFloating())
                docks.append(d);
        }
        for (QDockWidget *a : docks) {
            const QRect ga = a->geometry();
            if (p.x() < ga.left() || p.x() > ga.right() || p.y() <= ga.bottom())
                continue;
            for (QDockWidget *b : docks) {
                if (a == b || m_window->dockWidgetArea(a) != m_window->dockWidgetArea(b))
                    continue;
                const QRect gb = b->geometry();
                // Directly under, with nothing in between: the gap is the
                // separator Qt reserved, a few pixels, never a whole panel.
                if (gb.left() == ga.left() && gb.top() > ga.bottom() && p.y() < gb.top()
                    && gb.top() - ga.bottom() <= 4 * groupEdge() + 16)
                    return {a, b};
            }
        }
        return {nullptr, nullptr};
    }

    QMainWindow *m_window = nullptr;
    QDockWidget *m_upper = nullptr;
    QDockWidget *m_lower = nullptr;
    int m_grabY = 0;
    int m_upperStart = 0;
    int m_total = 0;
    bool m_cursorSet = false;
};

} // namespace

// =============================================================== StudioTabs ===

StudioTabs::StudioTabs(QWidget *parent)
    : QTabWidget(parent)
{
    setTabBar(new StudioTabBar(this));
    setProperty("studioTabs", true);
    // The column the tabs stand in is painted by `app.qss`, which a plain
    // QTabWidget in document mode would leave to whatever is behind it.
    setAttribute(Qt::WA_StyledBackground, true);
    setDocumentMode(true);
    setOuterEdge(Qt::RightDockWidgetArea);
}

void StudioTabs::setOuterEdge(Qt::DockWidgetArea side)
{
    setTabPosition(side == Qt::LeftDockWidgetArea ? QTabWidget::West : QTabWidget::East);
}

// ============================================================== PanelBanner ===

PanelBanner::PanelBanner(QWidget *parent)
    : QWidget(parent)
    , m_art(QStringLiteral(":/assets/brand/banner.png"))
    , m_collapsed(QSettings().value(QLatin1String(kCollapsedKey), false).toBool())
{
    setObjectName(QStringLiteral("studioBanner"));
    // Ignored across: the hint is not a request for width. Preferred down,
    // with heightForWidth, so the strip is as tall as the art at that width.
    QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setMinimumWidth(0);
    setCursor(Qt::PointingHandCursor);
    // Tab reaches it for Space and Return; a click does not take focus from
    // whatever the user was typing in.
    setFocusPolicy(Qt::TabFocus);
    // The picture carries the name, so a screen reader is told it — and the
    // strip says it in words, so the name is the same either way.
    setAccessibleName(App::Build::plainName());
    syncHint();
    // White on a dark banner, near-black on a light one, judged where the name
    // starts on the strip.
    m_stripText = m_art.isNull() || qGray(m_art.toImage().pixel(0, 0)) < 140
                      ? QColor(Qt::white)
                      : QColor(0x1a, 0x1a, 0x1a);
    setVisible(!m_art.isNull());
}

int PanelBanner::collapsedHeight() const
{
    return fontMetrics().height() + 2 * tk("space-1", 2);
}

int PanelBanner::heightForWidth(int width) const
{
    if (m_art.isNull() || m_art.width() <= 0 || width <= 0)
        return 0;
    if (m_collapsed)
        return collapsedHeight();
    return qBound(1, qRound(double(width) * m_art.height() / m_art.width()), kMaxHeight);
}

QSize PanelBanner::sizeHint() const
{
    // No width of its own; the height for the column §11.1 specifies.
    return QSize(0, heightForWidth(tk("region-studio", 272)));
}

QSize PanelBanner::minimumSizeHint() const
{
    return QSize(0, 0);
}

void PanelBanner::setCollapsed(bool collapsed)
{
    if (collapsed == m_collapsed)
        return;
    m_collapsed = collapsed;
    QSettings().setValue(QLatin1String(kCollapsedKey), collapsed);
    syncHint();
    updateGeometry(); // the layout asks heightForWidth again
    update();
}

void PanelBanner::syncHint()
{
    const QString tip = m_collapsed ? tr("Click to show banner") : tr("Click to shrink banner");
    setToolTip(tip);
    setAccessibleDescription(tip);
}

void PanelBanner::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_scaled = QPixmap();
    const QSize size = e->size();
    if (m_art.isNull() || size.isEmpty())
        return;
    const qreal dpr = devicePixelRatioF();
    m_scaled = m_art.scaled(size * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_scaled.setDevicePixelRatio(dpr);
}

void PanelBanner::paintEvent(QPaintEvent *)
{
    if (m_art.isNull())
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRect r = rect();
    if (App::Glass::paints(this)) {
        // On glass the banner tops a rounded card (§3.11): its own top corners
        // follow the card's, inside the card's 1px rim, rather than poking out
        // of them square (JAN-1130).
        const qreal radius = App::Glass::kCardRadius - 1;
        QPainterPath round;
        round.addRoundedRect(QRectF(r).adjusted(0, 0, 0, radius), radius, radius);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setClipPath(round);
    }

    if (m_collapsed) {
        // The art's top row is all background: the lettering starts below it.
        p.drawPixmap(r, m_art, QRect(0, 0, m_art.width(), 1));
        p.setPen(stripTextColor());
        const int pad = tk("space-3", 6);
        p.drawText(r.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   fontMetrics().elidedText(App::Build::plainName(), Qt::ElideRight,
                                            r.width() - 2 * pad));
    } else if (!m_scaled.isNull()) {
        const QSizeF shown = m_scaled.deviceIndependentSize();
        const int left = qRound((r.width() - shown.width()) / 2.0);
        const int right = left + qRound(shown.width());
        // The gaps either side carry the art's own edge columns out to the edge.
        if (left > 0)
            p.drawPixmap(QRect(0, 0, left, r.height()), m_art, QRect(0, 0, 1, m_art.height()));
        if (right < r.width())
            p.drawPixmap(QRect(right, 0, r.width() - right, r.height()), m_art,
                         QRect(m_art.width() - 1, 0, 1, m_art.height()));
        p.drawPixmap(QPointF(left, (r.height() - shown.height()) / 2.0), m_scaled);
    }

    if (hasFocus()) {
        p.setPen(QPen(stripTextColor(), 1, Qt::DotLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }
}

void PanelBanner::mousePressEvent(QMouseEvent *e)
{
    // Taken, so the release comes back here and not to the group beneath.
    if (e->button() == Qt::LeftButton) {
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void PanelBanner::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint())) {
        setCollapsed(!m_collapsed);
        e->accept();
        return;
    }
    QWidget::mouseReleaseEvent(e);
}

void PanelBanner::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        setCollapsed(!m_collapsed);
        e->accept();
        return;
    default:
        QWidget::keyPressEvent(e);
    }
}

// ============================================================ FloatingPanel ===

FloatingPanel::FloatingPanel(const QString &name, const QString &shown, QWidget *body,
                             QWidget *parent)
    : QWidget(parent) // a child of the canvas area, not a toplevel — see the header
    , m_name(name)
    , m_body(body)
{
    setObjectName(QStringLiteral("floatingPanel"));
    setMinimumSize(kFloatMinWidth, kFloatMinHeight);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus); // so Esc during a drag reaches keyPressEvent
    // A frameless *window* got its background from being a window. A child
    // widget has to ask for the stylesheet's, and a float with no background of
    // its own is a panel you can read the page through.
    setAttribute(Qt::WA_StyledBackground, true);

    auto *v = new QVBoxLayout(this);
    const int edge = groupEdge();
    v->setContentsMargins(edge, edge, edge, edge); // the seam itself is drawn by app.qss
    v->setSpacing(0);

    m_titleBar = new QWidget(this);
    m_titleBar->setObjectName(QStringLiteral("floatTitle"));
    m_titleBar->setFixedHeight(titleBarHeight());
    m_titleBar->setCursor(Qt::SizeAllCursor);
    auto *h = new QHBoxLayout(m_titleBar);
    h->setContentsMargins(tk("space-3", 6), 0, tk("space-1", 2), 0);
    h->setSpacing(tk("space-1", 2));
    // The header the group had, carried out with it; the object names below
    // stay on the identity, which is why the two are not the same string.
    m_title = headerTitle(shown, m_titleBar);
    m_title->setToolTip(shown);
    h->addWidget(m_title);
    h->addStretch(1);

    m_dock = headerButton(QStringLiteral("act-dock"), tr("Dock"), m_titleBar);
    m_dock->setObjectName(QStringLiteral("floatDock:%1").arg(name));
    connect(m_dock, &QToolButton::clicked, this, &FloatingPanel::dockRequested);
    h->addWidget(m_dock);

    m_close = headerButton(QStringLiteral("act-close"), tr("Close"), m_titleBar);
    m_close->setObjectName(QStringLiteral("floatClose:%1").arg(name));
    connect(m_close, &QToolButton::clicked, this, &FloatingPanel::closeRequested);
    h->addWidget(m_close);

    v->addWidget(m_titleBar);

    body->setParent(this);
    body->show();
    v->addWidget(body, 1);

    // The buttons are children of the title bar and get their own clicks; what
    // is left over is a drag of the panel, which the filter below picks up.
    m_titleBar->installEventFilter(this);
}

bool FloatingPanel::eventFilter(QObject *watched, QEvent *e)
{
    if (watched != m_titleBar)
        return QWidget::eventFilter(watched, e);
    auto *me = static_cast<QMouseEvent *>(e);
    switch (e->type()) {
    case QEvent::MouseButtonPress:
        if (me->button() == Qt::LeftButton) {
            raise(); // the one you touch comes to the front of the others
            setFocus(Qt::MouseFocusReason);
            m_moving = true;
            m_grab = me->globalPosition().toPoint();
            m_startGeom = geometry();
            return true;
        }
        break;
    case QEvent::MouseMove:
        if (m_moving) {
            const QPoint at = me->globalPosition().toPoint();
            // Parent coordinates, so this is Qt's arithmetic and not a request
            // to a compositor that will refuse it.
            setFloatGeometry(
                QRect(m_startGeom.topLeft() + (at - m_grab), m_startGeom.size()));
            return true;
        }
        break;
    case QEvent::MouseButtonRelease:
        if (m_moving) {
            m_moving = false;
            return true;
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, e);
}

QRect FloatingPanel::clampedToHost(const QRect &want) const
{
    QWidget *host = parentWidget();
    if (!host)
        return want;
    QRect r = want;
    // Moved, never resized: the size is the person's and the position is the
    // only thing in dispute. Top and left are hard stops, so a float can never
    // be pushed off the top of the page; the other two leave the title bar on
    // screen, which is the part that has to be grabbable to undo this. A float
    // wider or taller than the host sits flush and overflows, which is visible
    // and recoverable — unlike one parked outside.
    r.moveLeft(qBound(0, r.x(), qMax(0, host->width() - r.width())));
    r.moveTop(qBound(0, r.y(), qMax(0, host->height() - titleBarHeight())));
    return r;
}

void FloatingPanel::setFloatGeometry(const QRect &want)
{
    m_wanted = want;
    setGeometry(clampedToHost(want));
}

void FloatingPanel::reclamp()
{
    if (m_wanted.isNull())
        m_wanted = geometry();
    setGeometry(clampedToHost(m_wanted));
}

Qt::Edges FloatingPanel::edgeAt(const QPoint &p) const
{
    Qt::Edges edges;
    if (p.x() <= kResizeMargin)
        edges |= Qt::LeftEdge;
    if (p.x() >= width() - kResizeMargin)
        edges |= Qt::RightEdge;
    if (p.y() <= kResizeMargin)
        edges |= Qt::TopEdge;
    if (p.y() >= height() - kResizeMargin)
        edges |= Qt::BottomEdge;
    return edges;
}

void FloatingPanel::applyCursor(Qt::Edges edges)
{
    const bool horizontal = edges & (Qt::LeftEdge | Qt::RightEdge);
    const bool vertical = edges & (Qt::TopEdge | Qt::BottomEdge);
    if (horizontal && vertical) {
        // Top-left and bottom-right lie along the same diagonal.
        const bool down =
            (edges & (Qt::LeftEdge | Qt::TopEdge)) == (Qt::LeftEdge | Qt::TopEdge)
            || (edges & (Qt::RightEdge | Qt::BottomEdge))
                   == (Qt::RightEdge | Qt::BottomEdge);
        setCursor(down ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    } else if (horizontal) {
        setCursor(Qt::SizeHorCursor);
    } else if (vertical) {
        setCursor(Qt::SizeVerCursor);
    } else {
        unsetCursor();
    }
}

void FloatingPanel::mousePressEvent(QMouseEvent *e)
{
    raise();
    m_resizing =
        e->button() == Qt::LeftButton ? edgeAt(e->position().toPoint()) : Qt::Edges();
    if (!m_resizing) {
        QWidget::mousePressEvent(e);
        return;
    }
    m_grab = e->globalPosition().toPoint();
    m_startGeom = geometry();
}

void FloatingPanel::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_resizing) {
        applyCursor(edgeAt(e->position().toPoint()));
        QWidget::mouseMoveEvent(e);
        return;
    }
    const QPoint delta = e->globalPosition().toPoint() - m_grab;
    QRect r = m_startGeom;
    if (m_resizing & Qt::LeftEdge)
        r.setLeft(qMin(r.left() + delta.x(), r.right() - minimumWidth()));
    if (m_resizing & Qt::RightEdge)
        r.setRight(qMax(r.right() + delta.x(), r.left() + minimumWidth()));
    if (m_resizing & Qt::TopEdge)
        r.setTop(qMin(r.top() + delta.y(), r.bottom() - minimumHeight()));
    if (m_resizing & Qt::BottomEdge)
        r.setBottom(qMax(r.bottom() + delta.y(), r.top() + minimumHeight()));
    // The edge being dragged stops at the host's own, so a float cannot be
    // stretched to a side you can no longer reach. Clamping the dragged edge
    // and not the whole rect is what keeps the opposite edge still.
    if (QWidget *host = parentWidget()) {
        if (m_resizing & Qt::LeftEdge)
            r.setLeft(qMin(qMax(0, r.left()), m_startGeom.right() - minimumWidth()));
        if (m_resizing & Qt::TopEdge)
            r.setTop(qMin(qMax(0, r.top()), m_startGeom.bottom() - minimumHeight()));
        if (m_resizing & Qt::RightEdge)
            r.setRight(
                qMax(qMin(host->width() - 1, r.right()), r.left() + minimumWidth()));
        if (m_resizing & Qt::BottomEdge)
            r.setBottom(
                qMax(qMin(host->height() - 1, r.bottom()), r.top() + minimumHeight()));
    }
    m_wanted = r;
    setGeometry(r);
}

void FloatingPanel::mouseReleaseEvent(QMouseEvent *e)
{
    m_resizing = Qt::Edges();
    QWidget::mouseReleaseEvent(e);
}

void FloatingPanel::keyPressEvent(QKeyEvent *e)
{
    // §12.2: Esc during a drag cancels it and the panel returns.
    if (e->key() == Qt::Key_Escape && m_moving) {
        m_moving = false;
        setFloatGeometry(m_startGeom);
        e->accept();
        return;
    }
    QWidget::keyPressEvent(e);
}

void FloatingPanel::leaveEvent(QEvent *e)
{
    unsetCursor();
    QWidget::leaveEvent(e);
}

// =============================================================== StudioDock ===

StudioDock::StudioDock(QDockWidget *dock, QWidget *floatHost, QObject *parent)
    : QObject(parent ? parent : dock)
    , m_dock(dock)
    , m_floatHost(floatHost)
    , m_name(dock->windowTitle())
{
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups()) {
        if (g.group == m_name) {
            m_word = g.title;
            m_specified = g.tabs;
        }
    }
    m_titleBar = new QWidget(m_dock);
    m_titleBar->setObjectName(QStringLiteral("dockTitle:%1").arg(m_name));
    // The name carries the group so the test can reach one bar; the paint comes
    // off this property, because `app.qss` has no prefix form of an attribute
    // match to put twelve names behind.
    m_titleBar->setProperty("studioTitle", true);
    m_titleBar->setAttribute(Qt::WA_StyledBackground, true);
    m_titleBar->setFixedHeight(titleBarHeight());
    auto *h = new QHBoxLayout(m_titleBar);
    h->setContentsMargins(tk("space-3", 6), 0, tk("space-1", 2), 0);
    h->setSpacing(tk("space-1", 2));
    // Built with no text: §11.1's group number is the identity above, not
    // something to read, and `refreshHeaderName()` at the end of this
    // constructor puts §11.1's one-word Title there instead (JAN-1010).
    m_title = headerTitle(QString(), m_titleBar);
    h->addWidget(m_title);
    h->addStretch(1);
    // The group with the app's banner shows no name above it (JAN-1003 c,
    // Jan: remove the title above the banner). The banner says which app this
    // is and the tabs beside it say which panels. The label stays, hidden, so
    // the tooltip and Qt's own dock menu still name the group.
    if (m_dock->widget() && m_dock->widget()->findChild<PanelBanner *>())
        m_title->hide();

    // §12.2's side, and it comes first because it is the one that answers
    // "where is this block" rather than "what is it doing". Its icon and its
    // tooltip are set by `applySideButton()` below, from the side the dock is
    // actually on — the dock has already been added to an area by the time
    // `buildStudio()` constructs this, so there is a real answer to read.
    m_sideButton = headerButton(QStringLiteral("act-send-left"),
                                tr("Move this section to the left of the window"),
                                m_titleBar);
    m_sideButton->setObjectName(QStringLiteral("dockSide:%1").arg(m_name));
    connect(m_sideButton, &QToolButton::clicked, this, [this] {
        setSide(side() == Qt::LeftDockWidgetArea ? Qt::RightDockWidgetArea
                                                 : Qt::LeftDockWidgetArea);
    });
    h->addWidget(m_sideButton);

    m_floatButton = headerButton(QStringLiteral("act-float"),
                                 tr("Float this panel over the page"), m_titleBar);
    m_floatButton->setObjectName(QStringLiteral("dockFloat:%1").arg(m_name));
    connect(m_floatButton, &QToolButton::clicked, this, [this] { setFloating(true); });
    h->addWidget(m_floatButton);

    // No collapse chevron (JAN-983, Jan's PAGE-4). A section is made smaller
    // by dragging the separator under it, the way any other part of the window
    // is resized; a button that folded it to its title bar was one more thing
    // on the bar to misread.

    QToolButton *close = headerButton(QStringLiteral("act-close"),
                                      tr("Close this section"), m_titleBar);
    close->setObjectName(QStringLiteral("dockClose:%1").arg(m_name));
    connect(close, &QToolButton::clicked, m_dock, &QWidget::hide);
    h->addWidget(close);

    m_dock->setTitleBarWidget(m_titleBar);

    // A tab coming or going is not a signal QTabBar emits, so the two it does
    // emit are taken where they help — a reorder, and the current tab moving
    // because one before it was removed — and `MainWindow::setPanelVisible()`,
    // which is the only thing that adds or removes one, calls the refresh
    // itself. Between them nothing changes the strip unseen, and an emptied
    // group says "Empty" rather than keeping the word.
    if (QTabBar *bar = strip()) {
        connect(bar, &QTabBar::tabMoved, this, &StudioDock::refreshHeaderName);
        connect(bar, &QTabBar::currentChanged, this, &StudioDock::refreshHeaderName);
    }
    refreshHeaderName();

    // The side button has to follow the dock rather than only the press that
    // moved it: a restored layout puts a group back on whichever column it was
    // saved with without going anywhere near `setSide()`, so a button that
    // updated itself there alone would come up reading `<` on a group already
    // on the left (JAN-504's "the side survives a relaunch"). `eventFilter()`
    // says why the dock's own move is watched as well.
    m_dock->installEventFilter(this);
    connect(m_dock, &QDockWidget::dockLocationChanged, this, [this] {
        applySideButton();
        applyTabEdge();
    });
    applySideButton();
    applyTabEdge();
}

StudioTabs *StudioDock::tabs() const
{
    // The dock holds `#dockGroup`, the wrapper JAN-270's hairline is painted
    // on, and the tabs are inside that — so this is a search rather than a
    // cast. A floating group's tabs have gone out of the dock with its body,
    // which is why they are looked up each time instead of being kept.
    QWidget *body = m_dock->widget();
    if (!body)
        return nullptr;
    if (auto *tabs = qobject_cast<StudioTabs *>(body))
        return tabs;
    return body->findChild<StudioTabs *>();
}

void StudioDock::applyTabEdge()
{
    // A float is in no column, so its tabs stay on the edge they had.
    const Qt::DockWidgetArea area = side();
    StudioTabs *t = tabs();
    if (t && (area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea))
        t->setOuterEdge(area);
}

QMainWindow *StudioDock::window() const
{
    return qobject_cast<QMainWindow *>(m_dock->parentWidget());
}

Qt::DockWidgetArea StudioDock::side() const
{
    QMainWindow *host = window();
    return host ? host->dockWidgetArea(m_dock) : Qt::NoDockWidgetArea;
}

void StudioDock::setSide(Qt::DockWidgetArea area)
{
    QMainWindow *host = window();
    if (!host || !m_dock->allowedAreas().testFlag(area) || area == side())
        return;

    // A float has no column to be moved between, so "send this block left"
    // means dock it first and then send it. Which is also what somebody
    // pressing `<` on a floating group's empty slot would mean by it.
    if (isFloating())
        setFloating(false);

    // `addDockWidget()` and nothing else. The dock's features are
    // `NoDockWidgetFeatures` since JAN-504, but a feature flag gates the *user's*
    // drag and not this call — Qt's API has always been able to move a dock the
    // mouse cannot.
    //
    // No `tabifyDockWidget()` on arrival, deliberately. §11.1 stacks the
    // Studio's groups down a column and Jan calls that column "the right tab"
    // (JAN-361, *"the black gaps between the sections on the right tab"*), so
    // "move the block to the left tab" is the left **column** — and a block
    // that tabbed itself onto a neighbour on landing would mean `<` then `>`
    // left his three sections as two plus a tab of one of them. A move you
    // cannot undo by pressing the same button again is the shape of complaint
    // this card exists to end.
    host->addDockWidget(area, m_dock);
    // The button is not touched here: it is driven off the dock, by the two
    // notifications `eventFilter()` describes, so that a side arriving from a
    // restored layout is handled by the same code as a side arriving from this
    // press. One path, not two that can disagree.
    Q_EMIT sideChanged(area);
}

void StudioDock::applySideButton()
{
    // It reads the side it would take you to: `<` while the group is on the
    // right, `>` while it is on the left.
    const bool onLeft = side() == Qt::LeftDockWidgetArea;
    m_sideButton->setIcon(Icons::icon(onLeft ? QStringLiteral("act-send-right")
                                             : QStringLiteral("act-send-left")));
    m_sideButton->setToolTip(onLeft ? tr("Move this section to the right of the window")
                                    : tr("Move this section to the left of the window"));
}

QTabBar *StudioDock::strip() const
{
    StudioTabs *t = tabs();
    return t ? t->tabBar() : nullptr;
}

QStringList StudioDock::panelNames() const
{
    QStringList names;
    if (QTabBar *bar = strip()) {
        for (int i = 0; i < bar->count(); ++i)
            names.append(bar->tabText(i));
    }
    return names;
}

QString StudioDock::titleFor(const QString &word, const QStringList &specified,
                             const QStringList &names)
{
    // Every panel closed out of this group. Saying so is honest; the word
    // would claim a section that is not there, and "Group 1" would be the
    // placeholder back again.
    if (names.isEmpty())
        return tr("Empty");
    for (const QString &name : names) {
        if (!specified.contains(name))
            return names.first();
    }
    return word.isEmpty() ? names.first() : word;
}

QString StudioDock::headerName() const
{
    return titleFor(m_word, m_specified, panelNames());
}

void StudioDock::refreshHeaderName()
{
    // A floating group has handed its strip to the FloatingPanel, so there is
    // nothing here to read a name off. The bar keeps the one it had — the
    // section is not empty, it is elsewhere — and `setFloating(false)` asks
    // again once the strip is back.
    if (isFloating())
        return;
    const QStringList names = panelNames();
    const QString name = titleFor(m_word, m_specified, names);
    // What the word stands for, on hover.
    m_title->setToolTip(names.join(join()));
    if (m_title->text() == name)
        return;
    m_title->setText(name);
    // And wherever Qt itself names a dock — its own dock-area popup menu — so
    // the number does not survive anywhere on screen. `m_name` keeps it: the
    // object names and the saved layouts are keyed on the identity, not on a
    // title that renames itself when a panel is closed.
    m_dock->setWindowTitle(name);
}

void StudioDock::enableSeparatorResize(QMainWindow *window)
{
    // Once per window: a second filter would resize every drag twice.
    if (!window || window->property("studioSeparatorDrag").toBool())
        return;
    window->setProperty("studioSeparatorDrag", true);
    new SeparatorDrag(window);
}

void StudioDock::fitColumns(QMainWindow *window, const QList<StudioDock *> &groups)
{
    if (!window)
        return;
    for (const Qt::DockWidgetArea area : {Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea}) {
        QList<StudioDock *> column;
        for (StudioDock *g : groups) {
            if (!g->isFloating() && g->dockWidget()->isVisible() && g->side() == area && g->tabs())
                column.append(g);
        }
        if (column.size() < 2)
            continue;
        QList<int> have;
        QList<int> need;
        int shortfall = 0;
        int spare = 0;
        for (StudioDock *g : column) {
            const StudioTabs *tabs = g->tabs();
            const int h = g->dockWidget()->height();
            // What the group would be with its tab column whole: its height,
            // less the length the column was given, plus the length its tabs
            // take and a little air — Qt puts its scroll arrows up at an exact
            // fit. Under `h` is room to spare; over it, short.
            const int n = h - tabs->height() + tabs->tabBar()->sizeHint().height()
                          + tk("space-2", 4);
            have.append(h);
            need.append(n);
            shortfall += qMax(0, n - h);
            spare += qMax(0, h - n);
        }
        if (shortfall == 0 || spare == 0)
            continue;
        const int moved = qMin(shortfall, spare);
        QList<QDockWidget *> docks;
        QList<int> heights;
        for (int i = 0; i < column.size(); ++i) {
            const int gap = need.at(i) - have.at(i);
            const int delta = gap > 0 ? qRound(double(gap) * moved / shortfall)
                                      : -qRound(double(-gap) * moved / spare);
            docks.append(column.at(i)->dockWidget());
            heights.append(have.at(i) + delta);
        }
        window->resizeDocks(docks, heights, Qt::Vertical);
    }
}

bool StudioDock::eventFilter(QObject *watched, QEvent *e)
{
    // The dock changing column moves it across the window, and a move is the
    // one notification a column change cannot happen without — which is why it
    // is watched here as well as `dockLocationChanged` being connected.
    // `restoreState()` is the case that needs both: it puts a group back on
    // whichever side the layout was saved with, and Qt documents no promise
    // that a restore announces itself the way `addDockWidget()` does. The glyph
    // is cheap to recompute and wrong is not survivable — a `<` on a group
    // already hard against the left edge is the only thing on this bar that
    // could lie about where a press would send it.
    if (watched == m_dock && e->type() == QEvent::Move) {
        applySideButton();
        applyTabEdge();
    }
    return QObject::eventFilter(watched, e);
}

void StudioDock::setFloating(bool on)
{
    if (on == isFloating())
        return;

    if (on) {
        QWidget *body = m_dock->widget();
        if (!body || !m_floatHost)
            return;

        // Taking the widget away from the dock has to be explicit: setWidget on
        // a dock that already has one does not release the old one, and
        // re-parenting it behind the layout's back leaves the dock holding a
        // pointer to a widget that is no longer in it.
        const QSize was = body->size();
        // What the group is called, read while it still has a strip to be read
        // from: the float carries the header the section had, not §11.1's
        // number (JAN-453).
        const QString shown = m_title->isHidden() ? QString() : headerName();
        m_dock->setWidget(nullptr);

        m_float = new FloatingPanel(m_name, shown, body, m_floatHost);
        connect(m_float, &FloatingPanel::dockRequested, this,
                [this] { setFloating(false); });
        connect(m_float, &FloatingPanel::closeRequested, this, [this] {
            setFloating(false);
            m_dock->hide();
        });
        // §12.2: a panel floats where it was, not centred — which for a button
        // press is the slot it came out of, nudged clear of the dock edge so
        // the float is visibly not in it any more.
        const QPoint at = m_floatHost->mapFromGlobal(m_dock->mapToGlobal(QPoint(0, 0)));
        const int nudge = tk("space-4", 8);
        m_float->setFloatGeometry(
            QRect(QPoint(at.x() - was.width() - nudge, qMax(0, at.y())),
                  was.expandedTo(QSize(kFloatMinWidth, kFloatMinHeight))));
        m_float->show();
        m_float->raise();
        // The group is empty now, so there is nothing for it to be: hidden is
        // §12.1's Floating seen from the dock's side.
        m_dock->hide();
    } else {
        QWidget *body = m_float->body();
        FloatingPanel *gone = m_float;
        m_float = nullptr;
        // Out of the float before it is destroyed, or the body goes with it.
        body->setParent(m_dock);
        m_dock->setWidget(body);
        body->show();
        gone->deleteLater();
        m_dock->show();
        m_dock->raise();
        // The strip is back under the bar, so the header can name it again.
        refreshHeaderName();
    }
    Q_EMIT floatingChanged(on);
}

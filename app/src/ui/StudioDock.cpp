#include "ui/StudioDock.h"

#include "IconLoader.h"
#include "Tokens.h"

#include <QDockWidget>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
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

/** How many items the title bar's layout has gaps between: the label, the
 *  stretch, and the four buttons. Spelled out because `headerRoom()` has to
 *  subtract them before the label has been laid out even once. Four since
 *  JAN-504 added the side button: a count left at three would budget the header
 *  one button's width more than it has, and `fitted()` would put a panel name
 *  in the label that does not fit the bar. */
constexpr int kHeaderGaps = 5;
constexpr int kHeaderButtons = 4;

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

} // namespace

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
    // constructor puts the panels' own names there instead (JAN-453).
    m_title = headerTitle(QString(), m_titleBar);
    h->addWidget(m_title);
    h->addStretch(1);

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

    m_chevron = headerButton(QStringLiteral("act-collapse"),
                             tr("Shrink this section"), m_titleBar);
    m_chevron->setObjectName(QStringLiteral("dockCollapse:%1").arg(m_name));
    connect(m_chevron, &QToolButton::clicked, this,
            [this] { setCollapsed(!m_collapsed); });
    h->addWidget(m_chevron);

    QToolButton *close = headerButton(QStringLiteral("act-close"),
                                      tr("Close this section"), m_titleBar);
    close->setObjectName(QStringLiteral("dockClose:%1").arg(m_name));
    connect(close, &QToolButton::clicked, m_dock, &QWidget::hide);
    h->addWidget(close);

    m_dock->setTitleBarWidget(m_titleBar);

    // The header names the panels, so it has to be told when the bar gets wider
    // or narrower — one more name may now fit, or one fewer.
    m_titleBar->installEventFilter(this);
    // A tab coming or going is not a signal QTabBar emits, so the two it does
    // emit are taken where they help — a reorder, and the current tab moving
    // because one before it was removed — and `MainWindow::setPanelVisible()`,
    // which is the only thing that adds or removes one, calls the refresh
    // itself. Between them nothing changes the strip unseen.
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
    connect(m_dock, &QDockWidget::dockLocationChanged, this,
            [this] { applySideButton(); });
    applySideButton();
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
    // It reads the side it would take you to, the way the chevron reads the
    // state it would take you to: `<` while the group is on the right, `>`
    // while it is on the left.
    const bool onLeft = side() == Qt::LeftDockWidgetArea;
    m_sideButton->setIcon(Icons::icon(onLeft ? QStringLiteral("act-send-right")
                                             : QStringLiteral("act-send-left")));
    m_sideButton->setToolTip(onLeft ? tr("Move this section to the right of the window")
                                    : tr("Move this section to the left of the window"));
}

QTabBar *StudioDock::strip() const
{
    // The dock holds `#dockGroup`, the wrapper JAN-270's hairline is painted
    // on, and the strip is inside that — so this is a search rather than a
    // cast. A floating group's strip has gone out of the dock with its body,
    // which is why it is looked up each time instead of being kept.
    QWidget *body = m_dock->widget();
    if (!body)
        return nullptr;
    auto *tabs = qobject_cast<QTabWidget *>(body);
    if (!tabs)
        tabs = body->findChild<QTabWidget *>();
    return tabs ? tabs->findChild<QTabBar *>() : nullptr;
}

int StudioDock::headerRoom() const
{
    const QMargins pad = m_titleBar->layout()->contentsMargins();
    const int gaps = kHeaderGaps * m_titleBar->layout()->spacing();
    const int buttons = kHeaderButtons * tk("btn-sm", 20);
    // Until the dock layout has had its say the bar is still on Qt's default
    // child geometry — 100px wide, which would fit one name and is not a
    // measurement of anything. So the *specified* Studio stands in until the
    // first real resize: §11.1's 272px, less JAN-270's hairline down each side
    // of the group. `buildStudio()` resizes the docks to exactly that, so the
    // header is right from the first paint rather than one resize later, and a
    // test that never shows the window still sees a sensible one.
    const int bar = m_laidOut ? m_titleBar->width()
                              : tk("region-studio", 272) - 2 * groupEdge();
    return bar - pad.left() - pad.right() - gaps - buttons;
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

QString StudioDock::fitted(const QStringList &names, int room, const QFontMetrics &metrics)
{
    // Every panel closed out of this group. Saying so is honest; saying
    // "Group 1" would be the placeholder back again.
    if (names.isEmpty())
        return tr("No panels");

    QString candidate;
    for (int take = names.size(); take >= 1; --take) {
        candidate = QStringList(names.mid(0, take)).join(join());
        const int rest = names.size() - take;
        if (rest > 0)
            candidate += QStringLiteral(" +%1").arg(rest);
        if (take == 1 || metrics.horizontalAdvance(candidate) <= room)
            break;
    }
    return candidate;
}

QString StudioDock::headerName() const
{
    return fitted(panelNames(), headerRoom(), m_title->fontMetrics());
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
    const QString name = fitted(names, headerRoom(), m_title->fontMetrics());
    // The whole list on hover, so a `+4` is never a dead end.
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

bool StudioDock::eventFilter(QObject *watched, QEvent *e)
{
    if (watched == m_titleBar && e->type() == QEvent::Resize) {
        m_laidOut = true;
        refreshHeaderName();
    }
    // The dock changing column moves it across the window, and a move is the
    // one notification a column change cannot happen without — which is why it
    // is watched here as well as `dockLocationChanged` being connected.
    // `restoreState()` is the case that needs both: it puts a group back on
    // whichever side the layout was saved with, and Qt documents no promise
    // that a restore announces itself the way `addDockWidget()` does. The glyph
    // is cheap to recompute and wrong is not survivable — a `<` on a group
    // already hard against the left edge is the only thing on this bar that
    // could lie about where a press would send it.
    if (watched == m_dock && e->type() == QEvent::Move)
        applySideButton();
    return QObject::eventFilter(watched, e);
}

int StudioDock::collapsedHeight() const
{
    // The title bar plus the hairline above and below the body it no longer
    // shows. A docked QDockWidget adds no frame of its own — the style's
    // `PM_DockWidgetFrameWidth` is for a floating one, and nothing here ever
    // floats — so this is the whole of it.
    return titleBarHeight() + 2 * groupEdge();
}

void StudioDock::applyChevron()
{
    // The chevron reads the state it would take you to, and says so: ^ to
    // shrink while the section is open, v to expand while it is shrunk.
    m_chevron->setIcon(Icons::icon(m_collapsed ? QStringLiteral("act-expand")
                                               : QStringLiteral("act-collapse")));
    m_chevron->setToolTip(m_collapsed ? tr("Open this section again")
                                      : tr("Shrink this section"));
}

void StudioDock::setCollapsed(bool on)
{
    if (m_collapsed == on)
        return;
    // A floating group has no height in the dock to give up. Put it back first,
    // which is also what somebody clicking the chevron on a float's old slot
    // would mean by it.
    if (on && isFloating())
        setFloating(false);

    m_collapsed = on;
    applyChevron();

    QWidget *body = m_dock->widget();
    if (on) {
        m_openMinimum = m_dock->minimumHeight();
        m_openMaximum = m_dock->maximumHeight();
        if (body)
            body->hide();
        // **Fixed, not capped.** A maximum alone is not binding here: with only
        // one set, QDockAreaLayout handed this group 20px for a 24px title bar
        // and clipped 4px off the bottom of the bar the chevron sits on — a
        // collapse you cannot undo, which is the whole of JAN-270 again
        // (measured: "dock 20 high, max 20, floor 26, title bar 24").
        // setFixedHeight sets the minimum too, so the layout cannot take the
        // bar's height away from it.
        //
        // The title bar stays rather than being hidden, because it is what a
        // shrunk section is clicked on to come back. The height the group is no
        // longer using goes to whichever groups are still open, which is what
        // the dock layout does with it once this one stops asking for any.
        m_dock->setFixedHeight(collapsedHeight());
    } else {
        m_dock->setMinimumHeight(m_openMinimum);
        m_dock->setMaximumHeight(m_openMaximum > 0 ? m_openMaximum
                                                   : QWIDGETSIZE_MAX);
        if (body)
            body->show();
    }
    Q_EMIT collapsedChanged(on);
}

void StudioDock::setFloating(bool on)
{
    if (on == isFloating())
        return;

    if (on) {
        // Expanding first: a shrunk group has no body on screen to tear off,
        // and a float that opens showing nothing is not what the button says.
        if (m_collapsed)
            setCollapsed(false);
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
        const QString shown = headerName();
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

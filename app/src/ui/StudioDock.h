#pragma once

#include <QColor>
#include <QLabel>
#include <QObject>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QWidget>

class QDockWidget;
class QMainWindow;
class QTabBar;
class QToolButton;

/** A Studio group's panels as tabs standing down its outer edge, like the
 *  tabbed pages on the side of a book (JAN-1010).
 *
 *  Jan: *"I still dont like the scrolling horizontal names of views these
 *  sections use. I want you to replace this scrolling list with a vertical row
 *  of tabs with each view a label on its tab (bold label is selected tab)...
 *  like a book with tabbed pages"* — the PagePlus X9 edge tabs. A horizontal
 *  strip across a 272px group holds three of six names; a column down the side
 *  holds all six, whole, because a group is taller than it is wide.
 *
 *  It is a `QTabWidget` with the tabs on the West or East edge, so the label
 *  runs along the tab the way Qt has always drawn a vertical tab, and every
 *  caller that already speaks `QTabWidget` — View ▸ Studio's sites, How To's
 *  context-follow, the How To shot rig — is unchanged. What is its own is the
 *  bar: `app.qss` paints it from the `studioTabs` property (the current tab in
 *  the body's colour, so it is joined to the page, and in bold), and
 *  `StudioTabBar` sizes every tab for its label **in bold**, so selecting a tab
 *  never cuts its name and the column does not shuffle when the bold moves.
 *
 *  A group too short for all its tabs keeps Qt's scroll arrows as the
 *  fallback, at the ends of the column — a tab is never squeezed below its
 *  whole label, and nothing is silently clipped. */
class StudioTabs : public QTabWidget
{
    Q_OBJECT
public:
    explicit StudioTabs(QWidget *parent = nullptr);
    /** Stand the tabs on the edge of the group away from the canvas — the
     *  left edge in the left column, the right edge in the right one — the
     *  side a book's tabs are on. */
    void setOuterEdge(Qt::DockWidgetArea side);
};

/** A panel torn off its group — §12.1's **Floating** state.
 *
 *  Frameless on purpose: the title bar with its Dock and Close buttons is the
 *  specification's, not the window manager's, so moving it and resizing it from
 *  any edge are ours to implement rather than the desktop's to provide. The
 *  minimum is §12.1's "resizable to its own minimum", floored at 180×140.
 *
 *  **It is a child widget, not a window.** §12.1 said "a top-level window" and
 *  that line is now amended, because on Wayland it cannot be honoured: a client
 *  cannot position its own toplevels. Qt accepts `move()` and `setGeometry()` on
 *  one, applies the size, silently drops the position and reports success — so
 *  every frame of the title-bar drag below worked and nothing on screen moved.
 *  Worse, a new toplevel with no compositor float rule is *tiled*: tearing a
 *  panel off shoved the publication window aside and parked the panel beside
 *  it, with a title bar that could not be dragged a pixel. Inside the window
 *  `move()` is Qt's own arithmetic and owes the compositor nothing.
 *  StudioDock's float host is where the parent comes from. Measured on Jan's
 *  Hyprland; GRAPHICartist hit the same wall first (JAN-269).
 *
 *  §12.1's Rail state was the same decision taken earlier for
 *  §12.1's Rail state, and this is its sibling.
 *
 *  The panel body is not rebuilt to float. The same widget is moved out of the
 *  dock and back again, which is what keeps a floating Colour panel connected
 *  to the selection — its wiring was done once, when it was built. */
class FloatingPanel : public QWidget
{
    Q_OBJECT
public:
    /** @a name is the group's identity — §11.1's "Group 1", which the object
     *  names below are keyed on. @a shown is what the title bar reads, which
     *  for a torn-off group is the group's one word rather than the number
     *  (JAN-453, JAN-1010). They are separate arguments because one of them
     *  is for people and the other for code. */
    FloatingPanel(const QString &name, const QString &shown, QWidget *body, QWidget *parent);

    /** The group this float came off, for addressing it — not its title. */
    QString panelName() const { return m_name; }
    QWidget *body() const { return m_body; }
    /** The title bar, which is also the drag handle. */
    QWidget *titleBar() const { return m_titleBar; }

    /** Put it at @a want, in the host's coordinates, clamped so the title bar
     *  stays catchable: never off the top or the left, and never further right
     *  or further down than leaves it something to be grabbed by. A float you
     *  cannot pick up again is a panel you have lost. */
    void setFloatGeometry(const QRect &want);
    /** The geometry it was *asked* for, which is what §12.5 remembers. A float
     *  squeezed by a window that is briefly too small must not have the squeeze
     *  saved as the place somebody put it. */
    QRect floatGeometry() const { return m_wanted.isNull() ? geometry() : m_wanted; }
    /** Apply floatGeometry() against the host's size as it is now. The host
     *  resizing is what turns a float that was inside it into one that is not. */
    void reclamp();

    QToolButton *dockButton() const { return m_dock; }
    QToolButton *closeButton() const { return m_close; }
    /** The label carrying the header the group had when it was torn off. */
    QLabel *titleLabel() const { return m_title; }

Q_SIGNALS:
    /** The Dock button, or the title bar dropped back over the Studio. */
    void dockRequested();
    void closeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    /** Which edges of the panel @a p (local) is within the resize margin of.
     *  Empty anywhere else, which is where a press starts nothing. */
    Qt::Edges edgeAt(const QPoint &p) const;
    void applyCursor(Qt::Edges edges);
    /** @a want, moved — never resized — until it is somewhere the title bar can
     *  be reached. */
    QRect clampedToHost(const QRect &want) const;

    QString m_name;
    QWidget *m_body = nullptr;
    QWidget *m_titleBar = nullptr;
    QLabel *m_title = nullptr;
    QToolButton *m_dock = nullptr;
    QToolButton *m_close = nullptr;
    Qt::Edges m_resizing;
    bool m_moving = false;
    QPoint m_grab;      // where the press was, in global coordinates
    QRect m_startGeom;  // the geometry it was at when the press landed
    QRect m_wanted;     // where it was put, before the host had its say
};

/** The app's own banner across the top of the left-hand Studio group (JAN-983,
 *  Jan's Sites-2: "Add the app banner above/on top of the left tab bar").
 *
 *  It is inside the group's `#dockGroup` body, not a dock of its own and not
 *  the title bar: a dock is something `restoreState()` restores, so a second
 *  one can come back twice, and the title bar is `StudioDock`'s. Nested in the
 *  body there is exactly one of it however often the layout is restored, and
 *  it floats with the group because it is part of what floats.
 *
 *  **It asks for no width.** The artwork is 1200 × 320, four times the column,
 *  and a QLabel holding a pixmap reports the pixmap as its minimum — which
 *  would stop the column narrowing at all (Python's JAN-758 measured 240px
 *  that way). So the size hints carry no width, the art is scaled to the
 *  width the banner is actually given, and the height follows the width up to
 *  `kMaxHeight`, so a wide column gets a strip and not a poster.
 *
 *  **It fills the column, edge to edge** (JAN-1000). Past the cap the art is
 *  narrower than the column, and it used to sit centred in the window's grey.
 *  Now the gaps either side are painted with the art's own outermost columns
 *  stretched across them — its background, so the gradient carries on to the
 *  edge and nothing is cropped or stretched out of shape.
 *
 *  **A click folds it to one line** (JAN-1000, Jan, 23 Dec: "toggles to a
 *  single line of the same background colour… with the app name as left
 *  justified text"). The strip is the art's top row — background only, above
 *  the lettering — stretched to the column, so a re-coloured banner brings its
 *  strip with it. Space or Return does the same with focus, and the choice is
 *  kept in QSettings under `kCollapsedKey`. */
class PanelBanner : public QWidget
{
    Q_OBJECT

public:
    static constexpr int kMaxHeight = 64;
    static constexpr const char *kCollapsedKey = "panelBannerCollapsed";

    explicit PanelBanner(QWidget *parent = nullptr);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    /** The artwork, unscaled. Null when the brand resource is missing, and
     *  then the banner is not shown at all rather than an empty strip. */
    const QPixmap &art() const { return m_art; }

    bool isCollapsed() const { return m_collapsed; }
    /** Folds or unfolds it, and remembers which for the next start. */
    void setCollapsed(bool collapsed);
    /** The one-line strip's height: a line of the banner's own font. */
    int collapsedHeight() const;
    /** The name's colour on the strip: whichever of white and near-black
     *  reads against the art's background where the name starts. */
    QColor stripTextColor() const { return m_stripText; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void syncHint();

    QPixmap m_art;
    QPixmap m_scaled; // the art at the current size, for the expanded banner
    QColor m_stripText;
    bool m_collapsed = false;
};

/** One Studio group's chrome: §12.1's float and §12.2's side, fitted to the
 *  `QDockWidget` the window already builds.
 *
 *  It replaces the dock's stock title bar, and that is the point of it three
 *  times over. (There was a fourth, §12.3's collapse chevron. Jan asked for it
 *  to go on 18 Dec — PAGE-4 — and for the section to be resized by the
 *  separator under it instead, which `QMainWindow` already does; JAN-983.)
 *
 *  - **The float button.** It hands the body to a `FloatingPanel` over the
 *    page. `QDockWidget::DockWidgetFloatable` is off for the whole Studio: that
 *    feature makes the dock a desktop window, and FloatingPanel's comment is
 *    what happens next on Wayland (JAN-269).
 *  - **The side button.** `setSide()` below — §12.2's move between the two
 *    Studio columns, now that the drag that used to do it is gone (JAN-504).
 *  - **The border.** Qt reserves no layout space for a stylesheet border on a
 *    `QDockWidget`, so the hairline JAN-270 asks for is drawn on the body's
 *    wrapper (`#dockGroup`) and the chrome heights here have to carry it.
 *
 *  **Nothing here is dragged any more.** The Studio's docks hold
 *  `NoDockWidgetFeatures` since JAN-504, so a press on this bar does nothing at
 *  all: Qt's title-bar drag, its ghost outline and its double-click-to-float
 *  are all gated on `DockWidgetMovable`, which is off. Jan ended that line
 *  himself — *"I am fed up with this. Forget it and stop the 'tear off'
 *  feature... just leave it at the 'float' icon and implenent the \< icon to
 *  move the block to the left tab"* — after three attempts at making the
 *  torn-off window land somewhere his compositor would accept. The two buttons
 *  are the whole of how a block moves now. */
class StudioDock : public QObject
{
    Q_OBJECT
public:
    /** @a dock is the group, @a floatHost the widget a float is laid over and
     *  clamped to — the canvas area. Takes over @a dock's title bar. */
    StudioDock(QDockWidget *dock, QWidget *floatHost, QObject *parent = nullptr);

    QDockWidget *dockWidget() const { return m_dock; }
    /** The group's identity — §11.1's "Group 1" — which is what the object
     *  names, the saved layouts and `MainWindow::studioDock()` are keyed on. It
     *  is **not** what the title bar reads: see `headerName()`. */
    QString groupName() const { return m_name; }

    /** What the title bar says this group is: one word for what it holds —
     *  §11.1's Title, "Document", "Format", "Appearance", "Library" (JAN-1010).
     *  §11.1 numbers the groups so that §11.3 can refer to them, and a number
     *  is the wrong thing to put on screen (JAN-453); so, Jan found, is the
     *  list of the panels' names that replaced it, which only said again what
     *  the tabs beside it say. */
    QString headerName() const;
    /** The group's panels, in strip order. */
    QStringList panelNames() const;
    /** The label the header name is written on. */
    QLabel *titleLabel() const { return m_title; }
    /** The group's tabs. Null only while the body is out in a float. */
    StudioTabs *tabs() const;

    /** The header for a strip holding @a names, in a group §11.1 calls
     *  @a word and specifies as holding @a specified.
     *
     *  @a word while every panel is one of the group's own — closing one from
     *  View ▸ Studio does not change what the group is. A panel from anywhere
     *  else makes it a different group, and then it is named after its first
     *  panel: still one name, never a list. "Empty" for an emptied strip.
     *  Static for the test, which pins the rule without building a window. */
    static QString titleFor(const QString &word, const QStringList &specified,
                            const QStringList &names);

    /** Make the gap between two Studio groups stacked in one column of
     *  @a window a handle that resizes them (JAN-983, Jan's PAGE-4).
     *
     *  Qt has a separator there already, but `QDockAreaLayout` only lets a
     *  *movable* dock's separator be dragged, and the Studio's docks are
     *  `NoDockWidgetFeatures` since JAN-504 — turning Movable back on would
     *  bring back the tear-off Jan asked to be rid of. So the window's own
     *  mouse events over that gap are taken here and turned into
     *  `QMainWindow::resizeDocks()` on the two groups either side of it: the
     *  one above gets what the one below gives up, and no other group moves.
     *  Installed once, by `MainWindow::buildStudio()`. */
    static void enableSeparatorResize(QMainWindow *window);

    /** Share each Studio column out so every group's tabs stand whole, where
     *  the column has the room (JAN-1010).
     *
     *  A group too short for its column of tabs takes the shortfall from the
     *  groups above and below it that are taller than their own tabs need, in
     *  proportion to what each can spare — never below its own tabs, and not
     *  at all when nothing is short, so a layout that already fits is left
     *  exactly as it was. When the column cannot hold every group's tabs the
     *  short ones get what there is and scroll for the rest.
     *
     *  Run once the window has its real size — the column is first split at
     *  construction, before it has one — and after a saved layout is
     *  restored, which brings back heights chosen for the old horizontal
     *  strip. Not on every resize: a separator somebody dragged is theirs. */
    static void fitColumns(QMainWindow *window, const QList<StudioDock *> &groups);

    /** Recompute `headerName()` onto the label. Called when the strip changes;
     *  cheap, and a no-op when nothing moved. */
    void refreshHeaderName();

    /** §12.1: take the group's body out of the dock and float it over the page,
     *  and put it back. */
    void setFloating(bool on);
    bool isFloating() const { return m_float != nullptr; }
    FloatingPanel *floatingPanel() const { return m_float; }

    /** Which of the window's two Studio columns this group is in — §12.2's
     *  side. `Qt::NoDockWidgetArea` while it is floating or before the window
     *  has docked it. */
    Qt::DockWidgetArea side() const;
    /** Move the whole group — the section and every tab in it — to @a area.
     *
     *  This is JAN-504's `<` and `>`, and it is now the **only** way a block
     *  changes column: the drag that used to do it went with
     *  `DockWidgetMovable`. @a area must be one of the two the dock allows;
     *  anything else, and a move to the side it is already on, is ignored.
     *
     *  A floating group is docked first. "Move this to the left" means the
     *  block, and a float is not in a column to be moved between. */
    void setSide(Qt::DockWidgetArea area);

    /** The group's own buttons. The GUI test drives the real ones through
     *  these — `findChildren` on a QDockWidget cannot tell the float button
     *  from the side button, and a test that clicks the wrong one proves
     *  nothing. */
    QToolButton *floatButton() const { return m_floatButton; }
    /** The `<` / `>` button. It reads the side it would take you to. */
    QToolButton *sideButton() const { return m_sideButton; }
    QWidget *titleBar() const { return m_titleBar; }

Q_SIGNALS:
    void floatingChanged(bool floating);
    void sideChanged(Qt::DockWidgetArea area);

protected:
    /** Watches the dock move, which is how a column change is seen. */
    bool eventFilter(QObject *watched, QEvent *e) override;

private:
    /** Point the side button at whichever column this group is *not* in, and
     *  say so. Driven by `QDockWidget::dockLocationChanged`, so a side that
     *  arrives from a restored layout rather than from the button still leaves
     *  the glyph telling the truth. */
    void applySideButton();
    /** Stand the tabs on the outer edge of whichever column the group is in. */
    void applyTabEdge();
    /** The window the dock is in — `addDockWidget()`'s owner. A `QDockWidget`
     *  that has been added to one is a child of it. */
    QMainWindow *window() const;
    /** The group's own tab strip, which `panelNames()` reads. */
    QTabBar *strip() const;

    QDockWidget *m_dock = nullptr;
    QWidget *m_floatHost = nullptr;
    QString m_name;
    QString m_word;            // §11.1's Title for this group
    QStringList m_specified;   // §11.1's Tabs for this group
    QWidget *m_titleBar = nullptr;
    QLabel *m_title = nullptr;
    QToolButton *m_sideButton = nullptr;
    QToolButton *m_floatButton = nullptr;
    FloatingPanel *m_float = nullptr;
};

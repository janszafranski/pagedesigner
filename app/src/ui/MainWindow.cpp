#include "MainWindow.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../app/Build.h"
#include "../app/DesktopTheme.h"
#include "../app/Options.h"
#include "../app/Session.h"
#include "../app/Versions.h"
#include "../doc/PagcFile.h"
#include "../text/FindReplace.h"
#include "../text/OpenType.h"
#include "../doc/PppImport.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "../pic/ImageStore.h"
#include "../pic/PictureLibrary.h"
#include "AppDialogs.h"
#include "AssetPanels.h"
#include "Dialogs.h"
#include <QColorDialog>
#include "../text/FontCatalogue.h"
#include "TextDialogs.h"
#include "TextEditor.h"
#include "TextFloatBar.h"
#include "TextPanels.h"
#include "../text/Placeholder.h"
#include "../text/SpellChecker.h"
#include "ContentPanels.h"
#include "ImagesPanel.h"
#include "LayersPanel.h"
#include "PreflightPanel.h"
#include "ColourDialogs.h"
#include "TemplateList.h"
#include "ThemeColours.h"
#include "ColourPanels.h"
#include "ObjectPanels.h"
#include "PagesPanel.h"
#include "Presenter.h"
#include "Render.h"
#include "Ruler.h"
#include "StoryEditor.h"
#include "StudioDock.h"
#include "ToolFlyout.h"
#include "TranslateDialog.h"
#include "../text/Translate.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QLineEdit>
#include <QLocale>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPdfDocument>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStatusBar>
#include <QShowEvent>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

using Doc::ObjectType;
using Doc::PageObject;

namespace {

constexpr int kMaxRecent = 10;

/** §9.11 control 6's four values, in the order the specification lists them —
 *  which is also the order the one button cycles through. */
QString verticalAlignName(Text::VerticalAlign align)
{
    switch (align) {
    case Text::VerticalAlign::Centre:
        return QStringLiteral("Centre");
    case Text::VerticalAlign::Bottom:
        return QStringLiteral("Bottom");
    case Text::VerticalAlign::Justify:
        return QStringLiteral("Justify");
    case Text::VerticalAlign::Top:
        break;
    }
    return QStringLiteral("Top");
}

Text::VerticalAlign nextVerticalAlign(Text::VerticalAlign align)
{
    switch (align) {
    case Text::VerticalAlign::Top:
        return Text::VerticalAlign::Centre;
    case Text::VerticalAlign::Centre:
        return Text::VerticalAlign::Bottom;
    case Text::VerticalAlign::Bottom:
        return Text::VerticalAlign::Justify;
    case Text::VerticalAlign::Justify:
        break;
    }
    return Text::VerticalAlign::Top;
}

/** The row the hint bar rides in: a toolbar that keeps the margins it is given.
 *
 *  `QToolBarLayout` sets its own contents margins from `PM_ToolBarItemMargin`
 *  plus `PM_ToolBarFrameWidth` and does it again on every `StyleChange`, so a
 *  margin set once at build time survives until the first theme change and then
 *  silently comes back. Measured on this bar: 26px of hint bar with the margins
 *  off, 42px with them on, against §2.2's 26 — View ▸ Appearance would have put
 *  16px back under Jan without anything in the window saying why.
 *
 *  Overriding the two metrics in `ModernStyle` does not reach it. With a
 *  stylesheet applied, `QStyleSheetStyle` answers both itself and never asks the
 *  base style — measured, the row stayed 42px — which is the same lesson
 *  `app.qss` records at `QToolBar` from the other direction. So the margins come
 *  off here, where the layout actually reads them. */
class HintBarRow : public QToolBar
{
public:
    using QToolBar::QToolBar;

protected:
    void changeEvent(QEvent *event) override
    {
        QToolBar::changeEvent(event);
        if (event->type() == QEvent::StyleChange && layout())
            layout()->setContentsMargins(0, 0, 0, 0);
    }
};

/** The Tools rail: a toolbar that stays `--region-tools` wide.
 *
 *  A fixed width set at build time does not hold. By the time the rail is in
 *  the window its minimum is back to 0 — only the maximum survives — so the
 *  rail is as wide as its size hint, and a restyle changes the hint: 34px in a
 *  window opened in a mode, 28px in one switched into it, which moved the whole
 *  left column six pixels on every Light/Dark toggle (JAN-1003 b). Re-stated on
 *  every StyleChange, for the reason `HintBarRow` above gives about margins. */
class ToolsRail : public QToolBar
{
public:
    ToolsRail(const QString &title, QWidget *parent)
        : QToolBar(title, parent)
    {
        pin();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QToolBar::changeEvent(event);
        if (event->type() == QEvent::StyleChange)
            pin();
    }

    void showEvent(QShowEvent *event) override
    {
        pin();
        QToolBar::showEvent(event);
    }

private:
    void pin() { setFixedWidth(Tokens::px(QStringLiteral("region-tools"), 34)); }
};

QString settingsRecentKey()
{
    return QStringLiteral("recentFiles");
}

/** The phase each parity section belongs to, so an action the window names but
 *  this phase does not implement can say when it arrives. The sections are the
 *  ones in docs/FEATURE-PARITY.md. */
QString phaseOfMenu(const QString &menuId, const QString &id)
{
    if (menuId == QLatin1String("text") || id.contains(QLatin1String("text-style"))
        || id.contains(QLatin1String("spell")) || id.contains(QLatin1String("story")))
        return QStringLiteral("P3");
    if (menuId == QLatin1String("table"))
        return QStringLiteral("P7");
    if (menuId == QLatin1String("arrange"))
        return QStringLiteral("P4");
    if (menuId == QLatin1String("format"))
        return QStringLiteral("P6");
    if (id.startsWith(QLatin1String("file.export")) || id.contains(QLatin1String("print"))
        || id.contains(QLatin1String("preflight")) || id.contains(QLatin1String("collect")))
        return QStringLiteral("P8");
    if (id.contains(QLatin1String("picture")) || id.contains(QLatin1String("qr-code"))
        || id.contains(QLatin1String("cutout")) || id.contains(QLatin1String("photo-filters")))
        return QStringLiteral("P5");
    if (id.contains(QLatin1String("master")) || id.contains(QLatin1String("layer"))
        || id.contains(QLatin1String("guide")) || id.contains(QLatin1String("grid"))
        || id.contains(QLatin1String("snap")))
        return QStringLiteral("P2");
    if (menuId == QLatin1String("help") || id.contains(QLatin1String("asset"))
        || id.contains(QLatin1String("template")) || id.contains(QLatin1String("startup")))
        return QStringLiteral("P9");
    return QStringLiteral("a later phase");
}

/** A real widget for a specified control. The control vocabulary is §1 of
 *  docs/UI-SPEC.md; this is the one place that turns a vocabulary token into a
 *  Qt widget, so every toolbar and every panel in the application is built out
 *  of the same set. */
QWidget *widgetForControl(const UiSpec::Control &c, QWidget *parent)
{
    const int fieldH = Tokens::px(QStringLiteral("field-h"), 22);

    const auto sized = [fieldH](QWidget *w, int width) {
        w->setFixedHeight(fieldH);
        if (width > 0)
            w->setFixedWidth(width);
        return w;
    };

    if (c.type == QLatin1String("sep")) {
        auto *line = new QFrame(parent);
        line->setFrameShape(QFrame::VLine);
        line->setFixedWidth(Tokens::px(QStringLiteral("sep"), 7));
        return line;
    }
    // What the control *does*, from data/control-hints.json, rather than what it
    // is called. Every branch below used to seat `c.label` — the hover hint for
    // Paper Size was the words "Paper Size", on the control labelled Paper Size
    // — and three of them seated nothing at all (JAN-726). Asked for once here,
    // so the gap report counts each control the window builds exactly once.
    const QString tip = Hints::tipFor(c.label);

    // The specification label this widget *is*, for the suite to read back off
    // the built window. An object name carries it too, but in four different
    // shapes across the four surfaces, and a row container holds the same name
    // as the control inside it — so the property is what the hint check keys
    // on, and `tagged` below puts it on whichever widget is returned.
    const auto tagged = [&c, &tip](QWidget *w) {
        Hints::seat(w, c.label, tip);
        return w;
    };

    if (c.type == QLatin1String("label")) {
        auto *l = new QLabel(c.label, parent);
        l->setForegroundRole(QPalette::Mid);
        // A readout is not interactive, and it is still worth saying what the
        // number it shows is counting.
        l->setToolTip(tip);
        return tagged(l);
    }
    if (c.type == QLatin1String("check")) {
        auto *w = new QCheckBox(c.label, parent);
        w->setToolTip(tip);
        return tagged(w);
    }
    if (c.type == QLatin1String("drop") || c.type == QLatin1String("combo")
        || c.type == QLatin1String("fontbox") || c.type == QLatin1String("stylebox")) {
        auto *w = new QComboBox(parent);
        w->setEditable(c.type != QLatin1String("drop"));
        w->setToolTip(tip);
        const int width = c.type == QLatin1String("fontbox")
            ? Tokens::px(QStringLiteral("field-w-font"), 160)
            : (c.type == QLatin1String("stylebox")
                   ? Tokens::px(QStringLiteral("field-w-style"), 140)
                   : Tokens::px(QStringLiteral("field-w-wide"), 110));
        return tagged(sized(w, width));
    }
    if (c.type == QLatin1String("spin") || c.type == QLatin1String("slide")) {
        auto *w = new QDoubleSpinBox(parent);
        w->setRange(-100000, 100000);
        w->setDecimals(2);
        w->setToolTip(tip);
        return tagged(sized(w, Tokens::px(QStringLiteral("field-w-num"), 72)));
    }
    if (c.type == QLatin1String("text")) {
        auto *w = new QLineEdit(parent);
        w->setPlaceholderText(c.label);
        // A placeholder is not a hint: it is the label, inside the field, and it
        // goes the moment anything is typed. Every `text` control in the window
        // — Find, Hex, Data Range, the QR code's Content — showed nothing at all
        // on hover, and showed less than nothing once it had a value.
        w->setToolTip(tip);
        return tagged(sized(w, Tokens::px(QStringLiteral("field-w-wide"), 110)));
    }
    if (c.type == QLatin1String("swatch")) {
        auto *w = new QToolButton(parent);
        w->setToolTip(tip);
        const int s = Tokens::px(QStringLiteral("swatch"), 22);
        w->setFixedSize(s, s);
        return tagged(w);
    }
    if (c.type == QLatin1String("tree")) {
        auto *w = new QTreeWidget(parent);
        w->setHeaderHidden(true);
        w->setMinimumHeight(80);
        w->setToolTip(tip);
        return tagged(w);
    }
    if (c.type == QLatin1String("grid") || c.type == QLatin1String("strip")
        || c.type == QLatin1String("gallery") || c.type == QLatin1String("sheet")) {
        auto *w = new QListWidget(parent);
        w->setViewMode(c.type == QLatin1String("strip") ? QListView::IconMode
                                                        : QListView::ListMode);
        w->setFlow(c.type == QLatin1String("strip") ? QListView::LeftToRight
                                                    : QListView::TopToBottom);
        w->setMinimumHeight(c.type == QLatin1String("strip") ? 72 : 80);
        w->setToolTip(tip);
        return tagged(w);
    }

    // btn, tgl, split, radio, seg, anchor, curve, compound — all a button or a
    // run of them. A button is the honest default: it is what the user clicks.
    auto *w = new QToolButton(parent);
    w->setToolTip(tip);
    w->setCheckable(c.type == QLatin1String("tgl") || c.type == QLatin1String("radio"));
    const int btn = Tokens::px(QStringLiteral("btn"), 26);
    w->setFixedSize(btn, btn);
    if (!c.icon.isEmpty()) {
        const QIcon icon = Icons::icon(c.icon);
        if (!icon.isNull()) {
            w->setIcon(icon);
            w->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                 Tokens::px(QStringLiteral("icon"), 16)));
            return tagged(w);
        }
    }
    // No icon in the set: show the label's initial rather than an empty square.
    w->setText(c.label.left(1));
    return tagged(w);
}

/** The dock group @a w sits in, or null.
 *
 *  An *ancestor* walk and not `parentWidget()`: a Studio tab strip is a
 *  grandchild of its dock now — it hangs inside the `#dockGroup` wrapper that
 *  JAN-270's hairline is drawn on — and a floating panel has no dock ancestor
 *  at all, which is the right answer rather than a miss. */
QDockWidget *dockHolding(QWidget *w)
{
    for (QWidget *p = w; p; p = p->parentWidget()) {
        if (auto *dock = qobject_cast<QDockWidget *>(p))
            return dock;
    }
    return nullptr;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("MainWindow"));
    // Glass (JAN-1129). A window can only be made see-through before its
    // native window exists, and everything below can create it, so this is the
    // first thing the window does. Only when glass is wanted, on a Wayland
    // desktop, and the run is not photographing (App::Glass::whyNotSeeThrough);
    // with glass off the window is built exactly as it was. Being see-through
    // is not wearing glass: until the desktop says it is frosting this window
    // every surface is painted solid, so the window looks as it does today.
    if (App::Glass::windowMaySeeThrough()) {
        setAttribute(Qt::WA_TranslucentBackground);
        // And its pop-ups, each before its own window exists (JAN-1152).
        App::Glass::installPopupGlass();
    }
    // Whether the desktop frosts this window is asked even when glass is off
    // and the window is solid (JAN-1132): it is what the Glass switch needs to
    // know to be greyed out where glass cannot work, before anyone ticks it.
    // Asking changes nothing on the screen; a solid window stays solid.
    if (App::Glass::whyUnavailable().isEmpty()) {
        m_frost = new App::Glass::FrostWatch(this);
        connect(m_frost, &App::Glass::FrostWatch::frostedChanged, this, [this] { applyGlass(); });
        connect(m_frost, &App::Glass::FrostWatch::settled, this, [this] {
            refreshGlassSwitch();
            rememberFrost();
        });
        // The window wears last run's answer from its first frame, and the
        // desktop's answer, once it is on the screen to be asked about, puts
        // it right (JAN-1152). So glass is in the stylesheet before the first
        // show, and nothing is restyled a quarter of a second in.
        if (testAttribute(Qt::WA_TranslucentBackground)) {
            const QSettings settings;
            m_frost->presume(settings.value(QStringLiteral("glass/desktopFrosts")).toBool(),
                             settings.value(QStringLiteral("glass/desktopFrostsPopups")).toBool(),
                             settings.value(QStringLiteral("glass/popupFloor"), 1.0).toDouble());
            // And the stylesheet says glass before any widget below exists.
            // Restyling a built window is what cost the time: 3.0 s on Jan's
            // machine with the window on the screen, 1.6 s before its first
            // show. Polished once, in glass, it costs nothing extra.
            if (m_frost->frosted() && App::Glass::wanted()
                && (!Tokens::glass() || Tokens::glassPopups() != m_frost->popups())) {
                Tokens::setGlass(true);
                Tokens::setGlassPopups(m_frost->popups());
                DesktopTheme::restyle();
            }
        }
    }
    if (testAttribute(Qt::WA_TranslucentBackground)) {
        // What the frost has behind it decides how solid the sheet is
        // (JAN-1131): the wallpaper, as the desktop finishes its frost.
        QString configHome = qEnvironmentVariable("XDG_CONFIG_HOME");
        if (configHome.isEmpty() && !QDir::homePath().isEmpty())
            configHome = QDir::home().filePath(QStringLiteral(".config"));
        m_backdrop = new App::Glass::BackdropWatch(this, configHome);
        connect(m_frost, &App::Glass::FrostWatch::finishRead, this,
                [this] { m_backdrop->setFinish(m_frost->finish()); });
        connect(m_backdrop, &App::Glass::BackdropWatch::changed, this, [this] { repaintGlass(); });
    }
    setMinimumSize(Tokens::px(QStringLiteral("window-min-w"), 960),
                   Tokens::px(QStringLiteral("window-min-h"), 640));

    buildCanvasArea();
    buildMenus();
    buildToolbars();
    buildContextToolbar();
    buildToolsRail();
    buildStudio();
    buildStatusBar();
    // §11.1 group 4's three browsers are built by buildStudio() with the other
    // eighteen panels; only their wiring waits until here, because it reaches
    // for actions and dialogs the menus above have just created (JAN-509).
    wireAssetPanels();

    connectActions();
    markUnimplemented();
    // After both, because a control's tooltip is only a lie once its wiring
    // has made it live and `markUnimplemented()` has had its say.
    tidyToolbarTooltips();
    // And after everything that can make an action checkable, which is every
    // builder above: this reads the finished set rather than each site's own
    // intention, so a tenth place that makes one checkable cannot miss it.
    keepCheckedIconsOffTheMenus();

    // The arrangement "Default" restores, taken before anything can have been
    // dragged: a built-in layout is a preset and not a stored blob
    // (app/src/app/Session.h).
    m_defaultState = saveState();
    m_workspaceLayout = App::Session::currentLayout();

    adopt(ThemeColours::blankPublication(this));
    setTool(QStringLiteral("pointer"));
    refreshTitle();
    rebuildRecentMenu();
    applyPreferences();
}

MainWindow::~MainWindow()
{
    // The publication, the undo stack and the canvas are children, so ~QObject
    // destroys them — and that runs *after* this body and after every member
    // of this class is already gone. QUndoStack emits indexChanged() as it is
    // cleared, which would reach refreshEditActions() and have it read an
    // m_actions that no longer exists. So the connections go first.
    for (QObject *child : findChildren<QObject *>())
        child->disconnect(this);
    if (m_glassActive) {
        App::Glass::setPainting(false);
        App::Glass::setPopupsPainting(false);
        Tokens::setGlass(false);
        Tokens::setGlassPopups(false);
    }
    // What Edit in PAINTcanvas wrote out goes with the window. The bytes are
    // in the publication either way, so there is nothing here to keep.
    if (!m_pictureEditDir.isEmpty())
        QDir(m_pictureEditDir).removeRecursively();
}

// ------------------------------------------------------------------ actions

QAction *MainWindow::action(const QString &id) const
{
    return m_actions.value(id);
}

QStringList MainWindow::actionIds() const
{
    QStringList out = m_actions.keys();
    out.sort();
    return out;
}

QAction *MainWindow::makeAction(const QString &id, const QString &label,
                                const QString &shortcut, const QString &icon)
{
    auto *a = new QAction(label, this);
    a->setObjectName(id);
    if (!shortcut.isEmpty())
        a->setShortcut(QKeySequence(shortcut));
    if (!icon.isEmpty()) {
        const QIcon loaded = Icons::icon(icon);
        if (!loaded.isNull())
            a->setIcon(loaded);
    }
    m_actions.insert(id, a);
    return a;
}

QString MainWindow::phaseFor(const QString &id) const
{
    return phaseOfMenu(id.section(QLatin1Char('.'), 0, 0), id);
}

QAction *MainWindow::actionForControl(const QString &label) const
{
    // The three toolbars and the menus are two views of one set of commands.
    // The specification names a toolbar control by its label and a menu item
    // by its id, so this table is where the two vocabularies meet — and it is
    // a table rather than a convention because "Publish PDF" is
    // `file.export.pdf` and no rule would guess that.
    static const QHash<QString, QString> byLabel = {
        {QStringLiteral("New"), QStringLiteral("file.new")},
        {QStringLiteral("Open"), QStringLiteral("file.open")},
        {QStringLiteral("Save"), QStringLiteral("file.save")},
        {QStringLiteral("Publication Setup"), QStringLiteral("file.publication-setup")},
        {QStringLiteral("Preflight Check"), QStringLiteral("file.preflight-check")},
        {QStringLiteral("Print/PDF Preview"), QStringLiteral("file.print-pdf-preview")},
        {QStringLiteral("Print"), QStringLiteral("file.print")},
        {QStringLiteral("Publish PDF"), QStringLiteral("file.export.pdf")},
        // §6.1's Publications toolbar. Close Publication is File ▸ Close
        // under the name the bar gives it, because on a bar about
        // publications "Close" alone could be read as closing the window.
        {QStringLiteral("Close Publication"), QStringLiteral("file.close")},
        {QStringLiteral("Properties"), QStringLiteral("file.properties")},
        {QStringLiteral("BookPlus"), QStringLiteral("tools.bookplus")},
        {QStringLiteral("Cut"), QStringLiteral("edit.cut")},
        {QStringLiteral("Copy"), QStringLiteral("edit.copy")},
        {QStringLiteral("Paste"), QStringLiteral("edit.paste")},
        {QStringLiteral("Undo"), QStringLiteral("edit.undo")},
        {QStringLiteral("Redo"), QStringLiteral("edit.redo")},
        {QStringLiteral("Zoom Out"), QStringLiteral("view.zoom-out")},
        {QStringLiteral("Zoom In"), QStringLiteral("view.zoom-in")},
        {QStringLiteral("Fit Page"), QStringLiteral("view.fit-page")},
        {QStringLiteral("Clean Design"), QStringLiteral("view.clean-design")},
        {QStringLiteral("Studio"), QStringLiteral("view.studio")},
        {QStringLiteral("Filter Effects"), QStringLiteral("format.filter-effects")},
        // Text ▸ Text Wrap… and not `format.text-wrap`, which is not an id
        // this window has — so §5's Text Wrap button had been disabled since
        // `P3` with nothing saying why (found by section M's audit).
        {QStringLiteral("Text Wrap"), QStringLiteral("text.text-wrap")},
        {QStringLiteral("Format Painter"), QStringLiteral("format.format-painter")},
        {QStringLiteral("Bring to Front"), QStringLiteral("arrange.bring-to-front")},
        {QStringLiteral("Forward One"), QStringLiteral("arrange.forward-one")},
        {QStringLiteral("Back One"), QStringLiteral("arrange.back-one")},
        {QStringLiteral("Send to Back"), QStringLiteral("arrange.send-to-back")},
        {QStringLiteral("Group"), QStringLiteral("arrange.group")},
        {QStringLiteral("Ungroup"), QStringLiteral("arrange.ungroup")},
        {QStringLiteral("Lock Object"), QStringLiteral("arrange.lock-object")},
        // The two split buttons take the first item of what they drop down,
        // which is what clicking the button itself means (§6).
        {QStringLiteral("Align Objects"), QStringLiteral("arrange.align-and-distribute")},
        {QStringLiteral("Join Outlines"), QStringLiteral("arrange.join-outlines.add")},
        {QStringLiteral("Rotate Left"), QStringLiteral("arrange.rotate-left")},
        {QStringLiteral("Rotate Right"), QStringLiteral("arrange.rotate-right")},
        {QStringLiteral("Flip Horizontal"), QStringLiteral("arrange.flip-horizontal")},
        {QStringLiteral("Flip Vertical"), QStringLiteral("arrange.flip-vertical")},
    };
    const QString id = byLabel.value(label);
    return id.isEmpty() ? nullptr : m_actions.value(id);
}

// ------------------------------------------------------------------- menus

void MainWindow::buildMenus()
{
    menuBar()->setFixedHeight(Tokens::px(QStringLiteral("region-menubar"), 24));

    // Recursive, because the specification nests submenus to two levels and
    // writing them out would be the hard-coding this whole design avoids.
    std::function<void(QMenu *, const QVector<UiSpec::MenuItem> &, const QString &)> fill;
    fill = [&](QMenu *menu, const QVector<UiSpec::MenuItem> &items, const QString &prefix) {
        for (const UiSpec::MenuItem &item : items) {
            if (item.kind == QLatin1String("sep")) {
                menu->addSeparator();
                continue;
            }
            const QString id = prefix + QLatin1Char('.') + item.id;
            if (item.kind == QLatin1String("submenu")) {
                QMenu *sub = menu->addMenu(item.label);
                sub->setObjectName(id);
                Hints::showOnHover(sub);
                sub->menuAction()->setToolTip(Hints::forMenu(id, item.label));
                // A submenu is addressable too: `file.open-recent` is filled
                // in at run time, and the test that proves the window covers
                // the specification asks for every id, submenus included.
                m_actions.insert(id, sub->menuAction());
                fill(sub, item.items, id);
                if (item.items.isEmpty()) {
                    // No items and nothing filling them in: an empty menu that
                    // cannot be opened says so more clearly than one that
                    // opens on nothing.
                    sub->setEnabled(false);
                }
                continue;
            }
            QAction *a = makeAction(id, item.label, item.shortcut, QString());
            a->setToolTip(Hints::forMenu(id, item.label));
            menu->addAction(a);
        }
    };

    for (const UiSpec::Menu &m : UiSpec::menus()) {
        QMenu *menu = menuBar()->addMenu(m.label);
        menu->setObjectName(m.id);
        // JAN-724. Without this line none of the hints set below can appear:
        // QMenu::toolTipsVisible() is false by default, and with it false
        // QMenu::event() throws a ToolTip event away without so much as
        // reading the action under the pointer. So every one of §3's 330 items
        // could carry the right sentence and a person hovering one would still
        // see nothing — which is the state this window shipped in, and the
        // reason the guardrail asserts the menu as well as the action.
        Hints::showOnHover(menu);
        fill(menu, m.items, m.id);
        // View ▸ Appearance is not in the specification and should not be: the
        // specification is PagePlus X8's menu tree, and PagePlus X8 had no
        // opinion about a Wayland compositor's wallpaper. It is appended here,
        // at the foot of View, where the rest of the suite keeps it.
        if (m.id == QLatin1String("view")) {
            menu->addSeparator();
            QMenu *appearance = DesktopTheme::appearanceMenu(menu);
            menu->addMenu(appearance);
            appearance->setObjectName(QStringLiteral("view.appearance"));
            m_actions.insert(QStringLiteral("view.appearance"),
                             appearance->menuAction());
            // The kit builds this one, and the kit is a verbatim copy shared
            // with the rest of the collection — so the hints go on from here
            // rather than into it. It already sets its own on *Follow desktop*,
            // which says what following has resolved to and is refreshed as
            // that changes; Light and Dark had none. Only the empty ones are
            // filled, so nothing the kit says is overwritten.
            appearance->menuAction()->setToolTip(
                    Hints::forMenu(QStringLiteral("view.appearance"),
                                   appearance->title()));
            const QList<QAction *> modes = appearance->actions();
            for (QAction *mode : modes) {
                if (!mode->toolTip().isEmpty() && mode->toolTip() != mode->text())
                    continue;
                mode->setToolTip(Hints::forMenu(QStringLiteral("view.appearance.")
                                                        + mode->text().toLower(),
                                                mode->text()));
            }
            // The Glass switch (JAN-1132), beside the scheme and not one of
            // its choices: light and dark glass follow whichever scheme is in
            // force. Added here rather than in the kit for the same reason as
            // the hints above. The line under it says why it is greyed out, or
            // that it takes effect at the next start; hidden when it has
            // nothing to say.
            appearance->addSeparator();
            m_glassSwitch = appearance->addAction(QStringLiteral("Glass"));
            m_glassSwitch->setObjectName(QStringLiteral("view.appearance.glass"));
            m_glassSwitch->setCheckable(true);
            m_glassSwitch->setToolTip(
                    Hints::forMenu(QStringLiteral("view.appearance.glass"),
                                   m_glassSwitch->text()));
            connect(m_glassSwitch, &QAction::triggered, this,
                    [this](bool on) { setGlassWanted(on); });
            m_glassNote = appearance->addAction(QString());
            m_glassNote->setObjectName(QStringLiteral("view.appearance.glass-note"));
            m_glassNote->setEnabled(false);
            m_glassNote->setToolTip(QStringLiteral(
                    "Why Glass cannot be switched on here, or when it takes effect"));
            connect(appearance, &QMenu::aboutToShow, this, [this] { refreshGlassSwitch(); });
            refreshGlassSwitch();
        }
        // Tools ▸ Update Contents and Index is not in the specification either,
        // and for the same reason: PagePlus X8 had no command of this name, so
        // writing one into X8's menu tree would be putting words in its mouth.
        // It is here because the Python PAGEdesigner's Insert ▸ Update Table of
        // Contents is a thing Jan has today (JAN-252's condition), and because
        // `Preflight.cpp`'s "text.generated-stale" fix tells the reader to run
        // exactly this item. Appended at the foot of Tools, the View ▸
        // Appearance way.
        if (m.id == QLatin1String("tools")) {
            menu->addSeparator();
            QAction *update = makeAction(QStringLiteral("tools.update-contents-and-index"),
                                         QStringLiteral("Update Contents and Index"),
                                         QString(), QString());
            update->setToolTip(Hints::forMenu(update->objectName(), update->text()));
            menu->addAction(update);
        }
    }

    // The appearance toggle, at the far end of the bar (JAN-461). A corner
    // widget rather than an item after a stretch, because a menu bar has no
    // stretch to put one after: `setCornerWidget` is the only way Qt gives you
    // the right-hand end of this bar, and it is the end Jan asked for.
    //
    // Set once. `buildMenus` runs again whenever the menus are rebuilt, and a
    // second toggle would be a second button each time — so the existing one is
    // kept rather than replaced. It is the same control either way.
    //
    // Create with AI sits just before it (JAN-994): Jan asked for "an AI icon
    // on the menubar on the right", and the corner holds one widget, so the
    // two share a row in it. The toggle stays the last thing on the bar.
    if (!menuBar()->cornerWidget(Qt::TopRightCorner)) {
        auto *corner = new QWidget(menuBar());
        corner->setObjectName(QStringLiteral("menuBarCorner"));
        auto *row = new QHBoxLayout(corner);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(2);
        auto *ai = new QToolButton(corner);
        ai->setObjectName(QStringLiteral("createWithAi"));
        ai->setAutoRaise(true);
        ai->setFocusPolicy(Qt::NoFocus);
        ai->setCursor(Qt::PointingHandCursor);
        ai->setToolButtonStyle(Qt::ToolButtonIconOnly);
        ai->setIcon(Icons::icon(QStringLiteral("act-create-with-ai")));
        const int icon = Tokens::px(QStringLiteral("icon"), 16);
        ai->setIconSize(QSize(icon, icon));
        ai->setAccessibleName(QStringLiteral("Create with AI"));
        Hints::seat(ai, QStringLiteral("Create with AI"),
                    QStringLiteral("Create with AI lays out a page from your description, "
                                   "using the AI chosen in Tools ▸ Options ▸ AI. Every frame "
                                   "it makes stays editable."));
        connect(ai, &QToolButton::clicked, this, &MainWindow::createWithAi);
        row->addWidget(ai);
        row->addWidget(DesktopTheme::appearanceToggle(corner));
        menuBar()->setCornerWidget(corner, Qt::TopRightCorner);
    }

    // Last, and after every menu exists: the bar has to be re-stated once the
    // style has finished polishing it. See `DesktopTheme::applyToMenuBar` —
    // Jan's `darkly` pins its own palette onto the bar `QMainWindow` builds,
    // and that is a thing to keep rather than a thing to set.
    DesktopTheme::applyToMenuBar(menuBar());
}

// ---------------------------------------------------------------- toolbars

void MainWindow::buildToolbars()
{
    const int h = Tokens::px(QStringLiteral("region-toolbar"), 32);
    const int icon = Tokens::px(QStringLiteral("icon"), 16);

    // `phaseKey` is what an unimplemented control's tooltip is dated from:
    // the Attributes bar is colour and effects (section H, P6), the Arrange
    // bar is objects (section I, P4), and the Standard bar is mixed enough
    // that each control is dated from its own label.
    const auto build = [&](const QString &name, const QString &title,
                           const QString &phaseKey,
                           const QVector<UiSpec::Control> &controls) {
        auto *bar = new QToolBar(title, this);
        bar->setObjectName(name);
        bar->setMovable(false);
        bar->setFixedHeight(h);
        bar->setIconSize(QSize(icon, icon));
        for (const UiSpec::Control &c : controls) {
            if (c.separator) {
                bar->addSeparator();
                continue;
            }
            auto *w = widgetForControl(c, bar);
            w->setObjectName(name + QLatin1Char(':') + c.label);
            // The shortcut after the sentence, not instead of it. This read
            // "Save (Ctrl+S)" — the name of the control the pointer is on, and
            // a key you could have read off the menu.
            if (!c.shortcut.isEmpty())
                w->setToolTip(QStringLiteral("%1 (%2)")
                                  .arg(Hints::tipFor(c.label), c.shortcut));

            // A toolbar button that is the same command as a menu item takes
            // that item's QAction rather than a second connection, so the
            // button follows the menu's enabled state and its tooltip for free
            // — including the "— P7" an unimplemented command carries.
            auto *button = qobject_cast<QToolButton *>(w);
            QAction *a = actionForControl(c.label);
            if (a && button) {
                // The menu's actions carry no icon of their own — a menu shows
                // words. Give it this control's before adopting it, or the
                // button comes out blank.
                if (a->icon().isNull() && !c.icon.isEmpty())
                    a->setIcon(Icons::icon(c.icon));
                // And this control's hint, on the action, before it is adopted.
                // `setDefaultAction` takes the action's tooltip and keeps it in
                // step with it — so a tooltip set on the *button* afterwards is
                // undone the next time the action's enabled state changes, and
                // a QAction with no tooltip of its own reports its text. That
                // is why these 25 — Save, Undo, Group, Bring to Front, every
                // toolbar button that is also a menu command — still showed
                // nothing but their own name after every branch of
                // `widgetForControl` had been fixed (JAN-726).
                a->setToolTip(Hints::tipFor(c.label));
                button->setDefaultAction(a);
                button->setFixedSize(Tokens::px(QStringLiteral("btn"), 26),
                                     Tokens::px(QStringLiteral("btn"), 26));
                // A control whose command is a *submenu* — View ▸ Studio is
                // one — drops that menu down rather than triggering an action
                // nothing listens to. `setDefaultAction()` has already adopted
                // the action's menu; calling `setMenu()` with the same menu
                // adds its action a second time and clears the default action
                // on the way, which is how this button came to follow nothing
                // at all.
                if (a->menu())
                    button->setPopupMode(QToolButton::InstantPopup);
            } else {
                // A control this phase has nothing behind is shown and
                // disabled, with the phase that brings it — the same rule the
                // menus follow. A live-looking control that does nothing is
                // worse than one that says it is not ready.
                w->setEnabled(false);
                w->setToolTip(Hints::tipFor(
                        c.label,
                        {phaseFor(phaseKey.isEmpty()
                                          ? c.label.toLower()
                                          : phaseKey + QLatin1Char('.') + c.label.toLower())}));
            }
            bar->addWidget(w);
        }
        return bar;
    };

    // §4.1's default set rather than all twenty-two of §4's controls: the
    // eight left off are each a command on a menu, with its shortcut, and
    // `specgen` fails the build if one of them is not (JAN-476).
    m_standardBar = build(QStringLiteral("standardToolbar"), QStringLiteral("Standard"),
                          QString(), UiSpec::standardToolbarDefault());
    addToolBar(Qt::TopToolBarArea, m_standardBar);
    addToolBarBreak(Qt::TopToolBarArea);

    // The specification puts Attributes and Arrange on one row, Attributes
    // left and Arrange right (§2's note on the region table).
    m_attributesBar = build(QStringLiteral("attributesToolbar"), QStringLiteral("Attributes"),
                            QStringLiteral("format"), UiSpec::attributesToolbar());
    addToolBar(Qt::TopToolBarArea, m_attributesBar);
    m_arrangeBar = build(QStringLiteral("arrangeToolbar"), QStringLiteral("Arrange"),
                         QStringLiteral("arrange"), UiSpec::arrangeToolbar());
    addToolBar(Qt::TopToolBarArea, m_arrangeBar);

    // And that row is **off by default** (§5, §6, JAN-476). Every control on
    // both bars is about a selected object — all thirteen of Arrange's are
    // disabled with nothing selected — and a selected object brings the
    // context toolbar, which carries the same commands for the type that is
    // selected. The bars are built and hidden rather than skipped, so View ▸
    // Toolbars is a way back to them and not a menu of three dead ticks.
    m_attributesBar->hide();
    m_arrangeBar->hide();

    // §6.1's Publications toolbar: the fourth of §3's five, on a row of its
    // own and **hidden by default**. A person with one publication open has
    // nothing to switch between, which is why it is not on until asked for.
    addToolBarBreak(Qt::TopToolBarArea);
    m_publicationsBar =
        build(QStringLiteral("publicationsToolbar"), QStringLiteral("Publications"),
              QStringLiteral("window"), UiSpec::publicationsToolbar());
    addToolBar(Qt::TopToolBarArea, m_publicationsBar);
    m_publicationsBar->hide();
    wirePublicationsToolbar();
}

void MainWindow::wirePublicationsToolbar()
{
    if (!m_publicationsBar)
        return;
    const auto find = [this](const char *label) {
        return m_publicationsBar->findChild<QWidget *>(
            QStringLiteral("publicationsToolbar:%1").arg(QLatin1String(label)));
    };

    if (auto *chooser = qobject_cast<QComboBox *>(find("Publication"))) {
        chooser->setEnabled(true);
        chooser->setFixedWidth(Tokens::px(QStringLiteral("field-w-font"), 160));
        connect(chooser, &QComboBox::activated, this, [this, chooser](int index) {
            const QList<MainWindow *> windows = openWindows();
            MainWindow *wanted = windows.value(index);
            if (!wanted || wanted == this)
                return;
            wanted->raise();
            wanted->activateWindow();
        });
    }

    // Previous and Next step through the same list the drop-down shows, so
    // the three controls cannot disagree about what order the publications
    // are in.
    const auto step = [this](int by) {
        const QList<MainWindow *> windows = openWindows();
        const int at = windows.indexOf(this);
        if (at < 0 || windows.size() < 2)
            return;
        MainWindow *wanted = windows.at((at + by + windows.size()) % windows.size());
        wanted->raise();
        wanted->activateWindow();
    };
    if (auto *previous = qobject_cast<QToolButton *>(find("Previous Publication"))) {
        connect(previous, &QToolButton::clicked, this, [step] { step(-1); });
    }
    if (auto *next = qobject_cast<QToolButton *>(find("Next Publication"))) {
        connect(next, &QToolButton::clicked, this, [step] { step(1); });
    }
    // Close, Properties and BookPlus are the File and Tools menus' own
    // commands; `build()` has already given them those actions by label, so
    // there is nothing to connect and nothing that can disagree.
    refreshPublicationsToolbar();
}

void MainWindow::refreshPublicationsToolbar()
{
    if (!m_publicationsBar)
        return;
    const QList<MainWindow *> windows = openWindows();
    const auto find = [this](const char *label) {
        return m_publicationsBar->findChild<QWidget *>(
            QStringLiteral("publicationsToolbar:%1").arg(QLatin1String(label)));
    };
    if (auto *chooser = qobject_cast<QComboBox *>(find("Publication"))) {
        const QSignalBlocker block(chooser);
        chooser->clear();
        // The document, not the window title: the title ends in the
        // application name, and a chooser whose every row ends in the same
        // fourteen words hides the one part that differs (JAN-474).
        for (MainWindow *window : windows)
            chooser->addItem(window->documentLabel());
        chooser->setCurrentIndex(windows.indexOf(this));
    }
    // Disabled with one publication open, which is the honest state of a
    // toolbar about a set of one and better than two buttons that do nothing.
    const bool several = windows.size() > 1;
    for (const char *label : {"Previous Publication", "Next Publication"}) {
        if (QWidget *w = find(label))
            w->setEnabled(several);
    }
}

void MainWindow::buildContextToolbar()
{
    addToolBarBreak(Qt::TopToolBarArea);
    m_contextBar = new QToolBar(QStringLiteral("Context"), this);
    m_contextBar->setObjectName(QStringLiteral("contextToolbar"));
    m_contextBar->setMovable(false);
    m_contextBar->setFixedHeight(Tokens::px(QStringLiteral("region-context"), 32));
    m_contextBar->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                    Tokens::px(QStringLiteral("icon"), 16)));
    // Not closeable from its own handle: it is the primary control surface
    // (§2), and what shows or hides it is the selection (§8.1) or View ▸
    // Toolbars ▸ Context, neither of which is the bar's own context menu.
    m_contextBar->toggleViewAction()->setEnabled(false);
    addToolBar(Qt::TopToolBarArea, m_contextBar);
}

void MainWindow::refreshContextToolbar()
{
    if (!m_contextBar)
        return;
    m_contextBar->clear();

    // §8.1's rule, JAN-476: the row is hidden while the bar it would show is
    // §9.1's — the publication's own controls, which are not what the window
    // is about with nothing selected. It is built either way, because View ▸
    // Toolbars ▸ Context is the way back to it and a bar that was empty until
    // the next selection change would be a worse answer than none. Once that
    // tick has been touched, `m_contextBarFollowsSelection` is false and the
    // bar stays where the person put it.
    //
    // Not in the middle of a gesture, though. The row appearing pushes the
    // canvas down by its height, so pressing on an unselected object and
    // dragging it moved the page 32 px under the pointer the moment the press
    // selected it, and the object landed that far from the hand (JAN-1055).
    // So while a button is down the row stays as it is, and the release
    // settles it.
    const auto followSelection = [this](const QString &rowId) {
        if (!m_contextBarFollowsSelection)
            return;
        const bool show = rowId != QLatin1String("pages-nothing-selected");
        if (show != m_contextBar->isVisible() && m_canvas && m_canvas->isPointerDown()) {
            m_contextBarDeferred = true;
            return;
        }
        m_contextBar->setVisible(show);
    };

    QString id = m_tool;
    // The fourteen picture-frame members and the 24 Smart Shapes are one tool
    // each, so the rail's member id resolves to the slot's bar rather than to
    // a row that does not exist.
    if (Pic::frameShape(id))
        id = QStringLiteral("picture-frame");
    // Rectangle Select and Ellipse Select are the Lasso with a box or an
    // ellipse instead of a loop, the Polygonal Lasso one with straight sides,
    // and their controls are §9.4's (JAN-1047, JAN-1059, JAN-1060).
    if (id == QLatin1String("rectangle-select") || id == QLatin1String("ellipse-select")
        || id == QLatin1String("polygonal-lasso"))
        id = QStringLiteral("lasso");
    // §8.1 rule 4's "with the generic object run (§9.2) appended".
    bool appendGeneric = false;
    bool strokeAndFill = false;

    // §9.34: Instant 3D replaces whatever bar was there while it is on, which
    // is what the specification says of it — "shown while the Attributes
    // toolbar's Instant 3D toggle is on".
    if (isInstant3DOn() && m_tool == QLatin1String("pointer")
        && !(m_canvas && m_canvas->isEditingText())) {
        id = QStringLiteral("instant-3d");
        const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(id);
        if (row) {
            for (const UiSpec::Control &c : row->controls) {
                if (c.separator) {
                    m_contextBar->addSeparator();
                    continue;
                }
                QWidget *w = widgetForControl(c, m_contextBar);
                w->setObjectName(QStringLiteral("context:%1").arg(c.label));
                const bool wired = wireContextControl(row->id, c.label, w);
                noteContextControl(row->id, c.label, wired);
                if (!wired)
                    w->setEnabled(false);
                m_contextBar->addWidget(w);
            }
            m_contextBar->setWindowTitle(row->title);
            followSelection(row->id);
            return;
        }
    }

    // The Connection Point tool's own bar (§9.31): the tool's, because adding
    // a point is a gesture with the tool rather than a property of what is
    // selected.
    if (m_tool == QLatin1String("connection-point"))
        id = QStringLiteral("connection-point");

    // §8's rule: a sub-selection wins over the tool. A caret in a story is a
    // sub-selection, so the Text bar replaces whatever the tool would have
    // shown — including the Artistic Text bar, which §9.9 says the Text bar
    // replaces "once there is a caret in the text".
    if (m_canvas && m_canvas->isEditingText()) {
        id = QStringLiteral("text-caret-or-range-in-text");
    } else if (m_tool == QLatin1String("pointer")) {
        // §9's pointer rows are per selection state: nothing selected is the
        // publication's own bar, one object and several have their own. On a
        // master page the nothing-selected bar is §9.35's instead.
        const int selected = m_canvas ? m_canvas->selection().size() : 0;
        if (selected == 0) {
            id = m_publication && m_publication->isEditingMaster()
                ? QStringLiteral("master-page-nothing-selected-editing-a-master")
                : QStringLiteral("pages-nothing-selected");
        } else if (m_canvas && !m_canvas->nodeEditTarget().isEmpty()
                   && !m_canvas->nodeSelection().isEmpty()) {
            // §8's rule again: a selected node is a sub-selection, and it
            // brings the Curve bar — the bar that stands in for a Node tool
            // (§9.25, decision §16.4).
            id = QStringLiteral("curve-a-node-or-segment-selected");
        } else if (m_publication && m_canvas && isWholeGroupSelected()) {
            // §9.33 replaces §9.2 when the selection *is* a group, and §9.40
            // replaces §9.33 when that group is a picture grid.
            id = m_publication->pictureGrid(
                     m_publication->outermostGroup(m_canvas->selection().first()))
                ? QStringLiteral("picture-grid")
                : QStringLiteral("group");
        } else if (selected == 1) {
            // §8.1's fourth rule: the bar for the selected object's own type.
            // A picture frame with nothing in it is §9.16's bar and one with a
            // picture in it is §9.17's — which is X9's own behaviour, and the
            // reason an empty frame does not need a type of its own.
            const Doc::PageObject *one = m_publication->object(m_canvas->selection().first());
            if (one && one->type == Doc::ObjectType::QrCode)
                id = QStringLiteral("qr-code");
            // §8's rule again: a selected cell is a sub-selection, and it
            // brings §9.13's Table bar — which §9.13 says is "shown for a
            // selected table *and* for a cell selection within one". A
            // calendar's cells take the same bar on top of §9.15's, so the
            // cell selection wins while there is one (parity F).
            else if (one && one->hasTable() && m_canvas->hasCellSelection())
                id = QStringLiteral("table");
            else if (one && one->type == Doc::ObjectType::Table)
                id = QStringLiteral("table");
            else if (one && one->type == Doc::ObjectType::Calendar)
                id = QStringLiteral("calendar");
            else if (one && one->type == Doc::ObjectType::Chart)
                id = QStringLiteral("chart");
            else if (one && one->type == Doc::ObjectType::Connector)
                id = QStringLiteral("connector");
            else if (one && one->isEmptyPictureFrame())
                id = QStringLiteral("picture-frame");
            else if (one
                     && (one->type == Doc::ObjectType::Picture
                         || one->type == Doc::ObjectType::Pdf))
                id = QStringLiteral("picture");
            // §9.10, the other half of its own intro: the row is for "the
            // three path-text tools *and* for a text object with a path
            // applied". The three tools are not on the rail, so the applied
            // path is the only thing that can bring the row up — and the path
            // is the object's own property, which makes this a selection
            // state like the six above it. With a caret in the text §9.12's
            // bar wins, which the isEditingText() test has already settled.
            //
            // Text bent by §9.9's Curve slider stays on §9.9: it is still a
            // headline with a look, and the slider that bent it is on that bar.
            else if (one && Doc::isTextual(one->type) && one->path.isOn()
                     && one->path.kind != Text::PathKind::Arc)
                id = QStringLiteral("path-text");
            // JAN-1034. The two text types' own bars, with §9.2 appended
            // below — so a selected headline has its font, size and colour on
            // the bar without being double-clicked into first.
            else if (one && one->type == Doc::ObjectType::ArtisticText) {
                id = QStringLiteral("artistic-text");
                appendGeneric = true;
            } else if (one && one->type == Doc::ObjectType::TextFrame) {
                id = QStringLiteral("frame-text");
                appendGeneric = true;
            } else {
                id = QStringLiteral("pointer-one-object-selected");
                // JAN-1107: a selected shape is still §9.2, with §9.24's
                // stroke and fill group in front. Drawing one hands back to
                // the Pointer, and §9.2 alone has no colour on it, so a box's
                // fill was two menus deep.
                strokeAndFill = one
                    && (one->type == Doc::ObjectType::SmartShape
                        || one->type == Doc::ObjectType::Curves);
            }
        } else {
            id = QStringLiteral("pointer-several-objects-selected");
        }
    }

    const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(id);
    if (!row)
        row = UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"));
    if (!row)
        return;

    // Each control is counted against the row it came from, so the census of
    // §9.2 and of the type's own row stay what they are when appended. A label
    // already on the bar is not built twice: §9.11 has its own Rotation and
    // Text Wrap, which do the same as §9.2's, and two widgets of one name would
    // leave `context:Rotation` meaning whichever was found first.
    QSet<QString> onBar;
    const auto addRow = [&](const UiSpec::ContextToolbar &from, const QSet<QString> &only = {}) {
        for (const UiSpec::Control &c : from.controls) {
            if (c.separator) {
                if (only.isEmpty())
                    m_contextBar->addSeparator();
                continue;
            }
            if (!only.isEmpty() && !only.contains(c.label))
                continue;
            if (onBar.contains(c.label))
                continue;
            onBar.insert(c.label);
            QWidget *w = widgetForControl(c, m_contextBar);
            w->setObjectName(QStringLiteral("context:%1").arg(c.label));
            // Wired per phase, as each section is built: a control with nothing
            // behind it is shown and disabled rather than present and inert.
            const bool wired = wireContextControl(from.id, c.label, w);
            noteContextControl(from.id, c.label, wired);
            if (!wired)
                w->setEnabled(false);
            m_contextBar->addWidget(w);
        }
    };
    if (strokeAndFill) {
        if (const UiSpec::ContextToolbar *shapes =
                UiSpec::contextToolbarFor(QStringLiteral("smart-shapes"))) {
            addRow(*shapes, {QStringLiteral("Fill"), QStringLiteral("Line Colour"),
                             QStringLiteral("Line Width"), QStringLiteral("Line Style")});
            m_contextBar->addSeparator();
        }
    }
    addRow(*row);
    if (appendGeneric) {
        if (const UiSpec::ContextToolbar *generic =
                UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))) {
            m_contextBar->addSeparator();
            addRow(*generic);
        }
    }
    m_contextBar->setWindowTitle(row->title);
    followSelection(row->id);
    // §9.32's Target and Open In both depend on its Target Kind, which is the
    // control before them — so they are put in step once the whole row
    // exists rather than as each is built.
    if (row->id == QLatin1String("hyperlink"))
        refreshHyperlinkBar();
}

void MainWindow::noteContextControl(const QString &rowId, const QString &label, bool wired)
{
    m_contextBuilt.insert(rowId);
    if (wired)
        m_contextClaimed[rowId].insert(label);
}

QStringList MainWindow::contextRowsBuilt() const
{
    QStringList out;
    for (const UiSpec::ContextToolbar &row : UiSpec::contextToolbars()) {
        if (m_contextBuilt.contains(row.id))
            out << row.id;
    }
    return out;
}

QStringList MainWindow::contextInertLabels(const QString &rowId) const
{
    const UiSpec::ContextToolbar *row = UiSpec::contextToolbarFor(rowId);
    if (!row)
        return {};
    const QSet<QString> claimed = m_contextClaimed.value(rowId);
    QStringList out;
    for (const UiSpec::Control &c : row->controls) {
        if (!c.separator && !claimed.contains(c.label) && !out.contains(c.label))
            out << c.label;
    }
    return out;
}

bool MainWindow::wireGallery(QWidget *widget, const QVector<QPair<QString, QString>> &entries,
                             const std::function<QString()> &current,
                             const std::function<void(const QString &)> &chose)
{
    auto *list = qobject_cast<QListWidget *>(widget);
    if (!list || entries.isEmpty())
        return false;
    // A strip rather than the 80-tall column `widgetForControl` leaves a
    // gallery at: the context bar is 32px (§2's region height), so a gallery
    // that keeps the default flow is one the person can see one row of.
    list->setViewMode(QListView::ListMode);
    list->setFlow(QListView::LeftToRight);
    list->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    const QString selected = current();
    for (const QPair<QString, QString> &entry : entries) {
        auto *item = new QListWidgetItem(entry.first, list);
        item->setData(Qt::UserRole, entry.second);
        if (entry.second == selected)
            list->setCurrentItem(item);
    }
    // Clicked as well as activated: a gallery is picked from with one click,
    // and `itemActivated` alone is a double-click on this style.
    //
    // Both of them fire for one double-click, though, so an entry that the
    // model already holds is dropped — otherwise one double-click on a gallery
    // entry is two identical undo entries for a single gesture. That also
    // makes picking the entry already picked do nothing, the way Publication
    // Scale's arm returns early when the scale has not moved.
    //
    // Read back through @a current at each click rather than remembered from
    // the last one: nothing rebuilds the context bar on undo —
    // `UndoStack::stateChanged` reaches `refreshEditActions` and no further —
    // so a gallery that remembered what it last applied would refuse to apply
    // it again after the person undid it, which is the same silently dead
    // control this issue is about.
    const auto take = [current, chose](QListWidgetItem *item) {
        const QString id = item->data(Qt::UserRole).toString();
        if (id == current())
            return;
        chose(id);
    };
    connect(list, &QListWidget::itemClicked, this, take);
    connect(list, &QListWidget::itemActivated, this, take);
    return true;
}

bool MainWindow::wireContextControl(const QString &rowId, const QString &label,
                                    QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;

    const auto asButton = [widget] { return qobject_cast<QToolButton *>(widget); };
    const auto asCombo = [widget] { return qobject_cast<QComboBox *>(widget); };
    const auto asSpin = [widget] { return qobject_cast<QDoubleSpinBox *>(widget); };

    // A plain button: one click, one command.
    const auto button = [&](auto &&handler) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        connect(b, &QToolButton::clicked, this, handler);
        return true;
    };
    // A control that stands in for one of the menus' own commands, where the
    // whole of the handler is `trigger()`. Claimed only if the command is there
    // and this build implements it: an id that resolves to nothing, or to a
    // command a later phase was going to bring, leaves a button whose click
    // runs an empty `if` — and the census would read the claim as a live
    // control (JAN-662). §9.7's zoom buttons have always asked this; the arms
    // that trigger a command by hand had not.
    const auto command = [&](const char *id) {
        const QString name = QLatin1String(id);
        QAction *a = m_actions.value(name);
        if (!a || !m_implemented.contains(name))
            return false;
        return button([a] { a->trigger(); });
    };
    // A toggle bound to one of the canvas's view options.
    const auto optionToggle = [&](const QString &option) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        b->setCheckable(true);
        b->setChecked(m_canvas->viewOption(option));
        connect(b, &QToolButton::toggled, this, [this, option](bool on) {
            m_canvas->setViewOption(option, on);
            refreshViewActions();
        });
        return true;
    };

    // JAN-1076: Crop to Selection, on the selection tools' bar (§9.4) and the
    // Square Crop bar (§9.18). It is Arrange ▸ Crop to Selection, and it is
    // enabled only while there are marching ants for it to crop to.
    if (label == QLatin1String("Crop to Selection")) {
        QToolButton *b = asButton();
        if (!b || !command("arrange.crop-to-selection"))
            return false;
        const auto follow = [this, b] { b->setEnabled(m_canvas->hasPixelSelection()); };
        follow();
        connect(m_canvas, &CanvasView::pixelSelectionChanged, b, follow);
        return true;
    }

    // --- §9.12, the Text bar: a caret or a range in text ---
    // These three rows are wired from one block because they are the same
    // operations: the Text bar, the Frame Text bar and the Artistic Text bar
    // differ in which of them they show, not in what they do.
    TextEditor *text = m_canvas->textEditor();
    const QStringList frames = textFrameTargets();
    const QString frameId = frames.value(0);
    const Doc::PageObject *frame = frameId.isEmpty() ? nullptr : m_publication->object(frameId);

    // JAN-1080: the one-click text looks, on §9.9 and §9.11. Each is a set of
    // filter effects coloured from the text, so Edit Effects adjusts it and a
    // .pagc keeps it; None takes the 2D effects off again. A button that drops
    // the looks down rather than a drop-down: §9.11 is the densest bar there
    // is, and a 110-pixel box pushed Convert To off its end (JAN-1070's test).
    if (label == QLatin1String("Text Effects")
        && (rowId == QLatin1String("artistic-text") || rowId == QLatin1String("path-text")
            || rowId == QLatin1String("frame-text"))) {
        QToolButton *b = asButton();
        if (!b || !frame)
            return false;
        const Doc::TextEffect now = Doc::textEffectOf(frame->effects);
        auto *menu = new QMenu(b);
        menu->setToolTipsVisible(true);
        auto *group = new QActionGroup(menu);
        for (Doc::TextEffect look : Doc::allTextEffects()) {
            QAction *a = menu->addAction(Doc::textEffectName(look));
            a->setData(int(look));
            a->setToolTip(Hints::forMenuItem(label, a->text()));
            a->setCheckable(true);
            a->setChecked(look == now);
            group->addAction(a);
        }
        b->setMenu(menu);
        b->setPopupMode(QToolButton::InstantPopup);
        b->setToolTip(QStringLiteral("%1 — %2").arg(b->toolTip(), Doc::textEffectName(now)));
        connect(menu, &QMenu::triggered, this, [this](QAction *a) {
            const auto look = Doc::TextEffect(a->data().toInt());
            const QStringList targets = textFrameTargets();
            if (targets.isEmpty())
                return;
            const Ink::Colour ink = shownTextChar().colour;
            m_undo->begin();
            for (const QString &id : targets) {
                const Doc::PageObject *object = m_publication->object(id);
                if (!object)
                    continue;
                Doc::PageObject edited = *object;
                Doc::applyTextEffect(edited.effects, look, ink);
                m_publication->updateObject(edited);
            }
            m_undo->commit(QStringLiteral("Text Effect"));
            m_undo->breakMerge();
            // Queued: the bar is rebuilt, and this combo with it, so that the
            // Has Filter Effects overlay's Edit Effects appears or goes.
            QTimer::singleShot(0, this, [this] { refreshContextToolbar(); });
        });
        return true;
    }

    const auto charToggle = [&](std::optional<bool> Text::CharFormat::*field, bool current,
                                const QString &what) {
        QToolButton *b = asButton();
        // Not `text->isActive()`. `textEditor()` is built with the canvas and
        // is never null — the caret is the thing that varies — and claiming on
        // the editor claimed Bold, Italic and Underline on §9.9, the row a
        // person is on *before* they have clicked into the story, while the
        // handler refused every click of them. A claim has to say the control
        // can act (JAN-662). Since JAN-644 it can act with no caret too, so the
        // claim is `canFormatText()`, which is exactly what
        // `applyTextCharFormat` below will accept.
        if (!b || !canFormatText())
            return false;
        b->setCheckable(true);
        b->setChecked(current);
        connect(b, &QToolButton::toggled, this, [this, field, what](bool on) {
            Text::CharFormat format;
            (format.*field) = on;
            applyTextCharFormat(format, what);
        });
        return true;
    };

    if (rowId == QLatin1String("text-caret-or-range-in-text")
        || rowId == QLatin1String("frame-text") || rowId == QLatin1String("artistic-text")) {
        const bool caret = text && text->isActive();
        // JAN-644. §9.12 always has a caret in it; §9.9 is the row a person is
        // on *before* they have typed anything, and `X9` formats the whole of
        // the selected object there. So the character arms below ask whether
        // there is anything to format rather than whether there is a caret,
        // and write through `applyTextCharFormat`, which is
        // `TextEditor::applyCharFormat` whenever there *is* a caret.
        const bool formattable = canFormatText();
        const Text::ResolvedChar character = shownTextChar();
        const Text::ResolvedPara paragraph = shownTextPara();

        // --- §9.9's three controls that are not character formatting ------
        // Two of the three are a command the window already has and all that
        // was missing was §9.9 reaching it. The third is not, and the comment
        // below is the whole of why. These come before the character arms
        // because §9.9's Line Colour is the object's stroke and §9.12's Fill
        // is character colour, and one `label` would otherwise answer both.
        if (rowId == QLatin1String("artistic-text")) {
            // §9.9 control 12, Convert to Curves, is deliberately **not** wired
            // here, and JAN-644 was wrong to class it with the two below as a
            // command the window already has. `Publication::convertToCurves`
            // refuses every textual type on purpose — "Text has a story, not
            // an outline — converting it to curves would throw the words
            // away" (Arrange.cpp). §9.2's Convert To, appended to this row,
            // drops down Tools ▸ Convert to, whose Text Frame is the conversion
            // artistic text has (JAN-1070).
            // Turning artistic text into curves means outlining the glyphs,
            // which this build cannot do. Pointing the button at the Arrange
            // command would make it live and silently useless, which is the
            // one thing this window does not do with a control. It stays
            // inert, named in the census, until the glyph-outline path exists.

            // §9.9 control 14 — `sel`. The Attributes toolbar's own toggle,
            // which reads the selection rather than the last thing clicked.
            if (label == QLatin1String("Instant 3D")) {
                QToolButton *b = asButton();
                if (!b || frames.isEmpty())
                    return false;
                b->setCheckable(true);
                b->setChecked(isInstant3DOn());
                connect(b, &QToolButton::clicked, this, [this] { toggleInstant3D(); });
                return true;
            }
            // §9.9 control 8. Artistic text is artwork, so its *line* is the
            // object's stroke — the outline round the glyphs — where control
            // 7's Fill is "the text's fill, not the object's" and so is
            // character colour. The two swatches on this row are deliberately
            // not the same kind of thing, and that is the specification's
            // note, not an inconsistency here.
            if (label == QLatin1String("Line Colour")) {
                QToolButton *b = asButton();
                if (!b || frames.isEmpty())
                    return false;
                connect(b, &QToolButton::clicked, this, [this] {
                    const Doc::PageObject *one =
                        m_publication->object(textFrameTargets().value(0));
                    if (!one)
                        return;
                    bool ok = false;
                    const Ink::Colour chosen =
                        ColourDialogs::selectColour(this, one->line.colour(), m_publication,
                                                    QStringLiteral("Line Colour"), &ok);
                    if (!ok)
                        return;
                    applyLineChange(QStringLiteral("Line Colour"),
                                    [chosen](Ink::Stroke &stroke) {
                                        stroke.setColour(chosen);
                                        // A colour on a line that is switched
                                        // off would draw nothing, so picking
                                        // one turns it back on — the courtesy
                                        // §9.21-§9.24's own Line Colour does.
                                        if (stroke.style == Ink::LineStyle::None)
                                            stroke.style = Ink::LineStyle::Single;
                                    });
                });
                return true;
            }
        }

        if (label == QLatin1String("Style")) {
            QComboBox *c = asCombo();
            if (!c || !formattable)
                return false;
            c->setEditable(true);
            for (const Text::Style &style : m_publication->textStyles().styles())
                c->addItem(style.name, int(style.kind));
            c->addItem(QStringLiteral("Clear Formatting"), -1);
            c->addItem(QStringLiteral("Reapply Style"), -2);
            c->setCurrentText(shownTextStyle());
            // Typing a name that is not a style and pressing Enter defines one
            // from the selection (`X5` p. 136), which is the fastest way there
            // is to make a style and the reason this control is editable.
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                TextEditor *t = m_canvas->textEditor();
                const int kind = c->itemData(index).toInt();
                // Clear Formatting, Reapply Style and a character style are
                // all about a run of text, so they still want the caret;
                // a paragraph style is about the paragraph, and with no caret
                // that is every paragraph of the selected object.
                if (kind == -1 || kind == -2 || kind == int(Text::StyleKind::Character)) {
                    if (!t || !t->isActive())
                        return;
                    if (kind == -1)
                        t->clearFormatting();
                    else if (kind == -2)
                        t->reapplyStyle();
                    else
                        t->setCharacterStyle(c->itemText(index));
                    return;
                }
                setTextParagraphStyle(c->itemText(index));
            });
            connect(c->lineEdit(), &QLineEdit::returnPressed, this, [this, c] {
                TextEditor *t = m_canvas->textEditor();
                const QString name = c->currentText().trimmed();
                if (name.isEmpty())
                    return;
                if (m_publication->textStyles().contains(name))
                    setTextParagraphStyle(name);
                else if (t && t->isActive())
                    t->defineStyleFromSelection(name, Text::StyleKind::Paragraph);
                else
                    return;
                refreshContextToolbar();
            });
            return true;
        }
        if (label == QLatin1String("Font")) {
            QComboBox *c = asCombo();
            if (!c || !formattable)
                return false;
            c->setEditable(true);
            c->addItems(Text::FontCatalogue::installed());
            c->setCurrentText(character.family);
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                Text::CharFormat format;
                format.family = c->itemText(index);
                applyTextCharFormat(format, QStringLiteral("Font"));
            });
            return true;
        }
        if (label == QLatin1String("Size")) {
            QComboBox *c = asCombo();
            if (!c || !formattable)
                return false;
            c->setEditable(true);
            for (double size : {6.0, 7.0, 8.0, 9.0, 10.0, 10.5, 11.0, 12.0, 14.0, 16.0, 18.0,
                                20.0, 24.0, 28.0, 36.0, 48.0, 72.0})
                c->addItem(QString::number(size, 'g', 4), size);
            c->setCurrentText(QString::number(character.size, 'g', 4));
            const auto applySize = [this, c] {
                const double size = c->currentText().toDouble();
                if (size <= 0)
                    return;
                Text::CharFormat format;
                format.size = size;
                applyTextCharFormat(format, QStringLiteral("Size"));
            };
            connect(c, &QComboBox::activated, this, applySize);
            connect(c->lineEdit(), &QLineEdit::returnPressed, this, applySize);
            return true;
        }
        if (label == QLatin1String("Bold"))
            return charToggle(&Text::CharFormat::bold, character.bold,
                              QStringLiteral("Bold"));
        if (label == QLatin1String("Italic"))
            return charToggle(&Text::CharFormat::italic, character.italic,
                              QStringLiteral("Italic"));
        if (label == QLatin1String("Underline"))
            return charToggle(&Text::CharFormat::underline, character.underline,
                              QStringLiteral("Underline"));
        if (label == QLatin1String("Strikethrough"))
            return charToggle(&Text::CharFormat::strikethrough, character.strikethrough,
                              QStringLiteral("Strikethrough"));
        if (label == QLatin1String("Text Colour") || label == QLatin1String("Fill")) {
            QToolButton *b = asButton();
            if (!b || !formattable)
                return false;
            // The floating bar's picture for the same thing (JAN-1151): an A
            // over a bar in the letters' colour, so the two say it alike.
            if (label == QLatin1String("Text Colour")) {
                const int side = Tokens::px(QStringLiteral("icon"), 16);
                const QColor ink = Tokens::colour(QStringLiteral("text"));
                const QColor letters = character.colour != Ink::Colour::defaultInk()
                        ? Ink::display(character.colour, m_publication->inkContext())
                        : (ink.isValid() ? ink : palette().color(QPalette::ButtonText));
                const QColor ring = Tokens::colour(QStringLiteral("border-hard"));
                b->setIcon(TextFloatBar::textColourIcon(
                        letters, QColor(), ring.isValid() ? ring : palette().color(QPalette::Mid),
                        side));
                b->setIconSize(QSize(side, side));
            }
            connect(b, &QToolButton::clicked, this, [this] {
                const QColor chosen = QColorDialog::getColor(
                    Ink::display(shownTextChar().colour, m_publication->inkContext()),
                    this, QStringLiteral("Text Colour"));
                if (!chosen.isValid())
                    return;
                Text::CharFormat format;
                format.colour = Ink::Colour::fromQColor(chosen);
                applyTextCharFormat(format, QStringLiteral("Text Colour"));
            });
            return true;
        }
        // §9.12 control 10, the second of the row's two swatches (JAN-628).
        // `Text::CharFormat::highlight` is carried through the styles, the
        // colour census and Render.cpp's fill behind the run already; what was
        // missing was any way to set it, because the row had no swatch arm.
        if (label == QLatin1String("Highlight")) {
            QToolButton *b = asButton();
            if (!b || !caret)
                return false;
            // A swatch shows the colour it holds, so the button is painted
            // with the highlight the caret is in rather than left blank — the
            // floating bar's highlight box, struck through when there is none
            // (JAN-1151).
            {
                const int side = Tokens::px(QStringLiteral("icon"), 16);
                const QColor ring = Tokens::colour(QStringLiteral("border-hard"));
                b->setIcon(TextFloatBar::highlightIcon(
                        character.highlight.isSet()
                                ? Ink::display(character.highlight, m_publication->inkContext())
                                : QColor(),
                        ring.isValid() ? ring : palette().color(QPalette::Mid), side));
                b->setIconSize(QSize(side, side));
            }
            connect(b, &QToolButton::clicked, this, [this] {
                TextEditor *t = m_canvas->textEditor();
                if (!t || !t->isActive())
                    return;
                const Ink::Colour was = t->resolvedCharFormat().highlight;
                const QColor chosen = QColorDialog::getColor(
                    was.isSet() ? Ink::display(was, m_publication->inkContext()) : Qt::yellow,
                    this, QStringLiteral("Highlight"));
                if (!chosen.isValid())
                    return;
                Text::CharFormat format;
                format.highlight = Ink::Colour::fromQColor(chosen);
                t->applyCharFormat(format, QStringLiteral("Highlight"));
                refreshContextToolbar();
            });
            return true;
        }
        if (label == QLatin1String("Align")) {
            QToolButton *b = asButton();
            if (!b || !formattable)
                return false;
            // The radio run collapses to one button that steps through the
            // four alignments until the run control arrives with its phase.
            connect(b, &QToolButton::clicked, this, [this] {
                static const Text::Align order[] = {Text::Align::Left, Text::Align::Centre,
                                                    Text::Align::Right, Text::Align::Justify};
                const Text::Align now = shownTextPara().align;
                int next = 0;
                for (int i = 0; i < 4; ++i) {
                    // A paragraph justified with a last-line treatment stands at
                    // the Justify stop of this cycle even though it is not
                    // `Align::Justify` itself. Matching the value alone left all
                    // three of those matching nothing, so `next` stayed 0 and
                    // the one step this button offers sent them to Left — the
                    // cycle could neither reach them nor leave them in order
                    // (JAN-825).
                    if (order[i] == now
                        || (order[i] == Text::Align::Justify && Text::isJustified(now)))
                        next = (i + 1) % 4;
                }
                Text::ParaFormat format;
                format.align = order[next];
                applyTextParaFormat(format, QStringLiteral("Alignment"));
            });
            return true;
        }
        if (label == QLatin1String("Line Spacing") || label == QLatin1String("Space Before")
            || label == QLatin1String("Space After") || label == QLatin1String("Tracking")
            || label == QLatin1String("Kerning") || label == QLatin1String("Baseline Shift")
            || label == QLatin1String("Horizontal Scale")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !formattable)
                return false;
            const QString which = label;
            if (which == QLatin1String("Line Spacing"))
                s->setValue(paragraph.lineSpacing * 100.0);
            else if (which == QLatin1String("Space Before"))
                s->setValue(paragraph.spaceBefore);
            else if (which == QLatin1String("Space After"))
                s->setValue(paragraph.spaceAfter);
            else if (which == QLatin1String("Tracking"))
                s->setValue(character.tracking);
            else if (which == QLatin1String("Kerning"))
                s->setValue(character.kerning);
            else if (which == QLatin1String("Baseline Shift"))
                s->setValue(character.baselineShift);
            else
                s->setValue(character.horizontalScale);
            connect(s, &QDoubleSpinBox::valueChanged, this, [this, which](double value) {
                if (which == QLatin1String("Line Spacing")) {
                    Text::ParaFormat format;
                    format.lineSpacingMode = Text::LineSpacing::Multiple;
                    format.lineSpacing = value / 100.0;
                    applyTextParaFormat(format, which);
                } else if (which == QLatin1String("Space Before")) {
                    Text::ParaFormat format;
                    format.spaceBefore = value;
                    applyTextParaFormat(format, which);
                } else if (which == QLatin1String("Space After")) {
                    Text::ParaFormat format;
                    format.spaceAfter = value;
                    applyTextParaFormat(format, which);
                } else {
                    Text::CharFormat format;
                    if (which == QLatin1String("Tracking"))
                        format.tracking = value;
                    else if (which == QLatin1String("Kerning"))
                        format.kerning = value;
                    else if (which == QLatin1String("Baseline Shift"))
                        format.baselineShift = value;
                    else
                        format.horizontalScale = value;
                    applyTextCharFormat(format, which);
                }
            });
            return true;
        }
        if (label == QLatin1String("OpenType")) {
            // §9.12's control 27: "the features the font actually offers,
            // each with sample text and hover preview… empty and disabled
            // when the font offers none" (`X5` p. 128). It drops down the
            // Format menu's own submenu, so the bar and the menu are one set
            // of commands rather than two lists built from one table.
            QToolButton *b = asButton();
            QAction *action = m_actions.value(QStringLiteral("format.opentype-features"));
            QMenu *features = action ? action->menu() : nullptr;
            if (!b || !features)
                return false;
            b->setMenu(features);
            b->setPopupMode(QToolButton::InstantPopup);
            connect(b, &QToolButton::clicked, this, [this, features] {
                rebuildOpenTypeMenu(features);
            });
            // Disabled when there is nothing to offer, which is what the
            // specification asks of it.
            bool any = false;
            if (formattable && Text::featuresAvailable())
                any = !Text::featuresOffered(character.font()).isEmpty();
            b->setEnabled(any);
            if (!any) {
                b->setToolTip(Hints::tipFor(
                        label, {QStringLiteral("%1 offers none").arg(character.family)}));
            }
            return true;
        }
        if (label == QLatin1String("Bulleted List") || label == QLatin1String("Numbered List")) {
            QToolButton *b = asButton();
            if (!b || !caret)
                return false;
            const Text::ListKind kind = label == QLatin1String("Bulleted List")
                ? Text::ListKind::Bullet
                : Text::ListKind::Number;
            const Text::ListLevel level = paragraph.list.level(paragraph.listLevel);
            b->setCheckable(true);
            b->setChecked(!paragraph.list.isEmpty() && level.kind == kind);
            connect(b, &QToolButton::toggled, this, [this, kind](bool on) {
                TextEditor *t = m_canvas->textEditor();
                if (!t || !t->isActive())
                    return;
                t->setList(on ? kind : Text::ListKind::None);
            });
            return true;
        }
        if (label == QLatin1String("Decrease Level") || label == QLatin1String("Increase Level")) {
            const int delta = label.startsWith(QLatin1String("Increase")) ? 1 : -1;
            if (!caret)
                return false;
            return button([this, delta] {
                TextEditor *t = m_canvas->textEditor();
                if (t && t->isActive())
                    t->changeListLevel(delta);
            });
        }
        if (label == QLatin1String("Decrease Indent")
            || label == QLatin1String("Increase Indent")) {
            const double delta = label.startsWith(QLatin1String("Increase")) ? 18.0 : -18.0;
            if (!caret)
                return false;
            return button([this, delta] {
                TextEditor *t = m_canvas->textEditor();
                if (!t || !t->isActive())
                    return;
                Text::ParaFormat format;
                format.indentLeft = qMax(0.0, t->resolvedParaFormat().indentLeft + delta);
                t->applyParaFormat(format, QStringLiteral("Indent"));
            });
        }
        if (label == QLatin1String("Superscript") || label == QLatin1String("Subscript")) {
            QToolButton *b = asButton();
            if (!b || !caret)
                return false;
            const Text::Position value = label == QLatin1String("Superscript")
                ? Text::Position::Superscript
                : Text::Position::Subscript;
            b->setCheckable(true);
            b->setChecked(character.position == value);
            connect(b, &QToolButton::toggled, this, [this, value](bool on) {
                TextEditor *t = m_canvas->textEditor();
                if (!t || !t->isActive())
                    return;
                Text::CharFormat format;
                format.position = on ? value : Text::Position::Normal;
                t->applyCharFormat(format, QStringLiteral("Position"));
            });
            return true;
        }
        if (label == QLatin1String("Case")) {
            if (!caret)
                return false;
            return command("format.case.upper");
        }
        if (label == QLatin1String("Lock to Baseline")) {
            QToolButton *b = asButton();
            if (!b || !caret)
                return false;
            b->setCheckable(true);
            b->setChecked(paragraph.lockToBaseline);
            connect(b, &QToolButton::toggled, this, [this](bool on) {
                TextEditor *t = m_canvas->textEditor();
                if (!t || !t->isActive())
                    return;
                Text::ParaFormat format;
                format.lockToBaseline = on;
                t->applyParaFormat(format, QStringLiteral("Lock to Baseline"));
            });
            return true;
        }
        if (label == QLatin1String("Character"))
            return button([this] { TextDialogs::character(this, m_canvas); });
        if (label == QLatin1String("Paragraph"))
            return button([this] { TextDialogs::paragraph(this, m_canvas); });
        if (label == QLatin1String("Text Styles")) {
            // The panel, asked for before the claim rather than inside the
            // handler: a button that shows a panel that was never built is a
            // control the census counts live and that does nothing (JAN-662).
            if (!m_textStylesPanel)
                return false;
            return button([this] { showPanel(m_textStylesPanel); });
        }
        if (label == QLatin1String("Spell Check"))
            return button([this] { TextDialogs::spellCheck(this, m_canvas); });
        if (label == QLatin1String("Edit Story"))
            return button([this] { editStory(); });
        if (label == QLatin1String("Text Wrap")) {
            return button([this] {
                TextDialogs::textWrap(this, m_publication, m_undo, m_canvas->selection());
            });
        }
        if (label == QLatin1String("Insert Field")) {
            return button([this] { insertField(Doc::Field::PageNumber); });
        }
        if (label == QLatin1String("Insert Note")) {
            // The split's default half, which is the one a reader of §9.12
            // reaches for: a footnote. The arrow's other two items are the
            // same two menu actions, so there is one behaviour and not three.
            if (!caret)
                return false;
            return button([this] { insertNote(false); });
        }
    }

    // --- §9.11, the Frame Text bar ---
    if (rowId == QLatin1String("frame-text")) {
        if (label == QLatin1String("Text Frame Properties")) {
            return button([this] {
                TextDialogs::frameProperties(this, m_publication, m_undo, textFrameTargets());
            });
        }
        if (label == QLatin1String("Columns") || label == QLatin1String("Gutter")
            || label == QLatin1String("Frame Inset")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !frame)
                return false;
            const QString which = label;
            if (which == QLatin1String("Columns")) {
                s->setDecimals(0);
                s->setRange(1, 20);
                s->setValue(qMax(1, frame->style.columns));
            } else if (which == QLatin1String("Gutter")) {
                s->setValue(frame->style.columnGap);
            } else {
                s->setValue(frame->style.inset);
            }
            connect(s, &QDoubleSpinBox::valueChanged, this, [this, which](double value) {
                const QStringList targets = textFrameTargets();
                if (targets.isEmpty())
                    return;
                m_undo->begin();
                for (const QString &id : targets) {
                    const Doc::PageObject *object = m_publication->object(id);
                    if (!object)
                        continue;
                    Doc::PageObject edited = *object;
                    if (which == QLatin1String("Columns"))
                        edited.style.columns = qMax(1, int(qRound(value)));
                    else if (which == QLatin1String("Gutter"))
                        edited.style.columnGap = value;
                    else
                        edited.style.inset = value;
                    m_publication->updateObject(edited);
                }
                m_undo->commit(which, QStringLiteral("frame:") + which);
            });
            return true;
        }
        if (label == QLatin1String("Balance Columns")) {
            QToolButton *b = asButton();
            if (!b || !frame)
                return false;
            b->setCheckable(true);
            b->setChecked(frame->balanceColumns);
            connect(b, &QToolButton::toggled, this, [this](bool on) {
                const QStringList targets = textFrameTargets();
                if (targets.isEmpty())
                    return;
                m_undo->begin();
                for (const QString &id : targets) {
                    const Doc::PageObject *object = m_publication->object(id);
                    if (!object)
                        continue;
                    Doc::PageObject edited = *object;
                    edited.balanceColumns = on;
                    m_publication->updateObject(edited);
                }
                m_undo->commit(QStringLiteral("Balance Columns"));
                m_undo->breakMerge();
            });
            return true;
        }
        // §9.11 control 6. The vocabulary gives a `radio` one button, so the
        // four values cycle on click — the same honest single-button reading
        // §9.12's Align and §9.16's Picture Alignment already take.
        if (label == QLatin1String("Vertical Alignment")) {
            QToolButton *b = asButton();
            if (!b || !frame)
                return false;
            b->setCheckable(false);
            b->setToolTip(Hints::tipFor(
                    label, {QStringLiteral("currently %1")
                                    .arg(verticalAlignName(frame->style.verticalAlign))}));
            connect(b, &QToolButton::clicked, this, [this] {
                const QStringList targets = textFrameTargets();
                if (targets.isEmpty())
                    return;
                const Doc::PageObject *first = m_publication->object(targets.first());
                if (!first)
                    return;
                const Text::VerticalAlign next = nextVerticalAlign(first->style.verticalAlign);
                m_undo->begin();
                for (const QString &id : targets) {
                    const Doc::PageObject *object = m_publication->object(id);
                    if (!object)
                        continue;
                    Doc::PageObject edited = *object;
                    edited.style.verticalAlign = next;
                    m_publication->updateObject(edited);
                }
                m_undo->commit(QStringLiteral("Vertical Alignment"));
                m_undo->breakMerge();
                refreshContextToolbar();
            });
            return true;
        }
        // §9.11 control 7. The frame's own rotation, through the same
        // `rotateObjects` the §9.2 bar's Rotation spin uses, so the two cannot
        // disagree about what the number means.
        if (label == QLatin1String("Rotation")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !frame)
                return false;
            s->setRange(-360, 360);
            s->setSuffix(QStringLiteral("°"));
            s->setValue(frame->rotation);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s] {
                const QStringList targets = textFrameTargets();
                if (targets.isEmpty())
                    return;
                const Doc::PageObject *first = m_publication->object(targets.first());
                if (!first)
                    return;
                const double by = s->value() - first->rotation;
                if (qFuzzyIsNull(by))
                    return;
                m_undo->begin();
                m_publication->rotateObjects(targets, by);
                m_undo->commit(QStringLiteral("Rotate Frame"));
                m_undo->breakMerge();
            });
            return true;
        }
        // §9.11 control 15. The Table menu's own command, so the bar and the
        // menu are one path to one conversion rather than two.
        if (label == QLatin1String("Convert to Table")) {
            if (!frame)
                return false;
            return button([this] { convertTextToTable(); });
        }
        if (label == QLatin1String("Link Frames"))
            return button([this] { linkSelectedFrames(); });
        if (label == QLatin1String("Unlink Frame"))
            return command("text.unlink-frame");
        if (label == QLatin1String("AutoFlow"))
            return command("text.autoflow");
        if (label == QLatin1String("Previous Frame") || label == QLatin1String("Next Frame")) {
            const bool forward = label.startsWith(QLatin1String("Next"));
            if (!frame)
                return false;
            const QString target = forward ? m_publication->nextFrame(frame->id)
                                           : m_publication->previousFrame(frame->id);
            if (target.isEmpty())
                return false;
            return button([this, target] {
                const Doc::Publication::FrameSite site = m_publication->frameSite(target);
                if (site.found && site.page >= 0)
                    m_publication->setCurrentPageIndex(site.page);
                m_canvas->setSelection({target});
                m_canvas->beginTextEdit(target);
            });
        }
        if (label == QLatin1String("Text Sizing"))
            return command("text.fit-text");
        if (label == QLatin1String("Autofit Options")) {
            return button([this] {
                TextDialogs::frameProperties(this, m_publication, m_undo, textFrameTargets());
            });
        }
    }

    // --- §9.9 and §9.10, Artistic Text and the path ---
    if (rowId == QLatin1String("artistic-text") || rowId == QLatin1String("path-text")) {
        if (label == QLatin1String("Path Text"))
            return command("text.path-text.top-circle");
        if (label == QLatin1String("Path - None"))
            return command("text.path-text.none");
        if (label == QLatin1String("Path Fit")) {
            QComboBox *c = asCombo();
            if (!c || !frame)
                return false;
            c->clear();
            c->addItem(QStringLiteral("None"), int(Text::PathFit::None));
            c->addItem(QStringLiteral("Stretch to Path"), int(Text::PathFit::StretchToPath));
            c->addItem(QStringLiteral("Fit to Path"), int(Text::PathFit::FitToPath));
            c->setCurrentIndex(c->findData(int(frame->path.fit)));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                const QStringList targets = textFrameTargets();
                if (targets.isEmpty())
                    return;
                m_undo->begin();
                for (const QString &id : targets) {
                    const Doc::PageObject *object = m_publication->object(id);
                    if (!object)
                        continue;
                    Doc::PageObject edited = *object;
                    edited.path.fit = Text::PathFit(c->itemData(index).toInt());
                    m_publication->updateObject(edited);
                }
                m_undo->commit(QStringLiteral("Path Fit"));
                m_undo->breakMerge();
            });
            return true;
        }
    }

    // JAN-1081: §9.9's Curve, which bends the text from straight (0) up over
    // a circle (+) or down round one (−), all the way round at ±100. The
    // number is typed; the arrow at its end drops down a slider to drag, and
    // a drag is one undo step, merged by key and ended when the slider is let
    // go. The bar is not rebuilt as it goes: bent text stays on this row.
    if (rowId == QLatin1String("artistic-text") && label == QLatin1String("Curve")) {
        QDoubleSpinBox *s = asSpin();
        auto *field = s ? s->findChild<QLineEdit *>() : nullptr;
        if (!field || !frame || frame->type != Doc::ObjectType::ArtisticText)
            return false;
        s->setRange(-100, 100);
        s->setDecimals(0);
        s->setSingleStep(5);
        s->setKeyboardTracking(false);
        s->setValue(frame->path.kind == Text::PathKind::Arc ? frame->path.curve : 0);
        s->setFixedWidth(s->minimumWidth() + Tokens::px(QStringLiteral("icon"), 16));

        auto *popup = new QMenu(s);
        auto *slider = new QSlider(Qt::Horizontal, popup);
        slider->setObjectName(QStringLiteral("context:Curve slider"));
        slider->setRange(-100, 100);
        slider->setPageStep(10);
        slider->setValue(int(s->value()));
        slider->setFixedWidth(Tokens::px(QStringLiteral("field-w-font"), 160));
        auto *holder = new QWidgetAction(popup);
        holder->setDefaultWidget(slider);
        popup->addAction(holder);

        // The 11px arrow §1 gives a `slide`, drawn rather than an icon file.
        const int side = Tokens::px(QStringLiteral("icon"), 16);
        QPixmap arrow(side, side);
        arrow.fill(Qt::transparent);
        {
            QPainter p(&arrow);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(s->palette().color(QPalette::Text));
            const double w = 11.0, h = 5.5, x = (side - w) / 2.0, y = (side - h) / 2.0;
            p.drawPolygon(QPolygonF{QPointF(x, y), QPointF(x + w, y), QPointF(x + w / 2, y + h)});
        }
        QAction *open = field->addAction(QIcon(arrow), QLineEdit::TrailingPosition);
        open->setToolTip(QStringLiteral("Drag to bend the text"));
        connect(open, &QAction::triggered, s, [s, popup, slider] {
            const QSignalBlocker block(slider);
            slider->setValue(int(s->value()));
            popup->popup(s->mapToGlobal(QPoint(0, s->height())));
        });

        connect(slider, &QSlider::valueChanged, s, [s](int v) { s->setValue(v); });
        connect(slider, &QSlider::sliderReleased, this, [this] { m_undo->breakMerge(); });
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, slider](double value) {
            if (!slider->isSliderDown()) {
                const QSignalBlocker block(slider);
                slider->setValue(int(value));
            }
            const int curve = int(std::lround(value));
            const QStringList targets = textFrameTargets();
            m_undo->begin();
            for (const QString &id : targets) {
                const Doc::PageObject *object = m_publication->object(id);
                if (!object || object->type != Doc::ObjectType::ArtisticText)
                    continue;
                // The box hugs the bent text about the same middle, so the
                // words bend in place rather than from a corner.
                const QPointF centre = object->box.normalized().center();
                Doc::PageObject edited = *object;
                edited.path.kind = curve == 0 ? Text::PathKind::None : Text::PathKind::Arc;
                edited.path.curve = curve;
                m_publication->updateObject(edited);
                {
                    // Hugging announces itself as a story change, and that
                    // rebuilds this bar — which would delete the slider under
                    // the pointer mid-drag. The words have not changed, only
                    // the box, and the update below says so.
                    const QSignalBlocker quiet(m_publication);
                    m_publication->hugArtisticText(edited.storyId);
                }
                if (const Doc::PageObject *hugged = m_publication->object(id)) {
                    Doc::PageObject placed = *hugged;
                    QRectF box = placed.box.normalized();
                    box.moveCenter(centre);
                    placed.box = box;
                    m_publication->updateObject(placed);
                }
            }
            m_undo->commit(QStringLiteral("Curve Text"),
                           QStringLiteral("curve-text:%1").arg(targets.join(QLatin1Char(','))));
            // A typed value or a step is a step of its own; a drag goes on
            // merging until the slider is let go.
            if (!slider->isSliderDown())
                m_undo->breakMerge();
        });
        return true;
    }

    // --- §9.1, the publication's own bar ---
    if (rowId == QLatin1String("pages-nothing-selected")) {
        if (label == QLatin1String("Publication Setup"))
            return button([this] { publicationSetupDialog(); });
        if (label == QLatin1String("Layout Guides")) {
            return button([this] {
                if (Dialogs::layoutGuides(this, m_publication, m_undo))
                    refreshStatusBar();
            });
        }
        if (label == QLatin1String("Dot Grid"))
            return optionToggle(QStringLiteral("dot-grid"));
        if (label == QLatin1String("Baseline Grid"))
            return optionToggle(QStringLiteral("baseline-grid"));
        if (label == QLatin1String("Snapping"))
            return optionToggle(QStringLiteral("snapping"));
        if (label == QLatin1String("Master Pages")) {
            QWidget *panel = m_panels.value(QStringLiteral("pages"));
            if (!panel)
                return false;
            return button([this, panel] { showPanel(panel); });
        }
        // §9.1 control 14 (JAN-628): the publication half of §14.12 is the
        // Publication Setup dialog's, so this is the application half on its
        // own, which is what Insert ▸ User Detail reads.
        if (label == QLatin1String("Set User Details"))
            return button([this] { AppDialogs::userDetails(this); });
        // §9.1 control 6 (JAN-628). The model keeps a ratio — 1.0 full size,
        // 0.02 a 1:50 plan — and the control names it the way a drawing names
        // it, so the list is the seven §9.1 gives plus whatever the
        // publication is already at.
        if (label == QLatin1String("Publication Scale")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(true);
            for (int denominator : {1, 2, 5, 10, 20, 50, 100})
                c->addItem(QStringLiteral("1:%1").arg(denominator), 1.0 / denominator);
            const double scale = m_publication->scale();
            const int at = c->findData(scale);
            if (at >= 0)
                c->setCurrentIndex(at);
            else
                c->setCurrentText(QStringLiteral("1:%1").arg(1.0 / scale, 0, 'g', 4));
            const auto take = [this, c] {
                // Typed or picked, the text is what is read: "1:50", "50" and
                // "0.02" all name the same scale, because a person reaching
                // for this control has a ratio in mind and not a multiplier.
                const QString typed = c->currentText().trimmed();
                const int colon = typed.indexOf(QLatin1Char(':'));
                bool ok = false;
                const double denominator =
                    (colon >= 0 ? typed.mid(colon + 1) : typed).trimmed().toDouble(&ok);
                if (!ok || denominator <= 0)
                    return;
                const double scale = denominator <= 1.0 ? denominator : 1.0 / denominator;
                if (qFuzzyCompare(scale, m_publication->scale()))
                    return;
                m_undo->begin();
                m_publication->setScale(scale);
                m_undo->commit(QStringLiteral("Publication Scale"));
                m_undo->breakMerge();
                refreshStatusBar();
            };
            connect(c, &QComboBox::activated, this, take);
            connect(c->lineEdit(), &QLineEdit::editingFinished, this, take);
            return true;
        }
        // §9.1 control 15 (JAN-628): the installed schemes, with the
        // publication's own picked out. Applying one both sets the scheme —
        // which repaints every object holding a scheme number — and matches
        // the colours a publication built from scratch is already using, which
        // is the half of `X9` p. 100 that makes the control worth having on a
        // publication that came from no template.
        if (label == QLatin1String("Colour Scheme")) {
            QVector<QPair<QString, QString>> entries;
            for (const Ink::Scheme &scheme : Ink::presetSchemes())
                entries.append({scheme.name, scheme.id});
            return wireGallery(widget, entries,
                               [this] { return m_publication->scheme().id; },
                               [this](const QString &id) {
                                   const Ink::Scheme scheme = Ink::presetScheme(id);
                                   if (scheme.isEmpty())
                                       return;
                                   m_undo->begin();
                                   m_publication->applySchemeToExistingColours(scheme);
                                   m_publication->setScheme(scheme);
                                   m_undo->commit(QStringLiteral("Colour Scheme"));
                                   m_undo->breakMerge();
                               });
        }
        if (label == QLatin1String("Paper Size")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Custom"), QString());
            for (const Doc::Impose::Stock &s : Doc::Impose::paperSizes())
                c->addItem(s.name, s.id);
            c->setCurrentIndex(qMax(0, c->findData(m_publication->setup().stockId)));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                const Doc::Impose::Stock *s =
                    Doc::Impose::stock(c->itemData(index).toString());
                if (!s)
                    return;
                Doc::PageSetup setup = m_publication->setup();
                const bool landscape = setup.isLandscape();
                setup.applyStock(*s, landscape);
                m_undo->begin();
                m_publication->setSetup(setup);
                m_undo->commit(QStringLiteral("Paper Size"));
                m_undo->breakMerge();
                m_canvas->zoomToDefault();
            });
            return true;
        }
        if (label == QLatin1String("Publication Orientation")
            || label == QLatin1String("Page Orientation")) {
            // One button that turns the page, which is what the split control
            // amounts to until the flyout arrives with its phase.
            return button([this] {
                Doc::PageSetup setup = m_publication->setup();
                setup.setLandscape(!setup.isLandscape());
                m_undo->begin();
                m_publication->setSetup(setup);
                m_undo->commit(QStringLiteral("Page Orientation"));
                m_undo->breakMerge();
                m_canvas->zoomToDefault();
            });
        }
        if (label == QLatin1String("Measurement Unit")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (Units::Unit u : Units::all())
                c->addItem(Units::name(u), int(u));
            c->setCurrentIndex(c->findData(int(m_publication->unit())));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                m_undo->begin();
                m_publication->setUnit(Units::Unit(c->itemData(index).toInt()));
                m_undo->commit(QStringLiteral("Change Measurement Unit"));
                m_undo->breakMerge();
                m_hRuler->update();
                m_vRuler->update();
                refreshStatusBar();
            });
            return true;
        }
        if (label == QLatin1String("Edit Master Page")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            const Doc::Master *current =
                m_publication->masterForPage(m_publication->currentPageIndex());
            if (current)
                c->setCurrentIndex(c->findData(current->id));
            connect(c, &QComboBox::activated, this,
                    [this, c](int index) { editMaster(c->itemData(index).toString()); });
            return true;
        }
        if (label == QLatin1String("Assign Master")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("None"), QString());
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            const Doc::Master *current =
                m_publication->masterForPage(m_publication->currentPageIndex());
            c->setCurrentIndex(c->findData(current ? current->id : QString()));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                // The current spread, so assigning on a facing-pages layout
                // does both pages — which is what §9.1 control 13 specifies.
                QVector<int> pages = m_publication->spreadFor(
                    m_publication->currentPageIndex());
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->assignMaster(pages, c->itemData(index).toString());
                m_undo->commit(QStringLiteral("Assign Master"));
                m_undo->breakMerge();
                refreshStatusBar();
            });
            return true;
        }
        return false;
    }

    // --- §9.8, the Guide tool ---
    if (rowId == QLatin1String("guide")) {
        const QStringList selected = m_canvas->guideSelection();
        const Doc::Guide *one =
            selected.size() == 1 ? m_publication->guide(selected.first()) : nullptr;

        if (label == QLatin1String("Guides")) {
            if (auto *l = qobject_cast<QLabel *>(widget)) {
                l->setText(selected.isEmpty()
                               ? QStringLiteral("No guide selected")
                               : QStringLiteral("%1 guide%2 selected")
                                     .arg(selected.size())
                                     .arg(selected.size() == 1 ? QString()
                                                               : QStringLiteral("s")));
                return true;
            }
            return false;
        }
        if (label == QLatin1String("Position")) {
            QDoubleSpinBox *spin = asSpin();
            if (!spin)
                return false;
            const Units::Unit unit = m_publication->unit();
            spin->setDecimals(Units::decimals(unit) + 1);
            spin->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
            spin->setRange(-100000, 100000);
            if (!one)
                return false;
            spin->setValue(Units::fromPoints(one->position, unit, m_publication->scale()));
            const QString id = one->id;
            connect(spin, &QDoubleSpinBox::editingFinished, this, [this, spin, id, unit] {
                m_undo->begin();
                m_publication->moveGuide(
                    id, Units::pointsFrom(spin->value(), unit, m_publication->scale()));
                m_undo->commit(QStringLiteral("Move Guide"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Orientation")) {
            QToolButton *b = asButton();
            if (!b || selected.isEmpty())
                return false;
            // Two radio buttons in the specification and one widget in the
            // vocabulary (§1), so checked is Vertical — the same single-button
            // reading §9.16's two alignment runs already take here. New
            // Horizontal Guide and New Vertical Guide beside it *make* one each
            // way; this turns the guides already selected.
            const bool vertical = one && one->orientation == Qt::Vertical;
            b->setCheckable(true);
            b->setChecked(vertical);
            b->setToolTip(Hints::tipFor(label,
                                        {QStringLiteral("currently %1")
                                                 .arg(vertical ? QStringLiteral("vertical")
                                                               : QStringLiteral("horizontal"))}));
            connect(b, &QToolButton::toggled, this, [this, selected](bool toVertical) {
                const Qt::Orientation want = toVertical ? Qt::Vertical : Qt::Horizontal;
                m_undo->begin();
                int turned = 0;
                for (const QString &id : selected) {
                    if (m_publication->setGuideOrientation(id, want))
                        ++turned;
                }
                if (turned == 0) {
                    m_undo->abandon();
                    return;
                }
                m_undo->commit(QStringLiteral("Guide Orientation"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("New Horizontal Guide"))
            return button([this] { m_canvas->newGuide(Qt::Horizontal); });
        if (label == QLatin1String("New Vertical Guide"))
            return button([this] { m_canvas->newGuide(Qt::Vertical); });
        if (label == QLatin1String("Duplicate Guide")) {
            if (selected.isEmpty())
                return false;
            return button([this] { m_canvas->duplicateSelectedGuides(); });
        }
        if (label == QLatin1String("Delete Guide")) {
            if (selected.isEmpty())
                return false;
            return button([this] { m_canvas->deleteSelectedGuides(); });
        }
        if (label == QLatin1String("Space Evenly")) {
            if (selected.size() < 3)
                return false;
            return button([this, selected] {
                m_undo->begin();
                m_publication->distributeGuides(selected);
                m_undo->commit(QStringLiteral("Space Guides Evenly"));
                m_undo->breakMerge();
            });
        }
        if (label == QLatin1String("Sticky")) {
            if (!one)
                return false;
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(one->sticky);
            const QString id = one->id;
            connect(b, &QToolButton::toggled, this, [this, id](bool on) {
                m_undo->begin();
                m_publication->setGuideSticky(id, on);
                m_undo->commit(QStringLiteral("Sticky Guide"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Lock Guides")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_publication->guidesLocked());
            connect(b, &QToolButton::toggled, this, [this](bool on) {
                m_publication->setGuidesLocked(on);
                refreshViewActions();
            });
            return true;
        }
        if (label == QLatin1String("Copy to Page")) {
            if (selected.isEmpty())
                return false;
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->addItem(QStringLiteral("Copy to…"), QVariant());
            for (int i = 0; i < m_publication->pageCount(); ++i) {
                c->addItem(QStringLiteral("Page %1").arg(m_publication->pageNumberText(i)),
                           i);
            }
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            connect(c, &QComboBox::activated, this, [this, c, selected](int index) {
                const QVariant data = c->itemData(index);
                if (!data.isValid())
                    return;
                m_undo->begin();
                if (data.typeId() == QMetaType::Int)
                    m_publication->copyGuidesTo(selected, data.toInt());
                else
                    m_publication->copyGuidesTo(selected, -1, data.toString());
                m_undo->commit(QStringLiteral("Copy Guides to Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Show Ruler Guides"))
            return optionToggle(QStringLiteral("ruler-guides"));
        if (label == QLatin1String("Show Margin Guides"))
            return optionToggle(QStringLiteral("margin-guides"));
        if (label == QLatin1String("Show Row and Column Guides"))
            return optionToggle(QStringLiteral("row-and-column-guides"));
        if (label == QLatin1String("Show Bleed Guides"))
            return optionToggle(QStringLiteral("bleed-guides"));
        if (label == QLatin1String("Layout Guides")) {
            return button([this] {
                if (Dialogs::layoutGuides(this, m_publication, m_undo))
                    refreshStatusBar();
            });
        }
        return false;
    }

    // --- §9.35, a master page being edited ---
    if (rowId == QLatin1String("master-page-nothing-selected-editing-a-master")) {
        const QString editing = m_publication->editingMaster();
        if (label == QLatin1String("Master")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const Doc::Master &m : m_publication->masters())
                c->addItem(m.name, m.id);
            c->setCurrentIndex(c->findData(editing));
            // Editable: this is where a master is renamed (§9.35 control 1).
            connect(c, &QComboBox::activated, this,
                    [this, c](int index) { editMaster(c->itemData(index).toString()); });
            connect(c->lineEdit(), &QLineEdit::editingFinished, this, [this, c, editing] {
                if (c->currentText().isEmpty())
                    return;
                m_undo->begin();
                m_publication->setMasterName(editing, c->currentText());
                m_undo->commit(QStringLiteral("Rename Master Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Dual Master")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            const Doc::Master *m = m_publication->master(editing);
            b->setCheckable(true);
            b->setChecked(m && m->dual);
            connect(b, &QToolButton::toggled, this, [this, editing](bool on) {
                m_undo->begin();
                m_publication->setMasterDual(editing, on);
                m_undo->commit(QStringLiteral("Dual Master Page"));
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("New Master")) {
            return button([this] {
                m_undo->begin();
                const QString id = m_publication->addMaster();
                m_undo->commit(QStringLiteral("New Master Page"));
                m_undo->breakMerge();
                editMaster(id);
            });
        }
        if (label == QLatin1String("Duplicate Master")) {
            return button([this, editing] {
                m_undo->begin();
                const QString id = m_publication->duplicateMaster(editing);
                m_undo->commit(QStringLiteral("Duplicate Master Page"));
                m_undo->breakMerge();
                editMaster(id);
            });
        }
        if (label == QLatin1String("Delete Master")) {
            if (m_publication->masters().size() <= 1)
                return false;
            return button([this, editing] {
                m_undo->begin();
                m_publication->removeMaster(editing);
                m_undo->commit(QStringLiteral("Delete Master Page"));
                m_undo->breakMerge();
                editMaster(QString());
            });
        }
        if (label == QLatin1String("Assign to Pages")) {
            return button([this, editing] {
                // Every page the Pages panel has selected, in one operation —
                // X9's bulk assignment (`X9` p. 10).
                QVector<int> pages;
                if (m_pagesPanel)
                    pages = m_pagesPanel->selectedPages();
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->assignMaster(pages, editing);
                m_undo->commit(QStringLiteral("Assign Master to Pages"));
                m_undo->breakMerge();
                showHint(QStringLiteral("Assigned to %1 page%2.")
                             .arg(pages.size())
                             .arg(pages.size() == 1 ? QString() : QStringLiteral("s")));
            });
        }
        if (label == QLatin1String("Swap Out Master")) {
            QComboBox *c = asCombo();
            if (c) {
                c->addItem(QStringLiteral("Replace with…"), QString());
                for (const Doc::Master &m : m_publication->masters()) {
                    if (m.id != editing)
                        c->addItem(m.name, m.id);
                }
                connect(c, &QComboBox::activated, this, [this, c, editing](int index) {
                    const QString with = c->itemData(index).toString();
                    if (with.isEmpty())
                        return;
                    m_undo->begin();
                    const int changed = m_publication->swapMaster(editing, with);
                    m_undo->commit(QStringLiteral("Swap Out Master Page"));
                    m_undo->breakMerge();
                    showHint(QStringLiteral("Replaced on %1 page%2.")
                                 .arg(changed)
                                 .arg(changed == 1 ? QString() : QStringLiteral("s")));
                    editMaster(with);
                });
                return true;
            }
            return button([this, editing] {
                // Nowhere to choose from: swap for the next master along,
                // which is the only unambiguous reading of one button.
                const QVector<Doc::Master> &masters = m_publication->masters();
                if (masters.size() < 2)
                    return;
                const int at = m_publication->indexOfMaster(editing);
                const QString with = masters.at((at + 1) % masters.size()).id;
                m_undo->begin();
                m_publication->swapMaster(editing, with);
                m_undo->commit(QStringLiteral("Swap Out Master Page"));
                m_undo->breakMerge();
                editMaster(with);
            });
        }
        if (label == QLatin1String("Add Additional Master")) {
            return button([this, editing] {
                QVector<int> pages;
                if (m_pagesPanel)
                    pages = m_pagesPanel->selectedPages();
                if (pages.isEmpty())
                    pages.append(m_publication->currentPageIndex());
                m_undo->begin();
                m_publication->addMasterToPages(pages, editing);
                m_undo->commit(QStringLiteral("Add Additional Master Page"));
                m_undo->breakMerge();
                showHint(QStringLiteral("Added under the masters %1 page%2 already had.")
                             .arg(pages.size())
                             .arg(pages.size() == 1 ? QString() : QStringLiteral("s")));
            });
        }
        if (label == QLatin1String("Layout Guides")) {
            return button([this] { Dialogs::layoutGuides(this, m_publication, m_undo); });
        }
        if (label == QLatin1String("Pages Panel")) {
            QWidget *panel = m_panels.value(QStringLiteral("pages"));
            if (!panel)
                return false;
            return button([this, panel] { showPanel(panel); });
        }
        if (label == QLatin1String("Return to Page"))
            return button([this] { editMaster(QString()); });
        return false;
    }

    // --- §9.6's Pan bar and §9.7's Zoom bar -------------------------------
    // Every control here is the View menu's own command, so the bar and the
    // menu are one set of commands rather than two that can disagree. The
    // Multi-page View split button is the one with no single menu item behind
    // it: it drops down the five the menu has.
    //
    // Both rows are wired from one block because four of §9.6's five controls
    // *are* §9.7's — Zoom, Fit Page, Fit Page Width and Fit Spread — and until
    // JAN-627 this condition named `zoom` alone, so the same four were live
    // under the Zoom tool and dead under Pan. Pan then fell through to
    // `wireContentControl` and `wireObjectControl`, neither of which claims a
    // navigation control, and `refreshContextToolbar` disabled all five: a
    // person who picked the tool for moving around a large page got a row of
    // greyed navigation controls. Go to Page is the one control that is Pan's
    // own.
    if (rowId == QLatin1String("pan") || rowId == QLatin1String("zoom")) {
        static const QHash<QString, QString> kZoomActions = {
            {QStringLiteral("Zoom Out"), QStringLiteral("view.zoom-out")},
            {QStringLiteral("Zoom In"), QStringLiteral("view.zoom-in")},
            {QStringLiteral("Actual Size"), QStringLiteral("view.actual-size")},
            {QStringLiteral("Fit Page"), QStringLiteral("view.fit-page")},
            {QStringLiteral("Fit Page Width"), QStringLiteral("view.fit-page-width")},
            {QStringLiteral("Fit Spread"), QStringLiteral("view.fit-spread")},
            {QStringLiteral("Zoom Selection"), QStringLiteral("view.zoom-selection")},
            {QStringLiteral("Previous Zoom"), QStringLiteral("view.previous-zoom")},
        };
        if (label == QLatin1String("Zoom")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (int percent : {25, 50, 75, 100, 150, 200, 400, 800, 2000})
                c->addItem(QStringLiteral("%1%").arg(percent), percent);
            c->setCurrentText(QStringLiteral("%1%").arg(qRound(m_canvas->zoom() * 100.0)));
            const auto take = [this, c] {
                const QString text = c->currentText().remove(QLatin1Char('%')).trimmed();
                bool ok = false;
                const double percent = text.toDouble(&ok);
                if (ok && percent > 0)
                    m_canvas->setZoom(percent / 100.0);
            };
            connect(c, &QComboBox::activated, this, take);
            connect(c->lineEdit(), &QLineEdit::returnPressed, this, take);
            return true;
        }
        // §9.6 row 5, "1 … page count", default 1. The status bar's own page
        // field is the same command (`setCurrentPageIndex`), and this one is
        // built from the publication each time the bar is — but the bar is not
        // rebuilt for every change that moves the page count, so the range has
        // to be kept in step as well as read.
        //
        // A page *change* does rebuild it: `currentPageChanged` is wired to
        // `refreshContextToolbar`, and `removePages` emits that signal too. A
        // page *insert* does not — `addPage` emits `structureChanged` alone,
        // which reaches `refreshStatusBar` and nothing else, so without the
        // second connection below this field keeps the maximum it was built
        // with and the pages just added cannot be typed at all (JAN-771). The
        // status bar's field has always re-ranged for exactly this reason; see
        // the `m_statusPage` block in `refreshStatusBar`.
        //
        // That rebuild is also why the page change is queued. Setting the index
        // emits `currentPageChanged`, which calls `refreshContextToolbar`,
        // which calls `m_contextBar->clear()` — and that deletes this very spin
        // box while it is still inside its own `valueChanged`. Same hazard and
        // same answer as Path ▸ None above.
        if (label == QLatin1String("Go to Page")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setDecimals(0);
            // Not per keystroke. The page change below rebuilds the bar and
            // deletes this field, so a field that committed on every digit
            // would turn to page 1 on the "1" of "12" and lose the "2" with
            // the widget it was being typed into — broken on any publication
            // that reaches two pages. Off, the value is committed on Return,
            // on focus leaving, and on the step arrows, which are each a
            // finished number. §11.3's spin boxes are set the same way.
            s->setKeyboardTracking(false);
            s->setRange(1, qMax(1, m_publication->pageCount()));
            s->setValue(m_publication->currentPageIndex() + 1);
            // Bound to the spin box, not to the window: the bar is cleared and
            // rebuilt often, and a connection owned by the window would outlive
            // the widget it writes to.
            connect(m_publication, &Doc::Publication::structureChanged, s, [this, s] {
                // Blocked, because widening the range past a clamped value
                // emits `valueChanged`, and that would queue a page change
                // nobody asked for.
                const QSignalBlocker block(s);
                s->setRange(1, qMax(1, m_publication->pageCount()));
                s->setValue(m_publication->currentPageIndex() + 1);
            });
            connect(s, &QDoubleSpinBox::valueChanged, this, [this](double value) {
                const int index = int(qRound(value)) - 1;
                QMetaObject::invokeMethod(
                    this, [this, index] { m_publication->setCurrentPageIndex(index); },
                    Qt::QueuedConnection);
            });
            return true;
        }
        if (const QString id = kZoomActions.value(label); !id.isEmpty()) {
            QAction *a = m_actions.value(id);
            QToolButton *b = asButton();
            if (!a || !b || !m_implemented.contains(id))
                return false;
            b->setDefaultAction(a);
            b->setFixedSize(Tokens::px(QStringLiteral("btn"), 26),
                            Tokens::px(QStringLiteral("btn"), 26));
            return true;
        }
        if (label == QLatin1String("Multi-page View")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            auto *menu = new QMenu(b);
            // The items are §4's own actions, lifted off the View menu rather
            // than copied, so each arrives carrying the sentence buildMenus()
            // put on it. What it does *not* arrive with is anywhere to show it:
            // the flag is a property of this QMenu and not of the action.
            Hints::showOnHover(menu);
            for (const QString &id : {QStringLiteral("view.multi-page-view.1-2"),
                                      QStringLiteral("view.multi-page-view.2-2"),
                                      QStringLiteral("view.multi-page-view.2-3"),
                                      QStringLiteral("view.multi-page-view.3-3"),
                                      QStringLiteral("view.multi-page-view.custom")}) {
                if (QAction *a = m_actions.value(id))
                    menu->addAction(a);
            }
            b->setMenu(menu);
            // The whole button opens the menu (JAN-976); what its face used to
            // do, 2×1, is the first item.
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        return false;
    }

    if (wireContentControl(rowId, label, widget))
        return true;

    return wireObjectControl(rowId, label, widget);
}

// ---------------------------------------------------------------- tools rail

void MainWindow::buildToolsRail()
{
    m_toolsRail = new ToolsRail(QStringLiteral("Tools"), this);
    m_toolsRail->setObjectName(QStringLiteral("toolsRail"));
    m_toolsRail->setOrientation(Qt::Vertical);
    m_toolsRail->setMovable(false);
    m_toolsRail->setIconSize(QSize(Tokens::px(QStringLiteral("icon"), 16),
                                   Tokens::px(QStringLiteral("icon"), 16)));
    // *"drop the left side icons a bit so they dont run into the horizontal
    // icons"* — the rail's first tool sat eight pixels under the context
    // toolbar's last one, which on a column of icons under a row of icons is
    // not a gap, it is a corner.
    //
    // Here and not in `app.qss`, because a QToolBar does not honour a
    // stylesheet `padding` for its layout at all: QToolBarLayout takes its
    // margins from PM_ToolBarItemMargin and PM_ToolBarFrameWidth and never asks
    // the sheet. Measured rather than assumed — the sheet was set to a
    // deliberate `padding: 40px 0 8px 0` and the first tool did not move by one
    // pixel.
    //
    // A spacer and not `layout()->setContentsMargins`, which was the second
    // thing tried and the second thing measured: QToolBarLayout derives all
    // four margins from those same style metrics, so setting the top also
    // replaces the two the style had computed either side, and the rail's
    // icons went flush to its left edge. A blank first item moves the column
    // down and says nothing about the other three.
    auto *railGap = new QWidget(m_toolsRail);
    railGap->setObjectName(QStringLiteral("toolsRailGap"));
    railGap->setFixedHeight(Tokens::px(QStringLiteral("space-4"), 8));
    railGap->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_toolsRail->addWidget(railGap);

    // The tools this phase implements. The rest are on the rail — the rail is
    // the specified rail — but disabled with the phase that brings them.
    QSet<QString> implemented = {
        QStringLiteral("pointer"),       QStringLiteral("pan"),
        QStringLiteral("zoom"),          QStringLiteral("guide"),
        QStringLiteral("frame-text"),    QStringLiteral("artistic-text"),
        QStringLiteral("smart-shapes"),  QStringLiteral("pencil"),
        QStringLiteral("pen"),           QStringLiteral("straight-line"),
        QStringLiteral("lasso"),         QStringLiteral("polygonal-lasso"),
        QStringLiteral("rectangle-select"), QStringLiteral("ellipse-select"),
        QStringLiteral("magic-wand"),
        QStringLiteral("rotate"),
        // JAN-1064: the Brush, which paints a picture's pixels, and JAN-1065
        // the Eraser, which rubs them out.
        QStringLiteral("brush"),         QStringLiteral("eraser"),
        // JAN-1067: the Eyedropper, on the Fill tool's flyout.
        QStringLiteral("eyedropper"),
        QStringLiteral("mesh-warp"),     QStringLiteral("picture-frame"),
        QStringLiteral("picture"),       QStringLiteral("square-crop"),
        QStringLiteral("irregular-crop"), QStringLiteral("qr-code"),
        // `P6`'s three (§16.3: Fill, Transparency and Shadow are on the rail).
        QStringLiteral("fill"),          QStringLiteral("transparency"),
        QStringLiteral("shadow"),
        // `P7`'s six: §7.1's Table flyout and its Connector flyout, all drawn
        // out on the canvas by CanvasContent.cpp (parity F).
        QStringLiteral("table"),         QStringLiteral("chart"),
        QStringLiteral("calendar"),      QStringLiteral("connector"),
        QStringLiteral("elbow-connector"), QStringLiteral("connection-point"),
        // §9.32's Hyperlink tool: a click gives the object it hits a link
        // (parity I). It draws nothing, which is why it is the one tool here
        // with no gesture of its own.
        QStringLiteral("hyperlink"),
    };
    // §9.16's fourteen frame shapes are all live, because they are one tool
    // drawing a different outline — so the list comes from the frame table
    // rather than being written out again here (`P5`, parity G).
    for (const Pic::FrameShape &frame : Pic::frameShapes())
        implemented.insert(frame.id);
    // The Smart Shapes flyout's 24 members are all live, because they are one
    // tool drawing a different shape — so the list comes from the shape table
    // rather than being written out again here.
    for (const Doc::Shapes::Definition &d : Doc::Shapes::all())
        implemented.insert(d.id);

    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator) {
            m_toolsRail->addSeparator();
            continue;
        }
        auto *b = new QToolButton(m_toolsRail);
        b->setObjectName(QStringLiteral("tool:%1").arg(slot.id));
        b->setCheckable(true);
        b->setAutoRaise(true);
        const int btn = Tokens::px(QStringLiteral("btn"), 26);
        b->setFixedSize(btn, btn);
        const QIcon icon = Icons::icon(slot.icon);
        if (icon.isNull())
            b->setText(slot.label.left(1));
        else
            b->setIcon(icon);

        // The sentence §12.2's Hintline has always had for this tool, on the
        // hover hint as well. It said "Pointer (P)" here and "Click to select.
        // Drag a handle to resize" one region lower, and a person deciding
        // which tool to reach for is hovering, not holding one already.
        const QString hint = Hints::forTool(slot.id, slot.label);
        QString tip = hint;
        if (!slot.key.isEmpty())
            tip += QStringLiteral(" (%1)").arg(slot.key);
        Hints::seat(b, slot.label, hint);
        b->setToolTip(tip);
        b->setStatusTip(UiSpec::toolHint(slot.id));


        const QString id = slot.id;
        b->setEnabled(implemented.contains(id)
                      || std::any_of(slot.members.cbegin(), slot.members.cend(),
                                     [&implemented](const UiSpec::ToolMember &m) {
                                         return implemented.contains(m.id);
                                     }));
        if (!b->isEnabled())
            b->setToolTip(QStringLiteral("%1 — %2").arg(tip, phaseFor(id)));

        connect(b, &QToolButton::clicked, this, [this, id] { chooseTool(id); });

        if (slot.flyout && !slot.members.isEmpty()) {
            // The flyout is a row of icons that opens on hover (JAN-996), and
            // the slot is a plain button again: Jan, 23 Dec, *"the submenus
            // should flyout on hover over the icon, and not by clicking it.
            // Also, the flyout should be a row of icons, not a menu list, with
            // hint tips... that way all the flyout icons can be chosen, as well
            // as the original one in the actual iconbar"*. That replaces
            // JAN-976's one click opening a menu, which had in turn replaced
            // JAN-509's split button and its tiny v. The hints are the 56
            // members' own sentences the menu carried (JAN-770), now on the
            // icons, with the name first because an icon does not say it.
            QVector<ToolFlyout::Item> items;
            for (const UiSpec::ToolMember &m : slot.members) {
                items.append({m.id, m.label, m.icon, Hints::forTool(m.id, m.label),
                              m.id == slot.id ? slot.key : QString(),
                              implemented.contains(m.id)});
            }
            auto *row = new ToolFlyout(b, items, this);
            connect(row, &ToolFlyout::chosen, this, [this](const QString &member) {
                chooseTool(member);
            });
            connect(b, &QToolButton::clicked, row, &ToolFlyout::dismiss);
            m_toolFlyouts.append(row);
        }

        if (!slot.key.isEmpty()) {
            auto *shortcut = new QAction(this);
            shortcut->setShortcut(QKeySequence(slot.key));
            shortcut->setEnabled(b->isEnabled());
            connect(shortcut, &QAction::triggered, this, [this, id] { chooseTool(id); });
            addAction(shortcut);
        }

        m_toolButtons.insert(slot.id, b);
        m_toolsRail->addWidget(b);
    }

    addToolBar(Qt::LeftToolBarArea, m_toolsRail);
}

void MainWindow::setTool(const QString &id)
{
    // The rail's id and the canvas's tool are not the same vocabulary: the rail
    // names a slot or one of its flyout members ("ellipse"), the canvas names
    // a behaviour ("smart-shapes" drawing an ellipse). This is the one place
    // the two are mapped.
    m_tool = id;
    const bool antsBefore = m_canvas && m_canvas->hasPixelSelection();
    QString canvasTool = id;
    QString shapeId;
    QString frameShape;

    // The Smart Shapes slot's 24 flyout members are all the same canvas tool
    // drawing a different shape, which is why the rail's id and the shape's id
    // are the same string here (§7, docs/ICONS.md's shape set).
    if (Doc::Shapes::find(id) || id == QLatin1String("smart-shapes")) {
        canvasTool = QStringLiteral("smart-shapes");
        shapeId = id == QLatin1String("smart-shapes") ? QStringLiteral("rectangle") : id;
    } else if (Pic::frameShape(id) || id == QLatin1String("picture-frame")) {
        // The fourteen frame members are one canvas tool drawing a different
        // outline, exactly as the 24 Smart Shapes are.
        canvasTool = QStringLiteral("picture-frame");
        frameShape = id == QLatin1String("picture-frame") ? QStringLiteral("rectangle-frame")
                                                          : id;
    }

    if (m_canvas) {
        // Armed by chooseTool() for the Picture tool, and by nothing else: any
        // other tool must not put that photograph into the frame it draws.
        m_canvas->setPendingPicture(QString());
        if (!shapeId.isEmpty())
            m_canvas->setShapeId(shapeId);
        if (!frameShape.isEmpty())
            m_canvas->setFrameShape(frameShape);
        m_canvas->setTool(canvasTool);
    }

    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(id);
    for (auto it = m_toolButtons.cbegin(); it != m_toolButtons.cend(); ++it)
        it.value()->setChecked(slot && slot->id == it.key());
    for (ToolFlyout *row : std::as_const(m_toolFlyouts))
        row->setCurrent(id);

    refreshContextToolbar();
    refreshStatusBar();
    QString hint = UiSpec::toolHint(id);
    if (hint.isEmpty() && slot)
        hint = UiSpec::toolHint(slot->id);
    // JAN-1076: "the crop button does nothing". A crop tool chosen with no
    // picture selected only arms itself, and one chosen with ants either crops
    // to them or cannot — so the line says which, rather than the tool's
    // general sentence over a canvas that has not changed.
    if (m_canvas
        && (id == QLatin1String("square-crop") || id == QLatin1String("irregular-crop"))) {
        if (antsBefore && !m_canvas->hasPixelSelection())
            hint = QStringLiteral("Cropped to the selection. Drag the handles to adjust the "
                                  "crop; Undo puts it back.");
        else if (antsBefore)
            hint = QStringLiteral("Cannot crop to this selection: the picture is locked, or "
                                  "the selection is smaller than a point.");
        else if (pictureTarget().isEmpty())
            hint = QStringLiteral("Click a picture to crop it, then drag its handles. "
                                  "Marching ants on a picture crop to the ants at once.");
    }
    showHint(hint);
}

void MainWindow::chooseTool(const QString &id)
{
    setTool(id);
    // The Picture tool asks for the file first and then places it, as X9's
    // does (Insert ▸ Picture ▸ From File, then the placement cursor). Without
    // a file it would only draw the empty frame the Picture Frame tool is
    // for, so cancelling goes back to the Pointer (JAN-1051). It is here and
    // not in setTool() because a dialog belongs to a person choosing the
    // tool, not to the code that sets one.
    if (id != QLatin1String("picture") || !m_canvas)
        return;
    QSize pixels;
    const QString path = choosePictureFile(&pixels);
    if (path.isEmpty()) {
        setTool(QStringLiteral("pointer"));
        return;
    }
    m_canvas->setPendingPicture(path);
    showHint(QStringLiteral("Drag to place %1 at a size, or click to place it at full size.")
                 .arg(QFileInfo(path).fileName()));
}

// -------------------------------------------------------------- studio dock

void MainWindow::buildStudio()
{
    // One dock per specified group, each a tab bar of its panels, in the order
    // §11 lists them (§12's docking rules).
    QList<QDockWidget *> docks;
    QList<int> heights;
    bool bannered = false;
    for (const UiSpec::DockGroup &group : UiSpec::dockGroups()) {
        auto *dock = new QDockWidget(group.group, this);
        dock->setObjectName(QStringLiteral("studio:%1").arg(group.group));
        dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
        // **No stock dock features at all, and that is the whole of JAN-504.**
        //
        // `DockWidgetFloatable` was already off: it makes a torn-off group a
        // *desktop window*, and a Wayland client cannot position one of those —
        // Hyprland tiled it beside the publication and its title bar could not
        // be dragged a pixel (JAN-269). §12.1's float is `StudioDock`'s own
        // instead, a frameless child of the canvas area, which is Qt's
        // arithmetic and owes the compositor nothing. `DockWidgetClosable` was
        // off because the stock close box lives on the stock title bar and
        // `StudioDock` replaces that bar; the replacement carries Close itself
        // (JAN-270).
        //
        // `DockWidgetMovable` goes now. It is the **tear-off**: the feature that
        // lets the title bar be dragged, and the one Jan has been fighting ever
        // since — *"I am fed up with this. Forget it and stop the 'tear off'
        // feature... just leave it at the 'float' icon and implenent the \<
        // icon to move the block to the left tab"* (JAN-443, closing JAN-361).
        // Dropping it takes the drag, the ghost outline and the
        // double-click-to-float with it, because Qt gates all three on this one
        // flag — so a press on a group's title bar now does nothing at all.
        //
        // The left column stays allowed above, because it is still reachable:
        // `StudioDock::setSide()` is the `<` Jan asked for, and
        // `addDockWidget()` has never needed a feature flag to move a dock the
        // mouse no longer can.
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);

        // The panels as tabs down the group's outer edge, like the side of a
        // book (JAN-1010); StudioTabs says why, and StudioDock keeps the edge
        // on the outside when `<` or `>` moves the group across.
        auto *tabs = new StudioTabs(dock);
        tabs->setOuterEdge(group.side);

        for (const QString &name : group.tabs) {
            const UiSpec::Panel *panel = UiSpec::panel(name);

            // The panels this phase owns are real widgets rather than the
            // specification's controls built and disabled. Everything else in
            // the Studio is still the specified panel, inert until its phase.
            QWidget *built = nullptr;
            if (name == QLatin1String("Pages")) {
                m_pagesPanel = new PagesPanel(tabs);
                connect(m_pagesPanel, &PagesPanel::publicationSetupRequested, this,
                        [this] { publicationSetupDialog(); });
                connect(m_pagesPanel, &PagesPanel::pageManagerRequested, this, [this] {
                    Dialogs::pageManager(this, m_publication, m_undo);
                });
                connect(m_pagesPanel, &PagesPanel::pagePropertiesRequested, this, [this] {
                    Dialogs::pageProperties(this, m_publication, m_undo);
                });
                connect(m_pagesPanel, &PagesPanel::masterEditRequested, this,
                        [this](const QString &id) { editMaster(id); });
                built = m_pagesPanel;
            } else if (name == QLatin1String("Layers")) {
                m_layersPanel = new LayersPanel(tabs);
                built = m_layersPanel;
            } else if (name == QLatin1String("Preflight")) {
                m_preflightPanel = new PreflightPanel(tabs);
                connect(m_preflightPanel, &PreflightPanel::goToObject, this,
                        &MainWindow::goToObject);
                connect(m_preflightPanel, &PreflightPanel::fullReportRequested, this,
                        [this] { showPreflight(); });
                // §13's dot lights from the panel's report rather than from a
                // check of its own.
                connect(m_preflightPanel, &PreflightPanel::reportChanged, this, [this] {
                    m_preflightCurrent = true;
                    refreshPreflightDot();
                });
                built = m_preflightPanel;

            } else if (name == QLatin1String("Character")) {
                m_characterPanel = new CharacterPanel(tabs);
                built = m_characterPanel;
            } else if (name == QLatin1String("Paragraph")) {
                m_paragraphPanel = new ParagraphPanel(tabs);
                connect(m_paragraphPanel, &ParagraphPanel::bulletsRequested, this,
                        [this] { TextDialogs::bulletsAndNumbering(this, m_canvas); });
                connect(m_paragraphPanel, &ParagraphPanel::tabsRequested, this,
                        [this] { TextDialogs::tabs(this, m_canvas); });
                // The same call the Format menu's Baseline Grid… makes, and
                // deliberately not a second copy of the dialog: §11.3's panel
                // button was the only piece that was missing (JAN-825).
                connect(m_paragraphPanel, &ParagraphPanel::baselineGridRequested, this,
                        [this] { TextDialogs::baselineGrid(this, m_publication, m_undo); });
                built = m_paragraphPanel;
            } else if (name == QLatin1String("Text Styles")) {
                m_textStylesPanel = new TextStylesPanel(tabs);
                // Wired the way the Baseline Grid button above is, and for the
                // same reason: the panel asks and the window opens it, so the
                // Format menu's route and the panel's are one call and not two
                // copies of a dialog (JAN-823).
                connect(m_textStylesPanel, &TextStylesPanel::modifyStyleRequested, this,
                        [this](const QString &style) {
                            TextDialogs::modifyTextStyle(this, m_publication, m_undo, style);
                        });
                connect(m_textStylesPanel, &TextStylesPanel::paletteRequested, this, [this] {
                    TextDialogs::textStylePalette(this, m_publication, m_undo);
                });
                built = m_textStylesPanel;
            } else if (name == QLatin1String("Fonts")) {
                m_fontsPanel = new FontsPanel(tabs);
                // Hovering a font previews it in the text on the page
                // (`X9` p. 60). The preview is not an edit: it is applied to
                // the story, drawn, and taken away again by the next hover,
                // and it never goes through undo.
                connect(m_fontsPanel, &FontsPanel::previewRequested, this,
                        [this](const QString &family) { previewFont(family); });
                built = m_fontsPanel;
            } else if (name == QLatin1String("Transform")) {
                m_transformPanel = new TransformPanel(tabs);
                built = m_transformPanel;
            } else if (name == QLatin1String("Align")) {
                m_alignPanel = new AlignPanel(tabs);
                built = m_alignPanel;

            } else if (name == QLatin1String("Colour")) {
                m_colourPanel = new InkColourPanel(tabs);
                built = m_colourPanel;
            } else if (name == QLatin1String("Swatches")) {
                m_swatchesPanel = new SwatchesPanel(tabs);
                connect(m_swatchesPanel, &SwatchesPanel::replaceColourRequested, this,
                        [this](const Ink::Colour &from) {
                            ColourDialogs::replaceColour(this, m_publication, m_undo, from);
                        });
                connect(m_swatchesPanel, &SwatchesPanel::editSwatchRequested, this,
                        [this](const QString &swatchName) {
                            // Editing a swatch is choosing its colour again,
                            // and then replacing every use of the old one —
                            // which is what makes a *global* colour global.
                            if (!m_publication)
                                return;
                            const Ink::Colour was =
                                m_publication->palette().colourOf(swatchName);
                            bool ok = false;
                            const Ink::Colour now = ColourDialogs::selectColour(
                                this, was, m_publication, swatchName, &ok);
                            if (!ok || now == was)
                                return;
                            m_undo->begin();
                            Ink::Palette palette = m_publication->palette();
                            palette.add(Ink::Swatch{swatchName, now, true});
                            m_publication->setPalette(palette);
                            m_publication->replaceColour(was, now);
                            m_undo->commit(QStringLiteral("Edit Swatch"));
                            m_undo->breakMerge();
                        });
                built = m_swatchesPanel;
            } else if (name == QLatin1String("Line")) {
                m_linePanel = new LinePanel(tabs);
                built = m_linePanel;
            } else if (name == QLatin1String("Transparency")) {
                m_transparencyPanel = new InkTransparencyPanel(tabs);
                built = m_transparencyPanel;
            } else if (name == QLatin1String("Styles")) {
                m_stylesPanel = new StylesPanel(tabs);
                connect(m_stylesPanel, &StylesPanel::saveStyleRequested, this, [this] {
                    const QStringList ids = colourTargets();
                    if (!ids.isEmpty())
                        ColourDialogs::saveObjectStyle(this, m_publication, m_undo,
                                                       ids.first());
                });
                built = m_stylesPanel;
            } else if (name == QLatin1String("Schemes")) {
                m_schemesPanel = new SchemesPanel(tabs);
                connect(m_schemesPanel, &SchemesPanel::editSchemeRequested, this,
                        [this] { ColourDialogs::colourSchemes(this, m_publication, m_undo); });
                built = m_schemesPanel;
            } else if (name == QLatin1String("Assets")) {
                // §11.1's group 4, which is JAN-509's left-hand column. These
                // three are *constructed* here, with the other eighteen, and
                // wired in `wireAssetPanels()` after the window has its menus:
                // their connects reach for actions and dialogs that do not
                // exist yet at this point in the constructor. That is the only
                // reason the wiring is not inline like every branch above it.
                m_assetsPanel = new AssetsPanel(tabs);
                built = m_assetsPanel;
            } else if (name == QLatin1String("Gallery")) {
                m_galleryPanel = new GalleryPanel(tabs);
                built = m_galleryPanel;
            } else if (name == QLatin1String("How To")) {
                m_howToPanel = new HowToPanel(tabs);
                built = m_howToPanel;
            } else if (name == QLatin1String("Templates")) {
                // The Startup Assistant's Templates route, for when the
                // Assistant is closed or switched off (JAN-1018). Starting
                // goes through the same `startFrom()` the Assistant's does.
                m_templatesPanel = new TemplatesPanel(tabs);
                connect(m_templatesPanel, &TemplatesPanel::startRequested, this,
                        [this](const QString &id, const QString &themeId) {
                            startFrom(TemplateList::choiceFor(id, themeId));
                        });
                connect(m_templatesPanel, &TemplatesPanel::themeColoursRequested, this,
                        [this] {
                            if (QAction *a = m_actions.value(QStringLiteral("file.theme-colours")))
                                a->trigger();
                        });
                built = m_templatesPanel;
            }
            if (!built) {
                auto *page = new QWidget(tabs);
                auto *layout = new QVBoxLayout(page);
                const int pad = Tokens::px(QStringLiteral("space-4"), 8);
                layout->setContentsMargins(pad, pad, pad, pad);
                layout->setSpacing(Tokens::px(QStringLiteral("space-3"), 6));

                if (panel) {
                    for (const UiSpec::Control &c : panel->controls) {
                        QWidget *w = widgetForControl(c, page);
                        w->setObjectName(QStringLiteral("panel:%1:%2").arg(panel->id, c.label));
                        if (c.type != QLatin1String("sep") && c.type != QLatin1String("label")) {
                            auto *row = new QWidget(page);
                            auto *rowLayout = new QHBoxLayout(row);
                            rowLayout->setContentsMargins(0, 0, 0, 0);
                            rowLayout->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));
                            auto *label = new QLabel(c.label, row);
                            label->setMinimumWidth(80);
                            rowLayout->addWidget(label);
                            rowLayout->addWidget(w, 1);
                            layout->addWidget(row);
                        } else {
                            layout->addWidget(w);
                        }
                        w->setEnabled(false);
                    }
                }
                layout->addStretch(1);
                built = page;
            }

            // Every panel is scrolled, the ones built for real as well as the
            // ones still generated from the specification. A tab widget's
            // minimum height is that of its tallest page, so an unscrolled
            // panel makes its whole dock unshrinkable — and three docks that
            // each refuse to shrink do not fit the Studio column, which
            // QDockAreaLayout answers by *overlapping* them rather than by
            // clipping. That is the ghost rows the panel above paints over the
            // panel below (JAN-200). It is also what keeps a long form — every
            // line property, every channel of a colour model — from making the
            // Studio wider than §11.1's `--region-studio`.
            auto *scroll = new QScrollArea(tabs);
            scroll->setWidget(built);
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            // What `app.qss` paints the panel's interior by (JAN-1012) — see
            // the `studioPanel` rule there. The attribute because a stylesheet
            // background on a plain QWidget subclass is only drawn with it:
            // the rule matching turns the panel's own fill off, and without
            // this nothing paints in its place.
            scroll->setProperty("studioPanel", true);
            built->setAttribute(Qt::WA_StyledBackground, true);
            // A label and no icon: the edge tabs are words, as in Jan's PagePlus
            // picture, and an icon in each would make a six-tab group 130px
            // taller than its column can give it (JAN-1010).
            const int index = tabs->addTab(scroll, name);
            m_panels.insert(panel ? panel->id : name.toLower(), built);
            // The scroll area is what the tab strip holds, so it is the page
            // View ▸ Studio takes away and puts back.
            rememberPanelSite(panel, name, scroll, tabs, index);
        }

        // The tab strip in a wrapper rather than straight into the dock, so
        // JAN-270's edge has something to be drawn on: Qt reserves no layout
        // space for a stylesheet border on a QDockWidget, and a border with no
        // space reserved for it is painted over by the first child.
        // `app.qss`'s `#dockGroup` is the paint; the margin here is the room.
        // A visible edge round a panel is a deliberate exception to the flat
        // look's "no border anywhere in the ladder" — Jan has now asked for one
        // four times, and JAN-461 is the ask that said what was wrong with the
        // first three: a hairline of a tone step is not an edge. It is
        // `--region-seam` of the icon bars' own grey now — JAN-361, where he
        // asked for the dock's borders and the bars to match — and the
        // amendment is recorded in UI-SPEC §12.6 and in `app/src/app/Flat.h`.
        auto *groupBody = new QWidget(dock);
        groupBody->setObjectName(QStringLiteral("dockGroup"));
        groupBody->setAttribute(Qt::WA_StyledBackground, true);
        auto *groupLayout = new QVBoxLayout(groupBody);
        const int edge = Tokens::px(QStringLiteral("region-seam"), 4);
        groupLayout->setContentsMargins(edge, edge, edge, edge);
        groupLayout->setSpacing(0);
        // The app's banner over the left-hand tab bar, once: on the first
        // group §11.1 starts on the left (JAN-983, Jan's Sites-2). PanelBanner
        // says why it lives in here and why it asks for no width.
        if (!bannered && group.side == Qt::LeftDockWidgetArea) {
            groupLayout->addWidget(new PanelBanner(groupBody));
            bannered = true;
        }
        groupLayout->addWidget(tabs);

        dock->setWidget(groupBody);
        // §11.1's Side column, and before JAN-509 this was `Right` written out
        // for every group. The left area has been in `setAllowedAreas` above
        // the whole time and `StudioDock::setSide()` has moved a group into it
        // since JAN-504 — what was missing was a group that *starts* there, so
        // a fresh profile came up with an empty left edge and Jan went on
        // asking for "the (still not there) left tab".
        //
        // `dock->setProperty` keeps the side on the widget, because
        // `migrateDockAreas()` has to know where a group belongs after a
        // restored layout that predates it has had its say.
        dock->setProperty("studioSide", int(group.side));
        addDockWidget(group.side, dock);
        // §12.1's float and §12.2's side, on a title bar of our own. The
        // canvas area is the float host and not the window: a float is a child
        // widget there, for the reason StudioDock.h sets out at length.
        m_studioDocks.append(new StudioDock(dock, m_canvasArea, this));
        docks.append(dock);
        // "flex, min 180px" parses to 180, so a flexible group asks for its
        // minimum and the layout gives it the slack.
        heights.append(group.defaultHeight > 0 ? group.defaultHeight : 180);
    }

    // The specified heights, applied through the dock layout rather than by
    // resizing the docks behind its back: a QDockWidget in a main window is
    // laid out by QMainWindowLayout, so a resize() on one is either ignored or
    // leaves the layout holding a geometry it did not choose.
    //
    // A column at a time since JAN-509, because the two are not the same
    // width: `--region-studio` is what §11.1 pins the right-hand property
    // panels to, and the left column is as wide as the widest browser in it
    // asks for in §11.1's third table — which is the one number that entry
    // still exists to carry. Splitting the vertical pass the same way is not
    // strictly needed, but a `resizeDocks` whose list spans two dock areas is
    // asking one layout about another's slack, and the heights are per column
    // anyway.
    const int studio = Tokens::px(QStringLiteral("region-studio"), 320);
    int browser = 0;
    for (const UiSpec::RailPanel &p : UiSpec::railPanels())
        browser = qMax(browser, p.defaultWidth);
    for (const Qt::DockWidgetArea side : {Qt::LeftDockWidgetArea, Qt::RightDockWidgetArea}) {
        QList<QDockWidget *> column;
        QList<int> columnHeights;
        for (int i = 0; i < docks.size(); ++i) {
            if (Qt::DockWidgetArea(docks.at(i)->property("studioSide").toInt()) == side) {
                column.append(docks.at(i));
                columnHeights.append(heights.at(i));
            }
        }
        if (column.isEmpty())
            continue;
        const int width = side == Qt::LeftDockWidgetArea && browser > 0 ? browser : studio;
        resizeDocks(column, QList<int>(column.size(), width), Qt::Horizontal);
        resizeDocks(column, columnHeights, Qt::Vertical);
    }
    // And the gap between two groups resizes them, now that there is no
    // chevron to fold one away (JAN-983).
    StudioDock::enableSeparatorResize(this);

    buildBottomDock();
}

void MainWindow::fitStudioColumnsSoon()
{
    QTimer::singleShot(0, this, [this] { StudioDock::fitColumns(this, m_studioDocks); });
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    if (!event->spontaneous() && !m_studioFitted) {
        m_studioFitted = true;
        fitStudioColumnsSoon();
    }
}

StudioDock *MainWindow::studioDock(const QString &group) const
{
    for (StudioDock *dock : m_studioDocks) {
        if (dock->groupName() == group)
            return dock;
    }
    return nullptr;
}

void MainWindow::buildBottomDock()
{
    // §12's bottom dock: one group per publication mode, collapsed by
    // default. Built here rather than in buildStudio()'s loop because it docks
    // along the bottom and because its panels are the data ones — Chart Data,
    // Charts and Images — which belong to a different part of the window than
    // the Studio's three columns.
    for (const UiSpec::DockGroup &group : UiSpec::bottomDockGroups()) {
        auto *dock = new QDockWidget(group.group, this);
        dock->setObjectName(QStringLiteral("bottomDock:%1").arg(group.group));
        dock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);
        // Not floatable, for the Wayland reason buildStudio() gives in full.
        // The bottom dock's own collapse is §12.3's 12px grip rather than a
        // chevron, so it keeps the stock title bar.
        dock->setFeatures(QDockWidget::DockWidgetMovable
                          | QDockWidget::DockWidgetClosable);

        auto *tabs = new QTabWidget(dock);
        tabs->setTabPosition(QTabWidget::North);
        tabs->setDocumentMode(true);

        for (const QString &name : group.tabs) {
            const UiSpec::Panel *panel = UiSpec::panel(name);
            QWidget *built = nullptr;
            if (name == QLatin1String("Images")) {
                m_imagesPanel = new ImagesPanel(tabs);
                connect(m_imagesPanel, &ImagesPanel::goToObject, this, &MainWindow::goToObject);
                connect(m_imagesPanel, &ImagesPanel::updateRequested, this,
                        &MainWindow::updateChangedPictures);
                built = m_imagesPanel;
            } else if (name == QLatin1String("Chart Data")) {
                m_chartDataPanel = new ChartDataPanel(tabs);
                built = m_chartDataPanel;
            } else if (name == QLatin1String("Charts")) {
                m_chartsPanel = new ChartsPanel(tabs);
                built = m_chartsPanel;
            } else if (name == QLatin1String("Story")) {
                m_storyPanel = new StoryPanel(tabs);
                connect(m_storyPanel, &StoryPanel::openRequested, this,
                        [this](const QString &, const Text::Caret &) { editStory(); });
                built = m_storyPanel;
            }
            if (!built) {
                // A panel no phase has built yet: the specified controls,
                // built and disabled, which is the rule the whole window
                // follows.
                auto *page = new QWidget(tabs);
                auto *layout = new QVBoxLayout(page);
                const int pad = Tokens::px(QStringLiteral("space-4"), 8);
                layout->setContentsMargins(pad, pad, pad, pad);
                if (panel) {
                    for (const UiSpec::Control &c : panel->controls) {
                        QWidget *w = widgetForControl(c, page);
                        w->setObjectName(
                            QStringLiteral("panel:%1:%2").arg(panel->id, c.label));
                        w->setEnabled(false);
                        layout->addWidget(w);
                    }
                }
                layout->addStretch(1);
                built = page;
            }
            const int index = tabs->addTab(built, name);
            if (panel && !panel->tabIcon.isEmpty()) {
                const QIcon icon = Icons::tabIcon(panel->tabIcon);
                if (!icon.isNull())
                    tabs->setTabIcon(index, icon);
            }
            m_panels.insert(panel ? panel->id : name.toLower(), built);
            rememberPanelSite(panel, name, built, tabs, index);
        }

        dock->setWidget(tabs);
        addDockWidget(Qt::BottomDockWidgetArea, dock);
        // "default: collapsed" — present, tabbed and out of the way until
        // somebody wants it.
        dock->hide();
    }
}

// ------------------------------------------------------------ canvas + rulers

void MainWindow::buildCanvasArea()
{
    m_canvas = new CanvasView(this);
    m_hRuler = new Ruler(Qt::Horizontal, m_canvas, this);
    m_vRuler = new Ruler(Qt::Vertical, m_canvas, this);

    // The corner between the two rulers. Clicking it switches the canvas
    // between the mouse pointer and the crosshair — the same preference as
    // Options ▸ Layout's "Crosshair cursor", so the two cannot disagree and
    // the choice survives a restart (JAN-992). Dragging it sets a new zero
    // point and double-clicking it puts the zero back (§13.1).
    auto *corner = new RulerCorner(m_canvas, this);
    m_rulerCorner = corner;
    corner->setObjectName(QStringLiteral("rulerCorner"));
    corner->setFixedSize(m_vRuler->width(), m_hRuler->height());
    connect(corner, &QToolButton::clicked, this, [this] {
        App::Preferences p = App::preferences();
        p.crosshairCursor = !p.crosshairCursor;
        App::setPreferences(p);
        m_canvas->setViewOption(QStringLiteral("crosshair"), p.crosshairCursor);
        refreshRulerCorner();
    });
    connect(corner, &RulerCorner::originDragged, this,
            [this](const QPointF &at) { m_canvas->setRulerOrigin(at); });
    connect(corner, &RulerCorner::originReset, this,
            [this] { m_canvas->setRulerOrigin(QPointF()); });

    m_canvasArea = new QWidget(this);
    m_canvasArea->setObjectName(QStringLiteral("canvasArea"));
    m_canvasArea->setAttribute(Qt::WA_StyledBackground, true);
    auto *grid = new QGridLayout(m_canvasArea);
    // The cap: `--region-cap` held back off the top and the left of the ruler
    // block, so the rulers do not begin in the pixel below the context toolbar
    // and the pixel beside the Tools rail. Jan asked for it in those terms —
    // "the ruler top and left need a cap between them and the icons" — and it
    // is a margin rather than a border because what fills it is the canvas
    // area's own background (`#canvasArea` in app.qss), which means the cap
    // ends where the chrome ends with nothing drawn to say so. Right and bottom
    // stay at nothing: those edges are the Studio's own band and the status
    // bar's seam, which are already there.
    const int cap = Tokens::px(QStringLiteral("region-cap"), 4);
    grid->setContentsMargins(cap, cap, 0, 0);
    grid->setSpacing(0);
    grid->addWidget(corner, 0, 0);
    grid->addWidget(m_hRuler, 0, 1);
    grid->addWidget(m_vRuler, 1, 0);
    grid->addWidget(m_canvas, 1, 1);
    grid->setRowStretch(1, 1);
    grid->setColumnStretch(1, 1);

    // Speaker notes (JAN-1089): one field under the page for the page on the
    // canvas, kept in the file and shown to the speaker by View ▸ Present.
    // Never printed — the renderer does not know they exist.
    m_pageNotesRow = new QWidget(m_canvasArea);
    m_pageNotesRow->setObjectName(QStringLiteral("pageNotesRow"));
    auto *notesLayout = new QHBoxLayout(m_pageNotesRow);
    notesLayout->setContentsMargins(cap, cap, cap, cap);
    auto *notesLabel = new QLabel(QStringLiteral("Notes"), m_pageNotesRow);
    notesLabel->setObjectName(QStringLiteral("pageNotesLabel"));
    notesLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_pageNotes = new QPlainTextEdit(m_pageNotesRow);
    m_pageNotes->setObjectName(QStringLiteral("pageNotes"));
    m_pageNotes->setPlaceholderText(
            QStringLiteral("Speaker notes for this page: you see them when you present "
                           "(View ▸ Present), and they are never printed or published"));
    m_pageNotes->setTabChangesFocus(true);
    m_pageNotes->setToolTip(m_pageNotes->placeholderText());
    {
        const QFontMetrics fm(m_pageNotes->font());
        m_pageNotes->setFixedHeight(fm.lineSpacing() * 3 + 12);
    }
    notesLabel->setBuddy(m_pageNotes);
    // Qt's own Cut / Copy / Paste menu, with a hint on every item: Qt sets
    // none, and the app's "Delete" means the page, not the notes' text.
    m_pageNotes->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_pageNotes, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
        QMenu *menu = m_pageNotes->createStandardContextMenu();
        menu->setAttribute(Qt::WA_DeleteOnClose);
        Hints::showOnHover(menu);
        static const QHash<QString, QString> tips = {
            {QStringLiteral("Undo"), QStringLiteral("Take back the last change to the notes")},
            {QStringLiteral("Redo"), QStringLiteral("Make the change to the notes again")},
            {QStringLiteral("Cut"), QStringLiteral("Take the selected notes text out and put it on the clipboard")},
            {QStringLiteral("Copy"), QStringLiteral("Put the selected notes text on the clipboard")},
            {QStringLiteral("Paste"), QStringLiteral("Put the clipboard's text into the notes")},
            {QStringLiteral("Delete"), QStringLiteral("Remove the selected notes text")},
            {QStringLiteral("Select All"), QStringLiteral("Select all of this page's notes")},
        };
        for (QAction *a : menu->actions()) {
            const QString name = a->text().section(QLatin1Char('\t'), 0, 0).remove(QLatin1Char('&'));
            a->setToolTip(tips.value(name, QStringLiteral("%1 in this page's notes").arg(name)));
        }
        // For a scroll area the position is in the viewport's coordinates.
        menu->popup(m_pageNotes->viewport()->mapToGlobal(at));
    });
    notesLayout->addWidget(notesLabel);
    notesLayout->addWidget(m_pageNotes, 1);
    grid->addWidget(m_pageNotesRow, 2, 0, 1, 2);
    connect(m_pageNotes, &QPlainTextEdit::textChanged, this, [this] {
        if (m_fillingNotes || !m_publication || !m_undo || m_publication->isEditingMaster())
            return;
        const int index = m_publication->currentPageIndex();
        if (index < 0 || index >= m_publication->pageCount())
            return;
        // One undo step per run of typing on one page.
        m_undo->begin();
        m_publication->setPageNotes(index, m_pageNotes->toPlainText());
        m_undo->commit(QStringLiteral("Edit Notes"),
                       QStringLiteral("page-notes:") + m_publication->page(index).id);
    });

    // The canvas and §14.27's Print/PDF Preview, one at a time. The preview
    // is a *mode* and not a window, so it replaces the canvas here rather
    // than floating over it — which is what lets it have toolbars of its own
    // above the sheet.
    m_centre = new QStackedWidget(this);
    m_centre->setObjectName(QStringLiteral("centre"));
    m_centre->addWidget(m_canvasArea);
    setCentralWidget(m_centre);

    connect(m_canvas, &CanvasView::pointerMoved, this, [this](const QPointF &page) {
        m_hRuler->setPointerPosition(page.x());
        m_vRuler->setPointerPosition(page.y());
        m_pointerPage = page;
        m_hasPointerPage = true;
        refreshStatusBar();
    });
    connect(m_canvas, &CanvasView::pointerLeft, this, [this] {
        m_hRuler->clearPointerPosition();
        m_vRuler->clearPointerPosition();
        m_hasPointerPage = false;
        refreshStatusBar();
    });
    connect(m_canvas, &CanvasView::selectionChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
        refreshEditActions();
    });
    connect(m_canvas, &CanvasView::viewChanged, this, [this] { refreshStatusBar(); });
    connect(m_canvas, &CanvasView::hint, this, &MainWindow::showHint);
    // [ and ] changed the Brush's tip: its bar shows the new size (JAN-1064).
    connect(m_canvas, &CanvasView::brushTipChanged, this, &MainWindow::refreshContextToolbar,
            Qt::QueuedConnection);
    connect(m_canvas, &CanvasView::feedbackChanged, this, &MainWindow::showDragFeedback);
    // The Eyedropper picked a colour (JAN-1067). The canvas has made it the
    // Fill tool's foreground or background; the Colour panel shows a
    // foreground pick as it goes, and the release gives it to the selection
    // as the panel's target says, once.
    connect(m_canvas, &CanvasView::colourSampled, this,
            [this](const Ink::Colour &colour, bool background, bool done, bool apply) {
                if (m_colourPanel && !background)
                    m_colourPanel->setColour(colour);
                if (!done)
                    return;
                if (apply)
                    ColourPanelBase::applyToTarget(m_publication, m_undo, m_canvas, colour,
                                                   false);
                // Queued: the bar shows the two swatches.
                QMetaObject::invokeMethod(this, &MainWindow::refreshContextToolbar,
                                          Qt::QueuedConnection);
            });
    connect(m_canvas, &CanvasView::toolFinished, this,
            [this] { setTool(QStringLiteral("pointer")); });
    connect(m_canvas, &CanvasView::toolRequested, this, &MainWindow::setTool);
    connect(m_canvas, &CanvasView::pointerReleased, this, [this] {
        if (std::exchange(m_contextBarDeferred, false))
            refreshContextToolbar();
    });

    connect(m_canvas, &CanvasView::guideSelectionChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
    });

    connect(m_hRuler, &Ruler::originMoved, this, [this](Qt::Orientation, double at) {
        m_canvas->setRulerOrigin(QPointF(at, m_canvas->rulerOrigin().y()));
    });
    connect(m_vRuler, &Ruler::originMoved, this, [this](Qt::Orientation, double at) {
        m_canvas->setRulerOrigin(QPointF(m_canvas->rulerOrigin().x(), at));
    });
    connect(m_hRuler, &Ruler::originReset, this, [this] { m_canvas->setRulerOrigin(QPointF()); });
    connect(m_vRuler, &Ruler::originReset, this, [this] { m_canvas->setRulerOrigin(QPointF()); });

    // Dragging off a ruler makes a ruler guide (§13.1). The ruler knows where
    // the pointer is; the canvas owns the guide.
    for (Ruler *ruler : {m_hRuler, m_vRuler}) {
        connect(ruler, &Ruler::guideStarted, this,
                [this](Qt::Orientation orientation, double at) {
                    m_canvas->beginRulerGuide(orientation, at);
                });
        connect(ruler, &Ruler::guideDragged, this,
                [this](double at) { m_canvas->updateRulerGuide(at); });
        connect(ruler, &Ruler::guideDropped, this,
                [this](bool onRuler) { m_canvas->finishRulerGuide(onRuler); });
    }
}

// ------------------------------------------------------------- status + hint

void MainWindow::buildStatusBar()
{
    auto *bar = statusBar();
    bar->setObjectName(QStringLiteral("statusBar"));
    bar->setFixedHeight(Tokens::px(QStringLiteral("region-status"), 24));
    bar->setSizeGripEnabled(false);

    const auto label = [&](const QString &name, int width) {
        auto *l = new QLabel(bar);
        l->setObjectName(QStringLiteral("status:%1").arg(name));
        l->setMinimumWidth(width);
        m_statusSegments.insert(name, l);
        return l;
    };

    // Built in the order §13 gives, with the specified widths.
    for (const UiSpec::StatusSegment &s : UiSpec::statusBar()) {
        if (s.segment == QLatin1String("Active tool")) {
            m_statusTool = label(s.segment, s.width);
            bar->addWidget(m_statusTool);
        } else if (s.segment == QLatin1String("Pointer position")) {
            m_statusPointer = label(s.segment, s.width);
            bar->addWidget(m_statusPointer);
        } else if (s.segment == QLatin1String("Selection size")) {
            m_statusSelection = label(s.segment, s.width);
            bar->addWidget(m_statusSelection);
        } else if (s.segment == QLatin1String("Current layer")
                   || s.segment == QLatin1String("Current master")) {
            // §13.5: both of these are clicked through to — the layer to the
            // Layers panel, the master to editing it.
            auto *b = new QToolButton(bar);
            b->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            b->setAutoRaise(true);
            b->setMinimumWidth(s.width);
            b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusSegments.insert(s.segment, b);
            if (s.segment == QLatin1String("Current layer")) {
                m_statusLayer = b;
                b->setToolTip(QStringLiteral("The layer new objects go onto — click for the "
                                             "Layers panel"));
                connect(b, &QToolButton::clicked, this, [this] {
                    if (QWidget *panel = m_panels.value(QStringLiteral("layers")))
                        showPanel(panel);
                });
            } else {
                m_statusMaster = b;
                b->setToolTip(QStringLiteral("The master page under this page — click to "
                                             "edit it"));
                connect(b, &QToolButton::clicked, this, [this] {
                    if (!m_publication)
                        return;
                    if (m_publication->isEditingMaster()) {
                        editMaster(QString());
                        return;
                    }
                    const Doc::Master *m =
                        m_publication->masterForPage(m_publication->currentPageIndex());
                    if (m)
                        editMaster(m->id);
                });
            }
            bar->addWidget(b);
        } else if (s.segment == QLatin1String("View mode")) {
            // Page / Spread / Booklet, as a radio run (§13.5).
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(1);
            struct ModeRow
            {
                const char *name;
                CanvasView::ViewMode mode;
                const char *icon;
                const char *hint;
            };
            static const ModeRow modes[] = {
                {"Page", CanvasView::ViewMode::Page, "page-return-to-page",
                 "Show one page at a time"},
                {"Spread", CanvasView::ViewMode::Spread, "view-multi-page-view",
                 "Show facing pages together, as the reader will see them"},
                {"Booklet", CanvasView::ViewMode::Booklet, "std-preview",
                 "Show the pages in the order they will be printed and folded"},
            };
            for (const ModeRow &row : modes) {
                auto *b = new QToolButton(host);
                const QString name = QLatin1String(row.name);
                b->setObjectName(QStringLiteral("statusViewMode:%1").arg(name));
                b->setCheckable(true);
                b->setAutoRaise(true);
                // §12.5's strip builds its own buttons, so nothing composed a
                // hint for them and all six said their own name (JAN-726).
                Hints::seat(b, name, QLatin1String(row.hint));
                const QIcon icon = Icons::icon(QLatin1String(row.icon));
                if (icon.isNull())
                    b->setText(name.left(1));
                else
                    b->setIcon(icon);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                const CanvasView::ViewMode mode = row.mode;
                connect(b, &QToolButton::clicked, this, [this, mode] {
                    m_canvas->setViewMode(mode);
                    refreshViewActions();
                    refreshStatusBar();
                });
                m_statusViewMode.insert(name, b);
                layout->addWidget(b);
            }
            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Snapping")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(1);
            struct ToggleRow
            {
                const char *name;
                const char *label;
                const char *icon;
                const char *hint;
            };
            static const ToggleRow toggles[] = {
                {"snap", "Snapping", "page-snapping",
                 "Pull objects onto guides, grid and each other as they are dragged"},
                {"dynamic", "Dynamic guides", "guide-horizontal",
                 "Show guides that appear as you drag, lining up with what is already there"},
                {"lock", "Lock guides", "guide-lock-guides",
                 "Stop the guides being dragged by accident"},
            };
            for (const ToggleRow &row : toggles) {
                auto *b = new QToolButton(host);
                const QString name = QLatin1String(row.name);
                b->setObjectName(QStringLiteral("statusSnap:%1").arg(name));
                b->setCheckable(true);
                b->setAutoRaise(true);
                Hints::seat(b, QLatin1String(row.label), QLatin1String(row.hint));
                const QIcon icon = Icons::icon(QLatin1String(row.icon));
                if (icon.isNull())
                    b->setText(QString(QLatin1String(row.label)).left(1));
                else
                    b->setIcon(icon);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                connect(b, &QToolButton::toggled, this, [this, name](bool on) {
                    if (name == QLatin1String("snap"))
                        m_canvas->setViewOption(QStringLiteral("snapping"), on);
                    else if (name == QLatin1String("dynamic"))
                        m_canvas->setViewOption(QStringLiteral("snap-dynamic-guides"), on);
                    else if (m_publication)
                        m_publication->setGuidesLocked(on);
                    refreshViewActions();
                });
                m_statusSnap.insert(name, b);
                layout->addWidget(b);
            }
            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Page navigation")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(2);

            const auto navButton = [&](const QString &text, const QString &tip,
                                       auto &&handler) {
                auto *b = new QToolButton(host);
                b->setText(text);
                b->setToolTip(tip);
                b->setAutoRaise(true);
                b->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
                connect(b, &QToolButton::clicked, this, handler);
                layout->addWidget(b);
                return b;
            };

            navButton(QStringLiteral("|<"), QStringLiteral("First page"),
                      [this] { if (m_publication) m_publication->setCurrentPageIndex(0); });
            navButton(QStringLiteral("<"), QStringLiteral("Previous page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->currentPageIndex() - 1);
            });

            m_statusPage = new QSpinBox(host);
            m_statusPage->setObjectName(QStringLiteral("statusPageNumber"));
            m_statusPage->setMinimum(1);
            m_statusPage->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusPage->setFixedWidth(Tokens::px(QStringLiteral("field-w-num-sm"), 52));
            connect(m_statusPage, &QSpinBox::valueChanged, this, [this](int value) {
                if (m_publication)
                    m_publication->setCurrentPageIndex(value - 1);
            });
            layout->addWidget(m_statusPage);

            m_statusPageOf = new QLabel(host);
            layout->addWidget(m_statusPageOf);

            navButton(QStringLiteral(">"), QStringLiteral("Next page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->currentPageIndex() + 1);
            });
            navButton(QStringLiteral(">|"), QStringLiteral("Last page"), [this] {
                if (m_publication)
                    m_publication->setCurrentPageIndex(m_publication->pageCount() - 1);
            });
            navButton(QStringLiteral("+"), QStringLiteral("Add a page after this one"), [this] {
                if (!m_publication || !m_undo)
                    return;
                m_undo->begin();
                const int at = m_publication->addPage(m_publication->currentPageIndex());
                m_undo->commit(QStringLiteral("Insert Page"));
                m_undo->breakMerge();
                m_publication->setCurrentPageIndex(at);
            });

            m_statusSegments.insert(s.segment, host);
            bar->addWidget(host);
        } else if (s.segment == QLatin1String("Units")) {
            m_statusUnits = new QComboBox(bar);
            m_statusUnits->setObjectName(QStringLiteral("statusUnits"));
            // Blank on hover until JAN-726, and it is the control that decides
            // what every measurement in the window means.
            Hints::seat(m_statusUnits, QStringLiteral("Measurement Unit"),
                        Hints::tipFor(QStringLiteral("Measurement Unit")));
            m_statusUnits->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            for (Units::Unit u : Units::all())
                m_statusUnits->addItem(Units::suffix(u), int(u));
            connect(m_statusUnits, &QComboBox::activated, this, [this](int index) {
                if (!m_publication || !m_undo)
                    return;
                m_undo->begin();
                m_publication->setUnit(Units::Unit(m_statusUnits->itemData(index).toInt()));
                m_undo->commit(QStringLiteral("Change Measurement Unit"));
                m_undo->breakMerge();
                m_hRuler->update();
                m_vRuler->update();
                refreshStatusBar();
            });
            m_statusSegments.insert(s.segment, m_statusUnits);
            bar->addWidget(m_statusUnits);
        } else if (s.segment == QLatin1String("Zoom")) {
            auto *host = new QWidget(bar);
            host->setObjectName(QStringLiteral("status:%1").arg(s.segment));
            auto *layout = new QHBoxLayout(host);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(2);

            auto *out = new QToolButton(host);
            out->setText(QStringLiteral("−"));
            Hints::seat(out, QStringLiteral("Zoom Out"),
                        Hints::tipFor(QStringLiteral("Zoom Out")));
            out->setAutoRaise(true);
            connect(out, &QToolButton::clicked, this, [this] { m_canvas->zoomOut(); });
            layout->addWidget(out);

            m_statusZoom = new QComboBox(host);
            m_statusZoom->setObjectName(QStringLiteral("statusZoom"));
            m_statusZoom->setEditable(true);
            // The other half of §4's zoom combo, and the half that had no hint
            // of any kind: both read the canvas and both write it (JAN-726).
            Hints::seat(m_statusZoom, QStringLiteral("Zoom"),
                        Hints::tipFor(QStringLiteral("Zoom")));
            m_statusZoom->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            m_statusZoom->setFixedWidth(Tokens::px(QStringLiteral("field-w-num"), 72));
            for (int percent : {25, 50, 75, 100, 150, 200, 400, 800})
                m_statusZoom->addItem(QStringLiteral("%1%").arg(percent));
            connect(m_statusZoom, &QComboBox::activated, this, [this](int index) {
                const QString text = m_statusZoom->itemText(index);
                bool ok = false;
                const double percent = QStringView(text).left(text.size() - 1).toDouble(&ok);
                if (ok)
                    m_canvas->setZoom(percent / 100.0);
            });
            layout->addWidget(m_statusZoom);

            auto *in = new QToolButton(host);
            in->setText(QStringLiteral("+"));
            Hints::seat(in, QStringLiteral("Zoom In"),
                        Hints::tipFor(QStringLiteral("Zoom In")));
            in->setAutoRaise(true);
            connect(in, &QToolButton::clicked, this, [this] { m_canvas->zoomIn(); });
            layout->addWidget(in);

            auto *fit = new QToolButton(host);
            fit->setText(QStringLiteral("Fit"));
            Hints::seat(fit, QStringLiteral("Fit Page"),
                        Hints::tipFor(QStringLiteral("Fit Page")));
            fit->setToolTip(QStringLiteral("%1 (Ctrl+0)")
                                .arg(Hints::tipFor(QStringLiteral("Fit Page"))));
            fit->setAutoRaise(true);
            connect(fit, &QToolButton::clicked, this, [this] { m_canvas->zoomToFitPage(); });
            layout->addWidget(fit);

            m_statusSegments.insert(s.segment, host);
            bar->addPermanentWidget(host);
        } else if (s.segment == QLatin1String("Preflight")) {
            // §13's dot: `--ok`, `--warn` or `--danger` from the last check,
            // dim when the publication has changed since one. It does **not**
            // run a check of its own — `refreshStatusBar()` is called on every
            // pointer move and a hundred-page preflight there would be a
            // stall, not a status bar. Clicking it runs one and opens the
            // panel, which is what the specification says it does.
            m_statusPreflight = new QToolButton(bar);
            m_statusPreflight->setObjectName(QStringLiteral("statusPreflight"));
            m_statusPreflight->setAutoRaise(true);
            m_statusPreflight->setFixedSize(s.width > 0 ? s.width : 28,
                                            Tokens::px(QStringLiteral("field-h"), 22));
            connect(m_statusPreflight, &QToolButton::clicked, this, [this] {
                if (m_preflightPanel) {
                    m_preflightPanel->refresh();
                    showPanel(m_preflightPanel);
                }
            });
            m_statusSegments.insert(s.segment, m_statusPreflight);
            bar->addPermanentWidget(m_statusPreflight);
        } else {
            // Nothing is left: every one of §13's eleven segments is built
            // above. The branch stays because the specification is what this
            // loop reads, and a segment added to it would otherwise be a
            // segment silently missing from the bar.
            auto *l = label(s.segment, s.width);
            l->setText(s.segment);
            l->setEnabled(false);
            l->setToolTip(QStringLiteral("%1 — %2").arg(s.segment, phaseFor(s.segment)));
            bar->addWidget(l);
        }
    }

    m_hintBar = new QLabel(this);
    m_hintBar->setObjectName(QStringLiteral("hintBar"));
    m_hintBar->setFixedHeight(Tokens::px(QStringLiteral("region-hint"), 22));
    m_hintBar->setContentsMargins(Tokens::px(QStringLiteral("space-3"), 6), 0, 0, 0);
    // The hint bar sits along the base of the window, under the work and above
    // the status bar.
    //
    // **A toolbar and not a dock, and that is the whole of JAN-596.** It was a
    // `QDockWidget` in the bottom dock area, and `QDockAreaLayout` reserves a
    // separator above every non-empty dock area whose thickness is one metric
    // for the entire window: `PM_DockWidgetSeparatorExtent`, which
    // `ModernStyle` answers with `--region-studio-gap` — **15px**, and 15
    // because Jan asked on 11 December for 0.5 cm between two stacked Studio
    // groups (tokens §5.3 has that arithmetic). So the air he wanted *between
    // Studio groups* was also being spent *above the hint bar*, where it is an
    // empty 15px band across the base of the window: measured at
    // `y 832-846, x 34-1439, #1a1a1a` on his own session at `c62dd25`.
    //
    // It read as a black row rather than as a wider hint bar because the sheet's
    // `QMainWindow::separator` rule never painted it — `QDockAreaLayout` only
    // offers a separator for a *movable* dock, and this one is
    // `NoDockWidgetFeatures` — so the space was reserved and the window's own
    // `--surface-chrome` showed through it, a tone darker than both the panel
    // row above and the hint bar below.
    //
    // That band is what Jan has asked to have removed three times: JAN-535 took
    // out a 2px `--border-hard` seam (app.qss, above `QStatusBar`), PR #58 took
    // out another 2px seam, and neither was this. A toolbar area carries no
    // separator, so the row costs its own height and nothing more. It also
    // spans the full width, which lines it up with the status bar under it
    // instead of starting at the Tools rail's right edge.
    //
    // The metric itself is deliberately left alone: it is read once for the
    // whole dock layout, so trimming it here would have narrowed the Studio
    // gaps Jan asked for in the same edit.
    m_hintBarRow = new HintBarRow(QStringLiteral("Hint Bar"), this);
    m_hintBarRow->setObjectName(QStringLiteral("hintBarRow"));
    m_hintBarRow->setMovable(false);
    m_hintBarRow->setFloatable(false);
    m_hintBarRow->addWidget(m_hintBar);
    if (QLayout *rowLayout = m_hintBarRow->layout())
        rowLayout->setContentsMargins(0, 0, 0, 0);
    addToolBar(Qt::BottomToolBarArea, m_hintBarRow);
}

QString MainWindow::hintText() const
{
    return m_hintBar ? m_hintBar->text() : QString();
}

void MainWindow::keepCheckedIconsOffTheMenus()
{
    // JAN-775. A checked tool button is filled with `--surface-active` — the
    // live scheme's own `Highlight` — so its icon's `QIcon::On` pixmap is the
    // tone knocked out of that fill. Qt reaches for the same pixmap for a
    // **checked menu item**, where the check is an indicator beside the words
    // and the row behind it is `--surface-raised`, a rung of the ladder: the
    // knocked-out tone there is a white glyph on a light menu.
    //
    // The icon is not wanted in the menu in the first place — `buildToolbars()`
    // puts it on the action only so a toolbar button adopting it comes out with
    // one, and says so: *a menu shows words*. So this is the stated intention
    // being carried out rather than a workaround for it. What it reaches in
    // this window is View ▸ Studio's panel toggles — the checkable actions that
    // happen to have a toolbar twin — which is a set nobody wrote down, and the
    // reason this reads the finished window instead of naming them.
    for (QAction *a : findChildren<QAction *>()) {
        if (a->isCheckable() && !a->icon().isNull())
            a->setIconVisibleInMenu(false);
    }
}

void MainWindow::tidyToolbarTooltips()
{
    // `buildToolbars()` gives a control with nothing behind it a tooltip
    // naming the phase that will bring it. A control wired *afterwards* —
    // §5's appearance run, §4's zoom, Workspace and Find, §6.1's chooser —
    // keeps that tooltip unless it is taken off, and a live control claiming
    // to be waiting for a phase is a lie. There are no later phases.
    struct Row
    {
        QToolBar *bar;
        const char *name;
        const QVector<UiSpec::Control> *controls;
    };
    const Row rows[] = {
        {m_standardBar, "standardToolbar", &UiSpec::standardToolbarDefault()},
        {m_attributesBar, "attributesToolbar", &UiSpec::attributesToolbar()},
        {m_arrangeBar, "arrangeToolbar", &UiSpec::arrangeToolbar()},
        {m_publicationsBar, "publicationsToolbar", &UiSpec::publicationsToolbar()},
    };
    for (const Row &row : rows) {
        if (!row.bar)
            continue;
        for (const UiSpec::Control &c : *row.controls) {
            if (c.separator)
                continue;
            QWidget *w = row.bar->findChild<QWidget *>(
                QStringLiteral("%1:%2").arg(QLatin1String(row.name), c.label));
            if (!w || !w->isEnabled())
                continue;
            auto *button = qobject_cast<QToolButton *>(w);
            if (button && button->defaultAction())
                continue; // the action's own tooltip, which is the right one
            w->setToolTip(c.shortcut.isEmpty()
                              ? Hints::tipFor(c.label)
                              : QStringLiteral("%1 (%2)")
                                        .arg(Hints::tipFor(c.label), c.shortcut));
        }
    }
}

void MainWindow::connectStandardControls()
{
    if (!m_standardBar)
        return;
    const auto find = [this](const char *label) {
        return m_standardBar->findChild<QWidget *>(
            QStringLiteral("standardToolbar:%1").arg(QLatin1String(label)));
    };

    // The zoom combo. The same control as the status bar's, deliberately: one
    // of them showing 100% while the other shows 250% is the fault a second
    // copy of a value always eventually has, so both read the canvas and both
    // write it, and `refreshStatusBar()` puts this one back in step.
    if (auto *zoom = qobject_cast<QComboBox *>(find("Zoom"))) {
        zoom->setEnabled(true);
        zoom->setEditable(true);
        for (int percent : {25, 50, 75, 100, 150, 200, 400, 800, 2000})
            zoom->addItem(QStringLiteral("%1%").arg(percent), percent);
        zoom->setCurrentText(QStringLiteral("100%"));
        const auto take = [this, zoom] {
            const QString text = zoom->currentText().remove(QLatin1Char('%')).trimmed();
            bool ok = false;
            const double percent = text.toDouble(&ok);
            if (ok && percent > 0)
                m_canvas->setZoom(percent / 100.0);
        };
        connect(zoom, &QComboBox::activated, this, take);
        connect(zoom->lineEdit(), &QLineEdit::returnPressed, this, take);
        connect(m_canvas, &CanvasView::viewChanged, this, [this, zoom] {
            const QSignalBlocker block(zoom);
            zoom->setCurrentText(QStringLiteral("%1%").arg(qRound(m_canvas->zoom() * 100.0)));
        });
    }

    // Workspace: the arrangements View ▸ Workspace offers, rebuilt whenever
    // they change, so saving one puts it here too.
    if (auto *workspace = qobject_cast<QComboBox *>(find("Workspace"))) {
        workspace->setEnabled(true);
        workspace->setEditable(false);
        const auto rebuild = [this, workspace] {
            const QSignalBlocker block(workspace);
            workspace->clear();
            for (const QString &name : App::Session::layoutNames())
                workspace->addItem(name);
            const int at = workspace->findText(m_workspaceLayout);
            workspace->setCurrentIndex(at >= 0 ? at : 0);
        };
        rebuild();
        connect(workspace, &QComboBox::activated, this, [this, workspace](int index) {
            applyWorkspaceLayout(workspace->itemText(index));
        });
        // The combo is rebuilt when it is about to be used rather than on a
        // signal the session does not emit.
        connect(workspace, &QComboBox::highlighted, this, [rebuild] { rebuild(); });
    }

    // Find: §4's own field, which is Edit ▸ Find and Replace without the
    // dialog for the common case. Enter searches the publication and goes to
    // the first match; Edit ▸ Find and Replace is still there for replacing.
    if (auto *field = qobject_cast<QLineEdit *>(find("Find"))) {
        field->setEnabled(true);
        field->setPlaceholderText(QStringLiteral("Find"));
        field->setClearButtonEnabled(true);
        connect(field, &QLineEdit::returnPressed, this, [this, field] {
            findInPublication(field->text());
        });
    }
}

bool MainWindow::findInPublication(const QString &what)
{
    if (!m_publication || !m_canvas || what.trimmed().isEmpty())
        return false;
    // "Across the publication" is the caller's loop, which Text::Find says
    // outright: only the publication knows where a story's frames are.
    Text::Find::Options options;
    options.what = what;
    for (const QString &storyId : m_publication->storyIds()) {
        const Text::Story *story = m_publication->story(storyId);
        if (!story)
            continue;
        const Text::Find::Match match = Text::Find::find(*story, options, story->begin());
        if (!match.found)
            continue;
        const QString frame = story->frames.value(0);
        const Doc::Publication::FrameSite site = m_publication->frameSite(frame);
        if (site.page >= 0)
            m_publication->setCurrentPageIndex(site.page);
        m_canvas->setSelection({frame});
        m_canvas->beginTextEdit(frame);
        if (TextEditor *text = m_canvas->textEditor(); text && text->isActive())
            text->setSelection(match.range);
        showHint(QStringLiteral("Found “%1”. Edit ▸ Find and Replace does the rest.")
                     .arg(what.trimmed()));
        return true;
    }
    showHint(QStringLiteral("“%1” is not in this publication.").arg(what.trimmed()));
    return false;
}

void MainWindow::rememberPanelSite(const UiSpec::Panel *panel, const QString &name,
                                  QWidget *page, QTabWidget *tabs, int index)
{
    if (!panel || !page || !tabs)
        return;
    // The panels that are real widgets name themselves `panel:<id>`; the ones
    // still built from the specification are named by the builder. Set it here
    // for both, so "which panel is this" has one answer however it was made.
    //
    // On the panel, though, not on the QScrollArea every Studio panel is now
    // wrapped in (JAN-200): the name is how section M's audit looks a panel up
    // to check it is a class of its own rather than the specification built
    // and disabled, and naming the wrapper would answer that question with
    // "QScrollArea" every time — which is to say, never ask it.
    QWidget *named = page;
    if (auto *scroll = qobject_cast<QScrollArea *>(named); scroll && scroll->widget())
        named = scroll->widget();
    named->setObjectName(QStringLiteral("panel:%1").arg(panel->id));
    PanelSite site;
    site.page = page;
    site.tabs = tabs;
    site.index = index;
    site.name = name;
    site.icon = panel->tabIcon;
    m_panelSites.insert(panel->id, site);
}

bool MainWindow::isPanelVisible(const QString &id) const
{
    const PanelSite site = m_panelSites.value(id);
    if (site.tabs && site.page)
        return site.tabs->indexOf(site.page) >= 0;
    return false;
}

/** Bring a panel to the front of whichever group holds it: show the tab if it
 *  has been closed, make it current, and show and raise the dock.
 *
 *  JAN-509. The three asset browsers used to answer Insert ▸ Asset and friends
 *  with `RailOverlay::reveal()`, and a docked tab has no equivalent single
 *  call — `setPanelVisible()` raises the dock only when it is *re-adding* a
 *  closed tab, which is the case this is not. */
void MainWindow::raisePanel(const QString &id)
{
    if (!isPanelVisible(id))
        setPanelVisible(id, true);
    const PanelSite site = m_panelSites.value(id);
    if (!site.tabs || !site.page)
        return;
    const int at = site.tabs->indexOf(site.page);
    if (at >= 0)
        site.tabs->setCurrentIndex(at);
    if (QDockWidget *dock = dockHolding(site.tabs)) {
        dock->show();
        dock->raise();
    }
}

void MainWindow::setPanelVisible(const QString &id, bool on)
{
    const PanelSite site = m_panelSites.value(id);
    if (!site.tabs || !site.page)
        return;
    const int at = site.tabs->indexOf(site.page);
    if (on && at < 0) {
        // Back where it was, not on the end: a tab strip whose order changed
        // every time a panel was closed and reopened would be a tab strip
        // nobody could learn.
        const int where = qMin(site.index, site.tabs->count());
        const int index = site.tabs->insertTab(where, site.page, site.name);
        // The Studio's edge tabs are labels only (JAN-1010, `buildStudio()`).
        if (!site.icon.isEmpty() && !qobject_cast<StudioTabs *>(site.tabs)) {
            const QIcon icon = Icons::tabIcon(site.icon);
            if (!icon.isNull())
                site.tabs->setTabIcon(index, icon);
        }
        site.tabs->setCurrentIndex(index);
        if (QDockWidget *dock = dockHolding(site.tabs)) {
            dock->show();
            dock->raise();
        }
    } else if (!on && at >= 0) {
        site.tabs->removeTab(at);
    }
    // The group's header follows what it holds — the group's word, or
    // "Empty" once the last panel is gone (JAN-1010) — so taking one away or
    // putting it back is told to it. This is the only thing that adds or
    // removes a tab, and QTabBar has no signal for it.
    if (QDockWidget *dock = dockHolding(site.tabs)) {
        for (StudioDock *group : m_studioDocks) {
            if (group->dockWidget() == dock)
                group->refreshHeaderName();
        }
    }
    refreshStudioMenu();
}

void MainWindow::buildStudioMenu()
{
    QAction *action = m_actions.value(QStringLiteral("view.studio"));
    QMenu *menu = action ? action->menu() : nullptr;
    if (!menu)
        return;
    menu->clear();

    // One item per panel, in the specification's order. §3 names the submenu
    // and leaves its contents to run time, because the panels are the
    // specification's rather than this file's — so this loop reads
    // `UiSpec::panels()` and adding a panel to the specification adds it here.
    for (const UiSpec::Panel &panel : UiSpec::panels()) {
        if (!m_panelSites.contains(panel.id))
            continue;
        QAction *item = menu->addAction(panel.name);
        item->setObjectName(QStringLiteral("studio-panel:%1").arg(panel.id));
        // Composed rather than authored, and the one place in §4 that is. A
        // row per panel would be 22 copies of one sentence differing only in
        // the word the label already says, and the composition is what makes
        // adding a panel to the specification cost nothing here — which is the
        // same reason the loop reads UiSpec::panels() instead of listing them.
        item->setToolTip(QStringLiteral("Show or hide the %1 panel").arg(panel.name));
        item->setCheckable(true);
        item->setChecked(isPanelVisible(panel.id));
        if (!panel.tabIcon.isEmpty()) {
            const QIcon icon = Icons::icon(panel.tabIcon);
            if (!icon.isNull())
                item->setIcon(icon);
        }
        const QString id = panel.id;
        connect(item, &QAction::triggered, this, [this, id](bool on) {
            setPanelVisible(id, on);
        });
    }
    menu->addSeparator();
    QAction *all = menu->addAction(QStringLiteral("Show All Panels"));
    all->setObjectName(QStringLiteral("studio-panel:all"));
    all->setToolTip(Hints::forMenu(QStringLiteral("view.studio.show-all-panels"), all->text()));
    connect(all, &QAction::triggered, this, [this] {
        for (const UiSpec::Panel &panel : UiSpec::panels())
            setPanelVisible(panel.id, true);
    });
    QAction *none = menu->addAction(QStringLiteral("Hide the Studio"));
    none->setObjectName(QStringLiteral("studio-panel:none"));
    none->setToolTip(Hints::forMenu(QStringLiteral("view.studio.hide-the-studio"), none->text()));
    connect(none, &QAction::triggered, this, [this] {
        // The docks, not the panels: hiding the Studio is one gesture that can
        // be undone by one gesture, and taking 21 tabs away would not be.
        // Both columns: group 4 is a `studio:` dock like the other three
        // since JAN-509, so the three asset browsers are hidden by this loop
        // and no longer need a second one of their own.
        for (QDockWidget *d : findChildren<QDockWidget *>()) {
            if (d->objectName().startsWith(QLatin1String("studio:")))
                d->hide();
        }
        refreshStudioMenu();
    });

    // The QMenu *and* its action: `buildMenus()` disabled the menu because
    // the specification gives it no items, and a QMenu pushes its own enabled
    // state onto its action — so enabling only the action would be undone the
    // next time the menu's state changed.
    menu->setEnabled(true);
    action->setEnabled(true);
    m_implemented.insert(QStringLiteral("view.studio"));
    if (!menu->property("rebuilds").toBool()) {
        menu->setProperty("rebuilds", true);
        connect(menu, &QMenu::aboutToShow, this, &MainWindow::refreshStudioMenu);
    }
}

void MainWindow::refreshPreflightDot()
{
    if (!m_statusPreflight)
        return;
    const QColor dim = Tokens::colour(QStringLiteral("text-faint")).isValid()
        ? Tokens::colour(QStringLiteral("text-faint"))
        : QColor(QStringLiteral("#8d97a1"));
    QColor colour = dim;
    QString tip = QStringLiteral("Preflight — click to check this publication.");
    if (m_preflightCurrent && m_preflightPanel) {
        const Out::Report &report = m_preflightPanel->report();
        const int errors = report.errors();
        const int warnings = report.warnings();
        const auto token = [](const char *name, const char *fallback) {
            const QColor c = Tokens::colour(QLatin1String(name));
            return c.isValid() ? c : QColor(QLatin1String(fallback));
        };
        if (errors > 0) {
            colour = token("danger", "#c0392b");
            tip = QStringLiteral("Preflight: %1 error%2 — click to see them.")
                      .arg(errors)
                      .arg(errors == 1 ? QString() : QStringLiteral("s"));
        } else if (warnings > 0) {
            colour = token("warn", "#b7791f");
            tip = QStringLiteral("Preflight: %1 warning%2 — click to see them.")
                      .arg(warnings)
                      .arg(warnings == 1 ? QString() : QStringLiteral("s"));
        } else {
            colour = token("ok", "#2f855a");
            tip = QStringLiteral("Preflight: nothing to report.");
        }
    }
    // A filled circle at the button's own size, drawn rather than an icon
    // file: there are three of it and the only difference is the colour.
    const int side = Tokens::px(QStringLiteral("icon"), 16);
    QPixmap dot(side, side);
    dot.fill(Qt::transparent);
    QPainter p(&dot);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(colour);
    const double inset = side / 4.0;
    p.drawEllipse(QRectF(inset, inset, side - 2 * inset, side - 2 * inset));
    p.end();
    m_statusPreflight->setIcon(QIcon(dot));
    m_statusPreflight->setToolTip(tip);
    m_statusPreflight->setStatusTip(tip);
}

void MainWindow::refreshStudioMenu()
{
    QAction *action = m_actions.value(QStringLiteral("view.studio"));
    QMenu *menu = action ? action->menu() : nullptr;
    if (!menu)
        return;
    for (QAction *item : menu->actions()) {
        const QString name = item->objectName();
        if (!name.startsWith(QLatin1String("studio-panel:")))
            continue;
        const QString id = name.mid(13);
        if (id == QLatin1String("all") || id == QLatin1String("none"))
            continue;
        const QSignalBlocker block(item);
        item->setChecked(isPanelVisible(id));
    }
}

void MainWindow::showPanel(QWidget *panel)
{
    if (!panel)
        return;
    // A panel whose tab was taken away is put back before it is raised, which
    // is what makes View ▸ Studio's unticking reversible by any command that
    // wants the panel.
    for (auto it = m_panelSites.cbegin(); it != m_panelSites.cend(); ++it) {
        if (it.value().page == panel || (it.value().page && it.value().page->isAncestorOf(panel))) {
            if (!isPanelVisible(it.key()))
                setPanelVisible(it.key(), true);
            break;
        }
    }
    for (QWidget *w = panel->parentWidget(); w; w = w->parentWidget()) {
        if (auto *tabs = qobject_cast<QTabWidget *>(w)) {
            // The panel is inside the scroll area it is wrapped in, so the tab
            // to raise is whichever ancestor the tab widget actually holds.
            for (int i = 0; i < tabs->count(); ++i) {
                if (tabs->widget(i)->isAncestorOf(panel) || tabs->widget(i) == panel) {
                    tabs->setCurrentIndex(i);
                    break;
                }
            }
        }
        if (auto *dock = qobject_cast<QDockWidget *>(w)) {
            dock->show();
            dock->raise();
            break;
        }
    }
}

QString MainWindow::statusText(const QString &segment) const
{
    QWidget *w = m_statusSegments.value(segment);
    if (auto *l = qobject_cast<QLabel *>(w))
        return l->text();
    if (auto *b = qobject_cast<QToolButton *>(w))
        return b->text();
    if (auto *c = qobject_cast<QComboBox *>(w))
        return c->currentText();
    if (segment == QLatin1String("View mode")) {
        for (auto it = m_statusViewMode.cbegin(); it != m_statusViewMode.cend(); ++it) {
            if (it.value()->isChecked())
                return it.key();
        }
        return {};
    }
    if (segment == QLatin1String("Page navigation") && m_statusPage)
        return QStringLiteral("%1%2").arg(m_statusPage->value()).arg(m_statusPageOf->text());
    if (segment == QLatin1String("Zoom") && m_statusZoom)
        return m_statusZoom->currentText();
    return {};
}

void MainWindow::showHint(const QString &text)
{
    m_hint = text;
    if (m_hintBar)
        m_hintBar->setText(text);
}

void MainWindow::showDragFeedback(const QString &text)
{
    if (m_hintBar)
        m_hintBar->setText(text.isEmpty() ? m_hint : text);
}

void MainWindow::refreshStatusBar()
{
    if (!m_publication)
        return;
    const Units::Unit unit = m_publication->unit();
    const double drawing = m_publication->scale();

    if (m_statusTool) {
        const UiSpec::ToolSlot *slot = UiSpec::slotForTool(m_tool);
        QString name = slot ? slot->label : m_tool;
        for (const UiSpec::ToolMember &m : (slot ? slot->members : QVector<UiSpec::ToolMember>{})) {
            if (m.id == m_tool)
                name = m.label;
        }
        m_statusTool->setText(name);
    }

    if (m_statusPointer) {
        // §13's "cursor position in ruler units", which is where the
        // publication scale is read most often: on a 1:50 plan the pointer
        // reports the wall it is over and not the millimetre of paper.
        m_statusPointer->setText(
            m_hasPointerPage
                ? QStringLiteral("%1, %2")
                      .arg(Units::format(m_pointerPage.x(), unit, false, drawing),
                           Units::format(m_pointerPage.y(), unit, true, drawing))
                : QString());
    }

    if (m_statusSelection) {
        const QStringList selection = m_canvas->selection();
        if (selection.isEmpty()) {
            m_statusSelection->setText(QString());
        } else if (selection.size() == 1) {
            const QRectF b = m_canvas->selectionBounds();
            m_statusSelection->setText(QStringLiteral("⤢ %1 × %2")
                                           .arg(Units::format(b.width(), unit, false, drawing),
                                                Units::format(b.height(), unit, true,
                                                              drawing)));
        } else {
            m_statusSelection->setText(QStringLiteral("%1 objects").arg(selection.size()));
        }
    }

    if (m_statusLayer) {
        const Doc::Layer *l = m_publication->layer(m_publication->currentLayer());
        m_statusLayer->setText(l ? l->name : QStringLiteral("—"));
        m_statusLayer->setEnabled(!m_publication->isEditingMaster());
    }
    if (m_statusMaster) {
        if (m_publication->isEditingMaster()) {
            const Doc::Master *m = m_publication->master(m_publication->editingMaster());
            // Editing the master: the segment says so, and clicking it goes
            // back to the page.
            m_statusMaster->setText(m ? QStringLiteral("◂ %1").arg(m->name) : QString());
        } else {
            const Doc::Master *m =
                m_publication->masterForPage(m_publication->currentPageIndex());
            m_statusMaster->setText(m ? m->name : QString());
        }
    }

    if (m_statusPage) {
        const QSignalBlocker block(m_statusPage);
        m_statusPage->setMaximum(qMax(1, m_publication->pageCount()));
        m_statusPage->setValue(m_publication->currentPageIndex() + 1);
        // §13.5 gives the page's *number* a segment and its name none, so the
        // name is on the field the number is typed into. It is the only place
        // on the bar a renamed page can show, and it has to show somewhere:
        // the name is a property of the page the user is looking at.
        const QString title = m_publication->page(m_publication->currentPageIndex()).title;
        m_statusPage->setToolTip(
            title.isEmpty()
                ? QStringLiteral("Type a page number to go to it")
                : QStringLiteral("%1 (type a page number to go to it)").arg(title));
    }
    if (m_statusPageOf)
        m_statusPageOf->setText(QStringLiteral("/ %1").arg(m_publication->pageCount()));

    if (m_statusUnits) {
        const QSignalBlocker block(m_statusUnits);
        m_statusUnits->setCurrentIndex(m_statusUnits->findData(int(unit)));
    }
    if (m_statusZoom) {
        const QSignalBlocker block(m_statusZoom);
        m_statusZoom->setCurrentText(QStringLiteral("%1%")
                                         .arg(qRound(m_canvas->zoom() * 100.0)));
    }

    refreshPreflightDot();

    const QString mode = CanvasView::viewModeName(m_canvas->viewMode());
    for (auto it = m_statusViewMode.cbegin(); it != m_statusViewMode.cend(); ++it) {
        const QSignalBlocker block(it.value());
        it.value()->setChecked(it.key() == mode);
        // Spread view needs facing pages to be worth having; it still works
        // without them, showing one page, so it is allowed rather than hidden.
        it.value()->setEnabled(!m_publication->isEditingMaster()
                               || it.key() == QLatin1String("Page"));
    }
}

void MainWindow::showMultiPageGrid(int columns, int rows)
{
    if (!m_canvas || !m_publication)
        return;
    m_canvas->setMultiPageGrid(columns, rows);
    refreshViewActions();
    refreshStatusBar();
    const int shown = m_canvas->placements().size();
    showHint(QStringLiteral("Multi-page view, %1 × %2: %3 page%4 on screen. Click a page to "
                            "work on it.")
                 .arg(columns)
                 .arg(rows)
                 .arg(shown)
                 .arg(shown == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::refreshViewActions()
{
    if (!m_canvas)
        return;
    // The View menu, the status bar and the context toolbar are three views of
    // the same switches; this is where they are put back in step.
    for (const QString &name : CanvasView::viewOptionNames()) {
        QAction *a = m_actions.value(QStringLiteral("view.%1").arg(name));
        if (!a && name.startsWith(QLatin1String("snap-"))) {
            a = m_actions.value(
                QStringLiteral("view.snap-to.%1").arg(name.mid(5)));
        }
        if (!a)
            continue;
        const QSignalBlocker block(a);
        a->setChecked(m_canvas->viewOption(name));
    }
    if (QAction *clean = m_actions.value(QStringLiteral("view.clean-design"))) {
        const QSignalBlocker block(clean);
        clean->setChecked(m_canvas->cleanDesign());
    }
    if (QAction *booklet = m_actions.value(QStringLiteral("view.booklet-view"))) {
        const QSignalBlocker block(booklet);
        booklet->setChecked(m_canvas->viewMode() == CanvasView::ViewMode::Booklet);
    }
    // The multi-page grid that is showing carries the tick, and Custom… does
    // when the grid is one the menu does not name.
    {
        const bool multi = m_canvas->viewMode() == CanvasView::ViewMode::Multi;
        const QString showing = QStringLiteral("%1-%2")
                                    .arg(m_canvas->multiPageRows())
                                    .arg(m_canvas->multiPageColumns());
        bool named = false;
        for (const QString &id : {QStringLiteral("view.multi-page-view.1-2"),
                                  QStringLiteral("view.multi-page-view.2-2"),
                                  QStringLiteral("view.multi-page-view.2-3"),
                                  QStringLiteral("view.multi-page-view.3-3")}) {
            QAction *a = m_actions.value(id);
            if (!a)
                continue;
            const QSignalBlocker block(a);
            const bool on = multi && id.endsWith(showing);
            a->setChecked(on);
            named = named || on;
        }
        if (QAction *custom = m_actions.value(QStringLiteral("view.multi-page-view.custom"))) {
            const QSignalBlocker block(custom);
            custom->setChecked(multi && !named);
        }
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("snap"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_canvas->viewOption(QStringLiteral("snapping")));
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("dynamic"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_canvas->viewOption(QStringLiteral("snap-dynamic-guides")));
    }
    if (QToolButton *b = m_statusSnap.value(QStringLiteral("lock"))) {
        const QSignalBlocker block(b);
        b->setChecked(m_publication && m_publication->guidesLocked());
    }
}

void MainWindow::connectViewOptions()
{
    // Every canvas option is a View menu item of the same name, which is why
    // CanvasView::viewOptionNames() uses the menu's own ids: the wiring is a
    // loop rather than fifteen connections written out.
    for (const QString &name : CanvasView::viewOptionNames()) {
        QString id = QStringLiteral("view.%1").arg(name);
        if (!m_actions.contains(id) && name.startsWith(QLatin1String("snap-")))
            id = QStringLiteral("view.snap-to.%1").arg(name.mid(5));
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("no View menu item for the canvas option \"%s\"", qPrintable(name));
            continue;
        }
        a->setCheckable(true);
        a->setChecked(m_canvas->viewOption(name));
        connect(a, &QAction::toggled, this, [this, name](bool on) {
            m_canvas->setViewOption(name, on);
            refreshViewActions();
            refreshContextToolbar();
        });
        m_implemented.insert(id);
    }

    // Clean Design sits with these on the View menu and is wired here beside
    // them rather than among `connectActions`'s commands — but it is not one of
    // them: it draws nothing and *sets* four of them instead (§13.3). The four
    // menu items it moves are put back in tick by `refreshViewActions()` below,
    // which is the same call every other toggle in this loop makes.
    if (QAction *clean = m_actions.value(QStringLiteral("view.clean-design"))) {
        clean->setCheckable(true);
        clean->setChecked(m_canvas->cleanDesign());
        connect(clean, &QAction::toggled, this, [this](bool on) {
            m_canvas->setCleanDesign(on);
            refreshViewActions();
            refreshContextToolbar();
            showHint(on ? QStringLiteral("Clean Design: the margins and the guides are "
                                         "hidden. Click it again to bring them back.")
                        : QStringLiteral("The margins and the guides are back, as they "
                                         "were."));
        });
        m_implemented.insert(QStringLiteral("view.clean-design"));
    } else {
        qWarning("no View menu item for Clean Design");
    }
}

// ------------------------------------------------------------------ wiring

void MainWindow::connectActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("the specification names no action \"%s\"", qPrintable(id));
            return;
        }
        noteWired(id);
        connect(a, &QAction::triggered, this, handler);
        m_implemented.insert(id);
    };

    // --- File ---
    wire(QStringLiteral("file.new"), [this] { newPublication(); });
    wire(QStringLiteral("file.open"), [this] { openDialog(); });
    wire(QStringLiteral("file.save"), [this] { save(); });
    wire(QStringLiteral("file.save-as"), [this] { saveAs(); });
    wire(QStringLiteral("file.version-history"), [this] { versionHistoryDialog(); });
    wire(QStringLiteral("file.close"), [this] {
        if (maybeSave())
            newPublication();
    });
    wire(QStringLiteral("file.import.pageplus-publication"), [this] { importPagePlus(); });
    wire(QStringLiteral("file.import.picture"), [this] { insertPicture(); });
    wire(QStringLiteral("file.import.pdf"), [this] { placePdf(); });
    wire(QStringLiteral("file.publication-setup"), [this] { publicationSetupDialog(); });
    wire(QStringLiteral("file.resize-publication"), [this] { resizePublicationDialog(); });
    wire(QStringLiteral("file.layout-guides"), [this] {
        if (Dialogs::layoutGuides(this, m_publication, m_undo))
            refreshStatusBar();
    });
    wire(QStringLiteral("file.exit"), [this] { close(); });

    // --- Edit ---
    wire(QStringLiteral("edit.undo"), [this] {
        if (m_undo)
            m_undo->undo();
    });
    wire(QStringLiteral("edit.redo"), [this] {
        if (m_undo)
            m_undo->redo();
    });
    wire(QStringLiteral("edit.delete"), [this] { m_canvas->deleteSelection(); });
    // With a caret in a story, Select All is the story's text, as in every
    // text editor -- PhotoCraft's `menus/invoke.rs` sends `select.all` to the
    // type editor while `text_edit` is open (#1355, #2893). Before, Ctrl+A in
    // text selected every object on the page and left the text unselected, so
    // a Paragraph panel change reached only the caret's paragraph (JAN-1073).
    wire(QStringLiteral("edit.select-all"), [this] {
        if (TextEditor *text = m_canvas->textEditor(); text && text->isActive()) {
            text->selectAll();
            return;
        }
        m_canvas->selectAll();
    });
    wire(QStringLiteral("edit.deselect-all"), [this] {
        m_canvas->clearPixelSelection();
        m_canvas->clearSelection();
    });
    wire(QStringLiteral("edit.invert-selection"), [this] { m_canvas->invertSelection(); });
    wire(QStringLiteral("edit.duplicate"), [this] {
        if (!m_publication || !m_undo)
            return;
        // Ctrl+D is Duplicate here and Deselect in every paint program. With
        // marching ants on show there is no object to duplicate in what the
        // person is doing, so the paint program's meaning wins (JAN-1047).
        if (m_canvas->hasPixelSelection()) {
            m_canvas->clearPixelSelection();
            return;
        }
        const QStringList selection = m_canvas->selection();
        if (selection.isEmpty())
            return;
        // Offset by 10pt, which is far enough to see and near enough to drag
        // into place — the same offset PagePlus uses.
        m_undo->begin();
        QStringList made;
        for (const QString &id : selection) {
            const PageObject *o = m_publication->object(id);
            if (!o)
                continue;
            PageObject copy = *o;
            copy.id.clear();
            copy.box.translate(10, 10);
            made.append(m_publication->addObject(copy));
        }
        m_undo->commit(QStringLiteral("Duplicate"));
        m_undo->breakMerge();
        m_canvas->setSelection(made);
    });

    // --- View ---
    wire(QStringLiteral("view.zoom-in"), [this] { m_canvas->zoomIn(); });
    wire(QStringLiteral("view.zoom-out"), [this] { m_canvas->zoomOut(); });
    wire(QStringLiteral("view.actual-size"), [this] { m_canvas->zoomActualSize(); });
    wire(QStringLiteral("view.fit-page"), [this] { m_canvas->zoomToFitPage(); });
    wire(QStringLiteral("view.fit-page-width"), [this] { m_canvas->zoomToFitWidth(); });
    wire(QStringLiteral("view.zoom-selection"), [this] {
        const QRectF b = m_canvas->selectionBounds();
        if (!b.isNull())
            m_canvas->zoomToRect(b.adjusted(-8, -8, 8, 8));
    });
    wire(QStringLiteral("view.fit-spread"), [this] { m_canvas->zoomToFitSpread(); });

    connectViewOptions();

    QAction *bookletView = m_actions.value(QStringLiteral("view.booklet-view"));
    if (bookletView) {
        bookletView->setCheckable(true);
        connect(bookletView, &QAction::toggled, this, [this](bool on) {
            m_canvas->setViewMode(on ? CanvasView::ViewMode::Booklet
                                     : CanvasView::ViewMode::Page);
            refreshStatusBar();
            if (on) {
                const Doc::Impose::Result r = m_publication->imposition();
                showHint(r.ok()
                             ? QStringLiteral("Booklet view: %1 sheet%2 of paper, in the "
                                              "order they print.")
                                   .arg(r.paperCount())
                                   .arg(r.paperCount() == 1 ? QString()
                                                            : QStringLiteral("s"))
                             : r.error);
            }
        });
        m_implemented.insert(QStringLiteral("view.booklet-view"));
    }

    // X9's multi-page view (§3's View menu, §9.7's control 10, `X5` p. 47):
    // several pages on screen at once, in a grid, editable — clicking a page
    // in the grid makes it current the way clicking the other page of a
    // spread does. The four named grids plus Custom…, which asks.
    struct MultiGrid
    {
        const char *id;
        int columns;
        int rows;
    };
    static const MultiGrid grids[] = {
        {"view.multi-page-view.1-2", 2, 1},
        {"view.multi-page-view.2-2", 2, 2},
        {"view.multi-page-view.2-3", 3, 2},
        {"view.multi-page-view.3-3", 3, 3},
    };
    for (const MultiGrid &grid : grids) {
        QAction *a = m_actions.value(QLatin1String(grid.id));
        if (!a)
            continue;
        a->setCheckable(true);
        const int columns = grid.columns;
        const int rows = grid.rows;
        connect(a, &QAction::triggered, this, [this, columns, rows] {
            showMultiPageGrid(columns, rows);
        });
        m_implemented.insert(QLatin1String(grid.id));
    }
    if (QAction *custom = m_actions.value(QStringLiteral("view.multi-page-view.custom"))) {
        custom->setCheckable(true);
        connect(custom, &QAction::triggered, this, [this] {
            bool ok = false;
            const int columns = QInputDialog::getInt(
                this, QStringLiteral("Multi-page View"), QStringLiteral("Pages across:"),
                m_canvas->multiPageColumns(), 1, 8, 1, &ok);
            if (!ok)
                return;
            const int rows = QInputDialog::getInt(
                this, QStringLiteral("Multi-page View"), QStringLiteral("Pages down:"),
                m_canvas->multiPageRows(), 1, 8, 1, &ok);
            if (!ok)
                return;
            showMultiPageGrid(columns, rows);
        });
        m_implemented.insert(QStringLiteral("view.multi-page-view.custom"));
    }

    QAction *rulers = m_actions.value(QStringLiteral("view.rulers"));
    if (rulers) {
        rulers->setCheckable(true);
        rulers->setChecked(true);
        connect(rulers, &QAction::toggled, this, [this](bool on) {
            m_hRuler->setVisible(on);
            m_vRuler->setVisible(on);
        });
        m_implemented.insert(QStringLiteral("view.rulers"));
    }
    QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"));
    if (facing) {
        facing->setCheckable(true);
        connect(facing, &QAction::toggled, this, [this](bool on) {
            if (!m_publication || !m_undo)
                return;
            Doc::PageSetup s = m_publication->setup();
            if (s.facingPages == on)
                return;
            m_undo->begin();
            s.facingPages = on;
            m_publication->setSetup(s);
            m_undo->commit(QStringLiteral("Facing Pages"));
            m_undo->breakMerge();
        });
        m_implemented.insert(QStringLiteral("view.facing-pages"));
    }

    const auto wireToggle = [this](const QString &id, QWidget *widget, bool initial) {
        QAction *a = m_actions.value(id);
        if (!a || !widget)
            return;
        a->setCheckable(true);
        a->setChecked(initial);
        connect(a, &QAction::toggled, widget, &QWidget::setVisible);
        m_implemented.insert(id);
    };
    wireToggle(QStringLiteral("view.toolbars.standard"), m_standardBar, true);
    // Off, because §5 and §6 are off by default (JAN-476). The tick is the
    // state of the bar and `refreshAppActions()` takes it from the bar every
    // time the submenu opens, so this is the same answer either way — but a
    // tick that starts on while its bar is hidden is a lie for as long as it
    // takes someone to look.
    wireToggle(QStringLiteral("view.toolbars.attributes"), m_attributesBar, false);
    wireToggle(QStringLiteral("view.toolbars.arrange"), m_arrangeBar, false);
    wireToggle(QStringLiteral("view.toolbars.publications"), m_publicationsBar, false);
    wireToggle(QStringLiteral("view.toolbars.tools"), m_toolsRail, true);
    // The row and not the label: hiding the label inside the row left the row
    // behind, which is View ▸ Hint Bar turning the help off and keeping its
    // 26px of empty chrome (JAN-596).
    wireToggle(QStringLiteral("view.hint-bar"), m_hintBarRow, true);
    wireToggle(QStringLiteral("view.status-bar"), statusBar(), true);

    // View ▸ Studio is a **submenu** in §3, not a toggle: one checkable item
    // per panel, which is what §11.2's "View ▸ Studio re-adds it" means. It
    // had been wired as a toggle and was therefore dead, because a submenu's
    // own action is never triggered and an empty submenu is disabled.
    buildStudioMenu();

    QAction *fullScreen = m_actions.value(QStringLiteral("view.full-screen"));
    if (fullScreen) {
        fullScreen->setCheckable(true);
        connect(fullScreen, &QAction::toggled, this, [this](bool on) {
            if (on)
                showFullScreen();
            else
                showNormal();
        });
        m_implemented.insert(QStringLiteral("view.full-screen"));
    }

    // View ▸ Page Notes and View ▸ Present (JAN-1089).
    wireToggle(QStringLiteral("view.page-notes"), m_pageNotesRow, true);
    wire(QStringLiteral("view.present"), [this] {
        if (m_publication)
            present(m_publication->currentPageIndex());
    });

    // --- Insert ---
    wire(QStringLiteral("insert.page"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const int at = m_publication->addPage(m_publication->currentPageIndex());
        m_undo->commit(QStringLiteral("Insert Page"));
        m_undo->breakMerge();
        m_publication->setCurrentPageIndex(at);
    });
    wire(QStringLiteral("insert.master-page"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const QString id = m_publication->addMaster();
        m_undo->commit(QStringLiteral("New Master Page"));
        m_undo->breakMerge();
        editMaster(id);
    });
    wire(QStringLiteral("insert.headers-and-footers"), [this] {
        if (!Dialogs::headersAndFooters(this, m_publication, m_undo))
            return;
        showHint(QStringLiteral("Added to the master page. Every page that uses it shows "
                                "them."));
    });
    wire(QStringLiteral("insert.page-number"), [this] { insertField(Doc::Field::PageNumber); });
    wire(QStringLiteral("insert.page-count"), [this] { insertField(Doc::Field::PageCount); });
    wire(QStringLiteral("insert.place-pdf"), [this] { placePdf(); });
    wire(QStringLiteral("insert.picture.from-file"), [this] { insertPicture(); });

    // --- Format, and the one Arrange item this phase owns ---
    wire(QStringLiteral("format.page-number-format"), [this] {
        if (Dialogs::pageNumberFormat(this, m_publication, m_undo))
            refreshStatusBar();
    });
    wire(QStringLiteral("arrange.move-repeated-objects-to-master-page"), [this] {
        if (Dialogs::moveRepeatedObjectsToMaster(this, m_publication, m_undo))
            showHint(QStringLiteral("Moved onto the master page. There is one of each now, "
                                    "not one per page."));
    });

    // --- Window ---
    wire(QStringLiteral("window.new-window"), [this] {
        // Parity C: "Multiple publications open at once, Window menu."
        auto *w = new MainWindow();
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->resize(size());
        w->show();
    });

    // The Help menu is connected in MainWindowApp.cpp with the rest of
    // section K: §14's About is a window with the build's facts in it rather
    // than a one-paragraph message box, and the other nine items are new.

    connectTextActions();
    connectObjectActions();
    connectPictureActions();
    connectOutputActions();
    connectColourActions();
    connectContentActions();
    connectStandardControls();
    connectAttributeControls();
    connectAppActions();

    refreshEditActions();
    if (m_undo) {
        connect(m_undo, &Doc::UndoStack::stateChanged, this, &MainWindow::refreshEditActions);
    }
}

void MainWindow::refreshEditActions()
{
    refreshObjectActions();
    const bool hasSelection = m_canvas && !m_canvas->selection().isEmpty();
    for (const QString &id : {QStringLiteral("edit.delete"), QStringLiteral("edit.duplicate"),
                              QStringLiteral("view.zoom-selection")}) {
        if (QAction *a = m_actions.value(id))
            a->setEnabled(hasSelection);
    }
    if (QAction *a = m_actions.value(QStringLiteral("edit.deselect-all")))
        a->setEnabled(hasSelection);

    if (QAction *a = m_actions.value(QStringLiteral("edit.undo"))) {
        a->setEnabled(m_undo && m_undo->canUndo());
        a->setText(m_undo && m_undo->canUndo()
                       ? QStringLiteral("Undo %1").arg(m_undo->undoText())
                       : QStringLiteral("Undo"));
    }
    if (QAction *a = m_actions.value(QStringLiteral("edit.redo"))) {
        a->setEnabled(m_undo && m_undo->canRedo());
        a->setText(m_undo && m_undo->canRedo()
                       ? QStringLiteral("Redo %1").arg(m_undo->redoText())
                       : QStringLiteral("Redo"));
    }
    if (QAction *a = m_actions.value(QStringLiteral("file.save")))
        a->setEnabled(m_publication && m_publication->isModified());
}


// ------------------------------------------------------------------- text ---
// Parity section E reaches the user through four menus, four Studio panels and
// two context toolbars. This is the menu half of it.

QStringList MainWindow::textFrameTargets() const
{
    if (!m_canvas || !m_publication)
        return {};
    // The frame being edited first: with a caret in a story, that story is
    // what a text command is about, whatever else happens to be selected.
    if (TextEditor *text = m_canvas->textEditor()) {
        if (text->isActive())
            return {text->caretFrameId()};
    }
    QStringList out;
    for (const QString &id : m_canvas->selection()) {
        const Doc::PageObject *object = m_publication->object(id);
        if (object && Doc::isTextual(object->type) && object->field == Doc::Field::None)
            out << id;
    }
    return out;
}

// ---------------------------------- §9.9: formatting with no caret in it ---
//
// JAN-644. §9.9's Style, Font, Size, Fill, Align and Tracking all came off the
// block §9.9, §9.11 and §9.12 share, and every arm in it started from
// `text->isActive()` — there is no caret until someone has clicked into the
// story, so on the one row a person is on *before* they have typed anything
// the six character controls refused. The missing piece was never the wiring.
// It was an answer to "what does Font mean with an artistic-text object
// selected and no caret in it", and `X9`'s answer is that it applies to the
// whole object. That is a formatting path the build did not have:
// `TextEditor::applyCharFormat` starts from the caret's selection.

QStringList MainWindow::textStoryTargets() const
{
    return m_publication ? m_publication->storiesOfTextObjects(textFrameTargets())
                         : QStringList();
}

bool MainWindow::canFormatText() const
{
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive())
            return true;
    }
    if (!m_publication)
        return false;
    // A story, and something in it. The three apply paths below all skip an
    // empty story, so answering on the target alone would claim a control that
    // then refuses — the grain JAN-662 settled.
    for (const QString &storyId : textStoryTargets()) {
        const Text::Story *story = m_publication->story(storyId);
        if (story && !story->isEmpty())
            return true;
    }
    return false;
}

namespace {

/** The whole of @a story, which is what §9.9 formats. */
Text::Range wholeOf(const Text::Story &story)
{
    return Text::Range(story.begin(), story.end());
}

} // namespace

bool MainWindow::applyTextCharFormat(const Text::CharFormat &format, const QString &what)
{
    if (format.isEmpty())
        return false;
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive()) {
            text->applyCharFormat(format, what);
            return true;
        }
    }
    const QStringList stories = textStoryTargets();
    if (stories.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    if (m_publication->applyCharFormatToStories(stories, format) == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(what);
    m_undo->breakMerge();
    refreshContextToolbar();
    return true;
}

bool MainWindow::applyTextParaFormat(const Text::ParaFormat &format, const QString &what)
{
    if (format.isEmpty())
        return false;
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive()) {
            text->applyParaFormat(format, what);
            return true;
        }
    }
    const QStringList stories = textStoryTargets();
    if (stories.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    int changed = 0;
    for (const QString &storyId : stories) {
        const Text::Story *current = m_publication->story(storyId);
        if (!current || current->isEmpty())
            continue;
        Text::Story copy = *current;
        copy.applyParaFormat(wholeOf(copy), format);
        m_publication->setStory(copy);
        m_publication->applyAutofit(storyId);
        m_publication->placeAnchoredObjects(storyId);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(what);
    m_undo->breakMerge();
    refreshContextToolbar();
    return true;
}

bool MainWindow::setTextParagraphStyle(const QString &style)
{
    if (style.isEmpty())
        return false;
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive()) {
            text->setParagraphStyle(style);
            return true;
        }
    }
    const QStringList stories = textStoryTargets();
    if (stories.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    int changed = 0;
    for (const QString &storyId : stories) {
        const Text::Story *current = m_publication->story(storyId);
        if (!current || current->isEmpty())
            continue;
        Text::Story copy = *current;
        copy.setParagraphStyle(wholeOf(copy), style);
        m_publication->setStory(copy);
        m_publication->applyAutofit(storyId);
        m_publication->placeAnchoredObjects(storyId);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Paragraph Style"));
    m_undo->breakMerge();
    refreshContextToolbar();
    return true;
}

Text::ResolvedChar MainWindow::shownTextChar() const
{
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive())
            return text->resolvedCharFormat();
    }
    if (!m_publication)
        return {};
    // The first paragraph's formatting, which is what the Character panel
    // shows for a selected object and so the one answer the window gives twice.
    return m_publication->storyCharFormat(textStoryTargets().value(0));
}

Text::ResolvedPara MainWindow::shownTextPara() const
{
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive())
            return text->resolvedParaFormat();
    }
    if (!m_publication)
        return {};
    const QStringList stories = textStoryTargets();
    if (stories.isEmpty())
        return {};
    const Text::Story *story = m_publication->story(stories.first());
    if (!story || story->paragraphs.isEmpty())
        return {};
    return m_publication->textStyles().resolve(*story, story->paragraphs.first());
}

QString MainWindow::shownTextStyle() const
{
    if (TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr) {
        if (text->isActive())
            return text->shownParagraphStyle();
    }
    if (!m_publication)
        return {};
    const QStringList stories = textStoryTargets();
    if (stories.isEmpty())
        return {};
    const Text::Story *story = m_publication->story(stories.first());
    if (!story)
        return {};
    const QString named = story->styleOf(wholeOf(*story));
    return named.isEmpty() ? story->baseStyle : named;
}

// ------------------------------------------------------ OpenType features ---

void MainWindow::rebuildOpenTypeMenu(QMenu *menu)
{
    if (!menu)
        return;
    menu->clear();

    if (!Text::featuresAvailable()) {
        // Built against a Qt with no QFont::setFeature. The rule the whole
        // window follows: never absent, and never present and silently doing
        // nothing.
        QAction *note = menu->addAction(
            QStringLiteral("Not in this build — needs Qt 6.7's font features"));
        note->setEnabled(false);
        return;
    }

    // Which font to ask: the one under the caret, or the selected text
    // object's own. A feature list belongs to a run of text, so with neither
    // there is nothing to show it for.
    TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr;
    const QStringList frames = textFrameTargets();
    QStringList current;
    QFont font;
    bool haveText = false;
    if (text && text->isActive()) {
        const Text::ResolvedChar resolved = text->resolvedCharFormat();
        font = resolved.font();
        current = resolved.features;
        haveText = true;
    } else if (!frames.isEmpty() && m_publication) {
        if (const Doc::PageObject *object = m_publication->object(frames.first())) {
            Text::ResolvedChar resolved = m_publication->textStyles().baseChar();
            resolved.family = object->style.family;
            resolved.size = object->style.size;
            font = resolved.font();
            current = resolved.features;
            haveText = true;
        }
    }
    if (!haveText) {
        QAction *note =
            menu->addAction(QStringLiteral("Put the caret in some text, or select a frame"));
        note->setEnabled(false);
        // Its label is already the whole sentence, so the hover says the half
        // the label leaves out: why there is nothing here to pick from.
        note->setToolTip(QStringLiteral("The features on offer are the ones the font carries, "
                                        "so there has to be some text to read the font off"));
        return;
    }

    const QStringList offered = Text::featuresOffered(font);
    if (offered.isEmpty()) {
        // §9.12's control 27: "empty and disabled when the font offers none"
        // (`X5` p. 128). The menu says which font, because the answer is
        // about the font and not about the application.
        QAction *note = menu->addAction(
            QStringLiteral("%1 offers no OpenType features").arg(font.family()));
        note->setEnabled(false);
        note->setToolTip(QStringLiteral("Another face may; the list is read out of the font "
                                        "itself and not out of the application"));
        return;
    }

    for (const Text::OpenTypeFeature &feature : Text::openTypeFeatures()) {
        if (!offered.contains(feature.tag))
            continue;
        QAction *item = menu->addAction(feature.name);
        item->setObjectName(QStringLiteral("opentype:%1").arg(feature.tag));
        item->setCheckable(true);
        item->setChecked(current.contains(feature.tag));
        // The sample is the hover preview §9.12 asks for. It went to the status
        // tip alone because a tooltip over a menu was not a thing this window
        // could show — QMenu::toolTipsVisible was false everywhere until
        // JAN-724 — so the preview reached the hint bar and nowhere else. Now
        // that the menus show one, it goes to both, and the tooltip carries
        // the verb the status tip's "name — sample" shape has no room for.
        item->setStatusTip(QStringLiteral("%1 — %2").arg(feature.name, feature.sample));
        item->setToolTip(QStringLiteral("Set the selected text with %1, as in %2")
                                 .arg(feature.name.toLower(), feature.sample));
        const QString tag = feature.tag;
        connect(item, &QAction::triggered, this, [this, tag](bool on) {
            setOpenTypeFeature(tag, on);
        });
    }
}

void MainWindow::setOpenTypeFeature(const QString &tag, bool on)
{
    if (!m_publication || !m_undo)
        return;
    const Text::OpenTypeFeature *feature = Text::openTypeFeature(tag);
    if (!feature)
        return;

    TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr;
    const QString what = on ? QStringLiteral("Apply %1").arg(feature->name)
                            : QStringLiteral("Remove %1").arg(feature->name);
    if (text && text->isActive()) {
        Text::CharFormat format;
        format.features = Text::toggleFeature(text->resolvedCharFormat().features, tag, on);
        text->applyCharFormat(format, what);
        showHint(what + QLatin1Char('.'));
        return;
    }

    // No caret: the whole story of every selected text frame, which is what
    // every other character command does with a selected frame.
    const QStringList frames = textFrameTargets();
    if (frames.isEmpty()) {
        showHint(QStringLiteral("Put the caret in some text, or select a text frame."));
        return;
    }
    m_undo->begin();
    int changed = 0;
    for (const QString &frame : frames) {
        const QString storyId = m_publication->storyIdForFrame(frame);
        const Text::Story *story = m_publication->story(storyId);
        if (!story)
            continue;
        Text::Story edited = *story;
        // What the story's first run resolves to is what "the features this
        // text already asks for" means for a whole frame.
        Text::ResolvedChar resolved;
        if (!edited.paragraphs.isEmpty()) {
            const Text::Paragraph &first = edited.paragraphs.first();
            resolved = m_publication->textStyles().resolve(
                edited, first, first.runs.isEmpty() ? Text::CharFormat()
                                                    : first.runs.first().format);
        }
        Text::CharFormat format;
        format.features = Text::toggleFeature(resolved.features, tag, on);
        edited.applyCharFormat(Text::Range(edited.begin(), edited.end()), format);
        m_publication->setStory(edited);
        ++changed;
    }
    if (changed == 0) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(what);
    m_undo->breakMerge();
    showHint(what + QLatin1Char('.'));
}

int MainWindow::fillWithPlaceholderText()
{
    const QStringList targets = textFrameTargets();
    if (targets.isEmpty() || !m_publication || !m_undo) {
        showHint(QStringLiteral("Select a text frame first, then Fill with Placeholder Text."));
        return 0;
    }

    m_undo->begin();
    int filled = 0;
    for (const QString &id : targets) {
        const Doc::PageObject *frame = m_publication->object(id);
        if (!frame || frame->storyId.isEmpty())
            continue;
        const Text::Story *story = m_publication->story(frame->storyId);
        if (!story)
            continue;

        // An artistic-text object wants a heading, not a paragraph of
        // greeking — the same split the Python PAGEdesigner makes.
        QString copy;
        if (frame->type == Doc::ObjectType::ArtisticText) {
            copy = Text::Placeholder::heading();
        } else {
            const Text::ResolvedChar base =
                m_publication->textStyles().resolveStyleChar(story->baseStyle);
            const Text::ResolvedPara para =
                m_publication->textStyles().resolveStylePara(story->baseStyle);
            copy = Text::Placeholder::forFrame(
                Doc::Publication::frameTextRect(*frame).height() * story->frames.size(),
                base.size, para.lineSpacing, qMax(1, frame->style.columns), frame->id);
        }
        Text::Story updated = Text::Story::fromPlainText(story->id, copy);
        updated.frames = story->frames;
        updated.autofit = story->autofit;
        updated.baseStyle = story->baseStyle;
        m_publication->setStory(updated);
        m_publication->applyAutofit(updated.id);
        ++filled;
    }
    m_undo->commit(QStringLiteral("Fill with Placeholder Text"));
    m_undo->breakMerge();
    if (filled > 0)
        showHint(QStringLiteral("Filled with placeholder text. Type to replace it, or press "
                                "F5 again for more."));
    return filled;
}

StoryEditorWindow *MainWindow::storyEditorWindow() const
{
    // Out of line, and it has to be: `QPointer<T>::operator T*` instantiates a
    // `static_cast` that needs the whole type, and the other five translation
    // units that include this header have no reason to see StoryEditor.h.
    return m_storyEditor;
}

StoryEditorWindow *MainWindow::editStory()
{
    if (!m_publication || !m_canvas)
        return nullptr;

    // Which story, in the order a person means it: the caret says which story,
    // a selected frame only says which frame. Same precedence §8 gives the
    // context toolbars, and the same precedence the Story panel reads.
    QString storyId;
    Text::Caret at;
    if (TextEditor *text = m_canvas->textEditor(); text && text->isActive()) {
        storyId = text->storyId();
        at = text->caret();
    } else {
        for (const QString &id : m_canvas->selection()) {
            const Doc::PageObject *object = m_publication->object(id);
            if (object && !object->storyId.isEmpty() && m_publication->story(object->storyId)) {
                storyId = object->storyId;
                break;
            }
        }
    }
    if (storyId.isEmpty()) {
        showHint(QStringLiteral("Select a text frame, or put the caret in some text, then "
                                "Edit Story."));
        return nullptr;
    }

    if (!m_storyEditor) {
        m_storyEditor = new StoryEditorWindow(this);
        m_storyEditor->setAttribute(Qt::WA_DeleteOnClose);
    }
    m_storyEditor->open(m_publication, m_undo, storyId, at);
    return m_storyEditor;
}

int MainWindow::linkSelectedFrames()
{
    if (!m_publication || !m_undo || !m_canvas)
        return 0;
    QStringList frames;
    for (const QString &id : m_canvas->selection()) {
        const Doc::PageObject *object = m_publication->object(id);
        if (object && object->type == Doc::ObjectType::TextFrame)
            frames << id;
    }
    if (frames.size() < 2) {
        showHint(QStringLiteral("Select two or more text frames, in the order the text should "
                                "flow through them, then Link Frames."));
        return 0;
    }

    m_undo->begin();
    int links = 0;
    for (int i = 1; i < frames.size(); ++i)
        if (m_publication->linkFrames(frames.at(i - 1), frames.at(i)))
            ++links;
    m_undo->commit(QStringLiteral("Link Frames"));
    m_undo->breakMerge();
    if (links > 0)
        showHint(QStringLiteral("Linked %1 frames. The text flows from one into the next.")
                     .arg(links + 1));
    return links;
}

void MainWindow::toggleFormatPainter()
{
    if (!m_canvas || !m_publication)
        return;

    if (m_painterArmed) {
        m_painterArmed = false;
        m_painterHasObject = false;
        m_painterHasText = false;
        if (QAction *a = m_actions.value(QStringLiteral("format.format-painter")))
            a->setChecked(false);
        showHint(QStringLiteral("Format Painter put away."));
        return;
    }

    // Pick up whatever the selection has. X9's painter carries both kinds of
    // formatting at once, which is the point of it: copying a heading's look
    // means its face, its size, its space above *and* its frame's fill.
    m_painterHasObject = false;
    m_painterHasText = false;
    if (TextEditor *text = m_canvas->textEditor(); text && text->isActive()) {
        m_painterChar = text->shownCharFormat();
        m_painterPara = text->shownParaFormat();
        m_painterStyle = text->shownParagraphStyle();
        m_painterHasText = true;
    }
    const QStringList selection = m_canvas->selection();
    if (!selection.isEmpty()) {
        if (const Doc::PageObject *object = m_publication->object(selection.first())) {
            m_painterObject = *object;
            m_painterHasObject = true;
        }
    }
    if (!m_painterHasObject && !m_painterHasText) {
        showHint(QStringLiteral("Select an object, or put the caret in some text, then pick "
                                "the Format Painter up."));
        return;
    }

    m_painterArmed = true;
    if (QAction *a = m_actions.value(QStringLiteral("format.format-painter")))
        a->setChecked(true);
    showHint(QStringLiteral("Format Painter is loaded. Click an object or some text to paint "
                            "the formatting on; it stays loaded until you put it away."));
}

void MainWindow::connectTextActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        QAction *a = m_actions.value(id);
        if (!a) {
            qWarning("the specification names no action \"%s\"", qPrintable(id));
            return;
        }
        noteWired(id);
        connect(a, &QAction::triggered, this, handler);
        m_implemented.insert(id);
    };
    const auto text = [this]() -> TextEditor * {
        return m_canvas ? m_canvas->textEditor() : nullptr;
    };

    // --- Format: the character properties ---------------------------------
    wire(QStringLiteral("format.character"),
         [this] { TextDialogs::character(this, m_canvas); });
    wire(QStringLiteral("format.paragraph"),
         [this] { TextDialogs::paragraph(this, m_canvas); });
    wire(QStringLiteral("format.bullets-and-numbering"),
         [this] { TextDialogs::bulletsAndNumbering(this, m_canvas); });
    wire(QStringLiteral("format.tabs"), [this] { TextDialogs::tabs(this, m_canvas); });
    // §14.19, and not the Text Styles panel. This item showed the panel, so
    // the two surfaces §14.19 says open it were one surface and neither was
    // the window it names — which is also what left the panel's own Text Style
    // Palette button with nothing to open but the panel it is in (JAN-823).
    wire(QStringLiteral("format.text-style-palette"),
         [this] { TextDialogs::textStylePalette(this, m_publication, m_undo); });
    wire(QStringLiteral("format.clear-formatting"), [text] {
        if (TextEditor *t = text(); t && t->isActive())
            t->clearFormatting();
    });
    wire(QStringLiteral("format.reapply-style"), [text] {
        if (TextEditor *t = text(); t && t->isActive())
            t->reapplyStyle();
    });

    // The four that toggle. Each reads the resolved value and sets the
    // opposite, so Ctrl+B on bold text makes it not bold rather than making
    // it bold twice.
    wire(QStringLiteral("format.bold"), [text] {
        TextEditor *t = text();
        if (!t || !t->isActive())
            return;
        Text::CharFormat format;
        format.bold = !t->resolvedCharFormat().bold;
        t->applyCharFormat(format, QStringLiteral("Bold"));
    });
    wire(QStringLiteral("format.italic"), [text] {
        TextEditor *t = text();
        if (!t || !t->isActive())
            return;
        Text::CharFormat format;
        format.italic = !t->resolvedCharFormat().italic;
        t->applyCharFormat(format, QStringLiteral("Italic"));
    });
    wire(QStringLiteral("format.underline"), [text] {
        TextEditor *t = text();
        if (!t || !t->isActive())
            return;
        Text::CharFormat format;
        format.underline = !t->resolvedCharFormat().underline;
        t->applyCharFormat(format, QStringLiteral("Underline"));
    });
    wire(QStringLiteral("format.strikethrough"), [text] {
        TextEditor *t = text();
        if (!t || !t->isActive())
            return;
        Text::CharFormat format;
        format.strikethrough = !t->resolvedCharFormat().strikethrough;
        t->applyCharFormat(format, QStringLiteral("Strikethrough"));
    });

    struct CaseItem { const char *id; Text::TextCase value; };
    static const CaseItem cases[] = {
        {"format.case.sentence", Text::TextCase::Sentence},
        {"format.case.lower", Text::TextCase::Lower},
        {"format.case.upper", Text::TextCase::Upper},
        {"format.case.title", Text::TextCase::Title},
        {"format.case.toggle", Text::TextCase::Toggle},
        {"format.case.small-caps", Text::TextCase::SmallCaps},
    };
    for (const CaseItem &item : cases) {
        const Text::TextCase value = item.value;
        wire(QString::fromLatin1(item.id), [text, value] {
            TextEditor *t = text();
            if (!t || !t->isActive())
                return;
            Text::CharFormat format;
            // Choosing the case already set puts it back to as typed, so the
            // menu item reads as a toggle rather than a one-way door — and
            // the characters a person typed are never destroyed.
            format.textCase = t->resolvedCharFormat().textCase == value ? Text::TextCase::AsTyped
                                                                        : value;
            t->applyCharFormat(format, QStringLiteral("Case"));
        });
    }

    struct PositionItem { const char *id; Text::Position value; };
    static const PositionItem positions[] = {
        {"format.superscript", Text::Position::Superscript},
        {"format.subscript", Text::Position::Subscript},
    };
    for (const PositionItem &item : positions) {
        const Text::Position value = item.value;
        wire(QString::fromLatin1(item.id), [text, value] {
            TextEditor *t = text();
            if (!t || !t->isActive())
                return;
            Text::CharFormat format;
            format.position = t->resolvedCharFormat().position == value ? Text::Position::Normal
                                                                       : value;
            t->applyCharFormat(format, QStringLiteral("Position"));
        });
    }

    struct AlignItem { const char *id; Text::Align value; };
    static const AlignItem aligns[] = {
        {"format.align-left", Text::Align::Left},
        {"format.align-centre", Text::Align::Centre},
        {"format.align-right", Text::Align::Right},
        {"format.justify", Text::Align::Justify},
    };
    for (const AlignItem &item : aligns) {
        const Text::Align value = item.value;
        wire(QString::fromLatin1(item.id), [text, value] {
            TextEditor *t = text();
            if (!t || !t->isActive())
                return;
            // Format ▸ Justify on a paragraph that is already justified asks
            // for what it already has, so it keeps the last-line treatment
            // rather than flattening it — the Format menu's copy of the
            // Paragraph panel's defect, and the menu has no drop to put the
            // value back with (JAN-825). Written through `applyParaFormat()`
            // like every other alignment rather than returning early, because
            // triggering a checkable action unchecks it and only the write puts
            // the tick back.
            const Text::Align now = t->resolvedParaFormat().align;
            Text::ParaFormat format;
            format.align = value == Text::Align::Justify && Text::isJustified(now) ? now : value;
            t->applyParaFormat(format, QStringLiteral("Alignment"));
        });
    }

    // Checkable, because the painter *stays loaded* until it is put away
    // (`X9` p. 66) and `toggleFormatPainter()` has always set a checked state
    // on it — on an action that was not checkable, so the tick never showed.
    if (QAction *painter = m_actions.value(QStringLiteral("format.format-painter")))
        painter->setCheckable(true);
    wire(QStringLiteral("format.format-painter"), [this] { toggleFormatPainter(); });

    // --- Text: the frame and the flow -------------------------------------
    wire(QStringLiteral("text.text-frame-properties"), [this] {
        TextDialogs::frameProperties(this, m_publication, m_undo, textFrameTargets());
    });
    wire(QStringLiteral("text.frame-columns"), [this] {
        TextDialogs::frameColumns(this, m_publication, m_undo, textFrameTargets());
    });
    wire(QStringLiteral("text.link-frames"), [this] { linkSelectedFrames(); });
    wire(QStringLiteral("text.unlink-frame"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty() || !m_undo)
            return;
        m_undo->begin();
        for (const QString &id : targets)
            m_publication->unlinkFrame(id);
        m_undo->commit(QStringLiteral("Unlink Frame"));
        m_undo->breakMerge();
        showHint(QStringLiteral("Unlinked. The text stayed with the frames it was already "
                                "flowing through."));
    });
    wire(QStringLiteral("text.autoflow"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty())
            return;
        const int added = m_publication->autoFlow(targets.first(), true);
        showHint(added == 0
                     ? QStringLiteral("The text already fits; AutoFlow had nothing to do.")
                     : QStringLiteral("AutoFlow added %1 frame%2 to take the rest of the text.")
                           .arg(added)
                           .arg(added == 1 ? QString() : QStringLiteral("s")));
    });
    wire(QStringLiteral("text.auto-frame"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty() || !m_undo)
            return;
        const QString storyId = m_publication->storyIdForFrame(targets.first());
        const Text::Story *story = m_publication->story(storyId);
        if (!story)
            return;
        m_undo->begin();
        Text::Story updated = *story;
        updated.autofit = Text::Autofit::AutoFrame;
        m_publication->setStory(updated);
        m_publication->reflowAutoFrames(storyId);
        m_undo->commit(QStringLiteral("Auto-flowing Frames"));
        m_undo->breakMerge();
        showHint(QStringLiteral("This story now makes and removes its own frames and pages as "
                                "it grows and shrinks."));
    });
    wire(QStringLiteral("text.fit-text"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty() || !m_undo)
            return;
        const QString storyId = m_publication->storyIdForFrame(targets.first());
        m_undo->begin();
        const bool changed = m_publication->fitTextToFrames(storyId, true, true);
        m_undo->commit(QStringLiteral("Fit Text"));
        m_undo->breakMerge();
        if (!changed)
            showHint(QStringLiteral("The text already fills its frames."));
    });
    wire(QStringLiteral("text.enlarge-text-to-fit"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty() || !m_undo)
            return;
        m_undo->begin();
        m_publication->fitTextToFrames(m_publication->storyIdForFrame(targets.first()), true,
                                       false);
        m_undo->commit(QStringLiteral("Enlarge Text to Fit"));
        m_undo->breakMerge();
    });
    wire(QStringLiteral("text.shrink-text-on-overflow"), [this] {
        const QStringList targets = textFrameTargets();
        if (targets.isEmpty() || !m_undo)
            return;
        m_undo->begin();
        m_publication->fitTextToFrames(m_publication->storyIdForFrame(targets.first()), false,
                                       true);
        m_undo->commit(QStringLiteral("Shrink Text on Overflow"));
        m_undo->breakMerge();
    });

    struct AutofitItem { const char *id; Text::Autofit value; };
    static const AutofitItem autofits[] = {
        {"text.autofit-options.no-autofit", Text::Autofit::None},
        {"text.autofit-options.shrink-on-overflow", Text::Autofit::ShrinkOnOverflow},
        {"text.autofit-options.autofit", Text::Autofit::Autofit},
        {"text.autofit-options.auto-frame", Text::Autofit::AutoFrame},
    };
    for (const AutofitItem &item : autofits) {
        const Text::Autofit value = item.value;
        wire(QString::fromLatin1(item.id), [this, value] {
            const QStringList targets = textFrameTargets();
            if (targets.isEmpty() || !m_undo)
                return;
            const QString storyId = m_publication->storyIdForFrame(targets.first());
            const Text::Story *story = m_publication->story(storyId);
            if (!story)
                return;
            m_undo->begin();
            Text::Story updated = *story;
            updated.autofit = value;
            updated.fitScale = 100.0;
            m_publication->setStory(updated);
            m_publication->applyAutofit(storyId);
            m_undo->commit(QStringLiteral("Autofit Options"));
            m_undo->breakMerge();
            refreshTextActions();
        });
    }

    wire(QStringLiteral("text.text-wrap"), [this] {
        TextDialogs::textWrap(this, m_publication, m_undo,
                              m_canvas ? m_canvas->selection() : QStringList());
    });
    wire(QStringLiteral("text.edit-wrap-outline"), [this] {
        if (!m_canvas || m_canvas->selection().isEmpty() || !m_undo)
            return;
        const QString id = m_canvas->selection().first();
        const Doc::PageObject *object = m_publication->object(id);
        if (!object)
            return;
        // A first outline to edit: the object's own shape, inset a little, as
        // a polygon the node editor can move. The wrap outline and the crop
        // outline are separate things from this moment on, which is the whole
        // reason the field exists.
        Doc::PageObject edited = *object;
        if (edited.wrap.outline.isEmpty()) {
            const QRectF box(QPointF(0, 0), object->box.normalized().size());
            QPolygonF polygon;
            if (object->type == Doc::ObjectType::Ellipse) {
                for (int step = 0; step < 24; ++step) {
                    const double angle = step * 2 * M_PI / 24;
                    polygon << QPointF(box.center().x() + std::cos(angle) * box.width() / 2.0,
                                       box.center().y() + std::sin(angle) * box.height() / 2.0);
                }
            } else {
                polygon << box.topLeft() << box.topRight() << box.bottomRight()
                        << box.bottomLeft();
            }
            QPainterPath path;
            path.addPolygon(polygon);
            path.closeSubpath();
            edited.wrap.outline = path;
            if (edited.wrap.mode == Text::WrapMode::None)
                edited.wrap.mode = Text::WrapMode::Tight;
            m_undo->begin();
            m_publication->updateObject(edited);
            m_undo->commit(QStringLiteral("Edit Wrap Outline"));
            m_undo->breakMerge();
        }
        m_canvas->beginWrapOutlineEdit(id);
    });

    wire(QStringLiteral("text.anchor-object"), [this] {
        if (!m_canvas || m_canvas->selection().isEmpty() || !m_undo)
            return;
        TextEditor *t = m_canvas->textEditor();
        if (!t || !t->isActive()) {
            showHint(QStringLiteral("Put the caret where the object should be anchored, then "
                                    "select the object and anchor it."));
            return;
        }
        const QString storyId = t->storyId();
        const Text::Caret at = t->caret();
        m_undo->begin();
        int anchored = 0;
        for (const QString &id : m_canvas->selection())
            if (m_publication->anchorObject(id, storyId, at))
                ++anchored;
        m_undo->commit(QStringLiteral("Anchor Object"));
        m_undo->breakMerge();
        showHint(anchored == 0
                     ? QStringLiteral("Nothing could be anchored there.")
                     : QStringLiteral("Anchored into the text. It follows the line it is "
                                      "anchored to, across a page if the line goes there."));
    });
    wire(QStringLiteral("text.anchor-properties"), [this] {
        if (!m_canvas || m_canvas->selection().isEmpty())
            return;
        TextDialogs::anchorProperties(this, m_publication, m_undo,
                                      m_canvas->selection().first());
    });

    wire(QStringLiteral("text.baseline-grid"),
         [this] { TextDialogs::baselineGrid(this, m_publication, m_undo); });
    wire(QStringLiteral("text.lock-to-baseline"), [text] {
        TextEditor *t = text();
        if (!t || !t->isActive())
            return;
        Text::ParaFormat format;
        format.lockToBaseline = !t->resolvedParaFormat().lockToBaseline;
        t->applyParaFormat(format, QStringLiteral("Lock to Baseline"));
    });

    struct PathItem { const char *id; Text::PathKind value; };
    static const PathItem paths[] = {
        {"text.path-text.none", Text::PathKind::None},
        {"text.path-text.straight", Text::PathKind::Straight},
        {"text.path-text.top-circle", Text::PathKind::TopCircle},
        {"text.path-text.bottom-circle", Text::PathKind::BottomCircle},
        {"text.path-text.freehand", Text::PathKind::Freehand},
        {"text.path-text.curved", Text::PathKind::Curved},
    };
    for (const PathItem &item : paths) {
        const Text::PathKind value = item.value;
        wire(QString::fromLatin1(item.id), [this, value] {
            if (!m_canvas || !m_undo)
                return;
            const QStringList targets = textFrameTargets();
            if (targets.isEmpty())
                return;
            m_undo->begin();
            for (const QString &id : targets) {
                const Doc::PageObject *object = m_publication->object(id);
                if (!object)
                    continue;
                Doc::PageObject edited = *object;
                edited.path.kind = value;
                // Taking the path off keeps the text, which is the behaviour
                // `X5` p. 118 describes and the reason Path ▸ None exists.
                m_publication->updateObject(edited);
            }
            m_undo->commit(QStringLiteral("Text on a Path"));
            m_undo->breakMerge();
            refreshTextActions();
            // Applying or removing the path is what moves the selection
            // between §9.2's row and §9.10's, so the bar has to be rebuilt —
            // queued, because §9.10's own Path - None is one of the things
            // that gets here and clearing the bar deletes the button that is
            // still inside its own clicked().
            QMetaObject::invokeMethod(
                this, [this] { refreshContextToolbar(); }, Qt::QueuedConnection);
        });
    }

    wire(QStringLiteral("text.spell-check"), [this] { TextDialogs::spellCheck(this, m_canvas); });
    wire(QStringLiteral("text.autocorrect"), [this] {
        const QHash<QString, QString> table = Text::SpellChecker::autoCorrections();
        QStringList lines;
        QStringList keys = table.keys();
        keys.sort();
        for (const QString &key : keys)
            lines << QStringLiteral("%1 → %2").arg(key, table.value(key));
        QMessageBox::information(this, QStringLiteral("AutoCorrect"),
                                 QStringLiteral("These are corrected as you type:\n\n%1")
                                     .arg(lines.join(QLatin1Char('\n'))));
    });
    wire(QStringLiteral("text.hyphenation"), [this] { TextDialogs::hyphenation(this, m_canvas); });
    wire(QStringLiteral("text.word-count"), [this] { TextDialogs::wordCount(this, m_canvas); });
    wire(QStringLiteral("text.translate-publication"), [this] { translatePublicationDialog(); });
    wire(QStringLiteral("text.fill-with-placeholder-text"),
         [this] { fillWithPlaceholderText(); });
    wire(QStringLiteral("text.edit-story"), [this] { editStory(); });

    // Spell as You Type is a toggle, and it is the Text menu's rather than
    // the View menu's: it changes what is checked, not what is drawn.
    if (QAction *a = m_actions.value(QStringLiteral("text.spell-as-you-type"))) {
        a->setCheckable(true);
        a->setChecked(m_canvas && m_canvas->spellAsYouType());
        connect(a, &QAction::toggled, this, [this](bool on) {
            if (m_canvas)
                m_canvas->setSpellAsYouType(on);
            if (on && !Text::SpellChecker::isSupported())
                showHint(QStringLiteral("This build has no spell checker: Hunspell was not "
                                        "found when it was compiled."));
        });
        m_implemented.insert(QStringLiteral("text.spell-as-you-type"));
    }

    // Text ▸ Language: one item per dictionary actually installed, applied to
    // the selected runs — which is what makes X9's cross-language checking
    // something a person can reach.
    if (QAction *languageAction = m_actions.value(QStringLiteral("text.language"))) {
        if (QMenu *menu = languageAction->menu()) {
            QStringList languages = Text::Hyphenator::available().keys();
            languages += Text::SpellChecker::availableLanguages();
            languages << QStringLiteral("en_GB") << QStringLiteral("en_US");
            languages.removeDuplicates();
            languages.sort();
            for (const QString &language : languages) {
                QAction *item = menu->addAction(language);
                // The label is a locale code, which says what it is and not
                // what picking it does — and en_GB and en_US differ by one
                // letter. The territory is in the sentence for the same
                // reason: QLocale's native *language* name is "English" for
                // both of them.
                const QLocale locale(language);
                item->setToolTip(QStringLiteral("Mark the selected text as %1 (%2), and check "
                                                "its spelling against that dictionary")
                                         .arg(locale.nativeLanguageName(),
                                              locale.nativeTerritoryName()));
                connect(item, &QAction::triggered, this, [this, language] {
                    TextEditor *t = m_canvas ? m_canvas->textEditor() : nullptr;
                    if (!t || !t->isActive())
                        return;
                    Text::CharFormat format;
                    format.language = language;
                    t->applyCharFormat(format, QStringLiteral("Language"));
                });
            }
            m_implemented.insert(QStringLiteral("text.language"));
        }
    }

    // Format ▸ Text Styles: the publication's own styles, rebuilt whenever
    // they change, so defining a style puts it on the menu.
    if (QAction *stylesAction = m_actions.value(QStringLiteral("format.text-styles"))) {
        if (QMenu *menu = stylesAction->menu()) {
            const auto rebuild = [this, menu] {
                menu->clear();
                if (!m_publication)
                    return;
                for (const Text::Style &style : m_publication->textStyles().styles()) {
                    if (style.kind != Text::StyleKind::Paragraph)
                        continue;
                    QAction *item = menu->addAction(style.name);
                    const QString name = style.name;
                    connect(item, &QAction::triggered, this, [this, name] {
                        TextEditor *t = m_canvas ? m_canvas->textEditor() : nullptr;
                        if (t && t->isActive())
                            t->setParagraphStyle(name);
                    });
                }
                menu->addSeparator();
                for (const Text::Style &style : m_publication->textStyles().styles()) {
                    if (style.kind != Text::StyleKind::Character)
                        continue;
                    QAction *item = menu->addAction(style.name);
                    const QString name = style.name;
                    connect(item, &QAction::triggered, this, [this, name] {
                        TextEditor *t = m_canvas ? m_canvas->textEditor() : nullptr;
                        if (t && t->isActive())
                            t->setCharacterStyle(name);
                    });
                }
            };
            rebuild();
            if (m_publication)
                connect(m_publication, &Doc::Publication::storiesChanged, menu, rebuild);
            m_implemented.insert(QStringLiteral("format.text-styles"));
        }
    }

    // --- Insert: the things that go into text -----------------------------
    wire(QStringLiteral("insert.placeholder-text"), [this] { fillWithPlaceholderText(); });
    wire(QStringLiteral("insert.text-file"), [this] {
        TextDialogs::importTextFile(this, m_canvas);
    });
    wire(QStringLiteral("insert.anchor"), [this] {
        if (QAction *a = m_actions.value(QStringLiteral("text.anchor-object")))
            a->trigger();
    });

    struct SpecialItem { const char *id; ushort character; };
    static const SpecialItem specials[] = {
        {"insert.special-character.em-dash", 0x2014},
        {"insert.special-character.en-dash", 0x2013},
        {"insert.special-character.non-breaking-space", 0x00A0},
        {"insert.special-character.non-breaking-hyphen", 0x2011},
        {"insert.special-character.optional-hyphen", 0x00AD},
        {"insert.special-character.em-space", 0x2003},
        {"insert.special-character.en-space", 0x2002},
        {"insert.special-character.thin-space", 0x2009},
    };
    for (const SpecialItem &item : specials) {
        const ushort code = item.character;
        wire(QString::fromLatin1(item.id), [text, code] {
            if (TextEditor *t = text(); t && t->isActive())
                t->insertSpecial(QChar(code));
        });
    }
    wire(QStringLiteral("insert.column-break"), [text] {
        if (TextEditor *t = text(); t && t->isActive())
            t->insertSpecial(Text::columnBreak());
    });
    wire(QStringLiteral("insert.frame-break"), [text] {
        if (TextEditor *t = text(); t && t->isActive())
            t->insertSpecial(Text::frameBreak());
    });
    wire(QStringLiteral("insert.page-break"), [text] {
        if (TextEditor *t = text(); t && t->isActive())
            t->insertSpecial(Text::pageBreak());
    });

    // --- Edit: Find and Replace, across the publication -------------------
    wire(QStringLiteral("edit.find-and-replace"),
         [this] { TextDialogs::findAndReplace(this, m_canvas); });
    wire(QStringLiteral("edit.find-next"), [this] {
        // F3 repeats the last search, which is what the dialog's Find Next
        // does — so it opens it rather than keeping a second copy of the
        // search state that could disagree with the first.
        TextDialogs::findAndReplace(this, m_canvas);
    });
    wire(QStringLiteral("edit.edit-story"), [this] { editStory(); });

    // The clipboard, with a caret in text, is the text's clipboard.
    for (const QString &id : {QStringLiteral("edit.cut"), QStringLiteral("edit.copy"),
                              QStringLiteral("edit.paste")}) {
        QAction *a = m_actions.value(id);
        if (!a)
            continue;
        const QString which = id;
        connect(a, &QAction::triggered, this, [this, which] {
            TextEditor *t = m_canvas ? m_canvas->textEditor() : nullptr;
            if (!t || !t->isActive())
                return;
            if (which.endsWith(QLatin1String("cut")))
                t->cut();
            else if (which.endsWith(QLatin1String("copy")))
                t->copy();
            else
                t->paste();
        });
        m_implemented.insert(id);
    }

    if (m_canvas) {
        connect(m_canvas, &CanvasView::objectClicked, this,
                [this](const QString &id, const QPointF &at) { applyFormatPainter(id, at); });
        connect(m_canvas, &CanvasView::textEditingChanged, this, [this] {
            refreshTextActions();
            refreshContextToolbar();
        });
        connect(m_canvas, &CanvasView::selectionChanged, this,
                [this] { refreshTextActions(); });
    }
    refreshTextActions();
}

int MainWindow::substituteMissingFonts()
{
    if (!m_publication)
        return 0;
    const QHash<QString, QString> missing =
        Text::FontCatalogue::substitutions(m_publication->fontsUsed());
    if (missing.isEmpty())
        return 0;

    // Substituted, not merely reported. A publication that opens in a face
    // nobody has is a publication whose line breaks are wrong, and leaving
    // the name in place so that it reflows again on the designer's own
    // machine is worse than saying what we did — so we say what we did.
    QStringList lines;
    QStringList names = missing.keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString &name : names)
        lines << QStringLiteral("    %1 → %2").arg(name, missing.value(name));

    for (const QString &name : names)
        m_publication->replaceFont(name, missing.value(name));
    // The substitution is a change to the publication, but it is not the
    // user's change: saving over the file would lose the original font names
    // for good, so the document is left needing a save and the undo stack is
    // left empty. Edit ▸ Undo would be undoing something nobody did.
    if (m_undo)
        m_undo->clear();

    // Shown rather than run: a modal dialog in the middle of opening a file
    // stops the window finishing the open, and this is a report rather than a
    // question. It is a window and not a hint-bar line because a publication
    // whose fonts are not the designer's fonts is the single most important
    // thing to know on opening it.
    auto *report = new QMessageBox(this);
    report->setAttribute(Qt::WA_DeleteOnClose);
    report->setWindowModality(Qt::NonModal);
    report->setIcon(QMessageBox::Information);
    report->setObjectName(QStringLiteral("dialog:font-substitution"));
    report->setWindowTitle(QStringLiteral("Fonts"));
    report->setText(
        QStringLiteral("This publication asks for %1 font%2 this computer has not got. "
                       "%3 been set in the nearest installed face instead:\n\n%4\n\n"
                       "Install the missing fonts and reopen the publication to get them "
                       "back — the file still names them until it is saved.")
            .arg(missing.size())
            .arg(missing.size() == 1 ? QString() : QStringLiteral("s"),
                 missing.size() == 1 ? QStringLiteral("It has") : QStringLiteral("They have"),
                 lines.join(QLatin1Char('\n'))));
    report->show();
    showHint(QStringLiteral("%1 font%2 this computer has not got were set in the nearest "
                            "installed face.")
                 .arg(missing.size())
                 .arg(missing.size() == 1 ? QString() : QStringLiteral("s")));
    return missing.size();
}

void MainWindow::applyFormatPainter(const QString &objectId, const QPointF &pagePoint)
{
    if (!m_painterArmed || !m_publication || !m_undo || objectId.isEmpty())
        return;
    const Doc::PageObject *target = m_publication->object(objectId);
    if (!target)
        return;

    m_undo->begin();

    // The object half: fill, line, corner radius, opacity and the frame's own
    // text settings — everything that is formatting rather than identity.
    // Not the box, not the id, not the story: painting a format is not
    // copying an object.
    if (m_painterHasObject && m_painterObject.id != objectId) {
        Doc::PageObject edited = *target;
        edited.fill = m_painterObject.fill;
        edited.line = m_painterObject.line;
        edited.transparency = m_painterObject.transparency;
        edited.border = m_painterObject.border;
        edited.effects = m_painterObject.effects;
        edited.objectStyle = m_painterObject.objectStyle;
        edited.cornerRadius = m_painterObject.cornerRadius;
        edited.opacity = m_painterObject.opacity;
        edited.wrap = m_painterObject.wrap;
        if (Doc::isTextual(edited.type) && Doc::isTextual(m_painterObject.type)) {
            edited.style.inset = m_painterObject.style.inset;
            edited.style.columns = m_painterObject.style.columns;
            edited.style.columnGap = m_painterObject.style.columnGap;
            edited.style.verticalAlign = m_painterObject.style.verticalAlign;
            edited.balanceColumns = m_painterObject.balanceColumns;
        }
        m_publication->updateObject(edited);
    }

    // The text half (X9's new feature: the painter carries both). The
    // paragraph under the pointer, or the whole selection if there is one.
    if (m_painterHasText && !target->storyId.isEmpty()) {
        const Text::Story *story = m_publication->story(target->storyId);
        if (story) {
            const Text::Result &laid = m_publication->layoutFor(target->storyId);
            const Text::Caret at = Text::caretAt(laid, objectId, pagePoint);
            Text::Story copy = *story;
            Text::Range range(Text::Caret{at.paragraph, 0},
                              Text::Caret{at.paragraph,
                                          copy.paragraphs.at(at.paragraph).length()});
            if (TextEditor *t = m_canvas->textEditor();
                t && t->isActive() && t->storyId() == target->storyId && t->hasSelection())
                range = t->selection();
            copy.applyCharFormat(range, m_painterChar);
            copy.applyParaFormat(range, m_painterPara);
            if (!m_painterStyle.isEmpty())
                copy.setParagraphStyle(range, m_painterStyle);
            m_publication->setStory(copy);
            m_publication->applyAutofit(copy.id);
        }
    }

    m_undo->commit(QStringLiteral("Format Painter"));
    m_undo->breakMerge();
    // It stays armed: X9's painter is picked up once and used until it is put
    // away (`X9` p. 66), which is the whole difference from a paste-format.
    showHint(QStringLiteral("Painted. The Format Painter is still loaded — Ctrl+Shift+F puts "
                            "it away."));
}

void MainWindow::previewFont(const QString &family)
{
    if (!m_publication || !m_canvas)
        return;

    const auto restore = [this] {
        if (m_previewStoryId.isEmpty())
            return;
        m_publication->setStory(m_previewBefore);
        m_publication->setModified(m_previewWasModified);
        m_previewStoryId.clear();
    };

    if (family.isEmpty()) {
        restore();
        return;
    }

    const QStringList targets = textFrameTargets();
    if (targets.isEmpty())
        return;
    const QString storyId = m_publication->storyIdForFrame(targets.first());
    const Text::Story *story = m_publication->story(storyId);
    if (!story)
        return;

    if (m_previewStoryId != storyId) {
        restore();
        m_previewStoryId = storyId;
        m_previewBefore = *story;
        m_previewWasModified = m_publication->isModified();
    }

    // Over the selection if there is one, and over the whole story if there
    // is not — which is what makes hovering a face in the panel show what
    // choosing it would actually look like.
    Text::Story preview = m_previewBefore;
    Text::CharFormat format;
    format.family = family;
    TextEditor *text = m_canvas->textEditor();
    const Text::Range range = text && text->isActive() && text->hasSelection()
        ? text->selection()
        : Text::Range(preview.begin(), preview.end());
    preview.applyCharFormat(range, format);
    m_publication->setStory(preview);
    m_publication->setModified(m_previewWasModified);
}

void MainWindow::refreshTextActions()
{
    TextEditor *text = m_canvas ? m_canvas->textEditor() : nullptr;
    const bool caret = text && text->isActive();
    const QStringList frames = textFrameTargets();
    const bool frame = !frames.isEmpty();
    const bool objects = m_canvas && !m_canvas->selection().isEmpty();

    // What needs a caret in text, what needs a text frame, and what needs any
    // object at all. An action that is not available is disabled rather than
    // absent, which is the rule the whole window follows.
    static const char *needCaret[] = {
        "format.character", "format.paragraph", "format.bullets-and-numbering", "format.tabs",
        "format.clear-formatting", "format.reapply-style", "format.bold", "format.italic",
        "format.underline", "format.strikethrough", "format.superscript", "format.subscript",
        "format.align-left", "format.align-centre", "format.align-right", "format.justify",
        "format.case.sentence", "format.case.lower", "format.case.upper", "format.case.title",
        "format.case.toggle", "format.case.small-caps", "text.lock-to-baseline",
        "text.hyphenation",
        "insert.special-character.em-dash", "insert.special-character.en-dash",
        "insert.special-character.non-breaking-space",
        "insert.special-character.non-breaking-hyphen",
        "insert.special-character.optional-hyphen", "insert.special-character.em-space",
        "insert.special-character.en-space", "insert.special-character.thin-space",
        "insert.column-break", "insert.frame-break", "insert.page-break",
    };
    for (const char *id : needCaret)
        if (QAction *a = m_actions.value(QString::fromLatin1(id)))
            a->setEnabled(caret);

    static const char *needFrame[] = {
        "text.text-frame-properties", "text.frame-columns", "text.autoflow", "text.auto-frame",
        "text.fit-text", "text.enlarge-text-to-fit", "text.shrink-text-on-overflow",
        "text.autofit-options.no-autofit", "text.autofit-options.shrink-on-overflow",
        "text.autofit-options.autofit", "text.autofit-options.auto-frame",
        "text.path-text.none", "text.path-text.straight", "text.path-text.top-circle",
        "text.path-text.bottom-circle", "text.path-text.freehand", "text.path-text.curved",
        "text.unlink-frame", "text.fill-with-placeholder-text", "insert.placeholder-text",
        // §14.5 is "opened from §9.11, Edit ▸ Edit Story", and §9.11 is a
        // *selection* row — its Edit Story control is `selectionOnly`. So a
        // selected text frame is enough, and requiring a caret (which these two
        // did until JAN-683) made the menu disagree with the specification and
        // with the button beside it. `textFrameTargets()` reads the caret first
        // and falls back to the selection, which is the same order again.
        "text.edit-story", "edit.edit-story",
    };
    for (const char *id : needFrame)
        if (QAction *a = m_actions.value(QString::fromLatin1(id)))
            a->setEnabled(frame);

    if (QAction *a = m_actions.value(QStringLiteral("text.link-frames")))
        a->setEnabled(m_canvas && m_canvas->selection().size() >= 2);
    for (const QString &id : {QStringLiteral("text.text-wrap"),
                              QStringLiteral("text.edit-wrap-outline"),
                              QStringLiteral("format.format-painter")})
        if (QAction *a = m_actions.value(id))
            a->setEnabled(objects || caret);
    if (QAction *a = m_actions.value(QStringLiteral("text.anchor-object")))
        a->setEnabled(objects && caret);
    if (QAction *a = m_actions.value(QStringLiteral("text.anchor-properties"))) {
        const Doc::PageObject *object =
            objects && m_publication ? m_publication->object(m_canvas->selection().first())
                                     : nullptr;
        a->setEnabled(object && object->anchor.isAnchored());
    }
    if (QAction *a = m_actions.value(QStringLiteral("text.language")))
        a->setEnabled(caret);

    // The checkable ones follow the caret.
    if (caret) {
        const Text::ResolvedChar character = text->resolvedCharFormat();
        const Text::ResolvedPara paragraph = text->resolvedParaFormat();
        const struct { const char *id; bool on; } checks[] = {
            {"format.bold", character.bold},
            {"format.italic", character.italic},
            {"format.underline", character.underline},
            {"format.strikethrough", character.strikethrough},
            {"format.superscript", character.position == Text::Position::Superscript},
            {"format.subscript", character.position == Text::Position::Subscript},
            {"format.align-left", paragraph.align == Text::Align::Left},
            {"format.align-centre", paragraph.align == Text::Align::Centre},
            {"format.align-right", paragraph.align == Text::Align::Right},
            // Ticked for all four justified alignments. Comparing against
            // `Align::Justify` alone left a force-justified paragraph with no
            // alignment ticked at all, which reads as "none of these" on a run
            // of four exclusive items (JAN-825).
            {"format.justify", Text::isJustified(paragraph.align)},
            {"text.lock-to-baseline", paragraph.lockToBaseline},
        };
        for (const auto &check : checks) {
            if (QAction *a = m_actions.value(QString::fromLatin1(check.id))) {
                a->setCheckable(true);
                const QSignalBlocker block(a);
                a->setChecked(check.on);
            }
        }
    }

    // And the autofit radio set follows the story.
    if (frame && m_publication) {
        const QString storyId = m_publication->storyIdForFrame(frames.first());
        const Text::Story *story = m_publication->story(storyId);
        const Text::Autofit mode = story ? story->autofit : Text::Autofit::None;
        const struct { const char *id; Text::Autofit value; } modes[] = {
            {"text.autofit-options.no-autofit", Text::Autofit::None},
            {"text.autofit-options.shrink-on-overflow", Text::Autofit::ShrinkOnOverflow},
            {"text.autofit-options.autofit", Text::Autofit::Autofit},
            {"text.autofit-options.auto-frame", Text::Autofit::AutoFrame},
        };
        for (const auto &one : modes) {
            if (QAction *a = m_actions.value(QString::fromLatin1(one.id))) {
                a->setCheckable(true);
                const QSignalBlocker block(a);
                a->setChecked(mode == one.value);
            }
        }
        const Doc::PageObject *object = m_publication->object(frames.first());
        const Text::PathKind path = object ? object->path.kind : Text::PathKind::None;
        const struct { const char *id; Text::PathKind value; } kinds[] = {
            {"text.path-text.none", Text::PathKind::None},
            {"text.path-text.straight", Text::PathKind::Straight},
            {"text.path-text.top-circle", Text::PathKind::TopCircle},
            {"text.path-text.bottom-circle", Text::PathKind::BottomCircle},
            {"text.path-text.freehand", Text::PathKind::Freehand},
            {"text.path-text.curved", Text::PathKind::Curved},
        };
        for (const auto &one : kinds) {
            if (QAction *a = m_actions.value(QString::fromLatin1(one.id))) {
                a->setCheckable(true);
                const QSignalBlocker block(a);
                a->setChecked(path == one.value);
            }
        }
    }
}

void MainWindow::markUnimplemented()
{
    for (auto it = m_actions.cbegin(); it != m_actions.cend(); ++it) {
        if (m_implemented.contains(it.key()))
            continue;
        QAction *a = it.value();
        if (a->menu())
            continue; // a submenu, which its own items speak for
        a->setEnabled(false);
        // The sentence the item was already given, with the phase that brings
        // it run on after. Read off the action rather than looked up again:
        // `buildMenus()` has already resolved this item through
        // `Hints::forMenu()`, which knows the id and therefore knows which of
        // the two *Delete*s this is, and recomposing from the label here would
        // throw that away and reintroduce the mismatch JAN-724 fixed.
        //
        // An item with nothing to say keeps nothing: the phase alone is more
        // use than its own name and a phase, and the guardrail counts the
        // missing sentence either way.
        const QString hint = a->toolTip();
        a->setToolTip(hint.isEmpty()
                              ? phaseFor(it.key())
                              : QStringLiteral("%1 — %2").arg(hint, phaseFor(it.key())));
        a->setStatusTip(a->toolTip());
    }
}

// ------------------------------------------------------------------- files

void MainWindow::adopt(Doc::Publication *publication)
{
    Doc::Publication *old = m_publication;
    Doc::UndoStack *oldUndo = m_undo;

    // The preview keeps a bare pointer to the publication it shows, and the
    // old one is deleted below. Opening or starting a publication goes back
    // to the page, and the preview lets go of the old one even when it is
    // hidden, so nothing it paints later can reach freed memory (JAN-1037).
    if (m_preview) {
        if (isPreviewing())
            leavePrintPreview();
        m_preview->setPublication(nullptr, m_preview->job());
    }

    // A presentation shows the publication being replaced.
    if (m_presenter) {
        m_presenter->end();
        delete m_presenter;
    }

    m_publication = publication;
    m_undo = new Doc::UndoStack(publication, this);

    connect(m_publication, &Doc::Publication::modifiedChanged, this, [this] {
        refreshTitle();
        refreshEditActions();
    });
    // §13's preflight dot goes dim when the publication changes: it reports
    // the last check and a check that is out of date is worse than none.
    connect(m_publication, &Doc::Publication::changed, this, [this] {
        if (!m_preflightCurrent)
            return;
        m_preflightCurrent = false;
        refreshPreflightDot();
    });
    connect(m_publication, &Doc::Publication::currentPageChanged, this, [this] {
        refreshStatusBar();
        refreshContextToolbar();
        refreshPageNotes();
    });
    connect(m_publication, &Doc::Publication::structureChanged, this,
            [this] { refreshStatusBar(); });
    connect(m_publication, &Doc::Publication::layersChanged, this,
            [this] { refreshStatusBar(); });
    connect(m_publication, &Doc::Publication::guidesChanged, this,
            [this] { refreshViewActions(); });
    connect(m_publication, &Doc::Publication::editingMasterChanged, this, [this] {
        refreshContextToolbar();
        refreshStatusBar();
        refreshPageNotes();
    });
    // Undo and redo reload the whole publication, notes and all.
    connect(m_undo, &Doc::UndoStack::snapshotApplied, this, &MainWindow::refreshPageNotes);
    connect(m_undo, &Doc::UndoStack::stateChanged, this, &MainWindow::refreshEditActions);

    m_canvas->setPublication(m_publication, m_undo);
    m_canvas->zoomToDefault();
    if (m_pagesPanel)
        m_pagesPanel->setPublication(m_publication, m_undo);
    if (m_layersPanel) {
        m_layersPanel->setCanvas(m_canvas);
        m_layersPanel->setPublication(m_publication, m_undo);
    if (m_preflightPanel)
        m_preflightPanel->setPublication(m_publication, m_undo);
    }
    if (m_imagesPanel) {
        m_imagesPanel->setCanvas(m_canvas);
        m_imagesPanel->setPublication(m_publication, m_undo);
    }
    if (m_chartDataPanel) {
        m_chartDataPanel->setCanvas(m_canvas);
        m_chartDataPanel->setPublication(m_publication, m_undo);
    }
    if (m_chartsPanel) {
        m_chartsPanel->setCanvas(m_canvas);
        m_chartsPanel->setPublication(m_publication, m_undo);
    }
    if (m_storyPanel)
        m_storyPanel->follow(m_canvas);
    for (TextPanel *panel : {static_cast<TextPanel *>(m_characterPanel),
                             static_cast<TextPanel *>(m_paragraphPanel),
                             static_cast<TextPanel *>(m_textStylesPanel),
                             static_cast<TextPanel *>(m_fontsPanel)})
        if (panel)
            panel->setCanvas(m_canvas);
    if (m_transformPanel) {
        m_transformPanel->setCanvas(m_canvas);
        m_transformPanel->setPublication(m_publication, m_undo);
    }
    if (m_alignPanel) {
        m_alignPanel->setCanvas(m_canvas);
        m_alignPanel->setPublication(m_publication, m_undo);
    }
    for (ColourPanelBase *panel : {static_cast<ColourPanelBase *>(m_colourPanel),
                                   static_cast<ColourPanelBase *>(m_swatchesPanel),
                                   static_cast<ColourPanelBase *>(m_linePanel),
                                   static_cast<ColourPanelBase *>(m_transparencyPanel),
                                   static_cast<ColourPanelBase *>(m_stylesPanel),
                                   static_cast<ColourPanelBase *>(m_schemesPanel)}) {
        if (!panel)
            continue;
        panel->setCanvas(m_canvas);
        panel->setPublication(m_publication, m_undo);
    }
    // The Assets tab can be opened by clicking it, not only through Insert ▸
    // Asset, and its Online row inserts from there (JAN-1097).
    if (m_assetsPanel)
        m_assetsPanel->setPublication(m_publication, m_undo);
    // And so can the Gallery tab: opened that way it had no publication, so a
    // double-click or Insert on a logo did nothing at all (JAN-1159).
    if (m_galleryPanel)
        m_galleryPanel->setPublication(m_publication, m_undo);
    if (m_publication) {
        connect(m_publication, &Doc::Publication::storiesChanged, this, [this] {
            refreshTextActions();
            refreshContextToolbar();
            refreshStatusBar();
        });
    }

    refreshPageNotes();

    if (QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"))) {
        const QSignalBlocker block(facing);
        facing->setChecked(m_publication->setup().facingPages);
    }

    refreshTitle();
    refreshStatusBar();
    refreshEditActions();
    refreshViewActions();
    refreshContextToolbar();
    m_hRuler->update();
    m_vRuler->update();

    // Disconnect before deleting rather than relying on ~QObject to do it:
    // between deleteLater() and the event loop these are still live, and a
    // signal from the publication being replaced would reach a window that has
    // already moved on to a different one.
    if (oldUndo) {
        oldUndo->disconnect(this);
        oldUndo->deleteLater();
    }
    if (old) {
        old->disconnect(this);
        old->deleteLater();
    }
    // Section K's items — Insert ▸ Asset, Tools ▸ Update Object Default, the
    // Insert ▸ Variable submenu — depend on there being a publication, and
    // this is where there starts to be one.
    refreshAppActions();
    rebuildAppMenus();
}

void MainWindow::newPublication()
{
    if (!maybeSave())
        return;
    adopt(ThemeColours::blankPublication(this));
    setTool(QStringLiteral("pointer"));
    showHint(QStringLiteral("A new publication. Draw a text frame and start typing."));
}

QString MainWindow::documentLabel() const
{
    const QString file = m_publication && !m_publication->filePath().isEmpty()
        ? QFileInfo(m_publication->filePath()).fileName()
        : (m_publication ? m_publication->name() : QString());
    const QString dirty = m_publication && m_publication->isModified()
        ? QStringLiteral("*")
        : QString();
    return file + dirty;
}

void MainWindow::refreshTitle()
{
    // The plain product name: the "rebuild" marker it once carried (JAN-474)
    // came off when this became the only PAGEdesigner (JAN-1114).
    setWindowTitle(QStringLiteral("%1 — %2").arg(documentLabel(),
                                                 App::Build::plainName()));
}

void MainWindow::openDialog()
{
    QSettings settings;
    const QString last = settings.value(QStringLiteral("lastDirectory"),
                                        QStandardPaths::writableLocation(
                                            QStandardPaths::DocumentsLocation))
                             .toString();

    QStringList filters{Doc::PagcFile::nameFilter()};
    if (Doc::PppImport::available())
        filters.append(Doc::PppImport::nameFilter());
    filters.append(QStringLiteral("All files (*)"));

    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Publication"),
                                                      last, filters.join(QStringLiteral(";;")));
    if (path.isEmpty())
        return;
    openFile(path);
}

bool MainWindow::openFile(const QString &path)
{
    if (!maybeSave())
        return false;

    const QString suffix = QFileInfo(path).suffix().toLower();
    auto *fresh = new Doc::Publication(this);

    if (suffix == QLatin1String("ppp")) {
        const Doc::PppImport::Result r = Doc::PppImport::read(path, fresh);
        if (!r.ok) {
            fresh->deleteLater();
            // Reported rather than shown, because openFile is reachable from
            // the command line and a blocking dialog there never returns:
            // AppDialogs::problem() in app/src/ui/AppDialogs.h has the
            // measurement.
            AppDialogs::problem(this, r.error);
            return false;
        }
        adopt(fresh);
        setTool(QStringLiteral("pointer"));
        substituteMissingFonts();
        QString message = QStringLiteral("Imported %1 from %2 — this is a new, unsaved "
                                         "publication and the original is untouched.")
                              .arg(QFileInfo(path).fileName(),
                                   r.sourceApp.isEmpty() ? QStringLiteral("PagePlus")
                                                         : r.sourceApp);
        if (r.themed > 0) {
            // Said, rather than left to look like an ordinary embedded
            // picture: these came out of a copy of Serif's install folder and
            // not out of the file that was opened.
            message += r.themed == 1
                ? QStringLiteral(" One picture was not in the publication at all — Serif linked "
                                 "it out of its own install folder and kept only the path, and it "
                                 "is drawn from a copy of that folder.")
                : QStringLiteral(" %1 pictures were not in the publication at all — Serif linked "
                                 "them out of its own install folder and kept only the paths, and "
                                 "they are drawn from a copy of that folder.")
                      .arg(r.themed);
        }
        if (!r.skipped.isEmpty())
            message += QStringLiteral(" Not placed: %1.")
                           .arg(r.skipped.join(QStringLiteral(", ")));
        showHint(message);
        // Deliberately not added to the recent list: the recent list is a list
        // of this application's own publications, and an entry pointing at a
        // `.ppp` would reopen as a fresh import every time.
        return true;
    }

    const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(path, fresh);
    if (!r.ok) {
        fresh->deleteLater();
        AppDialogs::problem(this, r.error);
        return false;
    }

    fresh->setFilePath(r.converted ? QString() : path);
    fresh->setModified(r.converted);
    adopt(fresh);
    setTool(QStringLiteral("pointer"));
    substituteMissingFonts();
    addRecent(path);
    QSettings().setValue(QStringLiteral("lastDirectory"), QFileInfo(path).absolutePath());

    if (r.converted) {
        QString message = QStringLiteral("Opened %1, saved by the previous PAGEdesigner. "
                                         "Saving it will write the current format.")
                              .arg(QFileInfo(path).fileName());
        if (!r.skipped.isEmpty())
            message += QStringLiteral(" Objects this publication has no place for: %1.")
                           .arg(r.skipped.join(QStringLiteral(", ")));
        showHint(message);
    } else {
        showHint(QStringLiteral("Opened %1.").arg(QFileInfo(path).fileName()));
    }
    return true;
}

bool MainWindow::save()
{
    if (!m_publication)
        return false;
    m_canvas->endTextEdit();
    if (m_publication->filePath().isEmpty())
        return saveAs();

    // The previous save, kept beside the file when Options ▸ Saving asks for
    // it. Copied rather than renamed, so the file is never missing for the
    // moment between the two.
    const QString target = m_publication->filePath();
    if (App::preferences().keepBackup && QFileInfo::exists(target)) {
        const QString backup = target + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(target, backup);
    }

    // A publication from before Version History, or one opened from a file
    // that has none, is given its history by its first save (JAN-1096).
    if (m_publication->historyId().isEmpty())
        m_publication->setHistoryId(App::Versions::newHistoryId());

    QString error;
    if (!Doc::PagcFile::write(target, m_publication, &error)) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), error);
        return false;
    }
    keepVersion();
    m_publication->setModified(false);
    if (m_undo)
        m_undo->stack()->setClean();
    addRecent(m_publication->filePath());
    // Saved work needs no recovery copy. Both keys, because a publication that
    // has just been given a path was unsaved a moment ago and its copy is
    // under the window's key.
    App::Session::clearAutosave(m_publication->filePath());
    App::Session::clearAutosave(m_recoveryKey);
    showHint(QStringLiteral("Saved to %1.").arg(m_publication->filePath()));
    refreshTitle();
    return true;
}

bool MainWindow::saveAs()
{
    if (!m_publication)
        return false;
    m_canvas->endTextEdit();

    QString start = m_publication->filePath();
    if (start.isEmpty()) {
        // The shared `just a...` folder in Documents, which the whole
        // collection uses (docs/CARRY-OVER.md §1).
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
            + QStringLiteral("/just a...");
        QDir().mkpath(dir);
        QString name = m_publication->name();
        name.remove(QRegularExpression(QStringLiteral("[^\\w .-]")));
        start = dir + QLatin1Char('/') + name.trimmed() + Doc::PagcFile::extension();
    }

    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Publication As"),
                                                start, Doc::PagcFile::nameFilter());
    if (path.isEmpty())
        return false;
    if (!path.endsWith(Doc::PagcFile::extension(), Qt::CaseInsensitive))
        path += Doc::PagcFile::extension();

    // A new file is a new history, so this file and the one it was saved from
    // do not share one (JAN-1096). Saving over the same file is not new.
    const QString previousHistory = m_publication->historyId();
    if (previousHistory.isEmpty() || path != m_publication->filePath())
        m_publication->setHistoryId(App::Versions::newHistoryId());

    QString error;
    if (!Doc::PagcFile::write(path, m_publication, &error)) {
        m_publication->setHistoryId(previousHistory);
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), error);
        return false;
    }
    m_publication->setFilePath(path);
    keepVersion();
    m_publication->setModified(false);
    if (m_undo)
        m_undo->stack()->setClean();
    addRecent(path);
    QSettings().setValue(QStringLiteral("lastDirectory"), QFileInfo(path).absolutePath());
    showHint(QStringLiteral("Saved to %1.").arg(path));
    refreshTitle();
    return true;
}

void MainWindow::keepVersion()
{
    const App::Preferences &p = App::preferences();
    if (!p.keepVersions || !m_publication)
        return;
    QString error;
    const QImage preview = Render::thumbnail(m_publication, 0, QSize(256, 256));
    if (App::Versions::record(m_publication->historyId(), m_publication->filePath(), preview,
                              &error)
            .isEmpty()) {
        // Said, not shown as a problem: the save itself has worked.
        qWarning("version history: %s", qPrintable(error));
        return;
    }
    App::Versions::prune(qint64(p.versionsLimitMB) * 1024 * 1024);
}

void MainWindow::versionHistoryDialog()
{
    if (!m_publication)
        return;
    const QString title = m_publication->filePath().isEmpty()
        ? m_publication->name()
        : QFileInfo(m_publication->filePath()).fileName();
    const QString chosen =
        AppDialogs::versionHistory(this, m_publication->historyId(), title);
    if (chosen.isEmpty())
        return;

    App::Versions::Version version;
    for (const App::Versions::Version &v : App::Versions::list(m_publication->historyId())) {
        if (v.file == chosen)
            version = v;
    }

    // A copy in a window of its own, as Resize Publication's is: no file, so
    // Ctrl+S there asks where, and this publication cannot be written over.
    auto *target = new MainWindow();
    target->setAttribute(Qt::WA_DeleteOnClose);
    target->resize(size());
    auto *copy = new Doc::Publication(target);
    QString error;
    if (!App::Versions::restore(version, copy, &error)) {
        delete target;
        AppDialogs::problem(this, error);
        return;
    }
    const QString when = version.saved.toLocalTime().toString(QStringLiteral("d MMM yyyy HH.mm"));
    const QString base = m_publication->filePath().isEmpty()
        ? m_publication->name()
        : QFileInfo(m_publication->filePath()).completeBaseName();
    copy->setName(QStringLiteral("%1 (%2)").arg(base, when));
    target->adopt(copy);
    target->show();
    target->showHint(QStringLiteral("The version saved %1. This is a copy; the publication "
                                    "it came from is unchanged.")
                         .arg(version.saved.toLocalTime().toString(
                             QStringLiteral("d MMM yyyy, HH:mm"))));
}

bool MainWindow::maybeSave()
{
    if (!m_publication || !m_publication->isModified())
        return true;
    const auto answer = QMessageBox::warning(
        this, QStringLiteral("just a... PAGEdesigner"),
        QStringLiteral("%1 has changes that are not saved.")
            .arg(m_publication->filePath().isEmpty()
                     ? m_publication->name()
                     : QFileInfo(m_publication->filePath()).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

QMenu *MainWindow::createPopupMenu()
{
    // Qt's, and the only menu in this window app/src does not build — which is
    // why `grep "new QMenu"` missed it and the JAN-770 guardrail found it on
    // its first run. Right-clicking the toolbar area opens it, and every item
    // in it is one of *our* toolbars or Studio panels, listed by the window
    // title we gave it: "Standard", "Attributes", "Pages · Layers · Preflight".
    QMenu *menu = QMainWindow::createPopupMenu();
    if (!menu)
        return nullptr;
    // Named, so a failure in the guardrail says "toolbarAreaMenu" rather than
    // falling back to this class's name, which says nothing about which of the
    // window's menus is meant.
    menu->setObjectName(QStringLiteral("toolbarAreaMenu"));
    Hints::showOnHover(menu);
    const QList<QAction *> items = menu->actions();
    for (QAction *a : items) {
        // Separators only. Emptiness is *not* the test for "has no hint here":
        // QAction::toolTip() falls back to text(), so an action nobody wrote
        // one for answers with its own label and `!toolTip().isEmpty()` is true
        // of every item on this menu. That is the same fallback the guardrail
        // treats as unset, and writing the guard the other way is how this loop
        // first ran as a no-op.
        if (a->isSeparator())
            continue;
        // Composed rather than authored, and this is the case where composing
        // is plainly right: the list is *this window's own* toolbars and
        // docks, a dock group's title changes as panels are moved between
        // groups ("Colour · Swatches · Line +3"), and a row per title would be
        // a copy of a list the person using it rearranges. What the item does
        // is the same sentence for all of them, which is also why it is one
        // line here and not twelve rows in the file.
        a->setToolTip(QStringLiteral("Show or hide %1 — a tick means it is on screen now")
                              .arg(a->text()));
    }
    return menu;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }

    // A clean close leaves nothing to recover: the copy exists for the run
    // that *does not* get here.
    App::Session::clearAutosave(m_publication && !m_publication->filePath().isEmpty()
                                    ? m_publication->filePath()
                                    : m_recoveryKey);

    // And the last window out writes down what was open, so
    // restore-last-session has something to restore. The last one, because a
    // list written by each in turn would end up holding only the last to
    // close (parity A).
    QVector<App::Session::OpenFile> open;
    for (MainWindow *window : openWindows()) {
        if (window == this || !window->publication())
            continue;
        App::Session::OpenFile file;
        file.path = window->publication()->filePath();
        file.page = window->publication()->currentPageIndex();
        if (!file.path.isEmpty())
            open.append(file);
    }
    if (m_publication && !m_publication->filePath().isEmpty()) {
        App::Session::OpenFile file;
        file.path = m_publication->filePath();
        file.page = m_publication->currentPageIndex();
        open.append(file);
    }
    if (openWindows().size() <= 1)
        App::Session::remember(open);

    // And how the window itself was left — its size, its place, and where its
    // docks are — so the next run opens the same way (JAN-981). Every close,
    // not only the last: with two windows open, the one closed last is the
    // one the next run looks like.
    App::Session::WindowState window;
    window.geometry = saveGeometry();
    window.state = saveState(kWindowStateVersion);
    App::Session::rememberWindow(window);

    event->accept();
}

void MainWindow::importPagePlus()
{
    QString whyNot;
    if (!Doc::PppImport::available(&whyNot)) {
        QMessageBox::information(this, QStringLiteral("just a... PAGEdesigner"), whyNot);
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open a PagePlus Publication"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        Doc::PppImport::nameFilter());
    if (path.isEmpty())
        return;
    openFile(path);
}

void MainWindow::placePdf()
{
    if (!m_publication || !m_undo)
        return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Place a PDF"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        QStringLiteral("PDF documents (*.pdf)"));
    if (path.isEmpty())
        return;

    QPdfDocument pdf;
    if (pdf.load(path) != QPdfDocument::Error::None) {
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"),
                             QStringLiteral("%1 could not be read as a PDF.")
                                 .arg(QFileInfo(path).fileName()));
        return;
    }

    PageObject o;
    o.type = ObjectType::Pdf;
    o.source = path;
    o.sourcePage = 1;
    o.name = QFileInfo(path).fileName();
    // A PDF page is already in points, which is the unit this application
    // counts in, so a placed PDF arrives at its true size.
    const QSizeF size = pdf.pagePointSize(0);
    const QRectF margins = m_publication->setup().marginRect();
    QSizeF box = size.isValid() ? size : QSizeF(200, 280);
    if (box.width() > margins.width() || box.height() > margins.height()) {
        const double fit = qMin(margins.width() / box.width(), margins.height() / box.height());
        box *= fit;
    }
    o.box = QRectF(margins.topLeft(), box);

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(QStringLiteral("Place PDF"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(QStringLiteral("Placed page 1 of %1, %2 × %3.")
                 .arg(QFileInfo(path).fileName(),
                      Units::format(o.box.width(), m_publication->unit(), false),
                      Units::format(o.box.height(), m_publication->unit())));
}

QString MainWindow::choosePictureFile(QSize *pixels)
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Insert a Picture"),
        Pic::sharedFolder(Pic::SharedFolder::Pictures), Pic::openFilter());
    if (path.isEmpty())
        return QString();
    if (!Pic::probe(path, pixels, nullptr)) {
        const Pic::Format *format = Pic::formatFor(path);
        QMessageBox::warning(
            this, QStringLiteral("just a... PAGEdesigner"),
            format && !format->canRead
                ? QStringLiteral("%1 is a %2 picture, which this installation cannot read. "
                                 "Install %3.")
                      .arg(QFileInfo(path).fileName(), format->name, format->how)
                : QStringLiteral("%1 could not be read as a picture.")
                      .arg(QFileInfo(path).fileName()));
        return QString();
    }
    return path;
}

void MainWindow::insertPicture()
{
    if (!m_publication || !m_undo)
        return;
    QSize pixels;
    const QString path = choosePictureFile(&pixels);
    if (path.isEmpty())
        return;

    // Either a new picture or a replacement for the selected frame's: §9.17's
    // Replace Picture and Insert ▸ Picture ▸ From File are the same operation
    // with and without a frame to put it in, which is also why §9.16's Insert
    // Picture button comes here.
    const QString frame = pictureTarget();

    QString error;
    QString id;
    m_undo->begin();
    if (!frame.isEmpty()) {
        if (m_publication->setPictureSource(frame, path, false, &error))
            id = frame;
    } else {
        const QRectF margins = m_publication->setup().marginRect();
        id = m_publication->placePicture(
            QRectF(margins.topLeft(), m_canvas->placedPictureSize(pixels)), path, false, &error);
    }
    if (id.isEmpty()) {
        m_undo->abandon();
        QMessageBox::warning(this, QStringLiteral("just a... PAGEdesigner"), error);
        return;
    }
    m_undo->commit(frame.isEmpty() ? QStringLiteral("Insert Picture")
                                   : QStringLiteral("Replace Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});

    const double dpi = m_canvas->pictureDpi();
    if (dpi > 0 && dpi < 150)
        showHint(QStringLiteral("%1 dpi at this size — low for print. Make the frame smaller, "
                                "or use a bigger picture.")
                     .arg(qRound(dpi)));
}

void MainWindow::publicationSetupDialog()
{
    if (!Dialogs::publicationSetup(this, m_publication, m_undo))
        return;
    m_canvas->zoomToDefault();
    refreshTitle();
    refreshStatusBar();
    if (QAction *facing = m_actions.value(QStringLiteral("view.facing-pages"))) {
        const QSignalBlocker block(facing);
        facing->setChecked(m_publication->setup().facingPages);
    }
    const Doc::Impose::Result imposed = m_publication->imposition();
    if (!imposed.ok())
        showHint(imposed.error);
    else if (m_publication->setup().imposition != Doc::Impose::Mode::None)
        showHint(QStringLiteral("%1 — %2 sheet%3 of paper. View \u25B8 Booklet View shows "
                                "the printed order.")
                     .arg(Doc::Impose::modeName(m_publication->setup().imposition))
                     .arg(imposed.paperCount())
                     .arg(imposed.paperCount() == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::resizePublicationDialog()
{
    if (!m_publication || !m_undo)
        return;
    const Dialogs::ResizeChoice choice = Dialogs::resizePublication(this, m_publication);
    if (!choice.ok)
        return;

    const auto said = [&](const Doc::Publication::ResizeResult &r) {
        QString text = QStringLiteral("Resized to %1: everything at %2%")
                           .arg(choice.sizeName)
                           .arg(qRound(r.scale * 100));
        text += r.offset.isNull() ? QStringLiteral(".") : QStringLiteral(", centred.");
        if (r.stretched > 0)
            text += QStringLiteral(" %1 that ran edge to edge %2 stretched to the new edges.")
                        .arg(r.stretched == 1 ? QStringLiteral("One background or band")
                                              : QStringLiteral("%1 backgrounds and bands")
                                                    .arg(r.stretched),
                             r.stretched == 1 ? QStringLiteral("was")
                                              : QStringLiteral("were"));
        return text;
    };

    if (!choice.copy) {
        m_undo->begin();
        const Doc::Publication::ResizeResult r =
            m_publication->resizePublication(choice.size, choice.stockId);
        m_undo->commit(QStringLiteral("Resize Publication"));
        m_undo->breakMerge();
        m_canvas->zoomToDefault();
        refreshTitle();
        refreshStatusBar();
        showHint(said(r));
        return;
    }

    // The copy is the whole publication — pictures, stories, styles — through
    // the same JSON undo and saving use, so nothing can be left behind, and it
    // has no file yet: Ctrl+S in its window asks where, and cannot overwrite
    // the original (JAN-1082's "the copy option leaves the original
    // untouched").
    auto *target = new MainWindow();
    target->setAttribute(Qt::WA_DeleteOnClose);
    target->resize(size());
    auto *copy = new Doc::Publication(target);
    QString error;
    if (!copy->loadJson(m_publication->toJson(), &error)) {
        delete target;
        showHint(QStringLiteral("Could not copy the publication: %1").arg(error));
        return;
    }
    const QString base = m_publication->filePath().isEmpty()
        ? m_publication->name()
        : QFileInfo(m_publication->filePath()).completeBaseName();
    copy->setName(QStringLiteral("%1 (%2)").arg(base, choice.sizeName));
    copy->setFilePath(QString());
    const Doc::Publication::ResizeResult r = copy->resizePublication(choice.size, choice.stockId);
    copy->setModified(true);
    target->adopt(copy);
    target->show();
    target->showHint(said(r) + QStringLiteral(" This is a copy; the original is unchanged."));
}

void MainWindow::translatePublicationDialog()
{
    if (!m_publication)
        return;
    const TranslateDialog::Outcome outcome = TranslateDialog::run(this, *m_publication);
    if (!outcome.ok)
        return;

    // A copy in a window of its own, as Resize Publication's copy is: the
    // whole publication through its JSON, with no file yet, so Ctrl+S there
    // asks where and the original cannot be written over.
    auto *target = new MainWindow();
    target->setAttribute(Qt::WA_DeleteOnClose);
    target->resize(size());
    auto *copy = new Doc::Publication(target);
    QString error;
    if (!copy->loadJson(m_publication->toJson(), &error)) {
        delete target;
        showHint(QStringLiteral("Could not copy the publication: %1").arg(error));
        return;
    }
    const QString language = Text::Translate::languageName(outcome.to);
    const QString base = m_publication->filePath().isEmpty()
        ? m_publication->name()
        : QFileInfo(m_publication->filePath()).completeBaseName();
    copy->setName(QStringLiteral("%1 (%2)").arg(base, language));
    copy->setFilePath(QString());
    const Doc::Publication::TranslateResult r =
        copy->translateText(outcome.done, Text::Translate::localeFor(outcome.to));
    copy->setModified(true);
    target->adopt(copy);
    target->show();

    QStringList parts;
    parts << QStringLiteral("%1 stor%2").arg(r.stories).arg(r.stories == 1 ? "y" : "ies");
    if (r.cells > 0)
        parts << QStringLiteral("%1 table cell%2").arg(r.cells).arg(r.cells == 1 ? "" : "s");
    if (r.altTexts > 0)
        parts << QStringLiteral("%1 alt text%2").arg(r.altTexts).arg(r.altTexts == 1 ? "" : "s");
    QString said = QStringLiteral("Translated into %1 in %2 s: %3. This is a copy; the original "
                                  "is unchanged.")
                       .arg(language)
                       .arg(qRound(outcome.seconds))
                       .arg(parts.join(QStringLiteral(", ")));
    if (r.overflowing.isEmpty()) {
        target->showHint(said + QStringLiteral(" Every frame still fits."));
        return;
    }
    target->showHint(said);

    // The frames whose words no longer fit, each a double-click away — a
    // translation is seldom the length of what it replaces.
    auto *dialog = new QDialog(target);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(QStringLiteral("dialog:translate-overflow"));
    dialog->setWindowTitle(QStringLiteral("Translate Publication"));
    auto *layout = new QVBoxLayout(dialog);
    auto *heading = new QLabel(
        QStringLiteral("The text in %1 frame%2 no longer fits now it is in %3. Double-click one "
                       "to go to it; make the frame bigger, link it on, or use Autofit.%4")
            .arg(r.overflowing.size())
            .arg(r.overflowing.size() == 1 ? QString() : QStringLiteral("s"))
            .arg(language)
            .arg(r.mixed > 0 ? QStringLiteral(" %1 sentence%2 had more than one formatting "
                                              "inside it and now takes the one most of it had.")
                                   .arg(r.mixed)
                                   .arg(r.mixed == 1 ? QString() : QStringLiteral("s"))
                             : QString()),
        dialog);
    heading->setWordWrap(true);
    layout->addWidget(heading);
    auto *list = new QListWidget(dialog);
    list->setObjectName(QStringLiteral("translate.overflowing"));
    for (const auto &o : r.overflowing) {
        QString where;
        if (o.page >= 0) {
            where = QStringLiteral("Page %1").arg(copy->pageNumberText(o.page));
        } else {
            const Doc::Master *m = copy->master(o.masterId);
            where = m ? m->name : QStringLiteral("A master page");
        }
        QString words;
        if (const Text::Story *story = copy->storyForFrame(o.objectId))
            words = story->plainText().simplified().left(48);
        auto *item = new QListWidgetItem(QStringLiteral("%1: “%2…”").arg(where, words), list);
        item->setData(Qt::UserRole, o.objectId);
        item->setData(Qt::UserRole + 1, o.page);
    }
    connect(list, &QListWidget::itemDoubleClicked, target, [target](QListWidgetItem *item) {
        target->goToObject(item->data(Qt::UserRole).toString(),
                           item->data(Qt::UserRole + 1).toInt());
    });
    layout->addWidget(list);
    auto *close = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    connect(close, &QDialogButtonBox::rejected, dialog, &QDialog::close);
    layout->addWidget(close);
    dialog->resize(460, 300);
    dialog->show();
}

// ------------------------------------------------------- masters and fields

void MainWindow::editMaster(const QString &masterId)
{
    if (!m_publication)
        return;
    m_publication->setEditingMaster(masterId);
    // Moving between a page and a master is not an edit, so it is not an undo
    // entry — but every readout and the whole context toolbar change.
    setTool(QStringLiteral("pointer"));
    refreshContextToolbar();
    refreshStatusBar();
    refreshViewActions();
    if (masterId.isEmpty()) {
        showHint(QStringLiteral("Back on page %1.")
                     .arg(m_publication->pageNumberText(m_publication->currentPageIndex())));
        return;
    }
    const Doc::Master *m = m_publication->master(masterId);
    showHint(QStringLiteral("Editing %1. What you put here shows on every page that uses "
                            "it.")
                 .arg(m ? m->name : QStringLiteral("a master page")));
}

QString MainWindow::insertField(Doc::Field field)
{
    if (!m_publication || !m_undo)
        return {};

    Doc::PageObject o;
    o.type = ObjectType::ArtisticText;
    o.field = field;
    o.name = field == Doc::Field::PageNumber ? QStringLiteral("Page number")
                                             : QStringLiteral("Page count");
    o.style.size = 10.0;
    o.style.inset = 0.0;
    // Just inside the bottom margin, where a folio goes — and the middle of
    // the page if the margins leave no room for one.
    const QRectF margins = m_publication->setup().marginRect();
    const QSizeF box(60, 16);
    QPointF at(margins.center().x() - box.width() / 2.0, margins.bottom() + 4);
    if (at.y() + box.height() > m_publication->setup().height)
        at.setY(margins.bottom() - box.height());
    o.box = QRectF(at, box);
    o.style.align = Qt::AlignHCenter;

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(field == Doc::Field::PageNumber ? QStringLiteral("Insert Page Number")
                                                   : QStringLiteral("Insert Page Count"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(m_publication->isEditingMaster()
                 ? QStringLiteral("A page-number field on a master shows # here and the "
                                  "real number on every page that uses it.")
                 : QStringLiteral("A page-number field. Put one on a master page and it "
                                  "appears on every page."));
    return id;
}

// ------------------------------------------------------------------ recents

void MainWindow::addRecent(const QString &path)
{
    QSettings settings;
    QStringList recent = settings.value(settingsRecentKey()).toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > kMaxRecent)
        recent.removeLast();
    settings.setValue(settingsRecentKey(), recent);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    QAction *holder = m_actions.value(QStringLiteral("file.open-recent"));
    if (!holder)
        return;
    QMenu *menu = holder->menu();
    if (!menu) {
        menu = new QMenu(this);
        holder->setMenu(menu);
    }
    menu->clear();

    const QStringList recent = QSettings().value(settingsRecentKey()).toStringList();
    for (const QString &path : recent) {
        QAction *a = menu->addAction(QFileInfo(path).fileName());
        a->setToolTip(path);
        a->setEnabled(QFileInfo::exists(path));
        connect(a, &QAction::triggered, this, [this, path] { openFile(path); });
    }
    if (!recent.isEmpty()) {
        menu->addSeparator();
        QAction *clear = menu->addAction(QStringLiteral("Clear the list"));
        connect(clear, &QAction::triggered, this, [this] {
            QSettings().remove(settingsRecentKey());
            rebuildRecentMenu();
        });
    }
    holder->setEnabled(!recent.isEmpty());
    menu->setEnabled(!recent.isEmpty());
}

// ------------------------------------------------------------ speaker notes

void MainWindow::refreshPageNotes()
{
    if (!m_pageNotes)
        return;
    const bool onPage = m_publication && !m_publication->isEditingMaster()
                        && m_publication->currentPageIndex() >= 0
                        && m_publication->currentPageIndex() < m_publication->pageCount();
    // A master has no notes of its own: they belong to the pages.
    m_pageNotes->setEnabled(onPage);
    const QString notes = onPage ? m_publication->page(m_publication->currentPageIndex()).notes
                                 : QString();
    if (m_pageNotes->toPlainText() == notes)
        return;
    m_fillingNotes = true;
    m_pageNotes->setPlainText(notes);
    m_fillingNotes = false;
}

void MainWindow::present(int page, QScreen *audience, Presenter::Layout layout)
{
    if (!m_publication || m_publication->pageCount() == 0 || m_presenter)
        return;
    if (isPreviewing())
        leavePrintPreview();
    if (m_publication->isEditingMaster())
        m_publication->setEditingMaster(QString());
    m_presenter = new Presenter(m_publication, page, this);
    connect(m_presenter, &Presenter::finished, this, [this](int last) {
        // Back in the window on the page the show ended on.
        if (m_publication && last >= 0 && last < m_publication->pageCount())
            m_publication->setCurrentPageIndex(last);
        if (m_presenter)
            m_presenter->deleteLater();
        activateWindow();
    });
    m_presenter->start(audience, layout);
}

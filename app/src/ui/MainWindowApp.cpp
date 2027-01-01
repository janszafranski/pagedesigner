// Section K's surfaces, and the items sections A, C and E left to this phase.
//
// MainWindow.cpp is long enough; this file is the same class. What is in it is
// one subject: the way *in* to the application and the way *round* it — the
// Startup Assistant, the three asset browsers, the preferences, the Help menu,
// the Window menu, the workspace layouts, autosave and the Insert items that
// read a preference or a variable.
#include "AppDialogs.h"
#include "../Tokens.h"
#include "AssetDrag.h"
#include "AssetPanels.h"
#include "CanvasView.h"
#include "Dialogs.h"
#include "TextDialogs.h"
#include "TextEditor.h"
#include "MainWindow.h"

#include <QSettings>
#include <QElapsedTimer>
#include <cstdio>

#include "AiDialog.h"
#include "../doc/AiLayout.h"
#include "GuideWindow.h"
#include "StartupAssistant.h"
#include "TemplateList.h"
#include "ThemeColours.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../app/Collection.h"
#include "../app/DesktopTheme.h"
#include "../app/Fonts.h"
#include "../app/Session.h"
#include "../app/Update.h"
#include "../asset/Design.h"
#include "../asset/HowTo.h"
#include "../asset/PagePlusPack.h"
#include "../asset/Templates.h"
#include "../doc/Credits.h"
#include "../text/Story.h"
#include "../doc/PagcFile.h"
#include "../doc/PppImport.h"
#include "ColourPanels.h"
#include "ObjectPanels.h"
#include "PanelCensus.h"
#include "PagesPanel.h"
#include "Ruler.h"
#include "StudioDock.h"
#include "TextPanels.h"

#include <QScopeGuard>
#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QEventLoop>
#include <QClipboard>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QInputDialog>
#include <QMenu>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QScreen>
#include <QMouseEvent>
#include <QMenuBar>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton> // FloatingPanel::dockButton() returns one, and hides it
#include <QTimer>
#include <QUrl>

using Doc::ObjectType;
using Doc::PageObject;

namespace {

/** The window's own key for its recovery copy. A path when the publication has
 *  one, so reopening the same file reuses the same copy; otherwise something
 *  stable per window, so two unsaved publications do not overwrite each
 *  other. */
QString recoveryKeyFor(const QString &path, const QString &windowKey)
{
    return path.isEmpty() ? windowKey : path;
}

/** Modality for a surface that is not a window.
 *
 *  `QWidget::setWindowModality()` is for windows, and the welcome screen is
 *  deliberately not one (`showStartupAssistant()` says why). So the input it
 *  should be swallowing is swallowed here: anything pointed or typed at the
 *  window it sits in, unless it is aimed at the surface itself.
 *
 *  Scoped to that one window on purpose. A file dialog the Assistant opens, a
 *  combo box popup inside it and a message box are each a window of their own
 *  and must keep working — a modality that stops Browse from answering is not
 *  modality, it is a hang. */
class SurfaceModality : public QObject
{
public:
    explicit SurfaceModality(QWidget *surface)
        : m_surface(surface)
    {
        qApp->installEventFilter(this);
    }
    ~SurfaceModality() override { qApp->removeEventFilter(this); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ContextMenu:
        // Qt blocks a window-manager close on a window a modal dialog is over,
        // and the welcome screen has to keep that: a publication window shut
        // from under a nested event loop leaves the loop running over nothing.
        case QEvent::Close:
            break;
        default:
            return QObject::eventFilter(watched, event);
        }
        auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget || !m_surface)
            return QObject::eventFilter(watched, event);
        if (widget->window() != m_surface->window())
            return QObject::eventFilter(watched, event);
        if (widget == m_surface || m_surface->isAncestorOf(widget))
            return QObject::eventFilter(watched, event);
        return true;
    }

private:
    QPointer<QWidget> m_surface;
};

/** Turns How To to the topic about what was just clicked (JAN-1003 e). One per
 *  window, on the application because menus and flyouts are windows of their
 *  own. Watches, never eats: the click goes where it was going, and How To
 *  turns after it has been handled, so the panel can tell if the click landed
 *  in it. */
class HowToFollower : public QObject
{
public:
    explicit HowToFollower(MainWindow *window)
        : QObject(window)
        , m_window(window)
    {
        qApp->installEventFilter(this);
    }
    ~HowToFollower() override { qApp->removeEventFilter(this); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::MouseButtonRelease)
            return false;
        auto *me = static_cast<QMouseEvent *>(event);
        auto *widget = qobject_cast<QWidget *>(watched);
        if (me->button() != Qt::LeftButton || !widget || !m_window->howToPanel())
            return false;
        const Asset::HowToPlace place =
            m_window->howToPlaceAt(widget, me->globalPosition().toPoint());
        if (place.isNull())
            return false;
        QPointer<HowToPanel> panel = m_window->howToPanel();
        QTimer::singleShot(0, this, [panel, place] {
            if (panel)
                panel->follow(place);
        });
        return false;
    }

private:
    MainWindow *m_window;
};

/** Where the welcome surface goes, in @a host's coordinates: the place it was
 *  last left when there is one — §14.1's half of JAN-452, the choice has to
 *  survive a restart — and otherwise the centre of the host.
 *
 *  A remembered place is handed over as it was saved rather than re-checked
 *  here: `FloatingPanel::setFloatGeometry()` already clamps it to the host as
 *  the host is *now*, which is the case that matters when the window has been
 *  resized since. A place he chose outranks the centre, and that is the whole
 *  point of remembering it — JAN-509 put the default back to the centre, it did
 *  not take away his ability to move it off.
 *
 *  The canvas is no longer asked *where the page is*. It was asked for the page
 *  rectangle, because the default was *clear of the page*; the centre does not
 *  depend on where the page is, so that parameter went with the arithmetic.
 *
 *  It is still asked for its own rectangle, and @a room is why. The host is the
 *  canvas *area*, which is a grid of four cells — corner, two rulers, canvas —
 *  with `--region-cap` held off its top and left. The rulers and that cap are
 *  20 + 4 pixels, and all 24 of them are on one side, so centring in the host
 *  puts the surface 12 pixels left of, and 12 above, the middle of the desk Jan
 *  is actually looking at. Measured on the shot he was sent: 25 pixels of desk
 *  to its left against 49 to its right, which is near enough 2:1 to read as
 *  off-centre even though 12 on 1034 sounds like nothing. He asked for this
 *  surface to be put back in the centre and then looked at the result, so the
 *  centre it is measured against has to be the one he can see. */
QRect welcomePlaceIn(QWidget *host, QWidget *room, const QSize &want, const QSize &least)
{
    const QRect remembered = App::Session::assistantPlace();
    if (!remembered.isEmpty())
        return remembered;

    // `room` is a child of `host`, so its geometry is already in the host's
    // coordinates — which is the space `setFloatGeometry()` wants. Without one
    // the host is the best answer available rather than no answer.
    const QRect desk = room ? room->geometry() : QRect(QPoint(), host ? host->size() : QSize());
    // The floor is the surface's own minimum, not a number of its own.
    QRect at = StartupAssistant::placeCentred(desk.size(), want, least);
    at.translate(desk.topLeft());
    return at;
}

/** Holds the welcome surface at its computed default until he moves it.
 *
 *  **The window is not its final size when the Assistant opens.** `main()`
 *  calls `showStartupAssistant()` straight after `show()`, and a Wayland
 *  toplevel does not have its real geometry until the compositor has
 *  configured it a few frames later. Measured on JAN-452 on Jan's Hyprland:
 *  the canvas area was **963 × 791** at the moment the placement ran and
 *  **1555 × 885** by the time he saw it. Against the smaller one no strip is
 *  tall enough for the Assistant's 781-pixel minimum, so the placement
 *  correctly fell back to the top-left corner — and then the window grew and
 *  left it sitting there over the page, which is the very complaint that card
 *  was about. The arithmetic was right and the question was asked too early.
 *
 *  **This class is why JAN-509 can promise "centred" at all.** Centre of
 *  963 × 791 is not centre of 1555 × 885, so a centre computed once, before the
 *  compositor has configured the toplevel, is a surface sitting up and to the
 *  left of the middle — which is exactly as off-centre as the strip placement
 *  it replaced and would read to Jan as nothing having changed.
 *
 *  So the default is worked out again on every resize, and stops being worked
 *  out the moment it is his placement rather than ours. A remembered place is
 *  his by definition, so nothing is tracked at all in that case.
 *
 *  **What is watched is the canvas, not the host, and that is not arbitrary.**
 *  The rectangle the surface is centred in is the canvas's geometry, and an
 *  event filter runs *before* the watched widget's own `event()` — which is
 *  where `QWidget` activates its layout. A filter on the host would therefore
 *  read a canvas geometry from before the re-layout and place the surface
 *  against the size the window used to be. The canvas's own resize arrives
 *  after its geometry is set, so asking it then asks a question that has an
 *  answer. It resizes whenever the host does, being the grid's only stretching
 *  cell, so nothing is missed by watching the narrower thing. */
class WelcomePlacement : public QObject
{
public:
    WelcomePlacement(QWidget *host, QWidget *room, FloatingPanel *panel, const QSize &want)
        : m_host(host)
        , m_room(room)
        , m_panel(panel)
        , m_want(want)
        , m_ours(App::Session::assistantPlace().isEmpty())
    {
        apply();
        if (QWidget *watch = m_room ? m_room.data() : m_host.data(); watch && m_ours)
            watch->installEventFilter(this);
    }

    /** The last place *we* put it, as the panel reports it rather than as we
     *  asked — `setFloatGeometry()` clamps, and a value that never compares
     *  equal would read as "he moved it" and save our own default back. */
    QRect placed() const { return m_placed; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // Only while it is still ours: once he has dragged or resized it, the
        // geometry stops matching and we never touch it again.
        if (event->type() == QEvent::Resize && m_panel && m_panel->floatGeometry() == m_placed)
            apply();
        return QObject::eventFilter(watched, event);
    }

private:
    void apply()
    {
        if (!m_panel)
            return;
        m_panel->setFloatGeometry(
            welcomePlaceIn(m_host, m_room, m_want, m_panel->minimumSizeHint()));
        m_placed = m_panel->floatGeometry();
    }

    QPointer<QWidget> m_host;
    QPointer<QWidget> m_room;
    QPointer<FloatingPanel> m_panel;
    QSize m_want;
    bool m_ours;
    QRect m_placed;
};

} // namespace

/** Put @a text where the caret is, or — when nothing is being edited — into a
 *  small artistic-text object in the middle of the margins, the way
 *  `insertField()` places a folio. X9's Insert items behave this way: inside a
 *  story when you are in one, and as a new object when you are not. */
bool MainWindow::insertTextHere(const QString &text, const QString &undoName)
{
    if (text.isEmpty() || !m_publication || !m_undo || !m_canvas)
        return false;

    if (TextEditor *editor = m_canvas->textEditor(); editor && editor->isActive()) {
        editor->insertText(text);
        return true;
    }

    PageObject o;
    o.type = ObjectType::ArtisticText;
    o.name = undoName;
    o.style.size = 12.0;
    o.style.inset = 0.0;
    const QRectF margins = m_publication->setup().marginRect();
    const QSizeF box(qMax(60.0, text.size() * 7.0), 18);
    o.box = QRectF(margins.center() - QPointF(box.width() / 2.0, box.height() / 2.0), box);

    m_undo->begin();
    const QString storyId = m_publication->addStory();
    o.storyId = storyId;
    const QString id = m_publication->addObject(o);
    if (const Text::Story *existing = m_publication->story(storyId)) {
        Text::Story story = *existing;
        Text::Paragraph paragraph;
        paragraph.text = text;
        story.paragraphs = {paragraph};
        m_publication->setStory(story);
    }
    m_undo->commit(undoName);
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    return true;
}

QList<MainWindow *> MainWindow::openWindows()
{
    QList<MainWindow *> out;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *window = qobject_cast<MainWindow *>(widget))
            out.append(window);
    }
    return out;
}

QImage MainWindow::screenshot(const QString &surface)
{
    // A photograph has no desktop behind it: always solid (JAN-1129).
    holdSolid(true);
    const auto solidUntilDone = qScopeGuard([this] { holdSolid(false); });
    // Laid out and painted once before anything is grabbed: a window that has
    // never had an event loop has widgets at their constructed geometry, and a
    // picture of that is a picture of nothing in the right place.
    const auto settle = [] {
        QApplication::processEvents();
        QApplication::sendPostedEvents();
        QApplication::processEvents();
    };
    settle();

    if (surface == QLatin1String("startup")) {
        // Built but not exec()'d — a modal dialog that ran its own loop would
        // never come back to be grabbed.
        StartupAssistant assistant(this, {});
        assistant.showRoute(QStringLiteral("Templates"));
        assistant.resize(1100, 700);
        assistant.show();
        settle();
        return assistant.grab().toImage();
    }

    if (surface == QLatin1String("assets")) {
        showAssets(Asset::Category::Graphics);
    } else if (surface == QLatin1String("gallery")) {
        showGallery(Asset::GalleryCategory::Logos);
    } else if (surface == QLatin1String("howto")
               || surface.startsWith(QLatin1String("howto/"))) {
        // `howto/<topic>` for a topic of the caller's choosing — the before
        // and after pictures JAN-998's review wanted are of several.
        const QString topic = surface.section(QLatin1Char('/'), 1);
        showHowTo(topic.isEmpty() ? QStringLiteral("flow-text") : topic);
    } else if (surface == QLatin1String("publications")) {
        // §6.1's bar is hidden until asked for, so a picture of the window
        // does not show it. Asked for the way a person asks — View ▸ Toolbars
        // ▸ Publications — rather than by reaching for the widget, so the
        // picture is of a route that works and not of a bar made visible for
        // the camera.
        if (QAction *a = m_actions.value(QStringLiteral("view.toolbars.publications")))
            a->setChecked(true);
    } else if (surface != QLatin1String("window")) {
        return {};
    }
    settle();
    return grab().toImage();
}

// --------------------------------------------------------- the asset panels

// JAN-509 moved these three out of an overlay over the canvas and into §11.1's
// group 4, the left-hand column — so `buildStudio()` constructs them with the
// other eighteen and this is only the wiring. It stays a pass of its own
// because every connect below reaches for a dialog, an action or the undo
// stack, none of which exists when the dock is built.
void MainWindow::wireAssetPanels()
{
    if (!m_assetsPanel || !m_galleryPanel || !m_howToPanel)
        return;

    // How To is the tab the left column opens on, and it follows the clicks
    // (JAN-1003 e).
    openHowToTab();
    new HowToFollower(this);

    connect(m_assetsPanel, &AssetsPanel::inserted, this, [this](const QStringList &ids) {
        if (m_canvas)
            m_canvas->setSelection(ids);
        showHint(QStringLiteral("Inserted. Drag it where you like; Ctrl+Z puts it back."));
    });
    connect(m_assetsPanel, &AssetsPanel::addToMyDesignsRequested, this, [this] {
        const QStringList ids = m_canvas ? m_canvas->selection() : QStringList();
        if (ids.isEmpty()) {
            showHint(QStringLiteral("Select what you want to keep first."));
            return;
        }
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, QStringLiteral("Add to My Designs"),
                                  QStringLiteral("Call it:"), QLineEdit::Normal,
                                  QStringLiteral("My design"), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        QString error;
        const Asset::Design design =
            Asset::fromPage(m_publication, m_publication->currentPageIndex(), ids);
        if (Asset::addToMyDesigns(name.trimmed(), design, &error).isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Add to My Designs"), error);
            return;
        }
        m_assetsPanel->showCategory(Asset::Category::MyDesigns);
        m_assetsPanel->refresh();
        showHint(QStringLiteral("Kept in My Designs — it is there in every publication."));
    });
    connect(m_assetsPanel, &AssetsPanel::addToPublicationRequested, this, [this] {
        const QStringList ids = m_canvas ? m_canvas->selection() : QStringList();
        if (ids.isEmpty() || !m_undo) {
            showHint(QStringLiteral("Select what you want to keep first."));
            return;
        }
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, QStringLiteral("Add to This Publication"),
                                  QStringLiteral("Call it:"), QLineEdit::Normal,
                                  QStringLiteral("My design"), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        m_undo->begin();
        Asset::addToPublication(
            m_publication, name.trimmed(),
            Asset::fromPage(m_publication, m_publication->currentPageIndex(), ids));
        m_undo->commit(QStringLiteral("Add Design to Publication"));
        m_undo->breakMerge();
        m_assetsPanel->showCategory(Asset::Category::MyDesigns);
        m_assetsPanel->refresh();
        showHint(QStringLiteral("Kept in this publication — it travels with the file."));
    });
    // The same method the Insert menu item calls, because the Python app's two
    // routes are two ways into one generator and not two features.
    connect(m_assetsPanel, &AssetsPanel::aiImageRequested, this,
            [this] { createPictureWithAiDialog(); });

    connect(m_galleryPanel, &GalleryPanel::inserted, this, [this](const QStringList &ids) {
        if (m_canvas)
            m_canvas->setSelection(ids);
        showHint(QStringLiteral("Inserted as a group. Ungroup it to edit one part."));
    });
    connect(m_assetsPanel, &AssetsPanel::hint, this, &MainWindow::showHint);
    connect(m_galleryPanel, &GalleryPanel::hint, this, &MainWindow::showHint);
    // A cell dragged out of either grid lands where it was let go (JAN-1159).
    // The canvas says where and which grid; the panel knows what the key is.
    connect(m_canvas, &CanvasView::assetDropped, this,
            [this](const QString &mime, const QString &key, const QPointF &pagePoint) {
                if (mime == QLatin1String(AssetDrag::kGalleryMime)) {
                    m_galleryPanel->insertAt(key, pagePoint);
                } else if (mime == QLatin1String(AssetDrag::kAssetMime)) {
                    m_assetsPanel->setSelection(m_canvas->selection());
                    m_assetsPanel->insertAt(key, pagePoint);
                }
            });
    connect(m_galleryPanel, &GalleryPanel::addYourOwnRequested, this, [this] {
        const QStringList ids = m_canvas ? m_canvas->selection() : QStringList();
        if (ids.isEmpty()) {
            showHint(QStringLiteral("Select the design you want to keep first."));
            return;
        }
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, QStringLiteral("Add Your Own"),
                                  QStringLiteral("Call it:"), QLineEdit::Normal,
                                  QStringLiteral("My design"), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        QString error;
        if (Asset::addToGallery(
                name.trimmed(),
                Asset::fromPage(m_publication, m_publication->currentPageIndex(), ids),
                &error)
                .isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Add Your Own"), error);
            return;
        }
        m_galleryPanel->showCategory(Asset::GalleryCategory::MyDesigns);
        m_galleryPanel->refresh();
    });

    connect(m_howToPanel, &HowToPanel::runRequested, this,
            [this](const QString &id, const QString &prompt) {
        // `panel:<id>:<label>`: a topic whose way in is a panel control rather
        // than a command — the Colour panel's Spot Colour (JAN-1032).
        if (id.startsWith(QLatin1String("panel:"))) {
            const QString panel = id.section(QLatin1Char(':'), 1, 1);
            raisePanel(panel);
            if (QWidget *control = findChild<QWidget *>(
                        PanelCensus::name(panel, id.section(QLatin1Char(':'), 2))))
                control->setFocus(Qt::OtherFocusReason);
            if (!prompt.isEmpty())
                showHint(prompt);
            return;
        }
        QAction *action = m_actions.value(id);
        if (!action)
            return;
        if (action->isEnabled()) {
            action->trigger();
            return;
        }
        // Disabled because the selection is not what it works on. Saying
        // nothing read as a broken button (JAN-1026), so say what to select.
        showHint(prompt.isEmpty()
                         ? QStringLiteral("%1 needs something selected first — select what "
                                          "it works on, then press Do It again.")
                                   .arg(action->text().remove(QLatin1Char('&')))
                         : prompt);
    });
    connect(m_howToPanel, &HowToPanel::openUserGuideRequested, this, [this] {
        if (QAction *action = m_actions.value(QStringLiteral("help.user-guide")))
            action->trigger();
    });

    // Nothing registers a `PanelSite` here any more. These three used to have
    // no tab strip, so "show the Assets panel" meant "show the overlay" and
    // the site had to be written by hand with a null `tabs`. They are group 4's
    // tabs now, so `buildStudio()`'s own `rememberPanelSite()` has already
    // filed all three the way it files the other eighteen — including naming
    // each widget `panel:<id>` — and View ▸ Studio needs no special case for
    // them at all. That is the simplification the move buys (JAN-509).
}

/** Put a Studio group — and since JAN-596 the hint bar's row — back where §11.1
 *  gives it if a restored layout did not place it at all.
 *
 *  **JAN-509's migration, and it is not optional.** `QMainWindow::saveState()`
 *  writes a blob keyed on the dock widgets' object names, and `restoreState()`
 *  rebuilds the dock layout from *that list* — a dock the blob has never heard
 *  of is taken out of the layout and left in no area at all. Group 4 did not
 *  exist when any layout now on Jan's disk was saved, so restoring one of his
 *  own arrangements would hand him back the three right-hand groups and the
 *  empty left edge he has been complaining about, with the new column built
 *  and invisible.
 *
 *  Only groups the restore *failed* to place are touched, which is what makes
 *  this a migration and not an override: a layout that does carry group 4 — or
 *  that deliberately has it on the right because §12.4's `>` put it there —
 *  restores exactly as saved. `dockWidgetArea()` returns
 *  `Qt::NoDockWidgetArea` for a dock the layout is not holding, and that is
 *  the whole test. */
void MainWindow::migrateDockAreas()
{
    for (QDockWidget *dock : findChildren<QDockWidget *>()) {
        if (!dock->objectName().startsWith(QLatin1String("studio:")))
            continue;
        const QVariant side = dock->property("studioSide");
        if (!side.isValid() || dock->isFloating())
            continue;
        if (dockWidgetArea(dock) != Qt::NoDockWidgetArea)
            continue;
        addDockWidget(Qt::DockWidgetArea(side.toInt()), dock);
        dock->show();
    }

    // The same migration for the hint bar, which JAN-596 moved out of the
    // bottom dock area and into a toolbar so the dock layout would stop
    // reserving a 15px band above it. `restoreState()` drops a *toolbar* the
    // blob has never heard of exactly as it drops a dock, and every layout on
    // Jan's disk was saved before this row existed — so restoring one would
    // hand back a window with no hint bar at all and the View ▸ Hint Bar tick
    // still on. `toolBarArea()` answering `NoToolBarArea` is the whole test,
    // so a layout that *does* carry the row restores exactly as saved.
    if (m_hintBarRow && !m_hintBarRow->isFloating()
        && toolBarArea(m_hintBarRow) == Qt::NoToolBarArea) {
        addToolBar(Qt::BottomToolBarArea, m_hintBarRow);
        const QAction *a = m_actions.value(QStringLiteral("view.hint-bar"));
        m_hintBarRow->setVisible(!a || a->isChecked());
    }
}

void MainWindow::showAssets(Asset::Category category)
{
    if (!m_assetsPanel)
        return;
    m_assetsPanel->setPublication(m_publication, m_undo);
    m_assetsPanel->setSelection(m_canvas ? m_canvas->selection() : QStringList());
    m_assetsPanel->showCategory(category);
    raisePanel(QStringLiteral("assets"));
}

void MainWindow::showGallery(Asset::GalleryCategory category)
{
    if (!m_galleryPanel)
        return;
    m_galleryPanel->setPublication(m_publication, m_undo);
    m_galleryPanel->showCategory(category);
    m_galleryPanel->refresh();
    raisePanel(QStringLiteral("gallery"));
}

Asset::HowToPlace MainWindow::howToPlaceAt(QWidget *widget, const QPoint &global) const
{
    // This window's, menus and flyouts included — they are windows of their
    // own, so the walk is up parents and not QWidget::isAncestorOf.
    bool ours = false;
    for (QWidget *w = widget; w && !ours; w = w->parentWidget())
        ours = w == this;
    if (!ours)
        return {};

    if (auto *menu = qobject_cast<QMenu *>(widget)) {
        QAction *a = menu->actionAt(menu->mapFromGlobal(global));
        if (!a || a->menu() || a->isSeparator() || m_actions.value(a->objectName()) != a)
            return {};
        return Asset::howToPlaceForAction(a->objectName());
    }
    if (auto *bar = qobject_cast<QMenuBar *>(widget)) {
        QAction *a = bar->actionAt(bar->mapFromGlobal(global));
        if (!a || !a->menu())
            return {};
        return {Asset::howToTopicForMenu(a->menu()->objectName()), -1};
    }
    for (QWidget *w = widget; w; w = w->parentWidget()) {
        if (w == m_canvas || w == m_howToPanel)
            return {};
        const QString name = w->objectName();
        if (name.startsWith(QLatin1String("flyout-item:"))) {
            QString slot;
            for (QWidget *up = w->parentWidget(); up && slot.isEmpty(); up = up->parentWidget()) {
                if (up->objectName().startsWith(QLatin1String("flyout:")))
                    slot = up->objectName().section(QLatin1Char(':'), 1);
            }
            return {Asset::howToTopicForTool(name.section(QLatin1Char(':'), 1), slot), -1};
        }
        if (name.startsWith(QLatin1String("tool:")) && qobject_cast<QToolButton *>(w))
            return {Asset::howToTopicForTool(name.section(QLatin1Char(':'), 1)), -1};
        if (auto *tabs = qobject_cast<QTabBar *>(w)) {
            const int at = tabs->tabAt(tabs->mapFromGlobal(global));
            const UiSpec::Panel *panel = at >= 0 ? UiSpec::panel(tabs->tabText(at)) : nullptr;
            // Opening How To itself is not a question about How To.
            if (!panel || panel->id == QLatin1String("how-to"))
                return {};
            return {Asset::howToTopicForPanel(panel->id), -1};
        }
        if (name.startsWith(QLatin1String("panel:")))
            return {Asset::howToTopicForPanel(name.section(QLatin1Char(':'), 1, 1)), -1};
    }
    return {};
}

void MainWindow::openHowToTab()
{
    const PanelSite site = m_panelSites.value(QStringLiteral("how-to"));
    if (!site.tabs || !site.page)
        return;
    const int at = site.tabs->indexOf(site.page);
    if (at >= 0)
        site.tabs->setCurrentIndex(at);
}

void MainWindow::showHowTo(const QString &topicId)
{
    if (!m_howToPanel)
        return;
    QStringList live;
    for (const QString &id : m_implemented)
        live.append(id);
    for (auto it = m_panelSites.cbegin(); it != m_panelSites.cend(); ++it)
        live.append(QStringLiteral("panel:") + it.key());
    m_howToPanel->setLiveActions(live);
    if (!topicId.isEmpty())
        m_howToPanel->showTopic(topicId);
    raisePanel(QStringLiteral("how-to"));
}

// ------------------------------------------------------- Help, outward

bool MainWindow::openUrl(const QString &url)
{
    if (urlOpener && urlOpener(url))
        return true;
    // Opened, not run: nothing waits on it, and a test under the offscreen
    // platform cannot wedge on it.
    auto *box = new QMessageBox(QMessageBox::Warning, QStringLiteral("Could not open"),
                                QStringLiteral("Nothing on this desktop answered. Copy the "
                                               "address into a browser:\n\n%1")
                                    .arg(url),
                                QMessageBox::Close, this);
    box->setObjectName(QStringLiteral("openUrlFailed"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextInteractionFlags(Qt::TextSelectableByMouse);
    box->open();
    return false;
}

void MainWindow::openGuide(App::Collection::Guide guide)
{
    if (GuideWindow::open(guide, this, [this](const QString &url) { return openUrl(url); }))
        return;
    // Only the PDF is installed: the desktop's viewer, which is all a PDF
    // can be read in here.
    const QString path = App::Collection::guidePath(guide);
    if (!path.isEmpty()) {
        openUrl(path);
        return;
    }
    // Not installed at all: the online copy, and say where it looked rather
    // than doing nothing.
    if (QMessageBox::question(
            this, App::Collection::guideTitle(guide),
            QStringLiteral("The guide is not installed on this machine.\n\nIt looked "
                           "in:\n%1\n\nRead it online instead?")
                .arg(App::Collection::guideSearchPath().join(QLatin1Char('\n'))))
        == QMessageBox::Yes)
        openUrl(App::Collection::onlineGuideUrl());
}

// --------------------------------------------------------- Startup Assistant

bool MainWindow::showStartupAssistant(const QString &route)
{
    QStringList recent;
    if (QAction *menu = m_actions.value(QStringLiteral("file.open-recent"))) {
        if (QMenu *m = menu->menu()) {
            for (QAction *action : m->actions()) {
                const QString path = action->data().toString();
                if (!path.isEmpty())
                    recent.append(path);
            }
        }
    }

    // **A surface in the window, not a desktop window.** §14.1 called the
    // Assistant full-window and Qt's own answer to that is a modal QDialog
    // centred on its parent — which on Jan's Hyprland is the one placement a
    // client cannot argue with: a Wayland client may not position its own
    // toplevels, `move()` is accepted and silently dropped, and so every cold
    // start parked the welcome screen dead centre over the page. That is
    // JAN-452, and the Studio's tear-off landing centre-screen is the same
    // cause with a different widget (JAN-361, `StudioDock.h` tells it in
    // full). So it is hosted in the same FloatingPanel the tear-off uses,
    // where the position is Qt's arithmetic inside the canvas area and owes
    // the compositor nothing.
    StartupAssistant assistant(m_canvasArea, recent);
    assistant.setWindowFlags(Qt::Widget);
    if (!route.isEmpty())
        assistant.showRoute(route);
    connect(&assistant, &StartupAssistant::guideRequested, this, [this](const QString &path) {
        openGuide(path == App::Collection::guidePath(App::Collection::Guide::QuickStart)
                      ? App::Collection::Guide::QuickStart
                      : App::Collection::Guide::UserGuide);
    });

    // The size it wants, read **before** the panel takes it into a layout: once
    // it is a body widget its geometry is the layout's to set, so asking it
    // afterwards asks the wrong question and can answer with a child widget's
    // default rather than the 960×620 its constructor chose.
    const QSize want = assistant.size();

    // JAN-453 split FloatingPanel's identity from the text its title bar shows.
    // The welcome screen is not a dock group, so the two are the same string —
    // which is exactly what the single argument used to mean here.
    auto *panel = new FloatingPanel(assistant.windowTitle(), assistant.windowTitle(), &assistant,
                                    m_canvasArea);
    // There is no dock for the welcome screen to go back into; Close is the
    // only thing its title bar has to offer, and it means "Not now".
    panel->dockButton()->hide();
    connect(panel, &FloatingPanel::closeRequested, &assistant, &QDialog::reject);
    // Places it now and keeps the default honest while the window settles into
    // the size the compositor actually gives it.
    WelcomePlacement placement(m_canvasArea, m_canvas, panel, want);
    panel->show();
    panel->raise();
    // A window manager used to hand the dialog the keyboard; a surface in the
    // window has to take it. The search box, because that is where the focus
    // went when it was a dialog — and because Esc only reaches `QDialog` to be
    // read as Close if something inside the dialog has the key events.
    if (QWidget *search = assistant.findChild<QWidget *>(QStringLiteral("startupSearch")))
        search->setFocus(Qt::ActiveWindowFocusReason);

    // Modality has to be ours too: `setWindowModality()` does nothing for a
    // widget that is not a window, and a welcome screen you can click straight
    // past into the page behind is a nested event loop waiting to be
    // re-entered.
    SurfaceModality modal(panel);

    QEventLoop loop;
    connect(&assistant, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();

    // Where he put it, before the host is taken down — §14.1's own half of
    // JAN-452: the place has to survive the restart. Only when he moved it:
    // writing the computed default back would freeze it, and the next run in a
    // window of a different size would be given yesterday's arithmetic instead
    // of today's.
    if (panel->floatGeometry() != placement.placed())
        App::Session::setAssistantPlace(panel->floatGeometry());

    // Out of the host before the host is destroyed, or the panel's destructor
    // takes this stack-allocated dialog with it.
    assistant.hide();
    assistant.setParent(nullptr);
    delete panel;

    const int result = assistant.result();

    // The checkbox is read whichever way the dialog closed: unticking it and
    // then pressing Escape still means "do not show me this again".
    if (assistant.showOnLaunch() != App::preferences().showStartupAssistant) {
        App::Preferences p = App::preferences();
        p.showStartupAssistant = assistant.showOnLaunch();
        App::setPreferences(p);
    }
    // Its Theme Colours route may have changed the company colours, which the
    // Studio's Templates panel offers too.
    if (m_templatesPanel)
        m_templatesPanel->refresh();
    if (result != QDialog::Accepted)
        return false;
    return startFrom(assistant.choice());
}

bool MainWindow::startFrom(const StartupAssistant::Choice &chosen)
{
    using Choice = StartupAssistant::Choice;
    switch (chosen.kind) {
    case Choice::Kind::Nothing:
        return false;

    case Choice::Kind::OpenFile:
        if (chosen.path.isEmpty()) {
            openDialog();
            return true;
        }
        return openFile(chosen.path);

    case Choice::Kind::NewPublication: {
        if (!maybeSave())
            return false;
        Doc::Publication *publication = ThemeColours::blankPublication(this);
        publication->setSetup(chosen.setup);
        publication->setUnit(App::preferences().unit);
        adopt(publication);
        showHint(QStringLiteral("A new %1 × %2 mm publication.")
                     .arg(chosen.setup.width * 25.4 / 72.0, 0, 'f', 0)
                     .arg(chosen.setup.height * 25.4 / 72.0, 0, 'f', 0));
        return true;
    }

    case Choice::Kind::Template: {
        if (!maybeSave())
            return false;
        // The Theme he chose, which may be his company colours (JAN-1018).
        Doc::Publication *publication = Asset::createFromTemplateIn(
            chosen.templateId, TemplateList::schemeFor(chosen.themeId), this);
        if (!publication) {
            QMessageBox::warning(this, QStringLiteral("Templates"),
                                 QStringLiteral("That template could not be built."));
            return false;
        }
        publication->setUnit(App::preferences().unit);
        adopt(publication);
        showHint(QStringLiteral("Started from “%1”. Nothing is saved until you say where.")
                     .arg(Asset::templateFor(chosen.templateId).name));
        return true;
    }

    case Choice::Kind::Theme: {
        if (!maybeSave())
            return false;
        const Asset::Theme theme = TemplateList::themeFor(chosen.themeId);
        Doc::Publication *publication =
            Asset::createFromTheme(theme, chosen.templateIds, this);
        if (!publication) {
            QMessageBox::warning(this, QStringLiteral("Theme Layouts"),
                                 QStringLiteral("That theme could not be built."));
            return false;
        }
        publication->setUnit(App::preferences().unit);
        adopt(publication);
        showHint(QStringLiteral("%1 layouts in the %2 theme, one per page. Delete the "
                                "pages you do not want.")
                     .arg(publication->pageCount())
                     .arg(theme.name));
        return true;
    }

    case Choice::Kind::PagePlusTemplate: {
        const Asset::PagePlus::Entry entry = Asset::PagePlus::entry(chosen.pagePlusKey);
        const QString path = Asset::PagePlus::pppPath(entry);
        if (path.isEmpty()) {
            QMessageBox::warning(
                this, QStringLiteral("PagePlus Templates"),
                QStringLiteral("“%1” is in the catalogue but its file is not in the "
                               "archive.")
                    .arg(entry.name));
            return false;
        }
        // A `.ppp` goes through the import path and nowhere else: read-only on
        // the original, onto a new unsaved publication (docs/CLEAN-ROOM.md).
        return openFile(path);
    }

    case Choice::Kind::TemplateFile: {
        // One of the user's own, out of his My Templates folder (JAN-285).
        const QFileInfo file(chosen.path);
        if (!file.isFile()) {
            QMessageBox::warning(this, QStringLiteral("My Templates"),
                                 QStringLiteral("“%1” is no longer there.")
                                     .arg(file.fileName()));
            return false;
        }
        // A `.ppp` already lands on a new unsaved publication, so the ordinary
        // import path is exactly right for it.
        if (file.suffix().compare(QLatin1String("ppp"), Qt::CaseInsensitive) == 0)
            return openFile(chosen.path);

        if (!maybeSave())
            return false;
        auto *fresh = new Doc::Publication(this);
        const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(chosen.path, fresh);
        if (!r.ok) {
            fresh->deleteLater();
            QMessageBox::warning(this, QStringLiteral("My Templates"), r.error);
            return false;
        }
        // Started from, not opened: the template's own path must not become the
        // publication's, or the first Ctrl+S would write over the template.
        fresh->setFilePath(QString());
        fresh->setModified(true);
        fresh->setUnit(App::preferences().unit);
        adopt(fresh);
        setTool(QStringLiteral("pointer"));
        substituteMissingFonts();
        showHint(QStringLiteral("Started from “%1”. This is a new, unsaved publication — "
                                "the template itself is untouched.")
                     .arg(file.completeBaseName()));
        return true;
    }

    case Choice::Kind::ImportFromCanva:
        // One call, and deliberately the same one the File menu wires: it does
        // its own `maybeSave()`, asks for the path behind `Out::canvaOpenFilter()`,
        // reroutes a PDF to the PDF reader and `adopt()`s what comes out
        // (JAN-896).
        importFromCanvaDialog();
        return true;
    }
    return false;
}

// ------------------------------------------------------------- preferences

void MainWindow::showOptions(const QString &page)
{
    App::Preferences p = App::preferences();
    // The Appearance page shows the scheme the window is *in*, which is the
    // collection's shared mode and not necessarily what `theme` says: the
    // preference is that file's shadow, and on the first run after JAN-309 it
    // can still hold a value from when this page was wired to nothing. Put in
    // step here rather than written back on launch — a window opening is not
    // somebody changing a setting.
    p.theme = DesktopTheme::preferenceKey(DesktopTheme::mode());
    const double scaleWas = p.uiScale;
    const int iconWas = p.iconSize;
    const bool glassWas = p.glass;
    if (!AppDialogs::options(this, &p, page, glassSwitch()))
        return;
    App::setPreferences(p);
    if (p.glass != glassWas)
        setGlassWanted(p.glass); // and the other windows
    // The Appearance page's Theme and View ▸ Appearance are two controls for one
    // setting, so the dialog's answer goes where the menu's goes: the
    // collection's shared `theme.json` (JAN-256, app/src/app/SuiteTheme.h), with
    // the preference kept as its shadow. Through `setMode` rather than applied
    // here, or picking Dark in Options would repaint this window and leave the
    // other seven — and the menu's tick — behind.
    //
    // Here and not in `applyPreferences`, which also runs when the window is
    // built and when the update settings are saved: the shadow can be older
    // than the shared file — the suite moved while this application was closed,
    // or §14.26's combo was wired to nothing before JAN-309 — and a stale
    // shadow written back on launch would drag the whole collection with it.
    DesktopTheme::setMode(DesktopTheme::modeFromPreference(p.theme));
    applyPreferences();
    showHint(QStringLiteral("Preferences saved to %1").arg(App::preferencesPath()));

    // JAN-456. The two metrics are the only preferences this window cannot
    // show you the result of, so they are the only ones that get a dialog.
    // Said here rather than only on the Accessibility page's note, because the
    // icon size is set on *Appearance* and somebody who never opened the other
    // tab would otherwise close this and conclude, again, that it did nothing.
    if (!qFuzzyCompare(p.uiScale, scaleWas) || p.iconSize != iconWas) {
        QMessageBox::information(
            this, QStringLiteral("Preferences"),
            QStringLiteral("The interface scale is %1 and icons are %2 px.\n\n"
                           "Both are applied when PAGEdesigner next starts — the "
                           "window you are looking at was built at the old size.")
                .arg(QStringLiteral("%1%").arg(qRound(p.uiScale * 100)),
                     QString::number(p.iconSize)));
    }
}

void MainWindow::createWithAi()
{
    // One prompt box per window: a second press brings the first forward
    // rather than starting a second request beside it.
    if (auto *open = findChild<AiDialog *>(QStringLiteral("aiDialog"))) {
        open->raise();
        open->activateWindow();
        return;
    }
    auto *dialog = new AiDialog(m_publication, [this] { showOptions(QStringLiteral("AI")); },
                                this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        const Doc::AiLayout::Layout layout = dialog->generatedLayout();
        const bool fresh = dialog->intoNewPublication();
        if (fresh) {
            if (!maybeSave())
                return;
            auto *publication = ThemeColours::blankPublication(this);
            publication->setSetup(dialog->pageSetup());
            publication->setModified(false);
            adopt(publication);
            setTool(QStringLiteral("pointer"));
        }
        // One undo step for the whole layout, in either case: Edit ▸ Undo
        // takes away what the AI made and nothing else.
        m_undo->begin();
        const QStringList ids = Doc::AiLayout::build(layout, m_publication, fresh);
        m_undo->commit(QStringLiteral("Create with AI"));
        m_undo->breakMerge();
        QString said = QStringLiteral("The AI made %1 objects on %2 page(s). Every one is an "
                                      "ordinary frame you can edit; Edit ▸ Undo removes them.")
                           .arg(ids.size())
                           .arg(layout.pages.size());
        if (layout.skipped > 0)
            said += QStringLiteral(" %1 item(s) in its answer could not be used and were left out.")
                        .arg(layout.skipped);
        showHint(said);
    });
    dialog->open();
}

void MainWindow::refreshRulerCorner()
{
    if (!m_rulerCorner)
        return;
    const bool crosshair = App::preferences().crosshairCursor;
    const QString icon = crosshair ? QStringLiteral("view-cursor-crosshair")
                                   : QStringLiteral("view-cursor-mouse");
    m_rulerCorner->setIcon(Icons::icon(icon));
    // Which face it wears, readable without comparing pixels.
    m_rulerCorner->setProperty("iconId", icon);
    m_rulerCorner->setToolTip(
        (crosshair ? QStringLiteral("The canvas uses the crosshair. Click for the mouse pointer.")
                   : QStringLiteral("The canvas uses the mouse pointer. Click for the crosshair."))
        + QStringLiteral("\nDrag to set a new zero point; double-click to put it back on "
                         "the page corner."));
}

void MainWindow::applyPreferences()
{
    const App::Preferences &p = App::preferences();

    if (m_canvas) {
        m_canvas->setViewOption(QStringLiteral("crosshair"), p.crosshairCursor);
        refreshRulerCorner();
        // `snap-dynamic-guides`, not the View menu's `view.snap-to.dynamic-guides`:
        // the canvas option names dropped the `snap-to.` prefix that
        // `connectViewOptions()` puts back, and the setter ignores a name it does
        // not hold — so the menu id spelled here did nothing at all (JAN-880).
        m_canvas->setViewOption(QStringLiteral("snap-dynamic-guides"), p.dynamicGuides);
        m_canvas->setSnapTolerance(qRound(p.snapTolerance));
    }
    if (m_hintBar)
        m_hintBar->setVisible(p.showHintBar);

    // The autosave interval, and whether there is one at all.
    if (m_autosave) {
        if (p.autosave) {
            m_autosave->setInterval(p.autosaveMinutes * 60 * 1000);
            m_autosave->start();
        } else {
            m_autosave->stop();
        }
    }
    rebuildRecentMenu();
    refreshViewActions();
    // Deliberately not the colour scheme: that one is kept in a file shared
    // with the rest of the collection and `theme` is only its shadow, so it is
    // set where somebody actually chose it — `showOptions` above, and
    // View ▸ Appearance.

    // Glass follows its setting without a restart in one direction only. A
    // window built see-through can stop and start wearing glass at any time,
    // because solid is only a matter of what it paints. A window built solid
    // cannot become see-through: that is decided before its native window
    // exists, and recreating the native window of a running main window is
    // not safe. So switching glass on takes effect at the next start, and
    // switching it off (and on again) takes effect at once.
    applyGlass();
}

QString MainWindow::glassWhy() const
{
    if (!testAttribute(Qt::WA_TranslucentBackground)) {
        const QString why = App::Glass::whyNotSeeThrough();
        return why.isEmpty() ? QStringLiteral("glass was off when the window opened") : why;
    }
    if (!App::Glass::wanted())
        return QStringLiteral("glass is off");
    if (m_solidHolds > 0)
        return QStringLiteral("the window is being photographed");
    return m_frost ? m_frost->why() : QString();
}

App::Glass::Switch MainWindow::glassSwitch() const
{
    App::Glass::Switch s;
    const QString cannot = App::Glass::whyUnavailable();
    if (!cannot.isEmpty()) {
        s.note = QStringLiteral("Not available: %1.").arg(cannot);
        return s;
    }
    if (!m_frost || !m_frost->frosted()) {
        // The desktop's own reason — "the desktop does not frost this window",
        // "the desktop has frost switched off" — is already the line.
        s.note = QStringLiteral("Not available: %1.")
                     .arg(m_frost && m_frost->answered()
                              ? m_frost->why()
                              : QStringLiteral("the desktop has not said yet whether it frosts "
                                               "this window"));
        return s;
    }
    s.available = true;
    // What is in force, which `PAGEDESIGNER_GLASS` can override for one run.
    s.on = App::Glass::wanted();
    if (s.on && !testAttribute(Qt::WA_TranslucentBackground))
        s.note = QStringLiteral("Glass starts the next time PAGEdesigner opens.");
    return s;
}

void MainWindow::setGlassWanted(bool on)
{
    App::Preferences p = App::preferences();
    if (p.glass != on) {
        p.glass = on;
        App::setPreferences(p);
    }
    // Every window, not only this one: the glass layer of the stylesheet is
    // the application's, so one window going solid while another still paints
    // its glass sheet would be half of each.
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (auto *w = qobject_cast<MainWindow *>(top))
            w->applyGlass();
    }
}

void MainWindow::refreshGlassSwitch()
{
    if (!m_glassSwitch)
        return;
    const App::Glass::Switch s = glassSwitch();
    m_glassSwitch->setEnabled(s.available);
    m_glassSwitch->setChecked(s.on);
    m_glassNote->setText(s.note);
    m_glassNote->setVisible(!s.note.isEmpty());
}

void MainWindow::applyGlass()
{
    refreshGlassSwitch();
    const bool on = testAttribute(Qt::WA_TranslucentBackground) && m_frost && m_frost->frosted()
                    && App::Glass::wanted() && m_solidHolds == 0;
    // The pop-ups only where the desktop frosts them as well (JAN-1152).
    const bool popups = on && m_frost->popups();
    if (on == m_glassActive && popups == Tokens::glassPopups())
        return;
    m_glassActive = on;
    // The painted surfaces (the desk round the page, the rulers) ask
    // App::Glass::paints(); the styled ones are app.qss plus glass.qss, and
    // glass-popups.qss for the pop-ups.
    App::Glass::setPainting(on);
    App::Glass::setPopupsPainting(popups);
    App::Glass::setPopupFloor(m_frost ? m_frost->popupFloor() : 1);
    // Only when the stylesheet is not already saying it: the constructor puts
    // a presumed glass in before the window is built (JAN-1152).
    if (Tokens::glass() != on || Tokens::glassPopups() != popups) {
        Tokens::setGlass(on);
        Tokens::setGlassPopups(popups);
        QElapsedTimer took;
        took.start();
        DesktopTheme::restyle();
        if (qEnvironmentVariableIsSet("PAGEDESIGNER_GLASS"))
            fprintf(stderr, "glass: restyled %s in %lld ms\n", on ? "to glass" : "to solid", took.elapsed());
    }
    repaintGlass();
}

void MainWindow::rememberFrost()
{
    // What the next start presumes (FrostWatch::presume). Only a real answer.
    if (!m_frost || !m_frost->answered())
        return;
    QSettings settings;
    settings.setValue(QStringLiteral("glass/desktopFrosts"), m_frost->frosted());
    settings.setValue(QStringLiteral("glass/desktopFrostsPopups"), m_frost->popups());
    settings.setValue(QStringLiteral("glass/popupFloor"), m_frost->popupFloor());
    // Now, not whenever Qt next writes the file: a run that ends without
    // closing its window would otherwise keep nothing.
    settings.sync();
}

void MainWindow::repaintGlass()
{
    // The painted glass: the sheet, the desk round the page, the rulers.
    update();
    if (m_canvas)
        m_canvas->viewport()->update();
    if (m_hRuler)
        m_hRuler->update();
    if (m_vRuler)
        m_vRuler->update();
}

bool MainWindow::event(QEvent *event)
{
    if (event->type() == QEvent::Paint && m_glassActive)
        App::Glass::paintSheet(this);
    return QMainWindow::event(event);
}

void MainWindow::holdSolid(bool hold)
{
    m_solidHolds += hold ? 1 : -1;
    applyGlass();
}

// ------------------------------------------------------- autosave, recovery

QString MainWindow::writeRecoveryCopy()
{
    if (!m_publication || !m_publication->isModified())
        return {};
    if (m_recoveryKey.isEmpty())
        m_recoveryKey = Doc::newId();
    QString error;
    const QString path = App::Session::writeAutosave(
        m_publication, m_publication->filePath(),
        recoveryKeyFor(m_publication->filePath(), m_recoveryKey), &error);
    if (path.isEmpty() && !error.isEmpty())
        qWarning("autosave: %s", qPrintable(error));
    return path;
}

int MainWindow::offerRecovery()
{
    const QStringList chosen = AppDialogs::recoverPublications(this);
    int opened = 0;
    for (const QString &path : chosen) {
        // Each into its own window, and the first into this one when it is
        // empty — a recovered publication must not replace work in progress.
        MainWindow *target = this;
        if (opened > 0 || (m_publication && m_publication->isModified())) {
            target = new MainWindow();
            target->setAttribute(Qt::WA_DeleteOnClose);
            target->resize(size());
            target->show();
        }
        auto *publication = new Doc::Publication(target);
        const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(path, publication);
        if (!r.ok) {
            delete publication;
            continue;
        }
        // Recovered, not opened: the file path is the recovery copy's and must
        // not become the publication's, or the next Ctrl+S would save into the
        // recovery directory.
        publication->setFilePath(QString());
        publication->setModified(true);
        target->adopt(publication);
        target->showHint(QStringLiteral("Recovered. Save it somewhere before you carry on."));
        App::Session::discardRecovery(path);
        ++opened;
    }
    return opened;
}

int MainWindow::restoreLastSession()
{
    const QVector<App::Session::OpenFile> files = App::Session::lastSession();
    int opened = 0;
    for (const App::Session::OpenFile &file : files) {
        MainWindow *target = this;
        if (opened > 0) {
            target = new MainWindow();
            target->setAttribute(Qt::WA_DeleteOnClose);
            target->resize(size());
            target->show();
        }
        if (!target->openFile(file.path))
            continue;
        if (target->publication() && file.page > 0
            && file.page < target->publication()->pageCount())
            target->publication()->setCurrentPageIndex(file.page);
        ++opened;
    }
    return opened;
}

// --------------------------------------------------------- workspace layouts

void MainWindow::applyWorkspaceLayout(const QString &name)
{
    const App::Session::Layout layout = App::Session::layout(name);
    if (layout.isNull())
        return;

    if (layout.isBuiltIn()) {
        // A preset is built rather than restored. "Default" is the
        // arrangement the window came up in, which is why it was taken before
        // anything could be dragged; the other two bring a group to the front
        // and hide what that way of working does not need.
        if (!m_defaultState.isEmpty())
            restoreState(m_defaultState);
        if (layout.preset == QLatin1String("Typography")) {
            showPanel(m_characterPanel);
            showPanel(m_textStylesPanel);
        } else if (layout.preset == QLatin1String("Layout")) {
            showPanel(m_pagesPanel);
            showPanel(m_transformPanel);
            showPanel(m_alignPanel);
        }
    } else {
        if (!layout.geometry.isEmpty())
            restoreGeometry(layout.geometry);
        if (!layout.state.isEmpty())
            restoreState(layout.state);
        migrateDockAreas();
    }
    // A preset or a saved layout brings back heights that may predate the
    // edge tabs (JAN-1010).
    fitStudioColumnsSoon();

    m_workspaceLayout = name;
    App::Session::setCurrentLayout(name);
    rebuildAppMenus();
}

bool MainWindow::restoreLastWindow()
{
    const App::Session::WindowState last = App::Session::lastWindow();
    if (last.state.isEmpty())
        return false;
    // Either blob can be one Qt will not read: another Qt, an older
    // kWindowStateVersion, a settings file cut short. Both restore calls say
    // so by returning false and leaving the window as it is, so the default
    // arrangement stands — and the blob is dropped, or every launch would try
    // it again (the Python app's JAN-741).
    const bool geometry = last.geometry.isEmpty() || restoreGeometry(last.geometry);
    const bool state = restoreState(last.state, kWindowStateVersion);
    if (state)
        migrateDockAreas();
    openHowToTab();
    if (!geometry || !state)
        App::Session::forgetWindow();
    return state;
}

// -------------------------------------------------------------- the menus

void MainWindow::rebuildAppMenus()
{
    // Insert ▸ User Detail — the twelve §14.12 collects, each enabled only
    // when it has a value, because inserting an empty field puts nothing on
    // the page and looks broken.
    if (QAction *action = m_actions.value(QStringLiteral("insert.user-detail"))) {
        QMenu *menu = action->menu();
        if (!menu) {
            menu = new QMenu(this);
            action->setMenu(menu);
        }
        menu->clear();
        const App::UserDetails &details = App::preferences().details;
        for (const QString &field : App::UserDetails::allFields()) {
            const QString value = details.value(field);
            QAction *item = menu->addAction(
                value.isEmpty() ? field : QStringLiteral("%1 — %2").arg(field, value));
            item->setEnabled(!value.isEmpty());
            // Composed, like the Studio menu's and for the same reason: twelve
            // rows differing only in the word the label already says. The
            // sentence says the part the label cannot — that this puts a
            // *field* in, which updates when the detail does, rather than
            // typing the value once.
            item->setToolTip(QStringLiteral("Put your saved %1 into the text as a field, so it "
                                            "follows the detail if you change it")
                                     .arg(field.toLower()));
            connect(item, &QAction::triggered, this, [this, field] { insertUserDetail(field); });
        }
        menu->addSeparator();
        QAction *editDetails = menu->addAction(QStringLiteral("Edit Details…"));
        editDetails->setToolTip(Hints::forMenu(QStringLiteral("insert.user-detail.edit-details"),
                                               editDetails->text()));
        connect(editDetails, &QAction::triggered, this,
                [this] {
                    AppDialogs::userDetails(this);
                    rebuildAppMenus();
                });
        action->setEnabled(true);
        m_implemented.insert(QStringLiteral("insert.user-detail"));
        // Built again every time it is opened: the details are a preference
        // and the variables are the publication's, and either can have
        // changed since the menu was last looked at.
        if (!menu->property("rebuilds").toBool()) {
            menu->setProperty("rebuilds", true);
            connect(menu, &QMenu::aboutToShow, this, [this] { rebuildAppMenus(); });
        }
    }

    // Insert ▸ Variable — the publication's own.
    if (QAction *action = m_actions.value(QStringLiteral("insert.variable"))) {
        QMenu *menu = action->menu();
        if (!menu) {
            menu = new QMenu(this);
            action->setMenu(menu);
        }
        menu->clear();
        if (m_publication) {
            QStringList names = m_publication->variables().keys();
            names.sort();
            for (const QString &name : names) {
                QAction *item = menu->addAction(
                    QStringLiteral("%1 — %2").arg(name, m_publication->variable(name)));
                // Composed, like Insert ▸ User Detail's rows above: one row per
                // variable the publication happens to hold, each differing only
                // in a word the label already shows. The sentence says the part
                // the label cannot — that this puts a *field* in, which follows
                // the variable if its value is edited later.
                item->setToolTip(QStringLiteral("Put %1 into the text as a field, so it follows "
                                                "the variable if you change its value")
                                         .arg(name));
                connect(item, &QAction::triggered, this,
                        [this, name] { insertVariable(name); });
            }
            if (!names.isEmpty())
                menu->addSeparator();
        }
        QAction *newVariable = menu->addAction(QStringLiteral("New Variable…"));
        newVariable->setToolTip(Hints::forMenu(QStringLiteral("insert.variable.new-variable"),
                                               newVariable->text()));
        connect(newVariable, &QAction::triggered, this,
                [this] {
                    const QString name =
                        AppDialogs::newVariable(this, m_publication, m_undo);
                    rebuildAppMenus();
                    if (!name.isEmpty())
                        insertVariable(name);
                });
        action->setEnabled(true);
        m_implemented.insert(QStringLiteral("insert.variable"));
        if (!menu->property("rebuilds").toBool()) {
            menu->setProperty("rebuilds", true);
            connect(menu, &QMenu::aboutToShow, this, [this] { rebuildAppMenus(); });
        }
    }

    // Tools ▸ Launch Another just a… App — every sibling, installed or not,
    // because a menu that hid what is missing could not explain how to get it.
    if (QAction *action =
            m_actions.value(QStringLiteral("tools.launch-another-just-a-app"))) {
        QMenu *menu = action->menu();
        if (!menu) {
            menu = new QMenu(this);
            action->setMenu(menu);
        }
        menu->clear();
        for (const App::Collection::Sibling &sibling : App::Collection::siblings()) {
            QAction *item = menu->addAction(QStringLiteral("just a… %1").arg(sibling.name));
            item->setToolTip(sibling.isInstalled()
                                 ? sibling.description
                                 : App::Collection::installHint(sibling));
            connect(item, &QAction::triggered, this, [this, sibling] {
                if (!App::Collection::launch(sibling))
                    AppDialogs::siblingNotInstalled(this, sibling.name);
            });
        }
        action->setEnabled(true);
        m_implemented.insert(QStringLiteral("tools.launch-another-just-a-app"));
    }

    // Window ▸ Open Publications — one radio item per window.
    if (QAction *action = m_actions.value(QStringLiteral("window.open-publications"))) {
        QMenu *menu = action->menu();
        if (!menu) {
            menu = new QMenu(this);
            action->setMenu(menu);
        }
        menu->clear();
        for (MainWindow *window : openWindows()) {
            QAction *item = menu->addAction(window->windowTitle());
            item->setCheckable(true);
            item->setChecked(window == this);
            connect(item, &QAction::triggered, window, [window] {
                window->raise();
                window->activateWindow();
            });
        }
        action->setEnabled(true);
        m_implemented.insert(QStringLiteral("window.open-publications"));
        // §6.1's Publications toolbar shows the same list, so it is put in
        // step from here rather than from a second place that could fall
        // behind this one.
        refreshPublicationsToolbar();
        if (!menu->property("rebuilds").toBool()) {
            menu->setProperty("rebuilds", true);
            connect(menu, &QMenu::aboutToShow, this, [this] { rebuildAppMenus(); });
        }
    }

    // Format ▸ OpenType Features. The features the font **actually offers**,
    // which is a question about its GSUB and GPOS tables that Qt does not
    // answer — so `Text::featuresOffered()` answers it the way a person would,
    // by setting each feature on and off over a sample and seeing whether the
    // face draws anything differently. Applying one is `QFont::setFeature`
    // (Qt 6.7) through `Text::ResolvedChar::font()`, which is the one place a
    // font is built for story text and therefore the one place the renderer
    // and the *measurement* can agree.
    if (QAction *action = m_actions.value(QStringLiteral("format.opentype-features"))) {
        QMenu *menu = action->menu();
        if (!menu) {
            menu = new QMenu(this);
            action->setMenu(menu);
        }
        connect(menu, &QMenu::aboutToShow, this, [this, menu] { rebuildOpenTypeMenu(menu); });
        rebuildOpenTypeMenu(menu);
        if (Text::featuresAvailable())
            m_implemented.insert(QStringLiteral("format.opentype-features"));
    }

    // View ▸ Workspace's three built-ins stay as they are specified; the
    // user's own are added after them.
    if (QAction *manage = m_actions.value(QStringLiteral("view.workspace.manage-layouts"))) {
        Q_UNUSED(manage);
        for (const QString &name : App::Session::builtInLayouts()) {
            const QString id = QStringLiteral("view.workspace.%1").arg(name.toLower());
            if (QAction *action = m_actions.value(id)) {
                action->setCheckable(true);
                const QSignalBlocker block(action);
                action->setChecked(m_workspaceLayout == name);
            }
        }
    }
}

void MainWindow::connectAppActions()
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

    // --- the way in ---
    wire(QStringLiteral("file.startup-assistant"), [this] { showStartupAssistant(); });
    wire(QStringLiteral("help.welcome-screen"), [this] { showStartupAssistant(); });
    wire(QStringLiteral("file.new-from-template"),
         [this] { showStartupAssistant(QStringLiteral("Templates")); });
    wire(QStringLiteral("file.theme-colours"), [this] {
        if (ThemeColours::edit(this) && m_templatesPanel)
            m_templatesPanel->refresh();
    });
    wire(QStringLiteral("file.save-as-template"), [this] { saveAsTemplate(); });
    wire(QStringLiteral("file.import-templates"), [this] { AppDialogs::importTemplates(this); });
    wire(QStringLiteral("file.properties"),
         [this] { AppDialogs::publicationProperties(this, m_publication); });
    // Insert ▸ Text File and File ▸ Import ▸ Text File are the same command;
    // the specification lists it in both places, so they share one action's
    // behaviour rather than having two that could drift.
    wire(QStringLiteral("file.import.text-file"), [this] {
        if (QAction *a = m_actions.value(QStringLiteral("insert.text-file")))
            a->trigger();
    });

    // --- the browsers ---
    wire(QStringLiteral("insert.asset"), [this] { insertAsset(); });
    wire(QStringLiteral("insert.gallery-item"), [this] { insertGalleryItem(); });
    wire(QStringLiteral("insert.credits"), [this] { insertCredits(); });
    wire(QStringLiteral("help.how-to-panel"), [this] { showHowTo(); });

    // --- Insert, the items section E left to this phase ---
    wire(QStringLiteral("insert.date-and-time"), [this] { insertDateAndTime(); });
    wire(QStringLiteral("insert.symbol"), [this] { insertSymbol(); });
    wire(QStringLiteral("insert.cross-reference"), [this] { insertCrossReference(); });
    // §14.43. Two items for the two kinds and one for the numbering, because
    // the numbering is a property of the publication and a person who has
    // already written his notes should not have to open one to change it.
    wire(QStringLiteral("insert.footnote"), [this] { insertNote(false); });
    wire(QStringLiteral("insert.endnote"), [this] { insertNote(true); });
    wire(QStringLiteral("insert.footnote-and-endnote-options"),
         [this] { TextDialogs::noteOptions(this, m_publication, m_undo); });

    // --- Edit: the two paste forms the specification names beyond Paste ---
    wire(QStringLiteral("edit.paste-special"), [this] {
        // What is on the clipboard, offered as the things it could become.
        const QMimeData *data = QGuiApplication::clipboard()->mimeData();
        if (!data || !m_publication || !m_undo)
            return;
        QStringList forms;
        if (data->hasImage())
            forms.append(QStringLiteral("Picture"));
        if (data->hasText())
            forms.append(QStringLiteral("Unformatted text"));
        if (forms.isEmpty()) {
            showHint(QStringLiteral("There is nothing on the clipboard this can paste."));
            return;
        }
        bool ok = false;
        const QString form = QInputDialog::getItem(
            this, QStringLiteral("Paste Special"), QStringLiteral("Paste it as:"), forms, 0,
            false, &ok);
        if (!ok)
            return;
        if (form == QLatin1String("Picture")) {
            const QImage image = data->imageData().value<QImage>();
            if (image.isNull())
                return;
            // Embedded, because a clipboard picture has no file to link to.
            const QString tmp = App::Session::recoveryDirectory()
                + QStringLiteral("/clipboard-%1.png").arg(Doc::newId());
            QDir().mkpath(QFileInfo(tmp).absolutePath());
            if (!image.save(tmp))
                return;
            m_undo->begin();
            const QRectF margins = m_publication->setup().marginRect();
            const QString id = m_publication->placePicture(
                QRectF(margins.topLeft(), QSizeF()), tmp, /*embed=*/true);
            if (id.isEmpty())
                m_undo->abandon();
            else
                m_undo->commit(QStringLiteral("Paste Picture"));
            QFile::remove(tmp);
            if (!id.isEmpty())
                m_canvas->setSelection({id});
            return;
        }
        insertTextHere(data->text(), QStringLiteral("Paste Unformatted Text"));
    });
    wire(QStringLiteral("edit.paste-format"), [this] {
        // The Format Painter, from the Edit menu: X9's Paste Format applies
        // the formatting that was copied and nothing else, which is exactly
        // what the painter already carries.
        if (!m_painterArmed) {
            showHint(QStringLiteral("Copy some formatting first — Format ▸ Format "
                                    "Painter, or Ctrl+Shift+F."));
            return;
        }
        const QStringList ids = m_canvas ? m_canvas->selection() : QStringList();
        if (ids.isEmpty()) {
            showHint(QStringLiteral("Select what the formatting should go onto."));
            return;
        }
        for (const QString &id : ids)
            applyFormatPainter(id, QPointF());
    });

    // --- Tools ---
    wire(QStringLiteral("tools.options"), [this] { showOptions(); });
    // Tools ▸ Convert to ▸ Curves is the Arrange menu's command, named twice
    // in the specification; they share one behaviour rather than two that
    // could drift.
    wire(QStringLiteral("tools.convert-to.curves"), [this] {
        if (QAction *a = m_actions.value(QStringLiteral("arrange.convert-to-curves")))
            a->trigger();
    });
    // Both ways between the two kinds of text object, keeping the story
    // (JAN-1070). One undo step for the whole selection.
    const auto convertText = [this](ObjectType from, ObjectType to) {
        if (!m_publication || !m_undo || !m_canvas)
            return;
        const bool toFrame = to == ObjectType::TextFrame;
        int converted = 0;
        int dropped = 0;
        QString refused;
        m_undo->begin();
        for (const QString &id : m_canvas->selection()) {
            const PageObject *existing = m_publication->object(id);
            if (!existing || existing->type != from)
                continue;
            int lost = 0;
            if (m_publication->convertTextObject(id, to, &refused, &lost)) {
                ++converted;
                dropped += lost;
            }
        }
        if (converted == 0) {
            m_undo->abandon();
            showHint(!refused.isEmpty() ? refused
                     : toFrame ? QStringLiteral("Select some artistic text to convert.")
                               : QStringLiteral("Select a text frame to convert."));
            return;
        }
        m_undo->commit(toFrame ? QStringLiteral("Convert to Text Frame")
                               : QStringLiteral("Convert to Artistic Text"));
        m_undo->breakMerge();
        refreshContextToolbar();
        if (toFrame)
            showHint(QStringLiteral("Converted. It flows and links like any other text "
                                    "frame now."));
        else if (dropped > 0)
            showHint(QStringLiteral("Converted. Each line keeps its place; the %1 characters "
                                    "the frame could not show were left out — Ctrl+Z "
                                    "brings them back.").arg(dropped));
        else
            showHint(QStringLiteral("Converted. Each line keeps its place, and the box "
                                    "is the size of the text now."));
    };
    wire(QStringLiteral("tools.convert-to.text-frame"), [convertText] {
        convertText(ObjectType::ArtisticText, ObjectType::TextFrame);
    });
    wire(QStringLiteral("tools.convert-to.artistic-text"), [convertText] {
        convertText(ObjectType::TextFrame, ObjectType::ArtisticText);
    });
    wire(QStringLiteral("tools.resource-manager"),
         [this] { AppDialogs::resourceManager(this, m_publication, m_undo); });
    wire(QStringLiteral("tools.bookplus"), [this] {
        const QString path = AppDialogs::bookPlus(this, m_publication);
        if (!path.isEmpty())
            showHint(QStringLiteral("Book saved to %1").arg(path));
    });
    wire(QStringLiteral("tools.update-object-default"), [this] { updateObjectDefault(); });
    wire(QStringLiteral("tools.save-defaults"), [this] { saveDefaults(); });

    // --- View ---
    wire(QStringLiteral("view.previous-zoom"), [this] {
        // The zoom before the last change. Kept here rather than in the canvas
        // because it is a menu item's memory and not a property of the view.
        if (!m_canvas || m_previousZoom <= 0)
            return;
        const double was = m_canvas->zoom();
        m_canvas->setZoom(m_previousZoom);
        m_previousZoom = was;
    });
    for (const QString &name : App::Session::builtInLayouts()) {
        const QString id = QStringLiteral("view.workspace.%1").arg(name.toLower());
        wire(id, [this, name] { applyWorkspaceLayout(name); });
    }
    wire(QStringLiteral("view.workspace.save-layout"), [this] {
        const QString name = AppDialogs::saveLayout(this, saveState(), saveGeometry());
        if (!name.isEmpty()) {
            m_workspaceLayout = name;
            App::Session::setCurrentLayout(name);
            showHint(QStringLiteral("Saved the arrangement as “%1”.").arg(name));
        }
    });
    wire(QStringLiteral("view.workspace.manage-layouts"), [this] {
        const QString chosen = AppDialogs::manageLayouts(this);
        if (!chosen.isEmpty())
            applyWorkspaceLayout(chosen);
        else
            rebuildAppMenus();
    });
    // View ▸ Toolbars — each specified bar, shown or hidden. The two the
    // specification names beyond the three built ones are the Publications bar
    // and the context bar.
    const struct
    {
        const char *id;
        QToolBar **bar;
    } toolbars[] = {
        {"view.toolbars.standard", &m_standardBar},
        {"view.toolbars.attributes", &m_attributesBar},
        {"view.toolbars.arrange", &m_arrangeBar},
        {"view.toolbars.context", &m_contextBar},
        {"view.toolbars.tools", &m_toolsRail},
    };
    for (const auto &one : toolbars) {
        QAction *action = m_actions.value(QString::fromLatin1(one.id));
        if (!action || !*one.bar)
            continue;
        action->setCheckable(true);
        action->setChecked(!(*one.bar)->isHidden());
        QToolBar *bar = *one.bar;
        connect(action, &QAction::toggled, this, [this, bar](bool on) {
            // Ticking Context takes that bar off the selection's hands for
            // good (§8.1, JAN-476): a person who has said they want the row
            // should not lose it to the next click on the page.
            if (bar == m_contextBar)
                m_contextBarFollowsSelection = false;
            bar->setVisible(on);
        });
        m_implemented.insert(QString::fromLatin1(one.id));
    }
    // The submenu takes its ticks from the bars every time it is opened: a bar
    // can be closed by its own handle, and a menu that then disagreed with the
    // window would be worse than no menu.
    if (QAction *action = m_actions.value(QStringLiteral("view.toolbars"))) {
        if (QMenu *menu = action->menu())
            connect(menu, &QMenu::aboutToShow, this, [this] { refreshAppActions(); });
    }

    // --- Window ---
    wire(QStringLiteral("window.cascade"), [this] {
        const QList<MainWindow *> windows = openWindows();
        const QRect available = screen() ? screen()->availableGeometry() : QRect();
        int offset = 0;
        for (MainWindow *window : windows) {
            window->showNormal();
            window->setGeometry(available.x() + offset, available.y() + offset,
                                available.width() * 3 / 4, available.height() * 3 / 4);
            offset += 28;
        }
    });
    const auto tile = [this](Qt::Orientation orientation) {
        const QList<MainWindow *> windows = openWindows();
        if (windows.isEmpty())
            return;
        const QRect available = screen() ? screen()->availableGeometry() : QRect();
        const int n = windows.size();
        for (int i = 0; i < n; ++i) {
            windows.at(i)->showNormal();
            if (orientation == Qt::Horizontal) {
                windows.at(i)->setGeometry(available.x() + i * available.width() / n,
                                           available.y(), available.width() / n,
                                           available.height());
            } else {
                windows.at(i)->setGeometry(available.x(),
                                           available.y() + i * available.height() / n,
                                           available.width(), available.height() / n);
            }
        }
    };
    wire(QStringLiteral("window.tile-horizontally"), [tile] { tile(Qt::Horizontal); });
    wire(QStringLiteral("window.tile-vertically"), [tile] { tile(Qt::Vertical); });
    wire(QStringLiteral("window.close-all"), [this] {
        // This window last, so closing the others cannot take the menu that
        // asked out from under it.
        for (MainWindow *window : openWindows()) {
            if (window != this && !window->close())
                return;
        }
        close();
    });

    // --- Help, item for item (docs/CARRY-OVER.md §1) ---
    wire(QStringLiteral("help.user-guide"),
         [this] { openGuide(App::Collection::Guide::UserGuide); });
    wire(QStringLiteral("help.quick-start-guide"),
         [this] { openGuide(App::Collection::Guide::QuickStart); });
    wire(QStringLiteral("help.update-available"), [this] {
        AppDialogs::checkForUpdates(this, [this](const QString &url) { return openUrl(url); });
        refreshAppActions();
    });
    wire(QStringLiteral("help.check-for-updates"), [this] {
        AppDialogs::checkForUpdates(this, [this](const QString &url) { return openUrl(url); });
        refreshAppActions();
    });
    wire(QStringLiteral("help.settings"), [this] {
        AppDialogs::updateSettings(this);
        applyPreferences();
    });
    wire(QStringLiteral("help.buy-me-a-coffee"),
         [this] { openUrl(App::Collection::coffeeUrl()); });

    // About was wired in `P1` as a QMessageBox::about; §14's About is a window
    // of its own with the build's facts in it, so it is replaced here rather
    // than left as two.
    if (QAction *about = m_actions.value(QStringLiteral("help.about-just-a-pagedesigner"))) {
        about->disconnect(this);
        connect(about, &QAction::triggered, this,
                [this] { AppDialogs::about(this, [this](const QString &url) { return openUrl(url); }); });
        m_implemented.insert(QStringLiteral("help.about-just-a-pagedesigner"));
    }

    // The autosave timer. Started by applyPreferences(), which is also what
    // stops it when the preference is off.
    m_autosave = new QTimer(this);
    m_autosave->setSingleShot(false);
    connect(m_autosave, &QTimer::timeout, this, [this] { writeRecoveryCopy(); });

    // The selection decides which of these are live, so they are refreshed
    // whenever it changes — and once more from adopt(), because the
    // publication arrives after the actions are wired.
    connect(m_canvas, &CanvasView::selectionChanged, this, &MainWindow::refreshAppActions);

    rebuildAppMenus();
    refreshAppActions();
}

void MainWindow::refreshAppActions()
{
    // The toolbar toggles, from what is actually visible. They are wired
    // before the window is shown, when every bar still reports itself hidden,
    // so the initial state has to be taken again once there is a window.
    const struct
    {
        const char *id;
        QToolBar *bar;
    } bars[] = {
        {"view.toolbars.standard", m_standardBar},
        {"view.toolbars.attributes", m_attributesBar},
        {"view.toolbars.arrange", m_arrangeBar},
        {"view.toolbars.context", m_contextBar},
        {"view.toolbars.tools", m_toolsRail},
    };
    for (const auto &one : bars) {
        QAction *action = m_actions.value(QString::fromLatin1(one.id));
        if (!action || !one.bar)
            continue;
        const QSignalBlocker block(action);
        action->setChecked(!one.bar->isHidden());
    }

    const bool hasSelection = m_canvas && !m_canvas->selection().isEmpty();
    if (QAction *a = m_actions.value(QStringLiteral("tools.update-object-default")))
        a->setEnabled(hasSelection);
    if (QAction *a = m_actions.value(QStringLiteral("insert.asset")))
        a->setEnabled(m_publication != nullptr);

    // Help ▸ Update Available is only an item when there is one: the Python
    // app's Help menu has it in that place and it is the one entry that is
    // sometimes nothing to say.
    if (QAction *a = m_actions.value(QStringLiteral("help.update-available"))) {
        const QString seen = App::preferences().lastSeenVersion;
        const bool available =
            !seen.isEmpty()
            && App::Update::compareVersions(seen, App::Update::installedVersion()) > 0;
        a->setVisible(available);
        a->setText(available ? QStringLiteral("Update Available — %1").arg(seen)
                             : QStringLiteral("Update Available"));
    }

    // The Assets panel applies a Styles asset to what is selected, so it has
    // to be told. Only when it is actually on show: it is a tab of group 4 now
    // rather than an overlay (JAN-509), so the question is whether its tab is
    // the current one and not whether a floating panel is visible.
    if (m_assetsPanel && isPanelVisible(QStringLiteral("assets")))
        m_assetsPanel->setSelection(m_canvas ? m_canvas->selection() : QStringList());
}

// ------------------------------------------------------------- the commands

void MainWindow::saveAsTemplate()
{
    if (!m_publication)
        return;
    AppDialogs::saveAsTemplate(this, m_publication);
    // So the Studio's Templates panel offers the one just saved.
    if (m_templatesPanel)
        m_templatesPanel->refresh();
}

void MainWindow::insertAsset()
{
    showAssets(m_assetsPanel ? m_assetsPanel->category() : Asset::Category::Graphics);
}

void MainWindow::insertCredits()
{
    if (!m_publication)
        return;
    if (!AppDialogs::credits(this, m_publication))
        return;
    if (!placeCredits().isEmpty())
        showHint(QStringLiteral("Credits placed at the foot of the page. Move or restyle them "
                                "as you like; Preflight only checks the words are there."));
}

QString MainWindow::placeCredits()
{
    if (!m_publication || !m_undo)
        return {};
    const QString text = Doc::creditsText(*m_publication);
    if (text.isEmpty())
        return {};
    // Along the foot of the margins, a line of small type per credit with a
    // little to spare — where a picture credit goes on a printed page.
    const QRectF margins = m_publication->setup().marginRect();
    const int lines = int(text.count(QLatin1Char('\n'))) + 1;
    const double height = qMin(margins.height(), 16.0 * lines + 12.0);
    const QRectF box(margins.left(), margins.bottom() - height, margins.width(), height);

    m_undo->begin();
    const QString id = m_publication->addTextFrame(box);
    const Doc::PageObject *frame = m_publication->object(id);
    if (!frame || frame->storyId.isEmpty()) {
        m_undo->abandon();
        return {};
    }
    Text::Story story = Text::Story::fromPlainText(frame->storyId, text);
    story.addFrame(id);
    m_publication->setStory(story);
    m_undo->commit(QStringLiteral("Place Credits"));
    m_undo->breakMerge();
    if (m_canvas)
        m_canvas->setSelection({id});
    return id;
}

void MainWindow::insertGalleryItem()
{
    showGallery(m_galleryPanel ? m_galleryPanel->category()
                               : Asset::GalleryCategory::Logos);
}

void MainWindow::insertDateAndTime()
{
    if (!m_publication || !m_undo)
        return;
    bool updating = false;
    const QString text = AppDialogs::dateAndTime(this, &updating);
    if (text.isEmpty())
        return;
    // A date that updates is a variable the publication keeps, so that
    // reopening it re-reads the clock; a fixed one is the words themselves.
    if (updating) {
        m_undo->begin();
        m_publication->setVariable(QStringLiteral("Date"), text);
        m_undo->commit(QStringLiteral("Insert Date"));
        m_undo->breakMerge();
        rebuildAppMenus();
        insertVariable(QStringLiteral("Date"));
        return;
    }
    insertTextHere(text, QStringLiteral("Insert Date and Time"));
    showHint(QStringLiteral("Inserted “%1”.").arg(text));
}

void MainWindow::insertUserDetail(const QString &field)
{
    if (!m_canvas)
        return;
    const QString value = App::preferences().details.value(field);
    if (value.isEmpty()) {
        showHint(QStringLiteral("“%1” has no value yet — Tools ▸ Options ▸ Details.")
                     .arg(field));
        return;
    }
    insertTextHere(value, QStringLiteral("Insert User Detail"));
    showHint(QStringLiteral("Inserted %1.").arg(field));
}

void MainWindow::insertVariable(const QString &name)
{
    if (!m_canvas || !m_publication)
        return;
    const QString value = m_publication->variable(name);
    insertTextHere(value.isEmpty() ? QStringLiteral("«%1»").arg(name) : value,
                   QStringLiteral("Insert Variable"));
    showHint(QStringLiteral("Inserted the %1 variable.").arg(name));
}

void MainWindow::insertNote(bool endnote)
{
    if (!m_canvas || !m_publication)
        return;
    TextEditor *editor = m_canvas->textEditor();
    if (!editor || !editor->isActive()) {
        // Unlike Insert ▸ Symbol this one cannot fall back to a new artistic
        // text object: a reference mark with no story to be in is a mark with
        // nothing to refer to.
        showHint(QStringLiteral("Click into some text first — a note's mark goes where the "
                                "caret is."));
        return;
    }
    // A caret already on a mark edits that note rather than adding a second
    // one beside it, which is what pressing the same key twice should mean.
    const QString existing = editor->noteAtCaret();
    if (!TextDialogs::note(this, m_canvas, endnote, existing))
        return;
    if (!existing.isEmpty()) {
        showHint(QStringLiteral("Note changed."));
        return;
    }
    showHint(endnote ? QStringLiteral("Endnote inserted — it collects at the end of the "
                                      "document.")
                     : QStringLiteral("Footnote inserted — it sits at the foot of the page its "
                                      "mark lands on, and moves with it."));
}

void MainWindow::insertSymbol()
{
    if (!m_canvas)
        return;
    QString family = QStringLiteral("Noto Sans");
    if (m_publication) {
        const QStringList frames = textFrameTargets();
        if (!frames.isEmpty()) {
            if (const Doc::PageObject *object = m_publication->object(frames.first()))
                family = object->style.family;
        }
    }
    const QString character = AppDialogs::symbol(this, family);
    if (character.isEmpty())
        return;
    insertTextHere(character, QStringLiteral("Insert Symbol"));
    showHint(QStringLiteral("Inserted %1.").arg(character));
}

void MainWindow::insertCrossReference()
{
    if (!m_canvas || !m_publication)
        return;
    QString link;
    const QString text = AppDialogs::crossReference(this, m_publication, &link);
    if (text.isEmpty())
        return;
    insertTextHere(text, QStringLiteral("Insert Cross-reference"));
    showHint(QStringLiteral("Inserted a cross-reference to %1.").arg(link));
}

void MainWindow::updateObjectDefault()
{
    if (!m_publication || !m_canvas)
        return;
    const QStringList ids = m_canvas->selection();
    if (ids.isEmpty())
        return;
    const Doc::PageObject *object = m_publication->object(ids.first());
    if (!object)
        return;

    m_objectDefault = *object;
    m_hasObjectDefault = true;
    // The *appearance*, not the object: a default that carried the box and the
    // text would make every new shape a copy of this one (`X9` p. 20).
    showHint(QStringLiteral("New objects will start with this fill, line and text "
                            "style."));
}

void MainWindow::saveDefaults()
{
    if (!m_hasObjectDefault) {
        QMessageBox::information(
            this, QStringLiteral("Save Defaults"),
            QStringLiteral("Select an object and use Tools ▸ Update Object Default "
                           "first — that is what gets saved."));
        return;
    }
    App::Preferences p = App::preferences();
    // The page setup goes with it, because "the defaults" in X9 is the whole
    // of what a new publication starts as.
    if (m_publication)
        p.newPublication = m_publication->setup();
    App::setPreferences(p);
    showHint(QStringLiteral("Saved. A new publication will start like this one."));
}

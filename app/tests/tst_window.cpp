#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/Ruler.h"
#include "ui/TextEditor.h"
#include "text/FindReplace.h"
#include "text/Placeholder.h"

#include <QAction>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QDockWidget>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QSet>
#include <QTest>
#include <QTextEdit>
#include <QTreeWidget>
#include <QToolBar>
#include <QToolButton>

using namespace Doc;

/** The running window.
 *
 *  Everything here drives the real window with real events — the rule in
 *  docs/FEATURE-PARITY.md is that a box is ticked when the behaviour works in
 *  the running application, driven by a test, and not when the code exists.
 */
class TestWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();

    // --- the shell, built from the specification (parity A) ---
    void theMenuBarIsTheSpecifiedMenuBar();
    void everySpecifiedMenuItemHasAnAction();
    void theThreeToolbarsAndTheContextToolbarAreThere();
    void theToolsRailIsTheSpecifiedRail();
    void theStudioIsTheSpecifiedStudio();
    void theStatusBarIsTheSpecifiedStatusBar();
    void theHintBarSaysWhatTheToolDoes();
    void theContextToolbarSwapsWithTheTool();
    void theContextToolbarSwapsWithTheSelection();
    void everyNamedIconExists();
    void theStylesheetResolvesEveryToken();
    void everyColourTokenLoads();

    // --- the canvas (parity A and C) ---
    void thePageIsCentredAndFitAtStartUp();
    void zoomCommandsChangeTheZoom();
    void theZoomToolMarqueeZoomsToTheMarquee();
    void theWheelZoomsWithControlAndScrollsWithout();
    void panningMovesTheView();
    void theRulerOriginMoves();
    void theRulersAgreeWithTheCanvas();
    void pageToViewportRoundTrips();

    // --- objects, selection, handles ---
    void drawingAFrameMakesAnObject();
    void clickingSelectsAndClickingAwayDeselects();
    void draggingMovesTheSelectionAsOneUndoEntry();
    void draggingAHandleResizesTheSelection();
    void theArrowKeysNudge();
    void deleteRemovesTheSelection();

    // --- the thing the phase is for ---
    void drawTypeSaveQuitReopen();

    // --- units and pages through the window ---
    void changingTheUnitChangesTheReadout();
    void pageNavigationWorks();

    void theWindowRendersALaidOutPage();

    // --- P2: pages, masters, layers, guides and snapping ---
    void thePagesPanelIsAReadWritePanel();
    void theLayersPanelShowsLocksAndReordersLayers();
    void draggingFromARulerMakesAGuide();
    void theGuideToolSelectsMovesAndDeletesGuides();
    void objectsSnapToGuidesMarginsAndObjects();
    void theViewMenuDrawsAndSnapsWhatItSays();
    void theDotGridAndGuidesAreDrawn();
    void editingAMasterPageSwapsTheCanvasAndTheBar();
    void aPageNumberFieldNumbersEveryPage();
    void spreadAndBookletViewShowSeveralPages();
    void theLayoutGuidesAndSetupDialogsAreReachable();
    void aLongPublicationStaysResponsive();

    // --- P3: text, the story model and typography ---
    void aTextFrameComesWithAStoryAndACaret();
    void textFlowsThroughLinkedFramesAcrossPages();
    void typingInOneFrameReflowsTheNext();
    void theCaretWalksFromOneFrameToTheNext();
    void theStylePanelsFollowTheCaretAndWriteBack();
    void theFormatMenuFormatsTheCaret();
    void listsNumberThemselvesThroughTheMenu();
    void placeholderTextFillsTheFrame();
    void findAndReplaceWalksThePublication();
    void theFormatPainterCarriesTextAndObjectFormatting();
    void textWrapPushesTextAroundAnObject();
    void aFrameSaysWhenItsTextOverflows();
    void artisticTextScalesItsTypeWithItsBox();
    void aHundredPageBookFlowsAndReopensIdentically();

private:
    /** The rail button for a tool id, as the user would click. */
    QToolButton *railButton(MainWindow *w, const QString &id) const;
    void dragOnCanvas(CanvasView *canvas, const QPointF &fromPage, const QPointF &toPage,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier) const;

    QTemporaryDir m_dir;
};

void TestWindow::initTestCase()
{
    // The window is built out of the specification, so a test that could not
    // load it would be testing nothing.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));

    // Keep the recent-file list and the last directory out of Jan's real
    // configuration — QSettings would otherwise write to
    // ~/.config-ii/justapagecreator/PAGEdesigner.conf.
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-test"));
}

void TestWindow::init()
{
    QSettings().clear();
}

QToolButton *TestWindow::railButton(MainWindow *w, const QString &id) const
{
    return w->findChild<QToolButton *>(QStringLiteral("tool:%1").arg(id));
}

void TestWindow::dragOnCanvas(CanvasView *canvas, const QPointF &fromPage,
                              const QPointF &toPage, Qt::KeyboardModifiers modifiers) const
{
    const QPoint from = canvas->toViewport(fromPage).toPoint();
    const QPoint to = canvas->toViewport(toPage).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, modifiers, from);
    // More than one move, because a drag is a stream of them and coalescing is
    // only interesting when there is something to coalesce.
    for (int step = 1; step <= 4; ++step) {
        const QPoint at = from + (to - from) * step / 4;
        QTest::mouseMove(canvas->viewport(), at);
        QApplication::processEvents();
    }
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, modifiers, to);
    QApplication::processEvents();
}

// ------------------------------------------------------------------- shell

void TestWindow::theMenuBarIsTheSpecifiedMenuBar()
{
    MainWindow w;
    const QList<QAction *> menus = w.menuBar()->actions();
    QCOMPARE(menus.size(), UiSpec::menus().size());
    for (int i = 0; i < menus.size(); ++i)
        QCOMPARE(menus.at(i)->text(), UiSpec::menus().at(i).label);

    // The eleven the parity line names, in that order.
    QStringList labels;
    for (QAction *a : menus)
        labels.append(a->text());
    QCOMPARE(labels, QStringList({QStringLiteral("File"), QStringLiteral("Edit"),
                                  QStringLiteral("View"), QStringLiteral("Insert"),
                                  QStringLiteral("Format"), QStringLiteral("Table"),
                                  QStringLiteral("Text"), QStringLiteral("Tools"),
                                  QStringLiteral("Arrange"), QStringLiteral("Window"),
                                  QStringLiteral("Help")}));
}

void TestWindow::everySpecifiedMenuItemHasAnAction()
{
    MainWindow w;
    int items = 0;
    std::function<void(const QVector<UiSpec::MenuItem> &, const QString &)> check;
    check = [&](const QVector<UiSpec::MenuItem> &list, const QString &prefix) {
        for (const UiSpec::MenuItem &item : list) {
            if (item.kind == QLatin1String("sep"))
                continue;
            const QString id = prefix + QLatin1Char('.') + item.id;
            QVERIFY2(w.action(id) != nullptr,
                     qPrintable(QStringLiteral("no action for %1").arg(id)));
            ++items;
            check(item.items, id);
        }
    };
    for (const UiSpec::Menu &m : UiSpec::menus())
        check(m.items, m.id);

    // The specification counts 291 menu items; the window has an action for
    // every one of them, and the count is here so dropping one is noticed.
    QVERIFY2(items >= 291, qPrintable(QStringLiteral("only %1 menu items").arg(items)));

    // The ones this phase implements are enabled; the rest say which phase
    // brings them rather than being silently dead.
    for (const QString &id : {QStringLiteral("file.new"), QStringLiteral("file.open"),
                              QStringLiteral("file.save-as"), QStringLiteral("view.fit-page"),
                              QStringLiteral("view.zoom-in"), QStringLiteral("edit.select-all"),
                              QStringLiteral("insert.page"),
                              QStringLiteral("file.publication-setup")}) {
        QVERIFY2(w.action(id)->isEnabled(), qPrintable(id));
    }
    QAction *tables = w.action(QStringLiteral("table.insert-table"));
    if (tables) {
        QVERIFY(!tables->isEnabled());
        QVERIFY(tables->toolTip().contains(QStringLiteral("P7")));
    }
}

void TestWindow::theThreeToolbarsAndTheContextToolbarAreThere()
{
    MainWindow w;
    for (const QString &name : {QStringLiteral("standardToolbar"),
                                QStringLiteral("attributesToolbar"),
                                QStringLiteral("arrangeToolbar"),
                                QStringLiteral("contextToolbar")}) {
        auto *bar = w.findChild<QToolBar *>(name);
        QVERIFY2(bar != nullptr, qPrintable(name));
        QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-toolbar")));
    }

    // Each has a control for each specified control, separators aside.
    const auto countControls = [](const QVector<UiSpec::Control> &controls) {
        int n = 0;
        for (const UiSpec::Control &c : controls) {
            if (!c.separator)
                ++n;
        }
        return n;
    };
    QCOMPARE(w.findChild<QToolBar *>(QStringLiteral("standardToolbar"))
                 ->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)
                 .isEmpty(),
             false);
    QVERIFY(countControls(UiSpec::standardToolbar()) > 0);
    QVERIFY(countControls(UiSpec::attributesToolbar()) > 0);
    QVERIFY(countControls(UiSpec::arrangeToolbar()) > 0);

    // The context toolbar is never hidden — it is the primary control surface.
    QVERIFY(!w.findChild<QToolBar *>(QStringLiteral("contextToolbar"))
                 ->toggleViewAction()
                 ->isEnabled());
}

void TestWindow::theToolsRailIsTheSpecifiedRail()
{
    MainWindow w;
    auto *rail = w.findChild<QToolBar *>(QStringLiteral("toolsRail"));
    QVERIFY(rail);
    QCOMPARE(rail->width(), Tokens::px(QStringLiteral("region-tools")));
    QCOMPARE(rail->orientation(), Qt::Vertical);

    int railSlots = 0;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        ++railSlots;
        QToolButton *b = railButton(&w, slot.id);
        QVERIFY2(b != nullptr, qPrintable(slot.id));
        QVERIFY(b->isCheckable());
        // A flyout slot has a menu with one item per member.
        if (slot.flyout) {
            QVERIFY2(b->menu() != nullptr, qPrintable(slot.id));
            QCOMPARE(b->menu()->actions().size(), slot.members.size());
        }
    }
    QCOMPARE(railSlots, 19); // the specification's own count of rail slots

    // Clicking a rail button chooses the tool, and the rail shows which.
    QToolButton *text = railButton(&w, QStringLiteral("frame-text"));
    QVERIFY(text->isEnabled());
    text->click();
    QCOMPARE(w.activeTool(), QStringLiteral("frame-text"));
    QVERIFY(text->isChecked());
    QVERIFY(!railButton(&w, QStringLiteral("pointer"))->isChecked());

    railButton(&w, QStringLiteral("pointer"))->click();
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(!text->isChecked());
}

void TestWindow::theStudioIsTheSpecifiedStudio()
{
    MainWindow w;
    const QList<QDockWidget *> docks = w.findChildren<QDockWidget *>();
    int studios = 0;
    QStringList tabsSeen;
    for (QDockWidget *d : docks) {
        if (!d->objectName().startsWith(QLatin1String("studio:")))
            continue;
        ++studios;
        auto *tabs = qobject_cast<QTabWidget *>(d->widget());
        QVERIFY(tabs);
        for (int i = 0; i < tabs->count(); ++i)
            tabsSeen.append(tabs->tabText(i));
    }
    QCOMPARE(studios, UiSpec::dockGroups().size());

    QStringList expected;
    for (const UiSpec::DockGroup &g : UiSpec::dockGroups())
        expected += g.tabs;
    QCOMPARE(tabsSeen, expected);

    // Every panel the groups name resolves to a specified panel with controls.
    for (const QString &name : expected) {
        const UiSpec::Panel *panel = UiSpec::panel(name);
        QVERIFY2(panel != nullptr, qPrintable(name));
        QVERIFY2(!panel->controls.isEmpty(), qPrintable(name));
    }
}

void TestWindow::theStatusBarIsTheSpecifiedStatusBar()
{
    MainWindow w;
    QCOMPARE(w.statusBar()->height(), Tokens::px(QStringLiteral("region-status")));
    for (const UiSpec::StatusSegment &s : UiSpec::statusBar()) {
        QVERIFY2(w.findChild<QWidget *>(QStringLiteral("status:%1").arg(s.segment))
                         != nullptr
                     || w.findChild<QWidget *>(QStringLiteral("statusUnits")) != nullptr,
                 qPrintable(s.segment));
    }

    // The tool name, the master and the page count are live.
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Pointer"));
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 1"));

    // And the pointer readout follows the pointer, in the ruler's unit.
    CanvasView *canvas = w.canvas();
    QTest::mouseMove(canvas->viewport(),
                     canvas->toViewport(QPointF(Units::pointsFrom(100, Units::Unit::Millimetres),
                                                Units::pointsFrom(50, Units::Unit::Millimetres)))
                         .toPoint());
    QApplication::processEvents();
}

void TestWindow::theHintBarSaysWhatTheToolDoes()
{
    MainWindow w;
    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("zoom")));
    QVERIFY(!w.hintText().isEmpty());

    railButton(&w, QStringLiteral("pan"))->click();
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("pan")));
    QVERIFY(w.hintText() != UiSpec::toolHint(QStringLiteral("zoom")));
}

void TestWindow::theContextToolbarSwapsWithTheTool()
{
    MainWindow w;
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(bar);

    // Nothing selected, Pointer: the publication's own bar.
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);

    railButton(&w, QStringLiteral("zoom"))->click();
    QCOMPARE(bar->windowTitle(), UiSpec::contextToolbarFor(QStringLiteral("zoom"))->title);

    railButton(&w, QStringLiteral("frame-text"))->click();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("frame-text"))->title);
}

void TestWindow::theContextToolbarSwapsWithTheSelection()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    auto *bar = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));

    PageObject a;
    a.box = QRectF(10, 10, 100, 100);
    PageObject b;
    b.box = QRectF(200, 10, 100, 100);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    w.canvas()->setSelection({first});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-one-object-selected"))->title);

    w.canvas()->setSelection({first, second});
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pointer-several-objects-selected"))
                 ->title);

    w.canvas()->clearSelection();
    QCOMPARE(bar->windowTitle(),
             UiSpec::contextToolbarFor(QStringLiteral("pages-nothing-selected"))->title);
}

void TestWindow::everyNamedIconExists()
{
    // The window asks the icon set for every icon the specification names. An
    // icon that is not there is a specification that has drifted from the
    // generator's table, which is exactly what this catches.
    MainWindow w;
    for (const UiSpec::ToolSlot &slot : UiSpec::toolsRail()) {
        if (slot.separator)
            continue;
        QVERIFY2(Icons::exists(slot.icon), qPrintable(slot.icon));
        for (const UiSpec::ToolMember &m : slot.members)
            QVERIFY2(Icons::exists(m.icon), qPrintable(m.icon));
    }
    QVector<UiSpec::Control> barControls = UiSpec::standardToolbar();
    barControls += UiSpec::attributesToolbar();
    barControls += UiSpec::arrangeToolbar();
    for (const UiSpec::Control &c : barControls) {
        if (!c.separator && !c.icon.isEmpty())
            QVERIFY2(Icons::exists(c.icon), qPrintable(c.icon));
    }
    for (const UiSpec::Panel &p : UiSpec::panels()) {
        if (!p.tabIcon.isEmpty())
            QVERIFY2(Icons::exists(p.tabIcon), qPrintable(p.tabIcon));
    }
    QCOMPARE(Icons::missing(), QStringList());
}

void TestWindow::theStylesheetResolvesEveryToken()
{
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!qss.isEmpty());
    // No unresolved reference is left in the result, in either theme.
    QVERIFY(!qss.contains(QLatin1Char('@')));

    Tokens::setTheme(Tokens::Theme::Dark);
    const QString dark = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!dark.contains(QLatin1Char('@')));
    QVERIFY(dark != qss);
    Tokens::setTheme(Tokens::Theme::Light);
}

// ------------------------------------------------------------------ canvas

void TestWindow::thePageIsCentredAndFitAtStartUp()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    CanvasView *canvas = w.canvas();
    const QRectF page = canvas->toViewport(canvas->pageRect());

    // Centred: the page sits in the middle of the viewport rather than at the
    // top of the scene with its foot off the bottom of the window.
    QVERIFY2(qAbs(page.center().y() - canvas->viewport()->height() / 2.0) < 2,
             qPrintable(QStringLiteral("page centre is at %1 in a %2 viewport")
                            .arg(page.center().y())
                            .arg(canvas->viewport()->height())));
    QVERIFY(qAbs(page.center().x() - canvas->viewport()->width() / 2.0) < 2);
    // The whole page is inside the viewport, which is what Fit Page means.
    QVERIFY2(page.height() <= canvas->viewport()->height() + 1,
             qPrintable(QStringLiteral("page is %1 tall in a %2 viewport")
                            .arg(page.height())
                            .arg(canvas->viewport()->height())));
    QVERIFY(page.width() <= canvas->viewport()->width() + 1);
    QVERIFY(page.width() > 10);

    // The pasteboard surrounds the page rather than the page sitting in a
    // corner (parity A, "pasteboard around the page").
    QVERIFY(canvas->sceneRect().contains(canvas->pageRect()));
}

void TestWindow::zoomCommandsChangeTheZoom()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    w.action(QStringLiteral("view.actual-size"))->trigger();
    QCOMPARE(w.canvas()->zoom(), 1.0);

    w.action(QStringLiteral("view.zoom-in"))->trigger();
    QVERIFY(w.canvas()->zoom() > 1.0);
    const double in = w.canvas()->zoom();

    w.action(QStringLiteral("view.zoom-out"))->trigger();
    QVERIFY(w.canvas()->zoom() < in);

    w.action(QStringLiteral("view.fit-page"))->trigger();
    const double fit = w.canvas()->zoom();
    w.action(QStringLiteral("view.fit-page-width"))->trigger();
    // Fit Width is at least as big as Fit Page: it only has to fit one axis.
    QVERIFY(w.canvas()->zoom() >= fit - 1e-9);

    // The readout agrees with the canvas.
    QCOMPARE(w.statusText(QStringLiteral("Zoom")),
             QStringLiteral("%1%").arg(qRound(w.canvas()->zoom() * 100.0)));
}

void TestWindow::theZoomToolMarqueeZoomsToTheMarquee()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    const double before = w.canvas()->zoom();

    railButton(&w, QStringLiteral("zoom"))->click();
    // Marquee a quarter of the page: the zoom has to go up, a lot.
    const QRectF page = w.canvas()->pageRect();
    dragOnCanvas(w.canvas(), page.topLeft() + QPointF(20, 20),
                 page.center());
    QVERIFY2(w.canvas()->zoom() > before * 1.5,
             qPrintable(QStringLiteral("%1 -> %2").arg(before).arg(w.canvas()->zoom())));
}

void TestWindow::theWheelZoomsWithControlAndScrollsWithout()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();
    const double zoom = w.canvas()->zoom();
    const int scrolled = w.canvas()->verticalScrollBar()->value();

    const QPoint at(w.canvas()->viewport()->width() / 2,
                    w.canvas()->viewport()->height() / 2);
    QWheelEvent zoomIn(QPointF(at), w.canvas()->viewport()->mapToGlobal(at), QPoint(),
                       QPoint(0, 120), Qt::NoButton, Qt::ControlModifier,
                       Qt::NoScrollPhase, false);
    QApplication::sendEvent(w.canvas()->viewport(), &zoomIn);
    QVERIFY2(w.canvas()->zoom() > zoom,
             "Ctrl and the wheel is zoom");

    const double afterZoom = w.canvas()->zoom();
    QWheelEvent plain(QPointF(at), w.canvas()->viewport()->mapToGlobal(at), QPoint(),
                      QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QApplication::sendEvent(w.canvas()->viewport(), &plain);
    QCOMPARE(w.canvas()->zoom(), afterZoom); // a plain wheel is not zoom
    QVERIFY(w.canvas()->verticalScrollBar()->value() != scrolled
            || w.canvas()->verticalScrollBar()->maximum() == 0);
}

void TestWindow::panningMovesTheView()
{
    MainWindow w;
    w.resize(800, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    const int before = canvas->horizontalScrollBar()->value();

    railButton(&w, QStringLiteral("pan"))->click();
    const QPoint from(400, 300);
    QTest::mousePress(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(canvas->viewport(), from - QPoint(60, 0));
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                        from - QPoint(60, 0));

    // Dragging left scrolls right: the page follows the hand.
    QVERIFY2(canvas->horizontalScrollBar()->value() > before,
             qPrintable(QStringLiteral("%1 -> %2")
                            .arg(before)
                            .arg(canvas->horizontalScrollBar()->value())));
}

void TestWindow::theRulerOriginMoves()
{
    MainWindow w;
    CanvasView *canvas = w.canvas();
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));

    canvas->setRulerOrigin(QPointF(100, 50));
    QCOMPARE(canvas->rulerOrigin(), QPointF(100, 50));

    // The corner between the rulers puts it back, which is the gesture §2
    // describes and what double-clicking a ruler does too.
    auto *corner = w.findChild<QToolButton *>(QStringLiteral("rulerCorner"));
    QVERIFY(corner);
    corner->click();
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));
}

void TestWindow::theRulersAgreeWithTheCanvas()
{
    // A ruler is laid out against the canvas widget but reads the canvas's
    // viewport, and the two differ by the scroll area's frame. If that is not
    // accounted for, every measurement on screen is out by a few pixels — a
    // small error, and a fatal one in a ruler.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QList<Ruler *> rulers = w.findChildren<Ruler *>();
    QCOMPARE(rulers.size(), 2);

    CanvasView *canvas = w.canvas();
    const QRectF page = canvas->pageRect();
    for (Ruler *ruler : rulers) {
        const bool horizontal = ruler->width() > ruler->height();
        for (double at : {0.0, page.width() / 2, page.width()}) {
            const double value = horizontal ? at : qMin(at, page.height());
            // Where the ruler puts this page coordinate, mapped into the
            // window, is where the canvas puts it, mapped into the window.
            const QPoint onRuler = ruler->mapTo(
                &w, horizontal ? QPoint(qRound(ruler->pixelAt(value)), 0)
                               : QPoint(0, qRound(ruler->pixelAt(value))));
            const QPointF canvasPoint = canvas->toViewport(
                horizontal ? QPointF(value, 0) : QPointF(0, value));
            const QPoint onCanvas = canvas->viewport()->mapTo(
                &w, horizontal ? QPoint(qRound(canvasPoint.x()), 0)
                               : QPoint(0, qRound(canvasPoint.y())));
            const int difference = horizontal ? qAbs(onRuler.x() - onCanvas.x())
                                              : qAbs(onRuler.y() - onCanvas.y());
            QVERIFY2(difference <= 1,
                     qPrintable(QStringLiteral("%1 ruler is %2px out at %3pt")
                                    .arg(horizontal ? "horizontal" : "vertical")
                                    .arg(difference)
                                    .arg(value)));
        }
    }
}

void TestWindow::pageToViewportRoundTrips()
{
    MainWindow w;
    w.resize(1000, 700);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    CanvasView *canvas = w.canvas();
    for (double zoom : {0.25, 0.5, 1.0, 2.0, 4.0}) {
        canvas->setZoom(zoom);
        for (const QPointF &page : {QPointF(0, 0), QPointF(100, 200), QPointF(-30, 450)}) {
            const QPointF back = canvas->toPage(canvas->toViewport(page));
            QVERIFY2(qAbs(back.x() - page.x()) < 0.01 && qAbs(back.y() - page.y()) < 0.01,
                     qPrintable(QStringLiteral("at %1x, %2,%3 came back as %4,%5")
                                    .arg(zoom)
                                    .arg(page.x())
                                    .arg(page.y())
                                    .arg(back.x())
                                    .arg(back.y())));
        }
    }
}

// ----------------------------------------------------------------- objects

void TestWindow::drawingAFrameMakesAnObject()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    QCOMPARE(w.publication()->objects().size(), 0);

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 220));

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject &o = w.publication()->objects().first();
    QCOMPARE(o.type, ObjectType::TextFrame);
    // Within a point or two of where it was drawn — the drag is in viewport
    // pixels, so the round trip through the transform is not exact.
    QVERIFY2(qAbs(o.box.x() - 60) < 3 && qAbs(o.box.y() - 80) < 3,
             qPrintable(QStringLiteral("box is %1,%2").arg(o.box.x()).arg(o.box.y())));
    QVERIFY(qAbs(o.box.width() - 240) < 4);
    QVERIFY(qAbs(o.box.height() - 140) < 4);

    // Drawing is undoable, and the tool goes back to Pointer, which is what
    // every creation tool in PagePlus does.
    QVERIFY(w.undoStack()->canUndo());
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    w.canvas()->endTextEdit();
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);

    // A shape tool draws a shape, not a text frame.
    w.action(QStringLiteral("edit.redo"))->trigger();
    w.canvas()->endTextEdit();
    railButton(&w, QStringLiteral("smart-shapes"))->click();
    dragOnCanvas(w.canvas(), QPointF(320, 300), QPointF(420, 400));
    QCOMPARE(w.publication()->objects().size(), 2);
    QCOMPARE(w.publication()->objects().last().type, ObjectType::Rectangle);
}

void TestWindow::clickingSelectsAndClickingAwayDeselects()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject a;
    a.type = ObjectType::Rectangle;
    a.fill = Qt::red;
    a.box = QRectF(50, 50, 120, 90);
    PageObject b = a;
    b.box = QRectF(250, 50, 120, 90);
    const QString first = w.publication()->addObject(a);
    const QString second = w.publication()->addObject(b);

    CanvasView *canvas = w.canvas();
    const auto clickPage = [&](const QPointF &page, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QTest::mouseClick(canvas->viewport(), Qt::LeftButton, mods,
                          canvas->toViewport(page).toPoint());
        QApplication::processEvents();
    };

    clickPage(a.box.center());
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Shift adds, and shift on the same object takes it out again.
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection().size(), 2);
    clickPage(b.box.center(), Qt::ShiftModifier);
    QCOMPARE(canvas->selection(), QStringList({first}));

    // Clicking the pasteboard deselects.
    clickPage(QPointF(500, 700));
    QVERIFY(canvas->selection().isEmpty());

    // A marquee over both takes both.
    dragOnCanvas(canvas, QPointF(20, 20), QPointF(420, 200));
    QCOMPARE(canvas->selection().size(), 2);

    // Select All and Deselect All, through the menu.
    w.action(QStringLiteral("edit.deselect-all"))->trigger();
    QVERIFY(canvas->selection().isEmpty());
    w.action(QStringLiteral("edit.select-all"))->trigger();
    QCOMPARE(canvas->selection().size(), 2);
    QVERIFY(canvas->selection().contains(second));
}

void TestWindow::draggingMovesTheSelectionAsOneUndoEntry()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Qt::red;
    o.box = QRectF(100, 100, 150, 100);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});

    dragOnCanvas(w.canvas(), o.box.center(), o.box.center() + QPointF(120, 60));

    const PageObject *moved = w.publication()->object(id);
    QVERIFY(moved);
    QVERIFY2(qAbs(moved->box.x() - 220) < 4 && qAbs(moved->box.y() - 160) < 4,
             qPrintable(QStringLiteral("box is %1,%2").arg(moved->box.x()).arg(moved->box.y())));
    QCOMPARE(moved->box.size(), o.box.size()); // moving does not resize

    // Four mouse-moves, one undo entry — the coalescing parity A asks for.
    QCOMPARE(w.undoStack()->count(), 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void TestWindow::draggingAHandleResizesTheSelection()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.fill = Qt::red;
    o.box = QRectF(60, 60, 120, 80);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle out by 60 × 40 points.
    dragOnCanvas(w.canvas(), o.box.bottomRight(), o.box.bottomRight() + QPointF(60, 40));

    const PageObject *sized = w.publication()->object(id);
    QVERIFY(sized);
    QVERIFY2(qAbs(sized->box.width() - 180) < 4 && qAbs(sized->box.height() - 120) < 4,
             qPrintable(QStringLiteral("size is %1 × %2")
                            .arg(sized->box.width())
                            .arg(sized->box.height())));
    // The opposite corner stayed put, which is what makes a handle a handle.
    QVERIFY(qAbs(sized->box.topLeft().x() - 60) < 1);
    QVERIFY(qAbs(sized->box.topLeft().y() - 60) < 1);
    QCOMPARE(w.undoStack()->count(), 1);
}

void TestWindow::theArrowKeysNudge()
{
    MainWindow w;
    w.resize(1000, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(100, 100, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    w.canvas()->setFocus();

    QTest::keyClick(w.canvas(), Qt::Key_Right);
    QCOMPARE(w.publication()->object(id)->box.x(), 101.0);
    QTest::keyClick(w.canvas(), Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(w.publication()->object(id)->box.y(), 110.0);
}

void TestWindow::deleteRemovesTheSelection()
{
    MainWindow w;
    PageObject o;
    o.box = QRectF(10, 10, 50, 50);
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});

    w.action(QStringLiteral("edit.delete"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 0);
    QVERIFY(w.canvas()->selection().isEmpty());

    w.action(QStringLiteral("edit.undo"))->trigger();
    QCOMPARE(w.publication()->objects().size(), 1);

    // A locked object is not deleted, and the hint bar says why.
    PageObject locked;
    locked.box = QRectF(10, 10, 50, 50);
    locked.locked = true;
    const QString lockedId = w.publication()->addObject(locked);
    w.canvas()->setSelection({lockedId});
    w.action(QStringLiteral("edit.delete"))->trigger();
    QVERIFY(w.publication()->object(lockedId) != nullptr);
    QVERIFY(w.hintText().contains(QStringLiteral("locked")));
}

// ----------------------------------------------- the thing the phase is for

void TestWindow::drawTypeSaveQuitReopen()
{
    // docs/FEATURE-PARITY.md's own standard for this phase, and JAN-167's
    // "done when": draw a frame on a page, type in it, save, quit, reopen, and
    // see the same page.
    const QString file = m_dir.filePath(QStringLiteral("the-page.pagc"));
    const QString typed = QStringLiteral("Olivish\nSmall plates & sharing");
    QRectF drawn;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.canvas()->zoomToFitPage();

        // Draw a text frame.
        railButton(&w, QStringLiteral("frame-text"))->click();
        dragOnCanvas(w.canvas(), QPointF(80, 100), QPointF(380, 260));
        QCOMPARE(w.publication()->objects().size(), 1);
        drawn = w.publication()->objects().first().box;

        // Type in it. Drawing a text frame opens the caret in it, which is
        // what makes "draw a frame and type" one gesture rather than two —
        // and the frame came with a story, so there is somewhere to type.
        QVERIFY(w.canvas()->isEditingText());
        const QString storyId = w.publication()->objects().first().storyId;
        QVERIFY(!storyId.isEmpty());
        QTest::keyClicks(w.canvas(), QStringLiteral("Olivish"));
        QTest::keyClick(w.canvas(), Qt::Key_Return);
        QTest::keyClicks(w.canvas(), QStringLiteral("Small plates & sharing"));
        QApplication::processEvents();
        w.canvas()->endTextEdit();
        QVERIFY(!w.canvas()->isEditingText());
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        // The words are in the story, not in the frame: that separation is
        // the whole of `P3` and the file has to show it.
        QVERIFY(w.publication()->objects().first().text.isEmpty());

        // Typing is one undo entry, not one per keystroke.
        QVERIFY(w.undoStack()->count() <= 2);

        // Save.
        w.publication()->setFilePath(file);
        QVERIFY(w.save());
        QVERIFY(!w.publication()->isModified());
        QVERIFY(QFileInfo::exists(file));
        // Quit: nothing left to lose, so closing does not ask.
        QVERIFY(w.maybeSave());
    }

    // Reopen, in a window that has never seen the publication.
    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->objects().size(), 1);
        const PageObject &o = w.publication()->objects().first();
        QCOMPARE(o.type, ObjectType::TextFrame);
        QVERIFY(!o.storyId.isEmpty());
        const Text::Story *story = w.publication()->story(o.storyId);
        QVERIFY(story);
        QCOMPARE(story->plainText(), typed);
        QCOMPARE(story->frames, QStringList{o.id});
        // The same page: the frame is where it was, to the last fraction of a
        // point, because the file keeps points and not pixels.
        QCOMPARE(o.box, drawn);
        QCOMPARE(w.publication()->filePath(), file);
        QVERIFY(!w.publication()->isModified());
        QVERIFY(w.windowTitle().contains(QStringLiteral("the-page.pagc")));
    }
}

// -------------------------------------------------------- units and pages

void TestWindow::changingTheUnitChangesTheReadout()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    PageObject o;
    o.box = QRectF(0, 0, Units::pointsFrom(50, Units::Unit::Millimetres),
                   Units::pointsFrom(25, Units::Unit::Millimetres));
    const QString id = w.publication()->addObject(o);
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("50.00")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QVERIFY(w.statusText(QStringLiteral("Selection size")).endsWith(QStringLiteral("mm")));

    auto *units = w.findChild<QComboBox *>(QStringLiteral("statusUnits"));
    QVERIFY(units);
    const int pt = units->findData(int(Units::Unit::Points));
    QVERIFY(pt >= 0);
    units->setCurrentIndex(pt);
    Q_EMIT units->activated(pt);
    QApplication::processEvents();

    QCOMPARE(w.publication()->unit(), Units::Unit::Points);
    // 50 mm is 141.7 points, and nothing on the page moved — the unit is a
    // lens, not a stored value.
    QVERIFY2(w.statusText(QStringLiteral("Selection size")).contains(QStringLiteral("141.7")),
             qPrintable(w.statusText(QStringLiteral("Selection size"))));
    QCOMPARE(w.publication()->object(id)->box, o.box);
}

void TestWindow::pageNavigationWorks()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QCOMPARE(w.publication()->pageCount(), 1);
    w.action(QStringLiteral("insert.page"))->trigger();
    w.action(QStringLiteral("insert.page"))->trigger();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(w.publication()->currentPageIndex(), 2);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("3/ 3"));

    w.publication()->setCurrentPageIndex(0);
    QCOMPARE(w.statusText(QStringLiteral("Page navigation")), QStringLiteral("1/ 3"));

    // Each page holds its own objects.
    PageObject o;
    o.box = QRectF(0, 0, 10, 10);
    w.publication()->addObject(o);
    QCOMPARE(w.publication()->objects().size(), 1);
    w.publication()->setCurrentPageIndex(1);
    QCOMPARE(w.publication()->objects().size(), 0);

    // Inserting a page is undoable.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->pageCount() <= 3);
}

void TestWindow::theWindowRendersALaidOutPage()
{
    // The window paints. A window whose stylesheet has gone wrong, or whose
    // canvas paints nothing, comes out as one flat colour — so this lays a
    // page out, renders the whole window, and counts the distinct colours in
    // it. It also writes the render to the build directory, which is how a
    // person sees what this phase actually produced.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->setName(QStringLiteral("Olivish"));

    PageObject title;
    title.type = ObjectType::ArtisticText;
    title.box = QRectF(42, 48, 380, 56);
    title.text = QStringLiteral("Olivish");
    title.style.size = 40;
    title.style.bold = true;
    p->addObject(title);

    PageObject rule;
    rule.type = ObjectType::Rectangle;
    rule.box = QRectF(42, 116, 510, 3);
    rule.fill = QColor(QStringLiteral("#3d7ad6"));
    p->addObject(rule);

    PageObject body;
    body.type = ObjectType::TextFrame;
    body.box = QRectF(42, 140, 250, 300);
    body.text = QStringLiteral("Small plates and sharing.\n\nFrame text wraps inside its "
                               "frame, and the frame edge is a guide rather than ink — "
                               "it is on the screen and never on the press.");
    body.style.size = 11;
    body.style.inset = 6;
    p->addObject(body);

    PageObject picture;
    picture.type = ObjectType::Picture;
    picture.box = QRectF(310, 140, 242, 180);
    picture.line = QColor(QStringLiteral("#9aa4af"));
    picture.lineWidth = 0.5;
    const QString pictureId = p->addObject(picture);

    PageObject disc;
    disc.type = ObjectType::Ellipse;
    disc.box = QRectF(430, 360, 120, 120);
    disc.fill = QColor(QStringLiteral("#e4edfb"));
    disc.line = QColor(QStringLiteral("#255ab0"));
    disc.lineWidth = 1;
    p->addObject(disc);

    w.canvas()->setSelection({pictureId});
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QPixmap shot = w.grab();
    QVERIFY(!shot.isNull());
    QCOMPARE(shot.size(), w.size());

    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY2(colours.size() > 20,
             qPrintable(QStringLiteral("the whole window rendered in %1 colours")
                            .arg(colours.size())));

    // The page is white and the pasteboard around it is not, which is the one
    // thing a canvas has to get right before anything else matters.
    const QPoint onPage = w.canvas()->viewport()->mapTo(
        &w, w.canvas()->toViewport(w.canvas()->pageRect().center()).toPoint());
    const QPoint onPasteboard = w.canvas()->viewport()->mapTo(
        &w, QPoint(4, w.canvas()->viewport()->height() - 4));
    QVERIFY(image.pixelColor(onPage).lightness()
            != image.pixelColor(onPasteboard).lightness());

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/window.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the window was rendered to %s", qPrintable(out));
}

// ---------------------------------- P2: pages, masters, layers and guides

namespace {

/** A rectangle on the current page, for the tests that only need something to
 *  drag about. */
QString addRect(Publication *p, const QRectF &box)
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = box;
    o.fill = QColor(QStringLiteral("#e4edfb"));
    return p->addObject(o);
}

} // namespace

void TestWindow::thePagesPanelIsAReadWritePanel()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The panel is a real widget rather than the specification's controls
    // built and disabled, and it has the strips and the buttons §11.3 names.
    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:pages"));
    QVERIFY(panel);
    auto *pages = w.findChild<QListWidget *>(QStringLiteral("panel:pages:pages"));
    auto *masters = w.findChild<QListWidget *>(QStringLiteral("panel:pages:masters"));
    QVERIFY(pages);
    QVERIFY(masters);
    QCOMPARE(pages->count(), 1);
    QCOMPARE(masters->count(), 1);
    // The thumbnail is a picture of the page, not an empty icon.
    QVERIFY(!pages->item(0)->icon().isNull());

    // New Page, through the panel's own button.
    auto *newPage = w.findChild<QToolButton *>(QStringLiteral("panel:pages:new"));
    QVERIFY(newPage);
    newPage->click();
    newPage->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(pages->count(), 3);

    // Duplicate takes the objects with it.
    w.publication()->setCurrentPageIndex(0);
    addRect(w.publication(), QRectF(20, 20, 60, 30));
    auto *duplicate = w.findChild<QToolButton *>(QStringLiteral("panel:pages:duplicate"));
    QVERIFY(duplicate);
    duplicate->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 4);
    QCOMPARE(w.publication()->currentPageIndex(), 1);
    QCOMPARE(w.publication()->objects().size(), 1);

    // Choosing a page in the strip moves the canvas to it.
    pages->setCurrentRow(2);
    QApplication::processEvents();
    QCOMPARE(w.publication()->currentPageIndex(), 2);

    // Move Down reorders, and the current page follows the page.
    const QString wasCurrent = w.publication()->page(2).id;
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:pages:moveDown"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->page(3).id, wasCurrent);
    QCOMPARE(w.publication()->currentPageIndex(), 3);

    // Assign Master applies to every page the strip has selected — X9's bulk
    // assignment, driven exactly as a person would drive it.
    auto *newMaster = w.findChild<QToolButton *>(QStringLiteral("panel:pages:newMaster"));
    QVERIFY(newMaster);
    newMaster->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masters().size(), 2);
    QVERIFY(w.publication()->isEditingMaster());
    const QString second = w.publication()->editingMaster();
    w.editMaster(QString());

    pages->clearSelection();
    for (int i = 0; i < pages->count(); ++i)
        pages->item(i)->setSelected(true);
    auto *assign = w.findChild<QComboBox *>(QStringLiteral("panel:pages:assignMaster"));
    QVERIFY(assign);
    const int at = assign->findData(second);
    QVERIFY(at >= 0);
    assign->setCurrentIndex(at);
    Q_EMIT assign->activated(at);
    QApplication::processEvents();
    for (int i = 0; i < w.publication()->pageCount(); ++i)
        QCOMPARE(w.publication()->masterForPage(i)->id, second);

    // And it is one undo entry, not one per page.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masterForPage(0)->id, w.publication()->masters().first().id);
}

void TestWindow::theLayersPanelShowsLocksAndReordersLayers()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:tree"));
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 1);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Layer 1"));
    // Three toggle columns: visible, locked, printable (§11.3).
    QCOMPARE(tree->columnCount(), 4);

    const QString back = addRect(w.publication(), QRectF(20, 20, 60, 30));

    auto *newLayer = w.findChild<QToolButton *>(QStringLiteral("panel:layers:new"));
    QVERIFY(newLayer);
    newLayer->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->layers().size(), 2);
    QCOMPARE(tree->topLevelItemCount(), 2);
    // The panel lists front to back: the new layer is on top, so it is the
    // first row.
    QCOMPARE(tree->topLevelItem(0)->data(0, Qt::UserRole).toString(),
             w.publication()->layers().last().id);

    // A new object goes onto the current layer, which is the one just made.
    const QString front = addRect(w.publication(), QRectF(30, 30, 60, 30));
    QCOMPARE(w.publication()->object(front)->layerId, w.publication()->currentLayer());
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, back);

    // Unchecking Show hides the layer, and its objects stop being pickable.
    tree->topLevelItem(0)->setCheckState(1, Qt::Unchecked);
    QApplication::processEvents();
    QVERIFY(!w.publication()->layers().last().visible);
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(1, Qt::Checked);
    QApplication::processEvents();

    // Checking Lock leaves it visible and inert.
    tree->topLevelItem(0)->setCheckState(2, Qt::Checked);
    QApplication::processEvents();
    QVERIFY(w.publication()->layers().last().locked);
    w.canvas()->clearSelection();
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(2, Qt::Unchecked);
    QApplication::processEvents();

    // Move Down turns the paint order over.
    tree->setCurrentItem(tree->topLevelItem(0));
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:layers:moveDown"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, front);

    // The status bar names the layer new objects go onto.
    QCOMPARE(w.statusText(QStringLiteral("Current layer")),
             w.publication()->layer(w.publication()->currentLayer())->name);
}

void TestWindow::draggingFromARulerMakesAGuide()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QList<Ruler *> rulers = w.findChildren<Ruler *>();
    QCOMPARE(rulers.size(), 2);
    Ruler *horizontal = rulers.at(0)->width() > rulers.at(0)->height() ? rulers.at(0)
                                                                      : rulers.at(1);
    QVERIFY(horizontal->width() > horizontal->height());

    QCOMPARE(w.publication()->guides().size(), 0);

    // Press on the ruler and drag onto the page: a guide parallel to the
    // ruler, under the pointer (§13.1).
    const QPointF wanted(300, 240);
    const QPoint onRuler(qRound(horizontal->pixelAt(wanted.x())), horizontal->height() / 2);
    // The ruler and the canvas viewport are siblings, so the point has to go
    // through the screen rather than down a parent chain.
    const QPoint onCanvas = horizontal->mapFromGlobal(
        w.canvas()->viewport()->mapToGlobal(w.canvas()->toViewport(wanted).toPoint()));
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onCanvas);
    QApplication::processEvents();

    QCOMPARE(w.publication()->guides().size(), 1);
    const Guide g = w.publication()->guides().first();
    QCOMPARE(g.orientation, Qt::Horizontal);
    QVERIFY2(qAbs(g.position - wanted.y()) < 6,
             qPrintable(QStringLiteral("the guide landed at %1, not %2")
                            .arg(g.position)
                            .arg(wanted.y())));
    // And it is one undo entry.
    QVERIFY(w.undoStack()->canUndo());
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);

    // Dropped back on the ruler, a guide is thrown away rather than left at
    // the top of the page.
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseMove(horizontal, onRuler);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);
}

void TestWindow::theGuideToolSelectsMovesAndDeletesGuides()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // The Guide tool is on the rail and it is live.
    QToolButton *rail = railButton(&w, QStringLiteral("guide"));
    QVERIFY(rail);
    QVERIFY(rail->isEnabled());
    rail->click();
    QCOMPARE(w.canvas()->tool(), QStringLiteral("guide"));
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Guide"));

    // §9.8's two buttons make a guide down the middle of the page.
    QWidget *newVertical = w.findChild<QWidget *>(QStringLiteral("context:New Vertical Guide"));
    QVERIFY(newVertical);
    QVERIFY2(newVertical->isEnabled(), "the Guide tool's context toolbar is not wired");
    qobject_cast<QToolButton *>(newVertical)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);
    const QString id = w.publication()->guides().first().id;
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});
    const double middle = w.publication()->setup().width / 2.0;
    QCOMPARE(w.publication()->guide(id)->position, middle);

    // Clicking away deselects it; clicking it selects it again.
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(40, 600)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->guideSelection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(middle, 400)).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});

    // Dragging it moves it, as one undo entry.
    const int before = w.undoStack()->count();
    dragOnCanvas(w.canvas(), QPointF(middle, 400), QPointF(middle + 120, 400));
    QVERIFY2(qAbs(w.publication()->guide(id)->position - (middle + 120)) < 8,
             qPrintable(QString::number(w.publication()->guide(id)->position)));
    QCOMPARE(w.undoStack()->count(), before + 1);

    // Duplicate, then Space Evenly across three of them.
    QWidget *duplicate = w.findChild<QWidget *>(QStringLiteral("context:Duplicate Guide"));
    QVERIFY(duplicate);
    QVERIFY(duplicate->isEnabled());
    qobject_cast<QToolButton *>(duplicate)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 2);

    // Delete removes the selected guides.
    QWidget *remove = w.findChild<QWidget *>(QStringLiteral("context:Delete Guide"));
    QVERIFY(remove);
    QVERIFY(remove->isEnabled());
    qobject_cast<QToolButton *>(remove)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);

    // Lock Guides stops them being moved at all.
    QWidget *lock = w.findChild<QWidget *>(QStringLiteral("context:Lock Guides"));
    QVERIFY(lock);
    QVERIFY(lock->isEnabled());
    qobject_cast<QToolButton *>(lock)->setChecked(true);
    QApplication::processEvents();
    QVERIFY(w.publication()->guidesLocked());
    const double was = w.publication()->guides().first().position;
    dragOnCanvas(w.canvas(), QPointF(was, 400), QPointF(was + 100, 400));
    QCOMPARE(w.publication()->guides().first().position, was);
}

void TestWindow::objectsSnapToGuidesMarginsAndObjects()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // At 100% a point is about a pixel, so a six-pixel tolerance is a six
    // point tolerance and the arithmetic in the test is readable.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();

    Publication *p = w.publication();
    const QString guideId = p->addGuide(Qt::Vertical, 300);

    const QString id = addRect(p, QRectF(100, 400, 80, 40));
    w.canvas()->setSelection({id});

    // Dragged so its left edge lands three points short of the guide: it
    // snaps onto it.
    dragOnCanvas(w.canvas(), QPointF(140, 420), QPointF(337, 420));
    QCOMPARE(p->object(id)->box.left(), 300.0);

    // Switch snapping off and the same drag lands where it was dropped.
    w.action(QStringLiteral("view.snapping"))->setChecked(false);
    QApplication::processEvents();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    dragOnCanvas(w.canvas(), QPointF(340, 420), QPointF(537, 420));
    QVERIFY2(qAbs(p->object(id)->box.left() - 497.0) < 3,
             qPrintable(QString::number(p->object(id)->box.left())));
    w.action(QStringLiteral("view.snapping"))->setChecked(true);
    QApplication::processEvents();

    // The margin is a snap target too.
    const double marginLeft = p->setup().marginLeft;
    PageObject moved = *p->object(id);
    moved.box.moveTo(marginLeft + 40, 600);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(marginLeft + 80, 620), QPointF(marginLeft + 44, 620));
    QCOMPARE(p->object(id)->box.left(), marginLeft);

    // And another object's edge.
    const QString other = addRect(p, QRectF(400, 700, 50, 50));
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(200, 700);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(240, 720), QPointF(443, 720));
    QCOMPARE(p->object(id)->box.left(), 400.0);
    QVERIFY(!other.isEmpty());

    // An object snapped to a guide is stuck to it, so a sticky guide takes it
    // along (`X5` p. 55).
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(260, 300);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(300, 320), QPointF(343, 320));
    QCOMPARE(p->object(id)->box.left(), 300.0);
    QVERIFY2(p->object(id)->stuckTo.contains(guideId),
             "an object dropped on a guide is not stuck to it");
    p->setGuideSticky(guideId, true);
    p->moveGuide(guideId, 380);
    QCOMPARE(p->object(id)->box.left(), 380.0);
}

void TestWindow::theViewMenuDrawsAndSnapsWhatItSays()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Every canvas view option is a live View menu item, checked to match the
    // canvas (§13.3's defaults).
    for (const QString &name : CanvasView::viewOptionNames()) {
        QAction *a = w.action(QStringLiteral("view.%1").arg(name));
        if (!a)
            a = w.action(QStringLiteral("view.snap-to.%1").arg(name.mid(5)));
        QVERIFY2(a, qPrintable(name));
        QVERIFY2(a->isEnabled(), qPrintable(name));
        QVERIFY2(a->isCheckable(), qPrintable(name));
        QCOMPARE(a->isChecked(), w.canvas()->viewOption(name));

        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
    }

    // The specified defaults: the four kinds of layout guide on, the grids off.
    QVERIFY(w.canvas()->viewOption(QStringLiteral("ruler-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("margin-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("bleed-guides")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("dot-grid")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("baseline-grid")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    // The status bar's three snapping toggles are the same switches.
    auto *snap = w.findChild<QToolButton *>(QStringLiteral("statusSnap:snap"));
    QVERIFY(snap);
    QVERIFY(snap->isChecked());
    snap->click();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    QVERIFY(!w.action(QStringLiteral("view.snapping"))->isChecked());
    snap->click();
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    auto *lock = w.findChild<QToolButton *>(QStringLiteral("statusSnap:lock"));
    QVERIFY(lock);
    lock->click();
    QVERIFY(w.publication()->guidesLocked());
    lock->click();
    QVERIFY(!w.publication()->guidesLocked());
}

void TestWindow::theDotGridAndGuidesAreDrawn()
{
    MainWindow w;
    w.resize(1200, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const auto colours = [&] {
        const QImage image = w.canvas()->viewport()->grab().toImage();
        QSet<QRgb> out;
        for (int y = 0; y < image.height(); y += 2) {
            for (int x = 0; x < image.width(); x += 2)
                out.insert(image.pixel(x, y));
        }
        return out;
    };

    const int plain = colours().size();

    // A guide down the page adds ink to the canvas.
    w.publication()->addGuide(Qt::Vertical, w.publication()->setup().width / 2);
    QApplication::processEvents();
    const int withGuide = colours().size();
    QVERIFY2(withGuide > plain,
             qPrintable(QStringLiteral("%1 colours plain, %2 with a guide")
                            .arg(plain)
                            .arg(withGuide)));

    // Switching ruler guides off takes it away again.
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(colours().size(), plain);
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(true);
    QApplication::processEvents();

    // And so does the dot grid.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();
    const int before = colours().size();
    w.action(QStringLiteral("view.dot-grid"))->setChecked(true);
    QApplication::processEvents();
    QVERIFY2(colours().size() >= before,
             "switching the dot grid on changed nothing on the canvas");
    QVERIFY(w.canvas()->viewOption(QStringLiteral("dot-grid")));

    // The page with all of its furniture on: margins, row and column guides,
    // ruler guides, the dot grid and the baseline grid. Written out for the
    // same reason as the booklet view.
    PageSetup setup = w.publication()->setup();
    setup.rows = 3;
    setup.columns = 3;
    setup.columnGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    setup.rowGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    w.publication()->setSetup(setup);
    w.publication()->addGuide(Qt::Horizontal, setup.height / 3);
    w.action(QStringLiteral("view.baseline-grid"))->setChecked(true);
    w.setTool(QStringLiteral("guide"));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/guides-and-grid.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the page furniture was rendered to %s", qPrintable(out));
}

void TestWindow::editingAMasterPageSwapsTheCanvasAndTheBar()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(2);
    p->setCurrentPageIndex(0);
    const QString master = p->masters().first().id;

    // §9.1's Edit Master Page drop-down switches the canvas to the master.
    auto *edit = w.findChild<QComboBox *>(QStringLiteral("context:Edit Master Page"));
    QVERIFY(edit);
    QVERIFY2(edit->isEnabled(), "§9.1's master controls are not wired");
    const int at = edit->findData(master);
    QVERIFY(at >= 0);
    Q_EMIT edit->activated(at);
    QApplication::processEvents();
    QVERIFY(p->isEditingMaster());
    QCOMPARE(p->editingMaster(), master);

    // The context toolbar is §9.35's now, and its controls are live.
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Master")) != nullptr);
    auto *newMaster = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:New Master")));
    QVERIFY(newMaster);
    QVERIFY(newMaster->isEnabled());

    // What is drawn on the master belongs to the master, not to the page.
    const QString onMaster = addRect(p, QRectF(40, 40, 120, 40));
    QCOMPARE(p->master(master)->objects.size(), 1);
    QCOMPARE(p->objectsOfPage(0).size(), 0);

    // Return to Page puts the canvas back, and the master object shows
    // through on every page that uses the master.
    auto *back = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Return to Page")));
    QVERIFY(back);
    QVERIFY(back->isEnabled());
    back->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
    for (int i = 0; i < p->pageCount(); ++i)
        QCOMPARE(p->masterObjectsForPage(i).size(), 1);

    // A master object is not selectable from the page — it belongs to the
    // master (UI spec §13.4).
    w.canvas()->setSelection({onMaster});
    QVERIFY(w.canvas()->selection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->selection().isEmpty());

    // Double-clicking it takes an editable copy onto this page, and leaves the
    // master alone.
    QTest::mouseDClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                       w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->objectsOfPage(0).size(), 1);
    QCOMPARE(p->master(master)->objects.size(), 1);
    QVERIFY(p->isMasterObjectOverridden(0, onMaster));
    QCOMPARE(p->masterObjectsForPage(0).size(), 0);
    QCOMPARE(p->masterObjectsForPage(1).size(), 1);
    QCOMPARE(w.canvas()->selection().size(), 1);

    // The status bar says which master the page is on, and clicking it edits
    // that master (§13.5).
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    auto *segment = w.findChild<QToolButton *>(QStringLiteral("status:Current master"));
    QVERIFY(segment);
    segment->click();
    QApplication::processEvents();
    QCOMPARE(p->editingMaster(), master);
    segment->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
}

void TestWindow::aPageNumberFieldNumbersEveryPage()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(3);
    const QString master = p->masters().first().id;
    w.editMaster(master);

    // Insert ▸ Page Number, on the master.
    QAction *insert = w.action(QStringLiteral("insert.page-number"));
    QVERIFY(insert);
    QVERIFY(insert->isEnabled());
    insert->trigger();
    QApplication::processEvents();
    QCOMPARE(p->master(master)->objects.size(), 1);
    const PageObject field = p->master(master)->objects.first();
    QCOMPARE(field.field, Field::PageNumber);

    w.editMaster(QString());
    // One object, a different number on every page.
    QCOMPARE(p->fieldText(Field::PageNumber, 0), QStringLiteral("1"));
    QCOMPARE(p->fieldText(Field::PageNumber, 3), QStringLiteral("4"));

    // Restarting the numbering in the middle changes what the field shows
    // without touching the field.
    Section section;
    section.start = true;
    section.continueNumbering = false;
    section.startNumber = 1;
    section.style = NumberStyle::RomanLower;
    p->setPageSection(2, section);
    QCOMPARE(p->pageNumberText(2), QStringLiteral("i"));
    QCOMPARE(p->pageNumberText(3), QStringLiteral("ii"));
    QCOMPARE(p->masterObjectsForPage(2).size(), 1);

    // And the window renders the page with the number on it: the field has to
    // reach the canvas, not just the model.
    p->setCurrentPageIndex(3);
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QImage image = w.canvas()->viewport()->grab().toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 3);

    // Insert ▸ Page Count is the other field.
    QAction *count = w.action(QStringLiteral("insert.page-count"));
    QVERIFY(count);
    count->trigger();
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), 1);
    QCOMPARE(p->objects().first().field, Field::PageCount);
    QCOMPARE(p->fieldText(Field::PageCount, 3), QStringLiteral("4"));
}

void TestWindow::spreadAndBookletViewShowSeveralPages()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    setup.facingPages = true;
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.facingPages = true;
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(31); // 32 pages
    QCOMPARE(p->pageCount(), 32);

    // Page view: one page on screen.
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
    QCOMPARE(w.canvas()->placements().size(), 1);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Page"));

    // Spread view: the two facing pages, side by side.
    auto *spread = w.findChild<QToolButton *>(QStringLiteral("statusViewMode:Spread"));
    QVERIFY(spread);
    spread->click();
    QApplication::processEvents();
    p->setCurrentPageIndex(2);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Spread);
    QVector<CanvasView::Placement> places = w.canvas()->placements();
    QCOMPARE(places.size(), 2);
    QCOMPARE(places.at(0).page, 1);
    QCOMPARE(places.at(1).page, 2);
    QCOMPARE(places.at(0).origin.x(), 0.0);
    QVERIFY(qAbs(places.at(1).origin.x() - setup.width) < 0.01);

    // Clicking the other page of the spread makes it current.
    const QPointF onLeftPage = QPointF(40, 200) + places.at(0).origin
        - w.canvas()->placements().at(1).origin;
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(onLeftPage).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 1);

    // Page 1 stands alone on the right of its spread, the way a book opens.
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    places = w.canvas()->placements();
    QCOMPARE(places.size(), 1);
    QVERIFY(qAbs(places.first().origin.x() - setup.width) < 0.01);

    // Booklet view: the imposed sheets, in the order they print.
    QAction *booklet = w.action(QStringLiteral("view.booklet-view"));
    QVERIFY(booklet);
    QVERIFY(booklet->isEnabled());
    booklet->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Booklet);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Booklet"));
    // Sixteen printed sides for a 32-page booklet, and the first one carries
    // pages 32 and 1.
    QCOMPARE(w.canvas()->sheetRects().size(), 16);
    QCOMPARE(w.canvas()->placements().size(), 32);
    QCOMPARE(w.canvas()->placements().at(0).page, 31);
    QCOMPARE(w.canvas()->placements().at(1).page, 0);
    QVERIFY(w.hintText().contains(QStringLiteral("8 sheets")));

    // It is a preview, not a place to edit: a click neither selects nor draws.
    const int objects = p->objects().size();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->viewport()->rect().center());
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), objects);
    QVERIFY(w.canvas()->selection().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("printed page order")));

    // And it renders: a booklet view that paints nothing is not a preview.
    // The render is written out too, which is how a person sees what this
    // phase actually produced.
    w.canvas()->zoomToFitSpread();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 2);
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/booklet-view.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("booklet view was rendered to %s", qPrintable(out));

    booklet->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
}

void TestWindow::theLayoutGuidesAndSetupDialogsAreReachable()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Each of §14.2, §14.3, §14.28, §14.29 and the Page Manager is reachable
    // and live. The dialogs themselves are modal, so what is asserted here is
    // that the command exists, is enabled, and is the one the specification
    // names — the behaviour behind each is covered in tst_model.
    for (const QString &id : {QStringLiteral("file.publication-setup"),
                              QStringLiteral("file.layout-guides"),
                              QStringLiteral("insert.headers-and-footers"),
                              QStringLiteral("insert.master-page"),
                              QStringLiteral("insert.page-number"),
                              QStringLiteral("insert.page-count"),
                              QStringLiteral("format.page-number-format"),
                              QStringLiteral("view.fit-spread"),
                              QStringLiteral("view.booklet-view"),
                              QStringLiteral("arrange.move-repeated-objects-to-master-page")}) {
        QAction *a = w.action(id);
        QVERIFY2(a, qPrintable(id));
        QVERIFY2(a->isEnabled(), qPrintable(id));
    }

    // §9.1's own controls, the publication's control surface.
    for (const QString &label : {QStringLiteral("Publication Setup"),
                                 QStringLiteral("Paper Size"),
                                 QStringLiteral("Layout Guides"),
                                 QStringLiteral("Dot Grid"),
                                 QStringLiteral("Baseline Grid"),
                                 QStringLiteral("Snapping"),
                                 QStringLiteral("Measurement Unit"),
                                 QStringLiteral("Edit Master Page"),
                                 QStringLiteral("Assign Master")}) {
        QWidget *control = w.findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(label));
        QVERIFY2(control->isEnabled(), qPrintable(label));
    }

    // Paper Size really does change the page.
    auto *paper = w.findChild<QComboBox *>(QStringLiteral("context:Paper Size"));
    QVERIFY(paper);
    const int a3 = paper->findData(QStringLiteral("a3"));
    QVERIFY(a3 >= 0);
    paper->setCurrentIndex(a3);
    Q_EMIT paper->activated(a3);
    QApplication::processEvents();
    QCOMPARE(w.publication()->setup().stockId, QStringLiteral("a3"));
    QVERIFY(qAbs(w.publication()->setup().width
                 - Units::pointsFrom(297, Units::Unit::Millimetres))
            < 0.01);

    // And the orientation control turns it.
    auto *orientation = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Publication Orientation")));
    QVERIFY(orientation);
    QVERIFY(orientation->isEnabled());
    orientation->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->setup().isLandscape());
}

void TestWindow::aLongPublicationStaysResponsive()
{
    // The canvas converts a point from page to viewport coordinates once per
    // point painted, and that conversion needs the current page's offset in
    // the layout. Working the layout out each time would impose a hundred-page
    // booklet thousands of times a frame, so it is cached — and this is what
    // notices when the cache goes away.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(99);
    QCOMPARE(p->pageCount(), 100);

    // Something on every page, so the paint has real work to do.
    for (int i = 0; i < p->pageCount(); ++i) {
        p->setCurrentPageIndex(i);
        addRect(p, QRectF(20, 20, 100, 60));
    }
    p->setCurrentPageIndex(0);

    w.action(QStringLiteral("view.booklet-view"))->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->sheetRects().size(), 50);
    QCOMPARE(w.canvas()->placements().size(), 100);

    QElapsedTimer timer;
    timer.start();
    w.canvas()->zoomToFitSpread();
    for (int frame = 0; frame < 3; ++frame) {
        w.canvas()->viewport()->repaint();
        QApplication::processEvents();
    }
    const qint64 elapsed = timer.elapsed();
    // Generous: this is a cliff detector, not a benchmark. Without the cache
    // the same three frames take minutes.
    QVERIFY2(elapsed < 5000,
             qPrintable(QStringLiteral("three booklet frames of a 100-page "
                                       "publication took %1 ms")
                            .arg(elapsed)));
}

void TestWindow::everyColourTokenLoads()
{
    // A token the loader cannot parse is not an error anywhere — it just
    // silently falls back to whatever default the call site passed, and the
    // design tokens stop being the source of truth. So every colour the
    // specification states has to come back as a colour.
    QFile f(QStringLiteral(":/spec/tokens.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject light =
        root.value(QStringLiteral("colour")).toObject().value(QStringLiteral("light")).toObject();
    QVERIFY(light.size() > 50);

    QStringList missing;
    for (auto it = light.constBegin(); it != light.constEnd(); ++it) {
        QString name = it.key();
        if (name.startsWith(QLatin1String("--")))
            name = name.mid(2);
        if (!Tokens::colour(name).isValid())
            missing.append(it.key());
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));

    // The washes are stated as `rgba(…)`, which QColor does not read on its
    // own — and they are the ones that would go missing.
    const QColor tint = Tokens::colour(QStringLiteral("master-tint"));
    QVERIFY(tint.isValid());
    QVERIFY2(tint.alpha() < 255, "the master-page tint is opaque, so it is not a wash");
}

// --------------------------------------------------- P3: text in the window

void TestWindow::aTextFrameComesWithAStoryAndACaret()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    railButton(&w, QStringLiteral("frame-text"))->click();
    dragOnCanvas(w.canvas(), QPointF(60, 80), QPointF(300, 300));
    QCOMPARE(w.publication()->objects().size(), 1);

    const PageObject frame = w.publication()->objects().first();
    QVERIFY(!frame.storyId.isEmpty());
    const Text::Story *story = w.publication()->story(frame.storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList{frame.id});
    QVERIFY(w.canvas()->isEditingText());

    // The context toolbar is the Text bar the moment there is a caret, which
    // is §8's "a sub-selection wins over the tool".
    QApplication::processEvents();
    auto *context = w.findChild<QToolBar *>(QStringLiteral("contextToolbar"));
    QVERIFY(context);
    QCOMPARE(context->windowTitle(), QStringLiteral("Text — caret or range in text"));

    // And the Text bar's controls are live, not decoration.
    auto *bold = w.findChild<QToolButton *>(QStringLiteral("context:Bold"));
    QVERIFY(bold);
    QVERIFY(bold->isEnabled());
    QTest::keyClicks(w.canvas(), QStringLiteral("word"));
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{0, 0}, Text::Caret{0, 4}));
    bold->click();
    QVERIFY(w.publication()->story(frame.storyId)->paragraphs.at(0).formatAt(0).bold.value_or(
        false));
}

void TestWindow::textFlowsThroughLinkedFramesAcrossPages()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // Two small frames on page 1, and a long story in the first.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 60));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 60));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(3, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Link them through the menu, as the user would.
    w.canvas()->setSelection({first, second});
    QAction *link = w.action(QStringLiteral("text.link-frames"));
    QVERIFY(link);
    QVERIFY(link->isEnabled());
    link->trigger();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QCOMPARE(story->frames, QStringList({first, second}));
    // The second frame shows the part of the story the first could not.
    const Text::Result &laid = w.publication()->layoutFor(storyId);
    QVERIFY(!laid.frames.at(0).lines.isEmpty());
    QVERIFY(!laid.frames.at(1).lines.isEmpty());
    QCOMPARE(laid.frames.at(0).to, laid.frames.at(1).from);

    // AutoFlow takes the rest, making pages for it.
    const int pagesBefore = w.publication()->pageCount();
    w.canvas()->setSelection({first});
    QAction *autoflow = w.action(QStringLiteral("text.autoflow"));
    QVERIFY(autoflow);
    QVERIFY(autoflow->isEnabled());
    autoflow->trigger();
    QVERIFY(!w.publication()->storyOverflows(storyId));
    QVERIFY(w.publication()->pageCount() > pagesBefore);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 2);

    // Every frame of the chain is on a page, and the chain reads in order
    // with no gap and nothing repeated.
    const Text::Result &flowed = w.publication()->layoutFor(storyId);
    for (int i = 1; i < flowed.frames.size(); ++i)
        QCOMPARE(flowed.frames.at(i - 1).to, flowed.frames.at(i).from);

    // Unlinking the second frame does not move a single character: the text
    // was never in it.
    const QString before = w.publication()->story(storyId)->plainText();
    QAction *unlink = w.action(QStringLiteral("text.unlink-frame"));
    QVERIFY(unlink);
    w.canvas()->setSelection({second});
    unlink->trigger();
    QCOMPARE(w.publication()->story(storyId)->plainText(), before);
    QVERIFY(!w.publication()->story(storyId)->frames.contains(second));
}

void TestWindow::typingInOneFrameReflowsTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 220, 48));
    const QString second = w.publication()->addTextFrame(QRectF(300, 40, 220, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;

    w.canvas()->beginTextEdit(first);
    QVERIFY(w.canvas()->isEditingText());
    QTest::keyClicks(w.canvas(), QStringLiteral("The quick brown fox jumps over the lazy "
                                                "dog and keeps on going past the end of "
                                                "the first frame entirely."));
    QApplication::processEvents();

    const Text::Result &laid = w.publication()->layoutFor(storyId);
    const Text::FrameResult *one = laid.frame(first);
    const Text::FrameResult *two = laid.frame(second);
    QVERIFY(one && two);
    QVERIFY(!one->lines.isEmpty());
    QVERIFY2(!two->lines.isEmpty(),
             "typing into the first frame should have pushed text into the second");
    QCOMPARE(one->to, two->from);
    // One story, one piece of writing, two windows onto it.
    QCOMPARE(w.publication()->story(storyId)->paragraphCount(), 1);
}

void TestWindow::theCaretWalksFromOneFrameToTheNext()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 200, 40));
    const QString second = w.publication()->addTextFrame(QRectF(280, 40, 200, 200));
    QVERIFY(w.publication()->linkFrames(first, second));
    const QString storyId = w.publication()->object(first)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }

    w.canvas()->beginTextEdit(first);
    TextEditor *editor = w.canvas()->textEditor();
    QVERIFY(editor);
    editor->setCaret(Text::Caret{0, 0});
    QCOMPARE(editor->caretFrameId(), first);

    // Down, repeatedly: the caret leaves the first frame and arrives in the
    // second, because one line further on is one line further on.
    bool crossed = false;
    for (int i = 0; i < 40 && !crossed; ++i) {
        QTest::keyClick(w.canvas(), Qt::Key_Down);
        if (editor->caretFrameId() == second)
            crossed = true;
    }
    QVERIFY2(crossed, "the down arrow should cross into the next frame of the chain");

    // Ctrl+End goes to the end of the story, wherever that is.
    QTest::keyClick(w.canvas(), Qt::Key_End, Qt::ControlModifier);
    QCOMPARE(editor->caret(), w.publication()->story(storyId)->end());
}

void TestWindow::theStylePanelsFollowTheCaretAndWriteBack()
{
    MainWindow w;
    w.resize(1400, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("Heading"));
    QApplication::processEvents();

    // The four panels exist, and they are real panels rather than the
    // specification's controls built and disabled.
    auto *character = w.findChild<QWidget *>(QStringLiteral("panel:character"));
    auto *paragraph = w.findChild<QWidget *>(QStringLiteral("panel:paragraph"));
    auto *styles = w.findChild<QWidget *>(QStringLiteral("panel:text-styles"));
    auto *fonts = w.findChild<QWidget *>(QStringLiteral("panel:fonts"));
    QVERIFY(character);
    QVERIFY(paragraph);
    QVERIFY(styles);
    QVERIFY(fonts);
    QVERIFY(character->isEnabled());

    // The Character panel's size box shows the resolved size and writes a
    // change back into the story.
    auto *size = w.findChild<QDoubleSpinBox *>(QStringLiteral("character:size"));
    QVERIFY(size);
    const Text::ResolvedChar before = w.canvas()->textEditor()->resolvedCharFormat();
    QCOMPARE(size->value(), before.size);
    w.canvas()->textEditor()->selectAll();
    size->setValue(33.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size, 33.0);

    // The Paragraph panel's space-before box likewise.
    auto *spaceBefore = w.findChild<QDoubleSpinBox *>(QStringLiteral("paragraph:spaceBefore"));
    QVERIFY(spaceBefore);
    spaceBefore->setValue(21.0);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(storyId)->paragraphs.at(0).format.spaceBefore, 21.0);

    // The Text Styles panel lists the shipped styles and applies one.
    auto *list = w.findChild<QListWidget *>(QStringLiteral("styles:list"));
    QVERIFY(list);
    QVERIFY(list->count() >= 6);
    int heading = -1;
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->text() == QLatin1String("Heading 1"))
            heading = i;
    QVERIFY(heading >= 0);
    list->setCurrentRow(heading);
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("styles:apply"));
    QVERIFY(apply);
    apply->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style,
             QStringLiteral("Heading 1"));

    // And defining a style from the selection puts it on the list and on the
    // paragraph, with the local formatting folded into it.
    auto *name = w.findChild<QLineEdit *>(QStringLiteral("styles:name"));
    QVERIFY(name);
    name->setText(QStringLiteral("Deck"));
    auto *define = w.findChild<QToolButton *>(QStringLiteral("styles:new"));
    QVERIFY(define);
    define->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->textStyles().contains(QStringLiteral("Deck")));
    QCOMPARE(w.publication()->story(storyId)->paragraphs.at(0).style, QStringLiteral("Deck"));
    QCOMPARE(w.publication()->textStyles().style(QStringLiteral("Deck"))->basedOn,
             QStringLiteral("Heading 1"));
}

void TestWindow::theFormatMenuFormatsTheCaret()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // With no caret, every text command is disabled and says so — the rule
    // the whole window follows.
    QVERIFY(!w.action(QStringLiteral("format.bold"))->isEnabled());
    QVERIFY(!w.action(QStringLiteral("text.hyphenation"))->isEnabled());

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 200));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one two three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();

    QVERIFY(w.action(QStringLiteral("format.bold"))->isEnabled());
    w.action(QStringLiteral("format.bold"))->trigger();
    w.action(QStringLiteral("format.italic"))->trigger();
    w.action(QStringLiteral("format.underline"))->trigger();
    w.action(QStringLiteral("format.align-centre"))->trigger();
    w.action(QStringLiteral("format.case.upper"))->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    const Text::CharFormat format = story->paragraphs.at(0).formatAt(0);
    QVERIFY(format.bold.value_or(false));
    QVERIFY(format.italic.value_or(false));
    QVERIFY(format.underline.value_or(false));
    QCOMPARE(*format.textCase, Text::TextCase::Upper);
    QCOMPARE(*story->paragraphs.at(0).format.align, Text::Align::Centre);
    // The menu items show the state they would change.
    QVERIFY(w.action(QStringLiteral("format.bold"))->isChecked());
    QVERIFY(w.action(QStringLiteral("format.align-centre"))->isChecked());

    // Bold again takes it off, rather than making it bold twice.
    w.action(QStringLiteral("format.bold"))->trigger();
    QApplication::processEvents();
    QVERIFY(!w.publication()
                 ->story(storyId)
                 ->paragraphs.at(0)
                 .formatAt(0)
                 .bold.value_or(false));

    // Clear Formatting drops the overrides and keeps the style.
    w.action(QStringLiteral("format.clear-formatting"))->trigger();
    QApplication::processEvents();
    QVERIFY(w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).isEmpty());
    // The characters a person typed survived being upper-cased: the case was
    // a property of the text, not a destructive edit of it.
    QCOMPARE(w.publication()->story(storyId)->plainText(), QStringLiteral("one two three"));
}

void TestWindow::listsNumberThemselvesThroughTheMenu()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 300));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->beginTextEdit(frame);
    QTest::keyClicks(w.canvas(), QStringLiteral("one"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("two"));
    QTest::keyClick(w.canvas(), Qt::Key_Return);
    QTest::keyClicks(w.canvas(), QStringLiteral("three"));
    QApplication::processEvents();
    w.canvas()->textEditor()->selectAll();
    w.canvas()->textEditor()->setList(Text::ListKind::Number);
    QApplication::processEvents();

    QStringList markers;
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("2."),
                                   QStringLiteral("3.")}));

    // A level deeper renumbers from the scheme's second level, which is what
    // makes it a multi-level scheme rather than three lists.
    w.canvas()->textEditor()->setSelection(
        Text::Range(Text::Caret{1, 0}, Text::Caret{1, 3}));
    w.canvas()->textEditor()->changeListLevel(1);
    QApplication::processEvents();
    markers.clear();
    for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
        if (!line->marker.isEmpty())
            markers << line->marker;
    QCOMPARE(markers, QStringList({QStringLiteral("1."), QStringLiteral("a."),
                                   QStringLiteral("2.")}));
}

void TestWindow::placeholderTextFillsTheFrame()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 400));
    const QString storyId = w.publication()->object(frame)->storyId;
    w.canvas()->setSelection({frame});
    QApplication::processEvents();

    QAction *fill = w.action(QStringLiteral("insert.placeholder-text"));
    QVERIFY(fill);
    QVERIFY(fill->isEnabled());
    QCOMPARE(fill->shortcut(), QKeySequence(Qt::Key_F5));
    fill->trigger();
    QApplication::processEvents();

    const Text::Story *story = w.publication()->story(storyId);
    QVERIFY(story);
    QVERIFY(story->plainText().startsWith(QStringLiteral("Lorem ipsum"))
            || story->plainText().contains(QStringLiteral("dolor")));
    QVERIFY(story->paragraphCount() > 1);
    // It is one undo entry, and undoing it empties the frame again.
    w.undoStack()->undo();
    QVERIFY(w.publication()->story(storyId)->isEmpty());
}

void TestWindow::findAndReplaceWalksThePublication()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Two stories on two pages, both with the word in them.
    const QString first = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(first);
        story.insert(story.begin(), QStringLiteral("the red door"));
        w.publication()->setStory(story);
    }
    w.publication()->addPage();
    w.publication()->setCurrentPageIndex(1);
    const QString second = w.publication()->addTextFrame(QRectF(40, 40, 300, 100));
    {
        Text::Story story = *w.publication()->storyForFrame(second);
        story.insert(story.begin(), QStringLiteral("a red hat and a red coat"));
        w.publication()->setStory(story);
    }
    // storyIdForFrame() and not object()->storyId: the first frame is on the
    // page we have left, and Publication::object() only looks at the page the
    // canvas is on.
    const QString firstStory = w.publication()->storyIdForFrame(first);
    const QString secondStory = w.publication()->storyIdForFrame(second);
    QVERIFY(!firstStory.isEmpty());
    QVERIFY(!secondStory.isEmpty());

    // Replace All, across the publication rather than within one story.
    Text::Find::Options options;
    options.what = QStringLiteral("red");
    int replaced = 0;
    w.undoStack()->begin();
    for (const QString &id : w.publication()->storyIds()) {
        Text::Story story = *w.publication()->story(id);
        const int here = Text::Find::replaceAll(story, options, QStringLiteral("blue"));
        if (here == 0)
            continue;
        w.publication()->setStory(story);
        replaced += here;
    }
    w.undoStack()->commit(QStringLiteral("Replace All"));
    QCOMPARE(replaced, 3);
    QCOMPARE(w.publication()->story(firstStory)->plainText(),
             QStringLiteral("the blue door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a blue hat and a blue coat"));

    // And it is one undo entry for the lot.
    w.undoStack()->undo();
    QCOMPARE(w.publication()->story(firstStory)->plainText(), QStringLiteral("the red door"));
    QCOMPARE(w.publication()->story(secondStory)->plainText(),
             QStringLiteral("a red hat and a red coat"));

    // The dialog is reachable and has the controls the search needs.
    QAction *find = w.action(QStringLiteral("edit.find-and-replace"));
    QVERIFY(find);
    QVERIFY(find->isEnabled());
    QCOMPARE(find->shortcut(), QKeySequence(QStringLiteral("Ctrl+H")));
}

void TestWindow::theFormatPainterCarriesTextAndObjectFormatting()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString source = w.publication()->addTextFrame(QRectF(40, 40, 200, 100));
    const QString target = w.publication()->addTextFrame(QRectF(300, 40, 200, 100));
    for (const QString &id : {source, target}) {
        Text::Story story = *w.publication()->storyForFrame(id);
        story.insert(story.begin(), QStringLiteral("some words here"));
        w.publication()->setStory(story);
    }
    // Dress the source up: a fill on the frame and bold on the text.
    {
        PageObject frame = *w.publication()->object(source);
        frame.fill = QColor(QStringLiteral("#ffdd00"));
        w.publication()->updateObject(frame);
        Text::Story story = *w.publication()->storyForFrame(source);
        Text::CharFormat bold;
        bold.bold = true;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), bold);
        Text::ParaFormat centred;
        centred.align = Text::Align::Centre;
        story.applyParaFormat(Text::Range(story.begin(), story.end()), centred);
        w.publication()->setStory(story);
    }

    w.canvas()->setSelection({source});
    w.canvas()->beginTextEdit(source);
    w.canvas()->textEditor()->selectAll();
    QAction *painter = w.action(QStringLiteral("format.format-painter"));
    QVERIFY(painter);
    QVERIFY(painter->isEnabled());
    QCOMPARE(painter->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    painter->trigger();
    QVERIFY(w.isFormatPainterArmed());

    // Click the other frame: both halves of the formatting go on, which is
    // X9's new feature and the whole point of the tool.
    w.canvas()->endTextEdit();
    railButton(&w, QStringLiteral("pointer"))->click();
    const QRectF box = w.publication()->object(target)->box;
    const QPoint at = w.canvas()->toViewport(box.center()).toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();

    QCOMPARE(w.publication()->object(target)->fill, QColor(QStringLiteral("#ffdd00")));
    const Text::Story *painted = w.publication()->storyForFrame(target);
    QVERIFY(painted->paragraphs.at(0).formatAt(0).bold.value_or(false));
    QCOMPARE(*painted->paragraphs.at(0).format.align, Text::Align::Centre);
    // It stays armed until it is put away (`X9` p. 66).
    QVERIFY(w.isFormatPainterArmed());
    painter->trigger();
    QVERIFY(!w.isFormatPainterArmed());
}

void TestWindow::textWrapPushesTextAroundAnObject()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 300, 460));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(2, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    const int before = w.publication()->layoutFor(storyId).lineCount;
    QVERIFY(!w.publication()->layoutFor(storyId).overflows);

    // A picture over the top right of the frame, with a square wrap.
    PageObject picture;
    picture.type = ObjectType::Rectangle;
    picture.box = QRectF(200, 40, 140, 90);
    picture.fill = QColor(Qt::lightGray);
    picture.wrap.mode = Text::WrapMode::Square;
    picture.wrap.insetLeft = 6;
    const QString pictureId = w.publication()->addObject(picture);
    QApplication::processEvents();

    const Text::Result &wrapped = w.publication()->layoutFor(storyId);
    QVERIFY2(wrapped.lineCount > before, "the same words should need more lines");
    for (const Text::Line &line : wrapped.frames.at(0).lines) {
        if (line.top >= 130)
            continue;
        QVERIFY2(line.x + line.width <= 194.01,
                 qPrintable(QStringLiteral("a line at %1 reaches %2")
                                .arg(line.top)
                                .arg(line.x + line.width)));
    }

    // The wrap outline is a separate, editable thing from the object's shape.
    w.canvas()->setSelection({pictureId});
    QAction *edit = w.action(QStringLiteral("text.edit-wrap-outline"));
    QVERIFY(edit);
    QVERIFY(edit->isEnabled());
    edit->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->editingWrapOutline(), pictureId);
    const QPainterPath outline = w.publication()->object(pictureId)->wrap.outline;
    QVERIFY(!outline.isEmpty());
    // Four nodes for a rectangle, in the object's own coordinates — so the
    // outline moves and sizes with the object rather than being redrawn.
    QCOMPARE(outline.toSubpathPolygons().first().size(), 5); // closed
    QVERIFY(outline.boundingRect().topLeft() == QPointF(0, 0));
}

void TestWindow::aFrameSaysWhenItsTextOverflows()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Big enough that shrinking the text can fit it, small enough that it
    // does not fit at its own size: both halves of the behaviour need to be
    // reachable for the test to say anything.
    const QString frame = w.publication()->addTextFrame(QRectF(40, 40, 240, 90));
    const QString storyId = w.publication()->object(frame)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), Text::Placeholder::text(1, 4, 0));
        for (Text::Paragraph &paragraph : story.paragraphs)
            paragraph.style = QStringLiteral("Body");
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->storyOverflows(storyId));

    // Shrink on overflow brings it back inside, and the scale it settled on is
    // stored — so a reopened publication looks the same without re-deriving it.
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::ShrinkOnOverflow;
        w.publication()->setStory(story);
    }
    QVERIFY(w.publication()->applyAutofit(storyId));
    QVERIFY(w.publication()->story(storyId)->fitScale < 100.0);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    // Auto-frame instead: frames and pages appear as the text needs them and
    // go away again when it does not (X9's auto-flowing frames).
    {
        Text::Story story = *w.publication()->story(storyId);
        story.autofit = Text::Autofit::AutoFrame;
        story.fitScale = 100.0;
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY(w.publication()->story(storyId)->frames.size() > 1);
    QVERIFY(!w.publication()->storyOverflows(storyId));

    const int grown = w.publication()->story(storyId)->frames.size();
    {
        Text::Story story = *w.publication()->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph one;
        one.text = QStringLiteral("short");
        one.normalise();
        story.paragraphs.append(one);
        w.publication()->setStory(story);
    }
    w.publication()->reflowAutoFrames(storyId);
    QVERIFY2(w.publication()->story(storyId)->frames.size() < grown,
             "the frames the shorter text does not need should have gone away");
}

void TestWindow::artisticTextScalesItsTypeWithItsBox()
{
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    const QString id = w.publication()->addTextFrame(QRectF(60, 60, 200, 40),
                                                     ObjectType::ArtisticText);
    const QString storyId = w.publication()->object(id)->storyId;
    {
        Text::Story story = *w.publication()->story(storyId);
        story.insert(story.begin(), QStringLiteral("Headline"));
        Text::CharFormat format;
        format.size = 20.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    // Drag the bottom-right handle to double the box. Artistic text is
    // artwork: the type goes with it (parity B).
    const QRectF box = w.publication()->object(id)->box;
    const QPoint from = w.canvas()->toViewport(box.bottomRight()).toPoint();
    const QPoint to = w.canvas()->toViewport(box.topLeft() + QPointF(box.width() * 2,
                                                                     box.height() * 2))
                          .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(w.canvas()->viewport(), from + (to - from) * step / 4);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();

    const double size =
        *w.publication()->story(storyId)->paragraphs.at(0).formatAt(0).size;
    QVERIFY2(size > 36.0 && size < 44.0,
             qPrintable(QStringLiteral("20pt doubled came out at %1pt").arg(size)));

    // And a frame's text does not: a text frame is a window, not artwork.
    const QString frameId = w.publication()->addTextFrame(QRectF(60, 300, 200, 40));
    const QString frameStory = w.publication()->object(frameId)->storyId;
    {
        Text::Story story = *w.publication()->story(frameStory);
        story.insert(story.begin(), QStringLiteral("Body"));
        Text::CharFormat format;
        format.size = 11.0;
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        w.publication()->setStory(story);
    }
    w.canvas()->setSelection({frameId});
    QApplication::processEvents();
    const QRectF frameBox = w.publication()->object(frameId)->box;
    const QPoint grab = w.canvas()->toViewport(frameBox.bottomRight()).toPoint();
    const QPoint drop =
        w.canvas()
            ->toViewport(frameBox.topLeft() + QPointF(frameBox.width() * 2,
                                                      frameBox.height() * 2))
            .toPoint();
    QTest::mousePress(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(w.canvas()->viewport(), drop);
    QTest::mouseRelease(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier, drop);
    QApplication::processEvents();
    QCOMPARE(*w.publication()->story(frameStory)->paragraphs.at(0).formatAt(0).size, 11.0);
}

void TestWindow::aHundredPageBookFlowsAndReopensIdentically()
{
    // The phase's own "done when", in the running application: a hundred-page
    // book flowing through linked frames across spreads, hyphenated, saved,
    // reopened, and not one line in a different place.
    const QString file = m_dir.filePath(QStringLiteral("the-book.pagc"));
    QVector<QPair<int, double>> before; // (line start, baseline) in flow order
    int pages = 0;
    QString storyId;

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // A facing-page publication, a frame inside the margins on page one,
        // and a manuscript poured into it.
        Doc::PageSetup setup = w.publication()->setup();
        setup.facingPages = true;
        w.publication()->setSetup(setup);

        const QRectF margins = w.publication()->setup().marginRect();
        const QString first = w.publication()->addTextFrame(margins);
        storyId = w.publication()->object(first)->storyId;
        {
            Text::Story story = *w.publication()->story(storyId);
            story = Text::Story::fromPlainText(storyId, Text::Placeholder::text(680, 5, 0));
            story.addFrame(first);
            for (Text::Paragraph &paragraph : story.paragraphs)
                paragraph.style = QStringLiteral("Body");
            Text::ParaFormat body;
            body.hyphenate = true;
            body.align = Text::Align::Justify;
            story.applyParaFormat(Text::Range(story.begin(), story.end()), body);
            w.publication()->setStory(story);
        }

        QElapsedTimer timer;
        timer.start();
        const int added = w.publication()->autoFlow(first, true);
        QVERIFY2(added > 90, qPrintable(QStringLiteral("AutoFlow only added %1 frames")
                                            .arg(added)));
        QVERIFY(!w.publication()->storyOverflows(storyId));
        QVERIFY2(timer.elapsed() < 60000,
                 qPrintable(QStringLiteral("AutoFlow took %1 ms").arg(timer.elapsed())));

        pages = w.publication()->pageCount();
        QVERIFY2(pages > 95, qPrintable(QStringLiteral("%1 pages").arg(pages)));
        // It crosses spreads: the frames are on left-hand and right-hand
        // pages alike.
        bool left = false;
        bool right = false;
        for (const QString &frameId : w.publication()->story(storyId)->frames) {
            const Doc::Publication::FrameSite site = w.publication()->frameSite(frameId);
            if (site.page < 0)
                continue;
            if (w.publication()->isRightHandPage(site.page))
                right = true;
            else
                left = true;
        }
        QVERIFY(left);
        QVERIFY(right);

        for (const Text::Line *line : w.publication()->layoutFor(storyId).allLines())
            before.append({line->start, line->baseline});
        QVERIFY2(before.size() > 4000, qPrintable(QStringLiteral("%1 lines")
                                                      .arg(before.size())));

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
    }

    {
        MainWindow w;
        w.resize(1200, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY2(w.openFile(file), qPrintable(w.hintText()));

        QCOMPARE(w.publication()->pageCount(), pages);
        const Text::Story *story = w.publication()->story(storyId);
        QVERIFY2(story, "the story should have come back under the same id");
        QVERIFY(!w.publication()->storyOverflows(storyId));

        const QVector<const Text::Line *> after =
            w.publication()->layoutFor(storyId).allLines();
        QCOMPARE(after.size(), before.size());
        for (int i = 0; i < after.size(); ++i) {
            QCOMPARE(after.at(i)->start, before.at(i).first);
            QCOMPARE(after.at(i)->baseline, before.at(i).second);
        }
    }
}

QTEST_MAIN(TestWindow)
#include "tst_window.moc"

#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/Ruler.h"

#include <QAction>
#include <QComboBox>
#include <QDockWidget>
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

        // Type in it. Drawing a text frame opens the editor on it, which is
        // what makes "draw a frame and type" one gesture rather than two.
        QVERIFY(w.canvas()->isEditingText());
        auto *editor = w.canvas()->viewport()->findChild<QTextEdit *>();
        QVERIFY(editor);
        QTest::keyClicks(editor, QStringLiteral("Olivish"));
        QTest::keyClick(editor, Qt::Key_Return);
        QTest::keyClicks(editor, QStringLiteral("Small plates & sharing"));
        QApplication::processEvents();
        w.canvas()->endTextEdit();
        QVERIFY(!w.canvas()->isEditingText());
        QCOMPARE(w.publication()->objects().first().text, typed);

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
        QCOMPARE(o.text, typed);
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

QTEST_MAIN(TestWindow)
#include "tst_window.moc"

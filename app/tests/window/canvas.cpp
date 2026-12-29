// the canvas: fit, zoom, pan and the rulers
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include <QCryptographicHash>

// the page as the window opens on it
class CanvasFitRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePageIsCentredAndFitAtStartUp();
    void aPublicationOpensWithTheWholePageInTheWindow();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasFitRow, "canvas/CanvasFitRow", 410, 2);

void CanvasFitRow::thePageIsCentredAndFitAtStartUp()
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

void CanvasFitRow::aPublicationOpensWithTheWholePageInTheWindow()
{
    // The case above is named "at start up" but calls zoomToFitPage() before it
    // measures anything, so it pins the zoom it then checks and can say nothing
    // about the view a publication actually opens at. That is how Jan came to
    // be looking at a page opening as a strip at 36% in a wide canvas:
    // MainWindow asks for the default from its constructor, before the window
    // is shown and the layout has given the canvas a size worth measuring.
    // Nothing here touches the zoom.
    //
    // The *fit* itself has since changed under Jan's own verdict (JAN-361). The
    // first fix made the opening view fit-width, and he rejected it on sight:
    // *"Too big now — I have to zoom out to see the whole page"*. So the claim
    // asserted here is the whole page in the window, which is a stronger thing
    // to assert than a span, and it is asserted in viewport pixels rather than
    // as a zoom percentage because a percentage is only ever a proxy for it.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    QVERIFY2(vp->width() > 200,
             qPrintable(QStringLiteral("viewport is only %1 wide").arg(vp->width())));

    // Measured rather than asserted inside a helper, because QVERIFY2 expands
    // to a bare `return` and inside a lambda that would leave a failed case
    // running on.
    auto onDesk = [canvas] { return canvas->toViewport(canvas->pageRect()); };
    const double pad = 24;

    // Returns what is wrong, or nothing. A lambda full of QVERIFY2 would record
    // its failures and then return from the *lambda*, leaving a failed case
    // running on, so the judgement comes back as a string and the call site
    // asserts it.
    auto wrongWith = [&]() -> QString {
        const QRectF page = onDesk();
        const QString where = QStringLiteral("page is %1x%2 in a %3x%4 viewport")
                                  .arg(page.width())
                                  .arg(page.height())
                                  .arg(vp->width())
                                  .arg(vp->height());
        // The whole of it, both ways, and filling one of the two: a fit that
        // leaves air on every side is a zoom nobody asked for.
        if (page.height() > vp->height() + 1 || page.width() > vp->width() + 1)
            return QStringLiteral("the page is not all in the window — ") + where;
        if (qAbs(page.height() - (vp->height() - pad)) >= 2
            && qAbs(page.width() - (vp->width() - pad)) >= 2)
            return QStringLiteral("the page fills neither side of the window — ") + where;
        // And in the middle of the window rather than in a corner of it.
        if (qAbs(page.center().x() - vp->width() / 2.0) >= 2
            || qAbs(page.center().y() - vp->height() / 2.0) >= 2)
            return QStringLiteral("the page is not centred — ") + where;
        return QString();
    };

    QVERIFY2(wrongWith().isEmpty(), qPrintable(QStringLiteral("on opening: %1")
                                                   .arg(wrongWith())));

    // Neither bar is showing, because there is no more than the page to see —
    // Jan's own ask on the same card. `AsNeeded` on its own does not give him
    // this: the scrollable scene is the page plus a pasteboard margin all
    // round, so its range is never empty and a fitted page kept a bar down each
    // side. `updateScrollBars()` decides it from the page.
    QVERIFY2(!canvas->horizontalScrollBar()->isVisible()
                 && !canvas->verticalScrollBar()->isVisible(),
             "a page that fits the window still has scroll bars beside it");

    // Still fitted after a second resize, because nobody has chosen a zoom yet.
    // This is the Wayland case and not a hypothetical one: the compositor hands
    // the toplevel its real size in a pass of its own, after the layout has
    // already settled on one.
    w.resize(1500, 900);
    QApplication::processEvents();
    QVERIFY2(wrongWith().isEmpty(), qPrintable(QStringLiteral("after a resize: %1")
                                                   .arg(wrongWith())));

    // And once a person has picked a zoom, resizing the window leaves it alone
    // — the opening fit must never be able to take their view back off them.
    w.action(QStringLiteral("view.actual-size"))->trigger();
    QCOMPARE(canvas->zoom(), 1.0);
    w.resize(1320, 840);
    QApplication::processEvents();
    QCOMPARE(canvas->zoom(), 1.0);

    // Last, because it chooses a zoom: the bars come back the moment there is
    // more than the page to see. The desk stays reachable, and a bar that never
    // appeared again would be the opposite fault to the one Jan reported.
    canvas->setZoom(4.0);
    QApplication::processEvents();
    QVERIFY2(canvas->horizontalScrollBar()->isVisible()
                 && canvas->verticalScrollBar()->isVisible(),
             "a page four times the size of the window has no scroll bars");
    canvas->zoomToFitPage();
    QApplication::processEvents();
    QVERIFY(!canvas->verticalScrollBar()->isVisible());
}

// §11: the zoom commands and the Zoom tool
class CanvasZoomRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void zoomCommandsChangeTheZoom();
    void theZoomToolMarqueeZoomsToTheMarquee();
    void theWheelZoomsWithOrWithoutCtrlAndShiftScrollsAcross();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasZoomRow, "canvas/CanvasZoomRow", 420, 3);

void CanvasZoomRow::zoomCommandsChangeTheZoom()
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

void CanvasZoomRow::theZoomToolMarqueeZoomsToTheMarquee()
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

void CanvasZoomRow::theWheelZoomsWithOrWithoutCtrlAndShiftScrollsAcross()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();
    CanvasView *canvas = w.canvas();

    const QPoint at(canvas->viewport()->width() / 2, canvas->viewport()->height() / 2);
    const auto wheel = [&](int dy, Qt::KeyboardModifiers mods) {
        QWheelEvent event(QPointF(at), canvas->viewport()->mapToGlobal(at), QPoint(),
                          QPoint(0, dy), Qt::NoButton, mods, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas->viewport(), &event);
    };
    // A device that reports distance instead of rotation: the angle is empty
    // and the whole movement is in pixelDelta.
    const auto pixelWheel = [&](int dy) {
        QWheelEvent event(QPointF(at), canvas->viewport()->mapToGlobal(at), QPoint(0, dy),
                          QPoint(), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(canvas->viewport(), &event);
    };

    // The plain wheel is the zoom — JAN-336, and GRAPHICartist's mapping.
    const double hundred = canvas->zoom();
    wheel(120, Qt::NoModifier);
    QVERIFY2(canvas->zoom() > hundred, "a plain wheel up is zoom in");
    wheel(-120, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), hundred);

    // A touchpad's small deltas bank up rather than taking a stop each: eight
    // units is not a notch, and fifteen of them are.
    for (int i = 0; i < 14; ++i)
        wheel(8, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), hundred);
    wheel(8, Qt::NoModifier);
    QVERIFY2(canvas->zoom() > hundred, "120 units banked is one stop");

    // And the hi-res wheel's own shape: eight events of fifteen are worth
    // exactly the one event of 120 above, no more and no less. A single clean
    // 120 would pass whatever happened to the sub-notch path, which is why
    // Jan's wheel reached him broken.
    canvas->setZoom(1.0);
    wheel(120, Qt::NoModifier);
    const double oneNotch = canvas->zoom();
    canvas->setZoom(1.0);
    for (int i = 0; i < 8; ++i)
        wheel(15, Qt::NoModifier);
    QCOMPARE(canvas->zoom(), oneNotch);

    // A smooth-scrolling device puts the movement in pixelDelta and leaves the
    // angle empty. Reading the angle alone handed that to the scroll area, so
    // the wheel scrolled when it was asked to zoom — the fault that reads as
    // nothing happening at all.
    canvas->setZoom(1.0);
    pixelWheel(50);
    QCOMPARE(canvas->zoom(), oneNotch);
    for (int i = 0; i < 10; ++i)
        pixelWheel(-5);
    QCOMPARE(canvas->zoom(), 1.0);

    // Ctrl+wheel zooms as well — JAN-336's second answer, and GRAPHICartist's
    // JAN-360. It used to scroll down, which is the one of the three bindings
    // no other application has. The assertion that says it is not a scroll any
    // more is that the zoom moves, and the one that says Ctrl is a plain
    // no-op modifier rather than a precision step of its own is that it lands
    // on exactly the stop the bare wheel landed on.
    canvas->setZoom(1.0);
    wheel(120, Qt::ControlModifier);
    QCOMPARE(canvas->zoom(), oneNotch);
    wheel(-120, Qt::ControlModifier);
    QCOMPARE(canvas->zoom(), 1.0);

    // Shift scrolls across, and still wins when both are held: scrolling
    // across is the gesture with nowhere else to live. It needs something to
    // scroll, so the zoom goes up first.
    canvas->setZoom(4.0);
    const int down = canvas->verticalScrollBar()->value();
    const int across = canvas->horizontalScrollBar()->value();
    QVERIFY(canvas->verticalScrollBar()->maximum() > 0);
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);

    wheel(-120, Qt::ShiftModifier);
    QCOMPARE(canvas->zoom(), 4.0);
    QVERIFY2(canvas->horizontalScrollBar()->value() > across,
             "Shift and the wheel scrolls across");
    QCOMPARE(canvas->verticalScrollBar()->value(), down);

    const int across2 = canvas->horizontalScrollBar()->value();
    wheel(-120, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(canvas->zoom(), 4.0);
    QVERIFY2(canvas->horizontalScrollBar()->value() > across2,
             "Ctrl+Shift and the wheel still scrolls across");

    // Scrolling down keeps a home without the wheel: `updateScrollBars()` puts
    // a bar down the side as soon as the page is taller than the viewport, and
    // the keyboard falls through to the scroll area, which is what makes
    // giving Ctrl to the zoom cost nothing.
    const int down2 = canvas->verticalScrollBar()->value();
    QTest::keyClick(canvas, Qt::Key_PageDown);
    QVERIFY2(canvas->verticalScrollBar()->value() > down2,
             "PageDown no longer scrolls down");
}

// the Pan tool and the right-button drag
class CanvasPanRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void panningMovesTheView();
    void aRightDragPansAndARightPressAloneDoesNot();
    void aRightPressUnderTheThresholdNeverPans();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasPanRow, "canvas/CanvasPanRow", 430, 3);

void CanvasPanRow::panningMovesTheView()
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

void CanvasPanRow::aRightDragPansAndARightPressAloneDoesNot()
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

    // The Pointer, deliberately: the point of the card is that this works in
    // every tool rather than only in the one that was already a pan.
    chooseTool(&w, QStringLiteral("pointer"));
    const QPoint from(400, 300);
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    QApplication::processEvents();
    QCOMPARE(canvas->horizontalScrollBar()->value(), before);   // the press decides nothing

    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(60 * step / 4, 0));
    QApplication::processEvents();
    const int during = canvas->horizontalScrollBar()->value();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(60, 0));
    QApplication::processEvents();

    // Dragging left scrolls right: the page follows the hand, exactly as the
    // Hand tool and the middle button already did.
    QVERIFY2(during > before,
             qPrintable(QStringLiteral("a right-drag did not pan: %1 -> %2")
                            .arg(before).arg(during)));
    QCOMPARE(canvas->horizontalScrollBar()->value(), during);   // and the release held it
    // It panned by the distance dragged, from where the button went down —
    // clamped at the end of the bar, which is the bar's business and not this
    // card's. Written as a clamp rather than as `before + 60` so the case does
    // not depend on the window the compositor happened to give it.
    QCOMPARE(during, qMin(before + 60, canvas->horizontalScrollBar()->maximum()));

    // And the right button did not leave the canvas in a drag of its own: a
    // marquee would have selected whatever the 60px band crossed.
    QVERIFY2(canvas->selection().isEmpty(), "a right-drag selected something");
}

void CanvasPanRow::aRightPressUnderTheThresholdNeverPans()
{
    MainWindow w;
    w.resize(800, 600);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();

    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    chooseTool(&w, QStringLiteral("pointer"));

    // Written off Qt's own threshold rather than a hard-coded 10, because that
    // is the number the kit asks, and a platform theme is allowed to change it.
    const int thr = QApplication::startDragDistance();
    QVERIFY2(thr >= 4, "the platform's drag threshold is too small to test either side of");
    const int under = (thr - 2) / 2;            // manhattan travel of thr-2
    const QPoint from(400, 300);

    const int before = canvas->horizontalScrollBar()->value();
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 3; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(under, under) * step / 3);
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(under, under));
    QApplication::processEvents();

    QVERIFY2(canvas->horizontalScrollBar()->value() == before,
             qPrintable(QStringLiteral("a right-press that wobbled %1px (threshold %2) "
                                       "panned: %3 -> %4")
                            .arg(under * 2).arg(thr).arg(before)
                            .arg(canvas->horizontalScrollBar()->value())));
    // It was a right-click, so it opened the canvas menu (JAN-1028). Shut it:
    // an open popup holds the pointer grab and would take the next press.
    if (QMenu *menu = w.findChild<QMenu *>(QStringLiteral("canvas:contextMenu")))
        menu->close();
    QApplication::processEvents();

    // One pixel the other side of the line and it is a pan.
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 3; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(thr, thr) * step / 3);
    QApplication::processEvents();
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(thr, thr));
    QApplication::processEvents();

    QVERIFY2(canvas->horizontalScrollBar()->value() != before,
             qPrintable(QStringLiteral("a right-drag of %1px (threshold %2) did not pan")
                            .arg(thr * 2).arg(thr)));
}

// JAN-1028: the canvas's right-click menu
class CanvasContextMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aRightClickOnAnObjectSelectsItAndOffersItsCommands();
    void aRightClickInsideTheSelectionKeepsAllOfIt();
    void aRightClickOnBarePageOffersPasteAndSelectAll();
    void aRightClickOnTextOffersEditText();
    void aRightDragPansAndOpensNoMenu();
    void theMenuKeyOpensItOverTheSelection();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasContextMenuRow, "canvas/CanvasContextMenuRow", 435, 6);

namespace {

/** Press and release the right button at @a page without moving: a click. */
void rightClick(CanvasView *canvas, const QPointF &page)
{
    const QPoint at = canvas->toViewport(page).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, at);
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier, at);
    QApplication::processEvents();
}

QMenu *canvasMenu(MainWindow *w)
{
    return w->findChild<QMenu *>(QStringLiteral("canvas:contextMenu"));
}

/** The menu's items by label, separators as "-". */
QStringList itemsOf(const QMenu *menu)
{
    QStringList out;
    for (const QAction *a : menu->actions())
        out << (a->isSeparator() ? QStringLiteral("-") : a->text());
    return out;
}

QAction *itemNamed(const QMenu *menu, const QString &label)
{
    for (QAction *a : menu->actions()) {
        if (a->text() == label)
            return a;
    }
    return nullptr;
}

} // namespace

void CanvasContextMenuRow::aRightClickOnAnObjectSelectsItAndOffersItsCommands()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    chooseTool(&w, QStringLiteral("pointer"));
    CanvasView *canvas = w.canvas();
    const QString below = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 120, 80));
    const QString above = scene.shape(QStringLiteral("rectangle"), QRectF(300, 60, 120, 80));
    QVERIFY(canvas->selection().isEmpty());

    rightClick(canvas, QPointF(120, 100));
    QCOMPARE(canvas->selection(), QStringList{below});
    QMenu *menu = canvasMenu(&w);
    QVERIFY2(menu && menu->isVisible(), "a right-click on an object opened no menu");
    QCOMPARE(itemsOf(menu),
             (QStringList{QStringLiteral("Cut"), QStringLiteral("Copy"), QStringLiteral("Paste"),
                          QStringLiteral("Delete"), QStringLiteral("Duplicate"),
                          QStringLiteral("-"), QStringLiteral("Bring to Front"),
                          QStringLiteral("Send to Back"), QStringLiteral("-"),
                          QStringLiteral("Group"), QStringLiteral("Ungroup"),
                          QStringLiteral("Lock Object"), QStringLiteral("Lock Position"),
                          QStringLiteral("-"), QStringLiteral("Fill…"), QStringLiteral("Line and Border…"),
                          QStringLiteral("Alt Text…"),
                          QStringLiteral("-"), QStringLiteral("Transform")}));
    // The menu bar's own actions, so they are in the state the menu bar is in:
    // one object can be brought forward and cannot be grouped on its own.
    QCOMPARE(itemNamed(menu, QStringLiteral("Bring to Front")),
             w.action(QStringLiteral("arrange.bring-to-front")));
    QVERIFY(itemNamed(menu, QStringLiteral("Bring to Front"))->isEnabled());
    QVERIFY(!itemNamed(menu, QStringLiteral("Group"))->isEnabled());

    // And an item does what it says, to what was right-clicked.
    QAction *front = itemNamed(menu, QStringLiteral("Bring to Front"));
    menu->close();
    front->trigger();
    const QVector<PageObject> &objects = w.publication()->objects();
    QCOMPARE(objects.last().id, below);
    QVERIFY(w.publication()->object(above));

    rightClick(canvas, QPointF(120, 100));
    QAction *remove = itemNamed(canvasMenu(&w), QStringLiteral("Delete"));
    QVERIFY(remove);
    canvasMenu(&w)->close();
    remove->trigger();
    QVERIFY2(!w.publication()->object(below), "Delete from the right-click menu deleted nothing");

    // Transform shows the panel that has the object's numbers in it.
    rightClick(canvas, QPointF(360, 100));
    QCOMPARE(canvas->selection(), QStringList{above});
    QAction *transform = itemNamed(canvasMenu(&w), QStringLiteral("Transform"));
    QVERIFY(transform);
    QVERIFY(!transform->toolTip().isEmpty());
    canvasMenu(&w)->close();
    transform->trigger();
    QApplication::processEvents();
    QWidget *panel = w.findChild<QWidget *>(QStringLiteral("panel:transform"));
    QVERIFY2(panel && panel->isVisible(), "Transform did not show the Transform panel");
}

void CanvasContextMenuRow::aRightClickInsideTheSelectionKeepsAllOfIt()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    chooseTool(&w, QStringLiteral("pointer"));
    CanvasView *canvas = w.canvas();
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 120, 80));
    const QString b = scene.shape(QStringLiteral("rectangle"), QRectF(300, 60, 120, 80));
    canvas->setSelection({a, b});

    rightClick(canvas, QPointF(360, 100));
    QCOMPARE(canvas->selection(), (QStringList{a, b}));
    QMenu *menu = canvasMenu(&w);
    QVERIFY(menu && menu->isVisible());
    // Two objects, so Group is live — the menu acts on the whole selection.
    QAction *group = itemNamed(menu, QStringLiteral("Group"));
    QVERIFY(group && group->isEnabled());
    menu->close();
    group->trigger();
    QVERIFY(!w.publication()->outermostGroup(a).isEmpty());
    QCOMPARE(w.publication()->outermostGroup(a), w.publication()->outermostGroup(b));
}

void CanvasContextMenuRow::aRightClickOnBarePageOffersPasteAndSelectAll()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    chooseTool(&w, QStringLiteral("pointer"));
    CanvasView *canvas = w.canvas();
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 120, 80));
    canvas->setSelection({a});

    rightClick(canvas, QPointF(400, 500));
    QVERIFY2(canvas->selection().isEmpty(), "a right-click on bare page kept the selection");
    QMenu *menu = canvasMenu(&w);
    QVERIFY2(menu && menu->isVisible(), "a right-click on bare page opened no menu");
    QCOMPARE(itemsOf(menu), (QStringList{QStringLiteral("Paste"), QStringLiteral("Select All"),
                                         QStringLiteral("-"),
                                         w.action(QStringLiteral("file.layout-guides"))->text()}));
    QAction *all = itemNamed(menu, QStringLiteral("Select All"));
    menu->close();
    all->trigger();
    QCOMPARE(canvas->selection(), QStringList{a});
}

void CanvasContextMenuRow::aRightClickOnTextOffersEditText()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    chooseTool(&w, QStringLiteral("pointer"));
    CanvasView *canvas = w.canvas();
    const QString text = scene.artisticText(QRectF(60, 60, 300, 80), QStringLiteral("Hello"));
    QVERIFY(!text.isEmpty());

    // Artistic text is clicked on its letters, not its box (JAN-1031), so
    // aim at the ink rather than at a point that happens to be inside the box.
    const Doc::PageObject *object = w.publication()->object(text);
    QPointF onInk;
    for (double y = 60; y < 140 && onInk.isNull(); y += 1.0)
        for (double x = 60; x < 360 && onInk.isNull(); x += 1.0)
            if (w.publication()->hits(*object, QPointF(x, y)))
                onInk = QPointF(x, y);
    QVERIFY2(!onInk.isNull(), "nowhere in the box is on the letters");
    rightClick(canvas, onInk);
    QCOMPARE(canvas->selection(), QStringList{text});
    QMenu *menu = canvasMenu(&w);
    QVERIFY(menu && menu->isVisible());
    QCOMPARE(itemsOf(menu).value(0), QStringLiteral("Edit Text"));
    QAction *edit = itemNamed(menu, QStringLiteral("Edit Text"));
    QVERIFY(!edit->toolTip().isEmpty());
    menu->close();
    edit->trigger();
    QVERIFY2(canvas->isEditingText(), "Edit Text put no caret in the text");

    // Inside the text being edited the menu is about the text: no Edit Text,
    // and the caret stays.
    rightClick(canvas, QPointF(120, 100));
    QVERIFY(canvas->isEditingText());
    QVERIFY(!itemNamed(canvasMenu(&w), QStringLiteral("Edit Text")));
    QVERIFY(itemNamed(canvasMenu(&w), QStringLiteral("Copy")));
    canvasMenu(&w)->close();

    // A shape is not text, so it has no Edit Text.
    const QString shape = scene.shape(QStringLiteral("rectangle"), QRectF(60, 400, 120, 80));
    rightClick(canvas, QPointF(120, 440));
    QCOMPARE(canvas->selection(), QStringList{shape});
    QVERIFY(!canvas->isEditingText());
    QVERIFY(!itemNamed(canvasMenu(&w), QStringLiteral("Edit Text")));
    canvasMenu(&w)->close();
}

void CanvasContextMenuRow::aRightDragPansAndOpensNoMenu()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.action(QStringLiteral("view.actual-size"))->trigger();
    chooseTool(&w, QStringLiteral("pointer"));
    CanvasView *canvas = w.canvas();
    QVERIFY(canvas->horizontalScrollBar()->maximum() > 0);
    canvas->horizontalScrollBar()->setValue(canvas->horizontalScrollBar()->maximum() / 2);
    const int before = canvas->horizontalScrollBar()->value();

    const QPoint from(400, 300);
    QTest::mousePress(canvas->viewport(), Qt::RightButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step)
        QTest::mouseMove(canvas->viewport(), from - QPoint(60 * step / 4, 0));
    QTest::mouseRelease(canvas->viewport(), Qt::RightButton, Qt::NoModifier,
                        from - QPoint(60, 0));
    QApplication::processEvents();

    QVERIFY(canvas->horizontalScrollBar()->value() > before);
    QMenu *menu = canvasMenu(&w);
    QVERIFY2(!menu || !menu->isVisible(), "a right-drag that panned opened the menu as well");
}

void CanvasContextMenuRow::theMenuKeyOpensItOverTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    const QString a = scene.shape(QStringLiteral("rectangle"), QRectF(60, 60, 120, 80));
    canvas->setSelection({a});

    QContextMenuEvent key(QContextMenuEvent::Keyboard, QPoint(0, 0));
    QApplication::sendEvent(canvas->viewport(), &key);
    QApplication::processEvents();
    QMenu *menu = canvasMenu(&w);
    QVERIFY2(menu && menu->isVisible(), "the Menu key opened no menu");
    QVERIFY(itemNamed(menu, QStringLiteral("Cut")));
    QCOMPARE(canvas->selection(), QStringList{a});
    menu->close();
}

// §12: the rulers and the page-to-viewport mapping
class CanvasRulerRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theRulerOriginMoves();
    void theRulerCornerSwitchesTheCursor();
    void theRulersAgreeWithTheCanvas();
    void pageToViewportRoundTrips();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasRulerRow, "canvas/CanvasRulerRow", 440, 4);

void CanvasRulerRow::theRulerOriginMoves()
{
    MainWindow w;
    CanvasView *canvas = w.canvas();
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));

    canvas->setRulerOrigin(QPointF(100, 50));
    QCOMPARE(canvas->rulerOrigin(), QPointF(100, 50));

    // Double-clicking the corner between the rulers puts it back (§13.1),
    // which is what double-clicking a ruler does too. A double-click is two
    // clicks as well, and each click switches the cursor (JAN-992), so the
    // cursor has to come out of it where it went in.
    auto *corner = w.findChild<QToolButton *>(QStringLiteral("rulerCorner"));
    QVERIFY(corner);
    const bool crosshairWas = App::preferences().crosshairCursor;
    QTest::mouseDClick(corner, Qt::LeftButton);
    QCOMPARE(canvas->rulerOrigin(), QPointF(0, 0));
    QCOMPARE(App::preferences().crosshairCursor, crosshairWas);
}

void CanvasRulerRow::theRulerCornerSwitchesTheCursor()
{
    // JAN-992: the square where the rulers meet is a switch between the mouse
    // pointer and the crosshair. Its icon says which is on, a click flips it,
    // and it is the Options dialog's own "Crosshair cursor" preference, so the
    // choice is remembered and the two controls cannot disagree.
    const App::Preferences before = App::preferences();
    App::Preferences p = before;
    p.crosshairCursor = false;
    App::setPreferences(p);

    MainWindow w;
    CanvasView *canvas = w.canvas();
    auto *corner = w.findChild<QToolButton *>(QStringLiteral("rulerCorner"));
    QVERIFY(corner);
    QVERIFY(Icons::exists(QStringLiteral("view-cursor-mouse")));
    QVERIFY(Icons::exists(QStringLiteral("view-cursor-crosshair")));

    const auto cornerFace = [corner] {
        return corner->icon().isNull() ? QString() : corner->property("iconId").toString();
    };

    canvas->setTool(QStringLiteral("pointer"));
    QVERIFY(!canvas->viewOption(QStringLiteral("crosshair")));
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::ArrowCursor);
    QCOMPARE(cornerFace(), QStringLiteral("view-cursor-mouse"));
    QVERIFY(corner->toolTip().contains(QStringLiteral("mouse pointer")));

    const QPointF origin(100, 50);
    canvas->setRulerOrigin(origin);
    QTest::mouseClick(corner, Qt::LeftButton);
    QVERIFY(App::preferences().crosshairCursor);
    QVERIFY(canvas->viewOption(QStringLiteral("crosshair")));
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::CrossCursor);
    QCOMPARE(cornerFace(), QStringLiteral("view-cursor-crosshair"));
    QVERIFY(corner->toolTip().startsWith(QStringLiteral("The canvas uses the crosshair")));
    // A click is the switch now, not the origin reset.
    QCOMPARE(canvas->rulerOrigin(), origin);

    // Remembered: the preference was written, and a new window opens with it.
    QCOMPARE(App::loadPreferences().crosshairCursor, true);
    {
        MainWindow again;
        auto *againCorner = again.findChild<QToolButton *>(QStringLiteral("rulerCorner"));
        QVERIFY(againCorner);
        QVERIFY(again.canvas()->viewOption(QStringLiteral("crosshair")));
        QCOMPARE(againCorner->property("iconId").toString(),
                 QStringLiteral("view-cursor-crosshair"));
    }

    // And back.
    QTest::mouseClick(corner, Qt::LeftButton);
    QVERIFY(!App::preferences().crosshairCursor);
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::ArrowCursor);
    QCOMPARE(cornerFace(), QStringLiteral("view-cursor-mouse"));

    // The Options dialog's checkbox moves the corner too.
    p = App::preferences();
    p.crosshairCursor = true;
    App::setPreferences(p);
    w.applyPreferences();
    QCOMPARE(cornerFace(), QStringLiteral("view-cursor-crosshair"));

    App::setPreferences(before);
}

void CanvasRulerRow::theRulersAgreeWithTheCanvas()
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

void CanvasRulerRow::pageToViewportRoundTrips()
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

// JAN-1035: every tool wears its own cursor
class CanvasCursorRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyToolHasACursorOfItsOwn();
    void theZoomToolShowsAMinusWhileShiftIsDown();
    void theTextToolsAndThePointerShowAnIBeamOverText();
    void thePointerShowsMoveAndResizeOverTheSelection();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CanvasCursorRow, "canvas/CanvasCursorRow", 445, 4);

namespace {

/** Hover the canvas at page point @a page with nothing pressed. */
void hoverAt(CanvasView *canvas, const QPointF &page,
             Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QTest::mouseMove(canvas->viewport(), canvas->toViewport(page).toPoint());
    // QTest::mouseMove says nothing of the keyboard, so a second move does,
    // straight to the widget, with the modifiers a platform would report.
    const QPointF at = canvas->toViewport(page);
    QMouseEvent move(QEvent::MouseMove, at, canvas->viewport()->mapToGlobal(at), Qt::NoButton,
                     Qt::NoButton, modifiers);
    QApplication::sendEvent(canvas->viewport(), &move);
    QApplication::processEvents();
}

QImage cursorImage(CanvasView *canvas)
{
    return canvas->viewport()->cursor().pixmap().toImage();
}

} // namespace

void CanvasCursorRow::everyToolHasACursorOfItsOwn()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    const QPointF bare(20, 20);

    // Every canvas tool the rail reaches (MainWindow::setTool's vocabulary),
    // and the cursor each must wear over bare page. The Pointer, the Hand and
    // the Guide tool keep the system's own; the rest are drawn.
    const QList<QPair<QString, QString>> expected = {
        {QStringLiteral("pointer"), QStringLiteral("arrow")},
        {QStringLiteral("pan"), QStringLiteral("open-hand")},
        {QStringLiteral("zoom"), QStringLiteral("zoom-in")},
        {QStringLiteral("guide"), QStringLiteral("cross")},
        {QStringLiteral("frame-text"), QStringLiteral("frame-text")},
        {QStringLiteral("artistic-text"), QStringLiteral("artistic-text")},
        {QStringLiteral("smart-shapes"), QStringLiteral("smart-shapes")},
        {QStringLiteral("pencil"), QStringLiteral("pencil")},
        {QStringLiteral("pen"), QStringLiteral("pen")},
        {QStringLiteral("straight-line"), QStringLiteral("straight-line")},
        {QStringLiteral("lasso"), QStringLiteral("lasso")},
        {QStringLiteral("polygonal-lasso"), QStringLiteral("polygonal-lasso")},
        {QStringLiteral("rectangle-select"), QStringLiteral("rectangle-select")},
        {QStringLiteral("ellipse-select"), QStringLiteral("ellipse-select")},
        {QStringLiteral("magic-wand"), QStringLiteral("magic-wand")},
        {QStringLiteral("brush"), QStringLiteral("brush")},
        {QStringLiteral("eraser"), QStringLiteral("eraser")},
        {QStringLiteral("rotate"), QStringLiteral("rotate")},
        {QStringLiteral("mesh-warp"), QStringLiteral("mesh-warp")},
        {QStringLiteral("picture-frame"), QStringLiteral("picture-frame")},
        {QStringLiteral("picture"), QStringLiteral("picture")},
        {QStringLiteral("square-crop"), QStringLiteral("square-crop")},
        {QStringLiteral("irregular-crop"), QStringLiteral("irregular-crop")},
        {QStringLiteral("qr-code"), QStringLiteral("qr-code")},
        {QStringLiteral("fill"), QStringLiteral("fill")},
        {QStringLiteral("eyedropper"), QStringLiteral("eyedropper")},
        {QStringLiteral("transparency"), QStringLiteral("transparency")},
        {QStringLiteral("shadow"), QStringLiteral("shadow")},
        {QStringLiteral("table"), QStringLiteral("table")},
        {QStringLiteral("chart"), QStringLiteral("chart")},
        {QStringLiteral("calendar"), QStringLiteral("calendar")},
        {QStringLiteral("connector"), QStringLiteral("connector")},
        {QStringLiteral("elbow-connector"), QStringLiteral("elbow-connector")},
        {QStringLiteral("connection-point"), QStringLiteral("connection-point")},
        {QStringLiteral("hyperlink"), QStringLiteral("hyperlink")},
    };

    QHash<QString, QString> seen; // drawn image -> tool, to prove they differ
    for (const auto &[tool, cursor] : expected) {
        canvas->setTool(tool);
        // At once, on the switch, before the pointer has moved.
        QCOMPARE(canvas->cursorName(), cursor);
        hoverAt(canvas, bare);
        QVERIFY2(canvas->cursorName() == cursor,
                 qPrintable(QStringLiteral("%1 hovers with %2, not %3")
                                .arg(tool, canvas->cursorName(), cursor)));
        if (cursor == tool) {
            const QCursor c = canvas->viewport()->cursor();
            QCOMPARE(c.shape(), Qt::BitmapCursor);
            QVERIFY(!c.pixmap().isNull());
            // Drawn at the screen's ratio, rounded up, so 32 logical pixels.
            QCOMPARE(c.pixmap().deviceIndependentSize(), QSizeF(32, 32));
            // The hot spot is on the mark, not in the corner or on the badge.
            QVERIFY(c.hotSpot().x() > 4 && c.hotSpot().x() < 12);
            const QImage image = cursorImage(canvas);
            const QByteArray bytes(reinterpret_cast<const char *>(image.constBits()),
                                   image.sizeInBytes());
            const QString digest = QString::fromLatin1(
                QCryptographicHash::hash(bytes, QCryptographicHash::Md5).toHex());
            QVERIFY2(!seen.contains(digest),
                     qPrintable(QStringLiteral("%1 draws the same cursor as %2")
                                    .arg(tool, seen.value(digest))));
            seen.insert(digest, tool);
        }
    }

    // The way a person picks it: the Fill tool's rail button gives the bucket.
    railButton(&w, QStringLiteral("fill"))->click();
    QCOMPARE(canvas->tool(), QStringLiteral("fill"));
    QCOMPARE(canvas->cursorName(), QStringLiteral("fill"));

    // A middle-drag pans whatever the tool, and the hand shows while it does.
    const QPoint at = canvas->toViewport(bare).toPoint();
    QTest::mousePress(canvas->viewport(), Qt::MiddleButton, Qt::NoModifier, at);
    QCOMPARE(canvas->cursorName(), QStringLiteral("closed-hand"));
    QTest::mouseRelease(canvas->viewport(), Qt::MiddleButton, Qt::NoModifier, at);
    QCOMPARE(canvas->cursorName(), QStringLiteral("fill"));
}

void CanvasCursorRow::theZoomToolShowsAMinusWhileShiftIsDown()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setTool(QStringLiteral("zoom"));
    canvas->setFocus();
    hoverAt(canvas, QPointF(20, 20));
    QCOMPARE(canvas->cursorName(), QStringLiteral("zoom-in"));
    const QImage plus = cursorImage(canvas);

    // The key alone, with the pointer still: the cursor changes on the press.
    QTest::keyPress(canvas, Qt::Key_Shift);
    QCOMPARE(canvas->cursorName(), QStringLiteral("zoom-out"));
    QVERIFY(cursorImage(canvas) != plus);
    QTest::keyRelease(canvas, Qt::Key_Shift, Qt::ShiftModifier);
    QCOMPARE(canvas->cursorName(), QStringLiteral("zoom-in"));

    // And a move with Shift held says the same.
    hoverAt(canvas, QPointF(30, 30), Qt::ShiftModifier);
    QCOMPARE(canvas->cursorName(), QStringLiteral("zoom-out"));
    hoverAt(canvas, QPointF(32, 32));
    QCOMPARE(canvas->cursorName(), QStringLiteral("zoom-in"));
}

void CanvasCursorRow::theTextToolsAndThePointerShowAnIBeamOverText()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    const QRectF box(60, 60, 300, 120);
    const QString frame = w.publication()->addTextFrame(box);
    const QPointF inside = box.center();
    const QPointF bare(box.right() + 40, box.bottom() + 40);

    // The Pointer: a double-click on text puts the caret in it, so over text
    // it is an I-beam and over bare page the arrow.
    canvas->setTool(QStringLiteral("pointer"));
    hoverAt(canvas, inside);
    QCOMPARE(canvas->cursorName(), QStringLiteral("ibeam"));
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::IBeamCursor);
    hoverAt(canvas, bare);
    QCOMPARE(canvas->cursorName(), QStringLiteral("arrow"));

    // The Frame Text tool: a click in a frame is the caret, a drag on bare
    // page a new frame — the plain I-beam for one, its own for the other.
    canvas->setTool(QStringLiteral("frame-text"));
    hoverAt(canvas, inside);
    QCOMPARE(canvas->cursorName(), QStringLiteral("ibeam"));
    hoverAt(canvas, bare);
    QCOMPARE(canvas->cursorName(), QStringLiteral("frame-text"));

    // Editing: the I-beam over the text, and the caret in it blinking.
    canvas->setTool(QStringLiteral("pointer"));
    canvas->setSelection({frame});
    canvas->beginTextEdit(frame);
    QVERIFY(canvas->isEditingText());
    QVERIFY(canvas->textEditor()->isCaretBlinking());
    hoverAt(canvas, inside);
    QCOMPARE(canvas->cursorName(), QStringLiteral("ibeam"));
    canvas->endTextEdit();
    QVERIFY(!canvas->textEditor()->isCaretBlinking());
}

void CanvasCursorRow::thePointerShowsMoveAndResizeOverTheSelection()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    const QRectF box(100, 100, 200, 160);
    const QString id = scene.shape(QStringLiteral("rectangle"), box);
    canvas->setTool(QStringLiteral("pointer"));
    canvas->setSelection({id});
    QApplication::processEvents();

    hoverAt(canvas, box.center());
    QCOMPARE(canvas->cursorName(), QStringLiteral("move"));
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::SizeAllCursor);

    // All eight handles, at the corners and the middles of the sides, the
    // bottom-right one a resize like the rest (JAN-1112).
    const QRectF on = canvas->toViewport(canvas->selectionBounds());
    const QList<QPair<QPointF, QString>> handles = {
        {on.topLeft(), QStringLiteral("resize-fdiag")},
        {on.bottomRight(), QStringLiteral("resize-fdiag")},
        {on.topRight(), QStringLiteral("resize-bdiag")},
        {on.bottomLeft(), QStringLiteral("resize-bdiag")},
        {QPointF(on.center().x(), on.top()), QStringLiteral("resize-ver")},
        {QPointF(on.center().x(), on.bottom()), QStringLiteral("resize-ver")},
        {QPointF(on.left(), on.center().y()), QStringLiteral("resize-hor")},
        {QPointF(on.right(), on.center().y()), QStringLiteral("resize-hor")},
    };
    for (const auto &[at, cursor] : handles) {
        QTest::mouseMove(canvas->viewport(), at.toPoint());
        QApplication::processEvents();
        QVERIFY2(canvas->cursorName() == cursor,
                 qPrintable(QStringLiteral("the handle at %1,%2 shows %3, not %4")
                                .arg(at.x()).arg(at.y()).arg(canvas->cursorName(), cursor)));
    }
    // And the knob on the stalk above the box wears the turn cursor.
    {
        const QPointF at = canvas->toViewport(canvas->turnKnob());
        QVERIFY(at.y() < on.top());
        QMouseEvent move(QEvent::MouseMove, at, canvas->viewport()->mapToGlobal(at), Qt::NoButton,
                         Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(canvas->viewport(), &move);
        QCOMPARE(canvas->cursorName(), QStringLiteral("rotate-handle"));
    }
}

#include "canvas.moc"

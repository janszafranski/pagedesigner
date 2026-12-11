// The sizing readout, driven as a drag (JAN-369, JAN-415).
//
// `just a... PAGEdesigner` ships twice on Jan's machine — this native binary,
// and the Python collection's `pagecreator.py` — under one menu name. JAN-355
// put the readout into the Python one; this is the native one's, and this file
// is the reason to believe it.
//
// **Why it is a drag and not a drawing.** The readout only exists while a mouse
// button is held, so every cheaper check passes an application that has the
// feature and never shows it: the code is there in a diff, the labels render in
// a unit test of the drawing function, and a screenshot of a window sitting
// still shows nothing either way. JAN-355's review said what the test has to be
// instead:
//
//     A readout that appears during a drag needs a test that drives press ->
//     move -> move -> release and asserts the text is present *and gone
//     afterwards*
//
// So each gesture here is performed on the real window with real QMouseEvents
// through the real handlers, and three frames of it are examined: idle,
// mid-drag, and after the button has come up. `CanvasView::sizingReadout()` is
// what each frame reports — it is rebuilt by every paintEvent, so "no labels
// are being drawn now" is a question the pixels of a repaint can answer.
//
// The marquee gesture is additionally checked in pixels, past the right edge
// and below the bottom edge of the box. Only the marquee: it is the one sizing
// gesture that commits almost nothing on release, which is what makes "the
// pixels went back to what they were" a fair question to ask.
//
// **Which point X and Y report.** "Position" is ambiguous — a box has four
// corners and a centre — so JAN-415 decided it rather than assuming it:
//
//     X / Y are the top-left corner of the box being moved, in the
//     publication's unit, with the origin the rulers use.
//
// `theMoveReportsTheTopLeftAndOnlyTheTopLeft` is why that is believable rather
// than merely written. It performs a real move and compares what the readout
// was handed against all five candidate points computed independently from the
// publication's own model, requiring the top-left and *only* the top-left: a
// square box in a symmetric place would satisfy two readings at once, so the
// box is deliberately neither, and the test says so if the candidates ever stop
// being distinguishable.
//
// Every assertion in this file was watched failing against a deliberately
// broken build before it was trusted — see the JAN-369 and JAN-415 threads.
// For the five JAN-415 cases that was five mutations of the shipped code: the
// position taken from the box's centre rather than its top-left, the ruler
// origin left unsubtracted, the travel threshold in `readoutMoveBox()` dropped,
// and — for the repaint — *both* of the release path's two `update()` calls
// removed at once, because either one alone covers for the other.

#include "Tokens.h"
#include "UiSpec.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "doc/Units.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/SizingReadout.h"

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QLineF>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace Doc;

namespace {

/** Room the two labels need past the box before `SizingReadout` clamps them
 *  back over it. Clamping is correct at the edge of the view, but it would move
 *  the labels out of the bands the pixel check looks in, so the drag is kept
 *  clear of it. */
constexpr int kRoomRight = 130;
constexpr int kRoomBelow = 70;

/** How many pixels of @a band differ between two frames of the viewport.
 *
 *  @a band is in the viewport's own coordinates and the images are in device
 *  pixels, which on a scaled display are not the same thing — so the band is
 *  scaled before it is read. The band starts clear of the box's edge, far
 *  enough out that a resize handle (which is drawn centred on the edge) cannot
 *  be mistaken for a label. */
int differing(const QImage &a, const QImage &b, const QRect &band, double dpr)
{
    const QRect r = QRect(QPoint(qRound(band.left() * dpr), qRound(band.top() * dpr)),
                          QPoint(qRound(band.right() * dpr), qRound(band.bottom() * dpr)))
                        .intersected(QRect(0, 0, qMin(a.width(), b.width()),
                                           qMin(a.height(), b.height())));
    if (r.isEmpty())
        return -1;
    int n = 0;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        for (int x = r.left(); x <= r.right(); ++x) {
            if (a.pixel(x, y) != b.pixel(x, y))
                ++n;
        }
    }
    return n;
}

/** How many repaints a widget actually performed.
 *
 *  The move's release is checked with this rather than with a photograph,
 *  because `QWidget::grab()` repaints the widget on its way to photographing
 *  it: "nothing is drawn afterwards" stays true of a canvas that cleared its
 *  drag state and forgot to ask for a repaint, which on a real screen leaves
 *  both labels sitting there until something else happens to repaint it. So
 *  nothing may be grabbed between resetting this and reading it. */
class PaintCounter : public QObject
{
public:
    explicit PaintCounter(QWidget *on) { on->installEventFilter(this); }
    int painted = 0;

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        if (event->type() == QEvent::Paint)
            ++painted;
        return false;
    }
};

/** The object the move tests drag about: neither square nor symmetrically
 *  placed, so that its four corners and its centre are five distinguishable
 *  points and "the top-left and only the top-left" is a question with an
 *  answer. */
QRectF movableBox()
{
    return QRectF(70, 50, 160, 90);
}

} // namespace

class TestReadout : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void theWordingIsTheCollectionsWording();
    void theFontIsTwoPointsDownAndNeverUnderSeven();

    void anIdleCanvasDrawsNoReadout();
    void aMarqueeSaysHowBigItIsAndStopsOnRelease();
    void aNewFrameSaysHowBigItIs();
    void aResizeHandleSaysHowBigTheBoxIs();
    void aClickDrawsNothing();
    void theLengthsAreInThePublicationsOwnUnit();

    // --- the position half (JAN-415)
    void aMoveSaysWhereItIsAndStopsOnRelease();
    void theMoveReportsTheTopLeftAndOnlyTheTopLeft();
    void theMoveReportsOffTheRulersOwnZero();
    void aClickOnAnObjectDrawsNothing();
    void theMovesReleaseAsksForARepaint();

private:
    /** A window with a publication, shown, at actual size, with snapping off —
     *  so a drag of 220 × 150 viewport pixels is 220 × 150 points of page and
     *  nothing quietly moves a corner by six. */
    void openWindow(MainWindow *w) const;
    /** The drag this file performs, in viewport pixels: as far from the top
     *  left of the canvas as leaves room for both labels. */
    QRect dragRect(const CanvasView *canvas) const;
    /** One rectangle on the page, selected with the Pointer: what a move needs,
     *  which is something already there to move. Returns its id. */
    QString placeMovable(MainWindow *w) const;
    /** Press in the middle of @a from and sweep to @a from shifted by @a by,
     *  both in page points, leaving the button down. */
    void beginMove(CanvasView *canvas, const QRectF &from, const QPointF &by) const;

    QTemporaryDir m_dir;
};

void TestReadout::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-readout-test"));
    // The window is built out of the specification, so a test that could not
    // load it would be testing nothing.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    // Said out loud on every run. This suite's own history is the argument:
    // offscreen renders are exact in shape and colour and are not the platform
    // the feature has to work on, and `tools/shoot-readout.py` is the half of
    // JAN-369 that runs on Jan's compositor.
    qInfo("readout: driving real drags on the %s platform plugin",
          qPrintable(QGuiApplication::platformName()));
}

void TestReadout::init()
{
    QSettings().clear();
}

void TestReadout::openWindow(MainWindow *w) const
{
    w->resize(1280, 900);
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w));
    w->action(QStringLiteral("view.actual-size"))->trigger();
    w->canvas()->setSnapTolerance(0);
    // And at the top-left corner of the pasteboard, which every test below
    // assumes without having had to say so: they drag `movableBox()`, which is
    // 70,50 on the page, and they photograph bands beside and below it.
    //
    // It used to be true by accident. A publication opened at `zoomToFitPage`,
    // so the whole page was in the viewport and there was nowhere to scroll to;
    // JAN-309 opens one at `zoomToDefault` instead — the page the width of the
    // desk, which is what Jan asked for — and a page taller than the viewport
    // then leaves `view.actual-size` anchored 238px down. The object sat at
    // y=-79, i.e. above the top edge, and `differing()` returned -1 for a band
    // that was off the photograph rather than empty.
    //
    // Stated here rather than worked around in the one test that noticed,
    // because "the object being dragged is on screen" is a precondition of
    // dragging it and not a property any of these tests is measuring.
    w->canvas()->horizontalScrollBar()->setValue(w->canvas()->horizontalScrollBar()->minimum());
    w->canvas()->verticalScrollBar()->setValue(w->canvas()->verticalScrollBar()->minimum());
    QApplication::processEvents();
}

QRect TestReadout::dragRect(const CanvasView *canvas) const
{
    const QSize seen = canvas->viewport()->size();
    const int margin = 24;
    const int w = qMin(220, seen.width() - margin - kRoomRight);
    const int h = qMin(150, seen.height() - margin - kRoomBelow);
    return QRect(margin, margin, w, h);
}

QString TestReadout::placeMovable(MainWindow *w) const
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = movableBox();
    const QString id = w->publication()->addObject(o);
    w->undoStack()->clear();
    w->canvas()->setTool(QStringLiteral("pointer"));
    w->canvas()->setSelection({id});
    QApplication::processEvents();
    return id;
}

void TestReadout::beginMove(CanvasView *canvas, const QRectF &from, const QPointF &by) const
{
    QWidget *vp = canvas->viewport();
    const QPoint grab = canvas->toViewport(from.center()).toPoint();
    const QPoint to = canvas->toViewport(from.center() + by).toPoint();
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, grab);
    // Several moves rather than one jump, as the sizing drags do — and the
    // canvas does not call a move a move until the pointer has travelled more
    // than two pixels, so one of these has to be past that.
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, grab + (to - grab) * step / 4);
        QApplication::processEvents();
    }
}

// --------------------------------------------------------------- the wording

void TestReadout::theWordingIsTheCollectionsWording()
{
    // The two assertions `just-a-collection-of-apps/tools/check-readout.py`
    // makes about its own kit, made again here. Two applications that both
    // call themselves "just a... PAGEdesigner" must not say "160 px" and
    // "160.0 px"; this is the only place that is written down on this side.
    QCOMPARE(SizingReadout::readoutLength(160.0, Units::Unit::Pixels),
             QStringLiteral("160 px"));
    QCOMPARE(SizingReadout::readoutLength(42.34, Units::Unit::Millimetres),
             QStringLiteral("42.3 mm"));
    // And the units the Python collection has no equivalent of take the same
    // one decimal rather than a dialect of their own. Picas in particular are
    // *not* `Units::format`'s "11p3" here: that is the wording of a field a
    // measurement is typed into.
    QCOMPARE(SizingReadout::readoutLength(2.5, Units::Unit::Centimetres),
             QStringLiteral("2.5 cm"));
    QCOMPARE(SizingReadout::readoutLength(11.25, Units::Unit::Picas),
             QStringLiteral("11.3 p"));
}

void TestReadout::theFontIsTwoPointsDownAndNeverUnderSeven()
{
    QWidget host;
    QFont base = host.font();
    base.setPointSizeF(11.0);
    base.setBold(true);
    host.setFont(base);
    const QFont small = SizingReadout::readoutFont(&host);
    QCOMPARE(small.pointSizeF(), 9.0);
    QVERIFY(!small.bold());

    // Two points below an already tiny font would stop being legible rather
    // than small, so seven is the floor.
    base.setPointSizeF(7.5);
    host.setFont(base);
    QCOMPARE(SizingReadout::readoutFont(&host).pointSizeF(), 7.0);
}

// ----------------------------------------------------------------- the drags

void TestReadout::anIdleCanvasDrawsNoReadout()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    canvas->viewport()->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
}

void TestReadout::aMarqueeSaysHowBigItIsAndStopsOnRelease()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    canvas->setTool(QStringLiteral("pointer"));

    const QRect drag = dragRect(canvas);
    QVERIFY2(drag.width() >= 60 && drag.height() >= 50,
             qPrintable(QStringLiteral("the canvas came up %1×%2, which has no room to drag "
                                       "a box and read the labels beside it")
                            .arg(vp->width())
                            .arg(vp->height())));

    // What gets photographed: the drag, plus room past its right and bottom
    // edges for the two labels to sit in.
    const QRect roi = QRect(0, 0, drag.right() + kRoomRight, drag.bottom() + kRoomBelow)
                          .intersected(vp->rect());
    const QPixmap idleShot = vp->grab(roi);
    const double dpr = idleShot.devicePixelRatio();
    const QImage idle = idleShot.toImage();
    QCOMPARE(canvas->sizingReadout().painted, 0);

    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, drag.topLeft());
    // Several moves rather than one jump: a canvas can begin a drag on the
    // second move, and a real hand never teleports either.
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, drag.topLeft() + (drag.bottomRight() - drag.topLeft()) * step / 4);
        QApplication::processEvents();
    }
    const QImage held = vp->grab(roi).toImage();

    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    QCOMPARE(mid.unit, w.publication()->unit());
    QVERIFY2(mid.across > 0 && mid.down > 0,
             qPrintable(QStringLiteral("the lengths reported are %1 × %2")
                            .arg(mid.across)
                            .arg(mid.down)));
    QCOMPARE(mid.along, SizingReadout::readoutLength(mid.across, mid.unit));
    QCOMPARE(mid.beside, SizingReadout::readoutLength(mid.down, mid.unit));
    // The box is documented to be in the viewport's own pixels and the drag was
    // performed in the same coordinates, so the two have to agree. When they do
    // not, the labels are drawn somewhere other than on the box — a
    // coordinate-space error that a screenshot of the wrong corner of the
    // window would happily miss.
    const double slip = qMax(qMax(qAbs(mid.box.left() - drag.left()),
                                  qAbs(mid.box.top() - drag.top())),
                             qMax(qAbs(mid.box.right() - drag.right()),
                                  qAbs(mid.box.bottom() - drag.bottom())));
    QVERIFY2(slip <= 2.0,
             qPrintable(QStringLiteral("the box handed to the readout is %1px off the drag "
                                       "performed — box %2,%3 %4×%5, drag %6,%7 %8×%9")
                            .arg(slip)
                            .arg(mid.box.x())
                            .arg(mid.box.y())
                            .arg(mid.box.width())
                            .arg(mid.box.height())
                            .arg(drag.x())
                            .arg(drag.y())
                            .arg(drag.width())
                            .arg(drag.height())));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, drag.bottomRight());
    QApplication::processEvents();
    const QImage after = vp->grab(roi).toImage();
    QVERIFY2(canvas->sizingReadout().painted == 0,
             "the readout was still painted after the button came up — it is supposed to go "
             "when the drag does");

    // And in pixels, which is the claim no amount of bookkeeping can make: the
    // bands beside and below the box changed when the drag started, and went
    // back to exactly what they were when the button came up.
    const QRect bands[2] = {
        QRect(qRound(mid.box.right()) + 8, qRound(mid.box.center().y()) - 9, 110, 18),
        QRect(qRound(mid.box.center().x()) - 55, qRound(mid.box.bottom()) + 8, 110, 30),
    };
    const char *where[2] = {"past the right edge", "below the bottom edge"};
    for (int i = 0; i < 2; ++i) {
        const int appeared = differing(held, idle, bands[i], dpr);
        QVERIFY2(appeared >= 0, qPrintable(QStringLiteral("%1 fell outside the photograph")
                                              .arg(QLatin1String(where[i]))));
        QVERIFY2(appeared >= 20,
                 qPrintable(QStringLiteral("nothing appeared %1 when the drag started "
                                           "(%2 pixels changed)")
                                .arg(QLatin1String(where[i]))
                                .arg(appeared)));
        const int leftOver = differing(after, idle, bands[i], dpr);
        QVERIFY2(leftOver <= 20,
                 qPrintable(QStringLiteral("something is still drawn %1 after the button came "
                                           "up (%2 pixels differ from the idle canvas)")
                                .arg(QLatin1String(where[i]))
                                .arg(leftOver)));
    }

    qInfo("readout: marquee on a %dx%d canvas at %gx — %s along the bottom, %s down the right, "
          "both gone on release",
          vp->width(), vp->height(), dpr, qPrintable(mid.along), qPrintable(mid.beside));
}

void TestReadout::aNewFrameSaysHowBigItIs()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    // Any tool but the Pointer draws a new object, which is the gesture Jan
    // would most obviously try: drag out a frame on an empty page.
    canvas->setTool(QStringLiteral("frame-text"));

    const QRect drag = dragRect(canvas);
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);

    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, drag.topLeft());
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, drag.topLeft() + (drag.bottomRight() - drag.topLeft()) * step / 4);
        QApplication::processEvents();
    }
    vp->grab();
    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    QVERIFY2(qAbs(mid.box.width() - drag.width()) <= 2
                 && qAbs(mid.box.height() - drag.height()) <= 2,
             qPrintable(QStringLiteral("the new frame's readout box is %1×%2 for a %3×%4 drag")
                            .arg(mid.box.width())
                            .arg(mid.box.height())
                            .arg(drag.width())
                            .arg(drag.height())));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, drag.bottomRight());
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
    // The drag did draw a frame, so this was the gesture it looks like.
    QCOMPARE(canvas->selection().size(), 1);
}

void TestReadout::aResizeHandleSaysHowBigTheBoxIs()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();

    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = QRectF(40, 40, 120, 80);
    const QString id = w.publication()->addObject(o);
    w.undoStack()->clear();
    canvas->setTool(QStringLiteral("pointer"));
    canvas->setSelection({id});
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);

    // The bottom right handle, dragged out by 60 × 40 points.
    const QPoint from = canvas->toViewport(o.box.bottomRight()).toPoint();
    const QPoint to = canvas->toViewport(o.box.bottomRight() + QPointF(60, 40)).toPoint();
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, from + (to - from) * step / 4);
        QApplication::processEvents();
    }
    vp->grab();
    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    // The readout reports the box as it stands this frame, not as it started:
    // 180 × 120 points, read through the publication's unit.
    const double wantAcross =
        Units::fromPoints(180.0, w.publication()->unit(), w.publication()->scale());
    const double wantDown =
        Units::fromPoints(120.0, w.publication()->unit(), w.publication()->scale());
    QVERIFY2(qAbs(mid.across - wantAcross) < 2.0 && qAbs(mid.down - wantDown) < 2.0,
             qPrintable(QStringLiteral("the handle drag reports %1 × %2, wanted %3 × %4")
                            .arg(mid.across)
                            .arg(mid.down)
                            .arg(wantAcross)
                            .arg(wantDown)));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, to);
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
}

void TestReadout::aClickDrawsNothing()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    canvas->setTool(QStringLiteral("pointer"));

    // A press and a release in the same place is a click, and a click should
    // not flash "0.0 mm" at you. The drag state is live between the two, so
    // this is the one case where the readout is asked for and declines.
    const QPoint at(140, 140);
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, at);
}

void TestReadout::theLengthsAreInThePublicationsOwnUnit()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    canvas->setTool(QStringLiteral("pointer"));

    // Serif, DrawPlus X8 user guide p. 18: the reported units are the ruler's.
    // Change the publication's unit and the same drag reports the same box in
    // the new one — which is the whole of why the readout does not say pixels.
    const QRect drag = dragRect(canvas);
    const auto report = [&](Units::Unit unit) {
        w.publication()->setUnit(unit);
        QApplication::processEvents();
        QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, drag.topLeft());
        for (int step = 1; step <= 4; ++step) {
            QTest::mouseMove(vp,
                             drag.topLeft() + (drag.bottomRight() - drag.topLeft()) * step / 4);
            QApplication::processEvents();
        }
        vp->grab();
        const CanvasView::Readout r = canvas->sizingReadout();
        QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, drag.bottomRight());
        QApplication::processEvents();
        return r;
    };

    const CanvasView::Readout mm = report(Units::Unit::Millimetres);
    QCOMPARE(mm.painted, 1);
    QCOMPARE(mm.unit, Units::Unit::Millimetres);
    QVERIFY(mm.along.endsWith(QStringLiteral(" mm")));

    const CanvasView::Readout in = report(Units::Unit::Inches);
    QCOMPARE(in.painted, 1);
    QCOMPARE(in.unit, Units::Unit::Inches);
    QVERIFY(in.along.endsWith(QStringLiteral(" in")));
    // The same box, so the two readings are the same length: 25.4mm to the inch.
    QVERIFY2(qAbs(mm.across / 25.4 - in.across) < 0.2,
             qPrintable(QStringLiteral("%1 mm and %2 in are not the same box")
                            .arg(mm.across)
                            .arg(in.across)));

    const CanvasView::Readout px = report(Units::Unit::Pixels);
    QCOMPARE(px.painted, 1);
    // Pixels are the one unit worded without a decimal, as in the collection.
    QCOMPARE(px.along, QStringLiteral("%1 px").arg(qRound(px.across)));
}

// ------------------------------------------------- the position half (JAN-415)

void TestReadout::aMoveSaysWhereItIsAndStopsOnRelease()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    const QString id = placeMovable(&w);

    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);

    beginMove(canvas, movableBox(), QPointF(90, 60));
    const QPixmap heldShot = vp->grab();
    const double dpr = heldShot.devicePixelRatio();
    const QImage held = heldShot.toImage();

    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    // Position and not size: the one thing a move must not do is hand the
    // sizing readout a length that will not change for the whole gesture.
    QCOMPARE(mid.kind, CanvasView::Readout::Kind::Position);
    QCOMPARE(mid.unit, w.publication()->unit());

    // What it should have said, worked out from the publication's own model
    // rather than from the drag: this is where the object actually is now.
    const PageObject *object = w.publication()->object(id);
    QVERIFY(object);
    const QRectF now = object->bounds();
    const Units::Unit unit = w.publication()->unit();
    const double scale = w.publication()->scale();
    const double wantX = Units::fromPoints(now.left(), unit, scale);
    const double wantY = Units::fromPoints(now.top(), unit, scale);
    QVERIFY2(qAbs(mid.across - wantX) < 0.05 && qAbs(mid.down - wantY) < 0.05,
             qPrintable(QStringLiteral("the move reports %1, %2 for an object at %3, %4")
                            .arg(mid.across)
                            .arg(mid.down)
                            .arg(wantX)
                            .arg(wantY)));
    QCOMPARE(mid.along, SizingReadout::readoutLength(mid.across, unit));
    QCOMPARE(mid.beside, SizingReadout::readoutLength(mid.down, unit));
    // It moved: a readout that reported where the object started would be as
    // useless as one that reported its unchanging width.
    QVERIFY2(now.left() - movableBox().left() > 20,
             qPrintable(QStringLiteral("the object only moved from %1 to %2")
                            .arg(movableBox().left())
                            .arg(now.left())));
    // The box is documented to be in the viewport's own pixels, so the labels
    // sit on the object as it stands this frame and not where it came from.
    const QRectF wantBox = canvas->toViewport(now);
    const double slip = qMax(qMax(qAbs(mid.box.left() - wantBox.left()),
                                  qAbs(mid.box.top() - wantBox.top())),
                             qMax(qAbs(mid.box.right() - wantBox.right()),
                                  qAbs(mid.box.bottom() - wantBox.bottom())));
    QVERIFY2(slip <= 2.0,
             qPrintable(QStringLiteral("the box handed to the readout is %1px off the object "
                                       "being moved")
                            .arg(slip)));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(now.center()).toPoint());
    QApplication::processEvents();
    const QImage after = vp->grab().toImage();
    QVERIFY2(canvas->sizingReadout().painted == 0,
             "the readout was still painted after the button came up — it is supposed to go "
             "when the move does");

    // And in pixels. The object does not move between these two frames — it is
    // where the drag left it in both — so anything that differs beside or below
    // it is the two labels, and they are gone.
    const QRect bands[2] = {
        QRect(qRound(mid.box.right()) + 8, qRound(mid.box.center().y()) - 9, 110, 18),
        QRect(qRound(mid.box.center().x()) - 55, qRound(mid.box.bottom()) + 8, 110, 30),
    };
    const char *where[2] = {"past the right edge", "below the bottom edge"};
    for (int i = 0; i < 2; ++i) {
        const int went = differing(held, after, bands[i], dpr);
        QVERIFY2(went >= 0,
                 qPrintable(QStringLiteral("%1 fell outside the photograph: band %2,%3 %4x%5 "
                                           "against a %6x%7 viewport, object box %8,%9 %10x%11")
                                .arg(QLatin1String(where[i]))
                                .arg(bands[i].left())
                                .arg(bands[i].top())
                                .arg(bands[i].width())
                                .arg(bands[i].height())
                                .arg(vp->width())
                                .arg(vp->height())
                                .arg(mid.box.left())
                                .arg(mid.box.top())
                                .arg(mid.box.width())
                                .arg(mid.box.height())));
        QVERIFY2(went >= 20,
                 qPrintable(QStringLiteral("nothing was drawn %1 while the object was being "
                                           "moved (%2 pixels differ from the released canvas)")
                                .arg(QLatin1String(where[i]))
                                .arg(went)));
    }

    qInfo("readout: move on a %dx%d canvas at %gx — %s along the bottom, %s down the right, "
          "both gone on release",
          vp->width(), vp->height(), dpr, qPrintable(mid.along), qPrintable(mid.beside));
}

void TestReadout::theMoveReportsTheTopLeftAndOnlyTheTopLeft()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    const QString id = placeMovable(&w);

    beginMove(canvas, movableBox(), QPointF(110, 70));
    vp->grab();
    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    QCOMPARE(mid.kind, CanvasView::Readout::Kind::Position);

    // The five candidate points, computed from the publication rather than from
    // anything the readout touched.
    const PageObject *object = w.publication()->object(id);
    QVERIFY(object);
    const QRectF now = object->bounds();
    struct Candidate {
        const char *name;
        QPointF at;
    };
    const Candidate candidates[5] = {
        {"the top-left corner", now.topLeft()},
        {"the top-right corner", now.topRight()},
        {"the bottom-left corner", now.bottomLeft()},
        {"the bottom-right corner", now.bottomRight()},
        {"the centre", now.center()},
    };
    const Units::Unit unit = w.publication()->unit();
    const double scale = w.publication()->scale();
    const auto reading = [&](const QPointF &at) {
        return QPointF(Units::fromPoints(at.x(), unit, scale),
                       Units::fromPoints(at.y(), unit, scale));
    };
    const QPointF said(mid.across, mid.down);
    const QPointF wanted = reading(candidates[0].at);
    QVERIFY2(QLineF(said, wanted).length() < 0.05,
             qPrintable(QStringLiteral("the move reports %1, %2 and the top-left corner is "
                                       "%3, %4")
                            .arg(said.x())
                            .arg(said.y())
                            .arg(wanted.x())
                            .arg(wanted.y())));
    for (int i = 1; i < 5; ++i) {
        const QPointF other = reading(candidates[i].at);
        // The box is deliberately neither square nor symmetrically placed, so
        // every other candidate is a different answer. If that ever stops being
        // true the test is passing by luck and says so rather than passing.
        QVERIFY2(QLineF(wanted, other).length() > 1.0,
                 qPrintable(QStringLiteral("%1 is indistinguishable from the top-left corner, "
                                           "so this pins nothing")
                                .arg(QLatin1String(candidates[i].name))));
        QVERIFY2(QLineF(said, other).length() > QLineF(said, wanted).length(),
                 qPrintable(QStringLiteral("the move reports %1, %2, which is %3 and not the "
                                           "top-left corner")
                                .arg(said.x())
                                .arg(said.y())
                                .arg(QLatin1String(candidates[i].name))));
    }

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(now.center()).toPoint());
}

void TestReadout::theMoveReportsOffTheRulersOwnZero()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    const QString id = placeMovable(&w);

    // `Ruler::paintEvent` labels its ticks `at - rulerOrigin()`, so an origin
    // dragged off the corner of the page moves what every tick says — and the
    // readout has to move with it or the two disagree about where the object is.
    const QPointF zero(30, 20);
    canvas->setRulerOrigin(zero);
    QApplication::processEvents();

    beginMove(canvas, movableBox(), QPointF(90, 60));
    vp->grab();
    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);
    QCOMPARE(mid.kind, CanvasView::Readout::Kind::Position);

    const PageObject *object = w.publication()->object(id);
    QVERIFY(object);
    const QRectF now = object->bounds();
    const Units::Unit unit = w.publication()->unit();
    const double scale = w.publication()->scale();
    const double wantX = Units::fromPoints(now.left() - zero.x(), unit, scale);
    const double wantY = Units::fromPoints(now.top() - zero.y(), unit, scale);
    QVERIFY2(qAbs(mid.across - wantX) < 0.05 && qAbs(mid.down - wantY) < 0.05,
             qPrintable(QStringLiteral("with the rulers zeroed at 30, 20 the move reports "
                                       "%1, %2 and should report %3, %4")
                            .arg(mid.across)
                            .arg(mid.down)
                            .arg(wantX)
                            .arg(wantY)));
    // And the origin is doing work: page zero would be a different answer.
    QVERIFY(qAbs(Units::fromPoints(now.left(), unit, scale) - wantX) > 1.0);

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier,
                        canvas->toViewport(now.center()).toPoint());
}

void TestReadout::aClickOnAnObjectDrawsNothing()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    placeMovable(&w);

    // A press on an object is a Move drag from its very first event — that is
    // how the canvas lets you pick something up without a separate gesture — so
    // this is the case the position readout has to decline. Clicking an object
    // to select it should not flash a coordinate at you.
    const QPoint at = canvas->toViewport(movableBox().center()).toPoint();
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, at);
    QApplication::processEvents();
    vp->grab();
    QCOMPARE(canvas->sizingReadout().painted, 0);
}

void TestReadout::theMovesReleaseAsksForARepaint()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    placeMovable(&w);

    beginMove(canvas, movableBox(), QPointF(90, 60));
    const CanvasView::Readout mid = canvas->sizingReadout();
    QCOMPARE(mid.painted, 1);

    // Nothing may be grabbed from here to the count: see `PaintCounter`. The
    // drag state being cleared is not the same thing as the labels coming off
    // the screen, and this is the half of "it goes on release" that a
    // photograph cannot ask about.
    //
    // Two things ask for that repaint, and this counts the pair rather than
    // either one: the `Drag::Move` arm of mouseReleaseEvent() calls
    // `viewport()->update()`, and the `setFeedback(QString())` just above it
    // calls it too whenever a move left any feedback text set. Deleting one of
    // them on its own leaves this green, which was checked — so neither is
    // dead code on the strength of this test passing. The explicit one is what
    // carries a move that set no feedback, and it is the one still standing if
    // the feedback text ever stops being set during a drag.
    PaintCounter counter(vp);
    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier,
                        QPoint(qRound(mid.box.center().x()), qRound(mid.box.center().y())));
    QApplication::processEvents();
    QVERIFY2(counter.painted >= 1,
             "the move's release cleared the drag and asked for no repaint, so both labels "
             "stay on the canvas until something else happens to repaint it");
    QCOMPARE(canvas->sizingReadout().painted, 0);
}

QTEST_MAIN(TestReadout)
#include "tst_readout.moc"

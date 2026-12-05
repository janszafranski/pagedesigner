// The drag feedback line, on the Hintline where it can be read (JAN-375).
//
// `CanvasView::toolFeedback()` has been computed by every drag on this canvas
// since `P4` — a dozen `setFeedback()` calls across CanvasView.cpp,
// CanvasTools.cpp, CanvasPictures.cpp and CanvasColour.cpp — and nothing in the
// window put it anywhere a person looks. The canvas drew a small box beside the
// pointer, which is under the hand holding the mouse and is anchored to
// `QCursor::pos()` rather than to the drag; the Hintline, which is where X9
// reports tool feedback and `CanvasView::hint()` already delivers a line, never
// saw it. So the parity box read ticked off a getter.
//
// The question this file asks is therefore not "was the string computed".
// tst_window already asks that, and asking only that is what let the feature
// sit dead for four phases. It is "could Jan read it". Every gesture here is
// press → move → move → release on a real window through the real handlers, and
// three frames of the Hintline are photographed: idle, with the button held,
// and after the button came up. Both the text and the pixels are checked —
// a QLabel handed the right string while it is hidden, elided to nothing or
// sized to zero passes every check except the photograph.
//
// The line is *borrowed*, not taken: the hint the tool put there has to come
// back when the drag ends, because a Hintline stuck on "37°" after the gesture
// is over is its own fault. Whichever of the two spoke last holds the line, and
// the last case here is why that is not a priority ordering.

#include "Tokens.h"
#include "UiSpec.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QGuiApplication>
#include <QImage>
#include <QLabel>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace Doc;

namespace {

/** How many pixels of @a a and @a b differ, or -1 when the two photographs are
 *  not even the same size — which would make the comparison meaningless rather
 *  than negative. */
int differing(const QImage &a, const QImage &b)
{
    if (a.size() != b.size() || a.isNull())
        return -1;
    int n = 0;
    for (int y = 0; y < a.height(); ++y) {
        for (int x = 0; x < a.width(); ++x) {
            if (a.pixel(x, y) != b.pixel(x, y))
                ++n;
        }
    }
    return n;
}

/** An angle as the Rotate tool reports it: a whole number of degrees and the
 *  degree sign, and nothing else on the line. */
bool looksLikeAnAngle(const QString &text)
{
    static const QRegularExpression angle(QStringLiteral("^-?\\d+°$"));
    return angle.match(text).hasMatch();
}

} // namespace

class TestHintline : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void theHintlineStartsOnTheToolsOwnHint();
    void aRotateDragPutsTheAngleOnTheHintline();
    void aShapeSliderPutsItsParameterOnTheHintline();
    void aCommandsReadoutDoesNotSilenceEveryHintAfterIt();

private:
    /** A shown window with a publication, the page fitted, snapping off — so a
     *  drag turns the object by what the drag says and nothing quietly moves a
     *  corner by six. */
    void openWindow(MainWindow *w) const;
    /** The Hintline's label into @a out, having checked it is a surface and
     *  not a formality: on screen, and big enough for a line of text. */
    void hintline(MainWindow *w, QLabel **out) const;
    /** A Smart Shape to drag, selected. */
    QString shape(MainWindow *w, const QString &shapeId, const QRectF &box) const;

    QTemporaryDir m_dir;
};

void TestHintline::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-hintline-test"));
    // The window is built out of the specification, so a test that could not
    // load it would be testing nothing.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    qInfo("hintline: driving real drags on the %s platform plugin",
          qPrintable(QGuiApplication::platformName()));
}

void TestHintline::init()
{
    QSettings().clear();
}

void TestHintline::openWindow(MainWindow *w) const
{
    w->resize(1200, 900);
    w->show();
    QVERIFY(QTest::qWaitForWindowExposed(w));
    w->canvas()->zoomToFitPage();
    w->canvas()->setViewOption(QStringLiteral("snapping"), false);
    QApplication::processEvents();
}

void TestHintline::hintline(MainWindow *w, QLabel **out) const
{
    QLabel *bar = w->findChild<QLabel *>(QStringLiteral("hintBar"));
    QVERIFY2(bar, "the window has no #hintBar");
    // All three have to hold for the photographs below to mean anything. A
    // hidden or zero-height label handed the right string is the exact shape
    // this fault had.
    QVERIFY2(bar->isVisible(), "the Hintline is not on screen");
    QVERIFY2(bar->width() >= 80 && bar->height() >= 8,
             qPrintable(QStringLiteral("the Hintline came up %1×%2, which has no room for a "
                                       "line of text")
                            .arg(bar->width())
                            .arg(bar->height())));
    *out = bar;
}

QString TestHintline::shape(MainWindow *w, const QString &shapeId, const QRectF &box) const
{
    PageObject o;
    o.type = ObjectType::SmartShape;
    o.shapeId = shapeId;
    o.shapeParameters = Doc::Shapes::defaults(shapeId);
    o.box = box;
    o.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
    const QString id = w->publication()->addObject(o);
    w->canvas()->setSelection({id});
    return id;
}

// ------------------------------------------------------------------ the line

void TestHintline::theHintlineStartsOnTheToolsOwnHint()
{
    MainWindow w;
    openWindow(&w);
    QLabel *bar = nullptr;
    hintline(&w, &bar);
    QVERIFY(bar);

    // Choosing a tool writes that tool's hint, and the specification is where
    // the wording comes from — so this is the line a drag has to give back.
    w.setTool(QStringLiteral("rotate"));
    QCOMPARE(w.hintText(), UiSpec::toolHint(QStringLiteral("rotate")));
    QVERIFY(!w.hintText().isEmpty());
    QVERIFY(w.canvas()->toolFeedback().isEmpty());
}

void TestHintline::aRotateDragPutsTheAngleOnTheHintline()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    QLabel *bar = nullptr;
    hintline(&w, &bar);
    QVERIFY(bar);

    const QRectF box(200, 200, 200, 100);
    shape(&w, QStringLiteral("rectangle"), box);
    w.setTool(QStringLiteral("rotate"));
    const QString resting = w.hintText();
    QCOMPARE(resting, UiSpec::toolHint(QStringLiteral("rotate")));

    const QImage idle = bar->grab().toImage();
    QVERIFY2(!idle.isNull(), "the Hintline photographed as nothing before the drag");

    // Clear of the box, so the press cannot be mistaken for a shear handle or
    // for a grab of the pivot crosshair, and well away from the centre of
    // rotation so the angle it starts from is unambiguous.
    const QPointF from(520, 200);
    const QPointF to(320, 420);
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(from).toPoint());
    // Several moves rather than one jump: a canvas can begin a drag on the
    // second move, and a real hand never teleports either.
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, canvas->toViewport(from + (to - from) * step / 4).toPoint());
        QApplication::processEvents();
    }

    const QString held = w.hintText();
    const QImage mid = bar->grab().toImage();

    // The canvas computed an angle...
    const QString computed = canvas->toolFeedback();
    QVERIFY2(looksLikeAnAngle(computed),
             qPrintable(QStringLiteral("the canvas's feedback mid-rotate is “%1”, "
                                       "which is not an angle")
                            .arg(computed)));
    QVERIFY2(computed != QStringLiteral("0°"),
             "the drag turned the object by nothing, so this run proves nothing");
    // ...and the Hintline is showing that angle and not the tool's hint.
    QCOMPARE(held, computed);
    QVERIFY2(held != resting,
             qPrintable(QStringLiteral("the Hintline still reads “%1” while a "
                                       "rotate drag is in progress")
                            .arg(held)));

    // And in pixels, which is the claim no amount of bookkeeping can make.
    const int appeared = differing(mid, idle);
    QVERIFY2(appeared > 0,
             qPrintable(QStringLiteral("the Hintline reads “%1” but not one pixel "
                                       "of it changed when the drag started (photograph "
                                       "%2×%3)")
                            .arg(held)
                            .arg(mid.width())
                            .arg(mid.height())));
    QVERIFY2(appeared >= 20,
             qPrintable(QStringLiteral("only %1 pixels of the Hintline changed, which is too "
                                       "few to be a line of text")
                            .arg(appeared)));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, canvas->toViewport(to).toPoint());
    QApplication::processEvents();

    // The line goes back to the hint it borrowed, string and pixels both.
    QVERIFY(canvas->toolFeedback().isEmpty());
    QCOMPARE(w.hintText(), resting);
    const QImage after = bar->grab().toImage();
    QCOMPARE(differing(after, idle), 0);

    qInfo("hintline: rotate read \"%s\" on a %dx%d Hintline, %d pixels of it, and gave the "
          "line back on release",
          qPrintable(held), bar->width(), bar->height(), appeared);
}

void TestHintline::aShapeSliderPutsItsParameterOnTheHintline()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QWidget *vp = canvas->viewport();
    QLabel *bar = nullptr;
    hintline(&w, &bar);
    QVERIFY(bar);

    // The Triangle's one parameter, "Apex", slides its handle along the top
    // edge of the box — the second gesture JAN-375 names, and the one that
    // reports a word and a percentage rather than a number and a unit.
    const QRectF box(200, 200, 300, 200);
    const QString id = shape(&w, QStringLiteral("triangle"), box);
    w.setTool(QStringLiteral("pointer"));
    const QString resting = w.hintText();

    const PageObject *o = w.publication()->object(id);
    QVERIFY(o);
    QPointF handle;
    QVERIFY2(Doc::Shapes::handle(o->shapeId, box.size(), o->shapeParameters, 0, &handle),
             "the Triangle has lost its Apex parameter");

    const QImage idle = bar->grab().toImage();

    const QPointF from = box.topLeft() + handle;
    const QPointF to = from + QPointF(box.width() * 0.4, 0);
    QTest::mousePress(vp, Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(from).toPoint());
    for (int step = 1; step <= 4; ++step) {
        QTest::mouseMove(vp, canvas->toViewport(from + (to - from) * step / 4).toPoint());
        QApplication::processEvents();
    }

    const QString held = w.hintText();
    const QImage mid = bar->grab().toImage();

    QVERIFY2(held.startsWith(QStringLiteral("Apex ")) && held.endsWith(QLatin1Char('%')),
             qPrintable(QStringLiteral("the Hintline reads “%1” while the Apex "
                                       "slider is being dragged")
                            .arg(held)));
    QCOMPARE(held, canvas->toolFeedback());
    const int appeared = differing(mid, idle);
    QVERIFY2(appeared >= 20,
             qPrintable(QStringLiteral("%1 pixels of the Hintline changed when the slider "
                                       "moved")
                            .arg(appeared)));

    QTest::mouseRelease(vp, Qt::LeftButton, Qt::NoModifier, canvas->toViewport(to).toPoint());
    QApplication::processEvents();
    QVERIFY(canvas->toolFeedback().isEmpty());
    QCOMPARE(w.hintText(), resting);
    QCOMPARE(differing(bar->grab().toImage(), idle), 0);

    qInfo("hintline: the Apex slider read \"%s\"", qPrintable(held));
}

void TestHintline::aCommandsReadoutDoesNotSilenceEveryHintAfterIt()
{
    MainWindow w;
    openWindow(&w);
    CanvasView *canvas = w.canvas();
    QLabel *bar = nullptr;
    hintline(&w, &bar);
    QVERIFY(bar);

    w.setTool(QStringLiteral("rotate"));
    const QString resting = w.hintText();

    // §13.4's row and column insertion is the one readout that reports a
    // *command* rather than a drag, so it has no release to clear it — it sits
    // on `toolFeedback()` until the next gesture or tool change. A Hintline
    // that let the readout outrank hints would therefore go deaf from here to
    // the end of the session, which is a worse fault than the one being fixed.
    canvas->showFeedback(QStringLiteral("+2 rows \u00b7 6 \u00d7 3"));
    QCOMPARE(w.hintText(), QStringLiteral("+2 rows \u00b7 6 \u00d7 3"));

    canvas->hint(QStringLiteral("A line from somewhere else entirely."));
    QCOMPARE(w.hintText(), QStringLiteral("A line from somewhere else entirely."));

    // And the line the next gesture hands back is that one, not the readout it
    // displaced and not the tool hint from before it.
    canvas->showFeedback(QStringLiteral("37\u00b0"));
    QCOMPARE(w.hintText(), QStringLiteral("37\u00b0"));
    canvas->showFeedback(QString());
    QCOMPARE(w.hintText(), QStringLiteral("A line from somewhere else entirely."));
    QVERIFY(w.hintText() != resting);
}

QTEST_MAIN(TestHintline)
#include "tst_hintline.moc"

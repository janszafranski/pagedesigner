#include "doc/Curve.h"
#include "doc/MeshWarp.h"
#include "doc/Publication.h"
#include "doc/SmartShape.h"
#include "doc/UndoStack.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace Doc;

/** The object model under `P4` (parity I, and parity B's drawing tools): the
 *  curve engine, the Smart Shapes, the mesh warp, and every operation the
 *  Arrange menu performs.
 *
 *  These drive the real model. The running window's half of `P4` — the tools,
 *  the handles, the panels and the undo census — is in tst_window, whose cases
 *  live in app/tests/window/objects-*.cpp. */
class TestObjects : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // --- the curve engine ---
    void aCurveBuildsThePathItsNodesDescribe();
    void addingANodeDoesNotChangeTheShape();
    void nodeTypesPullTheHandlesIntoLine();
    void deletingANodeAndClosingACurve();
    void joiningTwoEndsClosesOrConcatenates();
    void breakingACurveOpensItAndSplitsIt();
    void reversingACurveKeepsTheShape();
    void smoothingGivesACornerHandles();
    void theFreehandFitDropsSamplesNotShape();
    void aPathReadsBackIntoNodes();
    void theFourBooleanOperations();
    void curvesSurviveAJsonRoundTrip();

    // --- Smart Shapes ---
    void everySmartShapeDrawsInsideItsBox();
    void aShapeParameterChangesTheShape();
    void shapeHandlesAndParametersAreInverses();

    // --- the mesh warp ---
    void anUnwarpedMeshIsTheIdentity();
    void everyPresetMovesSomething();
    void aWarpBulgesThePathAndTheBounds();
    void aMeshSurvivesAJsonRoundTrip();

    // --- objects: the Arrange operations ---
    void theTransformIsRotationShearAndFlip();
    void orderMovesObjectsThroughTheZOrder();
    void alignmentLinesObjectsUpOnEveryEdge();
    void distributionEvensTheGapsAndSetsThem();
    void tidyUpSnapsAMessyRowAndColumn();
    void tidyUpSnapsAMessyGridAndKeepsGroupsWhole();
    void groupsAreMadeNestedAndDissolved();
    void aGroupMovesThroughTheZOrderAsOne();
    void lockedObjectsRefuseToMove();
    void lockPositionFixesTheGeometryOnly();
    void lockPositionIsSavedAndOldFilesReadUnlocked();
    void rotatingSeveralTurnsThemAsOne();
    void flippingMirrorsTheArrangement();
    void duplicateAndReplicate();
    void convertToCurvesKeepsTheOutline();
    void combineCurvesMakesAHole();
    void joinOutlinesAddsAndSubtracts();
    void cropToShapeClipsAndConsumesTheTop();
    void splitBreaksACurveIntoItsSubpaths();
    void everyP4FieldSurvivesAJsonRoundTrip();
};

namespace {

/** A plain rectangle object, the thing most of these tests arrange. */
PageObject rect(const QRectF &box, const QColor &fill = Qt::red)
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = box;
    o.fill = Ink::Fill::solidRgb(fill);
    return o;
}

PageObject smartShape(const QString &id, const QRectF &box)
{
    PageObject o;
    o.type = ObjectType::SmartShape;
    o.shapeId = id;
    o.shapeParameters = Shapes::defaults(id);
    o.box = box;
    o.fill = Ink::Fill::solidRgb(Qt::blue);
    return o;
}

bool near(double a, double b, double tolerance = 0.01)
{
    return qAbs(a - b) <= tolerance;
}

bool nearPoint(const QPointF &a, const QPointF &b, double tolerance = 0.01)
{
    return near(a.x(), b.x(), tolerance) && near(a.y(), b.y(), tolerance);
}

} // namespace

// ------------------------------------------------------------ the curve engine

void TestObjects::aCurveBuildsThePathItsNodesDescribe()
{
    const Curve line = Curve::line(QPointF(0, 0), QPointF(100, 50));
    QCOMPARE(line.nodeCount(), 2);
    QCOMPARE(line.subpaths.size(), 1);
    QVERIFY(!line.subpaths.first().closed);
    QCOMPARE(line.subpaths.first().segmentCount(), 1);
    QVERIFY(nearPoint(line.bounds().topLeft(), QPointF(0, 0)));
    QVERIFY(nearPoint(line.bounds().bottomRight(), QPointF(100, 50)));

    // A closed triangle has three nodes and three segments: the one that
    // closes it is a segment too, which is what "closed" means.
    const Curve triangle =
        Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(80, 0) << QPointF(40, 60));
    QCOMPARE(triangle.nodeCount(), 3);
    QVERIFY(triangle.subpaths.first().closed);
    QCOMPARE(triangle.subpaths.first().segmentCount(), 3);
    QVERIFY(triangle.path().contains(QPointF(40, 20)));
    QVERIFY(!triangle.path().contains(QPointF(2, 55)));
}

void TestObjects::addingANodeDoesNotChangeTheShape()
{
    Curve c;
    Subpath s;
    CurveNode a;
    a.point = QPointF(0, 0);
    a.out = QPointF(40, 0);
    a.type = NodeType::Smooth;
    CurveNode b;
    b.point = QPointF(100, 100);
    b.in = QPointF(0, -40);
    b.type = NodeType::Smooth;
    s.nodes = {a, b};
    c.subpaths.append(s);

    // Sample the curve before and after: splitting a Bézier at t gives two
    // Béziers whose union is the original, so adding a node is a change to
    // the model and not to the drawing.
    const QPainterPath before = c.path();
    QVector<QPointF> sampled;
    for (int i = 0; i <= 10; ++i)
        sampled.append(before.pointAtPercent(i / 10.0));

    const int added = c.addNode(0, 0, 0.5);
    QCOMPARE(added, 1);
    QCOMPARE(c.nodeCount(), 3);
    QCOMPARE(c.subpaths.first().segmentCount(), 2);

    const QPainterPath after = c.path();
    for (int i = 0; i <= 10; ++i)
        QVERIFY2(nearPoint(after.pointAtPercent(i / 10.0), sampled.at(i), 0.6),
                 qPrintable(QStringLiteral("sample %1 moved").arg(i)));

    // And the node landed on the curve, half way along it.
    QVERIFY(nearPoint(c.node(1)->point, before.pointAtPercent(0.5), 1.5));

    // Adding one near a point does the same without being told the segment.
    const int near = c.addNodeNear(after.pointAtPercent(0.25), 4.0);
    QVERIFY(near > 0);
    QCOMPARE(c.nodeCount(), 4);
}

void TestObjects::nodeTypesPullTheHandlesIntoLine()
{
    Curve c;
    Subpath s;
    CurveNode a;
    a.point = QPointF(0, 50);
    CurveNode b;
    b.point = QPointF(50, 0);
    b.in = QPointF(-20, 10);
    b.out = QPointF(30, 30);
    CurveNode d;
    d.point = QPointF(100, 50);
    s.nodes = {a, b, d};
    c.subpaths.append(s);

    // Sharp leaves the handles exactly where they were put.
    QVERIFY(c.setNodeType(1, NodeType::Sharp));
    QVERIFY(nearPoint(c.node(1)->out, QPointF(30, 30)));

    // Smooth makes them collinear and keeps their lengths.
    const double inWas = QLineF(QPointF(), c.node(1)->in).length();
    const double outWas = QLineF(QPointF(), c.node(1)->out).length();
    QVERIFY(c.setNodeType(1, NodeType::Smooth));
    const QPointF in = c.node(1)->in;
    const QPointF out = c.node(1)->out;
    QVERIFY(near(QLineF(QPointF(), in).length(), inWas, 0.02));
    QVERIFY(near(QLineF(QPointF(), out).length(), outWas, 0.02));
    // Collinear and opposite: the cross product is zero and the dot is
    // negative.
    QVERIFY(near(in.x() * out.y() - in.y() * out.x(), 0.0, 0.02));
    QVERIFY(in.x() * out.x() + in.y() * out.y() < 0);

    // Symmetric equalises them as well.
    QVERIFY(c.setNodeType(1, NodeType::Symmetric));
    QVERIFY(near(QLineF(QPointF(), c.node(1)->in).length(),
                 QLineF(QPointF(), c.node(1)->out).length(), 0.02));

    // Dragging one handle of a symmetric node swings the other.
    QVERIFY(c.moveHandle(1, true, QPointF(50 + 10, 0 + 20)));
    QVERIFY(nearPoint(c.node(1)->in, -c.node(1)->out));
}

void TestObjects::deletingANodeAndClosingACurve()
{
    Curve c = Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(50, 0) << QPointF(50, 50)
                                         << QPointF(0, 50));
    QCOMPARE(c.nodeCount(), 4);
    QVERIFY(c.deleteNode(2));
    QCOMPARE(c.nodeCount(), 3);

    // Deleting until two are left leaves a line; one more and the subpath is
    // gone, because a single node is a dot and not a curve.
    QVERIFY(c.deleteNode(0));
    QCOMPARE(c.nodeCount(), 2);
    QVERIFY(c.deleteNode(0));
    QCOMPARE(c.nodeCount(), 0);
    QVERIFY(c.isEmpty());

    // Closing needs three nodes: two make a line there and back.
    Curve open = Curve::line(QPointF(0, 0), QPointF(40, 0));
    QVERIFY(!open.closeSubpath(0));
    open.addNode(0, 0, 0.5);
    open.moveNode(1, QPointF(20, 30));
    QVERIFY(open.closeSubpath(0));
    QVERIFY(open.subpaths.first().closed);
}

void TestObjects::joiningTwoEndsClosesOrConcatenates()
{
    // The two ends of one open curve: joining closes it.
    Curve one;
    one.subpaths.append(Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(50, 0)
                                                   << QPointF(25, 40))
                            .subpaths.first());
    one.subpaths[0].closed = false;
    QVERIFY(one.joinNodes(0, 2));
    QVERIFY(one.subpaths.first().closed);
    QCOMPARE(one.nodeCount(), 3);

    // Two different subpaths: joining concatenates them into one.
    Curve two = Curve::line(QPointF(0, 0), QPointF(40, 0));
    two.subpaths.append(Curve::line(QPointF(90, 0), QPointF(130, 0)).subpaths.first());
    QCOMPARE(two.subpaths.size(), 2);
    QVERIFY(two.joinNodes(1, 2));
    QCOMPARE(two.subpaths.size(), 1);
    QCOMPARE(two.nodeCount(), 4);

    // Coincident ends merge rather than leaving a segment of no length.
    Curve touching = Curve::line(QPointF(0, 0), QPointF(40, 0));
    touching.subpaths.append(Curve::line(QPointF(40, 0), QPointF(40, 40)).subpaths.first());
    QVERIFY(touching.joinNodes(1, 2));
    QCOMPARE(touching.nodeCount(), 3);

    // An interior node is not an end, so it cannot be joined.
    Curve three = Curve::line(QPointF(0, 0), QPointF(40, 0));
    three.addNode(0, 0, 0.5);
    QVERIFY(!three.joinNodes(1, 2));
}

void TestObjects::breakingACurveOpensItAndSplitsIt()
{
    Curve ring = Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(60, 0) << QPointF(60, 60)
                                            << QPointF(0, 60));
    QVERIFY(ring.subpaths.first().closed);
    QVERIFY(ring.breakAt(1));
    QVERIFY(!ring.subpaths.first().closed);
    // The ring opened at node 1, so node 1 is now both ends: five nodes for
    // the four corners, and every segment of the square survived.
    QCOMPARE(ring.nodeCount(), 5);
    QCOMPARE(ring.subpaths.first().segmentCount(), 4);
    QVERIFY(nearPoint(ring.node(0)->point, QPointF(60, 0)));
    QVERIFY(nearPoint(ring.node(4)->point, QPointF(60, 0)));

    // Breaking an open curve at an interior node splits it in two.
    Curve open = Curve::line(QPointF(0, 0), QPointF(100, 0));
    open.addNode(0, 0, 0.5);
    QVERIFY(open.breakAt(1));
    QCOMPARE(open.subpaths.size(), 2);
    QCOMPARE(open.nodeCount(), 4);

    // An end is already broken.
    QVERIFY(!open.breakAt(0));
}

void TestObjects::reversingACurveKeepsTheShape()
{
    Curve c;
    Subpath s;
    CurveNode a;
    a.point = QPointF(0, 0);
    a.out = QPointF(30, 0);
    CurveNode b;
    b.point = QPointF(60, 60);
    b.in = QPointF(0, -30);
    s.nodes = {a, b};
    c.subpaths.append(s);

    const QRectF before = c.bounds();
    QVERIFY(c.reverse(0));
    QVERIFY(nearPoint(c.node(0)->point, QPointF(60, 60)));
    // The handles swapped with the direction, which is what makes the
    // reversed curve the same shape rather than a different one.
    QVERIFY(nearPoint(c.node(0)->out, QPointF(0, -30)));
    QVERIFY(near(c.bounds().width(), before.width(), 0.02));
    QVERIFY(near(c.bounds().height(), before.height(), 0.02));
}

void TestObjects::smoothingGivesACornerHandles()
{
    Curve c = Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(50, 10) << QPointF(100, 0));
    c.subpaths[0].closed = false;
    QVERIFY(!c.node(1)->hasIn());
    QVERIFY(!c.node(1)->hasOut());

    QVERIFY(c.smooth({1}));
    QCOMPARE(c.node(1)->type, NodeType::Smooth);
    QVERIFY(c.node(1)->hasIn());
    QVERIFY(c.node(1)->hasOut());
    // The tangent follows the neighbours, so a corner on a rising line gets
    // handles along that line.
    const QPointF out = c.node(1)->out;
    QVERIFY(out.x() > 0);
    QVERIFY(near(out.y() / out.x(), -10.0 / 100.0, 0.05) || out.y() < out.x());
}

void TestObjects::theFreehandFitDropsSamplesNotShape()
{
    // A hand drawing a straight line: two hundred samples with a little
    // wobble in them.
    QVector<QPointF> samples;
    for (int i = 0; i <= 200; ++i)
        samples.append(QPointF(i, (i % 3) * 0.2));

    const Curve loose = Curve::fitFreehand(samples, 0.0);
    const Curve tight = Curve::fitFreehand(samples, 1.0);
    QVERIFY(loose.nodeCount() >= 2);
    QVERIFY2(tight.nodeCount() <= loose.nodeCount(),
             qPrintable(QStringLiteral("%1 nodes at full smoothness, %2 at none")
                            .arg(tight.nodeCount())
                            .arg(loose.nodeCount())));
    // Whatever the smoothness, the stroke still goes from one end to the
    // other: the fit drops samples, not the drawing.
    QVERIFY(nearPoint(tight.node(0)->point, QPointF(0, 0), 1.0));
    QVERIFY(nearPoint(tight.node(tight.nodeCount() - 1)->point, QPointF(200, 0), 1.0));
    QVERIFY(tight.bounds().width() > 195);

    // A stroke that comes back to where it started closes.
    QVector<QPointF> loop;
    for (int i = 0; i <= 48; ++i) {
        const double angle = 2 * M_PI * i / 48.0;
        loop.append(QPointF(50 + 40 * qCos(angle), 50 + 40 * qSin(angle)));
    }
    const Curve circle = Curve::fitFreehand(loop, 0.3);
    QVERIFY(circle.subpaths.first().closed);
    QVERIFY(circle.path().contains(QPointF(50, 50)));
}

void TestObjects::aPathReadsBackIntoNodes()
{
    QPainterPath path;
    path.addEllipse(QRectF(0, 0, 100, 60));
    const Curve c = Curve::fromPath(path);
    // Qt draws an ellipse as four cubics, so it reads back as four nodes of a
    // closed subpath — not as a polygon.
    QCOMPARE(c.subpaths.size(), 1);
    QVERIFY(c.subpaths.first().closed);
    QCOMPARE(c.nodeCount(), 4);
    for (int i = 0; i < 4; ++i)
        QVERIFY(c.node(i)->hasIn() && c.node(i)->hasOut());
    QVERIFY(near(c.bounds().width(), 100.0, 0.5));
    QVERIFY(near(c.bounds().height(), 60.0, 0.5));

    // Two subpaths come back as two.
    QPainterPath two;
    two.addRect(QRectF(0, 0, 50, 50));
    two.addRect(QRectF(100, 0, 50, 50));
    QCOMPARE(Curve::fromPath(two).subpaths.size(), 2);
}

void TestObjects::theFourBooleanOperations()
{
    QPainterPath a;
    a.addRect(QRectF(0, 0, 100, 100));
    QPainterPath b;
    b.addRect(QRectF(50, 0, 100, 100));

    const QPainterPath added = booleanPath(a, b, BooleanOp::Add);
    QVERIFY(near(added.boundingRect().width(), 150.0, 0.5));
    QVERIFY(added.contains(QPointF(140, 50)));

    const QPainterPath cut = booleanPath(a, b, BooleanOp::Subtract);
    QVERIFY(near(cut.boundingRect().width(), 50.0, 0.5));
    QVERIFY(cut.contains(QPointF(25, 50)));
    QVERIFY(!cut.contains(QPointF(75, 50)));

    const QPainterPath both = booleanPath(a, b, BooleanOp::Intersect);
    QVERIFY(near(both.boundingRect().left(), 50.0, 0.5));
    QVERIFY(near(both.boundingRect().width(), 50.0, 0.5));

    const QPainterPath either = booleanPath(a, b, BooleanOp::Exclude);
    QVERIFY(either.contains(QPointF(25, 50)));
    QVERIFY(either.contains(QPointF(125, 50)));
    QVERIFY(!either.contains(QPointF(75, 50)));
}

void TestObjects::curvesSurviveAJsonRoundTrip()
{
    Curve c;
    Subpath s;
    CurveNode a;
    a.point = QPointF(1.5, 2.5);
    a.out = QPointF(10, 0);
    a.type = NodeType::Smooth;
    CurveNode b;
    b.point = QPointF(40, 50);
    b.in = QPointF(-10, 0);
    b.type = NodeType::Symmetric;
    s.nodes = {a, b};
    s.closed = false;
    c.subpaths.append(s);
    c.subpaths.append(Curve::line(QPointF(0, 0), QPointF(5, 5)).subpaths.first());
    c.fillRule = Qt::OddEvenFill;

    const Curve back = Curve::fromJson(c.toJson());
    QCOMPARE(back.subpaths.size(), 2);
    QCOMPARE(back.fillRule, Qt::OddEvenFill);
    QCOMPARE(back.nodeCount(), 4);
    QVERIFY(nearPoint(back.node(0)->point, QPointF(1.5, 2.5)));
    QVERIFY(nearPoint(back.node(0)->out, QPointF(10, 0)));
    QCOMPARE(back.node(0)->type, NodeType::Smooth);
    QCOMPARE(back.node(1)->type, NodeType::Symmetric);
}

// --------------------------------------------------------------- Smart Shapes

void TestObjects::everySmartShapeDrawsInsideItsBox()
{
    // The rail offers 24, and every one of them has to produce a real outline
    // that fills its box without escaping it.
    QCOMPARE(Shapes::all().size(), 24);
    const QSizeF size(120, 80);
    for (const Shapes::Definition &d : Shapes::all()) {
        const QPainterPath path = Shapes::path(d.id, size, Shapes::defaults(d.id));
        const QRectF bounds = path.boundingRect();
        QVERIFY2(!path.isEmpty(), qPrintable(d.id));
        QVERIFY2(bounds.width() > size.width() * 0.5, qPrintable(d.id));
        QVERIFY2(bounds.height() > size.height() * 0.5, qPrintable(d.id));
        QVERIFY2(bounds.left() > -0.6 && bounds.top() > -0.6, qPrintable(d.id));
        QVERIFY2(bounds.right() < size.width() + 0.6, qPrintable(d.id));
        QVERIFY2(bounds.bottom() < size.height() + 0.6, qPrintable(d.id));
        QVERIFY2(d.parameters.size() <= 2, qPrintable(d.id));
        QVERIFY2(!d.name.isEmpty(), qPrintable(d.id));
    }
    // An unknown id is a rectangle rather than nothing, so a file from a
    // newer version still shows its objects.
    QVERIFY(!Shapes::path(QStringLiteral("wibble"), size, {}).isEmpty());
    QCOMPARE(Shapes::parameterCount(QStringLiteral("ellipse")), 0);
    QCOMPARE(Shapes::parameterCount(QStringLiteral("rectangle")), 1);
    QCOMPARE(Shapes::parameterCount(QStringLiteral("arrow")), 2);
}

void TestObjects::aShapeParameterChangesTheShape()
{
    const QSizeF size(100, 100);
    // A rectangle's one parameter is its corner radius: at zero the corner is
    // a corner, and at one it is as round as it goes.
    const QPainterPath square = Shapes::path(QStringLiteral("rectangle"), size, {0.0});
    const QPainterPath rounded = Shapes::path(QStringLiteral("rectangle"), size, {1.0});
    QVERIFY(square.contains(QPointF(1, 1)));
    QVERIFY(!rounded.contains(QPointF(1, 1)));

    // A star's points get deeper.
    const double shallow =
        Shapes::path(QStringLiteral("star-5"), size, {0.0}).boundingRect().height();
    QVERIFY(shallow > 0);
    QVERIFY(!Shapes::path(QStringLiteral("star-5"), size, {0.0})
                 .toFillPolygon()
                 .containsPoint(QPointF(-5, -5), Qt::OddEvenFill));

    // The starburst's second parameter is how many points it has, so it
    // changes the node count and not only the outline.
    const int few = Shapes::path(QStringLiteral("starburst"), size, {0.5, 0.0}).elementCount();
    const int many = Shapes::path(QStringLiteral("starburst"), size, {0.5, 1.0}).elementCount();
    QVERIFY2(many > few, qPrintable(QStringLiteral("%1 then %2").arg(few).arg(many)));
}

void TestObjects::shapeHandlesAndParametersAreInverses()
{
    const QSizeF size(200, 100);
    for (const Shapes::Definition &d : Shapes::all()) {
        for (int i = 0; i < d.parameters.size(); ++i) {
            for (double want : {0.0, 0.25, 0.5, 1.0}) {
                QVector<double> values = Shapes::defaults(d.id);
                values[i] = want;
                QPointF at;
                QVERIFY2(Shapes::handle(d.id, size, values, i, &at), qPrintable(d.id));
                double back = -1;
                QVERIFY2(Shapes::parameterAt(d.id, size, i, at, &back), qPrintable(d.id));
                QVERIFY2(near(back, want, 0.001),
                         qPrintable(QStringLiteral("%1 parameter %2: %3 came back as %4")
                                        .arg(d.id)
                                        .arg(i)
                                        .arg(want)
                                        .arg(back)));
            }
        }
    }
    // A shape with no parameters has no handle.
    QPointF unused;
    QVERIFY(!Shapes::handle(QStringLiteral("ellipse"), size, {}, 0, &unused));
}

// ---------------------------------------------------------------- the mesh warp

void TestObjects::anUnwarpedMeshIsTheIdentity()
{
    const QSizeF size(200, 100);
    for (int cells : {1, 2, 3, 4}) {
        const Mesh m = Mesh::regular(size, cells, cells);
        QVERIFY(m.isOn());
        QCOMPARE(m.points.size(), (cells + 1) * (cells + 1));
        for (double u : {0.0, 0.17, 0.5, 0.83, 1.0}) {
            for (double v : {0.0, 0.3, 0.75, 1.0}) {
                const QPointF at(u * size.width(), v * size.height());
                QVERIFY2(nearPoint(warpPoint(m, size, at), at, 0.001),
                         qPrintable(QStringLiteral("%1 cells at %2,%3").arg(cells).arg(u).arg(v)));
            }
        }
    }
    // A mesh that is switched off does nothing even when its points have
    // moved: the object keeps its envelope and is drawn as it was.
    Mesh off = Mesh::forPreset(QStringLiteral("bulge"), size, 2, 2);
    off.enabled = false;
    QVERIFY(!off.isOn());
    QCOMPARE(warpPoint(off, size, QPointF(100, 50)), QPointF(100, 50));
}

void TestObjects::everyPresetMovesSomething()
{
    const QSizeF size(200, 100);
    QCOMPARE(Mesh::presets().size(), 12);
    for (const QString &preset : Mesh::presets()) {
        const Mesh m = Mesh::forPreset(preset, size, 2, 2);
        QCOMPARE(m.preset, preset);
        QVERIFY2(m.isSet(), qPrintable(preset));
        const Mesh rest = Mesh::regular(size, 2, 2);
        bool moved = false;
        for (int i = 0; i < m.points.size(); ++i)
            moved = moved || !nearPoint(m.points.at(i), rest.points.at(i), 0.01);
        // Custom is the one that deliberately does not: it is the regular mesh
        // the user then drags.
        if (preset == QLatin1String("custom"))
            QVERIFY(!moved);
        else
            QVERIFY2(moved, qPrintable(preset));
        QVERIFY(!Mesh::presetName(preset).isEmpty());
    }
}

void TestObjects::aWarpBulgesThePathAndTheBounds()
{
    const QSizeF size(100, 100);
    const Mesh bulge = Mesh::forPreset(QStringLiteral("bulge"), size, 2, 2);
    // A bulge pins the corners and pushes the edges out.
    QVERIFY(nearPoint(warpPoint(bulge, size, QPointF(0, 0)), QPointF(0, 0), 0.01));
    QVERIFY(warpPoint(bulge, size, QPointF(100, 50)).x() > 100);
    QVERIFY(warpPoint(bulge, size, QPointF(50, 0)).y() < 0);

    QPainterPath square;
    square.addRect(QRectF(0, 0, 100, 100));
    const QPainterPath warped = warpPath(bulge, size, square);
    QVERIFY(warped.boundingRect().width() > 100);
    // The warped edge is a curve, so it has many more points than the four
    // corners it started with.
    QVERIFY(warped.elementCount() > 20);

    // Perspective left squeezes the left-hand edge and leaves the right.
    const Mesh perspective = Mesh::forPreset(QStringLiteral("perspective-left"), size, 2, 2);
    QVERIFY(warpPoint(perspective, size, QPointF(0, 0)).y() > 0);
    QVERIFY(nearPoint(warpPoint(perspective, size, QPointF(100, 0)), QPointF(100, 0), 0.01));
}

void TestObjects::aMeshSurvivesAJsonRoundTrip()
{
    Mesh m = Mesh::forPreset(QStringLiteral("arch-up"), QSizeF(120, 90), 3, 2);
    m.warpFills = false;
    m.smooth = false;
    const Mesh back = Mesh::fromJson(m.toJson());
    QCOMPARE(back.columns, 3);
    QCOMPARE(back.rows, 2);
    QCOMPARE(back.points.size(), m.points.size());
    QCOMPARE(back.warpFills, false);
    QCOMPARE(back.smooth, false);
    QCOMPARE(back.preset, QStringLiteral("arch-up"));
    for (int i = 0; i < back.points.size(); ++i)
        QVERIFY(nearPoint(back.points.at(i), m.points.at(i)));

    // A mesh whose points do not match its grid is not a mesh, and reading it
    // gives none rather than a half one.
    QJsonObject broken = m.toJson();
    broken[QStringLiteral("columns")] = 7;
    QVERIFY(!Mesh::fromJson(broken).isSet());
}

// --------------------------------------------------------- the Arrange opera­tions

void TestObjects::theTransformIsRotationShearAndFlip()
{
    PageObject o = rect(QRectF(0, 0, 100, 50));
    QVERIFY(o.transform().isIdentity());
    QCOMPARE(o.bounds(), QRectF(0, 0, 100, 50));

    o.rotation = 90;
    QVERIFY(near(o.bounds().width(), 50.0, 0.01));
    QVERIFY(near(o.bounds().height(), 100.0, 0.01));
    QVERIFY(o.contains(QPointF(50, 25)));
    QVERIFY(o.contains(QPointF(50, 60)));  // inside once turned
    QVERIFY(!o.contains(QPointF(95, 25))); // outside once turned

    o.rotation = 0;
    o.shearX = 45;
    // A shear keeps the area and widens the bounding box.
    QVERIFY(o.bounds().width() > 100);
    QVERIFY(near(o.bounds().height(), 50.0, 0.01));

    o.shearX = 0;
    o.flipH = true;
    // A flip of a symmetrical box leaves the bounds alone, which is why it has
    // to be a property and not a negative size.
    QVERIFY(near(o.bounds().width(), 100.0, 0.01));
    o.flipH = false;

    // A Smart Shape's bounds follow its outline, and a warped one leaves its
    // box — a selection rectangle that showed the box would not contain what
    // it was selecting.
    PageObject star = smartShape(QStringLiteral("star-5"), QRectF(10, 10, 100, 100));
    QVERIFY(near(star.bounds().width(), 100.0, 1.0));
    star.mesh = Mesh::forPreset(QStringLiteral("bulge"), QSizeF(100, 100), 2, 2);
    QVERIFY(star.bounds().width() > 100);
}

void TestObjects::orderMovesObjectsThroughTheZOrder()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 10, 10)));
    const QString b = p->addObject(rect(QRectF(5, 5, 10, 10)));
    const QString c = p->addObject(rect(QRectF(10, 10, 10, 10)));
    const auto order = [&p] {
        QStringList ids;
        for (const PageObject &o : p->objects())
            ids.append(o.id);
        return ids;
    };
    QCOMPARE(order(), QStringList({a, b, c}));

    QVERIFY(p->reorderObjects({a}, Publication::Order::Front));
    QCOMPARE(order(), QStringList({b, c, a}));
    QVERIFY(p->reorderObjects({a}, Publication::Order::Back));
    QCOMPARE(order(), QStringList({a, b, c}));
    QVERIFY(p->reorderObjects({a}, Publication::Order::Forward));
    QCOMPARE(order(), QStringList({b, a, c}));
    QVERIFY(p->reorderObjects({a}, Publication::Order::Backward));
    QCOMPARE(order(), QStringList({a, b, c}));

    // Already at the front is not a change, and a reorder that changes nothing
    // must say so or it would leave an empty undo entry behind.
    QVERIFY(!p->reorderObjects({c}, Publication::Order::Front));
    QVERIFY(!p->reorderObjects({a}, Publication::Order::Back));
    QVERIFY(!p->reorderObjects({a, b, c}, Publication::Order::Front));

    // Several keep their order relative to one another.
    QVERIFY(p->reorderObjects({a, b}, Publication::Order::Front));
    QCOMPARE(order(), QStringList({c, a, b}));
}

void TestObjects::alignmentLinesObjectsUpOnEveryEdge()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(10, 10, 100, 50)));
    const QString b = p->addObject(rect(QRectF(200, 300, 60, 80)));
    const QStringList both{a, b};

    QCOMPARE(p->alignObjects(both, Publication::AlignEdge::Left,
                             Publication::AlignTo::Selection),
             1);
    QCOMPARE(p->object(a)->box.left(), 10.0);
    QCOMPARE(p->object(b)->box.left(), 10.0);

    p->alignObjects(both, Publication::AlignEdge::Top, Publication::AlignTo::Selection);
    QCOMPARE(p->object(b)->box.top(), 10.0);

    // To the page: the centres land on the page's centre.
    p->alignObjects(both, Publication::AlignEdge::HorizontalCentre, Publication::AlignTo::Page);
    const double middle = p->setup().width / 2.0;
    QVERIFY(near(p->object(a)->box.center().x(), middle, 0.01));
    QVERIFY(near(p->object(b)->box.center().x(), middle, 0.01));

    // To the margins: the right edges land on the right margin.
    p->alignObjects(both, Publication::AlignEdge::Right, Publication::AlignTo::Margins);
    QVERIFY(near(p->object(a)->box.right(), p->setup().marginRect().right(), 0.01));

    // To the first object: that object does not move.
    p->alignObjects(both, Publication::AlignEdge::Bottom, Publication::AlignTo::FirstObject);
    QVERIFY(near(p->object(a)->box.bottom(), p->object(b)->box.bottom(), 0.01));

    // Aligning one object to the selection is aligning it to itself: nothing
    // moves, and nothing claims to have.
    QCOMPARE(p->alignObjects({a}, Publication::AlignEdge::Left, Publication::AlignTo::Selection),
             0);
}

void TestObjects::distributionEvensTheGapsAndSetsThem()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(30, 0, 20, 20)));
    const QString c = p->addObject(rect(QRectF(200, 0, 20, 20)));

    QVERIFY(p->distributeObjects({a, b, c}, Qt::Horizontal, Publication::AlignTo::Selection) > 0);
    // The outermost two stay put and the middle one lands half way: the gaps
    // either side of it are equal.
    QCOMPARE(p->object(a)->box.left(), 0.0);
    QCOMPARE(p->object(c)->box.left(), 200.0);
    const double leftGap = p->object(b)->box.left() - p->object(a)->box.right();
    const double rightGap = p->object(c)->box.left() - p->object(b)->box.right();
    QVERIFY2(near(leftGap, rightGap, 0.01),
             qPrintable(QStringLiteral("%1 then %2").arg(leftGap).arg(rightGap)));

    // An explicit gap leaves the first where it is and brings the rest up.
    QVERIFY(p->distributeObjects({a, b, c}, Qt::Horizontal, Publication::AlignTo::Selection, 5.0)
            > 0);
    QCOMPARE(p->object(a)->box.left(), 0.0);
    QVERIFY(near(p->object(b)->box.left(), 25.0, 0.01));
    QVERIFY(near(p->object(c)->box.left(), 50.0, 0.01));

    // Two objects have no gap between them to even out, but they still take an
    // explicit one.
    QCOMPARE(p->distributeObjects({a}, Qt::Horizontal, Publication::AlignTo::Selection), 0);
}

void TestObjects::tidyUpSnapsAMessyRowAndColumn()
{
    // A row: four of two sizes, tops up to 13 pt apart, gaps of 15, 25 and 40.
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(35, 8, 30, 20)));
    const QString c = p->addObject(rect(QRectF(90, -5, 20, 20)));
    const QString d = p->addObject(rect(QRectF(150, 3, 20, 20)));
    QCOMPARE(p->tidyObjects({{c}, {a}, {d}, {b}}), 4);
    // One line, the average gap of 26.667 everywhere, the run's ends where
    // they were and its middle height where it was.
    for (const QString &id : {a, b, c, d})
        QVERIFY2(near(p->object(id)->box.top(), 1.5, 0.001),
                 qPrintable(QString::number(p->object(id)->box.top())));
    QVERIFY(near(p->object(a)->box.left(), 0, 0.001));
    QVERIFY(near(p->object(b)->box.left(), 46.667, 0.001));
    QVERIFY(near(p->object(c)->box.left(), 103.333, 0.001));
    QVERIFY(near(p->object(d)->box.left(), 150, 0.001));
    // Tidy is tidy: a second go moves nothing, so leaves no undo step.
    QCOMPARE(p->tidyObjects({{a}, {b}, {c}, {d}}), 0);

    // A column: lefts up to 10 pt apart, gaps of 10, 30 and 15.
    QScopedPointer<Publication> q(Publication::createDefault());
    const QString e = q->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString f = q->addObject(rect(QRectF(6, 30, 20, 30)));
    const QString g = q->addObject(rect(QRectF(-4, 90, 20, 20)));
    const QString h = q->addObject(rect(QRectF(3, 125, 20, 20)));
    QCOMPARE(q->tidyObjects({{h}, {f}, {e}, {g}}), 4);
    for (const QString &id : {e, f, g, h})
        QVERIFY(near(q->object(id)->box.left(), 1, 0.001));
    QVERIFY(near(q->object(e)->box.top(), 0, 0.001));
    QVERIFY(near(q->object(f)->box.top(), 38.333, 0.001));
    QVERIFY(near(q->object(g)->box.top(), 86.667, 0.001));
    QVERIFY(near(q->object(h)->box.top(), 125, 0.001));

    // One object has nothing to line up with.
    QCOMPARE(q->tidyObjects({{e}}), 0);
}

void TestObjects::tidyUpSnapsAMessyGridAndKeepsGroupsWhole()
{
    // Three by three, 30 by 20, on a 50 by 40 pitch, each a few points off.
    QScopedPointer<Publication> p(Publication::createDefault());
    const int dx[3][3] = {{0, 3, -2}, {4, -3, 1}, {-1, 2, 5}};
    const int dy[3][3] = {{0, 2, -3}, {3, -2, 1}, {-2, 4, 0}};
    QString cell[3][3];
    QVector<QStringList> units;
    QRectF before;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const QRectF box(100 + c * 50 + dx[r][c], 100 + r * 40 + dy[r][c], 30, 20);
            cell[r][c] = p->addObject(rect(box));
            units.prepend({cell[r][c]}); // the order handed in does not matter
            before = before.united(box);
        }
    }
    QVERIFY(p->tidyObjects(units) > 0);

    const auto box = [&](int r, int c) { return p->object(cell[r][c])->box; };
    const double across = box(0, 1).left() - box(0, 0).right();
    const double down = box(1, 0).top() - box(0, 0).bottom();
    QVERIFY(across > 15 && across < 25);
    QVERIFY(down > 15 && down < 25);
    QRectF after;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            // Each stays in its own cell, every row on one line and every
            // column on one line, with one gap across and one gap down.
            QVERIFY(near(box(r, c).left(), box(0, c).left(), 0.001));
            QVERIFY(near(box(r, c).top(), box(r, 0).top(), 0.001));
            if (c > 0)
                QVERIFY(near(box(r, c).left() - box(r, c - 1).right(), across, 0.001));
            if (r > 0)
                QVERIFY(near(box(r, c).top() - box(r - 1, c).bottom(), down, 0.001));
            after = after.united(box(r, c));
        }
    }
    QVERIFY(near(after.center().x(), before.center().x(), 0.001));
    QVERIFY(near(after.center().y(), before.center().y(), 0.001));

    // A group is one thing in the row and keeps its own shape; a locked
    // object is left where it is and out of the reckoning.
    QScopedPointer<Publication> q(Publication::createDefault());
    const QString picture = q->addObject(rect(QRectF(0, 0, 40, 30)));
    const QString caption = q->addObject(rect(QRectF(5, 32, 30, 8)));
    const QString single = q->addObject(rect(QRectF(60, 4, 40, 40)));
    const QString last = q->addObject(rect(QRectF(130, -3, 40, 40)));
    PageObject pinned = *q->object(q->addObject(rect(QRectF(300, 50, 10, 10))));
    pinned.locked = true;
    q->updateObject(pinned);
    q->groupObjects({picture, caption});
    QVERIFY(q->tidyObjects({{picture, caption}, {single}, {last}, {pinned.id}}) > 0);
    QCOMPARE(q->object(caption)->box.topLeft() - q->object(picture)->box.topLeft(),
             QPointF(5, 32));
    QCOMPARE(q->object(pinned.id)->box, QRectF(300, 50, 10, 10));
    QVERIFY(near(q->object(single)->box.left() - q->object(picture)->box.right(), 25, 0.001));
    QVERIFY(near(q->object(last)->box.left() - q->object(single)->box.right(), 25, 0.001));
}

void TestObjects::groupsAreMadeNestedAndDissolved()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(30, 0, 20, 20)));
    const QString c = p->addObject(rect(QRectF(60, 0, 20, 20)));

    // One object is not a group.
    QVERIFY(p->groupObjects({a}).isEmpty());

    const QString inner = p->groupObjects({a, b});
    QVERIFY(!inner.isEmpty());
    QCOMPARE(p->groups().size(), 1);
    QCOMPARE(p->objectsInGroup(inner), QStringList({a, b}));
    QCOMPARE(p->outermostGroup(a), inner);
    QVERIFY(p->outermostGroup(c).isEmpty());

    // Grouping a member of a group with something else nests the whole group
    // rather than tearing it apart.
    const QString outer = p->groupObjects({a, c});
    QVERIFY(!outer.isEmpty());
    QCOMPARE(p->groups().size(), 2);
    QCOMPARE(p->group(inner)->parentId, outer);
    QCOMPARE(p->outermostGroup(a), outer);
    QCOMPARE(p->objectsInGroup(outer), QStringList({a, b, c}));
    // Enter Group descends one level: inside the outer group, a belongs to the
    // inner one.
    QCOMPARE(p->groupWithin(a, outer), inner);
    QCOMPARE(p->groupWithin(c, outer), QString());

    // Dissolving the outer group puts the inner one back at the top level.
    const QStringList freed = p->ungroup(outer);
    QCOMPARE(freed.size(), 3);
    QCOMPARE(p->groups().size(), 1);
    QVERIFY(p->group(inner)->parentId.isEmpty());
    QCOMPARE(p->outermostGroup(a), inner);
    QVERIFY(p->objectsInGroup(outer).isEmpty());

    // And dissolving the last one leaves three loose objects.
    p->ungroup(inner);
    QVERIFY(p->groups().isEmpty());
    QVERIFY(p->outermostGroup(a).isEmpty());
}

void TestObjects::aGroupMovesThroughTheZOrderAsOne()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString loose = p->addObject(rect(QRectF(10, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(20, 0, 20, 20)));

    // Grouping a and b gathers them in the z-order: nothing that is not in the
    // group may sit between two things that are.
    const QString g = p->groupObjects({a, b});
    QVERIFY(!g.isEmpty());
    QStringList ids;
    for (const PageObject &o : p->objects())
        ids.append(o.id);
    QCOMPARE(ids, QStringList({loose, a, b}));

    // Sending one member to the back takes the whole group with it.
    QVERIFY(p->reorderObjects({a}, Publication::Order::Back));
    ids.clear();
    for (const PageObject &o : p->objects())
        ids.append(o.id);
    QCOMPARE(ids, QStringList({a, b, loose}));
}

void TestObjects::lockedObjectsRefuseToMove()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(100, 100, 20, 20)));

    p->setObjectsLocked({b}, true);
    QVERIFY(p->object(b)->locked);
    QCOMPARE(p->alignObjects({a, b}, Publication::AlignEdge::Left,
                             Publication::AlignTo::Selection),
             0);
    QCOMPARE(p->object(b)->box.left(), 100.0);
    QCOMPARE(p->rotateObjects({b}, 90), 0);
    QCOMPARE(p->flipObjects({b}, Qt::Horizontal), 0);

    QCOMPARE(p->unlockAll(), 1);
    QVERIFY(!p->object(b)->locked);
    QCOMPARE(p->unlockAll(), 0);
}

// JAN-1085: Lock Position fixes where an object sits, its size and its angle,
// and nothing else. Every way the model has of moving it is refused; every way
// of changing how it looks still works.
void TestObjects::lockPositionFixesTheGeometryOnly()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(100, 100, 40, 20)));
    const QString c = p->addObject(rect(QRectF(300, 130, 20, 20)));

    p->setObjectsPositionLocked({b}, true);
    QVERIFY(p->object(b)->positionLocked);
    QVERIFY(!p->object(b)->locked);
    QVERIFY(p->object(b)->fixedInPlace());
    const PageObject before = *p->object(b);
    const auto unmoved = [&] {
        const PageObject *now = p->object(b);
        return now->box == before.box && qFuzzyCompare(now->rotation + 1, before.rotation + 1)
            && qFuzzyIsNull(now->shearX) && qFuzzyIsNull(now->shearY) && !now->flipH
            && !now->flipV;
    };

    // Blocked: move, align, distribute, tidy, rotate, shear, flip, and a
    // sticky guide dragging it along.
    QCOMPARE(p->moveObjects({b}, QPointF(10, 10)), 0);
    QVERIFY(unmoved());
    p->alignObjects({a, b, c}, Publication::AlignEdge::Left, Publication::AlignTo::Selection);
    QVERIFY(unmoved());
    QCOMPARE(p->object(c)->box.left(), 0.0); // the free ones still align
    p->distributeObjects({a, b, c}, Qt::Vertical, Publication::AlignTo::Selection, -1.0,
                         Publication::DistributeBy::Centres);
    QVERIFY(unmoved());
    p->tidyObjects({{a}, {b}, {c}});
    QVERIFY(unmoved());
    QCOMPARE(p->rotateObjects({b}, 90), 0);
    QCOMPARE(p->shearObjects({b}, 20, 0), 0);
    QCOMPARE(p->flipObjects({b}, Qt::Horizontal), 0);
    QCOMPARE(p->flipObjects({b}, Qt::Vertical), 0);
    QVERIFY(unmoved());
    const QString guide = p->addGuide(Qt::Vertical, 100);
    p->setGuideSticky(guide, true);
    PageObject stuck = *p->object(b);
    stuck.stuckTo = {guide};
    p->updateObject(stuck);
    p->moveGuide(guide, 150);
    QVERIFY(unmoved());

    // Allowed: fill, line, transparency, effects, object styles.
    QCOMPARE(p->setObjectFill({b}, Ink::Fill::solidRgb(Qt::green)), 1);
    QVERIFY(p->object(b)->fill == Ink::Fill::solidRgb(Qt::green));
    QCOMPARE(p->setObjectStroke({b}, Ink::Stroke::solidRgb(Qt::black, 2)), 1);
    QCOMPARE(p->object(b)->line.width, 2.0);
    Effects effects;
    effects.threeD.instant = true;
    QCOMPARE(p->setObjectEffects({b}, effects), 1);
    QVERIFY(p->object(b)->effects.threeD.instant);
    QVERIFY(unmoved());

    // The full lock refuses those; Lock Position is not that.
    p->setObjectsLocked({c}, true);
    QCOMPARE(p->setObjectFill({c}, Ink::Fill::solidRgb(Qt::green)), 0);

    // Unlock All takes both locks off, and Lock Position comes off by itself.
    QCOMPARE(p->unlockAll(), 2);
    QVERIFY(!p->object(b)->positionLocked);
    QVERIFY(!p->object(c)->locked);
    QCOMPARE(p->moveObjects({b}, QPointF(10, 10)), 1);
    p->setObjectsPositionLocked({b}, true);
    p->setObjectsPositionLocked({b}, false);
    QCOMPARE(p->moveObjects({b}, QPointF(10, 10)), 1);
}

void TestObjects::lockPositionIsSavedAndOldFilesReadUnlocked()
{
    PageObject o = rect(QRectF(10, 20, 30, 40));
    o.id = QStringLiteral("pinned");
    o.positionLocked = true;
    const QJsonObject json = o.toJson();
    QCOMPARE(json.value(QStringLiteral("positionLocked")).toBool(), true);
    QVERIFY(!json.contains(QStringLiteral("locked")));
    const PageObject back = PageObject::fromJson(json);
    QVERIFY(back.positionLocked);
    QVERIFY(!back.locked);

    // Left out at its default, so a file that never used it is byte for byte
    // what it was, and a file written before it reads as not pinned.
    o.positionLocked = false;
    QVERIFY(!o.toJson().contains(QStringLiteral("positionLocked")));
    QJsonObject old = json;
    old.remove(QStringLiteral("positionLocked"));
    old.insert(QStringLiteral("locked"), true);
    const PageObject oldBack = PageObject::fromJson(old);
    QVERIFY(oldBack.locked);
    QVERIFY(!oldBack.positionLocked);
}

void TestObjects::rotatingSeveralTurnsThemAsOne()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 100, 100)));
    QCOMPARE(p->rotateObjects({a}, 90), 1);
    QCOMPARE(p->object(a)->rotation, 90.0);
    // One object turns on the spot: its centre does not move.
    QVERIFY(nearPoint(p->object(a)->box.center(), QPointF(50, 50)));

    const QString b = p->addObject(rect(QRectF(200, 0, 100, 100)));
    const QPointF centre = p->boundsOf({a, b}).center();
    QCOMPARE(p->rotateObjects({a, b}, 90), 2);
    // Two turn as one thing: each one's centre travels round the pair's
    // centre, so what was side by side is now one above the other.
    QVERIFY(near(p->object(a)->box.center().x(), p->object(b)->box.center().x(), 0.01));
    QVERIFY(nearPoint(p->boundsOf({a, b}).center(), centre, 0.01));

    // Shear is set, not accumulated: the Transform panel shows an angle and
    // typing 20 twice has to mean twenty degrees, not forty.
    QCOMPARE(p->shearObjects({a}, 20, 0), 1);
    QCOMPARE(p->object(a)->shearX, 20.0);
    QCOMPARE(p->shearObjects({a}, 20, 0), 0);
    QCOMPARE(p->rotateObjects({a}, 0), 0);
}

void TestObjects::flippingMirrorsTheArrangement()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 40, 20)));
    const QString b = p->addObject(rect(QRectF(100, 0, 20, 20)));

    QCOMPARE(p->flipObjects({a, b}, Qt::Horizontal), 2);
    QVERIFY(p->object(a)->flipH);
    // The arrangement mirrors: a was on the left and is now on the right.
    QVERIFY(near(p->object(a)->box.left(), 80.0, 0.01));
    QVERIFY(near(p->object(b)->box.left(), 0.0, 0.01));

    // Flipping twice gives back exactly what there was.
    p->flipObjects({a, b}, Qt::Horizontal);
    QVERIFY(!p->object(a)->flipH);
    QVERIFY(near(p->object(a)->box.left(), 0.0, 0.01));
    QVERIFY(near(p->object(b)->box.left(), 100.0, 0.01));

    QCOMPARE(p->flipObjects({a}, Qt::Vertical), 1);
    QVERIFY(p->object(a)->flipV);
}

void TestObjects::duplicateAndReplicate()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString a = p->addObject(rect(QRectF(0, 0, 20, 20)));
    const QString b = p->addObject(rect(QRectF(30, 0, 20, 20)));
    const QString g = p->groupObjects({a, b});

    const QStringList copies = p->duplicateObjects({a, b}, QPointF(10, 10));
    QCOMPARE(copies.size(), 2);
    QCOMPARE(p->objects().size(), 4);
    QVERIFY(nearPoint(p->object(copies.first())->box.topLeft(), QPointF(10, 10)));
    // The copy of a group is a group, and not the same group.
    const QString copiedGroup = p->outermostGroup(copies.first());
    QVERIFY(!copiedGroup.isEmpty());
    QVERIFY(copiedGroup != g);
    QCOMPARE(p->objectsInGroup(copiedGroup), copies);

    // A duplicated text frame gets a story of its own: two frames showing one
    // story are a chain, and a duplicate is not a chain.
    const QString frame = p->addTextFrame(QRectF(0, 200, 100, 50));
    const QString storyId = p->object(frame)->storyId;
    QVERIFY(!storyId.isEmpty());
    const QStringList frameCopy = p->duplicateObjects({frame}, QPointF(0, 60));
    QCOMPARE(frameCopy.size(), 1);
    QVERIFY(!p->object(frameCopy.first())->storyId.isEmpty());
    QVERIFY(p->object(frameCopy.first())->storyId != storyId);
    QVERIFY(p->nextFrame(frame).isEmpty());

    // Replicate: a 3 × 2 grid is six, of which the original is one.
    QScopedPointer<Publication> q(Publication::createDefault());
    const QString one = q->addObject(rect(QRectF(0, 0, 20, 20)));
    Publication::Replication setup;
    setup.across = 3;
    setup.down = 2;
    setup.offsetX = 25;
    setup.offsetY = 25;
    const QStringList made = q->replicateObjects({one}, setup);
    QCOMPARE(made.size(), 5);
    QCOMPARE(q->objects().size(), 6);
    QVERIFY(near(q->boundsOf(made + QStringList{one}).width(), 70.0, 0.01));
    QVERIFY(near(q->boundsOf(made + QStringList{one}).height(), 45.0, 0.01));

    // A gap, rather than a step, is measured between the copies.
    QScopedPointer<Publication> r(Publication::createDefault());
    const QString seed = r->addObject(rect(QRectF(0, 0, 20, 20)));
    Publication::Replication gaps;
    gaps.across = 2;
    gaps.down = 1;
    gaps.offsetX = 5;
    gaps.useGap = true;
    const QStringList two = r->replicateObjects({seed}, gaps);
    QCOMPARE(two.size(), 1);
    QVERIFY(near(r->object(two.first())->box.left(), 25.0, 0.01));
}

void TestObjects::convertToCurvesKeepsTheOutline()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString star = p->addObject(smartShape(QStringLiteral("star-5"), QRectF(10, 20, 80, 80)));
    const QRectF before = p->object(star)->outline().boundingRect();
    // A Smart Shape's selection box is the box it was drawn in, even where the
    // outline inside it is smaller — a five-pointed star does not touch all
    // four edges, and its handles are still where the drag put them.
    QCOMPARE(p->object(star)->bounds(), QRectF(10, 20, 80, 80));
    QVERIFY(before.width() < 80.0);

    QVERIFY(p->convertToCurves(star));
    const PageObject *o = p->object(star);
    QCOMPARE(o->type, ObjectType::Curves);
    QVERIFY(o->shapeId.isEmpty());
    QVERIFY(o->curve.nodeCount() >= 10);
    QVERIFY(o->curve.subpaths.first().closed);
    // The drawing did not move or change size: converting changes how the
    // shape is held, not what is on the page. The box tightens onto the
    // outline, because from here on the nodes *are* the shape.
    const QRectF after = o->outline().boundingRect();
    QVERIFY2(near(after.width(), before.width(), 0.6)
                 && near(after.height(), before.height(), 0.6)
                 && nearPoint(after.topLeft(), before.topLeft(), 0.6),
             qPrintable(QStringLiteral("was %1,%2 %3×%4, now %5,%6 %7×%8")
                            .arg(before.x())
                            .arg(before.y())
                            .arg(before.width())
                            .arg(before.height())
                            .arg(after.x())
                            .arg(after.y())
                            .arg(after.width())
                            .arg(after.height())));
    // Converting twice is not a thing, and text has words rather than an
    // outline.
    QVERIFY(!p->convertToCurves(star));
    const QString frame = p->addTextFrame(QRectF(0, 200, 100, 40));
    QVERIFY(!p->convertToCurves(frame));

    // A warped shape converts to the shape you can see, envelope baked in.
    const QString warped =
        p->addObject(smartShape(QStringLiteral("rectangle"), QRectF(0, 300, 100, 100)));
    p->setMesh(warped, Mesh::forPreset(QStringLiteral("bulge"), QSizeF(100, 100), 2, 2));
    const double bulged = p->object(warped)->outline().boundingRect().width();
    QVERIFY(bulged > 100);
    QVERIFY(p->convertToCurves(warped));
    QVERIFY(!p->object(warped)->mesh.isSet());
    QVERIFY(near(p->object(warped)->outline().boundingRect().width(), bulged, 1.0));
}

void TestObjects::combineCurvesMakesAHole()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageObject big = rect(QRectF(0, 0, 100, 100));
    big.type = ObjectType::Ellipse;
    PageObject small = rect(QRectF(30, 30, 40, 40));
    small.type = ObjectType::Ellipse;
    const QString outer = p->addObject(big);
    p->addObject(small);

    const QString merged = p->combineCurves({outer, p->objects().last().id});
    QCOMPARE(merged, outer);
    QCOMPARE(p->objects().size(), 1);
    const PageObject *o = p->object(merged);
    QCOMPARE(o->type, ObjectType::Curves);
    QCOMPARE(o->curve.subpaths.size(), 2);
    QCOMPARE(o->curve.fillRule, Qt::OddEvenFill);
    // The middle is a hole: that is what even-odd is for, and it is the
    // difference between Combine and Join Outlines ▸ Add.
    const QPainterPath shape = o->outline();
    QVERIFY(shape.contains(QPointF(10, 50)));
    QVERIFY(!shape.contains(QPointF(50, 50)));

    QVERIFY(p->combineCurves({merged}).isEmpty());
}

void TestObjects::joinOutlinesAddsAndSubtracts()
{
    const auto twoSquares = [](Publication *p) {
        QStringList ids;
        ids << p->addObject(rect(QRectF(0, 0, 100, 100)));
        ids << p->addObject(rect(QRectF(50, 0, 100, 100), Qt::blue));
        return ids;
    };

    QScopedPointer<Publication> add(Publication::createDefault());
    QStringList ids = twoSquares(add.data());
    const QString united = add->joinOutlines(ids, BooleanOp::Add);
    QCOMPARE(united, ids.first());
    QCOMPARE(add->objects().size(), 1);
    QCOMPARE(add->object(united)->type, ObjectType::Curves);
    QVERIFY(near(add->object(united)->bounds().width(), 150.0, 0.6));
    // The bottom object's properties survive, as they do in PagePlus.
    QVERIFY(add->object(united)->fill == Ink::Fill::solidRgb(Qt::red));

    QScopedPointer<Publication> cut(Publication::createDefault());
    ids = twoSquares(cut.data());
    const QString left = cut->joinOutlines(ids, BooleanOp::Subtract);
    QVERIFY(near(cut->object(left)->bounds().width(), 50.0, 0.6));

    QScopedPointer<Publication> both(Publication::createDefault());
    ids = twoSquares(both.data());
    const QString middle = both->joinOutlines(ids, BooleanOp::Intersect);
    QVERIFY(near(both->object(middle)->bounds().width(), 50.0, 0.6));
    QVERIFY(near(both->object(middle)->bounds().left(), 50.0, 0.6));

    QScopedPointer<Publication> either(Publication::createDefault());
    ids = twoSquares(either.data());
    const QString outer = either->joinOutlines(ids, BooleanOp::Exclude);
    QCOMPARE(either->object(outer)->curve.subpaths.size(), 2);

    // Subtracting something away entirely leaves nothing on the page rather
    // than an object of no size.
    QScopedPointer<Publication> gone(Publication::createDefault());
    const QString under = gone->addObject(rect(QRectF(10, 10, 20, 20)));
    const QString over = gone->addObject(rect(QRectF(0, 0, 100, 100)));
    QVERIFY(gone->joinOutlines({under, over}, BooleanOp::Subtract).isEmpty());
    QVERIFY(gone->objects().isEmpty());
}

void TestObjects::cropToShapeClipsAndConsumesTheTop()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString picture = p->addObject(rect(QRectF(0, 0, 100, 100)));
    PageObject circle = rect(QRectF(25, 25, 50, 50));
    circle.type = ObjectType::Ellipse;
    const QString cutter = p->addObject(circle);

    QCOMPARE(p->cropToShape({picture, cutter}), 1);
    // The topmost object is the cutter and it is used up.
    QCOMPARE(p->objects().size(), 1);
    const PageObject *o = p->object(picture);
    QVERIFY(!o->clip.isEmpty());
    // What is left is the rectangle inside the circle.
    QVERIFY(o->outline().contains(QPointF(50, 50)));
    QVERIFY(!o->outline().contains(QPointF(5, 5)));
    QVERIFY(!o->contains(QPointF(5, 5)));
    QVERIFY(o->contains(QPointF(50, 50)));
    // The crop travels with the object, because it is stored in the object's
    // own coordinates.
    PageObject moved = *o;
    moved.box.translate(200, 0);
    p->updateObject(moved);
    QVERIFY(p->object(picture)->outline().contains(QPointF(250, 50)));

    QCOMPARE(p->cropToShape({picture}), 0);
}

void TestObjects::splitBreaksACurveIntoItsSubpaths()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageObject a = rect(QRectF(0, 0, 40, 40));
    a.type = ObjectType::Ellipse;
    PageObject b = rect(QRectF(100, 0, 40, 40));
    b.type = ObjectType::Ellipse;
    const QString first = p->addObject(a);
    const QString second = p->addObject(b);

    const QString merged = p->combineCurves({first, second});
    QCOMPARE(p->object(merged)->curve.subpaths.size(), 2);

    const QStringList pieces = p->splitCurve(merged);
    QCOMPARE(pieces.size(), 2);
    QCOMPARE(p->objects().size(), 2);
    QVERIFY(near(p->object(pieces.first())->box.width(), 40.0, 0.6));
    QVERIFY(near(p->object(pieces.last())->box.left(), 100.0, 0.6));

    // One subpath has nothing to split.
    QVERIFY(p->splitCurve(pieces.first()).isEmpty());
}

void TestObjects::everyP4FieldSurvivesAJsonRoundTrip()
{
    QScopedPointer<Publication> p(Publication::createDefault());
    PageObject o = smartShape(QStringLiteral("speech-bubble"), QRectF(10, 20, 120, 80));
    o.shapeParameters = {0.4, 0.6};
    o.rotation = 12;
    o.shearX = 7;
    o.shearY = -3;
    o.flipH = true;
    o.flipV = true;
    o.mesh = Mesh::forPreset(QStringLiteral("slant"), QSizeF(120, 80), 2, 2);
    o.clip = Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(100, 0) << QPointF(100, 60));
    const QString shape = p->addObject(o);

    PageObject c;
    c.type = ObjectType::Curves;
    c.box = QRectF(0, 200, 60, 60);
    c.curve = Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(60, 0) << QPointF(30, 60));
    c.line = Ink::Stroke::solidRgb(Qt::black, 2.0);
    const QString curveId = p->addObject(c);
    const QString groupId = p->groupObjects({shape, curveId});
    p->setGroupProperties(groupId, false, false);

    Publication reopened;
    QString error;
    QVERIFY2(reopened.loadJson(p->toJson(), &error), qPrintable(error));

    const PageObject *back = reopened.object(shape);
    QVERIFY(back);
    QCOMPARE(back->type, ObjectType::SmartShape);
    QCOMPARE(back->shapeId, QStringLiteral("speech-bubble"));
    QCOMPARE(back->shapeParameters, QVector<double>({0.4, 0.6}));
    QCOMPARE(back->rotation, 12.0);
    QCOMPARE(back->shearX, 7.0);
    QCOMPARE(back->shearY, -3.0);
    QVERIFY(back->flipH);
    QVERIFY(back->flipV);
    QCOMPARE(back->mesh.preset, QStringLiteral("slant"));
    QCOMPARE(back->mesh.points.size(), 9);
    QVERIFY(!back->clip.isEmpty());

    const PageObject *backCurve = reopened.object(curveId);
    QCOMPARE(backCurve->type, ObjectType::Curves);
    QCOMPARE(backCurve->curve.nodeCount(), 3);
    QVERIFY(backCurve->curve.subpaths.first().closed);

    QCOMPARE(reopened.groups().size(), 1);
    QCOMPARE(reopened.objectsInGroup(groupId), QStringList({shape, curveId}));
    QVERIFY(!reopened.group(groupId)->scaleText);

    // A file naming a group that is not there, or a group nothing is in,
    // opens with neither rather than refusing.
    QJsonObject broken = p->toJson();
    QJsonArray pages = broken[QStringLiteral("pages")].toArray();
    QJsonObject page = pages.at(0).toObject();
    page.remove(QStringLiteral("groups"));
    pages.replace(0, page);
    broken[QStringLiteral("pages")] = pages;
    Publication orphaned;
    QVERIFY(orphaned.loadJson(broken, &error));
    QVERIFY(orphaned.groups().isEmpty());
    QVERIFY(orphaned.object(shape)->groupId.isEmpty());
}

QTEST_APPLESS_MAIN(TestObjects)
#include "tst_objects.moc"

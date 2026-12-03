#pragma once

#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QVector>

// Curves: the geometry under the Pencil, the Pen, the Straight Line tool, node
// editing, Convert to Curves, Combine Curves, Join Outlines and Crop to Shape
// (parity B and I).
//
// A curve is a list of **subpaths**, each a list of nodes, each node a point
// with a control handle on either side. That is one level more structure than a
// polyline and one level less than a general path, and both choices are
// deliberate:
//
//   - The handles are on the node rather than on the segment because that is
//     what a person edits. "Smooth" is a property of a node — its two handles
//     are collinear — and expressing it over segment control points means
//     fixing up a neighbour every time a handle moves.
//   - There are several subpaths because Combine Curves exists. A doughnut is
//     one object with two outlines and an even-odd fill rule, and a model with
//     one node list per curve cannot hold one.
//
// Everything here is in the object's own coordinates, with the box's top left
// at the origin — the same convention `TextWrap::outline` follows. The object's
// `box` is the curve's bounding box, so moving an object moves its box and
// resizing one scales its nodes.
namespace Doc {

/** What a node does to the two handles either side of it (`X5` p. 199). */
enum class NodeType {
    /** The handles are independent: the curve may turn a corner here. */
    Sharp,
    /** The handles are kept collinear, so the curve passes through smoothly,
     *  but they may be different lengths. */
    Smooth,
    /** Collinear *and* the same length — the curvature matches on both
     *  sides. */
    Symmetric,
};

QString nodeTypeToken(NodeType type);
NodeType nodeTypeFromToken(const QString &token, bool *ok = nullptr);

struct CurveNode
{
    QPointF point;
    /** The control handle on the incoming side, as an offset from `point`. A
     *  null offset means the segment arriving here is straight. */
    QPointF in;
    /** The control handle on the outgoing side, as an offset from `point`. */
    QPointF out;
    NodeType type = NodeType::Sharp;

    bool hasIn() const;
    bool hasOut() const;
};

struct Subpath
{
    QVector<CurveNode> nodes;
    bool closed = false;

    int segmentCount() const;
    /** The four Bézier control points of segment @a index — p0, c1, c2, p3 —
     *  with the control points coincident with their ends for a straight
     *  segment. Returns false for an index that is not a segment. */
    bool segment(int index, QPointF out[4]) const;
};

/** A curve: one or more subpaths and the rule that decides what is inside. */
struct Curve
{
    QVector<Subpath> subpaths;
    /** Even-odd is what makes a combined curve a doughnut rather than a disc,
     *  so it is the rule Combine Curves sets. A curve drawn with the Pen is
     *  winding, which is what a self-crossing scribble should look like. */
    Qt::FillRule fillRule = Qt::WindingFill;

    bool isEmpty() const;
    /** Every node of every subpath, counted end to end. */
    int nodeCount() const;
    /** The node at a flattened index, or nullptr. */
    const CurveNode *node(int index) const;
    CurveNode *node(int index);
    /** Which subpath a flattened index falls in, and the index within it. */
    bool locate(int index, int *subpath, int *within) const;
    /** The flattened index of node @a within of subpath @a subpath. */
    int flatten(int subpath, int within) const;

    QPainterPath path() const;
    QRectF bounds() const;

    void translate(const QPointF &delta);
    /** Scale about the origin — what a resize does to a curve's nodes. */
    void scale(double sx, double sy);
    /** Move every node so the bounding box's top left sits at the origin, and
     *  say by how much it moved. Node editing changes the bounds, and the box
     *  has to follow or the handles drift away from the curve. */
    QPointF normalise();

    // --- node editing (parity I, "full node editing") --------------------
    /** Set node @a index's type, pulling its handles into line for Smooth and
     *  Symmetric. Returns false for an index that is not a node. */
    bool setNodeType(int index, NodeType type);
    /** Move node @a index to @a point, taking its handles with it. */
    bool moveNode(int index, const QPointF &point);
    /** Move one of node @a index's handles, keeping the node's type true: a
     *  smooth node's other handle swings round to stay collinear and a
     *  symmetric node's matches length as well. */
    bool moveHandle(int index, bool outgoing, const QPointF &to);
    /** Add a node on segment @a segment of subpath @a subpath at parameter
     *  @a t, splitting the Bézier so the curve does not change shape. Returns
     *  the new node's flattened index, or -1. */
    int addNode(int subpath, int segment, double t);
    /** Add a node at the point on the curve nearest @a point, within
     *  @a tolerance. Returns its flattened index, or -1. */
    int addNodeNear(const QPointF &point, double tolerance);
    bool deleteNode(int index);
    /** Join two end nodes. Two ends of one open subpath close it; ends of two
     *  different subpaths concatenate them. Returns false otherwise. */
    bool joinNodes(int a, int b);
    /** Break the curve at node @a index: a closed subpath opens there, and an
     *  open one splits into two subpaths that share the node. */
    bool breakAt(int index);
    /** Close the subpath node @a index belongs to. */
    bool closeSubpath(int index);
    bool reverse(int index);
    /** Make @a indices smooth and give them handles that fit the neighbouring
     *  points — the Smooth Selection button. */
    bool smooth(const QVector<int> &indices);
    /** Which node is within @a tolerance of @a point, or -1. */
    int nodeAt(const QPointF &point, double tolerance) const;
    /** Which segment is within @a tolerance of @a point. Fills in the subpath
     *  and the segment within it; returns false when none is. */
    bool segmentAt(const QPointF &point, double tolerance, int *subpath, int *segment,
                   double *t = nullptr) const;

    // --- making curves ---------------------------------------------------
    /** A straight line. */
    static Curve line(const QPointF &from, const QPointF &to);
    /** A closed curve through @a points with straight segments. */
    static Curve polygon(const QPolygonF &points);
    /** Fit a curve to a freehand stroke — the Pencil tool. @a smoothness is
     *  0…1: 0 keeps every sample, 1 pulls the fit as hard as it goes. */
    static Curve fitFreehand(const QVector<QPointF> &samples, double smoothness);
    /** Read a QPainterPath back into nodes. This is Convert to Curves for
     *  everything whose shape is already a path — a Smart Shape, an ellipse,
     *  the result of a boolean operation. */
    static Curve fromPath(const QPainterPath &path);

    /** Reverse a subpath's nodes in place, swapping each node's two handles —
     *  which is what makes the reversed curve the same shape. */
    static void reverseNodes(Subpath &s);

    QJsonObject toJson() const;
    static Curve fromJson(const QJsonObject &o);
};

/** The four boolean operations behind Join Outlines (UI spec §9.3). */
enum class BooleanOp {
    Add,
    Subtract,
    Intersect,
    Exclude,
};

QString booleanOpToken(BooleanOp op);

/** @a a and @a b combined. Subtract takes @a b away from @a a. */
QPainterPath booleanPath(const QPainterPath &a, const QPainterPath &b, BooleanOp op);

} // namespace Doc

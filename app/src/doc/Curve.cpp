#include "Curve.h"

#include <QJsonArray>
#include <QLineF>
#include <QPolygonF>

#include <cmath>

namespace Doc {
namespace {

/** How near two points have to be to count as the same one. Half a point: far
 *  below anything a person can aim at and far above floating-point noise. */
constexpr double kSame = 0.5;

QPointF lerp(const QPointF &a, const QPointF &b, double t)
{
    return a + (b - a) * t;
}

double length(const QPointF &p)
{
    return std::sqrt(p.x() * p.x() + p.y() * p.y());
}

QPointF unit(const QPointF &p)
{
    const double l = length(p);
    return l > 0 ? p / l : QPointF();
}

QPointF bezierAt(const QPointF c[4], double t)
{
    const QPointF a = lerp(c[0], c[1], t);
    const QPointF b = lerp(c[1], c[2], t);
    const QPointF d = lerp(c[2], c[3], t);
    return lerp(lerp(a, b, t), lerp(b, d, t), t);
}

bool isNull(const QPointF &p)
{
    return qFuzzyIsNull(p.x()) && qFuzzyIsNull(p.y());
}

QJsonArray pointJson(const QPointF &p)
{
    QJsonArray a;
    a.append(p.x());
    a.append(p.y());
    return a;
}

QPointF pointFromJson(const QJsonValue &v)
{
    const QJsonArray a = v.toArray();
    if (a.size() < 2)
        return QPointF();
    return QPointF(a.at(0).toDouble(), a.at(1).toDouble());
}

/** The Ramer–Douglas–Peucker simplification of @a points, keeping every point
 *  further than @a epsilon from the chord it would be dropped onto. The
 *  Pencil's curve fit starts here: a freehand stroke is a few hundred samples
 *  of a hand that was trying to draw a dozen. */
QVector<QPointF> simplify(const QVector<QPointF> &points, double epsilon)
{
    if (points.size() < 3)
        return points;

    int worst = -1;
    double furthest = 0;
    const QLineF chord(points.first(), points.last());
    const double chordLength = chord.length();
    for (int i = 1; i < points.size() - 1; ++i) {
        double d;
        if (chordLength <= 0) {
            d = QLineF(points.first(), points.at(i)).length();
        } else {
            const QPointF v = chord.p2() - chord.p1();
            const QPointF w = points.at(i) - chord.p1();
            d = qAbs(v.x() * w.y() - v.y() * w.x()) / chordLength;
        }
        if (d > furthest) {
            furthest = d;
            worst = i;
        }
    }
    if (worst < 0 || furthest <= epsilon)
        return {points.first(), points.last()};

    QVector<QPointF> head = simplify(points.mid(0, worst + 1), epsilon);
    const QVector<QPointF> tail = simplify(points.mid(worst), epsilon);
    head.removeLast();
    return head + tail;
}

} // namespace

QString nodeTypeToken(NodeType type)
{
    switch (type) {
    case NodeType::Sharp:
        return QStringLiteral("sharp");
    case NodeType::Smooth:
        return QStringLiteral("smooth");
    case NodeType::Symmetric:
        return QStringLiteral("symmetric");
    }
    return QStringLiteral("sharp");
}

NodeType nodeTypeFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    if (token == QLatin1String("smooth"))
        return NodeType::Smooth;
    if (token == QLatin1String("symmetric"))
        return NodeType::Symmetric;
    if (token == QLatin1String("sharp"))
        return NodeType::Sharp;
    if (ok)
        *ok = false;
    return NodeType::Sharp;
}

QString booleanOpToken(BooleanOp op)
{
    switch (op) {
    case BooleanOp::Add:
        return QStringLiteral("add");
    case BooleanOp::Subtract:
        return QStringLiteral("subtract");
    case BooleanOp::Intersect:
        return QStringLiteral("intersect");
    case BooleanOp::Exclude:
        return QStringLiteral("exclude");
    }
    return QStringLiteral("add");
}

QPainterPath booleanPath(const QPainterPath &aIn, const QPainterPath &bIn, BooleanOp op)
{
    // Qt's own path arithmetic. It is exact where ours would be approximate,
    // and "join outlines" is precisely what it is for.
    QPainterPath a = aIn;
    QPainterPath b = bIn;
    a.setFillRule(Qt::WindingFill);
    b.setFillRule(Qt::WindingFill);
    switch (op) {
    case BooleanOp::Add:
        return a.united(b);
    case BooleanOp::Subtract:
        return a.subtracted(b);
    case BooleanOp::Intersect:
        return a.intersected(b);
    case BooleanOp::Exclude:
        // Everything in one or the other but not in both. Qt has no primitive
        // for it, and the union less the intersection is the definition.
        return a.united(b).subtracted(a.intersected(b));
    }
    return a;
}

// ------------------------------------------------------------------ CurveNode

bool CurveNode::hasIn() const
{
    return !isNull(in);
}

bool CurveNode::hasOut() const
{
    return !isNull(out);
}

// -------------------------------------------------------------------- Subpath

int Subpath::segmentCount() const
{
    if (nodes.size() < 2)
        return 0;
    return closed ? nodes.size() : nodes.size() - 1;
}

bool Subpath::segment(int index, QPointF out[4]) const
{
    if (index < 0 || index >= segmentCount())
        return false;
    const CurveNode &from = nodes.at(index);
    const CurveNode &to = nodes.at((index + 1) % nodes.size());
    out[0] = from.point;
    out[1] = from.point + from.out;
    out[2] = to.point + to.in;
    out[3] = to.point;
    return true;
}

// ---------------------------------------------------------------------- Curve

bool Curve::isEmpty() const
{
    for (const Subpath &s : subpaths) {
        if (s.nodes.size() >= 2)
            return false;
    }
    return true;
}

int Curve::nodeCount() const
{
    int n = 0;
    for (const Subpath &s : subpaths)
        n += s.nodes.size();
    return n;
}

bool Curve::locate(int index, int *subpath, int *within) const
{
    if (index < 0)
        return false;
    int seen = 0;
    for (int i = 0; i < subpaths.size(); ++i) {
        const int n = subpaths.at(i).nodes.size();
        if (index < seen + n) {
            if (subpath)
                *subpath = i;
            if (within)
                *within = index - seen;
            return true;
        }
        seen += n;
    }
    return false;
}

int Curve::flatten(int subpath, int within) const
{
    if (subpath < 0 || subpath >= subpaths.size())
        return -1;
    if (within < 0 || within >= subpaths.at(subpath).nodes.size())
        return -1;
    int seen = 0;
    for (int i = 0; i < subpath; ++i)
        seen += subpaths.at(i).nodes.size();
    return seen + within;
}

const CurveNode *Curve::node(int index) const
{
    int s = 0;
    int w = 0;
    if (!locate(index, &s, &w))
        return nullptr;
    return &subpaths.at(s).nodes.at(w);
}

CurveNode *Curve::node(int index)
{
    int s = 0;
    int w = 0;
    if (!locate(index, &s, &w))
        return nullptr;
    return &subpaths[s].nodes[w];
}

QPainterPath Curve::path() const
{
    QPainterPath p;
    p.setFillRule(fillRule);
    for (const Subpath &s : subpaths) {
        if (s.nodes.isEmpty())
            continue;
        p.moveTo(s.nodes.first().point);
        if (s.nodes.size() == 1)
            continue;
        const int segments = s.segmentCount();
        for (int i = 0; i < segments; ++i) {
            QPointF c[4];
            if (!s.segment(i, c))
                break;
            const CurveNode &from = s.nodes.at(i);
            const CurveNode &to = s.nodes.at((i + 1) % s.nodes.size());
            if (!from.hasOut() && !to.hasIn())
                p.lineTo(c[3]);
            else
                p.cubicTo(c[1], c[2], c[3]);
        }
        if (s.closed)
            p.closeSubpath();
    }
    return p;
}

QRectF Curve::bounds() const
{
    return path().boundingRect();
}

void Curve::translate(const QPointF &delta)
{
    for (Subpath &s : subpaths) {
        for (CurveNode &n : s.nodes)
            n.point += delta;
    }
}

void Curve::scale(double sx, double sy)
{
    for (Subpath &s : subpaths) {
        for (CurveNode &n : s.nodes) {
            n.point = QPointF(n.point.x() * sx, n.point.y() * sy);
            n.in = QPointF(n.in.x() * sx, n.in.y() * sy);
            n.out = QPointF(n.out.x() * sx, n.out.y() * sy);
        }
    }
}

QPointF Curve::normalise()
{
    const QRectF b = bounds();
    if (b.isNull())
        return QPointF();
    const QPointF delta = -b.topLeft();
    if (isNull(delta))
        return QPointF();
    translate(delta);
    return delta;
}

// --- node editing ----------------------------------------------------------

namespace {

/** The direction the curve is going at node @a i of @a s, from its
 *  neighbours — what gives a corner node handles when it is made smooth. */
QPointF tangentAt(const Subpath &s, int i)
{
    const int n = s.nodes.size();
    if (n < 2)
        return QPointF();
    const QPointF here = s.nodes.at(i).point;
    const bool hasPrev = s.closed || i > 0;
    const bool hasNext = s.closed || i < n - 1;
    const QPointF prev = hasPrev ? s.nodes.at((i - 1 + n) % n).point : here;
    const QPointF next = hasNext ? s.nodes.at((i + 1) % n).point : here;
    if (hasPrev && hasNext)
        return unit(next - prev);
    if (hasNext)
        return unit(next - here);
    if (hasPrev)
        return unit(here - prev);
    return QPointF();
}

void enforceType(Subpath &s, int i)
{
    CurveNode &n = s.nodes[i];
    if (n.type == NodeType::Sharp)
        return;

    QPointF direction;
    if (n.hasIn() && n.hasOut())
        direction = unit(n.out - n.in);
    else if (n.hasOut())
        direction = unit(n.out);
    else if (n.hasIn())
        direction = unit(-n.in);
    if (isNull(direction))
        direction = tangentAt(s, i);
    if (isNull(direction))
        return;

    double inLength = length(n.in);
    double outLength = length(n.out);
    if (n.type == NodeType::Symmetric) {
        const double both = (inLength + outLength) / 2.0;
        inLength = outLength = both;
    }
    // A smooth node with no handles at all is a corner that has just been
    // asked to be smooth: give it handles a third of the way to each
    // neighbour, which is the fit a person expects from "make this smooth".
    if (qFuzzyIsNull(inLength) && qFuzzyIsNull(outLength)) {
        const int count = s.nodes.size();
        const QPointF here = n.point;
        const bool hasPrev = s.closed || i > 0;
        const bool hasNext = s.closed || i < count - 1;
        const double toPrev = hasPrev
            ? QLineF(here, s.nodes.at((i - 1 + count) % count).point).length()
            : 0.0;
        const double toNext =
            hasNext ? QLineF(here, s.nodes.at((i + 1) % count).point).length() : 0.0;
        inLength = toPrev / 3.0;
        outLength = toNext / 3.0;
    }
    n.in = -direction * inLength;
    n.out = direction * outLength;
}

} // namespace

bool Curve::setNodeType(int index, NodeType type)
{
    int si = 0;
    int wi = 0;
    if (!locate(index, &si, &wi))
        return false;
    subpaths[si].nodes[wi].type = type;
    if (type == NodeType::Sharp)
        return true;
    enforceType(subpaths[si], wi);
    return true;
}

bool Curve::moveNode(int index, const QPointF &point)
{
    CurveNode *n = node(index);
    if (!n)
        return false;
    n->point = point;
    return true;
}

bool Curve::moveHandle(int index, bool outgoing, const QPointF &to)
{
    int si = 0;
    int wi = 0;
    if (!locate(index, &si, &wi))
        return false;
    CurveNode &n = subpaths[si].nodes[wi];
    const QPointF offset = to - n.point;
    if (outgoing)
        n.out = offset;
    else
        n.in = offset;

    if (n.type == NodeType::Smooth) {
        const QPointF direction = unit(outgoing ? n.out : -n.in);
        if (!isNull(direction)) {
            if (outgoing)
                n.in = -direction * length(n.in);
            else
                n.out = direction * length(n.out);
        }
    } else if (n.type == NodeType::Symmetric) {
        if (outgoing)
            n.in = -n.out;
        else
            n.out = -n.in;
    }
    return true;
}

int Curve::addNode(int subpath, int segment, double t)
{
    if (subpath < 0 || subpath >= subpaths.size())
        return -1;
    Subpath &s = subpaths[subpath];
    if (segment < 0 || segment >= s.segmentCount())
        return -1;
    t = qBound(0.01, t, 0.99);

    QPointF c[4];
    if (!s.segment(segment, c))
        return -1;

    // de Casteljau: splitting a Bézier at t gives two Béziers whose union is
    // the original curve, so adding a node changes the shape not at all. That
    // is the whole point of the operation.
    const QPointF a = lerp(c[0], c[1], t);
    const QPointF b = lerp(c[1], c[2], t);
    const QPointF d = lerp(c[2], c[3], t);
    const QPointF e = lerp(a, b, t);
    const QPointF f = lerp(b, d, t);
    const QPointF at = lerp(e, f, t);

    const int toIndex = (segment + 1) % s.nodes.size();
    const bool straight = !s.nodes.at(segment).hasOut() && !s.nodes.at(toIndex).hasIn();

    CurveNode fresh;
    fresh.point = at;
    if (!straight) {
        fresh.in = e - at;
        fresh.out = f - at;
        fresh.type = NodeType::Smooth;
        s.nodes[segment].out = a - c[0];
        s.nodes[toIndex].in = d - c[3];
    }
    s.nodes.insert(segment + 1, fresh);
    return flatten(subpath, segment + 1);
}

int Curve::addNodeNear(const QPointF &point, double tolerance)
{
    int si = 0;
    int seg = 0;
    double t = 0;
    if (!segmentAt(point, tolerance, &si, &seg, &t))
        return -1;
    return addNode(si, seg, t);
}

bool Curve::deleteNode(int index)
{
    int si = 0;
    int wi = 0;
    if (!locate(index, &si, &wi))
        return false;
    Subpath &s = subpaths[si];
    s.nodes.remove(wi);
    // One node is a dot, not a curve, and an empty subpath is nothing at all.
    if (s.nodes.size() < 2)
        subpaths.remove(si);
    return true;
}

bool Curve::joinNodes(int a, int b)
{
    int sa = 0;
    int wa = 0;
    int sb = 0;
    int wb = 0;
    if (!locate(a, &sa, &wa) || !locate(b, &sb, &wb) || a == b)
        return false;

    const auto isEnd = [this](int s, int w) {
        const Subpath &sub = subpaths.at(s);
        return !sub.closed && (w == 0 || w == sub.nodes.size() - 1);
    };
    if (!isEnd(sa, wa) || !isEnd(sb, wb))
        return false;

    if (sa == sb) {
        // The two ends of one open curve: joining them closes it.
        subpaths[sa].closed = true;
        return true;
    }

    // Orient both so that the join happens at the end of the first and the
    // start of the second, then concatenate.
    Subpath first = subpaths.at(sa);
    Subpath second = subpaths.at(sb);
    if (wa == 0)
        reverseNodes(first);
    if (wb != 0)
        reverseNodes(second);

    if (QLineF(first.nodes.last().point, second.nodes.first().point).length() <= kSame) {
        // Coincident ends merge into one node rather than leaving a segment of
        // no length behind.
        CurveNode merged = first.nodes.last();
        merged.out = second.nodes.first().out;
        merged.type = NodeType::Sharp;
        first.nodes[first.nodes.size() - 1] = merged;
        second.nodes.removeFirst();
    }
    first.nodes += second.nodes;
    first.closed = false;

    const int high = qMax(sa, sb);
    const int low = qMin(sa, sb);
    subpaths.remove(high);
    subpaths.remove(low);
    subpaths.insert(low, first);
    return true;
}

void Curve::reverseNodes(Subpath &s)
{
    QVector<CurveNode> flipped;
    flipped.reserve(s.nodes.size());
    for (int i = s.nodes.size() - 1; i >= 0; --i) {
        CurveNode n = s.nodes.at(i);
        std::swap(n.in, n.out);
        flipped.append(n);
    }
    s.nodes = flipped;
}

bool Curve::reverse(int index)
{
    int si = 0;
    if (!locate(index, &si, nullptr))
        return false;
    Subpath &s = subpaths[si];
    reverseNodes(s);
    if (s.closed) {
        // A closed subpath's start node is arbitrary, but reversing the list
        // moves it; put it back so the nodes keep their indices.
        s.nodes.prepend(s.nodes.takeLast());
    }
    return true;
}

bool Curve::breakAt(int index)
{
    int si = 0;
    int wi = 0;
    if (!locate(index, &si, &wi))
        return false;
    Subpath &s = subpaths[si];

    if (s.closed) {
        // Open the ring at this node: the node becomes both ends, so every
        // segment survives and only the join is gone.
        QVector<CurveNode> rotated;
        rotated.reserve(s.nodes.size() + 1);
        const int n = s.nodes.size();
        for (int i = 0; i < n; ++i)
            rotated.append(s.nodes.at((wi + i) % n));
        CurveNode tail = s.nodes.at(wi);
        tail.out = QPointF();
        rotated.append(tail);
        rotated[0].in = QPointF();
        rotated[0].type = NodeType::Sharp;
        rotated[rotated.size() - 1].type = NodeType::Sharp;
        s.nodes = rotated;
        s.closed = false;
        return true;
    }

    if (wi == 0 || wi == s.nodes.size() - 1)
        return false; // an end is already broken

    Subpath head;
    head.nodes = s.nodes.mid(0, wi + 1);
    head.nodes[head.nodes.size() - 1].out = QPointF();
    head.nodes[head.nodes.size() - 1].type = NodeType::Sharp;
    Subpath tail;
    tail.nodes = s.nodes.mid(wi);
    tail.nodes[0].in = QPointF();
    tail.nodes[0].type = NodeType::Sharp;
    subpaths.remove(si);
    subpaths.insert(si, tail);
    subpaths.insert(si, head);
    return true;
}

bool Curve::closeSubpath(int index)
{
    int si = 0;
    if (!locate(index, &si, nullptr))
        return false;
    if (subpaths.at(si).nodes.size() < 3)
        return false;
    subpaths[si].closed = true;
    return true;
}

bool Curve::smooth(const QVector<int> &indices)
{
    bool any = false;
    for (int index : indices) {
        int si = 0;
        int wi = 0;
        if (!locate(index, &si, &wi))
            continue;
        Subpath &s = subpaths[si];
        const int n = s.nodes.size();
        if (n < 2)
            continue;
        CurveNode &target = s.nodes[wi];
        target.type = NodeType::Smooth;
        const QPointF direction = tangentAt(s, wi);
        if (isNull(direction))
            continue;
        const bool hasPrev = s.closed || wi > 0;
        const bool hasNext = s.closed || wi < n - 1;
        const double toPrev =
            hasPrev ? QLineF(target.point, s.nodes.at((wi - 1 + n) % n).point).length() : 0.0;
        const double toNext =
            hasNext ? QLineF(target.point, s.nodes.at((wi + 1) % n).point).length() : 0.0;
        target.in = -direction * toPrev / 3.0;
        target.out = direction * toNext / 3.0;
        any = true;
    }
    return any;
}

int Curve::nodeAt(const QPointF &point, double tolerance) const
{
    int best = -1;
    double nearest = tolerance;
    const int count = nodeCount();
    for (int i = 0; i < count; ++i) {
        const double d = QLineF(node(i)->point, point).length();
        if (d <= nearest) {
            nearest = d;
            best = i;
        }
    }
    return best;
}

bool Curve::segmentAt(const QPointF &point, double tolerance, int *subpath, int *segment,
                      double *t) const
{
    // Sampled rather than solved: the nearest point on a cubic is a quintic,
    // and 32 samples per segment is well inside a pointer's own precision.
    const int samples = 32;
    double nearest = tolerance;
    bool found = false;
    for (int si = 0; si < subpaths.size(); ++si) {
        const Subpath &s = subpaths.at(si);
        for (int seg = 0; seg < s.segmentCount(); ++seg) {
            QPointF c[4];
            if (!s.segment(seg, c))
                continue;
            for (int k = 0; k <= samples; ++k) {
                const double at = double(k) / samples;
                const double d = QLineF(bezierAt(c, at), point).length();
                if (d <= nearest) {
                    nearest = d;
                    found = true;
                    if (subpath)
                        *subpath = si;
                    if (segment)
                        *segment = seg;
                    if (t)
                        *t = at;
                }
            }
        }
    }
    return found;
}

// --- making curves ---------------------------------------------------------

Curve Curve::line(const QPointF &from, const QPointF &to)
{
    Curve c;
    Subpath s;
    CurveNode a;
    a.point = from;
    CurveNode b;
    b.point = to;
    s.nodes = {a, b};
    c.subpaths.append(s);
    return c;
}

Curve Curve::polygon(const QPolygonF &points)
{
    Curve c;
    Subpath s;
    s.closed = true;
    for (const QPointF &p : points) {
        CurveNode n;
        n.point = p;
        s.nodes.append(n);
    }
    if (s.nodes.size() >= 2)
        c.subpaths.append(s);
    return c;
}

Curve Curve::fitFreehand(const QVector<QPointF> &samples, double smoothness)
{
    Curve c;
    if (samples.size() < 2)
        return c;

    // Smoothness is how hard the fit pulls, and it pulls by dropping samples:
    // a hand drawing a circle produces hundreds of points that a dozen nodes
    // describe better than they do.
    const double epsilon = 0.4 + qBound(0.0, smoothness, 1.0) * 7.6;
    QVector<QPointF> kept = simplify(samples, epsilon);
    if (kept.size() < 2)
        kept = {samples.first(), samples.last()};

    Subpath s;
    for (const QPointF &p : kept) {
        CurveNode n;
        n.point = p;
        n.type = NodeType::Smooth;
        s.nodes.append(n);
    }
    // A stroke that ends where it started is a closed curve, which is what
    // drawing a circle freehand is trying to do.
    if (kept.size() > 2 && QLineF(kept.first(), kept.last()).length() <= 6.0) {
        s.nodes.removeLast();
        s.closed = s.nodes.size() >= 3;
    }
    c.subpaths.append(s);

    QVector<int> all;
    for (int i = 0; i < c.nodeCount(); ++i)
        all.append(i);
    c.smooth(all);
    return c;
}

Curve Curve::fromPath(const QPainterPath &path)
{
    Curve c;
    c.fillRule = path.fillRule();
    Subpath current;

    const auto flush = [&c, &current] {
        if (current.nodes.size() < 2) {
            current = Subpath();
            return;
        }
        // Qt closes a subpath by returning to its first point; a node on top
        // of the first one is that return and not a node a person put there.
        if (current.nodes.size() > 2
            && QLineF(current.nodes.first().point, current.nodes.last().point).length() <= 0.01) {
            current.nodes.first().in = current.nodes.last().in;
            current.nodes.removeLast();
            current.closed = true;
        }
        c.subpaths.append(current);
        current = Subpath();
    };

    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement: {
            flush();
            CurveNode n;
            n.point = QPointF(e.x, e.y);
            current.nodes.append(n);
            break;
        }
        case QPainterPath::LineToElement: {
            CurveNode n;
            n.point = QPointF(e.x, e.y);
            current.nodes.append(n);
            break;
        }
        case QPainterPath::CurveToElement: {
            if (current.nodes.isEmpty() || i + 2 >= path.elementCount())
                break;
            const QPainterPath::Element c2 = path.elementAt(i + 1);
            const QPainterPath::Element end = path.elementAt(i + 2);
            CurveNode &from = current.nodes[current.nodes.size() - 1];
            from.out = QPointF(e.x, e.y) - from.point;
            CurveNode n;
            n.point = QPointF(end.x, end.y);
            n.in = QPointF(c2.x, c2.y) - n.point;
            current.nodes.append(n);
            i += 2;
            break;
        }
        case QPainterPath::CurveToDataElement:
            break;
        }
    }
    flush();

    // A node whose two handles are collinear came out of a curve that was
    // smooth there, and saying so makes dragging it behave.
    for (Subpath &s : c.subpaths) {
        for (CurveNode &n : s.nodes) {
            if (!n.hasIn() || !n.hasOut())
                continue;
            const QPointF a = unit(-n.in);
            const QPointF b = unit(n.out);
            if (QLineF(a, b).length() < 0.02)
                n.type = qFuzzyCompare(length(n.in) + 1.0, length(n.out) + 1.0)
                    ? NodeType::Symmetric
                    : NodeType::Smooth;
        }
    }
    return c;
}

// --- serialisation ---------------------------------------------------------

QJsonObject Curve::toJson() const
{
    QJsonObject o;
    if (fillRule == Qt::OddEvenFill)
        o[QStringLiteral("fillRule")] = QStringLiteral("even-odd");
    QJsonArray paths;
    for (const Subpath &s : subpaths) {
        QJsonObject sub;
        if (s.closed)
            sub[QStringLiteral("closed")] = true;
        QJsonArray nodes;
        for (const CurveNode &n : s.nodes) {
            QJsonObject node;
            node[QStringLiteral("p")] = pointJson(n.point);
            if (n.hasIn())
                node[QStringLiteral("i")] = pointJson(n.in);
            if (n.hasOut())
                node[QStringLiteral("o")] = pointJson(n.out);
            if (n.type != NodeType::Sharp)
                node[QStringLiteral("t")] = nodeTypeToken(n.type);
            nodes.append(node);
        }
        sub[QStringLiteral("nodes")] = nodes;
        paths.append(sub);
    }
    o[QStringLiteral("subpaths")] = paths;
    return o;
}

Curve Curve::fromJson(const QJsonObject &o)
{
    Curve c;
    if (o.value(QStringLiteral("fillRule")).toString() == QLatin1String("even-odd"))
        c.fillRule = Qt::OddEvenFill;
    const QJsonArray paths = o.value(QStringLiteral("subpaths")).toArray();
    for (const QJsonValue &v : paths) {
        const QJsonObject sub = v.toObject();
        Subpath s;
        s.closed = sub.value(QStringLiteral("closed")).toBool(false);
        const QJsonArray nodes = sub.value(QStringLiteral("nodes")).toArray();
        for (const QJsonValue &nv : nodes) {
            const QJsonObject no = nv.toObject();
            CurveNode n;
            n.point = pointFromJson(no.value(QStringLiteral("p")));
            n.in = pointFromJson(no.value(QStringLiteral("i")));
            n.out = pointFromJson(no.value(QStringLiteral("o")));
            n.type = nodeTypeFromToken(no.value(QStringLiteral("t")).toString());
            s.nodes.append(n);
        }
        if (s.nodes.size() >= 2)
            c.subpaths.append(s);
    }
    return c;
}

} // namespace Doc

#pragma once

#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

// Connectors: the lines that link shapes and stay linked when the shapes move
// (`X5` p. 232; UI spec §9.30 and §9.31).
//
// This is the smallest part of the phase and the one with the clearest
// contract. A connector stores **which objects it joins and which of their
// connection points**, never where its own ends are. Its geometry is derived
// on every paint from the two boxes, which is exactly what "links maintained
// when shapes move" means: there is nothing to maintain, because there is no
// stored position that could be stale.
//
// `route()` is a pure function of two points and two directions, so an
// organisation chart's hundred elbows are a hundred calls to one tested
// function.
namespace Content {

/** §9.30's Connector Type. */
enum class ConnectorKind {
    Straight,
    Elbow,
    Curved,
};

QString connectorKindToken(ConnectorKind kind);
ConnectorKind connectorKindFromToken(const QString &token);
QString connectorKindName(ConnectorKind kind);

/** §9.30's Routing, for an elbow. */
enum class Routing {
    /** Leave first along whichever axis the two points are further apart on,
     *  which is the route that looks deliberate rather than the route that is
     *  shortest. */
    Automatic,
    HorizontalFirst,
    VerticalFirst,
};

QString routingToken(Routing routing);
Routing routingFromToken(const QString &token);
QString routingName(Routing routing);

/** §9.31's Direction: which way a connector leaves a point. `Any` lets the
 *  router choose, which is what a point in the middle of an edge wants. */
enum class PointDirection {
    Any,
    Left,
    Right,
    Up,
    Down,
};

QString pointDirectionToken(PointDirection direction);
PointDirection pointDirectionFromToken(const QString &token);
QString pointDirectionName(PointDirection direction);

/** A point on a shape a connector may attach to — what the Connection Point
 *  tool adds (§9.31). Stored as a fraction of the shape's bounding box, so it
 *  stays where it was put when the shape is resized. */
struct ConnectionPoint
{
    double x = 0.5;
    double y = 0.5;
    PointDirection direction = PointDirection::Any;

    /** The point in page coordinates, given the shape's box. */
    QPointF on(const QRectF &box) const
    {
        return QPointF(box.left() + box.width() * x, box.top() + box.height() * y);
    }

    bool operator==(const ConnectionPoint &o) const
    {
        return qFuzzyCompare(x + 1.0, o.x + 1.0) && qFuzzyCompare(y + 1.0, o.y + 1.0)
            && direction == o.direction;
    }
    bool operator!=(const ConnectionPoint &o) const { return !(*this == o); }

    QJsonObject toJson() const;
    static ConnectionPoint fromJson(const QJsonObject &o);
};

/** The four points every shape has whether or not anyone has added any: the
 *  middle of each edge, each leaving outwards. §9.31's Reset Points goes back
 *  to these. */
QVector<ConnectionPoint> defaultPoints();

/** The point of @a points nearest @a target, with the defaults used when the
 *  list is empty. Returns the index, or -1 for an empty box. */
int nearestPoint(const QVector<ConnectionPoint> &points, const QRectF &box,
                 const QPointF &target);

struct Connector
{
    ConnectorKind kind = ConnectorKind::Elbow;
    Routing routing = Routing::Automatic;
    /** Points, for an elbow's rounded corners. */
    double cornerRadius = 4.0;

    /** What each end is attached to, and which of its connection points.
     *  An empty id means the end is free and `startFree` / `endFree` says
     *  where it is, in page coordinates — a connector dragged from a shape
     *  into empty space, which X9 allows. */
    QString startObject;
    int startPoint = -1;
    QPointF startFree;
    QString endObject;
    int endPoint = -1;
    QPointF endFree;

    bool isAttachedAtStart() const { return !startObject.isEmpty(); }
    bool isAttachedAtEnd() const { return !endObject.isEmpty(); }
    /** §9.30's Detach: both ends become free, where they currently are. */
    void detach(const QPointF &from, const QPointF &to);

    QJsonObject toJson() const;
    static Connector fromJson(const QJsonObject &o);
};

/** Where an end sits and which way it leaves: resolved from the object it is
 *  attached to, or from the free position. */
struct ConnectorEnd
{
    QPointF at;
    PointDirection direction = PointDirection::Any;
    /** The box the end is attached to, for a route that has to keep clear of
     *  it. Null when the end is free. */
    QRectF box;
};

/** The route's corner points, without the rounding — what a test asserts, what
 *  the elbow's radius is applied to, and what a connector object stores so
 *  that its outline can be drawn and hit-tested without reaching back into the
 *  publication. Always at least the two ends. */
QVector<QPointF> routePoints(const Connector &connector, const ConnectorEnd &from,
                             const ConnectorEnd &to);

/** The path through @a points: straight lines, rounded elbows or one smooth
 *  curve, as @a connector asks. Separate from `route()` because a connector
 *  object stores its corner points and has to be able to draw them again
 *  without knowing where the shapes it joins are. */
QPainterPath pathThrough(const Connector &connector, const QVector<QPointF> &points);

/** The path from @a from to @a to, in page coordinates —
 *  `pathThrough(routePoints(…))`. */
QPainterPath route(const Connector &connector, const ConnectorEnd &from,
                   const ConnectorEnd &to);

} // namespace Content

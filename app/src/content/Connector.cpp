#include "Connector.h"

#include <QJsonArray>
#include <QLineF>

#include <cmath>

namespace Content {

// ------------------------------------------------------------- the tokens ---

QString connectorKindToken(ConnectorKind kind)
{
    switch (kind) {
    case ConnectorKind::Straight: return QStringLiteral("straight");
    case ConnectorKind::Elbow: return QStringLiteral("elbow");
    case ConnectorKind::Curved: return QStringLiteral("curved");
    }
    return QStringLiteral("elbow");
}

ConnectorKind connectorKindFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("straight")) return ConnectorKind::Straight;
    if (t == QLatin1String("curved")) return ConnectorKind::Curved;
    return ConnectorKind::Elbow;
}

QString connectorKindName(ConnectorKind kind)
{
    switch (kind) {
    case ConnectorKind::Straight: return QStringLiteral("Straight");
    case ConnectorKind::Elbow: return QStringLiteral("Elbow");
    case ConnectorKind::Curved: return QStringLiteral("Curved");
    }
    return QStringLiteral("Elbow");
}

QString routingToken(Routing routing)
{
    switch (routing) {
    case Routing::Automatic: return QStringLiteral("automatic");
    case Routing::HorizontalFirst: return QStringLiteral("horizontal-first");
    case Routing::VerticalFirst: return QStringLiteral("vertical-first");
    }
    return QStringLiteral("automatic");
}

Routing routingFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("horizontal-first")) return Routing::HorizontalFirst;
    if (t == QLatin1String("vertical-first")) return Routing::VerticalFirst;
    return Routing::Automatic;
}

QString routingName(Routing routing)
{
    switch (routing) {
    case Routing::Automatic: return QStringLiteral("Automatic");
    case Routing::HorizontalFirst: return QStringLiteral("Horizontal First");
    case Routing::VerticalFirst: return QStringLiteral("Vertical First");
    }
    return QStringLiteral("Automatic");
}

QString pointDirectionToken(PointDirection direction)
{
    switch (direction) {
    case PointDirection::Any: return QStringLiteral("any");
    case PointDirection::Left: return QStringLiteral("left");
    case PointDirection::Right: return QStringLiteral("right");
    case PointDirection::Up: return QStringLiteral("up");
    case PointDirection::Down: return QStringLiteral("down");
    }
    return QStringLiteral("any");
}

PointDirection pointDirectionFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("left")) return PointDirection::Left;
    if (t == QLatin1String("right")) return PointDirection::Right;
    if (t == QLatin1String("up")) return PointDirection::Up;
    if (t == QLatin1String("down")) return PointDirection::Down;
    return PointDirection::Any;
}

QString pointDirectionName(PointDirection direction)
{
    const QString token = pointDirectionToken(direction);
    return token.left(1).toUpper() + token.mid(1);
}

// ----------------------------------------------------- ConnectionPoint ---

QJsonObject ConnectionPoint::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("x")] = x;
    o[QStringLiteral("y")] = y;
    if (direction != PointDirection::Any)
        o[QStringLiteral("direction")] = pointDirectionToken(direction);
    return o;
}

ConnectionPoint ConnectionPoint::fromJson(const QJsonObject &o)
{
    ConnectionPoint p;
    p.x = qBound(0.0, o.value(QStringLiteral("x")).toDouble(0.5), 1.0);
    p.y = qBound(0.0, o.value(QStringLiteral("y")).toDouble(0.5), 1.0);
    p.direction = pointDirectionFromToken(o.value(QStringLiteral("direction")).toString());
    return p;
}

QVector<ConnectionPoint> defaultPoints()
{
    return {
        ConnectionPoint{0.5, 0.0, PointDirection::Up},
        ConnectionPoint{1.0, 0.5, PointDirection::Right},
        ConnectionPoint{0.5, 1.0, PointDirection::Down},
        ConnectionPoint{0.0, 0.5, PointDirection::Left},
    };
}

int nearestPoint(const QVector<ConnectionPoint> &points, const QRectF &box,
                 const QPointF &target)
{
    if (box.isNull())
        return -1;
    const QVector<ConnectionPoint> candidates = points.isEmpty() ? defaultPoints() : points;
    int best = -1;
    double shortest = 0;
    for (int i = 0; i < candidates.size(); ++i) {
        const QPointF at = candidates.at(i).on(box);
        const double distance = QLineF(at, target).length();
        if (best < 0 || distance < shortest) {
            best = i;
            shortest = distance;
        }
    }
    return best;
}

// ------------------------------------------------------------- Connector ---

void Connector::detach(const QPointF &from, const QPointF &to)
{
    startObject.clear();
    startPoint = -1;
    startFree = from;
    endObject.clear();
    endPoint = -1;
    endFree = to;
}

QJsonObject Connector::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = connectorKindToken(kind);
    if (routing != Routing::Automatic)
        o[QStringLiteral("routing")] = routingToken(routing);
    if (!qFuzzyCompare(cornerRadius, 4.0))
        o[QStringLiteral("cornerRadius")] = cornerRadius;
    if (!startObject.isEmpty()) {
        o[QStringLiteral("startObject")] = startObject;
        o[QStringLiteral("startPoint")] = startPoint;
    } else {
        o[QStringLiteral("startX")] = startFree.x();
        o[QStringLiteral("startY")] = startFree.y();
    }
    if (!endObject.isEmpty()) {
        o[QStringLiteral("endObject")] = endObject;
        o[QStringLiteral("endPoint")] = endPoint;
    } else {
        o[QStringLiteral("endX")] = endFree.x();
        o[QStringLiteral("endY")] = endFree.y();
    }
    return o;
}

Connector Connector::fromJson(const QJsonObject &o)
{
    Connector c;
    c.kind = connectorKindFromToken(o.value(QStringLiteral("kind")).toString());
    c.routing = routingFromToken(o.value(QStringLiteral("routing")).toString());
    c.cornerRadius = o.value(QStringLiteral("cornerRadius")).toDouble(4.0);
    c.startObject = o.value(QStringLiteral("startObject")).toString();
    c.startPoint = o.value(QStringLiteral("startPoint")).toInt(-1);
    c.startFree = QPointF(o.value(QStringLiteral("startX")).toDouble(0),
                          o.value(QStringLiteral("startY")).toDouble(0));
    c.endObject = o.value(QStringLiteral("endObject")).toString();
    c.endPoint = o.value(QStringLiteral("endPoint")).toInt(-1);
    c.endFree = QPointF(o.value(QStringLiteral("endX")).toDouble(0),
                        o.value(QStringLiteral("endY")).toDouble(0));
    return c;
}

// ---------------------------------------------------------------- routing ---

namespace {

/** How far a connector stands off a shape before it turns: enough that the
 *  corner is visibly outside the box rather than touching it. */
constexpr double kStandOff = 12.0;

QPointF step(const QPointF &from, PointDirection direction, double distance)
{
    switch (direction) {
    case PointDirection::Left: return from + QPointF(-distance, 0);
    case PointDirection::Right: return from + QPointF(distance, 0);
    case PointDirection::Up: return from + QPointF(0, -distance);
    case PointDirection::Down: return from + QPointF(0, distance);
    case PointDirection::Any: break;
    }
    return from;
}

} // namespace

QVector<QPointF> routePoints(const Connector &connector, const ConnectorEnd &from,
                             const ConnectorEnd &to)
{
    QVector<QPointF> points;
    points.append(from.at);

    if (connector.kind == ConnectorKind::Straight) {
        points.append(to.at);
        return points;
    }

    // Each end leaves its shape along its point's own direction before the
    // route is free to turn — which is what stops a connector from starting
    // off *into* the shape it is attached to.
    const QPointF a = from.direction == PointDirection::Any
        ? from.at
        : step(from.at, from.direction, kStandOff);
    const QPointF b = to.direction == PointDirection::Any
        ? to.at
        : step(to.at, to.direction, kStandOff);
    if (a != from.at)
        points.append(a);

    const double dx = b.x() - a.x();
    const double dy = b.y() - a.y();
    bool horizontalFirst = false;
    switch (connector.routing) {
    case Routing::HorizontalFirst:
        horizontalFirst = true;
        break;
    case Routing::VerticalFirst:
        horizontalFirst = false;
        break;
    case Routing::Automatic:
        // Leave along the axis the two are further apart on: the dog-leg then
        // reads as one long run with a short jog rather than a staircase.
        // A point with a direction of its own has already said which way it
        // goes, and that wins.
        if (from.direction == PointDirection::Left || from.direction == PointDirection::Right)
            horizontalFirst = true;
        else if (from.direction == PointDirection::Up || from.direction == PointDirection::Down)
            horizontalFirst = false;
        else
            horizontalFirst = qAbs(dx) >= qAbs(dy);
        break;
    }

    if (!qFuzzyIsNull(dx) || !qFuzzyIsNull(dy)) {
        if (horizontalFirst) {
            // Along, across, along: two corners, so the run meets both ends
            // squarely however they are oriented.
            const double middle = a.x() + dx / 2;
            if (qFuzzyIsNull(dy)) {
                // Already level: one straight run.
            } else if (from.direction == PointDirection::Left
                       || from.direction == PointDirection::Right
                       || from.direction == PointDirection::Any) {
                points.append(QPointF(middle, a.y()));
                points.append(QPointF(middle, b.y()));
            } else {
                points.append(QPointF(b.x(), a.y()));
            }
        } else {
            const double middle = a.y() + dy / 2;
            if (qFuzzyIsNull(dx)) {
                // Already in line.
            } else if (from.direction == PointDirection::Up
                       || from.direction == PointDirection::Down
                       || from.direction == PointDirection::Any) {
                points.append(QPointF(a.x(), middle));
                points.append(QPointF(b.x(), middle));
            } else {
                points.append(QPointF(a.x(), b.y()));
            }
        }
    }

    if (b != to.at)
        points.append(b);
    points.append(to.at);

    // Drop points that repeat and points that sit on the line between their
    // neighbours: an elbow with a zero-length segment draws a visible notch
    // once the corner radius is applied.
    QVector<QPointF> tidied;
    for (const QPointF &p : points) {
        if (!tidied.isEmpty() && QLineF(tidied.last(), p).length() < 0.01)
            continue;
        if (tidied.size() >= 2) {
            const QPointF &back = tidied.at(tidied.size() - 2);
            const QPointF &last = tidied.last();
            const bool straightX = qFuzzyCompare(back.x() + 1.0, last.x() + 1.0)
                && qFuzzyCompare(last.x() + 1.0, p.x() + 1.0);
            const bool straightY = qFuzzyCompare(back.y() + 1.0, last.y() + 1.0)
                && qFuzzyCompare(last.y() + 1.0, p.y() + 1.0);
            if (straightX || straightY) {
                tidied.removeLast();
            }
        }
        tidied.append(p);
    }
    return tidied;
}

QPainterPath route(const Connector &connector, const ConnectorEnd &from,
                   const ConnectorEnd &to)
{
    return pathThrough(connector, routePoints(connector, from, to));
}

QPainterPath pathThrough(const Connector &connector, const QVector<QPointF> &points)
{
    QPainterPath path;
    if (points.isEmpty())
        return path;
    path.moveTo(points.first());
    if (points.size() == 1)
        return path;

    if (connector.kind == ConnectorKind::Curved) {
        // One smooth curve through the corners: each segment's control points
        // sit a third of the way along it, which gives a curve that passes
        // through every corner without overshooting.
        for (int i = 1; i < points.size(); ++i) {
            const QPointF &a = points.at(i - 1);
            const QPointF &b = points.at(i);
            const QPointF delta = b - a;
            path.cubicTo(a + delta / 3.0, b - delta / 3.0, b);
        }
        return path;
    }

    const double radius = connector.kind == ConnectorKind::Elbow
        ? qMax(0.0, connector.cornerRadius)
        : 0.0;
    if (radius <= 0.01) {
        for (int i = 1; i < points.size(); ++i)
            path.lineTo(points.at(i));
        return path;
    }

    // Rounded corners: stop short of each corner, curve through it, carry on.
    // The radius is cut down to half of the shorter of the two segments it
    // sits between, so a tight dog-leg rounds as much as it can rather than
    // folding over itself.
    for (int i = 1; i < points.size() - 1; ++i) {
        const QPointF &before = points.at(i - 1);
        const QPointF &corner = points.at(i);
        const QPointF &after = points.at(i + 1);
        const double in = QLineF(before, corner).length();
        const double out = QLineF(corner, after).length();
        const double r = qMin(radius, qMin(in, out) / 2);
        const QPointF enter = corner + (before - corner) / in * r;
        const QPointF leave = corner + (after - corner) / out * r;
        path.lineTo(enter);
        path.quadTo(corner, leave);
    }
    path.lineTo(points.last());
    return path;
}

} // namespace Content

#include "MeshWarp.h"

#include <QJsonArray>
#include <QLineF>
#include <QPolygonF>

#include <cmath>

namespace Doc {
namespace {

double catmullRom(double p0, double p1, double p2, double p3, double t)
{
    // Exact for straight data, which is what makes a smooth mesh that nobody
    // has dragged the identity map rather than a slightly wobbly one.
    const double t2 = t * t;
    const double t3 = t2 * t;
    return 0.5
        * ((2.0 * p1) + (-p0 + p2) * t + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
           + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

QPointF catmullRom(const QPointF &p0, const QPointF &p1, const QPointF &p2, const QPointF &p3,
                   double t)
{
    return QPointF(catmullRom(p0.x(), p1.x(), p2.x(), p3.x(), t),
                   catmullRom(p0.y(), p1.y(), p2.y(), p3.y(), t));
}

/** A control point, with indices outside the grid **extrapolated** rather
 *  than clamped.
 *
 *  This is the difference between a smooth mesh that is the identity when
 *  nobody has dragged it and one that is nearly the identity. A Catmull-Rom
 *  is exact for straight data, but only if the two phantom control points
 *  either side of the span continue the straight line — duplicating the end
 *  point instead puts a kink in every edge cell, which on a 1 × 1 mesh is
 *  every cell there is. */
QPointF gridPoint(const Mesh &m, int row, int col)
{
    const auto alongRow = [&m, col](int r) -> QPointF {
        if (col < 0)
            return 2.0 * m.point(r, 0) - m.point(r, qMin(1, m.columns));
        if (col > m.columns)
            return 2.0 * m.point(r, m.columns) - m.point(r, qMax(0, m.columns - 1));
        return m.point(r, col);
    };
    if (row < 0)
        return 2.0 * alongRow(0) - alongRow(qMin(1, m.rows));
    if (row > m.rows)
        return 2.0 * alongRow(m.rows) - alongRow(qMax(0, m.rows - 1));
    return alongRow(row);
}

} // namespace

bool Mesh::isSet() const
{
    return columns > 0 && rows > 0 && points.size() == pointCount();
}

QPointF Mesh::point(int row, int column) const
{
    if (!isSet())
        return QPointF();
    // Clamped by value and not with qBound(), which returns a reference: MSVC
    // 14.52 at /O2 picked between qBound's two references with a cmov from a
    // stack slot it never wrote, and read the index through whatever was left
    // there -- an access violation on every smooth mesh, in a Windows user's
    // mesh-warp drag as in the test (JAN-1145).
    const int r = row < 0 ? 0 : (row > rows ? rows : row);
    const int c = column < 0 ? 0 : (column > columns ? columns : column);
    return points.at(r * (columns + 1) + c);
}

void Mesh::setPoint(int row, int column, const QPointF &at)
{
    if (!isSet())
        return;
    if (row < 0 || row > rows || column < 0 || column > columns)
        return;
    points[row * (columns + 1) + column] = at;
}

int Mesh::nodeAt(const QPointF &at, double tolerance) const
{
    int best = -1;
    double nearest = tolerance;
    for (int i = 0; i < points.size(); ++i) {
        const double d = QLineF(points.at(i), at).length();
        if (d <= nearest) {
            nearest = d;
            best = i;
        }
    }
    return best;
}

QPointF Mesh::restPosition(int index, const QSizeF &size) const
{
    if (columns <= 0 || rows <= 0 || index < 0 || index >= pointCount())
        return QPointF();
    const int row = index / (columns + 1);
    const int column = index % (columns + 1);
    return QPointF(size.width() * column / columns, size.height() * row / rows);
}

Mesh Mesh::regular(const QSizeF &size, int columns, int rows)
{
    Mesh m;
    m.columns = qBound(1, columns, 8);
    m.rows = qBound(1, rows, 8);
    m.preset = QStringLiteral("custom");
    m.points.reserve(m.pointCount());
    for (int r = 0; r <= m.rows; ++r) {
        for (int c = 0; c <= m.columns; ++c)
            m.points.append(QPointF(size.width() * c / m.columns, size.height() * r / m.rows));
    }
    return m;
}

QStringList Mesh::presets()
{
    return {QStringLiteral("perspective-left"),  QStringLiteral("perspective-right"),
            QStringLiteral("perspective-top"),   QStringLiteral("perspective-bottom"),
            QStringLiteral("slant"),             QStringLiteral("bulge"),
            QStringLiteral("pinch"),             QStringLiteral("arch-up"),
            QStringLiteral("arch-down"),         QStringLiteral("wave"),
            QStringLiteral("flag"),              QStringLiteral("custom")};
}

QString Mesh::presetName(const QString &preset)
{
    if (preset == QLatin1String("perspective-left"))
        return QStringLiteral("Perspective Left");
    if (preset == QLatin1String("perspective-right"))
        return QStringLiteral("Perspective Right");
    if (preset == QLatin1String("perspective-top"))
        return QStringLiteral("Perspective Top");
    if (preset == QLatin1String("perspective-bottom"))
        return QStringLiteral("Perspective Bottom");
    if (preset == QLatin1String("slant"))
        return QStringLiteral("Slant");
    if (preset == QLatin1String("bulge"))
        return QStringLiteral("Bulge");
    if (preset == QLatin1String("pinch"))
        return QStringLiteral("Pinch");
    if (preset == QLatin1String("arch-up"))
        return QStringLiteral("Arch Up");
    if (preset == QLatin1String("arch-down"))
        return QStringLiteral("Arch Down");
    if (preset == QLatin1String("wave"))
        return QStringLiteral("Wave");
    if (preset == QLatin1String("flag"))
        return QStringLiteral("Flag");
    return QStringLiteral("Custom");
}

Mesh Mesh::forPreset(const QString &preset, const QSizeF &size, int columns, int rows)
{
    Mesh m = regular(size, columns, rows);
    m.preset = preset.isEmpty() ? QStringLiteral("custom") : preset;
    const double w = size.width();
    const double h = size.height();
    if (w <= 0 || h <= 0 || preset.isEmpty() || preset == QLatin1String("custom"))
        return m;

    const double cx = w / 2.0;
    const double cy = h / 2.0;
    // Every preset is a function of the point's own place in the box, so each
    // one works at 2 × 2 and gets finer, not different, at 4 × 4.
    for (int i = 0; i < m.points.size(); ++i) {
        const QPointF rest = m.points.at(i);
        const double u = w > 0 ? rest.x() / w : 0.0; // 0 at the left, 1 at the right
        const double v = h > 0 ? rest.y() / h : 0.0;
        QPointF p = rest;

        if (preset == QLatin1String("perspective-left")) {
            p.setY(cy + (rest.y() - cy) * (0.55 + 0.45 * u));
        } else if (preset == QLatin1String("perspective-right")) {
            p.setY(cy + (rest.y() - cy) * (1.0 - 0.45 * u));
        } else if (preset == QLatin1String("perspective-top")) {
            p.setX(cx + (rest.x() - cx) * (0.55 + 0.45 * v));
        } else if (preset == QLatin1String("perspective-bottom")) {
            p.setX(cx + (rest.x() - cx) * (1.0 - 0.45 * v));
        } else if (preset == QLatin1String("slant")) {
            p.setX(rest.x() + 0.25 * w * (1.0 - v));
        } else if (preset == QLatin1String("bulge")) {
            // Push every point away from the centre, hardest in the middle of
            // each edge and not at all at the corners, where a bulge has to
            // stay pinned or the shape tears.
            const double nx = (u - 0.5) * 2.0;
            const double ny = (v - 0.5) * 2.0;
            const double corner = qMin(qAbs(nx), qAbs(ny));
            p.setX(rest.x() + nx * 0.16 * w * (1.0 - corner));
            p.setY(rest.y() + ny * 0.16 * h * (1.0 - corner));
        } else if (preset == QLatin1String("pinch")) {
            const double nx = (u - 0.5) * 2.0;
            const double ny = (v - 0.5) * 2.0;
            const double corner = qMin(qAbs(nx), qAbs(ny));
            p.setX(rest.x() - nx * 0.16 * w * (1.0 - corner));
            p.setY(rest.y() - ny * 0.16 * h * (1.0 - corner));
        } else if (preset == QLatin1String("arch-up")) {
            p.setY(rest.y() - 0.22 * h * std::sin(M_PI * u));
        } else if (preset == QLatin1String("arch-down")) {
            p.setY(rest.y() + 0.22 * h * std::sin(M_PI * u));
        } else if (preset == QLatin1String("wave")) {
            // A cosine rather than a sine: a sine is zero at 0, ½ and 1, which
            // is exactly where a 2 × 2 mesh's control points are, and a wave
            // that does nothing at the smallest mesh is not a wave.
            p.setY(rest.y() - 0.14 * h * std::cos(2.0 * M_PI * u));
        } else if (preset == QLatin1String("flag")) {
            p.setY(rest.y() - 0.12 * h * std::cos(2.0 * M_PI * u) * (0.15 + 0.85 * u));
        }
        m.points[i] = p;
    }
    return m;
}

QPointF warpPoint(const Mesh &mesh, const QSizeF &size, const QPointF &point)
{
    if (!mesh.isOn() || size.width() <= 0 || size.height() <= 0)
        return point;

    // Where the point is in the undistorted box, in grid coordinates.
    const double u = qBound(0.0, point.x() / size.width(), 1.0) * mesh.columns;
    const double v = qBound(0.0, point.y() / size.height(), 1.0) * mesh.rows;
    const int c = qBound(0, int(std::floor(u)), mesh.columns - 1);
    const int r = qBound(0, int(std::floor(v)), mesh.rows - 1);
    const double s = u - c;
    const double t = v - r;

    if (!mesh.smooth) {
        const QPointF p00 = mesh.point(r, c);
        const QPointF p10 = mesh.point(r, c + 1);
        const QPointF p01 = mesh.point(r + 1, c);
        const QPointF p11 = mesh.point(r + 1, c + 1);
        const QPointF top = p00 + (p10 - p00) * s;
        const QPointF bottom = p01 + (p11 - p01) * s;
        return top + (bottom - top) * t;
    }

    // Bicubic: a Catmull-Rom across each of four rows, then one down the
    // results, over a grid that extrapolates past its own edges.
    QPointF column[4];
    for (int k = 0; k < 4; ++k) {
        const int row = r - 1 + k;
        column[k] = catmullRom(gridPoint(mesh, row, c - 1), gridPoint(mesh, row, c),
                               gridPoint(mesh, row, c + 1), gridPoint(mesh, row, c + 2), s);
    }
    return catmullRom(column[0], column[1], column[2], column[3], t);
}

QPainterPath warpPath(const Mesh &mesh, const QSizeF &size, const QPainterPath &path)
{
    if (!mesh.isOn())
        return path;

    QPainterPath out;
    out.setFillRule(path.fillRule());
    // Sample finely enough that the warp's curvature shows: a straight edge
    // through a bulge is a curve, and a two-point line cannot be one.
    const double step = qMax(1.0, qMin(size.width(), size.height()) / 24.0);
    for (const QPolygonF &polygon : path.toSubpathPolygons()) {
        if (polygon.isEmpty())
            continue;
        bool first = true;
        for (int i = 0; i < polygon.size(); ++i) {
            const QPointF from = polygon.at(i);
            if (first) {
                out.moveTo(warpPoint(mesh, size, from));
                first = false;
            }
            if (i + 1 >= polygon.size())
                break;
            const QPointF to = polygon.at(i + 1);
            const double span = QLineF(from, to).length();
            const int steps = qMax(1, int(std::ceil(span / step)));
            for (int k = 1; k <= steps; ++k)
                out.lineTo(warpPoint(mesh, size, from + (to - from) * (double(k) / steps)));
        }
        if (polygon.isClosed())
            out.closeSubpath();
    }
    return out;
}

QJsonObject Mesh::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("columns")] = columns;
    o[QStringLiteral("rows")] = rows;
    if (!enabled)
        o[QStringLiteral("enabled")] = false;
    if (!warpFills)
        o[QStringLiteral("warpFills")] = false;
    if (!smooth)
        o[QStringLiteral("smooth")] = false;
    if (!preset.isEmpty())
        o[QStringLiteral("preset")] = preset;
    QJsonArray array;
    for (const QPointF &p : points) {
        array.append(p.x());
        array.append(p.y());
    }
    o[QStringLiteral("points")] = array;
    return o;
}

Mesh Mesh::fromJson(const QJsonObject &o)
{
    Mesh m;
    m.columns = o.value(QStringLiteral("columns")).toInt(0);
    m.rows = o.value(QStringLiteral("rows")).toInt(0);
    m.enabled = o.value(QStringLiteral("enabled")).toBool(true);
    m.warpFills = o.value(QStringLiteral("warpFills")).toBool(true);
    m.smooth = o.value(QStringLiteral("smooth")).toBool(true);
    m.preset = o.value(QStringLiteral("preset")).toString();
    const QJsonArray array = o.value(QStringLiteral("points")).toArray();
    for (int i = 0; i + 1 < array.size(); i += 2)
        m.points.append(QPointF(array.at(i).toDouble(), array.at(i + 1).toDouble()));
    // A mesh whose point count does not match its grid is not a mesh. Dropping
    // it leaves the object exactly as it was before it was warped, which is
    // the right way to fail.
    if (m.columns > 0 && m.rows > 0 && m.points.size() != m.pointCount())
        return Mesh();
    return m;
}

} // namespace Doc

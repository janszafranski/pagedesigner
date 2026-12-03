#include "SmartShape.h"

#include <QLineF>
#include <QPolygonF>

#include <cmath>

namespace Doc {
namespace Shapes {
namespace {

Parameter param(const QString &label, double value, const QPointF &from, const QPointF &to)
{
    Parameter p;
    p.label = label;
    p.value = value;
    p.from = from;
    p.to = to;
    return p;
}

Definition def(const QString &id, const QString &name, const QVector<Parameter> &parameters = {})
{
    Definition d;
    d.id = id;
    d.name = name;
    d.parameters = parameters;
    return d;
}

/** A regular @a sides-gon inscribed in @a size, first vertex at the top. */
QPolygonF regular(const QSizeF &size, int sides)
{
    QPolygonF poly;
    const double cx = size.width() / 2.0;
    const double cy = size.height() / 2.0;
    for (int i = 0; i < sides; ++i) {
        const double angle = -M_PI / 2.0 + 2.0 * M_PI * i / sides;
        poly << QPointF(cx + cx * std::cos(angle), cy + cy * std::sin(angle));
    }
    return poly;
}

/** A star of @a points points, the inner vertices at @a inner of the outer
 *  radius. */
QPolygonF star(const QSizeF &size, int points, double inner)
{
    QPolygonF poly;
    const double cx = size.width() / 2.0;
    const double cy = size.height() / 2.0;
    for (int i = 0; i < points * 2; ++i) {
        const double angle = -M_PI / 2.0 + M_PI * i / points;
        const double r = (i % 2 == 0) ? 1.0 : inner;
        poly << QPointF(cx + cx * r * std::cos(angle), cy + cy * r * std::sin(angle));
    }
    return poly;
}

QPainterPath closedPolygon(const QPolygonF &poly)
{
    QPainterPath p;
    if (poly.isEmpty())
        return p;
    p.addPolygon(poly);
    p.closeSubpath();
    return p;
}

double at(const QVector<double> &values, int index, double fallback)
{
    if (index < 0 || index >= values.size())
        return fallback;
    return qBound(0.0, values.at(index), 1.0);
}

const QVector<Definition> &table()
{
    // The 24 Smart Shapes. Every parameter's handle slides along a line in the
    // shape's own box, given as two fractions of it — which is what lets the
    // canvas draw and drag all of them with no per-shape code.
    static const QVector<Definition> shapes = {
        def(QStringLiteral("rectangle"), QStringLiteral("Rectangle"),
            {param(QStringLiteral("Corner Radius"), 0.0, QPointF(0, 0), QPointF(0.5, 0))}),
        def(QStringLiteral("ellipse"), QStringLiteral("Ellipse")),
        def(QStringLiteral("triangle"), QStringLiteral("Triangle"),
            {param(QStringLiteral("Apex"), 0.5, QPointF(0, 0), QPointF(1, 0))}),
        def(QStringLiteral("right-triangle"), QStringLiteral("Right Triangle")),
        def(QStringLiteral("diamond"), QStringLiteral("Diamond"),
            {param(QStringLiteral("Waist"), 0.5, QPointF(0, 0), QPointF(0, 1))}),
        def(QStringLiteral("pentagon"), QStringLiteral("Pentagon")),
        def(QStringLiteral("hexagon"), QStringLiteral("Hexagon")),
        def(QStringLiteral("octagon"), QStringLiteral("Octagon")),
        def(QStringLiteral("star-5"), QStringLiteral("Star 5"),
            {param(QStringLiteral("Point Depth"), 0.6, QPointF(0.5, 0.5), QPointF(0.5, 0.0))}),
        def(QStringLiteral("star-6"), QStringLiteral("Star 6"),
            {param(QStringLiteral("Point Depth"), 0.5, QPointF(0.5, 0.5), QPointF(0.5, 0.0))}),
        def(QStringLiteral("arrow"), QStringLiteral("Arrow"),
            {param(QStringLiteral("Head Size"), 0.35, QPointF(1, 0.5), QPointF(0, 0.5)),
             param(QStringLiteral("Shaft"), 0.45, QPointF(0.2, 0.5), QPointF(0.2, 0.0))}),
        def(QStringLiteral("double-arrow"), QStringLiteral("Double Arrow"),
            {param(QStringLiteral("Head Size"), 0.3, QPointF(0.5, 0.5), QPointF(0, 0.5)),
             param(QStringLiteral("Shaft"), 0.45, QPointF(0.5, 0.5), QPointF(0.5, 0.0))}),
        def(QStringLiteral("chevron"), QStringLiteral("Chevron"),
            {param(QStringLiteral("Notch"), 0.3, QPointF(0, 0.5), QPointF(0.6, 0.5))}),
        def(QStringLiteral("cross"), QStringLiteral("Cross"),
            {param(QStringLiteral("Arm Width"), 0.33, QPointF(0.5, 0), QPointF(0.0, 0))}),
        def(QStringLiteral("parallelogram"), QStringLiteral("Parallelogram"),
            {param(QStringLiteral("Slant"), 0.25, QPointF(0, 0), QPointF(0.8, 0))}),
        def(QStringLiteral("trapezoid"), QStringLiteral("Trapezoid"),
            {param(QStringLiteral("Taper"), 0.25, QPointF(0, 0), QPointF(0.5, 0))}),
        def(QStringLiteral("heart"), QStringLiteral("Heart")),
        def(QStringLiteral("lightning"), QStringLiteral("Lightning")),
        def(QStringLiteral("speech-bubble"), QStringLiteral("Speech Bubble"),
            {param(QStringLiteral("Tail Position"), 0.25, QPointF(0, 1), QPointF(1, 1)),
             param(QStringLiteral("Tail Size"), 0.25, QPointF(0.05, 1), QPointF(0.05, 0.5))}),
        def(QStringLiteral("cloud"), QStringLiteral("Cloud")),
        def(QStringLiteral("starburst"), QStringLiteral("Starburst"),
            {param(QStringLiteral("Point Depth"), 0.5, QPointF(0.5, 0.5), QPointF(0.5, 0.0)),
             param(QStringLiteral("Points"), 0.4, QPointF(0, 0.5), QPointF(1, 0.5))}),
        def(QStringLiteral("seal"), QStringLiteral("Seal"),
            {param(QStringLiteral("Scallops"), 0.4, QPointF(0, 0.5), QPointF(1, 0.5)),
             param(QStringLiteral("Depth"), 0.3, QPointF(0.5, 0.5), QPointF(0.5, 0.0))}),
        def(QStringLiteral("ribbon"), QStringLiteral("Ribbon"),
            {param(QStringLiteral("Fold"), 0.2, QPointF(0, 0.5), QPointF(0.4, 0.5)),
             param(QStringLiteral("Notch"), 0.4, QPointF(0, 0), QPointF(0.3, 0))}),
        def(QStringLiteral("pennant"), QStringLiteral("Pennant"),
            {param(QStringLiteral("Notch"), 0.3, QPointF(1, 0.5), QPointF(0.4, 0.5))}),
    };
    return shapes;
}

} // namespace

const QVector<Definition> &all()
{
    return table();
}

const Definition *find(const QString &id)
{
    for (const Definition &d : table()) {
        if (d.id == id)
            return &d;
    }
    return nullptr;
}

int parameterCount(const QString &id)
{
    const Definition *d = find(id);
    return d ? d->parameters.size() : 0;
}

QVector<double> defaults(const QString &id)
{
    QVector<double> values;
    const Definition *d = find(id);
    if (!d)
        return values;
    for (const Parameter &p : d->parameters)
        values.append(p.value);
    return values;
}

QPainterPath path(const QString &id, const QSizeF &sizeIn, const QVector<double> &values)
{
    const double w = qMax(0.01, sizeIn.width());
    const double h = qMax(0.01, sizeIn.height());
    const QSizeF size(w, h);
    const QVector<double> fallback = defaults(id);
    const auto p0 = [&] { return at(values, 0, at(fallback, 0, 0.5)); };
    const auto p1 = [&] { return at(values, 1, at(fallback, 1, 0.5)); };

    QPainterPath path;

    if (id == QLatin1String("rectangle")) {
        const double r = p0() * qMin(w, h) / 2.0;
        if (r > 0.01)
            path.addRoundedRect(QRectF(0, 0, w, h), r, r);
        else
            path.addRect(QRectF(0, 0, w, h));
        return path;
    }
    if (id == QLatin1String("ellipse")) {
        path.addEllipse(QRectF(0, 0, w, h));
        return path;
    }
    if (id == QLatin1String("triangle")) {
        return closedPolygon(QPolygonF() << QPointF(p0() * w, 0) << QPointF(w, h)
                                         << QPointF(0, h));
    }
    if (id == QLatin1String("right-triangle"))
        return closedPolygon(QPolygonF() << QPointF(0, 0) << QPointF(w, h) << QPointF(0, h));
    if (id == QLatin1String("diamond")) {
        const double waist = qBound(0.05, p0(), 0.95) * h;
        return closedPolygon(QPolygonF() << QPointF(w / 2, 0) << QPointF(w, waist)
                                         << QPointF(w / 2, h) << QPointF(0, waist));
    }
    if (id == QLatin1String("pentagon"))
        return closedPolygon(regular(size, 5));
    if (id == QLatin1String("hexagon"))
        return closedPolygon(regular(size, 6));
    if (id == QLatin1String("octagon"))
        return closedPolygon(regular(size, 8));
    if (id == QLatin1String("star-5"))
        return closedPolygon(star(size, 5, 0.85 - 0.7 * p0()));
    if (id == QLatin1String("star-6"))
        return closedPolygon(star(size, 6, 0.85 - 0.7 * p0()));

    if (id == QLatin1String("arrow")) {
        const double head = qBound(0.1, p0(), 0.9) * w;
        const double shaft = qBound(0.05, p1(), 0.95) * h;
        const double top = (h - shaft) / 2.0;
        return closedPolygon(QPolygonF()
                             << QPointF(0, top) << QPointF(w - head, top) << QPointF(w - head, 0)
                             << QPointF(w, h / 2) << QPointF(w - head, h)
                             << QPointF(w - head, top + shaft) << QPointF(0, top + shaft));
    }
    if (id == QLatin1String("double-arrow")) {
        const double head = qBound(0.05, p0(), 0.45) * w;
        const double shaft = qBound(0.05, p1(), 0.95) * h;
        const double top = (h - shaft) / 2.0;
        return closedPolygon(QPolygonF()
                             << QPointF(0, h / 2) << QPointF(head, 0) << QPointF(head, top)
                             << QPointF(w - head, top) << QPointF(w - head, 0) << QPointF(w, h / 2)
                             << QPointF(w - head, h) << QPointF(w - head, top + shaft)
                             << QPointF(head, top + shaft) << QPointF(head, h));
    }
    if (id == QLatin1String("chevron")) {
        const double notch = qBound(0.0, p0(), 0.6) * w;
        return closedPolygon(QPolygonF() << QPointF(0, 0) << QPointF(w - notch, 0)
                                         << QPointF(w, h / 2) << QPointF(w - notch, h)
                                         << QPointF(0, h) << QPointF(notch, h / 2));
    }
    if (id == QLatin1String("cross")) {
        const double arm = qBound(0.05, p0(), 0.49);
        const double ax = arm * w;
        const double ay = arm * h;
        return closedPolygon(QPolygonF()
                             << QPointF(ax, 0) << QPointF(w - ax, 0) << QPointF(w - ax, ay)
                             << QPointF(w, ay) << QPointF(w, h - ay) << QPointF(w - ax, h - ay)
                             << QPointF(w - ax, h) << QPointF(ax, h) << QPointF(ax, h - ay)
                             << QPointF(0, h - ay) << QPointF(0, ay) << QPointF(ax, ay));
    }
    if (id == QLatin1String("parallelogram")) {
        const double slant = qBound(0.0, p0(), 0.8) * w;
        return closedPolygon(QPolygonF() << QPointF(slant, 0) << QPointF(w, 0)
                                         << QPointF(w - slant, h) << QPointF(0, h));
    }
    if (id == QLatin1String("trapezoid")) {
        const double taper = qBound(0.0, p0(), 0.49) * w;
        return closedPolygon(QPolygonF() << QPointF(taper, 0) << QPointF(w - taper, 0)
                                         << QPointF(w, h) << QPointF(0, h));
    }

    if (id == QLatin1String("heart")) {
        // Two lobes and a point, as four cubics. The control points are
        // fractions of the box, so a heart stays a heart at any aspect.
        path.moveTo(w / 2, h);
        path.cubicTo(w * -0.05, h * 0.62, w * 0.08, h * -0.08, w / 2, h * 0.26);
        path.cubicTo(w * 0.92, h * -0.08, w * 1.05, h * 0.62, w / 2, h);
        path.closeSubpath();
        return path;
    }
    if (id == QLatin1String("lightning")) {
        return closedPolygon(QPolygonF()
                             << QPointF(w * 0.58, 0) << QPointF(w * 0.12, h * 0.52)
                             << QPointF(w * 0.44, h * 0.52) << QPointF(w * 0.30, h)
                             << QPointF(w * 0.90, h * 0.40) << QPointF(w * 0.54, h * 0.40)
                             << QPointF(w * 0.86, 0));
    }
    if (id == QLatin1String("speech-bubble")) {
        const double tailHeight = qBound(0.05, p1(), 0.5) * h;
        const double bodyHeight = h - tailHeight;
        const double radius = qMin(bodyHeight, w) * 0.18;
        const double tailAt = qBound(0.1, p0(), 0.9) * w;
        QPainterPath body;
        body.addRoundedRect(QRectF(0, 0, w, bodyHeight), radius, radius);
        QPainterPath tail;
        tail.addPolygon(QPolygonF() << QPointF(tailAt - w * 0.08, bodyHeight * 0.75)
                                    << QPointF(tailAt + w * 0.10, bodyHeight * 0.75)
                                    << QPointF(tailAt, h));
        tail.closeSubpath();
        return body.united(tail);
    }
    if (id == QLatin1String("cloud")) {
        // Five overlapping discs united, which is what a cloud is. Each lobe
        // is given as a rectangle in fractions of the box, so every one of
        // them is inside it however the box is shaped.
        static const double lobes[5][4] = {
            {0.00, 0.46, 0.40, 1.00}, {0.14, 0.16, 0.58, 0.78}, {0.44, 0.08, 0.84, 0.70},
            {0.60, 0.40, 1.00, 1.00}, {0.18, 0.52, 0.86, 1.00},
        };
        QPainterPath cloud;
        for (const auto &lobe : lobes) {
            QPainterPath disc;
            disc.addEllipse(QRectF(QPointF(w * lobe[0], h * lobe[1]),
                                   QPointF(w * lobe[2], h * lobe[3])));
            cloud = cloud.isEmpty() ? disc : cloud.united(disc);
        }
        return cloud;
    }
    if (id == QLatin1String("starburst")) {
        const int points = 8 + int(std::lround(p1() * 16.0));
        return closedPolygon(star(size, points, 0.85 - 0.55 * p0()));
    }
    if (id == QLatin1String("seal")) {
        // A ring of scallops: each one an arc bulging outwards.
        const int scallops = 8 + int(std::lround(p0() * 16.0));
        const double depth = 0.08 + 0.3 * p1();
        const double cx = w / 2.0;
        const double cy = h / 2.0;
        const double inner = 1.0 - depth;
        for (int i = 0; i < scallops; ++i) {
            const double a0 = -M_PI / 2.0 + 2.0 * M_PI * i / scallops;
            const double a1 = -M_PI / 2.0 + 2.0 * M_PI * (i + 1) / scallops;
            const double mid = (a0 + a1) / 2.0;
            const QPointF start(cx + cx * inner * std::cos(a0), cy + cy * inner * std::sin(a0));
            const QPointF end(cx + cx * inner * std::cos(a1), cy + cy * inner * std::sin(a1));
            // The control point overshoots the rim so the arc through it
            // reaches it: a quadratic through its control point at t=0.5 only
            // gets halfway there.
            const double reach = 2.0 - inner;
            const QPointF bulge(cx + cx * reach * std::cos(mid), cy + cy * reach * std::sin(mid));
            if (i == 0)
                path.moveTo(start);
            path.quadTo(bulge, end);
        }
        path.closeSubpath();
        return path;
    }
    if (id == QLatin1String("ribbon")) {
        const double fold = qBound(0.02, p0(), 0.4) * w;
        const double notch = qBound(0.0, p1(), 0.45) * w * 0.3;
        const double band = h * 0.62;
        const double top = (h - band) / 2.0;
        QPainterPath banner;
        banner.addRect(QRectF(fold, top, w - 2 * fold, band));
        QPainterPath left;
        left.addPolygon(QPolygonF() << QPointF(0, 0) << QPointF(fold * 1.6, top)
                                    << QPointF(fold * 1.6, top + band) << QPointF(0, h)
                                    << QPointF(notch + fold * 0.3, h / 2));
        left.closeSubpath();
        QPainterPath right;
        right.addPolygon(QPolygonF()
                         << QPointF(w, 0) << QPointF(w - fold * 1.6, top)
                         << QPointF(w - fold * 1.6, top + band) << QPointF(w, h)
                         << QPointF(w - notch - fold * 0.3, h / 2));
        right.closeSubpath();
        return banner.united(left).united(right);
    }
    if (id == QLatin1String("pennant")) {
        const double notch = qBound(0.0, p0(), 0.6) * w;
        return closedPolygon(QPolygonF() << QPointF(0, 0) << QPointF(w, 0)
                                         << QPointF(w - notch, h / 2) << QPointF(w, h)
                                         << QPointF(0, h));
    }

    // An id from a newer file, or a typo. A rectangle is the honest fallback:
    // the object keeps its box and says what it is in the Layers panel.
    path.addRect(QRectF(0, 0, w, h));
    return path;
}

bool handle(const QString &id, const QSizeF &size, const QVector<double> &values, int index,
            QPointF *out)
{
    const Definition *d = find(id);
    if (!d || index < 0 || index >= d->parameters.size())
        return false;
    const Parameter &p = d->parameters.at(index);
    const double v = at(values, index, p.value);
    const QPointF f(p.from.x() * size.width(), p.from.y() * size.height());
    const QPointF t(p.to.x() * size.width(), p.to.y() * size.height());
    if (out)
        *out = f + (t - f) * v;
    return true;
}

bool parameterAt(const QString &id, const QSizeF &size, int index, const QPointF &point,
                 double *value)
{
    const Definition *d = find(id);
    if (!d || index < 0 || index >= d->parameters.size())
        return false;
    const Parameter &p = d->parameters.at(index);
    const QPointF f(p.from.x() * size.width(), p.from.y() * size.height());
    const QPointF t(p.to.x() * size.width(), p.to.y() * size.height());
    const QPointF axis = t - f;
    const double len2 = axis.x() * axis.x() + axis.y() * axis.y();
    if (qFuzzyIsNull(len2))
        return false;
    const QPointF w = point - f;
    if (value)
        *value = qBound(0.0, (w.x() * axis.x() + w.y() * axis.y()) / len2, 1.0);
    return true;
}

} // namespace Shapes
} // namespace Doc

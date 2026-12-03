#include "Snapping.h"

#include <QtMath>

namespace Doc {
namespace Snap {

namespace {

/** The best snap for one axis: try each of the rectangle's own reference
 *  positions against each candidate line and keep the smallest move. */
bool bestFor(const QVector<double> &references, const QVector<Line> &lines, double tolerance,
             double *delta, Line *winner)
{
    bool found = false;
    double best = 0;
    for (const Line &line : lines) {
        for (double reference : references) {
            const double move = line.at - reference;
            if (qAbs(move) > tolerance)
                continue;
            // Strictly nearer, so a tie leaves the earlier line in place —
            // which makes the caller's order its priority order.
            if (found && qAbs(move) >= best)
                continue;
            best = qAbs(move);
            *delta = move;
            *winner = line;
            found = true;
        }
    }
    return found;
}

} // namespace

Outcome snap(const Request &request)
{
    Outcome out;
    if (request.tolerance <= 0)
        return out;

    const QRectF r = request.rect.normalized();
    QVector<double> xs{r.left(), r.right()};
    QVector<double> ys{r.top(), r.bottom()};
    if (request.snapCentres) {
        xs.append(r.center().x());
        ys.append(r.center().y());
    }

    double delta = 0;
    Line winner;
    if (bestFor(xs, request.vertical, request.tolerance, &delta, &winner)) {
        out.snappedX = true;
        out.delta.setX(delta);
        out.lineX = winner;
    }
    delta = 0;
    winner = Line();
    if (bestFor(ys, request.horizontal, request.tolerance, &delta, &winner)) {
        out.snappedY = true;
        out.delta.setY(delta);
        out.lineY = winner;
    }
    return out;
}

QVector<Line> gridLines(double spacing, double from, double to)
{
    QVector<Line> out;
    if (spacing <= 0 || to < from)
        return out;
    // A grid over a whole poster at a 1 mm spacing is thousands of lines and
    // none of them is useful as a snap target, so the range is the one the
    // caller asked for — in practice the moving object plus the tolerance.
    const double first = qFloor(from / spacing) * spacing;
    const int count = int((to - first) / spacing) + 1;
    if (count <= 0 || count > 4096)
        return out;
    out.reserve(count);
    for (int i = 0; i < count; ++i) {
        Line line;
        line.at = first + i * spacing;
        line.source = Source::Grid;
        out.append(line);
    }
    return out;
}

} // namespace Snap
} // namespace Doc

#include "PathText.h"

#include <QLineF>

#include <cmath>

namespace Text {

QString pathKindToken(PathKind kind)
{
    switch (kind) {
    case PathKind::Straight:
        return QStringLiteral("straight");
    case PathKind::TopCircle:
        return QStringLiteral("top-circle");
    case PathKind::BottomCircle:
        return QStringLiteral("bottom-circle");
    case PathKind::Freehand:
        return QStringLiteral("freehand");
    case PathKind::Curved:
        return QStringLiteral("curved");
    case PathKind::None:
        break;
    }
    return QStringLiteral("none");
}

PathKind pathKindFromToken(const QString &token)
{
    if (token == QLatin1String("straight"))
        return PathKind::Straight;
    if (token == QLatin1String("top-circle"))
        return PathKind::TopCircle;
    if (token == QLatin1String("bottom-circle"))
        return PathKind::BottomCircle;
    if (token == QLatin1String("freehand"))
        return PathKind::Freehand;
    if (token == QLatin1String("curved"))
        return PathKind::Curved;
    return PathKind::None;
}

QString pathKindName(PathKind kind)
{
    switch (kind) {
    case PathKind::Straight:
        return QStringLiteral("Straight");
    case PathKind::TopCircle:
        return QStringLiteral("Top of a circle");
    case PathKind::BottomCircle:
        return QStringLiteral("Bottom of a circle");
    case PathKind::Freehand:
        return QStringLiteral("Freehand");
    case PathKind::Curved:
        return QStringLiteral("Curved");
    case PathKind::None:
        break;
    }
    return QStringLiteral("None");
}

QString pathFitToken(PathFit fit)
{
    switch (fit) {
    case PathFit::StretchToPath:
        return QStringLiteral("stretch");
    case PathFit::FitToPath:
        return QStringLiteral("fit");
    case PathFit::None:
        break;
    }
    return QStringLiteral("none");
}

PathFit pathFitFromToken(const QString &token)
{
    if (token == QLatin1String("stretch"))
        return PathFit::StretchToPath;
    if (token == QLatin1String("fit"))
        return PathFit::FitToPath;
    return PathFit::None;
}

QPainterPath pathFor(PathKind kind, const QRectF &box, const QVector<QPointF> &points)
{
    QPainterPath path;
    const QRectF r = box.normalized();
    if (r.isEmpty())
        return path;

    switch (kind) {
    case PathKind::None:
    case PathKind::Straight:
        path.moveTo(r.left(), r.center().y());
        path.lineTo(r.right(), r.center().y());
        break;

    case PathKind::TopCircle:
        // The top half of the ellipse the box describes, read left to right,
        // so the text runs over the top of the circle the right way up.
        path.arcMoveTo(r, 180);
        path.arcTo(r, 180, -180);
        break;

    case PathKind::BottomCircle:
        // The bottom half, also read left to right, so the letters sit on the
        // outside of the curve rather than upside down inside it.
        path.arcMoveTo(r, 180);
        path.arcTo(r, 180, 180);
        break;

    case PathKind::Curved: {
        // A single symmetrical arch through the box, which is the shape the
        // Curved Path Text tool draws before it is edited.
        path.moveTo(r.left(), r.bottom());
        path.cubicTo(QPointF(r.left() + r.width() / 3.0, r.top()),
                     QPointF(r.right() - r.width() / 3.0, r.top()),
                     QPointF(r.right(), r.bottom()));
        break;
    }

    case PathKind::Freehand:
        if (points.size() < 2) {
            path.moveTo(r.left(), r.center().y());
            path.lineTo(r.right(), r.center().y());
            break;
        }
        path.moveTo(points.first());
        for (int i = 1; i < points.size(); ++i)
            path.lineTo(points.at(i));
        break;
    }
    return path;
}

PathLayout layoutOnPath(const QPainterPath &path, const QString &text,
                        const QVector<double> &widths, const QVector<ResolvedChar> &formats,
                        Align align, PathFit fit)
{
    PathLayout out;
    if (path.isEmpty() || text.isEmpty())
        return out;

    out.pathLength = path.length();
    if (out.pathLength <= 0)
        return out;

    double natural = 0;
    for (int i = 0; i < text.size() && i < widths.size(); ++i)
        natural += widths.at(i);

    const int gaps = qMax(1, text.size() - 1);
    double scale = 1.0;
    double extra = 0;
    switch (fit) {
    case PathFit::FitToPath:
        // Scale the type so the text ends where the path does.
        if (natural > 0)
            scale = out.pathLength / natural;
        break;
    case PathFit::StretchToPath:
        // Keep the type and open or close the spacing instead.
        extra = (out.pathLength - natural) / gaps;
        break;
    case PathFit::None:
        break;
    }
    out.scale = scale;
    out.extraSpacing = extra;

    const double used = natural * scale + extra * gaps;
    out.usedLength = used;
    out.overflows = used > out.pathLength + 1e-6;

    double at = 0;
    if (fit == PathFit::None) {
        // Alignment along the path, which only means anything when the text
        // is shorter than the path.
        const double slack = qMax(0.0, out.pathLength - used);
        if (align == Align::Centre)
            at = slack / 2.0;
        else if (align == Align::Right)
            at = slack;
    }

    for (int i = 0; i < text.size(); ++i) {
        const double width = (i < widths.size() ? widths.at(i) : 0) * scale;
        const double middle = at + width / 2.0;
        if (middle > out.pathLength)
            break;
        const double percent = middle / out.pathLength;
        PlacedGlyph glyph;
        glyph.text = text.mid(i, 1);
        glyph.format = i < formats.size() ? formats.at(i) : ResolvedChar();
        if (fit == PathFit::FitToPath)
            glyph.format.size *= scale;
        // The glyph is turned to the path's tangent and placed so that its own
        // middle sits on the path, which is what keeps a word legible round a
        // tight curve rather than fanning it out from the first letter.
        const QPointF centre = path.pointAtPercent(percent);
        glyph.angle = -path.angleAtPercent(percent);
        const double radians = glyph.angle * M_PI / 180.0;
        glyph.position =
            centre - QPointF(std::cos(radians) * width / 2.0, std::sin(radians) * width / 2.0);
        glyph.advance = width;
        out.glyphs.append(glyph);
        at += width + extra;
    }
    return out;
}

} // namespace Text

#include "Paint.h"

#include "../doc/Publication.h"
#include "../pic/ImageStore.h"
#include "../pic/Texture.h"

#include <QConicalGradient>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QtMath>

#include <algorithm>

namespace Paint {
namespace {

/** The fill path in the painter's coordinates: the unit box mapped onto the
 *  object's box, then turned by the fill's own rotation about the box's
 *  centre. */
QVector<QPointF> mappedPath(const QVector<QPointF> &unit, const QRectF &box, double rotation)
{
    QTransform t;
    if (!qFuzzyIsNull(rotation)) {
        t.translate(box.center().x(), box.center().y());
        t.rotate(rotation);
        t.translate(-box.center().x(), -box.center().y());
    }
    QVector<QPointF> out;
    out.reserve(unit.size());
    for (const QPointF &p : unit)
        out.append(t.map(QPointF(box.left() + p.x() * box.width(),
                                 box.top() + p.y() * box.height())));
    return out;
}

QGradientStops gradientStops(const Ink::Fill &fill, const Ink::Context &ink)
{
    QGradientStops stops;
    for (const Ink::Stop &s : fill.stops)
        stops.append({std::clamp(s.at, 0.0, 1.0), Ink::display(s.colour, ink)});
    if (stops.isEmpty())
        stops.append({0.0, QColor(Qt::black)});
    return stops;
}

/** Value noise with a fixed hash — the same approach Pic::Texture takes, and
 *  for the same reason: a plasma fill has to be the same plasma the next time
 *  the page is drawn, and on the printer's machine. */
double hashNoise(int x, int y)
{
    quint32 h = quint32(x) * 374761393u + quint32(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return double(h % 100000u) / 100000.0;
}

double smoothNoise(double x, double y)
{
    const int x0 = int(std::floor(x));
    const int y0 = int(std::floor(y));
    const double fx = x - x0;
    const double fy = y - y0;
    const double sx = fx * fx * (3 - 2 * fx);
    const double sy = fy * fy * (3 - 2 * fy);
    const double a = hashNoise(x0, y0);
    const double b = hashNoise(x0 + 1, y0);
    const double c = hashNoise(x0, y0 + 1);
    const double d = hashNoise(x0 + 1, y0 + 1);
    return (a * (1 - sx) + b * sx) * (1 - sy) + (c * (1 - sx) + d * sx) * sy;
}

/** The fills Qt has no gradient for, rendered into an image: the square
 *  gradient, the plasma, and the three- and four-colour corner fills.
 *
 *  Each is a function of position, evaluated per pixel. The image is capped at
 *  512 pixels on its longest side and stretched, which is finer than any
 *  gradient's own banding and keeps a full-page fill from costing a megapixel
 *  of arithmetic. */
QImage generatedFill(const Ink::Fill &fill, const QRectF &box, const Ink::Context &ink)
{
    const double longest = std::max(box.width(), box.height());
    const double shrink = longest > 512 ? 512.0 / longest : 1.0;
    const QSize size(std::max(2, int(std::ceil(box.width() * shrink))),
                     std::max(2, int(std::ceil(box.height() * shrink))));

    QImage image(size, QImage::Format_ARGB32);
    const QVector<QPointF> path = fill.effectivePath();
    // The handles in the image's own pixels.
    const auto at = [&path, &size](int index) {
        const QPointF p = index < path.size() ? path[index] : QPointF(0.5, 0.5);
        return QPointF(p.x() * size.width(), p.y() * size.height());
    };

    const auto colourAt = [&fill, &ink](double t) {
        return Ink::display(fill.colourAt(t), ink);
    };

    switch (fill.type) {
    case Ink::FillType::Square: {
        // Concentric squares: the distance from the centre in the max norm,
        // measured along the two axis handles.
        const QPointF centre = at(0);
        const QPointF axisX = at(1) - centre;
        const QPointF axisY = at(2) - centre;
        const double lenX = std::max(1.0, std::hypot(axisX.x(), axisX.y()));
        const double lenY = std::max(1.0, std::hypot(axisY.x(), axisY.y()));
        for (int y = 0; y < size.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < size.width(); ++x) {
                const QPointF d(x + 0.5 - centre.x(), y + 0.5 - centre.y());
                const double u = (d.x() * axisX.x() + d.y() * axisX.y()) / (lenX * lenX);
                const double v = (d.x() * axisY.x() + d.y() * axisY.y()) / (lenY * lenY);
                line[x] = colourAt(std::max(std::abs(u), std::abs(v))).rgba();
            }
        }
        break;
    }
    case Ink::FillType::Plasma: {
        // A cloud rather than a ramp: the key colours sampled through a
        // smoothly varying field.
        const QPointF a = at(0);
        const QPointF b = at(1);
        const double span = std::max(8.0, std::hypot(b.x() - a.x(), b.y() - a.y()));
        for (int y = 0; y < size.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < size.width(); ++x) {
                double total = 0;
                double amplitude = 1;
                double sum = 0;
                double frequency = 4.0 / span;
                for (int octave = 0; octave < 4; ++octave) {
                    total += smoothNoise((x + 0.5) * frequency, (y + 0.5) * frequency)
                        * amplitude;
                    sum += amplitude;
                    amplitude *= 0.5;
                    frequency *= 2.0;
                }
                line[x] = colourAt(sum > 0 ? total / sum : 0.5).rgba();
            }
        }
        break;
    }
    case Ink::FillType::ThreeColour:
    case Ink::FillType::FourColour: {
        // The key colours at their handles, each pixel a weighted average by
        // inverse square distance — which is smooth, is exact at the handles,
        // and needs no triangulation.
        const int corners = fill.type == Ink::FillType::ThreeColour ? 3 : 4;
        QVector<QPointF> points;
        QVector<QColor> colours;
        for (int i = 0; i < corners; ++i) {
            points.append(at(i));
            colours.append(Ink::display(i < fill.stops.size() ? fill.stops[i].colour
                                                              : fill.colour(),
                                        ink));
        }
        for (int y = 0; y < size.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < size.width(); ++x) {
                double weight = 0;
                double r = 0;
                double g = 0;
                double b = 0;
                double alpha = 0;
                bool exact = false;
                for (int i = 0; i < corners && !exact; ++i) {
                    const double d2 = std::pow(x + 0.5 - points[i].x(), 2)
                        + std::pow(y + 0.5 - points[i].y(), 2);
                    if (d2 < 1e-6) {
                        line[x] = colours[i].rgba();
                        exact = true;
                        break;
                    }
                    const double w = 1.0 / d2;
                    weight += w;
                    r += colours[i].redF() * w;
                    g += colours[i].greenF() * w;
                    b += colours[i].blueF() * w;
                    alpha += colours[i].alphaF() * w;
                }
                if (exact)
                    continue;
                line[x] = QColor::fromRgbF(float(std::clamp(r / weight, 0.0, 1.0)),
                                           float(std::clamp(g / weight, 0.0, 1.0)),
                                           float(std::clamp(b / weight, 0.0, 1.0)),
                                           float(std::clamp(alpha / weight, 0.0, 1.0)))
                              .rgba();
            }
        }
        break;
    }
    default:
        return QImage();
    }
    return image;
}

/** A tiled, scaled, rotated bitmap as a brush over @a box. */
QBrush bitmapBrush(const Ink::Fill &fill, const QRectF &box, const Doc::Publication *publication)
{
    // The bitmap is asked for at the size it will be drawn, so a texture on a
    // full page is generated at page resolution and one in a 20px swatch at
    // 20px — the same economy the picture store makes.
    const double zoom = std::max(0.05, fill.scale / 100.0);
    const QSize want(std::max(2, int(std::ceil(box.width() * zoom))),
                     std::max(2, int(std::ceil(box.height() * zoom))));
    QImage image = bitmapFor(fill.bitmap, want.boundedTo(QSize(1024, 1024)), publication);
    if (image.isNull())
        return QBrush();

    const QVector<QPointF> path = fill.effectivePath();
    const QPointF centre(box.left() + path.value(0, QPointF(0.5, 0.5)).x() * box.width(),
                         box.top() + path.value(0, QPointF(0.5, 0.5)).y() * box.height());

    if (fill.repeat == Ink::Repeat::Mirror) {
        // Qt has no mirrored tile, so the tile is made four times the size
        // with the reflections drawn into it — after which ordinary tiling is
        // seamless.
        QImage mirrored(image.width() * 2, image.height() * 2, QImage::Format_ARGB32);
        mirrored.fill(Qt::transparent);
        QPainter mp(&mirrored);
        mp.drawImage(0, 0, image);
        mp.drawImage(image.width(), 0, image.flipped(Qt::Horizontal));
        mp.drawImage(0, image.height(), image.flipped(Qt::Vertical));
        mp.drawImage(image.width(), image.height(), image.flipped(Qt::Horizontal | Qt::Vertical));
        mp.end();
        image = mirrored;
    }

    QBrush brush(image);
    QTransform t;
    t.translate(centre.x(), centre.y());
    if (!qFuzzyIsNull(fill.rotation))
        t.rotate(fill.rotation);
    t.scale(1.0 / zoom, 1.0 / zoom);
    t.translate(-image.width() / 2.0, -image.height() / 2.0);
    brush.setTransform(t);
    if (fill.repeat == Ink::Repeat::None || fill.repeat == Ink::Repeat::Pad) {
        // One copy, stretched to the box for Pad and left alone for None. Both
        // are a texture brush that does not repeat, which Qt expresses by
        // scaling the image to the area rather than by a flag.
        QImage single = image;
        if (fill.repeat == Ink::Repeat::Pad)
            single = image.scaled(box.size().toSize().boundedTo(QSize(4096, 4096)),
                                  Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QBrush padded(single);
        QTransform pt;
        pt.translate(box.left(), box.top());
        if (!qFuzzyIsNull(fill.rotation)) {
            pt.translate(box.width() / 2.0, box.height() / 2.0);
            pt.rotate(fill.rotation);
            pt.translate(-box.width() / 2.0, -box.height() / 2.0);
        }
        if (fill.repeat == Ink::Repeat::None)
            pt.scale(1.0 / zoom, 1.0 / zoom);
        padded.setTransform(pt);
        return padded;
    }
    return brush;
}

/** @a box with at least a point of width and height, so a degenerate box — a
 *  straight line's, which has no height at all — still has a gradient space
 *  to be described in. */
QRectF withRoom(const QRectF &box)
{
    QRectF out = box.normalized();
    if (out.width() < 1.0)
        out.setWidth(1.0);
    if (out.height() < 1.0)
        out.setHeight(1.0);
    return out;
}

} // namespace

QImage bitmapFor(const QString &key, const QSize &size, const Doc::Publication *publication)
{
    if (key.isEmpty() || size.isEmpty())
        return QImage();
    // Three kinds of name, in the order they are likeliest: a texture the
    // application generates, one of the publication's embedded pictures, and a
    // file on disk.
    if (Pic::isLibraryTexture(key)) {
        QImage generated = Pic::fillTexture(key, size);
        if (!generated.isNull())
            return generated;
        const QImage mask = Pic::transparencyMask(key, size);
        if (!mask.isNull())
            return mask;
        return Pic::borderTile(key, size);
    }
    if (key.startsWith(QLatin1String("asset:"))) {
        if (!publication)
            return QImage();
        const QString uri = publication->asset(key.mid(6));
        if (uri.isEmpty())
            return QImage();
        return Pic::readDataUri(uri, size).image;
    }
    return Pic::read(key, 1, size).image;
}

QBrush brushFor(const Ink::Fill &fill, const QRectF &boxIn, const Ink::Context &ink,
                const Doc::Publication *publication)
{
    if (fill.isNone())
        return QBrush(Qt::NoBrush);

    // A straight line's box has no height, and a rule drawn with the Straight
    // Line tool is exactly that. A solid fill does not care; a gradient and a
    // bitmap need somewhere to be, so the box is given a point of room in the
    // direction it has none — which puts the gradient along the line, where a
    // gradient on a line belongs.
    QRectF box = withRoom(boxIn);

    switch (fill.type) {
    case Ink::FillType::None:
        return QBrush(Qt::NoBrush);
    case Ink::FillType::Solid: {
        const QColor c = Ink::display(fill.colour(), ink);
        return c.isValid() ? QBrush(c) : QBrush(Qt::NoBrush);
    }
    case Ink::FillType::Linear: {
        const QVector<QPointF> path = mappedPath(fill.effectivePath(), box, fill.rotation);
        QLinearGradient g(path.value(0), path.value(1));
        g.setStops(gradientStops(fill, ink));
        g.setSpread(QGradient::PadSpread);
        return QBrush(g);
    }
    case Ink::FillType::Radial: {
        const QVector<QPointF> path = mappedPath(fill.effectivePath(), box, fill.rotation);
        const QPointF centre = path.value(0);
        const QPointF edge = path.value(1);
        const double radius = std::max(1.0, std::hypot(edge.x() - centre.x(),
                                                       edge.y() - centre.y()));
        QRadialGradient g(centre, radius);
        g.setStops(gradientStops(fill, ink));
        return QBrush(g);
    }
    case Ink::FillType::Ellipse: {
        // Qt's radial gradient is a circle, so the second axis is applied as a
        // transform on the brush: the gradient is built round, and the brush
        // squashes it. Exactly an ellipse, and no per-pixel arithmetic.
        const QVector<QPointF> path = mappedPath(fill.effectivePath(), box, fill.rotation);
        const QPointF centre = path.value(0);
        const QPointF edgeX = path.value(1);
        const QPointF edgeY = path.value(2);
        const double rx = std::max(1.0, std::hypot(edgeX.x() - centre.x(),
                                                   edgeX.y() - centre.y()));
        const double ry = std::max(1.0, std::hypot(edgeY.x() - centre.x(),
                                                   edgeY.y() - centre.y()));
        QRadialGradient g(QPointF(0, 0), 1.0);
        g.setStops(gradientStops(fill, ink));
        QBrush brush(g);
        QTransform t;
        t.translate(centre.x(), centre.y());
        t.scale(rx, ry);
        brush.setTransform(t);
        return brush;
    }
    case Ink::FillType::Conical: {
        const QVector<QPointF> path = mappedPath(fill.effectivePath(), box, fill.rotation);
        const QPointF centre = path.value(0);
        const QPointF edge = path.value(1);
        const double angle =
            -qRadiansToDegrees(std::atan2(edge.y() - centre.y(), edge.x() - centre.x()));
        QConicalGradient g(centre, angle);
        g.setStops(gradientStops(fill, ink));
        return QBrush(g);
    }
    case Ink::FillType::Square:
    case Ink::FillType::Plasma:
    case Ink::FillType::ThreeColour:
    case Ink::FillType::FourColour: {
        const QImage image = generatedFill(fill, box, ink);
        if (image.isNull())
            return QBrush(Qt::NoBrush);
        QBrush brush(image);
        QTransform t;
        t.translate(box.left(), box.top());
        if (!qFuzzyIsNull(fill.rotation)) {
            t.translate(box.width() / 2.0, box.height() / 2.0);
            t.rotate(fill.rotation);
            t.translate(-box.width() / 2.0, -box.height() / 2.0);
        }
        t.scale(box.width() / image.width(), box.height() / image.height());
        brush.setTransform(t);
        return brush;
    }
    case Ink::FillType::Bitmap:
        return bitmapBrush(fill, box, publication);
    }
    return QBrush(Qt::NoBrush);
}

QPen penFor(const Ink::Stroke &stroke, const QRectF &box, const Ink::Context &ink, double scale,
            const Doc::Publication *publication)
{
    if (stroke.isNone())
        return QPen(Qt::NoPen);

    QPen pen;
    // A line's own fill, which may be a gradient: the brush is the pen's.
    pen.setBrush(brushFor(stroke.fill, box, ink, publication));
    // A line width is a measurement, so it zooms — but it never disappears, or
    // a hairline rule vanishes at Fit Page.
    const double width = std::max(1.0, stroke.effectiveWidth(scale) * scale);
    pen.setWidthF(width);
    pen.setCapStyle(stroke.cap);
    pen.setJoinStyle(stroke.join);
    pen.setMiterLimit(stroke.mitreLimit);
    const QVector<double> dashes = Ink::dashPattern(stroke.style);
    if (!dashes.isEmpty()) {
        QVector<qreal> pattern;
        for (double d : dashes)
            pattern.append(d);
        pen.setDashPattern(pattern);
    }
    return pen;
}

bool isHollowEnding(Ink::Ending ending)
{
    switch (ending) {
    case Ink::Ending::ArrowOpen:
    case Ink::Ending::TriangleHollow:
    case Ink::Ending::DiamondHollow:
    case Ink::Ending::CircleHollow:
    case Ink::Ending::Quill:
    case Ink::Ending::Fork:
        return true;
    default:
        return false;
    }
}

double endingInset(Ink::Ending ending, double width)
{
    switch (ending) {
    case Ink::Ending::None:
    case Ink::Ending::Bar:
    case Ink::Ending::Quill:
    case Ink::Ending::Fork:
        return 0;
    case Ink::Ending::Circle:
    case Ink::Ending::CircleHollow:
    case Ink::Ending::Square:
        return width * 1.2;
    default:
        return width * 2.4;
    }
}

QPainterPath endingPath(Ink::Ending ending, const QPointF &at, double angle, double width)
{
    QPainterPath path;
    if (ending == Ink::Ending::None)
        return path;

    // Built pointing along +x at the origin and then turned, so each shape is
    // described once in the obvious coordinates.
    const double w = std::max(1.0, width);
    switch (ending) {
    case Ink::Ending::None:
        break;
    case Ink::Ending::Arrow:
    case Ink::Ending::ArrowOpen:
        path.moveTo(-3.0 * w, -1.6 * w);
        path.lineTo(0, 0);
        path.lineTo(-3.0 * w, 1.6 * w);
        if (ending == Ink::Ending::Arrow)
            path.closeSubpath();
        break;
    case Ink::Ending::ArrowConcave:
        path.moveTo(0, 0);
        path.lineTo(-3.2 * w, -1.8 * w);
        path.lineTo(-2.2 * w, 0);
        path.lineTo(-3.2 * w, 1.8 * w);
        path.closeSubpath();
        break;
    case Ink::Ending::Triangle:
    case Ink::Ending::TriangleHollow:
        path.moveTo(0, 0);
        path.lineTo(-2.6 * w, -1.5 * w);
        path.lineTo(-2.6 * w, 1.5 * w);
        path.closeSubpath();
        break;
    case Ink::Ending::Diamond:
    case Ink::Ending::DiamondHollow:
        path.moveTo(0, 0);
        path.lineTo(-1.5 * w, -1.3 * w);
        path.lineTo(-3.0 * w, 0);
        path.lineTo(-1.5 * w, 1.3 * w);
        path.closeSubpath();
        break;
    case Ink::Ending::Circle:
    case Ink::Ending::CircleHollow:
        path.addEllipse(QPointF(-1.2 * w, 0), 1.2 * w, 1.2 * w);
        break;
    case Ink::Ending::Square:
        path.addRect(QRectF(-2.4 * w, -1.2 * w, 2.4 * w, 2.4 * w));
        break;
    case Ink::Ending::Bar:
        path.addRect(QRectF(-0.4 * w, -1.6 * w, 0.8 * w, 3.2 * w));
        break;
    case Ink::Ending::Quill:
        // A feathered tail: two strokes swept back from the end.
        path.moveTo(0, 0);
        path.lineTo(-2.6 * w, -2.0 * w);
        path.moveTo(0, 0);
        path.lineTo(-2.6 * w, 2.0 * w);
        path.moveTo(-1.0 * w, 0);
        path.lineTo(-3.4 * w, -1.4 * w);
        path.moveTo(-1.0 * w, 0);
        path.lineTo(-3.4 * w, 1.4 * w);
        break;
    case Ink::Ending::Fork:
        path.moveTo(0, -1.6 * w);
        path.lineTo(-2.2 * w, 0);
        path.lineTo(0, 1.6 * w);
        break;
    }

    QTransform t;
    t.translate(at.x(), at.y());
    t.rotate(angle);
    return t.map(path);
}

void strokePath(QPainter &p, const QPainterPath &path, const Ink::Stroke &stroke,
                const QRectF &box, const Ink::Context &ink, double scale,
                const Doc::Publication *publication)
{
    if (stroke.isNone() || path.isEmpty())
        return;

    const QPen pen = penFor(stroke, box, ink, scale, publication);
    const double width = pen.widthF();

    p.save();
    p.setBrush(Qt::NoBrush);

    // --- the stroke alignment ---
    // Qt strokes on the centre line and has no other mode, so inside and
    // outside are done by stroking twice the width and clipping away the half
    // that is on the wrong side. Exact, and it works for any path.
    if (stroke.alignment != Ink::StrokeAlignment::Centre && path.elementCount() > 1) {
        QPen doubled = pen;
        doubled.setWidthF(width * 2.0);
        if (stroke.alignment == Ink::StrokeAlignment::Inside) {
            p.setClipPath(path, Qt::IntersectClip);
        } else {
            QPainterPath outside;
            outside.addRect(path.boundingRect().adjusted(-width * 3, -width * 3, width * 3,
                                                         width * 3));
            p.setClipPath(outside.subtracted(path), Qt::IntersectClip);
        }
        p.setPen(doubled);
        p.drawPath(path);
        p.restore();
        return;
    }

    if (stroke.style == Ink::LineStyle::Calligraphic) {
        // A nib held at an angle: the line is thick across the nib and thin
        // along it. Drawn by stroking the path several times, offset along the
        // nib's direction — which is what a nib does.
        const double angle = qDegreesToRadians(stroke.calligraphicAngle);
        const QPointF step(std::cos(angle), -std::sin(angle));
        QPen nib = pen;
        nib.setWidthF(std::max(1.0, width * 0.25));
        nib.setCapStyle(Qt::RoundCap);
        const int passes = std::max(2, int(width));
        for (int i = 0; i < passes; ++i) {
            const double offset = (double(i) / (passes - 1) - 0.5) * width;
            p.save();
            p.translate(step * offset);
            p.setPen(nib);
            p.drawPath(path);
            p.restore();
        }
    } else if (Ink::isDouble(stroke.style)) {
        // Two rules with a gap: the outer at the full width, the inner inside
        // it. Thick-and-thin and thin-and-thick are the same two rules with
        // their widths swapped.
        double outer = width * 0.34;
        double inner = width * 0.34;
        if (stroke.style == Ink::LineStyle::DoubleThickThin)
            outer = width * 0.5, inner = width * 0.2;
        else if (stroke.style == Ink::LineStyle::DoubleThinThick)
            outer = width * 0.2, inner = width * 0.5;
        const double gap = width - outer / 2.0 - inner / 2.0;

        QPainterPathStroker stroker;
        stroker.setWidth(gap);
        stroker.setJoinStyle(stroke.join);
        stroker.setCapStyle(Qt::FlatCap);
        const QPainterPath rails = stroker.createStroke(path);

        QPen one = pen;
        one.setWidthF(outer);
        QPen two = pen;
        two.setWidthF(inner);
        // The two rails of the stroked outline *are* the two lines, which is
        // what keeps them parallel round a corner.
        p.setPen(one);
        p.drawPath(rails);
        if (!qFuzzyCompare(outer, inner)) {
            p.setPen(two);
            p.setClipPath(path);
            p.drawPath(rails);
            p.setClipping(false);
        }
    } else {
        p.setPen(pen);
        p.drawPath(path);
    }

    // --- the line endings ---
    if (stroke.startEnding != Ink::Ending::None || stroke.endEnding != Ink::Ending::None) {
        const double size = width * std::max(0.1, stroke.endingScale / 100.0);
        const QPen endingPen(pen.brush(), std::max(1.0, size * 0.6), Qt::SolidLine,
                             Qt::RoundCap, Qt::RoundJoin);
        const auto drawEnding = [&](Ink::Ending ending, const QPointF &at, double angle) {
            if (ending == Ink::Ending::None)
                return;
            const QPainterPath shape = endingPath(ending, at, angle, size);
            p.setPen(endingPen);
            if (isHollowEnding(ending))
                p.setBrush(Qt::NoBrush);
            else
                p.setBrush(pen.brush());
            p.drawPath(shape);
        };

        // Where the path starts and ends, and which way it is going there.
        const QPointF first = path.pointAtPercent(0.0);
        const QPointF last = path.pointAtPercent(1.0);
        const double startAngle = path.angleAtPercent(0.0);
        const double endAngle = path.angleAtPercent(1.0);
        // Qt's angles run anticlockwise with y up; the painter's y is down, so
        // the sign flips. The start ending points *back* along the line.
        drawEnding(stroke.startEnding, first, -startAngle + 180.0);
        drawEnding(stroke.endEnding, last, -endAngle);
    }
    p.restore();
}

QImage transparencyMask(const Ink::Transparency &transparency, const QSize &size,
                        const QRectF &box, const Doc::Publication *publication)
{
    if (size.isEmpty() || transparency.type == Ink::FillType::None
        || transparency.type == Ink::FillType::Solid)
        return QImage();

    QImage mask(size, QImage::Format_Grayscale8);
    const QVector<QPointF> path = transparency.effectivePath();
    // The handles in the mask's own pixels. The mask covers @a box, so a unit
    // handle maps straight onto it.
    const auto at = [&path, &size](int index) {
        const QPointF p = index < path.size() ? path[index] : QPointF(0.5, 0.5);
        return QPointF(p.x() * size.width(), p.y() * size.height());
    };
    Q_UNUSED(box);

    if (transparency.type == Ink::FillType::Bitmap) {
        // A transparency bitmap is a greyscale map: white opaque, black clear.
        const QImage bitmap = bitmapFor(transparency.bitmap, size, publication);
        if (bitmap.isNull())
            return QImage();
        const QImage grey = bitmap.convertToFormat(QImage::Format_Grayscale8);
        return grey;
    }

    const QPointF a = at(0);
    const QPointF b = at(1);
    const QPointF c = at(2);
    const QPointF axis = b - a;
    const double axisLength2 = std::max(1e-6, axis.x() * axis.x() + axis.y() * axis.y());

    for (int y = 0; y < size.height(); ++y) {
        uchar *line = mask.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            const QPointF d(x + 0.5 - a.x(), y + 0.5 - a.y());
            double t = 0;
            switch (transparency.type) {
            case Ink::FillType::Linear:
                t = (d.x() * axis.x() + d.y() * axis.y()) / axisLength2;
                break;
            case Ink::FillType::Radial:
                t = std::hypot(d.x(), d.y()) / std::sqrt(axisLength2);
                break;
            case Ink::FillType::Conical: {
                const double angle = std::atan2(d.y(), d.x())
                    - std::atan2(axis.y(), axis.x());
                t = std::fmod(angle / (2 * M_PI) + 1.0, 1.0);
                break;
            }
            case Ink::FillType::Ellipse: {
                const QPointF axisY = c - a;
                const double ry2 =
                    std::max(1e-6, axisY.x() * axisY.x() + axisY.y() * axisY.y());
                const double u = (d.x() * axis.x() + d.y() * axis.y()) / axisLength2;
                const double v = (d.x() * axisY.x() + d.y() * axisY.y()) / ry2;
                t = std::hypot(u, v);
                break;
            }
            case Ink::FillType::Square: {
                const QPointF axisY = c - a;
                const double ry2 =
                    std::max(1e-6, axisY.x() * axisY.x() + axisY.y() * axisY.y());
                const double u = (d.x() * axis.x() + d.y() * axis.y()) / axisLength2;
                const double v = (d.x() * axisY.x() + d.y() * axisY.y()) / ry2;
                t = std::max(std::abs(u), std::abs(v));
                break;
            }
            case Ink::FillType::ThreeColour:
            case Ink::FillType::FourColour:
            case Ink::FillType::Plasma:
                // The corner and cloud transparencies grade by distance from
                // the first handle, which is the honest reduction of a
                // multi-handle fill to one number.
                t = std::hypot(d.x(), d.y()) / std::sqrt(axisLength2);
                break;
            default:
                t = 0;
                break;
            }
            line[x] = uchar(std::clamp(transparency.opacityAt(t), 0.0, 1.0) * 255.0);
        }
    }
    return mask;
}

QPainter::CompositionMode compositionFor(Ink::BlendMode blend)
{
    switch (blend) {
    case Ink::BlendMode::Normal:
        return QPainter::CompositionMode_SourceOver;
    case Ink::BlendMode::Multiply:
        return QPainter::CompositionMode_Multiply;
    case Ink::BlendMode::Screen:
        return QPainter::CompositionMode_Screen;
    case Ink::BlendMode::Overlay:
        return QPainter::CompositionMode_Overlay;
    case Ink::BlendMode::Darken:
        return QPainter::CompositionMode_Darken;
    case Ink::BlendMode::Lighten:
        return QPainter::CompositionMode_Lighten;
    case Ink::BlendMode::Difference:
        return QPainter::CompositionMode_Difference;
    case Ink::BlendMode::Hue:
    case Ink::BlendMode::Saturation:
    case Ink::BlendMode::Colour:
    case Ink::BlendMode::Luminosity:
        return QPainter::CompositionMode_SourceOver;
    }
    return QPainter::CompositionMode_SourceOver;
}

bool isNonSeparable(Ink::BlendMode blend)
{
    return blend == Ink::BlendMode::Hue || blend == Ink::BlendMode::Saturation
        || blend == Ink::BlendMode::Colour || blend == Ink::BlendMode::Luminosity;
}

// ------------------------------------------------------------------ borders

QRectF borderBounds(const Ink::Border &border, const QRectF &box, double scale)
{
    if (border.isNone())
        return box;
    const double w = border.width * scale;
    switch (border.alignment) {
    case Ink::StrokeAlignment::Inside:
        return box;
    case Ink::StrokeAlignment::Centre:
        return box.adjusted(-w / 2, -w / 2, w / 2, w / 2);
    case Ink::StrokeAlignment::Outside:
        return box.adjusted(-w, -w, w, w);
    }
    return box;
}

void paintBorder(QPainter &p, const Ink::Border &border, const QRectF &box, double scale,
                 const Ink::Context &ink, bool behind, const Doc::Publication *publication)
{
    if (border.isNone() || border.hasNoEdges() || box.isEmpty())
        return;
    // `behindContents` decides which pass draws it: the inner half under the
    // object's contents, the rest over them (`X5` p. 197). A border that is
    // not behind anything is drawn in the second pass only.
    if (behind != border.behindContents)
        return;

    const double width = std::max(1.0, border.width * scale);
    const QRectF outer = borderBounds(border, box, scale);

    // A border with a colour is recoloured; one with no colour keeps its own,
    // which is what a border made from a photograph has to do (`X5` p. 196's
    // Save Border). The library's own designs are drawn in black with alpha
    // precisely so that one tile serves every colour.
    const QColor colour = Ink::display(border.colour, ink);
    const bool recolour = colour.isValid();

    // One tile, drawn as the top edge, rotated for the other three. The tile
    // is black with alpha, so recolouring it is one composition.
    const int tileLength = std::max(8, int(std::ceil(outer.width())));
    const QImage tile = bitmapFor(border.name, QSize(tileLength, std::max(2, int(width))),
                                  publication);
    if (tile.isNull())
        return;

    const auto edge = [&](const QPointF &from, double length, double angle) {
        if (length <= 0)
            return;
        QImage art = tile;
        if (int(std::ceil(length)) != art.width()) {
            if (border.stretch) {
                art = art.scaled(int(std::ceil(length)), art.height(),
                                 Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
        }
        // Recolour: the tile's alpha, filled with the border's colour.
        QImage inked(art.size(), QImage::Format_ARGB32_Premultiplied);
        inked.fill(Qt::transparent);
        {
            QPainter ip(&inked);
            ip.drawImage(0, 0, art);
            if (recolour) {
                ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
                ip.fillRect(inked.rect(), colour);
            }
        }

        p.save();
        p.translate(from);
        p.rotate(angle);
        if (border.stretch || art.width() >= int(length)) {
            p.drawImage(QRectF(0, 0, length, width), inked,
                        QRectF(0, 0, inked.width(), inked.height()));
        } else {
            // Tiled: the design repeats along the edge, which is `X5`'s Tile
            // type and what a repeating decorative border is.
            p.setClipRect(QRectF(0, 0, length, width));
            QBrush brush(inked);
            QTransform t;
            t.scale(width / inked.height(), width / inked.height());
            brush.setTransform(t);
            p.setBrushOrigin(QPointF(0, 0));
            p.fillRect(QRectF(0, 0, length, width), brush);
            p.setClipping(false);
        }
        p.restore();
    };

    // Each edge drawn from its own corner, outwards-facing, so the tiles meet
    // at the corners rather than overlapping in the middle.
    if (border.top)
        edge(outer.topLeft(), outer.width(), 0);
    if (border.right)
        edge(outer.topRight(), outer.height(), 90);
    if (border.bottom)
        edge(outer.bottomRight(), outer.width(), 180);
    if (border.left)
        edge(outer.bottomLeft(), outer.height(), 270);
}

// --------------------------------------------------- the image operations

void blur(QImage &image, double radius)
{
    const int r = int(std::round(radius));
    if (r < 1 || image.isNull())
        return;

    // Three box blurs approximate a Gaussian closely enough that no eye and no
    // press can tell, at a fraction of the cost. Separable: rows, then
    // columns, three times.
    //
    // **Outside the image counts as zero**, not as the edge pixel repeated.
    // That is the whole difference between a shadow that fades and a shadow
    // with a straight line down one side: these images are coverage and
    // premultiplied colour, and there is nothing outside them. The caller's
    // job is to give the image enough margin for the fade — Filters::reach()
    // is where that is worked out.
    const bool grey = image.format() == QImage::Format_Grayscale8;
    if (!grey && image.format() != QImage::Format_ARGB32_Premultiplied)
        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    const int w = image.width();
    const int h = image.height();
    const int channels = grey ? 1 : 4;
    const int window = r * 2 + 1;

    QVector<int> line(std::max(w, h) * channels);
    for (int pass = 0; pass < 3; ++pass) {
        // Horizontal: one running sum per row and channel, with the window
        // sliding across and zeros beyond the ends.
        for (int y = 0; y < h; ++y) {
            uchar *row = image.scanLine(y);
            for (int i = 0; i < w * channels; ++i)
                line[i] = row[i];
            for (int c = 0; c < channels; ++c) {
                int sum = 0;
                for (int k = 0; k <= r && k < w; ++k)
                    sum += line[k * channels + c];
                for (int x = 0; x < w; ++x) {
                    row[x * channels + c] = uchar(sum / window);
                    const int add = x + r + 1;
                    const int drop = x - r;
                    if (add < w)
                        sum += line[add * channels + c];
                    if (drop >= 0)
                        sum -= line[drop * channels + c];
                }
            }
        }
        // Vertical, the same way.
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y)
                for (int c = 0; c < channels; ++c)
                    line[y * channels + c] = image.scanLine(y)[x * channels + c];
            for (int c = 0; c < channels; ++c) {
                int sum = 0;
                for (int k = 0; k <= r && k < h; ++k)
                    sum += line[k * channels + c];
                for (int y = 0; y < h; ++y) {
                    image.scanLine(y)[x * channels + c] = uchar(sum / window);
                    const int add = y + r + 1;
                    const int drop = y - r;
                    if (add < h)
                        sum += line[add * channels + c];
                    if (drop >= 0)
                        sum -= line[drop * channels + c];
                }
            }
        }
    }
}

QImage alphaOf(const QImage &image)
{
    if (image.isNull())
        return QImage();
    const QImage source = image.format() == QImage::Format_ARGB32
        ? image
        : image.convertToFormat(QImage::Format_ARGB32);
    QImage out(source.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < source.height(); ++y) {
        const QRgb *in = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        uchar *line = out.scanLine(y);
        for (int x = 0; x < source.width(); ++x)
            line[x] = uchar(qAlpha(in[x]));
    }
    return out;
}

namespace {

/** The chamfer distance transform. @a inside selects which side is measured.
 *
 *  Two passes over the image, forward and backward, taking the smallest
 *  neighbour plus the step cost. The diagonal step is 1.414 rather than 1,
 *  which is what makes the result look round instead of square — and round is
 *  the whole point for a bevel. */
QVector<float> chamfer(const QImage &mask, bool inside)
{
    const int w = mask.width();
    const int h = mask.height();
    QVector<float> d(size_t(w) * h, 0.0f);
    if (mask.isNull())
        return d;
    const QImage grey = mask.format() == QImage::Format_Grayscale8
        ? mask
        : mask.convertToFormat(QImage::Format_Grayscale8);

    const float far = float(w + h);
    for (int y = 0; y < h; ++y) {
        const uchar *line = grey.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            const bool on = inside ? line[x] >= 128 : line[x] < 128;
            d[size_t(y) * w + x] = on ? far : 0.0f;
        }
    }
    const auto best = [&d, w, h](int x, int y, float candidate) {
        if (x < 0 || y < 0 || x >= w || y >= h)
            return candidate;
        return std::min(candidate, d[size_t(y) * w + x]);
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float &here = d[size_t(y) * w + x];
            if (here == 0.0f)
                continue;
            here = std::min(here, best(x - 1, y, far) + 1.0f);
            here = std::min(here, best(x, y - 1, far) + 1.0f);
            here = std::min(here, best(x - 1, y - 1, far) + 1.414f);
            here = std::min(here, best(x + 1, y - 1, far) + 1.414f);
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            float &here = d[size_t(y) * w + x];
            if (here == 0.0f)
                continue;
            here = std::min(here, best(x + 1, y, far) + 1.0f);
            here = std::min(here, best(x, y + 1, far) + 1.0f);
            here = std::min(here, best(x + 1, y + 1, far) + 1.414f);
            here = std::min(here, best(x - 1, y + 1, far) + 1.414f);
        }
    }
    return d;
}

} // namespace

QVector<float> distanceInside(const QImage &mask)
{
    return chamfer(mask, true);
}

QVector<float> distanceOutside(const QImage &mask)
{
    return chamfer(mask, false);
}

QImage tint(const QImage &mask, const QColor &colour, double opacity)
{
    if (mask.isNull())
        return QImage();
    const QImage grey = mask.format() == QImage::Format_Grayscale8
        ? mask
        : mask.convertToFormat(QImage::Format_Grayscale8);
    QImage out(grey.size(), QImage::Format_ARGB32_Premultiplied);
    const double a = std::clamp(opacity, 0.0, 1.0);
    const int r = colour.red();
    const int g = colour.green();
    const int b = colour.blue();
    for (int y = 0; y < grey.height(); ++y) {
        const uchar *in = grey.constScanLine(y);
        QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = 0; x < grey.width(); ++x) {
            const int alpha = int(in[x] * a);
            // Premultiplied, so every channel is scaled by the alpha.
            line[x] = qRgba(r * alpha / 255, g * alpha / 255, b * alpha / 255, alpha);
        }
    }
    return out;
}

} // namespace Paint

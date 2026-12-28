#include "Mask.h"

#include <QBuffer>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace Pic {

namespace {

QJsonArray pointArray(const QVector<QPointF> &points)
{
    QJsonArray array;
    for (const QPointF &point : points) {
        array.append(point.x());
        array.append(point.y());
    }
    return array;
}

QVector<QPointF> pointsFrom(const QJsonValue &value)
{
    QVector<QPointF> points;
    const QJsonArray array = value.toArray();
    for (int i = 0; i + 1 < array.size(); i += 2)
        points.append(QPointF(array.at(i).toDouble(), array.at(i + 1).toDouble()));
    return points;
}

/** One pass of a box blur along the rows of an 8-bit image. The column pass is
 *  the same function over a transposed image, which is cheaper to write than
 *  two nearly identical loops and no slower to run. */
void blurRows(QImage &image, int radius)
{
    const int w = image.width();
    const int h = image.height();
    if (radius < 1 || w < 2)
        return;
    const int window = 2 * radius + 1;
    QVector<int> row(w);
    for (int y = 0; y < h; ++y) {
        uchar *line = image.scanLine(y);
        for (int x = 0; x < w; ++x)
            row[x] = line[x];
        // A running sum, so the cost is one add and one subtract per pixel
        // whatever the radius. The edges clamp rather than wrap, which keeps a
        // feathered mask from bleeding from one side of the picture to the
        // other.
        int sum = 0;
        for (int i = -radius; i <= radius; ++i)
            sum += row[std::clamp(i, 0, w - 1)];
        for (int x = 0; x < w; ++x) {
            line[x] = uchar(sum / window);
            sum -= row[std::clamp(x - radius, 0, w - 1)];
            sum += row[std::clamp(x + radius + 1, 0, w - 1)];
        }
    }
}

QImage transposed(const QImage &image)
{
    QImage out(image.height(), image.width(), QImage::Format_Grayscale8);
    for (int y = 0; y < image.height(); ++y) {
        const uchar *line = image.constScanLine(y);
        for (int x = 0; x < image.width(); ++x)
            out.scanLine(x)[y] = line[x];
    }
    return out;
}

} // namespace

void featherMask(QImage &mask, int radius)
{
    if (radius < 1 || mask.isNull())
        return;
    if (mask.format() != QImage::Format_Grayscale8)
        mask = mask.convertToFormat(QImage::Format_Grayscale8);
    // Three box passes. One is visibly square, two is nearly right, three is
    // indistinguishable from a Gaussian at the sizes a feather is ever set to.
    for (int pass = 0; pass < 3; ++pass) {
        blurRows(mask, radius);
        QImage sideways = transposed(mask);
        blurRows(sideways, radius);
        mask = transposed(sideways);
    }
}

QJsonObject Stroke::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("points")] = pointArray(points);
    o[QStringLiteral("radius")] = radius;
    if (!add)
        o[QStringLiteral("subtract")] = true;
    o[QStringLiteral("hardness")] = hardness;
    return o;
}

Stroke Stroke::fromJson(const QJsonObject &o)
{
    Stroke stroke;
    stroke.points = pointsFrom(o.value(QStringLiteral("points")));
    stroke.radius = o.value(QStringLiteral("radius")).toDouble(0.05);
    stroke.add = !o.value(QStringLiteral("subtract")).toBool(false);
    stroke.hardness = o.value(QStringLiteral("hardness")).toDouble(0.7);
    return stroke;
}

QImage Mask::rasterise(const QSize &size) const
{
    if (size.isEmpty())
        return QImage();

    // Painted as the alpha channel of an ARGB image and converted at the end.
    // The mask's own format is 8-bit grey, but a grey image has no alpha for a
    // subtractive brush to rub out, so the painting happens where alpha
    // exists and the conversion happens once.
    QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
    if (canvas.isNull())
        return QImage();
    const bool startFull = strokes.isEmpty() ? emptyIsEverywhere : false;
    QImage start;
    if (!coverage.isEmpty())
        start = QImage::fromData(coverage, "PNG").convertToFormat(QImage::Format_Grayscale8);
    if (!start.isNull()) {
        // The ants a filter was added under, at the size being drawn:
        // premultiplied white at each pixel's coverage, so a subtractive
        // stroke rubs it out as it rubs out brushwork. Follows PhotoCraft
        // (MIT; docs/THIRD-PARTY.md) adjust_preview.rs `base_document`,
        // where the selection is the adjustment layer's mask (JAN-1068).
        if (start.size() != size)
            start = start.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (int y = 0; y < size.height(); ++y) {
            const uchar *in = start.constScanLine(y);
            QRgb *out = reinterpret_cast<QRgb *>(canvas.scanLine(y));
            for (int x = 0; x < size.width(); ++x)
                out[x] = qRgba(in[x], in[x], in[x], in[x]);
        }
    } else {
        canvas.fill(startFull && coverage.isEmpty() ? QColor(255, 255, 255, 255)
                                                    : QColor(255, 255, 255, 0));
    }

    if (!strokes.isEmpty()) {
        const double longer = qMax(size.width(), size.height());
        QPainter p(&canvas);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        for (const Stroke &stroke : strokes) {
            if (stroke.points.isEmpty())
                continue;
            const double radius = qMax(0.5, stroke.radius * longer);
            // A soft brush is a radial-gradient dab stamped along the stroke
            // at a fraction of its radius. Stamping rather than stroking a
            // path is what gives the brush a soft edge *and* an even density
            // where the pointer slowed down.
            const double solid = qBound(0.0, stroke.hardness, 1.0);
            // Adding paints opaque white in; subtracting rubs alpha out. The
            // dab is the same shape either way — only the composition mode
            // differs, which is the whole trick.
            p.setCompositionMode(stroke.add ? QPainter::CompositionMode_SourceOver
                                            : QPainter::CompositionMode_DestinationOut);

            const auto stamp = [&](const QPointF &at) {
                const QPointF centre(at.x() * size.width(), at.y() * size.height());
                if (solid >= 0.999) {
                    // A fully hard brush is a flat colour, not a gradient with
                    // two stops at the same position — which QRadialGradient
                    // resolves by keeping the last one, giving a brush that
                    // fades from the middle when it was asked not to fade at
                    // all.
                    p.setBrush(QColor(255, 255, 255, 255));
                } else {
                    QRadialGradient g(centre, radius, centre);
                    g.setColorAt(0.0, QColor(255, 255, 255, 255));
                    g.setColorAt(solid, QColor(255, 255, 255, 255));
                    g.setColorAt(1.0, QColor(255, 255, 255, 0));
                    p.setBrush(QBrush(g));
                }
                p.drawEllipse(centre, radius, radius);
            };

            stamp(stroke.points.first());
            for (int i = 1; i < stroke.points.size(); ++i) {
                const QPointF a = stroke.points.at(i - 1);
                const QPointF b = stroke.points.at(i);
                const QPointF delta((b.x() - a.x()) * size.width(),
                                    (b.y() - a.y()) * size.height());
                const double length = std::hypot(delta.x(), delta.y());
                const int steps = int(length / qMax(1.0, radius * 0.4)) + 1;
                for (int s = 1; s <= steps; ++s)
                    stamp(a + (b - a) * (double(s) / steps));
            }
        }
    }

    QImage mask(size, QImage::Format_Grayscale8);
    for (int y = 0; y < size.height(); ++y) {
        const QRgb *in = reinterpret_cast<const QRgb *>(canvas.constScanLine(y));
        uchar *out = mask.scanLine(y);
        for (int x = 0; x < size.width(); ++x)
            out[x] = uchar(qAlpha(in[x]));
    }

    if (feather > 0)
        featherMask(mask, int(qRound(feather * qMax(size.width(), size.height()))));

    if (inverted)
        mask.invertPixels(QImage::InvertRgb);
    return mask;
}

QJsonObject Mask::toJson() const
{
    QJsonObject o;
    QJsonArray array;
    for (const Stroke &stroke : strokes)
        array.append(stroke.toJson());
    if (!array.isEmpty())
        o[QStringLiteral("strokes")] = array;
    if (!emptyIsEverywhere)
        o[QStringLiteral("emptyIsNowhere")] = true;
    if (feather > 0)
        o[QStringLiteral("feather")] = feather;
    if (inverted)
        o[QStringLiteral("inverted")] = true;
    if (!coverage.isEmpty())
        o[QStringLiteral("coverage")] = QString::fromLatin1(coverage.toBase64());
    return o;
}

// The selection as a filter's mask (JAN-1068). Follows PhotoCraft (MIT)
// adjust_preview.rs `base_document` (`LayerMask { surface: sel.clone() }`).
void Mask::setCoverage(const QImage &map)
{
    coverage.clear();
    if (map.isNull())
        return;
    QBuffer buffer(&coverage);
    buffer.open(QIODevice::WriteOnly);
    map.convertToFormat(QImage::Format_Grayscale8).save(&buffer, "PNG");
}

Mask Mask::fromJson(const QJsonObject &o)
{
    Mask mask;
    const QJsonArray array = o.value(QStringLiteral("strokes")).toArray();
    for (const QJsonValue &value : array)
        mask.strokes.append(Stroke::fromJson(value.toObject()));
    mask.emptyIsEverywhere = !o.value(QStringLiteral("emptyIsNowhere")).toBool(false);
    mask.feather = o.value(QStringLiteral("feather")).toDouble(0);
    mask.inverted = o.value(QStringLiteral("inverted")).toBool(false);
    mask.coverage =
        QByteArray::fromBase64(o.value(QStringLiteral("coverage")).toString().toLatin1());
    return mask;
}

} // namespace Pic

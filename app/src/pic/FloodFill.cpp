#include "FloodFill.h"

#include <QVector>

namespace Pic {

namespace {

/** The largest sum of squared channel differences that still matches at
 *  @a tolerancePercent — Pinta's curve, see the header. */
qint64 threshold(double tolerancePercent)
{
    const double t = qBound(0.0, tolerancePercent, 100.0) / 100.0;
    const qint64 tol = qint64(t * t * 256.0);
    return tol * tol * 4;
}

qint64 distance(QRgb a, QRgb b)
{
    const qint64 r = qRed(a) - qRed(b);
    const qint64 g = qGreen(a) - qGreen(b);
    const qint64 bl = qBlue(a) - qBlue(b);
    const qint64 al = qAlpha(a) - qAlpha(b);
    return r * r + g * g + bl * bl + al * al;
}

} // namespace

bool coloursMatch(const QColor &a, const QColor &b, double tolerancePercent)
{
    return distance(a.rgba(), b.rgba()) <= threshold(tolerancePercent);
}

int floodFill(QImage &image, const QPoint &seed, const QColor &colour, double tolerancePercent,
              bool contiguous, const QImage *mask)
{
    if (image.isNull() || !image.rect().contains(seed))
        return 0;
    if (mask && mask->size() != image.size())
        return 0;
    const QImage inside = mask ? mask->convertToFormat(QImage::Format_Grayscale8) : QImage();
    const auto selected = [&inside](int x, int y) {
        return inside.isNull() || inside.constScanLine(y)[x] >= 128;
    };
    if (!selected(seed.x(), seed.y()))
        return 0;
    // Straight, not premultiplied, so that a half-transparent pixel is
    // compared by its colour and not by its colour darkened by its alpha.
    if (image.format() != QImage::Format_ARGB32)
        image = image.convertToFormat(QImage::Format_ARGB32);

    const int w = image.width();
    const int h = image.height();
    const QRgb target = image.pixel(seed);
    const QRgb paint = colour.rgba();
    const qint64 limit = threshold(tolerancePercent);
    const auto row = [&image](int y) { return reinterpret_cast<QRgb *>(image.scanLine(y)); };

    int changed = 0;
    if (!contiguous) {
        for (int y = 0; y < h; ++y) {
            QRgb *line = row(y);
            for (int x = 0; x < w; ++x) {
                if (line[x] != paint && selected(x, y) && distance(line[x], target) <= limit) {
                    line[x] = paint;
                    ++changed;
                }
            }
        }
        return changed;
    }

    // Which pixels have been taken, rather than "is it the paint colour yet":
    // the paint colour may itself be within the tolerance of the target, and
    // a fill that tested the image would then walk back over its own work for
    // ever.
    QVector<uchar> done(qsizetype(w) * h, 0);
    const auto matches = [&](int x, int y) {
        return !done[qsizetype(y) * w + x] && selected(x, y)
            && distance(row(y)[x], target) <= limit;
    };

    QVector<QPoint> stack{seed};
    while (!stack.isEmpty()) {
        const QPoint p = stack.takeLast();
        if (!matches(p.x(), p.y()))
            continue;
        // The run through p, as far as it goes either way along the row.
        int left = p.x();
        int right = p.x();
        while (left > 0 && matches(left - 1, p.y()))
            --left;
        while (right < w - 1 && matches(right + 1, p.y()))
            ++right;
        QRgb *line = row(p.y());
        for (int x = left; x <= right; ++x) {
            done[qsizetype(p.y()) * w + x] = 1;
            if (line[x] != paint) {
                line[x] = paint;
                ++changed;
            }
        }
        // One seed per run of matching pixels in the rows either side, not
        // one per pixel: that is what keeps the stack to the region's
        // outline rather than its area.
        for (const int y : {p.y() - 1, p.y() + 1}) {
            if (y < 0 || y >= h)
                continue;
            bool inRun = false;
            for (int x = left; x <= right; ++x) {
                const bool m = matches(x, y);
                if (m && !inRun)
                    stack.append(QPoint(x, y));
                inRun = m;
            }
        }
    }
    return changed;
}

} // namespace Pic

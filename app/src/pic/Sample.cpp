#include "Sample.h"

#include <algorithm>
#include <cmath>

namespace Pic {

// Ported from PhotoCraft `crates/engine-core/src/cmd/sample_cmds.rs`,
// `sample_rect`. Its zoomed-out box (`sample_rect_at`, wider than N below
// 100%) is left out on purpose: the card asks for the picture's own pixels
// whatever the zoom, and a picture on a PAGE page is scaled by its frame as
// well as by the view, so the screen's pixels say nothing about its own.
QRect sampleRect(const QPoint &at, int size, const QRect &bounds)
{
    if (std::find(std::begin(kSampleSizes), std::end(kSampleSizes), size)
            == std::end(kSampleSizes)
        || !bounds.contains(at))
        return {};
    const int r = size / 2;
    return QRect(at.x() - r, at.y() - r, size, size) & bounds;
}

// Ported from PhotoCraft `crates/engine-core/src/cmd/sample_cmds.rs`,
// `sample_color_at` (a Point Sample is the pixel; otherwise `average`) and
// `average` at 8 bits: the colour channels are averaged weighted by alpha in
// whole levels, the mean is rounded half to even, and the alpha is the mean
// coverage. PAGE's pictures are 8-bit RGB, so the colour-model and depth
// branches have nothing to choose between.
QColor sampleColour(const QImage &image, const QPoint &at, int size)
{
    const QRect square = sampleRect(at, size, image.rect());
    if (square.isEmpty())
        return {};
    const QImage straight = image.format() == QImage::Format_ARGB32
        ? image
        : image.convertToFormat(QImage::Format_ARGB32);
    if (size == 1)
        return QColor::fromRgba(straight.pixel(at));

    double sum[3] = {0, 0, 0};
    double alpha = 0;
    for (int y = square.top(); y <= square.bottom(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(straight.constScanLine(y));
        for (int x = square.left(); x <= square.right(); ++x) {
            const double a = qAlpha(line[x]) / 255.0;
            if (a <= 0)
                continue;
            sum[0] += qRed(line[x]) * a;
            sum[1] += qGreen(line[x]) * a;
            sum[2] += qBlue(line[x]) * a;
            alpha += a;
        }
    }
    if (alpha <= 0)
        return QColor(0, 0, 0, 0);
    const auto level = [](double v) { return std::clamp(int(std::nearbyint(v)), 0, 255); };
    const int count = square.width() * square.height();
    return QColor(level(sum[0] / alpha), level(sum[1] / alpha), level(sum[2] / alpha),
                  level(alpha / count * 255.0));
}

} // namespace Pic

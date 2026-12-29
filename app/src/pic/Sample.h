#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QRect>

// The Eyedropper's reading of a picture's own pixels (JAN-1067), ported from
// PhotoCraft, `storytold/photocraft` @ `0214f0e`, MIT (see
// docs/THIRD-PARTY.md, *Ported code*).

namespace Pic {

/** PhotoCraft's `SAMPLE_SIZES` (`crates/engine-core/src/cmd/sample_cmds.rs`):
 *  1 is Point Sample, the rest the side of the averaged square. */
inline constexpr int kSampleSizes[] = {1, 3, 5, 11, 31, 51, 101};

/** The pixels a sample of @a size at @a at reads: the @a size by @a size
 *  square centred on that pixel, clipped to @a bounds. Empty when @a at is
 *  outside @a bounds or @a size is not one of kSampleSizes. */
QRect sampleRect(const QPoint &at, int size, const QRect &bounds);

/** The colour the Eyedropper picks at pixel @a at of @a image with Sample
 *  Size @a size, straight alpha. A Point Sample is the pixel itself; larger
 *  sizes average the square round it, each pixel's colour weighted by its
 *  alpha so transparent pixels do not darken it, and the alpha is the mean
 *  coverage. Transparent black when nothing in the square has any alpha, and
 *  an invalid colour when @a at is off the picture. */
QColor sampleColour(const QImage &image, const QPoint &at, int size);

} // namespace Pic

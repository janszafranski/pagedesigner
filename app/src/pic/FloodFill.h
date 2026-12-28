#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>

// The paint-bucket fill: recolour the pixels round a point that match its
// colour, as every paint program's Fill tool does (JAN-1046).
//
// Written from the behaviour of Pinta's and Krita's, not copied from either:
//
//   - **The tolerance curve is Pinta's** (`Pinta.Tools/Tools/FloodTool.cs`,
//     `OnMouseDown`, and `ColorBgra.ColorsWithinTolerance` in
//     `Pinta.Core/Classes/Color/ColorBgra.Comparison.cs`): two pixels match
//     when the sum of their squared channel differences, alpha included, is no
//     more than 4·(256·t²)², t being the tolerance as a fraction. Squaring t
//     puts the slider's resolution where it is wanted — the low end, where
//     the difference between 2% and 5% is the difference between leaving an
//     antialiased fringe and not — and 100% matches every pixel there is.
//   - **The walk is a scanline fill** (Krita's `KisScanlineFill`, in
//     `libs/image/floodfill/kis_scanline_fill.cpp`, is one): a run of matching
//     pixels along a row is filled at once, and the rows above and below it
//     are searched for runs to continue into. Four-connected, so a one-pixel
//     diagonal line is a wall, which is what a person drawing an outline means.
//   - **Contiguous off is Pinta's "global" mode**: every matching pixel in the
//     picture, connected or not.
namespace Pic {

/** Recolour, in @a image, the pixels that match the colour at @a seed within
 *  @a tolerancePercent (0 … 100) — the connected region round @a seed when
 *  @a contiguous, every matching pixel when not — with @a colour. Returns how
 *  many pixels changed; 0 when @a seed is outside the image.
 *
 *  @a mask, when given, is a selection the size of @a image (JAN-1047): a
 *  pixel whose mask value is under 128 is outside it and is a wall, so the
 *  fill stops at the selection's edge as Pinta's does at its marching ants. */
int floodFill(QImage &image, const QPoint &seed, const QColor &colour, double tolerancePercent,
              bool contiguous, const QImage *mask = nullptr);

/** True when @a a and @a b match within @a tolerancePercent, by the rule
 *  floodFill() uses. Exposed so that a vector object's colours can be matched
 *  by the same rule as a picture's pixels. */
bool coloursMatch(const QColor &a, const QColor &b, double tolerancePercent);

} // namespace Pic

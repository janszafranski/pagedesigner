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
//
// Two rules are PhotoCraft's (JAN-1058), ported from `storytold/photocraft` @
// `0214f0e`, MIT (see docs/THIRD-PARTY.md, *Ported code*):
//
//   - **Transparency is one region.** Two fully transparent pixels always
//     match, whatever colour they hide, as `MatchRule::Bucket` in
//     `crates/algo/src/selection.rs` has it: a picture cut out by an eraser or
//     a cutout keeps the old colours under alpha 0, and a fill clicked there
//     must not stop at a line nobody can see.
//   - **Anti-alias softens the edge** (`fringe_coverage` and
//     `region_levels_by_rule` there, `bucket_find`, `rim_ring` and
//     `fill_region` in `crates/algo/src/paint.rs`): the region itself fills in
//     full, and each pixel just outside it, diagonals included, takes the
//     paint partly — by how far its colour is past the tolerance, so the grey
//     of an anti-aliased outline blends with the new colour rather than
//     leaving a stair-stepped ring of the old one.
namespace Pic {

/** Recolour, in @a image, the pixels that match the colour at @a seed within
 *  @a tolerancePercent (0 … 100) — the connected region round @a seed when
 *  @a contiguous, every matching pixel when not — with @a colour. Returns how
 *  many pixels changed; 0 when @a seed is outside the image.
 *
 *  @a mask, when given, is a selection the size of @a image (JAN-1047): a
 *  pixel whose mask value is under 128 is outside it and is a wall, so the
 *  fill stops at the selection's edge as Pinta's does at its marching ants.
 *
 *  With @a antiAlias, the pixels 8-adjacent to the region (and inside the
 *  mask) are blended with @a colour at a partial coverage — see the header
 *  comment; without it, nothing outside the region changes. */
int floodFill(QImage &image, const QPoint &seed, const QColor &colour, double tolerancePercent,
              bool contiguous, const QImage *mask = nullptr, bool antiAlias = false);

/** The Magic Wand (JAN-1061): the region floodFill() would find, as a mask
 *  the size of @a picture — 255 in the region, 0 outside it, and with
 *  @a antiAlias a partial value on the pixels just round it — or a null image
 *  when the click selects nothing.
 *
 *  Its rule is PhotoCraft's Magic Wand on a layer's own pixels, ported from
 *  `storytold/photocraft` @ `0214f0e`, MIT (`crates/algo/src/selection.rs`
 *  `wand_region_on`, `region_levels_by_rule`, `ColorDistance::
 *  HalvedPairsVisible`; `crates/engine-core/src/cmd/selection_cmds.rs`
 *  `magic_wand`, `wand_average`): @a tolerance is in levels, 0 … 255 (32 by
 *  default there), a difference of exactly @a tolerance still matches, a
 *  change of hue counts double, and a transparent click takes only
 *  transparent pixels. @a sampleSize 1 compares against the clicked pixel;
 *  3 … 101 against the alpha-weighted average of that square round it.
 *  @a within, when given, is the selection there is: a contiguous region
 *  grows only through its pixels of 128 or more (Subtract and Intersect). */
QImage wandMask(const QImage &picture, const QPoint &seed, int tolerance, bool contiguous,
                bool antiAlias, int sampleSize = 1, const QImage *within = nullptr);

/** True when @a a and @a b match within @a tolerancePercent, by the rule
 *  floodFill() uses. Exposed so that a vector object's colours can be matched
 *  by the same rule as a picture's pixels. */
bool coloursMatch(const QColor &a, const QColor &b, double tolerancePercent);

} // namespace Pic

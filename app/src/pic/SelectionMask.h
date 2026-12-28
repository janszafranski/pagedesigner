#pragma once

#include <QImage>
#include <QPainterPath>
#include <QRect>

// A pixel selection as a coverage mask (JAN-1063): one byte a pixel, 0 not
// selected, 255 selected, anything between selected that much — an
// anti-aliased edge, a feather. Fill, Delete, Cut and Copy blend by it.
//
// Every mask here is QImage::Format_Grayscale8, the size of the picture it
// selects in. The operations are PhotoCraft's Select menu, ported from
// `storytold/photocraft` @ `0214f0e`, MIT (docs/THIRD-PARTY.md, *Ported
// code*); each function names its source. PhotoCraft works in floats and
// stores GRAY8, as this does.
namespace Pic {

enum class MaskMode { Replace, Add, Subtract, Intersect };

/** The smallest rectangle holding every pixel of @a mask above 0; empty
 *  when there is none. */
QRect maskBounds(const QImage &mask);

/** The outline of the pixels of @a mask that are at least half selected,
 *  in pixel coordinates: closed loops along the pixel edges, winding fill,
 *  holes the other way round (JAN-1061). */
QPainterPath maskOutline(const QImage &mask);

/** Whether some pixel of @a mask is at least half selected — the ones the
 *  marching ants go round. */
bool maskHasHalf(const QImage &mask);

/** @a shape combined into @a old by @a mode: Add takes the larger, Subtract
 *  keeps a·(1 − b), Intersect the smaller. A null @a old is nothing selected.
 *  Ported from PhotoCraft, `crates/engine-core/src/cmd/table/core/
 *  select_menu.rs`, `select.rect`, and `crates/algo/src/selection.rs`,
 *  `combine`. */
QImage combineMasks(const QImage &old, const QImage &shape, MaskMode mode);

/** Select ▸ Modify ▸ Expand by @a radius whole pixels: each pixel takes the
 *  most selected pixel within an octagon round it, |dx| ≤ r, |dy| ≤ r and
 *  |dx| + |dy| ≤ r + ⌊r/2⌋. Pixels beyond the picture do not count.
 *  PhotoCraft `crates/algo/src/selection.rs`, `expand_octagon`. */
QImage expandMask(const QImage &mask, int radius);

/** Select ▸ Modify ▸ Contract: the least selected pixel within the same
 *  octagon, one pixel smaller across for odd radii. Pixels beyond the
 *  picture do not count, so a selection to the edge stays at the edge.
 *  PhotoCraft `contract_octagon` and `morphology.rs`. */
QImage contractMask(const QImage &mask, int radius);

/** Select ▸ Modify ▸ Feather, and the tools' Feather: a Gaussian blur of
 *  σ = @a radius pixels (fitted below 1 px), cut at 3σ, nothing selected
 *  beyond the picture. PhotoCraft `crates/algo/src/selection_blur.rs`,
 *  `feather`. */
QImage featherMask(const QImage &mask, double radius);

/** Select ▸ Modify ▸ Border: a soft band @a radius pixels each side of the
 *  edge, full on it and fading to nothing, the picture's edge counting as
 *  an edge. PhotoCraft `crates/algo/src/selection/morphology.rs`, `modify`
 *  with `Kind::Border` (the linear ramp). */
QImage borderMask(const QImage &mask, int radius);

/** Select ▸ Modify ▸ Smooth: each pixel takes the median of the square of
 *  @a radius round it (the edge pixels repeated), which rounds corners and
 *  removes specks and small holes. PhotoCraft `selection_blur.rs`,
 *  `smooth`. */
QImage smoothMask(const QImage &mask, int radius);

/** Select ▸ Grow (@a contiguous) and Select ▸ Similar: the pixels of
 *  @a picture whose colour is within @a tolerance levels on every channel,
 *  alpha included, of any pixel at least half selected in @a mask — Grow
 *  only those joined to the selection, Similar every one. A transparent
 *  pixel matches when a transparent one is selected. The result is a hard
 *  mask. PhotoCraft `crates/engine-core/src/cmd/selection_cmds.rs`,
 *  `grow_similar`, and `ColorMatcher` in `crates/algo/src/selection.rs`. */
QImage growMask(const QImage &picture, const QImage &mask, int tolerance, bool contiguous);

} // namespace Pic

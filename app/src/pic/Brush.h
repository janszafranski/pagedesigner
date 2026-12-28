#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRect>

#include <vector>

// The Brush (JAN-1064): paint a picture's pixels in a colour, a dab at a time
// along the pointer's path, as a paint program's Brush and Pencil do.
//
// Ported from PhotoCraft, `storytold/photocraft` @ `0214f0e`, taken under MIT
// (see docs/THIRD-PARTY.md, *Ported code*):
//
//   - **The tip** is PhotoCraft's measured round tip (`crates/paint/src/lib.rs`,
//     `tip_shape`, `TipProfile::falloff`, `soft_exp`): a solid core, then a
//     Gaussian shoulder, both set by the hardness. A soft tip reaches past its
//     nominal radius. A tip under 3 px across is taken by the area of each
//     pixel it covers (`render.rs`, `SMALL_TIP_RADIUS`, `SUBPIXEL`), so a thin
//     soft line does not bead.
//   - **Pixel** is the Pencil's tip (`render.rs`, `RoundTip::row`, the aliased
//     branch; `grid_center`): every pixel whose centre is within the radius is
//     painted in full and the rest not at all, and the dab sits on the pixel
//     grid — on a pixel's centre for an odd size, on a pixel corner for an even
//     one — so a line one pixel wide is one pixel wide wherever it is drawn.
//     Its opacity goes in steps of 1/255 (`pencil_brush`).
//   - **Spacing** is the default 10% of the diameter (`brush.rs`,
//     `BrushSettings::default`; `dynamics.rs`, `nominal_step_len`), walked
//     along the pointer's path with the remainder carried from one pointer
//     event to the next (`PathWalker::push_indexed`), so the dabs are evenly
//     spaced however fast the pointer moves.
//   - **One stroke is one layer** (`render.rs`, the module's own account, and
//     `StrokeCoverage::accumulate`): the dabs build up in a coverage buffer,
//     `c ← c + v·(1 − c)`, so a stroke crossing itself does not darken, and the
//     buffer goes onto the picture once, at the opacity, through the
//     selection (`composite`).
//
// The Eraser (JAN-1065) is the same stroke with `erase` on, as PhotoCraft's
// is the Brush's `BrushSettings` with `erase` set (`brush_cmds.rs`,
// `b.erase = flag(p, "erase", false)`): where the paint would have gone, the
// picture's alpha is multiplied by 1 − k instead (`render.rs`, `composite`,
// the `b.erase` branch, `px[a] *= 1.0 - k`), so its colour stays and its
// pixels become transparent. Its Pencil mode is the Pixel tip without the
// 1/255 opacity steps (`pencil_brush`: "The Eraser's Pencil mode was not
// measured"), and its Block mode is a hard square of 16 screen pixels
// (`block_brush`, `block_square`).
//
// Not ported: pressure, the shape and scattering dynamics, texture, the
// Airbrush and smoothing. PhotoCraft's smoothing is off by default; its
// corner rounding of a fast pointer's path (`smooth_points`) is not here, so a
// very fast stroke is drawn through the pointer's samples with straight lines.

namespace Pic {

/** The tip a stroke is painted with. */
struct BrushTip {
    /** Diameter, in the picture's pixels (1 … 5000). */
    double size = 20.0;
    /** 0 … 1: how far the solid core reaches before the edge fades. */
    double hardness = 1.0;
    /** 0 … 1: the most a stroke covers what is under it. */
    double opacity = 1.0;
    /** The Pencil's hard, pixel-snapped tip instead of the anti-aliased one. */
    bool pixel = false;
    /** The Eraser's Block (`block_brush`): a hard square whose edge is
     *  `size` pixels, not rounded, placed by blockSquare(). Hardness and
     *  opacity do not apply. */
    bool block = false;
};

/** PhotoCraft's `BLOCK_SCREEN_PX`: the Eraser's Block is 16 screen points. */
constexpr double kBlockScreenPx = 16.0;
/** `block_size` without its two measured zooms: the Block's edge in a
 *  picture's pixels when one of them is @a screenPerPixel screen points. */
double blockEdge(double screenPerPixel);
/** `block_square`: the whole pixels [x0, x1) × [y0, y1) the Block of
 *  @a edge pixels covers with the pointer at @a p, the edges 7/16 of it
 *  before and 9/16 after, each rounded to the nearest pixel edge. */
QRect blockSquare(const QPointF &p, double edge);

/** PhotoCraft's `[` and `]` (`brush_key_cmds.rs`, `size_step`): the diameter
 *  rounded to a whole pixel, then the next smaller or larger size of 1, 2 …
 *  10, 15 … 50, 60 … 100, 125 … 200, 250, 300, then every 100 to 5000. */
double brushSizeStep(double size, bool up);
/** Shift-`[` and Shift-`]` (`hardness_step`): the next quarter, 0 … 100%. */
double brushHardnessStep(double hardness, bool up);

/** Where a Pixel tip of @a diameter at @a p sits (`grid_center`): the centre
 *  of the pixel under @a p for an odd size, its top-left corner for an even
 *  one. */
QPointF pixelGridCentre(const QPointF &p, double diameter);

/** PhotoCraft's `tip_shape`: the solid core's radius and the shoulder's width,
 *  both in pixels, of a round tip of @a radius and @a hardness. */
void tipShape(double radius, double hardness, double *core, double *shoulder);

/** One stroke of the Brush on a picture of @a size pixels: lineTo() the
 *  pointer's path in the picture's pixels, read layer() to draw it while it is
 *  being painted, and applyTo() the picture to finish it. */
class BrushStroke
{
public:
    /** @a clip, when not null, is a Grayscale8 mask of the picture's size:
     *  the stroke paints through it, 255 in full and 0 not at all. */
    BrushStroke(const QSize &size, const BrushTip &tip, const QColor &colour,
                const QImage *clip = nullptr, bool erase = false);

    /** Carry the stroke on to @a p. The first point puts the first dab down. */
    void lineTo(const QPointF &p);

    /** Where a dab has gone so far, in pixels; empty before the first. */
    QRect bounds() const { return m_bounds; }
    /** Whether the stroke has changed any pixel there is, through the clip. */
    bool paintsAnything() const;
    /** The stroke as a layer to draw over the picture: the colour, at the
     *  stroke's coverage, opacity and clip. Premultiplied, the picture's size,
     *  up to date inside bounds(). */
    const QImage &layer();
    /** The Eraser's stroke as it is being made: @a picture's pixels where
     *  the stroke has been, their alpha already taken down and laid over
     *  @a backdrop, and transparent everywhere else. Premultiplied, the
     *  picture's size, up to date inside bounds(). */
    const QImage &erasePreview(const QImage &picture, const QColor &backdrop);
    /** @a picture with the stroke painted onto it, or erased out of it. */
    QImage applyTo(const QImage &picture) const;
    bool erases() const { return m_erase; }
    /** The coverage of the pixel at @a x, @a y, 0 … 1, before opacity and clip. */
    double coverage(int x, int y) const;
    /** The point the stroke ends at, as the last lineTo() left it. */
    QPointF last() const { return m_last; }
    /** How many dabs the stroke has put down. */
    int dabs() const { return m_dabs; }

private:
    void dab(const QPointF &centre);
    /** The paint a pixel takes, 0 … 1, after opacity and clip. */
    double alphaAt(int x, int y) const;

    QSize m_size;
    BrushTip m_tip;
    bool m_erase = false;
    QColor m_colour;
    QImage m_clip;
    std::vector<float> m_coverage;
    QRect m_bounds;
    QRect m_stale;
    QImage m_layer;
    double m_step = 1.0;
    double m_nextAt = 0.0;
    bool m_started = false;
    QPointF m_last;
    int m_dabs = 0;
};

} // namespace Pic

#pragma once

#include <QImage>
#include <QJsonObject>
#include <QPointF>
#include <QSize>
#include <QVector>

// Brush masks: where a photo filter applies, and what a cutout keeps.
//
// Both of the two places in section G that need a brush need the same brush,
// so it is written once. Photo Filters brushes a filter onto part of a
// picture (`X9` p. 86, "apply a filter to part of a picture"); Cutout brushes
// keep and discard over a background (`X9` p. 85). The difference is what the
// mask is then used *for*, not how a person paints it.
//
// Two decisions make the brush survive everything that happens to a picture:
//
//   - **Strokes, not a bitmap.** A mask is the list of strokes a person
//     painted, in normalised coordinates, rasterised on demand at whatever
//     size the picture is being drawn at. A bitmap mask would be stored at one
//     resolution and would then be wrong at every other — soft at a thumbnail,
//     blocky at 400%, and stale the moment a linked picture is updated to a
//     new crop of the same photograph. It would also put a megabyte of
//     base64 into the `.pagc` file for every brushed filter.
//   - **Normalised coordinates.** A stroke's points are fractions of the
//     image, 0…1, and a radius is a fraction of its longer side. So the mask
//     means the same thing whether the picture is decoded at 80px for a
//     thumbnail or at full resolution for the press.
namespace Pic {

/** One stroke of a brush: where it went, how wide, how soft, and whether it
 *  adds to the mask or takes away from it. */
struct Stroke
{
    /** The stroke's path, in normalised image coordinates (0…1 across and
     *  down). A single-point stroke is a dab, which is what a click makes. */
    QVector<QPointF> points;
    /** The brush radius, as a fraction of the image's longer side. */
    double radius = 0.05;
    /** An additive stroke paints the mask in; a subtractive one rubs it out.
     *  Cutout's keep and discard brushes are exactly this. */
    bool add = true;
    /** 1 is a hard edge, 0 is a brush that fades all the way to its centre. */
    double hardness = 0.7;

    QJsonObject toJson() const;
    static Stroke fromJson(const QJsonObject &o);
};

/** A mask: the strokes, and whether no strokes means everywhere or nowhere.
 *
 *  That second flag is the whole reason this is a struct rather than a list.
 *  A photo filter with no brushwork on it applies to the **whole** picture,
 *  because that is what choosing a filter and not touching the brush has to
 *  mean. A cutout with no brushwork keeps **nothing** by brush, because the
 *  cutout's own background removal is what decides there. Same strokes, same
 *  rasteriser, opposite empty case — so the empty case is a field. */
struct Mask
{
    QVector<Stroke> strokes;
    /** What an empty stroke list means. */
    bool emptyIsEverywhere = true;
    /** Soften the whole mask's edges by this fraction of the longer side,
     *  after the strokes are drawn — §9.18's and §14.15's Feather. */
    double feather = 0.0;
    /** Swap what is inside and what is outside, which is how one brush serves
     *  "keep this" and "keep everything but this". */
    bool inverted = false;
    /** Where the mask starts before the strokes, as a PNG of an 8-bit
     *  coverage map: the marching ants a Photo Filter was added under
     *  (JAN-1068), feathered edge and all. Empty for a mask that starts from
     *  `emptyIsEverywhere`. Kept encoded so the stack's fingerprint and the
     *  `.pagc` do not encode it again on every redraw; it is scaled to the
     *  size being drawn, as a stroke is. */
    QByteArray coverage;

    bool isEmpty() const { return strokes.isEmpty() && coverage.isEmpty(); }
    /** True when this mask does not restrict anything, so a caller may skip
     *  rasterising it altogether. */
    bool isWholePicture() const
    {
        return strokes.isEmpty() && coverage.isEmpty() && emptyIsEverywhere && !inverted
            && qFuzzyIsNull(feather);
    }
    /** Start the mask from @a map, 0 … 255 per pixel; a null map clears it. */
    void setCoverage(const QImage &map);

    /** The mask as an 8-bit alpha map @a size pixels across: 255 where it
     *  applies fully, 0 where it does not. */
    QImage rasterise(const QSize &size) const;

    QJsonObject toJson() const;
    static Mask fromJson(const QJsonObject &o);
};

/** Blur @a mask by @a radius pixels, in place. A separable box blur run three
 *  times, which is near enough a Gaussian for a mask edge and is linear in the
 *  radius rather than quadratic — the difference between a feather slider that
 *  follows the mouse and one that does not.
 *
 *  Public because the cutout feathers a mask it built itself rather than one
 *  built out of strokes. */
void featherMask(QImage &mask, int radius);

} // namespace Pic

#pragma once

#include "../colour/Pipeline.h"
#include "../doc/Effects.h"

#include <QImage>
#include <QMarginsF>
#include <QPainter>

namespace Doc {
class Publication;
}

// Drawing the filter effects — UI spec §14.6, §9.28, §9.34 and `X5`
// pp. 204-213.
//
// Every effect is a function of the object's **coverage**: the alpha channel of
// the object as it was drawn. A shadow is that coverage blurred and tinted; a
// glow is it grown and blurred; a bevel is a height field built from the
// distance to its edge, lit; the blurs are the object itself resampled. So the
// renderer draws the object once into a layer and hands the layer here, and
// nothing in this file knows or cares whether the object was a shape, a
// photograph or a paragraph of type.
//
// That is also what makes the effects **non-destructive**: the layer is thrown
// away after it is drawn and the object is untouched, so a shadow is a setting
// to go back and change rather than pixels baked into a picture.
namespace Filters {

/** How far @a effects reach outside the object, in painter units at @a scale
 *  painter units per point. The renderer grows the layer it paints into by
 *  this much, which is why it is a public function: a shadow 20pt down and
 *  10pt blurred needs 30pt of room below the object, and a layer that was the
 *  size of the object would cut it off. */
QMarginsF reach(const Doc::Effects &effects, double scale);

/** @a object — the object as drawn, premultiplied ARGB, with `reach()`'s room
 *  round it — with its effects applied.
 *
 *  @a localBox is where the object's own box sits inside @a object, which the
 *  reflection and the gradient effects measure from. @a scale is painter units
 *  per point. */
QImage apply(const QImage &object, const QRectF &localBox, const Doc::Effects &effects,
             const Ink::Context &ink, double scale,
             const Doc::Publication *publication = nullptr);

/** The 3D surface on its own: @a object lit as a surface, without the 2D
 *  stack. Public because Instant 3D is applied from the toolbar rather than
 *  from the effects dialog, and because the Styles panel's thumbnails want it
 *  without building an effect list. */
QImage apply3D(const QImage &object, const Doc::Effects3D &effects, const Ink::Context &ink,
               double scale, const Doc::Publication *publication = nullptr);

} // namespace Filters

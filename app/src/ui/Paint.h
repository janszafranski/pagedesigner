#pragma once

#include "../colour/Fill.h"
#include "../colour/Pipeline.h"

#include <QBrush>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRectF>

namespace Doc {
class Publication;
}

// Turning the colour model into strokes and brushes.
//
// Everything that draws a publication — the canvas, the Pages panel's
// thumbnails, the print preview, the PDF writer — goes through these functions,
// so there is exactly one place where an Ink::Fill becomes a QBrush and exactly
// one place where RGB enters the application. That is the point: the pipeline
// is lossless right up to here, and here is the only place it stops being
// device-independent.
namespace Paint {

/** The brush @a fill paints with over @a box, in the painter's own
 *  coordinates.
 *
 *  @a box is where the object is on the painter, so the fill path — which is
 *  held in the object's unit box — lands where the object is however it is
 *  zoomed, scrolled or imposed. @a publication is needed only for a bitmap
 *  fill that names one of the user's own pictures; a null one falls back to
 *  the texture library. */
QBrush brushFor(const Ink::Fill &fill, const QRectF &box, const Ink::Context &ink,
                const Doc::Publication *publication = nullptr);

/** The pen @a stroke draws with, at @a scale painter units per point. Dash
 *  patterns, caps, joins and the mitre limit are all in it; the endings and
 *  the double and calligraphic styles are not, because they are more than one
 *  pen — see strokePath(). */
QPen penFor(const Ink::Stroke &stroke, const QRectF &box, const Ink::Context &ink,
            double scale, const Doc::Publication *publication = nullptr);

/** Draw @a path with @a stroke: the pen, the stroke alignment, the double and
 *  calligraphic styles, and the two line endings. One function because a line
 *  is one thing to a person, however many passes it takes. */
void strokePath(QPainter &p, const QPainterPath &path, const Ink::Stroke &stroke,
                const QRectF &box, const Ink::Context &ink, double scale,
                const Doc::Publication *publication = nullptr);

/** The outline of a line ending: an arrowhead, a diamond, a quill. Drawn at
 *  @a at, pointing along @a angle (degrees, screen coordinates), sized from
 *  @a width — the line's own width, so an ending grows with its line as it
 *  does in every drawing application. */
QPainterPath endingPath(Ink::Ending ending, const QPointF &at, double angle, double width);
/** How far along the line the ending reaches, so the line itself can be
 *  shortened and not poke through a hollow arrowhead. */
double endingInset(Ink::Ending ending, double width);
/** True for the endings drawn as an outline rather than filled. */
bool isHollowEnding(Ink::Ending ending);

/** The alpha a transparency gives each pixel of @a size over @a box: 0 is
 *  clear, 255 opaque. `QImage::Format_Grayscale8`, and a null image when the
 *  transparency is uniform — the caller then uses `opacity()` and composites
 *  nothing. */
QImage transparencyMask(const Ink::Transparency &transparency, const QSize &size,
                        const QRectF &box, const Doc::Publication *publication = nullptr);

/** Qt's composition mode for @a blend.
 *
 *  Six of the eleven are Qt's own. The four non-separable ones — hue,
 *  saturation, colour and luminosity — need to read what is underneath, which
 *  a QPainter cannot do and a printer driver certainly cannot; they are
 *  stored, they survive a save, and `P8`'s PDF export can write them natively
 *  because PDF has them. On screen they draw as Normal rather than as a
 *  guess. */
QPainter::CompositionMode compositionFor(Ink::BlendMode blend);
/** True when @a blend is one of the four Qt cannot do. */
bool isNonSeparable(Ink::BlendMode blend);

/** Draw the photo border @a border round @a box.
 *
 *  @a behind selects the half of the work: called once before the object with
 *  `behind` true and once after with it false, so a border with
 *  `behindContents` set has its inner half under the object's contents and its
 *  outer half over them (`X5` p. 197). */
void paintBorder(QPainter &p, const Ink::Border &border, const QRectF &box, double scale,
                 const Ink::Context &ink, bool behind,
                 const Doc::Publication *publication = nullptr);

/** The rectangle @a border occupies round @a box — what the renderer has to
 *  include in the area it draws. */
QRectF borderBounds(const Ink::Border &border, const QRectF &box, double scale);

// --- the image operations the effects are built from -----------------------

/** Blur @a image by @a radius pixels, in place. Three box blurs, which is a
 *  close enough Gaussian for ink and an order of magnitude cheaper than the
 *  real thing. Works on `ARGB32_Premultiplied` and on `Grayscale8`. */
void blur(QImage &image, double radius);

/** @a image's alpha channel as a greyscale image — the object's coverage,
 *  which every effect in Filters.cpp is a function of. */
QImage alphaOf(const QImage &image);

/** The distance from each pixel to the nearest pixel outside the shape, in
 *  pixels, for the alpha mask @a mask. Zero outside the shape. A two-pass
 *  chamfer transform: not Euclidean to the last decimal, but exact enough for
 *  a bevel and linear in the number of pixels. */
QVector<float> distanceInside(const QImage &mask);
/** The same, outwards: the distance from each pixel to the nearest pixel
 *  inside the shape. */
QVector<float> distanceOutside(const QImage &mask);

/** @a mask tinted with @a colour at @a opacity, as a premultiplied layer
 *  ready to draw. */
QImage tint(const QImage &mask, const QColor &colour, double opacity);

/** The bitmap named @a key, at @a size: the texture library's, one of the
 *  user's own pictures through @a publication, or a file. Null when there is
 *  nothing of that name, which the caller draws as no fill rather than as
 *  black. */
QImage bitmapFor(const QString &key, const QSize &size,
                 const Doc::Publication *publication = nullptr);

} // namespace Paint

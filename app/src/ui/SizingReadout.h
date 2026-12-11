#pragma once

#include "../doc/Units.h"

#include <QRectF>
#include <QString>

class QFont;
class QPainter;
class QWidget;

// The sizing readout (JAN-369, JAN-415) — what a box being dragged says about
// itself: how big it is while it is being sized, where it is while it is only
// being moved.
//
// Serif, DrawPlus X8 user guide p. 18: "Ruler units used by DrawPlus determine
// the units displayed on the rulers and the reported units shown when
// positioning and scaling objects (either around the object or on the
// Hintline)." So the unit is the ruler's, the moment is the gesture, and
// "around the object" is the placement. Jan supplied the half the guide leaves
// out: the vertical length down the right edge, the horizontal along the
// bottom, in a small font.
//
// "Positioning *and* scaling" is two readouts on one widget, not two widgets.
// `drawSize()` is the scaling half and `drawPosition()` the positioning half
// (JAN-415); they share every pixel of the drawing, and a gesture is one or the
// other, never both — a move changes no length and a resize is not where the
// object is going.
//
// This is the native application's copy of the behaviour the `just a...`
// collection's `tools/check-readout.py` holds as a stamped Python kit
// (JAN-355). The two cannot share code — one is PySide6 and one is C++ — so
// what is shared is the *wording*, and `readoutLength()` below is a
// line-for-line port of the kit's `readout_length()` for that reason: two
// applications that both call themselves "just a... PAGEdesigner" must not say
// "160 px" and "160.0 px".
//
// Two things about how it is drawn.
//
// It is drawn in the viewport's own pixels, so the caller passes the box
// already converted with `CanvasView::toViewport()`. A label that scaled with
// the zoom would be a smear at 5% and would cover the page at 3200%.
//
// And the caller passes the two lengths already converted out of points. The
// publication owns the unit and the publication scale (`Doc::Publication::unit`
// and `::scale`), so the arithmetic belongs to the canvas and only the wording
// belongs here.
namespace SizingReadout {

/** Points below the host widget's own font. "Small font" is Jan's word for it,
 *  and a fixed 7pt would stop being small on the day the desktop font
 *  changes. */
constexpr double kPointDrop = 2.0;
/** Below this it stops being legible rather than small. */
constexpr double kPointMin = 7.0;
/** Breathing room inside the chip, and between the chip and the box edge. */
constexpr double kPad = 3.0;
constexpr double kGap = 2.0;
/** A box smaller than this in both directions is a click, not a drag, and a
 *  click should not flash "0 x 0" at you. */
constexpr double kMinPx = 3.0;

/** One length, worded the way the collection's kit words it: whole pixels, and
 *  one decimal for a real-world unit, where tenths are the smallest step
 *  anyone drags to on purpose.
 *
 *  Note that this is deliberately *not* `Units::format()`. That is the wording
 *  of a field a measurement is typed into — two decimals for millimetres,
 *  three for centimetres, and "11p3" for picas — and it is right there and
 *  wrong here: these two labels are read out of the corner of an eye while a
 *  mouse button is held. Picas, which the Python collection has no equivalent
 *  of, take the same one decimal as every other real-world unit rather than a
 *  second dialect of their own. */
QString readoutLength(double value, Units::Unit unit);

/** @a host's own font, two points down and never under seven. */
QFont readoutFont(const QWidget *host);

/** The two lengths of a live sizing box, on its right and bottom edges.
 *
 *  @a box is the box in @a host's pixels; @a across and @a down are its width
 *  and height already in @a unit. Call it from the canvas's paintEvent while a
 *  gesture is in flight and not otherwise — the readout going away when the
 *  drag ends is part of what Jan described. Draws nothing, and leaves @a along
 *  and @a beside untouched, for a click-sized box.
 *
 *  @a along and @a beside, when given, receive the two labels as they were
 *  drawn. The gesture test reads them back; nothing in the window does. */
void drawSize(QPainter &p, const QWidget *host, const QRectF &box, double across, double down,
              Units::Unit unit, QString *along = nullptr, QString *beside = nullptr);

/** The position of a live *moving* box, on the same two edges: X along the
 *  bottom, Y down the right (JAN-415).
 *
 *  Same two edges, same font, same chip, same lifecycle as `drawSize()` — each
 *  edge keeps the axis it already reports when the box is being sized, so
 *  switching gesture does not switch the axes under the user.
 *
 *  @a box is the box in @a host's pixels; @a x and @a y are its **top-left
 *  corner** in @a unit, already converted, with the origin the canvas's own
 *  rulers use. Which corner is a decision and not an accident: see "Which point
 *  X and Y report" in `tst_readout.cpp`, which asserts it against every other
 *  candidate. */
void drawPosition(QPainter &p, const QWidget *host, const QRectF &box, double x, double y,
                  Units::Unit unit, QString *along = nullptr, QString *beside = nullptr);

} // namespace SizingReadout

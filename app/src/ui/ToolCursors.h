#pragma once

#include <QCursor>
#include <QPainterPath>
#include <QPoint>
#include <QString>

// The canvas's own cursors, one per tool (JAN-1035).
//
// Before this every tool but the Pointer and the Hand wore the same plain
// crosshair, so nothing on the page said which tool was in the hand. Each one
// here is drawn rather than shipped as artwork: a mark that says exactly where
// the click lands — a crosshair, an I-beam, a magnifying glass — and beside it,
// on a white tile, the tool's own icon from the Tools rail, so the cursor and
// the button that chose it are the same picture. The Fill tool's icon is the
// paint bucket, so the Fill tool's cursor is the paint bucket.
//
// They are painted at the screen's device pixel ratio with the hot spot given
// in logical pixels, which is what QCursor wants on X11 and on Wayland alike.
namespace ToolCursors {

/** The cursor for @a name: a canvas tool id ("fill", "pen", "frame-text"…),
 *  "zoom-in", "zoom-out" or "eyedropper". A name with no icon of its own gets
 *  the plain drawn crosshair, never a missing cursor. */
QCursor cursor(const QString &name);

/** The Rotate tool's arch (JAN-1035), the picture of every turn Jan meets —
 *  the "rotate-handle" cursor over the turn knob and the knob itself
 *  (JAN-1150): the top half of a circle of @a radius round @a centre, its
 *  left end pointing to 7 o'clock and its right end to 4 o'clock.
 *
 *  @a arc is the half circle, to be stroked; @a heads the two arrowheads, to
 *  be filled. Both are `tool-rotate.svg`'s own shapes, scaled from its 16-unit
 *  grid, so the rail, the cursor and the knob cannot drift apart. */
void turnArch(const QPointF &centre, qreal radius, QPainterPath *arc, QPainterPath *heads);

/** Where @a name's click lands, in logical pixels from the cursor's top left. */
QPoint hotSpot(const QString &name);

/** The logical side of every cursor here. */
constexpr int kSize = 32;

} // namespace ToolCursors

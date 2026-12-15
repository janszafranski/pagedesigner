#pragma once

#include "PathText.h"
#include "TextLayout.h"

#include <QPainterPath>

// The outline of the letters themselves — what Convert to Curves needs when
// the thing being converted is text (UI spec §9.9 control 12 and §9.11, and
// `X5` p. 117).
//
// Everything else that converts already *has* an outline: a Smart Shape, an
// ellipse or the result of a boolean operation hands one over from
// `PageObject::localPath()`, and `Curve::fromPath()` reads it back into nodes.
// Text has no outline at all. It has a story, and what is on the page is the
// font's answer to it, so this is the one conversion that has to make an
// outline rather than find one: ask the font for each laid-out glyph's own
// path and put it where the flow put the word.
//
// What comes back is a plain QPainterPath in the coordinates the lines are
// already in, so the caller decides what it is for —
// `Publication::convertTextToCurves()` makes one `Doc::Curve` of it. Keeping
// it a path rather than a curve is what lets the PDF writer's outline-the-text
// option use the same glyphs later without going through the node model and
// back.
namespace Text {

/** The outline of @a line's glyphs — its items and its list marker — in the
 *  page coordinates the line itself is in.
 *
 *  Spaces, tabs and the room an inline object takes up contribute nothing:
 *  they are gaps rather than ink. Neither do the underline and the
 *  strikethrough, which the renderer strokes in seven styles a glyph outline
 *  has no way to hold; a converted underlined word comes out as the letters,
 *  which is what PagePlus does with it too. */
QPainterPath glyphOutline(const Line &line);

/** Every line @a result put in frame @a frameId, outlined into one path. An
 *  empty @a frameId takes the whole flow across every frame of the chain. */
QPainterPath glyphOutline(const Result &result, const QString &frameId = {});

/** Text set along a path, outlined: each glyph turned to the tangent
 *  `layoutOnPath()` placed it on. */
QPainterPath glyphOutline(const PathLayout &laid);

} // namespace Text

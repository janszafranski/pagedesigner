#pragma once

#include "TextFormat.h"

#include <QPainterPath>
#include <QString>
#include <QTransform>
#include <QVector>

// Text on a path (parity E, "Text on a path, with intelligent text fitting";
// `X5` p. 114, UI spec §9.10).
//
// Three of the Tools rail's artistic-text tools draw a path and set text
// along it, and a plain artistic-text object can have a path applied to it
// afterwards and taken off again with the text kept. So the path is a
// property of the object, named by one of the kinds below, and this module
// turns a kind plus a box into a QPainterPath and then lays characters along
// it.
namespace Text {

/** The paths the Path Text control offers (UI spec §9.10 row 19, and `X5`
 *  p. 115's own list). */
enum class PathKind {
    None,
    Straight,
    TopCircle,
    BottomCircle,
    Freehand,
    Curved,
};

QString pathKindToken(PathKind kind);
PathKind pathKindFromToken(const QString &token);
QString pathKindName(PathKind kind);

/** X9's intelligent text fitting (UI spec §9.10 row 18). */
enum class PathFit {
    /** The text sits at its own size and stops where it stops. */
    None,
    /** The spacing is opened up or closed so the text ends at the path's end. */
    StretchToPath,
    /** The point size is scaled so the text ends at the path's end. */
    FitToPath,
};

QString pathFitToken(PathFit fit);
PathFit pathFitFromToken(const QString &token);

/** The path @a kind describes inside @a box, in the object's own coordinates.
 *  `Freehand` and `Curved` are the two a person draws, so they come with
 *  their own points; the rest are derived from the box alone. */
QPainterPath pathFor(PathKind kind, const QRectF &box, const QVector<QPointF> &points = {});

/** One character placed on the path. */
struct PlacedGlyph
{
    QString text;
    ResolvedChar format;
    /** Where the glyph's baseline origin goes, and how far round the path's
     *  tangent it is turned. */
    QPointF position;
    double angle = 0; // degrees, clockwise
    double advance = 0;
};

struct PathLayout
{
    QVector<PlacedGlyph> glyphs;
    /** The path's own length, and how much of it the text used. */
    double pathLength = 0;
    double usedLength = 0;
    /** What StretchToPath settled on, as extra points between characters, and
     *  what FitToPath settled on, as a size multiplier. Reported so the
     *  context toolbar can show what fitting did. */
    double extraSpacing = 0;
    double scale = 1.0;
    bool overflows = false;
};

/** Lay @a text along @a path. @a widths is the advance of each character of
 *  @a text, measured by the caller — this module does the geometry and knows
 *  nothing about fonts, which keeps it testable without a font database.
 *  @a formats is one entry per character. */
PathLayout layoutOnPath(const QPainterPath &path, const QString &text,
                        const QVector<double> &widths, const QVector<ResolvedChar> &formats,
                        Align align, PathFit fit);

} // namespace Text

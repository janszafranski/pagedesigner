#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

// Snapping (parity D, "Dot grid; snap to grid, guides, margins and objects",
// and parity I's "snapping tolerance").
//
// `X9` p. 10 and the UI specification §13.3 describe one master toggle over
// five independent targets — grid, guides, margins, objects and dynamic
// guides — with a tolerance measured in **screen pixels** rather than document
// units, so the feel of it does not change with zoom. The caller converts that
// tolerance into points before calling in; everything here is in points.
//
// This is deliberately a pure function over a list of candidate lines rather
// than something that reads the publication: the canvas knows what is on
// screen and what the user has switched on, and this knows the arithmetic.
namespace Doc {
namespace Snap {

/** Which kind of thing a candidate line came from. It decides what colour the
 *  canvas draws the feedback in, and nothing else. */
enum class Source {
    Grid,
    Guide,
    Margin,
    RowColumn,
    Object,
    Dynamic,
    Page,
};

struct Line
{
    double at = 0;
    Source source = Source::Guide;
    /** For a dynamic guide: how far along the line the feedback is drawn, so
     *  the canvas can show the alignment rather than a line across the world.
     *  Empty for the rest. */
    double from = 0;
    double to = 0;
    bool hasExtent = false;
};

/** What the caller asked to be snapped: a moving rectangle, which contributes
 *  its two edges and its centre on each axis. A single point — a guide being
 *  dragged — is a rectangle of no size. */
struct Request
{
    QRectF rect;
    /** Candidate lines on each axis. */
    QVector<Line> vertical;   //!< lines at an x position
    QVector<Line> horizontal; //!< lines at a y position
    /** The furthest, in points, a snap may move something. */
    double tolerance = 0;
    /** Snap the rectangle's centre as well as its edges. */
    bool snapCentres = true;
};

struct Outcome
{
    /** What to add to the rectangle's position. Zero on each axis that did not
     *  snap. */
    QPointF delta;
    bool snappedX = false;
    bool snappedY = false;
    /** The line that won on each axis, for the feedback the canvas draws. */
    Line lineX;
    Line lineY;
};

/** Snap @a request and say by how much. The nearest candidate within the
 *  tolerance wins on each axis independently, and a tie goes to the earlier
 *  line — so the caller's order is its priority order, which is how "a guide
 *  beats the grid" is expressed. */
Outcome snap(const Request &request);

/** The grid lines of a dot grid of @a spacing that fall within @a range, as
 *  candidate lines. @a range is [from, to] in points. */
QVector<Line> gridLines(double spacing, double from, double to);

} // namespace Snap
} // namespace Doc

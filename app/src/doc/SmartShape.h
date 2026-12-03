#pragma once

#include <QPainterPath>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVector>

// Smart Shapes — PagePlus's QuickShapes, renamed in docs/CLEAN-ROOM.md.
//
// A Smart Shape is a shape that stays editable as a shape: a rectangle with a
// corner radius is still a rectangle, and the radius is a number you can go
// back and change rather than a set of nodes you have to redraw (`X5` p. 202).
// Each shape has up to two **parameters**, and each parameter has a slider
// handle on the canvas as well as a slider on the context toolbar (UI spec
// §9.24).
//
// The 24 members are the Tools rail's list (UI spec §7, decision §16.6), and
// `tools/specgen` fails the build if the two ever disagree.
//
// Parameters are always 0…1. That is what lets one slider control, one handle
// and one JSON field serve all 24 shapes, and it is why each parameter carries
// the two points its handle slides between rather than a range in points: the
// meaning of the number belongs to the shape, and the number itself is
// uniform.
namespace Doc {
namespace Shapes {

struct Parameter
{
    QString label;
    double value = 0.5;
    /** Where the handle sits at 0 and at 1, as a fraction of the shape's box.
     *  The canvas draws the handle at the interpolated point and turns a drag
     *  back into a parameter by projecting onto the line between them. */
    QPointF from;
    QPointF to;
};

struct Definition
{
    QString id;
    QString name;
    QVector<Parameter> parameters;
};

/** Every Smart Shape, in the Tools rail's order. */
const QVector<Definition> &all();
const Definition *find(const QString &id);
/** The parameter values a freshly drawn @a id starts with. */
QVector<double> defaults(const QString &id);
/** @a id's outline in a box of @a size with its top left at the origin.
 *  Missing or short @a parameters fall back to the defaults, so an object from
 *  a file that predates a parameter still draws. */
QPainterPath path(const QString &id, const QSizeF &size, const QVector<double> &parameters);
/** Where parameter @a index's on-canvas handle sits, in the shape's own
 *  coordinates. Returns false when the shape has no such parameter. */
bool handle(const QString &id, const QSizeF &size, const QVector<double> &parameters, int index,
            QPointF *at);
/** The parameter value a handle dragged to @a point asks for, clamped to
 *  0…1. */
bool parameterAt(const QString &id, const QSizeF &size, int index, const QPointF &point,
                 double *value);
/** How many parameters @a id has — 0, 1 or 2. */
int parameterCount(const QString &id);

} // namespace Shapes
} // namespace Doc

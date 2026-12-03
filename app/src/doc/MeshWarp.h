#pragma once

#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// Mesh warp: perspective, slant and bulge envelopes (`X5` p. 93, parity I).
//
// A warp is a grid of control points over the object's box. The object is
// drawn by mapping each of its points from where it would be, in an
// undistorted box, to where the grid says it goes — so the warp is a property
// of the object and never destroys it. Switch the warp off and the object is
// exactly what it was, which is the whole reason it is an envelope rather than
// an edit.
//
// The grid is `columns` × `rows` **cells**, so a 2 × 2 mesh has nine control
// points: four corners, four edge midpoints and a centre. That matters because
// every preset in the gallery has to be expressible at the smallest mesh the
// context toolbar offers.
namespace Doc {

struct Mesh
{
    /** Cells across and down. Zero means the object has no warp. */
    int columns = 0;
    int rows = 0;
    /** (rows + 1) × (columns + 1) control points, row by row, in the object's
     *  own coordinates with the box's top left at the origin. */
    QVector<QPointF> points;
    /** The toggle the context toolbar calls Enable Warp. An object keeps its
     *  mesh while the warp is off, so switching it back on does not mean
     *  setting it up again. */
    bool enabled = true;
    /** Whether the warp reaches a gradient or bitmap fill and a picture's
     *  pixels, or only the outline. */
    bool warpFills = true;
    /** Smooth interpolates between control points with a curve; sharp is
     *  straight-sided, which is what a perspective envelope wants. */
    bool smooth = true;
    /** Which gallery entry the mesh came from, so the toolbar can show it.
     *  Becomes "custom" as soon as a node is dragged. */
    QString preset;

    bool isSet() const;
    /** Set *and* switched on — what drawing has to ask. */
    bool isOn() const { return enabled && isSet(); }
    int pointCount() const { return (rows + 1) * (columns + 1); }
    QPointF point(int row, int column) const;
    void setPoint(int row, int column, const QPointF &at);
    /** Which control point is within @a tolerance of @a point, or -1. */
    int nodeAt(const QPointF &point, double tolerance) const;

    /** The undistorted position of control point @a index in a box of
     *  @a size — where the grid would be with no warp. */
    QPointF restPosition(int index, const QSizeF &size) const;

    /** A regular, unwarped mesh over @a size. */
    static Mesh regular(const QSizeF &size, int columns, int rows);
    /** One of the gallery's envelopes over @a size. An unknown name gives a
     *  regular mesh, which is "Custom". */
    static Mesh forPreset(const QString &preset, const QSizeF &size, int columns, int rows);
    /** The gallery, in the order UI spec §9.29 lists it. */
    static QStringList presets();
    static QString presetName(const QString &preset);

    QJsonObject toJson() const;
    static Mesh fromJson(const QJsonObject &o);
};

/** Where @a point, in an undistorted box of @a size, lands under @a mesh. */
QPointF warpPoint(const Mesh &mesh, const QSizeF &size, const QPointF &point);

/** @a path warped. Curves are flattened first and sampled finely enough that
 *  the warp's own curvature shows — a warped circle has to look warped, not
 *  like a polygon. */
QPainterPath warpPath(const Mesh &mesh, const QSizeF &size, const QPainterPath &path);

} // namespace Doc

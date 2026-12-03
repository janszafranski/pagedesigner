#pragma once

#include <QString>
#include <QStringList>

// The measurement units a publication can be stated in (parity A: "Measurement
// units and publication scale, per publication").
//
// Everything inside the application is in **points** — 1/72 inch, the unit
// PostScript, PDF and Qt's own QPageLayout all count in. A unit is a lens the
// user reads and types through; it is never what is stored. That is the only
// way a publication can change units without any geometry moving.
namespace Units {

enum class Unit {
    Millimetres,
    Points,
    Inches,
    Picas,
    Pixels,
};

/** How many points one of @a unit is. Pixels are 96 dpi — the CSS reference
 *  pixel, and what the Python PAGEdesigner's files are written in. */
double toPoints(Unit unit);

/** @a points expressed in @a unit. */
double fromPoints(double points, Unit unit);

/** @a value, read as @a unit, in points. */
double pointsFrom(double value, Unit unit);

/** The suffix shown after a number: "mm", "pt", "in", "p", "px". */
QString suffix(Unit unit);

/** The unit's name for a menu or a drop-down: "Millimetres". */
QString name(Unit unit);

/** The short token used in the file format and in QSettings: "mm". */
QString token(Unit unit);

/** The unit @a token names, or Millimetres if it names none. */
Unit fromToken(const QString &token, bool *ok = nullptr);

/** Every unit, in the order the Units drop-down lists them. */
QList<Unit> all();

/** How many decimals a field in @a unit shows — mm two, points one, inches
 *  three, because that is the precision each is read at in practice. */
int decimals(Unit unit);

/** @a points as a string a person reads: "142.00 mm". Picas come out as
 *  "11p3" — eleven picas and three points — which is how they are written. */
QString format(double points, Unit unit, bool withSuffix = true);

/** Parse a typed measurement. Accepts a bare number in @a unit, a number with
 *  any unit's suffix ("12mm", "1in", "3p6"), and a leading sign. Returns
 *  points. @a ok is false and the result 0 when nothing could be read. */
double parse(const QString &text, Unit unit, bool *ok = nullptr);

} // namespace Units

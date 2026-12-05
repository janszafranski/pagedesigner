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
    Centimetres,
    Points,
    Inches,
    Picas,
    Pixels,
};

/** How many points one of @a unit is. Pixels are 96 dpi — the CSS reference
 *  pixel, and what the Python PAGEdesigner's files are written in. */
double toPoints(Unit unit);

// --- the scale ------------------------------------------------------------
// The **publication scale** (parity A) is a second lens in front of the unit:
// at 1:50 a 10mm line on the paper is a 500mm wall, and the measurement a
// person reads and types is the wall's. `scale` is the publication's own —
// 1.0 is full size, 0.02 is 1:50 — and it is a *display* factor: nothing in
// the document moves when it changes, exactly as with the unit.
//
// Every function below takes it as a trailing argument that defaults to full
// size, so a caller that has no publication in hand (the imposition
// arithmetic, a page-size table) keeps reading true paper measurements, which
// is what it wants. The call sites that pass it are the ones a person reads
// and types drawing measurements through: the rulers, the status bar's cursor
// and selection readouts, the Transform panel, §9.2's geometry fields and the
// tool feedback.

/** @a points expressed in @a unit, at @a scale. */
double fromPoints(double points, Unit unit, double scale = 1.0);

/** @a value, read as @a unit at @a scale, in points. */
double pointsFrom(double value, Unit unit, double scale = 1.0);

/** The suffix shown after a number: "mm", "cm", "pt", "in", "p", "px". */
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
 *  three, because that is the precision each is read at in practice.
 *  Centimetres get three, which is millimetres' own hundredth of a millimetre:
 *  a field that reads in cm can then state any measurement a field reading in
 *  mm can, so switching unit never rounds the geometry a person commits. */
int decimals(Unit unit);

/** @a points as a string a person reads: "142.00 mm". Picas come out as
 *  "11p3" — eleven picas and three points — which is how they are written. */
QString format(double points, Unit unit, bool withSuffix = true, double scale = 1.0);

/** Parse a typed measurement. Accepts a bare number in @a unit, a number with
 *  any unit's suffix ("12mm", "1in", "3p6"), and a leading sign. Returns
 *  points. @a ok is false and the result 0 when nothing could be read. */
double parse(const QString &text, Unit unit, bool *ok = nullptr, double scale = 1.0);

/** A scale as a ratio a person reads: "1:50", "2:1", "1:1". */
QString scaleText(double scale);
/** A typed ratio — "1:50", "1/50", "50", "2:1", "1:1" — as a factor. A bare
 *  number greater than 1 is read as a *reduction*, because "50" written in a
 *  scale box means 1:50 and nobody means a fifty-fold enlargement. @a ok is
 *  false and the result 1.0 for something unreadable. */
double parseScale(const QString &text, bool *ok = nullptr);
/** The scales the Publication Setup dialog offers, in its order. The list is
 *  the draughtsman's: halves, fifths and tenths, and the two enlargements a
 *  jewellery or a circuit drawing wants. */
QList<double> commonScales();

} // namespace Units

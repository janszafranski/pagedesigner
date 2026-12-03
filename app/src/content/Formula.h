#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

// The spreadsheet in the table: cell references, the expression grammar and
// the functions (`X9` p. 68, "with built-in spreadsheet capabilities"; UI spec
// §9.13's Insert Function and Recalculate).
//
// It is a **pure function of a lookup**, deliberately: `evaluate()` is handed
// a callable that answers "what is in R12C3" and knows nothing about tables,
// publications or chart data. Three callers want it — a table cell, the Chart
// Data panel's sheet, and the tests — and a parser that reached into a Table
// would have to be copied for the other two.
//
// Why not a QScriptEngine or a JavaScript host: because `=SUM(A1:A4)` is not
// JavaScript, and because a formula a person types has to fail politely. Every
// error here comes out as a value whose `error` is set and whose text is what
// the cell shows, so a mistyped formula shows `#NAME?` in the cell rather than
// taking the page down.
namespace Formula {

/** A cell address: row and column counted from zero, so `A1` is `{0, 0}`. */
struct Ref
{
    int row = 0;
    int column = 0;
    /** An absolute reference — `$A$1`. Kept because the file has to carry it:
     *  a formula copied to another cell shifts the relative parts and leaves
     *  the absolute ones alone. */
    bool absoluteRow = false;
    bool absoluteColumn = false;

    bool operator==(const Ref &o) const { return row == o.row && column == o.column; }
};

/** A rectangular range, inclusive at both ends. A single cell is a range of
 *  one, which is what lets `SUM(A1)` and `SUM(A1:A9)` be one code path. */
struct Area
{
    Ref from;
    Ref to;

    int rows() const { return to.row - from.row + 1; }
    int columns() const { return to.column - from.column + 1; }
    bool isSingle() const { return from == to; }
    /** The two corners sorted, so `D4:A1` means what it says. */
    Area normalised() const;
};

/** The letters a column is written with: 0 is `A`, 26 is `AA`. */
QString columnName(int column);
/** The column a name means, or -1. Case-insensitive, so `a1` parses. */
int columnFromName(const QString &name);
/** `A1`, `$C$7`. Returns false when @a text is not a reference. */
bool parseRef(const QString &text, Ref *ref);
QString refToString(const Ref &ref);
/** `A1:D12`, or a single `A1`. Returns false when @a text is not a range. */
bool parseArea(const QString &text, Area *area);
QString areaToString(const Area &area);

/** A value: a number, a string, or an error. The three states a cell can be
 *  in, and the only three.
 *
 *  Text and numbers are not the same thing here even though a cell holds
 *  characters either way: `SUM` over a column of prices has to skip the column
 *  heading rather than read it as zero, and `A1 & " each"` has to concatenate
 *  rather than add. The distinction is made once, where the cell's own
 *  contents are read. */
struct Value
{
    enum class Kind { Empty, Number, Text, Error };

    Kind kind = Kind::Empty;
    double number = 0;
    QString text;
    /** For an error, the sentence that says what went wrong. `text` is the
     *  short code the cell prints; this is what the hint bar shows, and
     *  keeping them apart is why a cell can be narrow and the explanation
     *  can be a sentence. */
    QString detail;

    bool isNumber() const { return kind == Kind::Number; }
    bool isError() const { return kind == Kind::Error; }
    bool isEmpty() const { return kind == Kind::Empty; }
    /** The number this value counts as in arithmetic: itself, a parsed number
     *  for text that looks like one, or 0. */
    double toNumber(bool *ok = nullptr) const;
    /** What a cell showing this value prints. */
    QString toText() const;

    static Value empty() { return {}; }
    static Value fromNumber(double n);
    static Value fromText(const QString &text);
    /** An error. @a code is the short form a cell shows — `#DIV/0!`, `#NAME?`,
     *  `#REF!`, `#VALUE!`, `#CYCLE!` — and @a detail the sentence the status
     *  bar can show. */
    static Value error(const QString &code, const QString &detail = {});
};

/** What a formula reads a cell with. Returning `Value::empty()` for a cell
 *  outside the grid is correct and expected: `SUM(A1:A999)` over a four-row
 *  table is not an error. */
using Lookup = std::function<Value(const Ref &ref)>;

/** The functions §9.13's Insert Function split button offers, in its order,
 *  followed by the rest. Each name is what a person types. */
QStringList functionNames();
/** One line saying what @a name does and what arguments it takes — the
 *  Insert Function dialog's description, and the menu item's tooltip. */
QString functionHelp(const QString &name);
bool isFunction(const QString &name);

/** Evaluate @a formula, with or without its leading `=`.
 *
 *  @a lookup reads the cells the formula names. A formula that reads a cell
 *  which is itself a formula is the caller's problem to order — Table does it
 *  by evaluating in dependency order and reporting `#CYCLE!` for a loop, which
 *  it can do because `references()` says what a formula depends on without
 *  evaluating it. */
Value evaluate(const QString &formula, const Lookup &lookup);

/** Every cell @a formula reads, ranges expanded. What the recalculation order
 *  and the cycle check are built from. */
QVector<Ref> references(const QString &formula);

/** Shift every relative reference in @a formula by @a rows and @a columns —
 *  what filling a formula down a column means, and what inserting a row above
 *  one has to do to the formulas below it. */
QString shiftReferences(const QString &formula, int rows, int columns);

} // namespace Formula

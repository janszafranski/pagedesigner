#pragma once

#include "Formula.h"
#include "../colour/Fill.h"
#include "../text/Story.h"
#include "../text/TextStyles.h"

#include <QJsonObject>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// The table: rows, columns, cells, the spreadsheet in them and the AutoFormats
// over them (`X9` p. 68; UI spec §9.13, §14.4 and §14.10).
//
// Three decisions shape this file.
//
// **A cell holds paragraphs, not a string.** `X9` p. 74 says a calendar is
// "created as a scalable text-based table so you can edit text using the
// standard text tools", and p. 94 says "text frames and table cells can have a
// background fill independent of the characters they contain". A cell whose
// contents were a `QString` could do neither. So a cell holds
// `Text::Paragraph`s — the same type a story holds — and the same
// `Text::layout()` lays a cell out as lays a frame out. There is one text
// engine in this application and the table uses it.
//
// **The table's own row heights and column widths are the truth, and the
// object's box follows them.** A table that stored a box and divided it would
// lose a hand-set column width every time the object was nudged; this way
// `Doc::PageObject::box` is set from `Table::size()` whenever the table
// changes, and resizing the object scales the table through `scaleTo()`.
//
// **A merge is a span on the anchor cell, and the covered cells stay in the
// grid.** `A1` spanning two columns leaves `B1` in place with
// `rowSpan == colSpan == 0`, so the grid is always rectangular, `cell(r, c)`
// always answers, and splitting the merge is one assignment rather than an
// insertion. Every surface that walks a table skips covered cells.
namespace Content {

/** How a cell presents what is in it — §9.13's Cell Format drop-down. */
enum class CellFormat {
    /** A number if it reads as one, text otherwise. What an unformatted cell
     *  does, and what makes a table someone has typed into add up. */
    General,
    Number,
    Currency,
    Percentage,
    Date,
    Time,
    /** Never read as a number, so a part code of "0012" keeps its zeros. */
    Text,
};

QString cellFormatToken(CellFormat format);
CellFormat cellFormatFromToken(const QString &token, bool *ok = nullptr);
QString cellFormatName(CellFormat format);

/** Where a cell's text sits in a cell taller than it is. */
enum class VerticalAlign {
    Top,
    Middle,
    Bottom,
};

QString verticalAlignToken(VerticalAlign value);
VerticalAlign verticalAlignFromToken(const QString &token);

/** Which edges §9.13's Cell Border split applies to. */
enum class BorderEdges {
    All,
    Outer,
    Inner,
    Top,
    Bottom,
    Left,
    Right,
    None,
};

QString borderEdgesToken(BorderEdges edges);
BorderEdges borderEdgesFromToken(const QString &token);
QString borderEdgesName(BorderEdges edges);

struct Cell
{
    /** The cell's text. Empty means an empty cell, which is not the same as a
     *  cell holding one empty paragraph — the second is what you get after
     *  clicking into a cell and out again, and it still prints nothing. */
    QVector<Text::Paragraph> paragraphs;
    /** A formula, with its leading `=` — `=SUM(B2:B9)`. When set, the cell's
     *  text is the formula's result and `paragraphs` holds what was typed
     *  before it, which is what makes clearing a formula put the number back
     *  rather than emptying the cell. */
    QString formula;
    CellFormat format = CellFormat::General;
    int decimals = 2;
    /** The currency symbol for CellFormat::Currency; empty takes the
     *  locale's. */
    QString currency;
    VerticalAlign verticalAlign = VerticalAlign::Top;

    Ink::Fill fill;
    Ink::Stroke borderTop;
    Ink::Stroke borderBottom;
    Ink::Stroke borderLeft;
    Ink::Stroke borderRight;

    /** Air between the cell's edge and its text, in points. */
    double marginLeft = 3.0;
    double marginRight = 3.0;
    double marginTop = 2.0;
    double marginBottom = 2.0;

    /** How many rows and columns this cell covers. Both 1 for an ordinary
     *  cell; both 0 for a cell a merge has swallowed. */
    int rowSpan = 1;
    int columnSpan = 1;

    bool isCovered() const { return rowSpan == 0 && columnSpan == 0; }
    bool isMerged() const { return rowSpan > 1 || columnSpan > 1; }
    bool isEmpty() const;

    /** The cell's text as characters, paragraphs joined with newlines. */
    QString text() const;
    /** Replace the text, one paragraph per line, keeping the formatting of the
     *  first run so that typing into a formatted cell keeps its formatting. */
    void setText(const QString &text);
    /** The cell's text as a one-paragraph story, so `Text::layout()` can lay
     *  it out. The id is the caller's. */
    Text::Story story(const QString &id = {}) const;

    /** Every border set at once — what the AutoFormats and §9.13's Cell Border
     *  split do. */
    void setBorder(BorderEdges edges, const Ink::Stroke &stroke);

    QJsonObject toJson() const;
    static Cell fromJson(const QJsonObject &o);
};

/** A sort key — §14.10's dialog offers three of them. */
struct SortKey
{
    int column = 0;
    bool ascending = true;
    /** Compare as numbers rather than as characters, so 9 sorts before 10. */
    bool numeric = false;
};

/** How text is cut into cells by Convert Text to Table (`X9` p. 69). */
enum class Delimiter {
    Tab,
    Comma,
    Semicolon,
    /** One cell per paragraph, filling a fixed number of columns — what a list
     *  with no delimiter in it has to become. */
    Paragraph,
};

QString delimiterToken(Delimiter d);
Delimiter delimiterFromToken(const QString &token);
QString delimiterName(Delimiter d);
/** The delimiter @a text most likely uses: the one that appears the same
 *  number of times on every line, tabs first. §9.11's Convert to Table reads
 *  "by detected delimiter". */
Delimiter detectDelimiter(const QString &text);

struct Table
{
    /** Points, top to bottom and left to right. The grid's shape: `rows()` is
     *  `rowHeights.size()` and `columns()` is `columnWidths.size()`, and
     *  `cells` is kept exactly that shape. */
    QVector<double> rowHeights;
    QVector<double> columnWidths;
    /** Row-major, `cells[row][column]`. */
    QVector<QVector<Cell>> cells;
    /** How many rows at the top are headings — what an AutoFormat colours
     *  differently, what a sort leaves in place, and what a chart reads as
     *  series names. */
    int headerRows = 0;
    /** The AutoFormat this table was last given, for the gallery's tick and
     *  for "edit this table to fit a different format" (`X9` p. 68). */
    QString formatName;

    int rows() const { return rowHeights.size(); }
    int columns() const { return columnWidths.size(); }
    bool isEmpty() const { return rows() == 0 || columns() == 0; }

    const Cell &cell(int row, int column) const;
    Cell *mutableCell(int row, int column);
    /** The anchor of the merge covering @a row, @a column — itself when it is
     *  not covered. Every surface that wants "the cell the user clicked"
     *  goes through this. */
    void anchorOf(int row, int column, int *anchorRow, int *anchorColumn) const;

    /** A plain table: @a rows by @a columns, each column @a columnWidth wide
     *  and each row @a rowHeight tall, with a hairline grid. */
    static Table plain(int rows, int columns, double columnWidth = 96.0,
                       double rowHeight = 20.0);

    // --- the grid (§9.13's zone C) -----------------------------------------
    /** Insert @a count rows at @a at, each a copy of the row's formatting at
     *  @a copyFrom (or the row above `at`) with its text left out. Formulas
     *  below the insertion are shifted, which is what makes a total at the
     *  foot of a table still total the right cells. */
    void insertRows(int at, int count = 1, int copyFrom = -1);
    void removeRows(int at, int count = 1);
    void insertColumns(int at, int count = 1, int copyFrom = -1);
    void removeColumns(int at, int count = 1);
    /** Set the grid to exactly @a rows by @a columns, adding and removing at
     *  the end — what §9.13's Rows and Columns spin boxes do. */
    void resize(int rows, int columns);

    /** Merge the rectangle from (@a top, @a left) to (@a bottom, @a right)
     *  into one cell. The anchor keeps its own text and takes every covered
     *  cell's text after it, because merging two cells that both have words in
     *  must not throw one away. Returns false for a rectangle of one cell. */
    bool mergeCells(int top, int left, int bottom, int right);
    /** Undo a merge: give the covered cells back. Returns false when the cell
     *  is not merged. */
    bool splitCell(int row, int column);
    /** Split one cell into @a rows by @a columns by inserting grid lines —
     *  §9.13's Split Cells on a cell that was never merged. The new lines run
     *  the width of the table, which is what a grid means. */
    bool splitCell(int row, int column, int rows, int columns);

    void distributeRowsEvenly(const QVector<int> &rows = {});
    void distributeColumnsEvenly(const QVector<int> &columns = {});
    /** AutoFit to Contents: every column as wide as its widest cell's text
     *  wants, every row as tall as its text needs at that width. @a styles
     *  resolves the text's formatting; a null one measures at the defaults. */
    void autoFitToContents(const Text::StyleSheet *styles = nullptr);
    /** Grow the rows so no cell's text is clipped, leaving the widths alone —
     *  what typing into a cell does. Returns true when anything grew. */
    bool growRowsToFit(const Text::StyleSheet *styles = nullptr);

    // --- geometry ----------------------------------------------------------
    QSizeF size() const;
    double columnLeft(int column) const;
    double rowTop(int row) const;
    /** The cell's rectangle in the table's own coordinates, origin at its top
     *  left, merges included. */
    QRectF cellRect(int row, int column) const;
    /** The cell's text area — its rectangle less its margins. */
    QRectF cellTextRect(int row, int column) const;
    /** The cell at @a point in the table's own coordinates, or false. Returns
     *  the merge's anchor. */
    bool cellAt(const QPointF &point, int *row, int *column) const;
    /** Scale every row and column so the table is exactly @a size — what
     *  dragging an object handle does to a table. */
    void scaleTo(const QSizeF &size);

    // --- the spreadsheet (§9.13's Insert Function and Recalculate) ---------
    /** The value in a cell: its formula's result, or what was typed read
     *  through its cell format. Formulas are evaluated in dependency order and
     *  a loop comes out as `#CYCLE!`. */
    Formula::Value value(int row, int column) const;
    /** What the cell prints: the value through the cell's format. */
    QString displayText(int row, int column) const;
    /** Throw the computed values away, so the next read works them out again.
     *  `F9`, and what every edit to the table does. */
    void invalidate();
    /** Work every formula out now and say how many came out as an error — what
     *  §9.13's Recalculate reports. */
    int recalculate() const;

    /** Sort the rows on up to three keys, leaving `headerRows` in place —
     *  §14.10. Rows that a merge spans are not moved, because a sort that tore
     *  a merge apart would be a corruption rather than a sort; returns false
     *  without touching anything when the sort range holds one. */
    bool sortRows(const QVector<SortKey> &keys);

    /** Every border on every cell, set in one pass. */
    void setBorders(BorderEdges edges, const Ink::Stroke &stroke);

    QJsonObject toJson() const;
    static Table fromJson(const QJsonObject &o);

private:
    /** `cells` made exactly `rows()` by `columns()`. Called by everything that
     *  changes the shape, so no other method has to check. */
    void reshape();
    /** The computed values, dropped whenever the table changes. A cache and
     *  nothing else — everything in it comes from the cells, which is what
     *  lets undo work by snapshotting the document (the same argument as
     *  Publication's text layouts). */
    mutable QVector<Formula::Value> m_values;
    mutable bool m_valid = false;
    void compute() const;
};

// ------------------------------------------------------- the AutoFormats ---

/** A table AutoFormat (`X9` p. 68) — the preset formats and the user's own.
 *
 *  It is a set of colours and rules rather than a stored table, which is what
 *  lets "edit this existing table to fit a different format" work on a table
 *  that is already full of content. */
struct TableFormat
{
    QString name;
    /** A format that ships with the application, and so cannot be deleted. */
    bool builtIn = false;
    /** How many rows at the top it treats as headings. */
    int headerRows = 1;
    bool firstColumnIsHeading = false;

    Ink::Colour headerFill;
    Ink::Colour headerText;
    bool headerBold = true;
    Ink::Colour bodyFill;
    /** The fill of every other body row, for a banded format. Unset is no
     *  banding. */
    Ink::Colour bandFill;
    Ink::Colour bodyText;

    Ink::Colour gridColour;
    double gridWidth = 0.5;
    /** Which lines the format rules. */
    bool insideHorizontal = true;
    bool insideVertical = true;
    Ink::Colour outerColour;
    double outerWidth = 1.0;
    bool outer = true;

    QJsonObject toJson() const;
    static TableFormat fromJson(const QJsonObject &o);
};

/** The formats §14.4's gallery shows before the user has saved any. The first
 *  is `(Default)` — a plain table, which is what `X9` p. 69 step 3 names. */
const QVector<TableFormat> &presetTableFormats();
/** The calendar AutoFormats — §9.15's Calendar Format gallery. Separate
 *  because a calendar's heading row is its day names and its banding runs
 *  down the weekend rather than across alternate rows. */
const QVector<TableFormat> &presetCalendarFormats();
const TableFormat *tableFormat(const QString &name);

/** Paint @a format over @a table: the fills, the text colour, the grid and the
 *  outer border. Leaves the text itself alone. */
void applyTableFormat(Table &table, const TableFormat &format);
/** A format taken from @a table's own first rows — "quickly create custom
 *  formats based on the selected table" (`X9` p. 68). */
TableFormat formatFromTable(const Table &table, const QString &name);

// ------------------------------------------------- text in, text out ------

/** @a text cut into a table. @a columns is used only for Delimiter::Paragraph,
 *  where there is nothing in the text to say where a row ends. @a width is the
 *  table's total width, divided evenly between the columns. */
Table tableFromText(const QString &text, Delimiter delimiter, int columns = 1,
                    double width = 468.0);
/** The reverse — §9.13's Convert Table to Text. */
QString textFromTable(const Table &table, Delimiter delimiter);

} // namespace Content

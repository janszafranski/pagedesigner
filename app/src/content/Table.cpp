#include "Table.h"

#include "../text/TextLayout.h"

#include <QDate>
#include <QHash>
#include <QJsonArray>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QTime>

#include <algorithm>
#include <cmath>

namespace Content {

namespace {

const Cell &emptyCell()
{
    static const Cell cell;
    return cell;
}

/** A cell's text laid out in a box @a width wide, so the table can ask how
 *  much room its contents want. One function, used by AutoFit, by the
 *  row-growing after an edit and by nothing else — the renderer lays cells out
 *  itself with the publication's real options. */
QSizeF measureText(const Cell &cell, double width, const Text::StyleSheet *styles)
{
    const QString text = cell.text();
    if (text.isEmpty())
        return QSizeF(0, 0);
    Text::Story story = cell.story(QStringLiteral("measure"));
    Text::FrameBox box;
    box.id = QStringLiteral("measure");
    // A height of a mile: measuring is asking what the text wants, not
    // whether it fits.
    box.rect = QRectF(0, 0, width > 0 ? width : 100000.0, 100000.0);
    Text::LayoutOptions options;
    options.styles = styles;
    const Text::Result result = Text::layout(story, {box}, options);
    double widest = 0;
    double bottom = 0;
    for (const Text::FrameResult &frame : result.frames) {
        for (const Text::Line &line : frame.lines) {
            double used = 0;
            for (const Text::Item &item : line.items)
                used += item.width;
            widest = qMax(widest, used);
            bottom = qMax(bottom, line.top + line.height);
        }
    }
    return QSizeF(widest, bottom);
}

QString formatNumber(double number, CellFormat format, int decimals, const QString &currency)
{
    const QLocale locale;
    switch (format) {
    case CellFormat::Number:
        return locale.toString(number, 'f', qBound(0, decimals, 9));
    case CellFormat::Currency: {
        const QString symbol = currency.isEmpty()
            ? locale.currencySymbol(QLocale::CurrencySymbol)
            : currency;
        return symbol + locale.toString(number, 'f', qBound(0, decimals, 9));
    }
    case CellFormat::Percentage:
        return locale.toString(number * 100.0, 'f', qBound(0, decimals, 9)) + QLatin1Char('%');
    case CellFormat::Date: {
        // A serial date, counted the way every spreadsheet counts one: days
        // since 1899-12-30, so that 1 is the first of January 1900.
        const QDate date = QDate(1899, 12, 30).addDays(qint64(std::llround(number)));
        return date.isValid() ? locale.toString(date, QLocale::ShortFormat)
                              : locale.toString(number, 'f', 0);
    }
    case CellFormat::Time: {
        const double fraction = number - std::floor(number);
        const QTime time = QTime(0, 0).addMSecs(int(std::llround(fraction * 86400000.0)));
        return locale.toString(time, QLocale::ShortFormat);
    }
    case CellFormat::General:
    case CellFormat::Text:
        break;
    }
    // General: as many figures as it takes and no trailing zeros.
    QString out = locale.toString(number, 'g', 12);
    return out;
}

} // namespace

// ------------------------------------------------------------ the tokens ---

QString cellFormatToken(CellFormat format)
{
    switch (format) {
    case CellFormat::General: return QStringLiteral("general");
    case CellFormat::Number: return QStringLiteral("number");
    case CellFormat::Currency: return QStringLiteral("currency");
    case CellFormat::Percentage: return QStringLiteral("percentage");
    case CellFormat::Date: return QStringLiteral("date");
    case CellFormat::Time: return QStringLiteral("time");
    case CellFormat::Text: return QStringLiteral("text");
    }
    return QStringLiteral("general");
}

CellFormat cellFormatFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    const QString t = token.toLower();
    if (t == QLatin1String("number")) return CellFormat::Number;
    if (t == QLatin1String("currency")) return CellFormat::Currency;
    if (t == QLatin1String("percentage")) return CellFormat::Percentage;
    if (t == QLatin1String("date")) return CellFormat::Date;
    if (t == QLatin1String("time")) return CellFormat::Time;
    if (t == QLatin1String("text")) return CellFormat::Text;
    if (t != QLatin1String("general") && ok)
        *ok = false;
    return CellFormat::General;
}

QString cellFormatName(CellFormat format)
{
    switch (format) {
    case CellFormat::General: return QStringLiteral("General");
    case CellFormat::Number: return QStringLiteral("Number");
    case CellFormat::Currency: return QStringLiteral("Currency");
    case CellFormat::Percentage: return QStringLiteral("Percentage");
    case CellFormat::Date: return QStringLiteral("Date");
    case CellFormat::Time: return QStringLiteral("Time");
    case CellFormat::Text: return QStringLiteral("Text");
    }
    return QStringLiteral("General");
}

QString verticalAlignToken(VerticalAlign value)
{
    switch (value) {
    case VerticalAlign::Top: return QStringLiteral("top");
    case VerticalAlign::Middle: return QStringLiteral("middle");
    case VerticalAlign::Bottom: return QStringLiteral("bottom");
    }
    return QStringLiteral("top");
}

VerticalAlign verticalAlignFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("middle")) return VerticalAlign::Middle;
    if (t == QLatin1String("bottom")) return VerticalAlign::Bottom;
    return VerticalAlign::Top;
}

QString borderEdgesToken(BorderEdges edges)
{
    switch (edges) {
    case BorderEdges::All: return QStringLiteral("all");
    case BorderEdges::Outer: return QStringLiteral("outer");
    case BorderEdges::Inner: return QStringLiteral("inner");
    case BorderEdges::Top: return QStringLiteral("top");
    case BorderEdges::Bottom: return QStringLiteral("bottom");
    case BorderEdges::Left: return QStringLiteral("left");
    case BorderEdges::Right: return QStringLiteral("right");
    case BorderEdges::None: return QStringLiteral("none");
    }
    return QStringLiteral("all");
}

BorderEdges borderEdgesFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("outer")) return BorderEdges::Outer;
    if (t == QLatin1String("inner")) return BorderEdges::Inner;
    if (t == QLatin1String("top")) return BorderEdges::Top;
    if (t == QLatin1String("bottom")) return BorderEdges::Bottom;
    if (t == QLatin1String("left")) return BorderEdges::Left;
    if (t == QLatin1String("right")) return BorderEdges::Right;
    if (t == QLatin1String("none")) return BorderEdges::None;
    return BorderEdges::All;
}

QString borderEdgesName(BorderEdges edges)
{
    const QString token = borderEdgesToken(edges);
    return token.left(1).toUpper() + token.mid(1);
}

QString delimiterToken(Delimiter d)
{
    switch (d) {
    case Delimiter::Tab: return QStringLiteral("tab");
    case Delimiter::Comma: return QStringLiteral("comma");
    case Delimiter::Semicolon: return QStringLiteral("semicolon");
    case Delimiter::Paragraph: return QStringLiteral("paragraph");
    }
    return QStringLiteral("tab");
}

Delimiter delimiterFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("comma")) return Delimiter::Comma;
    if (t == QLatin1String("semicolon")) return Delimiter::Semicolon;
    if (t == QLatin1String("paragraph")) return Delimiter::Paragraph;
    return Delimiter::Tab;
}

QString delimiterName(Delimiter d)
{
    switch (d) {
    case Delimiter::Tab: return QStringLiteral("Tabs");
    case Delimiter::Comma: return QStringLiteral("Commas");
    case Delimiter::Semicolon: return QStringLiteral("Semicolons");
    case Delimiter::Paragraph: return QStringLiteral("Paragraphs");
    }
    return QStringLiteral("Tabs");
}

Delimiter detectDelimiter(const QString &text)
{
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty())
        return Delimiter::Paragraph;
    // Tabs first, then commas, then semicolons: the one that appears at least
    // once on every line and the same number of times on each. A delimiter
    // that varies line to line is not a delimiter, it is punctuation.
    const QVector<QPair<Delimiter, QChar>> candidates = {
        {Delimiter::Tab, QLatin1Char('\t')},
        {Delimiter::Comma, QLatin1Char(',')},
        {Delimiter::Semicolon, QLatin1Char(';')},
    };
    for (const auto &candidate : candidates) {
        int expected = -1;
        bool consistent = true;
        for (const QString &line : lines) {
            const int count = int(line.count(candidate.second));
            if (count == 0) {
                consistent = false;
                break;
            }
            if (expected < 0)
                expected = count;
            else if (count != expected)
                consistent = false;
        }
        if (consistent && expected > 0)
            return candidate.first;
    }
    return Delimiter::Paragraph;
}

// ------------------------------------------------------------------ Cell ---

bool Cell::isEmpty() const
{
    return formula.isEmpty() && text().isEmpty();
}

QString Cell::text() const
{
    QStringList lines;
    lines.reserve(paragraphs.size());
    for (const Text::Paragraph &p : paragraphs)
        lines.append(p.text);
    return lines.join(QLatin1Char('\n'));
}

void Cell::setText(const QString &text)
{
    // The formatting of what was there survives being retyped, which is what
    // makes an AutoFormat'd table stay formatted while it is filled in.
    Text::CharFormat character;
    Text::ParaFormat paragraphFormat;
    QString style;
    if (!paragraphs.isEmpty()) {
        const Text::Paragraph &first = paragraphs.first();
        character = first.formatAt(0);
        paragraphFormat = first.format;
        style = first.style;
    }
    paragraphs.clear();
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        Text::Paragraph p;
        p.text = line;
        p.format = paragraphFormat;
        p.style = style;
        Text::Run run;
        run.length = line.size();
        run.format = character;
        p.runs.append(run);
        p.normalise();
        paragraphs.append(p);
    }
    if (paragraphs.size() == 1 && paragraphs.first().text.isEmpty() && character.isEmpty()
        && paragraphFormat.isEmpty() && style.isEmpty())
        paragraphs.clear();
}

Text::Story Cell::story(const QString &id) const
{
    Text::Story story;
    story.id = id;
    story.paragraphs = paragraphs;
    if (story.paragraphs.isEmpty()) {
        Text::Paragraph p;
        story.paragraphs.append(p);
    }
    return story;
}

void Cell::setBorder(BorderEdges edges, const Ink::Stroke &stroke)
{
    switch (edges) {
    case BorderEdges::All:
    case BorderEdges::Outer:
    case BorderEdges::Inner:
        borderTop = borderBottom = borderLeft = borderRight = stroke;
        break;
    case BorderEdges::Top:
        borderTop = stroke;
        break;
    case BorderEdges::Bottom:
        borderBottom = stroke;
        break;
    case BorderEdges::Left:
        borderLeft = stroke;
        break;
    case BorderEdges::Right:
        borderRight = stroke;
        break;
    case BorderEdges::None:
        borderTop = borderBottom = borderLeft = borderRight = Ink::Stroke::none();
        break;
    }
}

QJsonObject Cell::toJson() const
{
    QJsonObject o;
    if (!paragraphs.isEmpty()) {
        QJsonArray array;
        for (const Text::Paragraph &p : paragraphs)
            array.append(p.toJson());
        o[QStringLiteral("paragraphs")] = array;
    }
    if (!formula.isEmpty())
        o[QStringLiteral("formula")] = formula;
    if (format != CellFormat::General)
        o[QStringLiteral("format")] = cellFormatToken(format);
    if (decimals != 2)
        o[QStringLiteral("decimals")] = decimals;
    if (!currency.isEmpty())
        o[QStringLiteral("currency")] = currency;
    if (verticalAlign != VerticalAlign::Top)
        o[QStringLiteral("verticalAlign")] = verticalAlignToken(verticalAlign);
    if (fill.isSet())
        o[QStringLiteral("fill")] = fill.toJson();
    if (borderTop.isSet())
        o[QStringLiteral("borderTop")] = borderTop.toJson();
    if (borderBottom.isSet())
        o[QStringLiteral("borderBottom")] = borderBottom.toJson();
    if (borderLeft.isSet())
        o[QStringLiteral("borderLeft")] = borderLeft.toJson();
    if (borderRight.isSet())
        o[QStringLiteral("borderRight")] = borderRight.toJson();
    if (!qFuzzyCompare(marginLeft, 3.0))
        o[QStringLiteral("marginLeft")] = marginLeft;
    if (!qFuzzyCompare(marginRight, 3.0))
        o[QStringLiteral("marginRight")] = marginRight;
    if (!qFuzzyCompare(marginTop, 2.0))
        o[QStringLiteral("marginTop")] = marginTop;
    if (!qFuzzyCompare(marginBottom, 2.0))
        o[QStringLiteral("marginBottom")] = marginBottom;
    if (rowSpan != 1)
        o[QStringLiteral("rowSpan")] = rowSpan;
    if (columnSpan != 1)
        o[QStringLiteral("columnSpan")] = columnSpan;
    return o;
}

Cell Cell::fromJson(const QJsonObject &o)
{
    Cell cell;
    const QJsonArray array = o.value(QStringLiteral("paragraphs")).toArray();
    for (const QJsonValue &v : array)
        cell.paragraphs.append(Text::Paragraph::fromJson(v.toObject()));
    cell.formula = o.value(QStringLiteral("formula")).toString();
    cell.format = cellFormatFromToken(o.value(QStringLiteral("format")).toString());
    cell.decimals = o.value(QStringLiteral("decimals")).toInt(2);
    cell.currency = o.value(QStringLiteral("currency")).toString();
    cell.verticalAlign =
        verticalAlignFromToken(o.value(QStringLiteral("verticalAlign")).toString());
    if (o.contains(QStringLiteral("fill")))
        cell.fill = Ink::Fill::fromJson(o.value(QStringLiteral("fill")));
    if (o.contains(QStringLiteral("borderTop")))
        cell.borderTop = Ink::Stroke::fromJson(o.value(QStringLiteral("borderTop")));
    else
        cell.borderTop = Ink::Stroke::none();
    if (o.contains(QStringLiteral("borderBottom")))
        cell.borderBottom = Ink::Stroke::fromJson(o.value(QStringLiteral("borderBottom")));
    else
        cell.borderBottom = Ink::Stroke::none();
    if (o.contains(QStringLiteral("borderLeft")))
        cell.borderLeft = Ink::Stroke::fromJson(o.value(QStringLiteral("borderLeft")));
    else
        cell.borderLeft = Ink::Stroke::none();
    if (o.contains(QStringLiteral("borderRight")))
        cell.borderRight = Ink::Stroke::fromJson(o.value(QStringLiteral("borderRight")));
    else
        cell.borderRight = Ink::Stroke::none();
    cell.marginLeft = o.value(QStringLiteral("marginLeft")).toDouble(3.0);
    cell.marginRight = o.value(QStringLiteral("marginRight")).toDouble(3.0);
    cell.marginTop = o.value(QStringLiteral("marginTop")).toDouble(2.0);
    cell.marginBottom = o.value(QStringLiteral("marginBottom")).toDouble(2.0);
    cell.rowSpan = o.value(QStringLiteral("rowSpan")).toInt(1);
    cell.columnSpan = o.value(QStringLiteral("columnSpan")).toInt(1);
    return cell;
}

// ----------------------------------------------------------------- Table ---

const Cell &Table::cell(int row, int column) const
{
    if (row < 0 || row >= cells.size())
        return emptyCell();
    const QVector<Cell> &line = cells.at(row);
    if (column < 0 || column >= line.size())
        return emptyCell();
    return line.at(column);
}

Cell *Table::mutableCell(int row, int column)
{
    reshape();
    if (row < 0 || row >= cells.size())
        return nullptr;
    QVector<Cell> &line = cells[row];
    if (column < 0 || column >= line.size())
        return nullptr;
    invalidate();
    return &line[column];
}

void Table::anchorOf(int row, int column, int *anchorRow, int *anchorColumn) const
{
    if (anchorRow)
        *anchorRow = row;
    if (anchorColumn)
        *anchorColumn = column;
    if (!cell(row, column).isCovered())
        return;
    // Walk up and left for the merge that swallowed this cell. A merge is a
    // rectangle, so the nearest anchor above and to the left whose span
    // reaches here is the one.
    for (int r = row; r >= 0; --r) {
        for (int c = column; c >= 0; --c) {
            const Cell &candidate = cell(r, c);
            if (candidate.isCovered())
                continue;
            if (r + candidate.rowSpan > row && c + candidate.columnSpan > column) {
                if (anchorRow)
                    *anchorRow = r;
                if (anchorColumn)
                    *anchorColumn = c;
                return;
            }
        }
    }
}

Table Table::plain(int rows, int columns, double columnWidth, double rowHeight)
{
    Table table;
    rows = qMax(1, rows);
    columns = qMax(1, columns);
    table.rowHeights = QVector<double>(rows, rowHeight);
    table.columnWidths = QVector<double>(columns, columnWidth);
    table.reshape();
    // A plain table is still ruled: `X9` p. 69's "(Default)" is a grid, not
    // an invisible one.
    table.setBorders(BorderEdges::All,
                     Ink::Stroke::solid(Ink::Colour::grey(0.6), 0.5));
    return table;
}

void Table::reshape()
{
    const int wantRows = rows();
    const int wantColumns = columns();
    while (cells.size() > wantRows)
        cells.removeLast();
    while (cells.size() < wantRows)
        cells.append(QVector<Cell>());
    for (QVector<Cell> &line : cells) {
        while (line.size() > wantColumns)
            line.removeLast();
        while (line.size() < wantColumns)
            line.append(Cell());
    }
}

void Table::insertRows(int at, int count, int copyFrom)
{
    if (count <= 0)
        return;
    at = qBound(0, at, rows());
    const int model = copyFrom >= 0 ? qBound(0, copyFrom, rows() - 1)
                                    : qBound(0, at - 1, qMax(0, rows() - 1));
    reshape();
    const double height = rows() > 0 ? rowHeights.at(model) : 20.0;
    QVector<Cell> blank;
    if (rows() > 0) {
        blank = cells.at(model);
        for (Cell &c : blank) {
            c.paragraphs.clear();
            c.formula.clear();
            // A merge is not copied into a new row: the new row's cells are
            // its own, and a copied span would reach into cells that are not
            // there.
            c.rowSpan = 1;
            c.columnSpan = 1;
        }
    } else {
        blank = QVector<Cell>(columns(), Cell());
    }
    for (int i = 0; i < count; ++i) {
        rowHeights.insert(at, height);
        cells.insert(at, blank);
    }
    // A merge that spanned the insertion point grows over the new rows, which
    // is what keeps the grid rectangular.
    for (int r = 0; r < at; ++r) {
        for (int c = 0; c < columns(); ++c) {
            Cell &anchor = cells[r][c];
            if (anchor.isCovered() || anchor.rowSpan <= 1)
                continue;
            if (r + anchor.rowSpan > at) {
                anchor.rowSpan += count;
                for (int rr = at; rr < at + count; ++rr)
                    for (int cc = c; cc < c + anchor.columnSpan && cc < columns(); ++cc) {
                        Cell covered;
                        covered.rowSpan = 0;
                        covered.columnSpan = 0;
                        cells[rr][cc] = covered;
                    }
            }
        }
    }
    // Formulas below the insertion point now refer to cells that have moved.
    for (int r = at + count; r < rows(); ++r)
        for (int c = 0; c < columns(); ++c)
            if (!cells.at(r).at(c).formula.isEmpty())
                cells[r][c].formula =
                    Formula::shiftReferences(cells.at(r).at(c).formula, count, 0);
    if (at < headerRows)
        headerRows += count;
    invalidate();
}

void Table::removeRows(int at, int count)
{
    if (count <= 0 || rows() <= count)
        return; // never leave a table with no rows
    at = qBound(0, at, rows() - 1);
    count = qMin(count, rows() - at);
    reshape();
    // A merge reaching into the removed rows shrinks; one anchored inside them
    // goes with them, and the cells it covered below come back.
    for (int r = 0; r < rows(); ++r) {
        for (int c = 0; c < columns(); ++c) {
            Cell &anchor = cells[r][c];
            if (anchor.isCovered() || anchor.rowSpan <= 1)
                continue;
            const int last = r + anchor.rowSpan - 1;
            if (r >= at && r < at + count) {
                for (int rr = at + count; rr <= last && rr < rows(); ++rr)
                    for (int cc = c; cc < c + anchor.columnSpan; ++cc)
                        cells[rr][cc] = Cell{};
            } else if (last >= at) {
                anchor.rowSpan -= qMin(count, last - at + 1);
                anchor.rowSpan = qMax(1, anchor.rowSpan);
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        rowHeights.remove(at);
        cells.remove(at);
    }
    for (int r = at; r < rows(); ++r)
        for (int c = 0; c < columns(); ++c)
            if (!cells.at(r).at(c).formula.isEmpty())
                cells[r][c].formula =
                    Formula::shiftReferences(cells.at(r).at(c).formula, -count, 0);
    // Only the header rows that were actually taken away stop being header
    // rows: removing body rows must not promote the first of them.
    const int removedHeaders = qMax(0, qMin(at + count, headerRows) - at);
    headerRows = qBound(0, headerRows - removedHeaders, rows());
    invalidate();
}

void Table::insertColumns(int at, int count, int copyFrom)
{
    if (count <= 0)
        return;
    at = qBound(0, at, columns());
    const int model = copyFrom >= 0 ? qBound(0, copyFrom, columns() - 1)
                                    : qBound(0, at - 1, qMax(0, columns() - 1));
    reshape();
    const double width = columns() > 0 ? columnWidths.at(model) : 96.0;
    for (int i = 0; i < count; ++i)
        columnWidths.insert(at, width);
    for (int r = 0; r < cells.size(); ++r) {
        Cell blank = columns() > count ? cells.at(r).value(model) : Cell();
        blank.paragraphs.clear();
        blank.formula.clear();
        blank.rowSpan = 1;
        blank.columnSpan = 1;
        for (int i = 0; i < count; ++i)
            cells[r].insert(at, blank);
    }
    for (int r = 0; r < rows(); ++r) {
        for (int c = 0; c < at; ++c) {
            Cell &anchor = cells[r][c];
            if (anchor.isCovered() || anchor.columnSpan <= 1)
                continue;
            if (c + anchor.columnSpan > at) {
                anchor.columnSpan += count;
                for (int rr = r; rr < r + anchor.rowSpan && rr < rows(); ++rr)
                    for (int cc = at; cc < at + count; ++cc) {
                        Cell covered;
                        covered.rowSpan = 0;
                        covered.columnSpan = 0;
                        cells[rr][cc] = covered;
                    }
            }
        }
    }
    for (int r = 0; r < rows(); ++r)
        for (int c = at + count; c < columns(); ++c)
            if (!cells.at(r).at(c).formula.isEmpty())
                cells[r][c].formula =
                    Formula::shiftReferences(cells.at(r).at(c).formula, 0, count);
    invalidate();
}

void Table::removeColumns(int at, int count)
{
    if (count <= 0 || columns() <= count)
        return;
    at = qBound(0, at, columns() - 1);
    count = qMin(count, columns() - at);
    reshape();
    for (int r = 0; r < rows(); ++r) {
        for (int c = 0; c < columns(); ++c) {
            Cell &anchor = cells[r][c];
            if (anchor.isCovered() || anchor.columnSpan <= 1)
                continue;
            const int last = c + anchor.columnSpan - 1;
            if (c >= at && c < at + count) {
                for (int cc = at + count; cc <= last && cc < columns(); ++cc)
                    for (int rr = r; rr < r + anchor.rowSpan; ++rr)
                        cells[rr][cc] = Cell{};
            } else if (last >= at) {
                anchor.columnSpan -= qMin(count, last - at + 1);
                anchor.columnSpan = qMax(1, anchor.columnSpan);
            }
        }
    }
    for (int i = 0; i < count; ++i) {
        columnWidths.remove(at);
        for (int r = 0; r < cells.size(); ++r)
            cells[r].remove(at);
    }
    for (int r = 0; r < rows(); ++r)
        for (int c = at; c < columns(); ++c)
            if (!cells.at(r).at(c).formula.isEmpty())
                cells[r][c].formula =
                    Formula::shiftReferences(cells.at(r).at(c).formula, 0, -count);
    invalidate();
}

void Table::resize(int wantRows, int wantColumns)
{
    wantRows = qMax(1, wantRows);
    wantColumns = qMax(1, wantColumns);
    if (wantRows > rows())
        insertRows(rows(), wantRows - rows());
    else if (wantRows < rows())
        removeRows(wantRows, rows() - wantRows);
    if (wantColumns > columns())
        insertColumns(columns(), wantColumns - columns());
    else if (wantColumns < columns())
        removeColumns(wantColumns, columns() - wantColumns);
}

bool Table::mergeCells(int top, int left, int bottom, int right)
{
    reshape();
    top = qBound(0, qMin(top, bottom), qMax(0, rows() - 1));
    left = qBound(0, qMin(left, right), qMax(0, columns() - 1));
    bottom = qBound(top, qMax(top, bottom), qMax(0, rows() - 1));
    right = qBound(left, qMax(left, right), qMax(0, columns() - 1));
    if (top == bottom && left == right)
        return false;

    // A merge that half-covers an existing one is not expressible, so the
    // rectangle is grown until it holds every merge it touches whole. That is
    // what a spreadsheet does, and it is the only answer that leaves the grid
    // rectangular.
    bool grew = true;
    while (grew) {
        grew = false;
        for (int r = 0; r < rows(); ++r) {
            for (int c = 0; c < columns(); ++c) {
                const Cell &candidate = cell(r, c);
                if (candidate.isCovered() || !candidate.isMerged())
                    continue;
                const int r2 = r + candidate.rowSpan - 1;
                const int c2 = c + candidate.columnSpan - 1;
                const bool overlaps = r <= bottom && r2 >= top && c <= right && c2 >= left;
                if (!overlaps)
                    continue;
                if (r < top) { top = r; grew = true; }
                if (c < left) { left = c; grew = true; }
                if (r2 > bottom) { bottom = r2; grew = true; }
                if (c2 > right) { right = c2; grew = true; }
            }
        }
    }

    QStringList gathered;
    const QString anchorText = cell(top, left).text();
    if (!anchorText.isEmpty())
        gathered.append(anchorText);
    for (int r = top; r <= bottom; ++r) {
        for (int c = left; c <= right; ++c) {
            if (r == top && c == left)
                continue;
            const QString text = cells.at(r).at(c).text();
            if (!text.isEmpty())
                gathered.append(text);
            Cell covered;
            covered.fill = cells.at(r).at(c).fill;
            covered.rowSpan = 0;
            covered.columnSpan = 0;
            cells[r][c] = covered;
        }
    }
    Cell &anchor = cells[top][left];
    anchor.rowSpan = bottom - top + 1;
    anchor.columnSpan = right - left + 1;
    if (gathered.size() > 1 || (gathered.size() == 1 && anchorText.isEmpty()))
        anchor.setText(gathered.join(QLatin1Char('\n')));
    invalidate();
    return true;
}

bool Table::splitCell(int row, int column)
{
    reshape();
    if (row < 0 || row >= rows() || column < 0 || column >= columns())
        return false;
    Cell &anchor = cells[row][column];
    if (!anchor.isMerged())
        return false;
    const int rowSpan = anchor.rowSpan;
    const int columnSpan = anchor.columnSpan;
    anchor.rowSpan = 1;
    anchor.columnSpan = 1;
    for (int r = row; r < row + rowSpan && r < rows(); ++r) {
        for (int c = column; c < column + columnSpan && c < columns(); ++c) {
            if (r == row && c == column)
                continue;
            Cell fresh;
            fresh.fill = anchor.fill;
            fresh.borderTop = anchor.borderTop;
            fresh.borderBottom = anchor.borderBottom;
            fresh.borderLeft = anchor.borderLeft;
            fresh.borderRight = anchor.borderRight;
            fresh.marginLeft = anchor.marginLeft;
            fresh.marginRight = anchor.marginRight;
            fresh.marginTop = anchor.marginTop;
            fresh.marginBottom = anchor.marginBottom;
            cells[r][c] = fresh;
        }
    }
    invalidate();
    return true;
}

bool Table::splitCell(int row, int column, int intoRows, int intoColumns)
{
    reshape();
    if (row < 0 || row >= rows() || column < 0 || column >= columns())
        return false;
    intoRows = qMax(1, intoRows);
    intoColumns = qMax(1, intoColumns);
    if (intoRows == 1 && intoColumns == 1)
        return splitCell(row, column);
    const Cell &anchor = cell(row, column);
    if (anchor.isMerged()) {
        // A merged cell split into fewer parts than it covers is just a
        // smaller merge; into exactly its own shape it is an unmerge.
        if (intoRows >= anchor.rowSpan && intoColumns >= anchor.columnSpan)
            return splitCell(row, column);
    }

    // The new grid lines run the width and height of the table, and the cells
    // that were not asked to split are merged back across them so the page
    // looks unchanged except where the split was asked for.
    const double height = rowHeights.at(row);
    const double width = columnWidths.at(column);
    if (intoRows > 1) {
        insertRows(row + 1, intoRows - 1, row);
        rowHeights[row] = height / intoRows;
        for (int i = 1; i < intoRows; ++i)
            rowHeights[row + i] = height / intoRows;
        for (int c = 0; c < columns(); ++c) {
            if (c == column)
                continue;
            if (cell(row, c).isCovered())
                continue;
            mergeCells(row, c, row + intoRows - 1, c + cell(row, c).columnSpan - 1);
        }
    }
    if (intoColumns > 1) {
        insertColumns(column + 1, intoColumns - 1, column);
        columnWidths[column] = width / intoColumns;
        for (int i = 1; i < intoColumns; ++i)
            columnWidths[column + i] = width / intoColumns;
        for (int r = 0; r < rows(); ++r) {
            if (r >= row && r < row + intoRows)
                continue;
            if (cell(r, column).isCovered())
                continue;
            mergeCells(r, column, r + cell(r, column).rowSpan - 1, column + intoColumns - 1);
        }
    }
    invalidate();
    return true;
}

void Table::distributeRowsEvenly(const QVector<int> &which)
{
    QVector<int> targets = which;
    if (targets.isEmpty())
        for (int r = 0; r < rows(); ++r)
            targets.append(r);
    double total = 0;
    for (int r : targets)
        if (r >= 0 && r < rows())
            total += rowHeights.at(r);
    if (targets.isEmpty() || total <= 0)
        return;
    const double each = total / targets.size();
    for (int r : targets)
        if (r >= 0 && r < rows())
            rowHeights[r] = each;
}

void Table::distributeColumnsEvenly(const QVector<int> &which)
{
    QVector<int> targets = which;
    if (targets.isEmpty())
        for (int c = 0; c < columns(); ++c)
            targets.append(c);
    double total = 0;
    for (int c : targets)
        if (c >= 0 && c < columns())
            total += columnWidths.at(c);
    if (targets.isEmpty() || total <= 0)
        return;
    const double each = total / targets.size();
    for (int c : targets)
        if (c >= 0 && c < columns())
            columnWidths[c] = each;
}

void Table::autoFitToContents(const Text::StyleSheet *styles)
{
    reshape();
    // Widths first: a row's height depends on the width its text has to wrap
    // into, so the two passes cannot be one.
    for (int c = 0; c < columns(); ++c) {
        double widest = 12.0;
        for (int r = 0; r < rows(); ++r) {
            const Cell &one = cell(r, c);
            // A merged cell's text is not evidence about any one column's
            // width: it has several to spread into.
            if (one.isCovered() || one.columnSpan > 1)
                continue;
            const QString shown = displayText(r, c);
            if (shown.isEmpty())
                continue;
            Cell measured = one;
            measured.setText(shown);
            const QSizeF wanted = measureText(measured, 0, styles);
            widest = qMax(widest, wanted.width() + one.marginLeft + one.marginRight + 1.0);
        }
        columnWidths[c] = widest;
    }
    for (int r = 0; r < rows(); ++r) {
        double tallest = 8.0;
        for (int c = 0; c < columns(); ++c) {
            const Cell &one = cell(r, c);
            if (one.isCovered() || one.rowSpan > 1)
                continue;
            const QString shown = displayText(r, c);
            if (shown.isEmpty())
                continue;
            Cell measured = one;
            measured.setText(shown);
            double width = 0;
            for (int i = 0; i < one.columnSpan && c + i < columns(); ++i)
                width += columnWidths.at(c + i);
            width -= one.marginLeft + one.marginRight;
            const QSizeF wanted = measureText(measured, width, styles);
            tallest = qMax(tallest, wanted.height() + one.marginTop + one.marginBottom);
        }
        rowHeights[r] = tallest;
    }
}

bool Table::growRowsToFit(const Text::StyleSheet *styles)
{
    reshape();
    bool changed = false;
    for (int r = 0; r < rows(); ++r) {
        double tallest = 0;
        for (int c = 0; c < columns(); ++c) {
            const Cell &one = cell(r, c);
            if (one.isCovered() || one.rowSpan > 1)
                continue;
            const QString shown = displayText(r, c);
            if (shown.isEmpty())
                continue;
            Cell measured = one;
            measured.setText(shown);
            double width = 0;
            for (int i = 0; i < one.columnSpan && c + i < columns(); ++i)
                width += columnWidths.at(c + i);
            width -= one.marginLeft + one.marginRight;
            const QSizeF wanted = measureText(measured, width, styles);
            tallest = qMax(tallest, wanted.height() + one.marginTop + one.marginBottom);
        }
        if (tallest > rowHeights.at(r) + 0.01) {
            rowHeights[r] = tallest;
            changed = true;
        }
    }
    return changed;
}

QSizeF Table::size() const
{
    double width = 0;
    for (double w : columnWidths)
        width += w;
    double height = 0;
    for (double h : rowHeights)
        height += h;
    return QSizeF(width, height);
}

double Table::columnLeft(int column) const
{
    double x = 0;
    for (int c = 0; c < column && c < columns(); ++c)
        x += columnWidths.at(c);
    return x;
}

double Table::rowTop(int row) const
{
    double y = 0;
    for (int r = 0; r < row && r < rows(); ++r)
        y += rowHeights.at(r);
    return y;
}

QRectF Table::cellRect(int row, int column) const
{
    if (row < 0 || row >= rows() || column < 0 || column >= columns())
        return QRectF();
    int anchorRow = row;
    int anchorColumn = column;
    anchorOf(row, column, &anchorRow, &anchorColumn);
    const Cell &one = cell(anchorRow, anchorColumn);
    double width = 0;
    for (int c = anchorColumn; c < anchorColumn + qMax(1, one.columnSpan) && c < columns(); ++c)
        width += columnWidths.at(c);
    double height = 0;
    for (int r = anchorRow; r < anchorRow + qMax(1, one.rowSpan) && r < rows(); ++r)
        height += rowHeights.at(r);
    return QRectF(columnLeft(anchorColumn), rowTop(anchorRow), width, height);
}

QRectF Table::cellTextRect(int row, int column) const
{
    const QRectF rect = cellRect(row, column);
    if (rect.isNull())
        return rect;
    int anchorRow = row;
    int anchorColumn = column;
    anchorOf(row, column, &anchorRow, &anchorColumn);
    const Cell &one = cell(anchorRow, anchorColumn);
    return rect.adjusted(one.marginLeft, one.marginTop, -one.marginRight, -one.marginBottom);
}

bool Table::cellAt(const QPointF &point, int *row, int *column) const
{
    if (isEmpty())
        return false;
    double y = 0;
    int foundRow = -1;
    for (int r = 0; r < rows(); ++r) {
        if (point.y() >= y && point.y() < y + rowHeights.at(r)) {
            foundRow = r;
            break;
        }
        y += rowHeights.at(r);
    }
    double x = 0;
    int foundColumn = -1;
    for (int c = 0; c < columns(); ++c) {
        if (point.x() >= x && point.x() < x + columnWidths.at(c)) {
            foundColumn = c;
            break;
        }
        x += columnWidths.at(c);
    }
    if (foundRow < 0 || foundColumn < 0)
        return false;
    anchorOf(foundRow, foundColumn, &foundRow, &foundColumn);
    if (row)
        *row = foundRow;
    if (column)
        *column = foundColumn;
    return true;
}

void Table::scaleTo(const QSizeF &wanted)
{
    const QSizeF current = size();
    if (current.width() > 0 && wanted.width() > 0) {
        const double factor = wanted.width() / current.width();
        for (double &w : columnWidths)
            w *= factor;
    }
    if (current.height() > 0 && wanted.height() > 0) {
        const double factor = wanted.height() / current.height();
        for (double &h : rowHeights)
            h *= factor;
    }
}

// ---------------------------------------------------------- the formulas ---

void Table::invalidate()
{
    m_valid = false;
    m_values.clear();
}

void Table::compute() const
{
    const int rowCount = rows();
    const int columnCount = columns();
    m_values = QVector<Formula::Value>(rowCount * columnCount);

    // What is in a cell before any formula is worked out: the typed text, read
    // as a number when the cell's format says it is one.
    const auto literal = [this](int r, int c) {
        const Cell &one = cell(r, c);
        const QString text = one.text();
        if (text.isEmpty())
            return Formula::Value::empty();
        if (one.format == CellFormat::Text)
            return Formula::Value::fromText(text);
        bool ok = false;
        const double number = Formula::Value::fromText(text).toNumber(&ok);
        return ok ? Formula::Value::fromNumber(number) : Formula::Value::fromText(text);
    };

    const auto index = [columnCount](int r, int c) { return r * columnCount + c; };

    // Formulas in dependency order, by repeated passes. A pass that settles
    // nothing means what is left depends on itself, and those cells are
    // `#CYCLE!`. Bounded by the number of formulas, so it always terminates —
    // which a recursive evaluator with a visited set would also do, at the
    // cost of being harder to reason about when a formula appears twice.
    QVector<QPair<int, int>> pending;
    for (int r = 0; r < rowCount; ++r) {
        for (int c = 0; c < columnCount; ++c) {
            const Cell &one = cell(r, c);
            if (one.isCovered()) {
                m_values[index(r, c)] = Formula::Value::empty();
                continue;
            }
            if (one.formula.isEmpty()) {
                m_values[index(r, c)] = literal(r, c);
                continue;
            }
            pending.append({r, c});
        }
    }

    // Which pending formula sits in which cell, so "is what this reads still
    // waiting?" is a hash lookup rather than a scan of every formula in the
    // table. A 500-row column of totals is not an unusual table.
    QHash<int, int> pendingAt;
    for (int i = 0; i < pending.size(); ++i)
        pendingAt.insert(index(pending.at(i).first, pending.at(i).second), i);

    QSet<int> done;
    for (;;) {
        bool settled = false;
        for (int i = 0; i < pending.size(); ++i) {
            if (done.contains(i))
                continue;
            const int r = pending.at(i).first;
            const int c = pending.at(i).second;
            // Ready when nothing it reads is a formula that has not been
            // worked out yet.
            bool ready = true;
            const QVector<Formula::Ref> refs = Formula::references(cell(r, c).formula);
            for (const Formula::Ref &ref : refs) {
                if (ref.row == r && ref.column == c) {
                    ready = false; // it reads itself
                    break;
                }
                if (ref.row < 0 || ref.row >= rowCount || ref.column < 0
                    || ref.column >= columnCount)
                    continue;
                const int waiting = pendingAt.value(index(ref.row, ref.column), -1);
                if (waiting >= 0 && !done.contains(waiting)) {
                    ready = false;
                    break;
                }
            }
            if (!ready)
                continue;
            const Formula::Value result = Formula::evaluate(
                cell(r, c).formula, [this, &index, rowCount, columnCount](const Formula::Ref &ref) {
                    if (ref.row < 0 || ref.row >= rowCount || ref.column < 0
                        || ref.column >= columnCount)
                        return Formula::Value::empty();
                    return m_values.at(index(ref.row, ref.column));
                });
            m_values[index(r, c)] = result;
            done.insert(i);
            settled = true;
        }
        if (!settled)
            break;
    }
    for (int i = 0; i < pending.size(); ++i) {
        if (done.contains(i))
            continue;
        m_values[index(pending.at(i).first, pending.at(i).second)] = Formula::Value::error(
            QStringLiteral("#CYCLE!"),
            QStringLiteral("That formula depends on its own result."));
    }
    m_valid = true;
}

Formula::Value Table::value(int row, int column) const
{
    if (row < 0 || row >= rows() || column < 0 || column >= columns())
        return Formula::Value::empty();
    if (!m_valid)
        compute();
    const int at = row * columns() + column;
    return at < m_values.size() ? m_values.at(at) : Formula::Value::empty();
}

QString Table::displayText(int row, int column) const
{
    const Cell &one = cell(row, column);
    if (one.isCovered())
        return QString();
    const Formula::Value v = value(row, column);
    if (v.isError())
        return v.text;
    // A cell with no formula and a General format shows what was typed, not a
    // re-rendering of it: "007" typed in a General cell stays "007".
    if (one.formula.isEmpty() && one.format == CellFormat::General)
        return one.text();
    if (v.isEmpty())
        return QString();
    if (v.kind == Formula::Value::Kind::Text)
        return v.text;
    return formatNumber(v.number, one.format == CellFormat::Text ? CellFormat::General
                                                                 : one.format,
                        one.decimals, one.currency);
}

int Table::recalculate() const
{
    m_valid = false;
    compute();
    int errors = 0;
    for (const Formula::Value &v : m_values)
        if (v.isError())
            ++errors;
    return errors;
}

bool Table::sortRows(const QVector<SortKey> &keys)
{
    reshape();
    if (keys.isEmpty())
        return false;
    const int first = qBound(0, headerRows, rows());
    if (rows() - first < 2)
        return false;
    // A merge inside the sort range would be torn apart by moving rows, so the
    // sort refuses rather than corrupting the table.
    for (int r = first; r < rows(); ++r)
        for (int c = 0; c < columns(); ++c)
            if (cell(r, c).isMerged() || cell(r, c).isCovered())
                return false;

    struct Row
    {
        QVector<Cell> cells;
        double height = 0;
    };
    QVector<Row> moving;
    for (int r = first; r < rows(); ++r)
        moving.append({cells.at(r), rowHeights.at(r)});

    // The displayed text is what a person sees and so what they expect to be
    // sorted on — a formula column sorts on its results.
    QVector<QVector<QString>> shown;
    QVector<QVector<double>> numbers;
    QVector<QVector<bool>> numeric;
    for (int r = first; r < rows(); ++r) {
        QVector<QString> line;
        QVector<double> values;
        QVector<bool> isNumber;
        for (int c = 0; c < columns(); ++c) {
            const QString text = displayText(r, c);
            line.append(text);
            bool ok = false;
            values.append(Formula::Value::fromText(text).toNumber(&ok));
            isNumber.append(ok);
        }
        shown.append(line);
        numbers.append(values);
        numeric.append(isNumber);
    }

    QVector<int> order;
    for (int i = 0; i < moving.size(); ++i)
        order.append(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        for (const SortKey &key : keys) {
            if (key.column < 0 || key.column >= columns())
                continue;
            int comparison = 0;
            const bool asNumbers = key.numeric
                || (numeric.at(a).at(key.column) && numeric.at(b).at(key.column));
            if (asNumbers) {
                const double x = numbers.at(a).at(key.column);
                const double y = numbers.at(b).at(key.column);
                comparison = qFuzzyCompare(x + 1.0, y + 1.0) ? 0 : (x < y ? -1 : 1);
            } else {
                comparison = QString::compare(shown.at(a).at(key.column),
                                              shown.at(b).at(key.column), Qt::CaseInsensitive);
            }
            if (comparison != 0)
                return key.ascending ? comparison < 0 : comparison > 0;
        }
        return false;
    });

    for (int i = 0; i < order.size(); ++i) {
        cells[first + i] = moving.at(order.at(i)).cells;
        rowHeights[first + i] = moving.at(order.at(i)).height;
    }
    invalidate();
    return true;
}

void Table::setBorders(BorderEdges edges, const Ink::Stroke &stroke)
{
    reshape();
    for (int r = 0; r < rows(); ++r) {
        for (int c = 0; c < columns(); ++c) {
            Cell &one = cells[r][c];
            switch (edges) {
            case BorderEdges::All:
            case BorderEdges::None:
                one.setBorder(edges, stroke);
                break;
            case BorderEdges::Outer:
                if (r == 0)
                    one.borderTop = stroke;
                if (r == rows() - 1)
                    one.borderBottom = stroke;
                if (c == 0)
                    one.borderLeft = stroke;
                if (c == columns() - 1)
                    one.borderRight = stroke;
                break;
            case BorderEdges::Inner:
                if (r > 0)
                    one.borderTop = stroke;
                if (r < rows() - 1)
                    one.borderBottom = stroke;
                if (c > 0)
                    one.borderLeft = stroke;
                if (c < columns() - 1)
                    one.borderRight = stroke;
                break;
            case BorderEdges::Top:
            case BorderEdges::Bottom:
            case BorderEdges::Left:
            case BorderEdges::Right:
                one.setBorder(edges, stroke);
                break;
            }
        }
    }
}

QJsonObject Table::toJson() const
{
    QJsonObject o;
    QJsonArray heights;
    for (double h : rowHeights)
        heights.append(h);
    o[QStringLiteral("rowHeights")] = heights;
    QJsonArray widths;
    for (double w : columnWidths)
        widths.append(w);
    o[QStringLiteral("columnWidths")] = widths;
    QJsonArray grid;
    for (const QVector<Cell> &line : cells) {
        QJsonArray row;
        for (const Cell &one : line)
            row.append(one.toJson());
        grid.append(row);
    }
    o[QStringLiteral("cells")] = grid;
    if (headerRows != 0)
        o[QStringLiteral("headerRows")] = headerRows;
    if (!formatName.isEmpty())
        o[QStringLiteral("format")] = formatName;
    return o;
}

Table Table::fromJson(const QJsonObject &o)
{
    Table table;
    for (const QJsonValue &v : o.value(QStringLiteral("rowHeights")).toArray())
        table.rowHeights.append(v.toDouble(20.0));
    for (const QJsonValue &v : o.value(QStringLiteral("columnWidths")).toArray())
        table.columnWidths.append(v.toDouble(96.0));
    for (const QJsonValue &v : o.value(QStringLiteral("cells")).toArray()) {
        QVector<Cell> line;
        for (const QJsonValue &c : v.toArray())
            line.append(Cell::fromJson(c.toObject()));
        table.cells.append(line);
    }
    table.headerRows = o.value(QStringLiteral("headerRows")).toInt(0);
    table.formatName = o.value(QStringLiteral("format")).toString();
    // A hand-edited or truncated file still opens: the grid is made
    // rectangular rather than trusted to be.
    table.reshape();
    return table;
}

// ------------------------------------------------------- the AutoFormats ---

namespace {

TableFormat makeFormat(const char *name, const Ink::Colour &headerFill,
                       const Ink::Colour &headerText, const Ink::Colour &bodyFill,
                       const Ink::Colour &bandFill, const Ink::Colour &grid,
                       const Ink::Colour &outer, bool insideHorizontal = true,
                       bool insideVertical = true)
{
    TableFormat f;
    f.name = QString::fromLatin1(name);
    f.builtIn = true;
    f.headerFill = headerFill;
    f.headerText = headerText;
    f.bodyFill = bodyFill;
    f.bandFill = bandFill;
    f.bodyText = Ink::Colour::rgb8(0x1b, 0x20, 0x26);
    f.gridColour = grid;
    f.outerColour = outer;
    f.insideHorizontal = insideHorizontal;
    f.insideVertical = insideVertical;
    return f;
}

} // namespace

const QVector<TableFormat> &presetTableFormats()
{
    // Ten formats, named for what they look like rather than after anything of
    // Serif's (docs/CLEAN-ROOM.md: our own labels). The first is the plain
    // grid `X9` p. 69 step 3 calls "(Default)".
    static const QVector<TableFormat> formats = [] {
        QVector<TableFormat> list;
        TableFormat plain;
        plain.name = QStringLiteral("(Default)");
        plain.builtIn = true;
        plain.headerRows = 0;
        plain.headerBold = false;
        plain.gridColour = Ink::Colour::grey(0.6);
        plain.outerColour = Ink::Colour::grey(0.4);
        list.append(plain);

        list.append(makeFormat("Plain Heading", Ink::Colour::grey(0.9),
                               Ink::Colour::rgb8(0x1b, 0x20, 0x26), Ink::Colour::none(),
                               Ink::Colour::none(), Ink::Colour::grey(0.65),
                               Ink::Colour::grey(0.35)));
        list.append(makeFormat("Banded Grey", Ink::Colour::grey(0.82),
                               Ink::Colour::rgb8(0x1b, 0x20, 0x26), Ink::Colour::none(),
                               Ink::Colour::grey(0.96), Ink::Colour::grey(0.7),
                               Ink::Colour::grey(0.4)));
        list.append(makeFormat("Blue Heading",
                               Ink::Colour::cmykPercent(80, 45, 0, 10),
                               Ink::Colour::rgb8(0xff, 0xff, 0xff), Ink::Colour::none(),
                               Ink::Colour::none(), Ink::Colour::cmykPercent(30, 15, 0, 5),
                               Ink::Colour::cmykPercent(80, 45, 0, 10)));
        list.append(makeFormat("Blue Banded",
                               Ink::Colour::cmykPercent(80, 45, 0, 10),
                               Ink::Colour::rgb8(0xff, 0xff, 0xff), Ink::Colour::none(),
                               Ink::Colour::cmykPercent(12, 6, 0, 0),
                               Ink::Colour::cmykPercent(25, 12, 0, 0),
                               Ink::Colour::cmykPercent(80, 45, 0, 10)));
        list.append(makeFormat("Green Banded",
                               Ink::Colour::cmykPercent(70, 10, 80, 5),
                               Ink::Colour::rgb8(0xff, 0xff, 0xff), Ink::Colour::none(),
                               Ink::Colour::cmykPercent(10, 0, 14, 0),
                               Ink::Colour::cmykPercent(22, 4, 28, 0),
                               Ink::Colour::cmykPercent(70, 10, 80, 5)));
        // A ledger rules its rows and not its columns, which is what makes a
        // list of figures readable across.
        list.append(makeFormat("Ledger", Ink::Colour::none(),
                               Ink::Colour::rgb8(0x1b, 0x20, 0x26), Ink::Colour::none(),
                               Ink::Colour::none(), Ink::Colour::grey(0.75),
                               Ink::Colour::grey(0.3), true, false));
        list.append(makeFormat("Columns Only", Ink::Colour::none(),
                               Ink::Colour::rgb8(0x1b, 0x20, 0x26), Ink::Colour::none(),
                               Ink::Colour::none(), Ink::Colour::grey(0.75),
                               Ink::Colour::grey(0.3), false, true));
        TableFormat open = makeFormat("Open", Ink::Colour::none(),
                                      Ink::Colour::rgb8(0x1b, 0x20, 0x26),
                                      Ink::Colour::none(), Ink::Colour::none(),
                                      Ink::Colour::none(), Ink::Colour::grey(0.3), false, false);
        open.outerWidth = 0.75;
        list.append(open);
        TableFormat emphatic = makeFormat("Boxed Heading", Ink::Colour::grey(0.15),
                                          Ink::Colour::rgb8(0xff, 0xff, 0xff),
                                          Ink::Colour::none(), Ink::Colour::none(),
                                          Ink::Colour::grey(0.6), Ink::Colour::grey(0.15));
        emphatic.outerWidth = 1.5;
        emphatic.firstColumnIsHeading = true;
        list.append(emphatic);
        return list;
    }();
    return formats;
}

const QVector<TableFormat> &presetCalendarFormats()
{
    static const QVector<TableFormat> formats = [] {
        QVector<TableFormat> list;
        TableFormat plain;
        plain.name = QStringLiteral("(Default)");
        plain.builtIn = true;
        plain.headerRows = 2; // the month name, then the day names
        plain.gridColour = Ink::Colour::grey(0.7);
        plain.outerColour = Ink::Colour::grey(0.35);
        list.append(plain);

        TableFormat quiet = makeFormat("Quiet", Ink::Colour::grey(0.93),
                                       Ink::Colour::rgb8(0x1b, 0x20, 0x26),
                                       Ink::Colour::none(), Ink::Colour::none(),
                                       Ink::Colour::grey(0.82), Ink::Colour::grey(0.6));
        quiet.headerRows = 2;
        list.append(quiet);

        TableFormat bold = makeFormat("Bold Month",
                                      Ink::Colour::cmykPercent(0, 85, 85, 10),
                                      Ink::Colour::rgb8(0xff, 0xff, 0xff),
                                      Ink::Colour::none(), Ink::Colour::none(),
                                      Ink::Colour::grey(0.75),
                                      Ink::Colour::cmykPercent(0, 85, 85, 10));
        bold.headerRows = 2;
        list.append(bold);

        TableFormat wide = makeFormat("Room to Write", Ink::Colour::grey(0.88),
                                      Ink::Colour::rgb8(0x1b, 0x20, 0x26),
                                      Ink::Colour::none(), Ink::Colour::none(),
                                      Ink::Colour::grey(0.8), Ink::Colour::grey(0.5));
        wide.headerRows = 2;
        list.append(wide);
        return list;
    }();
    return formats;
}

const TableFormat *tableFormat(const QString &name)
{
    for (const TableFormat &f : presetTableFormats())
        if (f.name == name)
            return &f;
    for (const TableFormat &f : presetCalendarFormats())
        if (f.name == name)
            return &f;
    return nullptr;
}

void applyTableFormat(Table &table, const TableFormat &format)
{
    if (table.isEmpty())
        return;
    const Ink::Stroke grid = format.gridColour.isSet()
        ? Ink::Stroke::solid(format.gridColour, format.gridWidth)
        : Ink::Stroke::none();
    const Ink::Stroke outer = format.outer && format.outerColour.isSet()
        ? Ink::Stroke::solid(format.outerColour, format.outerWidth)
        : Ink::Stroke::none();

    table.headerRows = qBound(0, format.headerRows, table.rows());
    for (int r = 0; r < table.rows(); ++r) {
        for (int c = 0; c < table.columns(); ++c) {
            Cell *one = table.mutableCell(r, c);
            if (!one)
                continue;
            const bool heading = r < table.headerRows
                || (format.firstColumnIsHeading && c == 0);
            const bool banded = !heading && format.bandFill.isSet()
                && ((r - table.headerRows) % 2) == 1;
            if (heading)
                one->fill = format.headerFill.isSet() ? Ink::Fill::solid(format.headerFill)
                                                      : Ink::Fill::none();
            else if (banded)
                one->fill = Ink::Fill::solid(format.bandFill);
            else
                one->fill = format.bodyFill.isSet() ? Ink::Fill::solid(format.bodyFill)
                                                    : Ink::Fill::none();

            // The text colour and weight are part of the format, so they are
            // applied to the cell's runs: that is what makes a white heading
            // on a dark fill readable after the format changes.
            const Ink::Colour text = heading && format.headerText.isSet() ? format.headerText
                                                                         : format.bodyText;
            for (Text::Paragraph &p : one->paragraphs) {
                Text::CharFormat change;
                if (text.isSet())
                    change.colour = text;
                if (heading && format.headerBold)
                    change.bold = true;
                else if (!heading)
                    change.bold = false;
                for (Text::Run &run : p.runs)
                    run.format = run.format.mergedWith(change);
                p.normalise();
            }

            one->borderTop = r == 0 ? outer
                                    : (format.insideHorizontal ? grid : Ink::Stroke::none());
            one->borderBottom = r == table.rows() - 1
                ? outer
                : (format.insideHorizontal ? grid : Ink::Stroke::none());
            one->borderLeft = c == 0 ? outer
                                     : (format.insideVertical ? grid : Ink::Stroke::none());
            one->borderRight = c == table.columns() - 1
                ? outer
                : (format.insideVertical ? grid : Ink::Stroke::none());
        }
    }
    table.formatName = format.name;
}

TableFormat formatFromTable(const Table &table, const QString &name)
{
    TableFormat format;
    format.name = name;
    format.builtIn = false;
    format.headerRows = qMax(table.headerRows, table.rows() > 1 ? 1 : 0);
    if (table.isEmpty())
        return format;
    const Cell &heading = table.cell(0, 0);
    format.headerFill = heading.fill.colour();
    format.headerText = heading.paragraphs.isEmpty()
        ? Ink::Colour::none()
        : heading.paragraphs.first().formatAt(0).colour.value_or(Ink::Colour::none());
    format.headerBold = heading.paragraphs.isEmpty()
        ? true
        : heading.paragraphs.first().formatAt(0).bold.value_or(false);
    const int bodyRow = qMin(format.headerRows, table.rows() - 1);
    const Cell &body = table.cell(bodyRow, 0);
    format.bodyFill = body.fill.colour();
    if (table.rows() > bodyRow + 1)
        format.bandFill = table.cell(bodyRow + 1, 0).fill.colour();
    if (format.bandFill == format.bodyFill)
        format.bandFill = Ink::Colour::none();
    format.gridColour = body.borderBottom.isSet() ? body.borderBottom.colour()
                                                  : Ink::Colour::none();
    format.gridWidth = body.borderBottom.isSet() ? body.borderBottom.width : 0.5;
    format.insideHorizontal = body.borderBottom.isSet();
    format.insideVertical = body.borderRight.isSet()
        || table.cell(bodyRow, qMin(1, table.columns() - 1)).borderLeft.isSet();
    const Cell &corner = table.cell(0, 0);
    format.outer = corner.borderTop.isSet();
    format.outerColour = corner.borderTop.isSet() ? corner.borderTop.colour()
                                                  : Ink::Colour::none();
    format.outerWidth = corner.borderTop.isSet() ? corner.borderTop.width : 1.0;
    return format;
}

QJsonObject TableFormat::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("headerRows")] = headerRows;
    o[QStringLiteral("firstColumnIsHeading")] = firstColumnIsHeading;
    o[QStringLiteral("headerFill")] = headerFill.toJson();
    o[QStringLiteral("headerText")] = headerText.toJson();
    o[QStringLiteral("headerBold")] = headerBold;
    o[QStringLiteral("bodyFill")] = bodyFill.toJson();
    o[QStringLiteral("bandFill")] = bandFill.toJson();
    o[QStringLiteral("bodyText")] = bodyText.toJson();
    o[QStringLiteral("gridColour")] = gridColour.toJson();
    o[QStringLiteral("gridWidth")] = gridWidth;
    o[QStringLiteral("insideHorizontal")] = insideHorizontal;
    o[QStringLiteral("insideVertical")] = insideVertical;
    o[QStringLiteral("outerColour")] = outerColour.toJson();
    o[QStringLiteral("outerWidth")] = outerWidth;
    o[QStringLiteral("outer")] = outer;
    return o;
}

TableFormat TableFormat::fromJson(const QJsonObject &o)
{
    TableFormat f;
    f.name = o.value(QStringLiteral("name")).toString();
    f.builtIn = false; // a format read from a file is the user's own
    f.headerRows = o.value(QStringLiteral("headerRows")).toInt(1);
    f.firstColumnIsHeading = o.value(QStringLiteral("firstColumnIsHeading")).toBool(false);
    f.headerFill = Ink::Colour::fromJson(o.value(QStringLiteral("headerFill")));
    f.headerText = Ink::Colour::fromJson(o.value(QStringLiteral("headerText")));
    f.headerBold = o.value(QStringLiteral("headerBold")).toBool(true);
    f.bodyFill = Ink::Colour::fromJson(o.value(QStringLiteral("bodyFill")));
    f.bandFill = Ink::Colour::fromJson(o.value(QStringLiteral("bandFill")));
    f.bodyText = Ink::Colour::fromJson(o.value(QStringLiteral("bodyText")));
    f.gridColour = Ink::Colour::fromJson(o.value(QStringLiteral("gridColour")));
    f.gridWidth = o.value(QStringLiteral("gridWidth")).toDouble(0.5);
    f.insideHorizontal = o.value(QStringLiteral("insideHorizontal")).toBool(true);
    f.insideVertical = o.value(QStringLiteral("insideVertical")).toBool(true);
    f.outerColour = Ink::Colour::fromJson(o.value(QStringLiteral("outerColour")));
    f.outerWidth = o.value(QStringLiteral("outerWidth")).toDouble(1.0);
    f.outer = o.value(QStringLiteral("outer")).toBool(true);
    return f;
}

// --------------------------------------------------- text in, text out ---

Table tableFromText(const QString &text, Delimiter delimiter, int columns, double width)
{
    const QStringList lines =
        text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")), Qt::SkipEmptyParts);
    QVector<QStringList> grid;
    if (delimiter == Delimiter::Paragraph) {
        columns = qMax(1, columns);
        QStringList row;
        for (const QString &line : lines) {
            row.append(line.trimmed());
            if (row.size() == columns) {
                grid.append(row);
                row.clear();
            }
        }
        if (!row.isEmpty()) {
            while (row.size() < columns)
                row.append(QString());
            grid.append(row);
        }
    } else {
        const QChar separator = delimiter == Delimiter::Tab
            ? QLatin1Char('\t')
            : (delimiter == Delimiter::Comma ? QLatin1Char(',') : QLatin1Char(';'));
        for (const QString &line : lines)
            grid.append(line.split(separator));
    }
    if (grid.isEmpty())
        grid.append(QStringList{QString()});

    int widest = 1;
    for (const QStringList &row : grid)
        widest = qMax(widest, int(row.size()));

    Table table = Table::plain(grid.size(), widest,
                               width > 0 ? width / widest : 96.0, 20.0);
    for (int r = 0; r < grid.size(); ++r)
        for (int c = 0; c < grid.at(r).size(); ++c)
            if (Cell *one = table.mutableCell(r, c))
                one->setText(grid.at(r).at(c).trimmed());
    return table;
}

QString textFromTable(const Table &table, Delimiter delimiter)
{
    const QChar separator = delimiter == Delimiter::Tab
        ? QLatin1Char('\t')
        : (delimiter == Delimiter::Comma
               ? QLatin1Char(',')
               : (delimiter == Delimiter::Semicolon ? QLatin1Char(';') : QLatin1Char('\n')));
    QStringList lines;
    for (int r = 0; r < table.rows(); ++r) {
        QStringList row;
        for (int c = 0; c < table.columns(); ++c) {
            if (table.cell(r, c).isCovered())
                continue;
            row.append(table.displayText(r, c));
        }
        if (delimiter == Delimiter::Paragraph)
            lines.append(row);
        else
            lines.append(row.join(separator));
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace Content

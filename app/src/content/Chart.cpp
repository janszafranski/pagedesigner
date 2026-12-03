#include "Chart.h"

#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QJsonArray>
#include <QLocale>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace Content {

namespace {

/** The label width a chart has to leave room for, measured rather than
 *  guessed. A fixed 40pt gutter looks right until an axis reads in millions.
 *  The face is the application's own default, which is what the renderer sets
 *  before it draws the labels. */
double textWidth(const QString &text, double pointSize)
{
    QFont font(QStringLiteral("Noto Sans"));
    font.setPointSizeF(qMax(1.0, pointSize));
    return QFontMetricsF(font).horizontalAdvance(text);
}

double textHeight(double pointSize)
{
    QFont font(QStringLiteral("Noto Sans"));
    font.setPointSizeF(qMax(1.0, pointSize));
    return QFontMetricsF(font).height();
}

/** A number as an axis label. */
QString axisLabel(double value, const Axis &axis)
{
    const QLocale locale;
    switch (axis.format) {
    case CellFormat::Percentage:
        return locale.toString(value * 100.0, 'f', axis.decimals) + QLatin1Char('%');
    case CellFormat::Currency:
        return locale.currencySymbol(QLocale::CurrencySymbol)
            + locale.toString(value, 'f', axis.decimals);
    case CellFormat::Number:
        return locale.toString(value, 'f', axis.decimals);
    case CellFormat::General:
    case CellFormat::Date:
    case CellFormat::Time:
    case CellFormat::Text:
        break;
    }
    // A sensible number of figures for a scale: whole numbers when the
    // interval is whole, otherwise enough decimals to tell two ticks apart.
    if (qFuzzyCompare(value + 1.0, std::round(value) + 1.0))
        return locale.toString(std::round(value), 'f', 0);
    return locale.toString(value, 'g', 4);
}

/** A round interval that gives between four and ten ticks over @a span —
 *  1, 2, 5 and their powers of ten, which is what every readable axis uses. */
double niceInterval(double span, int wanted = 6)
{
    if (span <= 0 || wanted <= 0)
        return 1;
    const double rough = span / wanted;
    const double magnitude = std::pow(10.0, std::floor(std::log10(rough)));
    const double normalised = rough / magnitude;
    double step = 10.0;
    if (normalised <= 1.0)
        step = 1.0;
    else if (normalised <= 2.0)
        step = 2.0;
    else if (normalised <= 5.0)
        step = 5.0;
    return step * magnitude;
}

/** The value range a chart's axis has to cover. Includes zero for the bar and
 *  column types, because a bar chart whose axis starts at 40 lies about the
 *  proportions it is drawing. */
void valueRange(const Chart &chart, const QVector<Series> &series, bool secondary,
                double *minimum, double *maximum)
{
    double low = 0;
    double high = 0;
    bool any = false;
    const bool stacked = isStacked(chart.type);
    if (stacked) {
        // A stack's extent is the sum per category, not the largest value.
        int points = 0;
        for (const Series &s : series)
            points = qMax(points, int(s.values.size()));
        for (int p = 0; p < points; ++p) {
            double positive = 0;
            double negative = 0;
            for (const Series &s : series) {
                if (!s.visible || s.secondaryAxis != secondary)
                    continue;
                const double v = s.values.value(p, 0.0);
                v >= 0 ? positive += v : negative += v;
                any = true;
            }
            low = qMin(low, negative);
            high = qMax(high, positive);
        }
    } else {
        for (const Series &s : series) {
            if (!s.visible || s.secondaryAxis != secondary)
                continue;
            for (double v : s.values) {
                low = any ? qMin(low, v) : qMin(0.0, v);
                high = any ? qMax(high, v) : v;
                any = true;
            }
        }
    }
    if (!any) {
        *minimum = 0;
        *maximum = 1;
        return;
    }
    // Bars and columns are measured from zero; a line chart may start where
    // its data does, which is the only honest way to show a small variation
    // in a large number.
    const bool fromZero = chart.type == ChartType::Column || chart.type == ChartType::Bar
        || chart.type == ChartType::StackedColumn || chart.type == ChartType::StackedBar
        || chart.type == ChartType::Area || chart.type == ChartType::Mixed;
    if (fromZero) {
        low = qMin(0.0, low);
        high = qMax(0.0, high);
    }
    if (qFuzzyCompare(low + 1.0, high + 1.0)) {
        // One distinct value: give it room above and below so it is not a line
        // along the axis.
        high = low + (qFuzzyIsNull(low) ? 1.0 : qAbs(low) * 0.5);
        if (fromZero)
            low = qMin(0.0, low);
    }
    const double step = niceInterval(high - low);
    *minimum = std::floor(low / step) * step;
    *maximum = std::ceil(high / step) * step;
    if (qFuzzyCompare(*minimum + 1.0, *maximum + 1.0))
        *maximum = *minimum + step;
}

/** The x range for a scatter or bubble chart, which plots pairs. */
void xRange(const QVector<Series> &series, double *minimum, double *maximum)
{
    double low = 0;
    double high = 0;
    bool any = false;
    for (const Series &s : series) {
        if (!s.visible)
            continue;
        for (double v : s.seconds) {
            low = any ? qMin(low, v) : v;
            high = any ? qMax(high, v) : v;
            any = true;
        }
    }
    if (!any || qFuzzyCompare(low + 1.0, high + 1.0)) {
        *minimum = any ? low - 1 : 0;
        *maximum = any ? high + 1 : 1;
        return;
    }
    const double step = niceInterval(high - low);
    *minimum = std::floor(low / step) * step;
    *maximum = std::ceil(high / step) * step;
}

double numberOf(const QString &text, bool *ok)
{
    return Formula::Value::fromText(text).toNumber(ok);
}

} // namespace

// ------------------------------------------------------------- the tokens ---

QString chartTypeToken(ChartType type)
{
    switch (type) {
    case ChartType::Column: return QStringLiteral("column");
    case ChartType::StackedColumn: return QStringLiteral("stacked-column");
    case ChartType::Bar: return QStringLiteral("bar");
    case ChartType::StackedBar: return QStringLiteral("stacked-bar");
    case ChartType::Line: return QStringLiteral("line");
    case ChartType::Area: return QStringLiteral("area");
    case ChartType::Pie: return QStringLiteral("pie");
    case ChartType::Doughnut: return QStringLiteral("doughnut");
    case ChartType::Scatter: return QStringLiteral("scatter");
    case ChartType::Bubble: return QStringLiteral("bubble");
    case ChartType::Radar: return QStringLiteral("radar");
    case ChartType::Mixed: return QStringLiteral("mixed");
    }
    return QStringLiteral("column");
}

ChartType chartTypeFromToken(const QString &token, bool *ok)
{
    if (ok)
        *ok = true;
    const QString t = token.toLower();
    if (t == QLatin1String("stacked-column")) return ChartType::StackedColumn;
    if (t == QLatin1String("bar")) return ChartType::Bar;
    if (t == QLatin1String("stacked-bar")) return ChartType::StackedBar;
    if (t == QLatin1String("line")) return ChartType::Line;
    if (t == QLatin1String("area")) return ChartType::Area;
    if (t == QLatin1String("pie")) return ChartType::Pie;
    if (t == QLatin1String("doughnut")) return ChartType::Doughnut;
    if (t == QLatin1String("scatter")) return ChartType::Scatter;
    if (t == QLatin1String("bubble")) return ChartType::Bubble;
    if (t == QLatin1String("radar")) return ChartType::Radar;
    if (t == QLatin1String("mixed")) return ChartType::Mixed;
    if (t != QLatin1String("column") && ok)
        *ok = false;
    return ChartType::Column;
}

QString chartTypeName(ChartType type)
{
    switch (type) {
    case ChartType::Column: return QStringLiteral("Column");
    case ChartType::StackedColumn: return QStringLiteral("Stacked Column");
    case ChartType::Bar: return QStringLiteral("Bar");
    case ChartType::StackedBar: return QStringLiteral("Stacked Bar");
    case ChartType::Line: return QStringLiteral("Line");
    case ChartType::Area: return QStringLiteral("Area");
    case ChartType::Pie: return QStringLiteral("Pie");
    case ChartType::Doughnut: return QStringLiteral("Doughnut");
    case ChartType::Scatter: return QStringLiteral("Scatter");
    case ChartType::Bubble: return QStringLiteral("Bubble");
    case ChartType::Radar: return QStringLiteral("Radar");
    case ChartType::Mixed: return QStringLiteral("Mixed");
    }
    return QStringLiteral("Column");
}

bool hasAxes(ChartType type)
{
    return type != ChartType::Pie && type != ChartType::Doughnut && type != ChartType::Radar;
}

bool isStacked(ChartType type)
{
    return type == ChartType::StackedColumn || type == ChartType::StackedBar;
}

bool isXY(ChartType type)
{
    return type == ChartType::Scatter || type == ChartType::Bubble;
}

QString legendPositionToken(LegendPosition position)
{
    switch (position) {
    case LegendPosition::None: return QStringLiteral("none");
    case LegendPosition::Top: return QStringLiteral("top");
    case LegendPosition::Bottom: return QStringLiteral("bottom");
    case LegendPosition::Left: return QStringLiteral("left");
    case LegendPosition::Right: return QStringLiteral("right");
    }
    return QStringLiteral("right");
}

LegendPosition legendPositionFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("none")) return LegendPosition::None;
    if (t == QLatin1String("top")) return LegendPosition::Top;
    if (t == QLatin1String("bottom")) return LegendPosition::Bottom;
    if (t == QLatin1String("left")) return LegendPosition::Left;
    return LegendPosition::Right;
}

QString legendPositionName(LegendPosition position)
{
    const QString token = legendPositionToken(position);
    return token.left(1).toUpper() + token.mid(1);
}

// -------------------------------------------------------------- the model ---

QJsonObject SeriesOverride::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("index")] = index;
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    if (colour.isSet())
        o[QStringLiteral("colour")] = colour.toJson();
    if (hasType)
        o[QStringLiteral("type")] = chartTypeToken(type);
    if (secondaryAxis)
        o[QStringLiteral("secondaryAxis")] = true;
    if (!visible)
        o[QStringLiteral("visible")] = false;
    if (order >= 0)
        o[QStringLiteral("order")] = order;
    return o;
}

SeriesOverride SeriesOverride::fromJson(const QJsonObject &o)
{
    SeriesOverride s;
    s.index = o.value(QStringLiteral("index")).toInt(0);
    s.name = o.value(QStringLiteral("name")).toString();
    if (o.contains(QStringLiteral("colour")))
        s.colour = Ink::Colour::fromJson(o.value(QStringLiteral("colour")));
    s.hasType = o.contains(QStringLiteral("type"));
    if (s.hasType)
        s.type = chartTypeFromToken(o.value(QStringLiteral("type")).toString());
    s.secondaryAxis = o.value(QStringLiteral("secondaryAxis")).toBool(false);
    s.visible = o.value(QStringLiteral("visible")).toBool(true);
    s.order = o.value(QStringLiteral("order")).toInt(-1);
    return s;
}

QJsonObject Axis::toJson() const
{
    QJsonObject o;
    if (!title.isEmpty())
        o[QStringLiteral("title")] = title;
    if (!automatic) {
        o[QStringLiteral("automatic")] = false;
        o[QStringLiteral("minimum")] = minimum;
        o[QStringLiteral("maximum")] = maximum;
    }
    if (interval > 0)
        o[QStringLiteral("interval")] = interval;
    if (logarithmic)
        o[QStringLiteral("logarithmic")] = true;
    if (!labels)
        o[QStringLiteral("labels")] = false;
    if (!tickMarks)
        o[QStringLiteral("tickMarks")] = false;
    if (format != CellFormat::General) {
        o[QStringLiteral("format")] = cellFormatToken(format);
        o[QStringLiteral("decimals")] = decimals;
    }
    return o;
}

Axis Axis::fromJson(const QJsonObject &o)
{
    Axis a;
    a.title = o.value(QStringLiteral("title")).toString();
    a.automatic = o.value(QStringLiteral("automatic")).toBool(true);
    a.minimum = o.value(QStringLiteral("minimum")).toDouble(0);
    a.maximum = o.value(QStringLiteral("maximum")).toDouble(100);
    a.interval = o.value(QStringLiteral("interval")).toDouble(0);
    a.logarithmic = o.value(QStringLiteral("logarithmic")).toBool(false);
    a.labels = o.value(QStringLiteral("labels")).toBool(true);
    a.tickMarks = o.value(QStringLiteral("tickMarks")).toBool(true);
    a.format = cellFormatFromToken(o.value(QStringLiteral("format")).toString());
    a.decimals = o.value(QStringLiteral("decimals")).toInt(0);
    return a;
}

Chart Chart::placeholder()
{
    Chart chart;
    // `X9` p. 72: "sample data automatically added to the Chart Data tab …
    // Series 1, 2, and 3; and 1, 2, 3, 4". Our own figures, and a shape that
    // makes a column chart look like one at a glance.
    chart.data = {
        {QString(), QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"),
         QStringLiteral("4")},
        {QStringLiteral("Series 1"), QStringLiteral("27"), QStringLiteral("42"),
         QStringLiteral("35"), QStringLiteral("58")},
        {QStringLiteral("Series 2"), QStringLiteral("18"), QStringLiteral("31"),
         QStringLiteral("44"), QStringLiteral("39")},
        {QStringLiteral("Series 3"), QStringLiteral("9"), QStringLiteral("22"),
         QStringLiteral("17"), QStringLiteral("30")},
    };
    return chart;
}

QVector<QStringList> Chart::grid(const Table *table) const
{
    QVector<QStringList> out;
    if (!sourceTable.isEmpty() && table) {
        for (int r = 0; r < table->rows(); ++r) {
            QStringList line;
            for (int c = 0; c < table->columns(); ++c)
                line.append(table->displayText(r, c));
            out.append(line);
        }
    } else {
        out = data;
    }

    Formula::Area area;
    if (!range.isEmpty() && Formula::parseArea(range, &area)) {
        QVector<QStringList> cut;
        for (int r = area.from.row; r <= area.to.row && r < out.size(); ++r) {
            if (r < 0)
                continue;
            QStringList line;
            for (int c = area.from.column; c <= area.to.column; ++c)
                line.append(out.at(r).value(c));
            cut.append(line);
        }
        out = cut;
    }
    return out;
}

QStringList Chart::categories(const Table *table) const
{
    const QVector<QStringList> cells = grid(table);
    if (cells.isEmpty())
        return {};
    QStringList names;
    if (seriesInRows) {
        // Series run across, so the categories are the column headings.
        const QStringList &first = cells.first();
        const int from = firstColumnIsHeader ? 1 : 0;
        if (firstRowIsHeader) {
            for (int c = from; c < first.size(); ++c)
                names.append(first.at(c));
        } else {
            for (int c = from; c < first.size(); ++c)
                names.append(QString::number(c - from + 1));
        }
    } else {
        const int from = firstRowIsHeader ? 1 : 0;
        for (int r = from; r < cells.size(); ++r) {
            if (firstColumnIsHeader)
                names.append(cells.at(r).value(0));
            else
                names.append(QString::number(r - from + 1));
        }
    }
    return names;
}

QVector<Series> Chart::series(const Table *table) const
{
    const QVector<QStringList> cells = grid(table);
    QVector<Series> out;
    if (cells.isEmpty())
        return out;

    if (seriesInRows) {
        const int from = firstRowIsHeader ? 1 : 0;
        for (int r = from; r < cells.size(); ++r) {
            Series s;
            const QStringList &line = cells.at(r);
            int c = 0;
            if (firstColumnIsHeader) {
                s.name = line.value(0);
                c = 1;
            }
            if (s.name.isEmpty())
                s.name = QStringLiteral("Series %1").arg(r - from + 1);
            for (; c < line.size(); ++c) {
                bool ok = false;
                const double v = numberOf(line.at(c), &ok);
                s.values.append(ok ? v : 0.0);
            }
            out.append(s);
        }
    } else {
        int columns = 0;
        for (const QStringList &line : cells)
            columns = qMax(columns, int(line.size()));
        const int from = firstColumnIsHeader ? 1 : 0;
        for (int c = from; c < columns; ++c) {
            Series s;
            int r = 0;
            if (firstRowIsHeader) {
                s.name = cells.first().value(c);
                r = 1;
            }
            if (s.name.isEmpty())
                s.name = QStringLiteral("Series %1").arg(c - from + 1);
            for (; r < cells.size(); ++r) {
                bool ok = false;
                const double v = numberOf(cells.at(r).value(c), &ok);
                s.values.append(ok ? v : 0.0);
            }
            out.append(s);
        }
    }

    // Scatter and Bubble read pairs: the first series is the x values and
    // every other series is plotted against it, which is what makes a chart of
    // two columns an XY plot rather than two lines.
    if (isXY(type) && out.size() >= 2) {
        const QVector<double> x = out.first().values;
        QVector<Series> pairs;
        for (int i = 1; i < out.size(); ++i) {
            Series s = out.at(i);
            s.seconds = x;
            pairs.append(s);
        }
        out = pairs;
    }

    for (int i = 0; i < out.size(); ++i) {
        out[i].colour = seriesColour(i);
        out[i].type = type == ChartType::Mixed
            ? (i == 0 ? ChartType::Column : ChartType::Line)
            : type;
    }
    for (const SeriesOverride &o : overrides) {
        if (o.index < 0 || o.index >= out.size())
            continue;
        Series &s = out[o.index];
        if (!o.name.isEmpty())
            s.name = o.name;
        if (o.colour.isSet())
            s.colour = o.colour;
        if (o.hasType)
            s.type = o.type;
        s.secondaryAxis = o.secondaryAxis;
        s.visible = o.visible;
    }

    // The panel's Plot Order. A stable sort, so the series the user has said
    // nothing about keep the order the grid gave them.
    QVector<int> order;
    for (int i = 0; i < out.size(); ++i)
        order.append(i);
    QHash<int, int> explicitOrder;
    for (const SeriesOverride &o : overrides)
        if (o.order >= 0)
            explicitOrder.insert(o.index, o.order);
    if (!explicitOrder.isEmpty()) {
        // A series the panel has given a position to plots at that position; a
        // series it has said nothing about keeps the place the grid gave it,
        // and gives way to an ordered series that wants the same one — which
        // is the only reading of "plot this one first" that does what it says.
        const auto position = [&explicitOrder](int index) {
            return explicitOrder.contains(index) ? double(explicitOrder.value(index))
                                                 : index + 0.5;
        };
        std::stable_sort(order.begin(), order.end(), [&position](int a, int b) {
            return position(a) < position(b);
        });
        QVector<Series> sorted;
        for (int i : order)
            sorted.append(out.at(i));
        out = sorted;
    }
    return out;
}

Ink::Colour Chart::seriesColour(int index)
{
    // Eight inks that stay apart in CMYK and in greyscale, so a chart printed
    // in one colour is still readable — which is why they are not simply a hue
    // wheel. Defined in CMYK because a chart in a print publication separates.
    static const QVector<Ink::Colour> wheel = {
        Ink::Colour::cmykPercent(85, 45, 0, 5),   // deep blue
        Ink::Colour::cmykPercent(0, 70, 85, 0),   // orange
        Ink::Colour::cmykPercent(65, 5, 80, 10),  // green
        Ink::Colour::cmykPercent(10, 85, 30, 10), // crimson
        Ink::Colour::cmykPercent(55, 60, 0, 0),   // violet
        Ink::Colour::cmykPercent(70, 25, 25, 55), // slate
        Ink::Colour::cmykPercent(0, 30, 90, 0),   // amber
        Ink::Colour::cmykPercent(80, 10, 35, 0),  // teal
    };
    if (index < 0)
        index = 0;
    return wheel.at(index % wheel.size());
}

QJsonObject Chart::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("type")] = chartTypeToken(type);
    if (!styleName.isEmpty())
        o[QStringLiteral("style")] = styleName;
    if (!title.isEmpty())
        o[QStringLiteral("title")] = title;
    if (!sourceTable.isEmpty())
        o[QStringLiteral("sourceTable")] = sourceTable;
    if (!data.isEmpty()) {
        QJsonArray rows;
        for (const QStringList &line : data) {
            QJsonArray row;
            for (const QString &cell : line)
                row.append(cell);
            rows.append(row);
        }
        o[QStringLiteral("data")] = rows;
    }
    if (!range.isEmpty())
        o[QStringLiteral("range")] = range;
    o[QStringLiteral("seriesInRows")] = seriesInRows;
    o[QStringLiteral("firstRowIsHeader")] = firstRowIsHeader;
    o[QStringLiteral("firstColumnIsHeader")] = firstColumnIsHeader;
    o[QStringLiteral("legend")] = legendPositionToken(legend);
    if (dataLabels)
        o[QStringLiteral("dataLabels")] = true;
    if (!gridlines)
        o[QStringLiteral("gridlines")] = false;
    if (axisTitles)
        o[QStringLiteral("axisTitles")] = true;
    o[QStringLiteral("categoryAxis")] = categoryAxis.toJson();
    o[QStringLiteral("valueAxis")] = valueAxis.toJson();
    o[QStringLiteral("secondaryAxis")] = secondaryAxis.toJson();
    if (!overrides.isEmpty()) {
        QJsonArray array;
        for (const SeriesOverride &s : overrides)
            array.append(s.toJson());
        o[QStringLiteral("series")] = array;
    }
    return o;
}

Chart Chart::fromJson(const QJsonObject &o)
{
    Chart chart;
    chart.type = chartTypeFromToken(o.value(QStringLiteral("type")).toString());
    chart.styleName = o.value(QStringLiteral("style")).toString();
    chart.title = o.value(QStringLiteral("title")).toString();
    chart.sourceTable = o.value(QStringLiteral("sourceTable")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("data")).toArray()) {
        QStringList line;
        for (const QJsonValue &c : v.toArray())
            line.append(c.toString());
        chart.data.append(line);
    }
    chart.range = o.value(QStringLiteral("range")).toString();
    chart.seriesInRows = o.value(QStringLiteral("seriesInRows")).toBool(true);
    chart.firstRowIsHeader = o.value(QStringLiteral("firstRowIsHeader")).toBool(true);
    chart.firstColumnIsHeader = o.value(QStringLiteral("firstColumnIsHeader")).toBool(true);
    chart.legend = legendPositionFromToken(o.value(QStringLiteral("legend")).toString());
    chart.dataLabels = o.value(QStringLiteral("dataLabels")).toBool(false);
    chart.gridlines = o.value(QStringLiteral("gridlines")).toBool(true);
    chart.axisTitles = o.value(QStringLiteral("axisTitles")).toBool(false);
    chart.categoryAxis = Axis::fromJson(o.value(QStringLiteral("categoryAxis")).toObject());
    chart.valueAxis = Axis::fromJson(o.value(QStringLiteral("valueAxis")).toObject());
    chart.secondaryAxis = Axis::fromJson(o.value(QStringLiteral("secondaryAxis")).toObject());
    for (const QJsonValue &v : o.value(QStringLiteral("series")).toArray())
        chart.overrides.append(SeriesOverride::fromJson(v.toObject()));
    return chart;
}

// ------------------------------------------------------------- the layout ---

ChartLayout layout(const Chart &chart, const QVector<Series> &allSeries,
                   const QStringList &categories, const QRectF &box, double pointSize)
{
    ChartLayout out;
    const double line = textHeight(pointSize);
    const double pad = qMax(2.0, line * 0.4);

    QVector<Series> series;
    for (const Series &s : allSeries)
        if (s.visible)
            series.append(s);

    int points = 0;
    for (const Series &s : series)
        points = qMax(points, int(s.values.size()));
    out.isEmpty = series.isEmpty() || points == 0;

    QRectF area = box.adjusted(pad, pad, -pad, -pad);
    if (area.width() <= 1 || area.height() <= 1) {
        out.plot = area;
        return out;
    }

    // The title, across the top.
    if (!chart.title.isEmpty()) {
        const double height = textHeight(pointSize * 1.3) + pad;
        out.titleRect = QRectF(area.left(), area.top(), area.width(), height);
        out.title = chart.title;
        area.setTop(area.top() + height);
    }

    // The legend, on whichever side it was put. Measured off the longest
    // series name, because a legend that clipped its own labels would be
    // worse than none.
    if (chart.legend != LegendPosition::None && !series.isEmpty()) {
        double widest = 0;
        for (const Series &s : series)
            widest = qMax(widest, textWidth(s.name, pointSize));
        const double swatch = line * 0.7;
        const double entryHeight = line + pad * 0.5;
        switch (chart.legend) {
        case LegendPosition::Right:
        case LegendPosition::Left: {
            const double width = qMin(area.width() * 0.4, swatch + pad + widest + pad);
            out.legendRect = chart.legend == LegendPosition::Right
                ? QRectF(area.right() - width, area.top(), width, area.height())
                : QRectF(area.left(), area.top(), width, area.height());
            if (chart.legend == LegendPosition::Right)
                area.setRight(area.right() - width - pad);
            else
                area.setLeft(area.left() + width + pad);
            double y = out.legendRect.top()
                + qMax(0.0, (out.legendRect.height() - entryHeight * series.size()) / 2);
            for (int i = 0; i < series.size(); ++i) {
                ChartLegendEntry entry;
                entry.series = i;
                entry.text = series.at(i).name;
                entry.colour = series.at(i).colour;
                entry.swatch = QRectF(out.legendRect.left(), y + (entryHeight - swatch) / 2,
                                      swatch, swatch);
                entry.label = QRectF(out.legendRect.left() + swatch + pad, y,
                                     out.legendRect.width() - swatch - pad, entryHeight);
                out.legend.append(entry);
                y += entryHeight;
            }
            break;
        }
        case LegendPosition::Top:
        case LegendPosition::Bottom: {
            const double height = entryHeight;
            out.legendRect = chart.legend == LegendPosition::Top
                ? QRectF(area.left(), area.top(), area.width(), height)
                : QRectF(area.left(), area.bottom() - height, area.width(), height);
            if (chart.legend == LegendPosition::Top)
                area.setTop(area.top() + height + pad);
            else
                area.setBottom(area.bottom() - height - pad);
            double total = 0;
            for (const Series &s : series)
                total += swatch + pad * 0.5 + textWidth(s.name, pointSize) + pad;
            double x = out.legendRect.left() + qMax(0.0, (out.legendRect.width() - total) / 2);
            for (int i = 0; i < series.size(); ++i) {
                ChartLegendEntry entry;
                entry.series = i;
                entry.text = series.at(i).name;
                entry.colour = series.at(i).colour;
                entry.swatch = QRectF(x, out.legendRect.top() + (height - swatch) / 2, swatch,
                                      swatch);
                const double width = textWidth(entry.text, pointSize);
                entry.label = QRectF(x + swatch + pad * 0.5, out.legendRect.top(), width, height);
                out.legend.append(entry);
                x += swatch + pad * 0.5 + width + pad;
            }
            break;
        }
        case LegendPosition::None:
            break;
        }
    }

    const bool axes = hasAxes(chart.type);
    double low = 0;
    double high = 1;
    if (axes) {
        if (chart.valueAxis.automatic)
            valueRange(chart, series, false, &low, &high);
        else {
            low = chart.valueAxis.minimum;
            high = chart.valueAxis.maximum;
        }
        if (qFuzzyCompare(low + 1.0, high + 1.0))
            high = low + 1;
    }

    // The axis gutters: measured off the widest label, as the legend was.
    double leftGutter = 0;
    double bottomGutter = 0;
    const bool horizontal = chart.type == ChartType::Bar || chart.type == ChartType::StackedBar;
    const double step = chart.valueAxis.interval > 0 ? chart.valueAxis.interval
                                                     : niceInterval(high - low);
    if (axes) {
        double widest = 0;
        if (chart.valueAxis.labels) {
            for (double v = low; v <= high + step * 0.001; v += step)
                widest = qMax(widest, textWidth(axisLabel(v, chart.valueAxis), pointSize));
        }
        double widestCategory = 0;
        for (const QString &name : categories)
            widestCategory = qMax(widestCategory, textWidth(name, pointSize));

        if (horizontal) {
            leftGutter = widestCategory + pad;
            bottomGutter = chart.valueAxis.labels ? line + pad : pad;
        } else {
            leftGutter = chart.valueAxis.labels ? widest + pad : pad;
            bottomGutter = line + pad;
        }
        if (chart.axisTitles) {
            if (!chart.valueAxis.title.isEmpty())
                leftGutter += line;
            if (!chart.categoryAxis.title.isEmpty())
                bottomGutter += line;
        }
        leftGutter = qMin(leftGutter, area.width() * 0.5);
        bottomGutter = qMin(bottomGutter, area.height() * 0.5);
    }

    out.plot = QRectF(area.left() + leftGutter, area.top(), area.width() - leftGutter,
                      area.height() - bottomGutter);
    if (out.plot.width() <= 1 || out.plot.height() <= 1 || out.isEmpty)
        return out;

    if (chart.axisTitles && axes) {
        if (!chart.valueAxis.title.isEmpty()) {
            out.valueTitle = chart.valueAxis.title;
            out.valueTitleRect = QRectF(area.left(), out.plot.top(), line, out.plot.height());
        }
        if (!chart.categoryAxis.title.isEmpty()) {
            out.categoryTitle = chart.categoryAxis.title;
            out.categoryTitleRect =
                QRectF(out.plot.left(), area.bottom() - line, out.plot.width(), line);
        }
    }

    // --- the axes -------------------------------------------------------
    const auto valueToY = [&](double v) {
        return out.plot.bottom() - (v - low) / (high - low) * out.plot.height();
    };
    const auto valueToX = [&](double v) {
        return out.plot.left() + (v - low) / (high - low) * out.plot.width();
    };

    if (axes) {
        for (double v = low; v <= high + step * 0.001; v += step) {
            ChartTick tick;
            tick.label = chart.valueAxis.labels ? axisLabel(v, chart.valueAxis) : QString();
            if (horizontal) {
                const double x = valueToX(v);
                tick.at = QPointF(x, out.plot.bottom());
                tick.gridline = QLineF(x, out.plot.top(), x, out.plot.bottom());
                tick.tick = QLineF(x, out.plot.bottom(), x, out.plot.bottom() + pad * 0.6);
            } else {
                const double y = valueToY(v);
                tick.at = QPointF(out.plot.left(), y);
                tick.gridline = QLineF(out.plot.left(), y, out.plot.right(), y);
                tick.tick = QLineF(out.plot.left() - pad * 0.6, y, out.plot.left(), y);
            }
            out.valueTicks.append(tick);
        }
        const double zero = low <= 0 && high >= 0 ? 0 : low;
        if (horizontal) {
            out.valueAxisLine = QLineF(out.plot.left(), out.plot.bottom(), out.plot.right(),
                                       out.plot.bottom());
            out.categoryAxisLine = QLineF(valueToX(zero), out.plot.top(), valueToX(zero),
                                          out.plot.bottom());
        } else {
            out.valueAxisLine =
                QLineF(out.plot.left(), out.plot.top(), out.plot.left(), out.plot.bottom());
            out.categoryAxisLine = QLineF(out.plot.left(), valueToY(zero), out.plot.right(),
                                          valueToY(zero));
        }
    }

    // --- the plot itself -------------------------------------------------
    switch (chart.type) {
    case ChartType::Column:
    case ChartType::Bar:
    case ChartType::StackedColumn:
    case ChartType::StackedBar:
    case ChartType::Mixed: {
        const bool stacked = isStacked(chart.type);
        const double band = horizontal ? out.plot.height() / points : out.plot.width() / points;
        // 70% of the band is bars and 30% is air, which is the proportion a
        // readable bar chart uses.
        const double groupWidth = band * 0.7;
        // Which of the visible series draw as bars and which as lines, kept as
        // indices into `series` so a bar can say which series it belongs to
        // without the series having to be comparable.
        QVector<int> columnSeries;
        QVector<int> lineSeries;
        for (int i = 0; i < series.size(); ++i) {
            if (chart.type == ChartType::Mixed && series.at(i).type == ChartType::Line)
                lineSeries.append(i);
            else
                columnSeries.append(i);
        }
        const int lanes = stacked ? 1 : qMax(1, int(columnSeries.size()));
        const double barWidth = groupWidth / lanes;

        for (int p = 0; p < points; ++p) {
            double positive = 0;
            double negative = 0;
            for (int i = 0; i < columnSeries.size(); ++i) {
                const Series &s = series.at(columnSeries.at(i));
                const double v = s.values.value(p, 0.0);
                ChartBar bar;
                bar.series = columnSeries.at(i);
                bar.point = p;
                bar.value = v;
                bar.colour = s.colour;
                if (horizontal) {
                    const double bandTop = out.plot.top() + band * p + (band - groupWidth) / 2;
                    const double y = stacked ? bandTop : bandTop + barWidth * i;
                    double x0 = valueToX(stacked ? (v >= 0 ? positive : negative) : qMin(0.0, v));
                    double x1 = valueToX(stacked ? (v >= 0 ? positive + v : negative + v)
                                                 : qMax(0.0, v));
                    bar.rect = QRectF(qMin(x0, x1), y, qAbs(x1 - x0), barWidth);
                } else {
                    const double bandLeft = out.plot.left() + band * p + (band - groupWidth) / 2;
                    const double x = stacked ? bandLeft : bandLeft + barWidth * i;
                    double y0 = valueToY(stacked ? (v >= 0 ? positive : negative) : qMin(0.0, v));
                    double y1 = valueToY(stacked ? (v >= 0 ? positive + v : negative + v)
                                                 : qMax(0.0, v));
                    bar.rect = QRectF(x, qMin(y0, y1), barWidth, qAbs(y1 - y0));
                }
                if (stacked)
                    v >= 0 ? positive += v : negative += v;
                out.bars.append(bar);
                if (chart.dataLabels) {
                    const QPointF at = horizontal
                        ? QPointF(bar.rect.right() + pad * 0.5, bar.rect.center().y())
                        : QPointF(bar.rect.center().x(), bar.rect.top() - pad * 0.5);
                    out.dataLabels.append({at, axisLabel(v, chart.valueAxis)});
                }
            }
        }

        // A Mixed chart's line series ride over the columns.
        for (int index : lineSeries) {
            const Series &s = series.at(index);
            ChartLine drawn;
            drawn.series = index;
            drawn.colour = s.colour;
            for (int p = 0; p < points; ++p) {
                const double v = s.values.value(p, 0.0);
                const double centre = out.plot.left() + band * (p + 0.5);
                drawn.points.append(QPointF(centre, valueToY(v)));
            }
            out.lines.append(drawn);
        }

        for (int p = 0; p < points; ++p) {
            ChartTick tick;
            tick.label = categories.value(p);
            if (horizontal) {
                const double y = out.plot.top() + band * (p + 0.5);
                tick.at = QPointF(out.plot.left(), y);
                tick.tick = QLineF(out.plot.left() - pad * 0.6, y, out.plot.left(), y);
            } else {
                const double x = out.plot.left() + band * (p + 0.5);
                tick.at = QPointF(x, out.plot.bottom());
                tick.tick = QLineF(x, out.plot.bottom(), x, out.plot.bottom() + pad * 0.6);
            }
            out.categoryTicks.append(tick);
        }
        break;
    }

    case ChartType::Line:
    case ChartType::Area: {
        const double band = points > 1 ? out.plot.width() / (points - 1) : 0;
        for (int i = 0; i < series.size(); ++i) {
            const Series &s = series.at(i);
            ChartLine drawn;
            drawn.series = i;
            drawn.colour = s.colour;
            for (int p = 0; p < points; ++p) {
                const double x = points > 1 ? out.plot.left() + band * p
                                            : out.plot.center().x();
                const double y = valueToY(s.values.value(p, 0.0));
                drawn.points.append(QPointF(x, y));
                if (chart.dataLabels)
                    out.dataLabels.append({QPointF(x, y - pad * 0.5),
                                           axisLabel(s.values.value(p, 0.0), chart.valueAxis)});
            }
            if (chart.type == ChartType::Area && !drawn.points.isEmpty()) {
                const double base = valueToY(qBound(low, 0.0, high));
                drawn.area = drawn.points;
                drawn.area.append(QPointF(drawn.points.last().x(), base));
                drawn.area.append(QPointF(drawn.points.first().x(), base));
            }
            out.lines.append(drawn);
        }
        for (int p = 0; p < points; ++p) {
            ChartTick tick;
            tick.label = categories.value(p);
            const double x = points > 1 ? out.plot.left() + band * p : out.plot.center().x();
            tick.at = QPointF(x, out.plot.bottom());
            tick.tick = QLineF(x, out.plot.bottom(), x, out.plot.bottom() + pad * 0.6);
            out.categoryTicks.append(tick);
        }
        break;
    }

    case ChartType::Scatter:
    case ChartType::Bubble: {
        double xLow = 0;
        double xHigh = 1;
        xRange(series, &xLow, &xHigh);
        if (qFuzzyCompare(xLow + 1.0, xHigh + 1.0))
            xHigh = xLow + 1;
        const auto xToPixel = [&](double v) {
            return out.plot.left() + (v - xLow) / (xHigh - xLow) * out.plot.width();
        };
        double biggest = 0;
        if (chart.type == ChartType::Bubble)
            for (const Series &s : series)
                for (double v : s.values)
                    biggest = qMax(biggest, qAbs(v));
        for (int i = 0; i < series.size(); ++i) {
            const Series &s = series.at(i);
            ChartLine drawn;
            drawn.series = i;
            drawn.colour = s.colour;
            drawn.marksOnly = true;
            const int count = qMin(int(s.values.size()), int(s.seconds.size()));
            for (int p = 0; p < count; ++p) {
                drawn.points.append(
                    QPointF(xToPixel(s.seconds.at(p)), valueToY(s.values.at(p))));
                if (chart.type == ChartType::Bubble) {
                    const double largest = qMin(out.plot.width(), out.plot.height()) * 0.08;
                    const double radius = biggest > 0
                        ? qMax(1.0, qAbs(s.values.at(p)) / biggest * largest)
                        : 2.0;
                    drawn.radii.append(radius);
                }
            }
            out.lines.append(drawn);
        }
        // An XY chart's horizontal axis is numeric, so its ticks are values
        // rather than category names.
        const double xStep = niceInterval(xHigh - xLow);
        for (double v = xLow; v <= xHigh + xStep * 0.001; v += xStep) {
            ChartTick tick;
            tick.label = axisLabel(v, chart.categoryAxis);
            const double x = xToPixel(v);
            tick.at = QPointF(x, out.plot.bottom());
            tick.tick = QLineF(x, out.plot.bottom(), x, out.plot.bottom() + pad * 0.6);
            if (chart.gridlines)
                tick.gridline = QLineF(x, out.plot.top(), x, out.plot.bottom());
            out.categoryTicks.append(tick);
        }
        break;
    }

    case ChartType::Pie:
    case ChartType::Doughnut: {
        // One ring, from the first visible series: a pie of several series is
        // not a pie. Which series it is, is the Series panel's `visible`.
        const Series &s = series.first();
        double total = 0;
        for (double v : s.values)
            total += qAbs(v);
        const double side = qMin(out.plot.width(), out.plot.height());
        const QRectF circle(out.plot.center() - QPointF(side / 2, side / 2),
                            QSizeF(side, side));
        out.plot = circle;
        out.holeFraction = chart.type == ChartType::Doughnut ? 0.5 : 0.0;
        double angle = 90.0; // twelve o'clock, going clockwise, as a pie reads
        for (int p = 0; p < s.values.size(); ++p) {
            const double v = qAbs(s.values.at(p));
            if (total <= 0)
                break;
            ChartSlice slice;
            slice.point = p;
            slice.value = s.values.at(p);
            slice.fraction = v / total;
            slice.spanAngle = -slice.fraction * 360.0;
            slice.startAngle = angle;
            slice.colour = Chart::seriesColour(p);
            const double middle = qDegreesToRadians(angle + slice.spanAngle / 2);
            slice.labelAt = circle.center()
                + QPointF(std::cos(middle), -std::sin(middle)) * (side / 2 * 0.72);
            out.slices.append(slice);
            angle += slice.spanAngle;
            if (chart.dataLabels)
                out.dataLabels.append(
                    {slice.labelAt, QStringLiteral("%1%").arg(slice.fraction * 100, 0, 'f', 0)});
        }
        for (int p = 0; p < categories.size(); ++p) {
            ChartTick tick;
            tick.label = categories.at(p);
            tick.at = out.slices.value(p).labelAt;
            out.categoryTicks.append(tick);
        }
        break;
    }

    case ChartType::Radar: {
        const double side = qMin(out.plot.width(), out.plot.height());
        const QPointF centre = out.plot.center();
        const double radius = side / 2 * 0.85;
        double axisLow = 0;
        double axisHigh = 1;
        valueRange(chart, series, false, &axisLow, &axisHigh);
        if (qFuzzyCompare(axisLow + 1.0, axisHigh + 1.0))
            axisHigh = axisLow + 1;
        const auto at = [&](int p, double v) {
            const double turn = qDegreesToRadians(90.0 - 360.0 * p / qMax(1, points));
            const double r = (v - axisLow) / (axisHigh - axisLow) * radius;
            return centre + QPointF(std::cos(turn), -std::sin(turn)) * r;
        };
        const double ringStep = niceInterval(axisHigh - axisLow, 4);
        for (double v = axisLow + ringStep; v <= axisHigh + ringStep * 0.001; v += ringStep) {
            QVector<QPointF> ring;
            for (int p = 0; p < points; ++p)
                ring.append(at(p, v));
            if (!ring.isEmpty())
                out.radarRings.append(ring);
        }
        for (int p = 0; p < points; ++p)
            out.radarSpokes.append(QLineF(centre, at(p, axisHigh)));
        for (int i = 0; i < series.size(); ++i) {
            const Series &s = series.at(i);
            ChartLine drawn;
            drawn.series = i;
            drawn.colour = s.colour;
            for (int p = 0; p < points; ++p)
                drawn.points.append(at(p, s.values.value(p, axisLow)));
            drawn.area = drawn.points; // closed: a radar series is a polygon
            out.lines.append(drawn);
        }
        for (int p = 0; p < points; ++p) {
            ChartTick tick;
            tick.label = categories.value(p);
            tick.at = at(p, axisHigh) + (at(p, axisHigh) - centre) * 0.08;
            out.categoryTicks.append(tick);
        }
        break;
    }
    }

    if (!chart.gridlines)
        for (ChartTick &tick : out.valueTicks)
            tick.gridline = QLineF();
    return out;
}

} // namespace Content

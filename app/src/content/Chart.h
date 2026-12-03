#pragma once

#include "Table.h"
#include "../colour/Colour.h"

#include <QJsonObject>
#include <QLineF>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

// Charts: the twelve types, the data behind them, and the geometry a renderer
// draws (`X9` pp. 70–73; UI spec §9.14 and §11.3's Chart Data and Charts
// panels).
//
// "Tables and charts are intrinsically linked in PagePlus" (`X9` p. 70), and
// the link runs one way: a chart **reads** a table and never writes one. A
// chart either names a table object — `sourceTable` — or carries its own grid,
// which is what the Chart Data panel edits and what `X9` p. 72's "placeholder
// chart, using sample data" starts as. Either way the chart holds no copy of
// the figures it is drawing, so changing a cell changes the chart with no
// synchronisation step to forget.
//
// `layout()` is the other half of the design and the reason this file has no
// QPainter in it. Turning a chart and its data into rectangles, polylines,
// slices, ticks and legend entries is arithmetic, and arithmetic is testable:
// `tst_content` asserts where the bars are. The renderer takes that geometry
// and fills it, and knows nothing about axis scaling.
namespace Content {

/** §9.14's Chart Type gallery, in its order. */
enum class ChartType {
    Column,
    StackedColumn,
    Bar,
    StackedBar,
    Line,
    Area,
    Pie,
    Doughnut,
    Scatter,
    Bubble,
    Radar,
    /** Each series draws in its own type — what a column-and-line chart is. */
    Mixed,
};

QString chartTypeToken(ChartType type);
ChartType chartTypeFromToken(const QString &token, bool *ok = nullptr);
QString chartTypeName(ChartType type);
/** True for the types drawn against an x and a y axis — so not Pie, not
 *  Doughnut and not Radar. */
bool hasAxes(ChartType type);
/** True for the types that pile the series on top of one another. */
bool isStacked(ChartType type);
/** True for the types that plot pairs of numbers rather than a value per
 *  category: Scatter and Bubble. */
bool isXY(ChartType type);

enum class LegendPosition {
    None,
    Top,
    Bottom,
    Left,
    Right,
};

QString legendPositionToken(LegendPosition position);
LegendPosition legendPositionFromToken(const QString &token);
QString legendPositionName(LegendPosition position);

/** One series, as the chart reads it out of the grid. Derived, not stored:
 *  a stored series would be a second copy of the table's figures. */
struct Series
{
    QString name;
    QVector<double> values;
    /** The second number per point, for Scatter and Bubble: the x value and
     *  the bubble's size respectively. Empty for every other type. */
    QVector<double> seconds;
    Ink::Colour colour;
    /** The type this series draws in, for a Mixed chart. */
    ChartType type = ChartType::Column;
    /** Plotted against the second value axis. */
    bool secondaryAxis = false;
    bool visible = true;
};

/** The Charts panel's per-series overrides (§11.3's Series body) — a name the
 *  user typed over the one in the table, a colour, a type and a plot order.
 *  Kept apart from `Series` because these are *stored* and a series is
 *  derived. */
struct SeriesOverride
{
    /** Which series, counted in the order the grid gives them. */
    int index = 0;
    QString name;
    Ink::Colour colour;
    bool hasType = false;
    ChartType type = ChartType::Column;
    bool secondaryAxis = false;
    bool visible = true;
    /** Where it plots, for the panel's Plot Order. -1 is "where it comes". */
    int order = -1;

    QJsonObject toJson() const;
    static SeriesOverride fromJson(const QJsonObject &o);
};

/** One axis's settings — §11.3's Axes body. */
struct Axis
{
    QString title;
    /** Work the range out from the data. Off uses `minimum` and `maximum`. */
    bool automatic = true;
    double minimum = 0;
    double maximum = 100;
    /** The gap between gridlines and labels. Zero works one out. */
    double interval = 0;
    /** A logarithmic scale, for data that spans orders of magnitude. */
    bool logarithmic = false;
    bool labels = true;
    bool tickMarks = true;
    /** The cell format the labels are written in, so an axis of money reads
     *  as money. */
    CellFormat format = CellFormat::General;
    int decimals = 0;

    QJsonObject toJson() const;
    static Axis fromJson(const QJsonObject &o);
};

struct Chart
{
    ChartType type = ChartType::Column;
    /** The chart style from the Styles panel, or empty for the default. */
    QString styleName;
    QString title;

    /** The id of the table object this chart reads, or empty for a chart that
     *  carries its own data. */
    QString sourceTable;
    /** The chart's own data — the Chart Data panel's sheet. Row-major strings,
     *  because that is what a person types into a sheet; the numbers are read
     *  out of them by the same code that reads a table's cells. */
    QVector<QStringList> data;

    /** §9.14's Data Range — `A1:D12`, or empty for all of it. */
    QString range;
    bool seriesInRows = true;
    bool firstRowIsHeader = true;
    bool firstColumnIsHeader = true;

    LegendPosition legend = LegendPosition::Right;
    bool dataLabels = false;
    bool gridlines = true;
    bool axisTitles = false;

    Axis categoryAxis;
    Axis valueAxis;
    /** The second value axis, for a Mixed chart with a series on it. */
    Axis secondaryAxis;

    QVector<SeriesOverride> overrides;

    /** The placeholder `X9` p. 72 describes: three series of four values,
     *  named Series 1–3 against categories 1–4, so a chart dropped on the page
     *  looks like a chart. */
    static Chart placeholder();

    /** The grid this chart reads: its own data, or @a table's displayed text
     *  when it names one. `range` is applied here, so everything downstream
     *  sees only the cells the chart is about. */
    QVector<QStringList> grid(const Table *table) const;
    /** The series, in plot order, with the overrides applied. */
    QVector<Series> series(const Table *table) const;
    /** The category names — the axis labels, or the pie's slice names. */
    QStringList categories(const Table *table) const;
    /** The default colour for series @a index: a fixed, accessible wheel, so
     *  two charts in one publication name their series the same colours. */
    static Ink::Colour seriesColour(int index);

    QJsonObject toJson() const;
    static Chart fromJson(const QJsonObject &o);
};

// --------------------------------------------------------------- geometry ---

/** A bar, a column or one segment of a stack. */
struct ChartBar
{
    QRectF rect;
    int series = 0;
    int point = 0;
    double value = 0;
    Ink::Colour colour;
};

/** A pie or doughnut slice. Angles in degrees, anticlockwise from three
 *  o'clock — Qt's own convention, so the renderer passes them straight to
 *  `drawPie()`. */
struct ChartSlice
{
    double startAngle = 0;
    double spanAngle = 0;
    int point = 0;
    double value = 0;
    /** The share of the whole, 0…1, for the data label. */
    double fraction = 0;
    Ink::Colour colour;
    /** Where a data label sits: just outside the arc's midpoint. */
    QPointF labelAt;
};

/** A line, area or radar series as drawn: the points in order, and the closed
 *  polygon an area or radar fills. */
struct ChartLine
{
    int series = 0;
    QVector<QPointF> points;
    QVector<QPointF> area;
    Ink::Colour colour;
    /** Scatter and Bubble draw marks instead of a line. */
    bool marksOnly = false;
    /** The mark radius per point, for Bubble. Empty means one size. */
    QVector<double> radii;
};

/** One axis tick: where it is, what it says, and the gridline across the plot
 *  from it. */
struct ChartTick
{
    QPointF at;
    QString label;
    QLineF gridline;
    QLineF tick;
};

struct ChartLegendEntry
{
    QRectF swatch;
    QRectF label;
    QString text;
    Ink::Colour colour;
    int series = 0;
};

/** Everything a renderer needs, in the painter's own coordinates — which is to
 *  say in whatever coordinates @a box was given in. */
struct ChartLayout
{
    /** Where the plotting happens, inside the title, the axes and the legend. */
    QRectF plot;
    QRectF titleRect;
    QString title;
    QRectF legendRect;
    QVector<ChartLegendEntry> legend;

    QVector<ChartBar> bars;
    QVector<ChartSlice> slices;
    QVector<ChartLine> lines;
    QVector<ChartTick> valueTicks;
    QVector<ChartTick> categoryTicks;
    /** The axis lines themselves, for the types that have axes. */
    QLineF valueAxisLine;
    QLineF categoryAxisLine;
    QRectF valueTitleRect;
    QRectF categoryTitleRect;
    QString valueTitle;
    QString categoryTitle;
    /** The radar's rings and spokes. */
    QVector<QVector<QPointF>> radarRings;
    QVector<QLineF> radarSpokes;
    /** The doughnut's hole, as a fraction of its radius. */
    double holeFraction = 0;
    /** True when there is nothing to plot — no series, or no numbers in them.
     *  The renderer says so rather than drawing an empty frame that reads as a
     *  working chart with no data. */
    bool isEmpty = true;

    /** Where a data label for a bar or a point goes. */
    QVector<QPair<QPointF, QString>> dataLabels;
};

/** Lay @a chart out in @a box, reading its figures from @a series and
 *  @a categories. The two are passed in rather than derived so that the
 *  Chart Data panel can lay out a preview of data the user has not applied
 *  yet. @a pointSize is the type size the labels are measured at. */
ChartLayout layout(const Chart &chart, const QVector<Series> &series,
                   const QStringList &categories, const QRectF &box, double pointSize = 8.0);

} // namespace Content

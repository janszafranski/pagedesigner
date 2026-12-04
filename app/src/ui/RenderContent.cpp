#include "Render.h"

#include "Paint.h"

#include "../Tokens.h"
#include "../text/TextLayout.h"

#include <QPainter>
#include <QPainterPath>
#include <QTextOption>
#include <QtMath>

using Doc::ObjectType;
using Doc::PageObject;

// Drawing the structured content: a table, a calendar, a chart and a
// connector (parity F, `P7`).
//
// Here rather than in Render.cpp for the same reason CanvasPictures.cpp is
// beside CanvasView.cpp: Render.cpp is a thousand lines and these four are
// their own subject. They are the same `Render::Options` and the same
// `Ink::Context`, so a table's cell fills separate onto the right plates and a
// chart's series colours are the publication's ink like any other.
//
// The division of labour is worth stating, because it is what makes these
// functions short. **A calendar is a table** — `X9` p. 74 — so there is one
// table painter and no calendar painter at all. **A chart's geometry is
// arithmetic**, done by `Content::layout()` and tested in `tst_content`, so
// the chart painter fills rectangles and arcs that someone else worked out.
// **A connector's route is geometry too**, and it is already on the object as
// `connectorRoute`, so the connector painter is nine lines.
namespace Render {

namespace {

QColor contentToken(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** A cell's text, laid out and drawn inside @a cellRect (page coordinates).
 *
 *  The cell's own `Text::Paragraph`s go through `Text::layout()` — the same
 *  function the page's stories go through — so a table cell hyphenates,
 *  justifies and sits on the baseline grid exactly as a text frame does. That
 *  is the whole return on a cell holding paragraphs rather than a string. */
void paintCell(QPainter &p, const Doc::Publication *publication, const Content::Table &table,
               int row, int column, const QRectF &cellRect, const Options &options)
{
    const Content::Cell &cell = table.cell(row, column);
    const QString shown = table.displayText(row, column);
    if (shown.isEmpty())
        return;

    // What the cell *shows* rather than what was typed into it: a formula's
    // result, a number through its format, or an error code.
    Content::Cell measured = cell;
    measured.setText(shown);
    Text::Story story = measured.story(QStringLiteral("cell"));

    Text::FrameBox box;
    box.id = QStringLiteral("cell");
    box.rect = cellRect;
    Text::LayoutOptions layoutOptions;
    layoutOptions.styles = publication ? &publication->textStyles() : nullptr;
    const Text::Result result = Text::layout(story, {box}, layoutOptions);

    // Vertical alignment is the cell's, not the layout's: the lines come back
    // from the top and are shifted down as a block.
    double shift = 0;
    if (cell.verticalAlign != Content::VerticalAlign::Top) {
        double used = 0;
        for (const Text::FrameResult &frame : result.frames)
            used = qMax(used, frame.usedBottom - cellRect.top());
        const double room = cellRect.height() - used;
        if (room > 0)
            shift = cell.verticalAlign == Content::VerticalAlign::Middle ? room / 2 : room;
    }

    p.save();
    // A cell clips its own text: a long word in a narrow column overhangs the
    // column and not the table.
    p.setClipRect(options.map(cellRect));
    for (const Text::FrameResult &frame : result.frames) {
        for (const Text::Line &line : frame.lines) {
            Text::Line moved = line;
            // `paintLine()` positions every item from `line.baseline` and
            // `item.x`, so shifting the line down is the whole of a vertical
            // alignment.
            if (!qFuzzyIsNull(shift)) {
                moved.top += shift;
                moved.baseline += shift;
            }
            paintLine(p, moved, options);
        }
    }
    p.restore();
}

/** One cell edge. Drawn per cell rather than as a grid on purpose: a cell's
 *  four borders are four independent strokes in the model (§9.13's Cell Border
 *  split offers Top, Bottom, Left and Right separately), and a grid-drawing
 *  pass could not express a table with one heavy rule under its heading. */
void paintEdge(QPainter &p, const Ink::Stroke &stroke, const QPointF &from, const QPointF &to,
               const Options &options, const Doc::Publication *publication)
{
    if (!stroke.isSet())
        return;
    QPainterPath path;
    path.moveTo(options.map(from));
    path.lineTo(options.map(to));
    Paint::strokePath(p, path, stroke, QRectF(options.map(from), options.map(to)).normalized(),
                      options.ink, options.scale, publication);
}

} // namespace

void paintTable(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                const Options &options)
{
    const Content::Table &table = o.table;
    if (table.isEmpty())
        return;
    const QPointF origin = o.box.normalized().topLeft();

    // The fills first, then the text, then the rules over the top — so a
    // heavy outer border is not half-covered by the cell beside it, and a
    // cell's background never prints over its neighbour's rule.
    for (int r = 0; r < table.rows(); ++r) {
        for (int c = 0; c < table.columns(); ++c) {
            const Content::Cell &cell = table.cell(r, c);
            if (cell.isCovered() || !cell.fill.isSet())
                continue;
            const QRectF rect = table.cellRect(r, c).translated(origin);
            const QRectF mapped = options.map(rect);
            p.setPen(Qt::NoPen);
            p.setBrush(Paint::brushFor(cell.fill, mapped, options.ink, publication));
            p.drawRect(mapped);
        }
    }

    for (int r = 0; r < table.rows(); ++r) {
        for (int c = 0; c < table.columns(); ++c) {
            if (table.cell(r, c).isCovered())
                continue;
            paintCell(p, publication, table, r, c,
                      table.cellTextRect(r, c).translated(origin), options);
        }
    }

    for (int r = 0; r < table.rows(); ++r) {
        for (int c = 0; c < table.columns(); ++c) {
            const Content::Cell &cell = table.cell(r, c);
            if (cell.isCovered())
                continue;
            const QRectF rect = table.cellRect(r, c).translated(origin);
            paintEdge(p, cell.borderTop, rect.topLeft(), rect.topRight(), options,
                      publication);
            paintEdge(p, cell.borderBottom, rect.bottomLeft(), rect.bottomRight(), options,
                      publication);
            paintEdge(p, cell.borderLeft, rect.topLeft(), rect.bottomLeft(), options,
                      publication);
            paintEdge(p, cell.borderRight, rect.topRight(), rect.bottomRight(), options,
                      publication);
        }
    }

    // A table with no rules at all still has to be findable on screen, the
    // way an empty text frame does. Screen furniture, never ink.
    bool anyRule = false;
    for (int r = 0; r < table.rows() && !anyRule; ++r)
        for (int c = 0; c < table.columns() && !anyRule; ++c)
            anyRule = table.cell(r, c).borderTop.isSet()
                || table.cell(r, c).borderBottom.isSet()
                || table.cell(r, c).borderLeft.isSet()
                || table.cell(r, c).borderRight.isSet();
    if (!anyRule && options.frameEdges) {
        QPen frame(contentToken("frame-edge", QColor("#9aa4af")));
        frame.setWidth(1);
        frame.setStyle(Qt::DotLine);
        p.setPen(frame);
        p.setBrush(Qt::NoBrush);
        p.drawRect(options.map(o.box.normalized()));
    }
}

void paintChart(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                const Options &options)
{
    const QRectF box = o.box.normalized();
    const QRectF v = options.map(box);
    // Laid out in the painter's own coordinates, so the type sizes and the
    // gutters come out right at any zoom without a second scaling pass.
    const double pointSize = 8.0 * options.scale;
    const QVector<Content::Series> series = publication
        ? publication->chartSeries(o.id)
        : o.chart.series(nullptr);
    const QStringList categories = publication ? publication->chartCategories(o.id)
                                               : o.chart.categories(nullptr);
    const Content::ChartLayout layout =
        Content::layout(o.chart, series, categories, v, pointSize);

    QFont font(QStringLiteral("Noto Sans"));
    font.setPixelSize(qMax(1, int(qRound(pointSize))));
    p.setFont(font);
    const QColor ruleColour = contentToken("chart-rule", QColor("#c3cad2"));
    const QColor textColour = contentToken("text", QColor("#1b2026"));

    if (layout.isEmpty) {
        // Said rather than drawn as an empty frame, which would read as a
        // working chart of nothing (the same rule the QR code follows).
        if (options.frameEdges) {
            QPen frame(contentToken("frame-edge", QColor("#9aa4af")));
            frame.setStyle(Qt::DotLine);
            p.setPen(frame);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
            p.setPen(contentToken("text-muted", QColor("#5a646f")));
            p.drawText(v, Qt::AlignCenter, QStringLiteral("Chart — no data"));
        }
        return;
    }

    if (!layout.title.isEmpty()) {
        QFont titleFont = font;
        titleFont.setPixelSize(qMax(1, int(qRound(pointSize * 1.3))));
        titleFont.setBold(true);
        p.setFont(titleFont);
        p.setPen(textColour);
        p.drawText(layout.titleRect, Qt::AlignCenter, layout.title);
        p.setFont(font);
    }

    // The gridlines, under everything.
    p.setPen(QPen(ruleColour, 1.0));
    for (const Content::ChartTick &tick : layout.valueTicks)
        if (!tick.gridline.isNull())
            p.drawLine(tick.gridline);
    for (const Content::ChartTick &tick : layout.categoryTicks)
        if (!tick.gridline.isNull())
            p.drawLine(tick.gridline);
    for (const QVector<QPointF> &ring : layout.radarRings) {
        if (ring.size() < 2)
            continue;
        p.drawPolygon(QPolygonF(ring));
    }
    for (const QLineF &spoke : layout.radarSpokes)
        p.drawLine(spoke);

    // The axes and their labels.
    p.setPen(QPen(ruleColour.darker(130), 1.0));
    if (!layout.valueAxisLine.isNull())
        p.drawLine(layout.valueAxisLine);
    if (!layout.categoryAxisLine.isNull())
        p.drawLine(layout.categoryAxisLine);
    p.setPen(textColour);
    const bool horizontal = o.chart.type == Content::ChartType::Bar
        || o.chart.type == Content::ChartType::StackedBar;
    for (const Content::ChartTick &tick : layout.valueTicks) {
        if (!tick.tick.isNull())
            p.drawLine(tick.tick);
        if (tick.label.isEmpty())
            continue;
        const double room = qMax(8.0, pointSize * 6);
        const QRectF at = horizontal
            ? QRectF(tick.at.x() - room / 2, tick.at.y() + 1, room, pointSize * 1.6)
            : QRectF(tick.at.x() - room - 2, tick.at.y() - pointSize, room, pointSize * 2);
        p.drawText(at, horizontal ? Qt::AlignHCenter | Qt::AlignTop
                                  : Qt::AlignRight | Qt::AlignVCenter,
                   tick.label);
    }
    for (const Content::ChartTick &tick : layout.categoryTicks) {
        if (!tick.tick.isNull())
            p.drawLine(tick.tick);
        if (tick.label.isEmpty())
            continue;
        const double room = qMax(8.0, pointSize * 7);
        QRectF at;
        int flags = Qt::AlignCenter;
        if (horizontal) {
            at = QRectF(tick.at.x() - room - 2, tick.at.y() - pointSize, room, pointSize * 2);
            flags = Qt::AlignRight | Qt::AlignVCenter;
        } else if (Content::hasAxes(o.chart.type)) {
            at = QRectF(tick.at.x() - room / 2, tick.at.y() + 2, room, pointSize * 1.8);
            flags = Qt::AlignHCenter | Qt::AlignTop;
        } else {
            at = QRectF(tick.at.x() - room / 2, tick.at.y() - pointSize, room, pointSize * 2);
        }
        p.drawText(at, flags, tick.label);
    }
    if (!layout.valueTitle.isEmpty()) {
        p.save();
        p.translate(layout.valueTitleRect.center());
        p.rotate(-90);
        p.drawText(QRectF(-layout.valueTitleRect.height() / 2,
                          -layout.valueTitleRect.width() / 2,
                          layout.valueTitleRect.height(), layout.valueTitleRect.width()),
                   Qt::AlignCenter, layout.valueTitle);
        p.restore();
    }
    if (!layout.categoryTitle.isEmpty())
        p.drawText(layout.categoryTitleRect, Qt::AlignCenter, layout.categoryTitle);

    // The plot.
    for (const Content::ChartBar &bar : layout.bars) {
        const QColor colour = Ink::display(bar.colour, options.ink);
        p.setPen(Qt::NoPen);
        p.setBrush(colour.isValid() ? colour : QColor(Qt::gray));
        p.drawRect(bar.rect);
    }
    for (const Content::ChartSlice &slice : layout.slices) {
        const QColor colour = Ink::display(slice.colour, options.ink);
        p.setPen(QPen(contentToken("surface", QColor(Qt::white)), 1.0));
        p.setBrush(colour.isValid() ? colour : QColor(Qt::gray));
        QPainterPath wedge;
        wedge.moveTo(layout.plot.center());
        wedge.arcTo(layout.plot, slice.startAngle, slice.spanAngle);
        wedge.closeSubpath();
        if (layout.holeFraction > 0) {
            // A doughnut is a pie with its middle taken out, which is exactly
            // what a subtraction of two paths is.
            const double side = layout.plot.width() * layout.holeFraction;
            QRectF hole(layout.plot.center() - QPointF(side / 2, side / 2),
                        QSizeF(side, side));
            QPainterPath middle;
            middle.addEllipse(hole);
            wedge = wedge.subtracted(middle);
        }
        p.drawPath(wedge);
    }
    for (const Content::ChartLine &line : layout.lines) {
        const QColor colour = Ink::display(line.colour, options.ink);
        const QColor drawn = colour.isValid() ? colour : QColor(Qt::gray);
        if (!line.area.isEmpty()) {
            QColor fill = drawn;
            fill.setAlphaF(0.35f);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawPolygon(QPolygonF(line.area));
        }
        if (line.marksOnly) {
            p.setPen(Qt::NoPen);
            p.setBrush(drawn);
            for (int i = 0; i < line.points.size(); ++i) {
                const double radius = line.radii.value(i, qMax(1.5, pointSize * 0.35));
                p.drawEllipse(line.points.at(i), radius, radius);
            }
            continue;
        }
        p.setPen(QPen(drawn, qMax(1.0, pointSize * 0.2)));
        p.setBrush(Qt::NoBrush);
        if (line.points.size() > 1)
            p.drawPolyline(QPolygonF(line.points));
        // A radar series is a closed polygon, and its own `area` says so.
        if (!line.area.isEmpty() && o.chart.type == Content::ChartType::Radar)
            p.drawPolygon(QPolygonF(line.area));
    }

    // The legend and the data labels, over the plot.
    for (const Content::ChartLegendEntry &entry : layout.legend) {
        const QColor colour = Ink::display(entry.colour, options.ink);
        p.setPen(Qt::NoPen);
        p.setBrush(colour.isValid() ? colour : QColor(Qt::gray));
        p.drawRect(entry.swatch);
        p.setPen(textColour);
        p.drawText(entry.label, Qt::AlignLeft | Qt::AlignVCenter, entry.text);
    }
    if (o.chart.dataLabels) {
        p.setPen(textColour);
        for (const QPair<QPointF, QString> &label : layout.dataLabels) {
            const double room = qMax(8.0, pointSize * 5);
            p.drawText(QRectF(label.first.x() - room / 2, label.first.y() - pointSize * 1.4,
                              room, pointSize * 1.6),
                       Qt::AlignCenter, label.second);
        }
    }
}

void paintConnector(QPainter &p, const Doc::Publication *publication, const PageObject &o,
                    const Options &options)
{
    // The route is on the object, in its own coordinates, put there by
    // Publication::syncConnectors(). The renderer does not work out where a
    // connector goes — which is why a connector drawn into a thumbnail and one
    // drawn on the canvas cannot disagree.
    QPainterPath path = o.localPath();
    QTransform t;
    const QRectF v = options.map(o.box.normalized());
    t.translate(v.left(), v.top());
    t.scale(options.scale, options.scale);
    path = t.map(path);
    if (path.elementCount() < 2)
        return;
    Paint::strokePath(p, path, o.line, v, options.ink, options.scale, publication);
}

} // namespace Render

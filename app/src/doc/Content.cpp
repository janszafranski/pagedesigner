#include "Publication.h"

#include "../text/TextLayout.h"

#include <QJsonArray>
#include <QSet>

// Publication's fourth half: the structured content (parity F, `P7`).
//
// Tables, charts, calendars, connectors, the generated contents list and
// index, and the merge. It is the same class as Publication.cpp's; this file
// exists for the same reason Pictures.cpp, Colours.cpp, TextFlow.cpp and
// Arrange.cpp do — a section's worth of operations is its own subject, and
// Publication.cpp is nearly three thousand lines already.
//
// Two rules run through all of it.
//
// **Derived things are derived, every time.** A chart holds the id of the
// table it reads and never a copy of its figures, so a chart is never out of
// step with its table — there is no synchronisation to forget. A connector
// holds the ids of the two objects it joins and never where its own ends are,
// so "links maintained when shapes move" needs no maintenance. A contents list
// is the exception that proves the rule: it *is* stored, because `X5` p. 165
// makes updating it a command, and it carries the settings it was generated
// from so that command has something to work with.
//
// **Every mutation goes through a setter that touches the document**, so undo
// — which works by snapshotting `toJson()` — sees every change. Nothing in
// this file writes a `PageObject` without going through `updateObject()` or
// through the page it is on followed by `touch()`.
namespace Doc {

namespace {

using Content::Cell;
using Content::Table;

/** The default size of a new table cell, in points: §9.13's 64px default
 *  column at 96dpi, and a row tall enough for twelve-point text. */
constexpr double kDefaultColumnWidth = 96.0;
constexpr double kDefaultRowHeight = 20.0;

} // namespace

// ------------------------------------------------------------- the tables ---

QString Publication::addTable(const QRectF &box, int rows, int columns,
                              const QString &formatName)
{
    Table table = Table::plain(qBound(1, rows, 999), qBound(1, columns, 99),
                               kDefaultColumnWidth, kDefaultRowHeight);
    if (!formatName.isEmpty()) {
        if (const Content::TableFormat *format = tableFormat(formatName))
            Content::applyTableFormat(table, *format);
    }
    // A box with a size scales the table into it — which is what dragging the
    // Table tool out means. A box of zero size takes the table's own size,
    // which is what clicking with it means (`X9` p. 69 step 2).
    if (box.width() > 1 && box.height() > 1)
        table.scaleTo(box.size());

    PageObject object;
    object.type = ObjectType::Table;
    object.box = QRectF(box.topLeft(), table.size());
    object.table = table;
    // A table's own cells carry its borders and fills, so the object has
    // neither: an object-level fill would print behind every cell and an
    // object-level line would double the outer border.
    object.fill = Ink::Fill::none();
    object.line = Ink::Stroke::none();
    return addObject(object);
}

const Content::Table *Publication::tableOf(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object || !object->hasTable())
        return nullptr;
    return &object->table;
}

bool Publication::setTable(const QString &id, const Content::Table &table)
{
    const PageObject *existing = object(id);
    if (!existing || !existing->hasTable())
        return false;
    PageObject changed = *existing;
    changed.table = table;
    // The table's own size is the truth and the box follows it, so a table
    // that has grown a row grows its handles with it.
    changed.box = QRectF(changed.box.topLeft(), table.size());
    updateObject(changed);
    return true;
}

bool Publication::setCellText(const QString &id, int row, int column, const QString &text)
{
    const Content::Table *current = tableOf(id);
    if (!current)
        return false;
    Table table = *current;
    Cell *cell = table.mutableCell(row, column);
    if (!cell)
        return false;
    cell->setText(text);
    // Typing more into a cell than the row is tall grows the row, which is
    // what a table does rather than clipping what was typed.
    table.growRowsToFit(&m_textStyles);
    return setTable(id, table);
}

bool Publication::setCellFormula(const QString &id, int row, int column,
                                 const QString &formula)
{
    const Content::Table *current = tableOf(id);
    if (!current)
        return false;
    Table table = *current;
    Cell *cell = table.mutableCell(row, column);
    if (!cell)
        return false;
    cell->formula = formula.trimmed();
    if (!cell->formula.isEmpty() && !cell->formula.startsWith(QLatin1Char('=')))
        cell->formula.prepend(QLatin1Char('='));
    table.growRowsToFit(&m_textStyles);
    return setTable(id, table);
}

int Publication::recalculateTables() const
{
    int errors = 0;
    const auto sweep = [&errors](const QVector<PageObject> &objects) {
        for (const PageObject &object : objects)
            if (object.hasTable())
                errors += object.table.recalculate();
    };
    for (const Page &page : m_pages)
        sweep(page.objects);
    for (const Master &master : m_masters) {
        sweep(master.objects);
        sweep(master.rightObjects);
    }
    return errors;
}

QVector<Content::TableFormat> Publication::tableFormats() const
{
    QVector<Content::TableFormat> out = Content::presetTableFormats();
    for (const Content::TableFormat &f : Content::presetCalendarFormats())
        out.append(f);
    out += m_tableFormats;
    return out;
}

const Content::TableFormat *Publication::tableFormat(const QString &name) const
{
    for (const Content::TableFormat &f : m_tableFormats)
        if (f.name == name)
            return &f;
    return Content::tableFormat(name);
}

bool Publication::saveTableFormat(const Content::TableFormat &format)
{
    if (format.name.trimmed().isEmpty())
        return false;
    // A preset's name cannot be taken: a gallery with two "Ledger"s in it is a
    // gallery nobody can choose from.
    if (Content::tableFormat(format.name))
        return false;
    for (Content::TableFormat &existing : m_tableFormats) {
        if (existing.name == format.name) {
            existing = format;
            touch();
            return true;
        }
    }
    m_tableFormats.append(format);
    touch();
    return true;
}

bool Publication::removeTableFormat(const QString &name)
{
    for (int i = 0; i < m_tableFormats.size(); ++i) {
        if (m_tableFormats.at(i).name != name)
            continue;
        m_tableFormats.remove(i);
        touch();
        return true;
    }
    return false;
}

bool Publication::applyTableFormat(const QString &id, const QString &name)
{
    const Content::Table *current = tableOf(id);
    const Content::TableFormat *format = tableFormat(name);
    if (!current || !format)
        return false;
    Table table = *current;
    Content::applyTableFormat(table, *format);
    return setTable(id, table);
}

QString Publication::convertTextToTable(const QString &frameId, Content::Delimiter delimiter,
                                        int columns)
{
    const PageObject *frame = object(frameId);
    if (!frame || !isTextual(frame->type))
        return QString();
    const Text::Story *story = storyForFrame(frameId);
    const QString text = story ? story->plainText() : frame->text;
    if (text.trimmed().isEmpty())
        return QString();

    beginBulk();
    const QRectF box = frame->box;
    const QString storyId = frame->storyId;
    Table table = Content::tableFromText(text, delimiter, columns, box.width());
    table.growRowsToFit(&m_textStyles);

    PageObject object;
    object.type = ObjectType::Table;
    object.box = QRectF(box.topLeft(), table.size());
    object.table = table;
    object.layerId = frame->layerId;
    object.groupId = frame->groupId;
    object.fill = Ink::Fill::none();
    object.line = Ink::Stroke::none();
    const QString id = addObject(object);

    // The frame goes, and its story with it — the words are in the table now,
    // and a story nothing shows is a story nothing can edit.
    removeObject(frameId);
    if (!storyId.isEmpty() && !story)
        removeStory(storyId);
    else if (!storyId.isEmpty()) {
        bool stillShown = false;
        for (const PageObject *candidate : allTextObjects())
            if (candidate->storyId == storyId)
                stillShown = true;
        if (!stillShown)
            removeStory(storyId);
    }
    endBulk();
    return id;
}

QString Publication::convertTableToText(const QString &tableId, Content::Delimiter delimiter)
{
    const PageObject *existing = object(tableId);
    if (!existing || !existing->hasTable())
        return QString();
    const QString text = Content::textFromTable(existing->table, delimiter);
    const QRectF box = existing->box;
    const QString layerId = existing->layerId;
    const QString groupId = existing->groupId;

    beginBulk();
    const QString frameId = addTextFrame(box);
    if (const PageObject *frame = object(frameId)) {
        PageObject changed = *frame;
        changed.layerId = layerId;
        changed.groupId = groupId;
        updateObject(changed);
        if (const Text::Story *story = storyForFrame(frameId)) {
            Text::Story edited = *story;
            edited.paragraphs.clear();
            for (const QString &line : text.split(QLatin1Char('\n'))) {
                Text::Paragraph p;
                p.text = line;
                Text::Run run;
                run.length = line.size();
                p.runs.append(run);
                p.normalise();
                edited.paragraphs.append(p);
            }
            setStory(edited);
        }
    }
    removeObject(tableId);
    endBulk();
    return frameId;
}

QVector<QPair<QString, QString>> Publication::tableObjects() const
{
    QVector<QPair<QString, QString>> out;
    const auto sweep = [&out](const QVector<PageObject> &objects, const QString &where) {
        for (const PageObject &object : objects) {
            if (object.type != ObjectType::Table)
                continue;
            const QString name = object.name.isEmpty()
                ? QStringLiteral("%1 × %2 table, %3")
                      .arg(object.table.rows())
                      .arg(object.table.columns())
                      .arg(where)
                : object.name;
            out.append({object.id, name});
        }
    };
    for (int i = 0; i < m_pages.size(); ++i)
        sweep(m_pages.at(i).objects, QStringLiteral("page %1").arg(pageNumberText(i)));
    for (const Master &master : m_masters)
        sweep(master.objects, master.name);
    return out;
}

// ------------------------------------------------------------- the charts ---

QString Publication::addChart(const QRectF &box, Content::ChartType type,
                              const QString &sourceTable)
{
    Content::Chart chart = sourceTable.isEmpty() ? Content::Chart::placeholder()
                                                 : Content::Chart();
    chart.type = type;
    chart.sourceTable = sourceTable;

    PageObject object;
    object.type = ObjectType::Chart;
    // A click rather than a drag gets a chart big enough to read: a quarter of
    // an A4's width and two thirds of that tall.
    object.box = box.width() > 1 && box.height() > 1
        ? box
        : QRectF(box.topLeft(), QSizeF(260, 170));
    object.chart = chart;
    object.fill = Ink::Fill::none();
    object.line = Ink::Stroke::none();
    return addObject(object);
}

const Content::Chart *Publication::chartOf(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object || object->type != ObjectType::Chart)
        return nullptr;
    return &object->chart;
}

bool Publication::setChart(const QString &id, const Content::Chart &chart)
{
    const PageObject *existing = object(id);
    if (!existing || existing->type != ObjectType::Chart)
        return false;
    PageObject changed = *existing;
    changed.chart = chart;
    updateObject(changed);
    return true;
}

QVector<Content::Series> Publication::chartSeries(const QString &id) const
{
    const Content::Chart *chart = chartOf(id);
    if (!chart)
        return {};
    return chart->series(tableOf(chart->sourceTable));
}

QStringList Publication::chartCategories(const QString &id) const
{
    const Content::Chart *chart = chartOf(id);
    if (!chart)
        return {};
    return chart->categories(tableOf(chart->sourceTable));
}

// ----------------------------------------------------------- the calendars ---

QString Publication::addCalendar(const QRectF &box, const Content::CalendarSettings &settings)
{
    Content::CalendarSettings resolved = settings;
    if (resolved.region.isEmpty())
        resolved.region = Content::defaultHolidayRegion();
    const QSizeF size = box.width() > 1 && box.height() > 1 ? box.size()
                                                            : QSizeF(360, 260);
    const Content::BuiltCalendar built = Content::build(resolved, &m_events, size);

    PageObject object;
    object.type = ObjectType::Calendar;
    object.box = QRectF(box.topLeft(), built.table.size());
    object.calendar = resolved;
    object.setBuiltCalendar(built);
    object.fill = Ink::Fill::none();
    object.line = Ink::Stroke::none();
    return addObject(object);
}

const Content::CalendarSettings *Publication::calendarOf(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object || object->type != ObjectType::Calendar)
        return nullptr;
    return &object->calendar;
}

bool Publication::setCalendarSettings(const QString &id,
                                      const Content::CalendarSettings &settings)
{
    const PageObject *existing = object(id);
    if (!existing || existing->type != ObjectType::Calendar)
        return false;
    PageObject changed = *existing;
    changed.calendar = settings;
    changed.setBuiltCalendar(
        Content::rebuild(settings, &m_events, existing->box.size(), existing->builtCalendar()));
    changed.box = QRectF(changed.box.topLeft(), changed.table.size());
    updateObject(changed);
    return true;
}

int Publication::rebuildCalendars()
{
    int rebuilt = 0;
    beginBulk();
    const auto sweep = [this, &rebuilt](QVector<PageObject> &objects) {
        for (PageObject &object : objects) {
            if (object.type != ObjectType::Calendar)
                continue;
            object.setBuiltCalendar(Content::rebuild(object.calendar, &m_events,
                                                     object.box.size(),
                                                     object.builtCalendar()));
            object.box = QRectF(object.box.topLeft(), object.table.size());
            ++rebuilt;
        }
    };
    for (Page &page : m_pages)
        sweep(page.objects);
    for (Master &master : m_masters) {
        sweep(master.objects);
        sweep(master.rightObjects);
    }
    if (rebuilt)
        touch();
    endBulk();
    return rebuilt;
}

void Publication::setEvents(const Content::EventStore &events)
{
    m_events = events;
    // Every calendar shows the events, so changing them changes the
    // calendars — one operation, not two, so undo cannot separate them.
    rebuildCalendars();
    touch();
}

// ---------------------------------------------------------- the connectors ---

QString Publication::addConnector(const Content::Connector &connector)
{
    PageObject object;
    object.type = ObjectType::Connector;
    object.connector = connector;
    // A connector's default appearance is §9.30's: a one-point black line with
    // an arrow on the end.
    object.fill = Ink::Fill::none();
    object.line = Ink::Stroke::solid(Ink::Colour::rgb8(0x1b, 0x20, 0x26), 1.0);
    object.line.endEnding = Ink::Ending::Arrow;

    Content::ConnectorEnd from;
    Content::ConnectorEnd to;
    if (connectorEnds(connector, &from, &to)) {
        const QVector<QPointF> points = Content::routePoints(connector, from, to);
        QRectF bounds = Content::pathThrough(connector, points).boundingRect();
        if (bounds.width() < 1)
            bounds.setWidth(1);
        if (bounds.height() < 1)
            bounds.setHeight(1);
        object.box = bounds;
        for (const QPointF &point : points)
            object.connectorRoute.append(point - bounds.topLeft());
    }
    const QString id = addObject(object);
    syncConnectors();
    return id;
}

const Content::Connector *Publication::connectorOf(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object || object->type != ObjectType::Connector)
        return nullptr;
    return &object->connector;
}

bool Publication::setConnector(const QString &id, const Content::Connector &connector)
{
    const PageObject *existing = object(id);
    if (!existing || existing->type != ObjectType::Connector)
        return false;
    PageObject changed = *existing;
    changed.connector = connector;
    updateObject(changed);
    syncConnectors();
    return true;
}

QVector<Content::ConnectionPoint> Publication::connectionPointsOf(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object)
        return {};
    return object->connectionPoints.isEmpty() ? Content::defaultPoints()
                                              : object->connectionPoints;
}

bool Publication::setConnectionPoints(const QString &id,
                                      const QVector<Content::ConnectionPoint> &points)
{
    const PageObject *existing = object(id);
    if (!existing)
        return false;
    PageObject changed = *existing;
    // The four defaults are stored as "no points of its own", so that a shape
    // nobody has edited stays identical in the file and resetting is a
    // deletion rather than a copy of a table.
    changed.connectionPoints = points == Content::defaultPoints() ? QVector<Content::ConnectionPoint>()
                                                                  : points;
    updateObject(changed);
    syncConnectors();
    return true;
}

bool Publication::connectorEnds(const Content::Connector &connector,
                                Content::ConnectorEnd *from, Content::ConnectorEnd *to) const
{
    const auto resolve = [this](const QString &objectId, int pointIndex,
                                const QPointF &free, Content::ConnectorEnd *end) {
        if (objectId.isEmpty()) {
            end->at = free;
            end->direction = Content::PointDirection::Any;
            end->box = QRectF();
            return;
        }
        const PageObject *target = object(objectId);
        if (!target) {
            // The shape it was joined to has gone. The end stays where the
            // route last put it rather than snapping to the origin, which
            // would throw the connector across the page.
            end->at = free;
            end->direction = Content::PointDirection::Any;
            end->box = QRectF();
            return;
        }
        const QVector<Content::ConnectionPoint> points = connectionPointsOf(objectId);
        const int index = qBound(0, pointIndex, qMax(0, int(points.size()) - 1));
        end->at = points.at(index).on(target->box.normalized());
        end->direction = points.at(index).direction;
        end->box = target->box.normalized();
    };
    if (!from || !to)
        return false;
    resolve(connector.startObject, connector.startPoint, connector.startFree, from);
    resolve(connector.endObject, connector.endPoint, connector.endFree, to);
    return true;
}

QPainterPath Publication::connectorPath(const QString &id) const
{
    const PageObject *object = this->object(id);
    if (!object || object->type != ObjectType::Connector)
        return QPainterPath();
    Content::ConnectorEnd from;
    Content::ConnectorEnd to;
    if (!connectorEnds(object->connector, &from, &to))
        return QPainterPath();
    return Content::route(object->connector, from, to);
}

int Publication::syncConnectors()
{
    int changed = 0;
    const auto sweep = [this, &changed](QVector<PageObject> &objects) {
        for (PageObject &object : objects) {
            if (object.type != ObjectType::Connector)
                continue;
            Content::ConnectorEnd from;
            Content::ConnectorEnd to;
            if (!connectorEnds(object.connector, &from, &to))
                continue;
            const QVector<QPointF> points =
                Content::routePoints(object.connector, from, to);
            QRectF bounds = Content::pathThrough(object.connector, points).boundingRect();
            if (bounds.width() < 1)
                bounds.setWidth(1);
            if (bounds.height() < 1)
                bounds.setHeight(1);
            QVector<QPointF> local;
            for (const QPointF &point : points)
                local.append(point - bounds.topLeft());
            if (object.box == bounds && object.connectorRoute == local)
                continue;
            object.box = bounds;
            object.connectorRoute = local;
            ++changed;
        }
    };
    for (Page &page : m_pages)
        sweep(page.objects);
    for (Master &master : m_masters) {
        sweep(master.objects);
        sweep(master.rightObjects);
    }
    if (changed)
        touch();
    return changed;
}

bool Publication::connectionTargetAt(const QPointF &point, QString *objectId, int *pointIndex,
                                     const QString &ignoreId) const
{
    // The topmost object under the pointer whose own points can be attached
    // to. A connector is not a target: joining two connectors is not a thing
    // X9 offers and it would make a cycle the router could not resolve.
    const QVector<PageObject> ordered = objectsInPaintOrder(m_current);
    for (int i = ordered.size() - 1; i >= 0; --i) {
        const PageObject &candidate = ordered.at(i);
        if (candidate.id == ignoreId || candidate.type == ObjectType::Connector)
            continue;
        if (candidate.hidden || !candidate.contains(point))
            continue;
        if (objectId)
            *objectId = candidate.id;
        if (pointIndex)
            *pointIndex = Content::nearestPoint(connectionPointsOf(candidate.id),
                                                candidate.box.normalized(), point);
        return true;
    }
    return false;
}

// ------------------------------------------------ the contents and the index ---

QVector<Content::TocEntry> Publication::collectContents(
    const Content::TocSettings &settings) const
{
    QVector<Content::TocEntry> out;
    if (settings.levels.isEmpty())
        return out;

    // In publication order, which means in the order the *frames* appear and
    // not the order the stories were made: "entries will appear in the order
    // the text occurs in your publication" (`X5` p. 165). A story's text is
    // visited once, at the page its first frame is on.
    QSet<QString> seen;
    for (int pageIndex = 0; pageIndex < m_pages.size(); ++pageIndex) {
        for (const PageObject &object : objectsInPaintOrder(pageIndex)) {
            if (!isTextual(object.type) || object.storyId.isEmpty())
                continue;
            // A generated contents list must not be collected into itself.
            if (object.generated != PageObject::Generated::None)
                continue;
            if (seen.contains(object.storyId))
                continue;
            seen.insert(object.storyId);
            const Text::Story *story = this->story(object.storyId);
            if (!story)
                continue;
            // Which page each paragraph fell on comes from the flow, so a
            // heading in the middle of a chain is numbered with the page it
            // actually lands on rather than with the page the story starts
            // on.
            const Text::Result &flow = layoutFor(object.storyId);
            QHash<int, int> pageOfParagraph;
            for (const Text::FrameResult &frame : flow.frames)
                for (const Text::Line &line : frame.lines)
                    if (!pageOfParagraph.contains(line.paragraph))
                        pageOfParagraph.insert(line.paragraph, frame.page);

            for (int p = 0; p < story->paragraphs.size(); ++p) {
                const Text::Paragraph &paragraph = story->paragraphs.at(p);
                const QString style = paragraph.style.isEmpty() ? story->baseStyle
                                                                : paragraph.style;
                if (!settings.levels.contains(style))
                    continue;
                if (paragraph.text.trimmed().isEmpty())
                    continue;
                Content::TocEntry entry;
                entry.text = paragraph.text;
                entry.level = settings.levels.value(style);
                entry.storyId = object.storyId;
                entry.paragraph = p;
                entry.page = pageOfParagraph.value(p, pageIndex);
                entry.pageNumber = pageNumberText(entry.page);
                out.append(entry);
            }
        }
    }
    return out;
}

QVector<Content::IndexEntry> Publication::collectIndex() const
{
    QVector<Content::IndexEntry> out;
    QSet<QString> seen;
    for (int pageIndex = 0; pageIndex < m_pages.size(); ++pageIndex) {
        for (const PageObject &object : objectsInPaintOrder(pageIndex)) {
            const Content::Table *table = object.hasTable() ? &object.table : nullptr;
            // `X5` p. 165: index marks are inserted in "frame, table, or
            // artistic text", so all three are swept.
            if (table) {
                for (int r = 0; r < table->rows(); ++r) {
                    for (int c = 0; c < table->columns(); ++c) {
                        for (const Text::Paragraph &paragraph : table->cell(r, c).paragraphs) {
                            for (const Text::Run &run : paragraph.runs) {
                                if (!run.format.indexEntry
                                    || run.format.indexEntry->trimmed().isEmpty())
                                    continue;
                                Content::IndexEntry entry =
                                    Content::IndexEntry::fromMark(*run.format.indexEntry);
                                entry.pages = {pageIndex};
                                entry.pageNumbers = {pageNumberText(pageIndex)};
                                out.append(entry);
                            }
                        }
                    }
                }
                continue;
            }
            if (!isTextual(object.type) || object.storyId.isEmpty())
                continue;
            if (object.generated != PageObject::Generated::None)
                continue;
            if (seen.contains(object.storyId))
                continue;
            seen.insert(object.storyId);
            const Text::Story *story = this->story(object.storyId);
            if (!story)
                continue;
            const Text::Result &flow = layoutFor(object.storyId);
            QHash<int, int> pageOfParagraph;
            for (const Text::FrameResult &frame : flow.frames)
                for (const Text::Line &line : frame.lines)
                    if (!pageOfParagraph.contains(line.paragraph))
                        pageOfParagraph.insert(line.paragraph, frame.page);

            for (int p = 0; p < story->paragraphs.size(); ++p) {
                for (const Text::Run &run : story->paragraphs.at(p).runs) {
                    if (!run.format.indexEntry || run.format.indexEntry->trimmed().isEmpty())
                        continue;
                    Content::IndexEntry entry =
                        Content::IndexEntry::fromMark(*run.format.indexEntry);
                    const int page = pageOfParagraph.value(p, pageIndex);
                    entry.pages = {page};
                    entry.pageNumbers = {pageNumberText(page)};
                    out.append(entry);
                }
            }
        }
    }
    return out;
}

namespace {

/** The frame a generated story goes into: a text frame with the generated
 *  story in it and no autofit, because a contents list that shrank its own
 *  type to fit would be a contents list nobody could read. */
QRectF generatedBox(const QRectF &box, const PageSetup &setup)
{
    if (box.width() > 1 && box.height() > 1)
        return box;
    // A click rather than a drag: the width of the margins and half the page
    // down, which is where a contents list goes.
    const QRectF margins = setup.marginRect();
    return QRectF(margins.left(), margins.top(), margins.width(), margins.height());
}

} // namespace

QString Publication::insertContents(const QRectF &box, const Content::TocSettings &settings)
{
    beginBulk();
    // The `Contents-*` and `Index-*` styles have to exist before the story
    // names them, or every entry would resolve to the base style.
    Text::StyleSheet styles = m_textStyles;
    if (Content::addGeneratedStyles(styles) > 0)
        setTextStyles(styles);

    const QRectF frame = generatedBox(box, m_setup);
    const QString id = addTextFrame(frame);
    const PageObject *made = object(id);
    if (!made) {
        endBulk();
        return QString();
    }
    PageObject changed = *made;
    changed.generated = PageObject::Generated::Contents;
    changed.toc = settings;
    updateObject(changed);

    const QVector<Content::TocEntry> entries = collectContents(settings);
    Text::Story story = Content::buildContents(entries, settings, changed.storyId,
                                               frameTextRect(changed).width());
    story.frames = QStringList{id};
    setStory(story);
    endBulk();
    return id;
}

QString Publication::insertIndex(const QRectF &box, const Content::IndexSettings &settings)
{
    beginBulk();
    Text::StyleSheet styles = m_textStyles;
    if (Content::addGeneratedStyles(styles) > 0)
        setTextStyles(styles);

    const QRectF frame = generatedBox(box, m_setup);
    const QString id = addTextFrame(frame);
    const PageObject *made = object(id);
    if (!made) {
        endBulk();
        return QString();
    }
    PageObject changed = *made;
    changed.generated = PageObject::Generated::Index;
    changed.index = settings;
    updateObject(changed);

    Text::Story story = Content::buildIndex(collectIndex(), settings, changed.storyId,
                                            frameTextRect(changed).width());
    story.frames = QStringList{id};
    setStory(story);
    endBulk();
    return id;
}

int Publication::updateGeneratedText()
{
    // Collected once rather than per frame: a publication with a contents list
    // at the front and another at the back must not sweep its own text twice,
    // and the two must agree.
    QVector<PageObject> generated;
    for (const Page &page : m_pages)
        for (const PageObject &object : page.objects)
            if (object.generated != PageObject::Generated::None)
                generated.append(object);
    for (const Master &master : m_masters)
        for (const PageObject &object : master.objects)
            if (object.generated != PageObject::Generated::None)
                generated.append(object);
    if (generated.isEmpty())
        return 0;

    beginBulk();
    QVector<Content::TocEntry> contents;
    QVector<Content::IndexEntry> index;
    bool haveContents = false;
    bool haveIndex = false;
    int rebuilt = 0;
    for (const PageObject &object : generated) {
        if (object.storyId.isEmpty())
            continue;
        const double width = frameTextRect(object).width();
        if (object.generated == PageObject::Generated::Contents) {
            if (!haveContents) {
                contents = collectContents(object.toc);
                haveContents = true;
            }
            Text::Story story =
                Content::buildContents(contents, object.toc, object.storyId, width);
            story.frames = storyForFrame(object.id) ? storyForFrame(object.id)->frames
                                                    : QStringList{object.id};
            setStory(story);
            ++rebuilt;
        } else if (object.generated == PageObject::Generated::Index) {
            if (!haveIndex) {
                index = collectIndex();
                haveIndex = true;
            }
            Text::Story story =
                Content::buildIndex(index, object.index, object.storyId, width);
            story.frames = storyForFrame(object.id) ? storyForFrame(object.id)->frames
                                                    : QStringList{object.id};
            setStory(story);
            ++rebuilt;
        }
    }
    endBulk();
    return rebuilt;
}

bool Publication::setIndexMark(const QString &storyId, const Text::Range &range,
                               const QString &mark)
{
    const Text::Story *existing = story(storyId);
    if (!existing)
        return false;
    Text::Story edited = *existing;
    Text::CharFormat format;
    // An empty mark clears it; `std::optional` holding an empty string is how
    // "set this field to nothing" is said, because an unset field would mean
    // "leave it alone".
    format.indexEntry = mark;
    edited.applyCharFormat(range, format);
    setStory(edited);
    return true;
}

// ------------------------------------------------------------- the merge ---

void Publication::setMergeData(const Content::MergeData &data)
{
    m_merge = data;
    touch();
}

QStringList Publication::mergeFieldsUsed() const
{
    QStringList out;
    const auto note = [&out](const QStringList &fields) {
        for (const QString &field : fields)
            if (!field.isEmpty() && !out.contains(field))
                out.append(field);
    };
    const auto sweep = [this, &note](const QVector<PageObject> &objects) {
        for (const PageObject &object : objects) {
            if (!object.storyId.isEmpty()) {
                if (const Text::Story *story = this->story(object.storyId))
                    note(Content::fieldsIn(story->plainText()));
            }
            note(Content::fieldsIn(object.text));
            const QString source = Content::mergeSourceField(object.source);
            if (!source.isEmpty())
                note({source});
            if (object.type == ObjectType::QrCode)
                for (const QString &value : object.qr.content.fields)
                    note(Content::fieldsIn(value));
            if (object.hasTable())
                for (int r = 0; r < object.table.rows(); ++r)
                    for (int c = 0; c < object.table.columns(); ++c)
                        note(Content::fieldsIn(object.table.cell(r, c).text()));
        }
    };
    for (const Page &page : m_pages)
        sweep(page.objects);
    for (const Master &master : m_masters) {
        sweep(master.objects);
        sweep(master.rightObjects);
    }
    return out;
}

namespace {

/** Substitute @a record's values into one object: its own text, a picture's
 *  source, a QR code's content and every cell of a table. The story is done by
 *  the caller, which owns the stories. */
void substituteIntoObject(PageObject &object, const Content::MergeData &data, int record)
{
    if (!object.text.isEmpty())
        object.text = Content::substituteFields(object.text, data, record);
    const QString field = Content::mergeSourceField(object.source);
    if (!field.isEmpty()) {
        // A picture merge field becomes the path the record names. An empty
        // value leaves an empty frame rather than a broken link, which is the
        // honest answer for a record with no photograph.
        const QString value = data.value(record, field).trimmed();
        object.source = value;
        object.picture = Pic::Settings();
    }
    if (object.type == ObjectType::QrCode) {
        // A QR code's content is named fields rather than one string, so each
        // is substituted into — which is what lets a VCard code carry
        // «Name», «Telephone» and «Email» from one record (`X9` p. 92's QR
        // code fields in a mail merge).
        for (auto it = object.qr.content.fields.begin();
             it != object.qr.content.fields.end(); ++it)
            *it = Content::substituteFields(*it, data, record);
    }
    if (object.hasTable()) {
        Content::Table table = object.table;
        for (int r = 0; r < table.rows(); ++r) {
            for (int c = 0; c < table.columns(); ++c) {
                Content::Cell *cell = table.mutableCell(r, c);
                if (!cell)
                    continue;
                const QString text = cell->text();
                if (!text.contains(QChar(0x00AB)))
                    continue;
                cell->setText(Content::substituteFields(text, data, record));
            }
        }
        object.table = table;
    }
}

} // namespace

Publication *Publication::merge(const MergeOptions &options, QString *error) const
{
    if (m_merge.recordCount() == 0) {
        if (error)
            *error = QStringLiteral("There is no merge list. Choose a data source first.");
        return nullptr;
    }
    QVector<int> records = options.records;
    if (records.isEmpty())
        records = m_merge.selectedRecords();
    if (records.isEmpty()) {
        if (error)
            *error = QStringLiteral("No records are selected, so there is nothing to merge.");
        return nullptr;
    }

    // The template is this publication as it stands. The merge works on a copy
    // and never on the original, which is the same rule the `.ppp` import
    // follows: an operation that produces a new publication does not touch the
    // one it was run from.
    auto *out = new Publication;
    QString loadError;
    if (!out->loadJson(toJson(), &loadError)) {
        delete out;
        if (error)
            *error = loadError;
        return nullptr;
    }
    const int templatePages = out->pageCount();
    // The merged publication has no merge list of its own: it is the result,
    // not another template.
    out->m_merge = Content::MergeData();
    out->beginBulk();

    if (options.target == MergeTarget::Labels) {
        // One sheet of `across × down` labels, each a copy of the template's
        // first page offset into its cell, one record per label. The template
        // page itself is the first label's worth of objects.
        const int across = qMax(1, options.across);
        const int down = qMax(1, options.down);
        const int perSheet = across * down;
        const QVector<PageObject> templateObjects = out->m_pages.at(0).objects;
        const QRectF area = out->m_setup.marginRect();
        const double cellWidth = (area.width() - options.gapX * (across - 1)) / across;
        const double cellHeight = (area.height() - options.gapY * (down - 1)) / down;
        // The template's objects are measured from their own bounding box, so
        // a label designed anywhere on the page tiles from the top left of the
        // first cell.
        QRectF bounds;
        for (const PageObject &object : templateObjects)
            bounds = bounds.isNull() ? object.bounds() : bounds.united(object.bounds());

        QVector<Page> pages;
        QHash<QString, Text::Story> stories;
        QStringList storyOrder;
        for (int i = 0; i < records.size(); ++i) {
            const int slot = i % perSheet;
            if (slot == 0) {
                Page page;
                page.id = newId();
                page.layers = out->m_pages.at(0).layers;
                pages.append(page);
            }
            const QPointF origin(area.left() + (slot % across) * (cellWidth + options.gapX),
                                 area.top() + (slot / across) * (cellHeight + options.gapY));
            const QPointF offset = origin - bounds.topLeft();
            for (const PageObject &source : templateObjects) {
                PageObject object = source;
                object.id = newId();
                object.box.translate(offset);
                object.groupId.clear();
                substituteIntoObject(object, m_merge, records.at(i));
                if (!source.storyId.isEmpty()) {
                    if (const Text::Story *story = out->story(source.storyId)) {
                        Text::Story copy = *story;
                        copy.id = newId();
                        copy.frames = QStringList{object.id};
                        for (Text::Paragraph &paragraph : copy.paragraphs)
                            paragraph.text = Content::substituteFields(paragraph.text, m_merge,
                                                                       records.at(i));
                        object.storyId = copy.id;
                        stories.insert(copy.id, copy);
                        storyOrder.append(copy.id);
                    }
                }
                pages.last().objects.append(object);
            }
        }
        out->m_pages = pages;
        out->m_stories = stories;
        out->m_storyOrder = storyOrder;
        out->m_current = 0;
        out->endBulk();
        out->touch();
        return out;
    }

    // Merge to pages: one copy of the whole template, per record. Built as a
    // whole rather than by duplicating pages one at a time, because 500
    // records of a four-page template is two thousand pages and a per-page
    // reflow of each would be a reflow of the whole document two thousand
    // times.
    const QVector<Page> templatePagesList = out->m_pages;
    const QHash<QString, Text::Story> templateStories = out->m_stories;
    QVector<Page> pages;
    QHash<QString, Text::Story> stories;
    QStringList storyOrder;
    for (int i = 0; i < records.size(); ++i) {
        const int record = records.at(i);
        // Ids are rewritten per record, and the map is what keeps a frame
        // chain, a group and an anchored object pointing at this record's copy
        // rather than at the template's.
        QHash<QString, QString> ids;
        for (const Page &page : templatePagesList) {
            for (const PageObject &object : page.objects)
                ids.insert(object.id, i == 0 ? object.id : newId());
            for (const Group &group : page.groups)
                ids.insert(group.id, i == 0 ? group.id : newId());
        }
        QHash<QString, QString> storyIds;
        for (auto it = templateStories.constBegin(); it != templateStories.constEnd(); ++it)
            storyIds.insert(it.key(), i == 0 ? it.key() : newId());

        for (const Page &source : templatePagesList) {
            Page page = source;
            page.id = i == 0 ? source.id : newId();
            page.objects.clear();
            page.groups.clear();
            for (const Group &group : source.groups) {
                Group copy = group;
                copy.id = ids.value(group.id, group.id);
                copy.parentId = ids.value(group.parentId, group.parentId);
                page.groups.append(copy);
            }
            for (const PageObject &sourceObject : source.objects) {
                PageObject object = sourceObject;
                object.id = ids.value(sourceObject.id, sourceObject.id);
                object.groupId = ids.value(sourceObject.groupId, sourceObject.groupId);
                object.storyId = storyIds.value(sourceObject.storyId, sourceObject.storyId);
                object.connector.startObject =
                    ids.value(sourceObject.connector.startObject,
                              sourceObject.connector.startObject);
                object.connector.endObject =
                    ids.value(sourceObject.connector.endObject,
                              sourceObject.connector.endObject);
                object.chart.sourceTable =
                    ids.value(sourceObject.chart.sourceTable, sourceObject.chart.sourceTable);
                substituteIntoObject(object, m_merge, record);
                page.objects.append(object);
            }
            pages.append(page);
        }
        for (auto it = templateStories.constBegin(); it != templateStories.constEnd(); ++it) {
            Text::Story story = it.value();
            story.id = storyIds.value(it.key(), it.key());
            QStringList frames;
            for (const QString &frame : story.frames)
                frames.append(ids.value(frame, frame));
            story.frames = frames;
            for (Text::Paragraph &paragraph : story.paragraphs) {
                paragraph.text = Content::substituteFields(paragraph.text, m_merge, record);
                // The runs have to tile the new text exactly, and the simplest
                // honest answer after a substitution of unknown length is one
                // run carrying the paragraph's first formatting. A merge field
                // is set in one style in practice, which is why this is not a
                // compromise worth more code.
                if (paragraph.runs.size() > 1) {
                    const Text::CharFormat format = paragraph.runs.first().format;
                    paragraph.runs.clear();
                    Text::Run run;
                    run.length = paragraph.text.size();
                    run.format = format;
                    paragraph.runs.append(run);
                }
                paragraph.normalise();
            }
            stories.insert(story.id, story);
            storyOrder.append(story.id);
        }
    }
    out->m_pages = pages;
    out->m_stories = stories;
    out->m_storyOrder = storyOrder;
    out->m_current = 0;
    out->syncConnectors();
    out->endBulk();
    out->touch();
    Q_UNUSED(templatePages);
    return out;
}

} // namespace Doc

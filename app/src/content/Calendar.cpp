#include "Calendar.h"

#include <QJsonArray>
#include <QLocale>

namespace Content {

namespace {

/** The seven day names, starting on @a weekStart, in the short form a column
 *  heading uses. The locale's own names, so a German desktop gets German day
 *  names without a table of our own. */
QStringList dayNames(int weekStart)
{
    const QLocale locale;
    QStringList names;
    for (int i = 0; i < 7; ++i) {
        int day = weekStart + i;
        while (day > 7)
            day -= 7;
        names.append(locale.dayName(day, QLocale::ShortFormat));
    }
    return names;
}

/** How many days after @a weekStart @a date falls — 0 for the first day of
 *  the week, 6 for the last. */
int offsetInWeek(const QDate &date, int weekStart)
{
    return (date.dayOfWeek() - weekStart + 7) % 7;
}

/** A paragraph of @a text, set in @a points, bold or not, in @a colour. The
 *  calendar's cells are made of these, and a person can reformat every one of
 *  them afterwards with the ordinary text tools — which is the whole point of
 *  a calendar being a table of text (`X9` p. 74). */
Text::Paragraph paragraph(const QString &text, double points, bool bold,
                          const Ink::Colour &colour, Text::Align align = Text::Align::Left)
{
    Text::Paragraph p;
    p.text = text;
    p.format.align = align;
    Text::Run run;
    run.length = text.size();
    run.format.size = points;
    if (bold)
        run.format.bold = true;
    if (colour.isSet())
        run.format.colour = colour;
    p.runs.append(run);
    p.normalise();
    return p;
}

/** The month name and year, as a heading. */
QString monthTitle(int year, int month)
{
    return QStringLiteral("%1 %2").arg(QLocale().monthName(month, QLocale::LongFormat))
        .arg(year);
}

/** The settings' format, or the default calendar one. */
const TableFormat &formatFor(const CalendarSettings &settings)
{
    for (const TableFormat &f : presetCalendarFormats())
        if (f.name == settings.formatName)
            return f;
    return presetCalendarFormats().first();
}

/** The paragraphs a day cell starts with: the date, then one line per event,
 *  each in its own type's colour — "they show automatically on your calendar
 *  under the chosen date and with a colour code that indicates the calendar
 *  category" (`X9` p. 75). */
QVector<Text::Paragraph> dayParagraphs(const QDate &date, bool adjacent, double points,
                                       const CalendarSettings &settings,
                                       const EventStore *events)
{
    QVector<Text::Paragraph> out;
    const Ink::Colour dateColour = adjacent ? Ink::Colour::grey(0.6)
                                            : Ink::Colour::rgb8(0x1b, 0x20, 0x26);
    out.append(paragraph(QString::number(date.day()), points, !adjacent, dateColour));
    if (adjacent || !events)
        return out;
    for (const Event &e : events->on(date)) {
        if (e.holiday && !settings.publicHolidays)
            continue;
        if (!e.holiday && !settings.personalEvents)
            continue;
        out.append(paragraph(e.text, points * 0.8, false, events->colourOf(e)));
    }
    return out;
}

} // namespace

// ------------------------------------------------------------- the tokens ---

QString calendarLayoutToken(CalendarLayout layout)
{
    switch (layout) {
    case CalendarLayout::MonthToView: return QStringLiteral("month-to-view");
    case CalendarLayout::WeekToView: return QStringLiteral("week-to-view");
    case CalendarLayout::YearToView: return QStringLiteral("year-to-view");
    }
    return QStringLiteral("month-to-view");
}

CalendarLayout calendarLayoutFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("week-to-view")) return CalendarLayout::WeekToView;
    if (t == QLatin1String("year-to-view")) return CalendarLayout::YearToView;
    return CalendarLayout::MonthToView;
}

QString calendarLayoutName(CalendarLayout layout)
{
    switch (layout) {
    case CalendarLayout::MonthToView: return QStringLiteral("Month to View");
    case CalendarLayout::WeekToView: return QStringLiteral("Week to View");
    case CalendarLayout::YearToView: return QStringLiteral("Year to View");
    }
    return QStringLiteral("Month to View");
}

// ---------------------------------------------------------- the settings ---

int CalendarSettings::resolvedYear() const
{
    return year > 0 ? year : QDate::currentDate().year();
}

int CalendarSettings::resolvedMonth() const
{
    return month >= 1 && month <= 12 ? month : QDate::currentDate().month();
}

QDate CalendarSettings::firstDay() const
{
    return QDate(resolvedYear(), resolvedMonth(), 1);
}

QString CalendarSettings::title() const
{
    if (layout == CalendarLayout::YearToView)
        return QString::number(resolvedYear());
    if (layout == CalendarLayout::WeekToView) {
        const QDate first = firstDay();
        return QStringLiteral("Week of %1")
            .arg(QLocale().toString(first, QLocale::ShortFormat));
    }
    return monthTitle(resolvedYear(), resolvedMonth());
}

void CalendarSettings::step(int months)
{
    int m = resolvedMonth() + months;
    int y = resolvedYear();
    while (m > 12) {
        m -= 12;
        ++y;
    }
    while (m < 1) {
        m += 12;
        --y;
    }
    month = m;
    year = qBound(1900, y, 2999);
}

QJsonObject CalendarSettings::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("year")] = year;
    o[QStringLiteral("month")] = month;
    o[QStringLiteral("layout")] = calendarLayoutToken(layout);
    o[QStringLiteral("weekStart")] = weekStart;
    if (weekNumbers)
        o[QStringLiteral("weekNumbers")] = true;
    if (!adjacentMonths)
        o[QStringLiteral("adjacentMonths")] = false;
    if (publicHolidays)
        o[QStringLiteral("publicHolidays")] = true;
    if (!region.isEmpty())
        o[QStringLiteral("region")] = region;
    if (!personalEvents)
        o[QStringLiteral("personalEvents")] = false;
    if (roomToWrite)
        o[QStringLiteral("roomToWrite")] = true;
    if (!formatName.isEmpty())
        o[QStringLiteral("format")] = formatName;
    if (!monthHeading)
        o[QStringLiteral("monthHeading")] = false;
    return o;
}

CalendarSettings CalendarSettings::fromJson(const QJsonObject &o)
{
    CalendarSettings s;
    s.year = o.value(QStringLiteral("year")).toInt(0);
    s.month = o.value(QStringLiteral("month")).toInt(0);
    s.layout = calendarLayoutFromToken(o.value(QStringLiteral("layout")).toString());
    s.weekStart = qBound(1, o.value(QStringLiteral("weekStart")).toInt(Qt::Monday), 7);
    s.weekNumbers = o.value(QStringLiteral("weekNumbers")).toBool(false);
    s.adjacentMonths = o.value(QStringLiteral("adjacentMonths")).toBool(true);
    s.publicHolidays = o.value(QStringLiteral("publicHolidays")).toBool(false);
    s.region = o.value(QStringLiteral("region")).toString();
    s.personalEvents = o.value(QStringLiteral("personalEvents")).toBool(true);
    s.roomToWrite = o.value(QStringLiteral("roomToWrite")).toBool(false);
    s.formatName = o.value(QStringLiteral("format")).toString(QStringLiteral("(Default)"));
    s.monthHeading = o.value(QStringLiteral("monthHeading")).toBool(true);
    return s;
}

// ------------------------------------------------------------ the built one ---

QJsonObject CalendarDay::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("date")] = date.toString(Qt::ISODate);
    o[QStringLiteral("row")] = row;
    o[QStringLiteral("column")] = column;
    if (adjacent)
        o[QStringLiteral("adjacent")] = true;
    o[QStringLiteral("generated")] = generated;
    return o;
}

CalendarDay CalendarDay::fromJson(const QJsonObject &o)
{
    CalendarDay d;
    d.date = QDate::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
    d.row = o.value(QStringLiteral("row")).toInt(0);
    d.column = o.value(QStringLiteral("column")).toInt(0);
    d.adjacent = o.value(QStringLiteral("adjacent")).toBool(false);
    d.generated = o.value(QStringLiteral("generated")).toInt(1);
    return d;
}

QDate BuiltCalendar::dateAt(int row, int column) const
{
    for (const CalendarDay &d : days)
        if (d.row == row && d.column == column)
            return d.date;
    return QDate();
}

bool BuiltCalendar::cellFor(const QDate &date, int *row, int *column) const
{
    for (const CalendarDay &d : days) {
        if (d.date != date || d.adjacent)
            continue;
        if (row)
            *row = d.row;
        if (column)
            *column = d.column;
        return true;
    }
    return false;
}

const CalendarDay *BuiltCalendar::day(const QDate &date) const
{
    for (const CalendarDay &d : days)
        if (d.date == date && !d.adjacent)
            return &d;
    return nullptr;
}

QJsonObject BuiltCalendar::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("table")] = table.toJson();
    QJsonArray array;
    for (const CalendarDay &d : days)
        array.append(d.toJson());
    o[QStringLiteral("days")] = array;
    return o;
}

BuiltCalendar BuiltCalendar::fromJson(const QJsonObject &o)
{
    BuiltCalendar built;
    built.table = Table::fromJson(o.value(QStringLiteral("table")).toObject());
    for (const QJsonValue &v : o.value(QStringLiteral("days")).toArray())
        built.days.append(CalendarDay::fromJson(v.toObject()));
    return built;
}

// ----------------------------------------------------------------- build ---

namespace {

/** A month grid: the week-number column when asked for, seven day columns, a
 *  heading row for the month, a row of day names, and as many week rows as the
 *  month needs. */
BuiltCalendar buildMonth(const CalendarSettings &settings, const EventStore *events,
                         const QSizeF &size, int year, int month, bool heading)
{
    BuiltCalendar built;
    const QDate first(year, month, 1);
    const int days = first.daysInMonth();
    const int lead = offsetInWeek(first, settings.weekStart);
    const int weeks = (lead + days + 6) / 7;

    const int numberColumn = settings.weekNumbers ? 1 : 0;
    const int columns = 7 + numberColumn;
    const int headingRows = (heading ? 1 : 0) + 1; // the month, then the day names
    const int rows = headingRows + weeks;

    built.table = Table::plain(rows, columns,
                               size.width() > 0 ? size.width() / columns : 72.0,
                               size.height() > 0 ? size.height() / rows : 48.0);
    built.table.headerRows = headingRows;

    // The week-number column is narrow: it holds two digits.
    if (numberColumn && size.width() > 0) {
        const double narrow = qMin(size.width() * 0.08, 24.0);
        built.table.columnWidths[0] = narrow;
        for (int c = 1; c < columns; ++c)
            built.table.columnWidths[c] = (size.width() - narrow) / 7;
    }

    const double dayPoints = settings.roomToWrite ? 9.0 : 10.0;
    int row = 0;
    if (heading) {
        // The month's name across the whole width, which is a merge: exactly
        // the operation §9.13 offers, used by the thing that generates it.
        built.table.mergeCells(0, 0, 0, columns - 1);
        if (Cell *cell = built.table.mutableCell(0, 0)) {
            cell->paragraphs = {paragraph(monthTitle(year, month), dayPoints * 1.4, true,
                                          Ink::Colour::none(), Text::Align::Centre)};
            cell->verticalAlign = VerticalAlign::Middle;
        }
        if (size.height() > 0)
            built.table.rowHeights[0] = qMin(size.height() * 0.16, dayPoints * 2.6);
        ++row;
    }

    const QStringList names = dayNames(settings.weekStart);
    if (numberColumn)
        if (Cell *cell = built.table.mutableCell(row, 0))
            cell->paragraphs = {paragraph(QStringLiteral("Wk"), dayPoints * 0.85, true,
                                          Ink::Colour::none(), Text::Align::Centre)};
    for (int c = 0; c < 7; ++c)
        if (Cell *cell = built.table.mutableCell(row, c + numberColumn))
            cell->paragraphs = {paragraph(names.at(c), dayPoints, true, Ink::Colour::none(),
                                          Text::Align::Centre)};
    if (size.height() > 0)
        built.table.rowHeights[row] = qMin(size.height() * 0.1, dayPoints * 1.8);
    const int firstWeekRow = row + 1;

    // The remaining height goes to the week rows, evenly.
    if (size.height() > 0) {
        double used = 0;
        for (int r = 0; r < firstWeekRow; ++r)
            used += built.table.rowHeights.at(r);
        const double each = qMax(dayPoints * 1.4, (size.height() - used) / qMax(1, weeks));
        for (int r = firstWeekRow; r < rows; ++r)
            built.table.rowHeights[r] = each;
    }

    for (int i = 0; i < weeks * 7; ++i) {
        const QDate date = first.addDays(i - lead);
        const bool adjacent = date.month() != month;
        if (adjacent && !settings.adjacentMonths)
            continue;
        CalendarDay day;
        day.date = date;
        day.row = firstWeekRow + i / 7;
        day.column = numberColumn + i % 7;
        day.adjacent = adjacent;
        const QVector<Text::Paragraph> content =
            dayParagraphs(date, adjacent, dayPoints, settings, events);
        day.generated = content.size();
        if (Cell *cell = built.table.mutableCell(day.row, day.column))
            cell->paragraphs = content;
        built.days.append(day);
    }

    if (numberColumn) {
        for (int w = 0; w < weeks; ++w) {
            const QDate date = first.addDays(w * 7 - lead);
            if (Cell *cell = built.table.mutableCell(firstWeekRow + w, 0))
                cell->paragraphs = {paragraph(QString::number(date.weekNumber()),
                                              dayPoints * 0.85, false,
                                              Ink::Colour::grey(0.45), Text::Align::Centre)};
        }
    }

    applyTableFormat(built.table, formatFor(settings));
    return built;
}

} // namespace

BuiltCalendar build(const CalendarSettings &settings, const EventStore *events,
                    const QSizeF &size)
{
    const int year = settings.resolvedYear();
    const int month = settings.resolvedMonth();

    switch (settings.layout) {
    case CalendarLayout::MonthToView:
        return buildMonth(settings, events, size, year, month, settings.monthHeading);

    case CalendarLayout::WeekToView: {
        // One week down the page: a row per day, with room beside each for the
        // day's events and for writing.
        BuiltCalendar built;
        const QDate first(year, month, 1);
        const QDate start = first.addDays(-offsetInWeek(first, settings.weekStart));
        const int rows = 1 + 7;
        built.table = Table::plain(rows, 2, size.width() > 0 ? size.width() / 2 : 180.0,
                                   size.height() > 0 ? size.height() / rows : 36.0);
        built.table.headerRows = 1;
        built.table.mergeCells(0, 0, 0, 1);
        if (Cell *cell = built.table.mutableCell(0, 0))
            cell->paragraphs = {paragraph(
                QStringLiteral("%1 – %2")
                    .arg(QLocale().toString(start, QLocale::ShortFormat),
                         QLocale().toString(start.addDays(6), QLocale::ShortFormat)),
                14.0, true, Ink::Colour::none(), Text::Align::Centre)};
        if (size.width() > 0) {
            // A narrow column of dates and a wide one to write in.
            built.table.columnWidths[0] = size.width() * 0.28;
            built.table.columnWidths[1] = size.width() * 0.72;
        }
        for (int i = 0; i < 7; ++i) {
            const QDate date = start.addDays(i);
            CalendarDay day;
            day.date = date;
            day.row = 1 + i;
            day.column = 1;
            day.adjacent = false;
            if (Cell *name = built.table.mutableCell(1 + i, 0))
                name->paragraphs = {paragraph(QStringLiteral("%1 %2")
                                                  .arg(QLocale().dayName(date.dayOfWeek(),
                                                                         QLocale::ShortFormat))
                                                  .arg(date.day()),
                                              10.0, true, Ink::Colour::none())};
            QVector<Text::Paragraph> content;
            if (events) {
                for (const Event &e : events->on(date)) {
                    if (e.holiday && !settings.publicHolidays)
                        continue;
                    if (!e.holiday && !settings.personalEvents)
                        continue;
                    content.append(paragraph(e.text, 9.0, false, events->colourOf(e)));
                }
            }
            day.generated = content.size();
            if (Cell *cell = built.table.mutableCell(1 + i, 1))
                cell->paragraphs = content;
            built.days.append(day);
        }
        applyTableFormat(built.table, formatFor(settings));
        return built;
    }

    case CalendarLayout::YearToView: {
        // Twelve months on one page, four across and three down — the shape a
        // wall planner uses. Each month is built with the same function and
        // its cells are copied into a block of the year's grid, so a
        // year-to-view is twelve month-to-views and not a second generator.
        BuiltCalendar built;
        const int across = 4;
        const int down = 3;
        const QSizeF cellSize(size.width() > 0 ? size.width() / across : 150.0,
                              size.height() > 0 ? (size.height() * 0.92) / down : 110.0);
        QVector<BuiltCalendar> months;
        int blockRows = 0;
        for (int m = 1; m <= 12; ++m) {
            CalendarSettings one = settings;
            one.layout = CalendarLayout::MonthToView;
            one.month = m;
            one.year = year;
            one.weekNumbers = false;
            one.monthHeading = true;
            months.append(buildMonth(one, events, cellSize, year, m, true));
            blockRows = qMax(blockRows, months.last().table.rows());
        }
        const int blockColumns = 7;
        // A heading row for the year, then three bands of months.
        const int rows = 1 + down * blockRows;
        const int columns = across * blockColumns;
        built.table = Table::plain(rows, columns, cellSize.width() / blockColumns,
                                   cellSize.height() / qMax(1, blockRows));
        built.table.headerRows = 1;
        built.table.mergeCells(0, 0, 0, columns - 1);
        if (Cell *cell = built.table.mutableCell(0, 0))
            cell->paragraphs = {paragraph(QString::number(year), 18.0, true,
                                          Ink::Colour::none(), Text::Align::Centre)};
        if (size.height() > 0)
            built.table.rowHeights[0] = size.height() * 0.08;

        for (int m = 0; m < 12; ++m) {
            const BuiltCalendar &month = months.at(m);
            const int rowBase = 1 + (m / across) * blockRows;
            const int columnBase = (m % across) * blockColumns;
            for (int r = 0; r < month.table.rows(); ++r) {
                for (int c = 0; c < month.table.columns() && c < blockColumns; ++c) {
                    if (Cell *target = built.table.mutableCell(rowBase + r, columnBase + c))
                        *target = month.table.cell(r, c);
                }
            }
            for (const CalendarDay &d : month.days) {
                CalendarDay moved = d;
                moved.row = rowBase + d.row;
                moved.column = columnBase + d.column;
                built.days.append(moved);
            }
        }
        return built;
    }
    }
    return buildMonth(settings, events, size, year, month, settings.monthHeading);
}

BuiltCalendar rebuild(const CalendarSettings &settings, const EventStore *events,
                      const QSizeF &size, const BuiltCalendar &existing)
{
    BuiltCalendar built = build(settings, events, size);
    // Carry across what a person typed: everything in the old cell after the
    // paragraphs the old build put there. Keyed by date, so changing the month
    // carries nothing and changing the format or the events carries
    // everything.
    for (CalendarDay &day : built.days) {
        const CalendarDay *was = existing.day(day.date);
        if (!was)
            continue;
        const Cell &old = existing.table.cell(was->row, was->column);
        if (old.paragraphs.size() <= was->generated)
            continue;
        Cell *target = built.table.mutableCell(day.row, day.column);
        if (!target)
            continue;
        for (int i = was->generated; i < old.paragraphs.size(); ++i)
            target->paragraphs.append(old.paragraphs.at(i));
    }
    return built;
}

} // namespace Content

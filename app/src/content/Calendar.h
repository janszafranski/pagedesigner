#pragma once

#include "Events.h"
#include "Table.h"

#include <QDate>
#include <QJsonObject>
#include <QSizeF>
#include <QString>
#include <QVector>

// Calendars (`X9` pp. 73–76; UI spec §9.15 and §14.11's Calendar Properties).
//
// `X9` p. 74: "The calendar is created as a scalable text-based table so you
// can edit text using the standard text tools. The properties of a selected
// calendar are similar to those of a table, and can be modified identically."
//
// So a calendar **is** a table, and this file is the function that builds one.
// A calendar object carries its `CalendarSettings` and a `Content::Table`; the
// settings are what the Calendar Properties dialog edits, and `build()` makes
// the table again whenever they change. Everything downstream — the renderer,
// the cell editor, §9.13's row and column controls, the AutoFormats — works on
// the table and does not know a calendar from any other one.
//
// What that buys: typing into a calendar cell is typing into a table cell, and
// re-reading the month does not throw the typing away unless the shape of the
// month changed, because `rebuild()` carries the cells' own text across.
namespace Content {

/** §9.15's Layout radio group. */
enum class CalendarLayout {
    MonthToView,
    WeekToView,
    YearToView,
};

QString calendarLayoutToken(CalendarLayout layout);
CalendarLayout calendarLayoutFromToken(const QString &token);
QString calendarLayoutName(CalendarLayout layout);

struct CalendarSettings
{
    int year = 0;  //!< 0 means "this year", resolved when the calendar is made
    int month = 0; //!< 1…12; 0 means "this month"
    CalendarLayout layout = CalendarLayout::MonthToView;
    /** Which day a week starts on — `Qt::Monday` … `Qt::Sunday`. */
    int weekStart = Qt::Monday;
    bool weekNumbers = false;
    bool adjacentMonths = true;
    /** §9.15's Show Public Holidays and Show Personal Events, and the region
     *  the holidays come from. The events themselves live in the
     *  publication's EventStore; these say which of them this calendar
     *  shows. */
    bool publicHolidays = false;
    QString region;
    bool personalEvents = true;
    /** `X5` p. 160's "room to write": taller day cells, so there is space
     *  under each date for a hand-written note. */
    bool roomToWrite = false;
    /** The calendar AutoFormat — one of `presetCalendarFormats()`. */
    QString formatName = QStringLiteral("(Default)");
    /** Show the month's name across the top. Off for a year-to-view's twelve
     *  small months, which name themselves. */
    bool monthHeading = true;

    /** `year` and `month` resolved against today. */
    int resolvedYear() const;
    int resolvedMonth() const;
    /** The month this calendar is of, as its first day. */
    QDate firstDay() const;
    /** The name a Pages panel or a status bar calls this calendar. */
    QString title() const;
    /** Step the calendar on or back by @a months, carrying the year. */
    void step(int months);

    QJsonObject toJson() const;
    static CalendarSettings fromJson(const QJsonObject &o);
};

/** Where a day ended up in the built table, so that a click on a cell can be
 *  turned back into a date — which is what "double-click the event day" needs
 *  (`X9` p. 76). */
struct CalendarDay
{
    QDate date;
    int row = 0;
    int column = 0;
    /** The day belongs to the month before or after the one on view — the
     *  greyed-out dates of §9.15's Show Adjacent Months. */
    bool adjacent = false;
    /** How many of the cell's paragraphs the build put there: the date, and
     *  one per event. Anything after them is what a person typed, and it is
     *  the only reason this number is stored — `rebuild()` carries those
     *  paragraphs across and regenerates the rest. */
    int generated = 1;

    QJsonObject toJson() const;
    static CalendarDay fromJson(const QJsonObject &o);
};

/** A built calendar: the table, and the map back to dates. */
struct BuiltCalendar
{
    Table table;
    QVector<CalendarDay> days;
    /** The date in @a row, @a column, or an invalid date. */
    QDate dateAt(int row, int column) const;
    /** Where @a date is, or false. */
    bool cellFor(const QDate &date, int *row, int *column) const;
    const CalendarDay *day(const QDate &date) const;

    QJsonObject toJson() const;
    static BuiltCalendar fromJson(const QJsonObject &o);
};

/** Build the calendar @a settings describes, @a size wide and tall, with
 *  @a events written into the day cells. A null @a events shows no events,
 *  which is what the Calendar Properties dialog's preview uses before the
 *  publication's store is reachable. */
BuiltCalendar build(const CalendarSettings &settings, const EventStore *events,
                    const QSizeF &size);

/** Rebuild @a existing for new @a settings, carrying across any text a person
 *  has typed into a cell that is still the same date. That is what makes
 *  "change the year" keep the note under the 14th of March rather than
 *  emptying the calendar. */
BuiltCalendar rebuild(const CalendarSettings &settings, const EventStore *events,
                      const QSizeF &size, const BuiltCalendar &existing);

} // namespace Content

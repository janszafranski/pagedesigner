#pragma once

#include "../colour/Colour.h"

#include <QDate>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Calendar events, and the iCalendar files they live in (`X9` p. 75; UI spec
// §9.15 and §14.13's Event Manager).
//
// X9's Calendar Event Manager keeps events in **named calendars** — it calls
// them categories and `X9` p. 75 says "New categories have unique colours
// assigned to them on creation" — and the publication chooses which of them
// show. Our word for a category is an **event type** because that is what the
// specification's §9.15 row 13 calls it, and the three it names are Business,
// Personal and World.
//
// The storage format is **iCalendar, RFC 5545**, and not a private one. That
// is a parity requirement — "events stored as iCalendar files … import any
// `.ics`; export events" — and it is also the only sensible answer: the point
// of putting a birthday in a publication is that it is the same birthday as
// the one in the phone. `toIcs()` and `fromIcs()` are the whole interface to
// the outside world, and `EventStore`'s own JSON is what a `.pagc` carries so
// that a publication opens without its `.ics` files beside it.
namespace Content {

/** How often an event comes round again (`X5` p. 162's "Event recurs
 *  annually", and X9's Recurrence with its Every and Until). */
enum class Recurrence {
    Once,
    Weekly,
    Monthly,
    Annually,
};

QString recurrenceToken(Recurrence value);
Recurrence recurrenceFromToken(const QString &token);
QString recurrenceName(Recurrence value);

struct Event
{
    /** RFC 5545's UID. Ours when we made the event, the file's when it was
     *  imported — which is what makes importing the same `.ics` twice update
     *  the events rather than double them. */
    QString uid;
    QDate date;
    QString text;
    /** Which event type holds it. Empty means the store's first. */
    QString type;
    Recurrence recurrence = Recurrence::Once;
    /** The last date a recurring event happens, or an invalid date for "for
     *  ever" — X9's Until. */
    QDate until;
    /** A public holiday, generated rather than typed. Not written to a `.ics`
     *  on export: exporting the holidays of the user's own region back out
     *  would be exporting someone else's data. */
    bool holiday = false;

    bool isValid() const { return date.isValid() && !text.isEmpty(); }
    /** True when this event falls on @a day, recurrence included. */
    bool occursOn(const QDate &day) const;

    QJsonObject toJson() const;
    static Event fromJson(const QJsonObject &o);
};

/** An event type: a named, colour-coded calendar the Event Manager's My
 *  Calendars box lists, switchable per publication (§9.15 row 13). */
struct EventType
{
    QString name;
    /** The colour its events are marked in. "New categories have unique
     *  colours assigned to them on creation" (`X9` p. 75) — see
     *  `EventStore::freeColour()`. */
    Ink::Colour colour;
    /** Shown in this publication. The per-publication switch. */
    bool visible = true;
    /** This type is the public-holiday list for a region rather than a list of
     *  typed events, and `region` says which. */
    bool holidays = false;
    QString region;

    QJsonObject toJson() const;
    static EventType fromJson(const QJsonObject &o);
};

class EventStore
{
public:
    EventStore() = default;

    /** The three types §9.15 names — Business, Personal and World — plus the
     *  holiday list for @a region. What a new publication starts with. */
    static EventStore defaults(const QString &region = {});

    const QVector<EventType> &types() const { return m_types; }
    const EventType *type(const QString &name) const;
    /** Add a type, or redefine one of that name. An unnamed one is refused. */
    bool setType(const EventType &type);
    bool removeType(const QString &name);
    void setTypeVisible(const QString &name, bool visible);
    /** A colour no existing type is using — the "unique colour assigned on
     *  creation". */
    Ink::Colour freeColour() const;

    const QVector<Event> &events() const { return m_events; }
    /** Add an event, or replace the one with the same `uid`. Returns its uid,
     *  assigning one when the event came without. */
    QString addEvent(Event event);
    bool removeEvent(const QString &uid);
    const Event *event(const QString &uid) const;

    /** Every occurrence between @a from and @a to inclusive, from the visible
     *  types only, with the public holidays of every holiday type generated as
     *  it goes. Each entry is the event as it falls on that day, so a weekly
     *  event comes back once per week with its own date. */
    QVector<Event> occurrences(const QDate &from, const QDate &to) const;
    /** The occurrences on one day. What a calendar cell prints. */
    QVector<Event> on(const QDate &day) const;
    /** The colour an event is marked in: its type's, or nothing. */
    Ink::Colour colourOf(const Event &event) const;

    /** Every event, as one iCalendar document. Public holidays are left out
     *  (see `Event::holiday`). */
    QString toIcs() const;
    /** Read an iCalendar document, adding its events to the type called
     *  @a intoType — or to the one the file names in `X-WR-CALNAME` when
     *  @a intoType is empty, creating it when it is not there. Returns how
     *  many events were read, and says why in @a error when it is none. */
    int fromIcs(const QString &text, const QString &intoType = {}, QString *error = nullptr);

    QJsonObject toJson() const;
    static EventStore fromJson(const QJsonObject &o);
    bool isEmpty() const { return m_events.isEmpty() && m_types.isEmpty(); }

private:
    QVector<EventType> m_types;
    QVector<Event> m_events;
};

// --------------------------------------------------------- public holidays ---

/** The regions `X9`'s "automatically set up for your current location" can be
 *  set up for — §9.15's Region drop-down. Two-letter codes, the way a locale
 *  writes a country. */
QStringList holidayRegions();
QString holidayRegionName(const QString &region);
/** The region the desktop locale implies, falling back to `GB`. */
QString defaultHolidayRegion();
/** @a region's public holidays in @a year, worked out rather than tabulated:
 *  the moveable feasts come from the Gregorian Easter algorithm and the
 *  "first Monday in May" rules from the calendar itself, so there is no table
 *  to run out in 2031. */
QVector<Event> publicHolidays(const QString &region, int year);
/** Easter Sunday in @a year, by the anonymous Gregorian computus. Public
 *  because Good Friday and Easter Monday are derived from it and because a
 *  test can check it against the known dates. */
QDate easterSunday(int year);

} // namespace Content

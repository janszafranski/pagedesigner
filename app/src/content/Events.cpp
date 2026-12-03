#include "Events.h"

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTimeZone>

#include <algorithm>

namespace Content {

namespace {

/** A fresh UID. RFC 5545 asks for a globally unique one; a random hex string
 *  with our own domain is what every other client does. */
QString newUid()
{
    return QStringLiteral("%1-%2@pagedesigner")
        .arg(QDateTime::currentMSecsSinceEpoch(), 0, 16)
        .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
}

/** RFC 5545 folds lines at 75 octets with a space or tab continuing them.
 *  Unfolding has to happen before anything is parsed, or a long summary comes
 *  out cut in half. */
QStringList unfold(const QString &text)
{
    const QStringList raw = text.split(QRegularExpression(QStringLiteral("\r\n|\n|\r")));
    QStringList lines;
    for (const QString &line : raw) {
        if (!lines.isEmpty() && !line.isEmpty()
            && (line.at(0) == QLatin1Char(' ') || line.at(0) == QLatin1Char('\t'))) {
            lines.last().append(line.mid(1));
            continue;
        }
        lines.append(line);
    }
    return lines;
}

/** Fold a line back to 75 characters, as the format asks. */
QString fold(const QString &line)
{
    if (line.size() <= 75)
        return line;
    QString out = line.left(75);
    int at = 75;
    while (at < line.size()) {
        out.append(QStringLiteral("\r\n "));
        out.append(line.mid(at, 74));
        at += 74;
    }
    return out;
}

/** The text of a `SUMMARY:` value, with the format's escapes undone. */
QString unescapeText(const QString &value)
{
    QString out;
    out.reserve(value.size());
    for (int i = 0; i < value.size(); ++i) {
        const QChar c = value.at(i);
        if (c != QLatin1Char('\\') || i + 1 >= value.size()) {
            out.append(c);
            continue;
        }
        const QChar next = value.at(++i);
        switch (next.unicode()) {
        case 'n':
        case 'N':
            out.append(QLatin1Char('\n'));
            break;
        case '\\':
        case ',':
        case ';':
            out.append(next);
            break;
        default:
            out.append(next);
            break;
        }
    }
    return out;
}

QString escapeText(const QString &value)
{
    QString out = value;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    out.replace(QLatin1Char(','), QStringLiteral("\\,"));
    out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    return out;
}

/** A `DATE` or `DATE-TIME` value as a date. Both forms appear in the wild and
 *  a calendar only cares which day it is. */
QDate parseIcsDate(const QString &value)
{
    QString digits = value;
    const int t = digits.indexOf(QLatin1Char('T'));
    if (t > 0)
        digits = digits.left(t);
    digits.remove(QLatin1Char('-'));
    if (digits.size() != 8)
        return QDate();
    return QDate::fromString(digits, QStringLiteral("yyyyMMdd"));
}

QString toIcsDate(const QDate &date)
{
    return date.toString(QStringLiteral("yyyyMMdd"));
}

/** The `FREQ=` of an `RRULE`, and its `UNTIL=`. */
void parseRule(const QString &rule, Recurrence *recurrence, QDate *until)
{
    const QStringList parts = rule.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        const int equals = part.indexOf(QLatin1Char('='));
        if (equals < 0)
            continue;
        const QString key = part.left(equals).toUpper();
        const QString value = part.mid(equals + 1);
        if (key == QLatin1String("FREQ")) {
            const QString freq = value.toUpper();
            if (freq == QLatin1String("WEEKLY"))
                *recurrence = Recurrence::Weekly;
            else if (freq == QLatin1String("MONTHLY"))
                *recurrence = Recurrence::Monthly;
            else if (freq == QLatin1String("YEARLY"))
                *recurrence = Recurrence::Annually;
        } else if (key == QLatin1String("UNTIL")) {
            *until = parseIcsDate(value);
        }
    }
}

/** The nth @a weekday of @a month in @a year — "the first Monday in May". A
 *  negative @a n counts back from the end, so -1 is the last Monday in August. */
QDate nthWeekday(int year, int month, int weekday, int n)
{
    if (n > 0) {
        QDate day(year, month, 1);
        const int shift = (weekday - day.dayOfWeek() + 7) % 7;
        return day.addDays(shift + (n - 1) * 7);
    }
    QDate day(year, month, QDate(year, month, 1).daysInMonth());
    const int shift = (day.dayOfWeek() - weekday + 7) % 7;
    return day.addDays(-shift + (n + 1) * 7);
}

Event holiday(const QDate &date, const QString &text, const QString &type)
{
    Event e;
    e.date = date;
    e.text = text;
    e.type = type;
    e.holiday = true;
    e.uid = QStringLiteral("holiday-%1-%2").arg(toIcsDate(date), text);
    return e;
}

/** A bank holiday that is moved to the following Monday when it lands on a
 *  weekend — which is how the United Kingdom, Ireland and the United States
 *  all handle Christmas on a Saturday. */
QDate substituted(const QDate &date)
{
    if (date.dayOfWeek() == Qt::Saturday)
        return date.addDays(2);
    if (date.dayOfWeek() == Qt::Sunday)
        return date.addDays(1);
    return date;
}

} // namespace

// ------------------------------------------------------------- the tokens ---

QString recurrenceToken(Recurrence value)
{
    switch (value) {
    case Recurrence::Once: return QStringLiteral("once");
    case Recurrence::Weekly: return QStringLiteral("weekly");
    case Recurrence::Monthly: return QStringLiteral("monthly");
    case Recurrence::Annually: return QStringLiteral("annually");
    }
    return QStringLiteral("once");
}

Recurrence recurrenceFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("weekly")) return Recurrence::Weekly;
    if (t == QLatin1String("monthly")) return Recurrence::Monthly;
    if (t == QLatin1String("annually")) return Recurrence::Annually;
    return Recurrence::Once;
}

QString recurrenceName(Recurrence value)
{
    switch (value) {
    case Recurrence::Once: return QStringLiteral("Once");
    case Recurrence::Weekly: return QStringLiteral("Every week");
    case Recurrence::Monthly: return QStringLiteral("Every month");
    case Recurrence::Annually: return QStringLiteral("Every year");
    }
    return QStringLiteral("Once");
}

// ------------------------------------------------------------------ Event ---

bool Event::occursOn(const QDate &day) const
{
    if (!date.isValid() || !day.isValid())
        return false;
    if (day < date)
        return false;
    if (until.isValid() && day > until)
        return false;
    switch (recurrence) {
    case Recurrence::Once:
        return day == date;
    case Recurrence::Weekly:
        return date.daysTo(day) % 7 == 0;
    case Recurrence::Monthly:
        // The 31st in a month with 30 days does not happen, rather than
        // sliding to the 1st of the next: a monthly payment on the 31st is on
        // the 31st.
        return day.day() == date.day();
    case Recurrence::Annually:
        return day.day() == date.day() && day.month() == date.month();
    }
    return false;
}

QJsonObject Event::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("uid")] = uid;
    o[QStringLiteral("date")] = date.toString(Qt::ISODate);
    o[QStringLiteral("text")] = text;
    if (!type.isEmpty())
        o[QStringLiteral("type")] = type;
    if (recurrence != Recurrence::Once)
        o[QStringLiteral("recurrence")] = recurrenceToken(recurrence);
    if (until.isValid())
        o[QStringLiteral("until")] = until.toString(Qt::ISODate);
    if (holiday)
        o[QStringLiteral("holiday")] = true;
    return o;
}

Event Event::fromJson(const QJsonObject &o)
{
    Event e;
    e.uid = o.value(QStringLiteral("uid")).toString();
    e.date = QDate::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
    e.text = o.value(QStringLiteral("text")).toString();
    e.type = o.value(QStringLiteral("type")).toString();
    e.recurrence = recurrenceFromToken(o.value(QStringLiteral("recurrence")).toString());
    e.until = QDate::fromString(o.value(QStringLiteral("until")).toString(), Qt::ISODate);
    e.holiday = o.value(QStringLiteral("holiday")).toBool(false);
    return e;
}

QJsonObject EventType::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("name")] = name;
    o[QStringLiteral("colour")] = colour.toJson();
    o[QStringLiteral("visible")] = visible;
    if (holidays) {
        o[QStringLiteral("holidays")] = true;
        o[QStringLiteral("region")] = region;
    }
    return o;
}

EventType EventType::fromJson(const QJsonObject &o)
{
    EventType t;
    t.name = o.value(QStringLiteral("name")).toString();
    t.colour = Ink::Colour::fromJson(o.value(QStringLiteral("colour")));
    t.visible = o.value(QStringLiteral("visible")).toBool(true);
    t.holidays = o.value(QStringLiteral("holidays")).toBool(false);
    t.region = o.value(QStringLiteral("region")).toString();
    return t;
}

// ------------------------------------------------------------- EventStore ---

EventStore EventStore::defaults(const QString &region)
{
    EventStore store;
    EventType business;
    business.name = QStringLiteral("Business");
    business.colour = Ink::Colour::cmykPercent(85, 45, 0, 5);
    store.m_types.append(business);

    EventType personal;
    personal.name = QStringLiteral("Personal");
    personal.colour = Ink::Colour::cmykPercent(0, 70, 85, 0);
    store.m_types.append(personal);

    EventType world;
    world.name = QStringLiteral("World");
    world.colour = Ink::Colour::cmykPercent(65, 5, 80, 10);
    store.m_types.append(world);

    EventType holidays;
    holidays.name = QStringLiteral("Public Holidays");
    holidays.colour = Ink::Colour::cmykPercent(10, 85, 30, 10);
    holidays.holidays = true;
    holidays.region = region.isEmpty() ? defaultHolidayRegion() : region;
    // Off by default, matching §9.15's Show Public Holidays.
    holidays.visible = false;
    store.m_types.append(holidays);
    return store;
}

const EventType *EventStore::type(const QString &name) const
{
    for (const EventType &t : m_types)
        if (t.name.compare(name, Qt::CaseInsensitive) == 0)
            return &t;
    return nullptr;
}

bool EventStore::setType(const EventType &type)
{
    if (type.name.trimmed().isEmpty())
        return false;
    for (EventType &existing : m_types) {
        if (existing.name.compare(type.name, Qt::CaseInsensitive) == 0) {
            existing = type;
            return true;
        }
    }
    EventType added = type;
    if (!added.colour.isSet())
        added.colour = freeColour();
    m_types.append(added);
    return true;
}

bool EventStore::removeType(const QString &name)
{
    for (int i = 0; i < m_types.size(); ++i) {
        if (m_types.at(i).name.compare(name, Qt::CaseInsensitive) != 0)
            continue;
        m_types.remove(i);
        // Its events go with it: an event in no type would be an event nothing
        // could switch on or colour.
        for (int e = m_events.size() - 1; e >= 0; --e)
            if (m_events.at(e).type.compare(name, Qt::CaseInsensitive) == 0)
                m_events.remove(e);
        return true;
    }
    return false;
}

void EventStore::setTypeVisible(const QString &name, bool visible)
{
    for (EventType &t : m_types)
        if (t.name.compare(name, Qt::CaseInsensitive) == 0)
            t.visible = visible;
}

Ink::Colour EventStore::freeColour() const
{
    // The same eight inks a chart's series use, so the whole application
    // agrees about what the fourth colour is.
    static const QVector<Ink::Colour> wheel = {
        Ink::Colour::cmykPercent(85, 45, 0, 5),
        Ink::Colour::cmykPercent(0, 70, 85, 0),
        Ink::Colour::cmykPercent(65, 5, 80, 10),
        Ink::Colour::cmykPercent(10, 85, 30, 10),
        Ink::Colour::cmykPercent(55, 60, 0, 0),
        Ink::Colour::cmykPercent(70, 25, 25, 55),
        Ink::Colour::cmykPercent(0, 30, 90, 0),
        Ink::Colour::cmykPercent(80, 10, 35, 0),
    };
    for (const Ink::Colour &candidate : wheel) {
        bool taken = false;
        for (const EventType &t : m_types)
            if (t.colour == candidate)
                taken = true;
        if (!taken)
            return candidate;
    }
    return wheel.at(m_types.size() % wheel.size());
}

QString EventStore::addEvent(Event event)
{
    if (event.uid.isEmpty())
        event.uid = newUid();
    if (event.type.isEmpty() && !m_types.isEmpty())
        event.type = m_types.first().name;
    for (Event &existing : m_events) {
        if (existing.uid == event.uid) {
            existing = event;
            return event.uid;
        }
    }
    m_events.append(event);
    return event.uid;
}

bool EventStore::removeEvent(const QString &uid)
{
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events.at(i).uid == uid) {
            m_events.remove(i);
            return true;
        }
    }
    return false;
}

const Event *EventStore::event(const QString &uid) const
{
    for (const Event &e : m_events)
        if (e.uid == uid)
            return &e;
    return nullptr;
}

QVector<Event> EventStore::occurrences(const QDate &from, const QDate &to) const
{
    QVector<Event> out;
    if (!from.isValid() || !to.isValid() || to < from)
        return out;

    for (const Event &e : m_events) {
        const EventType *t = type(e.type);
        if (t && !t->visible)
            continue;
        if (!e.isValid())
            continue;
        if (e.recurrence == Recurrence::Once) {
            if (e.date >= from && e.date <= to)
                out.append(e);
            continue;
        }
        for (QDate day = from; day <= to; day = day.addDays(1)) {
            if (!e.occursOn(day))
                continue;
            Event occurrence = e;
            occurrence.date = day;
            out.append(occurrence);
        }
    }

    // The holiday types are generated rather than stored, so that a
    // publication's calendar for 2031 shows 2031's Easter without anyone
    // having typed it in.
    for (const EventType &t : m_types) {
        if (!t.holidays || !t.visible)
            continue;
        for (int year = from.year(); year <= to.year(); ++year) {
            for (const Event &e : publicHolidays(t.region, year)) {
                if (e.date < from || e.date > to)
                    continue;
                Event one = e;
                one.type = t.name;
                out.append(one);
            }
        }
    }

    std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) {
        if (a.date != b.date)
            return a.date < b.date;
        return a.text < b.text;
    });
    return out;
}

QVector<Event> EventStore::on(const QDate &day) const
{
    return occurrences(day, day);
}

Ink::Colour EventStore::colourOf(const Event &event) const
{
    if (const EventType *t = type(event.type))
        return t->colour;
    return Ink::Colour::none();
}

QString EventStore::toIcs() const
{
    QStringList lines;
    lines.append(QStringLiteral("BEGIN:VCALENDAR"));
    lines.append(QStringLiteral("VERSION:2.0"));
    lines.append(QStringLiteral("PRODID:-//just a... PAGEdesigner//EN"));
    lines.append(QStringLiteral("CALSCALE:GREGORIAN"));
    const QString stamp = QDateTime::currentDateTimeUtc().toString(
        QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
    for (const Event &e : m_events) {
        if (e.holiday || !e.isValid())
            continue;
        lines.append(QStringLiteral("BEGIN:VEVENT"));
        lines.append(QStringLiteral("UID:%1").arg(e.uid));
        lines.append(QStringLiteral("DTSTAMP:%1").arg(stamp));
        // An all-day event: `VALUE=DATE` and a `DTEND` of the next day, which
        // is what RFC 5545 §3.6.1 asks for and what every reader expects.
        lines.append(QStringLiteral("DTSTART;VALUE=DATE:%1").arg(toIcsDate(e.date)));
        lines.append(QStringLiteral("DTEND;VALUE=DATE:%1").arg(toIcsDate(e.date.addDays(1))));
        lines.append(QStringLiteral("SUMMARY:%1").arg(escapeText(e.text)));
        if (!e.type.isEmpty())
            lines.append(QStringLiteral("CATEGORIES:%1").arg(escapeText(e.type)));
        if (e.recurrence != Recurrence::Once) {
            QString rule;
            switch (e.recurrence) {
            case Recurrence::Weekly: rule = QStringLiteral("FREQ=WEEKLY"); break;
            case Recurrence::Monthly: rule = QStringLiteral("FREQ=MONTHLY"); break;
            case Recurrence::Annually: rule = QStringLiteral("FREQ=YEARLY"); break;
            case Recurrence::Once: break;
            }
            if (e.until.isValid())
                rule += QStringLiteral(";UNTIL=%1").arg(toIcsDate(e.until));
            lines.append(QStringLiteral("RRULE:%1").arg(rule));
        }
        lines.append(QStringLiteral("END:VEVENT"));
    }
    lines.append(QStringLiteral("END:VCALENDAR"));

    QStringList folded;
    for (const QString &line : lines)
        folded.append(fold(line));
    return folded.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

int EventStore::fromIcs(const QString &text, const QString &intoType, QString *error)
{
    const QStringList lines = unfold(text);
    bool sawCalendar = false;
    QString fileName;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("BEGIN:VCALENDAR"), Qt::CaseInsensitive))
            sawCalendar = true;
        if (line.startsWith(QLatin1String("X-WR-CALNAME"), Qt::CaseInsensitive)) {
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon > 0)
                fileName = unescapeText(line.mid(colon + 1)).trimmed();
        }
    }
    if (!sawCalendar) {
        if (error)
            *error = QStringLiteral("That file is not an iCalendar file — it has no "
                                    "BEGIN:VCALENDAR line.");
        return 0;
    }

    QString target = intoType;
    if (target.isEmpty())
        target = fileName.isEmpty() ? QStringLiteral("Imported") : fileName;
    if (!type(target)) {
        EventType added;
        added.name = target;
        added.colour = freeColour();
        setType(added);
    }

    int read = 0;
    bool inEvent = false;
    Event current;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1String("BEGIN:VEVENT"), Qt::CaseInsensitive)) {
            inEvent = true;
            current = Event();
            current.type = target;
            continue;
        }
        if (line.startsWith(QLatin1String("END:VEVENT"), Qt::CaseInsensitive)) {
            inEvent = false;
            if (current.isValid()) {
                addEvent(current);
                ++read;
            }
            continue;
        }
        if (!inEvent)
            continue;
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
            continue;
        // `DTSTART;VALUE=DATE` — the property name is what comes before the
        // first semicolon, and its parameters are not our business beyond
        // knowing that a date may be a date-time.
        const QString head = line.left(colon);
        const QString name = head.section(QLatin1Char(';'), 0, 0).toUpper();
        const QString value = line.mid(colon + 1);
        if (name == QLatin1String("UID"))
            current.uid = value.trimmed();
        else if (name == QLatin1String("DTSTART"))
            current.date = parseIcsDate(value.trimmed());
        else if (name == QLatin1String("SUMMARY"))
            current.text = unescapeText(value).trimmed();
        else if (name == QLatin1String("RRULE"))
            parseRule(value.trimmed(), &current.recurrence, &current.until);
        else if (name == QLatin1String("CATEGORIES") && intoType.isEmpty()) {
            // The file's own category wins when the caller did not name one,
            // which is what makes a round trip through `toIcs()` keep the
            // Business events in Business.
            const QString category = unescapeText(value).section(QLatin1Char(','), 0, 0).trimmed();
            if (!category.isEmpty()) {
                current.type = category;
                if (!type(category)) {
                    EventType added;
                    added.name = category;
                    added.colour = freeColour();
                    setType(added);
                }
            }
        }
    }
    if (read == 0 && error)
        *error = QStringLiteral("That iCalendar file holds no events with both a date and a "
                                "summary.");
    return read;
}

QJsonObject EventStore::toJson() const
{
    QJsonObject o;
    QJsonArray types;
    for (const EventType &t : m_types)
        types.append(t.toJson());
    o[QStringLiteral("types")] = types;
    QJsonArray events;
    for (const Event &e : m_events)
        if (!e.holiday)
            events.append(e.toJson());
    o[QStringLiteral("events")] = events;
    return o;
}

EventStore EventStore::fromJson(const QJsonObject &o)
{
    EventStore store;
    for (const QJsonValue &v : o.value(QStringLiteral("types")).toArray())
        store.m_types.append(EventType::fromJson(v.toObject()));
    for (const QJsonValue &v : o.value(QStringLiteral("events")).toArray()) {
        const Event e = Event::fromJson(v.toObject());
        if (e.isValid())
            store.m_events.append(e);
    }
    return store;
}

// --------------------------------------------------------- public holidays ---

QStringList holidayRegions()
{
    return {QStringLiteral("GB"), QStringLiteral("IE"), QStringLiteral("US"),
            QStringLiteral("CA"), QStringLiteral("AU"), QStringLiteral("NZ"),
            QStringLiteral("DE"), QStringLiteral("FR")};
}

QString holidayRegionName(const QString &region)
{
    const QString code = region.toUpper();
    if (code == QLatin1String("GB")) return QStringLiteral("United Kingdom");
    if (code == QLatin1String("IE")) return QStringLiteral("Ireland");
    if (code == QLatin1String("US")) return QStringLiteral("United States");
    if (code == QLatin1String("CA")) return QStringLiteral("Canada");
    if (code == QLatin1String("AU")) return QStringLiteral("Australia");
    if (code == QLatin1String("NZ")) return QStringLiteral("New Zealand");
    if (code == QLatin1String("DE")) return QStringLiteral("Germany");
    if (code == QLatin1String("FR")) return QStringLiteral("France");
    return region;
}

QString defaultHolidayRegion()
{
    const QString country = QLocale().territoryToString(QLocale().territory());
    for (const QString &code : holidayRegions())
        if (holidayRegionName(code) == country)
            return code;
    // The locale's own two-letter code, when we have a list for it.
    const QStringList parts = QLocale().name().split(QLatin1Char('_'));
    if (parts.size() == 2 && holidayRegions().contains(parts.at(1).toUpper()))
        return parts.at(1).toUpper();
    return QStringLiteral("GB");
}

QDate easterSunday(int year)
{
    // The anonymous Gregorian computus. Written out rather than tabulated so
    // that it is right for every year the Year spin box allows (1900–2999),
    // and so a test can check it against the published dates.
    const int a = year % 19;
    const int b = year / 100;
    const int c = year % 100;
    const int d = b / 4;
    const int e = b % 4;
    const int f = (b + 8) / 25;
    const int g = (b - f + 1) / 3;
    const int h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4;
    const int k = c % 4;
    const int l = (32 + 2 * e + 2 * i - h - k) % 7;
    const int m = (a + 11 * h + 22 * l) / 451;
    const int month = (h + l - 7 * m + 114) / 31;
    const int day = ((h + l - 7 * m + 114) % 31) + 1;
    return QDate(year, month, day);
}

QVector<Event> publicHolidays(const QString &region, int year)
{
    QVector<Event> out;
    if (year < 1 || year > 9999)
        return out;
    const QString code = region.toUpper();
    const QDate easter = easterSunday(year);
    const QString type; // filled in by the caller, which knows its type's name

    const auto add = [&out, &type](const QDate &date, const QString &text) {
        if (date.isValid())
            out.append(holiday(date, text, type));
    };

    if (code == QLatin1String("GB")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(easter.addDays(-2), QStringLiteral("Good Friday"));
        add(easter.addDays(1), QStringLiteral("Easter Monday"));
        add(nthWeekday(year, 5, Qt::Monday, 1), QStringLiteral("Early May Bank Holiday"));
        add(nthWeekday(year, 5, Qt::Monday, -1), QStringLiteral("Spring Bank Holiday"));
        add(nthWeekday(year, 8, Qt::Monday, -1), QStringLiteral("Summer Bank Holiday"));
        add(substituted(QDate(year, 12, 25)), QStringLiteral("Christmas Day"));
        add(substituted(QDate(year, 12, 26)), QStringLiteral("Boxing Day"));
    } else if (code == QLatin1String("IE")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(nthWeekday(year, 2, Qt::Monday, 1), QStringLiteral("St Brigid's Day"));
        add(QDate(year, 3, 17), QStringLiteral("St Patrick's Day"));
        add(easter.addDays(1), QStringLiteral("Easter Monday"));
        add(nthWeekday(year, 5, Qt::Monday, 1), QStringLiteral("May Day"));
        add(nthWeekday(year, 6, Qt::Monday, 1), QStringLiteral("June Bank Holiday"));
        add(nthWeekday(year, 8, Qt::Monday, 1), QStringLiteral("August Bank Holiday"));
        add(nthWeekday(year, 10, Qt::Monday, -1), QStringLiteral("October Bank Holiday"));
        add(QDate(year, 12, 25), QStringLiteral("Christmas Day"));
        add(QDate(year, 12, 26), QStringLiteral("St Stephen's Day"));
    } else if (code == QLatin1String("US")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(nthWeekday(year, 1, Qt::Monday, 3), QStringLiteral("Martin Luther King Jr. Day"));
        add(nthWeekday(year, 2, Qt::Monday, 3), QStringLiteral("Presidents' Day"));
        add(nthWeekday(year, 5, Qt::Monday, -1), QStringLiteral("Memorial Day"));
        add(QDate(year, 6, 19), QStringLiteral("Juneteenth"));
        add(QDate(year, 7, 4), QStringLiteral("Independence Day"));
        add(nthWeekday(year, 9, Qt::Monday, 1), QStringLiteral("Labor Day"));
        add(nthWeekday(year, 10, Qt::Monday, 2), QStringLiteral("Columbus Day"));
        add(QDate(year, 11, 11), QStringLiteral("Veterans Day"));
        add(nthWeekday(year, 11, Qt::Thursday, 4), QStringLiteral("Thanksgiving"));
        add(QDate(year, 12, 25), QStringLiteral("Christmas Day"));
    } else if (code == QLatin1String("CA")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(easter.addDays(-2), QStringLiteral("Good Friday"));
        add(nthWeekday(year, 5, Qt::Monday, -1), QStringLiteral("Victoria Day"));
        add(QDate(year, 7, 1), QStringLiteral("Canada Day"));
        add(nthWeekday(year, 9, Qt::Monday, 1), QStringLiteral("Labour Day"));
        add(QDate(year, 9, 30), QStringLiteral("National Day for Truth and Reconciliation"));
        add(nthWeekday(year, 10, Qt::Monday, 2), QStringLiteral("Thanksgiving"));
        add(QDate(year, 11, 11), QStringLiteral("Remembrance Day"));
        add(QDate(year, 12, 25), QStringLiteral("Christmas Day"));
        add(QDate(year, 12, 26), QStringLiteral("Boxing Day"));
    } else if (code == QLatin1String("AU")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(substituted(QDate(year, 1, 26)), QStringLiteral("Australia Day"));
        add(easter.addDays(-2), QStringLiteral("Good Friday"));
        add(easter.addDays(1), QStringLiteral("Easter Monday"));
        add(QDate(year, 4, 25), QStringLiteral("Anzac Day"));
        add(QDate(year, 12, 25), QStringLiteral("Christmas Day"));
        add(QDate(year, 12, 26), QStringLiteral("Boxing Day"));
    } else if (code == QLatin1String("NZ")) {
        add(substituted(QDate(year, 1, 1)), QStringLiteral("New Year's Day"));
        add(substituted(QDate(year, 1, 2)), QStringLiteral("Day after New Year's Day"));
        add(QDate(year, 2, 6), QStringLiteral("Waitangi Day"));
        add(easter.addDays(-2), QStringLiteral("Good Friday"));
        add(easter.addDays(1), QStringLiteral("Easter Monday"));
        add(QDate(year, 4, 25), QStringLiteral("Anzac Day"));
        add(nthWeekday(year, 6, Qt::Monday, 1), QStringLiteral("King's Birthday"));
        add(nthWeekday(year, 10, Qt::Monday, 4), QStringLiteral("Labour Day"));
        add(QDate(year, 12, 25), QStringLiteral("Christmas Day"));
        add(QDate(year, 12, 26), QStringLiteral("Boxing Day"));
    } else if (code == QLatin1String("DE")) {
        add(QDate(year, 1, 1), QStringLiteral("Neujahr"));
        add(easter.addDays(-2), QStringLiteral("Karfreitag"));
        add(easter.addDays(1), QStringLiteral("Ostermontag"));
        add(QDate(year, 5, 1), QStringLiteral("Tag der Arbeit"));
        add(easter.addDays(39), QStringLiteral("Christi Himmelfahrt"));
        add(easter.addDays(50), QStringLiteral("Pfingstmontag"));
        add(QDate(year, 10, 3), QStringLiteral("Tag der Deutschen Einheit"));
        add(QDate(year, 12, 25), QStringLiteral("1. Weihnachtstag"));
        add(QDate(year, 12, 26), QStringLiteral("2. Weihnachtstag"));
    } else if (code == QLatin1String("FR")) {
        add(QDate(year, 1, 1), QStringLiteral("Jour de l'an"));
        add(easter.addDays(1), QStringLiteral("Lundi de Pâques"));
        add(QDate(year, 5, 1), QStringLiteral("Fête du Travail"));
        add(QDate(year, 5, 8), QStringLiteral("Victoire 1945"));
        add(easter.addDays(39), QStringLiteral("Ascension"));
        add(easter.addDays(50), QStringLiteral("Lundi de Pentecôte"));
        add(QDate(year, 7, 14), QStringLiteral("Fête nationale"));
        add(QDate(year, 8, 15), QStringLiteral("Assomption"));
        add(QDate(year, 11, 1), QStringLiteral("Toussaint"));
        add(QDate(year, 11, 11), QStringLiteral("Armistice 1918"));
        add(QDate(year, 12, 25), QStringLiteral("Noël"));
    }
    return out;
}

} // namespace Content

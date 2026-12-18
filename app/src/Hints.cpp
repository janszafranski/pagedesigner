#include "Hints.h"

#include "UiSpec.h"

#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QWidget>

namespace Hints {

namespace {

QHash<QString, QString> g_byLabel;
QHash<QString, QString> g_exempt; // label key -> the reason the file gives
QSet<QString> g_unhinted;
QSet<QString> g_tautological;

} // namespace

bool load(QString *error)
{
    QFile f(QStringLiteral(":/data/control-hints.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("data/control-hints.json is not embedded in this binary");
        return false;
    }
    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError) {
        if (error)
            *error = QStringLiteral("data/control-hints.json: %1").arg(parse.errorString());
        return false;
    }
    const QJsonObject root = doc.object();

    g_byLabel.clear();
    g_exempt.clear();
    resetGaps();

    // Walked with the iterator rather than through a key list, for the same
    // reason UiSpec's maps are: the keys here are control labels, and "Line
    // Ends" and "Convert to Curves" are two of them.
    const QJsonObject byLabel = root.value(QStringLiteral("byLabel")).toObject();
    for (auto it = byLabel.constBegin(); it != byLabel.constEnd(); ++it) {
        if (it.key().startsWith(QLatin1Char('$')))
            continue;
        const QString key = labelKey(it.key());
        // Two rows collapsing onto one key is the failure a 593-row hand-edited
        // file actually has — "Publication Setup" beside "Publication Setup…",
        // or a row re-added in a different case. Silently keeping the last one
        // would leave the suite green and the window showing the wrong
        // sentence, so it is an error here instead.
        if (g_byLabel.contains(key)) {
            if (error)
                *error = QStringLiteral("data/control-hints.json: two rows collapse onto the "
                                        "key \"%1\" — one of them is a duplicate")
                                 .arg(key);
            return false;
        }
        g_byLabel.insert(key, it.value().toString());
    }

    const QJsonObject noHint = root.value(QStringLiteral("noHint")).toObject();
    for (auto it = noHint.constBegin(); it != noHint.constEnd(); ++it) {
        if (it.key().startsWith(QLatin1Char('$')))
            continue;
        g_exempt.insert(labelKey(it.key()), it.value().toString());
    }

    if (g_byLabel.isEmpty()) {
        if (error)
            *error = QStringLiteral("data/control-hints.json has no byLabel map");
        return false;
    }
    return true;
}

QString labelKey(const QString &label)
{
    QString key = label.toLower();
    while (!key.isEmpty()
           && (key.endsWith(QLatin1Char(0x2026)) || key.endsWith(QLatin1Char('.'))
               || key.endsWith(QLatin1Char(' '))))
        key.chop(1);
    return key.trimmed();
}

QString forLabel(const QString &label)
{
    return g_byLabel.value(labelKey(label));
}

QString tipFor(const QString &label)
{
    if (label.isEmpty())
        return QString();
    const QString key = labelKey(label);
    const QString authored = g_byLabel.value(key);
    if (authored.isEmpty()) {
        if (!g_exempt.contains(key))
            g_unhinted.insert(label);
        // The label, as it has always been. A half-useful hint beats a blank
        // one while the gap is open; what closes the gap is the suite going
        // red, not the window going quiet.
        return label;
    }
    if (restatesLabel(label, authored))
        g_tautological.insert(QStringLiteral("%1 — \"%2\"").arg(label, authored));
    return authored;
}

QString tipFor(const QString &label, const QStringList &extra)
{
    QStringList bits{tipFor(label)};
    for (const QString &e : extra) {
        const QString t = e.trimmed();
        if (!t.isEmpty())
            bits << t;
    }
    return bits.join(QStringLiteral(" · "));
}

QString tipForMember(const QString &run, const QString &member)
{
    const QString qualified = QStringLiteral("%1 \u25b8 %2").arg(run, member);
    const QString authored = g_byLabel.value(labelKey(qualified));
    if (authored.isEmpty()) {
        // The bare label next, because most members are unambiguous and a row
        // per run would be noise. A member with neither is reported under the
        // qualified name, so the failure says which run to look in.
        const QString bare = g_byLabel.value(labelKey(member));
        if (!bare.isEmpty())
            return tipFor(member);
        if (!isExempt(qualified) && !isExempt(member))
            g_unhinted.insert(qualified);
        return member;
    }
    if (restatesLabel(member, authored))
        g_tautological.insert(QStringLiteral("%1 — \"%2\"").arg(qualified, authored));
    return authored;
}

const char *labelProperty()
{
    return "specLabel";
}

const char *hintProperty()
{
    return "specHint";
}

void seat(QWidget *widget, const QString &label, const QString &hint)
{
    widget->setToolTip(hint);
    widget->setProperty(labelProperty(), label);
    widget->setProperty(hintProperty(), hint);
}

void reseat(QWidget *widget, const QString &hint)
{
    widget->setToolTip(hint);
    widget->setProperty(hintProperty(), hint);
}

QString forTool(const QString &id, const QString &label)
{
    const QString specHint = UiSpec::toolHint(id);
    if (!specHint.isEmpty()) {
        // Recorded as covered even though the sentence did not come out of this
        // file, because the question the suite asks is whether the control has
        // an authored hint, not which of the two files it is in. A tool whose
        // `toolHints` row says nothing more than its name would still be caught
        // below.
        if (restatesLabel(label, specHint))
            g_tautological.insert(QStringLiteral("%1 — \"%2\" (spec toolHints)").arg(label, specHint));
        return specHint;
    }
    return tipFor(label);
}

bool restatesLabel(const QString &label, const QString &hint)
{
    const QString l = labelKey(label).simplified();
    const QString h = hint.toLower().simplified();
    if (l.isEmpty() || h.isEmpty())
        return true;
    if (h == l)
        return true;
    if (!h.startsWith(l))
        return false;

    // What follows the label. Prose carries on in words; the string this
    // replaced carried on with a dash, a middot or a bracketed shortcut.
    QString rest = h.mid(l.size()).trimmed();
    if (rest.isEmpty())
        return true;
    static const QString separators = QStringLiteral("—–-:·,;|/(");
    return separators.contains(rest.at(0));
}

QStringList exempt()
{
    QStringList out;
    for (auto it = g_exempt.constBegin(); it != g_exempt.constEnd(); ++it)
        out << QStringLiteral("%1 — %2").arg(it.key(), it.value());
    out.sort();
    return out;
}

bool isExempt(const QString &label)
{
    return g_exempt.contains(labelKey(label));
}

QStringList unhinted()
{
    QStringList out(g_unhinted.cbegin(), g_unhinted.cend());
    out.sort();
    return out;
}

QStringList tautological()
{
    QStringList out(g_tautological.cbegin(), g_tautological.cend());
    out.sort();
    return out;
}

QStringList mappedLabels()
{
    QStringList out;
    for (auto it = g_byLabel.constBegin(); it != g_byLabel.constEnd(); ++it)
        out << it.key();
    out.sort();
    return out;
}

void resetGaps()
{
    g_unhinted.clear();
    g_tautological.clear();
}

} // namespace Hints

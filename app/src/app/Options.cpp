#include "Options.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace App {

namespace {

/** The groups and fields §14.12 collects. The names are the keys as well as
 *  the labels, because a user detail is substituted by name — `«Company»` —
 *  and a key that differed from the label would be a second vocabulary to
 *  keep in step. */
struct Group
{
    const char *name;
    const char *fields[8];
};

const Group kGroups[] = {
    {"Business",
     {"Name", "Job Title", "Company", "Address", "Telephone", "Email", "Web", nullptr}},
    {"Home", {"Home Name", "Home Address", "Home Telephone", "Home Email", nullptr}},
    {"Calendars", {"Birthdays", "Holidays", nullptr}},
};

/** Write @a value under @a key only when it differs from @a fallback, and
 *  remove the key when it does not.
 *
 *  Writing only what was changed is what lets a default improve in a later
 *  version and reach a user who never touched it — and it keeps
 *  `PAGEdesigner.conf` short enough to read, which matters because Jan does
 *  read it. */
template <typename T>
void put(QSettings &settings, const QString &key, const T &value, const T &fallback)
{
    if (value == fallback)
        settings.remove(key);
    else
        settings.setValue(key, QVariant::fromValue(value));
}

QSettings openSettings()
{
    // No explicit path: QSettings builds it from the organisation and
    // application names main() sets, which are the ones Jan's existing file is
    // already under (docs/CARRY-OVER.md §4).
    return QSettings();
}

} // namespace

QStringList UserDetails::groups()
{
    QStringList out;
    for (const Group &group : kGroups)
        out.append(QString::fromLatin1(group.name));
    return out;
}

QStringList UserDetails::fieldsIn(const QString &group)
{
    for (const Group &one : kGroups) {
        if (group != QLatin1String(one.name))
            continue;
        QStringList out;
        for (const char *field : one.fields) {
            if (!field)
                break;
            out.append(QString::fromLatin1(field));
        }
        return out;
    }
    return {};
}

QStringList UserDetails::allFields()
{
    QStringList out;
    for (const QString &group : groups())
        out += fieldsIn(group);
    return out;
}

bool UserDetails::isEmpty() const
{
    for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        if (!it.value().isEmpty())
            return false;
    }
    return true;
}

bool Preferences::operator==(const Preferences &o) const
{
    return unit == o.unit && showStartupAssistant == o.showStartupAssistant
        && restoreLastSession == o.restoreLastSession && recentCount == o.recentCount
        && showHowTo == o.showHowTo && myTemplatesFolder == o.myTemplatesFolder
        && pictureEditorCommand == o.pictureEditorCommand && autosave == o.autosave
        && autosaveMinutes == o.autosaveMinutes && keepBackup == o.keepBackup
        && keepVersions == o.keepVersions && versionsLimitMB == o.versionsLimitMB
        && qFuzzyCompare(snapTolerance + 1.0, o.snapTolerance + 1.0)
        && dynamicGuides == o.dynamicGuides && crosshairCursor == o.crosshairCursor
        && theme == o.theme && iconSize == o.iconSize && showTooltips == o.showTooltips
        && showHintBar == o.showHintBar && glass == o.glass && qFuzzyCompare(uiScale, o.uiScale)
        && largeHandles == o.largeHandles
        && highContrastSelection == o.highContrastSelection && colour == o.colour
        && updateRepository == o.updateRepository && updateBranch == o.updateBranch
        && checkForUpdatesOnLaunch == o.checkForUpdatesOnLaunch
        && lastSeenVersion == o.lastSeenVersion && aiProvider == o.aiProvider
        && aiModel == o.aiModel && aiEndpoint == o.aiEndpoint
        && newPublication.toJson() == o.newPublication.toJson()
        && companyScheme == o.companyScheme
        && details.fields == o.details.fields;
}

Preferences loadPreferences()
{
    Preferences p;
    QSettings settings = openSettings();
    const Preferences d;

    p.unit = Units::fromToken(
        settings.value(QStringLiteral("unit"), Units::token(d.unit)).toString());
    p.showStartupAssistant =
        settings.value(QStringLiteral("showStartupAssistant"), d.showStartupAssistant).toBool();
    p.restoreLastSession =
        settings.value(QStringLiteral("restoreLastSession"), d.restoreLastSession).toBool();
    p.recentCount =
        qBound(1, settings.value(QStringLiteral("recentCount"), d.recentCount).toInt(), 50);
    p.showHowTo = settings.value(QStringLiteral("showHowTo"), d.showHowTo).toBool();
    // `templatesFolder`, not `myTemplatesFolder`: the Python application wrote
    // this key under that name into the file both share, so reading it under
    // the same name is the migration (Options.h, and the `templatesFolder` row
    // of docs/PYTHON-GAP-AUDIT.md §3.1).
    p.myTemplatesFolder = settings.value(QStringLiteral("templatesFolder")).toString();
    // The Python app's own key, under the Python app's own name — the two
    // share this file, so there is nothing for Migrate::fromPython() to do
    // with it (Options.h, docs/PYTHON-GAP-AUDIT.md §3.1).
    p.pictureEditorCommand =
        settings.value(QStringLiteral("imagePainterCmd")).toString().trimmed();

    p.autosave = settings.value(QStringLiteral("autosave"), d.autosave).toBool();
    p.autosaveMinutes = qBound(
        1, settings.value(QStringLiteral("autosaveMinutes"), d.autosaveMinutes).toInt(), 120);
    p.keepBackup = settings.value(QStringLiteral("keepBackup"), d.keepBackup).toBool();
    p.keepVersions = settings.value(QStringLiteral("keepVersions"), d.keepVersions).toBool();
    p.versionsLimitMB = qBound(
        kVersionsLimitMinMB,
        settings.value(QStringLiteral("versionsLimitMB"), d.versionsLimitMB).toInt(),
        kVersionsLimitMaxMB);

    p.snapTolerance = qBound(
        0.0, settings.value(QStringLiteral("snapTolerance"), d.snapTolerance).toDouble(), 72.0);
    p.dynamicGuides = settings.value(QStringLiteral("dynamicGuides"), d.dynamicGuides).toBool();
    p.crosshairCursor =
        settings.value(QStringLiteral("crosshairCursor"), d.crosshairCursor).toBool();

    p.theme = settings.value(QStringLiteral("theme"), d.theme).toString();
    if (p.theme != QLatin1String("light") && p.theme != QLatin1String("dark"))
        p.theme = QStringLiteral("system");
    p.iconSize = settings.value(QStringLiteral("iconSize"), d.iconSize).toInt();
    if (!kIconSizes.contains(p.iconSize))
        p.iconSize = d.iconSize;
    p.showTooltips = settings.value(QStringLiteral("showTooltips"), d.showTooltips).toBool();
    p.showHintBar = settings.value(QStringLiteral("showHintBar"), d.showHintBar).toBool();
    p.glass = settings.value(QStringLiteral("glass"), d.glass).toBool();

    p.uiScale =
        qBound(1.0, settings.value(QStringLiteral("uiScale"), d.uiScale).toDouble(), 2.0);
    p.largeHandles = settings.value(QStringLiteral("largeHandles"), d.largeHandles).toBool();
    p.highContrastSelection =
        settings.value(QStringLiteral("highContrastSelection"), d.highContrastSelection)
            .toBool();

    const QString colourJson = settings.value(QStringLiteral("colour")).toString();
    if (!colourJson.isEmpty()) {
        p.colour = Ink::CmsSettings::fromJson(
            QJsonDocument::fromJson(colourJson.toUtf8()).object());
    }

    p.updateRepository = settings.value(QStringLiteral("updateRepo")).toString();
    p.updateBranch = settings.value(QStringLiteral("updateBranch")).toString();
    p.checkForUpdatesOnLaunch =
        settings.value(QStringLiteral("checkForUpdatesOnLaunch"), d.checkForUpdatesOnLaunch)
            .toBool();
    p.lastSeenVersion = settings.value(QStringLiteral("lastSeenVersion")).toString();
    p.aiProvider = settings.value(QStringLiteral("aiProvider"), d.aiProvider).toString();
    p.aiModel = settings.value(QStringLiteral("aiModel")).toString();
    p.aiEndpoint = settings.value(QStringLiteral("aiEndpoint")).toString();

    const QString companyJson = settings.value(QStringLiteral("companyScheme")).toString();
    if (!companyJson.isEmpty()) {
        p.companyScheme = Ink::Scheme::fromJson(
            QJsonDocument::fromJson(companyJson.toUtf8()).object());
    }

    const QString pageJson = settings.value(QStringLiteral("newPublication")).toString();
    if (!pageJson.isEmpty()) {
        p.newPublication =
            Doc::PageSetup::fromJson(QJsonDocument::fromJson(pageJson.toUtf8()).object());
    }

    settings.beginGroup(QStringLiteral("details"));
    for (const QString &field : UserDetails::allFields()) {
        const QString value = settings.value(field).toString();
        if (!value.isEmpty())
            p.details.fields.insert(field, value);
    }
    settings.endGroup();

    return p;
}

void savePreferences(const Preferences &p)
{
    QSettings settings = openSettings();
    const Preferences d;

    put(settings, QStringLiteral("unit"), Units::token(p.unit), Units::token(d.unit));
    put(settings, QStringLiteral("showStartupAssistant"), p.showStartupAssistant,
        d.showStartupAssistant);
    put(settings, QStringLiteral("restoreLastSession"), p.restoreLastSession,
        d.restoreLastSession);
    put(settings, QStringLiteral("recentCount"), p.recentCount, d.recentCount);
    put(settings, QStringLiteral("showHowTo"), p.showHowTo, d.showHowTo);
    put(settings, QStringLiteral("templatesFolder"), p.myTemplatesFolder, QString());
    put(settings, QStringLiteral("imagePainterCmd"), p.pictureEditorCommand, QString());

    put(settings, QStringLiteral("autosave"), p.autosave, d.autosave);
    put(settings, QStringLiteral("autosaveMinutes"), p.autosaveMinutes, d.autosaveMinutes);
    put(settings, QStringLiteral("keepBackup"), p.keepBackup, d.keepBackup);
    put(settings, QStringLiteral("keepVersions"), p.keepVersions, d.keepVersions);
    put(settings, QStringLiteral("versionsLimitMB"), p.versionsLimitMB, d.versionsLimitMB);

    put(settings, QStringLiteral("snapTolerance"), p.snapTolerance, d.snapTolerance);
    put(settings, QStringLiteral("dynamicGuides"), p.dynamicGuides, d.dynamicGuides);
    put(settings, QStringLiteral("crosshairCursor"), p.crosshairCursor, d.crosshairCursor);

    put(settings, QStringLiteral("theme"), p.theme, d.theme);
    put(settings, QStringLiteral("iconSize"), p.iconSize, d.iconSize);
    put(settings, QStringLiteral("showTooltips"), p.showTooltips, d.showTooltips);
    put(settings, QStringLiteral("showHintBar"), p.showHintBar, d.showHintBar);
    put(settings, QStringLiteral("glass"), p.glass, d.glass);

    put(settings, QStringLiteral("uiScale"), p.uiScale, d.uiScale);
    put(settings, QStringLiteral("largeHandles"), p.largeHandles, d.largeHandles);
    put(settings, QStringLiteral("highContrastSelection"), p.highContrastSelection,
        d.highContrastSelection);

    put(settings, QStringLiteral("colour"),
        p.colour == d.colour
            ? QString()
            : QString::fromUtf8(QJsonDocument(p.colour.toJson()).toJson(QJsonDocument::Compact)),
        QString());

    put(settings, QStringLiteral("updateRepo"), p.updateRepository, QString());
    put(settings, QStringLiteral("updateBranch"), p.updateBranch, QString());
    put(settings, QStringLiteral("checkForUpdatesOnLaunch"), p.checkForUpdatesOnLaunch,
        d.checkForUpdatesOnLaunch);
    put(settings, QStringLiteral("lastSeenVersion"), p.lastSeenVersion, QString());
    put(settings, QStringLiteral("aiProvider"), p.aiProvider, d.aiProvider);
    put(settings, QStringLiteral("aiModel"), p.aiModel, QString());
    put(settings, QStringLiteral("aiEndpoint"), p.aiEndpoint, QString());
    put(settings, QStringLiteral("companyScheme"),
        p.companyScheme.isEmpty()
            ? QString()
            : QString::fromUtf8(
                  QJsonDocument(p.companyScheme.toJson()).toJson(QJsonDocument::Compact)),
        QString());

    put(settings, QStringLiteral("newPublication"),
        p.newPublication.toJson() == d.newPublication.toJson()
            ? QString()
            : QString::fromUtf8(
                  QJsonDocument(p.newPublication.toJson()).toJson(QJsonDocument::Compact)),
        QString());

    settings.beginGroup(QStringLiteral("details"));
    for (const QString &field : UserDetails::allFields()) {
        const QString value = p.details.value(field);
        if (value.isEmpty())
            settings.remove(field);
        else
            settings.setValue(field, value);
    }
    settings.endGroup();

    settings.sync();
}

namespace {

Preferences *g_current = nullptr;

} // namespace

const Preferences &preferences()
{
    if (!g_current)
        g_current = new Preferences(loadPreferences());
    return *g_current;
}

void setPreferences(const Preferences &p)
{
    if (!g_current)
        g_current = new Preferences(p);
    else
        *g_current = p;
    savePreferences(p);
}

QString preferencesPath()
{
    return openSettings().fileName();
}

QString expandFields(const QString &text, const Doc::Publication *publication)
{
    if (!text.contains(QChar(0x00AB))) // «
        return text;

    QString out = text;
    const auto substitute = [&out](const QString &field, const QString &value) {
        out.replace(QChar(0x00AB) + field + QChar(0x00BB), value);
    };

    // The publication's own variables first: a variable set in the job is set
    // deliberately, and a global detail of the same name must not win over it.
    if (publication) {
        const QHash<QString, QString> &variables = publication->variables();
        for (auto it = variables.cbegin(); it != variables.cend(); ++it)
            substitute(it.key(), it.value());
    }
    const QMap<QString, QString> &details = preferences().details.fields;
    for (auto it = details.cbegin(); it != details.cend(); ++it)
        substitute(it.key(), it.value());

    // Anything left is left: a visible `«Client»` is a question, and an empty
    // space where a name should be is a mystery.
    return out;
}

QStringList dateTimeFormats()
{
    return {
        QStringLiteral("d MMMM yyyy"),         // 4 December 2026
        QStringLiteral("dd/MM/yyyy"),          // 04/12/2026
        QStringLiteral("ddd d MMM yyyy"),      // Fri 4 Dec 2026
        QStringLiteral("dddd d MMMM yyyy"),    // Friday 4 December 2026
        QStringLiteral("yyyy-MM-dd"),          // 2026-12-04
        QStringLiteral("MMMM yyyy"),           // December 2026
        QStringLiteral("hh:mm"),               // 14:05
        QStringLiteral("hh:mm:ss"),            // 14:05:22
        QStringLiteral("d MMMM yyyy, hh:mm"),  // 4 December 2026, 14:05
        QStringLiteral("yyyy-MM-dd hh:mm:ss"), // 2026-12-04 14:05:22
    };
}

} // namespace App

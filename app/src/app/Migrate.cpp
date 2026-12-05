#include "Migrate.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSettings>

namespace App {
namespace Migrate {

namespace {

/** The marker that makes this one-shot. Its value names what was migrated
 *  from rather than being a bare `true`, so a later migration from somewhere
 *  else is a different key's business and not a flag to re-use. */
const QLatin1String kMarker("migratedFrom");
const QLatin1String kMarkerValue("python");

struct Rename
{
    const char *python;
    const char *ours;
};

/** The five docs/PYTHON-GAP-AUDIT.md §3.1 measured, in the order that table
 *  lists them. The *values* need no conversion in any of the five:
 *  `units=px` is already `Units::token(Pixels)`, `recent` is already a
 *  QStringList in the file, and the three booleans are booleans — which is
 *  why the whole of this is a copy from one key to another. */
const Rename kRenames[] = {
    {"showStartup", "showStartupAssistant"},
    {"units", "unit"},
    {"smartguides", "dynamicGuides"},
    {"autoUpdate", "checkForUpdatesOnLaunch"},
    {"recent", "recentFiles"},
};

/** A name beside `path` that nothing is using yet. The timestamp is for the
 *  person reading the directory, not for uniqueness: it has second
 *  resolution, `QFile::copy` will not write over an existing file, and two
 *  attempts in one second would otherwise abandon the migration rather than
 *  back it up. Never overwriting an earlier copy is the rule; refusing to
 *  make a new one is not. */
QString unusedBackupName(const QString &path)
{
    const QString stem =
        path + QStringLiteral(".bak-")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"));
    if (!QFile::exists(stem))
        return stem;
    for (int n = 2;; ++n) {
        const QString candidate = stem + QLatin1Char('-') + QString::number(n);
        if (!QFile::exists(candidate))
            return candidate;
    }
}

} // namespace

QString Report::summary() const
{
    if (!problem.isEmpty())
        return problem;
    if (!ran || (carried.isEmpty() && cleared.isEmpty()))
        return {};

    QStringList parts;
    if (!carried.isEmpty())
        parts.append(QStringLiteral("carried ") + carried.join(QStringLiteral(", ")));
    if (!cleared.isEmpty())
        parts.append(QStringLiteral("dropped ") + cleared.join(QStringLiteral(", ")));

    QString line =
        QStringLiteral("preferences, once: ") + parts.join(QStringLiteral("; "));
    if (!backup.isEmpty())
        line += QStringLiteral(". The file as it was is ") + backup;
    return line;
}

Report fromPython()
{
    Report report;

    // No explicit path: QSettings builds it from the organisation and
    // application names main() sets, which is the file this run would read
    // and write anyway. That is what keeps the `~/.config` decoy out of this.
    QSettings settings;
    if (settings.value(kMarker).toString() == kMarkerValue)
        return report; // done once already, and once is the contract

    // Before anything is written, because the file holds a preference Jan set
    // by hand and there is no other copy of it. Named for the moment it was
    // taken, so it cannot overwrite an earlier one.
    const QString path = settings.fileName();
    if (QFile::exists(path)) {
        const QString backup = unusedBackupName(path);
        if (!QFile::copy(path, backup)) {
            // Nothing is written without the copy. The marker is not written
            // either, so the next run tries again rather than this being the
            // one chance that was quietly missed — and it is said in both
            // places, because a migration that did not happen and said
            // nothing is indistinguishable from one that did.
            report.problem = QStringLiteral("preferences left alone: could not copy ")
                             + path + QStringLiteral(" to ") + backup;
            qWarning("%s", qPrintable(report.problem));
            return report;
        }
        report.backup = backup;
    }

    // The Python value only where our own key is absent, so that an edit made
    // in the new window always wins over a stale Python one. The Python keys
    // themselves stay: the Python app may still be run from a terminal after
    // the swap, and it needs them.
    for (const Rename &rename : kRenames) {
        const QString ours = QString::fromLatin1(rename.ours);
        const QString python = QString::fromLatin1(rename.python);
        if (settings.contains(ours) || !settings.contains(python))
            continue;
        settings.setValue(ours, settings.value(python));
        report.carried.append(python + QStringLiteral(" → ") + ours);
    }

    // And JAN-83's two keys, which are already in this build's own names and
    // are not Jan's at all: a run with his `XDG_CONFIG_HOME` but an agent's
    // `$HOME` saved two throwaway publications into his real settings file,
    // and they are now the whole of his Open Recent
    // (docs/PYTHON-GAP-AUDIT.md §3.2). The folder they were in was deleted,
    // so the rule that removes them is that the file has to exist — which is
    // the rule for any recent file, and takes nothing real away from anyone.
    const QString recentKey = QStringLiteral("recentFiles");
    const QStringList recent = settings.value(recentKey).toStringList();
    QStringList live;
    for (const QString &file : recent) {
        if (QFileInfo::exists(file))
            live.append(file);
        else
            report.cleared.append(recentKey + QLatin1Char('=') + file);
    }
    if (live.size() != recent.size()) {
        if (live.isEmpty())
            settings.remove(recentKey);
        else
            settings.setValue(recentKey, live);
    }

    const QString directoryKey = QStringLiteral("lastDirectory");
    const QString lastDirectory = settings.value(directoryKey).toString();
    if (!lastDirectory.isEmpty() && !QFileInfo(lastDirectory).isDir()) {
        settings.remove(directoryKey);
        report.cleared.append(directoryKey + QLatin1Char('=') + lastDirectory);
    }

    settings.setValue(kMarker, kMarkerValue);
    settings.sync();
    report.ran = true;

    // Saying what happened is `main()`'s job and not this file's, and that is
    // not only tidiness. On Jan's machine Qt is built against journald, so
    // `qInfo` and `qWarning` go to `journalctl --user` and never to stderr —
    // measured, not assumed. A line meant for the person doing the install
    // has to be written to the stream the installer is watching, which is
    // what `Report::summary()` is for and where main.cpp prints it.
    return report;
}

} // namespace Migrate
} // namespace App

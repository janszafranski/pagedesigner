#include "Session.h"

#include "../doc/PagcFile.h"
#include "../doc/Publication.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace App {
namespace Session {

namespace {

/** This build's own data directory —
 *  `$XDG_DATA_HOME/justapagecreator/PAGEdesigner`, which QStandardPaths builds
 *  out of the organisation and application names `main()` sets.
 *
 *  Deliberately **not** the Python app's `$XDG_DATA_HOME/pagecreator`.
 *  docs/CARRY-OVER.md §4's rule is that the old directory must not be
 *  *renamed away*, because Jan's recent files are in it — not that new things
 *  should be written into it. A recovery copy is a new thing, and one root for
 *  everything this build writes is what makes `--where` a short list and an
 *  uninstall one `rm -rf`. */
QString dataDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

/** A recovery copy's file name, from the window's key. Hashed, because the
 *  key may be a path and a path is not a file name. */
QString fileNameFor(const QString &key)
{
    const QByteArray hash =
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
    return QString::fromLatin1(hash);
}

QString sidecarFor(const QString &recoveryPath)
{
    return recoveryPath + QStringLiteral(".json");
}

QSettings openSettings()
{
    return QSettings();
}

const QLatin1String kLayoutGroup("workspaceLayouts");

} // namespace

// ------------------------------------------------------ restore last session

void remember(const QVector<OpenFile> &files)
{
    QSettings settings = openSettings();
    QStringList paths;
    QStringList pages;
    for (const OpenFile &file : files) {
        if (file.path.isEmpty())
            continue; // an unsaved publication has nothing to reopen
        paths.append(file.path);
        pages.append(QString::number(file.page));
    }
    if (paths.isEmpty()) {
        settings.remove(QStringLiteral("lastSession"));
        settings.remove(QStringLiteral("lastSessionPages"));
    } else {
        settings.setValue(QStringLiteral("lastSession"), paths);
        settings.setValue(QStringLiteral("lastSessionPages"), pages);
    }
    settings.sync();
}

QVector<OpenFile> lastSession()
{
    QSettings settings = openSettings();
    const QStringList paths = settings.value(QStringLiteral("lastSession")).toStringList();
    const QStringList pages =
        settings.value(QStringLiteral("lastSessionPages")).toStringList();

    QVector<OpenFile> out;
    for (int i = 0; i < paths.size(); ++i) {
        // A file that has since been moved or deleted is left out: offering to
        // reopen something that is not there is worse than not offering.
        if (!QFileInfo(paths.at(i)).isFile())
            continue;
        OpenFile file;
        file.path = paths.at(i);
        file.page = i < pages.size() ? pages.at(i).toInt() : 0;
        out.append(file);
    }
    return out;
}

void forgetSession()
{
    remember({});
}

// ----------------------------------------------------- autosave and recovery

QString recoveryDirectory()
{
    return dataDirectory() + QStringLiteral("/recovery");
}

QString writeAutosave(const Doc::Publication *publication, const QString &path,
                      const QString &key, QString *error)
{
    if (!publication || key.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is nothing to autosave.");
        return {};
    }
    const QString directory = recoveryDirectory();
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QStringLiteral("%1 could not be created.").arg(directory);
        return {};
    }

    const QString recovery =
        directory + QLatin1Char('/') + fileNameFor(key) + Doc::PagcFile::extension();
    if (!Doc::PagcFile::write(recovery, publication, error))
        return {};

    // The sidecar is what makes the copy offerable: a hashed file name cannot
    // say what publication it is or where it came from, and a recovery dialog
    // that listed hashes would be useless.
    QJsonObject meta;
    meta[QStringLiteral("original")] = path;
    meta[QStringLiteral("title")] =
        path.isEmpty() ? publication->name() : QFileInfo(path).fileName();
    // With milliseconds: the recovery copy is written within the same second
    // as the save that preceded it, and a timestamp truncated to the second
    // would make a fresh copy look older than the file it came from.
    meta[QStringLiteral("saved")] =
        QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    QSaveFile sidecar(sidecarFor(recovery));
    if (sidecar.open(QIODevice::WriteOnly)) {
        sidecar.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
        sidecar.commit();
    }
    return recovery;
}

QVector<Recovery> pendingRecoveries()
{
    QVector<Recovery> out;
    QDir dir(recoveryDirectory());
    const QStringList files = dir.entryList(
        {QStringLiteral("*%1").arg(Doc::PagcFile::extension())}, QDir::Files);
    for (const QString &file : files) {
        Recovery recovery;
        recovery.path = dir.filePath(file);
        QFile sidecar(sidecarFor(recovery.path));
        if (sidecar.open(QIODevice::ReadOnly)) {
            const QJsonObject meta = QJsonDocument::fromJson(sidecar.readAll()).object();
            recovery.original = meta.value(QStringLiteral("original")).toString();
            recovery.title = meta.value(QStringLiteral("title")).toString();
            recovery.saved = QDateTime::fromString(
                meta.value(QStringLiteral("saved")).toString(), Qt::ISODateWithMs);
        }
        if (!recovery.saved.isValid())
            recovery.saved = QFileInfo(recovery.path).lastModified();
        if (recovery.title.isEmpty())
            recovery.title = QStringLiteral("Untitled Publication");
        if (!recovery.original.isEmpty()) {
            const QFileInfo original(recovery.original);
            // `<=` and not `<`, because the two sides are not the same clock
            // read at the same moment: `saved` is the wall clock written into
            // the sidecar when the copy was taken, and `lastModified()` is the
            // file system's mtime for the original, both truncated to the
            // millisecond. An autosave taken immediately after a save — which
            // is the ordinary case, not a corner — lands in the same
            // millisecond often enough to matter, and a strict `<` then calls
            // the fresh copy stale. The copy is written *after* the original,
            // so a tie means newer.
            recovery.newerThanOriginal =
                !original.exists() || original.lastModified() <= recovery.saved;
        }
        out.append(recovery);
    }
    std::sort(out.begin(), out.end(), [](const Recovery &a, const Recovery &b) {
        return a.saved > b.saved;
    });
    return out;
}

void clearAutosave(const QString &key)
{
    if (key.isEmpty())
        return;
    const QString recovery = recoveryDirectory() + QLatin1Char('/') + fileNameFor(key)
        + Doc::PagcFile::extension();
    QFile::remove(recovery);
    QFile::remove(sidecarFor(recovery));
}

bool discardRecovery(const QString &recoveryPath)
{
    if (recoveryPath.isEmpty())
        return false;
    QFile::remove(sidecarFor(recoveryPath));
    return QFile::remove(recoveryPath);
}

bool hasPendingRecoveries()
{
    QDir dir(recoveryDirectory());
    return !dir.entryList({QStringLiteral("*%1").arg(Doc::PagcFile::extension())},
                          QDir::Files)
                .isEmpty();
}

// ------------------------------------------------------- workspace layouts

QStringList builtInLayouts()
{
    // UI spec §3's View ▸ Workspace, in its order.
    return {QStringLiteral("Default"), QStringLiteral("Typography"), QStringLiteral("Layout")};
}

QStringList layoutNames()
{
    QStringList out = builtInLayouts();
    QSettings settings = openSettings();
    settings.beginGroup(kLayoutGroup);
    for (const QString &name : settings.value(QStringLiteral("order")).toStringList()) {
        if (!out.contains(name))
            out.append(name);
    }
    settings.endGroup();
    return out;
}

Layout layout(const QString &name)
{
    Layout out;
    if (name.isEmpty())
        return out;
    if (builtInLayouts().contains(name)) {
        out.name = name;
        out.preset = name;
        return out;
    }
    QSettings settings = openSettings();
    settings.beginGroup(kLayoutGroup);
    if (!settings.value(QStringLiteral("order")).toStringList().contains(name)) {
        settings.endGroup();
        return out;
    }
    out.name = name;
    out.state = settings.value(name + QStringLiteral("/state")).toByteArray();
    out.geometry = settings.value(name + QStringLiteral("/geometry")).toByteArray();
    settings.endGroup();
    return out;
}

bool saveLayout(const Layout &layout, QString *error)
{
    if (layout.name.isEmpty()) {
        if (error)
            *error = QStringLiteral("A layout needs a name.");
        return false;
    }
    if (builtInLayouts().contains(layout.name)) {
        if (error)
            *error = QStringLiteral("“%1” is one of the built-in layouts. Choose another name.")
                         .arg(layout.name);
        return false;
    }
    if (layout.state.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is no arrangement to save.");
        return false;
    }

    QSettings settings = openSettings();
    settings.beginGroup(kLayoutGroup);
    QStringList order = settings.value(QStringLiteral("order")).toStringList();
    if (!order.contains(layout.name))
        order.append(layout.name);
    settings.setValue(QStringLiteral("order"), order);
    settings.setValue(layout.name + QStringLiteral("/state"), layout.state);
    settings.setValue(layout.name + QStringLiteral("/geometry"), layout.geometry);
    settings.endGroup();
    settings.sync();
    return true;
}

bool removeLayout(const QString &name)
{
    if (name.isEmpty() || builtInLayouts().contains(name))
        return false;
    QSettings settings = openSettings();
    settings.beginGroup(kLayoutGroup);
    QStringList order = settings.value(QStringLiteral("order")).toStringList();
    if (!order.removeAll(name))
        return false;
    settings.setValue(QStringLiteral("order"), order);
    settings.remove(name);
    settings.endGroup();
    settings.sync();
    if (currentLayout() == name)
        setCurrentLayout(builtInLayouts().first());
    return true;
}

QString currentLayout()
{
    const QString name =
        openSettings().value(QStringLiteral("workspaceLayout")).toString();
    return layoutNames().contains(name) ? name : builtInLayouts().first();
}

void setCurrentLayout(const QString &name)
{
    QSettings settings = openSettings();
    settings.setValue(QStringLiteral("workspaceLayout"), name);
    settings.sync();
}

// ------------------------------------------------ the window as it was left

void rememberWindow(const WindowState &window)
{
    QSettings settings = openSettings();
    settings.setValue(QStringLiteral("window/geometry"), window.geometry);
    settings.setValue(QStringLiteral("window/state"), window.state);
    settings.sync();
}

WindowState lastWindow()
{
    QSettings settings = openSettings();
    WindowState out;
    out.geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    out.state = settings.value(QStringLiteral("window/state")).toByteArray();
    return out;
}

void forgetWindow()
{
    QSettings settings = openSettings();
    settings.remove(QStringLiteral("window"));
    settings.sync();
}

// ------------------------------------------- where the welcome surface sits

QRect assistantPlace()
{
    return openSettings().value(QStringLiteral("startupAssistantPlace")).toRect();
}

void setAssistantPlace(const QRect &place)
{
    QSettings settings = openSettings();
    // An empty rectangle is "nowhere", not a place: writing one would hand the
    // next run a zero-sized surface and no way back to the default.
    if (place.isEmpty())
        settings.remove(QStringLiteral("startupAssistantPlace"));
    else
        settings.setValue(QStringLiteral("startupAssistantPlace"), place);
    settings.sync();
}

} // namespace Session
} // namespace App

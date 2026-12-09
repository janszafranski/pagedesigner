#include "SuiteTheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>

#include <execinfo.h>
#include <cstdio>

namespace SuiteTheme {

namespace {

bool g_pinned = false;

/** Ours, from theirs. `std::nullopt` for anything that is not one of the three
 *  — a hand-edited file, or a mode a later version of the suite invents.
 *
 *  Falling back to our own preference is right there; inventing `auto` is not,
 *  because `auto` is a choice somebody made and this is the absence of one. */
std::optional<DesktopTheme::Mode> fromKey(const QString &key)
{
    for (const DesktopTheme::Mode m :
         {DesktopTheme::Mode::Auto, DesktopTheme::Mode::Light, DesktopTheme::Mode::Dark}) {
        if (DesktopTheme::modeKey(m) == key)
            return m;
    }
    return std::nullopt;
}

} // namespace

QString path()
{
    const QString override = qEnvironmentVariable("JUSTA_THEME_FILE");
    if (!override.isEmpty())
        return override;
    // Expanded the way the seven Python applications expand it, and not through
    // XDG_DATA_HOME or QStandardPaths — see the note in the header.
    return QDir(QDir::homePath())
        .filePath(QStringLiteral(".local/share/justapps/theme.json"));
}

std::optional<DesktopTheme::Mode> read()
{
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return std::nullopt;
    return fromKey(doc.object().value(QStringLiteral("mode")).toString());
}

bool write(DesktopTheme::Mode mode)
{
    if (qEnvironmentVariableIsSet("JAN309_TRACE")) {
        void *frames[24];
        const int n = backtrace(frames, 24);
        fprintf(stderr, "\n=== SuiteTheme::write(%s) ===\n",
                qUtf8Printable(DesktopTheme::modeKey(mode)));
        backtrace_symbols_fd(frames, n, 2);
    }
    // Nothing to say: the file already says this, and a window repainting
    // itself in the scheme it is already in has no business touching a file
    // seven other applications read.
    if (const std::optional<DesktopTheme::Mode> have = read(); have && *have == mode)
        return true;

    const QString file = path();
    if (!QDir().mkpath(QFileInfo(file).absolutePath()))
        return false;
    QJsonObject o;
    // `modeKey` and nothing else, ever: it is the one place the suite's three
    // spellings are written down, and a fourth spelling would quietly set the
    // whole collection back to following the desktop.
    o.insert(QStringLiteral("mode"), DesktopTheme::modeKey(mode));
    // QSaveFile, with one reason on top of the usual: an interrupted write here
    // would hand a half-written file to seven applications that are not this
    // one.
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    out.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    return out.commit();
}

void pinForThisRun()
{
    g_pinned = true;
}

bool isPinned()
{
    return g_pinned;
}

Follower::Follower(QObject *parent)
    : QObject(parent)
    , m_watcher(new QFileSystemWatcher(this))
    , m_settle(new QTimer(this))
    , m_seen(read())
{
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_settle->start(); });
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this,
            [this] { m_settle->start(); });
    // One re-read per burst, and the file has finished being written by the time
    // it is read: a replace-by-rename arrives as several events in a row. The
    // suite settles on 120ms, `DesktopTheme`'s own follower settles on 120ms,
    // and there is no reason for a third number.
    m_settle->setSingleShot(true);
    m_settle->setInterval(120);
    connect(m_settle, &QTimer::timeout, this, &Follower::check);
    rewatch();
}

void Follower::setMode(DesktopTheme::Mode mode)
{
    m_seen = mode;
    write(mode);
    // The directory may have only just been created, so there may be something
    // to watch now that there was not at construction.
    rewatch();
}

void Follower::check()
{
    rewatch();
    if (isPinned())
        return;
    const std::optional<DesktopTheme::Mode> now = read();
    // No opinion is not a reason to change the scheme: a file deleted, or a
    // half-written one, leaves the window in whatever it was in.
    if (!now)
        return;
    if (m_seen && *now == *m_seen)
        return;
    m_seen = now;
    Q_EMIT modeChanged(*now);
}

void Follower::rewatch()
{
    const QString file = path();
    QStringList want;
    for (const QString &p : {file, QFileInfo(file).absolutePath()}) {
        if (QFileInfo::exists(p))
            want.append(p);
    }
    const QStringList have = m_watcher->files() + m_watcher->directories();
    for (const QString &gone : have) {
        if (!want.contains(gone))
            m_watcher->removePath(gone);
    }
    for (const QString &fresh : want) {
        if (!have.contains(fresh))
            m_watcher->addPath(fresh);
    }
}

} // namespace SuiteTheme

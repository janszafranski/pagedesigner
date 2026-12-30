#include "Versions.h"

#include "../doc/PagcFile.h"
#include "../doc/Publication.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QUuid>

#include <algorithm>

namespace App {
namespace Versions {

namespace {

const QLatin1String kCopySuffix(".pagc.z");
const QLatin1String kPreviewSuffix(".png");
const QLatin1String kStampFormat("yyyyMMdd'T'HHmmsszzz");

/** The days before today that keep one version each; before them, one a
 *  week. */
constexpr int kDailyDays = 30;

QString historyDirectory(const QString &historyId)
{
    return directory() + QLatin1Char('/') + historyId;
}

/** A history id is a folder name, so only what `newHistoryId()` makes is
 *  accepted — a hand-edited `.pagc` must not be able to name `..`. */
bool isHistoryId(const QString &id)
{
    return !QUuid::fromString(id).isNull();
}

} // namespace

QString directory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/versions");
}

QString newHistoryId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString record(const QString &historyId, const QString &path, const QImage &preview,
               QString *error, const QDateTime &when)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return QString();
    };
    if (!isHistoryId(historyId))
        return fail(QStringLiteral("The publication has no version history."));

    QFile saved(path);
    if (!saved.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("%1 could not be read back: %2").arg(path, saved.errorString()));
    const QByteArray bytes = saved.readAll();

    const QString folder = historyDirectory(historyId);
    if (!QDir().mkpath(folder))
        return fail(QStringLiteral("%1 could not be created.").arg(folder));

    const QDateTime at = (when.isValid() ? when : QDateTime::currentDateTime()).toUTC();
    const QString stem = folder + QLatin1Char('/') + at.toString(kStampFormat);
    QSaveFile copy(stem + kCopySuffix);
    if (!copy.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("%1 could not be written: %2")
                        .arg(copy.fileName(), copy.errorString()));
    copy.write(qCompress(bytes));
    if (!copy.commit())
        return fail(QStringLiteral("%1 could not be written: %2")
                        .arg(copy.fileName(), copy.errorString()));

    // The preview is a convenience: a version without one is still a version.
    if (!preview.isNull())
        preview.save(stem + kPreviewSuffix, "PNG");
    return stem + kCopySuffix;
}

QVector<Version> list(const QString &historyId)
{
    QVector<Version> out;
    if (!isHistoryId(historyId))
        return out;
    const QDir dir(historyDirectory(historyId));
    const QFileInfoList files =
        dir.entryInfoList({QStringLiteral("*") + kCopySuffix}, QDir::Files);
    for (const QFileInfo &info : files) {
        const QString stem = info.fileName().chopped(kCopySuffix.size());
        QDateTime saved = QDateTime::fromString(stem, kStampFormat);
        if (!saved.isValid())
            continue; // not one of ours
        saved.setTimeZone(QTimeZone::UTC);
        Version v;
        v.historyId = historyId;
        v.file = info.absoluteFilePath();
        v.preview = dir.absoluteFilePath(stem + kPreviewSuffix);
        v.saved = saved;
        v.bytes = info.size() + QFileInfo(v.preview).size();
        out.append(v);
    }
    std::sort(out.begin(), out.end(),
              [](const Version &a, const Version &b) { return a.saved > b.saved; });
    return out;
}

QVector<Version> all()
{
    QVector<Version> out;
    const QStringList histories = QDir(directory()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &id : histories)
        out += list(id);
    return out;
}

QVector<Version> toPrune(const QVector<Version> &versions, const QDateTime &now,
                         qint64 limitBytes)
{
    const QDate today = now.toLocalTime().date();

    // Newest first, so the first version seen in a day or a week is the one
    // that day or week keeps.
    QVector<Version> sorted = versions;
    std::sort(sorted.begin(), sorted.end(),
              [](const Version &a, const Version &b) { return a.saved > b.saved; });

    QVector<Version> kept;
    QVector<Version> gone;
    QHash<QString, int> newest; // history -> index in `kept` of its newest
    QSet<QString> buckets;      // "history|bucket" already holding a version
    for (const Version &v : std::as_const(sorted)) {
        const QDate day = v.saved.toLocalTime().date();
        const qint64 ago = day.daysTo(today);
        bool keep = true;
        if (ago > 0) {
            QString bucket;
            if (ago <= kDailyDays) {
                bucket = day.toString(Qt::ISODate);
            } else {
                int year = 0;
                const int week = day.weekNumber(&year);
                bucket = QStringLiteral("%1-W%2").arg(year).arg(week);
            }
            const QString key = v.historyId + QLatin1Char('|') + bucket;
            keep = !buckets.contains(key);
            buckets.insert(key);
        }
        if (!keep) {
            gone.append(v);
            continue;
        }
        if (!newest.contains(v.historyId))
            newest.insert(v.historyId, kept.size());
        kept.append(v);
    }

    qint64 total = 0;
    for (const Version &v : std::as_const(kept))
        total += v.bytes;
    // Oldest first, over every history: the size limit is the computer's, not
    // one publication's.
    for (int i = kept.size() - 1; i >= 0 && total > limitBytes; --i) {
        if (newest.value(kept.at(i).historyId) == i)
            continue;
        total -= kept.at(i).bytes;
        gone.append(kept.at(i));
    }
    return gone;
}

int prune(qint64 limitBytes, const QDateTime &now)
{
    const QVector<Version> gone = toPrune(all(), now, limitBytes);
    int removed = 0;
    for (const Version &v : gone) {
        if (QFile::remove(v.file))
            ++removed;
        QFile::remove(v.preview);
    }
    return removed;
}

bool restore(const Version &version, Doc::Publication *publication, QString *error)
{
    QFile file(version.file);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("The version could not be read: %1").arg(file.errorString());
        return false;
    }
    const QByteArray bytes = qUncompress(file.readAll());
    if (bytes.isEmpty()) {
        if (error)
            *error = QStringLiteral("The version is damaged and could not be opened.");
        return false;
    }

    // PagcFile reads files, so the version goes through one for a moment: the
    // same reader as Open, and so the same conversions and the same errors.
    QTemporaryDir scratch;
    const QString path = scratch.filePath(QStringLiteral("version") + Doc::PagcFile::extension());
    QFile out(path);
    if (!scratch.isValid() || !out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size()) {
        if (error)
            *error = QStringLiteral("The version could not be unpacked.");
        return false;
    }
    out.close();

    const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(path, publication);
    if (!r.ok) {
        if (error)
            *error = r.error;
        return false;
    }
    publication->setFilePath(QString());
    publication->setHistoryId(QString());
    publication->setModified(true);
    return true;
}

} // namespace Versions
} // namespace App

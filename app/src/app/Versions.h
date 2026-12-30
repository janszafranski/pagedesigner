#pragma once

#include <QDateTime>
#include <QImage>
#include <QString>
#include <QVector>

namespace Doc {
class Publication;
}

// File ▸ Version History (JAN-1096): every save keeps a compressed copy of
// what was saved, on this computer, so an earlier one can be opened again.
//
// Kept under the data directory and not beside the file, and filed by the
// `history` id written into the `.pagc` rather than by its path, so renaming
// or moving the publication keeps its history (docs/FORMATS.md §9). Nothing
// here talks to a server.
namespace App {
namespace Versions {

/** One kept version. */
struct Version
{
    /** The history it belongs to — the folder it is in. */
    QString historyId;
    /** The compressed `.pagc`. */
    QString file;
    /** Page 1 as a picture, for the list. May not exist. */
    QString preview;
    /** When it was saved, in UTC. */
    QDateTime saved;
    /** The compressed copy and its preview together. */
    qint64 bytes = 0;
};

/** `versions/` under the same data root as the recovery copies. */
QString directory();

/** A history id for a publication that has none yet. */
QString newHistoryId();

/** Keep the file just saved at @a path as a version of @a historyId, with
 *  @a preview beside it, and remember @a path as what the history is called.
 *  The copy is of the bytes on disk, so a version is exactly what was saved.
 *  Returns the version's file, or empty with the reason in @a error. */
QString record(const QString &historyId, const QString &path, const QImage &preview,
               QString *error = nullptr, const QDateTime &when = QDateTime());

/** Every version of @a historyId, newest first. */
QVector<Version> list(const QString &historyId);

/** Every version of every history, in no particular order. */
QVector<Version> all();

/** Which of @a versions the schedule no longer keeps, as of @a now:
 *
 *  - every version saved today is kept;
 *  - for the 30 days before today, the newest of each day;
 *  - before that, the newest of each week, Monday to Sunday;
 *
 *  each history on its own. Then, while what is left together is bigger than
 *  @a limitBytes, the oldest goes — across histories, but never the newest
 *  version of any history, so a publication always keeps at least its last
 *  save. Days are this computer's local days. No files are touched. */
QVector<Version> toPrune(const QVector<Version> &versions, const QDateTime &now,
                         qint64 limitBytes);

/** Remove what `toPrune()` names from disk. Returns how many went. */
int prune(qint64 limitBytes, const QDateTime &now = QDateTime::currentDateTime());

/** Read @a version into @a publication, as a new publication: no file path and
 *  no history, so saving it asks where and cannot write over the original. */
bool restore(const Version &version, Doc::Publication *publication, QString *error = nullptr);

} // namespace Versions
} // namespace App

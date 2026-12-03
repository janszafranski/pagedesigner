#pragma once

#include <QString>
#include <QStringList>

namespace Doc {

class Publication;

/** `.pagc` — our own publication format. The schema is in docs/FORMATS.md.
 *
 *  The extension does not change and is not migrated away: every publication
 *  Jan has saved out of the Python PAGEdesigner is named with it, and an
 *  extension is a compatibility promise (docs/CARRY-OVER.md §4). So this reader
 *  takes two shapes of file:
 *
 *  - **version 2**, what we write: geometry in points, `publication` at the root.
 *  - **version 1**, what the Python app wrote: geometry in 96-dpi pixels,
 *    `site` at the root, a web document model underneath. It is converted on
 *    the way in; the file on disk is not touched until the user saves, and
 *    saving writes version 2.
 */
namespace PagcFile {

/** The extension, with its dot. */
QString extension();

/** The file dialog's filter for our own publications. */
QString nameFilter();

struct ReadResult
{
    bool ok = false;
    QString error;
    /** The format version the file was in — 1 or 2. */
    int version = 0;
    /** True when the file had to be converted, so Save should go to a new name
     *  rather than quietly rewriting a version 1 file as version 2. */
    bool converted = false;
    /** Object kinds in a version 1 file that this application has no model for
     *  — the web objects PAGEdesigner inherited from WEBcreator. Named so the
     *  user is told rather than left to notice. */
    QStringList skipped;
};

/** Read @a path into @a publication, replacing everything in it. */
ReadResult read(const QString &path, Publication *publication);

/** Write @a publication to @a path as version 2, atomically (a temporary file
 *  beside the target, then a rename) so an interrupted save cannot destroy the
 *  previous one. */
bool write(const QString &path, const Publication *publication, QString *error);

/** The version this writes. */
int currentVersion();

} // namespace PagcFile
} // namespace Doc

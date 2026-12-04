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
 *  takes four shapes of file:
 *
 *  - **version 4**, what we write: version 3 plus the publication's own
 *    designs and variables (docs/FORMATS.md §2.8).
 *  - **version 3**: geometry in points, `publication` at the root, and a
 *    colour as an object in the space it was authored in
 *    (docs/FORMATS.md §2.6).
 *  - **version 2**, the same document with every colour as an `#rrggbb`
 *    string. Those read as RGB, which is what they were.
 *  - **version 1**, what the Python app wrote: geometry in 96-dpi pixels,
 *    `site` at the root, a web document model underneath. It is converted on
 *    the way in; the file on disk is not touched until the user saves, and
 *    saving writes version 4.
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
    /** The format version the file was in — 1, 2 or 3. */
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

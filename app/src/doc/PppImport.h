#pragma once

#include <QString>
#include <QStringList>

namespace Doc {

class Publication;

/** Serif PagePlus `.ppp`, read-only.
 *
 *  Three rules, from docs/CLEAN-ROOM.md, and all three are enforced here:
 *  the original is opened read-only, nothing is written next to it, and the
 *  result is a **new unsaved publication** — the imported Publication is left
 *  with no file path, so the first Ctrl+S asks where to put it and cannot
 *  overwrite the `.ppp`.
 *
 *  The parsing is done by `serif.pageplus` out of Jan's existing serif-linux
 *  project, through the `ppp-read.py` helper this application installs beside
 *  itself. See docs/FORMATS.md §4 for why that is a helper process and not a
 *  second parser.
 */
namespace PppImport {

QString nameFilter();

struct Result
{
    bool ok = false;
    QString error;
    /** What PagePlus said it was: "PagePlus 14.0.4.26". */
    QString sourceApp;
    /** Warnings the reader raised about the file itself. */
    QStringList warnings;
    /** Serif object classes this application has no model for. Shown to the
     *  user: an import that quietly drops things is worse than one that says
     *  what it dropped. */
    QStringList skipped;
};

/** True when the helper and the reader it needs can both be found, so the
 *  Open dialog can say why `.ppp` is unavailable instead of failing later. */
bool available(QString *whyNot = nullptr);

/** The helper script's path, resolved the same way at run time whether the
 *  application was installed or is running out of the build tree. */
QString helperPath();

/** Read @a path into @a publication. On success @a publication has no file
 *  path and is marked modified — it is a new publication, not an open file. */
Result read(const QString &path, Publication *publication);

} // namespace PppImport
} // namespace Doc

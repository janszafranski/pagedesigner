#pragma once

#include "../doc/Publication.h"

#include <QString>
#include <QStringList>

// Collect for output (parity J, last line; `X5` p. 19's Resource Manager is
// the panel this is the command for).
//
// The job is to make a folder that can be put on a stick and handed over: the
// publication, every picture it links to, every font it uses, and a report
// saying what is in there and what could not be found. The one decision that
// matters is that **the collected publication's links are rewritten** to
// point at the copies beside it. A collect that copies the pictures and
// leaves the publication pointing at the author's own disk is a collect that
// looks like it worked.
//
// Fonts are the hard half, and the honesty here is deliberate. Qt will tell
// you which families are installed and nothing at all about where they came
// from, so the font files are found by reading the font directories and
// asking each file what family it holds — through `QRawFont`, no shelling out
// to `fc-match` and no fontconfig dependency. A family that cannot be traced
// to a file is reported by name rather than silently left out, because the
// printer needs to know which one to buy.
//
// Licences are not ours to decide. The report names every font collected so
// that whoever sends the folder can check they are allowed to.
namespace Out {

struct CollectOptions
{
    /** Copy the linked pictures. */
    bool pictures = true;
    /** Copy the font files. */
    bool fonts = true;
    /** Write a PDF of the publication beside it, for the printer to check
     *  against. */
    bool proofPdf = true;
    /** Write the report. */
    bool report = true;
    /** Embed the pictures in the collected copy rather than linking to the
     *  copies. Makes one file instead of a folder of them. */
    bool embedPictures = false;
};

struct CollectResult
{
    bool ok = false;
    QString error;
    /** The folder everything went into. */
    QString folder;
    /** The collected publication. */
    QString publication;

    QStringList pictures;
    QStringList fonts;
    /** Linked pictures whose file is not there. */
    QStringList missingPictures;
    /** Fonts that are used, and that no file on this machine could be traced
     *  for. Named so the printer knows what to ask for. */
    QStringList untracedFonts;
    QStringList warnings;
    /** The report, as it was written. */
    QString summary;
    /** How many bytes the folder holds. */
    qint64 bytes = 0;
};

/** Collect @a publication into @a folder, which is created if it is not
 *  there. */
CollectResult collect(const Doc::Publication *publication, const QString &folder,
                      const CollectOptions &options = {});

/** The file holding @a family, or an empty string.
 *
 *  Public because the Resource Manager's font tab (`P9`) wants the same
 *  answer, and because the first call is slow — it reads every font file on
 *  the machine once and caches the family of each. */
QString fontFileFor(const QString &family);

} // namespace Out

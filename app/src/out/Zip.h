#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

class QIODevice;

// A ZIP container, written and read.
//
// Two of parity J's formats are ZIPs: EPUB is one, and the PowerPoint file
// the Canva bridge speaks is another. Qt has a ZIP writer — `QZipWriter` —
// and it is private API, so using it would tie the application to one Qt
// build's internals. Deflate is already here for the PDF writer
// (`Pdf::deflate()`, which is `qCompress` with its length prefix removed), so
// what is left is the container: local headers, the central directory and the
// end record. That is this file, and it is short.
//
// Reading is here too, because the Canva bridge imports `.pptx` as well as
// exporting it. The reader is deliberately minimal: it walks the central
// directory, which is where a ZIP's truth is, and inflates the entries asked
// for. It reads **where a member lies** and not the archive around it: the end
// record and the central directory are both at the end of the file, so naming
// one member costs a few kilobytes however big the file is. JAN-541 is why
// that is spelled out — the Asset Browser reads one member per grid cell, and
// a reader that slurped first turned 20 thumbnails of 5 KB into 220 MB.
namespace Out {
namespace Zip {

/** One entry. */
struct Entry
{
    QString name;
    QByteArray data;
    /** Stored rather than deflated. EPUB requires exactly this of its
     *  `mimetype` entry, and requires it to be first — it is how a reader
     *  identifies the file without unpacking it. */
    bool store = false;
};

/** Write @a entries to @a device, in the order given. Returns false on a
 *  write error. */
bool write(QIODevice *device, const QVector<Entry> &entries);
/** The same, to a file. */
bool writeFile(const QString &path, const QVector<Entry> &entries, QString *error = nullptr);

/** The names in @a path's central directory, in the order they are listed. */
QStringList names(const QString &path, QString *error = nullptr);
/** One entry's bytes, inflated. Empty for a name that is not there, which is
 *  indistinguishable from an empty entry and does not matter to any caller
 *  here. */
QByteArray read(const QString &path, const QString &name);
/** Every entry, which is what reading a small `.pptx` wants: the parts refer
 *  to each other and the reader would otherwise walk the central directory
 *  once per part. */
QHash<QString, QByteArray> readAll(const QString &path, QString *error = nullptr);

} // namespace Zip
} // namespace Out

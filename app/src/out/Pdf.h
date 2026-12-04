#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QIODevice>
#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

// A PDF file, at the object level.
//
// **Why this exists rather than `QPdfWriter`.** Qt writes a perfectly good
// PDF. It cannot write the one this application owes its users, for three
// reasons, and only the third is arguable:
//
//  1. **PDF/X needs structure Qt does not write** — an OutputIntent with an
//     embedded destination profile, `/GTS_PDFXVersion`, XMP metadata that
//     agrees with the Info dictionary, and a TrimBox and BleedBox on every
//     page. None of those is content; all of them are objects.
//  2. **A spot ink needs a `/Separation` colour space.** Qt paints in
//     DeviceRGB or DeviceCMYK, so a spot ink reaching a Qt PDF has already
//     been flattened into process ink and the fifth plate is gone — which
//     would undo the whole of `P6`.
//  3. Bookmarks, a slideshow's page transitions and AcroForm fields are
//     objects too, and all three are in parity J.
//
// So the file is ours. This header is the part with no opinion about page
// layout: objects, streams, cross-reference table, trailer. PdfDevice.h is the
// QPaintEngine that fills a page in, and PdfExport.h is the profiles.
//
// Nothing here knows what a publication is.
namespace Out {
namespace Pdf {

/** An object number. Zero is "no object", which is PDF's own convention. */
using Ref = int;

/** A written-out PDF value — `<</Type/Page>>`, `[0 0 595 842]`, `12 0 R`.
 *
 *  Held as the bytes that go in the file rather than as a tree, because every
 *  value in this writer is built once and written once, and a tree would be a
 *  second representation of the same thing with its own serialiser to keep in
 *  step. The `make*` functions below are the only way one is built, so the
 *  escaping is in one place. */
class Value
{
public:
    Value() = default;
    /** The raw bytes. Public so that a caller can write a dictionary it has
     *  assembled itself; everything in this file uses the named builders. */
    explicit Value(const QByteArray &bytes) : m_bytes(bytes) {}

    const QByteArray &bytes() const { return m_bytes; }
    bool isNull() const { return m_bytes.isEmpty(); }

private:
    QByteArray m_bytes;
};

Value null();
Value boolean(bool value);
Value number(double value);
Value integer(qint64 value);
/** A PDF name: `/Type`. @a name is given without the slash and is escaped. */
Value name(const QString &name);
/** A literal string, escaped: `(Jan\(s\) booklet)`. */
Value string(const QString &text);
/** A text string in UTF-16BE with a byte-order mark, which is what a PDF
 *  string holding anything outside Latin-1 has to be. */
Value textString(const QString &text);
/** A hex string: `<0A1B2C>`. */
Value hexString(const QByteArray &bytes);
/** A date, in PDF's own `D:YYYYMMDDHHmmSSOHH'mm` form. */
Value date(const QDateTime &when);
Value reference(Ref ref);
Value array(const QList<Value> &items);
/** An array of numbers, which is most of them. */
Value numbers(const QVector<double> &values);
Value rectangle(const QRectF &rect);
/** A dictionary. The keys are written in the order given, which keeps a
 *  written file diffable against the one before it. */
Value dictionary(const QList<QPair<QString, Value>> &entries);

/** The file being written.
 *
 *  Objects are reserved and then written, in either order: `reserve()` hands
 *  out a number for something that does not exist yet, which is how a page can
 *  name its parent before the page tree is written. `finish()` writes the
 *  cross-reference table and the trailer and checks nothing was reserved and
 *  left unwritten. */
class Writer
{
public:
    /** @a device must be open for writing and must be seekable — the
     *  cross-reference table needs byte offsets. */
    explicit Writer(QIODevice *device);

    /** Reserve an object number. */
    Ref reserve();
    /** Write @a value as object @a ref, which must have been reserved. */
    void write(Ref ref, const Value &value);
    /** Reserve, write and return, for an object nothing has to name early. */
    Ref add(const Value &value);

    /** A stream object: a dictionary and the bytes after it. @a extra is
     *  merged into the stream dictionary, and `/Length` is filled in. When
     *  @a compress, the data is deflated and `/Filter /FlateDecode` added —
     *  which is every stream in a finished file except the XMP packet, which
     *  must stay readable to a tool that only greps. */
    Ref addStream(const QByteArray &data,
                  const QList<QPair<QString, Value>> &extra = {}, bool compress = true);
    void writeStream(Ref ref, const QByteArray &data,
                     const QList<QPair<QString, Value>> &extra = {}, bool compress = true);

    /** The trailer's `/Root`, `/Info` and `/ID`, then the cross-reference
     *  table. Returns false, with `error()` set, when an object was reserved
     *  and never written — a dangling reference is a corrupt file and it is
     *  better to find out here than in a printer. */
    bool finish(Ref root, Ref info, const QByteArray &id);

    QString error() const { return m_error; }
    /** How many objects have been written. */
    int objectCount() const { return m_offsets.size(); }

    /** The PDF version written in the header. 1.6 for PDF/X-4 and later, 1.4
     *  for the earlier X profiles. Set before anything else. */
    void setVersion(const QString &version) { m_version = version; }

private:
    void writeHeader();

    QIODevice *m_device;
    QString m_version = QStringLiteral("1.6");
    bool m_headerWritten = false;
    /** Byte offset per object number, 0 for one that is reserved and unwritten
     *  (object 0 is the free-list head and is never used). */
    QVector<qint64> m_offsets;
    QString m_error;
};

/** Deflate @a data into the raw zlib stream `/FlateDecode` expects.
 *
 *  `qCompress()` is zlib with a four-byte big-endian length in front of it, so
 *  the stream PDF wants is exactly what it returns minus those four bytes.
 *  There is no second compressor here and no vendored zlib. */
QByteArray deflate(const QByteArray &data, int level = 8);

/** The sRGB IEC61966-2.1 profile, and a generic CMYK one, as ICC bytes.
 *
 *  Every PDF/X file needs an OutputIntent with a destination profile embedded
 *  in it, and a machine with no profiles installed must still be able to write
 *  one. `systemProfile()` looks for a real profile on disk first — a printer's
 *  own profile is the right answer whenever there is one — and falls back to
 *  the built-in. The built-in CMYK profile is a matrix/TRC construction of our
 *  own and not a copy of anybody's: it is valid ICC, it describes a plausible
 *  SWOP-like press, and it is there so that a file is conformant rather than
 *  so that it is colour-accurate. The dialog says which was used. */
QByteArray builtInRgbProfile();
QByteArray builtInCmykProfile();
/** @a path's bytes, or empty. */
QByteArray profileFile(const QString &path);
/** The profiles installed on this machine that could serve as a destination,
 *  by display name and path — what the Publish PDF dialog offers. */
QVector<QPair<QString, QString>> systemProfiles(bool cmyk);

} // namespace Pdf
} // namespace Out

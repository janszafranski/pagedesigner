#include "Zip.h"

#include <QDateTime>
#include <QFile>
#include <QIODevice>

#include <array>

#include <zlib.h>

namespace Out {
namespace Zip {
namespace {

void put16(QByteArray &out, quint16 v)
{
    out.append(char(v & 0xff));
    out.append(char((v >> 8) & 0xff));
}

void put32(QByteArray &out, quint32 v)
{
    out.append(char(v & 0xff));
    out.append(char((v >> 8) & 0xff));
    out.append(char((v >> 16) & 0xff));
    out.append(char((v >> 24) & 0xff));
}

quint16 get16(const QByteArray &data, int at)
{
    if (at < 0 || at + 2 > data.size())
        return 0;
    return quint16(uchar(data.at(at))) | (quint16(uchar(data.at(at + 1))) << 8);
}

quint32 get32(const QByteArray &data, int at)
{
    if (at < 0 || at + 4 > data.size())
        return 0;
    return quint32(uchar(data.at(at))) | (quint32(uchar(data.at(at + 1))) << 8)
        | (quint32(uchar(data.at(at + 2))) << 16) | (quint32(uchar(data.at(at + 3))) << 24);
}

/** CRC-32, the one ZIP uses. Table built once. */
quint32 crc32(const QByteArray &data)
{
    static const auto table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();
    quint32 crc = 0xffffffffu;
    for (char byte : data)
        crc = table[(crc ^ uchar(byte)) & 0xff] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}

/** The MS-DOS date and time ZIP stores, which has two-second resolution and
 *  starts in 1980. */
void dosStamp(quint16 *date, quint16 *time)
{
    const QDateTime now = QDateTime::currentDateTime();
    *date = quint16(((now.date().year() - 1980) << 9) | (now.date().month() << 5)
                    | now.date().day());
    *time = quint16((now.time().hour() << 11) | (now.time().minute() << 5)
                    | (now.time().second() / 2));
}

/** Raw DEFLATE, which is what a ZIP entry holds — no zlib header and no
 *  trailing checksum, which is the one way it differs from what
 *  `Pdf::deflate()` makes for a PDF stream.
 *
 *  zlib itself rather than `qCompress`: the negative window size that selects
 *  the raw form has no equivalent in Qt's wrapper, and a ZIP written with a
 *  zlib header inside its entries is a ZIP that only this application can
 *  read. zlib is not a new dependency — Qt links it already — it is only
 *  being named. */
QByteArray rawDeflate(const QByteArray &data, int level = 8)
{
    z_stream stream{};
    if (deflateInit2(&stream, level, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        return {};
    QByteArray out;
    out.resize(int(deflateBound(&stream, uLong(data.size()))) + 16);
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    const int status = deflate(&stream, Z_FINISH);
    const int written = int(out.size()) - int(stream.avail_out);
    deflateEnd(&stream);
    if (status != Z_STREAM_END)
        return {};
    out.resize(written);
    return out;
}

/** The inverse. @a expected is the uncompressed size from the central
 *  directory, which a ZIP always carries, so there is no growing loop. */
QByteArray rawInflate(const QByteArray &packed, int expected)
{
    if (expected <= 0)
        return {};
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return {};
    QByteArray out;
    out.resize(expected);
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(packed.constData()));
    stream.avail_in = uInt(packed.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(expected);
    const int status = inflate(&stream, Z_FINISH);
    const int written = int(out.size()) - int(stream.avail_out);
    inflateEnd(&stream);
    if (status != Z_STREAM_END && written != expected)
        return {};
    out.resize(written);
    return out;
}

} // namespace

bool write(QIODevice *device, const QVector<Entry> &entries)
{
    if (!device || !device->isWritable())
        return false;

    quint16 date = 0;
    quint16 time = 0;
    dosStamp(&date, &time);

    struct Written
    {
        QByteArray name;
        quint32 crc = 0;
        quint32 packed = 0;
        quint32 raw = 0;
        quint16 method = 0;
        qint64 offset = 0;
    };
    QVector<Written> written;

    for (const Entry &entry : entries) {
        Written record;
        record.name = entry.name.toUtf8();
        record.offset = device->pos();
        record.crc = crc32(entry.data);
        record.raw = quint32(entry.data.size());

        QByteArray payload = entry.data;
        if (!entry.store && entry.data.size() > 32) {
            const QByteArray packed = rawDeflate(entry.data);
            // Only when it actually helps: a deflated entry that grew is a
            // slower read for nothing.
            if (!packed.isEmpty() && packed.size() < entry.data.size()) {
                payload = packed;
                record.method = 8;
            }
        }
        record.packed = quint32(payload.size());

        QByteArray header;
        put32(header, 0x04034b50);
        put16(header, 20); // version needed
        put16(header, 0);  // flags
        put16(header, record.method);
        put16(header, time);
        put16(header, date);
        put32(header, record.crc);
        put32(header, record.packed);
        put32(header, record.raw);
        put16(header, quint16(record.name.size()));
        put16(header, 0); // extra field length
        if (device->write(header) != header.size())
            return false;
        if (device->write(record.name) != record.name.size())
            return false;
        if (device->write(payload) != payload.size())
            return false;
        written.append(record);
    }

    const qint64 directoryStart = device->pos();
    for (const Written &record : written) {
        QByteArray header;
        put32(header, 0x02014b50);
        put16(header, 20); // version made by
        put16(header, 20); // version needed
        put16(header, 0);
        put16(header, record.method);
        put16(header, time);
        put16(header, date);
        put32(header, record.crc);
        put32(header, record.packed);
        put32(header, record.raw);
        put16(header, quint16(record.name.size()));
        put16(header, 0); // extra
        put16(header, 0); // comment
        put16(header, 0); // disk number
        put16(header, 0); // internal attributes
        put32(header, 0); // external attributes
        put32(header, quint32(record.offset));
        if (device->write(header) != header.size())
            return false;
        if (device->write(record.name) != record.name.size())
            return false;
    }
    const qint64 directoryEnd = device->pos();

    QByteArray end;
    put32(end, 0x06054b50);
    put16(end, 0);
    put16(end, 0);
    put16(end, quint16(written.size()));
    put16(end, quint16(written.size()));
    put32(end, quint32(directoryEnd - directoryStart));
    put32(end, quint32(directoryStart));
    put16(end, 0); // comment length
    return device->write(end) == end.size();
}

bool writeFile(const QString &path, const QVector<Entry> &entries, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("%1 could not be opened for writing: %2")
                         .arg(path, file.errorString());
        return false;
    }
    if (!write(&file, entries)) {
        if (error)
            *error = QStringLiteral("%1 could not be written: %2").arg(path, file.errorString());
        return false;
    }
    file.close();
    return true;
}

// ------------------------------------------------------------------ reading

namespace {

/** The central directory's entries: name, method, packed size, raw size and
 *  the offset of the local header. The central directory is where a ZIP's
 *  truth is — the local headers may have their sizes in a trailing descriptor
 *  instead — so the reader walks it and nothing else. */
struct Listing
{
    QString name;
    quint16 method = 0;
    quint32 packed = 0;
    quint32 raw = 0;
    quint32 offset = 0;
};

/** @a length bytes of @a file at @a offset, or nothing where the file does not
 *  reach that far — which is how a truncated archive, or a header that lies
 *  about a size, is refused rather than read past.
 *
 *  Reading where a member lies rather than holding the whole archive is the
 *  point of this reader (JAN-541). Everything a lookup needs is at the end of
 *  the file — the end record, then the central directory — so a member costs
 *  three seeks and a few kilobytes. `read()` used to take the whole file in
 *  for *every* member it was asked for, and the Asset Browser asks once per
 *  grid cell: the 20 cells of Jan's 11 MB `Backgrounds/Contemporary.ppack`
 *  read 220 MB to extract 20 thumbnails of about 5 KB each. */
QByteArray at(QFile &file, qint64 offset, int length)
{
    if (offset < 0 || length <= 0 || offset + length > file.size())
        return {};
    if (!file.seek(offset))
        return {};
    return file.read(length);
}

/** What the end-of-central-directory record says about the directory. */
struct Where
{
    qint64 offset = -1;
    int size = 0;
    int count = 0;
};

/** The end record, found by searching backwards from the end of @a file.
 *
 *  It is the last thing in a ZIP, but it may have a comment after it and so
 *  there is no offset to seek to. The comment's length is sixteen bits, which
 *  bounds the search — and so the read — at 64 KB. */
Where directoryOf(QFile &file)
{
    const int span = int(qMin<qint64>(file.size(), 22 + 0xffff));
    const QByteArray tail = at(file, file.size() - span, span);
    for (int i = tail.size() - 22; i >= 0; --i) {
        if (get32(tail, i) != 0x06054b50)
            continue;
        Where where;
        where.count = get16(tail, i + 10);
        where.size = int(get32(tail, i + 12));
        where.offset = qint64(get32(tail, i + 16));
        return where;
    }
    return {};
}

/** @a file's central directory, as the entries it lists. */
QVector<Listing> listing(QFile &file)
{
    QVector<Listing> out;
    const Where where = directoryOf(file);
    if (where.offset < 0)
        return out;
    const QByteArray directory = at(file, where.offset, where.size);

    int cursor = 0;
    for (int i = 0; i < where.count && cursor + 46 <= directory.size(); ++i) {
        if (get32(directory, cursor) != 0x02014b50)
            break;
        Listing entry;
        entry.method = get16(directory, cursor + 10);
        entry.packed = get32(directory, cursor + 20);
        entry.raw = get32(directory, cursor + 24);
        const int nameLength = get16(directory, cursor + 28);
        const int extraLength = get16(directory, cursor + 30);
        const int commentLength = get16(directory, cursor + 32);
        entry.offset = get32(directory, cursor + 42);
        // The name ends at the first NUL, if there is one before the length
        // the header gives. A ZIP name is a counted string and has no business
        // carrying a terminator — but Serif's asset packs write one anyway:
        // every member of a `.ppack` has `nameLength` one byte longer than its
        // name, with a trailing `\0` (measured: `bin/00000000.bin\0`, length
        // 17). Keeping it made every name here one character longer than the
        // same name read by anything else, so a lookup by name silently missed
        // and `read()` returned nothing — which is indistinguishable from an
        // empty member and is exactly how JAN-532's pack thumbnails came to
        // cost a helper process each. Python's `zipfile` truncates here too,
        // which is why `tools/ppack-read.py` and this reader disagreed.
        QByteArray name = directory.mid(cursor + 46, nameLength);
        const int terminator = name.indexOf('\0');
        if (terminator >= 0)
            name.truncate(terminator);
        entry.name = QString::fromUtf8(name);
        out.append(entry);
        cursor += 46 + nameLength + extraLength + commentLength;
    }
    return out;
}

QByteArray payload(QFile &file, const Listing &entry)
{
    const QByteArray header = at(file, entry.offset, 30);
    if (get32(header, 0) != 0x04034b50)
        return {};
    const int nameLength = get16(header, 26);
    const int extraLength = get16(header, 28);
    const QByteArray packed = at(file, qint64(entry.offset) + 30 + nameLength + extraLength,
                                 int(entry.packed));
    if (entry.method == 0)
        return packed;
    if (entry.method != 8)
        return {}; // nothing here writes anything else, and nor does any .pptx
    return rawInflate(packed, int(entry.raw));
}

bool openToRead(QFile &file, QString *error)
{
    if (file.open(QIODevice::ReadOnly))
        return true;
    if (error) {
        *error = QStringLiteral("%1 could not be read: %2")
                     .arg(file.fileName(), file.errorString());
    }
    return false;
}

} // namespace

QStringList names(const QString &path, QString *error)
{
    QStringList out;
    QFile file(path);
    if (!openToRead(file, error))
        return out;
    for (const Listing &entry : listing(file))
        out << entry.name;
    return out;
}

QByteArray read(const QString &path, const QString &name)
{
    QFile file(path);
    if (!openToRead(file, nullptr))
        return {};
    for (const Listing &entry : listing(file)) {
        if (entry.name == name)
            return payload(file, entry);
    }
    return {};
}

QHash<QString, QByteArray> readAll(const QString &path, QString *error)
{
    QHash<QString, QByteArray> out;
    QFile file(path);
    if (!openToRead(file, error))
        return out;
    for (const Listing &entry : listing(file)) {
        if (entry.name.endsWith(QLatin1Char('/')))
            continue;
        out.insert(entry.name, payload(file, entry));
    }
    return out;
}

} // namespace Zip
} // namespace Out

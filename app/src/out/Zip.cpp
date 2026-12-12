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

QVector<Listing> listing(const QByteArray &zip)
{
    QVector<Listing> out;
    // The end-of-central-directory record is the last thing in the file, and
    // it may have a comment after it, so it is searched for backwards.
    int end = -1;
    for (int at = zip.size() - 22; at >= 0 && at > zip.size() - 65558; --at) {
        if (get32(zip, at) == 0x06054b50) {
            end = at;
            break;
        }
    }
    if (end < 0)
        return out;

    const int count = get16(zip, end + 10);
    int at = int(get32(zip, end + 16));
    for (int i = 0; i < count && at > 0 && at + 46 <= zip.size(); ++i) {
        if (get32(zip, at) != 0x02014b50)
            break;
        Listing entry;
        entry.method = get16(zip, at + 10);
        entry.packed = get32(zip, at + 20);
        entry.raw = get32(zip, at + 24);
        const int nameLength = get16(zip, at + 28);
        const int extraLength = get16(zip, at + 30);
        const int commentLength = get16(zip, at + 32);
        entry.offset = get32(zip, at + 42);
        // The name is `nameLength` *bytes*, and a writer is free to spend some
        // of them on a terminator it did not need: every member of every Serif
        // `.ppack` and `.wpack` is stored with a trailing NUL inside its own
        // name length — 190 of 190 in `Clipart/Food & Drink.ppack`, 576 of 576
        // in `Theme Layouts/Textured/Heirloom.ppack`, 162 of 162 in the
        // WebPlus `Silhouettes/Floral.wpack`. Keeping it made every lookup by
        // name miss, because nothing asking for a member spells it with a NUL
        // on the end. That is not a cosmetic miss: `Packs::preview()` asks for
        // Serif's own 100x100 thumbnail here and takes `design()` — a Python
        // helper process — when it comes back empty, so a grid of 618 pack
        // assets cost 618 forks and 96 s of helper time, and PAGEdesigner took
        // 111 s to put a window on screen on a machine with the asset discs
        // installed (JAN-509). A NUL is not part of a Zip name; it is trimmed
        // here, where the name is read, rather than at each of the three
        // call sites that could forget to.
        QByteArray name = zip.mid(at + 46, nameLength);
        while (name.endsWith('\0'))
            name.chop(1);
        entry.name = QString::fromUtf8(name);
        out.append(entry);
        at += 46 + nameLength + extraLength + commentLength;
    }
    return out;
}

QByteArray payload(const QByteArray &zip, const Listing &entry)
{
    const int local = int(entry.offset);
    if (local < 0 || local + 30 > zip.size() || get32(zip, local) != 0x04034b50)
        return {};
    const int nameLength = get16(zip, local + 26);
    const int extraLength = get16(zip, local + 28);
    const int start = local + 30 + nameLength + extraLength;
    const QByteArray packed = zip.mid(start, int(entry.packed));
    if (entry.method == 0)
        return packed;
    if (entry.method != 8)
        return {}; // nothing here writes anything else, and nor does any .pptx
    return rawInflate(packed, int(entry.raw));
}

QByteArray slurp(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("%1 could not be read: %2").arg(path, file.errorString());
        return {};
    }
    return file.readAll();
}

} // namespace

QStringList names(const QString &path, QString *error)
{
    QStringList out;
    for (const Listing &entry : listing(slurp(path, error)))
        out << entry.name;
    return out;
}

QByteArray read(const QString &path, const QString &name)
{
    const QByteArray zip = slurp(path, nullptr);
    for (const Listing &entry : listing(zip))
        if (entry.name == name)
            return payload(zip, entry);
    return {};
}

QHash<QString, QByteArray> readAll(const QString &path, QString *error)
{
    QHash<QString, QByteArray> out;
    const QByteArray zip = slurp(path, error);
    for (const Listing &entry : listing(zip)) {
        if (entry.name.endsWith(QLatin1Char('/')))
            continue;
        out.insert(entry.name, payload(zip, entry));
    }
    return out;
}

} // namespace Zip
} // namespace Out

#include "Pdf.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRectF>
#include <QSet>
#include <QStandardPaths>
#include <QtEndian>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace Out {
namespace Pdf {
namespace {

QByteArray escapedLiteral(const QString &text)
{
    QByteArray out;
    const QByteArray latin = text.toLatin1();
    out.reserve(latin.size() + 8);
    for (char c : latin) {
        switch (c) {
        case '(':
        case ')':
        case '\\':
            out += '\\';
            out += c;
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (uchar(c) < 32 || uchar(c) > 126)
                out += QByteArray("\\") + QByteArray::number(uchar(c), 8).rightJustified(3, '0');
            else
                out += c;
        }
    }
    return out;
}

/** A number, written short: PDF has no exponent form, and a file full of
 *  "12.000000" is a third bigger for no gain. */
QByteArray shortNumber(double value)
{
    if (!std::isfinite(value))
        value = 0;
    if (qFuzzyIsNull(value - qRound(value)) && qAbs(value) < 1e9)
        return QByteArray::number(qint64(qRound(value)));
    QByteArray out = QByteArray::number(value, 'f', 4);
    while (out.endsWith('0'))
        out.chop(1);
    if (out.endsWith('.'))
        out.chop(1);
    return out.isEmpty() ? QByteArray("0") : out;
}

// ------------------------------------------------------------------- ICC

void put8(QByteArray &out, quint8 v)
{
    out.append(char(v));
}

void put16(QByteArray &out, quint16 v)
{
    out.append(char(v >> 8));
    out.append(char(v & 0xff));
}

void put32(QByteArray &out, quint32 v)
{
    out.append(char(v >> 24));
    out.append(char((v >> 16) & 0xff));
    out.append(char((v >> 8) & 0xff));
    out.append(char(v & 0xff));
}

void putSig(QByteArray &out, const char *sig)
{
    out.append(sig, 4);
}

/** s15Fixed16: ICC's fixed-point number. */
void putFixed(QByteArray &out, double v)
{
    put32(out, quint32(qint32(qRound(v * 65536.0))));
}

/** sRGB to CIE Lab with a D50 white, which is the PCS every ICC profile
 *  works in. Spelled out rather than borrowed from Ink::Cms because this
 *  function has to work in a build with no ICC engine at all — it is what
 *  *makes* the fallback profile. */
void srgbToLab(double r, double g, double b, double *L, double *a, double *bb)
{
    const auto linear = [](double c) {
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    const double rl = linear(r);
    const double gl = linear(g);
    const double bl = linear(b);
    // sRGB primaries, Bradford-adapted to D50 — the matrix ICC itself
    // publishes for sRGB.
    const double x = 0.4360747 * rl + 0.3850649 * gl + 0.1430804 * bl;
    const double y = 0.2225045 * rl + 0.7168786 * gl + 0.0606169 * bl;
    const double z = 0.0139322 * rl + 0.0971045 * gl + 0.7141733 * bl;
    const double xn = 0.9642;
    const double yn = 1.0;
    const double zn = 0.8249;
    const auto f = [](double t) {
        return t > 216.0 / 24389.0 ? std::cbrt(t) : (841.0 / 108.0) * t + 4.0 / 29.0;
    };
    const double fx = f(x / xn);
    const double fy = f(y / yn);
    const double fz = f(z / zn);
    *L = 116.0 * fy - 16.0;
    *a = 500.0 * (fx - fy);
    *bb = 200.0 * (fy - fz);
}

/** ICC's legacy 16-bit Lab encoding, which is what a v2 lut16 PCS uses:
 *  L 0…100 over 0…0xFF00, a and b −128…127 over 0…0xFFFF. */
void putLab(QByteArray &out, double L, double a, double b)
{
    const auto clampTo = [](double v, double lo, double hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    };
    put16(out, quint16(qRound(clampTo(L, 0, 100) / 100.0 * 65280.0)));
    put16(out, quint16(qRound((clampTo(a, -128, 127) + 128.0) / 255.0 * 65535.0)));
    put16(out, quint16(qRound((clampTo(b, -128, 127) + 128.0) / 255.0 * 65535.0)));
}

/** The CMYK → Lab table, two grid points per channel: sixteen corners of the
 *  ink cube. Coarse on purpose — see builtInCmykProfile(). */
QByteArray cmykToLabTable()
{
    QByteArray out;
    for (int c = 0; c < 2; ++c)
        for (int m = 0; m < 2; ++m)
            for (int y = 0; y < 2; ++y)
                for (int k = 0; k < 2; ++k) {
                    const double paper = 1.0 - k;
                    double L = 0;
                    double a = 0;
                    double b = 0;
                    srgbToLab((1.0 - c) * paper, (1.0 - m) * paper, (1.0 - y) * paper, &L,
                              &a, &b);
                    putLab(out, L, a, b);
                }
    return out;
}

/** The Lab → CMYK table, two grid points per channel. */
QByteArray labToCmykTable()
{
    QByteArray out;
    for (int li = 0; li < 2; ++li)
        for (int ai = 0; ai < 2; ++ai)
            for (int bi = 0; bi < 2; ++bi) {
                // The corners of the encoded Lab cube, read back as a rough
                // RGB and separated with a plain grey-component replacement.
                const double L = li * 100.0;
                const double A = ai * 255.0 - 128.0;
                const double B = bi * 255.0 - 128.0;
                const double y = (L + 16.0) / 116.0;
                const double r = qBound(0.0, y + A / 500.0, 1.0);
                const double g = qBound(0.0, y, 1.0);
                const double bl = qBound(0.0, y - B / 200.0, 1.0);
                const double k = qBound(0.0, 1.0 - qMax(r, qMax(g, bl)), 1.0);
                const double paper = 1.0 - k;
                const double cy = paper > 0.001 ? qBound(0.0, 1.0 - r / paper, 1.0) : 0.0;
                const double ma = paper > 0.001 ? qBound(0.0, 1.0 - g / paper, 1.0) : 0.0;
                const double ye = paper > 0.001 ? qBound(0.0, 1.0 - bl / paper, 1.0) : 0.0;
                put16(out, quint16(qRound(cy * 65535.0)));
                put16(out, quint16(qRound(ma * 65535.0)));
                put16(out, quint16(qRound(ye * 65535.0)));
                put16(out, quint16(qRound(k * 65535.0)));
            }
    return out;
}

/** A `mft2` (lut16Type) tag. */
QByteArray lut16(int inputs, int outputs, int gridPoints, const QByteArray &clut)
{
    QByteArray out;
    putSig(out, "mft2");
    put32(out, 0);
    put8(out, quint8(inputs));
    put8(out, quint8(outputs));
    put8(out, quint8(gridPoints));
    put8(out, 0);
    // The 3×3 matrix is only used when the PCS is XYZ; identity for Lab.
    const double identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (double v : identity)
        putFixed(out, v);
    put16(out, 2); // input table entries
    put16(out, 2); // output table entries
    for (int i = 0; i < inputs; ++i) {
        put16(out, 0);
        put16(out, 0xffff);
    }
    out += clut;
    for (int i = 0; i < outputs; ++i) {
        put16(out, 0);
        put16(out, 0xffff);
    }
    return out;
}

/** A `desc` tag, ICC v2's textDescriptionType. */
QByteArray descriptionTag(const QByteArray &text)
{
    QByteArray out;
    putSig(out, "desc");
    put32(out, 0);
    put32(out, quint32(text.size() + 1));
    out += text;
    out += '\0';
    put32(out, 0); // unicode language code
    put32(out, 0); // unicode count
    put16(out, 0); // script code
    put8(out, 0);  // macintosh description length
    out += QByteArray(67, '\0');
    return out;
}

QByteArray textTag(const QByteArray &text)
{
    QByteArray out;
    putSig(out, "text");
    put32(out, 0);
    out += text;
    out += '\0';
    return out;
}

QByteArray xyzTag(double x, double y, double z)
{
    QByteArray out;
    putSig(out, "XYZ ");
    put32(out, 0);
    putFixed(out, x);
    putFixed(out, y);
    putFixed(out, z);
    return out;
}

/** A gamut tag: one output channel, zero everywhere, which says "nothing is
 *  out of gamut". Honest for a profile this coarse. */
QByteArray gamutTag()
{
    QByteArray clut;
    for (int i = 0; i < 8; ++i)
        put16(clut, 0);
    return lut16(3, 1, 2, clut);
}

/** Assemble a profile from its tags. Tags that are byte-for-byte the same are
 *  written once and named twice, which is what lets the three rendering
 *  intents share one table without tripling the file. */
QByteArray assembleProfile(const char *deviceClass, const char *space, const char *pcs,
                           const QVector<QPair<QByteArray, QByteArray>> &tags)
{
    QByteArray body;
    QVector<QPair<QByteArray, QPair<quint32, quint32>>> table;
    QHash<QByteArray, QPair<quint32, quint32>> seen;
    const quint32 headerAndTable = 128 + 4 + quint32(tags.size()) * 12;

    for (const auto &tag : tags) {
        auto it = seen.constFind(tag.second);
        if (it != seen.constEnd()) {
            table.append({tag.first, it.value()});
            continue;
        }
        while (body.size() % 4 != 0)
            body.append('\0');
        const quint32 offset = headerAndTable + quint32(body.size());
        const quint32 size = quint32(tag.second.size());
        body += tag.second;
        seen.insert(tag.second, {offset, size});
        table.append({tag.first, {offset, size}});
    }
    while (body.size() % 4 != 0)
        body.append('\0');

    QByteArray out;
    const quint32 total = headerAndTable + quint32(body.size());
    put32(out, total);
    put32(out, 0); // preferred CMM: none
    put32(out, 0x02100000); // ICC 2.1
    putSig(out, deviceClass);
    putSig(out, space);
    putSig(out, pcs);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    put16(out, quint16(now.date().year()));
    put16(out, quint16(now.date().month()));
    put16(out, quint16(now.date().day()));
    put16(out, quint16(now.time().hour()));
    put16(out, quint16(now.time().minute()));
    put16(out, quint16(now.time().second()));
    putSig(out, "acsp");
    put32(out, 0); // platform
    put32(out, 0); // flags: not embedded, use anywhere
    put32(out, 0); // device manufacturer
    put32(out, 0); // device model
    put32(out, 0); // device attributes, high
    put32(out, 0); // device attributes, low
    put32(out, 0); // rendering intent: perceptual
    putFixed(out, 0.9642); // PCS illuminant: D50
    putFixed(out, 1.0);
    putFixed(out, 0.8249);
    put32(out, 0); // profile creator
    out += QByteArray(44, '\0'); // reserved

    put32(out, quint32(table.size()));
    for (const auto &entry : table) {
        out += entry.first;
        put32(out, entry.second.first);
        put32(out, entry.second.second);
    }
    out += body;
    Q_ASSERT(quint32(out.size()) == total);
    return out;
}

} // namespace

// ----------------------------------------------------------------- values

Value null()
{
    return Value(QByteArrayLiteral("null"));
}

Value boolean(bool value)
{
    return Value(value ? QByteArrayLiteral("true") : QByteArrayLiteral("false"));
}

Value number(double value)
{
    return Value(shortNumber(value));
}

Value integer(qint64 value)
{
    return Value(QByteArray::number(value));
}

Value name(const QString &text)
{
    QByteArray out("/");
    for (char c : text.toLatin1()) {
        // PDF names escape anything outside the "regular" set as #xx. A name
        // like "PANTONE 2726 C" is a spot ink's, and it has a space in it.
        if (uchar(c) <= 32 || uchar(c) >= 127 || QByteArray("()<>[]{}/%#").contains(c))
            out += '#' + QByteArray::number(uchar(c), 16).rightJustified(2, '0').toUpper();
        else
            out += c;
    }
    return Value(out);
}

Value string(const QString &text)
{
    return Value('(' + escapedLiteral(text) + ')');
}

Value textString(const QString &text)
{
    // Anything outside Latin-1 has to be UTF-16BE with a byte-order mark, and
    // a bookmark title is exactly the sort of string that holds an em dash.
    bool plain = true;
    for (QChar c : text)
        if (c.unicode() > 0x7e || c.unicode() < 0x20)
            plain = false;
    if (plain)
        return string(text);
    QByteArray bytes("\xfe\xff", 2);
    for (QChar c : text) {
        bytes.append(char(c.unicode() >> 8));
        bytes.append(char(c.unicode() & 0xff));
    }
    return hexString(bytes);
}

Value hexString(const QByteArray &bytes)
{
    return Value('<' + bytes.toHex().toUpper() + '>');
}

Value date(const QDateTime &when)
{
    const int offset = when.offsetFromUtc();
    const QChar sign = offset < 0 ? QLatin1Char('-') : QLatin1Char('+');
    const int minutes = qAbs(offset) / 60;
    return string(when.toString(QStringLiteral("'D:'yyyyMMddHHmmss"))
                  + sign + QStringLiteral("%1'%2'")
                               .arg(minutes / 60, 2, 10, QLatin1Char('0'))
                               .arg(minutes % 60, 2, 10, QLatin1Char('0')));
}

Value reference(Ref ref)
{
    return Value(QByteArray::number(ref) + " 0 R");
}

Value array(const QList<Value> &items)
{
    QByteArray out("[");
    for (int i = 0; i < items.size(); ++i) {
        if (i)
            out += ' ';
        out += items.at(i).bytes();
    }
    out += ']';
    return Value(out);
}

Value numbers(const QVector<double> &values)
{
    QByteArray out("[");
    for (int i = 0; i < values.size(); ++i) {
        if (i)
            out += ' ';
        out += shortNumber(values.at(i));
    }
    out += ']';
    return Value(out);
}

Value rectangle(const QRectF &rect)
{
    return numbers({rect.left(), rect.top(), rect.right(), rect.bottom()});
}

Value dictionary(const QList<QPair<QString, Value>> &entries)
{
    QByteArray out("<<");
    for (const auto &entry : entries) {
        if (entry.second.isNull())
            continue;
        out += name(entry.first).bytes();
        out += ' ';
        out += entry.second.bytes();
        out += '\n';
    }
    out += ">>";
    return Value(out);
}

// ----------------------------------------------------------------- writer

Writer::Writer(QIODevice *device) : m_device(device)
{
    m_offsets.append(0); // object 0 does not exist
}

void Writer::writeHeader()
{
    if (m_headerWritten)
        return;
    m_headerWritten = true;
    m_device->write(QByteArray("%PDF-") + m_version.toLatin1() + "\n");
    // Four bytes above 127, so every tool that sniffs a file decides this one
    // is binary. PDF 32000-1 §7.5.2 asks for it and a text-mode FTP is the
    // reason.
    m_device->write("%\xe2\xe3\xcf\xd3\n", 6);
}

Ref Writer::reserve()
{
    m_offsets.append(0);
    return m_offsets.size() - 1;
}

void Writer::write(Ref ref, const Value &value)
{
    writeHeader();
    if (ref <= 0 || ref >= m_offsets.size()) {
        m_error = QStringLiteral("object %1 was never reserved").arg(ref);
        return;
    }
    if (m_offsets.at(ref) != 0) {
        m_error = QStringLiteral("object %1 was written twice").arg(ref);
        return;
    }
    m_offsets[ref] = m_device->pos();
    m_device->write(QByteArray::number(ref) + " 0 obj\n");
    m_device->write(value.bytes());
    m_device->write("\nendobj\n");
}

Ref Writer::add(const Value &value)
{
    const Ref ref = reserve();
    write(ref, value);
    return ref;
}

void Writer::writeStream(Ref ref, const QByteArray &data,
                         const QList<QPair<QString, Value>> &extra, bool compress)
{
    QByteArray payload = data;
    QList<QPair<QString, Value>> entries = extra;
    if (compress && data.size() > 64) {
        payload = deflate(data);
        entries.append({QStringLiteral("Filter"), name(QStringLiteral("FlateDecode"))});
    }
    entries.append({QStringLiteral("Length"), integer(payload.size())});

    writeHeader();
    if (ref <= 0 || ref >= m_offsets.size() || m_offsets.at(ref) != 0) {
        m_error = QStringLiteral("stream object %1 is not writable").arg(ref);
        return;
    }
    m_offsets[ref] = m_device->pos();
    m_device->write(QByteArray::number(ref) + " 0 obj\n");
    m_device->write(dictionary(entries).bytes());
    m_device->write("\nstream\n");
    m_device->write(payload);
    m_device->write("\nendstream\nendobj\n");
}

Ref Writer::addStream(const QByteArray &data, const QList<QPair<QString, Value>> &extra,
                      bool compress)
{
    const Ref ref = reserve();
    writeStream(ref, data, extra, compress);
    return ref;
}

bool Writer::finish(Ref root, Ref info, const QByteArray &id)
{
    writeHeader();
    for (int i = 1; i < m_offsets.size(); ++i) {
        if (m_offsets.at(i) == 0) {
            m_error = QStringLiteral("object %1 was reserved and never written").arg(i);
            return false;
        }
    }

    const qint64 xref = m_device->pos();
    m_device->write("xref\n0 " + QByteArray::number(m_offsets.size()) + "\n");
    m_device->write("0000000000 65535 f \n");
    for (int i = 1; i < m_offsets.size(); ++i) {
        m_device->write(QByteArray::number(m_offsets.at(i)).rightJustified(10, '0'));
        m_device->write(" 00000 n \n");
    }

    QList<QPair<QString, Value>> trailer{
        {QStringLiteral("Size"), integer(m_offsets.size())},
        {QStringLiteral("Root"), reference(root)},
    };
    if (info > 0)
        trailer.append({QStringLiteral("Info"), reference(info)});
    // Both halves of /ID the same: this is the first version of the file, so
    // the original and the current identifiers are the same identifier. A
    // PDF/X file must have one, and it must agree with the XMP.
    trailer.append({QStringLiteral("ID"), array({hexString(id), hexString(id)})});

    m_device->write("trailer\n");
    m_device->write(dictionary(trailer).bytes());
    m_device->write("\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n");
    return m_error.isEmpty();
}

QByteArray deflate(const QByteArray &data, int level)
{
    // qCompress is zlib with a four-byte big-endian uncompressed length in
    // front of it, so the raw zlib stream /FlateDecode wants is what it
    // returns minus those four bytes. No vendored zlib, and no second
    // compressor to keep in step with this one.
    const QByteArray packed = qCompress(data, level);
    return packed.size() > 4 ? packed.mid(4) : QByteArray();
}

// ------------------------------------------------------------------- icc

QByteArray builtInRgbProfile()
{
    // sRGB as a matrix/TRC profile: the primaries ICC publishes for sRGB,
    // Bradford-adapted to D50, and a gamma of 2.2 as a single number rather
    // than a sampled curve. It is the profile of last resort — systemProfile()
    // finds a real sRGB on nearly every machine — and it exists so that a PDF
    // is conformant on a machine with no colour profiles installed at all.
    QByteArray curve;
    putSig(curve, "curv");
    put32(curve, 0);
    put32(curve, 1);
    put16(curve, quint16(qRound(2.2 * 256.0))); // u8Fixed8
    put16(curve, 0);

    const QVector<QPair<QByteArray, QByteArray>> tags{
        {"desc", descriptionTag("just a... PAGEdesigner built-in sRGB")},
        {"cprt", textTag("No rights reserved. Generated, not copied.")},
        {"wtpt", xyzTag(0.9642, 1.0, 0.8249)},
        {"rXYZ", xyzTag(0.4360747, 0.2225045, 0.0139322)},
        {"gXYZ", xyzTag(0.3850649, 0.7168786, 0.0971045)},
        {"bXYZ", xyzTag(0.1430804, 0.0606169, 0.7141733)},
        {"rTRC", curve},
        {"gTRC", curve},
        {"bTRC", curve},
    };
    return assembleProfile("mntr", "RGB ", "XYZ ", tags);
}

QByteArray builtInCmykProfile()
{
    // A four-colour output profile with a two-point grid per channel: the
    // sixteen corners of the ink cube, measured by the textbook conversion.
    //
    // It is coarse, and it is meant to be. Its job is not colour accuracy —
    // for that there is the printer's own profile, which systemProfiles()
    // offers and the dialog names. Its job is that a PDF/X file written on a
    // machine with no CMYK profile installed is still a conformant PDF/X file
    // with a real embedded destination profile in it, rather than one that
    // claims an OutputIntent it does not have. Nothing of anybody else's is
    // shipped: every byte here is generated.
    const QByteArray forward = lut16(4, 3, 2, cmykToLabTable());
    const QByteArray backward = lut16(3, 4, 2, labToCmykTable());
    const QByteArray gamut = gamutTag();

    // The three rendering intents share one table each way. A tag table may
    // point two entries at the same bytes, which assembleProfile() does.
    const QVector<QPair<QByteArray, QByteArray>> tags{
        {"desc", descriptionTag("just a... PAGEdesigner generic CMYK")},
        {"cprt", textTag("No rights reserved. Generated, not copied.")},
        {"wtpt", xyzTag(0.9642, 1.0, 0.8249)},
        {"A2B0", forward},
        {"A2B1", forward},
        {"A2B2", forward},
        {"B2A0", backward},
        {"B2A1", backward},
        {"B2A2", backward},
        {"gamt", gamut},
    };
    return assembleProfile("prtr", "CMYK", "Lab ", tags);
}

QByteArray profileFile(const QString &path)
{
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.readAll();
    // A sanity check rather than a validation: the fifth word of every ICC
    // profile is "acsp", and a file that does not have it is not one.
    return bytes.size() > 132 && bytes.mid(36, 4) == QByteArrayLiteral("acsp") ? bytes
                                                                              : QByteArray();
}

QVector<QPair<QString, QString>> systemProfiles(bool cmyk)
{
    // Where profiles live on a Linux machine. Ghostscript's own set is in the
    // list because it is the one place a CMYK profile is reliably found: a
    // machine that can print a PDF has Ghostscript, and Ghostscript ships
    // `default_cmyk.icc`. Nothing is copied into the application — the path is
    // recorded and the bytes are read at export time.
    QStringList roots{
        QStringLiteral("/usr/share/color/icc"),
        QStringLiteral("/usr/local/share/color/icc"),
        QStringLiteral("/usr/share/ghostscript/iccprofiles"),
        QStringLiteral("/var/lib/color/icc"),
    };
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        roots << dir + QStringLiteral("/color/icc");
    roots << QDir::homePath() + QStringLiteral("/.color/icc");

    QVector<QPair<QString, QString>> out;
    QSet<QString> seen;
    for (const QString &root : roots) {
        QDirIterator it(root, {QStringLiteral("*.icc"), QStringLiteral("*.icm")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray header = file.read(132);
            if (header.size() < 132 || header.mid(36, 4) != QByteArrayLiteral("acsp"))
                continue;
            const QByteArray space = header.mid(16, 4);
            const bool isCmyk = space == QByteArrayLiteral("CMYK");
            const bool isRgb = space == QByteArrayLiteral("RGB ");
            if (cmyk ? !isCmyk : !isRgb)
                continue;
            const QString label = QFileInfo(path).completeBaseName();
            if (seen.contains(label))
                continue;
            seen.insert(label);
            out.append({label, path});
        }
    }
    std::sort(out.begin(), out.end(),
              [](const QPair<QString, QString> &a, const QPair<QString, QString> &b) {
                  return a.first.localeAwareCompare(b.first) < 0;
              });
    return out;
}

} // namespace Pdf
} // namespace Out

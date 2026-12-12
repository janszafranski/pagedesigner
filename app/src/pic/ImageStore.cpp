#include "ImageStore.h"

#include "JaiRender.h"
#include "JxrDecode.h"

#include <QBuffer>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
#include <QPdfDocument>
#include <QSet>
#include <QSvgRenderer>
#include <QTemporaryFile>
#include <QTransform>
#include <QtMath>

#include <algorithm>

namespace Pic {

namespace {

/** The formats parity section G names, with the suffixes each goes by and the
 *  package that brings it when Qt does not. The order is the order the parity
 *  line lists them in, which is also roughly the order a person meets them. */
struct FormatSpec
{
    const char *name;
    const char *suffixes; // space separated
    const char *how;
};

const FormatSpec kSpecs[] = {
    {"PNG", "png", ""},
    {"JPEG", "jpg jpeg jpe jfif", ""},
    {"TIFF", "tif tiff", "Qt's TIFF plug-in — Arch: qt6-imageformats"},
    {"BMP", "bmp", ""},
    {"GIF", "gif", ""},
    {"WebP", "webp", "Qt's WebP plug-in — Arch: qt6-imageformats"},
    {"SVG", "svg svgz", "Qt6::Svg"},
    {"PDF", "pdf", "Qt6::Pdf"},
    {"Photoshop", "psd psb pdd",
     "the KImageFormats plug-ins — Arch: kimageformats, Debian: kimageformats"},
    {"Camera RAW",
     "dng cr2 cr3 crw nef nrw arw srf sr2 raf orf rw2 rwl pef ptx srw erf mrw dcr kdc k25 "
     "3fr mef mos iiq x3f fff",
     "the KImageFormats plug-ins — Arch: kimageformats, Debian: kimageformats"},
    // The eleventh and twelfth are not from parity G's import line. They are
    // in this table all the same, because the table is the one answer to "what
    // can this installation place", and the Open dialog, the preflight check
    // and the missing-format message all read it.
    //
    // JPEG XR is what Serif's own publications keep their bitmaps in, so it is
    // the difference between one of them opening with its photographs and
    // opening with grey boxes. Neither Qt nor any of its plug-ins reads it;
    // jxrlib does, and `pic/JxrDecode.h` is the link to it. Its `how` is that
    // module's own `howToInstall()`, filled in below, so the package is named
    // in one place.
    {"JPEG XR", "wdp jxr hdp", ""},
    // And the twelfth is section G's *other* picture line — "place a DrawPlus
    // X8 design as its project file" — where what makes it readable is not a
    // plug-in but another application: `pic/JaiRender.h`.
    {"GRAPHICartist drawing", "jai",
     "“just a… GRAPHICartist”, which renders it — its own install.sh puts the "
     "“graphicartist” command on the path"},
};

bool pdfIsAvailable()
{
    // Qt6::Pdf is a link-time dependency of this application, so it is always
    // here. The entry exists so that the format table is the parity list
    // rather than the parity list minus the one we happen to know about.
    return true;
}

QVector<Format> buildFormats()
{
    QSet<QByteArray> readable;
    for (const QByteArray &f : QImageReader::supportedImageFormats())
        readable.insert(f.toLower());
    QSet<QByteArray> writable;
    for (const QByteArray &f : QImageWriter::supportedImageFormats())
        writable.insert(f.toLower());

    QVector<Format> out;
    for (const FormatSpec &spec : kSpecs) {
        Format format;
        format.name = QString::fromLatin1(spec.name);
        format.suffixes = QString::fromLatin1(spec.suffixes).split(QLatin1Char(' '),
                                                                  Qt::SkipEmptyParts);
        format.how = QString::fromLatin1(spec.how);
        if (format.name == QLatin1String("PDF")) {
            format.canRead = pdfIsAvailable();
            format.canWrite = false; // publishing a PDF is section J's, not a picture export
        } else if (format.name == QLatin1String("JPEG XR")) {
            // Whether this build was linked against jxrlib, which is a
            // compile-time answer and so costs nothing to ask here.
            format.canRead = JxrDecode::isSupported();
            format.canWrite = false; // we read Serif's bitmaps; we do not write the format
            format.how = JxrDecode::howToInstall();
        } else if (format.name == QLatin1String("GRAPHICartist drawing")) {
            // Whether the command is installed, and nothing more: building this
            // table has to stay a question this machine can answer without
            // starting a process, because `formats()` is what the Open dialog
            // asks on its way up.
            format.canRead = JaiRender::available();
            format.canWrite = false; // we read its drawings; we do not write them
        } else {
            for (const QString &suffix : format.suffixes) {
                const QByteArray key = suffix.toLatin1();
                if (readable.contains(key))
                    format.canRead = true;
                if (writable.contains(key))
                    format.canWrite = true;
            }
        }
        out.append(format);
    }
    return out;
}

/** @a size scaled down to fit @a hint, keeping its aspect. Never scaled up:
 *  decoding a picture bigger than it is gains nothing and costs memory. */
QSize fitWithin(const QSize &size, const QSize &hint)
{
    if (!hint.isValid() || hint.isEmpty() || size.isEmpty())
        return size;
    if (size.width() <= hint.width() && size.height() <= hint.height())
        return size;
    return size.scaled(hint, Qt::KeepAspectRatio);
}

/** The size a picture says it is, in points: @a fullPixels at the resolution
 *  @a image declares, or one point per pixel where it declares none.
 *
 *  @a fullPixels rather than the image's own size, because the image may have
 *  been decoded smaller to a hint while its declared resolution describes the
 *  whole thing. A file that says 300 dpi is asking to be placed at a third of
 *  the size a 100-dpi file of the same pixel count would be, and that is what
 *  "place it at full size" has to honour. 72 dpi — one pixel, one point — is
 *  the default every layout application uses for a picture with no resolution
 *  of its own. */
QSizeF naturalPoints(const QImage &image, const QSize &fullPixels)
{
    const double dpiX = image.dotsPerMeterX() * 0.0254;
    const double dpiY = image.dotsPerMeterY() * 0.0254;
    if (dpiX > 1 && dpiY > 1)
        return QSizeF(fullPixels.width() * 72.0 / dpiX, fullPixels.height() * 72.0 / dpiY);
    return QSizeF(fullPixels);
}

bool isSvg(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("svg") || suffix == QLatin1String("svgz");
}

bool isPdf(const QString &path)
{
    return QFileInfo(path).suffix().toLower() == QLatin1String("pdf");
}

/** @a renderer's picture, at no more than @a hint pixels. @a pixels is the size
 *  the picture counts itself in and @a natural its size on the page in points;
 *  an empty @a natural means one point per pixel, which is what an SVG of its
 *  own gets.
 *
 *  The two are given rather than taken from the renderer because they are not
 *  always the same question: a GRAPHICartist drawing measures itself in
 *  document pixels and its SVG declares its width in millimetres, and only the
 *  caller knows which of those it is looking at. */
Bits renderSvg(QSvgRenderer &renderer, const QSize &pixels, const QSizeF &natural,
               const QSize &hint)
{
    Bits bits;
    QSize size = pixels;
    if (size.isEmpty())
        size = QSize(256, 256);
    bits.pixels = size;
    bits.natural = natural.isEmpty() ? QSizeF(size) : natural;
    // An SVG has no pixels of its own, so it is rendered at whatever size it
    // is being drawn at — and generously, so that a modest zoom does not
    // soften it. That is the whole point of placing a vector picture.
    QSize render = size;
    if (hint.isValid() && !hint.isEmpty())
        render = size.scaled(hint, Qt::KeepAspectRatioByExpanding);
    render = QSize(qBound(1, render.width(), 8192), qBound(1, render.height(), 8192));
    QImage image(render, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    renderer.render(&p);
    p.end();
    bits.image = image;
    return bits;
}

Bits readSvg(const QString &path, const QSize &hint)
{
    QSvgRenderer renderer(path);
    if (!renderer.isValid()) {
        Bits bits;
        bits.error = QStringLiteral("That SVG could not be read.");
        return bits;
    }
    return renderSvg(renderer, renderer.defaultSize(), QSizeF(), hint);
}

/** A GRAPHICartist drawing: rendered by GRAPHICartist, placed by us.
 *
 *  `pic/JaiRender.h` has the whole of why it is a helper process. What is here
 *  is the two things this side owes on top of the call: somewhere to put what
 *  comes back, and the drawing's size on the page. */
Bits readJai(const QString &path, const QSize &hint)
{
    Bits bits;

    // Somewhere for the helper to write. It goes as soon as it has been
    // rendered: what is worth keeping is the decoded picture, which is Store's
    // job, and a second copy on disk would be one more thing able to go stale
    // behind the drawing it came from.
    QTemporaryFile svg(QDir::temp().filePath(QStringLiteral("pagedesigner-jai-XXXXXX.svg")));
    if (!svg.open()) {
        bits.error = QStringLiteral("There is nowhere to render %1: %2")
                         .arg(QFileInfo(path).fileName(), svg.errorString());
        return bits;
    }
    svg.close(); // the helper writes it; we only reserved the name

    const JaiRender::Render render = JaiRender::toSvg(path, svg.fileName());
    if (!render.ok) {
        bits.error = render.error;
        return bits;
    }

    QSvgRenderer renderer(svg.fileName());
    if (!renderer.isValid()) {
        bits.error = QStringLiteral("%1 was rendered into an SVG this build could not read.")
                         .arg(QFileInfo(path).fileName());
        return bits;
    }
    // The drawing's own measurements, which are its `viewBox` — see
    // JaiRender::kPointsPerDocumentPixel for why `defaultSize()` is not them.
    const QSizeF documentPixels = renderer.viewBoxF().size();
    if (documentPixels.isEmpty()) {
        bits.error = QStringLiteral("%1 was rendered without a viewBox, so how big it is on "
                                    "the page is unknown.")
                         .arg(QFileInfo(path).fileName());
        return bits;
    }
    const QSizeF natural = documentPixels * JaiRender::kPointsPerDocumentPixel;
    return renderSvg(renderer, documentPixels.toSize(), natural, hint);
}

/** A decoded JPEG XR, turned into `Bits` — the two things this side owes on
 *  top of the decode.
 *
 *  `pic/JxrDecode.h` has the whole of why it is a linked library and what the
 *  C API wants. What is here is the scaling the `QImageReader` path gets from
 *  `setScaledSize()`, which this format has no cheap equivalent for, and the
 *  natural size — which comes from `JxrDecode::naturalPoints()` rather than
 *  the `naturalPoints()` above, so that it is the same arithmetic `probe()`
 *  does and the two cannot disagree about how big one picture is.
 *
 *  Shared by the two ways a `.wdp` arrives: as a file, and as the `data:` URI
 *  the `.ppp` importer carries a picture out of its container in. */
Bits fromJxr(const JxrDecode::Decoded &decoded, const QSize &hint)
{
    Bits bits;
    if (decoded.image.isNull()) {
        bits.error = decoded.error;
        return bits;
    }
    // The picture's own pixel count, before any scaling: `Bits::pixels` is the
    // picture's size and not the size it happens to have been decoded at, and
    // the natural size is worked out from it for the same reason.
    bits.pixels = decoded.image.size();
    bits.natural = JxrDecode::naturalPoints(bits.pixels, decoded.dpiX, decoded.dpiY);
    const QSize scaled = fitWithin(bits.pixels, hint);
    bits.image = scaled == bits.pixels
                     ? decoded.image
                     : decoded.image.scaled(scaled, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return bits;
}

/** True when @a bytes are a bare Windows DIB: a `BITMAPINFOHEADER` and its
 *  pixels with no `BITMAPFILEHEADER` in front of them.
 *
 *  This is how Serif stores an uncompressed bitmap inside a `.ppp` — the
 *  member is called `images/00000000.bmp`, so `tools/ppp-read.py` labels it
 *  `image/bmp` honestly enough, but it is not a BMP *file*. Qt's BMP handler
 *  wants the two bytes `BM` and returns a null image without them, which is
 *  how `valposter.ppp` imported with a photograph in one frame and nothing in
 *  the other (JAN-483).
 *
 *  Recognised by the header the DIB does have. Its first field is its own
 *  length, and there are only six lengths it can be — 12 for the OS/2
 *  `BITMAPCOREHEADER`, 40 for `BITMAPINFOHEADER`, 52 and 56 for the two
 *  undocumented-but-real `BITMAPV2`/`V3` extensions, 108 for `BITMAPV4HEADER`
 *  and 124 for `BITMAPV5HEADER`. A plane count of 1 is required on top of
 *  that: it is the one field in every version of the header that Windows has
 *  only ever allowed one value for, and it keeps this test from claiming a
 *  file that merely opens with a small integer. */
bool looksLikeBareDib(const QByteArray &bytes)
{
    if (bytes.size() < 16)
        return false;
    const auto word = [&bytes](int at) {
        return quint16(quint8(bytes[at])) | quint16(quint8(bytes[at + 1])) << 8;
    };
    const auto dword = [&bytes](int at) {
        return quint32(quint8(bytes[at])) | quint32(quint8(bytes[at + 1])) << 8
            | quint32(quint8(bytes[at + 2])) << 16 | quint32(quint8(bytes[at + 3])) << 24;
    };
    const quint32 headerSize = dword(0);
    switch (headerSize) {
    case 12:
        // The OS/2 header is the one that has no compression and no palette
        // count, so its plane field sits two bytes earlier than the rest.
        return bytes.size() > 12 && word(8) == 1;
    case 40:
    case 52:
    case 56:
    case 108:
    case 124:
        return quint32(bytes.size()) > headerSize && word(12) == 1;
    default:
        return false;
    }
}

/** @a dib with the 14-byte `BITMAPFILEHEADER` it is missing in front of it, so
 *  that Qt's own BMP decoder can read it. Nothing else is touched: the header
 *  and the pixels are handed on exactly as Serif wrote them.
 *
 *  The only field that takes any working out is the offset to the pixels,
 *  which is the file header, the DIB header and whatever sits between that
 *  header and the first row:
 *
 *    * a palette, for 8 bits per pixel and fewer — `biClrUsed` entries where
 *      it says, and the full 2^depth where it says zero, which is what it
 *      means rather than an empty palette;
 *    * three channel masks, for a `BITMAPINFOHEADER` marked `BI_BITFIELDS`.
 *      The later headers carry their masks inside themselves and are already
 *      counted by `biSize`, so this applies to the 40-byte one alone.
 *
 *  Getting that offset wrong does not fail: it decodes the palette as pixels
 *  and produces a picture that is recognisably the right one and wrong all
 *  over, so it is worth being exact about. */
QByteArray withBmpFileHeader(const QByteArray &dib)
{
    const auto dword = [&dib](int at) {
        return quint32(quint8(dib[at])) | quint32(quint8(dib[at + 1])) << 8
            | quint32(quint8(dib[at + 2])) << 16 | quint32(quint8(dib[at + 3])) << 24;
    };
    const auto word = [&dib](int at) {
        return quint16(quint8(dib[at])) | quint16(quint8(dib[at + 1])) << 8;
    };

    const quint32 headerSize = dword(0);
    quint32 beforePixels = headerSize;
    if (headerSize == 12) {
        const quint16 depth = word(10);
        if (depth <= 8)
            beforePixels += (1u << depth) * 3; // OS/2 palettes are three bytes an entry
    } else {
        const quint16 depth = word(14);
        const quint32 compression = dword(16);
        const quint32 declared = dword(32); // biClrUsed
        if (depth <= 8)
            beforePixels += (declared ? declared : (1u << depth)) * 4;
        if (compression == 3 && headerSize == 40)
            beforePixels += 12;
    }

    const quint32 size = quint32(14 + dib.size());
    const quint32 offset = 14 + beforePixels;
    QByteArray header;
    header.reserve(14);
    const auto appendDword = [&header](quint32 v) {
        header.append(char(v & 0xff));
        header.append(char((v >> 8) & 0xff));
        header.append(char((v >> 16) & 0xff));
        header.append(char((v >> 24) & 0xff));
    };
    header.append("BM", 2);
    appendDword(size);
    appendDword(0); // the two reserved words, which are always zero
    appendDword(offset);
    return header + dib;
}

Bits readPdf(const QString &path, int page, const QSize &hint)
{
    Bits bits;
    QPdfDocument document;
    if (document.load(path) != QPdfDocument::Error::None) {
        bits.error = QStringLiteral("That PDF could not be read.");
        return bits;
    }
    if (document.pageCount() < 1) {
        bits.error = QStringLiteral("That PDF has no pages.");
        return bits;
    }
    const int index = qBound(0, page - 1, document.pageCount() - 1);
    const QSizeF points = document.pagePointSize(index);
    bits.natural = points;
    QSize render = points.toSize();
    if (hint.isValid() && !hint.isEmpty())
        render = render.scaled(hint, Qt::KeepAspectRatioByExpanding);
    render = QSize(qBound(1, render.width(), 8192), qBound(1, render.height(), 8192));
    bits.pixels = render;
    bits.image = document.render(index, render);
    if (bits.image.isNull())
        bits.error = QStringLiteral("That page of the PDF could not be rendered.");
    return bits;
}

} // namespace

const QVector<Format> &formats()
{
    static const QVector<Format> table = buildFormats();
    return table;
}

const Format *formatFor(const QString &suffixOrPath)
{
    QString suffix = suffixOrPath.toLower();
    if (suffix.contains(QLatin1Char('.')) || suffix.contains(QLatin1Char('/')))
        suffix = QFileInfo(suffixOrPath).suffix().toLower();
    for (const Format &format : formats())
        if (format.suffixes.contains(suffix))
            return &format;
    return nullptr;
}

QStringList missing()
{
    QStringList out;
    for (const Format &format : formats())
        if (!format.canRead)
            out.append(format.name);
    return out;
}

QString missingMessage()
{
    QStringList lines;
    for (const Format &format : formats())
        if (!format.canRead)
            lines.append(format.how.isEmpty()
                             ? format.name
                             : QStringLiteral("%1 — needs %2").arg(format.name, format.how));
    if (lines.isEmpty())
        return QString();
    return QStringLiteral("This installation cannot read:\n  • %1")
        .arg(lines.join(QStringLiteral("\n  • ")));
}

QString openFilter()
{
    QStringList all;
    QStringList each;
    for (const Format &format : formats()) {
        if (!format.canRead)
            continue;
        QStringList globs;
        for (const QString &suffix : format.suffixes)
            globs.append(QStringLiteral("*.%1").arg(suffix));
        all.append(globs);
        each.append(QStringLiteral("%1 (%2)").arg(format.name, globs.join(QLatin1Char(' '))));
    }
    QStringList entries;
    entries.append(QStringLiteral("Pictures (%1)").arg(all.join(QLatin1Char(' '))));
    entries.append(each);
    entries.append(QStringLiteral("All files (*)"));
    return entries.join(QStringLiteral(";;"));
}

QString saveFilter()
{
    QStringList entries;
    for (const Format &format : formats()) {
        if (!format.canWrite)
            continue;
        QStringList globs;
        for (const QString &suffix : format.suffixes)
            globs.append(QStringLiteral("*.%1").arg(suffix));
        entries.append(QStringLiteral("%1 (%2)").arg(format.name, globs.join(QLatin1Char(' '))));
    }
    return entries.join(QStringLiteral(";;"));
}

bool canRead(const QString &path)
{
    const Format *format = formatFor(path);
    return format && format->canRead;
}

Bits read(const QString &path, int page, const QSize &hint)
{
    Bits bits;
    if (path.isEmpty()) {
        bits.error = QStringLiteral("No picture.");
        return bits;
    }
    if (!QFileInfo::exists(path)) {
        // The wording matters: a linked picture whose file has been moved is
        // the commonest thing that goes wrong with a publication, and §13.4's
        // "Linked picture is missing" strip says exactly this.
        bits.error = QStringLiteral("That picture is missing: %1").arg(path);
        return bits;
    }
    if (isSvg(path))
        return readSvg(path, hint);
    if (isPdf(path))
        return readPdf(path, page, hint);
    if (JaiRender::isJai(path))
        return readJai(path, hint);
    if (JxrDecode::isJxr(path))
        return fromJxr(JxrDecode::read(path), hint);

    QImageReader reader(path);
    reader.setAutoTransform(true); // a photograph's EXIF rotation, honoured
    const QSize size = reader.size();
    if (size.isValid() && !size.isEmpty()) {
        bits.pixels = size;
        const QSize scaled = fitWithin(size, hint);
        if (scaled != size)
            reader.setScaledSize(scaled);
    }
    QImage image = reader.read();
    if (image.isNull()) {
        const Format *format = formatFor(path);
        if (format && !format->canRead)
            bits.error = QStringLiteral("This installation cannot read %1 pictures. Install %2.")
                             .arg(format->name, format->how);
        else
            bits.error = reader.errorString();
        return bits;
    }
    if (!bits.pixels.isValid() || bits.pixels.isEmpty())
        bits.pixels = image.size();
    bits.natural = naturalPoints(image, bits.pixels);
    bits.image = image;
    return bits;
}

Bits readDataUri(const QString &uri, const QSize &hint)
{
    Bits bits;
    const int comma = uri.indexOf(QLatin1Char(','));
    if (!uri.startsWith(QLatin1String("data:")) || comma < 0) {
        bits.error = QStringLiteral("That embedded picture is not a data URI.");
        return bits;
    }
    const QByteArray payload = QByteArray::fromBase64(uri.mid(comma + 1).toLatin1());
    if (payload.isEmpty()) {
        bits.error = QStringLiteral("That embedded picture is empty.");
        return bits;
    }
    // An embedded SVG is a vector picture and has to be rendered rather than
    // decoded, exactly as a linked one is.
    const bool svg = uri.contains(QLatin1String("image/svg"));
    if (svg) {
        QSvgRenderer renderer(payload);
        if (!renderer.isValid()) {
            bits.error = QStringLiteral("That embedded SVG could not be read.");
            return bits;
        }
        return renderSvg(renderer, renderer.defaultSize(), QSizeF(), hint);
    }

    // And an embedded JPEG XR has to be decoded by jxrlib, because QImageReader
    // has never heard of it. This is the branch a Serif publication actually
    // goes through: its bitmaps are members of the `.ppp`, not files on disk,
    // so the suffix test in `read()` above never sees them.
    //
    // Sniffed rather than taken from the URI's media type, which cannot be
    // trusted here and is not the importer's fault: `tools/ppp-read.py` guesses
    // the type with Python's `mimetypes`, and `mimetypes` does not know `.wdp`,
    // so a JPEG XR arrives labelled `application/octet-stream`. Measured on
    // `horrorSIG.ppp`: 17 pictures, and the one JPEG XR among them is labelled
    // exactly that.
    if (JxrDecode::looksLikeJxr(payload))
        return fromJxr(JxrDecode::readData(payload, QStringLiteral("That embedded picture")),
                       hint);

    // The same reasoning, one format further on. Serif's other way of keeping
    // an uncompressed bitmap in a `.ppp` is a *bare DIB*: the Windows bitmap
    // header and its pixels, with none of the `BM` file header Qt's decoder
    // looks for. The media type says `image/bmp` and is telling the truth
    // about the format — it is the container that is missing, so the bytes are
    // again the only evidence. Measured across Jan's 1,471 `.ppp` files: seven
    // pictures in six publications, `valposter.ppp` among them (JAN-483).
    const QByteArray bmp =
        looksLikeBareDib(payload) ? withBmpFileHeader(payload) : payload;

    QBuffer buffer;
    buffer.setData(bmp);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && !size.isEmpty()) {
        bits.pixels = size;
        const QSize scaled = fitWithin(size, hint);
        if (scaled != size)
            reader.setScaledSize(scaled);
    }
    QImage image = reader.read();
    if (image.isNull()) {
        bits.error = reader.errorString();
        return bits;
    }
    if (!bits.pixels.isValid() || bits.pixels.isEmpty())
        bits.pixels = image.size();
    bits.natural = naturalPoints(image, bits.pixels);
    bits.image = image;
    return bits;
}

bool probe(const QString &path, QSize *pixels, QSizeF *natural)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return false;
    if (isSvg(path)) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid())
            return false;
        const QSize size = renderer.defaultSize();
        if (pixels)
            *pixels = size;
        if (natural)
            *natural = QSizeF(size);
        return true;
    }
    if (isPdf(path)) {
        QPdfDocument document;
        if (document.load(path) != QPdfDocument::Error::None || document.pageCount() < 1)
            return false;
        const QSizeF points = document.pagePointSize(0);
        if (pixels)
            *pixels = points.toSize();
        if (natural)
            *natural = points;
        return true;
    }
    if (JaiRender::isJai(path)) {
        // Measuring a drawing means rendering it: there is no header to read
        // the way a PNG's is read here. So the helper is asked for the
        // smallest picture it can make and only the measurements are kept —
        // `Bits::pixels` and `Bits::natural` are the drawing's full size
        // whatever it was rasterised at, which is the whole of what this
        // wants. One process per changed drawing, not one per repaint: the
        // repaints come out of Store.
        const Bits bits = readJai(path, QSize(1, 1));
        if (bits.isNull())
            return false;
        if (pixels)
            *pixels = bits.pixels;
        if (natural)
            *natural = bits.natural;
        return true;
    }
    if (JxrDecode::isJxr(path)) {
        // The header and nothing more — no decode, unlike the `.jai` above,
        // because a JPEG XR does say how big it is without being rendered.
        const JxrDecode::Measured measured = JxrDecode::measure(path);
        if (!measured.ok)
            return false;
        if (pixels)
            *pixels = measured.pixels;
        if (natural)
            *natural = JxrDecode::naturalPoints(measured.pixels, measured.dpiX, measured.dpiY);
        return true;
    }
    QImageReader reader(path);
    const QSize size = reader.size();
    if (!size.isValid() || size.isEmpty())
        return false;
    if (pixels)
        *pixels = size;
    if (natural)
        *natural = QSizeF(size);
    return true;
}

QString toDataUri(const QImage &image, int jpegQuality)
{
    if (image.isNull())
        return QString();
    // PNG where there is transparency to keep, JPEG where there is not. A
    // photograph embedded as PNG is several times the size for no gain, and a
    // cut-out picture embedded as JPEG loses the thing that was cut out.
    const bool transparent = image.hasAlphaChannel();
    QByteArray payload;
    QBuffer buffer(&payload);
    buffer.open(QIODevice::WriteOnly);
    if (transparent) {
        image.save(&buffer, "PNG");
    } else {
        QImageWriter writer(&buffer, "JPEG");
        writer.setQuality(jpegQuality);
        writer.write(image);
    }
    buffer.close();
    if (payload.isEmpty())
        return QString();
    return QStringLiteral("data:image/%1;base64,%2")
        .arg(transparent ? QStringLiteral("png") : QStringLiteral("jpeg"),
             QString::fromLatin1(payload.toBase64()));
}

// --------------------------------------------------------------- the store

Store &Store::instance()
{
    static Store store;
    return store;
}

Store::Entry *Store::find(const QString &key)
{
    for (Entry &entry : m_entries) {
        if (entry.key == key) {
            entry.used = ++m_clock;
            return &entry;
        }
    }
    return nullptr;
}

Store::Entry &Store::insert(const QString &key, const QString &source)
{
    Entry entry;
    entry.key = key;
    entry.source = source;
    entry.used = ++m_clock;
    m_entries.append(entry);
    return m_entries.last();
}

void Store::trim()
{
    const auto bytes = [](const Entry &entry) {
        return qint64(entry.bits.image.sizeInBytes()) + qint64(entry.processed.sizeInBytes());
    };
    qint64 total = 0;
    for (const Entry &entry : m_entries)
        total += bytes(entry);
    const qint64 limit = qint64(m_limitMb) * 1024 * 1024;
    while (total > limit && m_entries.size() > 1) {
        int oldest = 0;
        for (int i = 1; i < m_entries.size(); ++i)
            if (m_entries.at(i).used < m_entries.at(oldest).used)
                oldest = i;
        total -= bytes(m_entries.at(oldest));
        m_entries.removeAt(oldest);
    }
}

namespace {

/** The size band a hint falls in. Rounding the hint up to a power of two is
 *  what makes the cache useful at all: without it a canvas being zoomed
 *  continuously would ask for 413 pixels, then 418, then 424, and every one
 *  would be a miss. */
QSize band(const QSize &hint)
{
    if (!hint.isValid() || hint.isEmpty())
        return QSize();
    const int longer = qMax(hint.width(), hint.height());
    int step = 64;
    while (step < longer && step < 8192)
        step *= 2;
    return QSize(step, step);
}

} // namespace

Bits Store::raw(const QString &source, const QString &embedded, int page, const QSize &hint)
{
    if (source.isEmpty())
        return Bits();
    const QSize want = band(hint);
    QString key = QStringLiteral("raw|%1|%2|%3x%4")
                      .arg(source, QString::number(page), QString::number(want.width()),
                           QString::number(want.height()));
    if (!embedded.isEmpty()) {
        // An embedded picture has no file to stat, and its asset key is
        // content-addressed by Publication::addAsset — so the source string
        // already changes when the bits do.
    } else {
        const QFileInfo info(source);
        key += QStringLiteral("|%1|%2").arg(QString::number(info.size()),
                                            QString::number(info.lastModified().toSecsSinceEpoch()));
    }

    if (Entry *entry = find(key))
        return entry->bits;

    Bits bits = embedded.isEmpty() ? read(source, page, want) : readDataUri(embedded, want);
    Entry &entry = insert(key, source);
    entry.bits = bits;
    trim();
    return bits;
}

QImage Store::processed(const QString &source, const QString &embedded, int page,
                        const Settings &settings, const QSize &hint)
{
    const Bits bits = raw(source, embedded, page, hint);
    if (bits.isNull())
        return QImage();
    if (settings.isUntouched())
        return bits.image;

    const QSize want = band(hint);
    const QString key = QStringLiteral("done|%1|%2|%3x%4|%5")
                            .arg(source, QString::number(page), QString::number(want.width()),
                                 QString::number(want.height()), settings.fingerprint());
    if (Entry *entry = find(key))
        if (!entry->processed.isNull())
            return entry->processed;

    QImage image = settings.cutout.apply(bits.image);
    image = settings.filters.apply(image);
    if (!qFuzzyIsNull(settings.straighten)) {
        // Straightening turns the picture inside its frame and leaves the
        // frame alone (§9.17's −45…45 slider). The turned picture is then
        // bigger than the frame, which is exactly right: a straightened
        // photograph has to be scaled up a little or its corners come into
        // view, and the fit does that because the content rectangle is worked
        // out from the turned picture's size.
        QTransform t;
        t.rotate(settings.straighten);
        image = image.transformed(t, Qt::SmoothTransformation);
    }

    Entry &entry = insert(key, source);
    entry.processed = image;
    trim();
    return image;
}

void Store::clear()
{
    m_entries.clear();
    m_clock = 0;
}

void Store::forget(const QString &source)
{
    m_entries.removeIf([&source](const Entry &entry) { return entry.source == source; });
}

int Store::count() const
{
    return m_entries.size();
}

void Store::setLimitMb(int megabytes)
{
    m_limitMb = qMax(8, megabytes);
    trim();
}

} // namespace Pic

#include "JxrDecode.h"

#include <QFile>
#include <QFileInfo>

// Last, and it has to stay last: JXRGlue.h defines `min` and `max` as macros,
// which breaks any standard or Qt header included after it.
#ifdef PAGEDESIGNER_HAVE_JXR
#include <JXRGlue.h>
#endif

namespace Pic {
namespace JxrDecode {

namespace {

/** The suffixes the format goes by. `.wdp` is what Serif writes and is the one
 *  that matters here; `.jxr` is the name the format took when it was
 *  standardised and `.hdp` the one it had before either. All three are the same
 *  bitstream. */
const char *const kSuffixes[] = {"wdp", "jxr", "hdp"};

#ifdef PAGEDESIGNER_HAVE_JXR

/** Closes a decoder, a converter and a memory stream however the decode leaves
 *  them.
 *
 *  The C API's `Release`/`Close` take a pointer to the pointer and zero it, so
 *  each of these is safe to run on a half-built set — which is the point,
 *  because there are six places below that give up partway.
 *
 *  The stream is here because a decoder opened on one does **not** own it:
 *  `PKCodecFactory_CreateDecoderFromFile` sets `fStreamOwner` and its own
 *  `Release` closes the file, but `Initialize` on a stream we made leaves
 *  `fStreamOwner` at 0 (checked, not assumed), so closing it is ours to do. */
struct Closer
{
    PKImageDecode *decoder = nullptr;
    PKFormatConverter *converter = nullptr;
    struct WMPStream *stream = nullptr;

    ~Closer()
    {
        if (converter)
            converter->Release(&converter);
        if (decoder)
            decoder->Release(&decoder);
        if (stream)
            CloseWS_Memory(&stream);
    }
};

/** Everything after the decoder exists, which is all of the decode that does
 *  not care where the bytes came from. @a subject begins the sentence of any
 *  error. */
Decoded decodeOpened(PKImageDecode *decoder, const QString &subject)
{
    Decoded out;

    I32 width = 0;
    I32 height = 0;
    if (decoder->GetSize(decoder, &width, &height) != WMP_errSuccess || width <= 0
        || height <= 0) {
        out.error = QStringLiteral("%1 does not say how big it is.").arg(subject);
        return out;
    }

    // Alpha, before anything else is asked of the decoder. See the header: a
    // picture with an alpha channel decodes to nothing at all without this, and
    // says nothing about it.
    const bool hasAlpha = decoder->WMP.bHasAlpha != 0;
    if (hasAlpha)
        decoder->WMP.wmiSCP.uAlphaMode = 2; // "something + alpha"

    Closer closer;
    if (PKCodecFactory_CreateFormatConverter(&closer.converter) != WMP_errSuccess
        || !closer.converter) {
        out.error = QStringLiteral("%1 could not be converted to pixels.").arg(subject);
        return out;
    }

    // 24bppBGR where there is no alpha rather than a 32-bit target: see the
    // header for the 32bppBGR that looks like it would do and does not.
    const PKPixelFormatGUID target = hasAlpha ? GUID_PKPixelFormat32bppBGRA
                                              : GUID_PKPixelFormat24bppBGR;
    if (closer.converter->Initialize(closer.converter, decoder, nullptr, target)
        != WMP_errSuccess) {
        out.error = QStringLiteral("%1 is a JPEG XR of a kind this decoder cannot convert.")
                        .arg(subject);
        return out;
    }

    // The target's own bits per pixel, so that the stride below is the
    // format's and not a guess.
    PKPixelInfo info;
    info.pGUIDPixFmt = &target;
    if (PixelFormatLookup(&info, LOOKUP_FORWARD) != WMP_errSuccess) {
        out.error = QStringLiteral("%1 decoded to a pixel format of unknown width.").arg(subject);
        return out;
    }

    // Decoded straight into the image's own rows. QImage pads a 24-bit row out
    // to four bytes and jxrlib takes the stride as a parameter, so handing it
    // `bytesPerLine()` leaves the padding alone and saves a copy of the whole
    // picture.
    QImage image(width, height,
                 hasAlpha ? QImage::Format_ARGB32 : QImage::Format_BGR888);
    if (image.isNull()) {
        out.error = QStringLiteral("There is not enough memory to decode %1 (%2 × %3).")
                        .arg(subject)
                        .arg(width)
                        .arg(height);
        return out;
    }
    if (quint32(image.bytesPerLine()) < (quint32(width) * info.cbitUnit + 7) / 8) {
        out.error = QStringLiteral("%1 decoded to rows wider than the image that holds them.")
                        .arg(subject);
        return out;
    }

    PKRect rect = {0, 0, width, height};
    if (closer.converter->Copy(closer.converter, &rect, image.bits(),
                               U32(image.bytesPerLine()))
        != WMP_errSuccess) {
        out.error = QStringLiteral("%1 is a JPEG XR that stopped partway through decoding.")
                        .arg(subject);
        return out;
    }

    // The picture's own resolution, so that "place it at its full size" means
    // the same thing for a `.wdp` as for a TIFF. Serif writes 96 dpi mostly —
    // three quarters of a point per pixel — but not always; there is a 72 dpi
    // one in Jan's archive. Reported in `Decoded` rather than only stamped on
    // the image, for the rounding reason the header gives.
    Float dpiX = 0;
    Float dpiY = 0;
    if (decoder->GetResolution(decoder, &dpiX, &dpiY) == WMP_errSuccess && dpiX > 1
        && dpiY > 1) {
        out.dpiX = double(dpiX);
        out.dpiY = double(dpiY);
        image.setDotsPerMeterX(qRound(out.dpiX / 0.0254));
        image.setDotsPerMeterY(qRound(out.dpiY / 0.0254));
    }

    // `Format_BGR888` is three bytes a pixel and nothing downstream expects
    // that: the filters, the cutout and the canvas all work in 32-bit. The
    // alpha case is already `Format_ARGB32` and is not touched.
    out.image = hasAlpha ? image : image.convertToFormat(QImage::Format_RGB32);
    return out;
}

#endif // PAGEDESIGNER_HAVE_JXR

} // namespace

bool isJxr(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    for (const char *candidate : kSuffixes)
        if (suffix == QLatin1String(candidate))
            return true;
    return false;
}

bool looksLikeJxr(const QByteArray &bytes)
{
    // "II" then 0xBC: a little-endian TIFF-shaped container whose magic number
    // is JPEG XR's rather than TIFF's own 0x2A. The fourth byte is the
    // container version and is deliberately not pinned — 0x01 is the only one
    // Serif has ever written and the only one defined, but 0xBC in the third
    // byte is already what tells this apart from a TIFF, and refusing a
    // hypothetical version 2 here would refuse it *silently*. jxrlib gets the
    // last word on whether the bytes decode.
    //
    // Not inside PAGEDESIGNER_HAVE_JXR: a build without the library still has
    // to recognise the format in order to say what is missing.
    return bytes.size() >= 4 && quint8(bytes[0]) == 0x49 && quint8(bytes[1]) == 0x49
           && quint8(bytes[2]) == 0xBC;
}

bool isSupported()
{
#ifdef PAGEDESIGNER_HAVE_JXR
    return true;
#else
    return false;
#endif
}

QString howToInstall()
{
    return QStringLiteral("jxrlib — Arch: jxrlib, Debian: libjxr-dev");
}

QSizeF naturalPoints(const QSize &pixels, double dpiX, double dpiY)
{
    if (dpiX > 1 && dpiY > 1)
        return QSizeF(pixels.width() * 72.0 / dpiX, pixels.height() * 72.0 / dpiY);
    return QSizeF(pixels);
}

#ifdef PAGEDESIGNER_HAVE_JXR

Decoded read(const QString &path)
{
    Decoded out;
    const QString name = QFileInfo(path).fileName();
    Closer closer;

    // The C API takes a byte path, and a publication's pictures can sit
    // anywhere, so this is the local 8-bit encoding rather than Latin-1.
    const QByteArray encoded = QFile::encodeName(path);
    if (PKCodecFactory_CreateDecoderFromFile(encoded.constData(), &closer.decoder)
            != WMP_errSuccess
        || !closer.decoder) {
        out.error = QStringLiteral("%1 is not a JPEG XR picture this build could read.").arg(name);
        return out;
    }
    return decodeOpened(closer.decoder, name);
}

Decoded readData(const QByteArray &bytes, const QString &subject)
{
    Decoded out;
    Closer closer;

    // `const_cast` because `CreateWS_Memory` takes a plain `void*` for a buffer
    // it only ever reads from while decoding — the stream's `Write` is the
    // encoder's half of the API, and nothing here encodes. @a bytes outlives
    // the stream either way, both being arguments to this call.
    if (CreateWS_Memory(&closer.stream, const_cast<char *>(bytes.constData()),
                        size_t(bytes.size()))
            != WMP_errSuccess
        || !closer.stream) {
        out.error = QStringLiteral("%1 could not be opened as a JPEG XR.").arg(subject);
        return out;
    }
    if (PKImageDecode_Create_WMP(&closer.decoder) != WMP_errSuccess || !closer.decoder) {
        out.error = QStringLiteral("%1 could not be opened as a JPEG XR.").arg(subject);
        return out;
    }
    if (closer.decoder->Initialize(closer.decoder, closer.stream) != WMP_errSuccess) {
        out.error = QStringLiteral("%1 is not a JPEG XR picture this build could read.")
                        .arg(subject);
        return out;
    }
    return decodeOpened(closer.decoder, subject);
}

Measured measure(const QString &path)
{
    Measured out;
    Closer closer;
    const QByteArray encoded = QFile::encodeName(path);
    if (PKCodecFactory_CreateDecoderFromFile(encoded.constData(), &closer.decoder)
            != WMP_errSuccess
        || !closer.decoder)
        return out;

    I32 width = 0;
    I32 height = 0;
    if (closer.decoder->GetSize(closer.decoder, &width, &height) != WMP_errSuccess || width <= 0
        || height <= 0)
        return out;

    // No converter and no `Copy`, so nothing past the header is read.
    Float dpiX = 0;
    Float dpiY = 0;
    if (closer.decoder->GetResolution(closer.decoder, &dpiX, &dpiY) == WMP_errSuccess) {
        out.dpiX = double(dpiX);
        out.dpiY = double(dpiY);
    }
    out.pixels = QSize(width, height);
    out.ok = true;
    return out;
}

#else // PAGEDESIGNER_HAVE_JXR

Decoded read(const QString &path)
{
    Decoded out;
    // Named, so "this file" and "pictures do not work" are told apart (JAN-1145).
    out.error = QStringLiteral("%1 is a JPEG XR picture, and this installation cannot read "
                               "JPEG XR pictures. Install %2.")
                    .arg(QFileInfo(path).fileName(), howToInstall());
    return out;
}

Decoded readData(const QByteArray &bytes, const QString &subject)
{
    Decoded out;
    out.error = QStringLiteral("This installation cannot read JPEG XR pictures. Install %1.")
                    .arg(howToInstall());
    Q_UNUSED(bytes);
    Q_UNUSED(subject);
    return out;
}

Measured measure(const QString &path)
{
    Q_UNUSED(path);
    return {};
}

#endif // PAGEDESIGNER_HAVE_JXR

} // namespace JxrDecode
} // namespace Pic

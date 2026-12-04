#include "JxrDecode.h"

#include <QFile>
#include <QFileInfo>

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

/** Closes a decoder and a converter however the decode leaves them.
 *
 *  The C API's `Release` takes a pointer to the pointer and zeroes it, so each
 *  of these is safe to run on a half-built pair — which is the point, because
 *  there are six places below that give up partway. */
struct Closer
{
    PKImageDecode *decoder = nullptr;
    PKFormatConverter *converter = nullptr;

    ~Closer()
    {
        if (converter)
            converter->Release(&converter);
        if (decoder)
            decoder->Release(&decoder);
    }
};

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

    I32 width = 0;
    I32 height = 0;
    if (closer.decoder->GetSize(closer.decoder, &width, &height) != WMP_errSuccess || width <= 0
        || height <= 0) {
        out.error = QStringLiteral("%1 does not say how big it is.").arg(name);
        return out;
    }

    // Alpha, before anything else is asked of the decoder. See the header: a
    // file with an alpha channel decodes to nothing at all without this, and
    // says nothing about it.
    const bool hasAlpha = closer.decoder->WMP.bHasAlpha != 0;
    if (hasAlpha)
        closer.decoder->WMP.wmiSCP.uAlphaMode = 2; // "something + alpha"

    if (PKCodecFactory_CreateFormatConverter(&closer.converter) != WMP_errSuccess
        || !closer.converter) {
        out.error = QStringLiteral("%1 could not be converted to pixels.").arg(name);
        return out;
    }

    // 24bppBGR where there is no alpha rather than a 32-bit target: see the
    // header for the 32bppBGR that looks like it would do and does not.
    const PKPixelFormatGUID target = hasAlpha ? GUID_PKPixelFormat32bppBGRA
                                              : GUID_PKPixelFormat24bppBGR;
    if (closer.converter->Initialize(closer.converter, closer.decoder, nullptr, target)
        != WMP_errSuccess) {
        out.error = QStringLiteral("%1 is a JPEG XR of a kind this decoder cannot convert.")
                        .arg(name);
        return out;
    }

    // The target's own bits per pixel, so that the stride below is the
    // format's and not a guess.
    PKPixelInfo info;
    info.pGUIDPixFmt = &target;
    if (PixelFormatLookup(&info, LOOKUP_FORWARD) != WMP_errSuccess) {
        out.error = QStringLiteral("%1 decoded to a pixel format of unknown width.").arg(name);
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
                        .arg(name)
                        .arg(width)
                        .arg(height);
        return out;
    }
    if (quint32(image.bytesPerLine()) < (quint32(width) * info.cbitUnit + 7) / 8) {
        out.error = QStringLiteral("%1 decoded to rows wider than the image that holds them.")
                        .arg(name);
        return out;
    }

    PKRect rect = {0, 0, width, height};
    if (closer.converter->Copy(closer.converter, &rect, image.bits(),
                               U32(image.bytesPerLine()))
        != WMP_errSuccess) {
        out.error = QStringLiteral("%1 is a JPEG XR that stopped partway through decoding.")
                        .arg(name);
        return out;
    }

    // The picture's own resolution, so that "place it at its full size" means
    // the same thing for a `.wdp` as for a TIFF. Serif writes 96 dpi mostly —
    // three quarters of a point per pixel — but not always; there is a 240 dpi
    // one in Jan's archive. Reported in `Decoded` rather than only stamped on
    // the image, for the rounding reason the header gives.
    Float dpiX = 0;
    Float dpiY = 0;
    if (closer.decoder->GetResolution(closer.decoder, &dpiX, &dpiY) == WMP_errSuccess
        && dpiX > 1 && dpiY > 1) {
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
    out.error = QStringLiteral("This installation cannot read JPEG XR pictures. Install %1.")
                    .arg(howToInstall());
    Q_UNUSED(path);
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

#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QSizeF>
#include <QString>

// `.wdp` — JPEG XR — decoded, so that a Serif publication's pictures are
// pictures.
//
// This is the one format in `pic/ImageStore.h`'s table that neither Qt nor one
// of its plug-ins reads, and without it a `.ppp` that uses it opens with a grey
// box where a photograph should be. That was JAN-115's blocker, and jxrlib
// clearing it is the whole of why this file exists.
//
// **Whose pictures, measured rather than assumed.** JAN-248 said the 698
// PagePlus X8 templates keep their bitmaps in this format. They do not: every
// `.ppp` in Jan's archive was opened and its members sniffed by magic number,
// and the 698 templates hold 882 JPEG and 150 PNG between them and not one
// JPEG XR. The 232 JPEG XR in that archive are all in Jan's **own** eleven
// PagePlus publications — the horror-sig signatures, the MNDA newsletter, the
// valentine poster. So this decoder is what opens Jan's work, not what fills
// the template gallery, and the parity line it really answers is section G's
// picture import rather than K's templates.
//
// **Linked, not shelled out to.** jxrlib ships both a library and a
// `JxrDecApp` command, and the command would have been the lazier route: no
// headers, no link line. It is the wrong one here. A decode goes through
// `Pic::Store` on the way to a repaint, and a page with eight pictures on it
// would be eight processes, eight temporary TIFFs — some of them tens of
// megabytes — and eight chances for a half-written file to be read back. Worse,
// the command only reads *files*, and a publication's pictures are not files:
// they are members of the `.ppp`, which would mean writing each one out before
// decoding it. `pic/JaiRender.h` does run a helper process, and says why: a
// `.jai` needs *another application's* renderer. JPEG XR needs a library that
// is already on the machine, and calling it is a function call.
//
// The library is a C API inherited from Microsoft's HD Photo reference code,
// and four things about it are worth knowing before changing anything here,
// all of which go wrong *silently*:
//
//   * **Alpha is off until it is asked for.** A decoder opened on a picture
//     with an alpha channel still produces a fully transparent image unless
//     `WMP.wmiSCP.uAlphaMode` is set. Every `.wdp` in Jan's archive has alpha,
//     so getting this wrong decodes every one of them to nothing — and
//     silently, with no error anywhere.
//   * **The stride is the format's, not the caller's.** It comes from the
//     target format's own `cbitUnit` via `PixelFormatLookup`, never assumed:
//     passing a 4-bytes-per-pixel stride for a 24-bit target returns a buffer
//     that looks decoded and is scrambled.
//   * **`GUID_PKPixelFormat32bppBGR` does not work** as a conversion target —
//     it initialises and then fills the buffer with rubbish. The two targets
//     used here are 32bppBGRA where there is alpha and 24bppBGR where there is
//     not, both of which were checked against `JxrDecApp` pixel for pixel.
//   * **A decoder opened on a stream does not own it.** The file route's
//     `Release` closes its own stream because the factory set `fStreamOwner`;
//     the memory route's `Initialize` does not, so `readData()` closes the
//     stream itself. Getting that wrong leaks once per picture decoded.
//
// Optional at build time, like Hunspell and LittleCMS and for the same reason
// docs/STACK.md gives: jxrlib is a system library and is never vendored, so a
// machine without it is a machine where a `.wdp` says which package to install
// rather than one where the build fails. `isSupported()` reports which build
// this is, and the format table reads it.
namespace Pic {
namespace JxrDecode {

/** True for the suffixes JPEG XR goes by, whatever their case. */
bool isJxr(const QString &path);

/** True when @a bytes start with the JPEG XR container signature.
 *
 *  A `.wdp` does not always arrive as a file with a suffix on it, and this is
 *  the case that matters most: a Serif publication keeps its bitmaps *inside*
 *  the `.ppp`, and `tools/ppp-read.py` hands them to the importer as `data:`
 *  URIs. It has to guess a media type for each, it guesses with Python's
 *  `mimetypes`, and `mimetypes` has never heard of `.wdp` — so a JPEG XR
 *  arrives labelled `application/octet-stream` and the label is no help. The
 *  bytes are the only evidence there is. Measured on `horrorSIG.ppp` out of
 *  Jan's archive: 17 pictures, 15 PNG, one JPEG, and one JPEG XR that says
 *  `application/octet-stream`. */
bool looksLikeJxr(const QByteArray &bytes);

/** True when this build was linked against jxrlib. The format table's
 *  `canRead` for JPEG XR is exactly this, which is what makes a machine
 *  without the library one that explains itself. */
bool isSupported();

/** How to get it, for the message shown when it is missing. */
QString howToInstall();

struct Decoded
{
    /** `Format_ARGB32` for a file with an alpha channel and `Format_RGB32` for
     *  one without. The picture's own resolution is set on it too, for anything
     *  downstream that asks the image rather than this struct. */
    QImage image;
    /** The resolution the file declares, or zero where it declares none.
     *
     *  Carried here rather than read back off `image` on purpose. A `QImage`
     *  keeps dots per *metre* as an integer, so 96 dpi stored and read back is
     *  96.012 — and 814 pixels of it is 610.42 points that way against 610.5
     *  exactly, which `qRound` sends to different integers. `probe()` and
     *  `read()` have to agree about how big a picture is, so both work from
     *  this number and neither from the round trip. */
    double dpiX = 0;
    double dpiY = 0;
    /** Empty on success, and names the picture when it is not: a `.wdp` is
     *  reached by opening a publication rather than by being chosen, so "decode
     *  failed" on its own would leave nobody any wiser. */
    QString error;
};

/** @a pixels at @a dpiX × @a dpiY, in points — the size the picture says it
 *  is. One point per pixel where no resolution is declared, which is what
 *  every layout application does with a file that does not say.
 *
 *  Shared by the decode and the probe so that the two cannot disagree. */
QSizeF naturalPoints(const QSize &pixels, double dpiX, double dpiY);

/** Decode @a path at its full size.
 *
 *  Full size and not to a hint, unlike the `QImageReader` path beside it: JPEG
 *  XR is a banded format with no cheap scaled read, so there is nothing to be
 *  saved by asking for less. The caller scales, and `Pic::Store` caches the
 *  result so that the repaints after the first one cost nothing. */
Decoded read(const QString &path);

/** Decode the JPEG XR held in @a bytes, for a picture that is not a file: a
 *  member of a `.ppp` container, which the importer carries as a `data:` URI
 *  so that the publication it makes is self-contained.
 *
 *  jxrlib's own `PKCodecFactory_CreateDecoderFromFile` only opens files, but
 *  the library has a memory stream underneath it (`CreateWS_Memory`), so this
 *  is the same decoder over the same bitstream and not a second
 *  implementation — nor a temporary file, which would put a multi-megabyte
 *  write on the path to a repaint for no gain. Checked both ways on every
 *  `.wdp` in Jan's archive: byte-for-byte identical to the file route.
 *
 *  @a subject begins the sentence of any error — a file name where there is
 *  one, "That embedded picture" where there is not. */
Decoded readData(const QByteArray &bytes, const QString &subject);

struct Measured
{
    bool ok = false;
    QSize pixels;
    /** The resolution the file declares, or zero where it declares none. */
    double dpiX = 0;
    double dpiY = 0;
};

/** @a path's dimensions and resolution without decoding its pixels — the
 *  header and nothing else, which is what `Pic::probe()` wants and what makes
 *  it cheap enough to call on every picture of a long publication. */
Measured measure(const QString &path);

} // namespace JxrDecode
} // namespace Pic

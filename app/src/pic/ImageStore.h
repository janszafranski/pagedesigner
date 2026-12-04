#pragma once

#include "Picture.h"

#include <QImage>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// Reading pictures, and keeping the decoded ones.
//
// Parity section G names ten formats: PNG, JPEG, TIFF, BMP, GIF, WebP, SVG,
// PDF, PSD and camera RAW. Nine of them are formats Qt and its plug-ins
// already read, and the tenth — PDF — is `Qt6::Pdf`, which this application
// already links for Place PDF. So **this is a table and a probe, not ten
// decoders.**
//
// That is the same decision docs/STACK.md makes about Hunspell, for the same
// reason. A hand-written PSD reader would be a second-rate one, and a
// hand-written camera-RAW demosaicer would be a research project. What the
// application owes is to know which formats it can actually read on the
// machine it is running on, and to say so plainly when a picture cannot be
// opened because a plug-in is missing rather than failing with an empty frame.
// `formats()` is that list and `missing()` is that message.
//
// On a current Arch or CachyOS machine with `qt6-imageformats` installed, the
// probe finds all nine: the KImageFormats plug-ins cover PSD and the whole
// camera-RAW family (`cr2`, `cr3`, `nef`, `arw`, `dng`, `raf`, `orf`, `rw2`,
// `srw` and more). On a bare Qt the probe finds PNG, JPEG, BMP, GIF and SVG,
// and the application says which packages bring the rest.
//
// **`.wdp` — JPEG XR — is the eleventh, and it is the one format here that
// neither Qt nor a plug-in reads.** Serif's own PagePlus publications keep
// their bitmaps in it — 232 of them across Jan's archive — so it is the
// difference between one of his publications opening with its photographs and
// opening with grey boxes. It was absent while nothing on this machine decoded
// it; jxrlib cleared that, and as this comment always said it would, the format
// arrived as an entry in this table rather than as a second code path —
// `pic/JxrDecode.h` is the decoder behind that entry, optional at build time
// exactly as Hunspell is.
//
// A `.wdp` reaches that entry two ways, and only one of them is a file. A
// publication keeps its pictures *inside* the `.ppp`, so `readDataUri()` below
// sniffs the bytes of an embedded picture rather than trusting the media type
// the importer had to guess for it.
//
// There is a twelfth entry, and it is not one of the ten either: `.jai`, a **just
// a… GRAPHICartist** drawing, which is section G's other picture line — "place
// a DrawPlus X8 design as its project file". It is readable when that
// application is installed to render it and not otherwise, which is why it is
// in the same table as the plug-in formats rather than off to one side:
// "can this installation place this file" is one question. `pic/JaiRender.h`.
namespace Pic {

/** One picture format, and whether this build can read it. */
struct Format
{
    QString name;
    /** The file suffixes it goes by, lower case, without the dot. */
    QStringList suffixes;
    bool canRead = false;
    bool canWrite = false;
    /** How to get it, for the message shown when it is missing. */
    QString how;
};

/** The ten formats parity section G names, the `.wdp` Serif's own publications
 *  are full of and the `.jai` of its design line, probed against this build.
 *  Built once and cached, because probing asks Qt for its plug-in list. */
const QVector<Format> &formats();
const Format *formatFor(const QString &suffixOrPath);
/** The names of the formats that cannot be read here. Empty on a complete
 *  installation. */
QStringList missing();
/** One sentence naming what is missing and how to get it, or an empty string
 *  when nothing is. */
QString missingMessage();

/** A file dialog filter over every readable format, one entry for all of them
 *  and then one per format. */
QString openFilter();
/** The formats that can be written — File ▸ Export ▸ Picture. WebP is in
 *  here on purpose: parity G asks for WebP import *and* export, which `X9`
 *  lists as one of its new features. */
QString saveFilter();
/** True when @a path's suffix is a format this build reads. */
bool canRead(const QString &path);

/** A picture's bits, and what is known about them. */
struct Bits
{
    QImage image;
    /** The picture's own pixel dimensions — the full ones, even when `image`
     *  was decoded smaller to a size hint. */
    QSize pixels;
    /** The size the picture says it is, in points: from its own resolution
     *  where it declares one, at 72 dpi where it does not, the real measured
     *  size for SVG and PDF, and the page size at 96 dpi for a GRAPHICartist
     *  drawing. This is what "place it at its full size" means and what
     *  `Fit::NoScale` uses. */
    QSizeF natural;
    /** Empty on success. */
    QString error;

    bool isNull() const { return image.isNull(); }
};

/** Read @a path. @a page selects a page of a PDF, counting from one. @a hint,
 *  when valid, is the pixel size the picture is about to be drawn at: a raster
 *  file is decoded scaled down to it and SVG and PDF are rendered at it, which
 *  is the difference between a Pages-panel thumbnail strip that redraws
 *  instantly and one that decodes twenty full-resolution photographs. */
Bits read(const QString &path, int page = 1, const QSize &hint = QSize());

/** Read a `data:` URI — the form an embedded picture takes, and the form the
 *  Python PAGEdesigner's files already use (docs/CARRY-OVER.md §4). */
Bits readDataUri(const QString &uri, const QSize &hint = QSize());

/** @a path's pixel size and natural size without decoding it. Cheap enough to
 *  call on every picture of a long publication, which is what the Images panel
 *  and the preflight check both do.
 *
 *  The one exception is a `.jai`, which has no header to read and has to be
 *  rendered to be measured — a helper process each time. It is called on a
 *  drawing whose file has changed and not on every repaint, so that is one
 *  process per edit; see the comment at the branch. */
bool probe(const QString &path, QSize *pixels, QSizeF *natural);

/** @a image as a `data:` URI. This is how a picture is embedded, and the
 *  format is PNG for anything with transparency and JPEG otherwise — a
 *  photograph embedded as PNG is several times the size for no gain. */
QString toDataUri(const QImage &image, int jpegQuality = 88);

/** The decoded and processed pictures, kept.
 *
 *  docs/STACK.md's third reason for Qt is that "pictures are large and many".
 *  A 24-megapixel photograph takes tens of milliseconds to decode and a filter
 *  stack over it takes more, and the canvas repaints on every mouse move — so
 *  a renderer that decoded as it drew would make a page with four photographs
 *  on it unusable.
 *
 *  So the result is cached against everything it depends on: the source, the
 *  file's modification time, the fingerprint of the filters and the cutout,
 *  and the size band it was decoded at. Nothing in the key is a timestamp of
 *  our own, so two identical pictures share one entry and changing a slider
 *  invalidates exactly the entries it should. */
class Store
{
public:
    static Store &instance();

    /** @a source's bits, cut out, filtered and straightened, at no more than
     *  @a hint pixels. @a embedded is the `data:` URI when the source is an
     *  embedded asset, in which case @a source is only the cache key. */
    QImage processed(const QString &source, const QString &embedded, int page,
                     const Settings &settings, const QSize &hint);
    /** The bits before anything is done to them — what the Cutout and Photo
     *  Filters dialogs work on, and where the natural size comes from. */
    Bits raw(const QString &source, const QString &embedded, int page, const QSize &hint);

    /** Forget everything. Called when a publication is closed, and by the
     *  tests so that one test's pictures cannot be another's. */
    void clear();
    /** Forget the entries for one source — what relinking and update-on-change
     *  need, because the path is the same and the bits are not. */
    void forget(const QString &source);
    int count() const;
    /** How much the cache is allowed to hold, in megabytes of decoded pixels.
     *  A limit rather than a count: twenty thumbnails and one full-page
     *  photograph are not the same amount of memory. */
    void setLimitMb(int megabytes);

private:
    Store() = default;

    struct Entry
    {
        QString key;
        /** The source, so `forget()` can drop every size and every filter
         *  setting of one picture at once. */
        QString source;
        Bits bits;
        QImage processed;
        /** Counts up on every hit, so the least recently used entry is the
         *  one dropped. A counter rather than a clock: it cannot go backwards
         *  and it needs no timer. */
        quint64 used = 0;
    };

    Entry *find(const QString &key);
    Entry &insert(const QString &key, const QString &source);
    void trim();

    QVector<Entry> m_entries;
    quint64 m_clock = 0;
    int m_limitMb = 192;
};

} // namespace Pic

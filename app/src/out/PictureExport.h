#pragma once

#include "../doc/Publication.h"

#include <QImage>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QStringList>

// Export as a picture (parity J; §14 has no dialog number for it because the
// Python PAGEdesigner's `export_picture()` is the shape it carries over —
// docs/CARRY-OVER.md §2).
//
// Seven formats, four areas and three ways of asking for a size. The part
// worth writing down is the last one: PagePlus and the Python app both let the
// size be given as a scale, as a resolution or as an explicit pixel width, and
// all three are the same number arrived at differently. `Request::pixelSize()`
// is where they meet, so no caller works any of it out and the dialog's live
// "output: 2480 × 3508" label is that function rather than a copy of it.
namespace Out {

/** What is exported. */
enum class PictureArea {
    /** One page, paper and all. */
    Page,
    /** The selected objects' bounding box, with nothing else in it. */
    Selection,
    /** Every page, one file each, numbered. */
    Publication,
    /** A rectangle given in page coordinates. */
    Custom,
};

QString pictureAreaToken(PictureArea area);
PictureArea pictureAreaFromToken(const QString &token, bool *ok = nullptr);
QString pictureAreaName(PictureArea area);

/** How the size is asked for. */
enum class SizeBy {
    Scale,  //!< per cent of the page's own size at 72 dpi
    Dpi,    //!< dots per inch
    Width,  //!< an explicit pixel width, the height following the aspect
};

QString sizeByToken(SizeBy by);
SizeBy sizeByFromToken(const QString &token, bool *ok = nullptr);

struct PictureRequest
{
    /** The format's file suffix, lower case and without the dot: "png",
     *  "jpg", "tif", "gif", "bmp", "webp" or "svg". */
    QString format = QStringLiteral("png");

    PictureArea area = PictureArea::Page;
    /** Which page, for `Page`. */
    int page = 0;
    /** The rectangle, in page points, for `Custom`. */
    QRectF rect;

    SizeBy sizeBy = SizeBy::Dpi;
    double scale = 100.0;
    int dpi = 150;
    int pixelWidth = 1000;

    /** Keep the paper transparent rather than filling it white. Honoured by
     *  the formats that have an alpha channel, ignored by the ones that do
     *  not — and `supportsTransparency()` is what the dialog greys out on. */
    bool transparent = false;
    /** Render at twice the asked size and scale down. Costs four times the
     *  memory and is worth it on type and on hairlines. */
    bool supersample = true;
    /** JPEG and WebP quality, 0…100. */
    int quality = 90;
    /** Include the bleed area. */
    bool includeBleed = false;

    /** The area, in page points. */
    QRectF areaRect(const Doc::Publication *publication, const QStringList &selection) const;
    /** The pixels that area comes out at, however the size was asked for. */
    QSize pixelSize(const Doc::Publication *publication, const QStringList &selection) const;
};

/** The formats the dialog offers, by label and suffix, in its order. */
const QVector<QPair<QString, QString>> &pictureFormats();
/** True for the formats that carry an alpha channel. */
bool supportsTransparency(const QString &format);
/** True for the one format that is not pixels at all. */
bool isVector(const QString &format);

struct PictureResult
{
    bool ok = false;
    QString error;
    QStringList files;
    QSize size;
};

/** Render the request and write it to @a path.
 *
 *  For `PictureArea::Publication` @a path is treated as a template: the page
 *  number is appended before the suffix, so "booklet.png" becomes
 *  "booklet-001.png". */
PictureResult exportPicture(const Doc::Publication *publication,
                            const PictureRequest &request, const QString &path,
                            const QStringList &selection = {});

/** The request rendered to an image, without writing anything — what the
 *  dialog's preview shows and what the Canva bridge's image route uses.
 *  Empty for a vector format. */
QImage renderPicture(const Doc::Publication *publication, const PictureRequest &request,
                     const QStringList &selection = {});

} // namespace Out

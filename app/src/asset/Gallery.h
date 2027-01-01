#pragma once

#include "Design.h"

#include <QString>
#include <QStringList>
#include <QVector>

// The Gallery — UI spec §11.3's Gallery panel, parity K's "ready-made logos,
// flashes and picture frames; add your own designs".
//
// It is a second browser over the same `Design` the Asset Browser uses, and it
// exists separately because X9 does: the Asset Browser is a library of parts
// and the Gallery is a drawer of finished pieces. A logo here is a mark, a
// wordmark and a strapline grouped together — something to drop on a letterhead
// and edit the name in — rather than a shape.
//
// Everything is generated, for the reason `Assets.h` gives. "Add Your Own" is
// what makes the drawer the user's: a selection on the page becomes a gallery
// item, stored beside My Designs.
namespace Asset {

/** The Category tree in UI spec §11.3: Logos · Banners · Flashes · Picture
 *  Frames · My Designs. */
enum class GalleryCategory {
    Logos,
    /** The suite's own "just a…" banners (JAN-1154, `Banner.h`). */
    Banners,
    Flashes,
    PictureFrames,
    MyDesigns,
};

QVector<GalleryCategory> galleryCategories();
/** Whether @a category holds the user's own designs rather than generated
 *  ones — "Add Your Own". `Assets.h`'s note applies: a count out of this one
 *  is a fact about a machine and not about the repository. */
bool isUserSupplied(GalleryCategory category);
QString galleryCategoryName(GalleryCategory category);
QString galleryCategoryToken(GalleryCategory category);

struct GalleryItem
{
    /** `logos/stacked-serif`, or `gallery-mine/<slug>` for one of the user's
     *  own. */
    QString key;
    QString name;
    GalleryCategory category = GalleryCategory::Logos;
    QStringList keywords;

    bool isNull() const { return key.isEmpty(); }
};

QVector<GalleryItem> galleryItems(GalleryCategory category);
/** Every item whose name or keywords match every word of @a query. */
QVector<GalleryItem> searchGallery(const QString &query);
GalleryItem galleryItem(const QString &key);

/** What @a item puts on the page. */
Design galleryDesign(const GalleryItem &item);
QImage galleryThumbnail(const GalleryItem &item, const QSize &size);

/** Put @a item on @a publication's current page at @a at, grouped. Returns the
 *  new object ids. */
QStringList insertGalleryItem(Doc::Publication *publication, const GalleryItem &item,
                              const QPointF &at);

// --- the user's own ("Add Your Own", "Delete") ---------------------------
QVector<GalleryItem> myGalleryItems();
QString addToGallery(const QString &name, const Design &design, QString *error = nullptr);
bool removeFromGallery(const QString &key);
/** Where the user's gallery is kept. */
QString galleryPath();

} // namespace Asset

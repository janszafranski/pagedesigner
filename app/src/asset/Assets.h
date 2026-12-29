#pragma once

#include "Design.h"

#include <QString>
#include <QStringList>
#include <QVector>

// The Asset Browser — `X9` p. 36, UI spec §11.3's Assets panel, parity K's
// "pictures, graphics, backgrounds, picture frames, styles, by pack,
// searchable; drag onto the page".
//
// **Everything in it is generated.** PagePlus ships asset packs of Serif's own
// artwork and `docs/CLEAN-ROOM.md` puts those out of reach, which is just as
// well: a library of drawings is megabytes of resource for something a
// function can produce at exactly the size it is wanted, and the icon set
// (`docs/ICONS.md`) and the texture library (`pic/Texture.h`) already work
// this way. An asset here is a `Design` built from the object model —
// Smart Shapes, curves, fills and text — so it arrives on the page as real,
// editable objects rather than as a picture of a design.
//
// The exceptions are the user's own: the shared `just a...` picture library,
// which the Pictures category lists because that is where Jan's pictures are,
// My Designs, which is whatever he has put in it, and Brand Kit, which is his
// kits' logos and fonts.
namespace Asset {

/** The Category tree in UI spec §11.3, in its order. */
enum class Category {
    Pictures,
    Graphics,
    Backgrounds,
    PictureFrames,
    Styles,
    Pages,
    MyDesigns,
    /** The Brand Kits' logos and fonts (JAN-1086, `BrandKit.h`). */
    BrandKit,
};

/** Every category, in the tree's order. */
QVector<Category> categories();
/** Whether @a category is filled from the user's own files rather than
 *  generated — the two exceptions above. How many it holds is a fact about one
 *  machine, so nothing that travels with the source may record a count for it:
 *  the committed guide once did, and `ctest` then failed for everybody whose
 *  Pictures folder was not the generating machine's (JAN-261). */
bool isUserSupplied(Category category);
QString categoryName(Category category);
QString categoryToken(Category category);
Category categoryFromToken(const QString &token, bool *ok = nullptr);

/** One entry in the browser. */
struct Item
{
    /** Stable, and what a saved publication or a preference names:
     *  `graphics/banner-ribbon`. */
    QString key;
    QString name;
    /** The asset pack it belongs to — the Pack drop-down's values. */
    QString pack;
    Category category = Category::Graphics;
    /** Searchable words that are not in the name: "arrow", "right",
     *  "pointer". Never shown. */
    QStringList keywords;
    /** For Styles, the preset object style's name; for Pictures, the file
     *  path or texture key; for Brand Kit, the kit's id. Empty for the designs, which carry their geometry
     *  in `design()`. */
    QString payload;

    bool isNull() const { return key.isEmpty(); }
};

/** The items in @a category, in gallery order. Pictures reads the shared
 *  `just a...` library each time it is called, because a library the user has
 *  just added a photograph to should show it. */
QVector<Item> items(Category category);

/** Every pack name that has anything in it, in category order. The Pack
 *  drop-down's values, with "All Packs" left for the surface to add. */
QStringList packs();

/** The items whose name, pack or keywords contain every word of @a query,
 *  across every category. An empty @a query gives nothing rather than
 *  everything: a search box with nothing typed in it is not a search. */
QVector<Item> search(const QString &query);

/** The item @a key names, or a null one. */
Item item(const QString &key);

/** What @a item puts on the page, at its natural size. A Styles item has no
 *  geometry of its own — applying a style is not placing an object — so its
 *  design is a swatch the browser can draw, and `apply()` is what the Insert
 *  button does for it. */
Design design(const Item &item);
/** The same, resolving a design that belongs to @a publication rather than to
 *  the machine. The Assets panel's My Designs category shows both and this is
 *  the one call it makes. */
Design design(const Item &item, const Doc::Publication *publication);

/** Draw @a item at @a size for its cell in the grid. */
QImage thumbnail(const Item &item, const QSize &size);

/** Put @a item on @a publication's current page with its top-left corner at
 *  @a at. Returns the new object ids, empty when the item is not placeable.
 *
 *  A Styles item is *applied* rather than placed: with @a targets it goes onto
 *  those objects and returns them; with none it does nothing, because a style
 *  with nothing to style is not an insertion. */
QStringList insert(Doc::Publication *publication, const Item &item, const QPointF &at,
                   const QStringList &targets = {});

/** @a design as the page's background, at the back of the z-order: one
 *  object is sized to the page, several are scaled as one to cover it and
 *  centred. What `insert()` does with a Backgrounds item. */
QStringList placeBackground(Doc::Publication *publication, const Design &design);

// --- the user's own ------------------------------------------------------
/** My Designs, read from the session data directory
 *  (`QStandardPaths::AppDataLocation/assets/my-designs.json`). */
QVector<Item> myDesigns();
/** Add @a design to My Designs under @a name and return its key, or empty
 *  having put the reason in @a error. */
QString addToMyDesigns(const QString &name, const Design &design, QString *error = nullptr);
bool removeFromMyDesigns(const QString &key);
/** The design My Designs stores for @a key, or an empty one. */
Design myDesign(const QString &key);
/** Where My Designs is kept. Public so the Options dialog can say. */
QString myDesignsPath();

/** A publication's own designs — the Assets panel's "Add to This
 *  Publication", which keeps a design with the file rather than with the
 *  machine (`.pagc` version 4, docs/FORMATS.md §2.8). Their keys carry a
 *  `pub:` marker so that one call can tell a publication's design from the
 *  machine's with no second category to browse. */
QVector<Item> publicationDesigns(const Doc::Publication *publication);
/** Add @a design to @a publication under @a name. Returns its key. */
QString addToPublication(Doc::Publication *publication, const QString &name,
                         const Design &design);
/** True when @a key names a design kept in the publication rather than in My
 *  Designs. */
bool isPublicationDesign(const QString &key);

} // namespace Asset

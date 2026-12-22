#pragma once

#include "Assets.h"
#include "Design.h"

#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

// Serif asset packs, read off Jan's disk and offered in the Asset Browser —
// JAN-532, under the scope JAN-506 settled on 12 December 2026.
//
// `Asset::Assets.h` says every item in the browser is generated, and that is
// still true of everything this application ships: a library of drawings is
// megabytes of resource for something a function can produce. These are the
// exception the same paragraph already makes for Pictures and My Designs —
// **the user's own**. Jan owns PagePlus X8 and WebPlus X8, the packs are on
// his disk, and an application that would not open his own artwork because it
// did not draw it would be the wrong application.
//
// So the rules are the 698 templates' rules (`asset/PagePlusPack.h`), and for
// the same reason:
//
//   * **Nothing from a pack is in this repository and nothing is built into
//     the binary.** docs/CLEAN-ROOM.md: the artwork is Jan's licensed copy, it
//     lives on his disk, and it is never committed.
//   * A machine without the packs has **no pack items** in the browser — not a
//     grid of cells that cannot be drawn. `available()` is what the Assets
//     panel asks, and `searchPath()` is so it can say where it looked.
//   * Read, never write. The `.ppack` is opened read-only and nothing is
//     written beside it.
//
// The reading is `tools/ppack-read.py`, run as a helper process, which is the
// same arrangement `Doc::PppImport` uses for `.ppp` and for the same reason:
// the SerifXML container reader and the packs' four-language tag lookup
// already exist in `serif-linux` and are tested there (JAN-116, JAN-187).
// Porting them would give this project a second parser to keep correct.
//
// **What the corpus is, measured** (JAN-505, re-measured here by converting
// every asset): 40 packs carrying no `Web*` class — 31 PagePlus `.ppack` and
// nine WebPlus `.wpack` — holding **828 placeable assets**, which come across
// as 18,632 objects. 646 land in Graphics, 93 in Backgrounds and 89 in Picture
// Frames. The 48 `Theme Layouts` `.ppack` and the 111 web `.wpack` are
// excluded by `Class.List` and are WEBcreator's under JAN-249.
namespace Asset {
namespace Packs {

/** One asset in one pack, as the browser needs it before anything is drawn. */
struct Entry
{
    /** The browser's own key, and what a saved publication names:
     *  `graphics/pack:birds:pp-graphics-1`. Begins with the category token,
     *  because `Asset::item()` finds an item by asking its category first. */
    QString key;
    QString name;
    /** The pack's display name in Jan's language — "Birds", "Picture
     *  Frames". The Pack drop-down's value. */
    QString pack;
    Category category = Category::Graphics;
    /** Serif's own tags for this asset, in English: "Bird", "Black",
     *  "Silhouette". The search box reaches these; the name is for reading. */
    QStringList keywords;

    /** The `.ppack` on disk, and the part inside it — what the helper is
     *  given to produce the design. */
    QString packPath;
    QString assetId;
    /** The member holding Serif's own 100×100 thumbnail for this asset. */
    QString previewMember;

    bool isNull() const { return key.isEmpty(); }
};

/** Every directory a pack could be in, expanded — so the Assets panel can say
 *  where it looked rather than only that it found nothing.
 *
 *  `$PAGEDESIGNER_SERIF_PACKS` when it is set, which is then the whole path
 *  and may name more than one directory; otherwise the data directory an
 *  installer copies into, then the two discs in Jan's own archive. */
QStringList searchPath();

/** The directories from `searchPath()` that are there, then the packs and
 *  folders the person added with the Assets panel's **Browse** — unless
 *  `$PAGEDESIGNER_SERIF_PACKS` is set, which is the whole search path and so
 *  says "not those either". A root may be a single `.ppack`/`.wpack`. */
QStringList roots();

/** What Browse has added, as saved: packs and folders, absolute paths, in
 *  the order they were added. Kept in the application's settings, so an added
 *  pack is still in the browser next time. Paths that have since gone are
 *  kept too — a drive that is not mounted today is not a pack forgotten. */
QStringList added();

/** Browse: offer @a path — a `.ppack`, a `.wpack` or a folder of them — in the
 *  browser from now on. True when it is offered, including when it already
 *  was (added before, or under a root the browser already reads). False, with
 *  @a whyNot, for something that is not a pack or a folder. Reading it is
 *  `entries()`'s business and happens on the next call. */
bool add(const QString &path, QString *whyNot = nullptr);

/** True when there is at least one readable pack **and** a helper to read it
 *  with. @a whyNot is filled in with the reason there is not. */
bool available(QString *whyNot = nullptr);

/** `tools/ppack-read.py`, resolved the same way at run time whether the
 *  application was installed or is running out of the build tree. */
QString helperPath();

/** Every asset in every in-scope pack under `roots()`, read once.
 *
 *  One helper process per root, not one per pack: the browser needs the whole
 *  library before it can draw its first cell, and 40 Python start-ups to get
 *  it would be most of a second. Cached against the roots, so a drive being
 *  mounted is noticed on the next call that finds a new one.
 *
 *  **And kept between runs**, in the user's cache directory, against the size
 *  and modification time of every pack under the roots. Reading it is 828 XML
 *  parts parsed in Python — 1.2–2.6 s over Jan's two discs — and it was the
 *  largest single cost of opening a window, which cannot show its Assets
 *  panel without it (JAN-541). A pack added, replaced or removed makes the
 *  kept catalogue stale and it is read again; a cache file that is missing or
 *  unreadable costs only the walk it was saving. */
const QVector<Entry> &entries();

/** The entries in @a category, in pack then catalogue order. */
QVector<Entry> items(Category category);

/** The entry @a key names, or a null one. */
Entry entry(const QString &key);

/** Every pack name that has anything in it, in category order. */
QStringList packs();

/** @a entry's artwork as a design: real objects, in points, with the pack's
 *  own bitmaps carried as `data:` sources for `Asset::place()` to embed.
 *
 *  One helper process per call, so this is what *inserting* costs and not
 *  what browsing costs — `preview()` draws the grid from Serif's own
 *  thumbnails and reads no object trees at all. The last few are kept,
 *  because the browser previews the design a click before it places it. */
Design design(const Entry &entry);

/** @a entry drawn at @a size for its cell in the grid.
 *
 *  Serif's own 100×100 thumbnail, scaled — which is the cheap answer and also
 *  the honest one: it is what the artwork looks like, drawn by the
 *  application that made it. Falls back to rendering the design when the
 *  thumbnail cannot be decoded, which on a machine with no jxrlib is every
 *  one of them (`Pic::JxrDecode::isSupported()`).
 *
 *  **Kept, within a bound.** The panel asks for the same thumbnails over and
 *  over — every keystroke in the search box refills the grid, and so does
 *  every return to a category — so what comes back is held against
 *  `(key, size)` up to a fixed number of bytes, oldest out first. The second
 *  fill of a category costs nothing, and nothing is held that the bound does
 *  not allow (JAN-541). */
QImage preview(const Entry &entry, const QSize &size);

/** Forget the catalogue, the kept designs and the kept previews. For the
 *  tests, and for an archive that has just been plugged in. */
void forget();

} // namespace Packs
} // namespace Asset

#pragma once

#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// Jan's 698 PagePlus X8 Premium templates — parity K's
//
//   "Jan's 698 PagePlus X8 Premium templates offered in the Startup
//    Assistant, with the preview JPEG for each — the catalogue already exists
//    (pageplus-templates.json, JAN-159)"
//
// **Nothing from the pack is in this repository and nothing from it is built
// into the binary**, including the catalogue. docs/CLEAN-ROOM.md is explicit:
// "The 698 templates are Jan's licensed copies and they live on his disk; the
// app reads them from ~/serif-archive (or the copy an installer places). They
// are not committed to a public repository." So the catalogue is read from the
// archive beside the `.ppp` files it describes, and a machine without the
// archive simply has no PagePlus section — not a section full of templates it
// cannot open.
//
// A template in the pack is a real `.ppp`, so picking one *imports* it, which
// is the `.ppp` path `P1` already built (`doc/PppImport.h`): read-only on the
// original, onto a new unsaved publication, never in place.
namespace Asset {
namespace PagePlus {

/** One row of the catalogue. */
struct Entry
{
    /** The catalogue's own key: `Business Packs__Alpine__Alpine_Brochure`. */
    QString key;
    QString name;
    /** The tree's three levels. Serif filed the greeting cards under an
     *  occasion — Holidays ▸ Christmas — and the business packs flat, so a
     *  `group` of "" means the template hangs off its pack. */
    QString family;
    QString pack;
    QString group;
    /** What it is — "Brochure", "Business Card", "Envelope DL" — which is
     *  the pulldown the combined template list files it under, beside the
     *  design templates of the same kind (JAN-1018). The catalogue writes
     *  `Envelope_DL`; the underscore is read as a space. */
    QString kind;
    /** Paths relative to the archive, under `Templates/` and `gallery/`. */
    QString ppp;
    QString preview;
    /** The stock name the catalogue recorded — "A3", "DL". */
    QString paper;
    QSizeF millimetres;
    int spreads = 0;
    int masters = 0;
    int stories = 0;
    /** The scheme names it was drawn in. */
    QStringList schemes;

    bool isNull() const { return key.isEmpty(); }
    /** What to call it inside its own pack: "Alpine — Brochure" is just the
     *  Brochure once you are already in Alpine, but a greeting card's name is
     *  all there is to tell it from the other nine. */
    QString labelInPack() const;
};

/** Where the archive is, or empty when it cannot be found.
 *
 *  Tried in order: `$PAGEDESIGNER_PAGEPLUS_TEMPLATES`, the data directory an
 *  installer copies into, then the two places Jan's own archive lives. A
 *  directory counts only when it holds both `Templates/` and `gallery/`,
 *  which is what the current app checks and what stops a half-restored copy
 *  from looking available.
 *
 *  Not cached: three `isDir()` calls are cheap, and an external drive being
 *  mounted should be noticed. */
QString archive();

/** Every place `archive()` looks, expanded — so the Startup Assistant can say
 *  where it looked rather than only that it found nothing. */
QStringList searchPath();

/** True when there is both a catalogue and the files it describes. */
bool available();

/** The catalogue, read once from the archive. Empty when there is none. */
const QVector<Entry> &entries();
/** The entry @a key names, or a null one. */
Entry entry(const QString &key);

/** The tree: families, the packs in one, and the groups in one. */
QStringList families();
QStringList packs(const QString &family);
QStringList groups(const QString &family, const QString &pack);
/** The entries under @a family ▸ @a pack ▸ @a group, in catalogue order. An
 *  empty @a group means the ones that hang off the pack itself. */
QVector<Entry> entriesIn(const QString &family, const QString &pack, const QString &group);

/** Every entry whose name, pack, family, paper size or page size matches every
 *  word of @a query — what the Startup Assistant's search box reaches. */
QVector<Entry> search(const QString &query);

/** The `.ppp` and its preview JPEG, each empty when the file is not there.
 *  The catalogue describes 698 and Jan's archive holds 698, but it is his
 *  archive: a half-restored copy should grey one template out rather than
 *  break the page it is on. */
QString pppPath(const Entry &entry);
QString previewPath(const Entry &entry);

} // namespace PagePlus
} // namespace Asset

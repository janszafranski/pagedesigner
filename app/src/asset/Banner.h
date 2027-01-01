#pragma once

#include "Design.h"

#include <QColor>
#include <QImage>
#include <QString>
#include <QVector>

// The suite's own "just a…" banners as something to put on a page (JAN-1154):
// Insert ▸ Banner… and the Gallery's Banners.
//
// A banner is the house style of `just-a-collection-of-apps/tools/make-banner.py`
// — a four-corner gradient, "just a…" small and italic above, and the name
// below in two weights — built out of ordinary objects rather than pasted in as
// a picture: a rectangle with a four-colour fill, an artistic text for the
// tagline, and one artistic text for the name whose head and tail are two runs.
// So every word can be retyped, the colours are the fill's, and it saves, opens
// and exports as the objects it is. Grouped, named for what it says, and kept
// in proportion when it is resized.
//
// The colours and words are the installed banners' own, measured off
// `~/.local/share/<app>/banner.png`, not only `make-banner.py`'s palettes:
// the PAGE, WEB and MOVIE banners use colours that script does not have.
namespace Asset {

struct Banner
{
    QString tagline = QStringLiteral("just a…");
    /** The first part of the name, e.g. CREATOR. */
    QString head;
    /** The rest of it, e.g. suite. */
    QString tail;
    /** The four corners of the gradient. */
    QColor topLeft, topRight, bottomRight, bottomLeft;
    QColor taglineColour, headColour = Qt::white, tailColour;
    /** The head is bold on most banners; PAGEdesigner's and PAINTcanvas's are
     *  set regular. */
    bool headBold = true;

    /** "CREATORsuite". */
    QString name() const { return head + tail; }
};

struct BannerPreset
{
    QString key;
    Banner banner;
};

/** The suite's banners, CREATORsuite first. */
const QVector<BannerPreset> &bannerPresets();
/** The preset with @a key, or CREATORsuite's when there is none. */
Banner bannerPreset(const QString &key);

/** The banner's size on the page when it is inserted, in points: the 1200 ×
 *  320 banner at 0.3pt a pixel, five inches wide. */
QSizeF bannerSize();

/** @a banner as objects to place — a group called "Banner — <name>". */
Design bannerDesign(const Banner &banner);

/** @a banner as a flat picture, @a size pixels — 1200 × 320, the banners'
 *  own size, unless asked otherwise. Drawn by the page renderer from the
 *  same objects, so the picture is what the editable one looks like. */
QImage bannerImage(const Banner &banner, const QSize &size = QSize(1200, 320));

/** Put @a banner on @a publication's current page with its top-left corner at
 *  @a at, as editable objects. Returns the new object ids. */
QStringList insertBanner(Doc::Publication *publication, const Banner &banner,
                         const QPointF &at);
/** Put @a banner on the page as one picture, embedded. Returns its id. */
QString insertBannerPicture(Doc::Publication *publication, const Banner &banner,
                            const QPointF &at);

} // namespace Asset

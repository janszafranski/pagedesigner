#pragma once

#include "../colour/Scheme.h"
#include "../doc/Publication.h"

#include <QHash>
#include <QImage>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

// The one thing an asset, a gallery item, a design template and a theme layout
// all are.
//
// Section K of docs/FEATURE-PARITY.md asks for four browsers — the Asset
// Browser, the Gallery, the design templates and the theme layouts — and the
// temptation is four little object models and four little renderers. They are
// the same thing at four sizes: a handful of objects in a box, which is either
// dropped onto the page the user is on or made into a publication of its own.
// So there is one `Design`, one `place()` that puts it on a page and one
// `preview()` that draws it, and the four browsers differ only in which
// designs they offer.
//
// `preview()` draws through `Render::thumbnail()` on a scratch publication
// rather than painting the objects itself. That is deliberate: a thumbnail
// with its own drawing code is a second renderer to keep in step with the
// first, and the whole point of a preview is that it is what you will get.
namespace Asset {

/** A design: objects in a box, with the words the text objects hold.
 *
 *  Object boxes are in points relative to the design's own top-left corner,
 *  so a design can be placed anywhere and scaled to any size. Colours are
 *  `Ink::Colour::schemeSlot()` wherever the design means "the accent" rather
 *  than one particular ink — which is what makes a theme layout a scheme
 *  swap and not a re-drawing (`X9` p. 97).
 */
/** The words a text object in a design holds, and how they are set.
 *
 *  A story's formatting lives in the story and not on the frame, so a design
 *  cannot say "44pt bold centred" by filling in `PageObject::style`: it has to
 *  hand the formats over at the moment the story is made. Paragraphs are
 *  separated by `\n`. */
struct Words
{
    QString text;
    Text::CharFormat character;
    Text::ParaFormat paragraph;
    /** Formatting over parts of a one-line `text`, on top of `character` —
     *  a banner's bold head word and light tail word in one object, so that
     *  retyping the head keeps the tail right after it (JAN-1154). Lengths
     *  are in characters and should add up to the text's. Empty is one run
     *  of `character` over everything. */
    QVector<Text::Run> runs;
};

struct Design
{
    QSizeF box;
    QVector<Doc::PageObject> objects;
    /** The words object @a i holds, keyed by its index in `objects`. Kept
     *  beside the objects rather than in `PageObject::text` because a text
     *  frame's words belong to a story and a story belongs to a publication,
     *  so they can only become real once there is one to put them in. */
    QHash<int, Words> text;
    /** What the group it is placed as is called, when it is grouped — empty
     *  is the ordinary "Group". */
    QString groupName;
    /** Whether that group keeps its proportions when it is resized, as a
     *  banner must or its words come away from its background (JAN-1154). */
    bool keepProportions = false;

    bool isEmpty() const { return objects.isEmpty(); }

    /** Add @a object, with @a words when it is a text object, and return its
     *  index. The one way designs are built, so a design cannot end up with
     *  words whose index is one past the object they belong to. */
    int add(const Doc::PageObject &object, const Words &words = {});
};

/** Put @a design on @a publication's current page with its top-left corner at
 *  @a at, scaled so its box becomes @a size (an invalid or empty @a size keeps
 *  the design's own). Returns the new object ids in paint order.
 *
 *  Every text object gets a story of its own, so the words are editable and
 *  reflow the moment they are on the page. Groups the design's objects into
 *  one group when there is more than one, which is what dropping a logo onto
 *  a page has to mean: it moves as one thing until it is ungrouped.
 */
QStringList place(Doc::Publication *publication, const Design &design, const QPointF &at,
                  const QSizeF &size = {}, bool group = true);

/** A one-page publication of @a design at @a setup — what starting a
 *  publication from a template does. The design is scaled to the page's
 *  margins when it does not already fit, and the caller owns the result. */
Doc::Publication *publicationFrom(const Design &design, const Doc::PageSetup &setup,
                                  QObject *parent = nullptr);

/** @a design drawn to fit @a size. With @a paper, on a white page with a thin
 *  edge — which is what a template thumbnail is; without, on nothing, which is
 *  what an asset swatch is.
 *
 *  @a scheme is what the design's scheme *numbers* mean. It matters: every
 *  colour in a design is a number rather than an ink, so that a theme change
 *  reaches it — and a number drawn without a scheme to resolve it is nothing
 *  at all. An empty @a scheme takes the first preset, which is the right
 *  default for a browser swatch and wrong for a template whose own colours are
 *  the point, so a template passes its own. */
QImage preview(const Design &design, const QSize &size, bool paper = true,
               const Ink::Scheme &scheme = {});

/** @a design as JSON, and back — what My Designs and a publication's own
 *  designs are stored as. The objects' own `toJson()` does the work; this adds
 *  the box and the words. */
QJsonObject toJson(const Design &design);
Design fromJson(const QJsonObject &o);

/** The objects of @a publication's page @a pageIndex as a design, with their
 *  words — "Add to My Designs" on a selection, and Save as Template on a page.
 *  An empty @a ids takes the whole page. */
Design fromPage(const Doc::Publication *publication, int pageIndex,
                const QStringList &ids = {});

} // namespace Asset

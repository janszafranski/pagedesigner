#pragma once

#include "../colour/Pipeline.h"
#include "../doc/Publication.h"

#include <QFont>
#include <QImage>
#include <QPointF>
#include <QSet>

#include <functional>
#include <QSize>

class QPainter;

// Drawing a page's objects, in one place.
//
// The canvas draws a page at a zoom, the Pages panel draws the same page into
// a 64px thumbnail, and booklet view draws it into a slot on a sheet. All
// three are the same operation at a different scale and offset, so it lives
// here rather than inside the canvas: a thumbnail that was its own drawing
// code would be a second renderer to keep in step with the first, and it
// would drift.
namespace Render {

/** Tagged PDF's hooks (JAN-1087). The renderer says where each object and
 *  each line of text begins and ends, in paint order, and the PDF writer
 *  turns that into marked content. Nothing else sets one; the canvas and the
 *  thumbnails leave it null and pay one pointer test per object. */
class Tagger
{
public:
    virtual ~Tagger() = default;
    /** @a fromMaster: the object shows through from the page's master. */
    virtual void beginObject(const Doc::PageObject &object, bool fromMaster) = 0;
    virtual void endObject(const Doc::PageObject &object) = 0;
    /** One line of @a frame's own story — not a footnote's. */
    virtual void beginLine(const Doc::PageObject &frame, const Text::Line &line) = 0;
    virtual void endLine(const Doc::PageObject &frame) = 0;
};

/** Where and how big. A page point maps to `origin + point * scale` in the
 *  painter's own coordinates. */
struct Options
{
    double scale = 1.0;
    QPointF origin;
    /** Draw the dotted edge of a text frame and the like — screen furniture
     *  that is never ink. Off for a thumbnail and for print. */
    bool frameEdges = true;
    /** Wash the objects in `--master-tint`: they belong to the master, not to
     *  the page, and they are not selectable from it (UI spec §13.4). */
    bool masterTint = false;
    /** Which page's numbers a field object shows. Negative means a master is
     *  being drawn, where a page-number field shows its `#` placeholder. */
    int pageIndex = 0;
    /** Draw the master objects that show through the page. Off is View ▸
     *  Master Page Objects switched off. */
    bool showMaster = true;
    /** Objects not to draw — the one the text editor is drawing itself. */
    QSet<QString> skip;
    /** Draw paragraph marks, spaces and tabs (View ▸ Formatting Marks). Screen
     *  furniture, so off for a thumbnail and for print. */
    bool formattingMarks = false;
    /** Draw the overflow indicator and the arrows between linked frames
     *  (View ▸ Text Flow Indicators). Screen furniture too. */
    bool flowIndicators = true;
    /** Mark misspelled words with a wavy underline — spell-as-you-type. The
     *  caller passes the ranges it has already checked, so that drawing a
     *  page never runs a spell check. Keyed by story id. */
    const QHash<QString, QVector<QPair<int, int>>> *misspellings = nullptr;
    /** The publication's palette, scheme and colour management — what turns
     *  the document's colours into screen colours. paintPage() and
     *  paintObject() fill it in from the publication they are given; a caller
     *  that draws a line by itself (the canvas, while a frame is being edited)
     *  sets it, and an empty one draws unmanaged RGB, which is right for
     *  furniture. */
    Ink::Context ink;
    /** PDF pass-through's hook (parity C). Called for every object of type
     *  `Pdf` *at the point in paint order where it would be drawn*; a handler
     *  that returns true has drawn it itself and the renderer draws nothing.
     *  The PDF writer sets this and writes a Form XObject; the canvas leaves
     *  it unset and a placed PDF is rendered, which is what a screen wants
     *  anyway.
     *
     *  The handler is given the painter — whose world transform already
     *  carries the sheet's imposition and the object's own rotation and flips
     *  — and @a box, the object's rectangle in the painter's coordinates. */
    std::function<bool(QPainter &, const Doc::PageObject &, const QRectF &box)> passThrough;
    /** Tagged PDF's hooks, or null. */
    Tagger *tagger = nullptr;

    QPointF map(const QPointF &pagePoint) const;
    QRectF map(const QRectF &pageRect) const;
};

/** The font @a o's text is set in, at @a scale. The object's own TextStyle,
 *  which is what a field object's string is set in; story text is set in the
 *  formats the story carries and goes through the layout instead. */
QFont fontFor(const Doc::PageObject &o, double scale);
/** The rectangle text sits in inside @a o, after its inset. */
QRectF textRect(const Doc::PageObject &o);

/** One laid-out line, drawn. Public because the canvas draws the line the
 *  caret is on itself while a frame is being edited. */
void paintLine(QPainter &p, const Text::Line &line, const Options &options);

/** The story @a frame shows, as the flow put it in this frame. Does nothing
 *  for a frame with no story — a field object, or one from a file written
 *  before stories existed. */
void paintStory(QPainter &p, const Doc::Publication *publication, const Doc::PageObject &frame,
                const Options &options);

/** Artistic text set along its path (`X5` p. 114). */
void paintPathText(QPainter &p, const Doc::Publication *publication,
                   const Doc::PageObject &object, const Options &options);

/** A table, or a calendar — which is a table (`X9` p. 74), so there is one
 *  painter for both and no calendar painter at all. Defined in
 *  RenderContent.cpp with the rest of section F's drawing. */
void paintTable(QPainter &p, const Doc::Publication *publication, const Doc::PageObject &o,
                const Options &options);
/** A chart. The geometry comes from `Content::layout()`; this fills it. */
void paintChart(QPainter &p, const Doc::Publication *publication, const Doc::PageObject &o,
                const Options &options);
/** A connector, along the route `Publication::syncConnectors()` worked out. */
void paintConnector(QPainter &p, const Doc::Publication *publication,
                    const Doc::PageObject &o, const Options &options);

/** One object. */
void paintObject(QPainter &p, const Doc::Publication *publication, const Doc::PageObject &o,
                 const Options &options);

/** Page @a pageIndex's own objects, in layer order, and the master objects
 *  that show through beneath them. */
void paintPage(QPainter &p, const Doc::Publication *publication, int pageIndex,
               const Options &options);

/** A master's own objects, as the canvas draws them while the master is being
 *  edited: no tint, and no page to take a page number from. */
void paintMasterObjects(QPainter &p, const Doc::Publication *publication,
                        const QString &masterId, const Options &options);

/** Page @a pageIndex drawn to fit @a size, paper and all — the Pages panel's
 *  thumbnail. */
QImage thumbnail(const Doc::Publication *publication, int pageIndex, const QSize &size);

/** Page @a pageIndex as the audience sees it in View ▸ Present (JAN-1089):
 *  the largest image of the page that fits @a size, in the page's own
 *  proportions, with nothing that is only on the screen — no frame edges, no
 *  overflow marks, no border round the paper. */
QImage slide(const Doc::Publication *publication, int pageIndex, const QSize &size);

/** Master @a masterId drawn to fit @a size. */
QImage masterThumbnail(const Doc::Publication *publication, const QString &masterId,
                       const QSize &size);

} // namespace Render

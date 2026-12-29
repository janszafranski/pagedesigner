#pragma once

#include "../colour/Pipeline.h"
#include "Pdf.h"

#include <QColor>
#include <QHash>
#include <QPaintDevice>
#include <QPaintEngine>
#include <QPainterPath>
#include <QSizeF>
#include <QTransform>

#include <memory>

// Drawing a page into a PDF.
//
// This is a `QPaintEngine`, which is the decision the whole file turns on: it
// means `Render::paintPage()` — the one renderer, the one the canvas uses —
// writes the PDF. Nothing here knows what a text frame or a table is, nothing
// draws a second version of anything, and a page in the PDF cannot differ from
// the page on screen by having been drawn by different code.
//
// What it writes, and why each of these is a decision rather than an accident:
//
//  - **DeviceCMYK from the author's own ink values.** The ink context carries
//    `preserveCmyk`, so a colour arrives as a `QColor` with four ink channels
//    and is written as `c m y k k`. There is no round trip through RGB.
//  - **Spot inks as `/Separation` colour spaces**, read back out of the
//    `Ink::SpotRegistry` the context carries. That is the only way the fifth
//    plate survives into the file.
//  - **Axial and radial shadings** for linear and radial gradients, so a
//    gradient stays vector. The exotic fills — conical, plasma, three- and
//    four-colour, and bitmap — are not declared as features, so QPainter
//    rasterises each one at the device resolution and hands it over as an
//    image. That is honest: those fills *are* per-pixel constructions, and a
//    rasterised one at 600 dpi is what a press would make of it anyway.
//  - **Text as outlines.** `QPaintEngine::drawTextItem()`'s own default turns
//    glyphs into paths and that is what is used. Glyph-level text would need
//    the glyph indices Qt only exposes through private API, so the honest
//    choice is the one every DTP application offers as "text as curves": the
//    marks on the page are exactly right, the PDF/X font clause is satisfied
//    because there are no fonts to embed, and the text is not searchable.
//    The Publish PDF dialog says so rather than leaving it to be discovered.
namespace Out {

/** What ink the file is written in. */
enum class ColourModel {
    /** DeviceCMYK, from the authored channels. A press job. */
    Cmyk,
    /** DeviceRGB. A screen job, and the only model an RGB publication should
     *  be written in. */
    Rgb,
    /** DeviceGray. One plate. */
    Grey,
};

/** One page's geometry. All in points, y down from the top-left, which is the
 *  application's own convention — `PdfBuilder` flips it. */
struct PageGeometry
{
    /** The paper: `/MediaBox`. */
    QSizeF size;
    /** Where the finished piece is cut: `/TrimBox`. Empty means the whole
     *  media, which is right for a page with no bleed and no marks. */
    QRectF trim;
    /** How far the ink runs past the trim: `/BleedBox`. Empty means the
     *  trim. */
    QRectF bleed;
};

/** A PDF being written, page by page.
 *
 *  The caller drives it:
 *
 *      PdfBuilder builder(&file);
 *      builder.setColourModel(ColourModel::Cmyk);
 *      builder.setInk(context);
 *      QPainter *p = builder.beginPage(geometry);
 *      Render::paintPage(*p, publication, 0, options);
 *      builder.endPage();
 *      builder.finish(catalogueExtras);
 *
 *  The painter it hands back is in **points**, so a caller works in the
 *  publication's own units and never in device pixels. */
class PdfBuilder
{
public:
    explicit PdfBuilder(QIODevice *device);
    ~PdfBuilder();

    PdfBuilder(const PdfBuilder &) = delete;
    PdfBuilder &operator=(const PdfBuilder &) = delete;

    // --- settings, before the first page ---------------------------------
    void setColourModel(ColourModel model);
    ColourModel colourModel() const;
    /** The ink context every colour goes through. `preserveCmyk` and `spots`
     *  are set from the colour model, so a caller passes the publication's own
     *  context and does not have to know. */
    void setInk(const Ink::Context &context);
    /** The context to draw with: the one given to setInk(), with the spot
     *  registry and the colour model's `preserveCmyk` already on it.
     *
     *  A caller **must** use this rather than the publication's own context
     *  for `Render::Options::ink`. The registry is what carries a spot ink's
     *  name from the pipeline to the engine, and a page drawn with a context
     *  that has no registry on it is a page whose spot inks have been
     *  flattened into process colour before the writer ever sees them. */
    const Ink::Context &ink() const;
    /** The resolution the rasterised fallbacks — bitmap fills, filter
     *  effects, conical gradients — are made at. 300 dpi by default. */
    void setResolution(int dpi);
    int resolution() const;
    /** The PDF version in the header. */
    void setVersion(const QString &version);
    /** Downsample placed pictures to this many dots per inch at their placed
     *  size, or 0 to leave them alone. What the Publish PDF dialog's image
     *  settings are for. */
    void setImageDownsampling(int dpi);
    /** Write placed photographs as JPEG at this quality rather than as
     *  lossless Flate, or 0 for lossless. */
    void setJpegQuality(int quality);

    // --- pages ------------------------------------------------------------
    /** Start a page and return the painter to draw it with, in points. The
     *  builder owns the painter; it is valid until endPage(). */
    QPainter *beginPage(const PageGeometry &geometry);
    void endPage();

    /** Put a **Form XObject** on the page being drawn, under @a transform.
     *
     *  This is PDF pass-through's one hook into the drawing (parity C): a
     *  placed PDF is written as the vector form it is rather than rasterised.
     *  @a transform maps the form's own coordinate space — points, y **up**
     *  from the bottom left of its `/BBox`, which is PDF's own convention —
     *  into the page's **device** space, which is what
     *  `QPainter::worldTransform()` maps into. A caller composes its own
     *  mapping with the painter's world transform and hands the result in,
     *  which is how the sheet's imposition and the object's own rotation come
     *  along without this method knowing about either.
     *
     *  Called from inside the drawing, between two of the renderer's
     *  primitives, so the form lands in **paint order**: a placed PDF with a
     *  caption over it comes out with the caption over it. That is the whole
     *  reason this is a method on the builder rather than something the
     *  caller does after endPage(). */
    void drawForm(Pdf::Ref form, const QTransform &transform);
    int pageCount() const;
    /** The object reference of page @a index, for a bookmark or a link to
     *  name. Valid after the page has been ended. */
    Pdf::Ref pageRef(int index) const;

    // --- tagged PDF (JAN-1087) ---------------------------------------------
    /** Write a tagged PDF: a structure tree, marked content, `/MarkInfo`.
     *
     *  Once on, **everything painted is marked**: a primitive drawn while no
     *  tagged sequence is open goes into an `/Artifact` sequence the builder
     *  opens for it, so a frame's fill, a crop mark or a page background can
     *  never be untagged real content. That is PDF/UA's first rule, and it is
     *  kept here rather than by every caller remembering it. Before the first
     *  page. */
    void setTagged(bool on);
    bool isTagged() const;
    /** Add a structure element — "P", "H1", "Figure", "Link" — under
     *  @a parent (another element's index, or −1 for the top of the tree),
     *  and return its index. Elements are read in the order they are added,
     *  so a caller adds them in reading order; content is attached in paint
     *  order, which need not be the same. */
    int addElement(const QString &type, int parent = -1, const QString &alt = {},
                   const QString &actualText = {}, const QString &lang = {});
    /** Open a marked-content sequence on the page being drawn that belongs to
     *  @a element. Anything open is closed first. */
    void beginElementContent(int element);
    /** Open an `/Artifact` sequence: page furniture and decoration. */
    void beginArtifact();
    /** Close whatever beginElementContent() or beginArtifact() opened. */
    void endMarkedContent();
    /** An annotation belonging to @a element, on page @a pageIndex: returns
     *  the `/StructParent` key the annotation's dictionary must carry. Call
     *  after the last page; then name the annotation with setAnnotation(). */
    int annotationKey(int element, int pageIndex);
    void setAnnotation(int key, Pdf::Ref annotation);

    // --- the file ---------------------------------------------------------
    /** Write the page tree, the catalogue and the trailer.
     *
     *  @a catalogue is merged into the catalogue dictionary — this is where
     *  `/OutputIntents`, `/Metadata`, `/Outlines`, `/AcroForm` and
     *  `/PageMode` go, all of which belong to the profile rather than to the
     *  drawing and all of which are PdfExport's business.
     *  @a info is the document information dictionary's entries.
     *  @a perPage, when it has an entry for a page index, is merged into that
     *  page's dictionary — the slideshow's `/Trans` and `/Dur`, and a page's
     *  form-field annotations. */
    bool finish(const QList<QPair<QString, Pdf::Value>> &catalogue,
                const QList<QPair<QString, Pdf::Value>> &info,
                const QHash<int, QList<QPair<QString, Pdf::Value>>> &perPage = {});

    QString error() const;
    /** The writer, for a profile that has to add objects of its own before
     *  finish() — an ICC stream, an XMP packet, an outline tree. */
    Pdf::Writer *writer();
    /** Which spot inks were actually used on the pages written so far, in the
     *  order they first appeared. What the dialog reports and what the
     *  separation list is built from. */
    QStringList spotInksUsed() const;
    /** True when any page put down transparency — a constant opacity below 1,
     *  an alpha channel or a blend mode. PDF/X-1a cannot carry it, so the
     *  profile checks this and says so rather than writing a file that claims
     *  a conformance it does not have. */
    bool usedTransparency() const;

    /** The builder's state. Public only because the paint engine in
     *  PdfDevice.cpp is a separate class that writes into it, and a friend
     *  declaration for a class this header must not name would be worse. */
    struct Private;

private:
    /** The structure tree, written by finish() when tagging is on. */
    Pdf::Ref writeStructure();

    std::unique_ptr<Private> d;
};

} // namespace Out

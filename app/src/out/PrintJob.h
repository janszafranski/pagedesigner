#pragma once

#include "../doc/Imposition.h"
#include "../doc/Publication.h"

#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>

namespace Render {
class Tagger;
}

class QPainter;

// What a print run is, and the sheets it produces (parity J, "Printing" and
// "Interactive Print/PDF Preview"; `X5` pp. 247-252, `X9` p. 115).
//
// The Print dialog, the Print/PDF Preview and the PDF writer all need the same
// answer to the same question: *which sheets of paper does this job make, what
// goes on each one, and where*. So the answer is computed once, here, and all
// three read it. The preview is then not a simulation of printing — it is the
// print job, drawn to the screen instead of to a printer, which is the only
// way a preview can be trusted.
//
// Nothing in this file draws. `Sheets` is data. `paintSheet()` is the one
// function that puts ink down and it does it through `Render::paintPage()`,
// the renderer the canvas uses, so a printed page cannot differ from the page
// on screen by having its own drawing code.
namespace Out {

/** Which pages are printed. */
enum class PageRange {
    All,
    /** The page on screen; the spread, when facing pages are on. */
    Current,
    /** The pages holding the selected objects. */
    Selection,
    /** What `pageList` names. */
    Custom,
};

QString pageRangeToken(PageRange range);
PageRange pageRangeFromToken(const QString &token, bool *ok = nullptr);

/** Composite, or one sheet per plate. */
enum class ColourOutput {
    /** Every ink on one sheet, in colour — a proof, and what a desktop
     *  printer wants. */
    Composite,
    /** Every ink on one sheet, as grey. */
    CompositeGrey,
    /** One sheet per plate, each as coverage in grey — what a press wants and
     *  what an imagesetter images. */
    Separations,
    /** One sheet per plate, each in its own ink — the preview's coloured
     *  separations, which is a way of looking at a job and not a way of
     *  printing one. */
    SeparationsInInk,
};

QString colourOutputToken(ColourOutput output);
ColourOutput colourOutputFromToken(const QString &token, bool *ok = nullptr);
QString colourOutputName(ColourOutput output);
/** True for the two that put one plate on each sheet. */
bool isSeparated(ColourOutput output);

/** The printer's marks (`X5` p. 250, and §14.27's Page Marks toolbar).
 *
 *  Every one of them is outside the trim, which is why a job with marks needs
 *  paper bigger than the page — `Job::sheetSize()` adds the room for them. */
struct Marks
{
    /** The short rules at the corners showing where to cut. */
    bool crop = false;
    /** Registration targets, printed in registration colour so that every
     *  plate carries them and the press can line them up. */
    bool registration = false;
    /** A step wedge per plate, for measuring density. */
    bool colourBars = false;
    /** The publication's name, the page, the date and the plate, set small
     *  along the foot. */
    bool pageInformation = false;
    /** Short rules showing where the bleed ends, inside the crop marks. */
    bool bleedMarks = false;

    /** How long a crop mark is, in points. */
    double length = 18;
    /** The gap between the trim and where a mark starts — so a mark never
     *  prints on the piece itself. */
    double offset = 6;
    /** How wide the rules are drawn. */
    double weight = 0.5;

    bool any() const
    {
        return crop || registration || colourBars || pageInformation || bleedMarks;
    }
    /** How much paper the marks need past the trim, on every side. */
    double room() const;

    static Marks pressDefaults();
};

/** A print job: everything the Print dialog holds, and nothing a printer
 *  driver holds. */
struct Job
{
    /** The printer's name as Qt knows it, or empty for the default. Empty also
     *  means "there is no printer" on a machine with none, which the dialog
     *  says rather than hiding. */
    QString printerName;

    PageRange range = PageRange::All;
    /** "1-4, 7, 11-" — read by parsePageList(). */
    QString pageList;
    /** Print only the left- or only the right-hand pages, for a duplex run
     *  done in two passes. */
    bool oddPagesOnly = false;
    bool evenPagesOnly = false;
    bool reverseOrder = false;

    int copies = 1;
    bool collate = true;

    /** 1.0 is 100%. Ignored when `fitToSheet` is on. */
    double scale = 1.0;
    /** Scale each sheet so the whole page lands on the paper, marks and all —
     *  what a tabloid job printed on A4 needs. */
    bool fitToSheet = false;
    /** Print only the selected objects, on a sheet the size of the page. */
    bool selectionOnly = false;

    /** The imposition. `Mode::None` prints the publication's own imposition —
     *  which for a booklet publication is the booklet. Set it to something
     *  else and the Imposition toolbar is overriding the page setup, which
     *  `X5` p. 249 is explicit is allowed. */
    Doc::Impose::Setup imposition;
    /** Use `imposition` rather than the publication's own setup. */
    bool overrideImposition = false;

    ColourOutput colour = ColourOutput::Composite;
    /** Which plates to print. Empty means every plate the publication uses. */
    QStringList plates;
    /** Convert spot inks to process rather than giving each a plate. */
    bool spotsToProcess = false;
    /** Black that overprints instead of knocking out (parity J). */
    bool overprintBlack = false;
    /** Invert the sheet — what film for a positive-working plate needs. */
    bool negative = false;
    /** Flip the sheet left to right, for emulsion-down film. */
    bool mirror = false;

    /** Print the bleed area as well as the page. Off trims at the page edge,
     *  which is what a desktop printer wants. */
    bool printBleed = false;
    Marks marks;

    /** The paper, in points. An empty size means "ask the printer", and the
     *  dialog fills it in from the selected one. */
    QSizeF paperSize;
    /** How much of the paper the printer cannot reach, per side. Sheets are
     *  centred inside what is left. */
    double paperMarginX = 0;
    double paperMarginY = 0;

    /** Which merge record to print, or −1 for all of them, or −2 for none —
     *  the preview's record stepping (§14.27's merge toolbar). */
    int mergeRecord = -1;

    /** The sheet one page needs: the page, plus bleed if it is printed, plus
     *  room for the marks. */
    QSizeF sheetSize(const Doc::Publication *publication) const;
    /** The imposition this job runs: its own when it overrides, otherwise the
     *  publication's. */
    Doc::Impose::Setup impositionFor(const Doc::Publication *publication) const;
    /** The ink context a sheet of this job is drawn with — the publication's,
     *  plus the plate and the overprint setting. */
    Ink::Context inkContext(const Doc::Publication *publication, const QString &plate) const;

    static Job composite();
    /** Separations, press marks, bleed printed, spots on their own plates. */
    static Job pressSeparations();
};

/** "1-4, 7, 11-" against a page count, as zero-based indices, in the order
 *  given and without duplicates. A range with no end runs to the last page.
 *  @a ok is false when the text holds something that is not a page. */
QVector<int> parsePageList(const QString &text, int pageCount, bool *ok = nullptr);
/** The inverse, collapsing runs: {0,1,2,6} becomes "1-3, 7". */
QString formatPageList(const QVector<int> &pages);

/** One sheet of paper the job produces. */
struct Sheet
{
    /** The pages on it and where, from `Doc::Impose`. The rectangles are in
     *  points, in the imposed sheet's own coordinates. */
    Doc::Impose::Sheet layout;
    /** The plate, or empty for a composite sheet. */
    QString plate;
    /** Which merge record, or −1 for none. */
    int record = -1;
    /** Which physical sheet of paper, and which side of it. Copied up from
     *  the imposition so that a caller does not have to reach into it. */
    int paper = 0;
    bool front = true;

    /** The paper this sheet is printed on, marks and all. */
    QSizeF paperSize;
    /** Where the imposed sheet sits on that paper: centred, with room for the
     *  marks. */
    QRectF sheetRect;

    /** What the page-information mark says, and what the preview's caption
     *  shows. */
    QString label;
};

/** Every sheet the job produces, in the order they come off the printer.
 *
 *  @a selection is the ids of the selected objects, for `PageRange::Selection`
 *  and for `selectionOnly`. */
QVector<Sheet> sheets(const Doc::Publication *publication, const Job &job,
                      const QStringList &selection = {});

/** The publication this job actually prints.
 *
 *  A publication with merge data attached prints the *merge*, not the
 *  template: one copy of the pages per record, with every field replaced. So
 *  the merge happens once, before the sheets are worked out, and everything
 *  downstream — the sheet list, the imposition, the preview, the PDF writer —
 *  sees an ordinary publication with more pages in it. That is why nothing
 *  else in this file knows what a merge record is.
 *
 *  Returns @a publication itself when there is nothing to merge, and otherwise
 *  a new publication which @a owner takes. `Job::mergeRecord` of −1 merges
 *  every selected record, −2 suppresses the merge, and anything else merges
 *  that one record — which is what the preview's record stepping asks for. */
const Doc::Publication *printable(const Doc::Publication *publication, const Job &job,
                                  std::unique_ptr<Doc::Publication> *owner,
                                  QString *error = nullptr);

/** How many merge records this job could step through — the preview's record
 *  control. Zero when there is no merge data. */
int mergeRecordCount(const Doc::Publication *publication);

/** Why this job's imposition cannot be done, or empty when it can.
 *
 *  `sheets()` returns nothing for an imposition that will not work — three
 *  cards across a sheet two of them fit on — and nothing is also what an empty
 *  page range returns. Which of the two it was matters to whoever is looking at
 *  the dialog, so the reason is available separately rather than printed as
 *  silence. */
QString impositionError(const Doc::Publication *publication, const Job &job);

/** How many sheets of paper, counting a front and its back as one. */
int paperCount(const QVector<Sheet> &sheets);

/** Paint @a sheet onto @a painter, which is expected to be in points with the
 *  paper's top left at the origin — a `QPrinter` painter after
 *  `setResolution`, or a screen painter under a scale.
 *
 *  @a selection restricts drawing to those objects (`Job::selectionOnly`).
 *  @a ink, when given, replaces the context the job would build for itself.
 *  The PDF writer passes its own, because that is the one carrying the spot
 *  registry: a page drawn with the job's plain context is a page whose spot
 *  inks have already been flattened.
 *
 *  @a passThrough is PDF pass-through's hook: `Render::Options::passThrough`,
 *  threaded through because only the PDF writer sets one and only the
 *  renderer can call it at the right point in paint order. Returns false when
 *  there is nothing on the sheet to draw.
 *
 *  @a tagger is tagged PDF's (JAN-1087), threaded through the same way. */
using PassThroughHook =
    std::function<bool(QPainter &, const Doc::PageObject &, const QRectF &)>;
bool paintSheet(QPainter &painter, const Doc::Publication *publication, const Job &job,
                const Sheet &sheet, const QStringList &selection = {},
                const Ink::Context *ink = nullptr,
                const PassThroughHook &passThrough = {},
                Render::Tagger *tagger = nullptr);

/** The marks for one sheet, drawn. Separate from paintSheet() because the
 *  preview draws them over a cached page image, and because a mark is not a
 *  page object and must never go through the object renderer. */
void paintMarks(QPainter &painter, const Doc::Publication *publication, const Job &job,
                const Sheet &sheet, const Ink::Context *ink = nullptr);

} // namespace Out

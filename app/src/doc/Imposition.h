#pragma once

#include <QPair>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QString>
#include <QVector>

// Auto-imposition: which page of the publication goes where on the printed
// sheet (parity C, "Auto-imposition setups", and parity D's booklet view).
//
// PagePlus asks the question twice — once at page setup, where choosing
// "Greetings card, half fold" decides the page size *and* the imposition, and
// again at print time, where the Imposition toolbar can impose a publication
// that was set up as plain pages (`X5` p. 33 and p. 249). Both ask the same
// thing of this module: given a publication of N pages and an imposition
// setup, produce the sheets, and on each sheet the rectangle each page is
// printed into and how it is turned.
//
// Everything here is in points and nothing here knows about Publication, so
// the page-order arithmetic — the part that is actually easy to get wrong — is
// testable on its own. tst_imposition does exactly that.
namespace Doc {
namespace Impose {

/** The five publication kinds the page-setup dialog offers (`X5` p. 33). */
enum class Kind {
    Regular,  //!< ordinary pages, one per sheet
    Booklet,  //!< folded and stitched; the imposition does the page order
    Small,    //!< business cards, labels, tags — ganged up on a sheet
    Large,    //!< banners and posters — one page tiled over several sheets
    Folded,   //!< greetings cards and folded leaflets — panels on a sheet
};

QString kindToken(Kind kind);
Kind kindFromToken(const QString &token, bool *ok = nullptr);
QString kindName(Kind kind);

/** How the pages are laid onto the sheet. These are the modes X9's Imposition
 *  toolbar offers (`X5` p. 249), which is also the full set page setup needs. */
enum class Mode {
    None,            //!< one page per sheet, as set up
    SideFoldBooklet, //!< one saddle-stitched signature: 32, 1 | 2, 31 | …
    SideFoldBook,    //!< four-page signatures, each sheet folded on its own
    TopFoldBooklet,  //!< as the side fold, folded across the short edge
    TopFoldBook,
    NUp,             //!< a grid of *different* pages per sheet
    StepRepeat,      //!< a grid of *the same* page per sheet
    Tiled,           //!< one page spread over several sheets, with an overlap
    Folded,          //!< panels of one folded sheet: half, tri, Z, gate
};

QString modeToken(Mode mode);
Mode modeFromToken(const QString &token, bool *ok = nullptr);
QString modeName(Mode mode);

/** Everything the imposition needs that is not the page count. */
struct Setup
{
    Kind kind = Kind::Regular;
    Mode mode = Mode::None;

    /** The publication's own page — one panel of the finished thing. */
    QSizeF pageSize;
    /** The sheet it is printed onto. Empty means "work it out": a booklet gets
     *  two pages side by side, an N-up sheet gets the grid it asks for. */
    QSizeF sheetSize;

    // --- grids: N-up, step-and-repeat, and the ganging a small publication
    //     does by nature (`X5` p. 34's Layout, Gaps and Margins) ---
    int across = 1;
    int down = 1;
    double gapX = 0;
    double gapY = 0;
    double marginX = 0;
    double marginY = 0;
    /** Regions to leave empty on the first sheet — the half-used label sheet
     *  (`X5` p. 251). */
    int skip = 0;
    /** How many times each page repeats before the next one (N-up Repeat). */
    int repeat = 1;
    /** Fill the last sheet rather than printing one nearly blank. */
    bool fillLastSheet = false;

    /** Tiling overlap, in points. */
    double overlap = 0;

    /** How many panels a folded publication has: 2 half fold, 3 tri or Z
     *  fold, 4 gate fold. */
    int panels = 2;

    /** Booklets: whether page 1 is on the right of the first reader spread,
     *  which is true for anything read left to right. */
    bool startOnRight = true;
};

/** One page, printed into @a rect of the sheet. */
struct Place
{
    /** The page index, zero-based. −1 is a deliberate blank: a booklet pads to
     *  a multiple of four and the pad is real paper. */
    int page = -1;
    QRectF rect;
    /** Degrees clockwise. A top-fold booklet turns its upper page over. */
    double rotation = 0;
};

struct Sheet
{
    QSizeF size;
    /** Which side of the paper: the front of sheet 1 and its back are two
     *  Sheets with the same index and different sides. */
    bool front = true;
    /** Which physical sheet of paper, from 0 — so a duplex printer knows which
     *  front goes with which back. */
    int paper = 0;
    QVector<Place> places;

    /** The page indices in this sheet's places, left to right then top to
     *  bottom, with −1 for a blank. What a test asserts on. */
    QVector<int> pages() const;
};

struct Result
{
    QVector<Sheet> sheets;
    /** Empty when the imposition worked. A setup that cannot be imposed — a
     *  tile grid of zero, a sheet smaller than a page — says why rather than
     *  returning sheets nobody can print. */
    QString error;

    bool ok() const { return error.isEmpty(); }
    /** Sheets of paper, counting a front and its back as one. */
    int paperCount() const;
};

/** Impose @a pageCount pages according to @a setup. */
Result impose(const Setup &setup, int pageCount);

/** How many of @a page fit across and down @a sheet, with @a gapX and @a gapY
 *  between them and @a marginX, @a marginY left at the edges. Zero in a
 *  direction where not even one fits. This is `X5` p. 34's Auto layout: a
 *  grid nobody typed in, worked out from the paper. */
QSize gridThatFits(const QSizeF &page, const QSizeF &sheet, double gapX = 0, double gapY = 0,
                   double marginX = 0, double marginY = 0);

/** The reader's view of a booklet: the page order as it is read, rather than
 *  as it is printed — 1 alone, then 2-3, 4-5, and so on. This is what the
 *  Pages panel and facing-pages view show, and it is *not* the imposition.
 *  Returns one entry per spread. */
QVector<QVector<int>> readerSpreads(int pageCount, bool startOnRight = true);

/** How many pages a saddle-stitched booklet of @a pageCount pages actually
 *  prints: the next multiple of four. */
int paddedBookletPages(int pageCount);

// ------------------------------------------------------------------- stock

/** A named size the page-setup dialog offers. `width` and `height` are the
 *  publication's own page — for a small publication that is one card, not the
 *  sheet it is ganged onto. */
struct Stock
{
    QString id;
    QString name;
    double width = 0;  //!< points
    double height = 0; //!< points
    /** The sheet this is printed on, when the type implies one. */
    double sheetWidth = 0;
    double sheetHeight = 0;
    Kind kind = Kind::Regular;
    Mode mode = Mode::None;
    int across = 1;
    int down = 1;
    double gapX = 0;
    double gapY = 0;
    int panels = 2;
};

/** Paper sizes for a regular or booklet publication: the ISO A series, the
 *  North American sizes, and the envelope sizes a leaflet is folded into. */
const QVector<Stock> &paperSizes();
/** Small publications: business cards, labels, tags, vouchers (`X5` p. 33). */
const QVector<Stock> &smallPublications();
/** Large publications: banners and posters, tiled onto ordinary paper. */
const QVector<Stock> &largePublications();
/** Folded publications: greetings cards and folded leaflets. */
const QVector<Stock> &foldedPublications();
/** Every stock entry, whatever its kind. */
const QVector<Stock> &allStock();
/** The entry @a id names, or nullptr. */
const Stock *stock(const QString &id);
/** The setup @a entry implies, for a publication using it. */
Setup setupFor(const Stock &entry);

// ----------------------------------------------------------------- presets

/** A named imposition, offered at print time.
 *
 *  Page setup chooses a *stock*: a card of this size, ganged this way. Print
 *  time chooses one of these instead, because by then the page size is already
 *  decided and the only open question is how the pages are laid onto the paper
 *  (`X5` p. 249). They are §14.27's list of Imposition toolbar entries, and
 *  the toolbar and the Print dialog both build themselves out of this table so
 *  that the two cannot offer different impositions. */
struct Preset
{
    QString id;
    QString name;
    Mode mode = Mode::None;
    /** 0 in either direction means "as many as fit the sheet", which is what a
     *  card or a label asks for: the grid is the paper's arithmetic, not
     *  something a person should have to type. */
    int across = 0;
    int down = 0;
    double gapX = 0;
    double gapY = 0;
    int panels = 2;
    double overlap = 0;

    bool fitsGridToSheet() const { return across <= 0 || down <= 0; }
};

/** Every print-time preset, in §14.27's order. */
const QVector<Preset> &printPresets();
/** The sheets a print-time imposition can be imposed onto, named: the paper
 *  sizes, each with its landscape form as an entry of its own, because which
 *  way round the paper goes decides how many cards fit on it and how many
 *  tiles a banner takes. */
const QVector<QPair<QString, QSizeF>> &sheetChoices();
/** The preset @a id names, or nullptr. */
const Preset *printPreset(const QString &id);
/** Which preset @a setup is — what the toolbar shows for a publication's own
 *  imposition. Empty when the setup is one no preset describes. */
QString presetIdFor(const Setup &setup);
/** The setup @a preset asks for, for a publication of @a pageSize printed onto
 *  @a sheetSize. An empty sheet leaves the modes that can work a sheet out
 *  (booklets, folds, a typed-in grid) to work it out, and leaves tiling
 *  without one — which `impose()` then refuses rather than guessing. */
Setup setupFor(const Preset &preset, const QSizeF &pageSize, const QSizeF &sheetSize = {});

} // namespace Impose
} // namespace Doc

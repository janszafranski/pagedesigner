#include "Imposition.h"

#include "Units.h"

#include <QtMath>

namespace Doc {
namespace Impose {

namespace {

double mm(double value)
{
    return Units::pointsFrom(value, Units::Unit::Millimetres);
}

double in(double value)
{
    return Units::pointsFrom(value, Units::Unit::Inches);
}

struct Token
{
    const char *token;
    const char *name;
};

const Token kKinds[] = {
    {"regular", "Regular"},
    {"booklet", "Booklet"},
    {"small", "Small publication"},
    {"large", "Large publication"},
    {"folded", "Folded publication"},
};

const Token kModes[] = {
    {"none", "One page per sheet"},
    {"side-fold-booklet", "Side fold booklet"},
    {"side-fold-book", "Side fold book"},
    {"top-fold-booklet", "Top fold booklet"},
    {"top-fold-book", "Top fold book"},
    {"n-up", "N-up"},
    {"step-and-repeat", "Step and repeat"},
    {"tiled", "Tiled"},
    {"folded", "Folded panels"},
};

bool isBooklet(Mode mode)
{
    return mode == Mode::SideFoldBooklet || mode == Mode::SideFoldBook
        || mode == Mode::TopFoldBooklet || mode == Mode::TopFoldBook;
}

bool isTopFold(Mode mode)
{
    return mode == Mode::TopFoldBooklet || mode == Mode::TopFoldBook;
}

/** A signature of four pages per sheet rather than one signature for the whole
 *  publication: PagePlus's "book" against its "booklet" (`X5` p. 250). */
bool isBook(Mode mode)
{
    return mode == Mode::SideFoldBook || mode == Mode::TopFoldBook;
}

/** The page index @a number names, where @a number is a one-based page number
 *  in the padded booklet. Pages past the real end are the pad, and the pad is
 *  a blank side of real paper rather than a page that does not exist. */
int indexOf(int number, int realPages)
{
    const int index = number - 1;
    return (index >= 0 && index < realPages) ? index : -1;
}

/** The two halves of a sheet, in the order they are printed: left then right
 *  for a side fold, upper then lower for a top fold. The upper half of a top
 *  fold is turned over, which is what makes both halves read the right way up
 *  once the sheet is folded. */
void foldHalves(const QSizeF &sheet, const QSizeF &page, bool topFold, QRectF *first,
               QRectF *second, double *firstRotation)
{
    if (topFold) {
        *first = QRectF(QPointF(0, 0), page);
        *second = QRectF(QPointF(0, sheet.height() - page.height()), page);
        *firstRotation = 180.0;
    } else {
        *first = QRectF(QPointF(0, 0), page);
        *second = QRectF(QPointF(sheet.width() - page.width(), 0), page);
        *firstRotation = 0.0;
    }
}

} // namespace

QString kindToken(Kind kind)
{
    return QString::fromLatin1(kKinds[int(kind)].token);
}

Kind kindFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < int(std::size(kKinds)); ++i) {
        if (QLatin1String(kKinds[i].token) == token) {
            if (ok)
                *ok = true;
            return Kind(i);
        }
    }
    if (ok)
        *ok = false;
    return Kind::Regular;
}

QString kindName(Kind kind)
{
    return QString::fromLatin1(kKinds[int(kind)].name);
}

QString modeToken(Mode mode)
{
    return QString::fromLatin1(kModes[int(mode)].token);
}

Mode modeFromToken(const QString &token, bool *ok)
{
    for (int i = 0; i < int(std::size(kModes)); ++i) {
        if (QLatin1String(kModes[i].token) == token) {
            if (ok)
                *ok = true;
            return Mode(i);
        }
    }
    if (ok)
        *ok = false;
    return Mode::None;
}

QString modeName(Mode mode)
{
    return QString::fromLatin1(kModes[int(mode)].name);
}

QVector<int> Sheet::pages() const
{
    QVector<int> out;
    out.reserve(places.size());
    for (const Place &s : places)
        out.append(s.page);
    return out;
}

int Result::paperCount() const
{
    int most = 0;
    for (const Sheet &s : sheets)
        most = qMax(most, s.paper + 1);
    return most;
}

int paddedBookletPages(int pageCount)
{
    if (pageCount <= 0)
        return 0;
    return ((pageCount + 3) / 4) * 4;
}

QVector<QVector<int>> readerSpreads(int pageCount, bool startOnRight)
{
    QVector<QVector<int>> out;
    if (pageCount <= 0)
        return out;
    if (!startOnRight) {
        // A publication bound on the other edge opens on a full spread, so the
        // pairs are 0-1, 2-3, … with nothing standing alone.
        for (int i = 0; i < pageCount; i += 2) {
            QVector<int> spread{i};
            if (i + 1 < pageCount)
                spread.append(i + 1);
            out.append(spread);
        }
        return out;
    }
    out.append(QVector<int>{0});
    for (int i = 1; i < pageCount; i += 2) {
        QVector<int> spread{i};
        if (i + 1 < pageCount)
            spread.append(i + 1);
        out.append(spread);
    }
    return out;
}

// ------------------------------------------------------------------ impose

namespace {

Result imposeNone(const Setup &setup, int pageCount)
{
    Result r;
    const QSizeF sheet = setup.sheetSize.isValid() && !setup.sheetSize.isEmpty()
        ? setup.sheetSize
        : setup.pageSize;
    for (int i = 0; i < pageCount; ++i) {
        Sheet s;
        s.size = sheet;
        s.paper = i;
        s.front = true;
        Place place;
        place.page = i;
        // Centred on the sheet, which is what a page smaller than the paper
        // does and what makes crop marks symmetrical.
        place.rect = QRectF(QPointF((sheet.width() - setup.pageSize.width()) / 2.0,
                                   (sheet.height() - setup.pageSize.height()) / 2.0),
                           setup.pageSize);
        s.places.append(place);
        r.sheets.append(s);
    }
    return r;
}

Result imposeBooklet(const Setup &setup, int pageCount)
{
    Result r;
    const bool top = isTopFold(setup.mode);
    const QSizeF page = setup.pageSize;
    QSizeF sheet = setup.sheetSize;
    if (!sheet.isValid() || sheet.isEmpty()) {
        sheet = top ? QSizeF(page.width(), page.height() * 2)
                    : QSizeF(page.width() * 2, page.height());
    }
    if (sheet.width() < page.width() - 0.5 || sheet.height() < page.height() - 0.5) {
        r.error = QStringLiteral("the sheet is smaller than one page of the booklet");
        return r;
    }

    QRectF firstHalf;
    QRectF secondHalf;
    double firstRotation = 0;
    foldHalves(sheet, page, top, &firstHalf, &secondHalf, &firstRotation);

    // A book is gathered from four-page signatures, each sheet folded on its
    // own; a booklet is one signature, folded through the middle. The only
    // difference is which pages share a sheet, so both run the same loop over
    // a different page count.
    const int signature = isBook(setup.mode) ? 4 : paddedBookletPages(pageCount);
    const int signatures = isBook(setup.mode)
        ? (paddedBookletPages(pageCount) / 4)
        : 1;

    int paper = 0;
    for (int sig = 0; sig < signatures; ++sig) {
        const int base = sig * signature; // one-based page numbers start at base+1
        for (int pair = 0; pair < signature / 4; ++pair) {
            // The outermost pair of the signature first: the last page backs
            // onto the first, which is what folding a stack of sheets does.
            const int outerLeft = base + signature - 2 * pair;
            const int outerRight = base + 1 + 2 * pair;
            const int innerLeft = base + 2 + 2 * pair;
            const int innerRight = base + signature - 1 - 2 * pair;

            for (int side = 0; side < 2; ++side) {
                Sheet s;
                s.size = sheet;
                s.front = side == 0;
                s.paper = paper;
                const int firstNumber = side == 0 ? outerLeft : innerLeft;
                const int secondNumber = side == 0 ? outerRight : innerRight;

                Place a;
                a.page = indexOf(setup.startOnRight ? firstNumber : secondNumber, pageCount);
                a.rect = firstHalf;
                a.rotation = firstRotation;
                Place b;
                b.page = indexOf(setup.startOnRight ? secondNumber : firstNumber, pageCount);
                b.rect = secondHalf;
                s.places.append(a);
                s.places.append(b);
                r.sheets.append(s);
            }
            ++paper;
        }
    }
    return r;
}

Result imposeGrid(const Setup &setup, int pageCount)
{
    Result r;
    const int across = qMax(1, setup.across);
    const int down = qMax(1, setup.down);
    const QSizeF page = setup.pageSize;

    QSizeF sheet = setup.sheetSize;
    if (!sheet.isValid() || sheet.isEmpty()) {
        sheet = QSizeF(across * page.width() + (across - 1) * setup.gapX + 2 * setup.marginX,
                       down * page.height() + (down - 1) * setup.gapY + 2 * setup.marginY);
    }

    const double gridWidth = across * page.width() + (across - 1) * setup.gapX;
    const double gridHeight = down * page.height() + (down - 1) * setup.gapY;
    if (gridWidth > sheet.width() + 0.5 || gridHeight > sheet.height() + 0.5) {
        r.error = QStringLiteral("%1 × %2 of this page does not fit the sheet")
                      .arg(across)
                      .arg(down);
        return r;
    }
    // "Auto" margins centre the grid, which is what a label sheet needs and
    // what `X5` p. 34 means by overriding them manually.
    const double originX = setup.marginX > 0 ? setup.marginX
                                             : (sheet.width() - gridWidth) / 2.0;
    const double originY = setup.marginY > 0 ? setup.marginY
                                             : (sheet.height() - gridHeight) / 2.0;

    const auto rectFor = [&](int cell) {
        const int column = cell % across;
        const int row = cell / across;
        return QRectF(QPointF(originX + column * (page.width() + setup.gapX),
                              originY + row * (page.height() + setup.gapY)),
                      page);
    };

    const int cells = across * down;

    if (setup.mode == Mode::StepRepeat) {
        // One sheet per page, every region the same page.
        for (int i = 0; i < pageCount; ++i) {
            Sheet s;
            s.size = sheet;
            s.paper = i;
            for (int cell = 0; cell < cells; ++cell) {
                Place place;
                place.rect = rectFor(cell);
                place.page = (i == 0 && cell < setup.skip) ? -1 : i;
                s.places.append(place);
            }
            r.sheets.append(s);
        }
        return r;
    }

    // N-up: a stream of page indices, each repeated, with the skipped regions
    // of the first sheet as blanks in front of it.
    QVector<int> stream;
    stream.reserve(pageCount * qMax(1, setup.repeat) + setup.skip);
    for (int i = 0; i < setup.skip; ++i)
        stream.append(-1);
    for (int i = 0; i < pageCount; ++i) {
        for (int n = 0; n < qMax(1, setup.repeat); ++n)
            stream.append(i);
    }
    if (setup.fillLastSheet && pageCount > 0) {
        const int remainder = stream.size() % cells;
        if (remainder != 0) {
            for (int i = 0, from = 0; i < cells - remainder; ++i, ++from)
                stream.append(from % pageCount);
        }
    }

    for (int at = 0; at < stream.size(); at += cells) {
        Sheet s;
        s.size = sheet;
        s.paper = at / cells;
        for (int cell = 0; cell < cells; ++cell) {
            Place place;
            place.rect = rectFor(cell);
            place.page = (at + cell) < stream.size() ? stream.at(at + cell) : -1;
            s.places.append(place);
        }
        r.sheets.append(s);
    }
    return r;
}

Result imposeTiled(const Setup &setup, int pageCount)
{
    Result r;
    const QSizeF page = setup.pageSize;
    const QSizeF sheet = setup.sheetSize;
    if (!sheet.isValid() || sheet.isEmpty()) {
        r.error = QStringLiteral("tiling needs a sheet size to tile onto");
        return r;
    }
    // Each tile after the first gives up `overlap` to the one before it, so
    // the sheets can be butted together with something to line up on.
    const double stepX = sheet.width() - setup.overlap;
    const double stepY = sheet.height() - setup.overlap;
    if (stepX <= 0 || stepY <= 0) {
        r.error = QStringLiteral("the overlap is as wide as the sheet");
        return r;
    }
    const int tilesX = qMax(1, int(qCeil((page.width() - setup.overlap) / stepX)));
    const int tilesY = qMax(1, int(qCeil((page.height() - setup.overlap) / stepY)));

    int paper = 0;
    for (int i = 0; i < pageCount; ++i) {
        for (int ty = 0; ty < tilesY; ++ty) {
            for (int tx = 0; tx < tilesX; ++tx) {
                Sheet s;
                s.size = sheet;
                s.paper = paper++;
                Place place;
                place.page = i;
                // The whole page, slid so that this tile's part of it lands on
                // the sheet. The rest hangs off and is clipped at print time.
                place.rect = QRectF(QPointF(-tx * stepX, -ty * stepY), page);
                s.places.append(place);
                r.sheets.append(s);
            }
        }
    }
    return r;
}

Result imposeFolded(const Setup &setup, int pageCount)
{
    Result r;
    const int panels = qMax(2, setup.panels);
    const QSizeF page = setup.pageSize;
    QSizeF sheet = setup.sheetSize;
    if (!sheet.isValid() || sheet.isEmpty())
        sheet = QSizeF(page.width() * panels, page.height());

    const int sheets = (pageCount + 2 * panels - 1) / (2 * panels);
    for (int paper = 0; paper < sheets; ++paper) {
        for (int side = 0; side < 2; ++side) {
            Sheet s;
            s.size = sheet;
            s.front = side == 0;
            s.paper = paper;
            for (int panel = 0; panel < panels; ++panel) {
                Place place;
                place.rect = QRectF(QPointF(panel * page.width(), 0), page);
                // The front of the sheet carries the first run of panels in
                // order; the back carries the next run mirrored, so that the
                // two line up when the sheet is turned over and folded.
                const int number = side == 0
                    ? paper * 2 * panels + panel
                    : paper * 2 * panels + 2 * panels - 1 - panel;
                place.page = number < pageCount ? number : -1;
                s.places.append(place);
            }
            r.sheets.append(s);
        }
    }
    return r;
}

} // namespace

Result impose(const Setup &setup, int pageCount)
{
    Result r;
    if (pageCount <= 0) {
        r.error = QStringLiteral("the publication has no pages to impose");
        return r;
    }
    if (!setup.pageSize.isValid() || setup.pageSize.isEmpty()) {
        r.error = QStringLiteral("the publication has no page size");
        return r;
    }

    if (isBooklet(setup.mode))
        return imposeBooklet(setup, pageCount);
    if (setup.mode == Mode::NUp || setup.mode == Mode::StepRepeat)
        return imposeGrid(setup, pageCount);
    if (setup.mode == Mode::Tiled)
        return imposeTiled(setup, pageCount);
    if (setup.mode == Mode::Folded)
        return imposeFolded(setup, pageCount);
    return imposeNone(setup, pageCount);
}

QSize gridThatFits(const QSizeF &page, const QSizeF &sheet, double gapX, double gapY,
                   double marginX, double marginY)
{
    if (!page.isValid() || page.isEmpty() || !sheet.isValid() || sheet.isEmpty())
        return {};
    // n of them fit when n pages and n−1 gaps fit, so the arithmetic is over
    // (page + gap) with one gap added back. Half a point of slack: a sheet
    // described in millimetres and a page described in inches will not divide
    // exactly, and a label sheet is measured to a tenth of a millimetre.
    const auto fit = [](double usable, double size, double gap) {
        if (size <= 0 || usable + 0.5 < size)
            return 0;
        return int((usable + gap + 0.5) / (size + gap));
    };
    return QSize(fit(sheet.width() - 2 * marginX, page.width(), gapX),
                 fit(sheet.height() - 2 * marginY, page.height(), gapY));
}

// ------------------------------------------------------------------- stock

namespace {

Stock paper(const char *id, const char *name, double w, double h)
{
    Stock s;
    s.id = QLatin1String(id);
    s.name = QLatin1String(name);
    s.width = w;
    s.height = h;
    s.kind = Kind::Regular;
    s.mode = Mode::None;
    return s;
}

Stock small(const char *id, const char *name, double w, double h, int across, int down,
            double sheetW, double sheetH, double gapX = 0, double gapY = 0)
{
    Stock s;
    s.id = QLatin1String(id);
    s.name = QLatin1String(name);
    s.width = w;
    s.height = h;
    s.across = across;
    s.down = down;
    s.sheetWidth = sheetW;
    s.sheetHeight = sheetH;
    s.gapX = gapX;
    s.gapY = gapY;
    s.kind = Kind::Small;
    s.mode = Mode::NUp;
    return s;
}

Stock large(const char *id, const char *name, double w, double h, double sheetW,
            double sheetH)
{
    Stock s;
    s.id = QLatin1String(id);
    s.name = QLatin1String(name);
    s.width = w;
    s.height = h;
    s.sheetWidth = sheetW;
    s.sheetHeight = sheetH;
    s.kind = Kind::Large;
    s.mode = Mode::Tiled;
    return s;
}

Stock folded(const char *id, const char *name, double w, double h, Mode mode, int panels,
             double sheetW, double sheetH)
{
    Stock s;
    s.id = QLatin1String(id);
    s.name = QLatin1String(name);
    s.width = w;
    s.height = h;
    s.mode = mode;
    s.panels = panels;
    s.sheetWidth = sheetW;
    s.sheetHeight = sheetH;
    s.kind = Kind::Folded;
    return s;
}

} // namespace

const QVector<Stock> &paperSizes()
{
    static const QVector<Stock> sizes = {
        paper("a3", "A3", mm(297), mm(420)),
        paper("a4", "A4", mm(210), mm(297)),
        paper("a5", "A5", mm(148), mm(210)),
        paper("a6", "A6", mm(105), mm(148)),
        paper("b5", "B5", mm(176), mm(250)),
        paper("letter", "Letter", in(8.5), in(11.0)),
        paper("legal", "Legal", in(8.5), in(14.0)),
        paper("tabloid", "Tabloid", in(11.0), in(17.0)),
        paper("executive", "Executive", in(7.25), in(10.5)),
        paper("dl", "DL envelope", mm(110), mm(220)),
        paper("c5", "C5 envelope", mm(162), mm(229)),
        paper("c6", "C6 envelope", mm(114), mm(162)),
    };
    return sizes;
}

const QVector<Stock> &smallPublications()
{
    // Avery codes are the label maker's own product numbers and the sheet they
    // describe: the sizes are measurements, not anybody's artwork.
    static const QVector<Stock> sizes = {
        small("business-card", "Business card (85 × 55 mm)", mm(85), mm(55), 2, 5, mm(210),
              mm(297), mm(0), mm(0)),
        small("business-card-us", "Business card (3.5 × 2 in)", in(3.5), in(2.0), 2, 5,
              in(8.5), in(11.0)),
        small("name-badge", "Name badge (86 × 54 mm)", mm(86), mm(54), 2, 5, mm(210), mm(297)),
        small("label-l7160", "Address label, Avery L7160 (63.5 × 38.1 mm)", mm(63.5),
              mm(38.1), 3, 7, mm(210), mm(297), mm(2.5), mm(0)),
        small("label-l7161", "Address label, Avery L7161 (63.5 × 46.6 mm)", mm(63.5),
              mm(46.6), 3, 6, mm(210), mm(297), mm(2.5), mm(0)),
        small("label-l7163", "Address label, Avery L7163 (99.1 × 38.1 mm)", mm(99.1),
              mm(38.1), 2, 7, mm(210), mm(297), mm(2.5), mm(0)),
        small("label-l7651", "Small label, Avery L7651 (38.1 × 21.2 mm)", mm(38.1), mm(21.2),
              5, 13, mm(210), mm(297), mm(2.5), mm(0)),
        small("cd-label", "CD label (118 mm round)", mm(118), mm(118), 1, 2, mm(210), mm(297),
              mm(0), mm(10)),
        small("tag", "Gift tag (70 × 40 mm)", mm(70), mm(40), 2, 6, mm(210), mm(297), mm(5),
              mm(5)),
        small("voucher", "Voucher (210 × 99 mm)", mm(210), mm(99), 1, 3, mm(210), mm(297)),
    };
    return sizes;
}

const QVector<Stock> &largePublications()
{
    static const QVector<Stock> sizes = {
        large("poster-a2", "Poster, A2", mm(420), mm(594), mm(210), mm(297)),
        large("poster-a1", "Poster, A1", mm(594), mm(841), mm(210), mm(297)),
        large("poster-a0", "Poster, A0", mm(841), mm(1189), mm(210), mm(297)),
        large("banner-a4x3", "Banner, three A4 wide", mm(630), mm(297), mm(210), mm(297)),
        large("banner-2m", "Banner, 2 × 0.5 m", mm(2000), mm(500), mm(297), mm(210)),
    };
    return sizes;
}

const QVector<Stock> &foldedPublications()
{
    static const QVector<Stock> sizes = {
        // A greetings card is a four-page booklet: the sheet carries the back
        // and the front, and its other side carries the two inside pages.
        folded("card-a5-side", "Greetings card, A5, side fold", mm(148), mm(210),
               Mode::SideFoldBooklet, 2, mm(297), mm(210)),
        folded("card-a6-side", "Greetings card, A6, side fold", mm(105), mm(148),
               Mode::SideFoldBooklet, 2, mm(210), mm(148)),
        folded("card-a5-top", "Greetings card, A5, top fold", mm(210), mm(148),
               Mode::TopFoldBooklet, 2, mm(210), mm(297)),
        folded("card-a6-top", "Greetings card, A6, top fold", mm(148), mm(105),
               Mode::TopFoldBooklet, 2, mm(148), mm(210)),
        // A leaflet's panels are not pages of a booklet: they sit side by side
        // on one sheet and the sheet is rolled or zig-zagged.
        folded("leaflet-a4-tri", "Leaflet, A4, tri fold", mm(99), mm(210), Mode::Folded, 3,
               mm(297), mm(210)),
        folded("leaflet-a4-z", "Leaflet, A4, Z fold", mm(99), mm(210), Mode::Folded, 3,
               mm(297), mm(210)),
        folded("leaflet-a4-gate", "Leaflet, A4, gate fold", mm(74.25), mm(210), Mode::Folded,
               4, mm(297), mm(210)),
        folded("leaflet-a4-half", "Leaflet, A4, half fold", mm(148.5), mm(210), Mode::Folded,
               2, mm(297), mm(210)),
    };
    return sizes;
}

const QVector<Stock> &allStock()
{
    static QVector<Stock> all;
    if (all.isEmpty()) {
        all = paperSizes();
        all += smallPublications();
        all += largePublications();
        all += foldedPublications();
    }
    return all;
}

const Stock *stock(const QString &id)
{
    for (const Stock &s : allStock()) {
        if (s.id == id)
            return &s;
    }
    return nullptr;
}

Setup setupFor(const Stock &entry)
{
    Setup s;
    s.kind = entry.kind;
    s.mode = entry.mode;
    s.pageSize = QSizeF(entry.width, entry.height);
    if (entry.sheetWidth > 0 && entry.sheetHeight > 0)
        s.sheetSize = QSizeF(entry.sheetWidth, entry.sheetHeight);
    s.across = entry.across;
    s.down = entry.down;
    s.gapX = entry.gapX;
    s.gapY = entry.gapY;
    s.panels = entry.panels;
    return s;
}

// ----------------------------------------------------------------- presets

namespace {

Preset preset(const char *id, const char *name, Mode mode, int panels = 2,
              double overlap = 0, double gapX = 0)
{
    Preset p;
    p.id = QLatin1String(id);
    p.name = QLatin1String(name);
    p.mode = mode;
    p.panels = panels;
    p.overlap = overlap;
    p.gapX = gapX;
    return p;
}

/** The kind a preset implies. A preset is chosen at print time, when the
 *  publication's own kind is already settled, so this is only what the
 *  imposition *acts* as — and `imposeX()` reads the mode, not the kind. */
Kind kindOf(Mode mode)
{
    switch (mode) {
    case Mode::SideFoldBooklet:
    case Mode::SideFoldBook:
    case Mode::TopFoldBooklet:
    case Mode::TopFoldBook:
        return Kind::Booklet;
    case Mode::NUp:
    case Mode::StepRepeat:
        return Kind::Small;
    case Mode::Tiled:
        return Kind::Large;
    case Mode::Folded:
        return Kind::Folded;
    case Mode::None:
        break;
    }
    return Kind::Regular;
}

} // namespace

const QVector<Preset> &printPresets()
{
    static QVector<Preset> presets;
    if (!presets.isEmpty())
        return presets;

    // §14.27's nine, in its order, first. A poster butts its tiles together,
    // so each one gives up 10 mm to the one before it (`X5` p. 250's Tile
    // Overlap); a label sheet has a gutter between its columns and none
    // between its rows, which is what every Avery sheet in the stock table
    // measures; and a sheet of business cards is cut, so it has neither.
    presets = {
        preset("standard", "Standard", Mode::None),
        preset("book", "Book", Mode::SideFoldBook),
        preset("booklet", "Booklet", Mode::SideFoldBooklet),
        preset("n-up", "N-up", Mode::NUp),
        preset("tiled", "Tiled", Mode::Tiled, 2, mm(10)),
        preset("gatefold", "Gatefold", Mode::Folded, 4),
        preset("z-fold", "Z-fold", Mode::Folded, 3),
        preset("business-card", "Business card", Mode::NUp),
        preset("label", "Label", Mode::NUp, 2, 0, mm(2.5)),
        // Four more, because the nine are X9's list of *named* setups and the
        // modes behind them are not all reachable from it: a top fold is a
        // different imposition from a side fold rather than an option on it,
        // step-and-repeat is what a sheet of one card is (`X5` p. 251), and a
        // half fold is the fold the stock table offers that the nine do not.
        preset("booklet-top", "Booklet, top fold", Mode::TopFoldBooklet),
        preset("book-top", "Book, top fold", Mode::TopFoldBook),
        preset("step-and-repeat", "Step and repeat", Mode::StepRepeat),
        preset("half-fold", "Half fold", Mode::Folded, 2),
    };
    return presets;
}

const QVector<QPair<QString, QSizeF>> &sheetChoices()
{
    static QVector<QPair<QString, QSizeF>> choices;
    if (!choices.isEmpty())
        return choices;
    for (const Stock &size : paperSizes()) {
        choices.append({size.name, QSizeF(size.width, size.height)});
        if (!qFuzzyCompare(size.width, size.height))
            choices.append({size.name + QStringLiteral(", landscape"),
                            QSizeF(size.height, size.width)});
    }
    return choices;
}

const Preset *printPreset(const QString &id)
{
    for (const Preset &p : printPresets()) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

QString presetIdFor(const Setup &setup)
{
    if (setup.mode == Mode::Folded) {
        const int panels = qMax(2, setup.panels);
        if (panels >= 4)
            return QStringLiteral("gatefold");
        return panels == 3 ? QStringLiteral("z-fold") : QStringLiteral("half-fold");
    }
    // The first preset with this mode. Business card and Label are N-up with
    // different gaps, so N-up — the one a person typed a grid into — answers
    // for all three: nothing downstream can tell them apart once the grid is
    // settled, and claiming otherwise would put a name on the toolbar that the
    // sheet does not bear out.
    for (const Preset &p : printPresets()) {
        if (p.mode == setup.mode)
            return p.id;
    }
    return {};
}

Setup setupFor(const Preset &entry, const QSizeF &pageSize, const QSizeF &sheetSize)
{
    Setup s;
    s.kind = kindOf(entry.mode);
    s.mode = entry.mode;
    s.pageSize = pageSize;
    s.sheetSize = sheetSize;
    s.gapX = entry.gapX;
    s.gapY = entry.gapY;
    s.panels = qMax(2, entry.panels);
    s.overlap = entry.overlap;
    s.across = qMax(1, entry.across);
    s.down = qMax(1, entry.down);
    if (entry.fitsGridToSheet()
        && (entry.mode == Mode::NUp || entry.mode == Mode::StepRepeat)) {
        const QSize grid = gridThatFits(pageSize, sheetSize, s.gapX, s.gapY);
        // Not even one fits: leave the 1 × 1 and let the sheet be the page, so
        // that a card ganged onto paper it is bigger than prints one to a
        // sheet rather than nothing at all.
        if (grid.width() > 0 && grid.height() > 0) {
            s.across = grid.width();
            s.down = grid.height();
        } else {
            s.sheetSize = {};
        }
    }
    return s;
}

} // namespace Impose
} // namespace Doc

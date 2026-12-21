#include "TestEnvironment.h"

#include "doc/Imposition.h"
#include "doc/Publication.h"
#include "doc/Units.h"

#include <QSet>
#include <QTest>

using namespace Doc;
using namespace Doc::Impose;

/** Auto-imposition: which page goes where on the sheet.
 *
 *  JAN-168's acceptance test is "a 32-page booklet imposes correctly for
 *  print", so that is the first thing here and it is checked page by page
 *  against the arithmetic a bindery actually uses. The rest of the modes are
 *  checked the same way, because a page in the wrong place is a cost that only
 *  shows up on paper.
 */
class TestImposition : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void aThirtyTwoPageBookletImposesForPrint();
    void aBookletPadsToAMultipleOfFour();
    void everyPageAppearsExactlyOnceInABooklet();
    void aTopFoldBookletTurnsItsUpperPage();
    void aBookIsGatheredInFourPageSignatures();
    void aBookletReadsAsSpreadsAndPrintsAsSheets();
    void businessCardsGangUpOnTheSheet();
    void labelsCanSkipTheRegionsAlreadyPeeledOff();
    void stepAndRepeatPutsOnePagePerSheet();
    void aPosterTilesOntoOrdinaryPaper();
    void aTriFoldLeafletPutsItsPanelsSideBySide();
    void theStockTableIsSaneAndComplete();
    void anImpossibleImpositionSaysWhy();
    void thePublicationImposesItself();
    void theGridIsWorkedOutFromThePaper();
    void everyPrintTimeSetupIsOneThatImposes();
    void aPrintTimeSetupTakesItsGridFromTheSheet();
};

namespace {

Setup bookletSetup(double width, double height)
{
    Setup s;
    s.kind = Kind::Booklet;
    s.mode = Mode::SideFoldBooklet;
    s.pageSize = QSizeF(width, height);
    return s;
}

double mm(double value)
{
    return Units::pointsFrom(value, Units::Unit::Millimetres);
}

} // namespace

void TestImposition::aThirtyTwoPageBookletImposesForPrint()
{
    const Setup setup = bookletSetup(mm(148), mm(210)); // A5 pages, A4 sheets
    const Result r = impose(setup, 32);
    QVERIFY2(r.ok(), qPrintable(r.error));

    // 32 pages, four to a sheet of paper: eight sheets, sixteen printed sides.
    QCOMPARE(r.paperCount(), 8);
    QCOMPARE(r.sheets.size(), 16);
    // Each sheet is two A5 pages wide and one tall.
    QCOMPARE(qRound(r.sheets.first().size.width()), qRound(mm(296)));
    QCOMPARE(qRound(r.sheets.first().size.height()), qRound(mm(210)));

    // The page order a saddle-stitched booklet is printed in, as one-based
    // page numbers: the outermost pair first, working inwards.
    const QVector<QVector<int>> expected = {
        {32, 1},  {2, 31},  // sheet 1, front and back
        {30, 3},  {4, 29},  // sheet 2
        {28, 5},  {6, 27},  // sheet 3
        {26, 7},  {8, 25},  // sheet 4
        {24, 9},  {10, 23}, // sheet 5
        {22, 11}, {12, 21}, // sheet 6
        {20, 13}, {14, 19}, // sheet 7
        {18, 15}, {16, 17}, // sheet 8
    };
    QCOMPARE(r.sheets.size(), expected.size());
    for (int i = 0; i < r.sheets.size(); ++i) {
        QVector<int> numbers;
        for (int page : r.sheets.at(i).pages())
            numbers.append(page + 1); // the test reads in page numbers
        QCOMPARE(numbers, expected.at(i));
        // Front and back alternate, and both belong to the same sheet.
        QCOMPARE(r.sheets.at(i).front, i % 2 == 0);
        QCOMPARE(r.sheets.at(i).paper, i / 2);
    }

    // The two halves of a side-fold sheet are left and right, the same way up.
    const Sheet &first = r.sheets.first();
    QCOMPARE(first.places.size(), 2);
    QCOMPARE(first.places.at(0).rect.left(), 0.0);
    QCOMPARE(qRound(first.places.at(1).rect.left()), qRound(mm(148)));
    QCOMPARE(first.places.at(0).rotation, 0.0);
    QCOMPARE(first.places.at(1).rotation, 0.0);
}

void TestImposition::aBookletPadsToAMultipleOfFour()
{
    QCOMPARE(paddedBookletPages(1), 4);
    QCOMPARE(paddedBookletPages(4), 4);
    QCOMPARE(paddedBookletPages(5), 8);
    QCOMPARE(paddedBookletPages(32), 32);
    QCOMPARE(paddedBookletPages(33), 36);

    // Six pages print on two sheets, and the two pages of pad are blank sides
    // of real paper rather than pages that do not exist.
    const Result r = impose(bookletSetup(mm(148), mm(210)), 6);
    QVERIFY(r.ok());
    QCOMPARE(r.paperCount(), 2);
    int blanks = 0;
    for (const Sheet &s : r.sheets) {
        for (int page : s.pages()) {
            if (page < 0)
                ++blanks;
            else
                QVERIFY(page >= 0 && page < 6);
        }
    }
    QCOMPARE(blanks, 2);
}

void TestImposition::everyPageAppearsExactlyOnceInABooklet()
{
    for (int pages : {4, 8, 12, 20, 32, 64}) {
        const Result r = impose(bookletSetup(mm(148), mm(210)), pages);
        QVERIFY(r.ok());
        QSet<int> seen;
        for (const Sheet &s : r.sheets) {
            for (int page : s.pages()) {
                if (page < 0)
                    continue;
                QVERIFY2(!seen.contains(page),
                         qPrintable(QStringLiteral("page %1 twice in a %2-page booklet")
                                        .arg(page + 1)
                                        .arg(pages)));
                seen.insert(page);
            }
        }
        QCOMPARE(seen.size(), pages);
    }
}

void TestImposition::aTopFoldBookletTurnsItsUpperPage()
{
    Setup setup = bookletSetup(mm(210), mm(148));
    setup.mode = Mode::TopFoldBooklet;
    const Result r = impose(setup, 8);
    QVERIFY(r.ok());

    // The sheet is one page wide and two tall.
    QCOMPARE(qRound(r.sheets.first().size.width()), qRound(mm(210)));
    QCOMPARE(qRound(r.sheets.first().size.height()), qRound(mm(296)));
    // The page order is the same as a side fold; what changes is where the two
    // halves are and that the upper one is turned over, so both read the right
    // way up once the sheet is folded.
    QCOMPARE(r.sheets.first().pages(), QVector<int>({7, 0}));
    QCOMPARE(r.sheets.first().places.at(0).rotation, 180.0);
    QCOMPARE(r.sheets.first().places.at(0).rect.top(), 0.0);
    QCOMPARE(qRound(r.sheets.first().places.at(1).rect.top()), qRound(mm(148)));
}

void TestImposition::aBookIsGatheredInFourPageSignatures()
{
    Setup setup = bookletSetup(mm(148), mm(210));
    setup.mode = Mode::SideFoldBook;
    const Result r = impose(setup, 32);
    QVERIFY(r.ok());

    // Each sheet is folded on its own and the sheets are gathered, so sheet 1
    // carries pages 1–4 rather than the outermost pair of the whole book.
    QCOMPARE(r.paperCount(), 8);
    QCOMPARE(r.sheets.at(0).pages(), QVector<int>({3, 0}));
    QCOMPARE(r.sheets.at(1).pages(), QVector<int>({1, 2}));
    QCOMPARE(r.sheets.at(2).pages(), QVector<int>({7, 4}));
    QCOMPARE(r.sheets.at(3).pages(), QVector<int>({5, 6}));
}

void TestImposition::aBookletReadsAsSpreadsAndPrintsAsSheets()
{
    // The reader's view is not the printer's: page 1 stands alone on the right
    // and the rest pair up, which is what the Pages panel shows.
    const QVector<QVector<int>> spreads = readerSpreads(8);
    QCOMPARE(spreads.size(), 5);
    QCOMPARE(spreads.at(0), QVector<int>({0}));
    QCOMPARE(spreads.at(1), QVector<int>({1, 2}));
    QCOMPARE(spreads.at(4), QVector<int>({7}));

    const QVector<QVector<int>> flat = readerSpreads(8, false);
    QCOMPARE(flat.size(), 4);
    QCOMPARE(flat.at(0), QVector<int>({0, 1}));
}

void TestImposition::businessCardsGangUpOnTheSheet()
{
    const Stock *card = stock(QStringLiteral("business-card"));
    QVERIFY(card);
    QCOMPARE(card->kind, Kind::Small);
    QCOMPARE(card->mode, Mode::NUp);

    const Setup setup = setupFor(*card);
    const Result r = impose(setup, 1);
    QVERIFY2(r.ok(), qPrintable(r.error));

    // Ten cards to an A4 sheet, in a 2 × 5 grid, and one page of the
    // publication fills the first region only.
    QCOMPARE(r.sheets.size(), 1);
    QCOMPARE(r.sheets.first().places.size(), 10);
    QCOMPARE(r.sheets.first().pages().first(), 0);

    // The grid is centred on the sheet: the gap left of the first column is
    // the gap right of the last.
    const Sheet &sheet = r.sheets.first();
    const double leftGap = sheet.places.first().rect.left();
    const double rightGap = sheet.size.width() - sheet.places.at(1).rect.right();
    QVERIFY2(qAbs(leftGap - rightGap) < 0.5,
             qPrintable(QStringLiteral("%1 left, %2 right").arg(leftGap).arg(rightGap)));
    QVERIFY(leftGap > 0);

    // Ten different cards fill one sheet exactly.
    const Result ten = impose(setup, 10);
    QVERIFY(ten.ok());
    QCOMPARE(ten.sheets.size(), 1);
    QCOMPARE(ten.sheets.first().pages(), QVector<int>({0, 1, 2, 3, 4, 5, 6, 7, 8, 9}));
}

void TestImposition::labelsCanSkipTheRegionsAlreadyPeeledOff()
{
    const Stock *label = stock(QStringLiteral("label-l7160"));
    QVERIFY(label);
    Setup setup = setupFor(*label);
    QCOMPARE(setup.across, 3);
    QCOMPARE(setup.down, 7);

    // Three labels already used: the first three regions print nothing.
    setup.skip = 3;
    const Result r = impose(setup, 18);
    QVERIFY2(r.ok(), qPrintable(r.error));
    const QVector<int> first = r.sheets.first().pages();
    QCOMPARE(first.size(), 21);
    QCOMPARE(first.at(0), -1);
    QCOMPARE(first.at(1), -1);
    QCOMPARE(first.at(2), -1);
    QCOMPARE(first.at(3), 0);
}

void TestImposition::stepAndRepeatPutsOnePagePerSheet()
{
    Setup setup;
    setup.kind = Kind::Small;
    setup.mode = Mode::StepRepeat;
    setup.pageSize = QSizeF(mm(85), mm(55));
    setup.sheetSize = QSizeF(mm(210), mm(297));
    setup.across = 2;
    setup.down = 5;

    const Result r = impose(setup, 3);
    QVERIFY(r.ok());
    QCOMPARE(r.sheets.size(), 3);
    for (int i = 0; i < 3; ++i) {
        const QVector<int> pages = r.sheets.at(i).pages();
        QCOMPARE(pages.size(), 10);
        for (int page : pages)
            QCOMPARE(page, i);
    }
}

void TestImposition::aPosterTilesOntoOrdinaryPaper()
{
    const Stock *poster = stock(QStringLiteral("poster-a1"));
    QVERIFY(poster);
    QCOMPARE(poster->mode, Mode::Tiled);

    Setup setup = setupFor(*poster);
    setup.overlap = mm(10);
    const Result r = impose(setup, 1);
    QVERIFY2(r.ok(), qPrintable(r.error));

    // A1 is 594 × 841 mm; an A4 sheet with a 10 mm overlap covers 200 × 287,
    // so it takes three across and three down.
    QCOMPARE(r.sheets.size(), 9);
    // The first tile shows the top left of the poster; the next is slid left
    // by one step, so the page hangs off the sheet.
    QCOMPARE(r.sheets.at(0).places.first().rect.topLeft(), QPointF(0, 0));
    QVERIFY(r.sheets.at(1).places.first().rect.left() < 0);
    QVERIFY(r.sheets.at(0).places.first().rect.width() > r.sheets.at(0).size.width());
}

void TestImposition::aTriFoldLeafletPutsItsPanelsSideBySide()
{
    const Stock *leaflet = stock(QStringLiteral("leaflet-a4-tri"));
    QVERIFY(leaflet);
    QCOMPARE(leaflet->mode, Mode::Folded);
    QCOMPARE(leaflet->panels, 3);

    const Result r = impose(setupFor(*leaflet), 6);
    QVERIFY2(r.ok(), qPrintable(r.error));
    QCOMPARE(r.paperCount(), 1);
    QCOMPARE(r.sheets.size(), 2);
    // The front of the sheet carries the first three panels in order; the back
    // carries the other three mirrored, so they line up when it is turned over.
    QCOMPARE(r.sheets.at(0).pages(), QVector<int>({0, 1, 2}));
    QCOMPARE(r.sheets.at(1).pages(), QVector<int>({5, 4, 3}));
    // Three panels across one sheet, each one panel wide.
    QCOMPARE(r.sheets.at(0).places.at(0).rect.left(), 0.0);
    QCOMPARE(qRound(r.sheets.at(0).places.at(1).rect.left()), qRound(mm(99)));
    QCOMPARE(qRound(r.sheets.at(0).places.at(2).rect.left()), qRound(mm(198)));

    // A greetings card is a booklet, not a leaflet: its four pages are imposed
    // in reading order on one folded sheet.
    const Stock *card = stock(QStringLiteral("card-a5-side"));
    QVERIFY(card);
    QCOMPARE(card->mode, Mode::SideFoldBooklet);
    const Result folded = impose(setupFor(*card), 4);
    QVERIFY(folded.ok());
    QCOMPARE(folded.sheets.at(0).pages(), QVector<int>({3, 0}));
    QCOMPARE(folded.sheets.at(1).pages(), QVector<int>({1, 2}));
}

void TestImposition::theStockTableIsSaneAndComplete()
{
    // Parity C names the types the setup must offer: cards, labels, booklets,
    // folded cards, banners and posters.
    QVERIFY(paperSizes().size() >= 8);
    QVERIFY(smallPublications().size() >= 6);
    QVERIFY(largePublications().size() >= 4);
    QVERIFY(foldedPublications().size() >= 6);

    QSet<QString> ids;
    for (const Stock &s : allStock()) {
        QVERIFY2(!s.id.isEmpty(), qPrintable(s.name));
        QVERIFY2(!ids.contains(s.id), qPrintable(s.id));
        ids.insert(s.id);
        QVERIFY2(s.width > 0 && s.height > 0, qPrintable(s.id));
        QVERIFY2(stock(s.id) != nullptr, qPrintable(s.id));
        // Anything that gangs up or tiles needs a sheet to do it on.
        if (s.mode == Mode::NUp || s.mode == Mode::Tiled || s.mode == Mode::StepRepeat)
            QVERIFY2(s.sheetWidth > 0 && s.sheetHeight > 0, qPrintable(s.id));
        // And whatever it is must actually impose.
        const Result r = impose(setupFor(s), 4);
        QVERIFY2(r.ok(), qPrintable(QStringLiteral("%1: %2").arg(s.id, r.error)));
    }

    // A4 is A4.
    const Stock *a4 = stock(QStringLiteral("a4"));
    QVERIFY(a4);
    QCOMPARE(qRound(a4->width), qRound(mm(210)));
    QCOMPARE(qRound(a4->height), qRound(mm(297)));

    // The tokens round-trip, which is what the file format relies on.
    for (Kind k : {Kind::Regular, Kind::Booklet, Kind::Small, Kind::Large, Kind::Folded}) {
        bool ok = false;
        QCOMPARE(kindFromToken(kindToken(k), &ok), k);
        QVERIFY(ok);
    }
    for (int i = 0; i <= int(Mode::Folded); ++i) {
        const Mode m = Mode(i);
        bool ok = false;
        QCOMPARE(modeFromToken(modeToken(m), &ok), m);
        QVERIFY(ok);
    }
}

void TestImposition::anImpossibleImpositionSaysWhy()
{
    Setup setup = bookletSetup(mm(148), mm(210));
    const Result none = impose(setup, 0);
    QVERIFY(!none.ok());
    QVERIFY(none.sheets.isEmpty());

    Setup noSize;
    noSize.mode = Mode::SideFoldBooklet;
    QVERIFY(!impose(noSize, 4).ok());

    // A grid that does not fit the sheet is refused rather than printed off
    // the edge of the paper.
    Setup tooBig;
    tooBig.mode = Mode::NUp;
    tooBig.pageSize = QSizeF(mm(210), mm(297));
    tooBig.sheetSize = QSizeF(mm(210), mm(297));
    tooBig.across = 2;
    tooBig.down = 2;
    const Result refused = impose(tooBig, 4);
    QVERIFY(!refused.ok());
    QVERIFY(refused.error.contains(QStringLiteral("does not fit")));

    // A booklet on a sheet smaller than one of its pages, likewise.
    Setup small = bookletSetup(mm(210), mm(297));
    small.sheetSize = QSizeF(mm(100), mm(100));
    QVERIFY(!impose(small, 4).ok());
}

void TestImposition::thePublicationImposesItself()
{
    // The publication carries its own imposition setup, so "impose this" is
    // one call and the window never has to assemble the parameters.
    Publication publication;
    PageSetup setup = publication.setup();
    const Stock *card = stock(QStringLiteral("card-a5-side"));
    QVERIFY(card);
    setup.applyStock(*card);
    publication.setSetup(setup);
    while (publication.pageCount() < 4)
        publication.addPage();

    const Result r = publication.imposition();
    QVERIFY2(r.ok(), qPrintable(r.error));
    QCOMPARE(r.paperCount(), 1);
    QCOMPARE(r.sheets.at(0).pages(), QVector<int>({3, 0}));

    // And it survives being saved and read back: the imposition is part of the
    // publication, not of the session.
    Publication reopened;
    QVERIFY(reopened.loadJson(publication.toJson()));
    QCOMPARE(reopened.setup().stockId, QStringLiteral("card-a5-side"));
    QCOMPARE(reopened.setup().imposition, Mode::SideFoldBooklet);
    QCOMPARE(reopened.imposition().sheets.at(0).pages(), QVector<int>({3, 0}));
}

void TestImposition::theGridIsWorkedOutFromThePaper()
{
    const QSizeF a4(mm(210), mm(297));

    // Ten business cards to a sheet of A4, which is the grid the stock table
    // writes down by hand — worked out here from the two measurements instead.
    QCOMPARE(gridThatFits(QSizeF(mm(85), mm(55)), a4), QSize(2, 5));
    // An Avery L7160 sheet: 2.5 mm between the columns and nothing between the
    // rows, and that gutter is what makes it three across rather than two.
    QCOMPARE(gridThatFits(QSizeF(mm(63.5), mm(38.1)), a4, mm(2.5)), QSize(3, 7));

    // A page the size of the sheet is one up, and a page bigger than the sheet
    // is none: nothing fits, which the caller has to be told rather than given
    // a grid of zero regions.
    QCOMPARE(gridThatFits(a4, a4), QSize(1, 1));
    QCOMPARE(gridThatFits(QSizeF(mm(297), mm(420)), a4), QSize(0, 0));
    // Margins take paper away from the grid.
    QCOMPARE(gridThatFits(QSizeF(mm(85), mm(55)), a4, 0, 0, mm(30), 0), QSize(1, 5));
}

void TestImposition::everyPrintTimeSetupIsOneThatImposes()
{
    // §14.27's list, in its order, is the first nine entries. The toolbar and
    // the Print dialog both build themselves out of this table, so a name
    // missing here is a name missing from both.
    const QStringList specified = {QStringLiteral("Standard"),   QStringLiteral("Book"),
                                   QStringLiteral("Booklet"),    QStringLiteral("N-up"),
                                   QStringLiteral("Tiled"),      QStringLiteral("Gatefold"),
                                   QStringLiteral("Z-fold"),     QStringLiteral("Business card"),
                                   QStringLiteral("Label")};
    QVERIFY(printPresets().size() >= specified.size());
    for (int i = 0; i < specified.size(); ++i)
        QCOMPARE(printPresets().at(i).name, specified.at(i));

    // One page size and one sheet that every setup in the list can do
    // something with: a gate fold's panel, on A4 turned sideways.
    const QSizeF panel(mm(74.25), mm(210));
    const QSizeF sheet(mm(297), mm(210));

    QSet<QString> ids;
    for (const Preset &preset : printPresets()) {
        QVERIFY2(!preset.id.isEmpty(), qPrintable(preset.name));
        QVERIFY2(!ids.contains(preset.id), qPrintable(preset.id));
        ids.insert(preset.id);
        QVERIFY2(printPreset(preset.id) != nullptr, qPrintable(preset.id));

        // A grid and a tiling need a sheet named. A booklet or a fold works
        // its own out from the page, which is what "sheet as set up" leaves
        // them to do, and a top fold's sheet is not the side fold's.
        const bool needsSheet = preset.mode == Mode::NUp || preset.mode == Mode::StepRepeat
            || preset.mode == Mode::Tiled;
        const Setup setup = setupFor(preset, panel, needsSheet ? sheet : QSizeF());
        const Result r = impose(setup, 8);
        QVERIFY2(r.ok(), qPrintable(QStringLiteral("%1: %2").arg(preset.id, r.error)));
        QVERIFY2(!r.sheets.isEmpty(), qPrintable(preset.id));

        // A setup the toolbar can show again: the imposition it produced is
        // recognised as one of these, and as the same mode and fold it asked
        // for. Without that, reopening the preview would show the wrong name
        // against the sheets on screen.
        const Preset *back = printPreset(presetIdFor(setup));
        QVERIFY2(back != nullptr, qPrintable(preset.id));
        QCOMPARE(back->mode, preset.mode);
        if (preset.mode == Mode::Folded)
            QCOMPARE(back->panels, preset.panels);
    }

    // A label sheet has a gutter between its columns; a sheet of business
    // cards is cut, so it has none.
    const Setup label = setupFor(*printPreset(QStringLiteral("label")), panel, sheet);
    const Setup card = setupFor(*printPreset(QStringLiteral("business-card")), panel, sheet);
    QVERIFY(label.gapX > 0);
    QCOMPARE(card.gapX, 0.0);
    // And a poster's tiles overlap, or there is nothing to line them up on.
    QVERIFY(setupFor(*printPreset(QStringLiteral("tiled")), panel, sheet).overlap > 0);
}

void TestImposition::aPrintTimeSetupTakesItsGridFromTheSheet()
{
    const Preset *card = printPreset(QStringLiteral("business-card"));
    QVERIFY(card);
    const QSizeF a4(mm(210), mm(297));

    // Nobody types 2 × 5: the grid is what fits the paper that was chosen.
    const Setup onA4 = setupFor(*card, QSizeF(mm(85), mm(55)), a4);
    QCOMPARE(onA4.across, 2);
    QCOMPARE(onA4.down, 5);
    QCOMPARE(onA4.sheetSize, a4);
    const Result r = impose(onA4, 10);
    QVERIFY2(r.ok(), qPrintable(r.error));
    QCOMPARE(r.sheets.size(), 1);
    QCOMPARE(r.sheets.first().places.size(), 10);

    // Sideways paper is a different grid, and the same arithmetic.
    const Setup sideways =
        setupFor(*card, QSizeF(mm(85), mm(55)), QSizeF(a4.height(), a4.width()));
    QCOMPARE(sideways.across, 3);
    QCOMPARE(sideways.down, 3);

    // A page too big for the chosen sheet keeps the sheet out of it rather
    // than asking for a grid of nothing: one page per sheet, printed.
    const Setup tooBig = setupFor(*card, QSizeF(mm(297), mm(420)), a4);
    QCOMPARE(tooBig.across, 1);
    QCOMPARE(tooBig.down, 1);
    QVERIFY(tooBig.sheetSize.isEmpty());
    QVERIFY2(impose(tooBig, 2).ok(), "a page bigger than the paper still prints");

    // Tiling is the one setup that cannot work a sheet out for itself, and it
    // says so rather than guessing one.
    const Setup untiled = setupFor(*printPreset(QStringLiteral("tiled")), a4, QSizeF());
    const Result refused = impose(untiled, 1);
    QVERIFY(!refused.ok());
    QVERIFY2(refused.error.contains(QStringLiteral("sheet")), qPrintable(refused.error));
}

QTEST_MAIN(TestImposition)
#include "tst_imposition.moc"

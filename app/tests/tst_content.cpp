#include "TestEnvironment.h"

#include "content/Calendar.h"
#include "content/Chart.h"
#include "content/Connector.h"
#include "content/Events.h"
#include "content/Formula.h"
#include "content/Merge.h"
#include "content/Table.h"
#include "content/Toc.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using namespace Content;

/** The structured-content model (parity section F): the table and the
 *  spreadsheet in it, the chart geometry, the calendar, the iCalendar event
 *  store, the merge readers, the contents list and the index, and the
 *  connector router.
 *
 *  The running window's half of section F is in tst_window, and the
 *  publication's half — tables on pages, charts that read them, a merge that
 *  makes 500 records — is in tst_model. This file is the arithmetic: the parts
 *  that have an answer a test can state exactly.
 */
class TestContent : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    // --- the spreadsheet ---
    void columnNamesGoPastZ();
    void referencesParseBothWays();
    void arithmeticFollowsPrecedence();
    void theNineNamedFunctionsWork();
    void textFunctionsWork();
    void aBadFormulaSaysWhichKindOfBad();
    void referencesAreFound();
    void shiftingAFormulaLeavesAbsoluteRefsAlone();

    // --- the table ---
    void aPlainTableIsRuledAndRectangular();
    void insertingRowsShiftsTheFormulasBelow();
    void deletingTheLastRowIsRefused();
    void mergingGathersTheTextAndCoversTheCells();
    void splittingAMergeGivesTheCellsBack();
    void aMergeThatHalfCoversAnotherGrowsToHoldIt();
    void cellGeometryFollowsTheMerges();
    void formulasEvaluateInDependencyOrder();
    void aFormulaLoopIsReportedNotHung();
    void cellFormatsFormatTheirValues();
    void sortLeavesTheHeadingAndRefusesToTearAMerge();
    void autoFitMakesEveryColumnFitItsText();
    void textBecomesATableAndComesBack();
    void autoFormatsColourTheHeadingAndBandTheRows();
    void aFormatCanBeTakenFromATable();
    void aTableSurvivesTheRoundTrip();

    // --- charts ---
    void thePlaceholderHasThreeSeriesOfFour();
    void seriesComeOutOfRowsOrColumns();
    void aChartReadsATablesDisplayedText();
    void aDataRangeCutsTheGrid();
    void columnsAreMeasuredFromZero();
    void stackedColumnsPileUp();
    void aPieSlicesTheWholeCircle();
    void theLegendTakesRoomFromThePlot();
    void swappingTypeKeepsTheData();
    void aChartSurvivesTheRoundTrip();

    // --- calendars ---
    void aMonthHasItsOwnNumberOfWeeks();
    void theWeekStartMovesTheColumns();
    void adjacentMonthsCanBeHidden();
    void eventsAppearUnderTheirDate();
    void weekNumbersAddANarrowColumn();
    void aYearToViewHoldsTwelveMonths();
    void rebuildingKeepsWhatWasTypedIn();

    // --- events and iCalendar ---
    void theThreeTypesAreThere();
    void aNewTypeGetsAColourNobodyElseHas();
    void recurrenceGeneratesOccurrences();
    void icsRoundTripsThroughOurselves();
    void aForeignIcsIsRead();
    void foldedLinesAreUnfolded();
    void somethingThatIsNotIcsIsRefused();
    void easterIsRight();
    void bankHolidaysMoveOffTheWeekend();
    void anInvisibleTypeShowsNothing();

    // --- the merge ---
    void csvWithQuotesAndCommasIsRead();
    void aShortRowIsPaddedNotRefused();
    void tabsAndSemicolonsAreDetected();
    void anHtmlTableIsRead();
    void filtersSelectRecords();
    void anOrRuleWidensTheFilter();
    void recordsSortOnThreeKeys();
    void fieldTokensAreFoundAndSubstituted();
    void aMissingFieldSubstitutesToNothing();
    void pictureAndQrFieldsNameTheirField();
    void mergeDataSurvivesTheRoundTrip();

    // --- contents and index ---
    void theGeneratedStylesAreAdded();
    void aContentsListIsStyledNotFormatted();
    void contentsEntriesGetATabAndALeader();
    void anEmptyContentsListSaysSo();
    void indexEntriesCombineTheirPages();
    void subEntriesSitUnderTheirMainEntry();
    void letterHeadingsGroupTheEntries();
    void anIndexMarkRoundTripsThroughAMark();

    // --- connectors ---
    void everyShapeHasFourPoints();
    void theNearestPointIsFound();
    void aStraightConnectorIsTwoPoints();
    void anElbowTurnsOnceOrTwice();
    void routingCanBeForcedEitherWay();
    void theCornerRadiusNeverFoldsOver();
    void detachingFreesBothEnds();
    void aConnectorSurvivesTheRoundTrip();
};

// --------------------------------------------------------- the spreadsheet ---

void TestContent::columnNamesGoPastZ()
{
    QCOMPARE(Formula::columnName(0), QStringLiteral("A"));
    QCOMPARE(Formula::columnName(25), QStringLiteral("Z"));
    QCOMPARE(Formula::columnName(26), QStringLiteral("AA"));
    QCOMPARE(Formula::columnName(51), QStringLiteral("AZ"));
    QCOMPARE(Formula::columnName(52), QStringLiteral("BA"));
    QCOMPARE(Formula::columnFromName(QStringLiteral("A")), 0);
    QCOMPARE(Formula::columnFromName(QStringLiteral("aa")), 26);
    QCOMPARE(Formula::columnFromName(QStringLiteral("BA")), 52);
    // Every name round-trips, which is the property that matters.
    for (int i = 0; i < 300; ++i)
        QCOMPARE(Formula::columnFromName(Formula::columnName(i)), i);
}

void TestContent::referencesParseBothWays()
{
    Formula::Ref ref;
    QVERIFY(Formula::parseRef(QStringLiteral("B3"), &ref));
    QCOMPARE(ref.row, 2);
    QCOMPARE(ref.column, 1);
    QVERIFY(!ref.absoluteRow);
    QVERIFY(Formula::parseRef(QStringLiteral("$D$12"), &ref));
    QCOMPARE(ref.row, 11);
    QCOMPARE(ref.column, 3);
    QVERIFY(ref.absoluteRow);
    QVERIFY(ref.absoluteColumn);
    QCOMPARE(Formula::refToString(ref), QStringLiteral("$D$12"));
    QVERIFY(!Formula::parseRef(QStringLiteral("B0"), &ref));
    QVERIFY(!Formula::parseRef(QStringLiteral("hello"), &ref));

    Formula::Area area;
    QVERIFY(Formula::parseArea(QStringLiteral("A1:D12"), &area));
    QCOMPARE(area.rows(), 12);
    QCOMPARE(area.columns(), 4);
    // Given backwards, it still means the same rectangle.
    QVERIFY(Formula::parseArea(QStringLiteral("D12:A1"), &area));
    QCOMPARE(area.from.row, 0);
    QCOMPARE(area.to.column, 3);
    QCOMPARE(Formula::areaToString(area), QStringLiteral("A1:D12"));
}

void TestContent::arithmeticFollowsPrecedence()
{
    const auto value = [](const char *source) {
        return Formula::evaluate(QString::fromLatin1(source), nullptr);
    };
    QCOMPARE(value("=2+3*4").number, 14.0);
    QCOMPARE(value("=(2+3)*4").number, 20.0);
    QCOMPARE(value("=2^3^2").number, 512.0); // right-associative
    QCOMPARE(value("=-3+1").number, -2.0);
    QCOMPARE(value("=50%").number, 0.5);
    QCOMPARE(value("=10/4").number, 2.5);
    QVERIFY(value("=1/0").isError());
    QCOMPARE(value("=1/0").text, QStringLiteral("#DIV/0!"));
    QCOMPARE(value("=\"a\" & \"b\"").text, QStringLiteral("ab"));
    QCOMPARE(value("=3>2").number, 1.0);
    QCOMPARE(value("=3<2").number, 0.0);
}

void TestContent::theNineNamedFunctionsWork()
{
    // The nine §9.13's Insert Function split button names, over a column.
    const QVector<double> column = {4, 8, 15, 16, 23, 42};
    const Formula::Lookup lookup = [&column](const Formula::Ref &ref) {
        if (ref.column != 0 || ref.row < 0 || ref.row >= column.size())
            return Formula::Value::empty();
        return Formula::Value::fromNumber(column.at(ref.row));
    };
    const auto value = [&lookup](const char *source) {
        return Formula::evaluate(QString::fromLatin1(source), lookup);
    };
    QCOMPARE(value("=SUM(A1:A6)").number, 108.0);
    QCOMPARE(value("=AVERAGE(A1:A6)").number, 18.0);
    QCOMPARE(value("=COUNT(A1:A6)").number, 6.0);
    QCOMPARE(value("=MIN(A1:A6)").number, 4.0);
    QCOMPARE(value("=MAX(A1:A6)").number, 42.0);
    QCOMPARE(value("=PRODUCT(A1:A3)").number, 480.0);
    QCOMPARE(value("=MEDIAN(A1:A6)").number, 15.5);
    QCOMPARE(value("=ROUND(2.345, 2)").number, 2.35);
    QCOMPARE(value("=IF(A1>3, 10, 20)").number, 10.0);
    QCOMPARE(value("=IF(A1>300, 10, 20)").number, 20.0);
    // A reference with arithmetic after it, which is the case the argument
    // parser has to hand back to the grammar.
    QCOMPARE(value("=A1*2+1").number, 9.0);
    QCOMPARE(value("=SUM(A1:A3)*2").number, 54.0);
    // Every name the split button offers has an implementation and a
    // description, so the menu cannot offer something that is not there.
    for (const QString &name : Formula::functionNames()) {
        QVERIFY2(!Formula::functionHelp(name).isEmpty(), qPrintable(name));
        const Formula::Value result =
            Formula::evaluate(QStringLiteral("=%1(1,2)").arg(name), lookup);
        QVERIFY2(result.text != QLatin1String("#NAME?"), qPrintable(name));
    }
}

void TestContent::textFunctionsWork()
{
    const auto value = [](const char *source) {
        return Formula::evaluate(QString::fromLatin1(source), nullptr);
    };
    QCOMPARE(value("=UPPER(\"abc\")").text, QStringLiteral("ABC"));
    QCOMPARE(value("=LEN(\"abcd\")").number, 4.0);
    QCOMPARE(value("=LEFT(\"abcdef\", 3)").text, QStringLiteral("abc"));
    QCOMPARE(value("=RIGHT(\"abcdef\", 2)").text, QStringLiteral("ef"));
    QCOMPARE(value("=MID(\"abcdef\", 2, 3)").text, QStringLiteral("bcd"));
    QCOMPARE(value("=TRIM(\"  x  \")").text, QStringLiteral("x"));
    QCOMPARE(value("=CONCATENATE(\"a\", \"b\", \"c\")").text, QStringLiteral("abc"));
    QCOMPARE(value("=PERCENT(25, 200)").number, 12.5);
}

void TestContent::aBadFormulaSaysWhichKindOfBad()
{
    const auto value = [](const char *source) {
        return Formula::evaluate(QString::fromLatin1(source), nullptr);
    };
    QCOMPARE(value("=NOPE(1)").text, QStringLiteral("#NAME?"));
    QCOMPARE(value("=1+").text, QStringLiteral("#VALUE!"));
    QCOMPARE(value("=(1+2").text, QStringLiteral("#VALUE!"));
    QCOMPARE(value("=1+\"x\"").text, QStringLiteral("#VALUE!"));
    QCOMPARE(value("=IF(1)").text, QStringLiteral("#VALUE!"));
    // Every error carries a sentence as well as a code: the cell shows one and
    // the hint bar the other.
    QVERIFY(!value("=1/0").detail.isEmpty());
    QVERIFY(!value("=NOPE(1)").detail.isEmpty());
}

void TestContent::referencesAreFound()
{
    QVector<Formula::Ref> refs = Formula::references(QStringLiteral("=A1+B2"));
    QCOMPARE(refs.size(), 2);
    QCOMPARE(refs.at(0).column, 0);
    QCOMPARE(refs.at(1).row, 1);
    // A range is expanded, because the dependency walk needs every cell.
    refs = Formula::references(QStringLiteral("=SUM(A1:B3)"));
    QCOMPARE(refs.size(), 6);
    // A function name that looks like one is not a reference.
    QCOMPARE(Formula::references(QStringLiteral("=SUM(1,2)")).size(), 0);
}

void TestContent::shiftingAFormulaLeavesAbsoluteRefsAlone()
{
    QCOMPARE(Formula::shiftReferences(QStringLiteral("=A1+$B$2"), 2, 0),
             QStringLiteral("=A3+$B$2"));
    QCOMPARE(Formula::shiftReferences(QStringLiteral("=SUM(A1:A4)"), 1, 1),
             QStringLiteral("=SUM(B2:B5)"));
    // A name with digits in it is not shifted.
    QCOMPARE(Formula::shiftReferences(QStringLiteral("=SUM(A1)"), 1, 0),
             QStringLiteral("=SUM(A2)"));
}

// ---------------------------------------------------------------- the table ---

void TestContent::aPlainTableIsRuledAndRectangular()
{
    const Table table = Table::plain(4, 3);
    QCOMPARE(table.rows(), 4);
    QCOMPARE(table.columns(), 3);
    QCOMPARE(table.cells.size(), 4);
    for (const QVector<Cell> &row : table.cells)
        QCOMPARE(row.size(), 3);
    QVERIFY(table.cell(0, 0).borderTop.isSet());
    QCOMPARE(table.size(), QSizeF(3 * 96.0, 4 * 20.0));
    // §9.13's defaults: four rows and three columns.
    QCOMPARE(Table::plain(4, 3).rows(), 4);
}

void TestContent::insertingRowsShiftsTheFormulasBelow()
{
    Table table = Table::plain(4, 2);
    table.mutableCell(0, 0)->setText(QStringLiteral("10"));
    table.mutableCell(1, 0)->setText(QStringLiteral("20"));
    table.mutableCell(3, 0)->formula = QStringLiteral("=SUM(A1:A2)");
    QCOMPARE(table.value(3, 0).number, 30.0);

    table.insertRows(1, 2);
    QCOMPARE(table.rows(), 6);
    // The total was in row 4 and is now in row 6, and it still totals the two
    // numbers — which are now in A1 and A4.
    QCOMPARE(table.cell(5, 0).formula, QStringLiteral("=SUM(A3:A4)"));
    QCOMPARE(table.cell(3, 0).text(), QStringLiteral("20"));
    // The new rows took the formatting of the row above and none of its text.
    QVERIFY(table.cell(1, 0).text().isEmpty());
    QVERIFY(table.cell(1, 0).borderTop.isSet());
}

void TestContent::deletingTheLastRowIsRefused()
{
    Table table = Table::plain(1, 1);
    table.removeRows(0, 1);
    QCOMPARE(table.rows(), 1);
    table.removeColumns(0, 1);
    QCOMPARE(table.columns(), 1);
}

void TestContent::mergingGathersTheTextAndCoversTheCells()
{
    Table table = Table::plain(2, 2);
    table.mutableCell(0, 0)->setText(QStringLiteral("left"));
    table.mutableCell(0, 1)->setText(QStringLiteral("right"));
    QVERIFY(table.mergeCells(0, 0, 0, 1));
    QCOMPARE(table.cell(0, 0).columnSpan, 2);
    QCOMPARE(table.cell(0, 0).rowSpan, 1);
    QVERIFY(table.cell(0, 1).isCovered());
    // Neither cell's words were thrown away.
    QCOMPARE(table.cell(0, 0).text(), QStringLiteral("left\nright"));
    // The grid is still rectangular, which is what every walk over a table
    // relies on.
    QCOMPARE(table.cells.at(0).size(), 2);
    // One cell is not a merge.
    QVERIFY(!table.mergeCells(1, 1, 1, 1));
}

void TestContent::splittingAMergeGivesTheCellsBack()
{
    Table table = Table::plain(3, 3);
    QVERIFY(table.mergeCells(0, 0, 1, 1));
    QCOMPARE(table.cell(0, 0).rowSpan, 2);
    QVERIFY(table.splitCell(0, 0));
    QCOMPARE(table.cell(0, 0).rowSpan, 1);
    QVERIFY(!table.cell(0, 1).isCovered());
    QVERIFY(!table.cell(1, 1).isCovered());
    // A cell that was never merged cannot be unmerged.
    QVERIFY(!table.splitCell(2, 2));

    // Splitting a plain cell into a grid adds lines across the table and
    // merges the rest back, so the table stays the size it was.
    Table grid = Table::plain(2, 2, 100, 20);
    const QSizeF before = grid.size();
    QVERIFY(grid.splitCell(0, 0, 2, 2));
    QCOMPARE(grid.rows(), 3);
    QCOMPARE(grid.columns(), 3);
    QVERIFY(qAbs(grid.size().width() - before.width()) < 0.01);
    QVERIFY(qAbs(grid.size().height() - before.height()) < 0.01);
}

void TestContent::aMergeThatHalfCoversAnotherGrowsToHoldIt()
{
    Table table = Table::plain(3, 3);
    QVERIFY(table.mergeCells(0, 0, 0, 1));
    // This rectangle covers half of the merge above. It has to grow rather
    // than leave a merge with a hole in it.
    QVERIFY(table.mergeCells(0, 1, 1, 2));
    QCOMPARE(table.cell(0, 0).rowSpan, 2);
    QCOMPARE(table.cell(0, 0).columnSpan, 3);
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 3; ++c)
            if (r || c)
                QVERIFY(table.cell(r, c).isCovered());
}

void TestContent::cellGeometryFollowsTheMerges()
{
    Table table = Table::plain(3, 3, 50, 20);
    QCOMPARE(table.cellRect(1, 1), QRectF(50, 20, 50, 20));
    QVERIFY(table.mergeCells(1, 1, 2, 2));
    QCOMPARE(table.cellRect(1, 1), QRectF(50, 20, 100, 40));
    // A covered cell reports its anchor's rectangle, so a click anywhere in a
    // merged cell lands on the same cell.
    QCOMPARE(table.cellRect(2, 2), QRectF(50, 20, 100, 40));
    int row = -1;
    int column = -1;
    QVERIFY(table.cellAt(QPointF(140, 55), &row, &column));
    QCOMPARE(row, 1);
    QCOMPARE(column, 1);
    QVERIFY(!table.cellAt(QPointF(1000, 1000), &row, &column));
    // Scaling to a new size scales every row and column.
    table.scaleTo(QSizeF(300, 120));
    QCOMPARE(table.size(), QSizeF(300, 120));
}

void TestContent::formulasEvaluateInDependencyOrder()
{
    Table table = Table::plain(4, 2);
    table.mutableCell(0, 0)->setText(QStringLiteral("5"));
    table.mutableCell(1, 0)->setText(QStringLiteral("7"));
    // B1 reads A3, which is itself a formula over A1:A2. The order is worked
    // out rather than assumed.
    table.mutableCell(2, 0)->formula = QStringLiteral("=SUM(A1:A2)");
    table.mutableCell(0, 1)->formula = QStringLiteral("=A3*2");
    QCOMPARE(table.value(2, 0).number, 12.0);
    QCOMPARE(table.value(0, 1).number, 24.0);
    QCOMPARE(table.recalculate(), 0);
    // An edit invalidates the cached values.
    table.mutableCell(0, 0)->setText(QStringLiteral("6"));
    QCOMPARE(table.value(0, 1).number, 26.0);
}

void TestContent::aFormulaLoopIsReportedNotHung()
{
    Table table = Table::plain(2, 1);
    table.mutableCell(0, 0)->formula = QStringLiteral("=A2");
    table.mutableCell(1, 0)->formula = QStringLiteral("=A1");
    QCOMPARE(table.value(0, 0).text, QStringLiteral("#CYCLE!"));
    QCOMPARE(table.value(1, 0).text, QStringLiteral("#CYCLE!"));
    QCOMPARE(table.recalculate(), 2);
    // A cell that reads itself is the same answer.
    Table self = Table::plain(1, 1);
    self.mutableCell(0, 0)->formula = QStringLiteral("=A1+1");
    QCOMPARE(self.value(0, 0).text, QStringLiteral("#CYCLE!"));
}

void TestContent::cellFormatsFormatTheirValues()
{
    Table table = Table::plain(1, 1);
    Cell *cell = table.mutableCell(0, 0);
    cell->formula = QStringLiteral("=1/8");
    cell->format = CellFormat::Number;
    cell->decimals = 3;
    QCOMPARE(table.displayText(0, 0), QLocale().toString(0.125, 'f', 3));
    cell->format = CellFormat::Percentage;
    cell->decimals = 1;
    QCOMPARE(table.displayText(0, 0), QLocale().toString(12.5, 'f', 1) + QStringLiteral("%"));

    // A General cell with no formula shows what was typed, zeros and all.
    Table typed = Table::plain(1, 1);
    typed.mutableCell(0, 0)->setText(QStringLiteral("0012"));
    QCOMPARE(typed.displayText(0, 0), QStringLiteral("0012"));
    // And it still counts as a number in a formula, because a table someone
    // has typed into has to add up.
    Table sum = Table::plain(2, 1);
    sum.mutableCell(0, 0)->setText(QStringLiteral("12"));
    sum.mutableCell(1, 0)->formula = QStringLiteral("=A1*2");
    QCOMPARE(sum.value(1, 0).number, 24.0);
    // Unless the cell is formatted as Text, which is the point of that
    // format.
    sum.mutableCell(0, 0)->format = CellFormat::Text;
    QCOMPARE(sum.value(1, 0).text, QStringLiteral("#VALUE!"));
}

void TestContent::sortLeavesTheHeadingAndRefusesToTearAMerge()
{
    Table table = Table::plain(4, 2);
    table.headerRows = 1;
    table.mutableCell(0, 0)->setText(QStringLiteral("Name"));
    table.mutableCell(1, 0)->setText(QStringLiteral("Carol"));
    table.mutableCell(2, 0)->setText(QStringLiteral("alice"));
    table.mutableCell(3, 0)->setText(QStringLiteral("Bob"));
    QVERIFY(table.sortRows({SortKey{0, true, false}}));
    QCOMPARE(table.cell(0, 0).text(), QStringLiteral("Name"));
    QCOMPARE(table.cell(1, 0).text(), QStringLiteral("alice"));
    QCOMPARE(table.cell(2, 0).text(), QStringLiteral("Bob"));
    QCOMPARE(table.cell(3, 0).text(), QStringLiteral("Carol"));

    // Numbers sort as numbers: 9 before 10.
    Table numbers = Table::plain(2, 1);
    numbers.mutableCell(0, 0)->setText(QStringLiteral("10"));
    numbers.mutableCell(1, 0)->setText(QStringLiteral("9"));
    QVERIFY(numbers.sortRows({SortKey{0, true, false}}));
    QCOMPARE(numbers.cell(0, 0).text(), QStringLiteral("9"));

    // A merge in the sort range would be torn apart, so the sort refuses and
    // changes nothing.
    Table merged = Table::plain(3, 2);
    merged.mutableCell(0, 0)->setText(QStringLiteral("z"));
    merged.mergeCells(1, 0, 1, 1);
    QVERIFY(!merged.sortRows({SortKey{0, true, false}}));
    QCOMPARE(merged.cell(0, 0).text(), QStringLiteral("z"));
}

void TestContent::autoFitMakesEveryColumnFitItsText()
{
    Table table = Table::plain(2, 2, 200, 40);
    table.mutableCell(0, 0)->setText(QStringLiteral("i"));
    table.mutableCell(0, 1)->setText(
        QStringLiteral("a much longer piece of text than the other one"));
    table.autoFitToContents();
    QVERIFY2(table.columnWidths.at(1) > table.columnWidths.at(0),
             "the wide column should come out wider than the narrow one");
    QVERIFY(table.columnWidths.at(0) > 0);
    // The rows came down to what the text needs, which is less than 40pt.
    QVERIFY(table.rowHeights.at(0) < 40.0);

    // Typing more into a cell than its row is tall grows the row.
    Table grown = Table::plain(1, 1, 40, 12);
    grown.mutableCell(0, 0)->setText(
        QStringLiteral("several words that will have to wrap onto more than one line"));
    QVERIFY(grown.growRowsToFit());
    QVERIFY(grown.rowHeights.at(0) > 12.0);
}

void TestContent::textBecomesATableAndComesBack()
{
    const QString source = QStringLiteral("Name\tTown\nAlice\tLeeds\nBob\tHull");
    QCOMPARE(detectDelimiter(source), Delimiter::Tab);
    const Table table = tableFromText(source, Delimiter::Tab, 1, 300);
    QCOMPARE(table.rows(), 3);
    QCOMPARE(table.columns(), 2);
    QCOMPARE(table.cell(1, 1).text(), QStringLiteral("Leeds"));
    QCOMPARE(table.size().width(), 300.0);
    QCOMPARE(textFromTable(table, Delimiter::Tab), source);

    // A list with no delimiter becomes a table of the asked-for width.
    const Table list = tableFromText(QStringLiteral("a\nb\nc\nd\ne"), Delimiter::Paragraph, 2);
    QCOMPARE(list.columns(), 2);
    QCOMPARE(list.rows(), 3);
    QCOMPARE(list.cell(2, 1).text(), QString());
    QCOMPARE(detectDelimiter(QStringLiteral("a\nb\nc")), Delimiter::Paragraph);
    // A comma that is not on every line is punctuation, not a delimiter.
    QCOMPARE(detectDelimiter(QStringLiteral("a,b\nc")), Delimiter::Paragraph);
}

void TestContent::autoFormatsColourTheHeadingAndBandTheRows()
{
    // Every preset is there, the first is the plain one the guide names, and
    // each is reachable by name.
    QVERIFY(presetTableFormats().size() >= 10);
    QCOMPARE(presetTableFormats().first().name, QStringLiteral("(Default)"));
    for (const TableFormat &f : presetTableFormats()) {
        QVERIFY(!f.name.isEmpty());
        QVERIFY(f.builtIn);
        QVERIFY(tableFormat(f.name) != nullptr);
    }

    Table table = Table::plain(5, 3);
    const TableFormat *banded = tableFormat(QStringLiteral("Blue Banded"));
    QVERIFY(banded);
    applyTableFormat(table, *banded);
    QCOMPARE(table.formatName, QStringLiteral("Blue Banded"));
    QCOMPARE(table.headerRows, 1);
    QVERIFY(table.cell(0, 0).fill.isSet());
    QCOMPARE(table.cell(0, 0).fill.colour(), banded->headerFill);
    // Alternate body rows take the band colour; the others take none.
    QCOMPARE(table.cell(2, 0).fill.colour(), banded->bandFill);
    QVERIFY(!table.cell(1, 0).fill.isSet());
    // The outer border is heavier than the grid.
    QVERIFY(table.cell(0, 0).borderTop.width > table.cell(2, 0).borderTop.width);

    // A format that rules only its rows leaves the columns unruled.
    Table ledger = Table::plain(3, 3);
    applyTableFormat(ledger, *tableFormat(QStringLiteral("Ledger")));
    QVERIFY(ledger.cell(1, 1).borderBottom.isSet());
    QVERIFY(!ledger.cell(1, 1).borderRight.isSet());
}

void TestContent::aFormatCanBeTakenFromATable()
{
    Table table = Table::plain(4, 2);
    applyTableFormat(table, *tableFormat(QStringLiteral("Green Banded")));
    const TableFormat mine = formatFromTable(table, QStringLiteral("Mine"));
    QCOMPARE(mine.name, QStringLiteral("Mine"));
    QVERIFY(!mine.builtIn);
    QCOMPARE(mine.headerFill, tableFormat(QStringLiteral("Green Banded"))->headerFill);
    QCOMPARE(mine.bandFill, tableFormat(QStringLiteral("Green Banded"))->bandFill);
    // And it survives being written down, which is what "savable" means.
    const TableFormat read = TableFormat::fromJson(mine.toJson());
    QCOMPARE(read.name, mine.name);
    QCOMPARE(read.headerFill, mine.headerFill);
    QCOMPARE(read.gridWidth, mine.gridWidth);
}

void TestContent::aTableSurvivesTheRoundTrip()
{
    Table table = Table::plain(3, 3, 80, 24);
    table.headerRows = 1;
    table.mutableCell(0, 0)->setText(QStringLiteral("Heading"));
    table.mutableCell(1, 0)->setText(QStringLiteral("12"));
    table.mutableCell(2, 0)->formula = QStringLiteral("=A2*2");
    table.mutableCell(1, 1)->format = CellFormat::Currency;
    table.mutableCell(1, 1)->decimals = 2;
    table.mutableCell(1, 2)->verticalAlign = VerticalAlign::Middle;
    table.mergeCells(2, 1, 2, 2);
    applyTableFormat(table, *tableFormat(QStringLiteral("Blue Heading")));

    const Table read = Table::fromJson(table.toJson());
    QCOMPARE(read.rows(), table.rows());
    QCOMPARE(read.columns(), table.columns());
    QCOMPARE(read.headerRows, table.headerRows);
    QCOMPARE(read.formatName, table.formatName);
    QCOMPARE(read.cell(0, 0).text(), QStringLiteral("Heading"));
    QCOMPARE(read.cell(2, 0).formula, QStringLiteral("=A2*2"));
    QCOMPARE(read.value(2, 0).number, 24.0);
    QCOMPARE(read.cell(1, 1).format, CellFormat::Currency);
    QCOMPARE(read.cell(1, 2).verticalAlign, VerticalAlign::Middle);
    QCOMPARE(read.cell(2, 1).columnSpan, 2);
    QVERIFY(read.cell(2, 2).isCovered());
    QCOMPARE(read.cell(0, 0).fill.colour(), table.cell(0, 0).fill.colour());
    QCOMPARE(read.size(), table.size());
    // A truncated file still opens, with a rectangular grid.
    QJsonObject broken = table.toJson();
    broken.remove(QStringLiteral("cells"));
    const Table salvaged = Table::fromJson(broken);
    QCOMPARE(salvaged.cells.size(), salvaged.rows());
    for (const QVector<Cell> &row : salvaged.cells)
        QCOMPARE(row.size(), salvaged.columns());
}

// --------------------------------------------------------------- the charts ---

void TestContent::thePlaceholderHasThreeSeriesOfFour()
{
    const Chart chart = Chart::placeholder();
    const QVector<Series> series = chart.series(nullptr);
    QCOMPARE(series.size(), 3);
    QCOMPARE(series.at(0).name, QStringLiteral("Series 1"));
    QCOMPARE(series.at(0).values.size(), 4);
    QCOMPARE(chart.categories(nullptr).size(), 4);
    QCOMPARE(chart.categories(nullptr).first(), QStringLiteral("1"));
    // Each series gets a colour of its own, from the shared wheel.
    QVERIFY(series.at(0).colour != series.at(1).colour);
    QCOMPARE(series.at(0).colour, Chart::seriesColour(0));
}

void TestContent::seriesComeOutOfRowsOrColumns()
{
    Chart chart = Chart::placeholder();
    QCOMPARE(chart.series(nullptr).size(), 3);
    chart.seriesInRows = false;
    const QVector<Series> columns = chart.series(nullptr);
    // The same grid read down instead of across: four series of three.
    QCOMPARE(columns.size(), 4);
    QCOMPARE(columns.at(0).values.size(), 3);
    QCOMPARE(columns.at(0).name, QStringLiteral("1"));
    QCOMPARE(chart.categories(nullptr).size(), 3);
    QCOMPARE(chart.categories(nullptr).first(), QStringLiteral("Series 1"));

    // Without headers every cell is data and the names are made up.
    chart.seriesInRows = true;
    chart.firstRowIsHeader = false;
    chart.firstColumnIsHeader = false;
    QCOMPARE(chart.series(nullptr).size(), 4);
    QCOMPARE(chart.series(nullptr).at(0).name, QStringLiteral("Series 1"));
}

void TestContent::aChartReadsATablesDisplayedText()
{
    Table table = Table::plain(2, 3);
    table.mutableCell(0, 0)->setText(QStringLiteral("Sales"));
    table.mutableCell(0, 1)->setText(QStringLiteral("10"));
    table.mutableCell(0, 2)->formula = QStringLiteral("=B1*3");
    table.mutableCell(1, 0)->setText(QStringLiteral("Costs"));
    table.mutableCell(1, 1)->setText(QStringLiteral("4"));
    table.mutableCell(1, 2)->setText(QStringLiteral("6"));

    Chart chart;
    chart.sourceTable = QStringLiteral("table-1");
    chart.firstRowIsHeader = false;
    const QVector<Series> series = chart.series(&table);
    QCOMPARE(series.size(), 2);
    QCOMPARE(series.at(0).name, QStringLiteral("Sales"));
    // The formula's result, not its text: a chart of a table reads what the
    // table shows.
    QCOMPARE(series.at(0).values, QVector<double>({10, 30}));
    QCOMPARE(series.at(1).values, QVector<double>({4, 6}));
}

void TestContent::aDataRangeCutsTheGrid()
{
    Chart chart = Chart::placeholder();
    chart.range = QStringLiteral("A1:C3");
    QCOMPARE(chart.grid(nullptr).size(), 3);
    QCOMPARE(chart.grid(nullptr).first().size(), 3);
    const QVector<Series> series = chart.series(nullptr);
    QCOMPARE(series.size(), 2);
    QCOMPARE(series.at(0).values.size(), 2);
    // A range that is not a range is ignored rather than fatal.
    chart.range = QStringLiteral("nonsense");
    QCOMPARE(chart.grid(nullptr).size(), 4);
}

void TestContent::columnsAreMeasuredFromZero()
{
    Chart chart;
    chart.data = {{QString(), QStringLiteral("a"), QStringLiteral("b")},
                  {QStringLiteral("S"), QStringLiteral("40"), QStringLiteral("80")}};
    chart.legend = LegendPosition::None;
    const ChartLayout out =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 400, 200));
    QVERIFY(!out.isEmpty);
    QCOMPARE(out.bars.size(), 2);
    // Both bars sit on the baseline and the 80 is twice as tall as the 40,
    // which is the whole reason a column chart's axis starts at zero.
    QVERIFY(qAbs(out.bars.at(0).rect.bottom() - out.bars.at(1).rect.bottom()) < 0.01);
    const double shorter = out.bars.at(0).rect.height();
    const double taller = out.bars.at(1).rect.height();
    QVERIFY2(qAbs(taller - shorter * 2) < 1.0, "80 should draw twice as tall as 40");
    QVERIFY(out.valueTicks.size() >= 3);
    QCOMPARE(out.categoryTicks.size(), 2);
    QCOMPARE(out.categoryTicks.at(0).label, QStringLiteral("a"));
}

void TestContent::stackedColumnsPileUp()
{
    Chart chart;
    chart.type = ChartType::StackedColumn;
    chart.legend = LegendPosition::None;
    chart.data = {{QString(), QStringLiteral("a")},
                  {QStringLiteral("S1"), QStringLiteral("30")},
                  {QStringLiteral("S2"), QStringLiteral("70")}};
    const ChartLayout out =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 200, 200));
    QCOMPARE(out.bars.size(), 2);
    // One lane, two segments: the second starts where the first ends.
    QCOMPARE(out.bars.at(0).rect.left(), out.bars.at(1).rect.left());
    QVERIFY(qAbs(out.bars.at(0).rect.top() - out.bars.at(1).rect.bottom()) < 0.01);
}

void TestContent::aPieSlicesTheWholeCircle()
{
    Chart chart;
    chart.type = ChartType::Pie;
    chart.legend = LegendPosition::None;
    chart.data = {{QString(), QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")},
                  {QStringLiteral("S"), QStringLiteral("1"), QStringLiteral("1"),
                   QStringLiteral("2")}};
    const ChartLayout out =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 200, 200));
    QCOMPARE(out.slices.size(), 3);
    double total = 0;
    for (const ChartSlice &slice : out.slices)
        total += slice.spanAngle;
    QVERIFY2(qAbs(total + 360.0) < 0.01, "the slices should fill the circle exactly");
    QCOMPARE(out.slices.at(2).fraction, 0.5);
    QVERIFY(out.bars.isEmpty());
    // The plot is square, because a pie is.
    QVERIFY(qAbs(out.plot.width() - out.plot.height()) < 0.01);

    chart.type = ChartType::Doughnut;
    const ChartLayout ring =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 200, 200));
    QVERIFY(ring.holeFraction > 0);
}

void TestContent::theLegendTakesRoomFromThePlot()
{
    Chart chart = Chart::placeholder();
    chart.legend = LegendPosition::None;
    const ChartLayout without =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 400, 200));
    chart.legend = LegendPosition::Right;
    const ChartLayout with =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 400, 200));
    QVERIFY(with.plot.width() < without.plot.width());
    QCOMPARE(with.legend.size(), 3);
    QCOMPARE(with.legend.at(0).text, QStringLiteral("Series 1"));
    QCOMPARE(with.legend.at(0).colour, Chart::seriesColour(0));
    // A legend along the top takes height instead.
    chart.legend = LegendPosition::Top;
    const ChartLayout above =
        layout(chart, chart.series(nullptr), chart.categories(nullptr), QRectF(0, 0, 400, 200));
    QVERIFY(above.plot.height() < without.plot.height());
    QVERIFY(above.legendRect.top() < above.plot.top());
}

void TestContent::swappingTypeKeepsTheData()
{
    // `X9` p. 72: "swapping type keeps the data".
    Chart chart = Chart::placeholder();
    const QVector<Series> before = chart.series(nullptr);
    for (int i = 0; i <= int(ChartType::Mixed); ++i) {
        chart.type = ChartType(i);
        const QVector<Series> after = chart.series(nullptr);
        if (isXY(chart.type)) {
            // An XY chart pairs the first series against the rest, so there is
            // one fewer of them — the figures are the same figures.
            QCOMPARE(after.size(), before.size() - 1);
            QCOMPARE(after.at(0).seconds, before.at(0).values);
            continue;
        }
        QCOMPARE(after.size(), before.size());
        QCOMPARE(after.at(0).values, before.at(0).values);
        // And every type lays out without falling over.
        const ChartLayout out = layout(chart, after, chart.categories(nullptr),
                                       QRectF(0, 0, 300, 200));
        QVERIFY2(!out.plot.isEmpty(), qPrintable(chartTypeName(chart.type)));
    }
    // Every type has a token, a name, and a token that round-trips.
    for (int i = 0; i <= int(ChartType::Mixed); ++i) {
        const ChartType type = ChartType(i);
        bool ok = false;
        QCOMPARE(chartTypeFromToken(chartTypeToken(type), &ok), type);
        QVERIFY(ok);
        QVERIFY(!chartTypeName(type).isEmpty());
    }
}

void TestContent::aChartSurvivesTheRoundTrip()
{
    Chart chart = Chart::placeholder();
    chart.type = ChartType::Area;
    chart.title = QStringLiteral("Takings");
    chart.legend = LegendPosition::Bottom;
    chart.dataLabels = true;
    chart.gridlines = false;
    chart.axisTitles = true;
    chart.valueAxis.title = QStringLiteral("£");
    chart.valueAxis.automatic = false;
    chart.valueAxis.minimum = 10;
    chart.valueAxis.maximum = 90;
    SeriesOverride override;
    override.index = 1;
    override.name = QStringLiteral("Renamed");
    override.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
    override.order = 0;
    chart.overrides.append(override);

    const Chart read = Chart::fromJson(chart.toJson());
    QCOMPARE(read.type, ChartType::Area);
    QCOMPARE(read.title, chart.title);
    QCOMPARE(read.legend, LegendPosition::Bottom);
    QVERIFY(read.dataLabels);
    QVERIFY(!read.gridlines);
    QVERIFY(read.axisTitles);
    QCOMPARE(read.valueAxis.title, QStringLiteral("£"));
    QCOMPARE(read.valueAxis.minimum, 10.0);
    QCOMPARE(read.data, chart.data);
    QCOMPARE(read.overrides.size(), 1);
    QCOMPARE(read.overrides.at(0).name, QStringLiteral("Renamed"));
    // The override took effect: the renamed series plots first.
    QCOMPARE(read.series(nullptr).at(0).name, QStringLiteral("Renamed"));
}

// ------------------------------------------------------------ the calendars ---

void TestContent::aMonthHasItsOwnNumberOfWeeks()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3; // March 2026 starts on a Sunday
    const BuiltCalendar march = build(settings, nullptr, QSizeF(350, 250));
    // A heading row, a row of day names, and the weeks.
    QCOMPARE(march.table.columns(), 7);
    QVERIFY(march.table.rows() >= 2 + 5);
    QCOMPARE(march.table.headerRows, 2);
    // Every day of the month is in there, in the right cell.
    for (int day = 1; day <= 31; ++day) {
        int row = -1;
        int column = -1;
        QVERIFY2(march.cellFor(QDate(2026, 3, day), &row, &column), qPrintable(
                     QStringLiteral("no cell for 2026-03-%1").arg(day)));
        QCOMPARE(march.table.cell(row, column).text().section(QLatin1Char('\n'), 0, 0),
                 QString::number(day));
    }
    // The 1st of March 2026 is a Sunday, so with weeks starting on Monday it
    // is the last column of the first week.
    int row = -1;
    int column = -1;
    march.cellFor(QDate(2026, 3, 1), &row, &column);
    QCOMPARE(column, 6);
    QCOMPARE(march.table.cell(0, 0).text(), QStringLiteral("March 2026"));
    // The heading is one merged cell across the whole width.
    QCOMPARE(march.table.cell(0, 0).columnSpan, 7);
    QCOMPARE(march.table.size(), QSizeF(350, 250));
}

void TestContent::theWeekStartMovesTheColumns()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3;
    settings.weekStart = Qt::Sunday;
    const BuiltCalendar sunday = build(settings, nullptr, QSizeF(350, 250));
    int row = -1;
    int column = -1;
    QVERIFY(sunday.cellFor(QDate(2026, 3, 1), &row, &column));
    QCOMPARE(column, 0);
}

void TestContent::adjacentMonthsCanBeHidden()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 4; // April 2026 starts on a Wednesday
    const BuiltCalendar with = build(settings, nullptr, QSizeF(350, 250));
    QVERIFY(with.dateAt(2, 0).isValid()); // the 30th of March
    QCOMPARE(with.dateAt(2, 0).month(), 3);
    settings.adjacentMonths = false;
    const BuiltCalendar without = build(settings, nullptr, QSizeF(350, 250));
    QVERIFY(!without.dateAt(2, 0).isValid());
    QVERIFY(without.table.cell(2, 0).text().isEmpty());
}

void TestContent::eventsAppearUnderTheirDate()
{
    EventStore store = EventStore::defaults(QStringLiteral("GB"));
    Event one;
    one.date = QDate(2026, 3, 14);
    one.text = QStringLiteral("Deadline");
    one.type = QStringLiteral("Business");
    store.addEvent(one);

    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3;
    const BuiltCalendar built = build(settings, &store, QSizeF(350, 250));
    int row = -1;
    int column = -1;
    QVERIFY(built.cellFor(QDate(2026, 3, 14), &row, &column));
    const QString text = built.table.cell(row, column).text();
    QCOMPARE(text, QStringLiteral("14\nDeadline"));
    // The event's line is in its type's colour, which is what the colour
    // coding is.
    const Cell &cell = built.table.cell(row, column);
    QCOMPARE(cell.paragraphs.size(), 2);
    const Text::CharFormat format = cell.paragraphs.at(1).formatAt(0);
    QVERIFY(format.colour.has_value());
    QCOMPARE(*format.colour, store.type(QStringLiteral("Business"))->colour);
    // And the build said how many paragraphs it put there.
    QCOMPARE(built.day(QDate(2026, 3, 14))->generated, 2);

    // Switching personal events off takes it away again.
    settings.personalEvents = false;
    const BuiltCalendar quiet = build(settings, &store, QSizeF(350, 250));
    QCOMPARE(quiet.table.cell(row, column).text(), QStringLiteral("14"));
}

void TestContent::weekNumbersAddANarrowColumn()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3;
    settings.weekNumbers = true;
    const BuiltCalendar built = build(settings, nullptr, QSizeF(350, 250));
    QCOMPARE(built.table.columns(), 8);
    QVERIFY(built.table.columnWidths.at(0) < built.table.columnWidths.at(1));
    QCOMPARE(built.table.cell(1, 0).text(), QStringLiteral("Wk"));
    QVERIFY(!built.table.cell(2, 0).text().isEmpty());
    // The dates moved one column right.
    int row = -1;
    int column = -1;
    QVERIFY(built.cellFor(QDate(2026, 3, 1), &row, &column));
    QCOMPARE(column, 7);
}

void TestContent::aYearToViewHoldsTwelveMonths()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.layout = CalendarLayout::YearToView;
    const BuiltCalendar built = build(settings, nullptr, QSizeF(800, 560));
    QCOMPARE(built.table.cell(0, 0).text(), QStringLiteral("2026"));
    QCOMPARE(built.table.columns(), 28);
    // Every day of the year is placed exactly once.
    int placed = 0;
    for (const CalendarDay &day : built.days)
        if (!day.adjacent && day.date.year() == 2026)
            ++placed;
    QCOMPARE(placed, QDate(2026, 1, 1).daysInYear());
    for (int month = 1; month <= 12; ++month) {
        int row = -1;
        int column = -1;
        QVERIFY2(built.cellFor(QDate(2026, month, 1), &row, &column),
                 qPrintable(QStringLiteral("no cell for month %1").arg(month)));
    }

    // And a week to view is seven rows of two columns.
    CalendarSettings week = settings;
    week.layout = CalendarLayout::WeekToView;
    week.month = 3;
    const BuiltCalendar seven = build(week, nullptr, QSizeF(400, 300));
    QCOMPARE(seven.table.rows(), 8);
    QCOMPARE(seven.table.columns(), 2);
    QCOMPARE(seven.days.size(), 7);
}

void TestContent::rebuildingKeepsWhatWasTypedIn()
{
    CalendarSettings settings;
    settings.year = 2026;
    settings.month = 3;
    BuiltCalendar built = build(settings, nullptr, QSizeF(350, 250));
    int row = -1;
    int column = -1;
    QVERIFY(built.cellFor(QDate(2026, 3, 14), &row, &column));
    Cell *cell = built.table.mutableCell(row, column);
    QVERIFY(cell);
    cell->paragraphs.append(Text::Paragraph());
    cell->paragraphs.last().text = QStringLiteral("My note");

    // Change the format, not the month: the note stays.
    CalendarSettings changed = settings;
    changed.formatName = QStringLiteral("Bold Month");
    const BuiltCalendar again = rebuild(changed, nullptr, QSizeF(350, 250), built);
    int row2 = -1;
    int column2 = -1;
    QVERIFY(again.cellFor(QDate(2026, 3, 14), &row2, &column2));
    QCOMPARE(again.table.cell(row2, column2).text(), QStringLiteral("14\nMy note"));

    // Change the month: there is no 14th of March in April, so nothing is
    // carried.
    CalendarSettings april = settings;
    april.month = 4;
    const BuiltCalendar next = rebuild(april, nullptr, QSizeF(350, 250), built);
    QVERIFY(next.cellFor(QDate(2026, 4, 14), &row2, &column2));
    QCOMPARE(next.table.cell(row2, column2).text(), QStringLiteral("14"));
}

// -------------------------------------------------- the events and iCalendar ---

void TestContent::theThreeTypesAreThere()
{
    const EventStore store = EventStore::defaults(QStringLiteral("GB"));
    QVERIFY(store.type(QStringLiteral("Business")));
    QVERIFY(store.type(QStringLiteral("Personal")));
    QVERIFY(store.type(QStringLiteral("World")));
    // Each colour-coded, and each a different colour.
    QVERIFY(store.type(QStringLiteral("Business"))->colour.isSet());
    QVERIFY(store.type(QStringLiteral("Business"))->colour
            != store.type(QStringLiteral("Personal"))->colour);
    // And a holiday list, off by default as §9.15 says.
    const EventType *holidays = store.type(QStringLiteral("Public Holidays"));
    QVERIFY(holidays);
    QVERIFY(holidays->holidays);
    QVERIFY(!holidays->visible);
    QCOMPARE(holidays->region, QStringLiteral("GB"));
}

void TestContent::aNewTypeGetsAColourNobodyElseHas()
{
    EventStore store = EventStore::defaults();
    EventType mine;
    mine.name = QStringLiteral("Band practice");
    QVERIFY(store.setType(mine));
    const EventType *added = store.type(QStringLiteral("Band practice"));
    QVERIFY(added);
    QVERIFY(added->colour.isSet());
    for (const EventType &other : store.types())
        if (other.name != added->name)
            QVERIFY(other.colour != added->colour);
    // An unnamed type is refused.
    QVERIFY(!store.setType(EventType()));
    // Removing a type takes its events with it.
    Event e;
    e.date = QDate(2026, 5, 1);
    e.text = QStringLiteral("rehearsal");
    e.type = QStringLiteral("Band practice");
    store.addEvent(e);
    QCOMPARE(store.on(QDate(2026, 5, 1)).size(), 1);
    QVERIFY(store.removeType(QStringLiteral("Band practice")));
    QCOMPARE(store.on(QDate(2026, 5, 1)).size(), 0);
}

void TestContent::recurrenceGeneratesOccurrences()
{
    EventStore store = EventStore::defaults();
    Event annual;
    annual.date = QDate(1980, 6, 9);
    annual.text = QStringLiteral("Birthday");
    annual.type = QStringLiteral("Personal");
    annual.recurrence = Recurrence::Annually;
    store.addEvent(annual);
    QCOMPARE(store.on(QDate(2026, 6, 9)).size(), 1);
    QCOMPARE(store.on(QDate(2026, 6, 10)).size(), 0);
    // Not before it started.
    QCOMPARE(store.on(QDate(1979, 6, 9)).size(), 0);

    Event weekly;
    weekly.date = QDate(2026, 1, 5); // a Monday
    weekly.text = QStringLiteral("Standup");
    weekly.type = QStringLiteral("Business");
    weekly.recurrence = Recurrence::Weekly;
    weekly.until = QDate(2026, 1, 26);
    store.addEvent(weekly);
    QCOMPARE(store.occurrences(QDate(2026, 1, 1), QDate(2026, 2, 28)).size(), 4);
    QCOMPARE(store.on(QDate(2026, 1, 12)).size(), 1);
    QCOMPARE(store.on(QDate(2026, 2, 2)).size(), 0); // past the end

    Event monthly;
    monthly.date = QDate(2026, 1, 31);
    monthly.text = QStringLiteral("Rent");
    monthly.recurrence = Recurrence::Monthly;
    store.addEvent(monthly);
    // The 31st in a month with 30 days does not happen.
    QCOMPARE(store.on(QDate(2026, 3, 31)).size(), 1);
    QCOMPARE(store.on(QDate(2026, 4, 30)).size(), 0);
}

void TestContent::icsRoundTripsThroughOurselves()
{
    EventStore store = EventStore::defaults();
    Event one;
    one.date = QDate(2026, 7, 4);
    one.text = QStringLiteral("Summer party; bring, a plate");
    one.type = QStringLiteral("Personal");
    const QString uid = store.addEvent(one);
    Event two;
    two.date = QDate(2026, 9, 1);
    two.text = QStringLiteral("Conference");
    two.type = QStringLiteral("Business");
    two.recurrence = Recurrence::Annually;
    store.addEvent(two);

    const QString ics = store.toIcs();
    QVERIFY(ics.startsWith(QStringLiteral("BEGIN:VCALENDAR")));
    QVERIFY(ics.contains(QStringLiteral("VERSION:2.0")));
    QVERIFY(ics.contains(QStringLiteral("DTSTART;VALUE=DATE:20260704")));
    QVERIFY(ics.contains(QStringLiteral("FREQ=YEARLY")));
    // The semicolon and comma in the summary are escaped, as RFC 5545 asks.
    QVERIFY(ics.contains(QStringLiteral("Summer party\\; bring\\, a plate")));

    EventStore read;
    QString error;
    QCOMPARE(read.fromIcs(ics, QString(), &error), 2);
    QVERIFY(error.isEmpty());
    const Event *back = read.event(uid);
    QVERIFY(back);
    QCOMPARE(back->date, QDate(2026, 7, 4));
    QCOMPARE(back->text, QStringLiteral("Summer party; bring, a plate"));
    // The file's own categories put the events back in the right types.
    QCOMPARE(back->type, QStringLiteral("Personal"));
    QVERIFY(read.type(QStringLiteral("Business")));
    QCOMPARE(read.on(QDate(2027, 9, 1)).size(), 1);
    // Reading the same file twice updates rather than duplicates, because the
    // UID travels with the event.
    QCOMPARE(read.fromIcs(ics, QString(), &error), 2);
    QCOMPARE(read.events().size(), 2);
}

void TestContent::aForeignIcsIsRead()
{
    // A minimal document of the kind another client writes: CRLF, a
    // DATE-TIME start, and no categories.
    const QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\n"
        "VERSION:2.0\r\n"
        "PRODID:-//Example//EN\r\n"
        "X-WR-CALNAME:Work\r\n"
        "BEGIN:VEVENT\r\n"
        "UID:abc-123\r\n"
        "DTSTART:20261225T090000Z\r\n"
        "DTEND:20261225T100000Z\r\n"
        "SUMMARY:Christmas lunch\r\n"
        "END:VEVENT\r\n"
        "END:VCALENDAR\r\n");
    EventStore store;
    QString error;
    QCOMPARE(store.fromIcs(ics, QString(), &error), 1);
    // The file named itself, so that is the type the events went into.
    QVERIFY(store.type(QStringLiteral("Work")));
    const Event *e = store.event(QStringLiteral("abc-123"));
    QVERIFY(e);
    QCOMPARE(e->date, QDate(2026, 12, 25));
    QCOMPARE(e->text, QStringLiteral("Christmas lunch"));
    QCOMPARE(e->type, QStringLiteral("Work"));
    // Or into the type the caller names.
    EventStore named;
    QCOMPARE(named.fromIcs(ics, QStringLiteral("Imported"), &error), 1);
    QCOMPARE(named.events().first().type, QStringLiteral("Imported"));
}

void TestContent::foldedLinesAreUnfolded()
{
    const QString ics = QStringLiteral(
        "BEGIN:VCALENDAR\r\n"
        "BEGIN:VEVENT\r\n"
        "UID:folded\r\n"
        "DTSTART;VALUE=DATE:20260401\r\n"
        "SUMMARY:A summary long enough that a conforming writer would have fol\r\n"
        " ded it onto a second line\r\n"
        "END:VEVENT\r\n"
        "END:VCALENDAR\r\n");
    EventStore store;
    QCOMPARE(store.fromIcs(ics), 1);
    QCOMPARE(store.events().first().text,
             QStringLiteral("A summary long enough that a conforming writer would have "
                            "folded it onto a second line"));
    // And a summary that long comes back out folded, which is the other half
    // of the same rule.
    const QString written = store.toIcs();
    for (const QString &line : written.split(QStringLiteral("\r\n")))
        QVERIFY2(line.size() <= 75, qPrintable(line));
}

void TestContent::somethingThatIsNotIcsIsRefused()
{
    EventStore store;
    QString error;
    QCOMPARE(store.fromIcs(QStringLiteral("Dear diary,\n"), QString(), &error), 0);
    QVERIFY(!error.isEmpty());
    QVERIFY(store.events().isEmpty());
    // An iCalendar file with no usable events says that instead.
    error.clear();
    QCOMPARE(store.fromIcs(QStringLiteral("BEGIN:VCALENDAR\r\nEND:VCALENDAR\r\n"), QString(),
                           &error),
             0);
    QVERIFY(error.contains(QStringLiteral("no events")));
}

void TestContent::easterIsRight()
{
    // The published dates. If the computus is wrong, Good Friday and Easter
    // Monday are wrong with it, and a calendar that is wrong about a bank
    // holiday is worse than one that does not show them.
    QCOMPARE(easterSunday(2024), QDate(2024, 3, 31));
    QCOMPARE(easterSunday(2025), QDate(2025, 4, 20));
    QCOMPARE(easterSunday(2026), QDate(2026, 4, 5));
    QCOMPARE(easterSunday(2027), QDate(2027, 3, 28));
    QCOMPARE(easterSunday(2030), QDate(2030, 4, 21));
    QCOMPARE(easterSunday(2000), QDate(2000, 4, 23));
    QCOMPARE(easterSunday(1900), QDate(1900, 4, 15));
}

void TestContent::bankHolidaysMoveOffTheWeekend()
{
    const QVector<Event> gb = publicHolidays(QStringLiteral("GB"), 2026);
    QVERIFY(gb.size() >= 8);
    const auto find = [&gb](const QString &name) {
        for (const Event &e : gb)
            if (e.text == name)
                return e.date;
        return QDate();
    };
    QCOMPARE(find(QStringLiteral("Good Friday")), QDate(2026, 4, 3));
    QCOMPARE(find(QStringLiteral("Easter Monday")), QDate(2026, 4, 6));
    // The first Monday in May 2026 is the 4th; the last is the 25th.
    QCOMPARE(find(QStringLiteral("Early May Bank Holiday")), QDate(2026, 5, 4));
    QCOMPARE(find(QStringLiteral("Spring Bank Holiday")), QDate(2026, 5, 25));
    QCOMPARE(find(QStringLiteral("Summer Bank Holiday")), QDate(2026, 8, 31));
    // Christmas Day 2027 is a Saturday, so the holiday moves to the Monday.
    const QVector<Event> y2027 = publicHolidays(QStringLiteral("GB"), 2027);
    for (const Event &e : y2027)
        if (e.text == QLatin1String("Christmas Day"))
            QCOMPARE(e.date, QDate(2027, 12, 27));
    // Every region we offer has a name and some holidays.
    for (const QString &region : holidayRegions()) {
        QVERIFY(!holidayRegionName(region).isEmpty());
        QVERIFY2(!publicHolidays(region, 2026).isEmpty(), qPrintable(region));
    }
    QVERIFY(holidayRegions().contains(defaultHolidayRegion()));
}

void TestContent::anInvisibleTypeShowsNothing()
{
    EventStore store = EventStore::defaults(QStringLiteral("GB"));
    Event e;
    e.date = QDate(2026, 4, 1);
    e.text = QStringLiteral("Something");
    e.type = QStringLiteral("Business");
    store.addEvent(e);
    QCOMPARE(store.on(QDate(2026, 4, 1)).size(), 1);
    store.setTypeVisible(QStringLiteral("Business"), false);
    QCOMPARE(store.on(QDate(2026, 4, 1)).size(), 0);

    // Switching the holiday type on generates the holidays with no events
    // stored at all, which is the point of generating them.
    QCOMPARE(store.on(QDate(2026, 4, 3)).size(), 0);
    store.setTypeVisible(QStringLiteral("Public Holidays"), true);
    const QVector<Event> good = store.on(QDate(2026, 4, 3));
    QCOMPARE(good.size(), 1);
    QCOMPARE(good.first().text, QStringLiteral("Good Friday"));
    QVERIFY(good.first().holiday);
    QCOMPARE(store.colourOf(good.first()),
             store.type(QStringLiteral("Public Holidays"))->colour);
    // And they are not written out to a `.ics` — they are not ours to export.
    QVERIFY(!store.toIcs().contains(QStringLiteral("Good Friday")));

    // The whole store survives the round trip.
    const EventStore read = EventStore::fromJson(store.toJson());
    QCOMPARE(read.types().size(), store.types().size());
    QCOMPARE(read.events().size(), store.events().size());
    QVERIFY(read.type(QStringLiteral("Public Holidays"))->visible);
    QVERIFY(!read.type(QStringLiteral("Business"))->visible);
}

// ------------------------------------------------------------- the merge ---

void TestContent::csvWithQuotesAndCommasIsRead()
{
    const QString csv = QStringLiteral(
        "Name,Address,Photo\n"
        "\"Smith, Alice\",\"12 High Street\nLeeds\",alice.jpg\n"
        "Bob \"Robert\" Jones,,bob.jpg\n");
    const MergeData data = parseDelimited(csv, Delimiter::Comma);
    QCOMPARE(data.fields, QStringList({QStringLiteral("Name"), QStringLiteral("Address"),
                                       QStringLiteral("Photo")}));
    QCOMPARE(data.recordCount(), 2);
    // A quoted field keeps its comma and its newline.
    QCOMPARE(data.value(0, QStringLiteral("Name")), QStringLiteral("Smith, Alice"));
    QCOMPARE(data.value(0, QStringLiteral("Address")),
             QStringLiteral("12 High Street\nLeeds"));
    QCOMPARE(data.value(1, QStringLiteral("Address")), QString());
    QCOMPARE(data.value(1, QStringLiteral("Photo")), QStringLiteral("bob.jpg"));
    // Every record is selected and every field included to begin with.
    QCOMPARE(data.selectedCount(), 2);
    QCOMPARE(data.includedFields().size(), 3);
    // A field name is matched without regard to case, because a CSV's header
    // row is whatever somebody typed.
    QCOMPARE(data.fieldIndex(QStringLiteral("name")), 0);
}

void TestContent::aShortRowIsPaddedNotRefused()
{
    const MergeData data =
        parseDelimited(QStringLiteral("A,B,C\n1,2\n3,4,5\n"), Delimiter::Comma);
    QCOMPARE(data.recordCount(), 2);
    QCOMPARE(data.records.at(0).size(), 3);
    QCOMPARE(data.value(0, QStringLiteral("C")), QString());
}

void TestContent::tabsAndSemicolonsAreDetected()
{
    const MergeData tabs =
        parseDelimited(QStringLiteral("A\tB\n1\t2\n"), Delimiter::Paragraph);
    QCOMPARE(tabs.fieldCount(), 2);
    QCOMPARE(tabs.source.delimiter, Delimiter::Tab);
    const MergeData semis =
        parseDelimited(QStringLiteral("A;B\n1;2\n"), Delimiter::Paragraph);
    QCOMPARE(semis.fieldCount(), 2);
    QCOMPARE(semis.source.delimiter, Delimiter::Semicolon);

    // And from a real file, which is the path the dialog takes.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("people.csv"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("Name,Town\nAlice,Leeds\n");
    file.close();
    QString error;
    const MergeData read = readDelimited(path, Delimiter::Paragraph, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(read.recordCount(), 1);
    QCOMPARE(read.source.kind, SourceKind::Delimited);
    QCOMPARE(read.source.path, path);
    QVERIFY(!read.source.describe().isEmpty());
    // A file that is not there says so.
    error.clear();
    readDelimited(dir.filePath(QStringLiteral("nope.csv")), Delimiter::Comma, &error);
    QVERIFY(!error.isEmpty());
}

void TestContent::anHtmlTableIsRead()
{
    const QString html = QStringLiteral(
        "<html><body><p>before</p>"
        "<table><tr><th>Name</th><th>Score</th></tr>"
        "<tr><td>Alice</td><td>10</td></tr>"
        "<tr><td><b>Bob</b></td><td>8&nbsp;&amp;&nbsp;a half</td></tr></table>"
        "<table><tr><td>x</td></tr><tr><td>y</td></tr></table>"
        "</body></html>");
    QString error;
    const MergeData first = parseHtmlTable(html, 0, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QCOMPARE(first.fields, QStringList({QStringLiteral("Name"), QStringLiteral("Score")}));
    QCOMPARE(first.recordCount(), 2);
    // The tags inside a cell are stripped and the entities decoded.
    QCOMPARE(first.value(1, QStringLiteral("Name")), QStringLiteral("Bob"));
    QCOMPARE(first.value(1, QStringLiteral("Score")), QStringLiteral("8 & a half"));
    // A second table, with no `th`, takes its first row as the field names.
    const MergeData second = parseHtmlTable(html, 1, &error);
    QCOMPARE(second.fields, QStringList({QStringLiteral("x")}));
    QCOMPARE(second.recordCount(), 1);
    // A table that is not there says so.
    error.clear();
    parseHtmlTable(html, 9, &error);
    QVERIFY(!error.isEmpty());
}

void TestContent::filtersSelectRecords()
{
    MergeData data = parseDelimited(
        QStringLiteral("Name,Town,Spend\nAlice,Leeds,120\nBob,Hull,80\nCarol,Leeds,40\n"),
        Delimiter::Comma);
    FilterRule leeds;
    leeds.field = QStringLiteral("Town");
    leeds.op = FilterOp::Equals;
    leeds.value = QStringLiteral("leeds");
    QCOMPARE(applyFilter(data, {leeds}), 2);
    QVERIFY(data.selected.at(0));
    QVERIFY(!data.selected.at(1));

    // And narrowed with And: Leeds *and* more than a hundred.
    FilterRule spend;
    spend.field = QStringLiteral("Spend");
    spend.op = FilterOp::GreaterThan;
    spend.value = QStringLiteral("100");
    QCOMPARE(applyFilter(data, {leeds, spend}), 1);
    QCOMPARE(data.selectedRecords(), QVector<int>({0}));

    // No rules means everybody.
    QCOMPARE(applyFilter(data, {}), 3);
    // Every operator has a token and a name, and the tokens round-trip.
    for (int i = 0; i <= int(FilterOp::IsNotEmpty); ++i) {
        const FilterOp op = FilterOp(i);
        QCOMPARE(filterOpFromToken(filterOpToken(op)), op);
        QVERIFY(!filterOpName(op).isEmpty());
    }
}

void TestContent::anOrRuleWidensTheFilter()
{
    MergeData data = parseDelimited(
        QStringLiteral("Name,Town\nAlice,Leeds\nBob,Hull\nCarol,York\n"), Delimiter::Comma);
    FilterRule leeds;
    leeds.field = QStringLiteral("Town");
    leeds.value = QStringLiteral("Leeds");
    FilterRule hull;
    hull.field = QStringLiteral("Town");
    hull.value = QStringLiteral("Hull");
    hull.orWithPrevious = true;
    QCOMPARE(applyFilter(data, {leeds, hull}), 2);
    QVERIFY(data.selected.at(0));
    QVERIFY(data.selected.at(1));
    QVERIFY(!data.selected.at(2));

    FilterRule empty;
    empty.field = QStringLiteral("Name");
    empty.op = FilterOp::IsEmpty;
    QCOMPARE(applyFilter(data, {empty}), 0);
    data.selectAll(true);
    QCOMPARE(data.selectedCount(), 3);
    data.toggleSelection();
    QCOMPARE(data.selectedCount(), 0);
}

void TestContent::recordsSortOnThreeKeys()
{
    MergeData data = parseDelimited(
        QStringLiteral("Town,Name,Spend\nLeeds,Bob,9\nHull,Alice,10\nLeeds,Alice,2\n"),
        Delimiter::Comma);
    QVERIFY(sortRecords(data, {SortKey{0, true, false}, SortKey{1, true, false}}));
    QCOMPARE(data.value(0, QStringLiteral("Town")), QStringLiteral("Hull"));
    QCOMPARE(data.value(1, QStringLiteral("Name")), QStringLiteral("Alice"));
    QCOMPARE(data.value(2, QStringLiteral("Name")), QStringLiteral("Bob"));
    // Numbers sort as numbers, descending.
    QVERIFY(sortRecords(data, {SortKey{2, false, true}}));
    QCOMPARE(data.value(0, QStringLiteral("Spend")), QStringLiteral("10"));
    QCOMPARE(data.value(2, QStringLiteral("Spend")), QStringLiteral("2"));
}

void TestContent::fieldTokensAreFoundAndSubstituted()
{
    const MergeData data = parseDelimited(
        QStringLiteral("Name,Town\nAlice,Leeds\n"), Delimiter::Comma);
    QCOMPARE(fieldToken(QStringLiteral("Name")), QStringLiteral("«Name»"));
    const QString letter = QStringLiteral("Dear «Name» of «Town», hello «Name».");
    QCOMPARE(fieldsIn(letter), QStringList({QStringLiteral("Name"), QStringLiteral("Town"),
                                            QStringLiteral("Name")}));
    QCOMPARE(substituteFields(letter, data, 0),
             QStringLiteral("Dear Alice of Leeds, hello Alice."));
    // Text with no fields comes back unchanged.
    QCOMPARE(substituteFields(QStringLiteral("plain"), data, 0), QStringLiteral("plain"));
}

void TestContent::aMissingFieldSubstitutesToNothing()
{
    const MergeData data =
        parseDelimited(QStringLiteral("Name\nAlice\n"), Delimiter::Comma);
    // A printed letter must not say «Surname».
    QCOMPARE(substituteFields(QStringLiteral("«Name» «Surname»"), data, 0),
             QStringLiteral("Alice "));
    // Nor must one for a record that is not there.
    QCOMPARE(substituteFields(QStringLiteral("«Name»"), data, 99), QString());
}

void TestContent::pictureAndQrFieldsNameTheirField()
{
    QCOMPARE(mergeSource(QStringLiteral("Photo")), QStringLiteral("merge:Photo"));
    QCOMPARE(mergeSourceField(QStringLiteral("merge:Photo")), QStringLiteral("Photo"));
    QCOMPARE(mergeSourceField(QStringLiteral("/home/jan/cat.jpg")), QString());
    QCOMPARE(mergeSourceField(QStringLiteral("asset:abc")), QString());
}

void TestContent::mergeDataSurvivesTheRoundTrip()
{
    MergeData data = parseDelimited(
        QStringLiteral("Name,Town\nAlice,Leeds\nBob,Hull\n"), Delimiter::Comma);
    data.selected[1] = false;
    data.included[1] = false;
    const MergeData read = MergeData::fromJson(data.toJson());
    QCOMPARE(read.fields, data.fields);
    QCOMPARE(read.records, data.records);
    QCOMPARE(read.selectedCount(), 1);
    QCOMPARE(read.includedFields(), QStringList({QStringLiteral("Name")}));
    QCOMPARE(read.source.kind, SourceKind::Delimited);
    QCOMPARE(read.source.delimiter, Delimiter::Comma);

    // A build without Qt SQL says so rather than failing silently; a build
    // with it lists its drivers.
    QString error;
    if (databaseSupported()) {
        QVERIFY(!databaseDrivers().isEmpty());
        databaseTables(QStringLiteral("/nowhere/at/all.db"), &error);
        QVERIFY(!error.isEmpty());
    } else {
        readDatabase(QStringLiteral("x.db"), QString(), &error);
        QVERIFY(error.contains(QStringLiteral("no database support")));
    }
    // Re-reading a source with nothing in it says so instead of pretending.
    error.clear();
    reread(DataSource(), &error);
    QVERIFY(!error.isEmpty());
}

// ------------------------------------------------- the contents and index ---

void TestContent::theGeneratedStylesAreAdded()
{
    Text::StyleSheet sheet = Text::StyleSheet::withDefaults();
    const int added = addGeneratedStyles(sheet);
    QVERIFY(added > 0);
    QVERIFY(sheet.contains(contentsTitleStyle()));
    for (int level = 1; level <= 6; ++level)
        QVERIFY2(sheet.contains(contentsStyle(level)), qPrintable(contentsStyle(level)));
    QVERIFY(sheet.contains(indexTitleStyle()));
    QVERIFY(sheet.contains(indexEntryStyle(1)));
    QVERIFY(sheet.contains(indexEntryStyle(2)));
    // Adding them twice adds nothing: a publication opened again must not
    // collect six more contents styles.
    QCOMPARE(addGeneratedStyles(sheet), 0);
    // Each level is further in than the one before, which is the whole visual
    // grammar of a contents list.
    QVERIFY(sheet.resolveStylePara(contentsStyle(2)).indentLeft
            > sheet.resolveStylePara(contentsStyle(1)).indentLeft);
}

void TestContent::aContentsListIsStyledNotFormatted()
{
    QVector<TocEntry> entries;
    entries.append({QStringLiteral("Chapter One"), 1, QStringLiteral("3"), {}, 0, 2});
    entries.append({QStringLiteral("A section"), 2, QStringLiteral("4"), {}, 0, 3});
    TocSettings settings;
    const Text::Story story =
        buildContents(entries, settings, QStringLiteral("toc"), 300.0);
    QCOMPARE(story.paragraphs.size(), 3); // the title and two entries
    QCOMPARE(story.paragraphs.at(0).style, contentsTitleStyle());
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("Contents"));
    QCOMPARE(story.paragraphs.at(1).style, contentsStyle(1));
    QCOMPARE(story.paragraphs.at(2).style, contentsStyle(2));
    // No local character formatting anywhere: changing the style definition is
    // how a contents list is restyled (`X5` p. 165).
    for (const Text::Paragraph &p : story.paragraphs)
        for (const Text::Run &run : p.runs)
            QVERIFY(run.format.isEmpty());

    // The title can be left out.
    settings.includeTitle = false;
    QCOMPARE(buildContents(entries, settings, QStringLiteral("toc"), 300.0)
                 .paragraphs.size(),
             2);
}

void TestContent::contentsEntriesGetATabAndALeader()
{
    QVector<TocEntry> entries;
    entries.append({QStringLiteral("Chapter One"), 1, QStringLiteral("iv"), {}, 0, 3});
    TocSettings settings;
    settings.includeTitle = false;
    const Text::Story story =
        buildContents(entries, settings, QStringLiteral("toc"), 400.0);
    const Text::Paragraph &p = story.paragraphs.first();
    QCOMPARE(p.text, QStringLiteral("Chapter One\tiv"));
    QVERIFY(p.format.tabs.has_value());
    QCOMPARE(p.format.tabs->size(), 1);
    QCOMPARE(p.format.tabs->first().kind, Text::TabKind::Right);
    QCOMPARE(p.format.tabs->first().leader, QLatin1Char('.'));
    QCOMPARE(p.format.tabs->first().position, 400.0);

    // No leader when it is switched off, and no number when numbers are.
    settings.leaders = false;
    const Text::Story plain =
        buildContents(entries, settings, QStringLiteral("toc"), 400.0);
    QVERIFY(plain.paragraphs.first().format.tabs->first().leader.isNull());
    settings.pageNumbers = false;
    const Text::Story bare =
        buildContents(entries, settings, QStringLiteral("toc"), 400.0);
    QCOMPARE(bare.paragraphs.first().text, QStringLiteral("Chapter One"));
    QVERIFY(!bare.paragraphs.first().format.tabs.has_value());
}

void TestContent::anEmptyContentsListSaysSo()
{
    TocSettings settings;
    const Text::Story story = buildContents({}, settings, QStringLiteral("toc"), 300.0);
    // The title, and a line saying why there is nothing under it.
    QCOMPARE(story.paragraphs.size(), 2);
    QVERIFY(story.paragraphs.at(1).text.contains(QStringLiteral("No headings")));

    // The default style mapping picks the publication's heading styles up.
    const Text::StyleSheet sheet = Text::StyleSheet::withDefaults();
    const TocSettings guessed = TocSettings::forStyles(sheet);
    for (const Text::Style &style : sheet.styles()) {
        if (style.kind != Text::StyleKind::Paragraph)
            continue;
        if (style.name.startsWith(QStringLiteral("Heading")))
            QVERIFY2(guessed.levels.contains(style.name), qPrintable(style.name));
    }
}

void TestContent::indexEntriesCombineTheirPages()
{
    QVector<IndexEntry> entries;
    IndexEntry cats;
    cats.main = QStringLiteral("Cats");
    cats.pages = {3};
    cats.pageNumbers = {QStringLiteral("4")};
    entries.append(cats);
    IndexEntry again;
    again.main = QStringLiteral("Cats");
    again.pages = {8};
    again.pageNumbers = {QStringLiteral("9")};
    entries.append(again);
    IndexEntry same;
    same.main = QStringLiteral("cats"); // the same term, differently cased
    same.pages = {3};
    same.pageNumbers = {QStringLiteral("4")};
    entries.append(same);

    IndexSettings settings;
    settings.letterHeadings = false;
    const Text::Story story = buildIndex(entries, settings, QStringLiteral("ix"), 200.0);
    QCOMPARE(story.paragraphs.size(), 2); // the title and one entry
    QCOMPARE(story.paragraphs.at(1).text, QStringLiteral("Cats  4, 9"));
    QCOMPARE(story.paragraphs.at(1).style, indexEntryStyle(1));

    // Without combining, each mark is its own line.
    settings.combinePageNumbers = false;
    QCOMPARE(buildIndex(entries, settings, QStringLiteral("ix"), 200.0).paragraphs.size(), 4);
}

void TestContent::subEntriesSitUnderTheirMainEntry()
{
    QVector<IndexEntry> entries;
    IndexEntry tabby;
    tabby.main = QStringLiteral("Cats");
    tabby.sub = QStringLiteral("tabby");
    tabby.pageNumbers = {QStringLiteral("5")};
    entries.append(tabby);
    IndexEntry siamese;
    siamese.main = QStringLiteral("Cats");
    siamese.sub = QStringLiteral("Siamese");
    siamese.pageNumbers = {QStringLiteral("7")};
    entries.append(siamese);

    IndexSettings settings;
    settings.includeTitle = false;
    settings.letterHeadings = false;
    const Text::Story story = buildIndex(entries, settings, QStringLiteral("ix"), 200.0);
    // "You must include a main entry for each sub-entry" — printed once.
    QCOMPARE(story.paragraphs.size(), 3);
    QCOMPARE(story.paragraphs.at(0).text, QStringLiteral("Cats"));
    QCOMPARE(story.paragraphs.at(0).style, indexEntryStyle(1));
    QCOMPARE(story.paragraphs.at(1).text, QStringLiteral("Siamese  7"));
    QCOMPARE(story.paragraphs.at(1).style, indexEntryStyle(2));
    QCOMPARE(story.paragraphs.at(2).text, QStringLiteral("tabby  5"));
}

void TestContent::letterHeadingsGroupTheEntries()
{
    QVector<IndexEntry> entries;
    for (const QString &term : {QStringLiteral("Apple"), QStringLiteral("Avocado"),
                                QStringLiteral("Banana"), QStringLiteral("12 Bar Blues")}) {
        IndexEntry e;
        e.main = term;
        e.pageNumbers = {QStringLiteral("1")};
        entries.append(e);
    }
    IndexSettings settings;
    settings.includeTitle = false;
    const Text::Story story = buildIndex(entries, settings, QStringLiteral("ix"), 200.0);
    QStringList letters;
    for (const Text::Paragraph &p : story.paragraphs)
        if (p.style == QLatin1String("Index Letter"))
            letters.append(p.text);
    QCOMPARE(letters, QStringList({QStringLiteral("0–9"), QStringLiteral("A"),
                                   QStringLiteral("B")}));

    // An index with no entries says so.
    const Text::Story empty = buildIndex({}, settings, QStringLiteral("ix"), 200.0);
    QCOMPARE(empty.paragraphs.size(), 1);
    QVERIFY(empty.paragraphs.first().text.contains(QStringLiteral("No index entries")));
}

void TestContent::anIndexMarkRoundTripsThroughAMark()
{
    IndexEntry entry;
    entry.main = QStringLiteral("Cats");
    QCOMPARE(entry.mark(), QStringLiteral("Cats"));
    entry.sub = QStringLiteral("tabby");
    QCOMPARE(entry.mark(), QStringLiteral("Cats:tabby"));
    const IndexEntry back = IndexEntry::fromMark(entry.mark());
    QCOMPARE(back.main, QStringLiteral("Cats"));
    QCOMPARE(back.sub, QStringLiteral("tabby"));
    QCOMPARE(IndexEntry::fromMark(QStringLiteral(" Dogs ")).main, QStringLiteral("Dogs"));

    // The mark lives on a run's character format and survives being written
    // down with the rest of it.
    Text::CharFormat format;
    format.indexEntry = entry.mark();
    const Text::CharFormat read = Text::CharFormat::fromJson(format.toJson());
    QVERIFY(read.indexEntry.has_value());
    QCOMPARE(*read.indexEntry, QStringLiteral("Cats:tabby"));
    QVERIFY(!read.isEmpty());
}

// --------------------------------------------------------- the connectors ---

void TestContent::everyShapeHasFourPoints()
{
    const QVector<ConnectionPoint> points = defaultPoints();
    QCOMPARE(points.size(), 4);
    const QRectF box(100, 100, 200, 100);
    QCOMPARE(points.at(0).on(box), QPointF(200, 100)); // top centre
    QCOMPARE(points.at(1).on(box), QPointF(300, 150)); // right centre
    QCOMPARE(points.at(2).on(box), QPointF(200, 200));
    QCOMPARE(points.at(3).on(box), QPointF(100, 150));
    QCOMPARE(points.at(1).direction, PointDirection::Right);
    // A point is a fraction of the box, so it stays put when the box grows.
    const QRectF grown(100, 100, 400, 200);
    QCOMPARE(points.at(1).on(grown), QPointF(500, 200));
    for (int i = 0; i <= int(PointDirection::Down); ++i) {
        const PointDirection d = PointDirection(i);
        QCOMPARE(pointDirectionFromToken(pointDirectionToken(d)), d);
    }
}

void TestContent::theNearestPointIsFound()
{
    const QRectF box(0, 0, 100, 100);
    QCOMPARE(nearestPoint({}, box, QPointF(200, 50)), 1);  // right
    QCOMPARE(nearestPoint({}, box, QPointF(50, -100)), 0); // top
    QCOMPARE(nearestPoint({}, box, QPointF(-50, 50)), 3);  // left
    QCOMPARE(nearestPoint({}, QRectF(), QPointF()), -1);
    // A shape with its own points uses those instead of the defaults.
    const QVector<ConnectionPoint> mine = {ConnectionPoint{0.25, 0.0, PointDirection::Up}};
    QCOMPARE(nearestPoint(mine, box, QPointF(90, 90)), 0);
}

void TestContent::aStraightConnectorIsTwoPoints()
{
    Connector connector;
    connector.kind = ConnectorKind::Straight;
    ConnectorEnd from;
    from.at = QPointF(0, 0);
    from.direction = PointDirection::Right;
    ConnectorEnd to;
    to.at = QPointF(100, 100);
    to.direction = PointDirection::Left;
    const QVector<QPointF> points = routePoints(connector, from, to);
    QCOMPARE(points.size(), 2);
    QCOMPARE(points.first(), QPointF(0, 0));
    QCOMPARE(points.last(), QPointF(100, 100));
    const QPainterPath path = route(connector, from, to);
    QCOMPARE(path.elementCount(), 2);
}

void TestContent::anElbowTurnsOnceOrTwice()
{
    Connector connector; // Elbow is the default, as §9.30 says
    QCOMPARE(connector.kind, ConnectorKind::Elbow);
    ConnectorEnd from;
    from.at = QPointF(0, 0);
    from.direction = PointDirection::Right;
    ConnectorEnd to;
    to.at = QPointF(200, 100);
    to.direction = PointDirection::Left;
    const QVector<QPointF> points = routePoints(connector, from, to);
    // Both ends leave their shape along their own direction, and every corner
    // is a right angle.
    QCOMPARE(points.first(), QPointF(0, 0));
    QCOMPARE(points.last(), QPointF(200, 100));
    QVERIFY(points.size() >= 4);
    for (int i = 1; i < points.size(); ++i) {
        const QPointF &a = points.at(i - 1);
        const QPointF &b = points.at(i);
        QVERIFY2(qFuzzyCompare(a.x() + 1.0, b.x() + 1.0)
                     || qFuzzyCompare(a.y() + 1.0, b.y() + 1.0),
                 "every elbow segment should be horizontal or vertical");
    }
    // The first move is to the right, out of the shape it starts on.
    QVERIFY(points.at(1).x() > points.at(0).x());
    QVERIFY(qFuzzyCompare(points.at(1).y() + 1.0, points.at(0).y() + 1.0));
}

void TestContent::routingCanBeForcedEitherWay()
{
    Connector connector;
    ConnectorEnd from;
    from.at = QPointF(0, 0);
    ConnectorEnd to;
    to.at = QPointF(100, 50);

    connector.routing = Routing::HorizontalFirst;
    QVector<QPointF> points = routePoints(connector, from, to);
    QVERIFY(points.size() >= 3);
    QVERIFY2(qFuzzyCompare(points.at(1).y() + 1.0, 1.0),
             "a horizontal-first route should move along x before y");

    connector.routing = Routing::VerticalFirst;
    points = routePoints(connector, from, to);
    QVERIFY(points.size() >= 3);
    QVERIFY2(qFuzzyCompare(points.at(1).x() + 1.0, 1.0),
             "a vertical-first route should move along y before x");

    // Automatic leaves along whichever axis is longer.
    connector.routing = Routing::Automatic;
    points = routePoints(connector, from, to);
    QVERIFY(qFuzzyCompare(points.at(1).y() + 1.0, 1.0));
    for (int i = 0; i <= int(Routing::VerticalFirst); ++i) {
        const Routing r = Routing(i);
        QCOMPARE(routingFromToken(routingToken(r)), r);
        QVERIFY(!routingName(r).isEmpty());
    }
}

void TestContent::theCornerRadiusNeverFoldsOver()
{
    Connector connector;
    connector.cornerRadius = 40.0; // far more than the segments are long
    ConnectorEnd from;
    from.at = QPointF(0, 0);
    ConnectorEnd to;
    to.at = QPointF(10, 6);
    const QPainterPath path = route(connector, from, to);
    // The path stays inside the rectangle its corners describe, which is what
    // "the radius is cut down" has to mean.
    const QRectF bounds = path.boundingRect();
    QVERIFY(bounds.left() >= -0.01);
    QVERIFY(bounds.top() >= -0.01);
    QVERIFY(bounds.right() <= 10.01);
    QVERIFY(bounds.bottom() <= 6.01);
    QVERIFY(path.elementCount() >= 2);

    // A curved connector is curves, not lines.
    connector.kind = ConnectorKind::Curved;
    const QPainterPath curved = route(connector, from, to);
    bool sawCurve = false;
    for (int i = 0; i < curved.elementCount(); ++i)
        if (curved.elementAt(i).type == QPainterPath::CurveToElement)
            sawCurve = true;
    QVERIFY(sawCurve);
}

void TestContent::detachingFreesBothEnds()
{
    Connector connector;
    connector.startObject = QStringLiteral("a");
    connector.startPoint = 1;
    connector.endObject = QStringLiteral("b");
    connector.endPoint = 3;
    QVERIFY(connector.isAttachedAtStart());
    QVERIFY(connector.isAttachedAtEnd());
    connector.detach(QPointF(10, 10), QPointF(90, 90));
    QVERIFY(!connector.isAttachedAtStart());
    QVERIFY(!connector.isAttachedAtEnd());
    QCOMPARE(connector.startFree, QPointF(10, 10));
    QCOMPARE(connector.endFree, QPointF(90, 90));
}

void TestContent::aConnectorSurvivesTheRoundTrip()
{
    Connector connector;
    connector.kind = ConnectorKind::Curved;
    connector.routing = Routing::VerticalFirst;
    connector.cornerRadius = 9.0;
    connector.startObject = QStringLiteral("shape-1");
    connector.startPoint = 2;
    connector.endFree = QPointF(40, 50);
    const Connector read = Connector::fromJson(connector.toJson());
    QCOMPARE(read.kind, ConnectorKind::Curved);
    QCOMPARE(read.routing, Routing::VerticalFirst);
    QCOMPARE(read.cornerRadius, 9.0);
    QCOMPARE(read.startObject, QStringLiteral("shape-1"));
    QCOMPARE(read.startPoint, 2);
    QVERIFY(!read.isAttachedAtEnd());
    QCOMPARE(read.endFree, QPointF(40, 50));

    const ConnectionPoint point =
        ConnectionPoint::fromJson(ConnectionPoint{0.25, 0.75, PointDirection::Down}.toJson());
    QCOMPARE(point.x, 0.25);
    QCOMPARE(point.y, 0.75);
    QCOMPARE(point.direction, PointDirection::Down);
    for (int i = 0; i <= int(ConnectorKind::Curved); ++i) {
        const ConnectorKind k = ConnectorKind(i);
        QCOMPARE(connectorKindFromToken(connectorKindToken(k)), k);
        QVERIFY(!connectorKindName(k).isEmpty());
    }
}

QTEST_MAIN(TestContent)
#include "tst_content.moc"

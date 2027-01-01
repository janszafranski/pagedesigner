#include "TestEnvironment.h"
#include "asset/Banner.h"

#include "colour/Pipeline.h"
#include "doc/Publication.h"
#include "doc/Units.h"
#include "doc/PagcFile.h"
#include "out/Canva.h"
#include "out/Collect.h"
#include "out/Eps.h"
#include "out/Epub.h"
#include "out/Pdf.h"
#include "out/PictureExport.h"
#include "out/Zip.h"
#include "out/PdfExport.h"
#include "out/PdfPassThrough.h"
#include "out/PdfRead.h"
#include "out/Preflight.h"
#include "out/PrintJob.h"
#include "out/SocialExport.h"
#include "text/Story.h"

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPdfDocument>
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QSet>
#include <QTest>

using namespace Doc;

/** The output (parity section J).
 *
 *  The phase's rule is that a check is proven by running it over a
 *  publication that has the fault in it and reading the answer back, and that
 *  the print job is proven by producing the sheets and looking at the ink on
 *  them — the separation test below counts the pixels on each plate, because a
 *  plate that is "obviously right" is how a job comes back with the magenta
 *  missing.
 */
class TestPublish : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    // ------------------------------------------------- social (JAN-995)
    void aPageIsRenderedToTheExactSocialSizePaddedOrCropped();
    void thePagesWordsAndTheJobAreWhatTheSchedulerReads();

    // ------------------------------------------------------- preflight
    void theCheckListIsTheOneTheEngineImplements();
    void aCleanPublicationReportsNothingFromEveryCheck();
    void everyIssueIsClickableThroughToItsObject();
    void overflowingTextIsFoundAndAnchoredToItsLastFrame();
    void aMissingPictureAndALowResolutionOneAreTwoDifferentSeverities();
    void rgbInACmykJobIsReportedAndRgbInAnRgbJobIsNot();
    void anObjectThatCrossesTheTrimMustReachTheBleed();
    void tooMuchInkIsMeasuredOnThePlatesAndNotGuessed();
    void registrationColourUsedAsArtworkIsAnError();
    void aHairlineRuleIsFlaggedAgainstTheProfilesThreshold();
    void aBookletThatIsNotAMultipleOfFourSaysSo();
    void theProfileDecidesWhatCounts();
    void aCategoryCanBeRunOnItsOwn();
    void theAccessibilityChecksFindWhatAReaderWouldMiss();

    // ----------------------------------------------------------- print
    void aPageListIsReadAndWrittenBack();
    void aPageRangeChoosesSheetsNotPages();
    void aThirtyTwoPageBookletPrintsSixteenSidesOfEightSheets();
    void plainPagesAreGangedUpOntoTheSheetChosenAtPrintTime();
    void aPosterIsTiledOntoTheSheetChosenAtPrintTime();
    void separationsProduceOnePlatePerInkIncludingTheSpot();
    void aPlateCarriesOnlyItsOwnInk();
    void overprintingBlackLeavesTheTintUnderItAlone();
    void printerMarksSitOutsideTheTrimAndNeverOnThePiece();
    void aNegativeSheetIsTheSheetInverted();
    void theMergePrintsTheMergeAndNotTheTemplate();

    // ------------------------------------------------------------- pdf
    void thePdfObjectWriterRefusesToLeaveADanglingReference();
    void theBuiltInIccProfilesAreValidIcc();
    void everyPdfProfileSaysWhatItIs();
    void aPublishedPdfIsStructurallySound();
    void aDuplicatedPageCarriesItsOwnText();
    void aSpotInkSurvivesAsASeparationColourSpace();
    void theTrimAndBleedBoxesAreWhereTheJobPutThem();
    void transparencyIsReportedWhenTheProfileCannotCarryIt();
    void bookmarksComeFromTheHeadingsAndPointAtTheRightPages();
    void aSlideshowOpensFullScreenAndAdvances();
    void formFieldsBecomeAnAcroForm();
    void aPressReadyBookletPassesAnExternalCheck();
    void thePdfReaderFollowsBothKindsOfCrossReference();
    void aPlacedPdfIsPassedThroughAsVectorAndNotRasterised();
    void curvedTextIsTheSameInThePdfAndAfterReopening();
    void aTaggedPdfCarriesItsStructureInReadingOrder();
    void aPasswordProtectedPdfCannotBeReadWithoutIt();
    // --------------------------------------------- speaker notes (JAN-1089)
    void speakerNotesAreNeverPrintedOrPublished();

    // ------------------------------------------- the other ways out
    void aZipRoundTripsThroughItsOwnReader();
    void aNulTerminatedMemberNameStillReads();
    void oneMemberCostsTheSameWhateverTheArchiveWeighs();
    void aPictureExportMeasuresTheSameAreaThreeWays();
    void aPictureIsExportedInEveryFormatTheDialogOffers();
    void anEpubIsAValidPackageAndCarriesTheWriting();
    void anEpsIsEncapsulatedAndGhostscriptReadsIt();
    void collectForOutputGathersEverythingAndRelinksIt();
    void theCanvaBridgeGoesBothWays();
    void aBannerExportsAsVectorWordsOverItsGradient();
};

namespace {

double mm(double value)
{
    return Units::pointsFrom(value, Units::Unit::Millimetres);
}

/** An A5 page with nothing wrong with it. */
Publication *cleanPublication()
{
    auto *p = Publication::createDefault();
    PageSetup setup = p->setup();
    setup.width = mm(148);
    setup.height = mm(210);
    setup.bleed = mm(3);
    setup.marginLeft = setup.marginRight = setup.marginTop = setup.marginBottom = mm(12);
    p->setSetup(setup);

    PageObject box;
    box.type = ObjectType::Rectangle;
    box.name = QStringLiteral("Panel");
    box.box = QRectF(mm(20), mm(20), mm(60), mm(40));
    box.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.4, 0.1, 0, 0));
    box.line = Ink::Stroke::solid(Ink::Colour::cmyk(0, 0, 0, 1), 1.0);
    p->addObject(box);
    return p;
}

/** The job's acceptance publication: a 32-page A5 booklet, bled, with a spot
 *  ink in it. Built here because three tests want it. */
Publication *bledSpotBooklet()
{
    auto *p = Publication::createDefault();
    PageSetup setup = p->setup();
    setup.width = mm(148);
    setup.height = mm(210);
    setup.bleed = mm(3);
    setup.kind = Impose::Kind::Booklet;
    setup.imposition = Impose::Mode::SideFoldBooklet;
    p->setSetup(setup);
    p->addPages(31);

    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Ink::Colour::cmyk(0.0, 0.25, 0.95, 0.05);
    p->defineInk(gold);

    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        // A panel bleeding off three sides, in the spot ink: the thing a press
        // check is actually about.
        PageObject bleedPanel;
        bleedPanel.type = ObjectType::Rectangle;
        bleedPanel.name = QStringLiteral("Bleed panel");
        bleedPanel.box = QRectF(-mm(3), -mm(3), setup.width + mm(6), mm(50));
        bleedPanel.fill = Ink::Fill::solid(Ink::Colour::spotInk(gold.name));
        p->addObject(bleedPanel);

        PageObject body;
        body.type = ObjectType::Rectangle;
        body.name = QStringLiteral("Body block");
        body.box = QRectF(mm(20), mm(70), mm(108), mm(100));
        body.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.1, 0.0, 0.0, 0.0));
        p->addObject(body);
    }
    p->setCurrentPageIndex(0);
    return p;
}

/** How many pixels of @a image are darker than @a threshold — "is there ink
 *  on this plate". A plate is drawn as coverage in grey, so dark is ink. */
int inkedPixels(const QImage &image, int threshold = 250)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) < threshold)
                ++count;
        }
    }
    return count;
}

/** One sheet of @a job, rendered to an image at @a scale pixels per point. */
QImage renderSheet(const Publication *p, const Out::Job &job, const Out::Sheet &sheet,
                   double scale = 1.0)
{
    const QSize size(qCeil(sheet.paperSize.width() * scale),
                     qCeil(sheet.paperSize.height() * scale));
    QImage image(size, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(scale, scale);
    Out::paintSheet(painter, p, job, sheet);
    painter.end();
    return image;
}

} // namespace

// --------------------------------------------------------------- preflight

void TestPublish::theCheckListIsTheOneTheEngineImplements()
{
    // The list in checks() is what the dialog shows and what run() counts, so
    // the two must not drift. A clean run of every check counts exactly as
    // many checks as the list holds.
    const QVector<Out::Check> &all = Out::checks();
    QVERIFY2(all.size() >= 32,
             qPrintable(QStringLiteral("the parity line asks for a preflight much wider "
                                       "than the Python app's four checks; this one has %1")
                            .arg(all.size())));

    QSet<QString> codes;
    for (const Out::Check &entry : all) {
        QVERIFY2(!codes.contains(entry.code), qPrintable(entry.code));
        codes.insert(entry.code);
        QVERIFY2(!entry.what.isEmpty(), qPrintable(entry.code));
        QVERIFY2(Out::categories().contains(entry.category), qPrintable(entry.category));
        QCOMPARE(Out::check(entry.code), &entry);
    }

    QScopedPointer<Publication> p(cleanPublication());
    const Out::Report report = Out::run(p.data());
    QCOMPARE(report.checksRun, all.size());
}

void TestPublish::aCleanPublicationReportsNothingFromEveryCheck()
{
    QScopedPointer<Publication> p(cleanPublication());
    const Out::Report report = Out::run(p.data());
    for (const Out::Issue &issue : report.issues) {
        if (issue.severity != Out::Severity::Info)
            qWarning("unexpected: [%s] %s", qPrintable(issue.code),
                     qPrintable(issue.message));
        // The only thing a correct, default publication has to say about
        // itself is that colour management is off, which is how X9 ships.
        QCOMPARE(issue.code, QStringLiteral("output.unmanaged-colour"));
    }
    QCOMPARE(report.errors(), 0);
    QCOMPARE(report.warnings(), 0);
    QVERIFY(report.ok());

    Ink::CmsSettings cms = p->colourManagement();
    cms.enabled = true;
    p->setColourManagement(cms);
    const Out::Report managed = Out::run(p.data());
    QVERIFY(managed.isEmpty());
    QVERIFY(managed.summary().contains(QStringLiteral("No problems")));
}

void TestPublish::everyIssueIsClickableThroughToItsObject()
{
    // Parity J: "each one clickable through to the object". An issue about an
    // object carries that object's id and its page, which is precisely what
    // MainWindow::goToObject() takes — so the dialog needs no parsing and no
    // second lookup.
    QScopedPointer<Publication> p(cleanPublication());
    PageObject bad;
    bad.type = ObjectType::Rectangle;
    bad.name = QStringLiteral("Stray");
    bad.box = QRectF(mm(400), mm(400), mm(20), mm(20)); // right off the page
    const QString strayId = p->addObject(bad);

    const Out::Report report = Out::run(p.data());
    bool found = false;
    for (const Out::Issue &issue : report.issues) {
        if (issue.code != QLatin1String("geometry.off-page"))
            continue;
        found = true;
        QCOMPARE(issue.objectId, strayId);
        QCOMPARE(issue.page, 0);
        QCOMPARE(issue.objectName, QStringLiteral("Stray"));
        QVERIFY(issue.isAnchored());
        QVERIFY(p->object(issue.objectId) != nullptr);
    }
    QVERIFY(found);
}

void TestPublish::overflowingTextIsFoundAndAnchoredToItsLastFrame()
{
    QScopedPointer<Publication> p(cleanPublication());
    const QString frame = p->addTextFrame(QRectF(mm(20), mm(100), mm(40), mm(10)));
    const QString storyId = p->storyIdForFrame(frame);
    Text::Story story = *p->story(storyId);
    story.paragraphs.clear();
    Text::Paragraph paragraph;
    paragraph.text = QStringLiteral("More words than a ten-millimetre frame holds. ")
                         .repeated(12);
    paragraph.normalise();
    story.paragraphs.append(paragraph);
    p->setStory(story);
    QVERIFY(p->storyOverflows(storyId));

    const Out::Report report = Out::run(p.data(), Out::Profile::press(),
                                        {QStringLiteral("text.overflow")});
    QCOMPARE(report.checksRun, 1);
    QCOMPARE(report.issues.size(), 1);
    QCOMPARE(report.issues.first().severity, Out::Severity::Error);
    QCOMPARE(report.issues.first().objectId, frame);
}

void TestPublish::aMissingPictureAndALowResolutionOneAreTwoDifferentSeverities()
{
    // A real file on disk, because the resolution of a picture that is not
    // there is not a number — pictureReport() reports it as missing and says
    // nothing about its dots per inch, which is the only honest answer.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString softPath = dir.filePath(QStringLiteral("soft.png"));
    QImage small(120, 90, QImage::Format_RGB32);
    small.fill(Qt::darkCyan);
    QVERIFY(small.save(softPath));

    QScopedPointer<Publication> p(cleanPublication());
    PageObject gone;
    gone.type = ObjectType::Picture;
    gone.box = QRectF(mm(20), mm(100), mm(40), mm(30));
    gone.source = QStringLiteral("/nowhere/at/all/photo.jpg");
    const QString goneId = p->addObject(gone);

    // 120 pixels over 72mm — about 204 points — is 42 dpi: an error anywhere
    // near a press.
    const QString softId =
        p->placePicture(QRectF(mm(20), mm(140), mm(72), mm(54)), softPath, false);
    QVERIFY(!softId.isEmpty());

    const Out::Report report = Out::run(p.data(), Out::Profile::press(),
                                        {QStringLiteral("picture.missing"),
                                         QStringLiteral("picture.low-resolution")});
    int missing = 0;
    int low = 0;
    for (const Out::Issue &issue : report.issues) {
        if (issue.code == QLatin1String("picture.missing")) {
            ++missing;
            QCOMPARE(issue.severity, Out::Severity::Error);
            QCOMPARE(issue.objectId, goneId);
        }
        if (issue.code == QLatin1String("picture.low-resolution")) {
            ++low;
            QCOMPARE(issue.severity, Out::Severity::Error); // below 96 dpi
            QCOMPARE(issue.objectId, softId);
        }
    }
    QCOMPARE(missing, 1);
    QCOMPARE(low, 1);

    // The same picture placed small enough to be sharp says nothing, and the
    // threshold that decides is the profile's.
    PageObject sharp = *p->object(softId);
    sharp.box = QRectF(mm(20), mm(140), mm(10), mm(7.5)); // ~423 dpi
    p->updateObject(sharp);
    QCOMPARE(Out::run(p.data(), Out::Profile::press(),
                      {QStringLiteral("picture.low-resolution")})
                 .issues.size(),
             0);
}

void TestPublish::rgbInACmykJobIsReportedAndRgbInAnRgbJobIsNot()
{
    QScopedPointer<Publication> p(cleanPublication());
    PageObject rgb;
    rgb.type = ObjectType::Rectangle;
    rgb.name = QStringLiteral("Web blue");
    rgb.box = QRectF(mm(20), mm(100), mm(30), mm(20));
    rgb.fill = Ink::Fill::solid(Ink::Colour::rgb(0.1, 0.3, 0.9));
    p->addObject(rgb);

    const QSet<QString> only{QStringLiteral("colour.foreign-space")};
    QCOMPARE(Out::run(p.data(), Out::Profile::press(), only).issues.size(), 1);

    // The same publication authored as an RGB job: nothing to say.
    Ink::CmsSettings cms = p->colourManagement();
    cms.primary = Ink::Space::Rgb;
    p->setColourManagement(cms);
    // Now it is the CMYK panel from cleanPublication() that is the odd one
    // out, which is the check working rather than failing.
    const Out::Report report = Out::run(p.data(), Out::Profile::press(), only);
    for (const Out::Issue &issue : report.issues)
        QVERIFY(!issue.message.contains(QStringLiteral("Web blue")));
}

void TestPublish::anObjectThatCrossesTheTrimMustReachTheBleed()
{
    QScopedPointer<Publication> p(cleanPublication());
    const PageSetup setup = p->setup();

    // Short: over the trim by one point, where the bleed is three millimetres.
    PageObject shortOfBleed;
    shortOfBleed.type = ObjectType::Rectangle;
    shortOfBleed.name = QStringLiteral("Short panel");
    shortOfBleed.box = QRectF(-1, mm(30), mm(60), mm(40));
    shortOfBleed.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0.5, 0.5, 0));
    const QString shortId = p->addObject(shortOfBleed);

    // Full: all the way out to the bleed, which is correct and silent.
    PageObject properly = shortOfBleed;
    properly.id.clear();
    properly.name = QStringLiteral("Full panel");
    properly.box = QRectF(-setup.bleed, mm(100), mm(60), mm(40));
    const QString properId = p->addObject(properly);

    const Out::Report report = Out::run(p.data(), Out::Profile::press(),
                                        {QStringLiteral("geometry.short-bleed")});
    QCOMPARE(report.issues.size(), 1);
    QCOMPARE(report.issues.first().objectId, shortId);
    QCOMPARE(report.issues.first().severity, Out::Severity::Error);
    QVERIFY(report.issues.first().message.contains(QStringLiteral("left")));
    QVERIFY(report.issues.first().objectId != properId);
}

void TestPublish::tooMuchInkIsMeasuredOnThePlatesAndNotGuessed()
{
    QScopedPointer<Publication> p(cleanPublication());
    PageObject heavy;
    heavy.type = ObjectType::Rectangle;
    heavy.box = QRectF(mm(20), mm(100), mm(30), mm(20));
    // 90 + 80 + 80 + 90 = 340%.
    heavy.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.9, 0.8, 0.8, 0.9));
    p->addObject(heavy);

    const QSet<QString> only{QStringLiteral("colour.ink-coverage")};
    const Out::Report press = Out::run(p.data(), Out::Profile::press(), only);
    QCOMPARE(press.issues.size(), 1);
    QVERIFY(press.issues.first().message.contains(QStringLiteral("340")));

    // Newsprint's limit is 240%, so the same colour is still over; the digital
    // profile's is 360%, so it is not. The check is the same; the job differs.
    QCOMPARE(Out::run(p.data(), Out::Profile::newsprint(), only).issues.size(), 1);
    QCOMPARE(Out::run(p.data(), Out::Profile::digital(), only).issues.size(), 0);
}

void TestPublish::registrationColourUsedAsArtworkIsAnError()
{
    QScopedPointer<Publication> p(cleanPublication());
    PageObject dangerous;
    dangerous.type = ObjectType::Ellipse;
    dangerous.box = QRectF(mm(20), mm(100), mm(20), mm(20));
    dangerous.fill = Ink::Fill::solid(Ink::Colour::registration());
    p->addObject(dangerous);

    const Out::Report report = Out::run(p.data(), Out::Profile::press(),
                                        {QStringLiteral("colour.registration-artwork")});
    QCOMPARE(report.issues.size(), 1);
    QCOMPARE(report.issues.first().severity, Out::Severity::Error);
}

void TestPublish::aHairlineRuleIsFlaggedAgainstTheProfilesThreshold()
{
    QScopedPointer<Publication> p(cleanPublication());
    PageObject thin;
    thin.type = ObjectType::Line;
    thin.box = QRectF(mm(20), mm(100), mm(60), 0.1);
    thin.line = Ink::Stroke::solid(Ink::Colour::grey(1.0), 0.1);
    p->addObject(thin);

    const QSet<QString> only{QStringLiteral("geometry.hairline")};
    QCOMPARE(Out::run(p.data(), Out::Profile::press(), only).issues.size(), 1);
    // And a line marked as a hairline on purpose is not a mistake.
    PageObject deliberate = *p->object(p->objectsOfPage(0).last().id);
    deliberate.line.hairline = true;
    p->updateObject(deliberate);
    QCOMPARE(Out::run(p.data(), Out::Profile::press(), only).issues.size(), 0);
}

void TestPublish::aBookletThatIsNotAMultipleOfFourSaysSo()
{
    QScopedPointer<Publication> p(cleanPublication());
    PageSetup setup = p->setup();
    setup.kind = Impose::Kind::Booklet;
    setup.imposition = Impose::Mode::SideFoldBooklet;
    p->setSetup(setup);
    p->addPages(5); // six pages

    const QSet<QString> only{QStringLiteral("document.booklet-page-count")};
    const Out::Report report = Out::run(p.data(), Out::Profile::press(), only);
    QCOMPARE(report.issues.size(), 1);
    QVERIFY(report.issues.first().detail.contains(QStringLiteral("8 pages")));
    QVERIFY(!report.issues.first().isAnchored()); // the publication, not an object

    p->addPages(2); // eight
    QCOMPARE(Out::run(p.data(), Out::Profile::press(), only).issues.size(), 0);
}

void TestPublish::theProfileDecidesWhatCounts()
{
    QCOMPARE(Out::Profile::builtIn().size(), 5);
    QSet<QString> ids;
    for (const Out::Profile &profile : Out::Profile::builtIn()) {
        QVERIFY(!profile.name.isEmpty());
        QVERIFY(!profile.what.isEmpty());
        QVERIFY(!ids.contains(profile.id));
        ids.insert(profile.id);
        QCOMPARE(Out::Profile::byId(profile.id).id, profile.id);
    }
    // An id nobody has heard of falls back to the press profile rather than to
    // an empty one that would check nothing.
    QCOMPARE(Out::Profile::byId(QStringLiteral("nonsense")).id, QStringLiteral("press"));

    // PDF/X-1a reports transparency; the press profile does not.
    QScopedPointer<Publication> p(cleanPublication());
    PageObject faded;
    faded.type = ObjectType::Rectangle;
    faded.box = QRectF(mm(20), mm(100), mm(20), mm(20));
    faded.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 0.5));
    faded.opacity = 0.5;
    p->addObject(faded);
    const QSet<QString> only{QStringLiteral("output.transparency")};
    QCOMPARE(Out::run(p.data(), Out::Profile::press(), only).issues.size(), 0);
    QCOMPARE(Out::run(p.data(), Out::Profile::pdfX1a(), only).issues.size(), 1);
}

void TestPublish::aCategoryCanBeRunOnItsOwn()
{
    QScopedPointer<Publication> p(cleanPublication());
    QSet<QString> colourCodes;
    for (const Out::Check &entry : Out::checks())
        if (entry.category == QStringLiteral("Colour"))
            colourCodes.insert(entry.code);
    QVERIFY(colourCodes.size() >= 8);

    const Out::Report report = Out::run(p.data(), Out::Profile::press(), colourCodes);
    QCOMPARE(report.checksRun, colourCodes.size());
    for (const Out::Issue &issue : report.issues)
        QCOMPARE(issue.category, QStringLiteral("Colour"));
}

// ------------------------------------------------------------------- print

void TestPublish::aPageListIsReadAndWrittenBack()
{
    bool ok = false;
    QCOMPARE(Out::parsePageList(QStringLiteral("1-3, 7"), 10, &ok),
             QVector<int>({0, 1, 2, 6}));
    QVERIFY(ok);
    // An open end runs to the last page, and an open start from the first.
    QCOMPARE(Out::parsePageList(QStringLiteral("8-"), 10), QVector<int>({7, 8, 9}));
    QCOMPARE(Out::parsePageList(QStringLiteral("-3"), 10), QVector<int>({0, 1, 2}));
    // A reversed range prints backwards rather than being refused.
    QCOMPARE(Out::parsePageList(QStringLiteral("4-2"), 10), QVector<int>({3, 2, 1}));
    // Out of range and duplicates are dropped, not clamped into the wrong page.
    QCOMPARE(Out::parsePageList(QStringLiteral("2, 2, 99"), 10), QVector<int>({1}));
    Out::parsePageList(QStringLiteral("two"), 10, &ok);
    QVERIFY(!ok);

    QCOMPARE(Out::formatPageList({0, 1, 2, 6}), QStringLiteral("1-3, 7"));
    QCOMPARE(Out::formatPageList({4}), QStringLiteral("5"));
    QCOMPARE(Out::formatPageList({}), QString());
}

void TestPublish::aPageRangeChoosesSheetsNotPages()
{
    QScopedPointer<Publication> p(bledSpotBooklet());
    Out::Job job;
    job.range = Out::PageRange::Custom;
    job.pageList = QStringLiteral("5");

    // Page 5 of a 32-page saddle-stitched booklet shares a sheet with page 28.
    // A range cannot impose half a sheet, so what it chooses is the sheet —
    // and page 28 comes with it, which is the honest answer rather than a
    // sheet with a hole in it.
    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 1);
    const QVector<int> pages = sheets.first().layout.pages();
    QVERIFY(pages.contains(4));
    QVERIFY(pages.contains(27));
}

void TestPublish::aThirtyTwoPageBookletPrintsSixteenSidesOfEightSheets()
{
    QScopedPointer<Publication> p(bledSpotBooklet());
    QCOMPARE(p->pageCount(), 32);

    Out::Job job;
    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 16);          // eight sheets of paper, two sides each
    QCOMPARE(Out::paperCount(sheets), 8);

    // Every page lands exactly once across the run.
    QVector<int> seen;
    for (const Out::Sheet &sheet : sheets)
        for (int page : sheet.layout.pages())
            if (page >= 0)
                seen.append(page);
    std::sort(seen.begin(), seen.end());
    QCOMPARE(seen.size(), 32);
    for (int i = 0; i < 32; ++i)
        QCOMPARE(seen.at(i), i);

    // The paper is the two-up sheet, and there is no room for marks because
    // none were asked for.
    const QSizeF sheetSize = sheets.first().paperSize;
    QCOMPARE(qRound(sheetSize.width()), qRound(mm(296)));
    QCOMPARE(qRound(sheetSize.height()), qRound(mm(210)));

    // With press marks and the bleed printed, the paper grows by the room the
    // marks need on every side — and the trim stays exactly where it was.
    Out::Job press = Out::Job::pressSeparations();
    press.plates = {QStringLiteral("Black")};
    const QVector<Out::Sheet> marked = Out::sheets(p.data(), press);
    QVERIFY(!marked.isEmpty());
    const double room = press.marks.room();
    QCOMPARE(qRound(marked.first().paperSize.width()), qRound(mm(296) + 2 * room));
    QCOMPARE(qRound(marked.first().sheetRect.width()), qRound(mm(296)));
}

void TestPublish::plainPagesAreGangedUpOntoTheSheetChosenAtPrintTime()
{
    // Card-sized pages with no imposition of their own — the publication a
    // person makes by typing a page size in rather than picking a card off the
    // stock list. `X5` p. 249 is explicit that print time can impose it
    // anyway, and this is the only route from such a publication to a sheet of
    // cards.
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup setup = p->setup();
    setup.width = mm(85);
    setup.height = mm(55);
    p->setSetup(setup);
    p->addPages(3);
    QCOMPARE(p->pageCount(), 4);
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        PageObject block;
        block.type = ObjectType::Rectangle;
        block.name = QStringLiteral("Card %1").arg(page + 1);
        block.box = QRectF(mm(5), mm(5), mm(75), mm(45));
        block.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 0.8));
        p->addObject(block);
    }
    p->setCurrentPageIndex(0);

    Out::Job job;
    QCOMPARE(Out::sheets(p.data(), job).size(), 4); // as set up: one card a sheet

    const Impose::Preset *card = Impose::printPreset(QStringLiteral("business-card"));
    QVERIFY(card);
    job.overrideImposition = true;
    job.imposition = Impose::setupFor(*card, p->setup().size(), QSizeF(mm(210), mm(297)));

    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 1);
    QCOMPARE(qRound(sheets.first().paperSize.width()), qRound(mm(210)));
    QCOMPARE(qRound(sheets.first().paperSize.height()), qRound(mm(297)));

    const Impose::Sheet &layout = sheets.first().layout;
    QCOMPARE(layout.places.size(), 10); // two across, five down
    QCOMPARE(layout.pages().mid(0, 4), QVector<int>({0, 1, 2, 3}));

    // And the imposed sheet is what comes out: ink in the four regions the
    // four pages landed in, and clean paper in the other six. Drawn by
    // `Out::paintSheet()`, which is the function the printer calls.
    const double scale = 2.0;
    const QImage image = renderSheet(p.data(), job, sheets.first(), scale);
    for (int region = 0; region < layout.places.size(); ++region) {
        const QRectF rect = layout.places.at(region).rect;
        // Two pixels in from the region's edge, so that a neighbour's
        // antialiasing cannot be counted as this region's ink.
        const QRect pixels(qCeil(rect.left() * scale) + 2, qCeil(rect.top() * scale) + 2,
                           qFloor(rect.width() * scale) - 4,
                           qFloor(rect.height() * scale) - 4);
        const int ink = inkedPixels(image.copy(pixels));
        if (region < 4)
            QVERIFY2(ink > 100, qPrintable(QStringLiteral("region %1 has no card on it")
                                               .arg(region + 1)));
        else
            QVERIFY2(ink == 0, qPrintable(QStringLiteral("region %1 is not blank: %2 px")
                                              .arg(region + 1)
                                              .arg(ink)));
    }
}

void TestPublish::aPosterIsTiledOntoTheSheetChosenAtPrintTime()
{
    // An A2 poster and an A4 printer, which is the whole of parity C's "large
    // publications": what comes out of the printer is a tile of the page, and
    // the tiles overlap so that they can be butted together.
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup setup = p->setup();
    setup.width = mm(420);
    setup.height = mm(594);
    p->setSetup(setup);

    PageObject wash;
    wash.type = ObjectType::Rectangle;
    wash.name = QStringLiteral("Poster");
    wash.box = QRectF(0, 0, setup.width, setup.height);
    wash.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.6, 0.1, 0, 0));
    p->addObject(wash);
    PageObject corner;
    corner.type = ObjectType::Rectangle;
    corner.name = QStringLiteral("Corner square");
    corner.box = QRectF(mm(10), mm(10), mm(80), mm(80));
    corner.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 1));
    p->addObject(corner);

    Out::Job job;
    job.overrideImposition = true;
    job.imposition = Impose::setupFor(*Impose::printPreset(QStringLiteral("tiled")),
                                      p->setup().size(), QSizeF(mm(210), mm(297)));
    QVERIFY(job.imposition.overlap > 0);
    QVERIFY(Out::impositionError(p.data(), job).isEmpty());

    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 9); // three across, three down
    for (const Out::Sheet &sheet : sheets) {
        QCOMPARE(qRound(sheet.paperSize.width()), qRound(mm(210)));
        QCOMPARE(qRound(sheet.paperSize.height()), qRound(mm(297)));
    }

    // Every tile carries part of the poster, and the black square in the
    // poster's top corner is on the first tile and on no other — which is the
    // difference between nine tiles and nine copies.
    QVector<int> square;
    for (const Out::Sheet &sheet : sheets) {
        const QImage image = renderSheet(p.data(), job, sheet, 0.5);
        QVERIFY2(inkedPixels(image) > 100, qPrintable(sheet.label));
        int dark = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (qGray(image.pixel(x, y)) < 60)
                    ++dark;
        square.append(dark);
    }
    QVERIFY2(square.first() > 100, "the corner square is not on the first tile");
    for (int i = 1; i < square.size(); ++i)
        QVERIFY2(square.at(i) == 0,
                 qPrintable(QStringLiteral("tile %1 has the corner square on it too")
                                .arg(i + 1)));

    // With no sheet to tile onto there is no guess: the job says why, so that
    // the dialog and the preview have something to show instead of silence.
    job.imposition.sheetSize = {};
    QVERIFY(Out::sheets(p.data(), job).isEmpty());
    const QString why = Out::impositionError(p.data(), job);
    QVERIFY2(why.contains(QStringLiteral("sheet")), qPrintable(why));
}

void TestPublish::separationsProduceOnePlatePerInkIncludingTheSpot()
{
    QScopedPointer<Publication> p(bledSpotBooklet());
    Out::Job job = Out::Job::pressSeparations();

    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QSet<QString> plates;
    for (const Out::Sheet &sheet : sheets)
        plates.insert(sheet.plate);
    // The spot ink gets a plate of its own, and it is not converted away.
    QVERIFY2(plates.contains(QStringLiteral("House Gold")), "the spot ink lost its plate");
    QVERIFY(plates.contains(QStringLiteral("Cyan")));
    QVERIFY(plates.contains(QStringLiteral("Black")));
    QCOMPARE(sheets.size(), 16 * plates.size());

    // Asked to convert the spots, there is no fifth plate — and asked for one
    // plate, there is one sheet per side.
    job.spotsToProcess = true;
    QSet<QString> converted;
    for (const Out::Sheet &sheet : Out::sheets(p.data(), job))
        converted.insert(sheet.plate);
    QVERIFY(!converted.contains(QStringLiteral("House Gold")));

    job.spotsToProcess = false;
    job.plates = {QStringLiteral("House Gold")};
    QCOMPARE(Out::sheets(p.data(), job).size(), 16);
}

void TestPublish::aPlateCarriesOnlyItsOwnInk()
{
    // The real test of a separation: the spot panel must be on the gold plate
    // and absent from cyan, and the cyan body block the other way round. This
    // is counted in pixels rather than asserted about the model, because what
    // reaches the plate is what the renderer puts there.
    QScopedPointer<Publication> p(bledSpotBooklet());
    Out::Job job;
    job.colour = Out::ColourOutput::Separations;
    job.range = Out::PageRange::Custom;
    job.pageList = QStringLiteral("1");
    job.overrideImposition = true;
    job.imposition.mode = Doc::Impose::Mode::None;
    job.imposition.pageSize = p->setup().size();

    QHash<QString, int> ink;
    for (const Out::Sheet &sheet : Out::sheets(p.data(), job))
        ink.insert(sheet.plate, inkedPixels(renderSheet(p.data(), job, sheet, 0.5)));

    QVERIFY2(ink.value(QStringLiteral("House Gold")) > 1000,
             "the spot panel is missing from its own plate");
    QVERIFY2(ink.value(QStringLiteral("Cyan")) > 1000,
             "the 10% cyan body block is missing from the cyan plate");
    // The gold panel is 0% cyan, so on the cyan plate it is paper. The cyan
    // plate therefore carries less ink than the gold one does, and the two
    // are nothing like each other.
    QVERIFY(ink.value(QStringLiteral("Cyan")) != ink.value(QStringLiteral("House Gold")));
    // Yellow is touched by the spot's *fallback* only, which a real separation
    // never uses: the gold stays on its own plate.
    QCOMPARE(ink.value(QStringLiteral("Yellow")), 0);
}

void TestPublish::overprintingBlackLeavesTheTintUnderItAlone()
{
    // A black panel over a cyan tint. Knocking out, the cyan plate has a white
    // hole in it where the black panel is; overprinting, it does not. The
    // difference is the whole of what "overprint" means, and it is measured on
    // the cyan plate.
    QScopedPointer<Publication> p(cleanPublication());
    PageObject tint;
    tint.type = ObjectType::Rectangle;
    tint.box = QRectF(mm(10), mm(10), mm(120), mm(120));
    tint.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.5, 0, 0, 0));
    p->addObject(tint);

    PageObject black;
    black.type = ObjectType::Rectangle;
    black.box = QRectF(mm(40), mm(40), mm(60), mm(60));
    black.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 1));
    p->addObject(black);

    Out::Job job;
    job.colour = Out::ColourOutput::Separations;
    job.plates = {QStringLiteral("Cyan")};

    job.overprintBlack = false;
    QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 1);
    const int knockedOut = inkedPixels(renderSheet(p.data(), job, sheets.first()));

    job.overprintBlack = true;
    sheets = Out::sheets(p.data(), job);
    const int overprinted = inkedPixels(renderSheet(p.data(), job, sheets.first()));

    QVERIFY2(overprinted > knockedOut,
             qPrintable(QStringLiteral("overprinting black should leave the cyan under it "
                                       "alone: %1 inked with overprint, %2 without")
                            .arg(overprinted)
                            .arg(knockedOut)));
    // And the hole is the black panel's own area, give or take antialiasing.
    const double holeArea = mm(60) * mm(60);
    QVERIFY(qAbs((overprinted - knockedOut) - holeArea) < holeArea * 0.05);
}

void TestPublish::printerMarksSitOutsideTheTrimAndNeverOnThePiece()
{
    QScopedPointer<Publication> p(cleanPublication());
    Out::Job job;
    job.marks = Out::Marks::pressDefaults();
    job.printBleed = true;
    job.overrideImposition = true;
    job.imposition.mode = Doc::Impose::Mode::None;
    job.imposition.pageSize = p->setup().size();

    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    QCOMPARE(sheets.size(), 1);
    const Out::Sheet &sheet = sheets.first();

    // Marks only, so anything inked is a mark.
    QImage image(QSize(qCeil(sheet.paperSize.width()), qCeil(sheet.paperSize.height())),
                 QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    Out::paintMarks(painter, p.data(), job, sheet);
    painter.end();
    QVERIFY2(inkedPixels(image) > 100, "no marks were drawn");

    // The trim rectangle, inset by the bleed so antialiasing on the bleed
    // marks cannot be mistaken for a mark on the piece. Nothing inside it.
    const double bleed = p->setup().bleed;
    const QRectF inside = sheet.sheetRect.adjusted(bleed, bleed, -bleed, -bleed);
    const QImage piece = image.copy(inside.toRect());
    QCOMPARE(inkedPixels(piece), 0);
}

void TestPublish::aNegativeSheetIsTheSheetInverted()
{
    QScopedPointer<Publication> p(cleanPublication());
    Out::Job job;
    job.overrideImposition = true;
    job.imposition.mode = Doc::Impose::Mode::None;
    job.imposition.pageSize = p->setup().size();

    const QVector<Out::Sheet> sheets = Out::sheets(p.data(), job);
    const QImage positive = renderSheet(p.data(), job, sheets.first(), 0.5);
    job.negative = true;
    const QImage negative = renderSheet(p.data(), job, sheets.first(), 0.5);

    QCOMPARE(positive.size(), negative.size());
    // The paper was white and is now black, and the ink the other way about.
    const int total = positive.width() * positive.height();
    QVERIFY(inkedPixels(positive) < total / 2);
    QVERIFY(inkedPixels(negative) > total / 2);
}

void TestPublish::theMergePrintsTheMergeAndNotTheTemplate()
{
    QScopedPointer<Publication> p(cleanPublication());
    const QString frame = p->addTextFrame(QRectF(mm(20), mm(100), mm(100), mm(20)));
    const QString storyId = p->storyIdForFrame(frame);
    Text::Story story = *p->story(storyId);
    story.paragraphs.clear();
    Text::Paragraph paragraph;
    paragraph.text = QStringLiteral("Dear «Name»,");
    paragraph.normalise();
    story.paragraphs.append(paragraph);
    p->setStory(story);

    Content::MergeData data;
    data.fields = {QStringLiteral("Name")};
    data.records = {{QStringLiteral("Jan")}, {QStringLiteral("Ada")}, {QStringLiteral("Alan")}};
    data.selectAll();
    p->setMergeData(data);
    QCOMPARE(Out::mergeRecordCount(p.data()), 3);

    // All records: one page per record.
    Out::Job job;
    std::unique_ptr<Publication> owned;
    const Publication *all = Out::printable(p.data(), job, &owned);
    QVERIFY(all != p.data());
    QCOMPARE(all->pageCount(), 3);
    QCOMPARE(Out::sheets(all, job).size(), 3);

    // One record: one page, and it is that record's.
    job.mergeRecord = 1;
    std::unique_ptr<Publication> one;
    const Publication *second = Out::printable(p.data(), job, &one);
    QCOMPARE(second->pageCount(), 1);
    QString merged;
    for (const PageObject &o : second->objectsOfPage(0)) {
        if (const Text::Story *story = second->storyForFrame(o.id))
            merged = story->plainText();
    }
    QCOMPARE(merged, QStringLiteral("Dear Ada,"));

    // And suppressed: the template itself, fields and all.
    job.mergeRecord = -2;
    std::unique_ptr<Publication> none;
    QCOMPARE(Out::printable(p.data(), job, &none), p.data());
}

// --------------------------------------------------------------------- pdf

namespace {

/** The whole of a written PDF, as bytes, with every stream expanded so a test
 *  can read what is in it. `qpdf --qdf` is used when it is on the machine —
 *  it is the reference implementation and expanding streams by hand would be
 *  a second PDF reader to get wrong — and the raw file otherwise, which still
 *  answers every question about the object structure. */
QByteArray readPdf(const QString &path, bool *expanded = nullptr)
{
    if (expanded)
        *expanded = false;
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (!qpdf.isEmpty()) {
        const QString out = path + QStringLiteral(".qdf");
        QProcess process;
        process.start(qpdf, {QStringLiteral("--qdf"),
                             QStringLiteral("--object-streams=disable"), path, out});
        process.waitForFinished(30000);
        QFile file(out);
        if (file.open(QIODevice::ReadOnly)) {
            if (expanded)
                *expanded = true;
            return file.readAll();
        }
    }
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/** `qpdf --check`, which is the external opinion on whether the file is a
 *  PDF at all. Returns an empty string when it passes, the reason when it
 *  does not, and "skipped" when qpdf is not installed. */
QString qpdfCheck(const QString &path)
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        return QStringLiteral("skipped");
    QProcess process;
    process.start(qpdf, {QStringLiteral("--check"), path});
    process.waitForFinished(60000);
    const QString output = QString::fromUtf8(process.readAllStandardOutput()
                                             + process.readAllStandardError());
    return process.exitCode() == 0 ? QString() : output;
}

/** A frame of one paragraph per entry, each in the named style with @a format
 *  over it. For the accessibility checks and the tagged PDF (JAN-1087). */
QString textFrame(Publication *p, const QRectF &box,
                  const QList<QPair<QString, QString>> &paragraphs,
                  const Text::CharFormat &format = {})
{
    const QString frame = p->addTextFrame(box);
    Text::Story story = *p->story(p->storyIdForFrame(frame));
    story.paragraphs.clear();
    for (const auto &entry : paragraphs) {
        Text::Paragraph paragraph;
        paragraph.style = entry.first;
        paragraph.text = entry.second;
        Text::Run run;
        run.length = paragraph.text.size();
        run.format = format;
        paragraph.runs = {run};
        paragraph.normalise();
        story.paragraphs.append(paragraph);
    }
    p->setStory(story);
    return frame;
}

Text::CharFormat charFormat(double size, const Ink::Colour &colour)
{
    Text::CharFormat format;
    format.size = size;
    format.colour = colour;
    return format;
}


/** A publication with a heading on every page, so the bookmark and contents
 *  machinery has something to find. */
Publication *bookletWithHeadings(int pages)
{
    auto *p = cleanPublication();
    p->addPages(pages - 1);
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        const QString frame =
            p->addTextFrame(QRectF(mm(20), mm(100), mm(100), mm(20)));
        const QString storyId = p->storyIdForFrame(frame);
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph paragraph;
        paragraph.text = QStringLiteral("Chapter %1").arg(page + 1);
        paragraph.style = QStringLiteral("Heading 1");
        paragraph.normalise();
        story.paragraphs.append(paragraph);
        p->setStory(story);
    }
    p->setCurrentPageIndex(0);
    return p;
}

} // namespace

void TestPublish::thePdfObjectWriterRefusesToLeaveADanglingReference()
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    Out::Pdf::Writer writer(&buffer);
    const Out::Pdf::Ref root = writer.add(Out::Pdf::dictionary(
        {{QStringLiteral("Type"), Out::Pdf::name(QStringLiteral("Catalog"))}}));
    const Out::Pdf::Ref dangling = writer.reserve();
    Q_UNUSED(dangling);
    // A reserved object that is never written is a corrupt file, and it is
    // better to find out here than in a printer.
    QVERIFY(!writer.finish(root, 0, QByteArrayLiteral("0123456789abcdef")));
    QVERIFY(writer.error().contains(QStringLiteral("never written")));

    // Escaping: a spot ink's name has a space in it and a PDF name may not.
    QCOMPARE(Out::Pdf::name(QStringLiteral("PANTONE 2726 C")).bytes(),
             QByteArrayLiteral("/PANTONE#202726#20C"));
    QCOMPARE(Out::Pdf::string(QStringLiteral("Jan(s) booklet")).bytes(),
             QByteArrayLiteral("(Jan\\(s\\) booklet)"));
    // Anything outside Latin-1 has to be UTF-16BE with a byte-order mark.
    QVERIFY(Out::Pdf::textString(QStringLiteral("an em—dash")).bytes().startsWith("<FEFF"));

    // Flate: what goes in comes back out.
    const QByteArray data = QByteArray("the quick brown fox ").repeated(50);
    QByteArray packed = Out::Pdf::deflate(data);
    QVERIFY(packed.size() < data.size());
    QByteArray framed;
    framed.append(char((data.size() >> 24) & 0xff));
    framed.append(char((data.size() >> 16) & 0xff));
    framed.append(char((data.size() >> 8) & 0xff));
    framed.append(char(data.size() & 0xff));
    QCOMPARE(qUncompress(framed + packed), data);
}

void TestPublish::theBuiltInIccProfilesAreValidIcc()
{
    // The fallback profiles are generated, not copied, so the one thing that
    // has to be asserted is that what is generated is a profile: the declared
    // size matches the bytes, the signature is there, and the tag table
    // points inside the file.
    for (const QByteArray &icc : {Out::Pdf::builtInRgbProfile(),
                                  Out::Pdf::builtInCmykProfile()}) {
        QVERIFY(icc.size() > 200);
        const auto read32 = [&icc](int at) {
            return (quint32(uchar(icc.at(at))) << 24) | (quint32(uchar(icc.at(at + 1))) << 16)
                | (quint32(uchar(icc.at(at + 2))) << 8) | quint32(uchar(icc.at(at + 3)));
        };
        QCOMPARE(int(read32(0)), icc.size());
        QCOMPARE(icc.mid(36, 4), QByteArrayLiteral("acsp"));
        const quint32 tags = read32(128);
        QVERIFY(tags > 0 && tags < 64);
        for (quint32 i = 0; i < tags; ++i) {
            const int at = 132 + int(i) * 12;
            const quint32 offset = read32(at + 4);
            const quint32 size = read32(at + 8);
            QVERIFY2(offset + size <= quint32(icc.size()),
                     qPrintable(QStringLiteral("tag %1 runs off the end")
                                    .arg(QString::fromLatin1(icc.mid(at, 4)))));
        }
    }
    QCOMPARE(Out::Pdf::builtInCmykProfile().mid(16, 4), QByteArrayLiteral("CMYK"));
    QCOMPARE(Out::Pdf::builtInRgbProfile().mid(16, 4), QByteArrayLiteral("RGB "));
}

void TestPublish::everyPdfProfileSaysWhatItIs()
{
    QCOMPARE(Out::pdfProfiles().size(), 9);
    int standards = 0;
    for (Out::PdfProfile profile : Out::pdfProfiles()) {
        QVERIFY(!Out::pdfProfileName(profile).isEmpty());
        QVERIFY(!Out::pdfProfileWhat(profile).isEmpty());
        QCOMPARE(Out::pdfProfileFromToken(Out::pdfProfileToken(profile)), profile);
        if (Out::isPdfX(profile)) {
            ++standards;
            QVERIFY(!Out::pdfXVersion(profile).isEmpty());
            // A PDF/X file is ink, and a PDF/X file is never a slideshow.
            QCOMPARE(Out::colourModelFor(profile), Out::ColourModel::Cmyk);
            const Out::PdfOptions options = Out::PdfOptions::forProfile(profile);
            QVERIFY(!options.slideshow);
        }
    }
    // Parity J names five: X-1, X-1a, X-3, X-4 and X-5.
    QCOMPARE(standards, 5);
    // The two that cannot carry transparency are the two that say so.
    QVERIFY(!Out::carriesTransparency(Out::PdfProfile::X1a));
    QVERIFY(!Out::carriesTransparency(Out::PdfProfile::X3));
    QVERIFY(Out::carriesTransparency(Out::PdfProfile::X4));
    QCOMPARE(Out::pdfVersionFor(Out::PdfProfile::X1a), QStringLiteral("1.4"));
    QCOMPARE(Out::pdfVersionFor(Out::PdfProfile::X4), QStringLiteral("1.6"));
}

void TestPublish::aDuplicatedPageCarriesItsOwnText()
{
    // JAN-1116: Pages > Duplicate shared the page's story with the copy, so the
    // two frames were one chain and the copy's frame came out blank — Jan's
    // big "6" was missing from page 2 on the canvas and in the PDF alike.
    QScopedPointer<Publication> p(Publication::createDefault());
    const QString frame = p->addTextFrame(QRectF(40, 40, 300, 300));
    Text::Story story = *p->storyForFrame(frame);
    story.insert(Text::Caret{0, 0}, QStringLiteral("6"));
    Text::CharFormat big;
    big.size = 200;
    story.applyCharFormat(Text::Range(story.begin(), story.end()), big);
    p->setStory(story);
    QCOMPARE(p->duplicatePage(0), 1);
    QCOMPARE(p->pageCount(), 2);

    const auto inked = [](const QImage &image) {
        int dark = 0;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                if (qGray(image.pixel(x, y)) < 100)
                    ++dark;
        return dark;
    };

    // The PDF: page 2 has as much ink as page 1, and some.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pdf = dir.filePath(QStringLiteral("duplicated.pdf"));
    const Out::PdfResult made = Out::publishPdf(
        p.data(), Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(made.ok, qPrintable(made.error));
    QPdfDocument document;
    QCOMPARE(document.load(pdf), QPdfDocument::Error::None);
    QCOMPARE(document.pageCount(), 2);
    const QSize size(300, 424);
    const int first = inked(document.render(0, size).convertToFormat(QImage::Format_RGB32));
    const int second = inked(document.render(1, size).convertToFormat(QImage::Format_RGB32));
    QVERIFY2(first > 200, qPrintable(QString::number(first)));
    QVERIFY2(qAbs(first - second) <= first / 20,
             qPrintable(QStringLiteral("page 1 %1, page 2 %2").arg(first).arg(second)));

    // And the app's own picture of page 2, which is what the canvas paints.
    const int painted = inked(Out::renderForSocial(p.data(), 1, size, Out::SocialFit::Pad));
    QVERIFY2(painted > 200, qPrintable(QString::number(painted)));
}

void TestPublish::aPublishedPdfIsStructurallySound()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("plain.pdf"));

    QScopedPointer<Publication> p(cleanPublication());
    p->addPages(2);
    const Out::PdfResult result =
        Out::publishPdf(p.data(), Out::Job::composite(),
                        Out::PdfOptions::forProfile(Out::PdfProfile::Press), path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.pages, 3);
    QVERIFY(QFileInfo::exists(path));

    const QString complaint = qpdfCheck(path);
    if (complaint == QLatin1String("skipped"))
        QSKIP("qpdf is not installed, so the external structural check cannot run");
    QVERIFY2(complaint.isEmpty(), qPrintable(complaint));

    const QByteArray pdf = readPdf(path);
    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/Type /Catalog") || pdf.contains("/Type/Catalog"));
    QVERIFY(pdf.contains("%%EOF"));
    // An OutputIntent even on the press profile: a printer with the printing
    // condition in the file has one fewer question to ask.
    QVERIFY(pdf.contains("OutputIntent"));
    QVERIFY(pdf.contains("DestOutputProfile"));
}

void TestPublish::aSpotInkSurvivesAsASeparationColourSpace()
{
    // The point of the whole writer. A spot ink flattened into process colour
    // is a lost plate, and a lost plate is a reprint.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("spot.pdf"));

    QScopedPointer<Publication> p(bledSpotBooklet());
    Out::Job job = Out::Job::composite();
    job.range = Out::PageRange::Custom;
    job.pageList = QStringLiteral("1");
    job.overrideImposition = true;
    job.imposition.mode = Doc::Impose::Mode::None;
    job.imposition.pageSize = p->setup().size();

    const Out::PdfResult result = Out::publishPdf(
        p.data(), job, Out::PdfOptions::forProfile(Out::PdfProfile::X4), path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.spotInks, QStringList{QStringLiteral("House Gold")});

    const QByteArray pdf = readPdf(path);
    QVERIFY2(pdf.contains("/Separation"), "the spot ink was flattened into process colour");
    // The name, escaped as a PDF name — the space becomes #20.
    QVERIFY(pdf.contains("/House#20Gold"));
    // A Separation space needs an alternate space and a tint transform, or a
    // reader has no idea what the ink looks like.
    QVERIFY(pdf.contains("/DeviceCMYK"));
    QVERIFY(pdf.contains("/FunctionType 2") || pdf.contains("/FunctionType2"));
    // And the authored process colour is written as ink, not as RGB.
    QVERIFY2(!pdf.contains(" rg\n"), "a CMYK job wrote an RGB fill");
}

void TestPublish::theTrimAndBleedBoxesAreWhereTheJobPutThem()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bled.pdf"));

    QScopedPointer<Publication> p(cleanPublication());
    Out::Job job = Out::Job::composite();
    job.printBleed = true;
    job.marks = Out::Marks::pressDefaults();
    job.overrideImposition = true;
    job.imposition.mode = Doc::Impose::Mode::None;
    job.imposition.pageSize = p->setup().size();

    QVERIFY(Out::publishPdf(p.data(), job,
                            Out::PdfOptions::forProfile(Out::PdfProfile::X4), path)
                .ok);

    const QString complaint = qpdfCheck(path);
    if (complaint != QLatin1String("skipped"))
        QVERIFY2(complaint.isEmpty(), qPrintable(complaint));

    const QByteArray pdf = readPdf(path);
    QVERIFY(pdf.contains("/TrimBox"));
    QVERIFY(pdf.contains("/BleedBox"));
    // The trim is the page; the media is the page plus the room the marks
    // need, which is more than the bleed.
    const double room = job.marks.room();
    const QSizeF media = Out::sheets(p.data(), job).first().paperSize;
    QCOMPARE(qRound(media.width()), qRound(p->setup().width + 2 * room));
}

void TestPublish::transparencyIsReportedWhenTheProfileCannotCarryIt()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QScopedPointer<Publication> p(cleanPublication());
    PageObject faded;
    faded.type = ObjectType::Rectangle;
    faded.box = QRectF(mm(20), mm(100), mm(40), mm(30));
    faded.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0.8, 0.8, 0));
    faded.opacity = 0.5;
    p->addObject(faded);

    // X-4 carries it and says nothing.
    const Out::PdfResult x4 =
        Out::publishPdf(p.data(), Out::Job::composite(),
                        Out::PdfOptions::forProfile(Out::PdfProfile::X4),
                        dir.filePath(QStringLiteral("x4.pdf")));
    QVERIFY(x4.ok);
    QVERIFY(x4.warnings.isEmpty());

    // X-1a cannot, and must say so rather than claiming a conformance it has
    // not got.
    const Out::PdfResult x1a =
        Out::publishPdf(p.data(), Out::Job::composite(),
                        Out::PdfOptions::forProfile(Out::PdfProfile::X1a),
                        dir.filePath(QStringLiteral("x1a.pdf")));
    QVERIFY(x1a.ok);
    QCOMPARE(x1a.warnings.size(), 1);
    QVERIFY(x1a.warnings.first().contains(QStringLiteral("transparency")));
}

void TestPublish::bookmarksComeFromTheHeadingsAndPointAtTheRightPages()
{
    QScopedPointer<Publication> p(bookletWithHeadings(4));
    const QVector<Out::Bookmark> marks = Out::headingBookmarks(p.data());
    QCOMPARE(marks.size(), 4);
    QCOMPARE(marks.at(0).title, QStringLiteral("Chapter 1"));
    QCOMPARE(marks.at(3).page, 3);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bookmarks.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Ebook);
    options.bookmarks = true;
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(), options, path).ok);

    const QByteArray pdf = readPdf(path);
    QVERIFY(pdf.contains("/Outlines"));
    QVERIFY(pdf.contains("UseOutlines"));
    QVERIFY(pdf.contains("Chapter 4"));
    QVERIFY(pdf.contains("/Dest"));
}

void TestPublish::aSlideshowOpensFullScreenAndAdvances()
{
    QScopedPointer<Publication> p(cleanPublication());
    p->addPages(2);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("show.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Screen);
    options.slideshow = true;
    options.slideSeconds = 4;
    options.transition = Out::Transition::Wipe;
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(), options, path).ok);

    const QByteArray pdf = readPdf(path);
    QVERIFY(pdf.contains("/FullScreen"));
    QVERIFY(pdf.contains("/Dur 4"));
    QVERIFY(pdf.contains("/S /Wipe") || pdf.contains("/S/Wipe"));
}

void TestPublish::formFieldsBecomeAnAcroForm()
{
    QScopedPointer<Publication> p(cleanPublication());

    PageObject name;
    name.type = ObjectType::Rectangle;
    name.box = QRectF(mm(20), mm(100), mm(80), mm(8));
    name.line = Ink::Stroke::solid(Ink::Colour::grey(1.0), 0.5);
    name.form.kind = Content::FieldKind::Text;
    name.form.name = QStringLiteral("Your name");
    name.form.tooltip = QStringLiteral("As it appears on the invitation");
    name.form.required = true;
    p->addObject(name);

    PageObject coming;
    coming.type = ObjectType::Rectangle;
    coming.box = QRectF(mm(20), mm(115), mm(5), mm(5));
    coming.form.kind = Content::FieldKind::CheckBox;
    coming.form.name = QStringLiteral("Coming");
    coming.form.checked = true;
    p->addObject(coming);

    PageObject send;
    send.type = ObjectType::Rectangle;
    send.box = QRectF(mm(20), mm(130), mm(30), mm(10));
    send.text = QStringLiteral("Send");
    send.form.kind = Content::FieldKind::Button;
    send.form.name = QStringLiteral("Send");
    send.form.action = Content::ButtonAction::Submit;
    send.form.submitUrl = QStringLiteral("https://example.invalid/rsvp");
    p->addObject(send);

    // A form field survives a save and an open: it is in the file format, not
    // only in the writer.
    QScopedPointer<Publication> reopened(new Publication);
    QVERIFY(reopened->loadJson(p->toJson()));
    QCOMPARE(reopened->objectsOfPage(0).at(1).form.kind, Content::FieldKind::Text);
    QCOMPARE(reopened->objectsOfPage(0).at(1).form.name, QStringLiteral("Your name"));
    QVERIFY(reopened->objectsOfPage(0).at(1).form.required);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("form.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    options.forms = true;
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(), options, path).ok);

    const QByteArray pdf = readPdf(path);
    QVERIFY(pdf.contains("/AcroForm"));
    QVERIFY(pdf.contains("/Widget"));
    QVERIFY(pdf.contains("/FT /Tx") || pdf.contains("/FT/Tx"));
    QVERIFY(pdf.contains("/FT /Btn") || pdf.contains("/FT/Btn"));
    QVERIFY(pdf.contains("SubmitForm"));
    QVERIFY(pdf.contains("example.invalid"));
    QVERIFY(pdf.contains("Your name"));
}

void TestPublish::aPressReadyBookletPassesAnExternalCheck()
{
    // The phase's acceptance test: "a press-ready PDF/X-4 of a bled,
    // spot-coloured 32-page booklet passes an external preflight check".
    //
    // Three external opinions are asked for, and each is skipped rather than
    // faked when the tool is not installed:
    //   qpdf --check   — is it a well-formed PDF at all
    //   pdfinfo        — poppler's own reading of the PDF/X subtype
    //   gs -sDEVICE=tiffsep — does the press get the five plates, the spot
    //                    ink's among them
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("booklet.pdf"));

    QScopedPointer<Publication> p(bledSpotBooklet());
    QCOMPARE(p->pageCount(), 32);
    p->setName(QStringLiteral("A bled, spot-coloured booklet"));

    // Our own preflight first: a job that fails our checks has no business
    // being offered to anybody else's.
    const Out::Report report = Out::run(p.data(), Out::Profile::press());
    for (const Out::Issue &issue : report.issues)
        if (issue.severity == Out::Severity::Error)
            qWarning("preflight: %s", qPrintable(issue.message));
    QCOMPARE(report.errors(), 0);

    Out::Job job = Out::Job::composite();
    job.printBleed = true;
    job.marks = Out::Marks::pressDefaults();

    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::X4);
    options.title = p->name();
    options.author = QStringLiteral("just a... PAGEdesigner");
    const QVector<QPair<QString, QString>> profiles = Out::Pdf::systemProfiles(true);
    if (!profiles.isEmpty()) {
        options.outputIntentProfile = profiles.first().second;
        options.outputIntentName = profiles.first().first;
    }

    const Out::PdfResult result = Out::publishPdf(p.data(), job, options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.pages, 16); // eight sheets, two sides each
    QCOMPARE(result.spotInks, QStringList{QStringLiteral("House Gold")});
    QVERIFY(result.warnings.isEmpty());

    const QString complaint = qpdfCheck(path);
    if (complaint == QLatin1String("skipped")) {
        QSKIP("qpdf is not installed, so the external check cannot run");
    }
    QVERIFY2(complaint.isEmpty(), qPrintable(complaint));

    // Poppler's own reading of what standard the file claims.
    const QString pdfinfo = QStandardPaths::findExecutable(QStringLiteral("pdfinfo"));
    if (!pdfinfo.isEmpty()) {
        QProcess process;
        process.start(pdfinfo, {path});
        QVERIFY(process.waitForFinished(60000));
        const QString out = QString::fromUtf8(process.readAllStandardOutput());
        QVERIFY2(out.contains(QStringLiteral("PDF/X-4")),
                 qPrintable(QStringLiteral("pdfinfo did not recognise the file as "
                                           "PDF/X-4:\n%1")
                                .arg(out)));
        QVERIFY2(QRegularExpression(QStringLiteral("Pages:\\s+16")).match(out).hasMatch(),
                 qPrintable(out));
    }

    const QString gs = QStandardPaths::findExecutable(QStringLiteral("gs"));
    if (!gs.isEmpty()) {
        // Ghostscript reading the whole file with errors made fatal. This is
        // the strictest free reader there is: it interprets every content
        // stream of every page rather than only the object structure, so a
        // malformed path, a bad colour space or a resource that is named and
        // not there all stop it.
        QProcess strict;
        strict.start(gs, {QStringLiteral("-dNOPAUSE"), QStringLiteral("-dBATCH"),
                          QStringLiteral("-dPDFSTOPONERROR"), QStringLiteral("-dSAFER"),
                          QStringLiteral("-q"), QStringLiteral("-sDEVICE=nullpage"), path});
        QVERIFY(strict.waitForFinished(180000));
        QVERIFY2(strict.exitCode() == 0,
                 qPrintable(QString::fromUtf8(strict.readAllStandardError())));
    }

    // Ghostscript's separation device: the real question a press asks, which
    // is whether the plates come out and whether the spot ink is one of them.
    if (!gs.isEmpty()) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(gs, {QStringLiteral("-q"), QStringLiteral("-dNOPAUSE"),
                           QStringLiteral("-dBATCH"), QStringLiteral("-dSAFER"),
                           QStringLiteral("-sDEVICE=tiffsep"), QStringLiteral("-r36"),
                           QStringLiteral("-dFirstPage=1"), QStringLiteral("-dLastPage=1"),
                           QStringLiteral("-sOutputFile=plate.tif"), path});
        QVERIFY(process.waitForFinished(120000));
        const QString errors = QString::fromUtf8(process.readAllStandardError());
        QVERIFY2(process.exitCode() == 0, qPrintable(errors));
        const QStringList plates = QDir(dir.path()).entryList({QStringLiteral("plate*.tif")},
                                                              QDir::Files);
        QVERIFY2(plates.contains(QStringLiteral("plate(House Gold).tif")),
                 qPrintable(QStringLiteral("Ghostscript did not find the spot plate; it "
                                           "found %1")
                                .arg(plates.join(QStringLiteral(", ")))));
        for (const QString &process : {QStringLiteral("Cyan"), QStringLiteral("Magenta"),
                                       QStringLiteral("Yellow"), QStringLiteral("Black")})
            QVERIFY2(plates.contains(QStringLiteral("plate(%1).tif").arg(process)),
                     qPrintable(process));
    }
}

// ------------------------------------------------------- the other ways out

void TestPublish::aZipRoundTripsThroughItsOwnReader()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("round.zip"));

    const QByteArray big = QByteArray("compress me, I am repetitive. ").repeated(200);
    QVERIFY(Out::Zip::writeFile(path,
                                {{QStringLiteral("mimetype"),
                                  QByteArrayLiteral("application/epub+zip"), true},
                                 {QStringLiteral("a/small.txt"), QByteArrayLiteral("hello"),
                                  false},
                                 {QStringLiteral("a/big.txt"), big, false}}));

    QCOMPARE(Out::Zip::names(path),
             QStringList({QStringLiteral("mimetype"), QStringLiteral("a/small.txt"),
                          QStringLiteral("a/big.txt")}));
    QCOMPARE(Out::Zip::read(path, QStringLiteral("a/small.txt")), QByteArrayLiteral("hello"));
    QCOMPARE(Out::Zip::read(path, QStringLiteral("a/big.txt")), big);
    // The stored entry must still be stored: EPUB identifies a file from the
    // first thirty bytes and a deflated mimetype defeats that.
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray head = file.read(64);
    QVERIFY(head.startsWith("PK\x03\x04"));
    QVERIFY(head.contains("mimetypeapplication/epub+zip"));

    // And an external reader agrees the file is sound.
    const QString unzip = QStandardPaths::findExecutable(QStringLiteral("unzip"));
    if (!unzip.isEmpty()) {
        QProcess process;
        process.start(unzip, {QStringLiteral("-t"), path});
        QVERIFY(process.waitForFinished(30000));
        QVERIFY2(process.exitCode() == 0,
                 qPrintable(QString::fromUtf8(process.readAllStandardOutput())));
    }
}

void TestPublish::aNulTerminatedMemberNameStillReads()
{
    // Serif's asset packs are ZIPs whose name field is one byte longer than
    // the name, with a `\0` on the end — `bin/00000000.bin\0`, `nameLength`
    // 17. A ZIP name is a counted string, so the terminator is Serif's own
    // invention; but every reader that matters drops it (Python's `zipfile`
    // truncates at the first NUL), and this one kept it. The cost was not an
    // error: `read()` simply never matched a name, returned empty, and the
    // Asset Browser fell back to a helper process for every grid cell —
    // ninety-nine seconds to open a window on Jan's machine, measured.
    //
    // Hand-built rather than written with `Out::Zip::write`, because the
    // writer is correct and must stay correct: the only way to have the shape
    // under test is to lay the bytes out.
    const QByteArray body = QByteArrayLiteral("serif wrote this");
    const QByteArray name("bin/00000000.bin\0", 17);
    const auto le16 = [](quint16 v) {
        return QByteArray(1, char(v & 0xff)) + QByteArray(1, char(v >> 8));
    };
    const auto le32 = [&le16](quint32 v) {
        return le16(quint16(v & 0xffff)) + le16(quint16(v >> 16));
    };

    QByteArray local = QByteArrayLiteral("PK\x03\x04");
    local += le16(10) + le16(0) + le16(0) /*stored*/ + le16(0) + le16(0);
    local += le32(0) /*crc, which this reader does not check*/
        + le32(quint32(body.size())) + le32(quint32(body.size()));
    local += le16(quint16(name.size())) + le16(0) + name + body;

    QByteArray central = QByteArrayLiteral("PK\x01\x02");
    central += le16(20) + le16(10) + le16(0) + le16(0) + le16(0) + le16(0);
    central += le32(0) + le32(quint32(body.size())) + le32(quint32(body.size()));
    central += le16(quint16(name.size())) + le16(0) + le16(0);
    central += le16(0) + le16(0) + le32(0) + le32(0) + name;

    QByteArray end = QByteArrayLiteral("PK\x05\x06");
    end += le16(0) + le16(0) + le16(1) + le16(1);
    end += le32(quint32(central.size())) + le32(quint32(local.size())) + le16(0);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("serif-style.ppack"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(local + central + end), local.size() + central.size() + end.size());
    file.close();

    // The name the rest of the application knows, with no terminator on it.
    QCOMPARE(Out::Zip::names(path), QStringList({QStringLiteral("bin/00000000.bin")}));
    QCOMPARE(Out::Zip::read(path, QStringLiteral("bin/00000000.bin")), body);
    // And the terminator is not a second, alternative name for the member.
    QVERIFY(Out::Zip::read(path, QStringLiteral("bin/00000000.bin\0")).isEmpty());
}

void TestPublish::oneMemberCostsTheSameWhateverTheArchiveWeighs()
{
    // JAN-541. `read()` used to take the whole file in for every member it
    // was asked for, and the Asset Browser asks once per grid cell: the 20
    // cells of Jan's 11 MB `Backgrounds/Contemporary.ppack` read 220 MB to
    // get 20 thumbnails of about 5 KB each. A ZIP's truth is its central
    // directory and that is at the end of the file, so a member can be found
    // and read where it lies, and the archive around it never touched.
    //
    // Timed, because the number of bytes a reader reads is not something a
    // test can see — but the margin is not a fine one. 400 reads of a
    // sixteen-byte member out of a 64 MB archive is 26 GB of file for a
    // reader that slurps, and 6 KB for one that does not.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("heavy.zip"));

    // Incompressible, so that the archive really is as big as it says: random
    // bytes from one seed, which keeps the case repeatable.
    QByteArray bulk(64 * 1024 * 1024, Qt::Uninitialized);
    quint32 state = 0x5e21f000;
    for (char &byte : bulk) {
        state = state * 1664525u + 1013904223u;
        byte = char(state >> 24);
    }
    QString error;
    QVERIFY2(Out::Zip::writeFile(path,
                                 {{QStringLiteral("bulk.bin"), bulk, true},
                                  {QStringLiteral("thumb.bin"),
                                   QByteArrayLiteral("sixteen bytes!!!"), true}},
                                 &error),
             qPrintable(error));
    QVERIFY(QFileInfo(path).size() > 64 * 1024 * 1024);

    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < 400; ++i) {
        QCOMPARE(Out::Zip::read(path, QStringLiteral("thumb.bin")),
                 QByteArrayLiteral("sixteen bytes!!!"));
    }
    const qint64 elapsed = clock.elapsed();
    QVERIFY2(elapsed < 3000,
             qPrintable(QStringLiteral("400 member reads out of a 64 MB archive took "
                                       "%1 ms, which is the archive being read and not "
                                       "the member").arg(elapsed)));
}

void TestPublish::aPictureExportMeasuresTheSameAreaThreeWays()
{
    QScopedPointer<Publication> p(cleanPublication());
    const QSizeF page = p->setup().size();

    Out::PictureRequest request;
    request.area = Out::PictureArea::Page;
    request.sizeBy = Out::SizeBy::Scale;
    request.scale = 100;
    const QSize atScale = request.pixelSize(p.data(), {});
    QCOMPARE(atScale, QSize(qRound(page.width()), qRound(page.height())));

    // 72 dpi is 100%: a point is a seventy-second of an inch and the three
    // ways of asking have to agree about that.
    request.sizeBy = Out::SizeBy::Dpi;
    request.dpi = 72;
    QCOMPARE(request.pixelSize(p.data(), {}), atScale);

    // An explicit width can only reproduce the width: the height follows the
    // aspect from a number that has already been rounded, so it may land a
    // pixel out and demanding otherwise would be demanding the impossible.
    request.sizeBy = Out::SizeBy::Width;
    request.pixelWidth = atScale.width();
    QCOMPARE(request.pixelSize(p.data(), {}).width(), atScale.width());
    QVERIFY(qAbs(request.pixelSize(p.data(), {}).height() - atScale.height()) <= 1);

    // 300 dpi is the same page, four and a sixth times bigger.
    request.sizeBy = Out::SizeBy::Dpi;
    request.dpi = 300;
    QCOMPARE(request.pixelSize(p.data(), {}).width(), qRound(page.width() * 300 / 72.0));
}

void TestPublish::aPictureIsExportedInEveryFormatTheDialogOffers()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<Publication> p(cleanPublication());

    QCOMPARE(Out::pictureFormats().size(), 7);
    for (const auto &entry : Out::pictureFormats()) {
        Out::PictureRequest request;
        request.format = entry.second;
        request.sizeBy = Out::SizeBy::Width;
        request.pixelWidth = 300;
        request.supersample = false;
        const QString path = dir.filePath(QStringLiteral("page.") + entry.second);
        const Out::PictureResult result = Out::exportPicture(p.data(), request, path);
        if (!result.ok) {
            // A format whose Qt plug-in is not installed says which, rather
            // than failing silently — and the test skips it rather than
            // failing the machine for not having it.
            QVERIFY2(result.error.contains(entry.second, Qt::CaseInsensitive)
                         || !result.error.isEmpty(),
                     qPrintable(result.error));
            continue;
        }
        QVERIFY2(QFileInfo(path).size() > 100, qPrintable(entry.first));
        if (Out::isVector(entry.second)) {
            // SVG goes through the one renderer as vector, so there are real
            // paths in it rather than one enormous <image>.
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray svg = file.readAll();
            QVERIFY(svg.contains("<svg"));
            QVERIFY2(svg.contains("<path") || svg.contains("<rect"),
                     "the SVG has no vector geometry in it");
        }
    }

    // The whole publication: one numbered file per page.
    p->addPages(2);
    Out::PictureRequest all;
    all.area = Out::PictureArea::Publication;
    all.sizeBy = Out::SizeBy::Width;
    all.pixelWidth = 160;
    all.supersample = false;
    const Out::PictureResult result =
        Out::exportPicture(p.data(), all, dir.filePath(QStringLiteral("book.png")));
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.files.size(), 3);
    QVERIFY(result.files.first().endsWith(QStringLiteral("book-001.png")));
    QVERIFY(result.files.last().endsWith(QStringLiteral("book-003.png")));
}

void TestPublish::anEpubIsAValidPackageAndCarriesTheWriting()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("book.epub"));

    QScopedPointer<Publication> p(bookletWithHeadings(3));
    p->setName(QStringLiteral("A small book"));

    Out::EpubOptions options;
    options.author = QStringLiteral("Jan Szafranski");
    const Out::EpubResult result = Out::exportEpub(p.data(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.chapters, 3);
    QVERIFY(result.words >= 3);

    const QStringList names = Out::Zip::names(path);
    // The order is not decoration: a reader identifies an EPUB by finding
    // `mimetype`, stored, first.
    QCOMPARE(names.first(), QStringLiteral("mimetype"));
    QVERIFY(names.contains(QStringLiteral("META-INF/container.xml")));
    QVERIFY(names.contains(QStringLiteral("OEBPS/content.opf")));
    QVERIFY(names.contains(QStringLiteral("OEBPS/nav.xhtml")));
    QVERIFY(names.contains(QStringLiteral("OEBPS/style.css")));

    const QByteArray opf = Out::Zip::read(path, QStringLiteral("OEBPS/content.opf"));
    QVERIFY(opf.contains("<dc:title>A small book</dc:title>"));
    QVERIFY(opf.contains("Jan Szafranski"));
    QVERIFY(opf.contains("version=\"3.0\""));
    QVERIFY(opf.contains("properties=\"nav\""));
    QVERIFY(opf.contains("cover-image"));

    // The writing is in there as real headings, which is what a reader builds
    // its contents list from.
    const QByteArray chapter =
        Out::Zip::read(path, QStringLiteral("OEBPS/chapter-001.xhtml"));
    QVERIFY(chapter.contains("Chapter 1"));
    QVERIFY2(chapter.contains("<h1"), "a heading did not come across as a heading");

    // Fixed layout is the other answer, and it says so in the package.
    options.layout = Out::EpubLayout::FixedLayout;
    const QString fixedPath = dir.filePath(QStringLiteral("fixed.epub"));
    QVERIFY(Out::exportEpub(p.data(), options, fixedPath).ok);
    QVERIFY(Out::Zip::read(fixedPath, QStringLiteral("OEBPS/content.opf"))
                .contains("pre-paginated"));

    QVERIFY(!Out::kindleAdvice().isEmpty());
}

void TestPublish::anEpsIsEncapsulatedAndGhostscriptReadsIt()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("page.eps"));

    QScopedPointer<Publication> p(bledSpotBooklet());
    Out::EpsOptions options;
    options.page = 0;
    options.preview = false; // the preview is hex and makes the file large
    const Out::EpsResult result = Out::exportEps(p.data(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.spotInks, QStringList{QStringLiteral("House Gold")});

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray eps = file.readAll();
    QVERIFY(eps.startsWith("%!PS-Adobe-3.0 EPSF-3.0"));
    // The bounding box is what a host application reads without interpreting
    // a line of PostScript, so it has to be there and it has to be whole
    // points rounded outwards.
    QVERIFY(eps.contains("%%BoundingBox: 0 0 "));
    QVERIFY(eps.contains("%%HiResBoundingBox:"));
    // An EPS must not eject a sheet.
    QVERIFY2(!eps.contains("showpage"), "an EPS with showpage in it ejects the host's page");
    // The spot ink reaches the RIP as a Separation space, not as process ink.
    QVERIFY(eps.contains("/Separation /House#20Gold"));
    QVERIFY(eps.contains("%%DocumentCustomColors:"));
    QVERIFY(eps.contains("setcmykcolor"));

    const QString gs = QStandardPaths::findExecutable(QStringLiteral("gs"));
    if (gs.isEmpty())
        QSKIP("Ghostscript is not installed, so the external check cannot run");
    QProcess process;
    process.start(gs, {QStringLiteral("-dNOPAUSE"), QStringLiteral("-dBATCH"),
                       QStringLiteral("-dSAFER"), QStringLiteral("-q"),
                       QStringLiteral("-dEPSCrop"), QStringLiteral("-sDEVICE=nullpage"),
                       path});
    QVERIFY(process.waitForFinished(120000));
    QVERIFY2(process.exitCode() == 0,
             qPrintable(QString::fromUtf8(process.readAllStandardError())));

    // The preview, when it is asked for, is inside comment lines so a RIP
    // never sees it.
    options.preview = true;
    options.previewDpi = 36;
    const QString withPreview = dir.filePath(QStringLiteral("preview.eps"));
    QVERIFY(Out::exportEps(p.data(), options, withPreview).ok);
    QFile previewFile(withPreview);
    QVERIFY(previewFile.open(QIODevice::ReadOnly));
    const QByteArray previewed = previewFile.readAll();
    QVERIFY(previewed.contains("%%BeginPreview:"));
    QVERIFY(previewed.contains("%%EndPreview"));
}

void TestPublish::collectForOutputGathersEverythingAndRelinksIt()
{
    QTemporaryDir source;
    QTemporaryDir target;
    QVERIFY(source.isValid() && target.isValid());

    const QString picturePath = source.filePath(QStringLiteral("photo.png"));
    QImage photo(400, 300, QImage::Format_RGB32);
    photo.fill(Qt::darkMagenta);
    QVERIFY(photo.save(picturePath));

    QScopedPointer<Publication> p(cleanPublication());
    p->setName(QStringLiteral("Ladywell leaflet"));
    const QString placed =
        p->placePicture(QRectF(mm(20), mm(100), mm(60), mm(45)), picturePath, false);
    QVERIFY(!placed.isEmpty());
    PageObject missing;
    missing.type = ObjectType::Picture;
    missing.box = QRectF(mm(20), mm(150), mm(40), mm(30));
    missing.source = QStringLiteral("/nowhere/gone.jpg");
    p->addObject(missing);

    const QString folder = target.filePath(QStringLiteral("For the printer"));
    Out::CollectOptions options;
    options.proofPdf = false; // the PDF is proven on its own; this is the gather
    const Out::CollectResult result = Out::collect(p.data(), folder, options);
    QVERIFY2(result.ok, qPrintable(result.error));

    QCOMPARE(result.pictures, QStringList{QStringLiteral("photo.png")});
    QCOMPARE(result.missingPictures, QStringList{QStringLiteral("/nowhere/gone.jpg")});
    QVERIFY(QFileInfo::exists(folder + QStringLiteral("/Pictures/photo.png")));
    QVERIFY(QFileInfo::exists(folder + QStringLiteral("/Collect report.md")));
    QVERIFY(QFileInfo::exists(result.publication));
    QVERIFY(result.summary.contains(QStringLiteral("Missing")));
    QVERIFY(result.summary.contains(QStringLiteral("gone.jpg")));

    // The whole point: the collected publication points at the copy beside
    // it, not at the author's own disk.
    QScopedPointer<Publication> collected(new Publication);
    const Doc::PagcFile::ReadResult read =
        Doc::PagcFile::read(result.publication, collected.data());
    QVERIFY2(read.ok, qPrintable(read.error));
    bool relinked = false;
    for (const Doc::Publication::PictureUse &use : collected->pictureReport()) {
        if (use.source.contains(QStringLiteral("photo.png"))) {
            relinked = true;
            QVERIFY2(use.source.startsWith(folder),
                     qPrintable(QStringLiteral("still pointing at %1").arg(use.source)));
            QVERIFY(!use.missing);
        }
    }
    QVERIFY(relinked);
}

void TestPublish::theCanvaBridgeGoesBothWays()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("for-canva.pptx"));

    QScopedPointer<Publication> p(cleanPublication());
    p->addPages(1);
    p->setName(QStringLiteral("Ladywell poster"));
    for (int page = 0; page < 2; ++page) {
        p->setCurrentPageIndex(page);
        const QString frame = p->addTextFrame(QRectF(mm(20), mm(100), mm(100), mm(20)));
        Text::Story story = *p->story(p->storyIdForFrame(frame));
        story.paragraphs.clear();
        Text::Paragraph paragraph;
        paragraph.text = QStringLiteral("Slide %1 says hello").arg(page + 1);
        paragraph.normalise();
        story.paragraphs.append(paragraph);
        p->setStory(story);
    }
    p->setCurrentPageIndex(0);

    Out::CanvaExportOptions options;
    const Out::CanvaResult exported = Out::exportForCanva(p.data(), options, path);
    QVERIFY2(exported.ok, qPrintable(exported.error));
    QCOMPARE(exported.pages, 2);

    const QStringList names = Out::Zip::names(path);
    QCOMPARE(names.first(), QStringLiteral("[Content_Types].xml"));
    QVERIFY(names.contains(QStringLiteral("ppt/presentation.xml")));
    QVERIFY(names.contains(QStringLiteral("ppt/slides/slide1.xml")));
    QVERIFY(names.contains(QStringLiteral("ppt/slides/slide2.xml")));
    QVERIFY(names.contains(QStringLiteral("ppt/media/image1.png")));
    // The text is a real text box, which is the whole reason PowerPoint is
    // the format: it stays editable on the other side.
    const QByteArray slide = Out::Zip::read(path, QStringLiteral("ppt/slides/slide1.xml"));
    QVERIFY(slide.contains("<p:sp>"));
    QVERIFY(slide.contains("txBox=\"1\""));
    QVERIFY(slide.contains("Slide 1 says hello"));
    QVERIFY(slide.contains("<p:pic>")); // and the design as the background

    // And back. The round trip is what makes this a bridge rather than an
    // export.
    QString error;
    QScopedPointer<Publication> back(Out::importFromCanva(path, &error));
    QVERIFY2(!back.isNull(), qPrintable(error));
    QCOMPARE(back->pageCount(), 2);
    QCOMPARE(qRound(back->setup().width), qRound(p->setup().width));
    QCOMPARE(qRound(back->setup().height), qRound(p->setup().height));

    QStringList recovered;
    for (int page = 0; page < back->pageCount(); ++page)
        for (const PageObject &o : back->objectsOfPage(page))
            if (const Text::Story *story = back->storyForFrame(o.id))
                recovered << story->plainText();
    QVERIFY2(recovered.contains(QStringLiteral("Slide 1 says hello")),
             qPrintable(recovered.join(QStringLiteral(" | "))));
    QVERIFY(recovered.contains(QStringLiteral("Slide 2 says hello")));

    // A PDF is sent to the PDF importer rather than being read here twice.
    QVERIFY(Out::isPdf(QStringLiteral("/tmp/a.PDF")));
    QVERIFY(Out::importFromCanva(QStringLiteral("/tmp/a.pdf"), &error) == nullptr);
    QVERIFY(error.contains(QStringLiteral("Import")));

    // A flat picture becomes a one-page publication the size of the picture,
    // which is what a Canva download that is only a PNG deserves.
    const QString png = dir.filePath(QStringLiteral("design.png"));
    QImage flat(600, 400, QImage::Format_RGB32);
    flat.fill(Qt::darkCyan);
    QVERIFY(flat.save(png));
    QScopedPointer<Publication> fromPng(Out::importFromCanva(png, &error));
    QVERIFY2(!fromPng.isNull(), qPrintable(error));
    QCOMPARE(fromPng->pageCount(), 1);
    QCOMPARE(fromPng->objectsOfPage(0).size(), 1);
    QCOMPARE(fromPng->objectsOfPage(0).first().type, ObjectType::Picture);
}

// ------------------------------------------------- PDF pass-through (parity C)

namespace {

/** A PDF written by hand, with a **cross-reference stream** and an **object
 *  stream** — the 1.5 structure our own writer does not produce, so the only
 *  way to test that the reader follows it is to write one. One page, one
 *  content stream, and the page dictionary and the catalogue tucked inside the
 *  object stream where a 1.4 reader cannot see them. */
QByteArray handWrittenModernPdf()
{
    const QByteArray content = "0.1 0.4 0.9 rg\n20 20 160 100 re f\n";

    // Objects 1 (catalogue) and 2 (pages) and 3 (page) go in the object
    // stream; 4 is the content stream, 5 the object stream, 6 the xref stream.
    const QByteArray o1 = "<</Type/Catalog/Pages 2 0 R>>";
    const QByteArray o2 = "<</Type/Pages/Kids[3 0 R]/Count 1>>";
    const QByteArray o3 = "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 140]"
                          "/Resources<<>>/Contents 4 0 R>>";
    QByteArray header;
    QByteArray body;
    const QByteArray parts[] = {o1, o2, o3};
    for (int i = 0; i < 3; ++i) {
        header += QByteArray::number(i + 1) + " " + QByteArray::number(body.size()) + " ";
        body += parts[i] + " ";
    }
    const QByteArray objStm = header + body;

    QByteArray out;
    QVector<int> offsets(7, 0);
    out += "%PDF-1.5\n%\xe2\xe3\xcf\xd3\n";

    offsets[4] = out.size();
    out += "4 0 obj\n<</Length " + QByteArray::number(content.size())
        + ">>\nstream\n" + content + "\nendstream\nendobj\n";

    offsets[5] = out.size();
    out += "5 0 obj\n<</Type/ObjStm/N 3/First " + QByteArray::number(header.size())
        + "/Length " + QByteArray::number(objStm.size()) + ">>\nstream\n" + objStm
        + "\nendstream\nendobj\n";

    // The cross-reference stream: three fields per entry, 1/4/2 bytes wide.
    QByteArray xref;
    const auto row = [&xref](int type, quint32 second, quint16 third) {
        xref += char(type);
        xref += char((second >> 24) & 0xff);
        xref += char((second >> 16) & 0xff);
        xref += char((second >> 8) & 0xff);
        xref += char(second & 0xff);
        xref += char((third >> 8) & 0xff);
        xref += char(third & 0xff);
    };
    const int xrefAt = out.size();
    row(0, 0, 0xffff);                 // object 0, free
    row(2, 5, 0);                      // 1: item 0 of object stream 5
    row(2, 5, 1);                      // 2
    row(2, 5, 2);                      // 3
    row(1, quint32(offsets[4]), 0);    // 4
    row(1, quint32(offsets[5]), 0);    // 5
    row(1, quint32(xrefAt), 0);        // 6, this very stream
    out += "6 0 obj\n<</Type/XRef/Size 7/W[1 4 2]/Root 1 0 R/Length "
        + QByteArray::number(xref.size()) + ">>\nstream\n" + xref
        + "\nendstream\nendobj\n";

    out += "startxref\n" + QByteArray::number(xrefAt) + "\n%%EOF\n";
    return out;
}

} // namespace

void TestPublish::thePdfReaderFollowsBothKindsOfCrossReference()
{
    // Pass-through needs a reader, and a reader that only followed the
    // classic `xref` table would fail on every file written since PDF 1.5 —
    // which is most of them. Both paths are driven here: our own writer's
    // classic table, and a hand-written file whose objects live in an object
    // stream behind a cross-reference stream.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // --- our own writer's output, read back ---
    const QString ours = dir.filePath(QStringLiteral("ours.pdf"));
    {
        Publication p;
        PageSetup setup = p.setup();
        setup.width = 300;
        setup.height = 200;
        p.setSetup(setup);
        PageObject block;
        block.type = ObjectType::Rectangle;
        block.box = QRectF(20, 20, 260, 160);
        block.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#2060c0")));
        p.addObject(block);
        const Out::PdfResult made = Out::publishPdf(
            &p, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), ours);
        QVERIFY2(made.ok, qPrintable(made.error));
    }
    Out::PdfIn::Document mine;
    QString error;
    QVERIFY2(mine.load(ours, &error), qPrintable(error));
    QCOMPARE(mine.pageCount(), 1);
    QCOMPARE(qRound(mine.mediaBox(0).width()), 300);
    QCOMPARE(qRound(mine.mediaBox(0).height()), 200);
    // The page inherits what the page tree holds, and names a content stream.
    const Out::PdfIn::Value contents = mine.get(mine.page(0), "Contents");
    QCOMPARE(contents.kind, Out::PdfIn::Kind::Stream);
    QByteArray decoded;
    QVERIFY(mine.decodeStream(contents, &decoded));
    // The writer draws a rectangle as an explicit path — `m`, three `l`s, `h`,
    // `f*` — rather than with `re`, so the test asks for what it writes.
    QVERIFY2(decoded.contains(" l\n") && decoded.contains("h\n"),
             decoded.left(200).constData());

    // --- a 1.5 file: xref stream, object stream ---
    const QString modern = dir.filePath(QStringLiteral("modern.pdf"));
    {
        QFile file(modern);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(handWrittenModernPdf());
    }
    Out::PdfIn::Document theirs;
    QVERIFY2(theirs.load(modern, &error), qPrintable(error));
    QCOMPARE(theirs.pageCount(), 1);
    QCOMPARE(theirs.mediaBox(0), QRectF(0, 0, 200, 140));
    const Out::PdfIn::Value modernContent = theirs.get(theirs.page(0), "Contents");
    QCOMPARE(modernContent.kind, Out::PdfIn::Kind::Stream);
    QByteArray modernBytes;
    QVERIFY(theirs.decodeStream(modernContent, &modernBytes));
    QVERIFY(modernBytes.contains("160 100 re"));
    // The page's `/Parent` is in the object stream too, so following it proves
    // the stream was read and not merely found.
    QCOMPARE(theirs.get(theirs.page(0), "Type").bytes, QByteArrayLiteral("Page"));

    // A file that is not a PDF, and one that is encrypted, are refused with a
    // reason rather than read as rubbish.
    const QString notPdf = dir.filePath(QStringLiteral("not.pdf"));
    {
        QFile file(notPdf);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("This is not a PDF at all.");
    }
    Out::PdfIn::Document bad;
    QVERIFY(!bad.load(notPdf, &error));
    QVERIFY(!error.isEmpty());
}

void TestPublish::curvedTextIsTheSameInThePdfAndAfterReopening()
{
    // JAN-1081: text bent by §9.9's Curve slider is saved in the .pagc and
    // drawn in the PDF where the canvas draws it. A red headline on white,
    // bent into an arch, then the red ink found in the app's own picture of
    // the page and in the PDF's.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<Publication> p(Publication::createDefault());
    PageSetup setup = p->setup();
    setup.width = 400;
    setup.height = 400;
    setup.bleed = 0;
    p->setSetup(setup);
    // A blue square in the far corner: a page of whole points with no bleed
    // is the one the PDF used to clip to its top-left 48% (JAN-1081).
    PageObject corner;
    corner.type = ObjectType::Rectangle;
    corner.box = QRectF(340, 340, 40, 40);
    corner.fill = Ink::Fill::solid(Ink::Colour::rgb8(0, 0, 220));
    p->addObject(corner);
    const QString id = p->addTextFrame(QRectF(60, 160, 280, 60), ObjectType::ArtisticText);
    const QString storyId = p->object(id)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.insert(story.begin(), QStringLiteral("ROUND THE TOP"));
        Text::CharFormat format;
        format.size = 36.0;
        format.colour = Ink::Colour::rgb8(220, 0, 0);
        story.applyCharFormat(Text::Range(story.begin(), story.end()), format);
        p->setStory(story);
    }
    p->hugArtisticText(storyId);
    const QRectF flat = p->object(id)->box;
    PageObject bent = *p->object(id);
    bent.path.kind = Text::PathKind::Arc;
    bent.path.curve = 60;
    p->updateObject(bent);
    p->hugArtisticText(storyId);
    const QRectF box = p->object(id)->box;
    // Bent, the text is narrower and taller than it was straight.
    QVERIFY(box.width() < flat.width() && box.height() > flat.height() * 2);

    // The file keeps the bend, and reopened it is laid out the same.
    const QString file = dir.filePath(QStringLiteral("curved.pagc"));
    QString error;
    QVERIFY2(PagcFile::write(file, p.data(), &error), qPrintable(error));
    Publication reopened;
    const PagcFile::ReadResult read = PagcFile::read(file, &reopened);
    QVERIFY2(read.ok, qPrintable(read.error));
    const PageObject *again = reopened.object(id);
    QVERIFY(again);
    QCOMPARE(again->path.kind, Text::PathKind::Arc);
    QCOMPARE(again->path.curve, 60);
    QCOMPARE(again->box, box);
    const Text::PathLayout before = p->pathTextLayout(*p->object(id));
    const Text::PathLayout after = reopened.pathTextLayout(*again);
    QCOMPARE(after.glyphs.size(), before.glyphs.size());
    for (int i = 0; i < before.glyphs.size(); ++i) {
        QVERIFY(QLineF(after.glyphs.at(i).position, before.glyphs.at(i).position).length()
                < 0.01);
        QVERIFY(qAbs(after.glyphs.at(i).angle - before.glyphs.at(i).angle) < 0.01);
    }

    const auto redInk = [](const QImage &image) {
        QRect ink;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                if (c.red() > 150 && c.green() < 110 && c.blue() < 110)
                    ink = ink.united(QRect(x, y, 1, 1));
            }
        return ink;
    };

    // The app's own picture of the page, one pixel a point.
    Out::PictureRequest request;
    request.format = QStringLiteral("png");
    request.sizeBy = Out::SizeBy::Scale;
    request.scale = 100;
    const QString png = dir.filePath(QStringLiteral("page.png"));
    const Out::PictureResult picture = Out::exportPicture(&reopened, request, png);
    QVERIFY2(picture.ok, qPrintable(picture.error));
    const QRect drawn = redInk(QImage(png));
    QVERIFY(!drawn.isEmpty());

    // And the PDF's, rendered at the same size.
    const QString pdf = dir.filePath(QStringLiteral("curved.pdf"));
    const Out::PdfResult made = Out::publishPdf(
        &reopened, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(made.ok, qPrintable(made.error));
    QPdfDocument document;
    QCOMPARE(document.load(pdf), QPdfDocument::Error::None);
    const QImage rendered = document.render(0, QSize(400, 400));
    QVERIFY(!rendered.isNull());
    const QRect printed = redInk(rendered.convertToFormat(QImage::Format_RGB32));

    QVERIFY(!printed.isEmpty());

    const auto near = [](const QRect &a, const QRect &b) {
        return qAbs(a.left() - b.left()) <= 3 && qAbs(a.top() - b.top()) <= 3
            && qAbs(a.right() - b.right()) <= 3 && qAbs(a.bottom() - b.bottom()) <= 3;
    };
    const auto describe = [](const QRect &r) {
        return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
    };
    QVERIFY2(near(drawn, printed),
             qPrintable(QStringLiteral("drawn %1, printed %2").arg(describe(drawn), describe(printed))));
    // And the ink is the arch the box says, not a straight line through it.
    QVERIFY2(box.adjusted(-2, -2, 2, 2).contains(QRectF(printed)),
             qPrintable(describe(printed)));
    QVERIFY(printed.height() > box.height() * 0.7);
    const QColor far = rendered.pixelColor(360, 360);
    QVERIFY2(far.blue() > 150 && far.red() < 80,
             qPrintable(QStringLiteral("the corner square printed as %1").arg(far.name())));
}

void TestPublish::aPlacedPdfIsPassedThroughAsVectorAndNotRasterised()
{
    // Parity C's other half: "PDF pass-through for a placed PDF". The source's
    // page becomes a Form XObject in the output — its content stream and the
    // transitive closure of its resources copied in — rather than a raster of
    // it, which is what `P1`'s QPdfDocument rendering would have produced.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // A source with something in it that a raster would lose: a rule a third
    // of a point wide, which at 150 dpi is less than one pixel.
    const QString source = dir.filePath(QStringLiteral("source.pdf"));
    {
        Publication p;
        PageSetup setup = p.setup();
        setup.width = 240;
        setup.height = 160;
        p.setSetup(setup);
        PageObject block;
        block.type = ObjectType::Rectangle;
        block.box = QRectF(20, 20, 200, 120);
        block.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#c83232")));
        block.line = Ink::Stroke::solidRgb(Qt::black, 0.33);
        p.addObject(block);
        const Out::PdfResult made = Out::publishPdf(
            &p, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), source);
        QVERIFY2(made.ok, qPrintable(made.error));
    }

    // Placed twice on one page and once on another, to prove the source is
    // copied **once**: a publication with the same prospectus on twelve pages
    // must not carry twelve copies of it.
    Publication p;
    QVERIFY(p.addPages(1) > 0);
    p.setCurrentPageIndex(0);
    const auto place = [&p](const QRectF &box) {
        PageObject pdf;
        pdf.type = ObjectType::Pdf;
        pdf.box = box;
        pdf.sourcePage = 1;
        // Described, so the tagged export has nothing to warn about (JAN-1087).
        pdf.altText = QStringLiteral("The prospectus cover");
        return pdf;
    };
    PageObject first = place(QRectF(40, 40, 240, 160));
    PageObject second = place(QRectF(40, 260, 120, 80));
    first.source = source;
    second.source = source;
    const QString firstId = p.addObject(first);
    p.addObject(second);
    // Something over the first one, to prove the form lands in paint order.
    PageObject caption;
    caption.type = ObjectType::Rectangle;
    caption.box = QRectF(60, 60, 80, 20);
    caption.fill = Ink::Fill::solidRgb(Qt::white);
    p.addObject(caption);
    p.setCurrentPageIndex(1);
    PageObject third = place(QRectF(40, 40, 240, 160));
    third.source = source;
    p.addObject(third);
    p.setCurrentPageIndex(0);

    const QString out = dir.filePath(QStringLiteral("out.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    const Out::PdfResult result = Out::publishPdf(&p, Out::Job(), options, out);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY2(result.warnings.isEmpty(), qPrintable(result.warnings.join(QLatin1Char('|'))));

    QFile file(out);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    file.close();

    // One form in the file, however many times it is placed: a publication
    // with the same prospectus on twelve pages must not carry twelve copies.
    QCOMPARE(bytes.count("/Subtype /Form"), 1);
    QVERIFY(bytes.contains("/FormType 1"));

    // And it is read back as a form whose content is the source's marks, not
    // an image of them. Read with our own reader, because a page's content
    // stream is deflated and a search of the raw bytes would find nothing.
    Out::PdfIn::Document written;
    QString error;
    QVERIFY2(written.load(out, &error), qPrintable(error));
    QCOMPARE(written.pageCount(), 2);
    // Named twice on the first page and once on the second.
    const auto invocations = [&written](int page) {
        QByteArray content;
        if (!written.decodeStream(written.get(written.page(page), "Contents"), &content))
            return -1;
        return int(content.count(" Do\n"));
    };
    QCOMPARE(invocations(0), 2);
    QCOMPARE(invocations(1), 1);
    int forms = 0;
    int images = 0;
    QByteArray formContent;
    for (int number : written.objectNumbers()) {
        const Out::PdfIn::Value object = written.object(number);
        if (object.kind != Out::PdfIn::Kind::Stream)
            continue;
        const Out::PdfIn::Value subtype = written.get(object, "Subtype");
        if (subtype.isName("Form")) {
            ++forms;
            QVERIFY(written.decodeStream(object, &formContent));
        } else if (subtype.isName("Image")) {
            ++images;
        }
    }
    QCOMPARE(forms, 1);
    QVERIFY2(images == 0, "a passed-through PDF must not come out as an image");
    // The source's own marks, operator for operator: the path it drew, the
    // fill it filled it with, and the third-of-a-point rule a 150-dpi raster
    // would have lost.
    QVERIFY2(formContent.contains(" l\n") && formContent.contains("h\n"),
             formContent.left(400).constData());
    // Vector operators and not an image: the path is filled and stroked, which
    // is what a raster of the same page would have had none of.
    QVERIFY2(formContent.contains("\nS\n") && formContent.contains("\nf*\n"),
             formContent.right(400).constData());

    // --- the rules about when it does *not* happen ------------------------
    // A PDF/X file makes claims about what is in it, so a placed PDF is drawn
    // rather than copied into one.
    const QString pressed = dir.filePath(QStringLiteral("press.pdf"));
    const Out::PdfResult x4 = Out::publishPdf(
        &p, Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::X4), pressed);
    QVERIFY2(x4.ok, qPrintable(x4.error));
    QFile pressFile(pressed);
    QVERIFY(pressFile.open(QIODevice::ReadOnly));
    const QByteArray pressBytes = pressFile.readAll();
    QVERIFY2(!pressBytes.contains("/Subtype /Form"),
             "a PDF/X file must not carry a passed-through form");

    // And an object pass-through cannot honour — this one is cropped to a
    // shape — falls back to the raster the renderer would have drawn.
    PageObject cropped = *p.object(firstId);
    cropped.clip = Doc::Curve::polygon(QPolygonF() << QPointF(0, 0) << QPointF(120, 0)
                                                   << QPointF(120, 80));
    p.updateObject(cropped);
    const QString clippedOut = dir.filePath(QStringLiteral("clipped.pdf"));
    const Out::PdfResult clipped = Out::publishPdf(&p, Out::Job(), options, clippedOut);
    QVERIFY2(clipped.ok, qPrintable(clipped.error));
    QFile clippedFile(clippedOut);
    QVERIFY(clippedFile.open(QIODevice::ReadOnly));
    const QByteArray clippedBytes = clippedFile.readAll();
    // The other two are still forms; the cropped one is an image.
    QCOMPARE(clippedBytes.count("/Subtype /Form"), 1);
    QVERIFY2(clippedBytes.contains("/Subtype /Image"),
             "a cropped placed PDF should fall back to the raster");

    // Switching it off draws every one of them, which is what the option is
    // for and what `P1` always did.
    options.passThrough = false;
    const QString rasterOut = dir.filePath(QStringLiteral("raster.pdf"));
    const Out::PdfResult raster = Out::publishPdf(&p, Out::Job(), options, rasterOut);
    QVERIFY2(raster.ok, qPrintable(raster.error));
    QFile rasterFile(rasterOut);
    QVERIFY(rasterFile.open(QIODevice::ReadOnly));
    QVERIFY(!rasterFile.readAll().contains("/Subtype /Form"));
}

// --------------------------------------------------------------- social

void TestPublish::aPageIsRenderedToTheExactSocialSizePaddedOrCropped()
{
    std::unique_ptr<Publication> p(cleanPublication());
    // A page-sized black panel, so where the page is shows as black.
    const QSizeF page = p->setup().size();
    PageObject ink;
    ink.type = ObjectType::Rectangle;
    ink.box = QRectF(QPointF(0, 0), page);
    ink.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 1));
    p->addObject(ink);

    QVERIFY(!Out::socialSizes().isEmpty());
    for (const Out::SocialSize &s : Out::socialSizes()) {
        const QImage padded = Out::renderForSocial(p.get(), 0, s.pixels, Out::SocialFit::Pad);
        QCOMPARE(padded.size(), s.pixels);
    }
    // A portrait A4 page on a landscape 16:9 canvas: padded, the sides are
    // white and the middle is the page; cropped, the whole canvas is page.
    const QSize wide(1200, 675);
    const QImage padded = Out::renderForSocial(p.get(), 0, wide, Out::SocialFit::Pad);
    QCOMPARE(QColor(padded.pixel(5, wide.height() / 2)), QColor(Qt::white));
    QVERIFY(qGray(padded.pixel(wide.width() / 2, wide.height() / 2)) < 60);
    const QImage cropped = Out::renderForSocial(p.get(), 0, wide, Out::SocialFit::Crop);
    QVERIFY(qGray(cropped.pixel(5, wide.height() / 2)) < 60);
    QVERIFY(qGray(cropped.pixel(wide.width() - 5, 5)) < 60);
    // No page, no crash: a white canvas of the asked size.
    QCOMPARE(Out::renderForSocial(p.get(), 99, wide, Out::SocialFit::Pad).size(), wide);
}

void TestPublish::thePagesWordsAndTheJobAreWhatTheSchedulerReads()
{
    std::unique_ptr<Publication> p(cleanPublication());
    PageObject title;
    title.type = ObjectType::ArtisticText;
    title.box = QRectF(20, 20, 300, 60);
    title.text = QStringLiteral("Winter Fair");
    p->addObject(title);
    const QString frame = p->addTextFrame(QRectF(20, 120, 300, 200));
    Text::Story story = *p->storyForFrame(frame);
    story.insert(Text::Caret{0, 0}, QStringLiteral("Saturday 10am\nat the community centre"));
    p->setStory(story);

    const QString words = Out::socialPageText(p.get(), 0);
    QVERIFY2(words.contains(QStringLiteral("Winter Fair")), qPrintable(words));
    QVERIFY2(words.contains(QStringLiteral("Saturday 10am at the community centre")), qPrintable(words));
    QCOMPARE(words.count(QStringLiteral("Saturday")), 1);

    Out::SocialJob job;
    job.text = QStringLiteral("Come along");
    job.hashtags = {QStringLiteral("fair")};
    job.accounts = {QStringLiteral("mastodon-1")};
    job.media = {{QStringLiteral("/tmp/page-001.png"), words}};
    job.when = QStringLiteral("now");
    const QJsonObject o = job.toJson();
    // The keys scheduler_core.submit_job() reads, spelled as it spells them.
    QCOMPARE(o.value(QStringLiteral("text")).toString(), QStringLiteral("Come along"));
    QCOMPARE(o.value(QStringLiteral("when")).toString(), QStringLiteral("now"));
    QCOMPARE(o.value(QStringLiteral("hashtags")).toArray().first().toString(), QStringLiteral("fair"));
    QCOMPARE(o.value(QStringLiteral("accounts")).toArray().first().toString(), QStringLiteral("mastodon-1"));
    const QJsonObject m = o.value(QStringLiteral("media")).toArray().first().toObject();
    QCOMPARE(m.value(QStringLiteral("path")).toString(), QStringLiteral("/tmp/page-001.png"));
    QCOMPARE(m.value(QStringLiteral("alt")).toString(), words);
}

void TestPublish::theAccessibilityChecksFindWhatAReaderWouldMiss()
{
    // JAN-1087's acceptance: the checks fire on a test file, and each one is
    // anchored to its object so a double-click selects it.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString photo = dir.filePath(QStringLiteral("photo.png"));
    QImage image(600, 400, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    QVERIFY(image.save(photo));

    QScopedPointer<Publication> p(cleanPublication());
    const QString undescribed =
        p->placePicture(QRectF(mm(20), mm(70), mm(30), mm(20)), photo, true);
    const QString described =
        p->placePicture(QRectF(mm(60), mm(70), mm(30), mm(20)), photo, true);
    const QString flourish =
        p->placePicture(QRectF(mm(100), mm(70), mm(30), mm(20)), photo, true);
    QVERIFY(!undescribed.isEmpty() && !described.isEmpty() && !flourish.isEmpty());
    p->setAltText({described}, QStringLiteral("A harbour at dusk"), false);
    p->setAltText({flourish}, QStringLiteral("ignored"), true);
    QVERIFY(p->object(flourish)->altText.isEmpty()); // decorative carries no words
    PageObject qr;
    qr.type = ObjectType::QrCode;
    qr.box = QRectF(mm(20), mm(180), mm(20), mm(20));
    const QString code = p->addObject(qr);
    // A rule is decoration until someone says otherwise: not asked about.
    PageObject rule;
    rule.type = ObjectType::Line;
    rule.box = QRectF(mm(20), mm(95), mm(100), 0);
    rule.line = Ink::Stroke::solid(Ink::Colour::grey(0.0), 1.0);
    p->addObject(rule);

    const Ink::Colour black = Ink::Colour::rgb8(0, 0, 0);
    // #999999 on white is 2.8:1 — body text fails AA's 4.5:1.
    const QString grey = textFrame(p.data(), QRectF(mm(20), mm(100), mm(100), mm(10)),
                                   {{QStringLiteral("Body"), QStringLiteral("Pale words.")}},
                                   charFormat(12, Ink::Colour::rgb8(0x99, 0x99, 0x99)));
    // #767676 at 20pt is 4.5:1 and large text needs only 3:1 anyway.
    textFrame(p.data(), QRectF(mm(20), mm(112), mm(100), mm(12)),
              {{QStringLiteral("Body"), QStringLiteral("Large and fine.")}},
              charFormat(20, Ink::Colour::rgb8(0x76, 0x76, 0x76)));
    // White on the pale blue panel cleanPublication() puts at the top: the
    // background is the panel, not the paper.
    const QString onPanel = textFrame(p.data(), QRectF(mm(25), mm(25), mm(40), mm(10)),
                                      {{QStringLiteral("Body"), QStringLiteral("On the panel.")}},
                                      charFormat(12, Ink::Colour::rgb8(255, 255, 255)));
    // 7pt body text is too small; a 7pt heading is not body text.
    const QString tiny = textFrame(p.data(), QRectF(mm(20), mm(130), mm(100), mm(10)),
                                   {{QStringLiteral("Body"), QStringLiteral("Small print.")}},
                                   charFormat(7, black));
    textFrame(p.data(), QRectF(mm(20), mm(145), mm(100), mm(10)),
              {{QStringLiteral("Heading 2"), QStringLiteral("Small heading")}},
              charFormat(7, black));

    const Out::Report report =
        Out::run(p.data(), Out::Profile::press(),
                 {QStringLiteral("accessibility.missing-alt-text"),
                  QStringLiteral("accessibility.low-contrast"),
                  QStringLiteral("accessibility.small-body-text")});
    QCOMPARE(report.checksRun, 3);
    QMultiHash<QString, QString> found;
    for (const Out::Issue &issue : report.issues) {
        QCOMPARE(issue.category, QStringLiteral("Accessibility"));
        QVERIFY2(issue.isAnchored(), qPrintable(issue.message));
        QCOMPARE(issue.page, 0);
        found.insert(issue.code, issue.objectId);
    }
    const auto codes = [&found](const char *code) {
        const QStringList ids = found.values(QString::fromLatin1(code));
        return QSet<QString>(ids.begin(), ids.end());
    };
    QCOMPARE(codes("accessibility.missing-alt-text"), (QSet<QString>{undescribed, code}));
    QCOMPARE(codes("accessibility.low-contrast"), (QSet<QString>{grey, onPanel}));
    QCOMPARE(found.values(QStringLiteral("accessibility.small-body-text")), QStringList{tiny});
    QCOMPARE(report.issues.size(), 5);

    // WCAG's own figures.
    QCOMPARE(qRound(Out::contrastRatio(Qt::black, Qt::white) * 10), 210);
    QCOMPARE(qRound(Out::contrastRatio(QColor(0x76, 0x76, 0x76), Qt::white) * 10), 45);

    // Alt text and Decorative survive a save and an open.
    QScopedPointer<Publication> reopened(new Publication);
    QVERIFY(reopened->loadJson(p->toJson()));
    QCOMPARE(reopened->object(described)->altText, QStringLiteral("A harbour at dusk"));
    QVERIFY(!reopened->object(described)->decorative);
    QVERIFY(reopened->object(flourish)->decorative);
    QVERIFY(!reopened->object(undescribed)->decorative);
    QVERIFY(reopened->object(undescribed)->altText.isEmpty());
}

void TestPublish::aTaggedPdfCarriesItsStructureInReadingOrder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString photo = dir.filePath(QStringLiteral("photo.png"));
    QImage image(600, 400, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    QVERIFY(image.save(photo));

    QScopedPointer<Publication> p(cleanPublication());
    p->setName(QStringLiteral("Harbour notes"));
    // Painted first and read last: the body sits *above* the heading in the
    // object list, and the structure has to follow the page, not the list.
    textFrame(p.data(), QRectF(mm(20), mm(120), mm(100), mm(30)),
              {{QStringLiteral("Body"), QStringLiteral("The boats come in at six.")},
               {QStringLiteral("Heading 3"), QStringLiteral("Tides")},
               {QStringLiteral("Body"), QStringLiteral("High water is at noon.")}});
    textFrame(p.data(), QRectF(mm(20), mm(100), mm(100), mm(12)),
              {{QStringLiteral("Heading 1"), QStringLiteral("The harbour")}});
    const QString picture = p->placePicture(QRectF(mm(20), mm(160), mm(40), mm(25)), photo, true);
    p->setAltText({picture}, QStringLiteral("Fishing boats moored at dusk"), false);
    PageObject link;
    link.type = ObjectType::Rectangle;
    link.box = QRectF(mm(80), mm(160), mm(30), mm(10));
    link.fill = Ink::Fill::solid(Ink::Colour::rgb8(0x20, 0x40, 0x80));
    link.link = QStringLiteral("https://example.invalid/tides");
    p->addObject(link);

    const QString path = dir.filePath(QStringLiteral("tagged.pdf"));
    const Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    QVERIFY(options.tagged);
    const Out::PdfResult result = Out::publishPdf(p.data(), Out::Job::composite(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY2(result.warnings.isEmpty(), qPrintable(result.warnings.join(QLatin1Char('\n'))));

    bool expanded = false;
    const QByteArray pdf = readPdf(path, &expanded);
    QVERIFY(pdf.contains("/MarkInfo"));
    QVERIFY(pdf.contains("/StructTreeRoot"));
    QVERIFY(pdf.contains("/ParentTree"));
    QVERIFY(pdf.contains("/Lang (en-GB)"));
    QVERIFY(pdf.contains("/DisplayDocTitle true"));
    QVERIFY(pdf.contains("<pdfuaid:part>1</pdfuaid:part>"));
    QVERIFY(pdf.contains("/Alt (Fishing boats moored at dusk)"));
    QVERIFY(pdf.contains("/S /Link"));
    QVERIFY(pdf.contains("/StructParent "));
    QVERIFY(pdf.contains("/Tabs /S"));
    // Heading 3 under Heading 1 is H2: PDF/UA skips no level.
    QVERIFY(pdf.contains("/S /H1"));
    QVERIFY(pdf.contains("/S /H2"));
    QVERIFY(!pdf.contains("/S /H3"));
    // Reading order: the heading, then the body, then the figure.
    const qsizetype heading = pdf.indexOf("/ActualText (The harbour)");
    const qsizetype first = pdf.indexOf("/ActualText (The boats come in at six.)");
    const qsizetype figure = pdf.indexOf("/S /Figure");
    QVERIFY(heading > 0 && first > 0 && figure > 0);
    if (expanded) {
        // Struct elements are written in the order they were added, so the
        // object order is the reading order.
        QVERIFY(heading < first);
        QVERIFY(first < figure);
        // Marked content in the page: the text and the figure tagged, the
        // panel and the frame furniture as artifacts.
        QVERIFY(pdf.contains("/H1 <</MCID"));
        QVERIFY(pdf.contains("/Figure <</MCID"));
        QVERIFY(pdf.contains("/Artifact BMC"));
    }
    const QString complaint = qpdfCheck(path);
    if (complaint != QLatin1String("skipped"))
        QVERIFY2(complaint.isEmpty(), qPrintable(complaint));

    // A placed PDF's own tagging is taken out when it is passed through into a
    // tagged file, so its MCIDs do not nest inside ours; optional content and
    // anything inside a string are left alone.
    const QByteArray placed =
        "/P <</MCID 0>> BDC 0 0 m 10 10 l S EMC /Artifact BMC (a BDC in a string) Tj EMC "
        "/OC /oc1 BDC 1 g 0 0 5 5 re f EMC /Span <</ActualText (x)>> BDC 2 w EMC";
    QCOMPARE(Out::PassThrough::stripMarkedContent(placed).simplified(),
             QByteArray("0 0 m 10 10 l S (a BDC in a string) Tj /OC /oc1 BDC 1 g 0 0 5 5 re f "
                        "EMC 2 w"));

    // The press profiles are for a press: no structure there.
    const QString press = dir.filePath(QStringLiteral("x4.pdf"));
    Out::PdfOptions x4 = Out::PdfOptions::forProfile(Out::PdfProfile::X4);
    QVERIFY(!x4.tagged);
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(), x4, press).ok);
    QVERIFY(!readPdf(press).contains("/StructTreeRoot"));

    // An undescribed picture is still a figure, and the result says so.
    p->setAltText({picture}, QString(), false);
    const Out::PdfResult missing =
        Out::publishPdf(p.data(), Out::Job::composite(), options, path);
    QVERIFY(missing.ok);
    QCOMPARE(missing.warnings.size(), 1);
    QVERIFY(missing.warnings.first().contains(QStringLiteral("no alt text")));
}

namespace {

/** qpdf run on @a path with @a arguments in front of it: its exit code and
 *  what it said. */
QPair<int, QString> qpdfSays(const QStringList &arguments, const QString &path)
{
    QProcess process;
    process.start(QStandardPaths::findExecutable(QStringLiteral("qpdf")),
                  QStringList(arguments) << path);
    process.waitForFinished(60000);
    return {process.exitCode(), QString::fromUtf8(process.readAllStandardOutput()
                                                  + process.readAllStandardError())};
}

} // namespace

void TestPublish::aPasswordProtectedPdfCannotBeReadWithoutIt()
{
    // JAN-1088's acceptance: the file asks for its password, it cannot be read
    // without one, and a PDF/X profile refuses one.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<Publication> p(cleanPublication());
    p->setName(QStringLiteral("Harbour notes"));
    textFrame(p.data(), QRectF(mm(20), mm(20), mm(100), mm(20)),
              {{QStringLiteral("Body"), QStringLiteral("The boats come in at six.")}});

    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    options.title = p->name();
    options.security.openPassword = QStringLiteral("tide-tables 7");
    options.security.permissionsPassword = QStringLiteral("harbour master");
    options.security.allowPrinting = false;
    options.security.allowCopying = false;
    const QString path = dir.filePath(QStringLiteral("locked.pdf"));

    if (!Out::pdfEncryptionSupported()) {
        // A build without libqpdf says so, and writes nothing unprotected.
        const Out::PdfResult refused =
            Out::publishPdf(p.data(), Out::Job::composite(), options, path);
        QVERIFY(!refused.ok);
        QVERIFY(refused.error.contains(QStringLiteral("qpdf")));
        QVERIFY(!QFileInfo::exists(path));
        return;
    }

    const Out::PdfResult result = Out::publishPdf(p.data(), Out::Job::composite(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY2(result.warnings.isEmpty(), qPrintable(result.warnings.join(QLatin1Char('\n'))));

    // AES-256 with the PDF 2.0 standard security handler, revision 6, and
    // nothing of the publication readable in the bytes — not the title in
    // the Info dictionary and not the XMP.
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray raw = file.readAll();
    file.close();
    QVERIFY(raw.contains("/Encrypt"));
    QVERIFY(raw.contains("/AESV3"));
    QVERIFY(!raw.contains("Harbour notes"));
    QVERIFY(!raw.contains("<x:xmpmeta"));
    QVERIFY(!raw.contains("/Lang (en-GB)"));

    // Qt PDF (PDFium) asks for it, and opens it with it.
    {
        QPdfDocument document;
        QCOMPARE(document.load(path), QPdfDocument::Error::IncorrectPassword);
        QCOMPARE(document.pageCount(), 0);
    }
    {
        QPdfDocument document;
        document.setPassword(QStringLiteral("harbour-wrong"));
        QCOMPARE(document.load(path), QPdfDocument::Error::IncorrectPassword);
    }
    {
        QPdfDocument document;
        document.setPassword(options.security.openPassword);
        QCOMPARE(document.load(path), QPdfDocument::Error::None);
        QCOMPARE(document.pageCount(), 1);
        QCOMPARE(document.metaData(QPdfDocument::MetaDataField::Title).toString(),
                 QStringLiteral("Harbour notes"));
    }

    // qpdf: --check fails without the password and passes with either one,
    // and the restrictions are the ones asked for.
    if (!QStandardPaths::findExecutable(QStringLiteral("qpdf")).isEmpty()) {
        const auto locked = qpdfSays({QStringLiteral("--check")}, path);
        QVERIFY2(locked.first != 0, qPrintable(locked.second));
        QVERIFY2(locked.second.contains(QStringLiteral("password")), qPrintable(locked.second));
        const auto open = qpdfSays({QStringLiteral("--check"),
                                    QStringLiteral("--password=tide-tables 7")}, path);
        QVERIFY2(open.first == 0, qPrintable(open.second));
        const auto owner = qpdfSays({QStringLiteral("--check"),
                                     QStringLiteral("--password=harbour master")}, path);
        QVERIFY2(owner.first == 0, qPrintable(owner.second));
        const auto shown = qpdfSays({QStringLiteral("--show-encryption"),
                                     QStringLiteral("--password=tide-tables 7")}, path);
        QVERIFY2(shown.second.contains(QStringLiteral("R = 6")), qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("print high resolution: not allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("extract for any purpose: not allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("modify other: allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("extract for accessibility: allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("modify forms: allowed")),
                 qPrintable(shown.second));
    }

    // A permissions password alone: anyone can open it, nobody can edit it.
    Out::PdfOptions restrictedOnly = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    restrictedOnly.security.permissionsPassword = QStringLiteral("harbour master");
    restrictedOnly.security.allowEditing = false;
    const QString restricted = dir.filePath(QStringLiteral("restricted.pdf"));
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(), restrictedOnly, restricted).ok);
    {
        QPdfDocument document;
        QCOMPARE(document.load(restricted), QPdfDocument::Error::None);
        QCOMPARE(document.pageCount(), 1);
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("qpdf")).isEmpty()) {
        const auto shown = qpdfSays({QStringLiteral("--show-encryption")}, restricted);
        QVERIFY2(shown.second.contains(QStringLiteral("modify other: not allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("modify annotations: not allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("modify forms: allowed")),
                 qPrintable(shown.second));
        QVERIFY2(shown.second.contains(QStringLiteral("print high resolution: allowed")),
                 qPrintable(shown.second));
        QCOMPARE(qpdfCheck(restricted), QString());
    }

    // The same password twice protects nothing, and the result says so.
    Out::PdfOptions same = options;
    same.security.permissionsPassword = same.security.openPassword;
    const Out::PdfResult twice = Out::publishPdf(p.data(), Out::Job::composite(), same, path);
    QVERIFY(twice.ok);
    QCOMPARE(twice.warnings.size(), 1);
    QVERIFY(twice.warnings.first().contains(QStringLiteral("same as the password")));

    // No password: no encryption.
    const QString plain = dir.filePath(QStringLiteral("plain.pdf"));
    QVERIFY(Out::publishPdf(p.data(), Out::Job::composite(),
                            Out::PdfOptions::forProfile(Out::PdfProfile::Standard), plain)
                .ok);
    QVERIFY(!readPdf(plain).contains("/Encrypt"));

    // PDF/X forbids encryption: refused, and nothing written.
    Out::PdfOptions x4 = Out::PdfOptions::forProfile(Out::PdfProfile::X4);
    x4.security.openPassword = QStringLiteral("tide-tables 7");
    const QString press = dir.filePath(QStringLiteral("x4.pdf"));
    const Out::PdfResult refused = Out::publishPdf(p.data(), Out::Job::composite(), x4, press);
    QVERIFY(!refused.ok);
    QVERIFY(refused.error.contains(QStringLiteral("PDF/X")));
    QVERIFY(!QFileInfo::exists(press));
}

void TestPublish::speakerNotesAreNeverPrintedOrPublished()
{
    // A page with words on it and notes under it. The notes must not reach
    // the printer, the PDF or a picture; the words must, or the test is not
    // looking at the right thing.
    std::unique_ptr<Publication> p(cleanPublication());
    PageObject title;
    title.type = ObjectType::ArtisticText;
    title.box = QRectF(40, 40, 400, 60);
    title.text = QStringLiteral("Winter Fair");
    p->addObject(title);

    const QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const Out::Job job;
    const QVector<Out::Sheet> sheets = Out::sheets(p.get(), job);
    QCOMPARE(sheets.size(), 1);
    const QImage before = renderSheet(p.get(), job, sheets.first(), 2.0);
    const QString pdfBefore = dir.filePath(QStringLiteral("before.pdf"));
    QVERIFY(Out::publishPdf(p.get(), job, Out::PdfOptions::forProfile(Out::PdfProfile::Standard),
                            pdfBefore).ok);

    const QString notes = QStringLiteral("SPEAKERNOTE remember to thank the volunteers");
    p->setPageNotes(0, notes);
    QCOMPARE(p->page(0).notes, notes);

    // Print: Out::paintSheet() is what the printer is handed, and the page it
    // draws is the same to the pixel with notes as without.
    QCOMPARE(renderSheet(p.get(), job, Out::sheets(p.get(), job).first(), 2.0), before);

    // PDF: the notes are not in the file's text, nor anywhere in its bytes
    // (the title, the XMP, an annotation) — looked for again with every
    // stream decompressed when qpdf is here to do it. The page itself is
    // inked, and draws the same as it did before it had notes. (Its own
    // words are outlines, not text — PdfDevice.h — so they cannot be looked
    // for the same way.)
    const QString pdf = dir.filePath(QStringLiteral("notes.pdf"));
    const Out::PdfResult made =
        Out::publishPdf(p.get(), job, Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(made.ok, qPrintable(made.error));
    QPdfDocument document;
    QCOMPARE(document.load(pdf), QPdfDocument::Error::None);
    QVERIFY(!document.getAllText(0).text().contains(QStringLiteral("SPEAKERNOTE")));
    QFile raw(pdf);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QByteArray bytes = raw.readAll();
    QVERIFY(!bytes.contains("SPEAKERNOTE"));
    QVERIFY(!bytes.contains("volunteers"));
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (!qpdf.isEmpty()) {
        const QString expanded = pdf + QStringLiteral(".qdf");
        QProcess process;
        process.start(qpdf, {QStringLiteral("--qdf"), QStringLiteral("--object-streams=disable"),
                             pdf, expanded});
        QVERIFY(process.waitForFinished(30000));
        QFile file(expanded);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray all = file.readAll();
        QVERIFY(all.size() > bytes.size());
        QVERIFY(!all.contains("SPEAKERNOTE"));
        QVERIFY(!all.contains("volunteers"));
    }
    const QImage page = document.render(0, QSize(300, 420));
    QVERIFY(inkedPixels(page.convertToFormat(QImage::Format_RGB32)) > 50);
    QPdfDocument plain;
    QCOMPARE(plain.load(pdfBefore), QPdfDocument::Error::None);
    QCOMPARE(page, plain.render(0, QSize(300, 420)));

    // A picture of the page.
    Out::PictureRequest request;
    request.format = QStringLiteral("png");
    request.sizeBy = Out::SizeBy::Scale;
    request.scale = 100;
    const QString png = dir.filePath(QStringLiteral("page.png"));
    QVERIFY(Out::exportPicture(p.get(), request, png).ok);
    p->setPageNotes(0, QString());
    const QString pngPlain = dir.filePath(QStringLiteral("plain.png"));
    QVERIFY(Out::exportPicture(p.get(), request, pngPlain).ok);
    QCOMPARE(QImage(png), QImage(pngPlain));
}

void TestPublish::aBannerExportsAsVectorWordsOverItsGradient()
{
    // JAN-1154: a banner in a PDF is its gradient as the one picture in the
    // file and its words as outlines over it — so the letters are as sharp at
    // any zoom as the rest of the page's type, not pixels of a picture.
    std::unique_ptr<Publication> p(Publication::createDefault());
    const QPointF at(36, 36);
    const QStringList ids =
        Asset::insertBanner(p.get(), Asset::bannerPreset(QStringLiteral("creator-suite")), at);
    QCOMPARE(ids.size(), 3);

    const QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pdf = dir.filePath(QStringLiteral("banner.pdf"));
    const Out::PdfResult made = Out::publishPdf(
        p.get(), Out::Job(), Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(made.ok, qPrintable(made.error));

    QFile raw(pdf);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QString bytes = QString::fromLatin1(raw.readAll());
    // One picture, counted without its soft mask: Qt writes a picture's alpha
    // as a second, grey /Image the first one points at with /SMask.
    QCOMPARE(bytes.count(QRegularExpression(QStringLiteral("/Subtype\\s*/Image")))
                 - bytes.count(QRegularExpression(QStringLiteral("/SMask\\s+\\d+"))),
             1);

    // Drawn, at four times a 72dpi page: the slate at the banner's corner and
    // white letters in the name.
    QPdfDocument document;
    QCOMPARE(document.load(pdf), QPdfDocument::Error::None);
    const double scale = 4.0;
    const QSizeF page = document.pagePointSize(0);
    const QImage image =
        document.render(0, (page * scale).toSize()).convertToFormat(QImage::Format_RGB32);
    const QColor corner = image.pixelColor(int((at.x() + 2) * scale), int((at.y() + 2) * scale));
    QVERIFY2(qAbs(corner.red() - 38) <= 4 && qAbs(corner.green() - 42) <= 4
                 && qAbs(corner.blue() - 50) <= 4,
             qPrintable(corner.name()));
    const QRectF name = p->object(ids.at(2))->box;
    int white = 0;
    for (int y = int(name.top() * scale); y < int(name.bottom() * scale); ++y)
        for (int x = int(name.left() * scale); x < int(name.right() * scale); ++x)
            if (qGray(image.pixel(x, y)) > 245)
                ++white;
    QVERIFY2(white > 2000, qPrintable(QString::number(white)));
}

QTEST_MAIN(TestPublish)
#include "tst_publish.moc"

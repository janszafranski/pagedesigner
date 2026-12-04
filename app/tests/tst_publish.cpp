#include "colour/Pipeline.h"
#include "doc/Publication.h"
#include "doc/Units.h"
#include "out/Preflight.h"
#include "out/PrintJob.h"

#include <QImage>
#include <QPainter>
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

private Q_SLOTS:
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

    // ----------------------------------------------------------- print
    void aPageListIsReadAndWrittenBack();
    void aPageRangeChoosesSheetsNotPages();
    void aThirtyTwoPageBookletPrintsSixteenSidesOfEightSheets();
    void separationsProduceOnePlatePerInkIncludingTheSpot();
    void aPlateCarriesOnlyItsOwnInk();
    void overprintingBlackLeavesTheTintUnderItAlone();
    void printerMarksSitOutsideTheTrimAndNeverOnThePiece();
    void aNegativeSheetIsTheSheetInverted();
    void theMergePrintsTheMergeAndNotTheTemplate();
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

QTEST_MAIN(TestPublish)
#include "tst_publish.moc"

#include "TestEnvironment.h"

#include "doc/Publication.h"
#include "pic/AiImage.h"
#include "pic/Brush.h"
#include "pic/Cutout.h"
#include "pic/FloodFill.h"
#include "pic/ImageStore.h"
#include "pic/Inpaint.h"
#include "pic/JxrDecode.h"
#include "pic/Mask.h"
#include "pic/PhotoFilter.h"
#include "pic/Picture.h"
#include "pic/PictureLibrary.h"
#include "pic/QrCode.h"
#include "pic/Sample.h"
#include "pic/SelectionMask.h"
#include "pic/Segment.h"
#include "pic/Upscale.h"

#include <tuple>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QPainter>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

/** The symbols `theFrozenSymbolsHaveNotMoved()` expects, as
 *  `version/level/mask/sha1` lines — see that test for why they are ours and
 *  not another encoder's.
 *
 *  Two of the nine — version 1 at High and version 9 at High — are bit for bit
 *  what `qrencode -8` produces, which is the clearest evidence there is that
 *  the block table, the Reed–Solomon remainder, the interleaving and the
 *  zig-zag placement are right: those four have to agree exactly before the
 *  mask can be the only thing left to differ. */
static const char kFrozenQrSymbols[] =
    "1/low/3/8d77d2e35edd9ede1a04f2663424f2d20f97921e\n"
    "1/medium/4/11360a79f4902e7c053b1a4f362b3e484e1d0e10\n"
    "1/quartile/4/9dcbe550d48d5da2595e89e0c6eb44d03f3264f2\n"
    "1/high/4/7fdc9ccd2d4f2fcf01e732925cb1227d05f0d38d\n"
    "2/medium/2/e819f8680bd06573da4735557e4710bf4e373e3a\n"
    "5/low/3/80a7df712bc731f91dd0bbb4c7f6b82ad129e33b\n"
    "9/high/6/738304ad1babd2fae13b3f523effbdf53d051e25\n"
    "10/medium/6/28c5cdde3532f2b1cbc2ca28e85e7dd7a2053390\n"
    "34/quartile/3/e309776ecfbe04372d4a426163e0ec6d2f1e5313";

using namespace Pic;

/** The picture model (parity section G): how a picture sits in its frame, what
 *  crops it, the filter stack, the cutout, the QR encoder and the shared
 *  library.
 *
 *  The running window's half of section G is in tst_window. This file is the
 *  arithmetic and the pixels — the parts that have an answer a test can state
 *  exactly.
 */
class TestPictures : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();

    // --- Magic Eraser (JAN-1090) ---
    void magicEraserTilesEachPatchOfBrushwork();
    void magicEraserChangesOnlyWhatWasBrushed();
    void magicEraserFillsARealHoleWithTheRealModel();
    // --- Magic Expand (JAN-1091) ---
    void magicExpandTilesRunAlongEachNewStrip();
    void magicExpandWorksOutTheMarginsForAShape();
    void magicExpandAddsOnlyTheStripAndLeavesThePicture();
    void magicExpandCarriesASkyOnWithTheRealModel();

    void upscaleTilesCoverThePictureOnceWithAMarginRound();
    void upscaleKeepsEverySquareAndHalvesForTwo();
    void upscaleSharpensWithTheRealModelAndShowsNoSeams();
    void grabCodesThePromptAsSamTakesIt();
    void grabOffersTheWholeObjectSmallestFirst();
    void grabDropsSpecksAndLiftsOutExactly();
    void grabCutoutKeepsTheOutlineAndTheBrushesAdjustIt();
    void grabFindsAShapeWithTheRealModel();

    // --- the formats parity G names ---
    void everyNamedFormatIsInTheTable();
    void aFloodFillKeepsToItsRegionAndItsTolerance();
    void aFloodFillOnTransparencyIgnoresTheColourItHides();
    void anAntiAliasedFloodFillBlendsItsEdge();
    void theMagicWandSelectsAColourAsPhotoCraftsDoes();
    void theBrushPaintsPixelsAsPhotoCraftsDoes();
    void selectionMasksCombineAsPhotoCraftsDo();
    void expandGrowsTheSelectionByAnOctagon();
    void contractShrinksItAndKeepsThePicturesEdge();
    void featherBlursTheEdgeSymmetrically();
    void borderIsABandEachSideOfTheEdge();
    void smoothRemovesSpecksAndRoundsCorners();
    void growAndSimilarTakeInMatchingColours();
    void theEraserRubsPixelsOutAsPhotoCraftsDoes();
    void theEyedropperSamplesAsPhotoCraftsDoes();
    void theFileFilterOnlyOffersWhatCanBeRead();
    void aMissingFormatSaysHowToGetIt();

    // --- reading ---
    void aPictureReadsAtItsOwnSizeAndResolution();
    void aRealJpegXrDecodesAsTheReferenceDecoderDoes();
    void aJpegXrIsMeasuredWithoutBeingDecoded();
    void aJpegXrInsideAPublicationDecodesToo();
    void aBrokenJpegXrSaysSoRatherThanPlacingNothing();
    void aBareDibDecodesAsTheBmpItIsTheInsideOf();
    void aBareDibWithAPaletteFindsItsFirstRow();
    void aMissingFileSaysWhichFileIsMissing();
    void anEmbeddedPictureRoundTripsThroughADataUri();
    void aThumbnailDecodesSmallRatherThanScalingDown();
    void theStoreCachesByEverythingThatChangesThePicture();

    // --- the frame (§9.16, §9.17) ---
    void theFourScalingModesPlaceTheContent();
    void alignmentDecidesWhereTheSlackGoes();
    void panAndZoomMoveThePictureInsideTheFrame();
    void panIsClampedSoAFillingPictureCannotLeaveAGap();
    void cropAmountsAreWhatFallsOutsideTheFrame();
    void typingACropMovesThePicture();
    void aNarrowerFrameCanKeepItsContent();
    void effectiveResolutionFollowsThePlacedSize();

    // --- filters and masks ---
    void aFilterWithEveryParameterAtItsInitialValueIsAnIdentity();
    void brightnessAndContrastMoveThePixels();
    void greyscaleIsNotAnIdentityDespiteHavingNoParameters();
    void theStackAppliesInOrder();
    void aBrushedFilterOnlyTouchesWhatWasBrushed();
    void aFilterAddedUnderTheAntsOnlyChangesTheSelection();
    void theFingerprintChangesWhenThePictureWould();
    void aFilterStackSurvivesJson();
    void hueSaturationTurnsAndColourises();
    void anOldSaturationFilterStillOpens();
    void autoFocusBlursBehindTheSubjectWithoutAHalo();
    void faceRetouchSmoothsSkinAndKeepsItsEdges();

    // --- the cutout ---
    void aUniformBackgroundIsSampledFromTheCorners();
    void aPhotographHasNoUniformBackgroundToFind();
    void removingAUniformBackgroundLeavesTheSubject();
    void connectedToEdgeKeepsTheSubjectsOwnBackgroundColour();
    void theKeepBrushOverridesTheColourTest();
    void aMatteIsLaidUnderTheCutout();
    void aCutoutSurvivesJson();

    // --- QR codes ---
    void theBlockTableAgreesWithTheModuleCount();
    void capacitiesMatchTheStandard();
    void aSymbolSaysItsOwnVersionAndLevel();
    void everyCodeScansBack();
    void theFrozenSymbolsHaveNotMoved();
    void aCodeTooLongForVersion40IsRefused();
    void theSevenContentTypesEncodeTheirConventions();
    void theQrPathCoversTheDarkModulesAndNothingElse();

    // --- the shared library ---
    void theSharedPicturesFolderIsMadeOnDemand();
    void theLibraryFindsLeafDirectoriesThatHoldPictures();

    // --- the publication's pictures (doc/Pictures.cpp) ---
    void placingAPictureTakesItsOwnAspect();
    void anEmptyFrameSaysItIsEmpty();
    void aFrameShapeIsASmartShape();
    void embeddingAndExtractingAreTheTwoHalvesOfOneThing();
    void relinkingKeepsTheCropAndReplacingDoesNot();
    void theReportFindsMissingAndOutOfDatePictures();
    void updateOnChangeRereadsWhatMoved();
    void autoFlowFillsTheEmptyFramesInPageOrder();
    void aQrCodeObjectKeepsItselfSquareAndRefusesWhatWillNotFit();
    void aPictureSurvivesSaveAndReopen();

    // --- Create with AI (docs/CARRY-OVER.md §1) ---
    void theAiGeneratorAsksPollinationsForNothingButAPicture();
    void withNoNetworkTheAiGeneratorSaysSoInASentence();
    void theFreeLimitIsAWaitAndNotAFault();

private:
    /** One QR code worth encoding: what it says, at what level, and the
     *  version that has to come out. Shared by the three QR tests so that the
     *  structural check, the scan-back and the frozen symbols are all about
     *  the same set of codes. */
    struct QrCase
    {
        QString text;
        QrEcc ecc;
        int version;
    };
    static QVector<QrCase> qrCases();

    /** A picture whose four quadrants are four flat colours, so that anything
     *  that moves, crops or filters it can be checked by reading one pixel. */
    static QImage quadrants(int width = 80, int height = 40);
    /** A @a side × @a side picture: a flat background with a solid disc of a
     *  different colour in the middle — the cutout's test case. */
    static QImage discOnFlat(const QColor &background, const QColor &disc, int side = 64);
    static QString flatten(const QrCode &code);

    /** A real `.wdp` out of Jan's archive, or empty when the archive is not on
     *  this machine. A synthetic one would prove nothing that matters: the
     *  thing being tested is that *Serif's* bitmaps decode, and the two bugs
     *  worth catching — the alpha channel that silently decodes to nothing and
     *  the stride that silently scrambles — only show up on a file somebody
     *  else's encoder wrote. docs/CLEAN-ROOM.md is why it is found on disk and
     *  never committed. */
    static QString findRealJpegXr();

    QString m_jxrFixture;
};

void TestPictures::initTestCase()
{
    // QSettings is used by the filter favourites, and a test must not write
    // into the person's own settings.
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-tests"));
    QCoreApplication::setApplicationName(QStringLiteral("pagedesigner-tests"));

    m_jxrFixture = findRealJpegXr();
}

QString TestPictures::findRealJpegXr()
{
    // `$PAGEDESIGNER_WDP_FIXTURE` first, so a machine that keeps the archive
    // somewhere else can still run this — the same door `$PAGEDESIGNER_PPP_HELPER`
    // opens for `.ppp`.
    const QString named = qEnvironmentVariable("PAGEDESIGNER_WDP_FIXTURE");
    if (!named.isEmpty() && QFileInfo::exists(named))
        return named;

    // Then the two archive roots PagePlusPack.cpp already looks under, in the
    // same order. Any `.wdp` will do: the assertions below are about what the
    // decoder does with a file Serif wrote, not about one particular picture.
    const QStringList roots = {
        QDir::homePath() + QStringLiteral("/serif-archive"),
        QDir::homePath() + QStringLiteral("/Documents/Development/serif-archive"),
    };
    for (const QString &root : roots) {
        if (!QFileInfo::exists(root))
            continue;
        QDirIterator it(root, {QStringLiteral("*.wdp"), QStringLiteral("*.WDP")}, QDir::Files,
                        QDirIterator::Subdirectories);
        if (it.hasNext())
            return it.next();
    }
    return {};
}

QImage TestPictures::quadrants(int width, int height)
{
    QImage image(width, height, QImage::Format_ARGB32);
    QPainter p(&image);
    p.fillRect(0, 0, width / 2, height / 2, QColor(255, 0, 0));
    p.fillRect(width / 2, 0, width - width / 2, height / 2, QColor(0, 255, 0));
    p.fillRect(0, height / 2, width / 2, height - height / 2, QColor(0, 0, 255));
    p.fillRect(width / 2, height / 2, width - width / 2, height - height / 2, QColor(255, 255, 0));
    p.end();
    return image;
}

QImage TestPictures::discOnFlat(const QColor &background, const QColor &disc, int side)
{
    QImage image(side, side, QImage::Format_ARGB32);
    image.fill(background);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    p.setBrush(disc);
    p.drawEllipse(QRectF(side * 0.25, side * 0.25, side * 0.5, side * 0.5));
    p.end();
    return image;
}

QString TestPictures::flatten(const QrCode &code)
{
    QString out;
    out.reserve(code.size * code.size);
    for (int y = 0; y < code.size; ++y)
        for (int x = 0; x < code.size; ++x)
            out += code.at(x, y) ? QLatin1Char('1') : QLatin1Char('0');
    return out;
}

// ------------------------------------------------------------- the formats

void TestPictures::aFloodFillKeepsToItsRegionAndItsTolerance()
{
    // JAN-1046's paint bucket. A white square with a one-pixel black ring
    // round its middle, a grey 10 levels off white in one corner, and a
    // separate white island inside the ring.
    QImage image(40, 40, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setPen(Qt::black);
    p.drawRect(10, 10, 20, 20); // the ring: inside it is cut off from outside
    p.fillRect(0, 0, 5, 5, QColor(245, 245, 245));
    p.end();
    const QColor red(255, 0, 0);

    // Tolerance 0, contiguous: the outside white only — not the grey corner,
    // not the ring, not the inside of the ring.
    QImage a = image;
    const int changed = Pic::floodFill(a, QPoint(35, 35), red, 0, true);
    QVERIFY(changed > 0);
    QCOMPARE(a.pixelColor(35, 35), red);
    QCOMPARE(a.pixelColor(2, 2), QColor(245, 245, 245));
    QCOMPARE(a.pixelColor(10, 20), QColor(Qt::black));
    QCOMPARE(a.pixelColor(20, 20), QColor(Qt::white));

    // A tolerance that reaches 10 levels takes the corner too, but never the
    // black ring, and the ring still walls off the inside.
    QImage b = image;
    Pic::floodFill(b, QPoint(35, 35), red, 30, true);
    QCOMPARE(b.pixelColor(2, 2), red);
    QCOMPARE(b.pixelColor(10, 20), QColor(Qt::black));
    QCOMPARE(b.pixelColor(20, 20), QColor(Qt::white));

    // Not contiguous: every white pixel, inside the ring as well.
    QImage c = image;
    Pic::floodFill(c, QPoint(35, 35), red, 0, false);
    QCOMPARE(c.pixelColor(20, 20), red);
    QCOMPARE(c.pixelColor(10, 20), QColor(Qt::black));

    // Clicking the ring recolours the ring and nothing else — Jan's outline.
    QImage d = image;
    QCOMPARE(Pic::floodFill(d, QPoint(10, 20), red, 0, true), 4 * 20);
    QCOMPARE(d.pixelColor(30, 30), red);
    QCOMPARE(d.pixelColor(20, 20), QColor(Qt::white));

    // A paint colour inside the tolerance of the target still terminates, and
    // outside the image nothing happens.
    QImage e = image;
    QVERIFY(Pic::floodFill(e, QPoint(35, 35), QColor(250, 250, 250), 50, true) > 0);
    QCOMPARE(Pic::floodFill(e, QPoint(-1, 3), red, 0, true), 0);

    // 100% matches everything; the rule is Pinta's.
    QVERIFY(Pic::coloursMatch(Qt::black, Qt::white, 100));
    QVERIFY(!Pic::coloursMatch(Qt::black, Qt::white, 90));
    QVERIFY(Pic::coloursMatch(QColor(10, 10, 10), QColor(10, 10, 10), 0));
}

void TestPictures::aFloodFillOnTransparencyIgnoresTheColourItHides()
{
    // JAN-1058, PhotoCraft's MatchRule::Bucket: a transparent pixel is
    // nothing, whatever colour it keeps under alpha 0. A 30×10 picture,
    // transparent throughout: columns 0-9 hide black, 10-19 hide red, then
    // an opaque black wall at column 20 and transparency hiding blue past it.
    QImage image(30, 10, QImage::Format_ARGB32);
    for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 30; ++x)
            image.setPixel(x, y, x < 10 ? qRgba(0, 0, 0, 0)
                                 : x < 20 ? qRgba(255, 0, 0, 0)
                                 : x == 20 ? qRgba(0, 0, 0, 255)
                                           : qRgba(0, 0, 255, 0));
    const QColor green(0, 200, 0);

    // Tolerance 0, contiguous: every transparent pixel up to the wall, both
    // hidden colours, and not the wall or what is behind it.
    QImage a = image;
    QCOMPARE(Pic::floodFill(a, QPoint(2, 5), green, 0, true), 20 * 10);
    QCOMPARE(a.pixelColor(9, 5), green);
    QCOMPARE(a.pixelColor(19, 5), green);
    QCOMPARE(a.pixel(20, 5), qRgba(0, 0, 0, 255));
    QCOMPARE(a.pixel(25, 5), qRgba(0, 0, 255, 0));

    // Contiguous off: the transparency past the wall too.
    QImage b = image;
    QCOMPARE(Pic::floodFill(b, QPoint(2, 5), green, 0, false), 29 * 10);
    QCOMPARE(b.pixelColor(25, 5), green);

    // A visible seed still does not take transparency: the wall alone.
    QImage c = image;
    QCOMPARE(Pic::floodFill(c, QPoint(20, 5), green, 0, true), 10);
    QCOMPARE(c.pixel(19, 5), qRgba(255, 0, 0, 0));

    // And the rule a vector object's colours are matched by agrees.
    QVERIFY(Pic::coloursMatch(QColor(255, 0, 0, 0), QColor(0, 0, 255, 0), 0));
    QVERIFY(!Pic::coloursMatch(QColor(255, 0, 0, 0), QColor(255, 0, 0, 1), 0));
}

void TestPictures::anAntiAliasedFloodFillBlendsItsEdge()
{
    // JAN-1058, PhotoCraft's fringe_coverage: the region fills in full, and a
    // pixel just outside it takes the paint at 1 − over/216, `over` being how
    // many levels its largest channel is past the tolerance.
    // One row: white, white, the 128 grey of an anti-aliased edge, black.
    QImage row(4, 1, QImage::Format_ARGB32);
    row.setPixel(0, 0, qRgb(255, 255, 255));
    row.setPixel(1, 0, qRgb(255, 255, 255));
    row.setPixel(2, 0, qRgb(128, 128, 128));
    row.setPixel(3, 0, qRgb(0, 0, 0));
    const QColor red(255, 0, 0);

    QImage hard = row;
    QCOMPARE(Pic::floodFill(hard, QPoint(0, 0), red, 0, true, nullptr, false), 2);
    QCOMPARE(hard.pixel(2, 0), qRgb(128, 128, 128)); // the stair-step

    QImage soft = row;
    QCOMPARE(Pic::floodFill(soft, QPoint(0, 0), red, 0, true, nullptr, true), 3);
    QCOMPARE(soft.pixel(1, 0), qRgb(255, 0, 0));
    // k = 1 − 127/216 = 0.412: red over the grey at that coverage.
    QCOMPARE(soft.pixel(2, 0), qRgb(180, 75, 75));
    QCOMPARE(soft.pixel(3, 0), qRgb(0, 0, 0)); // past the fringe

    // A black outline next to the fill is too far past the tolerance to
    // take any, so a hard drawing keeps its line.
    QImage line(3, 1, QImage::Format_ARGB32);
    line.setPixel(0, 0, qRgb(255, 255, 255));
    line.setPixel(1, 0, qRgb(0, 0, 0));
    line.setPixel(2, 0, qRgb(255, 255, 255));
    QCOMPARE(Pic::floodFill(line, QPoint(0, 0), red, 0, true, nullptr, true), 1);
    QCOMPARE(line.pixel(1, 0), qRgb(0, 0, 0));

    // A diagonal counts: the fringe is 8-connected though the flood is not.
    QImage corner(2, 2, QImage::Format_ARGB32);
    corner.fill(qRgb(0, 0, 0));
    corner.setPixel(0, 0, qRgb(255, 255, 255));
    corner.setPixel(1, 1, qRgb(200, 200, 200));
    Pic::floodFill(corner, QPoint(0, 0), red, 0, true, nullptr, true);
    QVERIFY(corner.pixel(1, 1) != qRgb(200, 200, 200));

    // Clicked on transparency: each pixel touching the flood takes the paint
    // at 1 − α, its own transparency (PhotoCraft's rim_ring). PhotoCraft's
    // measured case: black at alpha 40 filled green is (0, 248, 0, 221).
    // Opaque art beside the hole stays exactly as it was.
    QImage hole(3, 1, QImage::Format_ARGB32);
    hole.setPixel(0, 0, qRgba(0, 0, 0, 0));
    hole.setPixel(1, 0, qRgba(0, 0, 0, 40));
    hole.setPixel(2, 0, qRgba(0, 0, 0, 0));
    QImage opaque = hole;
    opaque.setPixel(1, 0, qRgb(0, 0, 255));
    const QColor green(0, 255, 0);
    Pic::floodFill(hole, QPoint(0, 0), green, 0, true, nullptr, true);
    QCOMPARE(hole.pixel(0, 0), qRgb(0, 255, 0));
    QCOMPARE(hole.pixel(1, 0), qRgba(0, 248, 0, 221));
    QCOMPARE(Pic::floodFill(opaque, QPoint(0, 0), green, 0, true, nullptr, true), 1);
    QCOMPARE(opaque.pixel(1, 0), qRgb(0, 0, 255));

    // Inside marching ants the fringe keeps to them too: a fringe pixel the
    // selection does not cover is not touched.
    QImage masked = row;
    QImage ants(4, 1, QImage::Format_Grayscale8);
    ants.fill(0);
    ants.scanLine(0)[0] = 255;
    ants.scanLine(0)[1] = 255;
    QCOMPARE(Pic::floodFill(masked, QPoint(0, 0), red, 0, true, &ants, true), 2);
    QCOMPARE(masked.pixel(2, 0), qRgb(128, 128, 128));
}

void TestPictures::theEyedropperSamplesAsPhotoCraftsDoes()
{
    // JAN-1067: PhotoCraft's `sample_cmds.rs` tests
    // `sample_rect_centres_the_square_and_clips_to_the_canvas`,
    // `average_weights_by_alpha_and_ignores_garbage`,
    // `integer_average_rounds_native_half_levels_to_even` and
    // `integer_average_rounds_only_the_mean_and_weights_by_alpha`, at 8 bits.
    const QRect canvas(0, 0, 20, 10);
    QCOMPARE(Pic::sampleRect(QPoint(5, 5), 1, canvas), QRect(5, 5, 1, 1));
    QCOMPARE(Pic::sampleRect(QPoint(5, 5), 3, canvas), QRect(4, 4, 3, 3));
    QCOMPARE(Pic::sampleRect(QPoint(10, 5), 5, canvas), QRect(8, 3, 5, 5));
    // Corners and edges: the square is clipped.
    QCOMPARE(Pic::sampleRect(QPoint(0, 0), 5, canvas), QRect(0, 0, 3, 3));
    QCOMPARE(Pic::sampleRect(QPoint(19, 9), 11, canvas), QRect(14, 4, 6, 6));
    QCOMPARE(Pic::sampleRect(QPoint(10, 5), 101, canvas), canvas);
    // Off the picture, or not one of the sizes: nothing.
    QVERIFY(Pic::sampleRect(QPoint(-1, 3), 3, canvas).isEmpty());
    QVERIFY(Pic::sampleRect(QPoint(20, 3), 3, canvas).isEmpty());
    QVERIFY(Pic::sampleRect(QPoint(3, 3), 4, canvas).isEmpty());
    QVERIFY(Pic::sampleRect(QPoint(3, 3), 0, canvas).isEmpty());
    QVERIFY(!Pic::sampleColour(QImage(4, 4, QImage::Format_ARGB32), QPoint(4, 0), 1).isValid());

    // Opaque red beside opaque blue in a clear 3 by 3: the clear pixels do
    // not darken the average, and its alpha is the mean coverage, 2/9.
    QImage image(3, 3, QImage::Format_ARGB32);
    image.fill(qRgba(0, 255, 0, 0));
    image.setPixel(0, 0, qRgba(255, 0, 0, 255));
    image.setPixel(1, 0, qRgba(0, 0, 255, 255));
    // 127.5 rounds half to even.
    QCOMPARE(Pic::sampleColour(image, QPoint(1, 1), 3), QColor(128, 0, 128, 57));
    // A Point Sample is the pixel itself, alpha and all.
    QCOMPARE(Pic::sampleColour(image, QPoint(1, 0), 1), QColor(0, 0, 255, 255));
    QCOMPARE(Pic::sampleColour(image, QPoint(2, 2), 1), QColor(0, 255, 0, 0));
    // Nothing visible in the square: transparent black.
    QImage clear(5, 5, QImage::Format_ARGB32);
    clear.fill(qRgba(77, 77, 77, 0));
    QCOMPARE(Pic::sampleColour(clear, QPoint(2, 2), 5), QColor(0, 0, 0, 0));

    // Half levels round to even: 1 and 2 give 2, 128 and 129 give 128,
    // 129 and 130 give 130.
    for (const auto &[lo, want] : {std::pair{1, 2}, std::pair{128, 128}, std::pair{129, 130}}) {
        image.fill(qRgba(0, 0, 0, 0));
        image.setPixel(0, 0, qRgba(lo, lo, lo, 255));
        image.setPixel(1, 0, qRgba(lo + 1, lo + 1, lo + 1, 255));
        const QColor c = Pic::sampleColour(image, QPoint(1, 1), 3);
        QVERIFY2(c.red() == want && c.green() == want && c.blue() == want,
                 qPrintable(QStringLiteral("%1: %2").arg(lo).arg(c.name())));
    }
    // A half-opaque pixel counts half: 100 beside 107 at half alpha is 102.
    image.fill(qRgba(0, 0, 0, 0));
    image.setPixel(0, 0, qRgba(100, 100, 100, 255));
    image.setPixel(1, 0, qRgba(107, 107, 108, 128));
    const QColor half = Pic::sampleColour(image, QPoint(1, 1), 3);
    QCOMPARE(half.red(), 102);
    QCOMPARE(half.blue(), 103);
    // A premultiplied picture is read by its colour, not its colour darkened
    // (that would be 85). Premultiplied, 107 at alpha 128 is stored as 54,
    // which is 107.6 again, so the average is 103 rather than 102.
    QCOMPARE(Pic::sampleColour(image.convertToFormat(QImage::Format_ARGB32_Premultiplied),
                               QPoint(1, 1), 3)
                 .red(),
             103);
}

void TestPictures::theEraserRubsPixelsOutAsPhotoCraftsDoes()
{
    // JAN-1065: PhotoCraft's Eraser (`storytold/photocraft` @ `0214f0e`) is
    // the Brush's stroke with `erase` on: `px[a] *= 1 − k` (render.rs
    // `composite`), and the Block is `block_square` / `block_brush`.
    QImage picture(60, 40, QImage::Format_ARGB32);
    picture.fill(qRgba(200, 40, 10, 255));

    // A hard 10 px tip at full opacity takes the middle out entirely and
    // leaves the colour as it was; a pixel far off is untouched.
    Pic::BrushTip hard;
    hard.size = 10;
    {
        Pic::BrushStroke stroke(picture.size(), hard, Qt::red, nullptr, true);
        QVERIFY(stroke.erases());
        stroke.lineTo(QPointF(20, 20));
        QVERIFY(stroke.paintsAnything());
        const QImage out = stroke.applyTo(picture);
        QCOMPARE(qAlpha(out.pixel(20, 20)), 0);
        QCOMPARE(qRed(out.pixel(20, 20)), 200);
        QCOMPARE(out.pixel(50, 5), qRgba(200, 40, 10, 255));
        // And the Brush's colour is not what it erases with: the same stroke
        // as paint would have turned it red.
        QCOMPARE(qGreen(out.pixel(20, 20)), 40);
    }

    // Opacity: 50% takes half the alpha, and a second stroke half again —
    // one stroke over itself does not take more (one layer per stroke).
    hard.opacity = 0.5;
    QImage twice = picture;
    for (int i = 0; i < 2; ++i) {
        Pic::BrushStroke stroke(picture.size(), hard, Qt::black, nullptr, true);
        stroke.lineTo(QPointF(20, 20));
        stroke.lineTo(QPointF(40, 20));
        stroke.lineTo(QPointF(20, 20));
        twice = stroke.applyTo(twice);
        QCOMPARE(qAlpha(twice.pixel(30, 20)), i == 0 ? 128 : 64);
    }

    // A soft tip fades: less goes at the edge than in the middle.
    Pic::BrushTip soft;
    soft.size = 20;
    soft.hardness = 0;
    {
        Pic::BrushStroke stroke(picture.size(), soft, Qt::black, nullptr, true);
        stroke.lineTo(QPointF(30, 20));
        const QImage out = stroke.applyTo(picture);
        QVERIFY(qAlpha(out.pixel(30, 20)) < qAlpha(out.pixel(36, 20)));
        QVERIFY(qAlpha(out.pixel(36, 20)) < 255);
    }

    // The clip: only where the ants are.
    QImage ants(picture.size(), QImage::Format_Grayscale8);
    ants.fill(0);
    for (int y = 0; y < ants.height(); ++y)
        std::fill_n(ants.scanLine(y), 20, uchar(255));
    {
        hard.opacity = 1.0;
        Pic::BrushStroke stroke(picture.size(), hard, Qt::black, &ants, true);
        stroke.lineTo(QPointF(20, 20));
        const QImage out = stroke.applyTo(picture);
        QCOMPARE(qAlpha(out.pixel(17, 20)), 0);
        QCOMPARE(qAlpha(out.pixel(22, 20)), 255);
    }

    // The Eraser's Pencil keeps its Opacity as set (`pencil_brush`: "The
    // Eraser's Pencil mode was not measured"); the Brush's goes in 1/255s.
    // Either way a Pixel tip is all or nothing at each pixel.
    Pic::BrushTip pencil;
    pencil.pixel = true;
    pencil.size = 3;
    pencil.opacity = 0.4;
    {
        Pic::BrushStroke stroke(picture.size(), pencil, Qt::black, nullptr, true);
        stroke.lineTo(QPointF(10.2, 10.7));
        const QImage out = stroke.applyTo(picture);
        QCOMPARE(qAlpha(out.pixel(10, 10)), 153);
        QCOMPARE(qAlpha(out.pixel(9, 9)), 153);
        QCOMPARE(qAlpha(out.pixel(12, 10)), 255);
    }

    // `block_size`: 16 screen points, in the picture's pixels.
    QCOMPARE(Pic::blockEdge(1.0), 16.0);
    QCOMPARE(Pic::blockEdge(4.0), 4.0);
    QCOMPARE(Pic::blockEdge(16.0), 1.0);
    QCOMPARE(Pic::blockEdge(1000.0), 1.0 / 16.0);
    QCOMPARE(Pic::blockEdge(0.0), 16.0);

    // `block_square`: 7/16 of the edge before the pointer, 9/16 after, each
    // edge rounded to a pixel edge on its own, so at 300% (an edge of 5⅓)
    // the square is 5 or 6 pixels wide by where in its pixel the pointer is.
    QCOMPARE(Pic::blockSquare(QPointF(100.3, 50.0), 16), QRect(QPoint(93, 43), QPoint(108, 58)));
    QCOMPARE(Pic::blockSquare(QPointF(10.0, 10.0), 16.0 / 3).width(), 5);
    QCOMPARE(Pic::blockSquare(QPointF(10.6, 10.0), 16.0 / 3).width(), 6);
    // An edge of a pixel or more covers one at least; under a pixel it may
    // cover none (#28498).
    QCOMPARE(Pic::blockSquare(QPointF(10.5, 10.5), 1).width(), 1);
    QVERIFY(Pic::blockSquare(QPointF(10.0, 10.0), 0.2).isEmpty());

    // Block: every pixel of the square at full strength, whatever the
    // opacity and hardness say.
    Pic::BrushTip block;
    block.block = true;
    block.size = 16;
    block.opacity = 0.25;
    block.hardness = 0;
    {
        Pic::BrushStroke stroke(picture.size(), block, Qt::black, nullptr, true);
        stroke.lineTo(QPointF(20.3, 20.0));
        const QImage out = stroke.applyTo(picture);
        for (int x = 0; x < 60; ++x) {
            const bool in = x >= 13 && x <= 28;
            QCOMPARE(qAlpha(out.pixel(x, 20)), in ? 0 : 255);
        }
        QCOMPARE(stroke.bounds(), QRect(QPoint(13, 13), QPoint(28, 28)));
    }

    // PhotoCraft's own block_square_tests: a Block line at 400% ends on the
    // pointer's square, even where the spaced dabs stop short of its end.
    const auto line = [&](QPointF a, QPointF z) {
        block.size = 4;
        Pic::BrushStroke stroke(QSize(256, 256), block, Qt::black, nullptr, true);
        stroke.lineTo(a);
        stroke.lineTo(z);
        return stroke.bounds();
    };
    const auto expected = [](QPointF a, QPointF z) {
        const QRect sa = Pic::blockSquare(a, 4), sz = Pic::blockSquare(z, 4);
        return QRect(sa.topLeft(), QPoint(sz.right(), sa.bottom()));
    };
    QCOMPARE(line({100.25, 100.25}, {110.25, 100.25}), expected({100.25, 100.25}, {110.25, 100.25}));
    QVERIFY(Pic::blockSquare(QPointF(110.7, 100.25), 4).right()
            > Pic::blockSquare(QPointF(109.8, 100.25), 4).right());
    QCOMPARE(line({100.8, 100.25}, {110.7, 100.25}), expected({100.8, 100.25}, {110.7, 100.25}));

    // The preview: where the stroke has been, what is left over the backdrop;
    // elsewhere nothing.
    {
        hard.opacity = 0.5;
        Pic::BrushStroke stroke(picture.size(), hard, Qt::black, nullptr, true);
        stroke.lineTo(QPointF(20, 20));
        const QImage &shown = stroke.erasePreview(picture, Qt::white);
        QCOMPARE(qAlpha(shown.pixel(50, 5)), 0);
        const QRgb mid = shown.pixel(20, 20);
        QCOMPARE(qAlpha(mid), 255);
        QVERIFY(qAbs(qRed(mid) - 228) <= 1); // 200 at half over 255
        QVERIFY(qAbs(qGreen(mid) - 147) <= 1);
    }
}

void TestPictures::theBrushPaintsPixelsAsPhotoCraftsDoes()
{
    // JAN-1064: PhotoCraft's Brush and Pencil (`storytold/photocraft` @
    // `0214f0e`, crates/paint), ported in pic/Brush.cpp.

    // `tip_shape`: a hard tip is solid to 1.2 px inside its edge; a soft one
    // has no core and a shoulder of 0.664 of the radius; a tiny one keeps a
    // narrower edge.
    double core = 0, shoulder = 0;
    Pic::tipShape(10, 1.0, &core, &shoulder);
    QCOMPARE(core, 8.8);
    QCOMPARE(shoulder, 1.2);
    Pic::tipShape(10, 0.0, &core, &shoulder);
    QCOMPARE(core, 0.0);
    QVERIFY(qAbs(shoulder - 6.64) < 1e-9);
    Pic::tipShape(1, 1.0, &core, &shoulder);
    QVERIFY(qAbs(core - 0.7) < 1e-9);
    QVERIFY(qAbs(shoulder - 0.3) < 1e-9);

    // `size_step` and `hardness_step`, the [ ] keys.
    QCOMPARE(Pic::brushSizeStep(20, true), 25.0);
    QCOMPARE(Pic::brushSizeStep(20, false), 15.0);
    QCOMPARE(Pic::brushSizeStep(12.4, true), 15.0);
    QCOMPARE(Pic::brushSizeStep(300, true), 400.0);
    QCOMPARE(Pic::brushSizeStep(1, false), 1.0);
    QCOMPARE(Pic::brushSizeStep(5000, true), 5000.0);
    QCOMPARE(Pic::brushHardnessStep(1.0, false), 0.75);
    QCOMPARE(Pic::brushHardnessStep(0.6, true), 0.75);
    QCOMPARE(Pic::brushHardnessStep(0.6, false), 0.5);
    QCOMPARE(Pic::brushHardnessStep(0.0, false), 0.0);

    // `grid_center`: an odd size on the pixel's centre, an even one on its
    // top-left corner.
    QCOMPARE(Pic::pixelGridCentre(QPointF(10.7, 20.2), 1), QPointF(10.5, 20.5));
    QCOMPARE(Pic::pixelGridCentre(QPointF(10.7, 20.2), 2), QPointF(10, 20));
    QCOMPARE(Pic::pixelGridCentre(QPointF(10.7, 20.2), 3), QPointF(10.5, 20.5));

    QImage white(120, 60, QImage::Format_ARGB32);
    white.fill(Qt::white);
    const QColor black(0, 0, 0);

    // Spacing: a dab every 10% of the diameter, the first at the press —
    // 100 px with a 20 px tip is 1 + 50 dabs, however the path is chopped.
    {
        Pic::BrushStroke whole(white.size(), Pic::BrushTip{}, black);
        whole.lineTo(QPointF(10, 30));
        whole.lineTo(QPointF(110, 30));
        QCOMPARE(whole.dabs(), 51);
        Pic::BrushStroke chopped(white.size(), Pic::BrushTip{}, black);
        for (double x = 10; x <= 110.0001; x += 0.7)
            chopped.lineTo(QPointF(x, 30));
        chopped.lineTo(QPointF(110, 30));
        QCOMPARE(chopped.dabs(), 51);
        const QImage out = whole.applyTo(white);
        QCOMPARE(out.pixelColor(60, 30), black);
        QCOMPARE(out.pixelColor(60, 38), black);       // inside the 10 px radius
        QCOMPARE(out.pixelColor(60, 45), QColor(Qt::white));
    }

    // One stroke is one layer: at 50% opacity where it crosses itself is the
    // same grey as anywhere else on it.
    {
        Pic::BrushTip tip;
        tip.opacity = 0.5;
        Pic::BrushStroke cross(white.size(), tip, black);
        cross.lineTo(QPointF(20, 30));
        cross.lineTo(QPointF(100, 30));
        cross.lineTo(QPointF(60, 5));
        cross.lineTo(QPointF(60, 55));
        const QImage out = cross.applyTo(white);
        QCOMPARE(out.pixelColor(60, 30), QColor(128, 128, 128));
        QCOMPARE(out.pixelColor(30, 30), QColor(128, 128, 128));
    }

    // A soft tip fades past its nominal edge: full in the middle, partly at
    // the radius, and nothing well outside.
    {
        Pic::BrushTip tip;
        tip.hardness = 0.0;
        Pic::BrushStroke soft(white.size(), tip, black);
        soft.lineTo(QPointF(60.5, 30.5));
        QCOMPARE(soft.coverage(60, 30), 1.0);
        const double rim = soft.coverage(70, 30);
        QVERIFY2(rim > 0.05 && rim < 0.2, qPrintable(QString::number(rim)));
        QCOMPARE(soft.coverage(60 + 30, 30), 0.0);
    }

    // Pixel: whole pixels, on the grid. A 1 px dab is the one pixel under the
    // point, a 2 px one the four round the corner, a 3 px one the 3 × 3
    // square; no pixel is partly painted.
    {
        Pic::BrushTip tip;
        tip.pixel = true;
        for (const int size : {1, 2, 3}) {
            tip.size = size;
            Pic::BrushStroke dot(white.size(), tip, black);
            dot.lineTo(QPointF(10.7, 20.2));
            const QImage out = dot.applyTo(white);
            int painted = 0;
            for (int y = 0; y < out.height(); ++y)
                for (int x = 0; x < out.width(); ++x) {
                    const QColor c = out.pixelColor(x, y);
                    QVERIFY(c == black || c == QColor(Qt::white));
                    painted += c == black;
                }
            QCOMPARE(painted, size * size);
            QCOMPARE(out.pixelColor(10, 20), black);
        }
        // A one-pixel line is one pixel wide.
        tip.size = 1;
        Pic::BrushStroke line(white.size(), tip, black);
        line.lineTo(QPointF(5.2, 40.6));
        line.lineTo(QPointF(105.9, 40.6));
        const QImage out = line.applyTo(white);
        for (int x = 5; x <= 105; ++x) {
            QCOMPARE(out.pixelColor(x, 40), black);
            QCOMPARE(out.pixelColor(x, 39), QColor(Qt::white));
            QCOMPARE(out.pixelColor(x, 41), QColor(Qt::white));
        }
        // Its opacity goes in steps of 1/255.
        tip.opacity = 0.5;
        Pic::BrushStroke half(white.size(), tip, black);
        half.lineTo(QPointF(60.5, 30.5));
        QCOMPARE(half.applyTo(white).pixelColor(60, 30), QColor(127, 127, 127));
    }

    // The clip: nothing through a 0, all through a 255.
    {
        QImage clip(white.size(), QImage::Format_Grayscale8);
        clip.fill(0);
        QPainter(&clip).fillRect(0, 0, 60, 60, Qt::white);
        Pic::BrushStroke clipped(white.size(), Pic::BrushTip{}, black, &clip);
        clipped.lineTo(QPointF(10, 30));
        clipped.lineTo(QPointF(110, 30));
        const QImage out = clipped.applyTo(white);
        QCOMPARE(out.pixelColor(50, 30), black);
        QCOMPARE(out.pixelColor(70, 30), QColor(Qt::white));
        QVERIFY(clipped.paintsAnything());
        Pic::BrushStroke outside(white.size(), Pic::BrushTip{}, black, &clip);
        outside.lineTo(QPointF(100, 30));
        QVERIFY(!outside.paintsAnything());
    }
}

void TestPictures::theMagicWandSelectsAColourAsPhotoCraftsDoes()
{
    // JAN-1061. PhotoCraft's own measured case (algo
    // `selection/wand_antialias_tests.rs`, the grey ramp): ten 40-pixel
    // blocks of grey 100, 105, … 145 on transparency, clicked on the 100
    // block at Tolerance 32. Blocks 100 … 130 are selected in full, the 135
    // block is 3 levels past, so its first column is 1 − 3/216 = 251 — and the
    // transparency round it gets no fringe at all.
    QImage ramp(800, 600, QImage::Format_ARGB32);
    ramp.fill(Qt::transparent);
    for (int y = 350; y < 450; ++y)
        for (int b = 0; b < 10; ++b)
            for (int x = 100 + 40 * b; x < 140 + 40 * b; ++x)
                ramp.setPixel(x, y, qRgb(100 + 5 * b, 100 + 5 * b, 100 + 5 * b));
    const auto stats = [](const QImage &m) {
        int full = 0, part = 0;
        QRect touched;
        for (int y = 0; y < m.height(); ++y)
            for (int x = 0; x < m.width(); ++x) {
                const uchar v = m.constScanLine(y)[x];
                if (!v)
                    continue;
                touched |= QRect(x, y, 1, 1);
                (v == 255 ? full : part) += 1;
            }
        return std::make_tuple(touched, full, part);
    };
    QImage m = Pic::wandMask(ramp, QPoint(110, 400), 32, true, true);
    QCOMPARE(m.format(), QImage::Format_Grayscale8);
    QCOMPARE(stats(m), std::make_tuple(QRect(100, 350, 281, 100), 280 * 100, 100));
    QCOMPARE(int(m.constScanLine(400)[379]), 255);
    QCOMPARE(int(m.constScanLine(400)[380]), 251);
    // Anti-alias off: the same region and no fringe.
    m = Pic::wandMask(ramp, QPoint(110, 400), 32, true, false);
    QCOMPARE(stats(m), std::make_tuple(QRect(100, 350, 280, 100), 280 * 100, 0));
    // Tolerance 0 is the block that was clicked.
    m = Pic::wandMask(ramp, QPoint(110, 400), 0, true, false);
    QCOMPARE(std::get<1>(stats(m)), 40 * 100);

    // A transparent click takes every transparent pixel and nothing visible,
    // whatever colour the transparency hides (`MatchRule::WandAnyOpacity`).
    QImage hidden = ramp;
    hidden.setPixel(5, 5, qRgba(255, 0, 0, 0));
    m = Pic::wandMask(hidden, QPoint(0, 0), 0, true, false);
    QCOMPARE(std::get<1>(stats(m)), 800 * 600 - 400 * 100);
    QCOMPARE(int(m.constScanLine(5)[5]), 255);
    QCOMPARE(int(m.constScanLine(400)[110]), 0);
    // And a visible click ignores how visible: half-transparent grey 100 is
    // the same colour as opaque grey 100.
    hidden.setPixel(120, 400, qRgba(100, 100, 100, 128));
    m = Pic::wandMask(hidden, QPoint(110, 400), 0, true, false);
    QCOMPARE(int(m.constScanLine(400)[120]), 255);

    // `HalvedPairsVisible`: a change of hue counts more than the same change
    // of brightness. From grey 100, red 110 is 10 levels away, red 111 is 12
    // (twice the change in ⌊(B − R) / 2⌋), grey 111 is 11.
    QImage hue(4, 1, QImage::Format_ARGB32);
    hue.setPixel(0, 0, qRgb(100, 100, 100));
    hue.setPixel(1, 0, qRgb(110, 100, 100));
    hue.setPixel(2, 0, qRgb(111, 100, 100));
    hue.setPixel(3, 0, qRgb(111, 111, 111));
    m = Pic::wandMask(hue, QPoint(0, 0), 11, false, false);
    QCOMPARE(int(m.constScanLine(0)[1]), 255);
    QCOMPARE(int(m.constScanLine(0)[2]), 0);
    QCOMPARE(int(m.constScanLine(0)[3]), 255);

    // Contiguous off takes every similar pixel, connected or not.
    QImage islands(5, 1, QImage::Format_ARGB32);
    islands.fill(qRgb(255, 255, 255));
    islands.setPixel(2, 0, qRgb(0, 0, 0));
    QCOMPARE(std::get<1>(stats(Pic::wandMask(islands, QPoint(0, 0), 0, true, false))), 2);
    QCOMPARE(std::get<1>(stats(Pic::wandMask(islands, QPoint(0, 0), 0, false, false))), 4);

    // Sample Size (`wand_average`): a 3 by 3 average over a single dark
    // speck is the colour round it, so the speck itself is too far to start
    // a region at Tolerance 0 — the click selects nothing.
    QImage speck(9, 9, QImage::Format_ARGB32);
    speck.fill(qRgb(200, 200, 200));
    speck.setPixel(4, 4, qRgb(20, 20, 20));
    QVERIFY(!Pic::wandMask(speck, QPoint(4, 4), 0, true, false, 1).isNull());
    QVERIFY(Pic::wandMask(speck, QPoint(4, 4), 0, true, false, 3).isNull());
    // Clicked beside the speck, the 180 average is 20 levels from the grey
    // and 160 from the speck: at 25 the whole grey is taken and not the speck.
    m = Pic::wandMask(speck, QPoint(3, 4), 25, true, false, 3);
    QCOMPARE(std::get<1>(stats(m)), 80);
    QCOMPARE(int(m.constScanLine(4)[4]), 0);

    // Within a selection (Subtract, Intersect) a contiguous region grows only
    // through it; a click outside it finds nothing.
    QImage ants(5, 1, QImage::Format_Grayscale8);
    ants.fill(0);
    ants.scanLine(0)[0] = ants.scanLine(0)[1] = 255;
    QCOMPARE(std::get<1>(stats(Pic::wandMask(islands, QPoint(0, 0), 0, true, false, 1, &ants))), 2);
    QVERIFY(Pic::wandMask(islands, QPoint(4, 0), 0, true, false, 1, &ants).isNull());

    // Outside the picture is no click at all.
    QVERIFY(Pic::wandMask(islands, QPoint(9, 0), 32, true, true).isNull());
}

void TestPictures::everyNamedFormatIsInTheTable()
{
    // Parity section G's import line, name for name.
    const QStringList owed = {QStringLiteral("PNG"),        QStringLiteral("JPEG"),
                              QStringLiteral("TIFF"),       QStringLiteral("BMP"),
                              QStringLiteral("GIF"),        QStringLiteral("WebP"),
                              QStringLiteral("SVG"),        QStringLiteral("PDF"),
                              QStringLiteral("Photoshop"),  QStringLiteral("Camera RAW")};
    QStringList named;
    for (const Format &format : formats())
        named << format.name;
    QCOMPARE(named.mid(0, owed.size()), owed);

    // And then the two entries that are not from that line, after the ten and
    // in this order. `.wdp` is what Serif's own publications keep their bitmaps
    // in, and `.jai` is section G's *other* picture line — "place a DrawPlus X8
    // design as its project file". Both are in this table because "what can
    // this installation place" is one question; tst_jai is the rest of the
    // second one.
    QCOMPARE(named.mid(owed.size()),
             QStringList({QStringLiteral("JPEG XR"),
                          QStringLiteral("GRAPHICartist drawing")}));

    // The five Qt reads with no plug-in at all are always available, whatever
    // the machine. The others are a probe, and the probe has to be honest in
    // both directions — so what is asserted here is that it answers, not that
    // it answers yes.
    for (const QString &always : {QStringLiteral("PNG"), QStringLiteral("JPEG"),
                                  QStringLiteral("BMP"), QStringLiteral("GIF"),
                                  QStringLiteral("SVG"), QStringLiteral("PDF")}) {
        const Format *format = nullptr;
        for (const Format &f : formats())
            if (f.name == always)
                format = &f;
        QVERIFY2(format && format->canRead, qPrintable(always));
    }

    // WebP both ways is an X9 new feature and a parity line of its own.
    const Format *webp = formatFor(QStringLiteral("webp"));
    QVERIFY(webp);
    if (webp->canRead)
        QVERIFY2(webp->canWrite, "WebP import without WebP export");

    // A suffix finds its format, by suffix or by path.
    QCOMPARE(formatFor(QStringLiteral("CR2"))->name, QStringLiteral("Camera RAW"));
    QCOMPARE(formatFor(QStringLiteral("/home/jan/holiday.JPEG"))->name, QStringLiteral("JPEG"));

    // JPEG XR goes by three suffixes and they all find the one entry — `.wdp`
    // is what Serif writes, `.jxr` the standardised name and `.hdp` the name
    // before either, all the same bitstream.
    for (const QString &suffix : {QStringLiteral("wdp"), QStringLiteral("WDP"),
                                  QStringLiteral("jxr"), QStringLiteral("hdp")}) {
        const Format *jxr = formatFor(suffix);
        QVERIFY2(jxr, qPrintable(suffix));
        QCOMPARE(jxr->name, QStringLiteral("JPEG XR"));
        // The table's answer is this build's answer, which is the whole point
        // of the entry being probed rather than asserted.
        QCOMPARE(jxr->canRead, JxrDecode::isSupported());
        QVERIFY(!jxr->canWrite); // we read Serif's bitmaps; we do not write the format
        QVERIFY2(jxr->how.contains(QStringLiteral("jxrlib")),
                 "a machine without it has to be told what to install");
    }
}

// --- the selection as a coverage mask (JAN-1063) --------------------------
//
// PhotoCraft's Select menu, ported in pic/SelectionMask.cpp. Each case is a
// small mask whose answer can be worked out by hand.

namespace {

QImage maskOf(int w, int h, const QRect &selected = QRect(), uchar value = 255)
{
    QImage m(w, h, QImage::Format_Grayscale8);
    m.fill(0);
    for (int y = selected.top(); y <= selected.bottom(); ++y)
        for (int x = selected.left(); x <= selected.right(); ++x)
            m.scanLine(y)[x] = value;
    return m;
}

int at(const QImage &m, int x, int y)
{
    return m.constScanLine(y)[x];
}

int countAbove(const QImage &m, int level = 0)
{
    int n = 0;
    for (int y = 0; y < m.height(); ++y)
        for (int x = 0; x < m.width(); ++x)
            n += at(m, x, y) > level;
    return n;
}

} // namespace

void TestPictures::selectionMasksCombineAsPhotoCraftsDo()
{
    // `select.rect`: Add the larger, Subtract a·(1 − b), Intersect the smaller.
    QImage old = maskOf(3, 1);
    old.scanLine(0)[0] = 200;
    old.scanLine(0)[1] = 255;
    old.scanLine(0)[2] = 0;
    QImage shape = maskOf(3, 1);
    shape.scanLine(0)[0] = 128;
    shape.scanLine(0)[1] = 64;
    shape.scanLine(0)[2] = 90;
    const QImage add = Pic::combineMasks(old, shape, Pic::MaskMode::Add);
    QCOMPARE(at(add, 0, 0), 200);
    QCOMPARE(at(add, 1, 0), 255);
    QCOMPARE(at(add, 2, 0), 90);
    const QImage sub = Pic::combineMasks(old, shape, Pic::MaskMode::Subtract);
    QCOMPARE(at(sub, 0, 0), 100);  // 200 · 127/255 = 99.6
    QCOMPARE(at(sub, 1, 0), 191);  // 255 · 191/255
    QCOMPARE(at(sub, 2, 0), 0);
    const QImage meet = Pic::combineMasks(old, shape, Pic::MaskMode::Intersect);
    QCOMPARE(at(meet, 0, 0), 128);
    QCOMPARE(at(meet, 1, 0), 64);
    QCOMPARE(at(meet, 2, 0), 0);
    // Nothing selected: Add is the shape, Subtract and Intersect nothing.
    QCOMPARE(Pic::combineMasks(QImage(), shape, Pic::MaskMode::Add), shape);
    QCOMPARE(countAbove(Pic::combineMasks(QImage(), shape, Pic::MaskMode::Subtract)), 0);
    QCOMPARE(countAbove(Pic::combineMasks(QImage(), shape, Pic::MaskMode::Intersect)), 0);
}

void TestPictures::expandGrowsTheSelectionByAnOctagon()
{
    // `expand_octagon`: |dx| ≤ r, |dy| ≤ r, |dx| + |dy| ≤ r + ⌊r/2⌋ round
    // each selected pixel. From one pixel, r = 2 is a 5 × 5 square without
    // its corners, 21 pixels; r = 4 is 69: columns of 9, 9, 9, 7 and 5.
    const QImage dot = maskOf(21, 21, QRect(10, 10, 1, 1));
    const QImage two = Pic::expandMask(dot, 2);
    QCOMPARE(countAbove(two), 21);
    QCOMPARE(at(two, 8, 8), 0);
    QCOMPARE(at(two, 8, 9), 255);
    QCOMPARE(at(two, 10, 12), 255);
    QCOMPARE(at(two, 10, 13), 0);
    QCOMPARE(countAbove(Pic::expandMask(dot, 4)), 69);
    // A soft pixel moves out as soft as it was.
    const QImage soft = Pic::expandMask(maskOf(21, 21, QRect(10, 10, 1, 1), 100), 1);
    QCOMPARE(countAbove(soft), 9);
    QCOMPARE(at(soft, 9, 9), 100);
    // At the picture's edge the octagon is cut off, not wrapped.
    const QImage corner = Pic::expandMask(maskOf(10, 10, QRect(0, 0, 1, 1)), 2);
    QCOMPARE(countAbove(corner), 8);  // the quarter of the octagon inside: 3 + 3 + 2
}

void TestPictures::contractShrinksItAndKeepsThePicturesEdge()
{
    // A 10 × 10 square, 5 … 14, in a 24 × 24 picture.
    const QImage square = maskOf(24, 24, QRect(5, 5, 10, 10));
    const QImage one = Pic::contractMask(square, 1);
    QCOMPARE(Pic::maskBounds(one), QRect(6, 6, 8, 8));
    QCOMPARE(countAbove(one), 64);
    QCOMPARE(Pic::maskBounds(Pic::contractMask(square, 2)), QRect(7, 7, 6, 6));
    QCOMPARE(countAbove(Pic::contractMask(square, 2)), 36);
    // Too far and nothing is left.
    QCOMPARE(countAbove(Pic::contractMask(square, 5)), 0);
    // Pixels beyond the picture do not count: a band along the left edge
    // shrinks from its other three sides only.
    const QImage edge = Pic::contractMask(maskOf(24, 24, QRect(0, 5, 10, 10)), 1);
    QCOMPARE(Pic::maskBounds(edge), QRect(0, 6, 9, 8));
}

void TestPictures::featherBlursTheEdgeSymmetrically()
{
    // A band, columns 20 … 39 of a 60-wide picture, the whole height. The
    // middle row is far from the top and the bottom, so it sees only the
    // band's two edges.
    const QImage band = maskOf(60, 60, QRect(20, 0, 20, 60));
    const QImage f = Pic::featherMask(band, 2.0);
    const int y = 30;
    // Either side of the edge the Gaussian is symmetric: the pixel inside
    // and the one outside add to full.
    QVERIFY2(qAbs(at(f, 19, y) + at(f, 20, y) - 255) <= 1,
             qPrintable(QStringLiteral("%1 + %2").arg(at(f, 19, y)).arg(at(f, 20, y))));
    QVERIFY(at(f, 20, y) > 128 && at(f, 19, y) < 128);
    // Falling away from the edge, and cut at 3σ = 6 pixels.
    QVERIFY(at(f, 18, y) < at(f, 19, y) && at(f, 17, y) < at(f, 18, y));
    QCOMPARE(at(f, 30, y), 255);
    QCOMPARE(at(f, 13, y), 0);
    QCOMPARE(at(f, 46, y), 0);
    // Nothing selected beyond the picture: the top row fades too.
    QVERIFY(at(f, 30, 0) < 255);
    // A wide feather (three box blurs past σ = 12) is still symmetric.
    const QImage wide = Pic::featherMask(maskOf(200, 200, QRect(100, 0, 100, 200)), 15.0);
    QVERIFY(qAbs(at(wide, 99, 100) + at(wide, 100, 100) - 255) <= 3);
    QVERIFY(at(wide, 85, 100) > 0 && at(wide, 85, 100) < at(wide, 95, 100));
    // Under 1 px it still softens, by PhotoCraft's fitted σ.
    const QImage fine = Pic::featherMask(band, 0.5);
    QVERIFY(at(fine, 20, y) < 255 && at(fine, 19, y) > 0);
    QCOMPARE(at(fine, 22, y), 255);
}

void TestPictures::borderIsABandEachSideOfTheEdge()
{
    // `modify` with `Kind::Border`: a pixel D from the other side of the edge
    // is selected 1 − (D − 1)/r. The square is 20 … 39; r = 4.
    const QImage b = Pic::borderMask(maskOf(60, 60, QRect(20, 20, 20, 20)), 4);
    const int y = 30;
    QCOMPARE(at(b, 20, y), 255);  // the first pixel in
    QCOMPARE(at(b, 19, y), 255);  // the first pixel out
    QCOMPARE(at(b, 21, y), 191);  // 1 − 1/4
    QCOMPARE(at(b, 23, y), 64);   // 1 − 3/4
    QCOMPARE(at(b, 24, y), 0);
    QCOMPARE(at(b, 16, y), 64);
    QCOMPARE(at(b, 15, y), 0);
    QCOMPARE(at(b, 30, y), 0);    // the middle is left out
    // Everything selected: the picture's edge is the edge.
    const QImage all = Pic::borderMask(maskOf(60, 60, QRect(0, 0, 60, 60)), 4);
    QCOMPARE(at(all, 0, y), 255);
    QCOMPARE(at(all, 3, y), 64);
    QCOMPARE(at(all, 30, y), 0);
    QCOMPARE(countAbove(Pic::borderMask(maskOf(10, 10), 4)), 0);
}

void TestPictures::smoothRemovesSpecksAndRoundsCorners()
{
    // A square, 20 … 39, with a one-pixel hole, and a speck away from it.
    QImage m = maskOf(60, 60, QRect(20, 20, 20, 20));
    m.scanLine(30)[30] = 0;
    m.scanLine(5)[5] = 255;
    const QImage s = Pic::smoothMask(m, 2);
    QCOMPARE(at(s, 5, 5), 0);       // the speck has gone
    QCOMPARE(at(s, 30, 30), 255);   // the hole has filled
    QCOMPARE(at(s, 20, 30), 255);   // a straight edge stays where it was
    QCOMPARE(at(s, 19, 30), 0);
    QCOMPARE(at(s, 20, 20), 0);     // the corner is rounded: 9 of 25 selected
    QCOMPARE(at(s, 21, 21), 255);   // 16 of 25
    // A soft mask takes the median, so its levels stay as they were.
    QImage soft = maskOf(30, 30, QRect(5, 5, 20, 20), 200);
    soft.scanLine(15)[15] = 40;
    const QImage ss = Pic::smoothMask(soft, 1);
    QCOMPARE(at(ss, 15, 15), 200);
    QCOMPARE(at(ss, 10, 10), 200);
    QCOMPARE(at(ss, 5, 15), 200);   // 6 of 9 at 200
    QCOMPARE(at(ss, 4, 15), 0);
}

void TestPictures::growAndSimilarTakeInMatchingColours()
{
    // Red on the left, blue on the right, a red island in the blue and a
    // near-red stripe (within 32 levels) against the red.
    QImage picture(40, 10, QImage::Format_ARGB32);
    picture.fill(QColor(0, 0, 200));
    for (int y = 0; y < 10; ++y) {
        for (int x = 0; x < 20; ++x)
            picture.setPixel(x, y, qRgb(200, 0, 0));
        picture.setPixel(20, y, qRgb(220, 20, 0));  // near red
        picture.setPixel(21, y, qRgb(150, 0, 0));   // 50 levels off: a wall
        for (int x = 30; x < 34; ++x)
            picture.setPixel(x, y, qRgb(200, 0, 0));
    }
    const QImage seed = maskOf(40, 10, QRect(2, 2, 3, 3));
    const QImage grow = Pic::growMask(picture, seed, 32, true);
    QCOMPARE(Pic::maskBounds(grow), QRect(0, 0, 21, 10));
    QCOMPARE(countAbove(grow), 210);
    QCOMPARE(at(grow, 31, 5), 0);  // the island is not joined to it
    const QImage similar = Pic::growMask(picture, seed, 32, false);
    QCOMPARE(at(similar, 31, 5), 255);
    QCOMPARE(at(similar, 21, 5), 0);
    QCOMPARE(at(similar, 25, 5), 0);
    QCOMPARE(countAbove(similar), 210 + 40);
    // Tolerance 0 takes only the very colour.
    QCOMPARE(countAbove(Pic::growMask(picture, seed, 0, true)), 200);
    // A transparent pixel selected takes the transparent pixels, whatever
    // colour they hide; a partly selected one is not a colour to grow from.
    QImage cut = picture;
    cut.setPixel(35, 5, qRgba(9, 9, 9, 0));
    cut.setPixel(36, 5, qRgba(90, 0, 0, 0));
    const QImage clear = Pic::growMask(cut, maskOf(40, 10, QRect(35, 5, 1, 1)), 0, false);
    QCOMPARE(countAbove(clear), 2);
    QVERIFY(Pic::growMask(picture, maskOf(40, 10, QRect(2, 2, 3, 3), 100), 32, true).isNull());
}

void TestPictures::theFileFilterOnlyOffersWhatCanBeRead()
{
    const QString filter = openFilter();
    QVERIFY(filter.startsWith(QStringLiteral("Pictures (")));
    QVERIFY(filter.contains(QStringLiteral("*.png")));
    QVERIFY(filter.endsWith(QStringLiteral("All files (*)")));
    for (const Format &format : formats()) {
        const QString glob = QStringLiteral("*.%1").arg(format.suffixes.first());
        QCOMPARE(filter.contains(glob), format.canRead);
    }
}

void TestPictures::aMissingFormatSaysHowToGetIt()
{
    const QStringList absent = missing();
    const QString message = missingMessage();
    QCOMPARE(message.isEmpty(), absent.isEmpty());
    for (const QString &name : absent) {
        QVERIFY2(message.contains(name), qPrintable(name));
        // And it names the package, not just the format.
        const Format *format = nullptr;
        for (const Format &f : formats())
            if (f.name == name)
                format = &f;
        QVERIFY(format);
        if (!format->how.isEmpty())
            QVERIFY2(message.contains(format->how), qPrintable(name));
    }
}

// --------------------------------------------------------------- reading

void TestPictures::aPictureReadsAtItsOwnSizeAndResolution()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("flat.png"));

    QImage image = quadrants(300, 150);
    // 300 dpi: the picture is asking to be placed at one inch by half an inch.
    image.setDotsPerMeterX(int(300 / 0.0254));
    image.setDotsPerMeterY(int(300 / 0.0254));
    QVERIFY(image.save(path));

    const Bits bits = read(path);
    QVERIFY(bits.error.isEmpty());
    QCOMPARE(bits.pixels, QSize(300, 150));
    QCOMPARE(qRound(bits.natural.width()), 72);
    QCOMPARE(qRound(bits.natural.height()), 36);

    // A picture Qt itself writes declares 96 dpi, so 120 pixels across is 90
    // points — which is exactly the conversion the Python PAGEdesigner's files
    // need (README, `.pagc` at 96 dpi) and the reason the declared resolution
    // is honoured rather than assumed to be 72.
    const QString plain = dir.filePath(QStringLiteral("plain.png"));
    QVERIFY(quadrants(120, 60).save(plain));
    const Bits plainBits = read(plain);
    QCOMPARE(qRound(plainBits.natural.width()), 90);
    QCOMPARE(qRound(plainBits.natural.height()), 45);

    QSize probed;
    QSizeF natural;
    QVERIFY(probe(plain, &probed, &natural));
    QCOMPARE(probed, QSize(120, 60));
}

void TestPictures::aRealJpegXrDecodesAsTheReferenceDecoderDoes()
{
    if (!JxrDecode::isSupported())
        QSKIP("built without jxrlib, so .wdp does not decode in this build");
    if (m_jxrFixture.isEmpty())
        QSKIP("no real .wdp to read: ~/serif-archive is not on this machine and "
              "$PAGEDESIGNER_WDP_FIXTURE is unset");

    const Bits bits = read(m_jxrFixture);
    QVERIFY2(bits.error.isEmpty(), qPrintable(bits.error));
    QVERIFY(!bits.isNull());
    QCOMPARE(bits.image.size(), bits.pixels);
    QVERIFY(bits.pixels.width() > 0 && bits.pixels.height() > 0);

    // Not a blank frame. This is the assertion that earns its keep: jxrlib
    // decodes a file with an alpha channel to something fully transparent
    // unless `uAlphaMode` is set, and it reports success while doing it — so
    // every picture in one of Serif's publications would come out invisible and
    // nothing would say why. A picture that is uniform everywhere fails here.
    const QImage decoded = bits.image.convertToFormat(QImage::Format_ARGB32);
    QSet<QRgb> colours;
    int opaque = 0;
    for (int y = 0; y < decoded.height(); ++y) {
        for (int x = 0; x < decoded.width(); ++x) {
            const QRgb pixel = decoded.pixel(x, y);
            if (colours.size() < 64)
                colours.insert(pixel);
            if (qAlpha(pixel) > 0)
                ++opaque;
        }
    }
    QVERIFY2(colours.size() > 1, "the whole picture decoded to one colour");
    QVERIFY2(opaque > 0, "the whole picture decoded to nothing — uAlphaMode, almost certainly");

    // And now the comparison the issue asks for: against jxrlib's own
    // `JxrDecApp`, which is a second decoder over the same bitstream rather
    // than our own answer written down twice. It is in the package the library
    // comes in, so having one and not the other would be odd — but it is a
    // separate binary, and the half of the test above does not depend on it.
    const QString reference = QStandardPaths::findExecutable(QStringLiteral("JxrDecApp"));
    if (reference.isEmpty())
        QSKIP("JxrDecApp is not on the path, so there is nothing to compare against");
    if (!QImageReader::supportedImageFormats().contains(QByteArrayLiteral("tif")))
        QSKIP("no TIFF plug-in, so JxrDecApp's output cannot be read back");

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString tiff = dir.filePath(QStringLiteral("reference.tif"));
    QProcess proc;
    proc.start(reference, {QStringLiteral("-i"), m_jxrFixture, QStringLiteral("-o"), tiff});
    QVERIFY(proc.waitForFinished(60000));
    QCOMPARE(proc.exitStatus(), QProcess::NormalExit);
    QVERIFY2(QFileInfo::exists(tiff), "JxrDecApp wrote no TIFF");

    QImage expected(tiff);
    QVERIFY2(!expected.isNull(), "JxrDecApp's TIFF could not be read back");
    QCOMPARE(expected.size(), bits.pixels);

    // Compared **premultiplied**, which is the form the reference actually
    // arrives in and the only one it can be held to.
    //
    // JxrDecApp writes straight (unassociated) alpha and Qt's TIFF plug-in
    // loads it as `Format_ARGB32_Premultiplied`, so the reference has already
    // been premultiplied before this test sees it. Asking for it back as
    // straight colour does not undo that: at alpha 1 a premultiplied channel
    // holds one count, and unpremultiplying it returns 255 whatever the
    // original was. Comparing straight colour would therefore be comparing
    // against information Qt had already thrown away — it fails by 2 on this
    // fixture's near-transparent edge pixels, and would fail by far more on a
    // picture with a softer one.
    //
    // Premultiplied, nothing has been lost, and each class of pixel can be
    // held to what it honestly supports:
    //
    //   * **alpha, exactly, everywhere.** Premultiplication never touches it,
    //     so a difference here is a real one. This is the channel the
    //     `uAlphaMode` bug wipes, which makes it the one that matters most.
    //   * **colour, exactly, where the pixel is opaque or fully transparent.**
    //     Premultiplying by 255/255 is the identity and by 0 is zero on both
    //     sides, so both ends of the range are exact.
    //   * **colour within one count where the pixel is blended** — the two
    //     premultiply implementations round differently and that is the whole
    //     of the slack. A decoder that was actually wrong is out by far more
    //     than one: a scrambled stride moves whole pixels sideways.
    expected = expected.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage ours = bits.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    int differing = 0;
    int exactlyCompared = 0;
    QString firstDifference;
    const auto note = [&](int x, int y, QRgb a, QRgb b) {
        if (differing++ == 0)
            firstDifference = QStringLiteral("at %1,%2 ours %3 reference %4")
                                  .arg(x)
                                  .arg(y)
                                  .arg(a, 8, 16, QLatin1Char('0'))
                                  .arg(b, 8, 16, QLatin1Char('0'));
    };
    for (int y = 0; y < expected.height() && differing == 0; ++y) {
        for (int x = 0; x < expected.width(); ++x) {
            const QRgb mine = ours.pixel(x, y);
            const QRgb reference = expected.pixel(x, y);
            if (qAlpha(mine) != qAlpha(reference)) {
                note(x, y, mine, reference);
                continue;
            }
            const int alpha = qAlpha(reference);
            if (alpha == 0 || alpha == 255) {
                ++exactlyCompared;
                if (mine != reference)
                    note(x, y, mine, reference);
                continue;
            }
            if (qAbs(qRed(mine) - qRed(reference)) > 1
                || qAbs(qGreen(mine) - qGreen(reference)) > 1
                || qAbs(qBlue(mine) - qBlue(reference)) > 1)
                note(x, y, mine, reference);
        }
    }
    QVERIFY2(differing == 0, qPrintable(firstDifference));
    // And the exact half of that was the bulk of the picture, not a corner of
    // it — otherwise the tolerance above would be carrying the whole test.
    QVERIFY2(exactlyCompared > expected.width() * expected.height() / 2,
             qPrintable(QStringLiteral("only %1 of %2 pixels were compared exactly")
                            .arg(exactlyCompared)
                            .arg(expected.width() * expected.height())));
}

void TestPictures::aJpegXrIsMeasuredWithoutBeingDecoded()
{
    if (!JxrDecode::isSupported())
        QSKIP("built without jxrlib, so .wdp does not decode in this build");
    if (m_jxrFixture.isEmpty())
        QSKIP("no real .wdp to read: ~/serif-archive is not on this machine and "
              "$PAGEDESIGNER_WDP_FIXTURE is unset");

    // `probe()` is called on every picture of a long publication by the Images
    // panel and the preflight check, so it must answer from the header. What a
    // test can state exactly is that it agrees with the full decode.
    QSize probed;
    QSizeF natural;
    QVERIFY(probe(m_jxrFixture, &probed, &natural));

    const Bits bits = read(m_jxrFixture);
    QVERIFY2(bits.error.isEmpty(), qPrintable(bits.error));
    QCOMPARE(probed, bits.pixels);
    QCOMPARE(qRound(natural.width()), qRound(bits.natural.width()));
    QCOMPARE(qRound(natural.height()), qRound(bits.natural.height()));

    // And that the natural size is the file's *declared* resolution applied,
    // not a fixed assumption. Serif's own `.wdp` are mostly 96 dpi — three
    // quarters of a point per pixel, the same conversion the Python
    // PAGEdesigner's `.pagc` pictures need — but they are not all of them:
    // there is a 240 dpi one in Jan's archive, and a picture placed at the
    // wrong resolution comes out at the wrong size on the page. So the
    // expected answer is computed from what the file says.
    const JxrDecode::Measured measured = JxrDecode::measure(m_jxrFixture);
    QVERIFY(measured.ok);
    QCOMPARE(measured.pixels, probed);
    if (measured.dpiX > 1 && measured.dpiY > 1) {
        QCOMPARE(qRound(natural.width()), qRound(probed.width() * 72.0 / measured.dpiX));
        QCOMPARE(qRound(natural.height()), qRound(probed.height() * 72.0 / measured.dpiY));
        // A picture that declares more than 72 dpi asks to be placed smaller
        // than its pixel count, which is the whole point of honouring it.
        if (measured.dpiX > 72)
            QVERIFY(natural.width() < probed.width());
    } else {
        QCOMPARE(natural, QSizeF(probed)); // no resolution declared: one point, one pixel
    }

    // A hint scales what comes back and leaves the picture's own measurements
    // alone, exactly as it does for a PNG.
    const Bits small = read(m_jxrFixture, 1, QSize(32, 32));
    QVERIFY2(small.error.isEmpty(), qPrintable(small.error));
    QVERIFY(small.image.width() <= 32 && small.image.height() <= 32);
    QCOMPARE(small.pixels, bits.pixels);
    QCOMPARE(qRound(small.natural.width()), qRound(bits.natural.width()));
}

void TestPictures::aJpegXrInsideAPublicationDecodesToo()
{
    // The case that actually matters, and the one a suffix test cannot reach: a
    // Serif publication keeps its bitmaps *inside* the `.ppp`, so the importer
    // carries each one out as a `data:` URI and `read()`'s look at the file
    // extension never sees them. Measured on
    // `documents/pagepublisher/horror-sig/horrorSIG.ppp` in Jan's archive: 17
    // pictures, 15 PNG, one JPEG, and one JPEG XR — and that one arrives
    // labelled `application/octet-stream`, because `tools/ppp-read.py` guesses
    // the media type with Python's `mimetypes` and `mimetypes` has never heard
    // of `.wdp`. So the label is no evidence and the bytes are all there is.
    const QByteArray png = QByteArrayLiteral("\x89PNG\r\n\x1a\n");
    QVERIFY(!JxrDecode::looksLikeJxr(png));
    QVERIFY(!JxrDecode::looksLikeJxr(QByteArray("II*\0", 4))); // a TIFF, not this
    QVERIFY(!JxrDecode::looksLikeJxr(QByteArray()));

    if (m_jxrFixture.isEmpty())
        QSKIP("no real .wdp to read: ~/serif-archive is not on this machine and "
              "$PAGEDESIGNER_WDP_FIXTURE is unset");

    QFile file(m_jxrFixture);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray bytes = file.readAll();
    QVERIFY(!bytes.isEmpty());
    QVERIFY2(JxrDecode::looksLikeJxr(bytes), "a .wdp Serif wrote is not recognised by its bytes");

    if (!JxrDecode::isSupported())
        QSKIP("built without jxrlib, so .wdp does not decode in this build");

    // The media type the importer really produces for one of these, not a
    // flattering one: if the sniff ever stops working, this is the test that
    // notices.
    const QString uri = QStringLiteral("data:application/octet-stream;base64,")
                        + QString::fromLatin1(bytes.toBase64());

    const Bits embedded = readDataUri(uri);
    QVERIFY2(embedded.error.isEmpty(), qPrintable(embedded.error));
    QVERIFY(!embedded.isNull());

    // And it is the same picture the file route produces, which is the whole
    // claim: one decoder over one bitstream, reached two ways. The file route
    // is the one compared against `JxrDecApp` above, so equality here inherits
    // that.
    const Bits asFile = read(m_jxrFixture);
    QVERIFY2(asFile.error.isEmpty(), qPrintable(asFile.error));
    QCOMPARE(embedded.pixels, asFile.pixels);
    QCOMPARE(qRound(embedded.natural.width()), qRound(asFile.natural.width()));
    QCOMPARE(qRound(embedded.natural.height()), qRound(asFile.natural.height()));
    QCOMPARE(embedded.image.format(), asFile.image.format());
    QCOMPARE(embedded.image, asFile.image);

    // A hint scales the embedded one too, and leaves its measurements alone.
    const Bits small = readDataUri(uri, QSize(24, 24));
    QVERIFY2(small.error.isEmpty(), qPrintable(small.error));
    QVERIFY(small.image.width() <= 24 && small.image.height() <= 24);
    QCOMPARE(small.pixels, asFile.pixels);

    // Half a picture out of a container fails the same way a half-written file
    // does, and says which picture rather than nothing.
    const QString cut = QStringLiteral("data:application/octet-stream;base64,")
                        + QString::fromLatin1(bytes.left(bytes.size() / 3).toBase64());
    const Bits broken = readDataUri(cut);
    QVERIFY2(broken.isNull(), "a third of a .wdp decoded as a whole picture");
    QVERIFY2(broken.error.contains(QStringLiteral("embedded picture")),
             qPrintable(QStringLiteral("an embedded picture has to say it was one: %1")
                            .arg(broken.error)));
}

void TestPictures::aBrokenJpegXrSaysSoRatherThanPlacingNothing()
{
    // This one needs no archive: it is about what happens when the bytes are
    // not a picture, and the whole point of the issue behind this code is that
    // a `.wdp` which does not decode must not come back as a silent empty
    // frame. An error naming the file is the difference between "this file is
    // damaged" and "pictures do not work".
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString garbage = dir.filePath(QStringLiteral("not-really.wdp"));
    {
        QFile file(garbage);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is text, not a JPEG XR bitstream");
    }
    const Bits bad = read(garbage);
    QVERIFY2(bad.isNull(), "a text file decoded as a picture");
    QVERIFY2(!bad.error.isEmpty(), "a .wdp that cannot be read must say so");
    QVERIFY2(bad.error.contains(QStringLiteral("not-really.wdp")),
             qPrintable(QStringLiteral("the message has to name the file: %1").arg(bad.error)));
    // And measuring it fails rather than reporting a size it never read.
    QVERIFY(!probe(garbage, nullptr, nullptr));

    // A real file cut off partway is the commoner fault, and it must land the
    // same way rather than returning the part that did decode.
    if (m_jxrFixture.isEmpty() || !JxrDecode::isSupported())
        return;
    QFile whole(m_jxrFixture);
    QVERIFY(whole.open(QIODevice::ReadOnly));
    const QByteArray head = whole.read(whole.size() / 4);
    const QString truncated = dir.filePath(QStringLiteral("cut-short.wdp"));
    {
        QFile file(truncated);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(head);
    }
    const Bits cut = read(truncated);
    QVERIFY2(cut.isNull(), "a quarter of a .wdp decoded as a whole picture");
    QVERIFY2(cut.error.contains(QStringLiteral("cut-short.wdp")),
             qPrintable(QStringLiteral("the message has to name the file: %1").arg(cut.error)));
}

/** @a image written as a BMP file, and the same bytes with the 14-byte
 *  `BITMAPFILEHEADER` taken off the front — which is exactly what Serif keeps
 *  inside a `.ppp`, and what Qt's own decoder will not touch.
 *
 *  Made by subtraction rather than by hand on purpose. The DIB under the file
 *  header is Qt's own output, so a test built this way cannot drift from what
 *  the decoder expects the way a hand-packed header would; and the whole BMP
 *  is kept alongside it as the answer the bare one has to reach. */
static QPair<QByteArray, QByteArray> bmpAndBareDib(const QImage &image)
{
    QByteArray bmp;
    QBuffer buffer(&bmp);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "BMP"))
        return {};
    return {bmp, bmp.mid(14)};
}

void TestPictures::aBareDibDecodesAsTheBmpItIsTheInsideOf()
{
    // JAN-483: `valposter.ppp` imported with one of its two photographs, and
    // nothing anywhere said the other had not arrived. The missing one was a
    // bare DIB — a Windows bitmap header and its pixels, with no `BM` file
    // header, which is how Serif stores an uncompressed bitmap in a `.ppp`.
    // Seven such pictures across Jan's 1,471 publications.
    const QImage image = quadrants(40, 20);
    const auto [bmp, dib] = bmpAndBareDib(image);
    QVERIFY2(!bmp.isEmpty(), "this build cannot write a BMP, so there is nothing to test with");
    QVERIFY(bmp.startsWith("BM"));
    QVERIFY2(QImage::fromData(dib).isNull(),
             "Qt decoded a headerless DIB on its own, so this test no longer tests anything");

    // The media type the importer really produces for one of these: the member
    // inside the `.ppp` is called `.bmp`, so `mimetypes` calls it `image/bmp`
    // — honest about the format and silent about the missing container, which
    // is why the bytes have to be sniffed rather than the label believed.
    const Bits bare = readDataUri(QStringLiteral("data:image/bmp;base64,")
                                  + QString::fromLatin1(dib.toBase64()));
    QVERIFY2(bare.error.isEmpty(), qPrintable(bare.error));
    QVERIFY2(!bare.isNull(), "a bare DIB still comes back as an empty frame");

    // And it is the same picture, pixel for pixel, as the whole BMP — which is
    // the claim that matters. Putting the file header back on is only right if
    // the offset it names is the real first row: get that wrong and the
    // picture still decodes, looking recognisable and shifted.
    const Bits whole = readDataUri(QStringLiteral("data:image/bmp;base64,")
                                   + QString::fromLatin1(bmp.toBase64()));
    QVERIFY2(whole.error.isEmpty(), qPrintable(whole.error));
    QCOMPARE(bare.pixels, whole.pixels);
    QCOMPARE(bare.image.convertToFormat(QImage::Format_ARGB32),
             whole.image.convertToFormat(QImage::Format_ARGB32));
    QCOMPARE(bare.image.convertToFormat(QImage::Format_ARGB32),
             image.convertToFormat(QImage::Format_ARGB32));

    // A hint scales it like any other embedded picture, and leaves the
    // picture's own measurements alone.
    const Bits small = readDataUri(QStringLiteral("data:image/bmp;base64,")
                                       + QString::fromLatin1(dib.toBase64()),
                                   QSize(8, 8));
    QVERIFY2(small.error.isEmpty(), qPrintable(small.error));
    QVERIFY(!small.isNull());
    QCOMPARE(small.pixels, whole.pixels);
}

void TestPictures::aBareDibWithAPaletteFindsItsFirstRow()
{
    // The one piece of arithmetic in putting the header back is where the
    // pixels start, and a palette is what makes it more than a constant. An
    // 8-bit DIB carries 256 four-byte entries between its header and its first
    // row; counting them as pixels decodes a picture that is the right size,
    // recognisably the right picture, and wrong from the first row down. So
    // this is tested on a picture whose exact pixels are known.
    const QImage image = quadrants(40, 20).convertToFormat(QImage::Format_Indexed8);
    const auto [bmp, dib] = bmpAndBareDib(image);
    QVERIFY2(!bmp.isEmpty(), "this build cannot write an 8-bit BMP");

    const Bits bare = readDataUri(QStringLiteral("data:image/bmp;base64,")
                                  + QString::fromLatin1(dib.toBase64()));
    QVERIFY2(bare.error.isEmpty(), qPrintable(bare.error));
    QVERIFY2(!bare.isNull(), "a palettised bare DIB still comes back as an empty frame");
    QCOMPARE(bare.image.convertToFormat(QImage::Format_ARGB32),
             image.convertToFormat(QImage::Format_ARGB32));

    // Bytes that merely open with a plausible header length are not a DIB, and
    // must still fail rather than be wrapped into something that half decodes.
    const QByteArray pretender(64, '\x28');
    const Bits nonsense = readDataUri(QStringLiteral("data:image/bmp;base64,")
                                      + QString::fromLatin1(pretender.toBase64()));
    QVERIFY2(nonsense.isNull(), "64 bytes of nothing decoded as a bitmap");
    QVERIFY(!nonsense.error.isEmpty());
}

void TestPictures::aMissingFileSaysWhichFileIsMissing()
{
    const Bits bits = read(QStringLiteral("/nowhere/at/all/photo.png"));
    QVERIFY(bits.isNull());
    QVERIFY(bits.error.contains(QStringLiteral("missing")));
    QVERIFY2(bits.error.contains(QStringLiteral("photo.png")),
             "the message has to name the file, because that is the thing to go and find");
}

void TestPictures::anEmbeddedPictureRoundTripsThroughADataUri()
{
    const QImage image = quadrants(40, 20);
    const QString uri = toDataUri(image);
    QVERIFY(uri.startsWith(QStringLiteral("data:image/")));

    const Bits bits = readDataUri(uri);
    QVERIFY(bits.error.isEmpty());
    QCOMPARE(bits.image.size(), QSize(40, 20));

    // Transparency picks PNG, because embedding a cut-out picture as JPEG
    // loses the thing that was cut out.
    QImage transparent(10, 10, QImage::Format_ARGB32);
    transparent.fill(Qt::transparent);
    QVERIFY(toDataUri(transparent).startsWith(QStringLiteral("data:image/png")));
    // A photograph has no transparency to keep, so it goes as JPEG.
    QImage opaque(10, 10, QImage::Format_RGB32);
    opaque.fill(Qt::red);
    QVERIFY(toDataUri(opaque).startsWith(QStringLiteral("data:image/jpeg")));

    QVERIFY(readDataUri(QStringLiteral("not a data uri")).error.contains(
        QStringLiteral("data URI")));
}

void TestPictures::aThumbnailDecodesSmallRatherThanScalingDown()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("big.png"));
    QVERIFY(quadrants(1200, 600).save(path));

    const Bits small = read(path, 1, QSize(100, 100));
    QVERIFY(small.error.isEmpty());
    // Decoded down to the hint — the point of the hint — while still
    // reporting the picture's real pixel count, which is what the resolution
    // readout and the preflight check need.
    QVERIFY(small.image.width() <= 100);
    QCOMPARE(small.pixels, QSize(1200, 600));
    // And the natural size describes the whole picture at its declared 96 dpi,
    // not the thumbnail — a picture placed from a thumbnail must not come out
    // a twelfth of its size.
    QCOMPARE(qRound(small.natural.width()), 900);
    QCOMPARE(qRound(small.natural.height()), 450);
}

void TestPictures::theStoreCachesByEverythingThatChangesThePicture()
{
    Store &store = Store::instance();
    store.clear();
    QCOMPARE(store.count(), 0);

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("photo.png"));
    QVERIFY(quadrants(200, 100).save(path));

    Settings settings;
    const QSize hint(256, 256);
    const QImage first = store.processed(path, QString(), 1, settings, hint);
    QVERIFY(!first.isNull());
    const int afterFirst = store.count();
    QVERIFY(afterFirst > 0);

    // The same question again is a hit, not a second entry.
    store.processed(path, QString(), 1, settings, hint);
    QCOMPARE(store.count(), afterFirst);

    // A different filter stack is a different picture.
    settings.filters.filters.append(Filter::make(FilterKind::Greyscale));
    const QImage grey = store.processed(path, QString(), 1, settings, hint);
    QVERIFY(store.count() > afterFirst);
    QVERIFY(qRed(grey.pixel(5, 5)) == qGreen(grey.pixel(5, 5)));

    // And forgetting one source drops every size and setting of it.
    store.forget(path);
    QCOMPARE(store.count(), 0);
}

// ----------------------------------------------------------- the frame

void TestPictures::theFourScalingModesPlaceTheContent()
{
    const QRectF frame(0, 0, 200, 100);   // 2:1
    const QSizeF natural(100, 100);       // 1:1 — squarer than the frame
    Settings settings;

    settings.fit = Fit::ScaleToMinimum;
    QRectF content = contentRect(frame, natural, settings);
    QCOMPARE(content.size(), QSizeF(100, 100)); // fits inside: height-limited
    QCOMPARE(content.center(), frame.center());

    settings.fit = Fit::ScaleToMaximum;
    content = contentRect(frame, natural, settings);
    QCOMPARE(content.size(), QSizeF(200, 200)); // fills: width-limited
    QCOMPARE(content.center(), frame.center());

    settings.fit = Fit::StretchToFit;
    QCOMPARE(contentRect(frame, natural, settings), frame);

    settings.fit = Fit::NoScale;
    content = contentRect(frame, natural, settings);
    QCOMPARE(content.size(), natural);

    // A frame with no picture in it is its own content rectangle, which is the
    // honest answer rather than a division by zero.
    QCOMPARE(contentRect(frame, QSizeF(), settings), frame);
}

void TestPictures::alignmentDecidesWhereTheSlackGoes()
{
    const QRectF frame(10, 20, 200, 100);
    const QSizeF natural(100, 100);
    Settings settings;
    settings.fit = Fit::ScaleToMinimum; // 100×100 inside a 200×100 frame

    settings.alignment = Qt::AlignLeft | Qt::AlignTop;
    QCOMPARE(contentRect(frame, natural, settings).topLeft(), QPointF(10, 20));

    settings.alignment = Qt::AlignRight | Qt::AlignBottom;
    QCOMPARE(contentRect(frame, natural, settings).bottomRight(), QPointF(210, 120));

    settings.alignment = Qt::AlignCenter;
    QCOMPARE(contentRect(frame, natural, settings).left(), 60.0);
}

void TestPictures::panAndZoomMoveThePictureInsideTheFrame()
{
    const QRectF frame(0, 0, 200, 200);
    const QSizeF natural(200, 200);
    Settings settings;
    settings.fit = Fit::ScaleToMaximum;
    QCOMPARE(contentRect(frame, natural, settings), frame);

    // Zoom Within Frame, §9.17's 100…800% slider: the content grows about the
    // alignment point, which for centre means it grows about the middle.
    settings.zoom = 2.0;
    QRectF content = contentRect(frame, natural, settings);
    QCOMPARE(content.size(), QSizeF(400, 400));
    QCOMPARE(content.center(), frame.center());

    // Pan Within Frame moves it, in points.
    settings.pan = QPointF(-50, 25);
    content = contentRect(frame, natural, settings);
    QCOMPARE(content.center(), frame.center() + QPointF(-50, 25));

    // And the frame has not moved: panning a picture is not moving an object.
    QCOMPARE(frame, QRectF(0, 0, 200, 200));
}

void TestPictures::panIsClampedSoAFillingPictureCannotLeaveAGap()
{
    const QRectF frame(0, 0, 200, 100);
    const QSizeF natural(100, 100);
    Settings settings;
    settings.fit = Fit::ScaleToMaximum; // 200×200 content over a 200×100 frame

    // Vertically there is 100pt of slack, so ±50 either way about centre.
    settings.pan = QPointF(0, 500);
    QCOMPARE(clampPan(frame, natural, settings), QPointF(0, 50));
    settings.pan = QPointF(0, -500);
    QCOMPARE(clampPan(frame, natural, settings), QPointF(0, -50));
    settings.pan = QPointF(0, 20);
    QCOMPARE(clampPan(frame, natural, settings), QPointF(0, 20));

    // Horizontally the content exactly fills the frame, so there is nowhere to
    // go at all.
    settings.pan = QPointF(40, 0);
    QCOMPARE(clampPan(frame, natural, settings), QPointF(0, 0));

    // A picture smaller than its frame is positioned by its alignment and
    // nudged by its pan, so it is deliberately *not* clamped on either axis:
    // there is no gap to avoid, and nudging a small picture off centre is a
    // thing a person does.
    settings.fit = Fit::NoScale;
    settings.pan = QPointF(500, 500);
    QCOMPARE(clampPan(frame, QSizeF(50, 50), settings), QPointF(500, 500));

    // Scale to Minimum always fits one axis exactly, so that axis has no
    // slack and is pinned while the other is free.
    settings.fit = Fit::ScaleToMinimum;
    settings.pan = QPointF(500, 500);
    QCOMPARE(clampPan(frame, natural, settings), QPointF(500, 0));
}

void TestPictures::cropAmountsAreWhatFallsOutsideTheFrame()
{
    const QRectF frame(0, 0, 200, 100);
    const QSizeF natural(100, 100);
    Settings settings;
    settings.fit = Fit::ScaleToMaximum; // 200×200, centred: 50 off top and bottom

    double left = 0, right = 0, top = 0, bottom = 0;
    cropAmounts(frame, natural, settings, &left, &right, &top, &bottom);
    QCOMPARE(left, 0.0);
    QCOMPARE(right, 0.0);
    QCOMPARE(top, 50.0);
    QCOMPARE(bottom, 50.0);

    // A letterboxed picture crops nothing, and says so with negative numbers
    // rather than zeroes — the gap is real and §9.18 shows it.
    settings.fit = Fit::ScaleToMinimum; // 100×100 in a 200×100 frame
    cropAmounts(frame, natural, settings, &left, &right, &top, &bottom);
    QCOMPARE(left, -50.0);
    QCOMPARE(right, -50.0);
    QCOMPARE(top, 0.0);
    QCOMPARE(bottom, 0.0);
}

void TestPictures::typingACropMovesThePicture()
{
    const QRectF frame(0, 0, 200, 100);
    const QSizeF natural(100, 100);
    Settings settings;
    settings.fit = Fit::ScaleToMaximum; // 50 off top and bottom

    // Ask for 80 off the top: the picture slides up by 30.
    settings.pan = panForCrop(frame, natural, settings, Qt::TopEdge, 80);
    double top = 0, bottom = 0;
    cropAmounts(frame, natural, settings, nullptr, nullptr, &top, &bottom);
    QCOMPARE(top, 80.0);
    QCOMPARE(bottom, 20.0);

    // Asking for the crop it already has changes nothing.
    const QPointF before = settings.pan;
    settings.pan = panForCrop(frame, natural, settings, Qt::TopEdge, 80);
    QCOMPARE(settings.pan, before);
}

void TestPictures::aNarrowerFrameCanKeepItsContent()
{
    // Square Crop's Crop Frame (JAN-1049): a 400×200 picture filling a
    // 200×100 frame, and the right edge brought in to 100. Left to the fit,
    // the narrower frame re-fits and re-centres the picture; keepContent()
    // pins it where it was.
    const QSizeF natural(400, 200);
    const QRectF before(0, 0, 200, 100);
    const QRectF after(0, 0, 100, 100);
    for (const Fit fit : {Fit::ScaleToMinimum, Fit::ScaleToMaximum, Fit::NoScale}) {
        Settings settings;
        settings.fit = fit;
        settings.alignment = Qt::AlignCenter;
        const QRectF content = contentRect(before, natural, settings);
        const Settings kept = keepContent(after, natural, settings, content);
        const QRectF now = contentRect(after, natural, kept);
        QVERIFY2(qAbs(now.left() - content.left()) < 1e-6 && qAbs(now.top() - content.top()) < 1e-6
                     && qAbs(now.width() - content.width()) < 1e-6
                     && qAbs(now.height() - content.height()) < 1e-6,
                 qPrintable(fitToken(fit)));
    }

    // The same for a frame that moved: the left edge brought in by 50, with
    // the content given in the new frame's coordinates.
    Settings settings;
    const QRectF content = contentRect(before, natural, settings).translated(-50, 0);
    const Settings kept = keepContent(QRectF(0, 0, 150, 100), natural, settings, content);
    QCOMPARE(contentRect(QRectF(0, 0, 150, 100), natural, kept), content);
}

void TestPictures::effectiveResolutionFollowsThePlacedSize()
{
    Settings settings;
    settings.pixelWidth = 600;
    settings.pixelHeight = 600;
    settings.fit = Fit::StretchToFit;

    // 600 pixels across 144 points is 300 dpi.
    QCOMPARE(qRound(effectiveDpi(QRectF(0, 0, 144, 144), QSizeF(600, 600), settings)), 300);
    // Blown up to twice the size, half the resolution.
    QCOMPARE(qRound(effectiveDpi(QRectF(0, 0, 288, 288), QSizeF(600, 600), settings)), 150);
    // A stretched picture is as coarse as its worst direction.
    QCOMPARE(qRound(effectiveDpi(QRectF(0, 0, 288, 144), QSizeF(600, 600), settings)), 150);

    // Nothing known about the pixels means no claim about the resolution,
    // rather than a confident zero that the preflight check would flag.
    Settings unknown;
    QCOMPARE(effectiveDpi(QRectF(0, 0, 144, 144), QSizeF(600, 600), unknown), 0.0);
}

// ------------------------------------------------------- filters and masks

void TestPictures::aFilterWithEveryParameterAtItsInitialValueIsAnIdentity()
{
    for (const FilterDefinition &definition : filterDefinitions()) {
        const Filter filter = Filter::make(definition.kind);
        if (definition.parameters.isEmpty())
            continue;
        QCOMPARE(filter.values.size(), definition.parameters.size());
        // Sepia, Sharpen, Auto Focus and the like start doing something, so
        // that adding one shows it (JAN-1094, JAN-1118); they are the identity
        // at their neutral. Posterise, Pixelate and the like act at every
        // value, so their neutral is out of range and they never are.
        bool startsNeutral = true;
        bool reachable = true;
        Filter neutral = filter;
        for (int i = 0; i < definition.parameters.size(); ++i) {
            const FilterParameter &p = definition.parameters.at(i);
            startsNeutral = startsNeutral && p.neutralValue() == p.initial;
            reachable = reachable && p.neutralValue() >= p.minimum && p.neutralValue() <= p.maximum;
            neutral.setValue(i, p.neutralValue());
        }
        QVERIFY2(filter.isIdentity() == (startsNeutral && reachable), qPrintable(definition.label));
        QVERIFY2(neutral.isIdentity() == reachable, qPrintable(definition.label));
        if (!reachable) {
            for (int i = 0; i < definition.parameters.size(); ++i) {
                const FilterParameter &p = definition.parameters.at(i);
                for (const double v : {p.minimum, p.maximum}) {
                    Filter at = filter;
                    at.setValue(i, v);
                    QVERIFY2(!at.isIdentity(), qPrintable(definition.label));
                }
            }
            continue;
        }
        // And an identity really does leave the picture alone, or the stack
        // skipping it would be a change.
        QImage picture(9, 9, QImage::Format_ARGB32);
        for (int y = 0; y < picture.height(); ++y)
            for (int x = 0; x < picture.width(); ++x)
                picture.setPixel(x, y, qRgba(x * 28, y * 28, (x * y * 7) % 256, 255));
        QVERIFY2(applyFilter(picture, neutral) == picture, qPrintable(definition.label));
    }
    // Every filter has a token, a label and a round trip.
    for (const FilterDefinition &definition : filterDefinitions()) {
        bool ok = false;
        QCOMPARE(filterFromToken(filterToken(definition.kind), &ok), definition.kind);
        QVERIFY(ok);
        QVERIFY(!definition.label.isEmpty());
    }
    bool ok = true;
    filterFromToken(QStringLiteral("not-a-filter"), &ok);
    QVERIFY(!ok);
}

void TestPictures::brightnessAndContrastMoveThePixels()
{
    QImage flat(4, 4, QImage::Format_ARGB32);
    flat.fill(QColor(100, 100, 100));

    Filter brighter = Filter::make(FilterKind::Brightness);
    brighter.setValue(0, 0.5);
    QVERIFY(!brighter.isIdentity());
    QVERIFY(qRed(applyFilter(flat, brighter).pixel(0, 0)) > 100);

    Filter darker = Filter::make(FilterKind::Brightness);
    darker.setValue(0, -0.5);
    QCOMPARE(qRed(applyFilter(flat, darker).pixel(0, 0)), 50);

    // Full strength is white and black rather than a clipped half-range.
    Filter white = Filter::make(FilterKind::Brightness);
    white.setValue(0, 1.0);
    QCOMPARE(qRed(applyFilter(flat, white).pixel(0, 0)), 255);

    // Contrast pivots about mid grey, so mid grey does not move.
    QImage mid(4, 4, QImage::Format_ARGB32);
    mid.fill(QColor(128, 128, 128));
    Filter contrast = Filter::make(FilterKind::Contrast);
    contrast.setValue(0, 1.0);
    QVERIFY(qAbs(qRed(applyFilter(mid, contrast).pixel(0, 0)) - 128) <= 3);
    // While a dark pixel is driven darker.
    QVERIFY(qRed(applyFilter(flat, contrast).pixel(0, 0)) < 100);

    // A value outside the parameter's range is clamped, not honoured.
    Filter silly = Filter::make(FilterKind::Brightness);
    silly.setValue(0, 99.0);
    QCOMPARE(silly.value(0), 1.0);
}

void TestPictures::greyscaleIsNotAnIdentityDespiteHavingNoParameters()
{
    const Filter grey = Filter::make(FilterKind::Greyscale);
    QVERIFY(grey.values.isEmpty());
    QVERIFY2(!grey.isIdentity(),
             "a switch with no parameters is doing something by being in the stack");

    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(QColor(200, 40, 40));
    const QRgb out = applyFilter(image, grey).pixel(1, 1);
    QCOMPARE(qRed(out), qGreen(out));
    QCOMPARE(qGreen(out), qBlue(out));
}

void TestPictures::theStackAppliesInOrder()
{
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(QColor(200, 40, 40));

    Filter saturate = Filter::make(FilterKind::Saturation);
    saturate.setValue(0, 1.0);

    Stack greyThenSaturate;
    greyThenSaturate.filters << Filter::make(FilterKind::Greyscale) << saturate;
    Stack saturateThenGrey;
    saturateThenGrey.filters << saturate << Filter::make(FilterKind::Greyscale);

    // Saturating grey does nothing; greying a saturated colour does. So the
    // two orders give different pictures, which is the whole reason §14.16 has
    // a list with Move Up rather than a row of sliders.
    const QRgb first = greyThenSaturate.apply(image).pixel(4, 4);
    const QRgb second = saturateThenGrey.apply(image).pixel(4, 4);
    QCOMPARE(qRed(first), qGreen(first));
    QVERIFY(first != second);

    // An empty stack and a stack of identities both leave the picture alone.
    QVERIFY(Stack().isIdentity());
    Stack idle;
    idle.filters << Filter::make(FilterKind::Brightness);
    QVERIFY(idle.isIdentity());
    QCOMPARE(idle.apply(image).pixel(0, 0), image.pixel(0, 0));

    // And a filter switched off is skipped even when its value is not idle.
    Stack off;
    Filter strong = Filter::make(FilterKind::Brightness);
    strong.setValue(0, 1.0);
    strong.enabled = false;
    off.filters << strong;
    QVERIFY(off.isIdentity());
}

void TestPictures::aBrushedFilterOnlyTouchesWhatWasBrushed()
{
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(QColor(120, 120, 120));

    Filter white = Filter::make(FilterKind::Brightness);
    white.setValue(0, 1.0);
    // One hard dab in the top-left quarter.
    Stroke dab;
    dab.points << QPointF(0.25, 0.25);
    dab.radius = 0.12;
    dab.hardness = 1.0;
    white.mask.strokes << dab;
    QVERIFY(!white.mask.isWholePicture());

    Stack stack;
    stack.filters << white;
    const QImage out = stack.apply(image);

    QCOMPARE(qRed(out.pixel(16, 16)), 255);         // under the dab
    QCOMPARE(qRed(out.pixel(56, 56)), 120);         // the far corner, untouched

    // The same filter with no brushwork on it applies everywhere, which is
    // what choosing a filter and not touching the brush has to mean.
    Stack everywhere;
    Filter plain = white;
    plain.mask = Mask();
    everywhere.filters << plain;
    QCOMPARE(qRed(everywhere.apply(image).pixel(56, 56)), 255);

    // A subtractive stroke rubs the mask out again.
    Stroke rub;
    rub.points << QPointF(0.25, 0.25);
    rub.radius = 0.12;
    rub.hardness = 1.0;
    rub.add = false;
    Filter rubbed = white;
    rubbed.mask.strokes << rub;
    Stack back;
    back.filters << rubbed;
    QCOMPARE(qRed(back.apply(image).pixel(16, 16)), 120);
}

void TestPictures::aFilterAddedUnderTheAntsOnlyChangesTheSelection()
{
    // JAN-1068: the marching ants as the filter's mask, as PhotoCraft's
    // adjustment takes the selection as its mask (adjust_preview.rs
    // base_document). A 64 × 64 grey picture, the left half selected, with a
    // ramp from 255 to 0 across x = 32 … 39 for a feathered edge.
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(QColor(120, 120, 120));
    QImage ants(64, 64, QImage::Format_Grayscale8);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            ants.scanLine(y)[x] = uchar(x < 32 ? 255 : x < 40 ? 255 - (x - 31) * 28 : 0);

    Filter white = Filter::make(FilterKind::Brightness);
    white.setValue(0, 1.0);
    white.mask.setCoverage(ants);
    QVERIFY(!white.mask.isWholePicture());
    QCOMPARE(white.mask.rasterise(QSize(64, 64)), ants);

    Stack stack;
    stack.filters << white;
    QImage out = stack.apply(image);
    QCOMPARE(qRed(out.pixel(10, 10)), 255);  // inside: the whole filter
    QCOMPARE(qRed(out.pixel(60, 10)), 120);  // outside: untouched
    // On the feathered edge, in proportion: 227 of 255 at x = 32.
    QCOMPARE(qRed(out.pixel(32, 10)), qRound(120 + (255 - 120) * 227 / 255.0));
    QVERIFY(qRed(out.pixel(36, 10)) > 120 && qRed(out.pixel(36, 10)) < qRed(out.pixel(32, 10)));

    // At another size (a thumbnail, the press) it means the same place.
    QImage half(32, 32, QImage::Format_ARGB32);
    half.fill(QColor(120, 120, 120));
    const QImage small = stack.apply(half);
    QCOMPARE(qRed(small.pixel(5, 5)), 255);
    QCOMPARE(qRed(small.pixel(30, 5)), 120);

    // The brush still edits it: a dab adds outside, a rub takes away inside.
    Stroke dab;
    dab.points << QPointF(0.9, 0.9);
    dab.radius = 0.06;
    dab.hardness = 1.0;
    Stroke rub = dab;
    rub.points = {QPointF(0.1, 0.9)};
    rub.add = false;
    stack.filters[0].mask.strokes << dab << rub;
    out = stack.apply(image);
    QCOMPARE(qRed(out.pixel(58, 58)), 255);
    QCOMPARE(qRed(out.pixel(6, 58)), 120);
    QCOMPARE(qRed(out.pixel(10, 10)), 255);

    // It is kept in the file, and the fingerprint knows it.
    const Stack back = Stack::fromJson(stack.toJson());
    QCOMPARE(back.filters.first().mask.coverage, stack.filters.first().mask.coverage);
    QCOMPARE(back.apply(image), out);
    Stack whole = stack;
    whole.filters[0].mask.setCoverage(QImage());
    QVERIFY(whole.fingerprint() != stack.fingerprint());
}

void TestPictures::theFingerprintChangesWhenThePictureWould()
{
    Settings settings;
    QVERIFY(settings.isUntouched());
    QVERIFY(settings.fingerprint().isEmpty());

    settings.filters.filters << Filter::make(FilterKind::Greyscale);
    const QString grey = settings.fingerprint();
    QVERIFY(!grey.isEmpty());
    QVERIFY(!settings.isUntouched());

    Filter bright = Filter::make(FilterKind::Brightness);
    bright.setValue(0, 0.2);
    settings.filters.filters << bright;
    QVERIFY(settings.fingerprint() != grey);

    // Moving the picture inside its frame does *not* change the fingerprint:
    // panning a picture does not need it decoded again, and a cache key that
    // changed on every pan would defeat the cache during a drag.
    const QString before = settings.fingerprint();
    settings.pan = QPointF(10, 10);
    settings.zoom = 3.0;
    QCOMPARE(settings.fingerprint(), before);

    // Straightening does, because that is pixels.
    settings.straighten = 3.0;
    QVERIFY(settings.fingerprint() != before);
}

void TestPictures::aFilterStackSurvivesJson()
{
    Stack stack;
    Filter levels = Filter::make(FilterKind::Levels);
    levels.setValue(0, 0.1);
    levels.setValue(1, 0.9);
    levels.setValue(2, 1.4);
    Stroke dab;
    dab.points << QPointF(0.2, 0.3) << QPointF(0.4, 0.5);
    dab.radius = 0.08;
    dab.add = false;
    levels.mask.strokes << dab;
    levels.mask.feather = 0.02;
    Filter off = Filter::make(FilterKind::Vignette);
    off.enabled = false;
    stack.filters << levels << off << Filter::make(FilterKind::Invert);

    const Stack back = Stack::fromJson(stack.toJson());
    QCOMPARE(back.filters.size(), 3);
    QCOMPARE(back.filters.at(0).kind, FilterKind::Levels);
    QCOMPARE(back.filters.at(0).value(2), 1.4);
    QCOMPARE(back.filters.at(0).mask.strokes.size(), 1);
    QCOMPARE(back.filters.at(0).mask.strokes.at(0).points.size(), 2);
    QCOMPARE(back.filters.at(0).mask.strokes.at(0).add, false);
    QCOMPARE(back.filters.at(0).mask.feather, 0.02);
    QCOMPARE(back.filters.at(1).enabled, false);
    QCOMPARE(back.filters.at(2).kind, FilterKind::Invert);
    QCOMPARE(back.fingerprint(), stack.fingerprint());

    // Favourites are a user preference and round trip through QSettings.
    Favourites::save(QStringLiteral("Test Favourite"), stack);
    QVERIFY(Favourites::names().contains(QStringLiteral("Test Favourite")));
    QCOMPARE(Favourites::load(QStringLiteral("Test Favourite")).fingerprint(),
             stack.fingerprint());
    Favourites::remove(QStringLiteral("Test Favourite"));
    QVERIFY(!Favourites::names().contains(QStringLiteral("Test Favourite")));
}

void TestPictures::hueSaturationTurnsAndColourises()
{
    // JAN-1069, after PhotoCraft's `hue_saturation_in` (compose/src/adjust/
    // color.rs). One colour, (200, 100, 50): hue 20°, through each control.
    QImage image(4, 4, QImage::Format_ARGB32);
    image.fill(QColor(200, 100, 50));
    const auto out = [&image](const Filter &f) { return QColor(applyFilter(image, f).pixel(1, 1)); };

    Filter hs = Filter::make(FilterKind::HueSaturation);
    QVERIFY(hs.isIdentity());
    QCOMPARE(out(hs), QColor(200, 100, 50));

    // A +120° turn moves each channel's job one place along: red-orange
    // becomes green, at the same saturation and lightness.
    hs.setValue(0, 120);
    QVERIFY(!hs.isIdentity());
    QCOMPARE(out(hs), QColor(50, 200, 100));
    hs.setValue(0, -120);
    QCOMPARE(out(hs), QColor(100, 50, 200));
    // The turn is limited to half a circle either way.
    hs.setValue(0, 400);
    QCOMPARE(hs.value(0), 180.0);

    // Saturation: -100% is grey at the colour's HSL lightness; +50% doubles
    // the HSL saturation, which here pins it at full.
    Filter grey = Filter::make(FilterKind::HueSaturation);
    grey.setValue(1, -1.0);
    QCOMPARE(out(grey), QColor(125, 125, 125));
    Filter vivid = Filter::make(FilterKind::HueSaturation);
    vivid.setValue(1, 0.5);
    QCOMPARE(out(vivid), QColor(250, 83, 0));

    // Lightness comes first, then the hue and saturation: PhotoCraft's pin
    // from Photoshop, Hue +40, Saturation +25, Lightness -10 turns
    // (240, 160, 30) into (173, 243, 0). PAGE rounds where Photoshop does not,
    // so red is allowed one level.
    QImage orange(2, 2, QImage::Format_ARGB32);
    orange.fill(QColor(240, 160, 30));
    Filter all = Filter::make(FilterKind::HueSaturation);
    all.setValue(0, 40);
    all.setValue(1, 0.25);
    all.setValue(2, -0.1);
    const QColor turned(applyFilter(orange, all).pixel(0, 0));
    QVERIFY2(qAbs(turned.red() - 173) <= 1 && turned.green() == 243 && turned.blue() == 0,
             qPrintable(turned.name()));

    // Colourise: the colour's own hue goes and the Colourise hue takes its
    // place, at the colour's lightness. Hue 240° at 60% makes it blue.
    Filter colour = Filter::make(FilterKind::HueSaturation);
    colour.setValue(3, 1.0);
    colour.setValue(4, 240);
    colour.setValue(1, 0.6);
    QCOMPARE(out(colour), QColor(50, 50, 200));
    // The turn is not used while Colourise is on.
    colour.setValue(0, 90);
    QCOMPARE(out(colour), QColor(50, 50, 200));
    // And Lightness lifts black into a colour, not a grey: Lightness +30 at
    // 50% saturation and hue 200°.
    QImage black(2, 2, QImage::Format_ARGB32);
    black.fill(Qt::black);
    Filter lift = Filter::make(FilterKind::HueSaturation);
    lift.setValue(3, 1.0);
    lift.setValue(4, 200);
    lift.setValue(1, 0.5);
    lift.setValue(2, 0.3);
    QCOMPARE(QColor(applyFilter(black, lift).pixel(0, 0)), QColor(38, 89, 115));

    // Alpha is the picture's own.
    QImage clear(2, 2, QImage::Format_ARGB32);
    clear.fill(QColor(200, 100, 50, 90));
    QCOMPARE(qAlpha(applyFilter(clear, hs).pixel(0, 0)), 90);

    // In the stack, through the file and back, every value kept.
    Stack stack;
    stack.filters << colour;
    const Stack back = Stack::fromJson(stack.toJson());
    QCOMPARE(back.filters.size(), 1);
    QCOMPARE(back.filters.at(0).kind, FilterKind::HueSaturation);
    QCOMPARE(back.filters.at(0).values, colour.values);
    QCOMPARE(back.fingerprint(), stack.fingerprint());
    QCOMPARE(filterToken(FilterKind::HueSaturation), QStringLiteral("hue-saturation"));
}

void TestPictures::anOldSaturationFilterStillOpens()
{
    // A file written before JAN-1069 stores the luma Saturation filter under
    // its own token. It still opens as that filter and draws as it did.
    const QJsonObject old = QJsonDocument::fromJson(
        R"({"filters":[{"kind":"saturation","values":[-1]}]})").object();
    const Stack stack = Stack::fromJson(old);
    QCOMPARE(stack.filters.size(), 1);
    QCOMPARE(stack.filters.at(0).kind, FilterKind::Saturation);
    QImage image(2, 2, QImage::Format_ARGB32);
    image.fill(QColor(200, 100, 50));
    // Luma 601 of (200, 100, 50) is 124.2, so every channel lands on 124.
    QCOMPARE(QColor(stack.apply(image).pixel(0, 0)), QColor(124, 124, 124));
}

void TestPictures::autoFocusBlursBehindTheSubjectWithoutAHalo()
{
    // JAN-1094. Black and white stripes two pixels wide behind a red square:
    // the stripes are what a blur visibly takes away, and neutral, so any
    // red found in them afterwards came from the subject.
    QImage image(200, 200, QImage::Format_ARGB32);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 200; ++x)
            image.setPixel(x, y, (x / 2) % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    const QRect subject(60, 60, 80, 80);
    QImage background(200, 200, QImage::Format_Grayscale8);
    background.fill(255);
    {
        QPainter p(&image);
        p.fillRect(subject, QColor(220, 20, 20));
    }
    for (int y = subject.top(); y <= subject.bottom(); ++y)
        for (int x = subject.left(); x <= subject.right(); ++x)
            background.scanLine(y)[x] = 0;

    Filter focus = Filter::make(FilterKind::AutoFocus);
    QCOMPARE(filterToken(focus.kind), QStringLiteral("auto-focus"));
    QVERIFY(!focus.isIdentity());  // it starts at 50 %, doing something
    focus.setValue(0, 1.0);        // 3 % of 200: a six-pixel blur
    focus.mask.setCoverage(background);
    Stack stack;
    stack.filters << focus;
    const QImage out = stack.apply(image);

    // The stripes are gone: mid grey, give or take, where they were 0 and 255.
    for (const QPoint at : {QPoint(10, 10), QPoint(30, 100), QPoint(190, 190)}) {
        const QRgb p = out.pixel(at);
        QVERIFY2(qAbs(qRed(p) - 128) < 20 && qAbs(qGreen(p) - 128) < 20,
                 qPrintable(QStringLiteral("%1,%2 is %3").arg(at.x()).arg(at.y()).arg(qRed(p))));
    }
    // The subject is exactly as it was, to its edge.
    QCOMPARE(out.pixel(100, 100), image.pixel(100, 100));
    QCOMPARE(out.pixel(subject.left(), 100), image.pixel(subject.left(), 100));
    // And no red has spread out into the ground round it, which a blur
    // masked back afterwards does: compare a plain Blur through the same mask.
    const QRgb beside = out.pixel(subject.left() - 3, 100);
    QVERIFY2(qAbs(qRed(beside) - qGreen(beside)) < 6,
             qPrintable(QStringLiteral("%1 vs %2").arg(qRed(beside)).arg(qGreen(beside))));
    Filter plain = Filter::make(FilterKind::Blur);
    plain.setValue(0, 6);
    plain.mask = focus.mask;
    Stack plainStack;
    plainStack.filters << plain;
    const QRgb haloed = plainStack.apply(image).pixel(subject.left() - 3, 100);
    QVERIFY(qRed(haloed) - qGreen(haloed) > 30);

    // The strength scales with the picture, so a thumbnail is the same look.
    QCOMPARE(Stack::fromJson(stack.toJson()).apply(image), out);
    const QImage small = stack.apply(image.scaled(100, 100));
    QVERIFY(qAbs(qRed(small.pixel(5, 5)) - 128) < 20);
    // At nought it does nothing and costs nothing, and off is off.
    stack.filters[0].setValue(0, 0.0);
    QVERIFY(stack.isIdentity());
    stack.filters[0].setValue(0, 1.0);
    stack.filters[0].enabled = false;
    QCOMPARE(stack.apply(image), image);
}

void TestPictures::faceRetouchSmoothsSkinAndKeepsItsEdges()
{
    // JAN-1094. The left half a skin tone with grain in it, the right half a
    // grainy blue, and across both a dark line five pixels deep — an eyelid,
    // a brow — that has to come through as sharp as it went in.
    QImage image(120, 120, QImage::Format_ARGB32);
    quint32 seed = 12345;
    const auto grain = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return int((seed >> 16) % 25) - 12;
    };
    for (int y = 0; y < 120; ++y)
        for (int x = 0; x < 120; ++x) {
            const QColor base = y >= 58 && y < 63 ? QColor(40, 30, 30)
                : x < 60                         ? QColor(224, 172, 140)
                                                 : QColor(60, 90, 200);
            const int g = grain();
            image.setPixel(x, y, qRgb(qBound(0, base.red() + g, 255),
                                      qBound(0, base.green() + g, 255),
                                      qBound(0, base.blue() + g, 255)));
        }
    const auto spread = [](const QImage &im, const QRect &r) {
        double sum = 0, sq = 0;
        int n = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) {
                const double v = qGreen(im.pixel(x, y));
                sum += v;
                sq += v * v;
                ++n;
            }
        return std::sqrt(qMax(0.0, sq / n - (sum / n) * (sum / n)));
    };

    Filter retouch = Filter::make(FilterKind::FaceRetouch);
    QCOMPARE(filterToken(retouch.kind), QStringLiteral("face-retouch"));
    retouch.setValue(0, 1.0);
    Stack stack;
    stack.filters << retouch;
    const QImage out = stack.apply(image);

    const QRect skin(10, 10, 40, 40), blue(70, 10, 40, 40);
    // The skin's grain is mostly gone...
    QVERIFY2(spread(out, skin) < spread(image, skin) * 0.6,
             qPrintable(QStringLiteral("%1 from %2").arg(spread(out, skin)).arg(spread(image, skin))));
    // ...the blue is not skin and is left exactly alone...
    for (int y = blue.top(); y <= blue.bottom(); ++y)
        for (int x = blue.left(); x <= blue.right(); ++x)
            QCOMPARE(out.pixel(x, y), image.pixel(x, y));
    // ...and the line across the skin is still a line: dark in the middle,
    // skin two pixels outside it.
    QVERIFY(qGreen(out.pixel(30, 60)) < 70);
    QVERIFY(qGreen(out.pixel(30, 55)) > 140);

    // Half the strength is half way, and nought is nothing.
    stack.filters[0].setValue(0, 0.5);
    const double half = spread(stack.apply(image), skin);
    QVERIFY(half < spread(image, skin) && half > spread(out, skin));
    stack.filters[0].setValue(0, 0.0);
    QVERIFY(stack.isIdentity());
}

// ------------------------------------------------------------- the cutout

void TestPictures::aUniformBackgroundIsSampledFromTheCorners()
{
    const QImage image = discOnFlat(QColor(240, 240, 240), QColor(20, 90, 160));
    const QColor found = sampleBackground(image);
    QVERIFY(found.isValid());
    QVERIFY(qAbs(found.red() - 240) < 6);
}

void TestPictures::aPhotographHasNoUniformBackgroundToFind()
{
    // Four corners that disagree: a landscape, not a studio backdrop. Saying
    // "no" is the right answer and is what stops a one-click removal from
    // eating half a photograph.
    QImage image(64, 64, QImage::Format_ARGB32);
    QPainter p(&image);
    p.fillRect(0, 0, 32, 32, QColor(20, 40, 180));
    p.fillRect(32, 0, 32, 32, QColor(240, 220, 60));
    p.fillRect(0, 32, 32, 32, QColor(30, 150, 40));
    p.fillRect(32, 32, 32, 32, QColor(200, 30, 30));
    p.end();
    QVERIFY(!sampleBackground(image).isValid());

    Cutout cutout;
    cutout.mode = CutoutMode::UniformColour;
    // Nothing found, so nothing is cut out — the picture comes back whole.
    const QImage out = cutout.apply(image);
    QCOMPARE(qAlpha(out.pixel(1, 1)), 255);
    QCOMPARE(qAlpha(out.pixel(32, 32)), 255);
}

void TestPictures::removingAUniformBackgroundLeavesTheSubject()
{
    const QImage image = discOnFlat(QColor(255, 255, 255), QColor(20, 90, 160), 64);
    Cutout cutout;
    cutout.mode = CutoutMode::UniformColour;
    cutout.tolerance = 0.1;
    QVERIFY(cutout.isOn());

    const QImage out = cutout.apply(image);
    QCOMPARE(out.size(), image.size());
    QCOMPARE(qAlpha(out.pixel(1, 1)), 0);    // the corner has gone
    QCOMPARE(qAlpha(out.pixel(32, 32)), 255); // the disc has stayed
    // And the subject's colour is untouched: a cutout changes alpha, not ink.
    QCOMPARE(qRed(out.pixel(32, 32)), 20);
}

void TestPictures::connectedToEdgeKeepsTheSubjectsOwnBackgroundColour()
{
    // A white disc on a white ground, with a dark ring between them. Removing
    // "every white pixel" takes the disc too; removing "the white connected to
    // the edge" does not. This is exactly the sky-blue-jumper case.
    QImage image(80, 80, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setBrush(QColor(10, 10, 10));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QRectF(20, 20, 40, 40));
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(28, 28, 24, 24));
    p.end();

    Cutout uniform;
    uniform.mode = CutoutMode::UniformColour;
    uniform.tolerance = 0.05;
    QCOMPARE(qAlpha(uniform.apply(image).pixel(40, 40)), 0); // the middle goes too

    Cutout connected;
    connected.mode = CutoutMode::ConnectedToEdge;
    connected.tolerance = 0.05;
    const QImage out = connected.apply(image);
    QCOMPARE(qAlpha(out.pixel(1, 1)), 0);     // outside, gone
    QCOMPARE(qAlpha(out.pixel(40, 40)), 255); // inside the ring, kept
}

void TestPictures::theKeepBrushOverridesTheColourTest()
{
    const QImage image = discOnFlat(QColor(255, 255, 255), QColor(20, 90, 160), 64);
    Cutout cutout;
    cutout.mode = CutoutMode::UniformColour;
    cutout.tolerance = 0.1;

    // A dab over the top-left corner, which the colour test would discard.
    Stroke dab;
    dab.points << QPointF(0.08, 0.08);
    dab.radius = 0.06;
    dab.hardness = 1.0;
    cutout.keep.strokes << dab;
    QCOMPARE(qAlpha(cutout.apply(image).pixel(5, 5)), 255);

    // And the discard brush the other way: over the disc, which the colour
    // test would keep.
    Cutout other;
    other.mode = CutoutMode::UniformColour;
    other.tolerance = 0.1;
    Stroke over;
    over.points << QPointF(0.5, 0.5);
    over.radius = 0.06;
    over.hardness = 1.0;
    other.discard.strokes << over;
    QCOMPARE(qAlpha(other.apply(image).pixel(32, 32)), 0);

    // Brushed mode on its own: a discard stroke over the ground and a keep
    // stroke over the subject, no colour sampling asked for.
    Cutout brushed;
    brushed.mode = CutoutMode::Brushed;
    brushed.discard.strokes << dab;
    brushed.keep.strokes << over;
    const QImage out = brushed.apply(image);
    QCOMPARE(qAlpha(out.pixel(2, 2)), 0);
    QCOMPARE(qAlpha(out.pixel(32, 32)), 255);

    // Brushed mode with nothing brushed cuts nothing out, rather than
    // guessing.
    Cutout nothing;
    nothing.mode = CutoutMode::Brushed;
    QCOMPARE(qAlpha(nothing.apply(image).pixel(1, 1)), 255);
}

void TestPictures::aMatteIsLaidUnderTheCutout()
{
    const QImage image = discOnFlat(QColor(255, 255, 255), QColor(20, 90, 160), 64);
    Cutout cutout;
    cutout.mode = CutoutMode::UniformColour;
    cutout.tolerance = 0.1;
    cutout.matte = QColor(255, 0, 255);

    const QImage out = cutout.apply(image);
    QCOMPARE(qAlpha(out.pixel(1, 1)), 255);        // opaque now
    QCOMPARE(out.pixel(1, 1), qRgb(255, 0, 255));  // and it is the matte
    QCOMPARE(qRed(out.pixel(32, 32)), 20);         // the subject is over it
}

void TestPictures::aCutoutSurvivesJson()
{
    Cutout cutout;
    cutout.mode = CutoutMode::ConnectedToEdge;
    cutout.background = QColor(12, 34, 56);
    cutout.tolerance = 0.22;
    cutout.feather = 0.01;
    cutout.matte = QColor(255, 255, 255);
    Stroke dab;
    dab.points << QPointF(0.5, 0.5);
    cutout.keep.strokes << dab;

    const Cutout back = Cutout::fromJson(cutout.toJson());
    QCOMPARE(back.mode, CutoutMode::ConnectedToEdge);
    QCOMPARE(back.background, QColor(12, 34, 56));
    QCOMPARE(back.tolerance, 0.22);
    QCOMPARE(back.feather, 0.01);
    QCOMPARE(back.matte, QColor(255, 255, 255));
    QCOMPARE(back.keep.strokes.size(), 1);
    QCOMPARE(back.fingerprint(), cutout.fingerprint());

    // An off cutout writes nothing at all, so a publication full of ordinary
    // pictures carries no cutout keys.
    QVERIFY(Cutout().toJson().isEmpty());
}

// ------------------------------------------------------------- QR codes

void TestPictures::theBlockTableAgreesWithTheModuleCount()
{
    // The table in QrCode.cpp is two numbers per version and level, typed by
    // hand. This is the check that makes that safe: the modules a version
    // actually has, after the function patterns are placed, must be exactly
    // the data plus the error correction the table claims.
    const QrEcc levels[4] = {QrEcc::Low, QrEcc::Medium, QrEcc::Quartile, QrEcc::High};
    for (int version = 1; version <= 40; ++version) {
        const int total = QrCode::totalCodewords(version);
        QVERIFY2(total > 0, qPrintable(QStringLiteral("version %1").arg(version)));
        int previous = total;
        for (QrEcc ecc : levels) {
            int ecPerBlock = 0;
            int blocks = 0;
            QVERIFY(QrCode::blockLayout(version, ecc, &ecPerBlock, &blocks));
            const int parity = ecPerBlock * blocks;
            const QString where = QStringLiteral("version %1 at %2")
                                      .arg(version)
                                      .arg(qrEccName(ecc));
            QVERIFY2(parity < total, qPrintable(where));
            const int data = total - parity;
            // Every block holds at least one data codeword, and the blocks
            // differ in length by at most one — which is what makes the
            // group 1 / group 2 split derivable rather than tabulated.
            QVERIFY2(data >= blocks, qPrintable(where));
            // More error correction at a higher level, always.
            QVERIFY2(data <= previous, qPrintable(where));
            previous = data;
        }
    }

    // Spot checks against the standard's own table.
    QCOMPARE(QrCode::totalCodewords(1), 26);
    QCOMPARE(QrCode::totalCodewords(2), 44);
    QCOMPARE(QrCode::totalCodewords(7), 196);
    QCOMPARE(QrCode::totalCodewords(10), 346);
    QCOMPARE(QrCode::totalCodewords(40), 3706);
}

void TestPictures::capacitiesMatchTheStandard()
{
    // Byte-mode capacities from ISO/IEC 18004's table 7.
    QCOMPARE(QrCode::capacity(1, QrEcc::Low), 17);
    QCOMPARE(QrCode::capacity(1, QrEcc::Medium), 14);
    QCOMPARE(QrCode::capacity(1, QrEcc::Quartile), 11);
    QCOMPARE(QrCode::capacity(1, QrEcc::High), 7);
    QCOMPARE(QrCode::capacity(10, QrEcc::Medium), 213);
    QCOMPARE(QrCode::capacity(40, QrEcc::Low), 2953);
    QCOMPARE(QrCode::capacity(40, QrEcc::High), 1273);

    // Capacity grows with the version at every level, which is what makes
    // "the smallest version that fits" a sound search.
    for (QrEcc ecc : {QrEcc::Low, QrEcc::Medium, QrEcc::Quartile, QrEcc::High})
        for (int version = 2; version <= 40; ++version)
            QVERIFY2(QrCode::capacity(version, ecc) > QrCode::capacity(version - 1, ecc),
                     qPrintable(QStringLiteral("version %1").arg(version)));
}

QVector<TestPictures::QrCase> TestPictures::qrCases()
{
    const QString longText = QStringLiteral(
        "just a... PAGEdesigner - a clean-room rebuild of Serif PagePlus X9, in C++17 and Qt 6 "
        "Widgets.");
    QrContent card;
    card.type = QrType::VCard;
    card.fields.insert(QStringLiteral("Name"), QStringLiteral("Jan Szafranski"));
    card.fields.insert(QStringLiteral("Organisation"), QStringLiteral("Paperclip"));
    card.fields.insert(QStringLiteral("Telephone"), QStringLiteral("+44 20 7946 0000"));
    card.fields.insert(QStringLiteral("Email"), QStringLiteral("jan@example.com"));
    card.fields.insert(QStringLiteral("Website"), QStringLiteral("example.com"));

    // Chosen to cover the things that change with size: one version per
    // character-count width (8-bit under version 10, 16-bit from version 10),
    // one under and one over version 7, where the version-information block
    // starts, and all four error-correction levels.
    return {
        {QStringLiteral("HELLO"), QrEcc::Low, 1},
        {QStringLiteral("HELLO"), QrEcc::Medium, 1},
        {QStringLiteral("HELLO"), QrEcc::Quartile, 1},
        {QStringLiteral("HELLO"), QrEcc::High, 1},
        {QStringLiteral("https://example.com/page"), QrEcc::Medium, 2},
        {longText, QrEcc::Low, 5},
        {longText, QrEcc::High, 9},
        {card.encoded(), QrEcc::Medium, 10},
        {QString(1200, QLatin1Char('a')), QrEcc::Quartile, 34},
    };
}

void TestPictures::aSymbolSaysItsOwnVersionAndLevel()
{
    // The structural check: read the symbol's own format and version
    // information back out of the modules and compare it with what was asked
    // for. Those two blocks are what a scanner reads *first*, before any data
    // — so if they are wrong the symbol is unreadable however good the rest of
    // it is, and nothing else in this file would notice.
    for (const QrCase &entry : qrCases()) {
        const QrCode code = QrCode::encode(entry.text, entry.ecc);
        const QString where = QStringLiteral("%1… at %2")
                                  .arg(entry.text.left(16), qrEccName(entry.ecc));
        QVERIFY2(code.isValid(), qPrintable(where));
        QCOMPARE(code.version, entry.version);
        QCOMPARE(code.size, 17 + 4 * entry.version);

        // The finders, their separators and the always-dark module.
        QVERIFY2(code.at(0, 0) && code.at(6, 0) && code.at(0, 6), qPrintable(where));
        QVERIFY2(code.at(code.size - 1, 0) && code.at(0, code.size - 1), qPrintable(where));
        QVERIFY2(!code.at(7, 0) && !code.at(0, 7), qPrintable(where));
        QVERIFY2(code.at(8, code.size - 8), qPrintable(where));
        // The timing pattern, which alternates all the way across.
        for (int i = 8; i < code.size - 8; ++i) {
            QVERIFY2(code.at(i, 6) == (i % 2 == 0), qPrintable(where));
            QVERIFY2(code.at(6, i) == (i % 2 == 0), qPrintable(where));
        }

        // The fifteen format bits, read back out of the first copy.
        int format = 0;
        for (int i = 0; i < 6; ++i)
            format |= (code.at(i, 8) ? 1 : 0) << (14 - i);
        format |= (code.at(7, 8) ? 1 : 0) << 8;
        format |= (code.at(8, 8) ? 1 : 0) << 7;
        format |= (code.at(8, 7) ? 1 : 0) << 6;
        for (int i = 9; i < 15; ++i)
            format |= (code.at(8, 14 - i) ? 1 : 0) << (14 - i);
        format ^= 0x5412;
        const int eccBits = (format >> 13) & 0b11;
        const int maskBits = (format >> 10) & 0b111;
        const int expectedEccBits = entry.ecc == QrEcc::Low
            ? 0b01
            : (entry.ecc == QrEcc::Medium ? 0b00 : (entry.ecc == QrEcc::Quartile ? 0b11 : 0b10));
        QCOMPARE(eccBits, expectedEccBits);
        QCOMPARE(maskBits, code.mask);
        // And the BCH remainder checks out, which is what a scanner uses to
        // read the level off a damaged corner.
        int check = format;
        for (int i = 14; i >= 10; --i)
            if ((check >> i) & 1)
                check ^= 0x537 << (i - 10);
        QCOMPARE(check & 0x3ff, 0);

        // The second copy carries the same fifteen bits.
        int second = 0;
        for (int i = 0; i < 8; ++i)
            second |= (code.at(code.size - 1 - i, 8) ? 1 : 0) << i;
        for (int i = 8; i < 15; ++i)
            second |= (code.at(8, code.size - 15 + i) ? 1 : 0) << i;
        QCOMPARE(second, format ^ 0x5412);

        // And from version 7 the version-information block says the version.
        if (entry.version >= 7) {
            int info = 0;
            for (int i = 0; i < 18; ++i)
                info |= (code.at(i / 3, code.size - 11 + i % 3) ? 1 : 0) << i;
            QCOMPARE(info >> 12, entry.version);
            int remainder = info;
            for (int i = 17; i >= 12; --i)
                if ((remainder >> i) & 1)
                    remainder ^= 0x1f25 << (i - 12);
            QCOMPARE(remainder & 0xfff, 0);
        }
    }
}

void TestPictures::everyCodeScansBack()
{
    // The only check that proves the whole encoder at once: render the symbol
    // and read it with an independent decoder. It covers the block table, the
    // Reed–Solomon remainder, the interleaving, the zig-zag placement, the
    // mask and the format bits in one assertion — if any of them is wrong, the
    // text does not come back.
    //
    // `zbarimg` is a development dependency and not a build one, so this skips
    // where it is absent rather than failing. The frozen-symbol test below
    // runs everywhere and catches a change to the encoder; this one is what
    // establishes that the frozen symbols were right in the first place.
    const QString zbar = QStandardPaths::findExecutable(QStringLiteral("zbarimg"));
    if (zbar.isEmpty())
        QSKIP("zbarimg is not installed; install zbar to check that the codes scan");

    const QString directory = QStringLiteral(PAGEDESIGNER_BINARY_DIR);
    int checked = 0;
    for (const QrCase &entry : qrCases()) {
        const QrCode code = QrCode::encode(entry.text, entry.ecc);
        QVERIFY(code.isValid());

        // Eight pixels a module and a four-module quiet zone, which is what a
        // printed code gets and well inside what a decoder needs.
        const int cell = 8;
        const int side = (code.size + 8) * cell;
        QImage image(side, side, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawPath(qrPath(code, side, 4));
        p.end();

        const QString path = QStringLiteral("%1/qr-v%2-%3.png")
                                .arg(directory)
                                .arg(entry.version)
                                .arg(qrEccToken(entry.ecc));
        QVERIFY(image.save(path));

        QProcess process;
        process.start(zbar, {QStringLiteral("--raw"), QStringLiteral("-q"), path});
        QVERIFY(process.waitForFinished(20000));
        const QString decoded = QString::fromUtf8(process.readAllStandardOutput());
        const QString where = QStringLiteral("version %1 at %2")
                                  .arg(entry.version)
                                  .arg(qrEccName(entry.ecc));
        // zbar adds a trailing newline to --raw output.
        QVERIFY2(decoded.startsWith(entry.text),
                 qPrintable(QStringLiteral("%1: decoded %2 characters, expected %3")
                                .arg(where)
                                .arg(decoded.size())
                                .arg(entry.text.size())));
        ++checked;
    }
    QCOMPARE(checked, qrCases().size());
}

void TestPictures::theFrozenSymbolsHaveNotMoved()
{
    // The symbols above, hashed, so that a change to the encoder has to be a
    // deliberate one. These were established by `everyCodeScansBack()` and by
    // comparison with `qrencode`: the data, the error correction, the
    // interleaving and the format bits agree with it bit for bit.
    //
    // The **mask** is where we differ from `qrencode`, on purpose and in one
    // rule. ISO/IEC 18004's third penalty rule scores a "1:1:3:1:1 pattern
    // preceded or followed by a light area 4 modules wide". We read that at
    // module scale — the fixed eleven-module run — which is how the rule is
    // usually implemented; libqrencode reads the ratio as scalable and
    // matches it at any size. Both are legal symbols and both scan, and the
    // mask is chosen for legibility rather than correctness. So this test
    // freezes *our* symbols rather than asserting somebody else's.
    QStringList lines;
    for (const QrCase &entry : qrCases()) {
        const QrCode code = QrCode::encode(entry.text, entry.ecc);
        QVERIFY(code.isValid());
        lines << QStringLiteral("%1/%2/%3/%4")
                     .arg(code.version)
                     .arg(qrEccToken(code.ecc))
                     .arg(code.mask)
                     .arg(QString::fromLatin1(
                         QCryptographicHash::hash(flatten(code).toLatin1(),
                                                  QCryptographicHash::Sha1)
                             .toHex()));
    }
    const QStringList frozen = QString::fromLatin1(kFrozenQrSymbols)
                                   .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines != frozen) {
        // Printed line by line rather than compared as one string, so that a
        // deliberate change can be read off and pasted in rather than
        // squinted at through a truncated diff.
        for (const QString &line : lines)
            qWarning().noquote() << line;
    }
    QCOMPARE(lines, frozen);
}

void TestPictures::aCodeTooLongForVersion40IsRefused()
{
    const QrCode code = QrCode::encode(QString(3000, QLatin1Char('x')), QrEcc::High);
    QVERIFY2(!code.isValid(),
             "too much content has to be refused, not quietly truncated into a code "
             "that scans as the wrong thing");
    QCOMPARE(code.size, 0);
    QVERIFY(qrPath(code, 100).isEmpty());

    // One byte under the limit does fit.
    const QrCode biggest = QrCode::encode(QString(QrCode::capacity(40, QrEcc::High),
                                                  QLatin1Char('x')),
                                          QrEcc::High);
    QVERIFY(biggest.isValid());
    QCOMPARE(biggest.version, 40);
}

void TestPictures::theSevenContentTypesEncodeTheirConventions()
{
    QCOMPARE(qrTypes().size(), 7);
    for (QrType type : qrTypes()) {
        bool ok = false;
        QCOMPARE(qrTypeFromToken(qrTypeToken(type), &ok), type);
        QVERIFY(ok);
        QVERIFY(!QrContent::fieldsFor(type).isEmpty());
    }
    QVERIFY(QrContent::isSingleField(QrType::PlainText));
    QVERIFY(QrContent::isSingleField(QrType::InternetPage));
    QVERIFY(!QrContent::isSingleField(QrType::VCard));

    QrContent page;
    page.type = QrType::InternetPage;
    page.fields.insert(QStringLiteral("Address"), QStringLiteral("www.example.com"));
    // A web address typed without its scheme opens nothing on a phone, so the
    // scheme is added.
    QCOMPARE(page.encoded(), QStringLiteral("https://www.example.com"));
    page.fields.insert(QStringLiteral("Address"), QStringLiteral("http://example.com"));
    QCOMPARE(page.encoded(), QStringLiteral("http://example.com"));

    QrContent email;
    email.type = QrType::Email;
    email.fields.insert(QStringLiteral("Address"), QStringLiteral("jan@example.com"));
    email.fields.insert(QStringLiteral("Subject"), QStringLiteral("A hello & a wave"));
    QVERIFY(email.encoded().startsWith(QStringLiteral("mailto:jan@example.com?subject=")));
    QVERIFY2(email.encoded().contains(QStringLiteral("%26")),
             "the subject is percent-encoded, or an ampersand ends the query");

    QrContent phone;
    phone.type = QrType::Telephone;
    phone.fields.insert(QStringLiteral("Number"), QStringLiteral(" +44 20 7946 0000 "));
    QCOMPARE(phone.encoded(), QStringLiteral("tel:+44 20 7946 0000"));

    QrContent sms;
    sms.type = QrType::Sms;
    sms.fields.insert(QStringLiteral("Number"), QStringLiteral("+447700900000"));
    sms.fields.insert(QStringLiteral("Message"), QStringLiteral("On my way"));
    QCOMPARE(sms.encoded(), QStringLiteral("SMSTO:+447700900000:On my way"));

    QrContent card;
    card.type = QrType::VCard;
    card.fields.insert(QStringLiteral("Name"), QStringLiteral("Jan Szafranski"));
    card.fields.insert(QStringLiteral("Organisation"), QStringLiteral("Paperclip"));
    const QString vcard = card.encoded();
    QVERIFY(vcard.startsWith(QStringLiteral("BEGIN:VCARD\r\nVERSION:3.0")));
    QVERIFY(vcard.contains(QStringLiteral("FN:Jan Szafranski")));
    QVERIFY(vcard.contains(QStringLiteral("N:Szafranski;Jan;;;")));
    QVERIFY(vcard.endsWith(QStringLiteral("END:VCARD")));
    // An empty field is left out rather than written empty.
    QVERIFY(!vcard.contains(QStringLiteral("TEL")));

    QrContent event;
    event.type = QrType::VEvent;
    event.fields.insert(QStringLiteral("Summary"), QStringLiteral("Launch, with cake"));
    event.fields.insert(QStringLiteral("Starts"), QStringLiteral("20270101T100000Z"));
    const QString ical = event.encoded();
    QVERIFY(ical.startsWith(QStringLiteral("BEGIN:VEVENT")));
    QVERIFY2(ical.contains(QStringLiteral("SUMMARY:Launch\\, with cake")),
             "iCalendar escapes a comma, or the rest of the line is a second value");
    QVERIFY(ical.contains(QStringLiteral("DTSTART:20270101T100000Z")));

    // And the whole thing survives a save.
    const QrContent back = QrContent::fromJson(card.toJson());
    QCOMPARE(back.type, QrType::VCard);
    QCOMPARE(back.encoded(), card.encoded());
}

void TestPictures::theQrPathCoversTheDarkModulesAndNothingElse()
{
    const QrCode code = QrCode::encode(QStringLiteral("HELLO"), QrEcc::Medium);
    QVERIFY(code.isValid());
    const double side = 210.0; // ten points per module, with a 4-module quiet zone
    const QPainterPath path = qrPath(code, side, 4);
    QVERIFY(!path.isEmpty());

    const double cell = side / (code.size + 8);
    // The top-left finder's corner is dark and the quiet zone is not.
    QVERIFY(path.contains(QPointF(4.5 * cell, 4.5 * cell)));
    QVERIFY(!path.contains(QPointF(cell, cell)));
    // Every module agrees with the code, which is the thing that actually
    // matters: a path that disagreed would scan as something else.
    for (int y = 0; y < code.size; ++y) {
        for (int x = 0; x < code.size; ++x) {
            const QPointF middle((4 + x + 0.5) * cell, (4 + y + 0.5) * cell);
            QVERIFY2(path.contains(middle) == code.at(x, y),
                     qPrintable(QStringLiteral("module %1,%2").arg(x).arg(y)));
        }
    }

    // A zero quiet zone is allowed, and fills the whole square.
    const QPainterPath tight = qrPath(code, side, 0);
    QVERIFY(tight.boundingRect().width() <= side + 0.001);
}

// ------------------------------------------------------- the shared library

void TestPictures::theSharedPicturesFolderIsMadeOnDemand()
{
    const QString pictures = sharedFolder(SharedFolder::Pictures);
    QVERIFY(!pictures.isEmpty());
    QVERIFY(QDir(pictures).exists());
    // The spelling is a compatibility promise with the rest of the
    // collection, not a label — the other apps look in this exact folder.
    QVERIFY2(pictures.endsWith(QStringLiteral("just a...")), qPrintable(pictures));

    const QString documents = sharedFolder(SharedFolder::Documents);
    QVERIFY(documents.endsWith(QStringLiteral("just a...")));
    QVERIFY(documents != pictures);

    // And the stock library root is the collection's, not this app's.
    QVERIFY(libraryRoot().endsWith(QStringLiteral("justapps/images")));
}

void TestPictures::theLibraryFindsLeafDirectoriesThatHoldPictures()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QDir(root.path()).mkpath(QStringLiteral("Collection 6/People"));
    QDir(root.path()).mkpath(QStringLiteral("Collection 6/Places"));
    QDir(root.path()).mkpath(QStringLiteral("Empty"));
    QVERIFY(quadrants(20, 20).save(root.filePath(QStringLiteral("Collection 6/People/a.jpg"))));
    QVERIFY(quadrants(20, 20).save(root.filePath(QStringLiteral("Collection 6/People/b.png"))));
    QVERIFY(quadrants(20, 20).save(root.filePath(QStringLiteral("Collection 6/Places/c.jpg"))));
    QFile notes(root.filePath(QStringLiteral("Empty/readme.txt")));
    QVERIFY(notes.open(QIODevice::WriteOnly));
    notes.write("nothing to see");
    notes.close();

    const QVector<Category> found = categories(root.path());
    QCOMPARE(found.size(), 2);
    QCOMPARE(found.at(0).label, QStringLiteral("Collection 6 / People"));
    QCOMPARE(found.at(0).count, 2);
    QCOMPARE(found.at(1).label, QStringLiteral("Collection 6 / Places"));

    QCOMPARE(picturesIn(found.at(0).path).size(), 2);
    QVERIFY(picturesIn(root.filePath(QStringLiteral("Empty"))).isEmpty());

    // A thumbnail comes back no bigger than it was asked for.
    const QPixmap thumb = thumbnail(found.at(0).path + QStringLiteral("/a.jpg"), 16);
    QVERIFY(!thumb.isNull());
    QVERIFY(thumb.width() <= 16 && thumb.height() <= 16);

    // An absent library is an empty list, not an error: a copy may still be
    // coming across from the NAS.
    QVERIFY(categories(QStringLiteral("/nowhere/at/all")).isEmpty());
}

// ------------------------------------------- the publication's own pictures

void TestPictures::placingAPictureTakesItsOwnAspect()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("wide.png"));
    QVERIFY(quadrants(400, 100).save(path)); // 4:1, at Qt's 96 dpi: 300 × 75 pt

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());

    // Clicking rather than dragging places it at its own size.
    QString error;
    const QString clicked = publication.placePicture(QRectF(20, 20, 0, 0), path, false, &error);
    QVERIFY2(!clicked.isEmpty(), qPrintable(error));
    const Doc::PageObject *object = publication.object(clicked);
    QVERIFY(object);
    QCOMPARE(qRound(object->box.width()), 300);
    QCOMPARE(qRound(object->box.height()), 75);
    QCOMPARE(object->picture.pixelWidth, 400);
    QCOMPARE(object->picture.link, Link::Linked);

    // A dragged box keeps its width and takes the picture's aspect, so that a
    // careless drag does not crop a photograph nobody has seen yet.
    const QString dragged = publication.placePicture(QRectF(0, 0, 200, 500), path, false);
    QVERIFY(!dragged.isEmpty());
    const Doc::PageObject *second = publication.object(dragged);
    QCOMPARE(second->box.width(), 200.0);
    QCOMPARE(qRound(second->box.height()), 50);

    // And a file that is not a picture is refused with a reason, not placed
    // as an empty frame.
    const QString notAPicture = dir.filePath(QStringLiteral("notes.txt"));
    QFile file(notAPicture);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("not a picture");
    file.close();
    error.clear();
    QVERIFY(publication.placePicture(QRectF(), notAPicture, false, &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestPictures::anEmptyFrameSaysItIsEmpty()
{
    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.addPictureFrame(QRectF(10, 10, 120, 80));
    const Doc::PageObject *frame = publication.object(id);
    QVERIFY(frame);
    QVERIFY(frame->isEmptyPictureFrame());
    QCOMPARE(frame->type, Doc::ObjectType::Picture);

    // A frame with no size takes the default, because a frame nobody can see
    // is not a frame.
    const QString sized = publication.addPictureFrame(QRectF());
    QVERIFY(!publication.object(sized)->box.size().isEmpty());

    // The report calls it empty, and claims no resolution for it.
    bool found = false;
    for (const auto &use : publication.pictureReport())
        if (use.objectId == id) {
            found = true;
            QVERIFY(use.empty);
            QCOMPARE(use.dpi, 0.0);
            QCOMPARE(use.name, QStringLiteral("Empty frame"));
        }
    QVERIFY(found);
}

void TestPictures::aFrameShapeIsASmartShape()
{
    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.addPictureFrame(QRectF(0, 0, 100, 100),
                                                   QStringLiteral("diamond"));
    const Doc::PageObject *frame = publication.object(id);
    QVERIFY(frame);
    QCOMPARE(frame->shapeId, QStringLiteral("diamond"));

    // The outline really is the diamond's and not the box's: the middle of the
    // top edge is inside a diamond and the top-left corner is not. One shape
    // table, one localPath(), and §9.16's fourteen frames come for free.
    const QPainterPath path = frame->localPath();
    QVERIFY(path.contains(QPointF(50, 50)));
    QVERIFY(!path.contains(QPointF(2, 2)));

    // A shape that is not in the table is ignored rather than stored, so a
    // typo cannot make a frame with no outline.
    const QString typo = publication.addPictureFrame(QRectF(0, 0, 50, 50),
                                                      QStringLiteral("dimaond"));
    QVERIFY(publication.object(typo)->shapeId.isEmpty());
}

void TestPictures::embeddingAndExtractingAreTheTwoHalvesOfOneThing()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("photo.png"));
    QVERIFY(quadrants(100, 50).save(path));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.placePicture(QRectF(0, 0, 100, 50), path, false);
    QVERIFY(!id.isEmpty());
    QVERIFY(publication.assets().isEmpty());

    QVERIFY(publication.embedPicture(id));
    QCOMPARE(publication.assets().size(), 1);
    const Doc::PageObject *embedded = publication.object(id);
    QVERIFY(embedded->source.startsWith(QStringLiteral("asset:")));
    QVERIFY(embedded->picture.isEmbedded());
    // And the bits are really there: the publication now carries the picture.
    QVERIFY(!Doc::pictureImage(&publication, *embedded).isNull());
    // Embedding twice is refused rather than making a second copy.
    QVERIFY(!publication.embedPicture(id));

    // Extracting writes the file out *and* links to it, which is what makes it
    // worth having: the publication gets smaller and the picture becomes a
    // file somebody can edit.
    const QString out = dir.filePath(QStringLiteral("extracted.png"));
    QString error;
    QVERIFY2(publication.extractPicture(id, out, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(out));
    const Doc::PageObject *linked = publication.object(id);
    QVERIFY(!linked->picture.isEmbedded());
    QCOMPARE(linked->source, QFileInfo(out).absoluteFilePath());
    QVERIFY(linked->picture.fileModified != 0);
    // A linked picture cannot be extracted — there is nothing to write out.
    QVERIFY(!publication.extractPicture(id, out, &error));
}

void TestPictures::relinkingKeepsTheCropAndReplacingDoesNot()
{
    QTemporaryDir dir;
    const QString first = dir.filePath(QStringLiteral("one.png"));
    const QString second = dir.filePath(QStringLiteral("two.png"));
    QVERIFY(quadrants(200, 200).save(first));
    QVERIFY(quadrants(300, 150).save(second));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.placePicture(QRectF(0, 0, 100, 100), first, false);
    QVERIFY(!id.isEmpty());

    // Pan and zoom the picture inside its frame, then relink it.
    Doc::PageObject panned = *publication.object(id);
    panned.picture.pan = QPointF(-12, -8);
    panned.picture.zoom = 2.0;
    panned.picture.filters.filters << Filter::make(FilterKind::Greyscale);
    publication.updateObject(panned);

    QString error;
    QVERIFY2(publication.relinkPicture(id, second, &error), qPrintable(error));
    const Doc::PageObject *relinked = publication.object(id);
    QCOMPARE(relinked->source, QFileInfo(second).absoluteFilePath());
    QCOMPARE(relinked->picture.pixelWidth, 300);
    // Relinking a file that has moved is not replacing the picture, so the
    // afternoon somebody spent on the crop survives it.
    QCOMPARE(relinked->picture.pan, QPointF(-12, -8));
    QCOMPARE(relinked->picture.zoom, 2.0);
    QCOMPARE(relinked->picture.filters.filters.size(), 1);

    // Replacing the picture is the other thing, and it does not: the pan and
    // the zoom were measured against a different photograph.
    QVERIFY(publication.setPictureSource(id, first, false, &error));
    const Doc::PageObject *replaced = publication.object(id);
    QCOMPARE(replaced->picture.pan, QPointF(0, 0));
    QCOMPARE(replaced->picture.zoom, 1.0);
    // The filters do stay, because they are an adjustment to a frame rather
    // than a measurement of one picture.
    QCOMPARE(replaced->picture.filters.filters.size(), 1);
}

void TestPictures::theReportFindsMissingAndOutOfDatePictures()
{
    QTemporaryDir dir;
    const QString present = dir.filePath(QStringLiteral("present.png"));
    const QString doomed = dir.filePath(QStringLiteral("doomed.png"));
    const QString edited = dir.filePath(QStringLiteral("edited.png"));
    QVERIFY(quadrants(100, 100).save(present));
    QVERIFY(quadrants(100, 100).save(doomed));
    QVERIFY(quadrants(100, 100).save(edited));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString ok = publication.placePicture(QRectF(0, 0, 72, 72), present, false);
    const QString gone = publication.placePicture(QRectF(0, 100, 72, 72), doomed, false);
    const QString stale = publication.placePicture(QRectF(0, 200, 72, 72), edited, false);
    const QString embedded = publication.placePicture(QRectF(0, 300, 72, 72), present, true);
    QVERIFY(!ok.isEmpty() && !gone.isEmpty() && !stale.isEmpty() && !embedded.isEmpty());

    QVERIFY(QFile::remove(doomed));
    // Rewritten bigger, and with a modification time a second later so that a
    // one-second filesystem resolution cannot hide the change.
    Doc::PageObject staleObject = *publication.object(stale);
    staleObject.picture.fileModified -= 10;
    publication.updateObject(staleObject);
    QVERIFY(quadrants(400, 400).save(edited));

    QHash<QString, Doc::Publication::PictureUse> byId;
    for (const auto &use : publication.pictureReport())
        byId.insert(use.objectId, use);
    QCOMPARE(byId.size(), 4);

    QVERIFY(!byId[ok].missing);
    QVERIFY(!byId[ok].outOfDate);
    QVERIFY(!byId[ok].embedded);
    QCOMPARE(byId[ok].name, QStringLiteral("present.png"));
    // 100 pixels over 72 points is 100 dpi, which the §9.17 readout warns
    // about and the preflight check will flag.
    QCOMPARE(qRound(byId[ok].dpi), 100);

    QVERIFY(byId[gone].missing);
    QCOMPARE(byId[gone].dpi, 0.0);

    QVERIFY(byId[stale].outOfDate);
    QVERIFY(!byId[stale].missing);

    QVERIFY(byId[embedded].embedded);
    QVERIFY(!byId[embedded].missing);
    QVERIFY2(!byId[embedded].outOfDate,
             "an embedded picture has no file to be out of date against");
    QCOMPARE(byId[embedded].name, QStringLiteral("Embedded picture"));
}

void TestPictures::updateOnChangeRereadsWhatMoved()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("logo.png"));
    QVERIFY(quadrants(100, 100).save(path));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString id = publication.placePicture(QRectF(0, 0, 72, 72), path, false);
    QVERIFY(!id.isEmpty());
    QCOMPARE(publication.object(id)->picture.pixelWidth, 100);
    QCOMPARE(publication.updateChangedPictures(), 0);

    // The file is replaced with a bigger one, as it would be by somebody
    // editing it in another application.
    Doc::PageObject aged = *publication.object(id);
    aged.picture.fileModified -= 10;
    publication.updateObject(aged);
    QVERIFY(quadrants(400, 400).save(path));

    QCOMPARE(publication.updateChangedPictures(), 1);
    const Doc::PageObject *updated = publication.object(id);
    QCOMPARE(updated->picture.pixelWidth, 400);
    // The frame has not moved and the picture has not been replaced: only what
    // the object remembers about the file has changed.
    QCOMPARE(updated->box, QRectF(0, 0, 72, 72));
    QCOMPARE(updated->source, QFileInfo(path).absoluteFilePath());
    // And again is a no-op.
    QCOMPARE(publication.updateChangedPictures(), 0);
}

void TestPictures::autoFlowFillsTheEmptyFramesInPageOrder()
{
    QTemporaryDir dir;
    QStringList paths;
    for (int i = 0; i < 5; ++i) {
        const QString path = dir.filePath(QStringLiteral("p%1.png").arg(i));
        QVERIFY(quadrants(100 + i * 10, 100).save(path));
        paths << path;
    }

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    publication.addPage();
    // Two frames on page 1 and one on page 2, plus one that is locked and one
    // that already holds a picture — neither of which AutoFlow may touch.
    publication.setCurrentPageIndex(0);
    const QString a = publication.addPictureFrame(QRectF(0, 0, 80, 80));
    const QString b = publication.addPictureFrame(QRectF(100, 0, 80, 80));
    const QString lockedFrame = publication.addPictureFrame(QRectF(200, 0, 80, 80));
    Doc::PageObject locked = *publication.object(lockedFrame);
    locked.locked = true;
    publication.updateObject(locked);
    const QString full = publication.placePicture(QRectF(0, 100, 80, 80), paths.at(4), false);
    QVERIFY(!full.isEmpty());
    publication.setCurrentPageIndex(1);
    const QString c = publication.addPictureFrame(QRectF(0, 0, 80, 80));
    publication.setCurrentPageIndex(0);

    QStringList unplaced;
    QCOMPARE(publication.autoFlowPictures(paths.mid(0, 3), &unplaced), 3);
    QVERIFY(unplaced.isEmpty());

    publication.setCurrentPageIndex(0);
    QCOMPARE(publication.object(a)->source, QFileInfo(paths.at(0)).absoluteFilePath());
    QCOMPARE(publication.object(b)->source, QFileInfo(paths.at(1)).absoluteFilePath());
    QVERIFY2(publication.object(lockedFrame)->source.isEmpty(),
             "AutoFlow must not fill a locked frame");
    QCOMPARE(publication.object(full)->source, QFileInfo(paths.at(4)).absoluteFilePath());
    publication.setCurrentPageIndex(1);
    QCOMPARE(publication.object(c)->source, QFileInfo(paths.at(2)).absoluteFilePath());

    // More pictures than frames: the leftovers are reported rather than lost,
    // so the window can say "two more pictures than frames".
    publication.setCurrentPageIndex(0);
    QCOMPARE(publication.autoFlowPictures(paths, &unplaced), 0);
    QCOMPARE(unplaced.size(), 5);
}

void TestPictures::aQrCodeObjectKeepsItselfSquareAndRefusesWhatWillNotFit()
{
    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());

    QrSettings settings;
    settings.content.type = QrType::InternetPage;
    settings.content.fields.insert(QStringLiteral("Address"),
                                   QStringLiteral("https://example.com"));
    const QString id = publication.addQrCode(QRectF(10, 10, 200, 90), settings);
    const Doc::PageObject *object = publication.object(id);
    QVERIFY(object);
    QCOMPARE(object->type, Doc::ObjectType::QrCode);
    // Lock Square is on by default, because a stretched QR code is one a
    // scanner has to work at.
    QCOMPARE(object->box.width(), object->box.height());
    QCOMPARE(object->box.width(), 90.0);
    QVERIFY(object->qr.code().isValid());

    // Changing the content re-encodes it.
    settings.content.fields.insert(QStringLiteral("Address"), QStringLiteral("example.org"));
    QString error;
    QVERIFY2(publication.setQrSettings(id, settings, &error), qPrintable(error));
    QCOMPARE(publication.object(id)->qr.content.encoded(),
             QStringLiteral("https://example.org"));

    // Content that will not fit is refused, with the size and the limit in the
    // message — a blank square would read as a working code.
    QrSettings huge = settings;
    huge.content.type = QrType::PlainText;
    huge.content.fields.insert(QStringLiteral("Text"), QString(4000, QLatin1Char('x')));
    QVERIFY(!publication.setQrSettings(id, huge, &error));
    QVERIFY(error.contains(QStringLiteral("4000")));
    // The limit named is the one for the level being asked for: 1,273 bytes at
    // High, where Low would hold 2,953. Saying which is what lets a person
    // choose between shortening the text and dropping the error correction.
    QVERIFY2(error.contains(QString::number(QrCode::capacity(40, settings.ecc))),
             qPrintable(error));
    // And the object is unchanged, rather than left holding content it cannot
    // draw.
    QCOMPARE(publication.object(id)->qr.content.encoded(),
             QStringLiteral("https://example.org"));

    // Lock Square off leaves the box alone.
    QrSettings free = settings;
    free.lockSquare = false;
    const QString stretched = publication.addQrCode(QRectF(0, 0, 200, 90), free);
    QCOMPARE(publication.object(stretched)->box.size(), QSizeF(200, 90));

    QVERIFY(!publication.setQrSettings(id.left(4), settings, &error));
}

void TestPictures::aPictureSurvivesSaveAndReopen()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("photo.png"));
    QVERIFY(quadrants(300, 200).save(path));

    Doc::Publication publication;
    publication.loadJson(Doc::Publication::createDefault()->toJson());
    const QString pictureId = publication.placePicture(QRectF(0, 0, 150, 100), path, false);
    QVERIFY(!pictureId.isEmpty());

    Doc::PageObject edited = *publication.object(pictureId);
    edited.picture.fit = Fit::ScaleToMinimum;
    edited.picture.alignment = Qt::AlignRight | Qt::AlignTop;
    edited.picture.pan = QPointF(-4, 6);
    edited.picture.zoom = 1.75;
    edited.picture.straighten = -2.5;
    Filter levels = Filter::make(FilterKind::Levels);
    levels.setValue(2, 1.3);
    edited.picture.filters.filters << levels;
    edited.picture.cutout.mode = CutoutMode::ConnectedToEdge;
    edited.picture.cutout.tolerance = 0.3;
    publication.updateObject(edited);

    QrSettings qr;
    qr.content.type = QrType::Email;
    qr.content.fields.insert(QStringLiteral("Address"), QStringLiteral("jan@example.com"));
    qr.ecc = QrEcc::High;
    qr.quietZone = 2;
    qr.foreground = Ink::Colour::rgb8(20, 40, 60);
    qr.lockSquare = false;
    const QString qrId = publication.addQrCode(QRectF(0, 200, 120, 80), qr);

    Doc::Publication reopened;
    QVERIFY(reopened.loadJson(publication.toJson()));

    const Doc::PageObject *picture = reopened.object(pictureId);
    QVERIFY(picture);
    QCOMPARE(picture->picture.fit, Fit::ScaleToMinimum);
    QCOMPARE(picture->picture.alignment, Qt::Alignment(Qt::AlignRight | Qt::AlignTop));
    QCOMPARE(picture->picture.pan, QPointF(-4, 6));
    QCOMPARE(picture->picture.zoom, 1.75);
    QCOMPARE(picture->picture.straighten, -2.5);
    QCOMPARE(picture->picture.pixelWidth, 300);
    QCOMPARE(picture->picture.filters.filters.size(), 1);
    QCOMPARE(picture->picture.filters.filters.at(0).value(2), 1.3);
    QCOMPARE(picture->picture.cutout.mode, CutoutMode::ConnectedToEdge);
    QCOMPARE(picture->picture.cutout.tolerance, 0.3);

    const Doc::PageObject *code = reopened.object(qrId);
    QVERIFY(code);
    QCOMPARE(code->type, Doc::ObjectType::QrCode);
    QCOMPARE(code->qr.content.type, QrType::Email);
    QCOMPARE(code->qr.ecc, QrEcc::High);
    QCOMPARE(code->qr.quietZone, 2);
    QVERIFY(code->qr.foreground == Ink::Colour::rgb8(20, 40, 60));
    QCOMPARE(code->qr.lockSquare, false);
    QCOMPARE(code->box.size(), QSizeF(120, 80));
    QVERIFY(code->qr.code().isValid());

    // A resize carries the pan with it, or the picture jumps as the handle is
    // dragged.
    Doc::PageObject resized = *reopened.object(pictureId);
    resized.scaleGeometry(2.0, 2.0);
    QCOMPARE(resized.picture.pan, QPointF(-8, 12));

    // And the object type round-trips through its token, which is what makes a
    // QR code openable by a build that has one.
    bool ok = false;
    QCOMPARE(Doc::typeFromToken(Doc::typeToken(Doc::ObjectType::QrCode), &ok),
             Doc::ObjectType::QrCode);
    QVERIFY(ok);
}

// ------------------------------------------------------------ Create with AI

void TestPictures::theAiGeneratorAsksPollinationsForNothingButAPicture()
{
    // One provider, and the free one. The Python app has three and two of them
    // want an API key; JAN-284 settles that this application carries the
    // feature without the provider picker or the key fields.
    QCOMPARE(Ai::providerName(), QStringLiteral("Pollinations"));
    QCOMPARE(Ai::defaultEndpoint(),
             QStringLiteral("https://image.pollinations.ai/prompt/"));
    QCOMPARE(Ai::endpoint(), Ai::defaultEndpoint());
    QCOMPARE(Ai::defaultSize(), QSize(1024, 1024));

    const QUrl url = Ai::imageUrl(QStringLiteral("a calm watercolour of a lighthouse"),
                                  QSize(1024, 1024));
    QCOMPARE(url.scheme(), QStringLiteral("https"));
    QCOMPARE(url.host(), QStringLiteral("image.pollinations.ai"));
    // The prompt is the path, and every character of it is encoded — a
    // description with a slash in it cannot climb out of its segment.
    QCOMPARE(url.path(), QStringLiteral("/prompt/a calm watercolour of a lighthouse"));
    QCOMPARE(Ai::imageUrl(QStringLiteral("a/b"), QSize(8, 8)).path(),
             QStringLiteral("/prompt/a/b"));
    QVERIFY(Ai::imageUrl(QStringLiteral("a/b"), QSize(8, 8))
                .toString(QUrl::FullyEncoded)
                .contains(QStringLiteral("/prompt/a%2Fb")));

    const QUrlQuery query(url);
    QCOMPARE(query.queryItemValue(QStringLiteral("width")), QStringLiteral("1024"));
    QCOMPARE(query.queryItemValue(QStringLiteral("height")), QStringLiteral("1024"));
    QCOMPARE(query.queryItemValue(QStringLiteral("nologo")), QStringLiteral("true"));
    QCOMPARE(query.queryItemValue(QStringLiteral("model")), QStringLiteral("flux"));

    // Nothing in the request is a credential, and there is nowhere for one to
    // come from: no user info, and no query item that could carry a key. This
    // is the whole of the "no accounts, no API keys" line, asserted rather
    // than described.
    QVERIFY(url.userInfo().isEmpty());
    QCOMPARE(query.queryItems().size(), 4);
    for (const auto &item : query.queryItems()) {
        const QString name = item.first.toLower();
        QVERIFY2(!name.contains(QStringLiteral("key"))
                     && !name.contains(QStringLiteral("token"))
                     && !name.contains(QStringLiteral("secret"))
                     && !name.contains(QStringLiteral("auth")),
                 qPrintable(item.first));
    }
}

void TestPictures::withNoNetworkTheAiGeneratorSaysSoInASentence()
{
    // An empty description does not reach the network at all.
    const Ai::Result nothing = Ai::generate(QStringLiteral("   "), QSize(64, 64), 1000);
    QVERIFY(!nothing.ok);
    QVERIFY(nothing.image.isNull());
    QCOMPARE(nothing.error,
             QStringLiteral("Describe the picture you want, then press Generate."));

    // No network, as the code meets it: an address with nothing listening on
    // it. Port 1 on the loopback interface refuses every connection and needs
    // no DNS, so this is the same answer on a machine with the internet and on
    // one without.
    //
    // Windows answers that refusal late: it retries a refused connection
    // before giving up, and at 4 seconds it had not (JAN-1145). So it gets a
    // budget the refusal fits in, and the case still fails if it never comes.
    Ai::setEndpoint(QStringLiteral("http://127.0.0.1:1/"));
#ifdef Q_OS_WIN
    const int budget = 30000;
#else
    const int budget = 4000;
#endif
    const Ai::Result failed =
        Ai::generate(QStringLiteral("a lighthouse at dawn"), QSize(64, 64), budget);
    Ai::setEndpoint(QString());
    QCOMPARE(Ai::endpoint(), Ai::defaultEndpoint());

    QVERIFY(!failed.ok);
    // Not a silent empty frame, and not a stack trace: the sentence, word for
    // word, because the words are the deliverable.
    QCOMPARE(failed.error,
             QStringLiteral("Creating a picture needs the internet, and Pollinations "
                            "could not be reached. Check your connection and try again."));
    QVERIFY(failed.image.isNull());

    // And the other three sentences say what happened and what to do about
    // it, each naming the provider rather than a host or an error code.
    QCOMPARE(Ai::timedOutMessage(120000),
             QStringLiteral("Pollinations did not answer within 120 seconds. It may be "
                            "busy — try again in a moment."));
    QCOMPARE(Ai::refusedMessage(429),
             QStringLiteral("Pollinations would not make that picture (HTTP 429). Try "
                            "again in a moment, or describe the picture differently."));
    QCOMPARE(Ai::notAPictureMessage(),
             QStringLiteral("Pollinations answered with something that is not a picture. "
                            "Try again in a moment."));
}

void TestPictures::theFreeLimitIsAWaitAndNotAFault()
{
    // The refusal a person will actually meet, which is not "no network" and
    // is not the description's fault: the free service serves one picture
    // every 45 seconds per address. This is the body the live endpoint sent on
    // 2026-12-05, kept verbatim so that a change in its shape fails here
    // rather than turning into an unhelpful "HTTP 402" on screen.
    const QByteArray refusal =
        R"({"status":402,"success":false,"error":{"code":"FREE_LIMIT","message":)"
        R"("Free limit reached: 1 image every 45 seconds per IP. Retry after 32s, or )"
        R"(get unlimited images with a Pollinations API key at )"
        R"(https://enter.pollinations.ai/?ref=image","timestamp":)"
        R"("2026-12-05T11:33:58.725Z"}})";
    // It sends no Retry-After header with it, so the seconds have to come out
    // of the sentence.
    QCOMPARE(Ai::retryAfterSeconds(QByteArray(), refusal), 32);
    // A header wins where there is one, which is the ordinary HTTP way of
    // saying it.
    QCOMPARE(Ai::retryAfterSeconds("17", refusal), 17);
    QCOMPARE(Ai::retryAfterSeconds("not a number", refusal), 32);
    // And a refusal that does not say gets 0 rather than a guess.
    QCOMPARE(Ai::retryAfterSeconds(QByteArray(), "{\"error\":{\"code\":\"X\"}}"), 0);
    QCOMPARE(Ai::retryAfterSeconds(QByteArray(), "<html>a proxy's error page</html>"), 0);

    QCOMPARE(Ai::busyMessage(32),
             QStringLiteral("Pollinations makes one free picture at a time, and asks for "
                            "another 32 seconds before the next one. Try again then."));
    QCOMPARE(Ai::busyMessage(0),
             QStringLiteral("Pollinations makes one free picture at a time and is busy "
                            "just now. Give it a minute and try again."));
}

// ------------------------------------------------------------ Magic Eraser

void TestPictures::magicEraserTilesEachPatchOfBrushwork()
{
    namespace In = Pic::Inpaint;
    QImage mask(2000, 1500, QImage::Format_Grayscale8);
    const auto blank = [&] { mask.fill(0); };
    const auto dab = [&](const QRect &r) {
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x)
                mask.scanLine(y)[x] = 200;
    };

    blank();
    QVERIFY(In::tiles(mask).isEmpty());

    // A blemish: one model-sized square, round it, at full resolution.
    dab(QRect(1000, 700, 30, 20));
    QVector<QRect> t = In::tiles(mask);
    QCOMPARE(t.size(), 1);
    QCOMPARE(t[0].size(), QSize(512, 512));
    QVERIFY(t[0].contains(QRect(1000, 700, 30, 20)));
    QVERIFY(mask.rect().contains(t[0]));

    // In a corner the square moves inside the picture rather than off it.
    blank();
    dab(QRect(0, 0, 10, 10));
    t = In::tiles(mask);
    QCOMPARE(t.size(), 1);
    QCOMPARE(t[0], QRect(0, 0, 512, 512));

    // Two blemishes far apart are two squares; two close together are one.
    blank();
    dab(QRect(100, 100, 20, 20));
    dab(QRect(1800, 1300, 20, 20));
    QCOMPARE(In::tiles(mask).size(), 2);
    blank();
    dab(QRect(100, 100, 20, 20));
    dab(QRect(150, 110, 20, 20));
    t = In::tiles(mask);
    QCOMPARE(t.size(), 1);
    QVERIFY(t[0].contains(QRect(100, 100, 70, 30)));

    // Something big gets a square half as big again, so it has surroundings.
    blank();
    dab(QRect(600, 400, 800, 600));
    t = In::tiles(mask);
    QCOMPARE(t.size(), 1);
    QVERIFY2(t[0].width() >= 1200 && t[0].height() >= 1200, qPrintable(QString::number(t[0].width())));
    QVERIFY(t[0].contains(QRect(600, 400, 800, 600)));

    // A picture smaller than the model is used whole.
    QImage small(300, 200, QImage::Format_Grayscale8);
    small.fill(0);
    small.scanLine(100)[150] = 255;
    QCOMPARE(In::tiles(small), QVector<QRect>{QRect(0, 0, 300, 200)});
}

void TestPictures::magicEraserChangesOnlyWhatWasBrushed()
{
    namespace In = Pic::Inpaint;
    // A picture with an alpha channel and a gradient, so a pixel moved or a
    // channel lost would show.
    QImage picture(900, 700, QImage::Format_ARGB32);
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgba(x % 256, y % 256, (x + y) % 256, 100 + (x % 100)));
    QImage mask(picture.size(), QImage::Format_Alpha8);
    mask.fill(0);
    const QRect hole(400, 300, 60, 40);
    for (int y = hole.top(); y <= hole.bottom(); ++y)
        for (int x = hole.left(); x <= hole.right(); ++x)
            mask.scanLine(y)[x] = 255;

    // A stand-in model: every hole it is shown becomes magenta, and it says
    // what it was given.
    int calls = 0;
    int holesSeen = 0;
    const In::Filler magenta = [&](const QImage &image, const QImage &holes, QString *) {
        ++calls;
        if (image.size() != QSize(512, 512) || holes.size() != QSize(512, 512))
            return QImage();
        QImage out = image.convertToFormat(QImage::Format_RGB888);
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 512; ++x)
                if (holes.constScanLine(y)[x] > 127) {
                    ++holesSeen;
                    out.setPixel(x, y, qRgb(255, 0, 255));
                }
        return out;
    };
    QVector<int> heard;
    QString error;
    const QImage out = In::erase(picture, mask, magenta,
                                 [&](int done, int) { heard << done; return true; }, &error);
    QVERIFY2(!out.isNull(), qPrintable(error));
    QCOMPARE(calls, 1);
    QCOMPARE(heard, (QVector<int>{0, 1}));
    QVERIFY2(holesSeen > 60 * 40, "the model's hole is a little bigger than the brushwork");
    QCOMPARE(out.size(), picture.size());
    QCOMPARE(out.format(), picture.format());

    int changedOutside = 0;
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x) {
            const QRgb was = picture.pixel(x, y), now = out.pixel(x, y);
            QCOMPARE(qAlpha(now), qAlpha(was));
            if (hole.contains(x, y))
                QCOMPARE(QColor(now).rgb(), QColor(255, 0, 255).rgb());
            else if (!hole.adjusted(-8, -8, 8, 8).contains(x, y) && now != was)
                ++changedOutside;
        }
    QCOMPARE(changedOutside, 0);

    // Nothing brushed is nothing to do, and a cancel stops before the model.
    QImage none(picture.size(), QImage::Format_Alpha8);
    none.fill(0);
    QVERIFY(In::erase(picture, none, magenta, {}, &error).isNull());
    QVERIFY(!error.isEmpty());
    calls = 0;
    QVERIFY(In::erase(picture, mask, magenta, [](int, int) { return false; }, &error).isNull());
    QCOMPARE(calls, 0);
}

void TestPictures::magicEraserFillsARealHoleWithTheRealModel()
{
    namespace In = Pic::Inpaint;
    QString why;
    if (!In::isSupported(&why))
        QSKIP(qPrintable(QStringLiteral("no ONNX Runtime: ") + why));
    if (!In::isInstalled())
        QSKIP("the LaMa model is not downloaded; point PAGEDESIGNER_INPAINT_MODEL at "
              "lama_fp32.onnx to run this");

    // Brick wall with a yellow ball in front of it. Erase the ball: what comes
    // back where it was is wall — brick-red and mortar — and not yellow.
    QImage wall(800, 600, QImage::Format_RGB32);
    {
        wall.fill(QColor(200, 200, 190));
        QPainter p(&wall);
        for (int row = 0; row * 32 < wall.height(); ++row)
            for (int x = -64; x < wall.width(); x += 64)
                p.fillRect(x + (row % 2) * 32, row * 32, 60, 28, QColor(170, 80, 50));
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(250, 230, 0));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPoint(400, 300), 60, 60);
    }
    QImage mask(wall.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    {
        QPainter p(&mask);
        p.setBrush(Qt::white);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPoint(400, 300), 66, 66);
    }

    In::Engine engine;
    QString error;
    QVERIFY2(engine.load(In::modelPath(), &error), qPrintable(error));
    const QImage out = In::erase(
        wall, mask,
        [&](const QImage &image, const QImage &holes, QString *e) {
            return engine.fill(image, holes, e);
        },
        {}, &error);
    QVERIFY2(!out.isNull(), qPrintable(error));

    int yellow = 0, brick = 0, total = 0;
    for (int y = 250; y < 350; ++y)
        for (int x = 350; x < 450; ++x) {
            const QColor c(out.pixel(x, y));
            ++total;
            if (c.red() > 200 && c.green() > 180 && c.blue() < 100)
                ++yellow;
            if (c.red() > 120 && c.green() < 130 && c.blue() < 100)
                ++brick;
        }
    QVERIFY2(yellow < total / 100, qPrintable(QStringLiteral("%1 of %2 still yellow").arg(yellow).arg(total)));
    QVERIFY2(brick > total / 3, qPrintable(QStringLiteral("only %1 of %2 brick").arg(brick).arg(total)));
    // Outside the brushwork the wall is the wall it was.
    QCOMPARE(out.pixel(20, 20), wall.pixel(20, 20));
    QCOMPARE(out.pixel(780, 580), wall.pixel(780, 580));
    out.save(QDir::temp().filePath(QStringLiteral("pagedesigner-magic-eraser-wall.png")));
}

QTEST_MAIN(TestPictures)
// ------------------------------------------------------------ Magic Expand

void TestPictures::magicExpandTilesRunAlongEachNewStrip()
{
    namespace In = Pic::Inpaint;
    // A 1600 × 1000 photograph grown 400 on the right: squares twice as deep
    // as the strip, flush with the new edge, down its whole height.
    QVector<In::ExpandTile> t = In::expandTiles(QSize(2000, 1000), QMargins(0, 0, 400, 0));
    QCOMPARE(t.size(), 2);
    for (const In::ExpandTile &k : t) {
        QCOMPARE(k.square.width(), 800);
        QCOMPARE(k.square.right(), 1999);
        QVERIFY(QRect(0, 0, 2000, 1000).contains(k.square));
        QVERIFY(k.square.contains(k.keep));
    }
    QCOMPARE(t[0].square.top(), 0);
    QCOMPARE(t[1].square.bottom(), 999);
    // They overlap, and the first keeps only up to the middle of it, so the
    // second redoes the part next to the first one's far corner.
    QVERIFY(t[1].square.top() < t[0].square.bottom());
    QVERIFY(t[0].keep.bottom() < t[0].square.bottom());
    QCOMPARE(t[0].keep.bottom() + 1, t[1].keep.top());
    QCOMPARE(t[1].keep.bottom(), 999);

    // A shallow strip still gets the model's own 512, and every pixel of it
    // is kept by some square.
    t = In::expandTiles(QSize(1600, 1100), QMargins(0, 100, 0, 0));
    QVERIFY(t.size() >= 3);
    QImage covered(1600, 100, QImage::Format_Grayscale8);
    covered.fill(0);
    for (const In::ExpandTile &k : t) {
        QCOMPARE(k.square.height(), 512);
        QCOMPARE(k.square.top(), 0);
        for (int y = k.keep.top(); y < 100; ++y)
            for (int x = k.keep.left(); x <= k.keep.right(); ++x)
                covered.scanLine(y)[x] = 255;
    }
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 1600; ++x)
            QCOMPARE(int(covered.constScanLine(y)[x]), 255);

    // Both sides at once is a run along each; a picture smaller than the
    // model is used whole.
    QCOMPARE(In::expandTiles(QSize(400, 300), QMargins(50, 0, 50, 0)).size(), 2);
    QCOMPARE(In::expandTiles(QSize(400, 300), QMargins(50, 0, 50, 0))[0].square,
             QRect(0, 0, 400, 300));
    QVERIFY(In::expandTiles(QSize(400, 300), QMargins()).isEmpty());
}

void TestPictures::magicExpandWorksOutTheMarginsForAShape()
{
    namespace In = Pic::Inpaint;
    // 3:2 to square grows top and bottom, half each; to 16:9 grows the sides.
    QCOMPARE(In::marginsForShape(QSize(1500, 1000), 1.0), QMargins(0, 250, 0, 250));
    QCOMPARE(In::marginsForShape(QSize(1500, 1000), 16.0 / 9), QMargins(139, 0, 139, 0));
    // Against one side, all the growth goes to the other.
    QCOMPARE(In::marginsForShape(QSize(1500, 1000), 1.0, Qt::AlignTop),
             QMargins(0, 0, 0, 500));
    QCOMPARE(In::marginsForShape(QSize(1000, 1000), 2.0, Qt::AlignRight),
             QMargins(1000, 0, 0, 0));
    // Already that shape is nothing to do.
    QVERIFY(In::marginsForShape(QSize(1600, 900), 16.0 / 9).isNull());
}

void TestPictures::magicExpandAddsOnlyTheStripAndLeavesThePicture()
{
    namespace In = Pic::Inpaint;
    QImage picture(700, 500, QImage::Format_ARGB32);
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgba(x % 256, y % 256, (x + y) % 256, 255));
    picture.setDotsPerMeterX(5906);
    picture.setDotsPerMeterY(5906);

    // A stand-in model that paints every hole it is shown magenta, and checks
    // it is never shown a picture with no hole in it.
    int calls = 0;
    bool emptyHole = false;
    const In::Filler magenta = [&](const QImage &image, const QImage &holes, QString *) {
        ++calls;
        if (image.size() != QSize(512, 512) || holes.size() != QSize(512, 512))
            return QImage();
        QImage out = image.convertToFormat(QImage::Format_RGB888);
        int seen = 0;
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 512; ++x)
                if (holes.constScanLine(y)[x] > 127) {
                    ++seen;
                    out.setPixel(x, y, qRgb(255, 0, 255));
                }
        emptyHole = emptyHole || seen == 0;
        return out;
    };
    const QMargins added(100, 0, 60, 120);
    QString error;
    QVector<int> heard;
    const QImage out = In::expand(picture, added, magenta,
                                  [&](int done, int) { heard << done; return true; }, &error);
    QVERIFY2(!out.isNull(), qPrintable(error));
    QVERIFY(calls >= 3);
    QVERIFY(!emptyHole);
    QVERIFY(heard.size() > calls);
    QCOMPARE(heard.last(), heard.size() - 1);
    QCOMPARE(out.size(), QSize(860, 620));
    QCOMPARE(out.format(), picture.format());
    QCOMPARE(out.dotsPerMeterX(), 5906);

    const QRect old(100, 0, 700, 500);
    for (int y = 0; y < out.height(); ++y)
        for (int x = 0; x < out.width(); ++x) {
            if (old.contains(x, y))
                QCOMPARE(out.pixel(x, y), picture.pixel(x - 100, y));
            else
                QCOMPARE(QColor(out.pixel(x, y)).rgb(), QColor(255, 0, 255).rgb());
        }

    // Nothing to add is nothing to do, and a cancel stops before the model.
    QVERIFY(In::expand(picture, QMargins(), magenta, {}, &error).isNull());
    QVERIFY(!error.isEmpty());
    calls = 0;
    QVERIFY(In::expand(picture, added, magenta, [](int, int) { return false; }, &error).isNull());
    QCOMPARE(calls, 0);
}

void TestPictures::magicExpandCarriesASkyOnWithTheRealModel()
{
    namespace In = Pic::Inpaint;
    QString why;
    if (!In::isSupported(&why))
        QSKIP(qPrintable(QStringLiteral("no ONNX Runtime: ") + why));
    if (!In::isInstalled())
        QSKIP("the LaMa model is not downloaded; point PAGEDESIGNER_INPAINT_MODEL at "
              "lama_fp32.onnx to run this");

    // A blue sky over green grass. Grown a quarter to the right, the new
    // strip is sky where the sky was and grass where the grass was.
    QImage field(800, 600, QImage::Format_RGB32);
    {
        QPainter p(&field);
        QLinearGradient sky(0, 0, 0, 360);
        sky.setColorAt(0, QColor(40, 90, 190));
        sky.setColorAt(1, QColor(140, 180, 230));
        p.fillRect(0, 0, 800, 360, sky);
        p.fillRect(0, 360, 800, 240, QColor(90, 150, 60));
        for (int i = 0; i < 400; ++i)
            p.fillRect((i * 97) % 800, 360 + (i * 53) % 240, 3, 2, QColor(70, 120, 40));
    }
    In::Engine engine;
    QString error;
    QVERIFY2(engine.load(In::modelPath(), &error), qPrintable(error));
    const QImage out = In::expand(
        field, QMargins(0, 0, 200, 0),
        [&](const QImage &image, const QImage &holes, QString *e) {
            return engine.fill(image, holes, e);
        },
        {}, &error);
    QVERIFY2(!out.isNull(), qPrintable(error));
    QCOMPARE(out.size(), QSize(1000, 600));

    int sky = 0, grass = 0, sTotal = 0, gTotal = 0;
    for (int x = 820; x < 1000; x += 2) {
        for (int y = 20; y < 320; y += 3) {
            const QColor c(out.pixel(x, y));
            ++sTotal;
            if (c.blue() > c.green() && c.blue() > c.red() + 40)
                ++sky;
        }
        for (int y = 400; y < 590; y += 3) {
            const QColor c(out.pixel(x, y));
            ++gTotal;
            if (c.green() > c.red() && c.green() > c.blue())
                ++grass;
        }
    }
    QVERIFY2(sky > sTotal * 9 / 10, qPrintable(QStringLiteral("%1 of %2 sky").arg(sky).arg(sTotal)));
    QVERIFY2(grass > gTotal * 9 / 10,
             qPrintable(QStringLiteral("%1 of %2 grass").arg(grass).arg(gTotal)));
    for (int y = 0; y < 600; y += 7)
        for (int x = 0; x < 800; x += 7)
            QCOMPARE(out.pixel(x, y), field.pixel(x, y));
    out.save(QDir::temp().filePath(QStringLiteral("pagedesigner-magic-expand-field.png")));
}

// ------------------------------------------------------------------ Upscale

void TestPictures::upscaleTilesCoverThePictureOnceWithAMarginRound()
{
    namespace Up = Pic::Upscale;
    const QSize size(600, 300);
    const QVector<Up::Tile> tiles = Up::tiles(size, 256, 16);
    QCOMPARE(tiles.size(), 3 * 2);
    // Every pixel is kept from exactly one square, and each square is its
    // kept part with up to 16 pixels more round it, inside the picture.
    QImage count(size, QImage::Format_Grayscale8);
    count.fill(0);
    const QRect bounds(QPoint(0, 0), size);
    for (const Up::Tile &t : tiles) {
        QVERIFY(bounds.contains(t.square));
        QVERIFY(t.square.contains(t.keep));
        QCOMPARE(t.square, t.keep.adjusted(-16, -16, 16, 16) & bounds);
        for (int y = t.keep.top(); y <= t.keep.bottom(); ++y)
            for (int x = t.keep.left(); x <= t.keep.right(); ++x)
                ++count.scanLine(y)[x];
    }
    for (int y = 0; y < size.height(); ++y)
        for (int x = 0; x < size.width(); ++x)
            QCOMPARE(int(count.constScanLine(y)[x]), 1);
    QVERIFY(Up::tiles(QSize()).isEmpty());
    QCOMPARE(Up::tiles(QSize(100, 40)).size(), 1);
}

void TestPictures::upscaleKeepsEverySquareAndHalvesForTwo()
{
    namespace Up = Pic::Upscale;
    // A picture of distinct colours, with alpha, at 150 dpi.
    QImage picture(530, 290, QImage::Format_ARGB32);
    for (int y = 0; y < picture.height(); ++y)
        for (int x = 0; x < picture.width(); ++x)
            picture.setPixel(x, y, qRgba((x * 7) % 256, (y * 11) % 256, (x + y) % 256,
                                         x < 265 ? 255 : 128));
    picture.setDotsPerMeterX(5906);
    picture.setDotsPerMeterY(5906);

    // A stand-in model: each pixel four times over. Upscale through it must
    // be exactly that, square edges and all.
    int calls = 0;
    QSize biggest;
    const Up::Enlarger nearest = [&](const QImage &image, QString *) {
        ++calls;
        biggest = biggest.expandedTo(image.size());
        return image.scaled(image.size() * 4, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    };
    QString error;
    QVector<int> heard;
    const QImage four = Up::upscale(picture, 4, nearest,
                                    [&](int done, int) { heard << done; return true; }, &error);
    QVERIFY2(!four.isNull(), qPrintable(error));
    QCOMPARE(four.size(), QSize(2120, 1160));
    QCOMPARE(calls, 3 * 2);
    QVERIFY2(biggest.width() <= 256 + 32 && biggest.height() <= 256 + 32,
             "the model only ever sees one square and its margin");
    QCOMPARE(heard.size(), calls + 1);
    QCOMPARE(heard.last(), calls);
    QCOMPARE(four.dotsPerMeterX(), 4 * 5906);
    QCOMPARE(four.dotsPerMeterY(), 4 * 5906);
    for (int y = 0; y < four.height(); y += 3)
        for (int x = 0; x < four.width(); x += 3) {
            const QRgb was = picture.pixel(x / 4, y / 4), is = four.pixel(x, y);
            QCOMPARE(qRed(is), qRed(was));
            QCOMPARE(qGreen(is), qGreen(was));
            QCOMPARE(qBlue(is), qBlue(was));
            // Alpha is scaled smoothly, not by the model: solid stays solid
            // and half stays half away from where the two meet.
            if (x < 1040)
                QCOMPARE(qAlpha(is), 255);
            else if (x > 1080)
                QCOMPARE(qAlpha(is), 128);
        }

    // ×2 is ×4 with each 2 × 2 averaged, which for this stand-in is each
    // pixel twice over.
    const QImage two = Up::upscale(picture, 2, nearest, {}, &error);
    QVERIFY2(!two.isNull(), qPrintable(error));
    QCOMPARE(two.size(), QSize(1060, 580));
    QCOMPARE(two.dotsPerMeterX(), 2 * 5906);
    for (int y = 0; y < two.height(); y += 3)
        for (int x = 0; x < two.width(); x += 3)
            QCOMPARE(two.pixel(x, y) & 0xffffff, picture.pixel(x / 2, y / 2) & 0xffffff);

    // Only 2 and 4; not past the size limit; a cancel stops before the
    // model; a model that fails says so.
    QVERIFY(Up::upscale(picture, 3, nearest, {}, &error).isNull());
    QVERIFY(!error.isEmpty());
    QImage huge(4100, 4000, QImage::Format_RGB32);
    calls = 0;
    QVERIFY(Up::upscale(huge, 2, nearest, {}, &error).isNull());
    QVERIFY2(error.contains(QStringLiteral("megapixels")), qPrintable(error));
    QCOMPARE(calls, 0);
    QVERIFY(Up::upscale(picture, 4, nearest, [](int, int) { return false; }, &error).isNull());
    QCOMPARE(calls, 0);
    QCOMPARE(error, QStringLiteral("Cancelled."));
    const Up::Enlarger broken = [](const QImage &, QString *why) {
        *why = QStringLiteral("broken on purpose");
        return QImage();
    };
    QVERIFY(Up::upscale(picture, 4, broken, {}, &error).isNull());
    QCOMPARE(error, QStringLiteral("broken on purpose"));
}

void TestPictures::upscaleSharpensWithTheRealModelAndShowsNoSeams()
{
    namespace Up = Pic::Upscale;
    QString why;
    if (!Pic::Inpaint::isSupported(&why))
        QSKIP(qPrintable(QStringLiteral("no ONNX Runtime: ") + why));
    if (!Up::isInstalled())
        QSKIP("the Real-ESRGAN model is not downloaded; point PAGEDESIGNER_UPSCALE_MODEL at "
              "realesr-general-x4v3.onnx to run this");

    // Hard black-on-white edges, made soft by shrinking to a quarter. Brought
    // back up by the model they are closer to the sharp original than a
    // smooth enlargement of the same small picture is.
    QImage sharp(640, 640, QImage::Format_RGB32);
    sharp.fill(Qt::white);
    {
        QPainter p(&sharp);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 6));
        for (int i = 0; i < 9; ++i) {
            p.drawLine(40 + i * 64, 40, 40 + i * 64, 600);
            p.drawEllipse(QPointF(320, 320), 30.0 + i * 30, 30.0 + i * 30);
        }
    }
    const QImage small =
        sharp.scaled(160, 160, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    Up::Engine engine;
    QString error;
    QVERIFY2(engine.load(Up::modelPath(), &error), qPrintable(error));
    const Up::Enlarger model = [&](const QImage &image, QString *e) {
        return engine.enlarge(image, e);
    };
    const QImage up = Up::upscale(small, 4, model, {}, &error);
    QVERIFY2(!up.isNull(), qPrintable(error));
    QCOMPARE(up.size(), sharp.size());
    const QImage smooth =
        small.scaled(sharp.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const auto distance = [&](const QImage &a) {
        double sum = 0;
        for (int y = 0; y < sharp.height(); ++y)
            for (int x = 0; x < sharp.width(); ++x)
                sum += std::abs(qGray(a.pixel(x, y)) - qGray(sharp.pixel(x, y)));
        return sum / (sharp.width() * sharp.height());
    };
    const double byModel = distance(up), bySmoothing = distance(smooth);
    QVERIFY2(byModel < bySmoothing * 0.8,
             qPrintable(QStringLiteral("model %1, smooth %2").arg(byModel).arg(bySmoothing)));

    // In squares, against the whole picture in one pass: no seam.
    const QImage tile = sharp.scaled(300, 300, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_RGB888);
    const QImage squares = Up::upscale(tile, 4, model, {}, &error).convertToFormat(QImage::Format_RGB888);
    const QImage whole = engine.enlarge(tile, &error);
    QVERIFY2(!whole.isNull(), qPrintable(error));
    int most = 0;
    for (int y = 0; y < whole.height(); ++y) {
        const uchar *a = squares.constScanLine(y), *b = whole.constScanLine(y);
        for (int x = 0; x < 3 * whole.width(); ++x)
            most = std::max(most, std::abs(a[x] - b[x]));
    }
    QVERIFY2(most <= 4, qPrintable(QStringLiteral("squares differ by up to %1").arg(most)));
    up.save(QDir::temp().filePath(QStringLiteral("pagedesigner-upscale-lines.png")));
}

// --------------------------------------------------------------- Magic Grab

void TestPictures::grabCodesThePromptAsSamTakesIt()
{
    namespace Seg = Pic::Segment;
    std::vector<float> coords, labels;
    Seg::Prompt one;
    one.add << QPointF(100, 50);
    Seg::encodePrompt(one, 0.5, &coords, &labels);
    // The point at the encoder's scale, then SAM's "no box" padding point.
    QCOMPARE(coords, (std::vector<float>{50, 25, 0, 0}));
    QCOMPARE(labels, (std::vector<float>{1, -1}));

    Seg::Prompt boxed;
    boxed.add << QPointF(10, 10);
    boxed.remove << QPointF(20, 30);
    boxed.box = QRectF(QPointF(400, 300), QPointF(200, 100));  // dragged up and left
    Seg::encodePrompt(boxed, 2, &coords, &labels);
    QCOMPARE(coords, (std::vector<float>{20, 20, 40, 60, 400, 200, 800, 600}));
    QCOMPARE(labels, (std::vector<float>{1, 0, 2, 3}));
    QVERIFY(Seg::Prompt().isEmpty());
    QVERIFY(!boxed.isEmpty());
}

void TestPictures::grabOffersTheWholeObjectSmallestFirst()
{
    namespace Seg = Pic::Segment;
    const auto answer = [](qint64 area, float score) {
        Seg::Candidate c;
        c.area = area;
        c.score = score;
        return c;
    };
    // SAM's order: 0 its single best guess, 1 a part, 2 a bigger part, 3 the
    // whole thing.
    const QVector<Seg::Candidate> answers = {answer(500, 0.9f), answer(100, 0.99f),
                                             answer(300, 0.8f), answer(900, 0.95f)};
    Seg::Prompt click;
    click.add << QPointF(1, 1);
    int start = -1;
    // One click: the three readings of it, smallest first, starting on the
    // whole object, which the model is nearly as sure of as the part.
    QCOMPARE(Seg::offered(answers, click, &start), (QVector<int>{1, 2, 3}));
    QCOMPARE(start, 2);

    // More said than one click: the single guess is in the running too.
    Seg::Prompt more = click;
    more.add << QPointF(2, 2);
    QCOMPARE(Seg::offered(answers, more, &start), (QVector<int>{1, 2, 0, 3}));
    QCOMPARE(start, 3);

    // When the model doubts the whole, it starts on the biggest it is nearly
    // as sure of as its best.
    QVector<Seg::Candidate> doubtful = answers;
    doubtful[3].score = 0.5f;
    QCOMPARE(Seg::offered(doubtful, click, &start), (QVector<int>{1, 2, 3}));
    QCOMPARE(start, 0);

    // An empty answer is not offered.
    QVector<Seg::Candidate> empty = answers;
    empty[2].area = 0;
    QCOMPARE(Seg::offered(empty, click, &start), (QVector<int>{1, 3}));
    QCOMPARE(start, 1);
}

void TestPictures::grabDropsSpecksAndLiftsOutExactly()
{
    namespace Seg = Pic::Segment;
    // An object, a speck well away from it, and a second patch half its size
    // (two hands are both the person).
    QImage mask(200, 100, QImage::Format_Grayscale8);
    mask.fill(0);
    {
        QPainter p(&mask);
        p.fillRect(QRect(10, 10, 60, 60), Qt::white);
        p.fillRect(QRect(100, 10, 40, 40), Qt::white);
        p.fillRect(QRect(180, 80, 3, 3), Qt::white);
    }
    const QImage clean = Seg::withoutSpecks(mask);
    QCOMPARE(clean.pixelColor(30, 30).red(), 255);
    QCOMPARE(clean.pixelColor(120, 30).red(), 255);
    QCOMPARE(clean.pixelColor(181, 81).red(), 0);

    // Enlarged four times, the edge stays a pixel or so wide rather than
    // four.
    QImage soft(100, 100, QImage::Format_Grayscale8);
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x)
            soft.scanLine(y)[x] = uchar(std::clamp((x - 50) * 128 + 128, 0, 255));
    const QImage big = Seg::toPicture(soft, QSize(400, 400));
    QCOMPARE(big.size(), QSize(400, 400));
    int between = 0;
    for (int x = 0; x < 400; ++x) {
        const int v = big.constScanLine(200)[x];
        between += v > 8 && v < 247;
    }
    QVERIFY2(between <= 3, qPrintable(QStringLiteral("%1 soft pixels").arg(between)));
    QCOMPARE(int(big.constScanLine(200)[100]), 0);
    QCOMPARE(int(big.constScanLine(200)[300]), 255);

    // Lifted out: the picture's own pixels inside, transparent outside, the
    // picture's size.
    QImage picture(200, 100, QImage::Format_RGB32);
    picture.fill(QColor(10, 120, 200));
    const QImage piece = Seg::liftOut(picture, clean);
    QCOMPARE(piece.size(), picture.size());
    QCOMPARE(piece.format(), QImage::Format_ARGB32);
    QCOMPARE(piece.pixel(30, 30), qRgba(10, 120, 200, 255));
    QCOMPARE(qAlpha(piece.pixel(90, 30)), 0);
    QVERIFY(Seg::liftOut(picture, QImage(10, 10, QImage::Format_Grayscale8)).isNull());

    // The hole is the object grown by a few pixels, so its soft edge and halo
    // go too, and nothing far from it.
    const QImage gap = Seg::hole(clean);
    QCOMPARE(gap.pixelColor(30, 30).red(), 255);
    QCOMPARE(gap.pixelColor(8, 30).red(), 255);
    QCOMPARE(gap.pixelColor(85, 30).red(), 0);
}

void TestPictures::grabCutoutKeepsTheOutlineAndTheBrushesAdjustIt()
{
    QImage picture(120, 80, QImage::Format_RGB32);
    picture.fill(QColor(200, 30, 30));
    QImage outline(120, 80, QImage::Format_Grayscale8);
    outline.fill(0);
    QPainter(&outline).fillRect(QRect(20, 20, 40, 40), Qt::white);

    Pic::Cutout cut;
    cut.mode = Pic::CutoutMode::Object;
    cut.keep.emptyIsEverywhere = false;
    cut.discard.emptyIsEverywhere = false;
    cut.keep.setCoverage(outline);
    QImage alpha = cut.alpha(picture);
    QCOMPARE(alpha.pixelColor(40, 40).red(), 255);
    QCOMPARE(alpha.pixelColor(90, 40).red(), 0);

    // Drawn at another size, the outline is scaled with the picture.
    const QImage half = cut.alpha(picture.scaled(60, 40));
    QCOMPARE(half.pixelColor(20, 20).red(), 255);
    QCOMPARE(half.pixelColor(45, 20).red(), 0);

    // The keep brush adds to the object, the discard brush takes away.
    Pic::Stroke add;
    add.points << QPointF(90.0 / 120, 40.0 / 80);
    add.radius = 0.04;
    add.hardness = 1;
    cut.keep.strokes << add;
    Pic::Stroke away = add;
    away.points = {QPointF(40.0 / 120, 40.0 / 80)};
    cut.discard.strokes << away;
    alpha = cut.alpha(picture);
    QCOMPARE(alpha.pixelColor(90, 40).red(), 255);
    QCOMPARE(alpha.pixelColor(40, 40).red(), 0);
    QCOMPARE(alpha.pixelColor(25, 25).red(), 255);

    // Saved and read back, it is the same cutout.
    const Pic::Cutout back = Pic::Cutout::fromJson(cut.toJson());
    QCOMPARE(back.mode, Pic::CutoutMode::Object);
    QCOMPARE(back.fingerprint(), cut.fingerprint());
    QCOMPARE(back.alpha(picture), alpha);
    QCOMPARE(Pic::cutoutModeToken(Pic::CutoutMode::Object), QStringLiteral("object"));
}

void TestPictures::grabFindsAShapeWithTheRealModel()
{
    namespace Seg = Pic::Segment;
    QString why;
    if (!Pic::Inpaint::isSupported(&why))
        QSKIP(qPrintable(QStringLiteral("no ONNX Runtime: ") + why));
    if (!Seg::isInstalled())
        QSKIP("MobileSAM is not downloaded; point PAGEDESIGNER_SEGMENT_MODEL at a folder "
              "holding mobile_sam_image_encoder.onnx and sam_mask_decoder_multi.onnx to run "
              "this");

    // A red disc and a blue square on a grey ground, not square overall, so
    // the scaling to and from the encoder's 1024 pixels is exercised.
    QImage picture(1200, 700, QImage::Format_RGB32);
    picture.fill(QColor(170, 170, 165));
    const QRect square(800, 200, 260, 260);
    {
        QPainter p(&picture);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(210, 40, 40));
        p.drawEllipse(QPointF(350, 350), 180, 180);
        p.fillRect(square, QColor(40, 70, 200));
    }
    const auto overlap = [&](const QImage &mask, const std::function<bool(int, int)> &truth) {
        qint64 both = 0, either = 0;
        for (int y = 0; y < mask.height(); ++y)
            for (int x = 0; x < mask.width(); ++x) {
                const bool a = mask.constScanLine(y)[x] >= 128, b = truth(x, y);
                both += a && b;
                either += a || b;
            }
        return double(both) / std::max<qint64>(1, either);
    };

    Seg::Engine engine;
    QString error;
    QVERIFY2(engine.load(Seg::encoderPath(), Seg::decoderPath(), &error), qPrintable(error));
    QVERIFY2(engine.see(picture, &error), qPrintable(error));
    QVERIFY(engine.hasSeen());

    Seg::Prompt click;
    click.add << QPointF(350, 350);
    QVector<Seg::Candidate> answers = engine.answers(click, &error);
    QCOMPARE(answers.size(), 4);
    int start = -1;
    QVector<int> offered = Seg::offered(answers, click, &start);
    QVERIFY(start >= 0);
    QImage mask = Seg::toPicture(Seg::withoutSpecks(answers.at(offered.at(start)).mask),
                                 picture.size());
    const double disc = overlap(mask, [](int x, int y) {
        return std::hypot(x - 350.0, y - 350.0) <= 180;
    });
    QVERIFY2(disc > 0.9, qPrintable(QStringLiteral("disc overlap %1").arg(disc)));

    Seg::Prompt boxed;
    boxed.box = QRectF(square.adjusted(-20, -20, 20, 20));
    answers = engine.answers(boxed, &error);
    offered = Seg::offered(answers, boxed, &start);
    QVERIFY(start >= 0);
    mask = Seg::toPicture(Seg::withoutSpecks(answers.at(offered.at(start)).mask), picture.size());
    const double box = overlap(mask, [&](int x, int y) { return square.contains(x, y); });
    QVERIFY2(box > 0.9, qPrintable(QStringLiteral("square overlap %1").arg(box)));
}

#include "tst_pictures.moc"

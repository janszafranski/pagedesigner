#include "pic/Cutout.h"
#include "pic/ImageStore.h"
#include "pic/Mask.h"
#include "pic/PhotoFilter.h"
#include "pic/Picture.h"
#include "pic/PictureLibrary.h"
#include "pic/QrCode.h"

#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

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

private Q_SLOTS:
    void initTestCase();

    // --- the formats parity G names ---
    void everyNamedFormatIsInTheTable();
    void theFileFilterOnlyOffersWhatCanBeRead();
    void aMissingFormatSaysHowToGetIt();

    // --- reading ---
    void aPictureReadsAtItsOwnSizeAndResolution();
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
    void effectiveResolutionFollowsThePlacedSize();

    // --- filters and masks ---
    void aFilterWithEveryParameterAtItsInitialValueIsAnIdentity();
    void brightnessAndContrastMoveThePixels();
    void greyscaleIsNotAnIdentityDespiteHavingNoParameters();
    void theStackAppliesInOrder();
    void aBrushedFilterOnlyTouchesWhatWasBrushed();
    void theFingerprintChangesWhenThePictureWould();
    void aFilterStackSurvivesJson();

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
};

void TestPictures::initTestCase()
{
    // QSettings is used by the filter favourites, and a test must not write
    // into the person's own settings.
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-tests"));
    QCoreApplication::setApplicationName(QStringLiteral("pagedesigner-tests"));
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
    QCOMPARE(named, owed);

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
    QVERIFY(!formatFor(QStringLiteral("wdp"))); // JAN-115's, deliberately not here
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
        QVERIFY2(filter.isIdentity(), qPrintable(definition.label));
        QCOMPARE(filter.values.size(), definition.parameters.size());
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

QTEST_MAIN(TestPictures)
#include "tst_pictures.moc"

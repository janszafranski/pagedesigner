#include "TestEnvironment.h"

#include "colour/Cms.h"
#include "colour/Colour.h"
#include "colour/Fill.h"
#include "colour/Palette.h"
#include "colour/Pipeline.h"
#include "colour/Scheme.h"
#include "doc/Effects.h"
#include "doc/ObjectStyle.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"
#include "pic/ImageStore.h"
#include "pic/Texture.h"
#include "ui/Dialogs.h"
#include "ui/Filters.h"
#include "ui/Paint.h"
#include "ui/Render.h"

#include <QColorSpace>
#include <QSet>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

using Ink::Colour;
using Ink::Space;

/** The colour pipeline (parity H).
 *
 *  The design requirement this phase was set is a pipeline that carries CMYK
 *  and spot values losslessly from entry to separation, with RGB as a
 *  display-time projection only. These tests are that requirement written
 *  down: a colour authored in ink separates to the ink that was authored, a
 *  spot colour keeps its plate through a save and an open, and nothing
 *  anywhere converts to RGB and back.
 */
class TestColour : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void theDefaultInkSeparatesOntoBlackAlone();
    // --- the value ---
    void aColourKnowsWhatSpaceItIsIn();
    void everySpaceRoundTripsThroughJson_data();
    void everySpaceRoundTripsThroughJson();
    void channelsSurviveTheExactValuesTyped();
    void legacyColoursStillRead();
    void tintingStaysInItsOwnSpace();
    void equalColoursHashAlike();

    // --- the palette ---
    void thePaletteCollectsUsedColoursOnce();
    void aSwatchBecomesASpotInkAndKeepsItsColour();
    void replacingAColourInThePaletteLeavesTheRestAlone();
    void theStandardPalettesAreInTheirOwnSpaces();

    // --- schemes ---
    void aSchemeIsFiveSlotsAndChangingItRepaints();
    void thePresetSchemesAreCmykAndDistinct();

    // --- separation ---
    void cmykSeparatesToTheNumbersThatWereTyped();
    void greyscaleSeparatesOntoBlackAlone();
    void registrationSeparatesOntoEveryPlate();
    void aSpotInkGetsItsOwnPlate();
    void aSpotTintIsLessInkNotALighterInk();
    void aSpotWithNoDefinitionStillSeparates();
    void spotsConvertToProcessOnlyWhenAsked();
    void theJobKnowsWhichPlatesItNeeds();

    // --- display, and that it is only a projection ---
    void displayIsRgbAndNothingUpstreamOfItIs();
    void aSchemeSlotIsResolvedAtDisplayTimeNotAtApplyTime();

    // --- colour management ---
    void managementIsOffUntilItIsAskedFor();
    void aProfileLoadsFromDiskAndIsUsed();
    void imagesAreConvertedToTheWorkingSpaceOrDeliberatelyNot();

    // --- fills, lines, transparency, effects and styles ---
    void aFillKnowsItsTypeItsStopsAndItsPath();
    void aGradientOfOneInkStaysThatInk();
    void everyAppearanceRoundTripsThroughTheFile();
    void aVersionTwoFileReadsAsRgbAndIsNotInvented();
    void theLineStylesAndEndingsAreAllNamed();
    void theTextureLibraryIsGeneratedAndRepeatable();

    // --- the publication's colour operations ---
    void replaceColourReachesEverything();
    void aSchemeRepaintsThePublicationWithoutTouchingTheObjects();
    void aFromScratchPublicationCanBeGivenASchemeByUse();
    void thePaletteCollectsWhatThePublicationUses();
    void anObjectStyleIsAppliedByNameAndRedefiningItRepaints();
    void theJobsPlatesComeOutOfTheDocument();

    // --- the renderer ---
    void aSolidFillPaintsItsOwnColour();
    void aFillShowsUnderAPictureAndInAnEmptyFrame();
    void aGradientFillPaintsAGradient();
    void aBitmapFillPaintsItsBitmap();
    void aGradientTransparencyFadesTheObject();
    void aDropShadowIsDrawnOutsideTheObject();
    void anOutlineAndAGlowGrowTheObject();
    void everyTextEffectSurvivesASaveAndReopen();
    void theTextEffectsDrawWhatTheySay();
    void theThreeDSurfaceIsLitRatherThanFlat();
    void aPhotoBorderIsDrawnRoundTheObject();
    void aLineEndingIsDrawnAtTheEndOfTheLine();

    void instantThreeDWorksOnArtisticTextToo();
    void aBorderFromTheUsersOwnPictureKeepsItsColours();
    void thePicturePickersAskTheFormatTable();

    // --- what the phase was set ---
    void aCmykDocumentWithTwoSpotsSeparatesWithNoDrift();
};

namespace {

/** A publication with one page and nothing on it. */
Doc::Publication *blank()
{
    return Doc::Publication::createDefault();
}

/** @a publication's page 0, drawn into an image at @a scale, with the page's
 *  own origin at the image's. White paper, so a test can ask what colour a
 *  point came out. */
QImage render(const Doc::Publication *publication, const QSize &size, double scale = 1.0,
              const QPointF &origin = QPointF())
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    Render::Options options;
    options.scale = scale;
    options.origin = origin;
    options.frameEdges = false;
    options.flowIndicators = false;
    Render::paintPage(p, publication, 0, options);
    p.end();
    return image;
}

/** One object, drawn on its own at @a scale with @a margin points of paper
 *  round it — so an effect that reaches outside the object is visible. */
QImage renderObject(const Doc::Publication *publication, const QString &id, double scale = 1.0,
                    double margin = 0)
{
    const Doc::PageObject *o = publication->object(id);
    if (!o)
        return QImage();
    const QRectF box = o->box.normalized().adjusted(-margin, -margin, margin, margin);
    QImage image((box.size() * scale).toSize(), QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    Render::Options options;
    options.scale = scale;
    options.origin = -box.topLeft() * scale;
    options.frameEdges = false;
    options.flowIndicators = false;
    Render::paintObject(p, publication, *o, options);
    p.end();
    return image;
}

/** How many pixels of @a image are not paper white. */
int inked(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y) != QColor(Qt::white))
                ++count;
    return count;
}

} // namespace

// ------------------------------------------------------------------- value

void TestColour::aColourKnowsWhatSpaceItIsIn()
{
    const Colour ink = Colour::cmykPercent(60, 0, 30, 10);
    QCOMPARE(ink.space, Space::Cmyk);
    QCOMPARE(ink.cyan(), 0.6);
    QCOMPARE(ink.magenta(), 0.0);
    QCOMPARE(ink.yellow(), 0.3);
    QCOMPARE(ink.black(), 0.1);
    QVERIFY(ink.isProcess());
    QVERIFY(!ink.isNamed());

    const Colour spot = Colour::spotInk(QStringLiteral("Gold"), 40);
    QCOMPARE(spot.space, Space::Spot);
    QCOMPARE(spot.spot, QStringLiteral("Gold"));
    QCOMPARE(spot.tint, 40.0);
    QVERIFY(spot.isNamed());
    QVERIFY(!spot.isProcess());

    QVERIFY(Colour::none().isNone());
    QVERIFY(!Colour::none().isSet());
    // Greyscale reads its one channel as black, not as ch[3].
    QCOMPARE(Colour::grey(0.25).black(), 0.25);
}

void TestColour::everySpaceRoundTripsThroughJson_data()
{
    QTest::addColumn<Colour>("colour");
    QTest::newRow("none") << Colour::none();
    QTest::newRow("rgb") << Colour::rgb(0.2, 0.4, 0.6);
    QTest::newRow("rgb8") << Colour::rgb8(27, 32, 38);
    QTest::newRow("cmyk") << Colour::cmykPercent(60, 25, 0, 8);
    QTest::newRow("hsl") << Colour::hsl(205, 0.7, 0.42);
    QTest::newRow("grey") << Colour::grey(0.6);
    QTest::newRow("spot") << Colour::spotInk(QStringLiteral("Gloss Varnish"));
    QTest::newRow("spot tinted") << Colour::spotInk(QStringLiteral("Gold"), 35);
    QTest::newRow("registration") << Colour::registration();
    QTest::newRow("scheme") << Colour::schemeSlot(3, -20);
    QTest::newRow("alpha") << Colour::cmykPercent(10, 20, 30, 40).withAlpha(0.4);
}

void TestColour::everySpaceRoundTripsThroughJson()
{
    QFETCH(Colour, colour);
    // Through real JSON bytes rather than a QJsonValue handed straight back,
    // because that is what a saved publication is.
    const QJsonDocument document(QJsonObject{{QStringLiteral("c"), colour.toJson()}});
    const QJsonDocument back = QJsonDocument::fromJson(document.toJson());
    const Colour read = Colour::fromJson(back.object().value(QStringLiteral("c")));
    QCOMPARE(read.space, colour.space);
    QVERIFY2(read == colour, qPrintable(QStringLiteral("%1 did not come back as itself")
                                            .arg(Ink::spaceName(colour.space))));
}

void TestColour::channelsSurviveTheExactValuesTyped()
{
    // 60% cyan is 0.6, and it is 0.6 again after a save. A pipeline that went
    // through 8-bit RGB would make it 0.6000000238418579 at best and 0.6
    // never.
    const Colour ink = Colour::cmykPercent(60, 25, 0, 8);
    const Colour back = Colour::fromJson(ink.toJson());
    QCOMPARE(back.cyan(), 0.6);
    QCOMPARE(back.magenta(), 0.25);
    QCOMPARE(back.yellow(), 0.0);
    QCOMPARE(back.black(), 0.08);

    // And the whole way to the plate.
    const Ink::Separation s = Ink::separate(back, {});
    QCOMPARE(s.plate(QStringLiteral("Cyan")), 0.6);
    QCOMPARE(s.plate(QStringLiteral("Magenta")), 0.25);
    QCOMPARE(s.plate(QStringLiteral("Yellow")), 0.0);
    QCOMPARE(s.plate(QStringLiteral("Black")), 0.08);
}

void TestColour::legacyColoursStillRead()
{
    // Every colour in a file written before this phase — and in every file the
    // Python PAGEdesigner wrote — is an "#rrggbb" string.
    const Colour read = Colour::fromJson(QJsonValue(QStringLiteral("#1b2026")));
    QCOMPARE(read.space, Space::Rgb);
    QCOMPARE(read.rgbApproximation(), QColor(QStringLiteral("#1b2026")));
    QVERIFY(Colour::fromJson(QJsonValue(QStringLiteral("none"))).isNone());
    QVERIFY(Colour::fromJson(QJsonValue(QStringLiteral(""))).isNone());
    QVERIFY(Colour::fromJson(QJsonValue()).isNone());
    // Rubbish is no colour rather than a crash or a black.
    QVERIFY(Colour::fromJson(QJsonValue(QStringLiteral("rhubarb"))).isNone());
    QVERIFY(Colour::fromJson(QJsonObject{{QStringLiteral("space"),
                                          QStringLiteral("marzipan")}})
                .isNone());
}

void TestColour::tintingStaysInItsOwnSpace()
{
    // A tinted CMYK colour is still CMYK, and lightening it is less ink.
    const Colour ink = Colour::cmykPercent(80, 40, 0, 20).withTint(50);
    const Colour flat = ink.tinted();
    QCOMPARE(flat.space, Space::Cmyk);
    QCOMPARE(flat.cyan(), 0.4);
    QCOMPARE(flat.magenta(), 0.2);
    QCOMPARE(flat.black(), 0.1);
    QCOMPARE(flat.tint, 0.0);

    // Darkening it is black, with the chromatic inks left alone so the hue
    // survives.
    const Colour shaded = Colour::cmykPercent(80, 40, 0, 0).withTint(-50).tinted();
    QCOMPARE(shaded.cyan(), 0.8);
    QCOMPARE(shaded.magenta(), 0.4);
    QCOMPARE(shaded.black(), 0.5);

    // RGB lightens towards white and darkens towards black.
    QCOMPARE(Colour::rgb(0.4, 0.4, 0.4).withTint(100).tinted().red(), 1.0);
    QCOMPARE(Colour::rgb(0.4, 0.4, 0.4).withTint(-100).tinted().red(), 0.0);
    // HSL tints its lightness, and stays HSL.
    const Colour hsl = Colour::hsl(205, 0.7, 0.4).withTint(50).tinted();
    QCOMPARE(hsl.space, Space::Hsl);
    QCOMPARE(hsl.hue(), 205.0);
    QCOMPARE(hsl.lightness(), 0.7);
    // Greyscale is ink too: a tint is less of it.
    QCOMPARE(Colour::grey(0.8).withTint(50).tinted().black(), 0.4);
    // A named colour cannot be flattened and keeps its tint for the pipeline.
    const Colour spot = Colour::spotInk(QStringLiteral("Gold"), 40).tinted();
    QCOMPARE(spot.tint, 40.0);
    QCOMPARE(spot.space, Space::Spot);
}

void TestColour::equalColoursHashAlike()
{
    QHash<Colour, int> seen;
    seen.insert(Colour::cmykPercent(60, 0, 30, 10), 1);
    // The same colour arrived at a different way is the same key.
    seen.insert(Colour::cmyk(0.6, 0.0, 0.3, 0.1), 2);
    QCOMPARE(seen.size(), 1);
    QCOMPARE(seen.value(Colour::cmykPercent(60, 0, 30, 10)), 2);
    // A different tint is a different colour.
    seen.insert(Colour::cmykPercent(60, 0, 30, 10).withTint(20), 3);
    QCOMPARE(seen.size(), 2);
    // So is the same channels in another space.
    QVERIFY(Colour::grey(0.5) != Colour::rgb(0.5, 0.5, 0.5));
    QVERIFY(Colour::spotInk(QStringLiteral("Gold"))
            != Colour::spotInk(QStringLiteral("Silver")));
}

// ----------------------------------------------------------------- palette

void TestColour::thePaletteCollectsUsedColoursOnce()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    QVERIFY(palette.isEditable());
    QVERIFY(palette.collect(Colour::cmykPercent(60, 0, 30, 10)));
    QVERIFY(!palette.collect(Colour::cmykPercent(60, 0, 30, 10)));
    QVERIFY(palette.collect(Colour::cmykPercent(60, 0, 30, 10).withTint(20)));
    QCOMPARE(palette.swatches().size(), 2);
    // Nothing to collect from a named colour: it is already a reference to an
    // entry, and from no colour at all.
    QVERIFY(!palette.collect(Colour::spotInk(QStringLiteral("Gold"))));
    QVERIFY(!palette.collect(Colour::schemeSlot(1)));
    QVERIFY(!palette.collect(Colour::none()));
    QCOMPARE(palette.swatches().size(), 2);

    // Named swatches are found by name, and adding one twice updates it.
    palette.add(Ink::Swatch{QStringLiteral("House Blue"),
                            Colour::cmykPercent(100, 60, 0, 10), true});
    QCOMPARE(palette.swatches().size(), 3);
    palette.add(Ink::Swatch{QStringLiteral("House Blue"),
                            Colour::cmykPercent(90, 55, 0, 5), true});
    QCOMPARE(palette.swatches().size(), 3);
    QCOMPARE(palette.colourOf(QStringLiteral("House Blue")).cyan(), 0.9);
    QVERIFY(palette.remove(QStringLiteral("House Blue")));
    QVERIFY(!palette.remove(QStringLiteral("House Blue")));
}

void TestColour::aSwatchBecomesASpotInkAndKeepsItsColour()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    palette.add(Ink::Swatch{QStringLiteral("House Blue"),
                            Colour::cmykPercent(100, 60, 0, 10), false});
    // X9 p. 96: any colour in the palette can be converted into a spot colour.
    QVERIFY(palette.makeSpot(QStringLiteral("House Blue")));
    const Ink::Spot *ink = palette.ink(QStringLiteral("House Blue"));
    QVERIFY(ink);
    // The colour it had becomes what it falls back to, in the space it was
    // authored in — no conversion on the way.
    QCOMPARE(ink->alternate.space, Space::Cmyk);
    QCOMPARE(ink->alternate.cyan(), 1.0);
    // And the swatch now applies the ink rather than the old colour.
    QCOMPARE(palette.colourOf(QStringLiteral("House Blue")).space, Space::Spot);
    QVERIFY(!palette.makeSpot(QStringLiteral("House Blue")));
    QVERIFY(!palette.makeSpot(QStringLiteral("Nothing Called This")));

    QVERIFY(palette.removeInk(QStringLiteral("House Blue")));
    QVERIFY(!palette.ink(QStringLiteral("House Blue")));
    QCOMPARE(palette.indexOf(QStringLiteral("House Blue")), -1);
}

void TestColour::replacingAColourInThePaletteLeavesTheRestAlone()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    const Colour was = Colour::cmykPercent(0, 100, 100, 0);
    palette.add(Ink::Swatch{QStringLiteral("Red"), was, false});
    palette.add(Ink::Swatch{QStringLiteral("Also Red"), was, false});
    palette.add(Ink::Swatch{QStringLiteral("Blue"), Colour::cmykPercent(100, 60, 0, 0),
                            false});
    QCOMPARE(palette.replace(was, Colour::cmykPercent(0, 80, 90, 5)), 2);
    QCOMPARE(palette.colourOf(QStringLiteral("Red")).magenta(), 0.8);
    QCOMPARE(palette.colourOf(QStringLiteral("Also Red")).magenta(), 0.8);
    QCOMPARE(palette.colourOf(QStringLiteral("Blue")).cyan(), 1.0);
}

void TestColour::theStandardPalettesAreInTheirOwnSpaces()
{
    const Ink::Palette rgb = Ink::Palette::standardRgb();
    QVERIFY(!rgb.isEditable());
    QVERIFY(rgb.swatches().size() >= 16);
    for (const Ink::Swatch &s : rgb.swatches())
        QCOMPARE(s.colour.space, Space::Rgb);

    const Ink::Palette cmyk = Ink::Palette::standardCmyk();
    QVERIFY(!cmyk.isEditable());
    for (const Ink::Swatch &s : cmyk.swatches())
        QCOMPARE(s.colour.space, Space::Cmyk);
    QCOMPARE(cmyk.colourOf(QStringLiteral("Cyan")).cyan(), 1.0);
    QCOMPARE(cmyk.colourOf(QStringLiteral("Cyan")).black(), 0.0);

    // The trade inks are spot inks, each with a process fallback, and the
    // varnishes overprint.
    const Ink::Palette inks = Ink::Palette::tradeInks();
    QVERIFY(inks.inkNames().contains(QStringLiteral("Gold")));
    for (const QString &name : inks.inkNames()) {
        const Ink::Spot *ink = inks.ink(name);
        QVERIFY(ink);
        QCOMPARE(ink->alternate.space, Space::Cmyk);
        QCOMPARE(inks.colourOf(name).space, Space::Spot);
    }
    QVERIFY(inks.ink(QStringLiteral("Gloss Varnish"))->overprint);
    QVERIFY(!inks.ink(QStringLiteral("Gold"))->overprint);
}

// ----------------------------------------------------------------- schemes

void TestColour::aSchemeIsFiveSlotsAndChangingItRepaints()
{
    Ink::Scheme scheme = Ink::presetScheme(QStringLiteral("harbour"));
    QCOMPARE(scheme.id, QStringLiteral("harbour"));
    QVERIFY(!scheme.isEmpty());
    for (int n = 1; n <= Ink::Scheme::Slots; ++n)
        QVERIFY(scheme.colourFor(n).isSet());
    QVERIFY(!scheme.colourFor(0).isSet());
    QVERIFY(!scheme.colourFor(6).isSet());

    // The paint-by-numbers claim (`X9` p. 97): the object holds the number, so
    // swapping the scheme changes what it is without touching the object.
    const Colour slotted = Colour::schemeSlot(2);
    Ink::Context context;
    context.scheme = &scheme;
    const Colour first = Ink::resolve(slotted, context);
    QCOMPARE(first, scheme.colourFor(2));

    Ink::Scheme other = Ink::presetScheme(QStringLiteral("terracotta"));
    context.scheme = &other;
    const Colour second = Ink::resolve(slotted, context);
    QCOMPARE(second, other.colourFor(2));
    QVERIFY(first != second);
    // The object's own colour never changed.
    QCOMPARE(slotted.space, Space::Scheme);
    QCOMPARE(slotted.slot, 2);

    // Round-trip.
    const Ink::Scheme back = Ink::Scheme::fromJson(scheme.toJson());
    QCOMPARE(back, scheme);
    // Editing a slot is one assignment.
    scheme.setColourFor(4, Colour::spotInk(QStringLiteral("Gold")));
    QCOMPARE(scheme.colourFor(4).spot, QStringLiteral("Gold"));
}

void TestColour::thePresetSchemesAreCmykAndDistinct()
{
    const QVector<Ink::Scheme> schemes = Ink::presetSchemes();
    QVERIFY(schemes.size() >= 12);
    QSet<QString> ids;
    for (const Ink::Scheme &s : schemes) {
        QVERIFY(!s.id.isEmpty());
        QVERIFY(!s.name.isEmpty());
        QVERIFY(!ids.contains(s.id));
        ids.insert(s.id);
        for (int n = 1; n <= Ink::Scheme::Slots; ++n) {
            // A print application's schemes are ink, not light.
            QCOMPARE(s.colourFor(n).space, Space::Cmyk);
        }
    }
    QVERIFY(Ink::presetScheme(QStringLiteral("nothing-called-this")).isEmpty());
}

// -------------------------------------------------------------- separation

void TestColour::cmykSeparatesToTheNumbersThatWereTyped()
{
    const Ink::Separation s = Ink::separate(Colour::cmykPercent(60, 25, 0, 8), {});
    QCOMPARE(s.process[0], 0.6);
    QCOMPARE(s.process[1], 0.25);
    QCOMPARE(s.process[2], 0.0);
    QCOMPARE(s.process[3], 0.08);
    QVERIFY(s.spots.isEmpty());
    QCOMPARE(s.alpha, 1.0);
    QVERIFY(qFuzzyCompare(s.totalCoverage(), 0.93));
    QVERIFY(!s.isBlank());
    QVERIFY(Ink::separate(Colour::none(), {}).isBlank());
}

void TestColour::greyscaleSeparatesOntoBlackAlone()
{
    // The reason a job is set in greyscale: it prints on one plate.
    const Ink::Separation s = Ink::separate(Colour::grey(0.4), {});
    QCOMPARE(s.process[0], 0.0);
    QCOMPARE(s.process[1], 0.0);
    QCOMPARE(s.process[2], 0.0);
    QCOMPARE(s.process[3], 0.4);
    QCOMPARE(Ink::platesFor({Colour::grey(0.4)}, {}), QStringList{QStringLiteral("Black")});
}

void TestColour::registrationSeparatesOntoEveryPlate()
{
    const Ink::Separation s = Ink::separate(Colour::registration(), {});
    for (double v : s.process)
        QCOMPARE(v, 1.0);
    QCOMPARE(s.totalCoverage(), 4.0);
}

void TestColour::aSpotInkGetsItsOwnPlate()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Colour::cmykPercent(20, 30, 80, 10);
    QVERIFY(palette.defineInk(gold));

    Ink::Context context;
    context.palette = &palette;

    const Ink::Separation s = Ink::separate(Colour::spotInk(gold.name), context);
    QCOMPARE(s.spots.size(), 1);
    QCOMPARE(s.spots.first().first, gold.name);
    QCOMPARE(s.spots.first().second, 1.0);
    // Not one drop of process ink: a spot that leaked into CMYK would be the
    // bug this whole model exists to prevent.
    for (double v : s.process)
        QCOMPARE(v, 0.0);
    QCOMPARE(s.plate(gold.name), 1.0);
    QCOMPARE(s.plate(QStringLiteral("Cyan")), 0.0);
}

void TestColour::aSpotTintIsLessInkNotALighterInk()
{
    Ink::Palette palette = Ink::Palette::tradeInks();
    Ink::Context context;
    context.palette = &palette;

    const Ink::Separation light =
        Ink::separate(Colour::spotInk(QStringLiteral("Gold"), 60), context);
    QCOMPARE(light.spots.size(), 1);
    QCOMPARE(light.spots.first().second, 0.4);
    for (double v : light.process)
        QCOMPARE(v, 0.0);

    // Asking for a *darker* spot cannot be done with one ink. The honest
    // answer is full ink plus black over it, and it is on the record.
    const Ink::Separation dark =
        Ink::separate(Colour::spotInk(QStringLiteral("Gold"), -30), context);
    QCOMPARE(dark.spots.first().second, 1.0);
    QCOMPARE(dark.process[3], 0.3);
}

void TestColour::aSpotWithNoDefinitionStillSeparates()
{
    // A palette that has lost the ink — a hand-edited file, or a publication
    // opened without the template that defined it. Losing the swatch must not
    // lose the plate.
    const Ink::Separation s = Ink::separate(Colour::spotInk(QStringLiteral("Mystery")), {});
    QCOMPARE(s.spots.size(), 1);
    QCOMPARE(s.spots.first().first, QStringLiteral("Mystery"));
    QCOMPARE(s.spots.first().second, 1.0);
    // And it is drawn as something that is obviously not a chosen colour.
    QCOMPARE(Ink::display(Colour::spotInk(QStringLiteral("Mystery")), {}),
             QColor(128, 128, 128));
}

void TestColour::spotsConvertToProcessOnlyWhenAsked()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    Ink::Spot ink;
    ink.name = QStringLiteral("House Gold");
    ink.alternate = Colour::cmykPercent(20, 30, 80, 10);
    palette.defineInk(ink);

    Ink::Context separation;
    separation.palette = &palette;
    Ink::Context composite = separation;
    composite.spotsToProcess = true;

    const Colour spot = Colour::spotInk(ink.name);
    QVERIFY(!Ink::separate(spot, separation).spots.isEmpty());

    const Ink::Separation flat = Ink::separate(spot, composite);
    QVERIFY(flat.spots.isEmpty());
    QCOMPARE(flat.process[0], 0.2);
    QCOMPARE(flat.process[1], 0.3);
    QCOMPARE(flat.process[2], 0.8);
    QCOMPARE(flat.process[3], 0.1);

    // A tinted spot converted to process is the fallback with less ink.
    const Ink::Separation tinted = Ink::separate(spot.withTint(50), composite);
    QCOMPARE(tinted.process[0], 0.1);
    QCOMPARE(tinted.process[2], 0.4);
}

void TestColour::theJobKnowsWhichPlatesItNeeds()
{
    Ink::Palette palette = Ink::Palette::publicationPalette();
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Colour::cmykPercent(20, 30, 80, 10);
    palette.defineInk(gold);
    Ink::Spot blue;
    blue.name = QStringLiteral("House Blue");
    blue.alternate = Colour::cmykPercent(100, 60, 0, 10);
    palette.defineInk(blue);

    Ink::Context context;
    context.palette = &palette;

    // A two-colour job on black and two spots: three plates, and no cyan.
    const QVector<Colour> used{Colour::cmykPercent(0, 0, 0, 100),
                               Colour::spotInk(blue.name),
                               Colour::spotInk(gold.name, 40)};
    QCOMPARE(Ink::platesFor(used, context),
             QStringList({QStringLiteral("Black"), QStringLiteral("House Gold"),
                          QStringLiteral("House Blue")}));

    // An ink the palette does not define still gets a plate, after the ones it
    // does.
    const QVector<Colour> strange{Colour::spotInk(gold.name),
                                  Colour::spotInk(QStringLiteral("Mystery"))};
    QCOMPARE(Ink::platesFor(strange, context),
             QStringList({QStringLiteral("House Gold"), QStringLiteral("Mystery")}));
}

// ------------------------------------------------------------------ display

void TestColour::displayIsRgbAndNothingUpstreamOfItIs()
{
    // The projection: taken here, not stored. Black ink is black on screen.
    QCOMPARE(Ink::display(Colour::cmykPercent(0, 0, 0, 100), {}), QColor(0, 0, 0));
    QCOMPARE(Ink::display(Colour::cmykPercent(0, 0, 0, 0), {}), QColor(255, 255, 255));
    QCOMPARE(Ink::display(Colour::grey(1.0), {}), QColor(0, 0, 0));
    QCOMPARE(Ink::display(Colour::rgb8(27, 32, 38), {}), QColor(27, 32, 38));
    QVERIFY(!Ink::display(Colour::none(), {}).isValid());

    // A spot shows as its fallback — and the colour itself is untouched by
    // having been shown, which is the property that makes the projection
    // display-time only.
    Ink::Palette palette = Ink::Palette::publicationPalette();
    Ink::Spot ink;
    ink.name = QStringLiteral("House Blue");
    ink.alternate = Colour::cmykPercent(100, 60, 0, 10);
    palette.defineInk(ink);
    Ink::Context context;
    context.palette = &palette;

    const Colour spot = Colour::spotInk(ink.name);
    const QColor shown = Ink::display(spot, context);
    QCOMPARE(shown, Ink::display(ink.alternate, context));
    QCOMPARE(spot.space, Space::Spot);
    QCOMPARE(Ink::separate(spot, context).spots.size(), 1);

    // A tinted spot is lighter on screen as well as on the plate.
    const QColor lighter = Ink::display(spot.withTint(60), context);
    QVERIFY(lighter.lightnessF() > shown.lightnessF());

    // Alpha survives the projection.
    QCOMPARE(Ink::display(Colour::cmykPercent(0, 0, 0, 100).withAlpha(0.5), {}).alpha(), 128);
}

void TestColour::aSchemeSlotIsResolvedAtDisplayTimeNotAtApplyTime()
{
    Ink::Scheme scheme = Ink::presetScheme(QStringLiteral("harbour"));
    Ink::Context context;
    context.scheme = &scheme;

    const Colour slotted = Colour::schemeSlot(1);
    QCOMPARE(Ink::display(slotted, context), Ink::display(scheme.colourFor(1), context));
    // And it separates as the slot's own colour, in the slot's own space.
    QCOMPARE(Ink::separate(slotted, context), Ink::separate(scheme.colourFor(1), context));

    // With no scheme in the context there is nothing to resolve to, and the
    // answer is no colour rather than a guess.
    QVERIFY(!Ink::display(slotted, {}).isValid());
    QVERIFY(Ink::separate(slotted, {}).isBlank());

    // A slot holding a spot ink keeps the spot: a scheme does not flatten
    // anything either.
    Ink::Palette palette = Ink::Palette::tradeInks();
    scheme.setColourFor(3, Colour::spotInk(QStringLiteral("Gold")));
    context.palette = &palette;
    const Ink::Separation s = Ink::separate(Colour::schemeSlot(3), context);
    QCOMPARE(s.spots.size(), 1);
    QCOMPARE(s.spots.first().first, QStringLiteral("Gold"));

    // The tints of the slot and of the reference compose.
    scheme.setColourFor(3, Colour::spotInk(QStringLiteral("Gold"), 20));
    const Ink::Separation both = Ink::separate(Colour::schemeSlot(3, 30), context);
    QCOMPARE(both.spots.first().second, 0.5);
}

// -------------------------------------------------------- colour management

void TestColour::managementIsOffUntilItIsAskedFor()
{
    const Ink::Cms off;
    QVERIFY(!off.isManaged());
    QVERIFY(!off.hasOutputProfile());
    QVERIFY(off.errorString().isEmpty());
    // Unmanaged, a CMYK colour still reaches the plate as itself. This is the
    // mode most jobs are in and it must be the lossless one too.
    double ink[4];
    off.toOutput(Colour::cmykPercent(60, 25, 0, 8), ink);
    QCOMPARE(ink[0], 0.6);
    QCOMPARE(ink[3], 0.08);
    // And nothing is out of gamut, because there is no gamut to be out of.
    QVERIFY(!off.isOutOfGamut(Colour::rgb(0, 1, 0)));

    // Asking for management on a build without an engine says so rather than
    // pretending.
    Ink::CmsSettings settings;
    settings.enabled = true;
    const Ink::Cms on(settings);
    if (Ink::Cms::isSupported()) {
        QVERIFY(on.isManaged());
    } else {
        QVERIFY(!on.isManaged());
        QVERIFY(!on.errorString().isEmpty());
    }

    // The settings round-trip, because they are saved with the publication.
    settings.primary = Space::Rgb;
    settings.intent = Ink::Intent::Perceptual;
    settings.convertImages = false;
    settings.blackPointCompensation = false;
    settings.cmykProfile = QStringLiteral("/nowhere/press.icc");
    QCOMPARE(Ink::CmsSettings::fromJson(settings.toJson()), settings);
    // A profile that is not there is reported, not ignored.
    settings.enabled = true;
    const Ink::Cms missing(settings);
    if (Ink::Cms::isSupported())
        QVERIFY(missing.errorString().contains(QStringLiteral("press.icc")));
}

void TestColour::aProfileLoadsFromDiskAndIsUsed()
{
    if (!Ink::Cms::isSupported())
        QSKIP("built without LittleCMS");

    // A real ICC profile, written to disk and loaded back through the same
    // path a printer's profile takes. It is generated rather than shipped:
    // docs/CLEAN-ROOM.md forbids shipping anyone else's profile, and an
    // end-to-end test of the plumbing does not need a particular press.
    const QString directory = QStringLiteral(PAGEDESIGNER_BINARY_DIR);
    const QString rgbPath = directory + QStringLiteral("/test-srgb.icc");
    {
        // QColorSpace can write an ICC profile, which is all this needs.
        const QByteArray profile = QColorSpace(QColorSpace::SRgb).iccProfile();
        QVERIFY(!profile.isEmpty());
        QFile f(rgbPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(profile);
    }

    Ink::CmsSettings settings;
    settings.enabled = true;
    settings.rgbProfile = rgbPath;
    settings.displayProfile = rgbPath;
    const Ink::Cms cms(settings);
    QVERIFY2(cms.isManaged(), qPrintable(cms.errorString()));
    QVERIFY(cms.errorString().isEmpty());
    QVERIFY(!cms.profileDescription(rgbPath).isEmpty());

    // sRGB to sRGB is the identity, which is exactly why it is the right
    // profile to prove the plumbing with: anything other than the colour that
    // went in means the transform is being applied wrongly rather than not at
    // all.
    const QColor shown = cms.displayColour(Colour::rgb8(60, 120, 200));
    QCOMPARE(shown.red(), 60);
    QCOMPARE(shown.green(), 120);
    QCOMPARE(shown.blue(), 200);

    // With an RGB working profile and no CMYK one there is still no output
    // profile, and a CMYK colour is still carried through untouched.
    QVERIFY(!cms.hasOutputProfile());
    double ink[4];
    cms.toOutput(Colour::cmykPercent(60, 25, 0, 8), ink);
    QCOMPARE(ink[0], 0.6);
    QCOMPARE(ink[3], 0.08);

    // A greyscale colour has no RGB profile of its own here, so it falls back
    // to the textbook conversion rather than to nothing.
    QCOMPARE(cms.displayColour(Colour::grey(0.0)), QColor(255, 255, 255));

    // installedProfiles() is a search, so the one just written is not in it —
    // but the function must not invent entries either.
    for (const QString &path : Ink::Cms::installedProfiles())
        QVERIFY(QFile::exists(path));
}

void TestColour::imagesAreConvertedToTheWorkingSpaceOrDeliberatelyNot()
{
    // `X5` p. 680: manage colour for pictures with different embedded ICC
    // profiles — allow or ignore the conversion to the document's working
    // space. Both answers are settings, so both are tested.
    QImage picture(4, 4, QImage::Format_ARGB32);
    picture.fill(QColor(200, 60, 60));
    picture.setColorSpace(QColorSpace(QColorSpace::AdobeRgb));
    QVERIFY(picture.colorSpace().isValid());

    Ink::CmsSettings settings;
    settings.convertImages = true;
    const QImage converted = Ink::Cms(settings).convertImage(picture);
    QCOMPARE(converted.colorSpace(), QColorSpace(QColorSpace::SRgb));
    // Adobe RGB's red is not sRGB's, so the pixels had to change for the
    // colour to stay the same. That is the conversion having happened.
    QVERIFY(converted.pixelColor(0, 0) != picture.pixelColor(0, 0));

    settings.convertImages = false;
    const QImage left = Ink::Cms(settings).convertImage(picture);
    QCOMPARE(left.colorSpace(), QColorSpace(QColorSpace::AdobeRgb));
    QCOMPARE(left.pixelColor(0, 0), picture.pixelColor(0, 0));

    // A picture that does not say what it is, is left alone either way: there
    // is nothing to convert from.
    QImage unmarked(2, 2, QImage::Format_ARGB32);
    unmarked.fill(Qt::red);
    settings.convertImages = true;
    QCOMPARE(Ink::Cms(settings).convertImage(unmarked).pixelColor(0, 0), QColor(Qt::red));
    QVERIFY(Ink::Cms(settings).convertImage(QImage()).isNull());
}

// ------------------------------- fills, lines, transparency and effects

void TestColour::aFillKnowsItsTypeItsStopsAndItsPath()
{
    Ink::Fill solid = Ink::Fill::solid(Colour::cmykPercent(60, 0, 30, 10));
    QCOMPARE(solid.type, Ink::FillType::Solid);
    QCOMPARE(solid.stops.size(), 1);
    QVERIFY(solid.colour() == Colour::cmykPercent(60, 0, 30, 10));
    QVERIFY(solid.effectivePath().isEmpty());
    QVERIFY(Ink::Fill::none().isNone());
    // A fill of no colour is no fill, not a fill of nothing.
    QVERIFY(Ink::Fill::solid(Colour::none()).isNone());

    Ink::Fill gradient = Ink::Fill::gradient(Ink::FillType::Linear,
                                             Colour::cmykPercent(100, 60, 0, 0),
                                             Colour::cmykPercent(0, 0, 0, 0));
    QCOMPARE(gradient.stops.size(), 2);
    // The default path: down the object, which is the one a sky and a panel
    // heading both want.
    QCOMPARE(gradient.effectivePath().size(), 2);
    QCOMPARE(gradient.effectivePath().at(0), QPointF(0, 0));
    QCOMPARE(gradient.effectivePath().at(1), QPointF(0, 1));

    // A stop added halfway takes the colour the gradient already has there.
    const int middle = gradient.addStop(0.5);
    QCOMPARE(gradient.stops.size(), 3);
    QCOMPARE(gradient.stops.at(middle).at, 0.5);
    QCOMPARE(gradient.stops.at(middle).colour.cyan(), 0.5);
    // Reversing swaps the ends and keeps the middle in the middle.
    gradient.reverse();
    QCOMPARE(gradient.colour().cyan(), 0.0);
    QCOMPARE(gradient.endColour().cyan(), 1.0);
    QCOMPARE(gradient.stops.at(1).at, 0.5);
    // The two ends cannot be removed: a gradient needs two colours.
    QVERIFY(gradient.removeStop(1));
    QVERIFY(!gradient.removeStop(0));
    QCOMPARE(gradient.stops.size(), 2);

    // The corner fills take exactly their own number of key colours and
    // handles, whatever they are given.
    Ink::Fill four = Ink::Fill::gradient(Ink::FillType::FourColour, Colour::rgb(1, 0, 0),
                                         Colour::rgb(0, 0, 1));
    four.normalise();
    QCOMPARE(four.stops.size(), 4);
    QCOMPARE(four.effectivePath().size(), 4);
    QCOMPARE(Ink::handleCount(Ink::FillType::ThreeColour), 3);
    QCOMPARE(Ink::keyColourCount(Ink::FillType::Bitmap), 0);
    QVERIFY(Ink::isGradient(Ink::FillType::Plasma));
    QVERIFY(!Ink::isGradient(Ink::FillType::Bitmap));

    // An automatic gradient stays in the colour's own space (`X9` p. 101).
    const Ink::Fill automatic = Ink::Fill::automatic(Colour::cmykPercent(80, 40, 0, 0), true);
    QCOMPARE(automatic.colour().space, Space::Cmyk);
    QCOMPARE(automatic.endColour().space, Space::Cmyk);
    QCOMPARE(automatic.endColour().cyan(), 0.0);

    // A transparency is the same shape with opacity in place of colour.
    Ink::Transparency fade = Ink::Transparency::gradient(Ink::FillType::Linear, 1.0, 0.0);
    QCOMPARE(fade.opacity(), 1.0);
    QCOMPARE(fade.endOpacity(), 0.0);
    QCOMPARE(fade.opacityAt(0.5), 0.5);
    fade.reverse();
    QCOMPARE(fade.opacity(), 0.0);
    QVERIFY(Ink::Transparency().isNone());
    QVERIFY(Ink::Transparency::solid(0.5).isSet());
}

void TestColour::aGradientOfOneInkStaysThatInk()
{
    // A gradient from 20% to 80% of one spot ink prints on one plate. If it
    // interpolated through RGB — the obvious implementation — it would print
    // on four, and the pipeline would have failed at the one place it is most
    // tempting to cut the corner.
    const Ink::Fill fill = Ink::Fill::gradient(Ink::FillType::Linear,
                                               Colour::spotInk(QStringLiteral("Gold"), 80),
                                               Colour::spotInk(QStringLiteral("Gold"), 20));
    const Colour middle = fill.colourAt(0.5);
    QCOMPARE(middle.space, Space::Spot);
    QCOMPARE(middle.spot, QStringLiteral("Gold"));
    QCOMPARE(middle.tint, 50.0);

    Ink::Palette palette = Ink::Palette::tradeInks();
    Ink::Context context;
    context.palette = &palette;
    const Ink::Separation s = Ink::separate(middle, context);
    QCOMPARE(s.spots.size(), 1);
    QCOMPARE(s.spots.first().second, 0.5);
    for (double v : s.process)
        QCOMPARE(v, 0.0);

    // Two colours in one space interpolate in that space: a CMYK gradient is
    // a gradient of ink.
    const Ink::Fill inks = Ink::Fill::gradient(Ink::FillType::Linear,
                                               Colour::cmykPercent(100, 0, 0, 0),
                                               Colour::cmykPercent(0, 100, 0, 0));
    const Colour between = inks.colourAt(0.25);
    QCOMPARE(between.space, Space::Cmyk);
    QCOMPARE(between.cyan(), 0.75);
    QCOMPARE(between.magenta(), 0.25);
    QCOMPARE(between.yellow(), 0.0);

    // Two scheme slots of one number do the same.
    const Ink::Fill numbered = Ink::Fill::gradient(Ink::FillType::Linear,
                                                   Colour::schemeSlot(2, 0),
                                                   Colour::schemeSlot(2, 60));
    QCOMPARE(numbered.colourAt(0.5).space, Space::Scheme);
    QCOMPARE(numbered.colourAt(0.5).slot, 2);
    QCOMPARE(numbered.colourAt(0.5).tint, 30.0);
}

void TestColour::everyAppearanceRoundTripsThroughTheFile()
{
    QScopedPointer<Doc::Publication> p(blank());

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(40, 60, 200, 120);
    o.fill = Ink::Fill::gradient(Ink::FillType::Ellipse, Colour::cmykPercent(80, 20, 0, 0),
                                 Colour::spotInk(QStringLiteral("House Gold"), 30));
    o.fill.path = {QPointF(0.3, 0.4), QPointF(0.9, 0.4), QPointF(0.3, 1.0)};
    o.fill.rotation = 15;
    o.line.fill = Ink::Fill::bitmapFill(QStringLiteral("metal-brushed"));
    o.line.width = 3.5;
    o.line.style = Ink::LineStyle::DashDot;
    o.line.cap = Qt::RoundCap;
    o.line.join = Qt::BevelJoin;
    o.line.alignment = Ink::StrokeAlignment::Outside;
    o.line.startEnding = Ink::Ending::Quill;
    o.line.endEnding = Ink::Ending::DiamondHollow;
    o.line.endingScale = 240;
    o.line.calligraphicAngle = 30;
    o.line.transparency = Ink::Transparency::solid(0.75);
    o.transparency = Ink::Transparency::gradient(Ink::FillType::Radial, 1.0, 0.2);
    o.transparency.blend = Ink::BlendMode::Multiply;
    o.border.name = QStringLiteral("border-deco");
    o.border.width = 9;
    o.border.left = false;
    o.border.stretch = true;
    o.border.behindContents = true;
    o.border.colour = Colour::cmykPercent(0, 0, 0, 60);

    Doc::Effect shadow = Doc::Effect::defaults(Doc::EffectKind::DropShadow);
    shadow.colour = Colour::spotInk(QStringLiteral("House Gold"));
    shadow.blur = 7;
    shadow.offsetX = 4;
    shadow.offsetY = 9;
    shadow.skewed = true;
    shadow.shear = 20;
    shadow.scaleY = 40;
    o.effects.twoD.append(shadow);
    Doc::Effect outline = Doc::Effect::defaults(Doc::EffectKind::Outline);
    outline.fill = Ink::Fill::gradient(Ink::FillType::Linear, Colour::rgb(1, 0, 0),
                                       Colour::rgb(0, 0, 1));
    o.effects.twoD.append(outline);
    o.effects.threeD.on = true;
    o.effects.threeD.instant = true;
    o.effects.threeD.bevel = Doc::Bevel::Chisel;
    o.effects.threeD.lathe = Doc::Lathe::Bead;
    o.effects.threeD.surface = Doc::Surface3D::PatternFunction;
    o.effects.threeD.function = Doc::Function3D::Marble;
    o.effects.threeD.depth = 14;
    o.effects.threeD.blur = 35;
    o.effects.threeD.linked = false;
    o.effects.threeD.transparency = 0.3;
    o.effects.threeD.edgeTransparency = 0.1;
    o.effects.threeD.reflection = 0.4;
    o.effects.threeD.rotateY = 25;
    Doc::Light light;
    light.angle = 200;
    light.elevation = 30;
    light.colour = Colour::rgb(1, 0.9, 0.7);
    o.effects.threeD.lights.append(light);

    const QString id = p->addObject(o);

    // Through real JSON, as a save and an open is.
    const QJsonDocument document(p->toJson());
    QScopedPointer<Doc::Publication> back(new Doc::Publication());
    QString error;
    QVERIFY2(back->loadJson(QJsonDocument::fromJson(document.toJson()).object(), &error),
             qPrintable(error));

    const Doc::PageObject *r = back->object(id);
    QVERIFY(r);
    QVERIFY(r->fill == o.fill);
    QVERIFY(r->line == o.line);
    QVERIFY(r->transparency == o.transparency);
    QVERIFY(r->border == o.border);
    QVERIFY(r->effects == o.effects);
    // And the spot colour inside the gradient and inside the shadow is still
    // that spot colour, by name.
    QCOMPARE(r->fill.endColour().space, Space::Spot);
    QCOMPARE(r->fill.endColour().spot, QStringLiteral("House Gold"));
    QCOMPARE(r->effects.effect(Doc::EffectKind::DropShadow)->colour.spot,
             QStringLiteral("House Gold"));
}

void TestColour::aVersionTwoFileReadsAsRgbAndIsNotInvented()
{
    // What every file written before this phase holds: a colour as a string.
    // It reads as RGB — which is what it was — and nothing is guessed for it.
    const QJsonObject object{
        {QStringLiteral("id"), QStringLiteral("a1")},
        {QStringLiteral("type"), QStringLiteral("rect")},
        {QStringLiteral("x"), 10},
        {QStringLiteral("y"), 20},
        {QStringLiteral("w"), 100},
        {QStringLiteral("h"), 50},
        {QStringLiteral("fill"), QStringLiteral("#9fc3d6")},
        {QStringLiteral("line"), QStringLiteral("#2b3a42")},
        {QStringLiteral("lineWidth"), 2.5},
    };
    const Doc::PageObject read = Doc::PageObject::fromJson(object);
    QCOMPARE(read.fill.type, Ink::FillType::Solid);
    QCOMPARE(read.fill.colour().space, Space::Rgb);
    QCOMPARE(read.fill.colour().rgbApproximation(), QColor(QStringLiteral("#9fc3d6")));
    QCOMPARE(read.line.colour().rgbApproximation(), QColor(QStringLiteral("#2b3a42")));
    QCOMPARE(read.line.width, 2.5);
    QCOMPARE(read.line.style, Ink::LineStyle::Single);
    QVERIFY(read.transparency.isNone());
    QVERIFY(read.border.isNone());
    QVERIFY(!read.effects.isSet());

    // A line colour with no width at all is the half-point rule those files
    // meant by it, rather than an invisible line.
    QJsonObject thin = object;
    thin.remove(QStringLiteral("lineWidth"));
    QCOMPARE(Doc::PageObject::fromJson(thin).line.width, 0.5);

    // "" and "none" are no colour.
    QJsonObject empty = object;
    empty[QStringLiteral("fill")] = QStringLiteral("");
    empty[QStringLiteral("line")] = QStringLiteral("none");
    QVERIFY(Doc::PageObject::fromJson(empty).fill.isNone());
    QVERIFY(Doc::PageObject::fromJson(empty).line.isNone());

    // And the format version went up, which is what says all this is a
    // schema change rather than an accident. It has gone up again since
    // (version 4 added the publication's own designs and variables in `P9`),
    // so the assertion is that version 3 is behind us rather than that it is
    // the current one.
    QVERIFY(Doc::PagcFile::currentVersion() >= 3);
}

void TestColour::theLineStylesAndEndingsAreAllNamed()
{
    // The specification's drop-down is None, Single, Calligraphic, five dashed
    // and three double (`X5` p. 199) — eleven, each with a token that round
    // trips and a name to show.
    const QVector<Ink::LineStyle> styles{
        Ink::LineStyle::None,     Ink::LineStyle::Single,   Ink::LineStyle::Calligraphic,
        Ink::LineStyle::Dash,     Ink::LineStyle::DashLong, Ink::LineStyle::DashDot,
        Ink::LineStyle::DashDotDot, Ink::LineStyle::DashFine, Ink::LineStyle::Double,
        Ink::LineStyle::DoubleThickThin, Ink::LineStyle::DoubleThinThick};
    QCOMPARE(styles.size(), 11);
    int dashed = 0;
    int doubled = 0;
    for (Ink::LineStyle style : styles) {
        bool ok = false;
        QCOMPARE(Ink::lineStyleFromToken(Ink::lineStyleToken(style), &ok), style);
        QVERIFY(ok);
        QVERIFY(!Ink::lineStyleName(style).isEmpty());
        if (!Ink::dashPattern(style).isEmpty())
            ++dashed;
        if (Ink::isDouble(style))
            ++doubled;
    }
    QCOMPARE(dashed, 5);
    QCOMPARE(doubled, 3);

    // The endings: arrowheads, diamonds and quills, every one with a path to
    // draw and a token to save.
    const QVector<Ink::Ending> endings = Ink::allEndings();
    QVERIFY(endings.size() >= 12);
    for (Ink::Ending ending : endings) {
        bool ok = false;
        QCOMPARE(Ink::endingFromToken(Ink::endingToken(ending), &ok), ending);
        QVERIFY(ok);
        QVERIFY(!Ink::endingName(ending).isEmpty());
        const QPainterPath path = Paint::endingPath(ending, QPointF(50, 50), 0, 4);
        if (ending == Ink::Ending::None)
            QVERIFY(path.isEmpty());
        else
            QVERIFY2(!path.isEmpty(), qPrintable(Ink::endingName(ending)));
    }
}

void TestColour::theTextureLibraryIsGeneratedAndRepeatable()
{
    // Nothing in the library is a file: every texture is a function, so it is
    // the same texture on every machine and at every size, and there is no
    // artwork to licence (docs/CLEAN-ROOM.md).
    const QVector<Pic::Texture> fills = Pic::fillTextures();
    QVERIFY(fills.size() >= 20);
    QVERIFY(Pic::fillCategories().size() >= 5);
    for (const Pic::Texture &t : fills) {
        QVERIFY(Pic::isLibraryTexture(t.key));
        const QImage image = Pic::fillTexture(t.key, QSize(24, 24));
        QVERIFY2(!image.isNull(), qPrintable(t.key));
        // Generated twice is the same bitmap, which is what makes a texture
        // printable: a page drawn for the screen and the same page drawn for
        // the press must agree.
        QCOMPARE(image, Pic::fillTexture(t.key, QSize(24, 24)));
        // And it is a texture rather than a flat colour: a pattern at 24px
        // can repeat exactly, so the test is how many different colours are
        // in it rather than whether two particular pixels differ.
        QSet<QRgb> colours;
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                colours.insert(image.pixel(x, y));
        QVERIFY2(colours.size() >= 2, qPrintable(t.key));
    }
    for (const Pic::Texture &t : Pic::transparencyTextures()) {
        const QImage mask = Pic::transparencyMask(t.key, QSize(24, 24));
        QVERIFY2(!mask.isNull(), qPrintable(t.key));
        QCOMPARE(mask.format(), QImage::Format_Grayscale8);
    }
    for (const Pic::Texture &t : Pic::borderTextures()) {
        const QImage tile = Pic::borderTile(t.key, QSize(64, 8));
        QVERIFY2(!tile.isNull(), qPrintable(t.key));
        // A border tile has to have ink in it, or it is not a border.
        bool any = false;
        for (int y = 0; y < tile.height() && !any; ++y)
            for (int x = 0; x < tile.width(); ++x)
                if (qAlpha(tile.pixel(x, y)) > 0) {
                    any = true;
                    break;
                }
        QVERIFY2(any, qPrintable(t.key));
    }
    // A name nothing knows is a null image rather than a guess.
    QVERIFY(Pic::fillTexture(QStringLiteral("nothing-called-this"), QSize(8, 8)).isNull());
    QVERIFY(!Pic::isLibraryTexture(QStringLiteral("/home/jan/Pictures/pier.jpg")));
}

// ------------------------------- the publication's colour operations

void TestColour::replaceColourReachesEverything()
{
    QScopedPointer<Doc::Publication> p(blank());
    const Colour was = Colour::cmykPercent(0, 100, 100, 0);
    const Colour now = Colour::cmykPercent(0, 80, 90, 5);

    // A shape with the colour in its fill, a second in a gradient stop, a
    // third in a shadow, a text frame with it on a run, and the palette and
    // the scheme.
    Doc::PageObject shape;
    shape.type = Doc::ObjectType::Rectangle;
    shape.box = QRectF(10, 10, 80, 40);
    shape.fill = Ink::Fill::solid(was);
    shape.line = Ink::Stroke::solid(was, 2);
    const QString shapeId = p->addObject(shape);

    Doc::PageObject gradient;
    gradient.type = Doc::ObjectType::Ellipse;
    gradient.box = QRectF(10, 60, 80, 40);
    gradient.fill = Ink::Fill::gradient(Ink::FillType::Linear, Colour::rgb(1, 1, 1), was);
    Doc::Effect shadow = Doc::Effect::defaults(Doc::EffectKind::DropShadow);
    shadow.colour = was;
    gradient.effects.twoD.append(shadow);
    const QString gradientId = p->addObject(gradient);

    const QString frameId = p->addTextFrame(QRectF(10, 110, 120, 60));
    {
        Text::Story story = *p->story(p->storyIdForFrame(frameId));
        story = Text::Story::fromPlainText(story.id, QStringLiteral("Red words"));
        Text::CharFormat format;
        format.colour = was;
        story.applyCharFormat(Text::Range(Text::Caret{0, 0}, Text::Caret{0, 3}), format);
        p->setStory(story);
    }

    Ink::Palette palette = p->palette();
    palette.add(Ink::Swatch{QStringLiteral("Red"), was, false});
    p->setPalette(palette);
    Ink::Scheme scheme = Ink::presetScheme(QStringLiteral("harbour"));
    scheme.setColourFor(4, was);
    p->setScheme(scheme);

    const int changed = p->replaceColour(was, now);
    // The fill, the line, the gradient stop, the shadow, the text run, the
    // swatch and the scheme slot: seven uses, in six different places.
    QCOMPARE(changed, 7);

    QVERIFY(p->object(shapeId)->fill.colour() == now);
    QVERIFY(p->object(shapeId)->line.colour() == now);
    QVERIFY(p->object(gradientId)->fill.endColour() == now);
    QVERIFY(p->object(gradientId)->effects.effect(Doc::EffectKind::DropShadow)->colour == now);
    QVERIFY(p->palette().colourOf(QStringLiteral("Red")) == now);
    QVERIFY(p->scheme().colourFor(4) == now);
    const Text::Story *story = p->storyForFrame(frameId);
    QVERIFY(story);
    QVERIFY(*story->paragraphs.at(0).formatAt(0).colour == now);

    // Replacing a colour nothing uses changes nothing, and replacing a colour
    // with itself is not a change either.
    QCOMPARE(p->replaceColour(was, now), 0);
    QCOMPARE(p->replaceColour(now, now), 0);

    // And it works the other way about: a plain colour can be turned into a
    // scheme reference, which is `X9` p. 96's reason for having the command.
    QCOMPARE(p->replaceColour(now, Colour::schemeSlot(1)), 7);
    QCOMPARE(p->object(shapeId)->fill.colour().space, Space::Scheme);
}

void TestColour::aSchemeRepaintsThePublicationWithoutTouchingTheObjects()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 60, 40);
    o.fill = Ink::Fill::solid(Colour::schemeSlot(2));
    const QString id = p->addObject(o);

    p->setScheme(Ink::presetScheme(QStringLiteral("harbour")));
    const QJsonObject before = p->object(id)->toJson();
    const QImage first = renderObject(p.data(), id, 1.0);

    p->setScheme(Ink::presetScheme(QStringLiteral("terracotta")));
    const QImage second = renderObject(p.data(), id, 1.0);

    // The object is byte for byte what it was, and it is a different colour on
    // the page. That is the whole of `X9` p. 98's paint-by-numbers.
    QCOMPARE(p->object(id)->toJson(), before);
    QVERIFY(first.pixelColor(30, 20) != second.pixelColor(30, 20));
    QVERIFY(first.pixelColor(30, 20).isValid());

    // Editing one slot does the same, and a publication with no scheme at all
    // gets one rather than ignoring the edit.
    QScopedPointer<Doc::Publication> fresh(blank());
    QVERIFY(fresh->scheme().isEmpty());
    fresh->setSchemeColour(1, Colour::cmykPercent(100, 0, 0, 0));
    QVERIFY(!fresh->scheme().isEmpty());
    QVERIFY(fresh->scheme().colourFor(1) == Colour::cmykPercent(100, 0, 0, 0));
}

void TestColour::aFromScratchPublicationCanBeGivenASchemeByUse()
{
    // `X9` p. 100: a publication built from scratch has no scheme numbers on
    // anything. Extending a scheme to it means deciding which colour is which
    // number, and the decision is by use — the commonest colour becomes
    // number 1.
    QScopedPointer<Doc::Publication> p(blank());
    const Colour common = Colour::cmykPercent(100, 60, 0, 10);
    const Colour rare = Colour::cmykPercent(0, 80, 90, 0);
    for (int i = 0; i < 3; ++i) {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(0, i * 30, 50, 20);
        o.fill = Ink::Fill::solid(common);
        p->addObject(o);
    }
    Doc::PageObject accent;
    accent.type = Doc::ObjectType::Ellipse;
    accent.box = QRectF(60, 0, 40, 40);
    accent.fill = Ink::Fill::solid(rare);
    const QString accentId = p->addObject(accent);

    const Ink::Scheme scheme = Ink::presetScheme(QStringLiteral("harbour"));
    const int changed = p->applySchemeToExistingColours(scheme);
    QVERIFY(changed >= 4);
    QCOMPARE(p->scheme().id, scheme.id);

    // The commonest colour is now scheme colour 1 and the accent is 2.
    QCOMPARE(p->objects().at(0).fill.colour().space, Space::Scheme);
    QCOMPARE(p->objects().at(0).fill.colour().slot, 1);
    QCOMPARE(p->object(accentId)->fill.colour().slot, 2);

    // And now that they are numbers, a different scheme repaints the lot.
    const QImage before = render(p.data(), QSize(140, 100));
    p->setScheme(Ink::presetScheme(QStringLiteral("moss")));
    QVERIFY(render(p.data(), QSize(140, 100)) != before);
}

void TestColour::thePaletteCollectsWhatThePublicationUses()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 50, 50);
    o.fill = Ink::Fill::gradient(Ink::FillType::Linear, Colour::cmykPercent(80, 0, 0, 0),
                                 Colour::cmykPercent(0, 0, 80, 0));
    o.line = Ink::Stroke::solid(Colour::grey(1.0), 1);
    p->addObject(o);

    // Three colours of its own, on top of the text styles the publication
    // starts with — which are in the palette's sweep because they are colour
    // the publication holds even where nothing is using them yet.
    const QVector<Colour> used = p->coloursUsed();
    QVERIFY(used.contains(Colour::cmykPercent(80, 0, 0, 0)));
    QVERIFY(used.contains(Colour::cmykPercent(0, 0, 80, 0)));
    QVERIFY(used.contains(Colour::grey(1.0)));
    const int added = p->collectUsedColours();
    QCOMPARE(added, used.size());
    QCOMPARE(p->palette().swatches().size(), used.size());
    // Twice adds nothing: the palette holds one entry per colour.
    QCOMPARE(p->collectUsedColours(), 0);
    // The plate list is the colours on the page, not the ones in an unused
    // style: a style nobody has applied must not put a plate on the press.
    QVERIFY(p->coloursOnPage().size() < used.size());

    // A spot ink defined on the publication is in the palette, with a swatch
    // that applies the ink rather than its fallback.
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Colour::cmykPercent(20, 30, 80, 10);
    QVERIFY(p->defineInk(gold));
    QVERIFY(p->palette().ink(QStringLiteral("House Gold")));
    QCOMPARE(p->palette().colourOf(QStringLiteral("House Gold")).space, Space::Spot);
    QVERIFY(!p->defineInk(Ink::Spot()));

    // The ink survives a save and an open, which is what makes a spot colour
    // recoverable rather than a note in a file.
    QScopedPointer<Doc::Publication> back(new Doc::Publication());
    QVERIFY(back->loadJson(p->toJson()));
    const Ink::Spot *read = back->palette().ink(QStringLiteral("House Gold"));
    QVERIFY(read);
    QVERIFY(read->alternate == gold.alternate);
    QCOMPARE(back->palette().swatches().size(), p->palette().swatches().size());
}

void TestColour::anObjectStyleIsAppliedByNameAndRedefiningItRepaints()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 80, 40);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 10));
    const QString first = p->addObject(o);
    o.box = QRectF(0, 60, 80, 40);
    const QString second = p->addObject(o);

    // The presets are built from the effect model rather than from artwork.
    const QVector<Doc::ObjectStyle> presets = Doc::presetObjectStyles();
    QVERIFY(presets.size() >= 20);
    QVERIFY(Doc::presetStyleCategories().contains(QStringLiteral("Shadows")));
    for (const Doc::ObjectStyle &style : presets) {
        QVERIFY(!style.name.isEmpty());
        QVERIFY(!style.category.isEmpty());
        QVERIFY(!style.isEmpty());
    }

    Doc::ObjectStyle shadow;
    for (const Doc::ObjectStyle &style : presets)
        if (style.name == QLatin1String("Soft Shadow"))
            shadow = style;
    QVERIFY(!shadow.isEmpty());
    QVERIFY(p->setObjectStyle(shadow));
    QCOMPARE(p->applyObjectStyle({first, second}, shadow.name), 2);

    // The object stores the *name*, not a copy of the attributes.
    QCOMPARE(p->object(first)->objectStyle, shadow.name);
    QVERIFY(p->object(first)->effects.effect(Doc::EffectKind::DropShadow));
    // A style of only a shadow left the fill alone.
    QVERIFY(p->object(first)->fill.colour() == Colour::cmykPercent(0, 0, 0, 10));

    // Redefining the style repaints every object using it (`X5` p. 214).
    Doc::ObjectStyle harder = shadow;
    harder.effects.effect(Doc::EffectKind::DropShadow)->blur = 20;
    QVERIFY(p->setObjectStyle(harder));
    QCOMPARE(p->object(first)->effects.effect(Doc::EffectKind::DropShadow)->blur, 20.0);
    QCOMPARE(p->object(second)->effects.effect(Doc::EffectKind::DropShadow)->blur, 20.0);

    // Saving an object's appearance as a style takes what it has and links it.
    Doc::PageObject fancy = *p->object(second);
    fancy.border.name = QStringLiteral("border-rope");
    fancy.transparency = Ink::Transparency::solid(0.6);
    p->updateObject(fancy);
    QVERIFY(p->saveObjectStyle(QStringLiteral("House Panel"), second,
                               QStringLiteral("My Styles")));
    const Doc::ObjectStyle *saved = p->objectStyle(QStringLiteral("House Panel"));
    QVERIFY(saved);
    QVERIFY(saved->hasFill);
    QVERIFY(saved->hasBorder);
    QVERIFY(saved->hasTransparency);
    QCOMPARE(p->object(second)->objectStyle, QStringLiteral("House Panel"));

    // Clearing the style leaves the appearance and drops the link.
    const Ink::Fill kept = p->object(second)->fill;
    QCOMPARE(p->clearObjectStyle({second}), 1);
    QVERIFY(p->object(second)->objectStyle.isEmpty());
    QVERIFY(p->object(second)->fill == kept);

    // Deleting a style unlinks the objects that were using it rather than
    // restyling them.
    QVERIFY(p->removeObjectStyle(shadow.name));
    QVERIFY(p->object(first)->objectStyle.isEmpty());
    QVERIFY(p->object(first)->effects.effect(Doc::EffectKind::DropShadow));
    QVERIFY(!p->removeObjectStyle(QStringLiteral("Nothing Called This")));

    // Styles are saved with the publication.
    QScopedPointer<Doc::Publication> back(new Doc::Publication());
    QVERIFY(back->loadJson(p->toJson()));
    QVERIFY(back->objectStyle(QStringLiteral("House Panel")));
}

void TestColour::theJobsPlatesComeOutOfTheDocument()
{
    QScopedPointer<Doc::Publication> p(blank());
    Ink::Spot blue;
    blue.name = QStringLiteral("House Blue");
    blue.alternate = Colour::cmykPercent(100, 60, 0, 10);
    p->defineInk(blue);

    Doc::PageObject black;
    black.type = Doc::ObjectType::Rectangle;
    black.box = QRectF(0, 0, 50, 20);
    black.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    p->addObject(black);

    Doc::PageObject spot;
    spot.type = Doc::ObjectType::Rectangle;
    spot.box = QRectF(0, 30, 50, 20);
    spot.fill = Ink::Fill::solid(Colour::spotInk(blue.name, 40));
    p->addObject(spot);

    // A two-colour job: black and one named ink, and no cyan — which is what
    // the printer is being asked for.
    const QStringList plates = p->plates();
    QVERIFY(plates.contains(QStringLiteral("Black")));
    QVERIFY(plates.contains(blue.name));
    QVERIFY(!plates.contains(QStringLiteral("Cyan")));
    QVERIFY(!plates.contains(QStringLiteral("Magenta")));
}

// ------------------------------------------------------------- the renderer

void TestColour::aSolidFillPaintsItsOwnColour()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 40, 20);
    // 100% black ink, authored in CMYK, drawn on a screen: the projection is
    // taken here and nowhere earlier.
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    const QString id = p->addObject(o);
    QImage image = renderObject(p.data(), id, 2.0);
    QCOMPARE(image.pixelColor(40, 20), QColor(0, 0, 0));

    // A spot ink is drawn as its fallback, and defining the ink changes what
    // is drawn without touching the object.
    Doc::PageObject spotted = *p->object(id);
    spotted.fill = Ink::Fill::solid(Colour::spotInk(QStringLiteral("House Blue")));
    p->updateObject(spotted);
    const QColor undefined = renderObject(p.data(), id, 2.0).pixelColor(40, 20);
    Ink::Spot blue;
    blue.name = QStringLiteral("House Blue");
    blue.alternate = Colour::cmykPercent(100, 60, 0, 0);
    p->defineInk(blue);
    const QColor defined = renderObject(p.data(), id, 2.0).pixelColor(40, 20);
    QVERIFY(undefined != defined);
    QVERIFY(defined.blue() > defined.red());

    // No fill is paper, not white ink: the pixel is the paper it was before.
    Doc::PageObject empty = *p->object(id);
    empty.fill = Ink::Fill::none();
    p->updateObject(empty);
    QCOMPARE(renderObject(p.data(), id, 2.0).pixelColor(40, 20), QColor(Qt::white));
}

void TestColour::aFillShowsUnderAPictureAndInAnEmptyFrame()
{
    // JAN-983, Jan's PAGE-7: Fill on a picture did nothing, because the
    // picture case drew the image and never the frame's fill. A transparent
    // PNG with a red square in the middle shows what is under it.
    QTemporaryDir dir;
    QImage art(40, 20, QImage::Format_ARGB32);
    art.fill(Qt::transparent);
    for (int y = 5; y < 15; ++y)
        for (int x = 15; x < 25; ++x)
            art.setPixelColor(x, y, Qt::red);
    const QString path = dir.filePath(QStringLiteral("cutout.png"));
    QVERIFY(art.save(path));

    QScopedPointer<Doc::Publication> p(blank());
    const QString id = p->placePicture(QRectF(0, 0, 40, 20), path, false);
    QVERIFY(!id.isEmpty());

    // No fill: the transparent part is the paper.
    QImage before = renderObject(p.data(), id, 2.0);
    QCOMPARE(before.pixelColor(4, 4), QColor(Qt::white));
    QCOMPARE(before.pixelColor(40, 20), QColor(Qt::red));

    Doc::PageObject filled = *p->object(id);
    filled.fill = Ink::Fill::solid(Colour::rgb(0, 0, 1));
    p->updateObject(filled);
    QImage after = renderObject(p.data(), id, 2.0);
    QCOMPARE(after.pixelColor(4, 4), QColor(Qt::blue));   // the fill, through the PNG
    QCOMPARE(after.pixelColor(76, 36), QColor(Qt::blue));
    QCOMPARE(after.pixelColor(40, 20), QColor(Qt::red));  // the picture, over it

    // An empty frame takes its fill too, instead of the grey placeholder.
    const QString frame = p->addPictureFrame(QRectF(0, 0, 40, 20));
    Doc::PageObject emptyFilled = *p->object(frame);
    QVERIFY(emptyFilled.isEmptyPictureFrame());
    const QColor grey = renderObject(p.data(), frame, 2.0).pixelColor(20, 4);
    QVERIFY(grey != QColor(Qt::blue));
    emptyFilled.fill = Ink::Fill::solid(Colour::rgb(0, 0, 1));
    p->updateObject(emptyFilled);
    QCOMPARE(renderObject(p.data(), frame, 2.0).pixelColor(20, 4), QColor(Qt::blue));
}

void TestColour::aGradientFillPaintsAGradient()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 100, 40);
    o.fill = Ink::Fill::gradient(Ink::FillType::Linear, Colour::cmykPercent(0, 0, 0, 100),
                                 Colour::cmykPercent(0, 0, 0, 0));
    // Across the object rather than down it: the fill path is in the object's
    // own unit box, which is what makes it survive a resize.
    o.fill.path = {QPointF(0, 0.5), QPointF(1, 0.5)};
    const QString id = p->addObject(o);

    const QImage image = renderObject(p.data(), id, 1.0);
    const int dark = qGray(image.pixel(2, 20));
    const int mid = qGray(image.pixel(50, 20));
    const int light = qGray(image.pixel(97, 20));
    QVERIFY2(dark < mid && mid < light,
             qPrintable(QStringLiteral("%1 %2 %3").arg(dark).arg(mid).arg(light)));

    // A radial fill is lighter at its centre handle than at its edge, and the
    // handles are what decide which way round that is.
    Doc::PageObject radial = *p->object(id);
    radial.fill.type = Ink::FillType::Radial;
    radial.fill.path = {QPointF(0.5, 0.5), QPointF(1.0, 0.5)};
    p->updateObject(radial);
    const QImage second = renderObject(p.data(), id, 1.0);
    QVERIFY(qGray(second.pixel(50, 20)) < qGray(second.pixel(97, 20)));

    // Every type draws something, including the four Qt has no gradient for.
    for (Ink::FillType type : {Ink::FillType::Conical, Ink::FillType::Ellipse,
                               Ink::FillType::Square, Ink::FillType::ThreeColour,
                               Ink::FillType::FourColour, Ink::FillType::Plasma}) {
        Doc::PageObject each = *p->object(id);
        each.fill.type = type;
        each.fill.path.clear();
        each.fill.normalise();
        p->updateObject(each);
        const QImage drawn = renderObject(p.data(), id, 1.0);
        QVERIFY2(inked(drawn) > 2000, qPrintable(Ink::fillTypeName(type)));
        // Not one flat colour: a gradient that came out flat is a gradient
        // that was not drawn. Measured over the whole object, because which
        // two points differ depends on the type — a radial fill's two
        // opposite corners are the same distance from its centre.
        QSet<QRgb> colours;
        for (int y = 2; y < drawn.height() - 2; ++y)
            for (int x = 2; x < drawn.width() - 2; ++x)
                colours.insert(drawn.pixel(x, y));
        QVERIFY2(colours.size() >= 8, qPrintable(Ink::fillTypeName(type)));
    }
}

void TestColour::aBitmapFillPaintsItsBitmap()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 80, 80);
    o.fill = Ink::Fill::bitmapFill(QStringLiteral("pattern-checks"));
    const QString id = p->addObject(o);

    const QImage image = renderObject(p.data(), id, 1.0);
    QVERIFY(inked(image) > 1000);
    // A check pattern has light squares and dark ones.
    int light = 0;
    int dark = 0;
    for (int y = 4; y < 76; ++y) {
        for (int x = 4; x < 76; ++x) {
            if (qGray(image.pixel(x, y)) > 200)
                ++light;
            else
                ++dark;
        }
    }
    QVERIFY2(light > 200 && dark > 200, qPrintable(QStringLiteral("%1 light, %2 dark")
                                                       .arg(light)
                                                       .arg(dark)));

    // A bitmap nothing can find draws nothing rather than black.
    Doc::PageObject missing = *p->object(id);
    missing.fill.bitmap = QStringLiteral("/nowhere/at/all.png");
    p->updateObject(missing);
    QCOMPARE(inked(renderObject(p.data(), id, 1.0)), 0);
}

void TestColour::aGradientTransparencyFadesTheObject()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 100, 40);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    o.transparency = Ink::Transparency::gradient(Ink::FillType::Linear, 1.0, 0.0);
    o.transparency.path = {QPointF(0, 0.5), QPointF(1, 0.5)};
    const QString id = p->addObject(o);

    const QImage image = renderObject(p.data(), id, 1.0);
    // Opaque black at one end, paper at the other, and between the two in the
    // middle: "fills that use disappearing ink instead of colour".
    QVERIFY(qGray(image.pixel(2, 20)) < 40);
    QVERIFY(qGray(image.pixel(50, 20)) > 80);
    QVERIFY(qGray(image.pixel(50, 20)) < 200);
    QVERIFY(qGray(image.pixel(97, 20)) > 220);

    // A solid transparency is a uniform opacity, and it multiplies with the
    // object's own.
    Doc::PageObject half = *p->object(id);
    half.transparency = Ink::Transparency::solid(0.5);
    p->updateObject(half);
    const int uniform = qGray(renderObject(p.data(), id, 1.0).pixel(50, 20));
    QVERIFY(uniform > 100 && uniform < 160);

    // A bitmap transparency varies across the object by its own map.
    Doc::PageObject mapped = *p->object(id);
    mapped.transparency = Ink::Transparency::bitmapTransparency(QStringLiteral("halftone"));
    p->updateObject(mapped);
    const QImage dots = renderObject(p.data(), id, 1.0);
    QVERIFY(inked(dots) > 0);
    bool varied = false;
    for (int x = 2; x < 98 && !varied; ++x)
        if (std::abs(qGray(dots.pixel(x, 20)) - qGray(dots.pixel(x + 1, 20))) > 60)
            varied = true;
    QVERIFY(varied);
}

void TestColour::aDropShadowIsDrawnOutsideTheObject()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(20, 20, 60, 30);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    const QString id = p->addObject(o);

    const QImage plain = render(p.data(), QSize(140, 100));
    const int bare = inked(plain);

    Doc::PageObject shadowed = o;
    shadowed.id = id;
    Doc::Effect shadow = Doc::Effect::defaults(Doc::EffectKind::DropShadow);
    shadow.offsetX = 8;
    shadow.offsetY = 8;
    shadow.blur = 4;
    shadowed.effects.twoD.append(shadow);
    p->updateObject(shadowed);

    const QImage withShadow = render(p.data(), QSize(140, 100));
    // There is ink below and to the right of the object that was not there
    // before, and the object itself is untouched.
    QVERIFY2(inked(withShadow) > bare + 200,
             qPrintable(QStringLiteral("%1 then %2").arg(bare).arg(inked(withShadow))));
    QCOMPARE(withShadow.pixelColor(50, 35), QColor(0, 0, 0));
    QVERIFY(withShadow.pixelColor(86, 56) != QColor(Qt::white));
    QCOMPARE(plain.pixelColor(86, 56), QColor(Qt::white));

    // Switching the stack off puts the page back exactly as it was, with the
    // shadow's settings kept — which is what "non-destructive" means.
    Doc::PageObject off = *p->object(id);
    off.effects.on = false;
    p->updateObject(off);
    QCOMPARE(inked(render(p.data(), QSize(140, 100))), bare);
    QVERIFY(p->object(id)->effects.effect(Doc::EffectKind::DropShadow));
}

void TestColour::anOutlineAndAGlowGrowTheObject()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Ellipse;
    o.box = QRectF(40, 40, 40, 40);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    const QString id = p->addObject(o);
    const int bare = inked(render(p.data(), QSize(160, 160)));

    // An outline: a coloured ring round the object (`X5` p. 206).
    Doc::PageObject outlined = *p->object(id);
    Doc::Effect outline = Doc::Effect::defaults(Doc::EffectKind::Outline);
    outline.size = 5;
    outline.colour = Colour::cmykPercent(0, 100, 100, 0);
    outlined.effects.set(outline);
    p->updateObject(outlined);
    const QImage ringed = render(p.data(), QSize(160, 160));
    QVERIFY(inked(ringed) > bare);
    // Red ink just outside the disc, black inside it.
    const QColor edge = ringed.pixelColor(60, 37);
    QVERIFY2(edge.red() > 150 && edge.green() < 120, qPrintable(edge.name()));
    QCOMPARE(ringed.pixelColor(60, 60), QColor(0, 0, 0));

    // A glow, which is the same growth softened.
    Doc::PageObject glowing = *p->object(id);
    glowing.effects = Doc::Effects();
    Doc::Effect glow = Doc::Effect::defaults(Doc::EffectKind::OuterGlow);
    glow.size = 8;
    glow.blur = 6;
    glowing.effects.set(glow);
    p->updateObject(glowing);
    QVERIFY(inked(render(p.data(), QSize(160, 160))) > bare);

    // And a feather, which takes ink away at the edge rather than adding it.
    Doc::PageObject feathered = *p->object(id);
    feathered.effects = Doc::Effects();
    feathered.effects.add(Doc::EffectKind::Feather);
    p->updateObject(feathered);
    const QImage soft = render(p.data(), QSize(160, 160));
    QCOMPARE(soft.pixelColor(60, 60), QColor(0, 0, 0));
    QVERIFY(qGray(soft.pixel(60, 42)) > 40);
}

void TestColour::everyTextEffectSurvivesASaveAndReopen()
{
    // JAN-1080. Each look is a set of ordinary filter effects, so it survives
    // the file the way any effect does — and is still recognised as that look
    // once read back, even after its colours and sizes have been adjusted.
    QScopedPointer<Doc::Publication> p(blank());
    const Colour ink = Colour::cmykPercent(0, 80, 90, 0);
    QHash<int, QString> ids;
    double x = 20;
    for (Doc::TextEffect look : Doc::allTextEffects()) {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(x, 40, 30, 20);
        o.fill = Ink::Fill::solid(ink);
        // A 3D bevel that a look must leave alone.
        o.effects.threeD.instant = true;
        Doc::applyTextEffect(o.effects, look, ink);
        QCOMPARE(Doc::textEffectOf(o.effects), look);
        QCOMPARE(o.effects.twoD.isEmpty(), look == Doc::TextEffect::None);
        QVERIFY(o.effects.threeD.instant);
        ids.insert(int(look), p->addObject(o));
        x += 40;
    }
    // One adjusted after it was applied: a five-copy echo in a spot colour.
    Doc::PageObject adjusted;
    adjusted.type = Doc::ObjectType::Rectangle;
    adjusted.box = QRectF(20, 100, 30, 20);
    Doc::applyTextEffect(adjusted.effects, Doc::TextEffect::Echo, ink);
    adjusted.effects.twoD[0].copies = 5;
    adjusted.effects.twoD[0].colour = Colour::spotInk(QStringLiteral("House Gold"));
    // And a background box with its own padding and corners.
    Doc::PageObject boxed;
    boxed.type = Doc::ObjectType::Rectangle;
    boxed.box = QRectF(80, 100, 30, 20);
    Doc::applyTextEffect(boxed.effects, Doc::TextEffect::BackgroundBox, ink);
    boxed.effects.twoD[0].size = 11;
    boxed.effects.twoD[0].radius = 2.5;
    const QString adjustedId = p->addObject(adjusted);
    const QString boxedId = p->addObject(boxed);

    const QString path = QStringLiteral(PAGEDESIGNER_BINARY_DIR)
        + QStringLiteral("/text-effects-test.pagc");
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, p.data(), &error), qPrintable(error));
    QScopedPointer<Doc::Publication> read(new Doc::Publication());
    const Doc::PagcFile::ReadResult result = Doc::PagcFile::read(path, read.data());
    QVERIFY2(result.ok, qPrintable(result.error));

    for (Doc::TextEffect look : Doc::allTextEffects()) {
        const QString id = ids.value(int(look));
        const Doc::PageObject *was = p->object(id);
        const Doc::PageObject *back = read->object(id);
        QVERIFY2(back, qPrintable(Doc::textEffectName(look)));
        QVERIFY2(back->effects == was->effects, qPrintable(Doc::textEffectName(look)));
        QCOMPARE(Doc::textEffectOf(back->effects), look);
    }
    const Doc::PageObject *echo = read->object(adjustedId);
    QVERIFY(echo);
    QCOMPARE(Doc::textEffectOf(echo->effects), Doc::TextEffect::Echo);
    QCOMPARE(echo->effects.twoD[0].copies, 5);
    QCOMPARE(echo->effects.twoD[0].colour.spot, QStringLiteral("House Gold"));
    const Doc::PageObject *box = read->object(boxedId);
    QVERIFY(box);
    QCOMPARE(Doc::textEffectOf(box->effects), Doc::TextEffect::BackgroundBox);
    QCOMPARE(box->effects.twoD[0].size, 11.0);
    QCOMPARE(box->effects.twoD[0].radius, 2.5);

    // None takes the look off and keeps the 3D.
    Doc::Effects off = echo->effects;
    off.threeD.instant = true;
    Doc::applyTextEffect(off, Doc::TextEffect::None, ink);
    QVERIFY(off.twoD.isEmpty());
    QVERIFY(off.threeD.instant);
    // A hand-built stack is none of the looks.
    Doc::Effects custom;
    custom.add(Doc::EffectKind::GaussianBlur);
    QCOMPARE(Doc::textEffectOf(custom), Doc::TextEffect::Custom);
    // And a switched-off look is no look at all.
    Doc::Effects unchecked;
    Doc::applyTextEffect(unchecked, Doc::TextEffect::Neon, ink);
    for (Doc::Effect &e : unchecked.twoD)
        e.on = false;
    QCOMPARE(Doc::textEffectOf(unchecked), Doc::TextEffect::None);
}

void TestColour::theTextEffectsDrawWhatTheySay()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 60, 40);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 0, 0, 100));
    const Colour ink = Colour::rgb(0, 0, 0);
    const QString id = p->addObject(o);
    const auto with = [&](Doc::TextEffect look) {
        Doc::PageObject edited = *p->object(id);
        Doc::applyTextEffect(edited.effects, look, ink);
        p->updateObject(edited);
        // 20pt of paper round the object, so (20,20) is its top left.
        return renderObject(p.data(), id, 1.0, 20);
    };
    const QImage plain = with(Doc::TextEffect::None);
    QCOMPARE(plain.pixelColor(50, 40), QColor(0, 0, 0));
    QCOMPARE(plain.pixelColor(87, 67), QColor(Qt::white));

    // Echo: copies at 3, 6 and 9pt, the farthest the faintest.
    const QImage echo = with(Doc::TextEffect::Echo);
    QCOMPARE(echo.pixelColor(50, 40), QColor(0, 0, 0));
    const int near = qGray(echo.pixel(81, 61));
    const int far = qGray(echo.pixel(87, 67));
    QVERIFY2(near < far && far < 255, qPrintable(QStringLiteral("%1 %2").arg(near).arg(far)));

    // Hollow: the middle is paper, the edge is ink.
    const QImage hollow = with(Doc::TextEffect::Hollow);
    QCOMPARE(hollow.pixelColor(50, 40), QColor(Qt::white));
    QVERIFY(qGray(hollow.pixel(19, 40)) < 128);

    // Splice: hollow, with the offset copy showing through it.
    const QImage splice = with(Doc::TextEffect::Splice);
    QVERIFY(qGray(splice.pixel(19, 40)) < 128);
    const QColor through = splice.pixelColor(50, 40);
    QVERIFY2(through.blue() > through.red() + 80, qPrintable(through.name()));
    QCOMPARE(splice.pixelColor(21, 40), QColor(Qt::white));

    // Neon: black text has no colour, so it glows pink round a pale core.
    const QImage neon = with(Doc::TextEffect::Neon);
    const QColor core = neon.pixelColor(50, 40);
    QVERIFY2(qGray(core.rgb()) > 160, qPrintable(core.name()));
    const QColor halo = neon.pixelColor(17, 40);
    QVERIFY2(halo.red() > halo.green() + 40, qPrintable(halo.name()));

    // Glitch: cyan out to the right, magenta cut into the left edge.
    const QImage glitch = with(Doc::TextEffect::Glitch);
    const QColor right = glitch.pixelColor(81, 40);
    QVERIFY2(right.blue() > 200 && right.red() < 60, qPrintable(right.name()));
    const QColor left = glitch.pixelColor(21, 40);
    QVERIFY2(left.red() > 200 && left.green() < 60, qPrintable(left.name()));
    QCOMPARE(glitch.pixelColor(50, 40), QColor(0, 0, 0));

    // Background box: 6pt of yellow round the object, rounded at the corner.
    const QImage box = with(Doc::TextEffect::BackgroundBox);
    const QColor padding = box.pixelColor(17, 40);
    QVERIFY2(padding.red() > 240 && padding.blue() < 180, qPrintable(padding.name()));
    QCOMPARE(box.pixelColor(12, 40), QColor(Qt::white));
    QCOMPARE(box.pixelColor(14, 14), QColor(Qt::white));
    QCOMPARE(box.pixelColor(50, 40), QColor(0, 0, 0));
}

void TestColour::theThreeDSurfaceIsLitRatherThanFlat()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(0, 0, 80, 80);
    o.fill = Ink::Fill::solid(Colour::cmykPercent(0, 40, 80, 0));
    const QString id = p->addObject(o);
    const QImage flat = renderObject(p.data(), id, 1.0);
    // Flat means flat: one colour across the object.
    QCOMPARE(flat.pixel(10, 40), flat.pixel(70, 40));

    // Instant 3D: a bevel, lit from the top left by default, so the lit edge
    // and the shaded edge are different colours and the middle is neither.
    Doc::PageObject lit = *p->object(id);
    lit.effects.threeD.instant = true;
    lit.effects.threeD.bevel = Doc::Bevel::Round;
    lit.effects.threeD.depth = 10;
    p->updateObject(lit);
    const QImage bevelled = renderObject(p.data(), id, 1.0, 4);
    const QColor topLeft = bevelled.pixelColor(8, 8);
    const QColor bottomRight = bevelled.pixelColor(76, 76);
    QVERIFY2(topLeft != bottomRight, qPrintable(topLeft.name() + bottomRight.name()));
    QVERIFY2(qGray(topLeft.rgb()) > qGray(bottomRight.rgb()),
             "the light is at 135 degrees, so the top left is the lit side");

    // A light moved round changes which side is lit — "without a light source
    // any depth information in the effect wouldn't be visible" (`X5` p. 209).
    Doc::PageObject other = *p->object(id);
    Doc::Light light;
    light.angle = 315;
    other.effects.threeD.lights.append(light);
    p->updateObject(other);
    const QImage moved = renderObject(p.data(), id, 1.0, 4);
    QVERIFY(qGray(moved.pixelColor(8, 8).rgb()) < qGray(moved.pixelColor(76, 76).rgb()));

    // A surface function adds texture: the object is no longer smooth.
    Doc::PageObject textured = *p->object(id);
    textured.effects.threeD.on = true;
    textured.effects.threeD.surface = Doc::Surface3D::BumpFunction;
    textured.effects.threeD.function = Doc::Function3D::Crumple;
    textured.effects.threeD.blur = 0;
    p->updateObject(textured);
    const QImage rough = renderObject(p.data(), id, 1.0, 4);
    int changes = 0;
    for (int x = 10; x < 70; ++x)
        if (std::abs(qGray(rough.pixel(x, 40)) - qGray(rough.pixel(x + 1, 40))) > 2)
            ++changes;
    QVERIFY2(changes > 10, qPrintable(QStringLiteral("%1 changes across the surface")
                                          .arg(changes)));

    // Every profile and every function is drawable, which is what a gallery of
    // them needs.
    for (Doc::Bevel bevel : Doc::allBevels()) {
        QVERIFY(!Doc::bevelName(bevel).isEmpty());
        QCOMPARE(Doc::bevelFromToken(Doc::bevelToken(bevel)), bevel);
        for (double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const double h = Doc::bevelProfile(bevel, t);
            QVERIFY2(h >= 0.0 && h <= 1.0, qPrintable(Doc::bevelName(bevel)));
        }
    }
    for (Doc::Lathe lathe : Doc::allLathes()) {
        QVERIFY(!Doc::latheName(lathe).isEmpty());
        QCOMPARE(Doc::latheFromToken(Doc::latheToken(lathe)), lathe);
        for (double t : {0.0, 0.5, 1.0}) {
            const double r = Doc::latheProfile(lathe, t);
            QVERIFY2(r >= 0.0 && r <= 1.0, qPrintable(Doc::latheName(lathe)));
        }
    }
    for (Doc::Function3D function : Doc::allFunctions()) {
        QVERIFY(!Doc::functionName(function).isEmpty());
        QCOMPARE(Doc::functionFromToken(Doc::functionToken(function)), function);
        const double v = Doc::surfaceFunction(function, 0.3, 0.7, 100);
        QVERIFY2(v >= 0.0 && v <= 1.0, qPrintable(Doc::functionName(function)));
    }

    // A lathe is a solid of revolution rather than an emboss: the middle of a
    // turned object stands proud of its sides.
    Doc::PageObject turned = *p->object(id);
    turned.effects = Doc::Effects();
    turned.effects.threeD.instant = true;
    turned.effects.threeD.lathe = Doc::Lathe::Round;
    turned.effects.threeD.depth = 12;
    turned.effects.threeD.blur = 0;
    p->updateObject(turned);
    const QImage spun = renderObject(p.data(), id, 1.0, 4);
    QVERIFY(spun.pixelColor(44, 44) != spun.pixelColor(10, 44));
}

void TestColour::aPhotoBorderIsDrawnRoundTheObject()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(30, 30, 80, 50);
    o.fill = Ink::Fill::solid(Colour::rgb(1, 1, 1));
    const QString id = p->addObject(o);
    const int bare = inked(render(p.data(), QSize(180, 140)));

    Doc::PageObject framed = *p->object(id);
    framed.border.name = QStringLiteral("border-plain");
    framed.border.width = 8;
    framed.border.colour = Colour::cmykPercent(0, 0, 0, 100);
    p->updateObject(framed);

    const QImage image = render(p.data(), QSize(180, 140));
    QVERIFY(inked(image) > bare);
    // The border sits outside the object by default, so there is ink above the
    // box and none in the middle of it.
    QVERIFY(qGray(image.pixel(70, 26)) < 100);
    QCOMPARE(image.pixelColor(70, 55), QColor(Qt::white));

    // An edge switched off is not drawn, which is `X5`'s Edge option.
    Doc::PageObject partial = *p->object(id);
    partial.border.top = false;
    p->updateObject(partial);
    const QImage sided = render(p.data(), QSize(180, 140));
    QCOMPARE(sided.pixelColor(70, 26), QColor(Qt::white));
    QVERIFY(qGray(sided.pixel(70, 84)) < 100);

    // Every border in the library draws something.
    for (const Pic::Texture &t : Pic::borderTextures()) {
        Doc::PageObject each = *p->object(id);
        each.border.name = t.key;
        each.border.top = true;
        p->updateObject(each);
        QVERIFY2(inked(render(p.data(), QSize(180, 140))) > bare, qPrintable(t.key));
    }
}

void TestColour::aLineEndingIsDrawnAtTheEndOfTheLine()
{
    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Line;
    o.box = QRectF(20, 50, 100, 0);
    o.line = Ink::Stroke::solid(Colour::cmykPercent(0, 0, 0, 100), 2);
    const QString id = p->addObject(o);
    const int plain = inked(render(p.data(), QSize(160, 100)));
    QVERIFY(plain > 0);

    Doc::PageObject arrowed = *p->object(id);
    arrowed.line.endEnding = Ink::Ending::Arrow;
    arrowed.line.endingScale = 300;
    p->updateObject(arrowed);
    const QImage image = render(p.data(), QSize(160, 100));
    QVERIFY2(inked(image) > plain + 20, "an arrowhead is ink the line did not have");
    // The arrowhead is at the far end and it is wider than the line there, so
    // the ink in a box round the line's end grew and the ink round its start
    // did not.
    const auto inkIn = [](const QImage &of, const QRect &where) {
        int count = 0;
        for (int y = where.top(); y <= where.bottom(); ++y)
            for (int x = where.left(); x <= where.right(); ++x)
                if (qGray(of.pixel(x, y)) < 200)
                    ++count;
        return count;
    };
    const QRect nearEnd(108, 40, 16, 20);
    const QRect nearStart(16, 40, 16, 20);
    const QImage bare = render(p.data(), QSize(160, 100));
    QVERIFY2(inkIn(image, nearEnd) > inkIn(bare, nearEnd) - 1, "ink at the end");
    QVERIFY(inkIn(image, nearEnd) > 40);
    QVERIFY(inkIn(image, nearStart) < inkIn(image, nearEnd));

    // Every dash pattern and the two compound styles draw, and each draws
    // something different from a plain single rule.
    for (Ink::LineStyle style : {Ink::LineStyle::Dash, Ink::LineStyle::DashLong,
                                 Ink::LineStyle::DashDot, Ink::LineStyle::DashDotDot,
                                 Ink::LineStyle::DashFine, Ink::LineStyle::Double,
                                 Ink::LineStyle::DoubleThickThin,
                                 Ink::LineStyle::DoubleThinThick,
                                 Ink::LineStyle::Calligraphic}) {
        Doc::PageObject each = *p->object(id);
        each.line.endEnding = Ink::Ending::None;
        each.line.style = style;
        each.line.width = 4;
        p->updateObject(each);
        const int drawn = inked(render(p.data(), QSize(160, 100)));
        QVERIFY2(drawn > 0, qPrintable(Ink::lineStyleName(style)));
        if (!Ink::dashPattern(style).isEmpty())
            QVERIFY2(drawn < plain * 6, qPrintable(Ink::lineStyleName(style)));
    }

    // A line style of None draws nothing at all.
    Doc::PageObject none = *p->object(id);
    none.line.style = Ink::LineStyle::None;
    none.line.endEnding = Ink::Ending::None;
    p->updateObject(none);
    QCOMPARE(inked(render(p.data(), QSize(160, 100))), 0);
}

void TestColour::instantThreeDWorksOnArtisticTextToo()
{
    // Parity H: "Instant 3D: bevel and lathe profiles on shapes **and
    // artistic text**". The effects work on the object's own coverage, so
    // text is lit exactly as a shape is — which is the whole reason the
    // renderer draws the object into a layer and hands the layer over.
    QScopedPointer<Doc::Publication> p(blank());
    const QString id = p->addTextFrame(QRectF(0, 0, 260, 140),
                                       Doc::ObjectType::ArtisticText);
    QVERIFY(!id.isEmpty());
    {
        const QString storyId = p->storyIdForFrame(id);
        Text::Story story = Text::Story::fromPlainText(storyId, QStringLiteral("Ink"));
        // The frame has to be in the story's chain, or the flow has nowhere
        // to put the words and the object draws nothing.
        story.addFrame(id);
        Text::CharFormat format;
        format.size = 48.0;
        format.bold = true;
        format.colour = Colour::cmykPercent(0, 40, 80, 0);
        story.applyCharFormat(Text::Range(Text::Caret{0, 0}, Text::Caret{0, 3}), format);
        p->setStory(story);
    }

    // The words really are laid out in the frame: artistic text that
    // overflowed would draw nothing and the rest of the test would be
    // asserting that two blank images differ.
    QVERIFY(p->layoutFor(p->object(id)->storyId).lineCount > 0);
    const QImage flat = renderObject(p.data(), id, 1.0, 6);
    QVERIFY(inked(flat) > 50);

    Doc::PageObject lit = *p->object(id);
    lit.effects.threeD.instant = true;
    lit.effects.threeD.bevel = Doc::Bevel::Round;
    lit.effects.threeD.depth = 6;
    lit.effects.threeD.blur = 0;
    p->updateObject(lit);

    const QImage bevelled = renderObject(p.data(), id, 1.0, 6);
    QVERIFY(inked(bevelled) > 50);
    // The letters are no longer one flat colour: they are lit, which is what
    // Instant 3D on type means.
    QSet<QRgb> before;
    QSet<QRgb> after;
    for (int y = 0; y < flat.height(); ++y) {
        for (int x = 0; x < flat.width(); ++x) {
            if (flat.pixelColor(x, y) != QColor(Qt::white))
                before.insert(flat.pixel(x, y));
            if (bevelled.pixelColor(x, y) != QColor(Qt::white))
                after.insert(bevelled.pixel(x, y));
        }
    }
    QVERIFY2(after.size() > before.size(),
             qPrintable(QStringLiteral("%1 colours flat, %2 lit")
                            .arg(before.size())
                            .arg(after.size())));
}

void TestColour::aBorderFromTheUsersOwnPictureKeepsItsColours()
{
    // `X5` p. 196's Save Border: a border made from one of the user's own
    // pictures. It is embedded in the publication and it keeps its own
    // colours, which is what a border with no colour of its own means.
    QScopedPointer<Doc::Publication> p(blank());

    QImage art(16, 8, QImage::Format_ARGB32);
    art.fill(QColor(200, 40, 40));
    const QString key = p->addAsset(Pic::toDataUri(art));
    QVERIFY(!key.isEmpty());

    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(40, 40, 120, 60);
    o.fill = Ink::Fill::solid(Colour::rgb(1, 1, 1));
    o.border.name = QStringLiteral("asset:%1").arg(key);
    o.border.width = 10;
    o.border.colour = Colour::none();
    const QString id = p->addObject(o);

    const QImage image = renderObject(p.data(), id, 1.0, 14);
    // The border is drawn, and it is the picture's red rather than black —
    // which is the difference between a photographic border and a recoloured
    // one.
    bool red = false;
    for (int y = 0; y < image.height() && !red; ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            if (c.red() > 150 && c.green() < 100 && c.blue() < 100) {
                red = true;
                break;
            }
        }
    }
    QVERIFY(red);

    // With a colour it is recoloured instead, which is what the library's own
    // designs are for.
    Doc::PageObject inked = *p->object(id);
    inked.border.colour = Colour::cmykPercent(100, 60, 0, 0);
    p->updateObject(inked);
    const QImage blue = renderObject(p.data(), id, 1.0, 14);
    bool anyBlue = false;
    for (int y = 0; y < blue.height() && !anyBlue; ++y) {
        for (int x = 0; x < blue.width(); ++x) {
            const QColor c = blue.pixelColor(x, y);
            if (c.blue() > 120 && c.red() < 120) {
                anyBlue = true;
                break;
            }
        }
    }
    QVERIFY(anyBlue);
}

void TestColour::thePicturePickersAskTheFormatTable()
{
    // JAN-259. The Bitmap Fill picker and Border from a Picture each spelled
    // out "*.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp" of their own, so a
    // GIF logo or an SVG mark that Insert ▸ Picture places happily could not
    // be chosen as a fill or a border — although `Pic::read()`, the reader
    // both dialogs hand the chosen path to, reads them. Both now ask one
    // filter, and that filter is the format table.
    const QString filter = Dialogs::pictureFilter();
    QCOMPARE(filter, Pic::openFilter());
    for (const Pic::Format &format : Pic::formats()) {
        const QString glob = QStringLiteral("*.%1").arg(format.suffixes.first());
        QCOMPARE(filter.contains(glob), format.canRead);
    }
    // The two the literal left out, named rather than left to the loop.
    QVERIFY(filter.contains(QStringLiteral("*.gif")));
    QVERIFY(filter.contains(QStringLiteral("*.svg")));

    // And an SVG the picker now offers really does become a border: what the
    // dialog does with the chosen path is read it and embed it, which is this.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("mark.svg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"8\" "
               "viewBox=\"0 0 16 8\">"
               "<rect width=\"16\" height=\"8\" fill=\"#c82828\"/></svg>");
    file.close();

    const Pic::Bits bits = Pic::read(path);
    QVERIFY2(!bits.image.isNull(), qPrintable(bits.error));

    QScopedPointer<Doc::Publication> p(blank());
    Doc::PageObject o;
    o.type = Doc::ObjectType::Rectangle;
    o.box = QRectF(40, 40, 120, 60);
    o.fill = Ink::Fill::solid(Colour::rgb(1, 1, 1));
    o.border.name = QStringLiteral("asset:%1").arg(p->addAsset(Pic::toDataUri(bits.image)));
    o.border.width = 10;
    o.border.colour = Colour::none();
    const QString id = p->addObject(o);

    const QImage image = renderObject(p.data(), id, 1.0, 14);
    bool red = false;
    for (int y = 0; y < image.height() && !red; ++y) {
        for (int x = 0; x < image.width() && !red; ++x) {
            const QColor c = image.pixelColor(x, y);
            red = c.red() > 150 && c.green() < 100 && c.blue() < 100;
        }
    }
    QVERIFY(red);
}

// -------------------------------------------------- what the phase was set

void TestColour::aCmykDocumentWithTwoSpotsSeparatesWithNoDrift()
{
    // The task's own "done when": a document authored in CMYK with two spot
    // colours separates correctly with no round-trip drift. Written to a real
    // file, read back, and separated.
    QScopedPointer<Doc::Publication> p(blank());

    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Colour::cmykPercent(20, 30, 80, 10);
    Ink::Spot blue;
    blue.name = QStringLiteral("House Blue");
    blue.alternate = Colour::cmykPercent(100, 60, 0, 10);
    blue.overprint = true;
    p->defineInk(gold);
    p->defineInk(blue);

    Ink::CmsSettings cms;
    cms.primary = Space::Cmyk;
    p->setColourManagement(cms);

    // Four objects: process ink, a tint of one spot, the other spot at full
    // strength, and a gradient between two tints of the first.
    struct Authored
    {
        Colour colour;
        QString id;
    };
    QVector<Authored> authored{
        {Colour::cmykPercent(62, 28, 7, 13), QString()},
        {Colour::spotInk(gold.name, 35), QString()},
        {Colour::spotInk(blue.name), QString()},
        {Colour::cmykPercent(0, 0, 0, 100), QString()},
    };
    for (int i = 0; i < authored.size(); ++i) {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(20, 20 + i * 40, 120, 30);
        o.fill = Ink::Fill::solid(authored[i].colour);
        o.line = Ink::Stroke::solid(Colour::spotInk(blue.name, 60), 1.5);
        authored[i].id = p->addObject(o);
    }
    Doc::PageObject gradient;
    gradient.type = Doc::ObjectType::Rectangle;
    gradient.box = QRectF(20, 200, 120, 30);
    gradient.fill = Ink::Fill::gradient(Ink::FillType::Linear,
                                        Colour::spotInk(gold.name, 10),
                                        Colour::spotInk(gold.name, 90));
    const QString gradientId = p->addObject(gradient);

    // The separation before the file is written.
    const Ink::Context context = p->inkContext();
    QVector<Ink::Separation> before;
    for (const Authored &a : authored)
        before.append(Ink::separate(a.colour, context));

    // Save, and open the saved file rather than the object in memory.
    const QString path = QStringLiteral(PAGEDESIGNER_BINARY_DIR)
        + QStringLiteral("/separation-test.pagc");
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, p.data(), &error), qPrintable(error));

    QScopedPointer<Doc::Publication> read(new Doc::Publication());
    const Doc::PagcFile::ReadResult result = Doc::PagcFile::read(path, read.data());
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.version, Doc::PagcFile::currentVersion());
    QVERIFY(!result.converted);

    // Both inks came back, with their fallbacks and their overprint flag.
    const Ink::Spot *readGold = read->palette().ink(gold.name);
    const Ink::Spot *readBlue = read->palette().ink(blue.name);
    QVERIFY(readGold);
    QVERIFY(readBlue);
    QVERIFY(*readGold == gold);
    QVERIFY(*readBlue == blue);

    // The separation after the round trip, colour for colour and number for
    // number. **No drift**: not "close enough", the same values.
    const Ink::Context readContext = read->inkContext();
    for (int i = 0; i < authored.size(); ++i) {
        const Doc::PageObject *o = read->object(authored[i].id);
        QVERIFY(o);
        const Colour colour = o->fill.colour();
        QVERIFY2(colour == authored[i].colour,
                 qPrintable(QStringLiteral("object %1's colour changed").arg(i)));
        const Ink::Separation now = Ink::separate(colour, readContext);
        QVERIFY2(now == before[i],
                 qPrintable(QStringLiteral("object %1 separated differently").arg(i)));
    }

    // The CMYK object is its own four numbers, exactly as typed.
    const Ink::Separation process = Ink::separate(
        read->object(authored[0].id)->fill.colour(), readContext);
    QCOMPARE(process.plate(QStringLiteral("Cyan")), 0.62);
    QCOMPARE(process.plate(QStringLiteral("Magenta")), 0.28);
    QCOMPARE(process.plate(QStringLiteral("Yellow")), 0.07);
    QCOMPARE(process.plate(QStringLiteral("Black")), 0.13);
    QVERIFY(process.spots.isEmpty());

    // The tinted spot is 65% of its own ink and nothing else.
    const Ink::Separation tinted = Ink::separate(
        read->object(authored[1].id)->fill.colour(), readContext);
    QCOMPARE(tinted.spots.size(), 1);
    QCOMPARE(tinted.spots.first().first, gold.name);
    QCOMPARE(tinted.spots.first().second, 0.65);
    for (double v : tinted.process)
        QCOMPARE(v, 0.0);

    // The gradient's ends and its middle are all that one ink.
    const Ink::Fill readGradient = read->object(gradientId)->fill;
    for (double t : {0.0, 0.5, 1.0}) {
        const Ink::Separation s = Ink::separate(readGradient.colourAt(t), readContext);
        QCOMPARE(s.spots.size(), 1);
        QCOMPARE(s.spots.first().first, gold.name);
        for (double v : s.process)
            QCOMPARE(v, 0.0);
    }

    // And the job as a whole: four process plates — the CMYK object uses all
    // four — plus one for each ink. Six plates, in the order the inks were
    // defined.
    QCOMPARE(read->plates(),
             QStringList({QStringLiteral("Cyan"), QStringLiteral("Magenta"),
                          QStringLiteral("Yellow"), QStringLiteral("Black"), gold.name,
                          blue.name}));

    QFile::remove(path);
}


void TestColour::theDefaultInkSeparatesOntoBlackAlone()
{
    // The near-black everything is drawn in before anybody chooses a colour.
    // It has to be greyscale rather than RGB: `P8`'s preflight correctly
    // reports an RGB colour as foreign in a CMYK job, so an RGB default
    // would open every publication with a warning per text frame — and
    // converting it would make a rich black that no small type should be
    // set in.
    const Ink::Colour ink = Ink::Colour::defaultInk();
    QCOMPARE(ink.space, Ink::Space::Grey);

    const Ink::Separation separation = Ink::separate(ink, Ink::Context());
    QCOMPARE(separation.process[0], 0.0);
    QCOMPARE(separation.process[1], 0.0);
    QCOMPARE(separation.process[2], 0.0);
    QVERIFY(separation.process[3] > 0.8);
    QCOMPARE(separation.spots.size(), 0);

    // And it still looks like the near-black it replaced.
    const QColor shown = Ink::display(ink, Ink::Context()).toRgb();
    QVERIFY(qAbs(qGray(shown.rgb()) - 32) < 16);
}

QTEST_MAIN(TestColour)
#include "tst_colour.moc"

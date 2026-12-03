#include "colour/Cms.h"
#include "colour/Colour.h"
#include "colour/Palette.h"
#include "colour/Pipeline.h"
#include "colour/Scheme.h"

#include <QColorSpace>
#include <QFile>
#include <QJsonDocument>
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

private Q_SLOTS:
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
};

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

QTEST_MAIN(TestColour)
#include "tst_colour.moc"

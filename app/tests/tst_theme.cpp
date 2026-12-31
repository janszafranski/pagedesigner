// The theme guard and the flat guard, as one test executable.
//
// This is the port of `tools/check-theme.py` and `tools/check-flat.py` from
// `just-a-collection-of-apps` that JAN-245 asks for, and it is a port rather
// than a copy for one reason: those two scripts read *Python source* looking
// for colour literals, and this application has no colour literals to find —
// `spec/tokens.json` plus `app/app.qss`'s `@token` substitution mean a surface
// cannot name a colour in the first place. `spec-lint` already fails an
// unresolved or unused token. So the half of those scripts that greps is
// already covered here by construction, and what is left is the half that
// *measures*, which is the half that catches things.
//
// The measuring is done on a **real window**, deliberately and at some cost in
// run time. JAN-218's fault is invisible to a source-reading guard and
// invisible to an offscreen render under Fusion: Jan's Qt style is `darkly`,
// reached through `QT_QPA_PLATFORMTHEME=kde`, and it polishes a palette of its
// own onto the bar `QMainWindow` builds — `#1d2027` fill, `#c2c6d6` text,
// `#b0d281` highlight, measured on his installed build. Only a window built
// under that style, with its pixels read back, can see it. `app/tests/
// CMakeLists.txt` sets the variable for this test alone.
//
// The scheme is read from a committed fixture rather than from Jan's live file,
// through `JUSTA_SCHEME_FILE`. Two reasons: a test that depends on the current
// wallpaper is a test that fails when he changes it, and `scheme-dark.json`
// here is byte-for-byte the roles of his own catppuccin-mocha, so the fixture
// *is* his scheme. `scheme-light.json` is the other arm — the light-desk bug
// from JAN-217 only shows up on a genuinely light palette, which his machine
// never produces.

#include "TestEnvironment.h"

#include "Hints.h"
#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Flat.h"
#include "app/Options.h"
#include "app/SuiteTheme.h"
#include "ui/MainWindow.h"
#include "ui/StudioDock.h"
#include "ui/ModernStyle.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QStatusBar>
#include <QRegularExpression>
#include <QSet>
#include <QPointer>
#include <QToolButton>
#include <QAbstractItemView>
#include <QDockWidget>
#include <QToolBar>
#include <QSettings>
#include <QSignalSpy>
#include <QStyle>
#include <QScopeGuard>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstdio>

namespace {

QString fixture(const QString &name)
{
    return QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/tests/fixtures/") + name;
}

/** The colour the menu bar actually paints, read off a grabbed window.
 *
 *  Not `bar->palette().color(Window)`: that is the number, and JAN-218 is
 *  precisely a case of the number being right while the pixel was wrong —
 *  `darkly` went on painting `#1d2027` with the palette corrected under it. A
 *  few pixels in from the left edge and halfway down, which is bar background
 *  on every menu bar this window builds. */
QColor barPixel(QWidget *window, QMenuBar *bar)
{
    const QImage shot = window->grab().toImage();
    const QPoint p = bar->mapTo(window, QPoint(bar->width() - 8, bar->height() / 2));
    if (!shot.rect().contains(p))
        return {};
    return shot.pixelColor(p);
}

/** `darkly`'s own menu-bar fill, as measured on Jan's installed build. The one
 *  colour this guard knows by heart, because it is the one it is watching for. */
const QColor darklyBar(0x1d, 0x20, 0x27);

/** The least of a checked control that may be glyph rather than plate.
 *
 *  JAN-886's floor, and it is the *absent icon* trip and not a judgement on the
 *  shape — which of the two marks is the dark one is what says block or icon,
 *  and `aCheckedToolIsAnIconAndNotABlock` asks that directly. A 16px two-tone
 *  glyph in a 26px control measures well clear of this on both polarities; the
 *  thing it catches is a pixmap that failed to load, where the control is one
 *  flat plate and every ratio in the case is computed off a single antialiased
 *  pixel at the radius. */
constexpr double MinGlyphShare = 0.04;

/** The rows of @a band in @a shot that have ink on them, as `[first, last]`.
 *
 *  "Ink" is any pixel far enough from @a background to be a glyph rather than
 *  antialiasing against the fill — the text of a menu-bar label, read off the
 *  grabbed window. A row count rather than a rect because the question being
 *  asked of it is vertical: how much air is above the lettering and how much
 *  below.
 *
 *  Returns `{-1, -1}` for a band with nothing on it. */
QPair<int, int> inkRows(const QImage &shot, const QRect &band, const QColor &background)
{
    int first = -1, last = -1;
    for (int y = band.top(); y <= band.bottom(); ++y) {
        for (int x = band.left(); x <= band.right(); ++x) {
            const QColor c = shot.pixelColor(x, y);
            // 24 per channel: a glyph against chrome is a whole tone step
            // away, and the edge pixels of an antialiased stem are not.
            if (qAbs(c.red() - background.red()) > 24
                || qAbs(c.green() - background.green()) > 24
                || qAbs(c.blue() - background.blue()) > 24) {
                if (first < 0)
                    first = y;
                last = y;
                break;
            }
        }
    }
    return {first, last};
}

/** Puts the token table back as the spec states it.
 *
 *  `setScale` and `setMetric` are process-wide, so a case that leaves either
 *  moved would be sizing every window the rest of this executable builds. A
 *  reload rather than a remembered value, because that is what the fresh
 *  process the application starts in actually has. */
struct ScaleGuard
{
    ~ScaleGuard()
    {
        Tokens::setScale(1.0);
        QString error;
        Tokens::load(&error);
    }
};

/** §2 of docs/DESIGN-TOKENS.md, as generated into the compiled spec. */
QJsonArray scaleTable()
{
    QFile f(QStringLiteral(":/spec/tokens.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonArray tables = QJsonDocument::fromJson(f.readAll())
                                  .object()
                                  .value(QStringLiteral("sections"))
                                  .toObject()
                                  .value(QStringLiteral("2"))
                                  .toArray();
    return tables.isEmpty() ? QJsonArray() : tables.first().toArray();
}

/** §3.11 of docs/DESIGN-TOKENS.md for one theme, as generated into the
 *  compiled spec: `--glass-<region>` -> `{tint, resolved, solidity, region}`. */
QJsonObject glassTable(const QString &theme)
{
    QFile f(QStringLiteral(":/spec/tokens.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll())
        .object()
        .value(QStringLiteral("glass"))
        .toObject()
        .value(theme)
        .toObject();
}

/** The layers §3.11 names: the look Jan chose on JAN-1134, built as one sheet
 *  with cards on it, fields on the cards and the desk in place of the sheet,
 *  plus the window's rim and the text glass needs. */
const QStringList glassRegions = {
    QStringLiteral("--glass-sheet"),        QStringLiteral("--glass-desk"),
    QStringLiteral("--glass-panel"),        QStringLiteral("--glass-panel-rim"),
    QStringLiteral("--glass-tab"),          QStringLiteral("--glass-tab-selected"),
    QStringLiteral("--glass-tab-border"),   QStringLiteral("--glass-field"),
    QStringLiteral("--glass-edge"),         QStringLiteral("--glass-text"),
    QStringLiteral("--glass-text-muted"),   QStringLiteral("--glass-text-faint"),
};

double solidity(const QJsonObject &table, const QString &token)
{
    return table.value(token).toObject().value(QStringLiteral("solidity")).toDouble(-1);
}

/** `"24px"` as 24. The spec writes its cells the way a person reads them. */
int pxCell(const QString &cell)
{
    QString digits = cell.trimmed();
    if (digits.endsWith(QLatin1String("px")))
        digits.chop(2);
    return digits.toInt();
}

} // namespace

class TestTheme : public QObject
{
    Q_OBJECT

    // This test's `ENVIRONMENT` is not the shared one — the style overrides are
    // the point of it rather than an inconvenience (app/tests/CMakeLists.txt) —
    // so its default for a bare run is not the shared one either. Without the
    // two below, `./build/app/tests/tst_theme <case>` would come up under Fusion
    // and `theStyleIsDarklyInThisTest` would QSKIP, taking the menu-bar checks
    // it stands in front of with it: better than the silent abort JAN-544 is
    // about, but still not the test `ctest` runs.
public:
    static void initMain()
    {
        TestEnvironment::adopt();
        TestEnvironment::offerDefault("QT_QPA_PLATFORMTHEME", "kde");
        TestEnvironment::offerDefault("QT_STYLE_OVERRIDE", "darkly");
    }

private slots:
    void initTestCase();

    // --- the theme guard: is this Jan's scheme, or a colour we invented?
    void schemeIsRead();
    void schemeIsReadWithoutAHash();
    void aBrokenSchemeIsNotAFault_data();
    void aBrokenSchemeIsNotAFault();
    void windowComesFromSurfaceContainer();
    void polarityIsMeasuredNotNamed();
    void theDesktopsOwnColourFilesAreRead_data();
    void theDesktopsOwnColourFilesAreRead();
    void anExactColourNameBeatsASuffixedOne();
    void anUnreadableDesktopIsNotADarkOne();
    void anOverrideMirrorsRatherThanInvents();
    void aMirroredColourStillCompares();
    void aMirroredAccentIsTheSchemesOwnInversePrimary_data();
    void aMirroredAccentIsTheSchemesOwnInversePrimary();
    void theWorkKeepsTheSpecsColours();
    void anOverrideCannotInventAToken();
    void theModeIsRememberedAcrossLaunches();
    void theColourSchemeModeIsReadAndWrittenInTheSuitesOwnSpelling();

    // --- the flat guard, solid mode: tone steps, and nothing but tone steps.
    // Every case in this group measures the window as it is with glass off,
    // which is the default and the only mode any picture of it is taken in
    // (docs/DESIGN-TOKENS.md §1 rule 2). The first case proves that is the
    // mode they are measuring.
    void theWindowIsSolidWhileGlassIsOff();
    void theLadderSeparates_data();
    void theLadderSeparates();
    void theLaddersBottomRungHasSomewhereToBe_data();
    void theLaddersBottomRungHasSomewhereToBe();
    void aSchemeAboveTheFloorIsNotMovedAtAll_data();
    void aSchemeAboveTheFloorIsNotMovedAtAll();
    void theDeskIsMeasuredAgainstThePage_data();
    void theDeskIsMeasuredAgainstThePage();
    void chromeHasNoGradient_data();
    void chromeHasNoGradient();
    void noControlIsOutlinedAtRest();
    void aFieldIsToldFromItsPanelByItsFill_data();
    void aFieldIsToldFromItsPanelByItsFill();
    void theSeamReadsOnTheSpecsOwnThemes();
    void theIconBarsAreTheirOwnSurface_data();
    void theIconBarsAreTheirOwnSurface();
    void theRestOfTheChromeJanNamedIsTheSameGrey();
    void aStudioPanelIsTheStatusBarsColour_data();
    void aStudioPanelIsTheStatusBarsColour();
    void theSelectedFillCarriesInkThatReadsOnIt_data();
    void theSelectedFillCarriesInkThatReadsOnIt();
    void theSelectedInkIsNotPickedByLightness();
    void aCheckedPlateIsNotAHoleInTheBar_data();
    void aCheckedPlateIsNotAHoleInTheBar();
    void aPlateTheSchemesOwnHighlightCanCarryIsLeftAlone();
    void aPillIsAsRoundAsItsBoxGoes();
    void theThreeBuildsShareOneRadiusVocabulary();
    void listsAreOneColourTheirWholeLength();

    // --- glass mode: the rules §3.11 states, read from the table. The cases
    // that measure the see-through window itself are in tst_glass.
    void theGlassTableHasEveryRegion_data();
    void theGlassTableHasEveryRegion();
    void theGlassTableIsJansChosenLook_data();
    void theGlassTableIsJansChosenLook();
    void glassTextIsReadableOnLightGlass();
    void thePageIsNeverGlass();
    void aFieldIsMoreSolidThanThePanelItSitsIn_data();
    void aFieldIsMoreSolidThanThePanelItSitsIn();
    void theDeskIsFrostedMoreHeavilyByBeingMoreSolid_data();
    void theDeskIsFrostedMoreHeavilyByBeingMoreSolid();
    void theGlassTokensNeverReachTheColourTable();

    // --- the scale: §14.26's two metrics, and whether they reach a pixel
    void theScaleTableIsWhatPxActuallyDoes();
    void aScaleOfOneMovesNothing();
    void theIconSizePreferenceReplacesTheToken();
    void aPreferenceCannotInventAMetric();
    void anIconsOnePixelLineIsOnePixelAtEveryIconSize_data();
    void anIconsOnePixelLineIsOnePixelAtEveryIconSize();

    // --- the real window, under Jan's own style
    void theStyleIsDarklyInThisTest();
    void theMenuBarFollowsTheScheme_data();
    void theMenuBarFollowsTheScheme();
    void appearanceOffersThreeModes();
    void theBarsToggleIsAtTheEndOfTheMenuBar();
    void aCheckedToolIsAnIconAndNotABlock_data();
    void aCheckedToolIsAnIconAndNotABlock();
    void theChromeTextIsTheSpecsSizeAndNotTheDesktops();
    void theMenuBarsItemsAreCentredInIt();
    void theScaleReachesTheWindowsOwnRegions();
    void theBarsToggleCyclesTheModeAndFollowsTheMenu();
    void theBarsToggleIsNeverCutShortWhenItsWordGrows();
    void aWallpaperChangeRepaintsAnOpenWindow();
    void iconsAlreadyOnTheWindowFollowALightDarkSwitch();
    void aSwitchedWindowLooksLikeOneOpenedInThatMode_data();
    void aSwitchedWindowLooksLikeOneOpenedInThatMode();
    void theStudioTabsAreBookTabsInEitherMode_data();
    void theStudioTabsAreBookTabsInEitherMode();
    void theSchemeIsSharedWithTheRestOfTheCollectionInBothDirections();
    void anOlderPreferenceDoesNotDragTheCollection();

private:
    /** A scheme fixture copied into a writable path, so
     *  `aWallpaperChangeRepaintsAnOpenWindow` can rewrite it the way matugen
     *  does — temp file, renamed over the top — without touching the
     *  repository. */
    void stage(const QString &fixtureName);

    QTemporaryDir m_dir;
    QString m_live;
    /** The collection's shared mode file, for this run only — see
     *  `initTestCase`. */
    QString m_themeFile;
    /** The platform style's name, captured before any stylesheet exists.
     *
     *  It has to be captured rather than asked for later: once a stylesheet is
     *  set Qt wraps the style in a QStyleSheetStyle whose `name()` is empty, and
     *  there is no public way back down to the real one. Asking after the first
     *  `setStyleSheet` gets `""`, which is not `darkly` and would skip every
     *  check below — a guard turning itself off, quietly, in the one place that
     *  looks like a safety net. */
    QString m_style;
};

void TestTheme::initTestCase()
{
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    QVERIFY2(Hints::load(&error), qPrintable(error));
    QVERIFY(m_dir.isValid());

    // The theme override is remembered in a file shared with the whole
    // collection, and this test writes it. It is resolved from `$HOME` and not
    // from `XDG_DATA_HOME` — deliberately, because the seven Python
    // applications resolve it that way (JAN-309, `SuiteTheme.h`) — so pointing
    // the XDG tree somewhere temporary is no longer enough to keep this run out
    // of it: without the override below, the suite would set the colour scheme
    // of every "just a..." window on the machine it is running on.
    m_themeFile = m_dir.filePath(QStringLiteral("justapps/theme.json"));
    qputenv("JUSTA_THEME_FILE", m_themeFile.toUtf8());
    // The directory, now, because several cases below write the shared file
    // directly with QFile to play the part of another application. Only
    // `SuiteTheme::write` creates it, so without this they pass in a whole run —
    // after some earlier case has written through `setMode` — and fail run on
    // their own, which is the worst of both. `write` creating the directory is
    // still covered, by the spelling case's own `spelling/` path.
    QVERIFY(QDir().mkpath(QFileInfo(m_themeFile).absolutePath()));
    // The data and state roots as well, which is not about the theme file: the
    // window this test builds has recovery copies and a scheme file of its own
    // to resolve, and neither belongs in Jan's.
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_STATE_HOME", m_dir.filePath(QStringLiteral("state")).toUtf8());
    // And the `theme` preference is that file's shadow, so this run writes
    // `PAGEdesigner.conf` too. Redirected through QSettings::setPath rather
    // than by moving `XDG_CONFIG_HOME`, which would be the obvious way and is
    // the wrong one *here*: this test's whole point is a real window under
    // Jan's own style, and `XDG_CONFIG_HOME` is where the platform theme reads
    // `kdeglobals` and fontconfig reads its user configuration from. Moving it
    // would change what this window is painted and typeset with in order to
    // relocate one settings file. The organisation and application names are
    // the ones `main()` sets, because the point is to write the file the
    // application writes.
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    // NativeFormat, and the distinction is the whole of it. On Unix the native
    // format *behaves* as the ini one — same parser, same file — but
    // `setPath`'s registry is keyed on the format enum, so redirecting
    // `IniFormat` leaves `QSettings()` resolving from `XDG_CONFIG_HOME` exactly
    // as before, and writes Jan's own file while looking redirected. (It is not
    // even the same name: `IniFormat` would write `PAGEdesigner.ini`.)
    // `Options.cpp`'s `openSettings()` default-constructs, which is
    // `NativeFormat`, so that is the key to move. `tst_window` redirects
    // `IniFormat` and is still safe, for two reasons this test cannot borrow:
    // it also calls `setDefaultFormat(IniFormat)`, which makes the
    // default-constructed QSettings an ini one, and it runs under
    // `justapagecreator-test`/`PAGEdesigner-test` rather than the real names.
    // This test wants the real names — the point is the file the application
    // writes — so moving the native key is what is left.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       m_dir.filePath(QStringLiteral("config")));
    // Asserted rather than assumed: if the redirect ever stopped working, this
    // run would quietly rewrite Jan's own preferences file instead.
    QVERIFY2(App::preferencesPath().startsWith(m_dir.path()),
             qPrintable(App::preferencesPath()));
    // A session that exports either of these pins the mode for the run, which
    // would leave half of this test following nothing. Jan's does not today,
    // but a guard that only works in one session is not a guard.
    qunsetenv("PAGEDESIGNER_THEME");
    qunsetenv("JUSTA_THEME");

    m_live = m_dir.filePath(QStringLiteral("scheme.json"));
    qputenv("JUSTA_SCHEME_FILE", m_live.toUtf8());

    // Before ModernStyle::install() and before any stylesheet: see m_style.
    m_style = QApplication::style()->name();

    ModernStyle::install();
}

void TestTheme::stage(const QString &fixtureName)
{
    QFile::remove(m_live);
    QVERIFY2(QFile::copy(fixture(fixtureName), m_live),
             qPrintable(QStringLiteral("cannot stage %1").arg(fixtureName)));
}

// ----------------------------------------------------------- the theme guard

void TestTheme::schemeIsRead()
{
    const DesktopTheme::Scheme s = DesktopTheme::readScheme(fixture(QStringLiteral(
        "scheme-dark.json")));
    QVERIFY(!s.isEmpty());

    // 110 roles is caelestia's own count, and it is asserted rather than
    // sampled: a reader that silently dropped the ones it did not recognise
    // would pass every colour assertion below and still be wrong the day a
    // role this file does not use becomes one it does.
    QCOMPARE(s.roles.size(), 110);
    QCOMPARE(s.statedMode, QStringLiteral("dark"));
    QCOMPARE(s.roles.value(QStringLiteral("surfaceContainer")), QColor(0x0d, 0x0d, 0x0d));
    QCOMPARE(s.roles.value(QStringLiteral("background")), QColor(0x00, 0x00, 0x00));
}

void TestTheme::schemeIsReadWithoutAHash()
{
    // caelestia writes `0d0d0d`, not `#0d0d0d`. QColor rejects the first, so a
    // reader that handed the string straight over would come back empty — and
    // empty is the same answer as "no such file", which is not a fault. That is
    // how this would fail silently rather than loudly.
    const QString path = m_dir.filePath(QStringLiteral("bare.json"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(R"({"mode":"dark","colours":{"surfaceContainer":"0d0d0d","onSurface":"ffffff"}})");
    f.close();

    const DesktopTheme::Scheme s = DesktopTheme::readScheme(path);
    QCOMPARE(s.roles.value(QStringLiteral("surfaceContainer")), QColor(0x0d, 0x0d, 0x0d));
}

void TestTheme::aBrokenSchemeIsNotAFault_data()
{
    QTest::addColumn<QByteArray>("body");
    QTest::newRow("not json") << QByteArray("wallpaper");
    QTest::newRow("not an object") << QByteArray("[1,2,3]");
    QTest::newRow("no colours") << QByteArray(R"({"mode":"dark"})");
    QTest::newRow("colours are not strings") << QByteArray(R"({"colours":{"surface":7}})");
    QTest::newRow("colours are not colours") << QByteArray(R"({"colours":{"surface":"zz"}})");
}

void TestTheme::aBrokenSchemeIsNotAFault()
{
    // Every one of these is an ordinary situation on another machine rather
    // than something to put a dialog in front of Jan about: the answer is
    // "nothing to follow", and the platform default stands.
    QFETCH(QByteArray, body);
    const QString path = m_dir.filePath(QStringLiteral("broken.json"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(body);
    f.close();
    QVERIFY(DesktopTheme::readScheme(path).isEmpty());

    QVERIFY(DesktopTheme::readScheme(m_dir.filePath(QStringLiteral("absent.json")))
                .isEmpty());
}

void TestTheme::windowComesFromSurfaceContainer()
{
    // JAN-208, and the whole reason the role table is not the obvious one.
    // Material You's `background` is the backdrop *behind* everything; mapping
    // it onto Qt's Window left nothing under it on Jan's scheme, whose
    // `background` is pure #000000, so the canvas desk and the dock beside it
    // came out one unbroken black field. `background` is where the desk rung
    // comes from, which is the next test.
    const DesktopTheme::Scheme s = DesktopTheme::readScheme(fixture(QStringLiteral(
        "scheme-dark.json")));
    bool ok = false;
    const QPalette pal = DesktopTheme::paletteFromScheme(s, &ok);
    QVERIFY(ok);
    QCOMPARE(pal.color(QPalette::Window), QColor(0x0d, 0x0d, 0x0d));
    QCOMPARE(pal.color(QPalette::WindowText), QColor(0xe5, 0xe1, 0xe7));

    // Base steps *toward* the text from the new Window, so a field sits on its
    // panel rather than receding behind it. `surface` and `surfaceContainerLow`
    // were both measured on JAN-208 and both go the wrong way.
    QCOMPARE(pal.color(QPalette::Base), QColor(0x14, 0x14, 0x14));
    QVERIFY(Flat::lstar(pal.color(QPalette::Base))
            > Flat::lstar(pal.color(QPalette::Window)));

    // A scheme with no window colour at all is the one case there is no palette
    // to build, because every tone here is hung off that role.
    DesktopTheme::Scheme bare;
    bare.roles.insert(QStringLiteral("primary"), QColor(Qt::red));
    DesktopTheme::paletteFromScheme(bare, &ok);
    QVERIFY(!ok);
}

void TestTheme::polarityIsMeasuredNotNamed()
{
    // A scheme called catppuccin-mocha is not dark because of what it is
    // called; it is dark because its background is #000000.
    QVERIFY(DesktopTheme::isDark(QColor(0x0d, 0x0d, 0x0d)));
    QVERIFY(!DesktopTheme::isDark(QColor(0xfb, 0xeb, 0xe1)));

    // And the name is ignored even when it disagrees: `mode` in the file is
    // advisory, the window colour decides.
    const QString path = m_dir.filePath(QStringLiteral("lying.json"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(R"({"mode":"light","colours":{"surfaceContainer":"0d0d0d","onSurface":"ffffff"}})");
    f.close();
    const DesktopTheme::Scheme s = DesktopTheme::readScheme(path);
    QCOMPARE(s.statedMode, QStringLiteral("light"));
    bool ok = false;
    QVERIFY(DesktopTheme::isDark(
        DesktopTheme::paletteFromScheme(s, &ok).color(QPalette::Window)));
}

void TestTheme::theDesktopsOwnColourFilesAreRead_data()
{
    QTest::addColumn<QString>("tree");
    QTest::addColumn<QColor>("gtk");
    QTest::addColumn<QColor>("kde");
    QTest::addColumn<bool>("dark");

    // Jan's own shape, and the case this guard was written for (JAN-469). His
    // `gtk-4.0/gtk.css` is twenty-one bytes of `@import 'colors.css';`, and
    // every one of the 84 defines in the file it imports is `*_breeze`-suffixed
    // — so before this both halves of the chain returned nothing on his
    // machine and `resolve()` fell through to its dark default. It agreed with
    // his dark desktop by luck, which is why nothing caught it.
    QTest::newRow("breeze dark, as Jan's desktop writes it")
        << QStringLiteral("desktop-breeze-dark") << QColor(0x1d, 0x20, 0x27)
        << QColor(0x1d, 0x20, 0x27) << true;

    // The negative control, and the reason this is a test rather than a
    // screenshot. A desktop declaring a light window has to come back light
    // from *both* readers; the failure this replaces was invisible precisely
    // because a dark answer is also what a reader that reads nothing gives.
    QTest::newRow("breeze light — a light desktop stays light")
        << QStringLiteral("desktop-breeze-light") << QColor(0xef, 0xf0, 0xf1)
        << QColor(0xef, 0xf0, 0xf1) << false;

    // The spellings that already worked, kept so the work above cannot quietly
    // cost us them: a plain `window_bg_color` in gtk.css itself, and the
    // decimal triple KDE writes.
    QTest::newRow("matugen's own gtk.css and a decimal kdeglobals")
        << QStringLiteral("desktop-matugen-dark") << QColor(0x13, 0x13, 0x17)
        << QColor(32, 35, 38) << true;
}

/** Both colour sources, against trees shaped like Jan's real `~/.config-ii`.
 *
 *  `resolve()` is deliberately not what is driven here. It cannot tell "this
 *  desktop is dark" from "this desktop was unreadable, and dark is the
 *  default" — on JAN-469 a fixture declaring a **pure white** window rendered
 *  byte-identical to the dark one, five runs out of five — so a guard at that
 *  level passes while the readers below it are blind. These assert the colour
 *  each file actually yields. */
void TestTheme::theDesktopsOwnColourFilesAreRead()
{
    QFETCH(QString, tree);
    QFETCH(QColor, gtk);
    QFETCH(QColor, kde);
    QFETCH(bool, dark);

    const QString root = fixture(tree);
    QCOMPARE(DesktopTheme::gtkWindowBackground(root), gtk);
    QCOMPARE(DesktopTheme::kdeWindowBackground(root), kde);

    // The property the application actually depends on: each source, on its
    // own, puts the polarity the right way up. Asserted per reader rather than
    // once off the chain, so a regression in the second one cannot hide behind
    // the first still answering.
    QCOMPARE(DesktopTheme::isDark(DesktopTheme::gtkWindowBackground(root)), dark);
    QCOMPARE(DesktopTheme::isDark(DesktopTheme::kdeWindowBackground(root)), dark);
}

/** An `@import` is a set of defaults, and a suffix is a fallback.
 *
 *  Two orderings in one tree, both of which a desktop can present: `gtk.css`
 *  states `window_bg_color #ffffff` *and* imports a file stating
 *  `window_bg_color #000000` beside a suffixed `theme_bg_color_breeze`. The
 *  white wins on both counts — the importing file overrides what it imports,
 *  and an exact name is preferred to a namespaced one — so a desktop that
 *  writes both is read the way it meant to be. Were either rule the other way
 *  round this tree would come back dark. */
void TestTheme::anExactColourNameBeatsASuffixedOne()
{
    QCOMPARE(DesktopTheme::gtkWindowBackground(fixture(QStringLiteral("desktop-both-names"))),
             QColor(0xff, 0xff, 0xff));
}

/** Nothing there is reported as nothing, not as a colour.
 *
 *  The distinction is load-bearing: `desktopPolarity` only clears `*known`
 *  when every source returns an invalid colour, and that is what lets
 *  `resolve()` say "leave Qt's palette alone" instead of inventing one. A
 *  reader that returned a default on a missing file would make a machine with
 *  no GTK and no KDE indistinguishable from Jan's. */
void TestTheme::anUnreadableDesktopIsNotADarkOne()
{
    const QString empty = m_dir.filePath(QStringLiteral("no-desktop-here"));
    QVERIFY(QDir().mkpath(empty));
    QVERIFY(!DesktopTheme::gtkWindowBackground(empty).isValid());
    QVERIFY(!DesktopTheme::kdeWindowBackground(empty).isValid());

    // And a gtk.css whose import does not resolve is the same answer, rather
    // than a crash or a hang — the case a half-installed theme leaves behind.
    const QString dangling = m_dir.filePath(QStringLiteral("dangling/gtk-4.0"));
    QVERIFY(QDir().mkpath(dangling));
    QFile f(dangling + QStringLiteral("/gtk.css"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("@import 'nowhere.css';");
    f.close();
    QVERIFY(!DesktopTheme::gtkWindowBackground(m_dir.filePath(QStringLiteral("dangling")))
                 .isValid());
}

void TestTheme::anOverrideMirrorsRatherThanInvents()
{
    // Jan asking for a light app on his dark desktop: mirroring lightness
    // mirrors luminance, so a contrast pair the scheme designed stays a
    // contrast pair instead of being replaced by a colour we made up.
    const QColor primary(0xc2, 0xc1, 0xff);
    const QColor onPrimary(0x2a, 0x2a, 0x60);
    const QColor m1 = DesktopTheme::mirror(primary);
    const QColor m2 = DesktopTheme::mirror(onPrimary);

    // The turn is in L*: what was dL* 80 up the range is dL* 80 down it.
    QVERIFY2(std::fabs(Flat::lstar(m1) - (100.0 - Flat::lstar(primary))) < 0.6,
             qPrintable(QStringLiteral("L* %1 mirrored to %2")
                            .arg(Flat::lstar(primary), 0, 'f', 2)
                            .arg(Flat::lstar(m1), 0, 'f', 2)));
    // And the hue survives it. Read in HSL because that is what QColor offers,
    // and the turn is in L*a*b*, so the two disagree by a few degrees on a
    // colour this saturated — the claim is "the same blue", not an identity.
    QVERIFY2(std::abs(m1.hslHue() - primary.hslHue()) <= 15,
             qPrintable(QStringLiteral("hue %1 mirrored to %2")
                            .arg(primary.hslHue())
                            .arg(m1.hslHue())));

    // And the pair is still a pair: it was light-on-dark, it is now
    // dark-on-light, and the separation survived.
    QVERIFY(Flat::lstar(primary) > Flat::lstar(onPrimary));
    QVERIFY(Flat::lstar(m1) < Flat::lstar(m2));
    QVERIFY(Flat::dl(m1, m2) > 20.0);

    // Mirroring twice is the identity, give or take the rounding to bytes.
    QVERIFY(Flat::dl(DesktopTheme::mirror(m1), primary) < 1.0);

    // JAN-461, and the reason this is in L*a*b* rather than in HSL. Jan's
    // accent is a pale periwinkle; HSL mirrored it to `#00003e`, which is the
    // right hue and the right chroma in bytes and is a black to look at. It
    // was his light window's selection, focus ring, checked tool and half its
    // icons — the "black bits carried over from the dark mode". A mirrored
    // accent has to still be a colour.
    QVERIFY2(Flat::lstar(m1) > 12.0,
             qPrintable(QStringLiteral("the mirrored accent %1 is L* %2 — a black, "
                                       "not a navy")
                            .arg(m1.name())
                            .arg(Flat::lstar(m1), 0, 'f', 2)));
    QVERIFY2(m1.saturation() < 255,
             "a pale tint mirrored to a fully saturated shade is the HSL fault");

    // A neutral is a neutral on both sides of the turn, which is what keeps
    // the grey ladder — nearly all of the chrome — where it was.
    const QColor grey = DesktopTheme::mirror(QColor(0x0d, 0x0d, 0x0d));
    QVERIFY(std::abs(grey.red() - grey.green()) <= 1);
    QVERIFY(std::abs(grey.green() - grey.blue()) <= 1);
    QVERIFY(Flat::lstar(grey) > 90.0);
}

void TestTheme::aMirroredAccentIsTheSchemesOwnInversePrimary_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::addColumn<int>("mode");
    QTest::addColumn<QString>("want");
    QTest::newRow("mocha, light") << QStringLiteral("scheme-dark.json")
                                  << int(DesktopTheme::Mode::Light) << QStringLiteral("#595992");
    QTest::newRow("light desktop, dark") << QStringLiteral("scheme-light.json")
                                         << int(DesktopTheme::Mode::Dark)
                                         << QStringLiteral("#ffb77a");
}

// JAN-982, Sites-1: "the light highlight is dark blue, not the system colour".
// The mirror turned mocha's `primary` into `#252c5d`, L* 20. The highlight on
// the other polarity is the scheme's own `inversePrimary`, and the ink on it
// is one that reads.
void TestTheme::aMirroredAccentIsTheSchemesOwnInversePrimary()
{
    QFETCH(QString, fixtureName);
    QFETCH(int, mode);
    QFETCH(QString, want);
    stage(fixtureName);

    const DesktopTheme::Resolved r = DesktopTheme::resolve(DesktopTheme::Mode(mode));
    QVERIFY(r.havePalette);
    QVERIFY(r.source.endsWith(QStringLiteral("(mirrored)")));
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
        QCOMPARE(r.palette.color(group, QPalette::Highlight).name(), want);
        QCOMPARE(r.palette.color(group, QPalette::Link).name(), want);
        const double ratio = Flat::contrast(r.palette.color(group, QPalette::Highlight),
                                            r.palette.color(group, QPalette::HighlightedText));
        QVERIFY2(ratio >= Flat::InkMinContrast,
                 qPrintable(QStringLiteral("ink on the highlight is %1:1").arg(ratio, 0, 'f', 2)));
    }
    // Disabled's Highlight is a surface role and stays mirrored.
    QVERIFY(r.palette.color(QPalette::Disabled, QPalette::Highlight).name() != want);
    // And the accent the sheet is built from is that colour.
    QCOMPARE(DesktopTheme::overridesFor(r.palette).value(QStringLiteral("accent")).name(), want);
}

void TestTheme::aMirroredColourStillCompares()
{
    // A regression test for the guard rather than for the window, and it is
    // here because the menu-bar guard's own negative control found it.
    //
    // QColor's `operator==` compares the *spec* as well as the channels, so a
    // colour built with `setHsl` is not equal to the identical colour built
    // with `setRgb` — they print the same and compare different. `mirror` is
    // the only place here that builds a colour in HSL, so every mirrored
    // palette compared unequal to the identical palette read back off a
    // widget. The guard failed on two rows while printing two colours that
    // read the same, which is the most expensive kind of false negative: it
    // looks like the fault it is hunting.
    const QColor hsl = DesktopTheme::mirror(QColor(0x0d, 0x0d, 0x0d));
    QCOMPARE(hsl.spec(), QColor::Rgb);
    QCOMPARE(hsl, QColor(hsl.name()));

    // And through a whole palette, which is how it actually arrives.
    bool ok = false;
    const QPalette mirrored = DesktopTheme::mirrorPalette(DesktopTheme::paletteFromScheme(
        DesktopTheme::readScheme(fixture(QStringLiteral("scheme-dark.json"))), &ok));
    QVERIFY(ok);
    for (const auto role : {QPalette::Window, QPalette::WindowText, QPalette::Highlight,
                            QPalette::HighlightedText, QPalette::Base})
        QCOMPARE(mirrored.color(role).spec(), QColor::Rgb);
}

void TestTheme::theWorkKeepsTheSpecsColours()
{
    // Spec R10, and the line this whole override layer is drawn along: flatten
    // the window, never the work. A publication has to look the same on Jan's
    // machine as it does on the printer's, so paper is white here whatever his
    // wallpaper is doing, and a guide is the guide colour.
    const DesktopTheme::Scheme s = DesktopTheme::readScheme(fixture(QStringLiteral(
        "scheme-dark.json")));
    bool ok = false;
    const QHash<QString, QColor> over =
        DesktopTheme::overridesFor(DesktopTheme::paletteFromScheme(s, &ok));
    QVERIFY(ok);
    QVERIFY(!over.isEmpty());

    for (const QString &work : {QStringLiteral("page"), QStringLiteral("page-inactive"),
                                QStringLiteral("guide"), QStringLiteral("guide-margin"),
                                QStringLiteral("guide-bleed"), QStringLiteral("handle-fill"),
                                QStringLiteral("handle-stroke"), QStringLiteral("node-sharp"),
                                QStringLiteral("node-smooth"), QStringLiteral("baseline"),
                                QStringLiteral("mark-registration"),
                                QStringLiteral("mark-overprint"),
                                QStringLiteral("master-tint"), QStringLiteral("fill-path")})
        QVERIFY2(!over.contains(work),
                 qPrintable(QStringLiteral("--%1 is document content and must not "
                                           "follow the wallpaper").arg(work)));

    // The chrome, on the other hand, must all be in there: a surface left out
    // is a surface that stays on the spec's grey while everything around it
    // moves, which is the single-token version of the fault JAN-206 fixed.
    for (const QString &chrome :
         {QStringLiteral("surface-chrome"), QStringLiteral("surface-panel"),
          QStringLiteral("surface-toolbar"),
          QStringLiteral("surface-field"), QStringLiteral("surface-raised"),
          QStringLiteral("surface-sunken"), QStringLiteral("surface-hover"),
          QStringLiteral("surface-active"), QStringLiteral("text"),
          QStringLiteral("text-muted"), QStringLiteral("text-faint"),
          QStringLiteral("border"), QStringLiteral("border-subtle"),
          QStringLiteral("border-strong"), QStringLiteral("border-hard"),
          QStringLiteral("accent"), QStringLiteral("pasteboard")})
        QVERIFY2(over.contains(chrome),
                 qPrintable(QStringLiteral("--%1 is chrome and must follow the scheme")
                                .arg(chrome)));

    // Paper itself is unchanged under the override — read through `Tokens`,
    // which is what every call site actually asks.
    Tokens::setOverrides(over);
    QCOMPARE(Tokens::colour(QStringLiteral("page")), QColor(Qt::white));
    // The chrome's own L0. #1a1a1a and not the fixture's #0d0d0d window since
    // JAN-511: that window is L* 3.64, under `Flat::LadderMinLStar`, so the
    // ladder's base is lifted one step off it and every rung counts from there.
    // The pair of lines is the point — the work is pinned to a literal and the
    // chrome is pinned to the scheme's own arithmetic.
    QCOMPARE(Tokens::colour(QStringLiteral("surface-chrome")), QColor(0x1a, 0x1a, 0x1a));
    Tokens::clearOverrides();
    QVERIFY(Tokens::overrides().isEmpty());

    // And the other arm of the same claim, pinned to the byte: the light
    // fixture's window is L* 93.5, nowhere near `Flat::LadderMinLStar`, so its
    // L0 is `surfaceContainer` itself and JAN-511 moved nothing at all. The
    // figure above is what the floor is *for*; this one is what it must not
    // touch, and the two together are the pair JAN-471 was argued on.
    bool lightOk = false;
    const QHash<QString, QColor> light = DesktopTheme::overridesFor(
        DesktopTheme::paletteFromScheme(
            DesktopTheme::readScheme(fixture(QStringLiteral("scheme-light.json"))),
            &lightOk));
    QVERIFY(lightOk);
    Tokens::setOverrides(light);
    QCOMPARE(Tokens::colour(QStringLiteral("surface-chrome")), QColor(0xfb, 0xeb, 0xe1));
    Tokens::clearOverrides();
}

void TestTheme::anOverrideCannotInventAToken()
{
    // The override re-colours the window; it does not extend the vocabulary.
    // Without this, a typo in the mapping table would add `--surfce-panel` to
    // the table and the real token would go on wearing the spec's grey — and
    // `spec-lint`, which checks the *spec* against the document, would see
    // nothing wrong.
    QHash<QString, QColor> bad;
    bad.insert(QStringLiteral("surface-panel"), QColor(Qt::red));
    bad.insert(QStringLiteral("surfce-panel"), QColor(Qt::green));
    Tokens::setOverrides(bad);
    QCOMPARE(Tokens::overrides().size(), 1);
    QVERIFY(Tokens::overrides().contains(QStringLiteral("surface-panel")));
    Tokens::clearOverrides();
}

void TestTheme::theModeIsRememberedAcrossLaunches()
{
    // The file is the suite's, not this application's: Jan choosing Dark in
    // DRAWartist is Dark here too, for the same reason the recents list is one
    // list. `initTestCase` has pointed `JUSTA_THEME_FILE` at a temporary
    // directory, so this is not his real choice being rewritten.
    DesktopTheme::setMode(DesktopTheme::Mode::Dark);
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);

    const QString path = SuiteTheme::path();
    QFile f(path);
    QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
    QCOMPARE(QJsonDocument::fromJson(f.readAll())
                 .object()
                 .value(QStringLiteral("mode"))
                 .toString(),
             QStringLiteral("dark"));

    // And it round-trips through the same strings the suite writes, so neither
    // application can write a file the other cannot read.
    for (const auto m : {DesktopTheme::Mode::Auto, DesktopTheme::Mode::Light,
                         DesktopTheme::Mode::Dark})
        QCOMPARE(DesktopTheme::modeFromKey(DesktopTheme::modeKey(m)), m);

    // An unknown key is `auto`, not a crash and not the last thing written:
    // following the desktop is the default, including the default for nonsense.
    QCOMPARE(DesktopTheme::modeFromKey(QStringLiteral("mocha")),
             DesktopTheme::Mode::Auto);

    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
}

void TestTheme::theColourSchemeModeIsReadAndWrittenInTheSuitesOwnSpelling()
{
    // Where the file is, before what is in it. It is expanded from `$HOME` the
    // way the seven Python applications expand it, and *not* through
    // `XDG_DATA_HOME`: going through the data root is more correct in the
    // abstract and silently stops sharing the file on a session that moves it —
    // which is Jan's session, and which is the whole point of JAN-309.
    const QByteArray overrideWas = qgetenv("JUSTA_THEME_FILE");
    const QByteArray dataWas = qgetenv("XDG_DATA_HOME");
    const QString literal =
        QDir(QDir::homePath()).filePath(QStringLiteral(".local/share/justapps/theme.json"));
    qunsetenv("JUSTA_THEME_FILE");
    QCOMPARE(SuiteTheme::path(), literal);
    qputenv("XDG_DATA_HOME", "/nonexistent/jan-309");
    QCOMPARE(SuiteTheme::path(), literal);
    qputenv("XDG_DATA_HOME", dataWas);

    // The rest on a file of this case's own, because the first assertion below
    // is about there not being one yet.
    const QString file = m_dir.filePath(QStringLiteral("spelling/theme.json"));
    qputenv("JUSTA_THEME_FILE", file.toUtf8());
    QCOMPARE(SuiteTheme::path(), file);

    // No file is "the suite has no opinion", which is a different answer from
    // `auto` — "follow the desktop" — and the callers rely on the difference: a
    // machine with no suite installed must fall back to our own `theme`
    // preference rather than be forced to auto.
    QVERIFY(!SuiteTheme::read().has_value());

    const auto modeInFile = [&file] {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly))
            return QStringLiteral("<absent>");
        return QJsonDocument::fromJson(f.readAll())
            .object()
            .value(QStringLiteral("mode"))
            .toString();
    };

    struct Case
    {
        DesktopTheme::Mode mode;
        const char *theirs;     // the shared file's spelling
        const char *preference; // and `PAGEdesigner.conf`'s
    };
    // `auto` is the one that can go wrong silently in both directions: their
    // reader falls back to it for a mode it does not recognise, so a spelling
    // mistake here would set the whole collection back to following the desktop
    // and nothing would fail. Hence the bytes rather than a round trip through
    // our own reader, which would accept a spelling theirs does not.
    for (const Case &c : {Case{DesktopTheme::Mode::Auto, "auto", "system"},
                          Case{DesktopTheme::Mode::Light, "light", "light"},
                          Case{DesktopTheme::Mode::Dark, "dark", "dark"}}) {
        QVERIFY(SuiteTheme::write(c.mode));
        QCOMPARE(modeInFile(), QString::fromLatin1(c.theirs));
        const std::optional<DesktopTheme::Mode> back = SuiteTheme::read();
        QVERIFY2(back.has_value(), c.theirs);
        QCOMPARE(*back, c.mode);

        // And the other half of the mapping, which is this build's own trap:
        // the preference says "system" where the collection says `auto`, so a
        // preference key written into the shared file would read as nonsense to
        // the other seven — and they would fall back to auto.
        QCOMPARE(DesktopTheme::preferenceKey(c.mode), QString::fromLatin1(c.preference));
        QCOMPARE(DesktopTheme::modeFromPreference(QString::fromLatin1(c.preference)), c.mode);
    }

    // Writing the mode that is already there does not touch the file: this is a
    // file seven other applications read, and a window repainting itself in the
    // scheme it is already in has no business rewriting it.
    QVERIFY(SuiteTheme::write(DesktopTheme::Mode::Dark));
    const QDateTime stamp = QFileInfo(file).lastModified();
    QTest::qWait(20);
    QVERIFY(SuiteTheme::write(DesktopTheme::Mode::Dark));
    QCOMPARE(QFileInfo(file).lastModified(), stamp);

    // A mode none of the three — a hand-edited file, or a later version of the
    // suite — and a file that is not JSON at all are both "no opinion", not a
    // scheme. Falling back to our own preference is right; inventing light is
    // not.
    for (const QByteArray &body :
         {QByteArrayLiteral("{\"mode\": \"midnight\"}"), QByteArrayLiteral("{not json"),
          QByteArrayLiteral("[1,2,3]")}) {
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(body);
        f.close();
        QVERIFY2(!SuiteTheme::read().has_value(), body.constData());
    }

    // An unrecognised *preference* is "follow the desktop" rather than a
    // refusal, for the same reason `Options.cpp` reads one as "system": the
    // default is the answer to nonsense.
    QCOMPARE(DesktopTheme::modeFromPreference(QStringLiteral("midnight")),
             DesktopTheme::Mode::Auto);

    qputenv("JUSTA_THEME_FILE", overrideWas);
    QCOMPARE(SuiteTheme::path(), m_themeFile);
}

// ------------------------------------------------- the flat guard, solid mode

void TestTheme::theWindowIsSolidWhileGlassIsOff()
{
    // §1 rule 2: flat in solid mode, glass in glass mode. Glass is off by
    // default in the code (JAN-1123), so the window this executable builds is
    // the solid one and every case below is measuring the mode it says it is.
    // If a later stage turns glass on by default, this is the case that says
    // the flat guard has started measuring a see-through window — which is a
    // different set of rules, kept in the glass group further down.
    MainWindow window;
    QVERIFY2(!window.testAttribute(Qt::WA_TranslucentBackground),
             "the main window is see-through with glass off; the flat guard below "
             "would be measuring glass mode against solid-mode rules");

    // And every surface glass would replace is painted fully solid in this
    // mode, in both themes: solid mode is today's look, not glass at 1.
    const Tokens::Theme was = Tokens::theme();
    const auto restore = qScopeGuard([was] { Tokens::setTheme(was); });
    QVERIFY(!Tokens::glass());
    for (const Tokens::Theme theme : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
        Tokens::setTheme(theme);
        for (const QString &surface :
             {QStringLiteral("surface-chrome"), QStringLiteral("surface-toolbar"),
              QStringLiteral("surface-panel"), QStringLiteral("surface-field"),
              QStringLiteral("pasteboard")}) {
            const QColor c = Tokens::colour(surface);
            QVERIFY2(c.isValid() && c.alpha() == 255,
                     qPrintable(QStringLiteral("--%1 is not a solid colour in solid mode")
                                    .arg(surface)));
        }
    }
}

void TestTheme::theLadderSeparates_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::newRow("mocha, Jan's own") << QStringLiteral("scheme-dark.json");
    QTest::newRow("a light desktop") << QStringLiteral("scheme-light.json");
}

void TestTheme::theLadderSeparates()
{
    // Spec R1: surfaces are told apart by tone alone. So every rung has to be
    // visibly clear of the one under it on *both* polarities — the thing a
    // single-arm check cannot see, because near either end of the sRGB range a
    // fixed step in bytes is not a fixed step in lightness (13/255 off black is
    // dL* 3.6 and the same 13/255 off white is dL* 0.5).
    QFETCH(QString, fixtureName);
    bool ok = false;
    const QPalette pal =
        DesktopTheme::paletteFromScheme(DesktopTheme::readScheme(fixture(fixtureName)),
                                        &ok);
    QVERIFY(ok);

    for (int n = 1; n <= 3; ++n) {
        const double gap = Flat::dl(Flat::tone(pal, n), Flat::tone(pal, n - 1));
        QVERIFY2(gap >= Flat::ToneMinDL,
                 qPrintable(QStringLiteral("L%1 is dL* %2 off L%3 — under the %4 floor")
                                .arg(n)
                                .arg(gap, 0, 'f', 2)
                                .arg(n - 1)
                                .arg(Flat::ToneMinDL)));
    }

    // And the rungs step toward the text colour, which is what makes the look
    // theme-agnostic rather than dark: on mocha that lightens, on the light
    // fixture it darkens, and neither direction is written down anywhere.
    const double toInk = Flat::lstar(pal.color(QPalette::WindowText))
                       - Flat::lstar(pal.color(QPalette::Window));
    const double toL3 =
        Flat::lstar(Flat::tone(pal, 3)) - Flat::lstar(pal.color(QPalette::Window));
    QVERIFY(toInk * toL3 > 0);
}

void TestTheme::theLaddersBottomRungHasSomewhereToBe_data()
{
    QTest::addColumn<QString>("window");
    QTest::addColumn<QString>("ink");

    // The suite's own reference palettes — `REFERENCE_PALETTES` in
    // `just-a-collection-of-apps`' `tools/check-flat.py` — its ten rows copied
    // one for one, because the flat look has two implementations and this is
    // the table that makes them answer for the same schemes. The eleventh row
    // is this repository's own. `window` is what the theme
    // mapping actually resolves `QPalette::Window` to (`surfaceContainer`), not
    // the scheme's `background`: since JAN-208 those are different roles, and
    // measuring the one no application is handed is how the desk rung came to
    // be reported fixed while it was still collapsed.
    //
    // Both arms of the Appearance control are here as well, and that is
    // JAN-217: `auto` is one of three settings, and light/dark run the resolved
    // palette through `mirrorPalette`, which is a different palette. The two
    // override rows are the suite's mirror rather than this repository's — the
    // two transforms do not agree to the byte (`#1e0e04` there, `#1c1105`
    // here) — and they are kept anyway, because what is being measured is the
    // arithmetic's behaviour at the ends of the range and not either mirror.
    QTest::newRow("catppuccin mocha") << QStringLiteral("#0d0d0d")
                                      << QStringLiteral("#e5e1e7");
    QTest::newRow("mocha, Light override") << QStringLiteral("#f2f2f2")
                                           << QStringLiteral("#1c181e");
    QTest::newRow("mocha, no surfaceContainer") << QStringLiteral("#0a0a0a")
                                                << QStringLiteral("#e5e1e7");
    QTest::newRow("Fusion grey") << QStringLiteral("#efefef")
                                 << QStringLiteral("#000000");
    QTest::newRow("MaterialYouLight") << QStringLiteral("#e9eaf4")
                                      << QStringLiteral("#1b1b1f");
    QTest::newRow("Zoom dark, the screenshot") << QStringLiteral("#131619")
                                               << QStringLiteral("#ffffff");
    QTest::newRow("light fixture") << QStringLiteral("#fbebe1")
                                   << QStringLiteral("#221a14");
    QTest::newRow("light fixture, Dark override") << QStringLiteral("#1e0e04")
                                                  << QStringLiteral("#ebe3dd");
    QTest::newRow("light fixture, no surfaceContainer") << QStringLiteral("#fff1e8")
                                                        << QStringLiteral("#221a14");
    // And the bottom of the range itself, which is the row the floor exists
    // for. Not a fixture: a scheme that carries `background` and nothing else
    // resolves Window to pure #000000 — the scheme Jan was looking at when he
    // called the launcher's header a black band, and the one palette whose
    // first rung no fixture measures. It is where the 6% step has least to
    // give: +4.32 dL*, the thinnest first rung in the table.
    QTest::newRow("pure #000000 (background only)") << QStringLiteral("#000000")
                                                    << QStringLiteral("#ffffff");
    // A near-black scheme with grey text rather than white, so the lift has to
    // take more than one step to get out: the row that says LadderMaxLift is a
    // budget and not decoration.
    QTest::newRow("grey text on black") << QStringLiteral("#000000")
                                        << QStringLiteral("#808080");
}

void TestTheme::theLaddersBottomRungHasSomewhereToBe()
{
    // JAN-471, ported to this repository by JAN-511. The first half of the pair:
    // the bottom rung has somewhere to be.
    //
    // A relative ladder has nothing to be relative *to* at L* 0. Every rung in
    // this look is 6% of the way from the surface to the text, so what a step
    // buys is proportional to the distance left, and off a pure #000000 window
    // the first rung is +4.32 dL* with the whole of the chrome inside the
    // bottom L* 12 of the range. That clears `Flat::ToneMinDL` — which is why
    // `theLadderSeparates` passed on it all along, and why this needs an
    // assertion of its own rather than a tighter floor on the old one.
    QFETCH(QString, window);
    QFETCH(QString, ink);

    QPalette pal;
    pal.setColor(QPalette::Window, QColor(window));
    pal.setColor(QPalette::WindowText, QColor(ink));

    const QColor base = Flat::ladderBase(pal);
    QVERIFY2(Flat::lstar(base) >= Flat::LadderMinLStar,
             qPrintable(QStringLiteral("the ladder's base off a %1 window is %2, L* %3 "
                                       "— under the L* %4 floor after %5 steps, so the "
                                       "chrome is a black band")
                            .arg(window, base.name(),
                                 QString::number(Flat::lstar(base), 'f', 2))
                            .arg(Flat::LadderMinLStar)
                            .arg(Flat::LadderMaxLift)));

    // And the base is still under its own first rung — "under" in the
    // direction the rungs go, which is toward the text and so down the L* range
    // on a light scheme and up it on a dark one. Written as the sign of the two
    // differences rather than as `<`, because this look does not know its own
    // polarity and a test that assumes one is a test that passes on half the
    // schemes by luck.
    const double rungWay = Flat::lstar(Flat::tone(pal, 1)) - Flat::lstar(base);
    const double inkWay = Flat::lstar(QColor(ink)) - Flat::lstar(QColor(window));
    QVERIFY2(rungWay * inkWay > 0,
             qPrintable(QStringLiteral("the base %1 is not behind its own first rung %2 "
                                       "on the way to the %3 text")
                            .arg(base.name(), Flat::tone(pal, 1).name(), ink)));

    // The lift itself only ever goes one way: a scheme under the floor comes
    // back *lighter* than its window, never darker, because the floor is an
    // absolute L* and the only direction out of L* 0 is up.
    if (Flat::lstar(QColor(window)) < Flat::LadderMinLStar)
        QVERIFY2(Flat::lstar(base) > Flat::lstar(QColor(window)),
                 qPrintable(QStringLiteral("the floor moved the %1 window to %2, which is "
                                           "no lighter than it was")
                                .arg(window, base.name())));
}

void TestTheme::aSchemeAboveTheFloorIsNotMovedAtAll_data()
{
    theLaddersBottomRungHasSomewhereToBe_data();
}

void TestTheme::aSchemeAboveTheFloorIsNotMovedAtAll()
{
    // The second half of the pair, and the half that makes the first one a
    // *ladder* fix rather than a repaint: a scheme already clear of the floor
    // comes back byte for byte.
    //
    // This is the whole of "unmoved" and not a proxy for it. Every ladder
    // colour in this look — `Flat::tone`, and each rung in
    // `DesktopTheme::overridesFor` — is `Flat::step` off `Flat::ladderBase`, so
    // a base identical to the window is arithmetic identical to the arithmetic
    // before JAN-511, token for token. On the Python side the same claim was
    // made by shooting three regions before and after and getting identical
    // PNGs; here it is the one equality those PNGs were evidence of.
    QFETCH(QString, window);
    QFETCH(QString, ink);

    const QColor raw(window);
    if (Flat::lstar(raw) < Flat::LadderMinLStar)
        QSKIP("this scheme is under the floor — the lift is the other test's claim");

    QPalette pal;
    pal.setColor(QPalette::Window, raw);
    pal.setColor(QPalette::WindowText, QColor(ink));

    QCOMPARE(Flat::ladderBase(pal).rgb(), raw.rgb());
    QCOMPARE(Flat::tone(pal, 0).rgb(), raw.rgb());

    // Which is every light scheme, exactly — the clamp cannot be entered from
    // above, so none of the five light reference palettes can be touched by it.
    // Stated as its own assertion because the figure is absolute and the rest
    // of the look is relative: this is the one place a mistake would be a
    // *light* window suddenly wearing a lifted ladder.
    if (Flat::lstar(raw) > 50.0)
        QVERIFY2(Flat::ladderBase(pal) == raw,
                 qPrintable(QStringLiteral("the floor reached a light scheme: %1 came "
                                           "back as %2")
                                .arg(window, Flat::ladderBase(pal).name())));
}

void TestTheme::theDeskIsMeasuredAgainstThePage_data()
{
    theLadderSeparates_data();
}

void TestTheme::theDeskIsMeasuredAgainstThePage()
{
    // JAN-217, which is the bug a rung-against-rung check cannot see. The desk
    // used to be "one step away from the text", and that clears a floor
    // measured against the *window* on both arms while landing on the paper on
    // a light one: on Jan's Light override the window is near-white, the step
    // clamps to #ffffff, and the desk *is* the page — dL* 0.00, no page edge at
    // all. So the measurement here is desk-against-page, and the window is only
    // the secondary floor.
    QFETCH(QString, fixtureName);
    bool ok = false;
    const QPalette pal =
        DesktopTheme::paletteFromScheme(DesktopTheme::readScheme(fixture(fixtureName)),
                                        &ok);
    QVERIFY(ok);

    const QColor desk = Flat::deskColour(pal);
    const QColor seam = Flat::seamColour(pal);
    const double vsPage = Flat::dl(desk, Flat::paper());
    const double vsWindow = Flat::dl(desk, pal.color(QPalette::Window));
    const double vsSeam = Flat::dl(desk, seam);

    QVERIFY2(vsPage >= Flat::DeskMinDL,
             qPrintable(QStringLiteral("the desk is dL* %1 off the page — the page "
                                       "edge needs %2")
                            .arg(vsPage, 0, 'f', 2)
                            .arg(Flat::DeskMinDL)));
    QVERIFY2(vsWindow >= Flat::ToneMinDL,
             qPrintable(QStringLiteral("the desk is dL* %1 off the window it sits in")
                            .arg(vsWindow, 0, 'f', 2)));
    // JAN-461's half of it: the seam is drawn *on* the desk, so a desk the seam
    // cannot be seen against is a window with no visible joinery. The floor is
    // SeamReadDL and not SeamMinDL because the full step is spent on one side
    // or the other depending on where the scheme's headroom is — the dark arm
    // moves the desk, the light arm moves the band — and what has to hold on
    // both is that the band still reads as a band. Jan's scheme clears it by
    // miles; the light one is the arm that would have failed, and did, when the
    // band was the token file's literal black.
    QVERIFY2(vsSeam >= Flat::SeamReadDL,
             qPrintable(QStringLiteral("the desk %1 is dL* %2 off the seam %3 — a "
                                       "seam needs %4 to read as a band")
                            .arg(desk.name(), QString::number(vsSeam, 'f', 2),
                                 seam.name())
                            .arg(Flat::SeamReadDL)));
    // And off the chrome it is cut into, which is the side `seamColour` derives
    // against: every seam but the canvas's own four edges is drawn on a bar, a
    // Studio group or a float.
    //
    // Stated as "SeamMinDL, or the end of the range" rather than as a flat
    // floor, because a near-black scheme has no headroom below its chrome and
    // no rule can invent any: Jan's band clamps to #000000 and sits dL* 3.6 off
    // his #0d0d0d bars. That is the window he accepted in `7d6ad97`, and it
    // works because the seams he can actually see are the ones round the canvas
    // and the Studio groups, read against the lifted desk above. What this
    // guards is that the band went **as far as the palette allows** — which on
    // the light arm is a real step and is the fix.
    const QColor chrome = pal.color(QPalette::Window);
    const double seamVsChrome = Flat::dl(seam, chrome);
    const bool atTheEndOfTheRange =
        (seam.red() == 0 && seam.green() == 0 && seam.blue() == 0)
        || (seam.red() == 255 && seam.green() == 255 && seam.blue() == 255);
    QVERIFY2(seamVsChrome >= Flat::SeamMinDL || atTheEndOfTheRange,
             qPrintable(QStringLiteral("the seam %1 is dL* %2 off the chrome %3 and "
                                       "had room to go further")
                            .arg(seam.name(), QString::number(seamVsChrome, 'f', 2),
                                 chrome.name())));

    // On Jan's own scheme the answer is a specific colour. Asserted exactly,
    // because "it separates" was also true of both versions that were wrong:
    // JAN-217's desk landed on the paper, and JAN-208's landed on #000000 —
    // correct by the page-edge rule, and the reason Jan could not tell the
    // canvas from the chrome round it in JAN-461's screenshot. #3d3d3d is four
    // steps off black toward the paper, which is where SeamMinDL puts it.
    if (fixtureName.contains(QStringLiteral("dark"))) {
        QCOMPARE(desk, QColor(0x3d, 0x3d, 0x3d));
        QCOMPARE(pal.color(QPalette::Window), QColor(0x0d, 0x0d, 0x0d));
        // And the band is byte-for-byte the one Jan accepted. A near-black
        // window has no headroom below it, so every step away from the paper
        // clamps — which is why making the seam a tone did not move his
        // window at all.
        QCOMPARE(seam, QColor(0x00, 0x00, 0x00));
    } else {
        // The light arm steps the other way — toward the text, away from the
        // paper — which is the half of JAN-217 that is a direction and not a
        // distance.
        QVERIFY(Flat::lstar(desk) < Flat::lstar(pal.color(QPalette::Window)));
        // JAN-461's second pass, and the assertion the first pass could not
        // have: on a light scheme the band is **not black**. Black joinery on
        // near-white chrome is an outlined window — "basically the old
        // fashioned look" — and it was the "black bits carried over from the
        // dark mode". It is a tone of the scheme's own, and the floors above
        // are what say it is still visible as one.
        QVERIFY2(seam != QColor(Qt::black),
                 "a light scheme's seam is a tone, not carried-over black");
        QVERIFY(Flat::lstar(seam) < Flat::lstar(pal.color(QPalette::Window)));
    }
}

void TestTheme::chromeHasNoGradient_data()
{
    theLadderSeparates_data();
}

void TestTheme::chromeHasNoGradient()
{
    // Spec R1 again, from the other side: no gradient, no shadow, no bevel
    // anywhere in the chrome. Measured on the *resolved* stylesheet rather than
    // on the file, so a gradient arriving through a token would be caught too.
    //
    // Document-content gradients are untouched by this and must be: the fill
    // dialog, the gradient tool and the colour ramps are the work. They are not
    // in `app.qss` at all — they are painted in `ui/Render.cpp` and
    // `ui/CanvasColour.cpp` from the document's own colours — so there is no
    // ambiguity here about which 39 JAN-205 listed.
    QFETCH(QString, fixtureName);
    bool ok = false;
    const QPalette pal =
        DesktopTheme::paletteFromScheme(DesktopTheme::readScheme(fixture(fixtureName)),
                                        &ok);
    QVERIFY(ok);
    Tokens::setTheme(DesktopTheme::isDark(pal.color(QPalette::Window)) ? Tokens::Theme::Dark
                                                                       : Tokens::Theme::Light);
    Tokens::setOverrides(DesktopTheme::overridesFor(pal));

    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!qss.isEmpty());

    for (const QString &banned :
         {QStringLiteral("qlineargradient"), QStringLiteral("qradialgradient"),
          QStringLiteral("qconicalgradient"), QStringLiteral("box-shadow"),
          QStringLiteral("border-style: inset"), QStringLiteral("border-style: outset"),
          QStringLiteral("border-style: ridge"), QStringLiteral("border-style: groove")})
        QVERIFY2(!qss.contains(banned, Qt::CaseInsensitive),
                 qPrintable(QStringLiteral("the chrome stylesheet contains %1")
                                .arg(banned)));

    // Every border in the chrome is a *tone* rather than a drawn line: it has
    // to sit inside the ladder. A hairline two rungs off its surface reads as a
    // box drawn round the thing, which is the look this replaced.
    for (const QString &name : {QStringLiteral("border-subtle"), QStringLiteral("border"),
                                QStringLiteral("border-strong")}) {
        const QColor edge = Tokens::colour(name);
        QVERIFY(edge.isValid());
        const double vsWindow = Flat::dl(edge, pal.color(QPalette::Window));
        QVERIFY2(vsWindow <= Flat::dl(Flat::tone(pal, 3), pal.color(QPalette::Window))
                                 + 0.5,
                 qPrintable(QStringLiteral("--%1 is dL* %2 off the window — outside "
                                           "the ladder, so it reads as a border")
                                .arg(name)
                                .arg(vsWindow, 0, 'f', 2)));
    }

    Tokens::clearOverrides();
}

void TestTheme::noControlIsOutlinedAtRest()
{
    // JAN-461, second pass. Jan's light screenshot had "lines everywhere,
    // rather than the flat look", and nothing in the sheet had changed since
    // the dark one he approved — because on a near-black scheme a
    // `--border-subtle` hairline is a line nobody can see. The same sheet on
    // near-white chrome is a boxed field per property row and a vertical rule
    // between every pair of toolbar buttons: the old-fashioned look, drawn by
    // the tokens working exactly as written.
    //
    // So the rule is now stated rather than eyeballed on whichever scheme the
    // reviewer happens to run: **a border in this sheet is one of four things**
    // — the region seam, a focus ring, an active state, or the fill of the very
    // thing it is drawn on (which is a border that cannot be seen, kept only
    // because `border: 0` would move the text inside every field).
    //
    // Linted on the source and not on the resolved sheet, because what has to
    // be constrained is the *token* that was reached for. Two tokens resolve to
    // the same bytes on one scheme and to a visible line on the other, which is
    // the whole bug.
    QFile f(QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/app.qss"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QString sheet = QString::fromUtf8(f.readAll());
    // The commentary quotes the tokens it is arguing about, including the ones
    // this forbids.
    sheet.remove(QRegularExpression(QStringLiteral("/\\*.*?\\*/"),
                                    QRegularExpression::DotMatchesEverythingOption));

    static const QSet<QString> allowed = {
        // The one recorded exception: a region is cut from the next by a band
        // (Flat.h, UI-SPEC §12.6).
        QStringLiteral("border-hard"),
        // The same exception in the colour Jan asked for it (JAN-361): the band
        // round a docked Studio group is `--surface-toolbar`, so that the dock's
        // borders and the icon bars are one grey. It is a region band and not a
        // control's outline — this rule is about a *control* being told from
        // its surface, and `#dockGroup` is a region.
        QStringLiteral("surface-toolbar"),
        // A line where a line is the whole point.
        QStringLiteral("border-focus"),
        QStringLiteral("accent"),
        // The same line in the two states that *are* the exception this rule
        // names: an active control. `--accent` was already allowed and these
        // are the hover and pressed steps of it, on the default button's own
        // edge. The list predates the chromeless sweep's `QPushButton` rules,
        // so it listed the resting colour and not the two active ones.
        QStringLiteral("accent-hover"),
        QStringLiteral("accent-press"),
        // Drawn in the fill it sits on, i.e. not drawn.
        QStringLiteral("surface-field"),
        QStringLiteral("surface-sunken"),
    };

    QRegularExpression decl(QStringLiteral("(border[a-z-]*)\\s*:([^;}]*);"));
    auto it = decl.globalMatch(sheet);
    QVERIFY(it.hasNext()); // a sheet with no borders at all means the lint moved
    int checked = 0;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString property = m.captured(1);
        if (property == QStringLiteral("border-radius"))
            continue;
        // `@name` is a colour and `@@name` a measurement, so the lookbehind is
        // what keeps `@@seam` out of this: the band's *width* is a metric token
        // and has nothing to say about whether a line is drawn.
        QRegularExpression ref(QStringLiteral("(?<!@)@([a-z0-9-]+)"));
        auto refs = ref.globalMatch(m.captured(2));
        while (refs.hasNext()) {
            const QString token = refs.next().captured(1);
            ++checked;
            QVERIFY2(allowed.contains(token),
                     qPrintable(QStringLiteral("app.qss draws `%1: @%2`. A control "
                                               "is told from its surface by tone, "
                                               "not by an outline — JAN-461. Only "
                                               "a region seam, a focus ring or an "
                                               "active state is a line.")
                                    .arg(property, token)));
        }
    }
    QVERIFY(checked > 0);
}

void TestTheme::aFieldIsToldFromItsPanelByItsFill_data()
{
    theLadderSeparates_data();
}

void TestTheme::aFieldIsToldFromItsPanelByItsFill()
{
    // `--surface-field` is the fill a field takes **when it is touched** —
    // `QComboBox:focus` and the rules beside it in `app.qss`. It has to be a
    // real tone step off both surfaces a field is ever laid on, the panel (L1)
    // and the chrome bar (L0), or focusing one shows nothing.
    //
    // It is no longer the *resting* fill, and that is JAN-461's second pass.
    // A field at rest is `transparent`, so it is the colour of whatever it
    // sits on and there is no box. This test's earlier reading — that the fill
    // is the only thing saying a control is there, so a field must carry it
    // always — is what put a white rectangle under every combo and spinner on
    // a light scheme. Measured off the installed binary: dark put a #000000
    // field on a #000000 toolbar and Jan accepted it; light put #ffffff on
    // #dde1e6 and he rejected it twice. Separation is required of the touched
    // state, which is what is asserted below.
    //
    // Taking `QPalette::Base` and trusting it is still wrong for that state: a
    // scheme may hand back a Base equal to its Window, and Jan's does, so a
    // focused field would be painting the colour behind it.
    QFETCH(QString, fixtureName);
    bool ok = false;
    const QPalette pal =
        DesktopTheme::paletteFromScheme(DesktopTheme::readScheme(fixture(fixtureName)),
                                        &ok);
    QVERIFY(ok);

    const QHash<QString, QColor> over = DesktopTheme::overridesFor(pal);
    const QColor field = over.value(QStringLiteral("surface-field"));
    QVERIFY(field.isValid());

    for (const QString &under :
         {QStringLiteral("surface-chrome"), QStringLiteral("surface-panel")}) {
        const QColor surface = over.value(under);
        QVERIFY(surface.isValid());
        const double gap = Flat::dl(field, surface);
        QVERIFY2(gap >= Flat::ToneMinDL,
                 qPrintable(QStringLiteral("a field %1 is dL* %2 off --%3 %4 — with "
                                           "no outline at rest there is nothing "
                                           "else to see")
                                .arg(field.name(), QString::number(gap, 'f', 2),
                                     under, surface.name())));
    }
}

void TestTheme::theSeamReadsOnTheSpecsOwnThemes()
{
    // The static half of the same rule, for a machine with no desktop scheme to
    // follow. `Flat::seamColour` cannot reach this: the two themes in
    // `docs/DESIGN-TOKENS.md` are hand-decided and `--border-hard` is a value
    // in a table, so the one thing that stops it being `#000000` again is a
    // measurement of the table.
    //
    // Which is how it got through the first time. `#000000` in *both* themes
    // was written down, reviewed and shipped, and it is right on exactly one of
    // them — the dark chrome is `--grey-850`, so black reads as a cut; the
    // light chrome is `--grey-050`, so black reads as an outline drawn round
    // every region, which is what Jan saw and called "basically the old
    // fashioned look".
    for (const Tokens::Theme theme : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
        Tokens::clearOverrides();
        Tokens::setTheme(theme);
        const QString which = theme == Tokens::Theme::Light ? QStringLiteral("light")
                                                            : QStringLiteral("dark");
        const QColor seam = Tokens::colour(QStringLiteral("border-hard"));
        QVERIFY(seam.isValid());

        // A seam is cut under the menu bar, across the top of a tab pane and
        // drawn across the desk, so it has to be visible against all of those.
        // These are the surfaces the `@border-hard` rules in `app.qss` actually
        // sit on — `--surface-toolbar` joined them in JAN-361, when the icon
        // bars stopped sharing the menu bar's rung, and a seam that reads on
        // one of two surfaces is a seam that disappears halfway along the top
        // of the window.
        //
        // The bars stopped cutting a seam of their own in JAN-503 (*"remove the
        // lines around the icon bars"*), but `--surface-toolbar` stays on this
        // list: the `--region-cap` band under the context bar and beside the
        // Tools rail is `--border-hard` laid directly against the bars' grey,
        // and that is the one Jan asked for by name.
        for (const QString &against :
             {QStringLiteral("surface-chrome"), QStringLiteral("surface-toolbar"),
              QStringLiteral("surface-panel"), QStringLiteral("pasteboard")}) {
            const QColor field = Tokens::colour(against);
            QVERIFY(field.isValid());
            const double gap = Flat::dl(seam, field);
            QVERIFY2(gap >= Flat::SeamReadDL,
                     qPrintable(QStringLiteral("the %1 theme's seam %2 is dL* %3 off "
                                               "--%4 %5 — a seam needs %6 to read as "
                                               "a band")
                                    .arg(which, seam.name(),
                                         QString::number(gap, 'f', 2), against,
                                         field.name())
                                    .arg(Flat::SeamReadDL)));
        }

        // And it is deeper than what it is cut into, on both themes — joinery
        // and not a highlight.
        QVERIFY(Flat::lstar(seam) < Flat::lstar(Tokens::colour(QStringLiteral(
                    "surface-chrome"))));
    }

    // Spelt out, because the numbers are the argument: the light band is a
    // scheme grey and only the dark one is black.
    Tokens::clearOverrides();
    Tokens::setTheme(Tokens::Theme::Light);
    QCOMPARE(Tokens::colour(QStringLiteral("border-hard")), QColor(0xb4, 0xbc, 0xc5));
    Tokens::setTheme(Tokens::Theme::Dark);
    QCOMPARE(Tokens::colour(QStringLiteral("border-hard")), QColor(Qt::black));
    Tokens::clearOverrides();
}

void TestTheme::theIconBarsAreTheirOwnSurface_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::newRow("mocha, Jan's own") << QStringLiteral("scheme-dark.json");
    QTest::newRow("a light desktop") << QStringLiteral("scheme-light.json");
    // The spec's own two tables, which `Flat` cannot reach: `--surface-toolbar`
    // is a hand-decided value there, so the only thing that stops it being
    // copied back onto the menu bar's rung is a measurement of the table. That
    // is how `--border-hard` came to be `#000000` on both themes (see
    // `theSeamReadsOnTheSpecsOwnThemes`), and it is the same shape of mistake.
    QTest::newRow("the spec's light table") << QString();
    QTest::newRow("the spec's dark table") << QStringLiteral("dark");
}

void TestTheme::theIconBarsAreTheirOwnSurface()
{
    // JAN-361. Jan, on the installed window: *"make the icon toolbars grey
    // instead of black (leave the menu colour black) and also make the borders
    // inside the right tab the same grey"*. Two claims, and both of them are
    // measurable:
    //
    //  * the bars are told apart from the menu bar — otherwise the top of the
    //    window is one field again and the ask has quietly gone unanswered;
    //  * the bars and the Studio band are the *same* grey, which is what makes
    //    this one token rather than two values free to drift.
    //
    // The second is a property of `app.qss` rather than of a colour, so it is
    // checked by reading the sheet: both rules have to name the same token.
    {
        QFile sheet(QStringLiteral(":/app.qss"));
        QVERIFY(sheet.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString qss = QString::fromUtf8(sheet.readAll());
        for (const QString &rule : {QStringLiteral("QToolBar {"),
                                    QStringLiteral("#dockGroup {"),
                                    QStringLiteral("QMainWindow::separator {")}) {
            const int at = qss.indexOf(rule);
            QVERIFY2(at >= 0, qPrintable(QStringLiteral("app.qss has no `%1` rule")
                                             .arg(rule)));
            const QString body = qss.mid(at, qss.indexOf(QLatin1Char('}'), at) - at);
            QVERIFY2(body.contains(QStringLiteral("@surface-toolbar")),
                     qPrintable(QStringLiteral("`%1` does not name @surface-toolbar, so "
                                               "the bars and the Studio band are free to "
                                               "drift apart:%2")
                                    .arg(rule, body)));
        }

        // JAN-503, the other half of the same ask: *"remove the lines around
        // the icon bars... these are not part of a flat ui"*. The tone step
        // measured below is the whole of what separates a bar, so neither the
        // horizontal bars nor the Tools rail may draw an edge of its own —
        // `--border-hard` at either `--seam` or `--region-seam` is a near-black
        // rule on his scheme, which is the line he pointed at.
        for (const QString &rule : {QStringLiteral("QToolBar {"),
                                    QStringLiteral("QToolBar[orientation=\"2\"] {")}) {
            const int at = qss.indexOf(rule);
            QVERIFY2(at >= 0, qPrintable(QStringLiteral("app.qss has no `%1` rule")
                                             .arg(rule)));
            const QString body = qss.mid(at, qss.indexOf(QLatin1Char('}'), at) - at);
            QVERIFY2(!body.contains(QStringLiteral("@border-hard")),
                     qPrintable(QStringLiteral("`%1` draws a seam of its own — JAN-503 "
                                               "took the lines off the icon bars and the "
                                               "tone step is what separates them:%2")
                                    .arg(rule, body)));
        }
    }

    // JAN-509's fourth item, and the same shape of claim one file further out:
    // *"change the black bits on the ruler to the same colour grey"*. The ruler
    // is painted in C++ rather than from the sheet, so what has to be measured
    // is which token `Ruler::paintEvent` reaches for. `--surface-chrome` is L0
    // — the window's own field, the near-black the menu bar wears — and that is
    // the band Jan photographed. The ruler is the same kind of surface as an
    // icon bar, so it takes the same token and the two cannot drift apart.
    {
        QFile ruler(QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/src/ui/Ruler.cpp"));
        QVERIFY(ruler.open(QIODevice::ReadOnly));
        QString code = QString::fromUtf8(ruler.readAll());
        // The commentary quotes the token it is arguing away.
        code.remove(QRegularExpression(QStringLiteral("//[^\n]*")));
        QVERIFY2(code.contains(QStringLiteral("token(\"surface-toolbar\"")),
                 "Ruler.cpp does not fill itself with --surface-toolbar, so the ruler is "
                 "not the grey the icon bars are");
        QVERIFY2(!code.contains(QStringLiteral("token(\"surface-chrome\"")),
                 "Ruler.cpp still reaches for --surface-chrome, which is L0 — the window's "
                 "own near-black field, and the black band JAN-509 is about");
        // And it does not close itself with a rule where the bars above it just
        // lost theirs (JAN-503). `--surface-raised` stays: that is the page
        // extent, the one part of the ruler meant to stand out.
        QVERIFY2(!code.contains(QStringLiteral("token(\"border\"")),
                 "Ruler.cpp draws an edge in --border — the ruler is a chrome bar now and "
                 "JAN-503 took the rules off those");
        QVERIFY2(code.contains(QStringLiteral("token(\"surface-raised\"")),
                 "Ruler.cpp no longer shades the page extent");
    }

    QFETCH(QString, fixtureName);
    QHash<QString, QColor> over;
    if (fixtureName.isEmpty()) {
        Tokens::clearOverrides();
        Tokens::setTheme(Tokens::Theme::Light);
    } else if (fixtureName == QLatin1String("dark")) {
        Tokens::clearOverrides();
        Tokens::setTheme(Tokens::Theme::Dark);
    } else {
        bool ok = false;
        const QPalette pal = DesktopTheme::paletteFromScheme(
            DesktopTheme::readScheme(fixture(fixtureName)), &ok);
        QVERIFY(ok);
        over = DesktopTheme::overridesFor(pal);
        Tokens::setOverrides(over);
    }

    const QColor bar = Tokens::colour(QStringLiteral("surface-toolbar"));
    const QColor menu = Tokens::colour(QStringLiteral("surface-chrome"));
    QVERIFY(bar.isValid());
    QVERIFY(menu.isValid());

    const double gap = Flat::dl(bar, menu);
    QVERIFY2(gap >= Flat::ToneMinDL,
             qPrintable(QStringLiteral("an icon bar %1 is dL* %2 off the menu bar %3 — "
                                       "under the %4 floor, so the top of the window is "
                                       "one field and not two")
                            .arg(bar.name(), QString::number(gap, 'f', 2), menu.name())
                            .arg(Flat::ToneMinDL)));

    // A panel body still has to be told from the band laid round it, or the
    // three Studio groups read as one scrolling field — which is the fault
    // JAN-270, JAN-461 and this card have each been a pass at.
    const QColor panel = Tokens::colour(QStringLiteral("surface-panel"));
    const double band = Flat::dl(bar, panel);
    QVERIFY2(band >= Flat::ToneMinDL,
             qPrintable(QStringLiteral("the Studio band %1 is dL* %2 off a panel body %3")
                            .arg(bar.name(), QString::number(band, 'f', 2), panel.name())));

    // JAN-509, and this is the assertion JAN-361 could not make. The bars and
    // `--surface-raised` shared a rung then, and that note had to argue the
    // collision away — a menu over a toolbar was a menu the exact colour of the
    // bar under it, held apart by `--border-hard` alone. Jan asking for darker
    // bars moved one and not the other, so the two are now a tone step apart
    // on every fixture and the argument is replaced by a measurement.
    const QColor raised = Tokens::colour(QStringLiteral("surface-raised"));
    QVERIFY(raised.isValid());
    const double lid = Flat::dl(bar, raised);
    QVERIFY2(lid >= Flat::ToneMinDL,
             qPrintable(QStringLiteral("a menu or flyout %1 opened over an icon bar %2 is "
                                       "dL* %3 off it — under the %4 floor, so a popup "
                                       "over a bar has no edge of its own")
                            .arg(raised.name(), bar.name(),
                                 QString::number(lid, 'f', 2))
                            .arg(Flat::ToneMinDL)));

    Tokens::clearOverrides();
    Tokens::setTheme(Tokens::Theme::Light);
}

void TestTheme::theRestOfTheChromeJanNamedIsTheSameGrey()
{
    // JAN-509, second pass. Three more surfaces, named by Jan off the installed
    // window and each one located in pixels on the shot he was looking at
    // before it was touched:
    //
    //   "there are 2 rows at the base of the screen: one that starts 'click to
    //    select', and another below it. Make the first line match the grey
    //    borders"                                 -> QLabel#hintBar, was #060606
    //   "on the top 3 icon bars... the last ends with a black band/row.
    //    Remove/recolour it grey"                 -> an empty `gallery` control
    //                                                in the context bar, 855x24
    //                                                of --surface-field #090909
    //   "the block headings: Assets, Pages, Character, colour etc should also
    //    be the same grey"                        -> QWidget[studioTitle],
    //                                                was --surface-chrome #060606
    //
    // *The grey borders* is `#dockGroup`'s band, which is `--surface-toolbar` —
    // so this is the same token the bars, the ruler and the band already share,
    // and these three joining it is the whole of the change. Read off the sheet
    // for the reason the rule above gives: a value that is not a shared token is
    // free to drift, and three of these four surfaces drifted exactly that way.
    QFile sheet(QStringLiteral(":/app.qss"));
    QVERIFY(sheet.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString qss = QString::fromUtf8(sheet.readAll());

    // What the sheet *does*, with what it *says about itself* taken out. The
    // check below is "this selector is not in the sheet", and the rule it
    // guards carries a comment naming the selector it must not be — so read
    // against the raw file that check fails on its own explanation. Strip the
    // comments once, here, rather than wording the prose around the grep.
    QString rules = qss;
    rules.remove(QRegularExpression(QStringLiteral("/\\*.*?\\*/"),
                                    QRegularExpression::DotMatchesEverythingOption));

    const auto bodyOf = [&qss](const QString &rule) {
        const int at = qss.indexOf(rule);
        if (at < 0)
            return QString();
        return qss.mid(at, qss.indexOf(QLatin1Char('}'), at) - at);
    };

    for (const QString &rule : {QStringLiteral("QLabel#hintBar {"),
                                QStringLiteral("QWidget[studioTitle=\"true\"], #floatTitle {"),
                                QStringLiteral("QToolBar > QAbstractItemView {")}) {
        const QString body = bodyOf(rule);
        QVERIFY2(!body.isEmpty(),
                 qPrintable(QStringLiteral("app.qss has no `%1` rule").arg(rule)));
        QVERIFY2(body.contains(QStringLiteral("@surface-toolbar")),
                 qPrintable(QStringLiteral("`%1` does not name @surface-toolbar, so it is "
                                           "not the grey Jan asked these to match:%2")
                                .arg(rule, body)));
        // And none of them closes itself with a hard rule. Every black row this
        // card has removed — off the icon bars, off the ruler, off
        // `#canvasArea`'s cap — was the same mistake: an edge drawn in the one
        // colour the surface beside it is not.
        QVERIFY2(!body.contains(QStringLiteral("@border-hard")),
                 qPrintable(QStringLiteral("`%1` draws a @border-hard edge, which on Jan's "
                                           "scheme is the black row he has now asked four "
                                           "times to be rid of:%2")
                                .arg(rule, body)));
    }

    // And that last rule is a **child** selector, which is load-bearing rather
    // than tidy. `QToolBar QAbstractItemView` also matches a combo box popup
    // opened from a toolbar — Qt parents the popup container on the combo, so
    // the ancestor walk reaches the bar — and it ties with
    // `QComboBox QAbstractItemView` on specificity and wins by being later in
    // the sheet. That would take the A4, Millimetres and Master A drop-downs in
    // the very bar this rule is about off `--surface-field` and off the edge
    // they have because they sit over the page rather than against chrome.
    QVERIFY2(!rules.contains(QStringLiteral("QToolBar QAbstractItemView")),
             "app.qss styles QToolBar QAbstractItemView as a descendant, which also "
             "catches a combo popup opened from a toolbar — it has to be `QToolBar > "
             "QAbstractItemView`");
    QVERIFY2(rules.indexOf(QStringLiteral("QComboBox QAbstractItemView {"))
                 < rules.indexOf(QStringLiteral("QToolBar > QAbstractItemView {")),
             "the combo popup rule moved after the toolbar view rule; if the toolbar rule "
             "is ever widened back to a descendant selector, order is what decides which "
             "one a toolbar combo's popup gets");

    // The status bar is the *second* of his two rows and it deliberately does
    // not move: he named the first line only, and a pair of rows both wearing
    // the bars' grey is one row again. `--surface-chrome` against
    // `--surface-toolbar` is the same tone step the case above measures between
    // the menu bar and the icon bars, so what tells his two rows apart is the
    // step rather than the seam between them.
    const QString status = bodyOf(QStringLiteral("QStatusBar {"));
    QVERIFY2(!status.isEmpty(), "app.qss has no `QStatusBar {` rule");
    QVERIFY2(status.contains(QStringLiteral("@surface-chrome")),
             qPrintable(QStringLiteral("the status bar left --surface-chrome, so Jan's two "
                                       "bottom rows are one row again:%1")
                            .arg(status)));
}

void TestTheme::aStudioPanelIsTheStatusBarsColour_data()
{
    theMenuBarFollowsTheScheme_data();
}

void TestTheme::aStudioPanelIsTheStatusBarsColour()
{
    // JAN-1012. Jan, 24 Dec, in Dark: "the inner panels on the right tab are
    // too black... can you lighten them... possibly to the same colour as the
    // bottom row of the app... and the same on the left tab". The bottom row
    // is the status bar. A panel used to fill itself with the palette's raw
    // Window — `QScrollArea::setWidget` turns its autoFillBackground on — and
    // on his scheme that is darker than any rung of the ladder. One panel on
    // each side, its own background without its children, against the bar.
    QFETCH(QString, fixtureName);
    QFETCH(int, mode);

    stage(fixtureName);
    DesktopTheme::setMode(DesktopTheme::Mode(mode));
    DesktopTheme::install();
    const DesktopTheme::Resolved r = DesktopTheme::resolve(DesktopTheme::Mode(mode));
    QVERIFY(r.havePalette);
    qApp->setPalette(r.palette);
    Tokens::setTheme(r.dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    Tokens::setOverrides(DesktopTheme::overridesFor(r.palette));
    qApp->setStyleSheet(Tokens::stylesheet());

    MainWindow window;
    window.resize(1280, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    // The bar as drawn, at its first column — the padding before the first
    // segment's words.
    const QImage barShot = window.statusBar()->grab().toImage();
    const QColor bar = barShot.pixelColor(1, barShot.height() / 2);
    QCOMPARE(bar.rgb(), Tokens::colour(QStringLiteral("surface-chrome")).rgb());

    for (const QString &id : {QStringLiteral("panel:pages"), QStringLiteral("panel:how-to")}) {
        auto *panel = window.findChild<QWidget *>(id);
        QVERIFY2(panel, qPrintable(id));
        QImage img(panel->size(), QImage::Format_ARGB32);
        img.fill(Qt::magenta);
        panel->render(&img, QPoint(), QRegion(), QWidget::DrawWindowBackground);
        const QColor inside = img.pixelColor(img.width() / 2, img.height() / 2);
        QVERIFY2(inside.rgb() == bar.rgb(),
                 qPrintable(QStringLiteral("%1 is %2 inside, the status bar %3")
                                .arg(id, inside.name(), bar.name())));
    }

    Tokens::clearOverrides();
}

void TestTheme::theSelectedFillCarriesInkThatReadsOnIt_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::addColumn<bool>("mirrored");

    // Both fixtures through both arms of the Appearance control, because
    // `mirrorPalette` is a different palette and the highlight goes through it
    // with everything else — a mirrored light scheme is a dark window still
    // carrying a light scheme's `Highlight`, which is the shape of this fault
    // with the polarity swapped.
    for (const char *name : {"scheme-dark.json", "scheme-light.json"}) {
        for (const bool mirror : {false, true}) {
            QTest::newRow(qPrintable(QStringLiteral("%1%2").arg(
                              QLatin1String(name), mirror ? QStringLiteral(", mirrored")
                                                          : QString())))
                << QString::fromLatin1(name) << mirror;
        }
    }
}

void TestTheme::theSelectedFillCarriesInkThatReadsOnIt()
{
    // JAN-775. `--surface-active` is the one chrome surface that is not a rung
    // of the ladder: `overridesFor` fills it with the live scheme's own
    // `Highlight`, which a wallpaper may hand back saturated and dark on a
    // light scheme. So everything drawn on it has to be measured against *it*,
    // and the thing this case exists to stop coming back is measuring against
    // the window instead — which is what `--icon-base-active: ink` and
    // `color: @text` were, and which on the light fixture put #221a14 on
    // #88511d: dL* 29, which the ladder reads as ample separation, and 2.64:1,
    // which Jan read as "3 icons everywhere are blocks".
    QFETCH(QString, fixtureName);
    QFETCH(bool, mirrored);
    bool ok = false;
    QPalette pal = DesktopTheme::paletteFromScheme(
        DesktopTheme::readScheme(fixture(fixtureName)), &ok);
    QVERIFY(ok);
    if (mirrored)
        pal = DesktopTheme::mirrorPalette(pal);

    const QHash<QString, QColor> over = DesktopTheme::overridesFor(pal);
    const QColor fill = over.value(QStringLiteral("surface-active"));
    QVERIFY(fill.isValid());

    // The label and the icon's outline are what a person reads, so both are
    // held to the text floor; the icon's detail tone is 1.4.11's non-text 3.0.
    const struct
    {
        const char *token;
        double floor;
    } rows[] = {
        {"text-on-active", Flat::InkMinContrast},
        {"icon-base-on-active", Flat::InkMinContrast},
        {"icon-accent-on-active", Flat::DetailMinContrast},
    };
    for (const auto &row : rows) {
        const QColor inkColour = over.value(QLatin1String(row.token));
        QVERIFY2(inkColour.isValid(),
                 qPrintable(QStringLiteral("the override table has no --%1")
                                .arg(QLatin1String(row.token))));
        const double ratio = Flat::contrast(inkColour, fill);
        QVERIFY2(ratio >= row.floor,
                 qPrintable(QStringLiteral("--%1 is %2 on --surface-active %3: %4:1, under "
                                           "the %5:1 floor. The selected fill is the live "
                                           "scheme's Highlight, so its ink has to be picked "
                                           "against that fill and not off the window.")
                                .arg(QLatin1String(row.token), inkColour.name(), fill.name())
                                .arg(ratio, 0, 'f', 2)
                                .arg(row.floor, 0, 'f', 1)));
    }

    // And the two icon tones stay told apart, or the glyph *is* the block: an
    // outline that reads with no detail inside it is a filled shape.
    QVERIFY(over.value(QStringLiteral("icon-base-on-active"))
            != over.value(QStringLiteral("icon-accent-on-active")));
}

void TestTheme::theSelectedInkIsNotPickedByLightness()
{
    // The negative control: the rule this guard exists to stop coming back is
    // **"the window's ink, because of what polarity the window is"** — which is
    // what `--icon-base-active: ink` and `color: @text` were, and which every
    // tone-step floor in this file passes. The two fixtures are what says it is
    // not a light-theme bug and not a dark-theme bug but a *this is not the
    // question* bug: the window's own ink is unreadable on the highlight on
    // **both** of them, from opposite ends of the range.
    //
    //   light fixture  #221a14 on #88511d  dL* 29, and 2.64:1 — a near-black
    //                                      icon on a saturated mid brown
    //   dark fixture   #e5e1e7 on #c2c1ff  dL* 10, and 1.32:1 — a near-white
    //                                      icon on a pale lavender
    //
    // The dark row is Jan's own catppuccin-mocha, so this is live on the
    // machine the screenshots come from in whichever mode he is sitting in.
    bool ok = false;
    for (const char *name : {"scheme-light.json", "scheme-dark.json"}) {
        const QPalette pal = DesktopTheme::paletteFromScheme(
            DesktopTheme::readScheme(fixture(QString::fromLatin1(name))), &ok);
        QVERIFY(ok);
        const QColor ink = pal.color(QPalette::WindowText);
        const QColor fill = pal.color(QPalette::Highlight);
        const QColor onFill = pal.color(QPalette::HighlightedText);

        QVERIFY2(Flat::contrast(ink, fill) < Flat::InkMinContrast,
                 qPrintable(QStringLiteral("%1 no longer has a highlight the window's own "
                                           "ink fails on, so it has stopped being the "
                                           "negative control this case needs")
                                .arg(QLatin1String(name))));
        // The scheme already carries the pair it means, and it is the one that
        // has to come back. Both fixtures land on `HighlightedText` here, from
        // opposite ends of the range and through the same line — which is the
        // point: there is no branch on polarity for either of them to take.
        QCOMPARE(Flat::inkOn(fill, ink, onFill), onFill);

        // And through the table, against whatever fill the table settled on.
        // JAN-886 is why that is no longer the raw `Highlight` on every scheme —
        // a highlight too dark for the bar it is cut into is replaced by a tint
        // of itself, and the window's own ink is then what reads on that tint.
        // The claim this case makes survives the change unaltered, because it
        // was never about which colour came back: **the ink is measured against
        // the fill it is drawn on, and never read off the window's polarity.**
        const QHash<QString, QColor> over = DesktopTheme::overridesFor(pal);
        QCOMPARE(over.value(QStringLiteral("text-on-active")),
                 Flat::inkOn(over.value(QStringLiteral("surface-active")), ink, onFill));
    }

    // And it measures rather than simply always inverting. A scheme is free to
    // get its own pair wrong — `HighlightedText` is a role a theme file may
    // leave at its default while setting `Highlight` — so a palette whose
    // knocked-out ink is the unreadable one has to come back with the window's.
    QPalette confused;
    confused.setColor(QPalette::Highlight, QColor(Qt::white));
    confused.setColor(QPalette::HighlightedText, QColor(Qt::white));
    confused.setColor(QPalette::WindowText, QColor(Qt::black));
    QCOMPARE(Flat::inkOn(confused.color(QPalette::Highlight),
                         confused.color(QPalette::WindowText),
                         confused.color(QPalette::HighlightedText)),
             QColor(Qt::black));
}

void TestTheme::aCheckedPlateIsNotAHoleInTheBar_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::addColumn<bool>("mirrored");

    // Both fixtures through both arms of the Appearance control, as
    // `theSelectedFillCarriesInkThatReadsOnIt` does and for the same reason: a
    // mirrored palette is a different palette and the highlight travels through
    // the mirror with everything else. **"scheme-dark.json, mirrored" is Jan's
    // own machine in light mode** — the window he photographed is mocha turned
    // over, and its `Highlight` comes out `#252c5d` at L* 20.
    for (const char *name : {"scheme-dark.json", "scheme-light.json"}) {
        for (const bool mirror : {false, true}) {
            QTest::newRow(qPrintable(QStringLiteral("%1%2").arg(
                              QLatin1String(name), mirror ? QStringLiteral(", mirrored")
                                                          : QString())))
                << QString::fromLatin1(name) << mirror;
        }
    }
}

void TestTheme::aCheckedPlateIsNotAHoleInTheBar()
{
    // JAN-886, the arithmetic half. `aCheckedToolIsAnIconAndNotABlock` is the
    // picture.
    //
    // JAN-775 settled what is drawn *on* the checked fill and left the fill
    // itself alone, so a scheme whose `Highlight` is far darker than its own
    // chrome went on painting a saturated plate with a pale glyph knocked out of
    // it — readable by contrast, and a solid block to look at, because the plate
    // is the large mark and the glyph is the small one. Jan said so twice in one
    // day: *"the black boxes in the white tabs is still a problem"*.
    //
    // So the fill is held to the bar it is cut into, one-sidedly:
    // `Flat::PlateMaxDrop` carries why there is no matching ceiling.
    QFETCH(QString, fixtureName);
    QFETCH(bool, mirrored);
    bool ok = false;
    QPalette pal = DesktopTheme::paletteFromScheme(
        DesktopTheme::readScheme(fixture(fixtureName)), &ok);
    QVERIFY(ok);
    if (mirrored)
        pal = DesktopTheme::mirrorPalette(pal);

    const QHash<QString, QColor> over = DesktopTheme::overridesFor(pal);
    const QColor plate = over.value(QStringLiteral("surface-active"));
    QVERIFY(plate.isValid());

    // The two surfaces a checked control is actually cut into: the main toolbar,
    // the status bar, the panel mini-toolbars and the tool rail are all
    // `--surface-toolbar`; a checked push button on a Studio panel is on
    // `--surface-panel`. Read out of the table rather than recomputed, so the
    // case is measuring what the window will wear.
    for (const char *token : {"surface-toolbar", "surface-panel"}) {
        const QColor bar = over.value(QLatin1String(token));
        QVERIFY(bar.isValid());
        const double drop = Flat::lstar(bar) - Flat::lstar(plate);
        qInfo("%s: plate %s L*%.1f on --%s %s L*%.1f — drop %+.1f",
              qPrintable(QTest::currentDataTag()), qPrintable(plate.name()),
              Flat::lstar(plate), token, qPrintable(bar.name()), Flat::lstar(bar), drop);
        QVERIFY2(drop <= Flat::PlateMaxDrop,
                 qPrintable(QStringLiteral("the checked plate is %1 at L* %2 and --%3 is "
                                           "%4 at L* %5 — the plate sits %6 L* *below* the "
                                           "surface it is cut into, past the %7 L* a lift "
                                           "may drop (the window's own seam, Flat.h). That "
                                           "is not a highlight, it is a hole in the bar, "
                                           "and at a 16px glyph a hole reads as a solid "
                                           "block whatever is knocked out of it "
                                           "(JAN-886).")
                                .arg(plate.name())
                                .arg(Flat::lstar(plate), 0, 'f', 1)
                                .arg(QLatin1String(token), bar.name())
                                .arg(Flat::lstar(bar), 0, 'f', 1)
                                .arg(drop, 0, 'f', 1)
                                .arg(Flat::PlateMaxDrop, 0, 'f', 1)));
    }
}

void TestTheme::aPlateTheSchemesOwnHighlightCanCarryIsLeftAlone()
{
    // The other two halves of JAN-886, and the pair has to be read together:
    // the rule above is only worth anything if the fixtures still *reproduce*
    // the fault, and it is only safe if it leaves the arm that already works
    // untouched. Jan's dark mode is that arm — JAN-883 measured the selected
    // tool there going to 138px of solid dark ink on a pale plate and he
    // accepted it — so "do not touch the dark scheme" is asserted here rather
    // than hoped for.
    bool ok = false;
    const QPalette mocha = DesktopTheme::paletteFromScheme(
        DesktopTheme::readScheme(fixture(QStringLiteral("scheme-dark.json"))), &ok);
    QVERIFY(ok);
    const QHash<QString, QColor> dark = DesktopTheme::overridesFor(mocha);
    // Byte for byte, and `#c2c1ff` named as well as derived: the one thing this
    // case is for is noticing if a later edit starts tinting both polarities.
    QCOMPARE(dark.value(QStringLiteral("surface-active")), mocha.color(QPalette::Highlight));
    QCOMPARE(dark.value(QStringLiteral("surface-active")), QColor(0xc2, 0xc1, 0xff));
    QCOMPARE(dark.value(QStringLiteral("text-on-active")),
             mocha.color(QPalette::HighlightedText));

    // And the negative control: on the two palettes that *do* carry the fault,
    // the raw highlight really is past the floor — so these rows are testing
    // something — and what replaced it is a tint of that same highlight off the
    // ladder's base, not a colour this table invented.
    for (const bool mirrored : {false, true}) {
        QPalette pal = DesktopTheme::paletteFromScheme(
            DesktopTheme::readScheme(fixture(mirrored ? QStringLiteral("scheme-dark.json")
                                                      : QStringLiteral("scheme-light.json"))),
            &ok);
        QVERIFY(ok);
        if (mirrored)
            pal = DesktopTheme::mirrorPalette(pal);

        const QHash<QString, QColor> over = DesktopTheme::overridesFor(pal);
        const QColor highlight = pal.color(QPalette::Highlight);
        const QColor plate = over.value(QStringLiteral("surface-active"));
        const QColor bar = over.value(QStringLiteral("surface-toolbar"));

        QVERIFY2(Flat::lstar(bar) - Flat::lstar(highlight) > Flat::PlateMaxDrop,
                 qPrintable(QStringLiteral("%1's own Highlight %2 no longer sits past the "
                                           "floor under --surface-toolbar %3, so it has "
                                           "stopped being the fault this guard is for")
                                .arg(mirrored ? QStringLiteral("mirrored mocha")
                                              : QStringLiteral("the light fixture"),
                                     highlight.name(), bar.name())));
        QVERIFY2(plate != highlight, "the plate was left at the scheme's own Highlight");

        // A tint and not an invention: one of the eight rungs `plateFill` is
        // allowed to take from the ladder's base toward that highlight.
        const QColor base = Flat::ladderBase(pal);
        bool isARung = false;
        for (int n = 1; n <= Flat::PlateMaxSteps && !isARung; ++n)
            isARung = Flat::step(base, n, highlight).rgb() == plate.rgb();
        QVERIFY2(isARung,
                 qPrintable(QStringLiteral("the plate %1 is not a tone step from the "
                                           "ladder's base %2 toward the scheme's highlight "
                                           "%3 — it is a colour this table made up")
                                .arg(plate.name(), base.name(), highlight.name())));

        // The lower bound of the band `Flat::PlateMaxDrop` describes, and the
        // reason the tint is a *search* rather than a fixed step: a plate that
        // clears the hole guard by sitting on the bar is not checked at all.
        // Both surfaces, because the walk stops at the first rung clearing both.
        for (const char *token : {"surface-toolbar", "surface-panel"}) {
            const double apart = Flat::dl(plate, over.value(QLatin1String(token)));
            QVERIFY2(apart >= Flat::DeskMinDL,
                     qPrintable(QStringLiteral("the tinted plate %1 is only %2 L* off --%3 "
                                               "%4 — under the %5 L* that makes a plate "
                                               "visible, so the control does not read as "
                                               "checked (JAN-886)")
                                    .arg(plate.name())
                                    .arg(apart, 0, 'f', 1)
                                    .arg(QLatin1String(token),
                                         over.value(QLatin1String(token)).name())
                                    .arg(Flat::DeskMinDL, 0, 'f', 1)));
        }

        // And the consequence the whole card is about: the glyph on it is the
        // window's own full ink, which is what dark mode already does.
        QCOMPARE(over.value(QStringLiteral("text-on-active")),
                 pal.color(QPalette::WindowText));
        QCOMPARE(over.value(QStringLiteral("icon-base-on-active")),
                 pal.color(QPalette::WindowText));
        qInfo("%s: highlight %s -> plate %s, glyph %s at %.2f:1",
              mirrored ? "mirrored mocha" : "light fixture", qPrintable(highlight.name()),
              qPrintable(plate.name()),
              qPrintable(over.value(QStringLiteral("text-on-active")).name()),
              Flat::contrast(plate, over.value(QStringLiteral("text-on-active"))));
    }
}

void TestTheme::aPillIsAsRoundAsItsBoxGoes()
{
    // JAN-216. A browser clamps an over-large border-radius to half the box and
    // gives you a pill; **Qt does not clamp, it drops the rounding entirely**.
    // So every `999px` written out longhand in a Qt sheet draws as a square
    // corner — the opposite of what it says.
    QCOMPARE(Flat::pill(24), 12);
    QCOMPARE(Flat::pill(20), 10);
    QCOMPARE(Flat::pill(1), 0);
    QCOMPARE(Flat::pill(0), 0);
    QCOMPARE(Flat::pill(-4), 0);
    // Never larger than the token itself, however big the box.
    QCOMPARE(Flat::pill(4000), Flat::RadiusPill);

    // And the trap cannot come back into the chrome sheet unnoticed.
    QFile f(QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/app.qss"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString sheet = QString::fromUtf8(f.readAll());
    QVERIFY2(!sheet.contains(QStringLiteral("999px")),
             "app.qss states a 999px radius, which Qt draws as a square corner. "
             "Use Flat::pill() off the box's own size.");

    // The published site CSS keeps its 999px and is right to — that is read by
    // a browser, which does clamp. Flatten the window, never the work.

    // `Flat::RadiusPill` and the spec's `--radius-pill` are the same 999 and
    // must stay so: `@@pill-*` resolves through `Flat::pill`, whose cap is the
    // constant, while the shared table and the two sibling builds are checked
    // against the metric. Two spellings of one number is fine; two numbers is
    // a pill that clamps at one size in the sheet and another in the code.
    QCOMPARE(Tokens::px(QStringLiteral("radius-pill")), Flat::RadiusPill);

    // And every `@@pill-<box>` in the sheet resolves to the clamp of a real
    // box. An unresolved one is reported by `Tokens::stylesheet` rather than
    // silently dropped, so this is the whole of the wiring.
    QString error;
    const QString resolved = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY2(!resolved.contains(QStringLiteral("@@pill-")),
             "an @@pill-* reference survived substitution");

    // And the one box that is not a token comes out of its own two tokens, so
    // narrowing the bar narrows its cap rather than leaving a stale radius on a
    // thinner thumb.
    const int rest = Tokens::px(QStringLiteral("scrollbar"))
                     - 2 * Tokens::px(QStringLiteral("scrollbar-inset"));
    QVERIFY2(resolved.contains(QStringLiteral("border-radius: %1px")
                                   .arg(Flat::pill(rest))),
             qPrintable(QStringLiteral("no rule resolved to the %1px cap of the "
                                       "%2px thumb at rest")
                            .arg(Flat::pill(rest)).arg(rest)));
}

/** The radius and scroll-bar metrics are `spec/shared-metrics.json`'s, which is
 *  one table committed byte-identical to this repository, `graphicartist` and
 *  `just-a-collection-of-apps` (JAN-871).
 *
 *  Each of the three had grown its own scale while all three guards stayed
 *  green: a control was 6 in the Python suite, **3 here** and 4 in
 *  GRAPHICartist, and a dialog 6, 6 and 8 — so one button was three shapes
 *  across three applications Jan runs beside each other, with the colour half
 *  of JAN-204 already converged on twenty identical `QPalette` roles. Three
 *  checks in three places is what let that happen, so this one deliberately
 *  states **no radius of its own**: every number it compares against is read
 *  out of the shared file.
 *
 *  What this cannot see is whether the other two still carry the same table —
 *  nothing in one checkout can read another. That is
 *  `just-a-collection-of-apps`' `tools/check-metrics.py --ga DIR --pd DIR`,
 *  and it is the half that catches the table being edited in one place only. */
void TestTheme::theThreeBuildsShareOneRadiusVocabulary()
{
    QFile f(QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/spec/shared-metrics.json"));
    QVERIFY2(f.open(QIODevice::ReadOnly),
             "spec/shared-metrics.json is missing — it is the one table the "
             "three builds share, and it is committed to all three");
    QJsonParseError parse{};
    const QJsonObject table =
        QJsonDocument::fromJson(f.readAll(), &parse).object();
    QVERIFY2(parse.error == QJsonParseError::NoError,
             qPrintable(parse.errorString()));

    const QJsonObject metrics = table.value(QStringLiteral("metrics")).toObject();
    const QJsonObject mine = table.value(QStringLiteral("spellings")).toObject()
                                 .value(QStringLiteral("pagedesigner")).toObject();
    QVERIFY2(!mine.isEmpty(), "the shared table has no `pagedesigner` column");

    // The derived row, checked as the derivation it is rather than as a fourth
    // number somebody has to keep in step by hand.
    const int room = metrics.value(QStringLiteral("scrollbar-room"))
                         .toObject().value(QStringLiteral("px")).toInt();
    const int inset = metrics.value(QStringLiteral("scrollbar-inset"))
                          .toObject().value(QStringLiteral("px")).toInt();
    const int thumb = metrics.value(QStringLiteral("scrollbar-thumb"))
                          .toObject().value(QStringLiteral("px")).toInt();
    QCOMPARE(room - 2 * inset, thumb);

    // At 100% and nowhere else: these are the authored values, and `px()`
    // multiplies by the interface scale. initTestCase leaves it at 1.
    QCOMPARE(Tokens::scale(), 1.0);

    for (auto it = mine.constBegin(); it != mine.constEnd(); ++it) {
        const QString name = it.value().toString();          // e.g. "--radius"
        const int want = metrics.value(it.key()).toObject()
                             .value(QStringLiteral("px")).toInt(-1);
        QVERIFY2(want >= 0, qPrintable(QStringLiteral(
                     "the shared table names %1 as %2 and then states no px for it")
                     .arg(name, it.key())));
        const int got = Tokens::px(name, -1);
        QVERIFY2(got == want, qPrintable(QStringLiteral(
                     "spec/tokens.json states %1 = %2, and spec/shared-metrics.json "
                     "says %3 is %4. The table is the one all three builds are held "
                     "to; docs/DESIGN-TOKENS.md is what specgen reads, so that is "
                     "where this is fixed.")
                     .arg(name).arg(got).arg(it.key()).arg(want)));
    }

    // `Flat::`'s own constants are the same vocabulary seen from the code, and
    // DesktopTheme's menu bar is painted from them rather than from the sheet.
    QCOMPARE(Flat::RadiusFlush, metrics.value(QStringLiteral("radius-flush"))
                                    .toObject().value(QStringLiteral("px")).toInt());
    QCOMPARE(Flat::RadiusCard, metrics.value(QStringLiteral("radius-control"))
                                   .toObject().value(QStringLiteral("px")).toInt());
    QCOMPARE(Flat::RadiusPill, metrics.value(QStringLiteral("radius-pill"))
                                   .toObject().value(QStringLiteral("px")).toInt());
}

void TestTheme::listsAreOneColourTheirWholeLength()
{
    // Spec R4. A list is one unbroken fill: no dividers, no zebra stripe, no
    // frame per row. Two of those three are decided by the palette rather than
    // by the sheet, which is why this is measured here and not grepped.
    bool ok = false;
    const QPalette pal = DesktopTheme::paletteFromScheme(
        DesktopTheme::readScheme(fixture(QStringLiteral("scheme-dark.json"))), &ok);
    QVERIFY(ok);

    // AlternateBase equals Base, so the stripe Qt would paint cannot be seen.
    // That is wanted rather than tolerated: a zebra stripe you cannot see is
    // the correct amount of zebra stripe.
    QCOMPARE(pal.color(QPalette::AlternateBase), pal.color(QPalette::Base));

    Tokens::setTheme(Tokens::Theme::Dark);
    Tokens::setOverrides(DesktopTheme::overridesFor(pal));
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));

    // `alternate-background-color` would reintroduce it from the sheet even
    // with the palette agreeing, so the sheet must not name it either.
    QVERIFY2(!qss.contains(QStringLiteral("alternate-background-color")),
             "the chrome stylesheet sets alternate-background-color, which stripes a list");
    QVERIFY2(!qss.contains(QStringLiteral("show-decoration-selected: 0")),
             "a list row's selection must span the row");
    Tokens::clearOverrides();
}

// ----------------------------------------------------------------- glass mode

namespace {
void addBothThemes()
{
    QTest::addColumn<QString>("theme");
    QTest::newRow("light") << QStringLiteral("light");
    QTest::newRow("dark") << QStringLiteral("dark");
}
} // namespace

void TestTheme::theGlassTableHasEveryRegion_data()
{
    addBothThemes();
}

void TestTheme::theGlassTableHasEveryRegion()
{
    // §3.11: a tint and a solidity for every region the plan makes glass, in
    // both themes. A region missing from one theme is a window that is glass
    // in light and silently solid in dark, or the other way round.
    QFETCH(QString, theme);
    const QJsonObject table = glassTable(theme);
    QVERIFY2(!table.isEmpty(), "spec/tokens.json has no glass table for this theme");
    for (const QString &token : glassRegions) {
        QVERIFY2(table.contains(token), qPrintable(token + " is not in the glass table"));
        const double s = solidity(table, token);
        QVERIFY2(s > 0 && s <= 1,
                 qPrintable(QStringLiteral("%1: solidity %2 is not a fraction in (0, 1]")
                                .arg(token)
                                .arg(s)));
    }
    QCOMPARE(table.size(), glassRegions.size());
}

void TestTheme::theGlassTableIsJansChosenLook_data()
{
    addBothThemes();
}

void TestTheme::theGlassTableIsJansChosenLook()
{
    // Jan chose the glass by eye from photographs of the real window: strong
    // glass in both themes, no grain (JAN-1134, 30 December 2026). §3.11 is
    // that choice exactly, so a number that drifts from it is a look he did not
    // choose. The values are the ones posted to JAN-1130; a solidity is held to
    // the 1/255 the trial painted it in.
    QFETCH(QString, theme);
    const bool light = theme == QLatin1String("light");
    struct Row {
        const char *token;
        const char *tint;
        double solidity;
    };
    const QList<Row> rows = light ? QList<Row>{
        {"--glass-sheet", "#f6f0fa", 0.45},     {"--glass-desk", "#9690a0", 0.72},
        {"--glass-panel", "#ffffff", 0.28},     {"--glass-panel-rim", "#ffffff", 0.71},
        {"--glass-tab", "#ffffff", 0.16},       {"--glass-tab-selected", "#ffffff", 0.43},
        {"--glass-tab-border", "#000000", 0.16}, {"--glass-field", "#ffffff", 0.35},
        {"--glass-edge", "#ffffff", 0.71},
    } : QList<Row>{
        {"--glass-sheet", "#181320", 0.25},     {"--glass-desk", "#0f0c14", 0.56},
        {"--glass-panel", "#ffffff", 0.06},     {"--glass-panel-rim", "#ffffff", 0.24},
        {"--glass-tab", "#ffffff", 0.05},       {"--glass-tab-selected", "#ffffff", 0.13},
        {"--glass-tab-border", "#ffffff", 0.11}, {"--glass-field", "#000000", 0.20},
        {"--glass-edge", "#ffffff", 0.35},
    };
    const QJsonObject table = glassTable(theme);
    for (const Row &row : rows) {
        const QJsonObject entry = table.value(QLatin1String(row.token)).toObject();
        QCOMPARE(entry.value(QStringLiteral("resolved")).toString(), QLatin1String(row.tint));
        QVERIFY2(qAbs(solidity(table, QLatin1String(row.token)) - row.solidity) <= 0.5 / 255 + 1e-9,
                 qPrintable(QStringLiteral("%1 (%2): solidity %3, Jan chose %4")
                                .arg(QLatin1String(row.token), theme)
                                .arg(solidity(table, QLatin1String(row.token)))
                                .arg(row.solidity)));
    }
    // Light glass is more solid than dark, as chosen.
    if (!light) {
        QVERIFY(solidity(glassTable(QStringLiteral("light")), QStringLiteral("--glass-sheet"))
                > solidity(table, QStringLiteral("--glass-sheet")));
    }
}

void TestTheme::glassTextIsReadableOnLightGlass()
{
    // §3.11: on the light bars today's text measured 4.0 and 3.1 to 1 at the
    // weakest spot of the photographs, and needs 10,10,10 or darker to reach
    // §8's 4.5. So both the ordinary and the secondary glass text are at least
    // that dark, and secondary is never lighter than ordinary there. Dimmed text
    // on glass is darker than `--text-faint`, which nearly vanished (1.1).
    const QJsonObject light = glassTable(QStringLiteral("light"));
    const auto value = [&](const QString &token) {
        return QColor(light.value(token).toObject().value(QStringLiteral("resolved")).toString());
    };
    for (const QString &token : {QStringLiteral("--glass-text"), QStringLiteral("--glass-text-muted")}) {
        const QColor c = value(token);
        QVERIFY2(c.isValid() && c.red() <= 10 && c.green() <= 10 && c.blue() <= 10,
                 qPrintable(token + " " + c.name() + " is lighter than 10,10,10"));
        QCOMPARE(solidity(light, token), 1.0);
    }
    QVERIFY(value(QStringLiteral("--glass-text-muted")).lightness()
            <= value(QStringLiteral("--glass-text")).lightness());
    const Tokens::Theme was = Tokens::theme();
    const auto restore = qScopeGuard([was] { Tokens::setTheme(was); });
    Tokens::clearOverrides();
    Tokens::setTheme(Tokens::Theme::Light);
    QVERIFY(value(QStringLiteral("--glass-text-faint")).lightness()
            < Tokens::colour(QStringLiteral("text-faint")).lightness());
}

void TestTheme::thePageIsNeverGlass()
{
    // §1 rules 2 and 4: the page is solid paper in both modes. `specgen` fails
    // a glass row tinted `--page`; this is the same rule held from the side
    // the application reads, plus the paper itself staying opaque white.
    for (const QString &theme : {QStringLiteral("light"), QStringLiteral("dark")}) {
        const QJsonObject table = glassTable(theme);
        for (auto it = table.constBegin(); it != table.constEnd(); ++it)
            QVERIFY2(it.value().toObject().value(QStringLiteral("tint")).toString()
                         != QLatin1String("--page"),
                     qPrintable(it.key() + " is tinted --page; the page is never glass"));
        QVERIFY(!table.contains(QStringLiteral("--glass-page")));
    }
    const Tokens::Theme was = Tokens::theme();
    const auto restore = qScopeGuard([was] { Tokens::setTheme(was); });
    Tokens::clearOverrides();
    for (const Tokens::Theme t : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
        Tokens::setTheme(t);
        QCOMPARE(Tokens::colour(QStringLiteral("page")), QColor(Qt::white));
    }
}

void TestTheme::aFieldIsMoreSolidThanThePanelItSitsIn_data()
{
    addBothThemes();
}

void TestTheme::aFieldIsMoreSolidThanThePanelItSitsIn()
{
    // §3.11: input boxes and lists inside a panel are a more solid glass than
    // the panel, so what is typed in them stays crisp whatever the wallpaper
    // behind them is doing.
    QFETCH(QString, theme);
    const QJsonObject table = glassTable(theme);
    const double field = solidity(table, QStringLiteral("--glass-field"));
    const double panel = solidity(table, QStringLiteral("--glass-panel"));
    QVERIFY2(field > panel,
             qPrintable(QStringLiteral("--glass-field %1 is not more solid than "
                                       "--glass-panel %2")
                            .arg(field)
                            .arg(panel)));
}

void TestTheme::theDeskIsFrostedMoreHeavilyByBeingMoreSolid_data()
{
    addBothThemes();
}

void TestTheme::theDeskIsFrostedMoreHeavilyByBeingMoreSolid()
{
    // The plan's "frosted more heavily" round the page. Under Route A the
    // desktop frosts the whole window by one amount, so the only way the desk
    // can be more frosted than the chrome is to let less of the desktop
    // through: a higher solidity than the sheet every chrome region wears
    // (§3.11).
    QFETCH(QString, theme);
    const QJsonObject table = glassTable(theme);
    const double desk = solidity(table, QStringLiteral("--glass-desk"));
    for (const QString &region : {QStringLiteral("--glass-sheet")}) {
        const double s = solidity(table, region);
        QVERIFY2(desk > s, qPrintable(QStringLiteral("--glass-desk %1 is not more solid "
                                                     "than %2 %3")
                                          .arg(desk)
                                          .arg(region)
                                          .arg(s)));
    }
}

void TestTheme::theGlassTokensNeverReachTheColourTable()
{
    // Glass is a layer only the see-through main window wears. Its tokens are
    // generated beside `colour` and not into it, so `Tokens::colour` — and with
    // it the palette and app.qss — never has them, and solid mode cannot pick
    // one up by accident. `Tokens::glassColour` is the one way in, and it
    // resolves every row in both themes.
    const Tokens::Theme was = Tokens::theme();
    const auto restore = qScopeGuard([was] { Tokens::setTheme(was); });
    for (const Tokens::Theme t : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
        Tokens::setTheme(t);
        for (const QString &token : glassRegions) {
            QVERIFY2(!Tokens::colour(token).isValid(),
                     qPrintable(token + " has reached the colour table"));
            QVERIFY2(Tokens::glassColour(token).isValid(),
                     qPrintable(token + " does not resolve through Tokens::glassColour"));
        }
    }
    QCOMPARE(Tokens::glassNames().size(), glassRegions.size());
}

// ------------------------------------------------- §14.26's two metrics (JAN-456)

void TestTheme::theScaleTableIsWhatPxActuallyDoes()
{
    // docs/DESIGN-TOKENS.md §2 is a table of what each interface scale does to
    // a metric, and until JAN-456 it was a table of what nothing did: the
    // preference holding the scale was read, validated, shown in the dialog and
    // written back, and no widget ever asked for it. So the table is asserted
    // against `Tokens::px` itself, row by row, in both the columns §2 states —
    // the icon raster and the hairline, which is the only metric with a rule of
    // its own.
    const QJsonArray rows = scaleTable();
    QVERIFY2(!rows.isEmpty(), "spec/tokens.json has no §2 scale table in it");

    const ScaleGuard restore;
    for (const QJsonValue &row : rows) {
        const QJsonObject r = row.toObject();
        bool ok = false;
        const double multiplier = r.value(QStringLiteral("multiplier")).toString().toDouble(&ok);
        QVERIFY2(ok, qPrintable(QStringLiteral("§2 multiplier \"%1\" is not a number")
                                    .arg(r.value(QStringLiteral("multiplier")).toString())));
        const int icon = pxCell(r.value(QStringLiteral("icon-raster")).toString());
        const int hairline = pxCell(r.value(QStringLiteral("hairline-border")).toString());

        Tokens::setScale(multiplier);
        QCOMPARE(Tokens::scale(), multiplier);
        QCOMPARE(Tokens::px(QStringLiteral("icon")), icon);
        QCOMPARE(Tokens::px(QStringLiteral("hairline")), hairline);
    }
}

void TestTheme::aScaleOfOneMovesNothing()
{
    // The spec authors its metrics at 100%, so at 100% this must be the
    // identity — every one of them, not a sample. `--handle` is the case that
    // makes it worth asserting: it is 7px because an on-canvas handle wants a
    // centre pixel, and a scaler that rounded metrics to even unconditionally
    // would make it 8 at the scale nobody has touched.
    const ScaleGuard restore;
    QHash<QString, int> at100;
    const QStringList names = Tokens::metricNames();
    QVERIFY(!names.isEmpty());
    for (const QString &name : names)
        at100.insert(name, Tokens::px(name));

    Tokens::setScale(1.0);
    for (const QString &name : names)
        QCOMPARE(Tokens::px(name), at100.value(name));

    // And above it, something has to move, or the control is dead again.
    Tokens::setScale(1.5);
    QVERIFY2(Tokens::px(QStringLiteral("btn")) > at100.value(QStringLiteral("btn")),
             "a toolbar button is the same size at 150% as at 100%");
    QVERIFY2(Tokens::px(QStringLiteral("region-menubar"))
                 > at100.value(QStringLiteral("region-menubar")),
             "the menu bar is the same height at 150% as at 100%");
    QVERIFY2(Tokens::px(QStringLiteral("type-base")) > at100.value(QStringLiteral("type-base")),
             "the chrome text is the same size at 150% as at 100%");

    // And the five that are not chrome must not have moved with it. The window
    // minimums are measured against the screen: at 150% a scaled
    // `--window-min-w` is 1536px, wider than the 1440 Jan works on, and asking
    // for bigger text would have left him unable to put the window down. The
    // pasteboard margin is 24 mm of paper, which is not a chrome length at all.
    for (const char *name : {"pasteboard-margin", "window-min-w", "window-min-h",
                             "region-canvas-min-w", "region-canvas-min-h"}) {
        const QString token = QString::fromLatin1(name);
        QVERIFY2(Tokens::px(token) == at100.value(token),
                 qPrintable(QStringLiteral("--%1 followed the chrome scale: %2 -> %3")
                                .arg(token)
                                .arg(at100.value(token))
                                .arg(Tokens::px(token))));
    }
}

void TestTheme::theIconSizePreferenceReplacesTheToken()
{
    // §14.26's Appearance ▸ Icon size *is* `--icon`, and this is the whole path
    // it takes: `main.cpp` puts the preference into the token before the first
    // window. Every size the dialog offers has to arrive intact.
    const ScaleGuard restore;
    const int btn = Tokens::px(QStringLiteral("btn"));
    const int btnSmall = Tokens::px(QStringLiteral("btn-sm"));
    for (const int size : App::kIconSizes) {
        Tokens::setMetric(QStringLiteral("icon"), size);
        QCOMPARE(Tokens::px(QStringLiteral("icon")), size);
        // And it still fits in the button it is drawn in. `--btn` is sized
        // round the token's own 20px, so a size offered here that the button
        // cannot hold would be a preference whose only effect is clipping.
        QVERIFY2(size <= btn && size <= btnSmall,
                 qPrintable(QStringLiteral("a %1px icon does not fit a %2px button")
                                .arg(size)
                                .arg(qMin(btn, btnSmall))));
    }

    // The default has to be the spec's own value, or launching PAGEdesigner
    // with nothing in the config file would shrink every icon in the window
    // back off the size JAN-461 settled on.
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QCOMPARE(App::Preferences().iconSize, Tokens::px(QStringLiteral("icon")));
    QVERIFY2(App::kIconSizes.contains(App::Preferences().iconSize),
             "the default icon size is not one of the sizes the dialog offers");

    // And the preference is scaled along with everything else: a person who
    // asks for 24px icons at 150% is asking for a 150% window, not for 24px.
    Tokens::setMetric(QStringLiteral("icon"), 24);
    Tokens::setScale(1.5);
    QCOMPARE(Tokens::px(QStringLiteral("icon")), 36);
}

void TestTheme::aPreferenceCannotInventAMetric()
{
    // The same rule as `anOverrideCannotInventAToken`, for the same reason: a
    // preference re-states the spec's vocabulary, it does not extend it. A
    // typo here would otherwise sit in the table unread for ever.
    const ScaleGuard restore;
    const QStringList before = Tokens::metricNames();
    QTest::ignoreMessage(QtWarningMsg,
                         "Tokens: --not-a-metric is not a metric in the spec, so it cannot be "
                         "set.");
    Tokens::setMetric(QStringLiteral("not-a-metric"), 40);
    QCOMPARE(Tokens::metricNames(), before);
    QCOMPARE(Tokens::px(QStringLiteral("not-a-metric"), 7), 7);
}

void TestTheme::anIconsOnePixelLineIsOnePixelAtEveryIconSize_data()
{
    QTest::addColumn<int>("size");
    for (int size : App::kIconSizes)
        QTest::newRow(qPrintable(QStringLiteral("%1px").arg(size))) << size;
}

void TestTheme::anIconsOnePixelLineIsOnePixelAtEveryIconSize()
{
    // JAN-991, Jan: *"the icons (on the left icon bar) are too dark... like
    // they are 'bold'"*. The set is drawn on a 16px grid with 1-unit strokes
    // on half-units; the default `--icon` is 20, and scaling that grid by 1.25
    // smeared every line over two pixel columns. Tool > Table's left edge is
    // such a line, at x = 2.5. On the grid it is one column of full ink per
    // grid multiple with a clear column either side; a return to scaling puts
    // part-inked columns where those clear ones are.
    QFETCH(int, size);
    Icons::themeChanged();
    const QImage img = Icons::pixmap(QStringLiteral("tool-table"), size, Icons::Tone::Normal)
                           .toImage()
                           .convertToFormat(QImage::Format_ARGB32);
    QVERIFY(!img.isNull());
    const int device = img.width();
    QCOMPARE(img.height(), device);
    const int k = device / 16; // whole grid multiples drawn
    QVERIFY2(k >= 1, "an icon box smaller than its own grid");
    const int inset = (device - 16 * k) / 2;
    // A row through the body: below the header band (ends at 5.5), above the
    // rule at y = 9.
    const int y = inset + 7 * k;
    const auto alphaAt = [&](int x) { return qAlpha(img.pixel(x, y)); };

    for (int i = 0; i < k; ++i)
        QVERIFY2(alphaAt(inset + 2 * k + i) >= 250,
                 qPrintable(QStringLiteral("the edge column %1 is not full ink (alpha %2)")
                                .arg(inset + 2 * k + i)
                                .arg(alphaAt(inset + 2 * k + i))));
    QVERIFY2(alphaAt(inset + 2 * k - 1) <= 5,
             qPrintable(QStringLiteral("ink outside the edge (alpha %1): the line is wider "
                                       "than its grid — the icon was scaled off it")
                            .arg(alphaAt(inset + 2 * k - 1))));
    QVERIFY2(alphaAt(inset + 3 * k) <= 5,
             qPrintable(QStringLiteral("ink inside the edge (alpha %1): the line is wider "
                                       "than its grid — the icon was scaled off it")
                            .arg(alphaAt(inset + 3 * k))));
}

// ----------------------------------------------- the real window, under darkly

void TestTheme::theStyleIsDarklyInThisTest()
{
    // The negative control for everything below. JAN-218's fault only exists
    // under Jan's own style, so a run that quietly came up under Fusion would
    // pass `theMenuBarFollowsTheScheme` while proving nothing at all — which is
    // exactly how the fault survived every offscreen render the suite shot.
    //
    // `app/tests/CMakeLists.txt` sets QT_QPA_PLATFORMTHEME=kde and
    // QT_STYLE_OVERRIDE=darkly for this test. If `darkly6.so` is not on the
    // machine, say so and skip rather than pass: a guard that cannot see the
    // thing it guards should not report success.
    if (!m_style.contains(QStringLiteral("darkly"), Qt::CaseInsensitive)) {
        QSKIP(qPrintable(QStringLiteral(
            "the style is '%1', not darkly — this machine has no darkly6.so, so the "
            "menu-bar checks below cannot see what they are for").arg(m_style)));
    }

    // And it really is the style doing the painting, not a proxy standing in
    // for it: ModernStyle sits *under* the stylesheet precisely so the platform
    // style keeps every surface it already owned, the menu bar included.
    QVERIFY(ModernStyle::installed() != nullptr);
}

void TestTheme::theMenuBarFollowsTheScheme_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::addColumn<int>("mode");
    for (const auto &row : {std::pair<const char *, const char *>{"mocha",
                                                                  "scheme-dark.json"},
                            {"light desktop", "scheme-light.json"}}) {
        for (const auto &m : {std::pair<const char *, DesktopTheme::Mode>
                                  {"follow", DesktopTheme::Mode::Auto},
                              {"light", DesktopTheme::Mode::Light},
                              {"dark", DesktopTheme::Mode::Dark}}) {
            QTest::newRow(qPrintable(QStringLiteral("%1, %2").arg(row.first, m.first)))
                << QString::fromLatin1(row.second) << int(m.second);
        }
    }
}

void TestTheme::theMenuBarFollowsTheScheme()
{
    // Acceptance criterion 1: a real window, under Jan's `darkly`, in all three
    // Appearance modes, with the menu bar following the scheme.
    QFETCH(QString, fixtureName);
    QFETCH(int, mode);

    stage(fixtureName);
    DesktopTheme::setMode(DesktopTheme::Mode(mode));
    DesktopTheme::install();

    const DesktopTheme::Resolved r = DesktopTheme::resolve(DesktopTheme::Mode(mode));
    QVERIFY(r.havePalette);
    qApp->setPalette(r.palette);
    Tokens::setTheme(r.dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    Tokens::setOverrides(DesktopTheme::overridesFor(r.palette));
    qApp->setStyleSheet(Tokens::stylesheet());

    MainWindow window;
    window.resize(1280, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QMenuBar *bar = window.menuBar();
    QVERIFY(bar);
    QVERIFY(bar->height() > 0);

    DesktopTheme::applyToMenuBar(bar);
    qApp->processEvents();

    const QColor want = Flat::tone(r.palette, Flat::barRung(r.palette));
    const QColor got = barPixel(&window, bar);
    QVERIFY(got.isValid());

    // The number *and* the pixel. Handing the bar the application palette back
    // fixes the first and not the second: `darkly` does not read the palette
    // for this bar's background, so the fill has to be stated in a sheet.
    //
    // Both halves are compared as a **colour** and not as a lightness, which is
    // JAN-511. They were `Flat::dl(...) < 1.0` and `> ToneMinDL`, and that only
    // ever worked because no fixture's rung happened to sit near darkly's own
    // L* 12.22: flooring the ladder puts the mirrored light fixture's bar on
    // #281d12, dL* 0.45 off darkly's #1d2027 and a completely different colour
    // — so the old pair would have passed this row whichever of the two the
    // style had painted. A solid stylesheet fill grabbed off an offscreen
    // surface is exact, so there is nothing for a tolerance to absorb.
    QCOMPARE(got.rgb(), want.rgb());
    QVERIFY2(got.rgb() != darklyBar.rgb(),
             qPrintable(QStringLiteral("the menu bar is still wearing darkly's %1")
                            .arg(darklyBar.name())));
    // JAN-982, PAGE-2: on a light window the bar, its pulldowns and the
    // ruler's page extent are one grey — all three `--surface-raised`.
    if (!r.dark)
        QCOMPARE(got.rgb(), Tokens::colour(QStringLiteral("surface-raised")).rgb());

    // The accent behind an open menu is the scheme's, not darkly's. This is the
    // role a stylesheet cannot state without spelling out a colour per role,
    // and the one that reverted intermittently in the suite — four of seven
    // apps, then three, then four again, a different set each run — so it is
    // asserted after a few more trips through the event loop than the fill
    // needs.
    //
    // This is the assertion the whole test exists for, and it does bite: run
    // with `ModernStyle::install()` taken out, Highlight comes out `#3daee9`
    // and this fails. See `DesktopTheme::applyToMenuBar` for what currently
    // holds it up and which half of that is on purpose.
    for (int i = 0; i < 5; ++i)
        qApp->processEvents();
    for (const auto role : {QPalette::Highlight, QPalette::Window,
                            QPalette::WindowText, QPalette::HighlightedText}) {
        // `.rgb()` rather than the QColor: see `aMirroredColourStillCompares`.
        QCOMPARE(bar->palette().color(role).rgb(), r.palette.color(role).rgb());
    }

    Tokens::clearOverrides();
}

void TestTheme::appearanceOffersThreeModes()
{
    stage(QStringLiteral("scheme-dark.json"));
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // View ▸ Appearance → Follow desktop / Light / Dark, where the rest of the
    // suite keeps it.
    QMenu *view = window.findChild<QMenu *>(QStringLiteral("view"));
    QVERIFY2(view, "the window has no View menu");
    QMenu *appearance = view->findChild<QMenu *>(QStringLiteral("view.appearance"),
                                                 Qt::FindDirectChildrenOnly);
    QVERIFY2(appearance, "View has no Appearance submenu");

    // The three modes, then the Glass switch beside them (JAN-1132): a
    // separator, Glass, and the line under it that says why it is greyed out.
    const QList<QAction *> all = appearance->actions();
    QCOMPARE(all.size(), 6);
    QVERIFY(all.at(3)->isSeparator());
    QCOMPARE(all.at(4)->objectName(), QStringLiteral("view.appearance.glass"));
    QCOMPARE(all.at(5)->objectName(), QStringLiteral("view.appearance.glass-note"));
    const QList<QAction *> acts = all.mid(0, 3);
    QCOMPARE(acts.at(0)->text(), QStringLiteral("Follow desktop"));
    QCOMPARE(acts.at(1)->text(), QStringLiteral("Light"));
    QCOMPARE(acts.at(2)->text(), QStringLiteral("Dark"));

    // Exactly one is ticked, and it is the one in force.
    int checked = 0;
    for (QAction *a : acts) {
        QVERIFY(a->isCheckable());
        checked += a->isChecked() ? 1 : 0;
    }
    QCOMPARE(checked, 1);

    // Choosing one repaints live rather than asking for a restart, and the
    // choice is remembered — and the tooltip says what following the desktop
    // has actually resolved to, so "it is still grey" can be read off the menu.
    acts.at(2)->trigger();
    qApp->processEvents();
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);
    QVERIFY(acts.at(2)->isChecked());
    QVERIFY(DesktopTheme::describe().contains(QStringLiteral("Dark")));

    acts.at(0)->trigger();
    qApp->processEvents();
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Auto);
    QVERIFY(DesktopTheme::describe().startsWith(QStringLiteral("Following the desktop")));
}

void TestTheme::theBarsToggleIsAtTheEndOfTheMenuBar()
{
    stage(QStringLiteral("scheme-dark.json"));
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // The right-hand end of a QMenuBar is its corner widget; there is nowhere
    // else to put one (JAN-461). This test only asks *where* it is and whether
    // it names the mode in force — it changes no mode, because after
    // `DesktopTheme::install()` every mode change re-resolves the scheme and
    // re-applies the application stylesheet, and doing that repeatedly through
    // a whole MainWindow costs minutes. What the toggle *does* is the next test
    // and does not need a window to be true.
    // The corner holds a row since JAN-994 — Create with AI, then the toggle —
    // so the toggle is looked for inside it.
    QWidget *corner = window.menuBar()->cornerWidget(Qt::TopRightCorner);
    QVERIFY2(corner, "the menu bar has nothing in its top-right corner");
    auto *toggle = corner->findChild<QToolButton *>(QStringLiteral("appearanceToggle"));
    QVERIFY2(toggle, "the menu bar has no appearance toggle in its top-right corner");
    QVERIFY2(toggle->text().contains(DesktopTheme::modeLabel(DesktopTheme::mode())),
             qPrintable(QStringLiteral("toggle says \"%1\" in %2")
                            .arg(toggle->text(),
                                 DesktopTheme::modeLabel(DesktopTheme::mode()))));

    // Rebuilding the menus must not leave a second button behind.
    QCOMPARE(window.menuBar()->findChildren<QToolButton *>(
                 QStringLiteral("appearanceToggle")).size(), 1);
}

void TestTheme::aCheckedToolIsAnIconAndNotABlock_data()
{
    QTest::addColumn<QString>("fixtureName");
    QTest::addColumn<int>("mode");
    QTest::newRow("a light desktop") << QStringLiteral("scheme-light.json")
                                     << int(DesktopTheme::Mode::Light);
    QTest::newRow("mocha, Jan's own") << QStringLiteral("scheme-dark.json")
                                      << int(DesktopTheme::Mode::Dark);
}

void TestTheme::aCheckedToolIsAnIconAndNotABlock()
{
    // JAN-775's acceptance, read off the pixels of a real window rather than
    // off the token table: *"each of the three icons Jan identifies reads as an
    // icon rather than a block"*. `theSelectedFillCarriesInkThatReadsOnIt` is
    // the arithmetic; this is the picture, and it is the half that would have
    // caught the fault, because the arithmetic was never wrong about the
    // numbers it was given — it was given the window's ink for a surface that
    // is not the window.
    QFETCH(QString, fixtureName);
    QFETCH(int, mode);

    stage(fixtureName);
    DesktopTheme::setMode(DesktopTheme::Mode(mode));
    DesktopTheme::install();
    const DesktopTheme::Resolved r = DesktopTheme::resolve(DesktopTheme::Mode(mode));
    QVERIFY(r.havePalette);
    qApp->setPalette(r.palette);
    Tokens::setTheme(r.dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    Tokens::setOverrides(DesktopTheme::overridesFor(r.palette));
    qApp->setStyleSheet(Tokens::stylesheet());
    Icons::themeChanged(); // the tones are baked into the pixmaps

    MainWindow window;
    window.resize(1280, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // A tool is the plainest checked control in the window and the one Jan
    // named — "selected highlight dark over dark icon" — and the rail is the
    // bar his *"not elsewhere"* points at.
    window.setTool(QStringLiteral("guide"));
    qApp->processEvents();

    QToolButton *checked = nullptr;
    for (QToolButton *b : window.findChildren<QToolButton *>()) {
        if (b->isChecked() && b->isVisible() && b->isEnabled() && !b->icon().isNull()) {
            checked = b;
            break;
        }
    }
    QVERIFY2(checked, "no checked tool button with an icon in the window");

    const QImage shot = window.grab().toImage();
    // The **icon's own rect**, centred, and not the button's. A first pass read
    // the whole button inset by 3px and reported a false pass on the mocha row:
    // its brightest-against-the-fill pixel was #323233, which is
    // `--surface-toolbar` — the rail showing through the radius at the corner —
    // so the case was measuring the bar behind the button rather than the glyph
    // on it, and would have gone on passing with the ink unreadable.
    QRect box(QPoint(), checked->iconSize());
    box.moveCenter(checked->rect().center());
    box.moveTopLeft(checked->mapTo(&window, box.topLeft()));
    QVERIFY(shot.rect().contains(box));

    // The fill is whatever the icon's box has most of, and it has to *be* the
    // checked fill — read rather than assumed, because `darkly` is polishing
    // this window and the question is what it actually painted.
    QHash<QRgb, int> tally;
    for (int y = box.top(); y <= box.bottom(); ++y)
        for (int x = box.left(); x <= box.right(); ++x)
            ++tally[shot.pixel(x, y)];
    QRgb fill = 0;
    int most = 0;
    for (auto it = tally.cbegin(); it != tally.cend(); ++it) {
        if (it.value() > most) {
            most = it.value();
            fill = it.key();
        }
    }
    QVERIFY(most > 0);
    QCOMPARE(QColor(fill).rgb(),
             Tokens::colour(QStringLiteral("surface-active")).rgb());

    double best = 1.0;
    QRgb ink = fill;
    for (auto it = tally.cbegin(); it != tally.cend(); ++it) {
        const double c = Flat::contrast(QColor(it.key()), QColor(fill));
        if (c > best) {
            best = c;
            ink = it.key();
        }
    }

    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/jan775-checked-tool-%1.png")
                            .arg(r.dark ? QStringLiteral("dark") : QStringLiteral("light"));
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the %s window's checked tool was rendered to %s; fill %s, ink %s, %.2f:1",
          r.dark ? "dark" : "light", qPrintable(out), qPrintable(QColor(fill).name()),
          qPrintable(QColor(ink).name()), best);

    QVERIFY2(best >= Flat::InkMinContrast,
             qPrintable(QStringLiteral("the checked tool's fill is %1 and the most "
                                       "contrasting thing drawn on it is %2, at %3:1 — "
                                       "under the %4:1 floor. That is a block and not an "
                                       "icon (JAN-775); the shot is at %5")
                            .arg(QColor(fill).name(), QColor(ink).name())
                            .arg(best, 0, 'f', 2)
                            .arg(Flat::InkMinContrast, 0, 'f', 1)
                            .arg(out)));

    // ------------------------------------------------------------- JAN-886
    //
    // Everything above passed on the window Jan called *"the black boxes in the
    // white tabs"* — the plate was `#252c5d`, the glyph `#c8beff`, and 7.68:1
    // between them. A ratio cannot see a block, because a block and an icon
    // differ in *which of the two marks is the big one*, and both readings are
    // the same pair of colours.
    //
    // So read the whole control rather than the glyph's box, and ask the
    // question a person's eye asks first: **is the plate the dark thing, or is
    // the glyph?** In this look a checked control is always a pale plate
    // carrying dark ink — which is what the dark row has always drawn, and what
    // the light row now draws too. A dark plate with a pale glyph knocked out of
    // it is the inverse, and it is the fault, on either polarity.
    const QRect control(checked->mapTo(&window, QPoint()), checked->size());
    QVERIFY(shot.rect().contains(control));

    int plateCount = 0;
    int glyphCount = 0;
    for (int y = control.top(); y <= control.bottom(); ++y) {
        for (int x = control.left(); x <= control.right(); ++x) {
            const QColor px = QColor(shot.pixel(x, y));
            if (px.rgb() == QColor(fill).rgb())
                ++plateCount;
            else if (Flat::contrast(px, QColor(fill)) >= Flat::InkMinContrast)
                ++glyphCount;
        }
    }
    const double area = control.width() * control.height();
    QVERIFY(area > 0);
    qInfo("  the control is %dx%d: plate %s is %.1f%% of it, ink at or past %.1f:1 is "
          "%.1f%%; plate L* %.1f, glyph L* %.1f",
          control.width(), control.height(), qPrintable(QColor(fill).name()),
          100.0 * plateCount / area, Flat::InkMinContrast, 100.0 * glyphCount / area,
          Flat::lstar(QColor(fill)), Flat::lstar(QColor(ink)));

    QVERIFY2(Flat::lstar(QColor(ink)) < Flat::lstar(QColor(fill)),
             qPrintable(QStringLiteral("the checked tool's plate is %1 at L* %2 and the "
                                       "glyph knocked out of it is %3 at L* %4 — the glyph "
                                       "is the *lighter* mark, so the plate is the dark one "
                                       "and the control reads as a filled block with a "
                                       "highlight in it rather than as an icon. A checked "
                                       "control in this look is a pale plate carrying dark "
                                       "ink, on both polarities (JAN-886). The shot is at "
                                       "%5, and the plate is %6% of the control against "
                                       "the glyph's %7%.")
                            .arg(QColor(fill).name())
                            .arg(Flat::lstar(QColor(fill)), 0, 'f', 1)
                            .arg(QColor(ink).name())
                            .arg(Flat::lstar(QColor(ink)), 0, 'f', 1)
                            .arg(out)
                            .arg(100.0 * plateCount / area, 0, 'f', 1)
                            .arg(100.0 * glyphCount / area, 0, 'f', 1)));

    // And a floor under the glyph itself, so an icon that stops being drawn at
    // all cannot pass the test above by default. Deliberately well under what
    // either row measures — this is the "there is nothing there" trip, not a
    // second opinion on the shape.
    QVERIFY2(glyphCount >= int(MinGlyphShare * area),
             qPrintable(QStringLiteral("only %1% of the checked control carries ink that "
                                       "reads on its plate, under the %2% floor — there is "
                                       "no glyph on it to read (JAN-886). The shot is at %3")
                            .arg(100.0 * glyphCount / area, 0, 'f', 1)
                            .arg(100.0 * MinGlyphShare, 0, 'f', 1)
                            .arg(out)));

    // The one place the knocked-out tones could land somewhere there is no
    // fill: Qt draws a **checked menu item**'s icon with `QIcon::On` as well,
    // and a menu's check is an indicator beside the words rather than a band
    // under them — so an `On` pixmap meant for `--surface-active` would be
    // knocked out against `--surface-raised`, which is a rung of the ladder.
    //
    // The window is built so that this cannot arise: `MainWindow::buildToolBars`
    // only ever puts an icon on an action so that a *toolbar button* adopting it
    // comes out with one — "a menu shows words" — and no action that is
    // checkable is given one. Asserted rather than trusted, because it is a
    // property of 400-odd controls and nothing else would notice it changing.
    for (QAction *a : window.findChildren<QAction *>()) {
        if (!a->isCheckable() || a->icon().isNull() || !a->isIconVisibleInMenu())
            continue;
        QFAIL(qPrintable(QStringLiteral("the checkable action \"%1\" carries an icon a "
                                        "menu would show: Qt draws a checked item's icon "
                                        "with QIcon::On, which is the tone knocked out of "
                                        "--surface-active, and a menu row has no such "
                                        "fill. Either leave the icon off the action or "
                                        "setIconVisibleInMenu(false) (JAN-775).")
                             .arg(a->text().remove(QLatin1Char('&')))));
    }

    Tokens::clearOverrides();
    Icons::themeChanged();
}

void TestTheme::theChromeTextIsTheSpecsSizeAndNotTheDesktops()
{
    // JAN-456. Qt keeps a per-class font table beside the application's
    // default font, a platform theme fills it from the desktop's own settings,
    // and it **wins**. On Jan's machine `QApplication::font("QMenuBar")` was
    // his desktop's 10pt menu font while `QApplication::font()` held the 14px
    // the spec asked for, so `--type-base` and the interface scale both
    // reached a number nothing painted with. Exactly JAN-218's shape, one
    // table over — `DesktopTheme::applyChromeFont` is the argument.
    //
    // The table is *made* here rather than waited for, and that is the honest
    // way round. Whether a given run's platform theme fills it depends on the
    // machine, the session and whether `kdeglobals` is where this process can
    // see it — measured: this executable's own process has no entry for
    // QMenuBar, while the application under the same two environment variables
    // does. A test that only asked would therefore have passed with the fix
    // removed, which is no test at all; it was written that way first and the
    // negative control caught it. So the condition is set up explicitly: a
    // class entry that is not the spec's size, which is precisely what a
    // platform theme leaves behind.
    const int base = Tokens::px(QStringLiteral("type-base"), 14);
    QVERIFY(base > 0);

    const char *const watched[] = {"QMenuBar", "QMenu", "QStatusBar", "QLabel", "QToolButton"};
    const int desktopSize = base > 10 ? base - 4 : base + 4;
    const auto playTheDesktopsPart = [&] {
        for (const char *cls : watched) {
            QFont f = QApplication::font(cls);
            f.setPixelSize(desktopSize);
            QApplication::setFont(f, cls);
        }
    };

    playTheDesktopsPart();
    QCOMPARE(QApplication::font("QMenuBar").pixelSize(), desktopSize);

    DesktopTheme::applyChromeFont();
    QCOMPARE(QApplication::font().pixelSize(), base);
    for (const char *cls : watched) {
        QVERIFY2(QApplication::font(cls).pixelSize() == base,
                 qPrintable(QStringLiteral("%1 is set in %2px and the spec says %3px — the "
                                           "platform theme still owns it")
                                .arg(QString::fromLatin1(cls))
                                .arg(QApplication::font(cls).pixelSize())
                                .arg(base)));
    }

    // And it survives the next stylesheet, because setting one is what rebuilt
    // the table in the first place. This is the half that cannot be called
    // once and forgotten: Jan's wallpaper regenerates on its own, every
    // regeneration re-applies the sheet, and without the call inside
    // `restyle()` the window would start correct and quietly shrink its own
    // text some minutes later.
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    playTheDesktopsPart();
    qApp->setStyleSheet(qss);
    DesktopTheme::applyChromeFont();
    QCOMPARE(QApplication::font("QMenuBar").pixelSize(), base);

    // And it has to survive the *palette* too, which is no longer an academic
    // question: JAN-364 moved `QApplication::setPalette` to after the sheet for
    // speed, and merging that with this fix left it after `applyChromeFont` as
    // well. If a palette change rebuilt the per-class table the way setting a
    // sheet does, every scheme change would silently undo the chrome size with
    // the one call already spent — the original bug back, on a timer, because
    // Jan's wallpaper moves the scheme on its own. Asserted here rather than
    // reasoned about from Qt's sources, since the whole class of fault on this
    // card was a number that was right and a pixel that was not.
    //
    // The application's *default* font has to be moved off the spec's size
    // first, and that is the whole reason this is a dozen lines rather than
    // two. `QApplication::font(cls)` answers with the default font for a class
    // that has no entry — and `applyChromeFont` has just set that default to
    // `base` as well, so a table emptied by the palette would still answer
    // `base` and the check would pass without testing anything. Exactly the
    // vacuous shape the comment above describes catching once already. With
    // the default at `desktopSize`, a lost entry answers `desktopSize`.
    //
    // The order of those two writes is load-bearing, and getting it wrong is
    // what the first version of this block did: **`QApplication::setFont` with
    // no class name empties the per-class table**, the same way setting a
    // stylesheet does. Measured — moving the default with the entries already
    // in place dropped `font("QMenuBar")` from 14px to 10px with no palette
    // anywhere near it. So the decoy default goes in *first* and the entries
    // are written over the top of it, and the clear is asserted rather than
    // left as a remark, because it is also why `applyChromeFont` sets the
    // default before it walks its class list and not after.
    const QFont restoreDefault = QApplication::font();
    QFont decoy = restoreDefault;
    decoy.setPixelSize(desktopSize);
    QApplication::setFont(decoy);
    QCOMPARE(QApplication::font("QMenuBar").pixelSize(), desktopSize); // no entry survived it

    for (const char *cls : watched) {
        QFont f = decoy;
        f.setPixelSize(base);
        QApplication::setFont(f, cls);
    }
    QCOMPARE(QApplication::font("QMenuBar").pixelSize(), base); // the entry, not the default

    const QPalette borrowed = qApp->palette();
    QPalette moved = borrowed;
    moved.setColor(QPalette::Window, borrowed.color(QPalette::Window).lighter(110));
    qApp->setPalette(moved);
    const int afterPalette = QApplication::font("QMenuBar").pixelSize();
    qApp->setPalette(borrowed);
    QApplication::setFont(restoreDefault);
    QVERIFY2(afterPalette == base,
             qPrintable(QStringLiteral("a palette change dropped the menu bar to %1px and the "
                                       "spec says %2px — `QApplication::setPalette` empties the "
                                       "per-class font table the way a stylesheet does, so "
                                       "`applyChromeFont` has to run after it in `restyle`, "
                                       "not before it")
                            .arg(afterPalette)
                            .arg(base)));

    // Put the table back where this case found it, so the window the next case
    // builds is not wearing a font this one invented.
    for (const char *cls : watched)
        QApplication::setFont(QApplication::font(), cls);
}

void TestTheme::theMenuBarsItemsAreCentredInIt()
{
    // JAN-456, and it is a measurement rather than a reading of the stylesheet
    // on purpose. The bar wears *two* sheets — `app/app.qss` and the one
    // `DesktopTheme::stateBar` puts on the widget, which beats it for every
    // property it names — and on a machine with a scheme to follow the widget
    // sheet is the one in force. Whether the items ended up centred is a
    // question about the rects Qt laid out, not about either sheet.
    stage(QStringLiteral("scheme-dark.json"));
    MainWindow window;
    window.resize(1280, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    QMenuBar *bar = window.menuBar();
    QCOMPARE(bar->height(), Tokens::px(QStringLiteral("region-menubar")));

    const QList<QAction *> items = bar->actions();
    QVERIFY2(!items.isEmpty(), "the menu bar has no menus on it");

    // `actionGeometry` is not the measurement. Qt gives a menu-bar item the
    // full height of the bar and the stylesheet's vertical padding centres the
    // *label* inside that rect, so the rects are flush top and bottom whether
    // the labels are centred or pinned to the top — which is exactly the state
    // JAN-461 found and fixed. So this reads the lettering itself, off the
    // grabbed window.
    const QImage shot = window.grab().toImage();
    const QColor fill = barPixel(&window, bar);
    QVERIFY(fill.isValid());

    // The seam is drawn inside the bar's own rect along its bottom edge, so the
    // room the labels are centred in is the bar less the seam.
    const int seam = Tokens::px(QStringLiteral("seam"), 2);
    const QPoint origin = bar->mapTo(&window, QPoint(0, 0));
    int measured = 0;
    for (QAction *item : items) {
        const QRect r = bar->actionGeometry(item);
        if (r.isEmpty() || item->text().isEmpty())
            continue; // a hidden menu has no rect, and a separator no label

        const QRect band(origin.x() + r.left(), origin.y(), r.width(),
                         bar->height() - seam);
        if (!shot.rect().contains(band))
            continue;
        const QPair<int, int> ink = inkRows(shot, band, fill);
        if (ink.first < 0)
            continue; // nothing drawn here to measure

        const int above = ink.first - band.top();
        const int below = band.bottom() - ink.second;
        // The tolerance is the face's own descent, and that is the principled
        // number rather than a round one: what a line of text *centres* is its
        // line box, and the ink inside that box reaches the bottom of it only
        // when the label has a descender in it. "Arrange" has a `g` and "File"
        // has nothing below the baseline, so the two cannot have the same air
        // under them however well they are centred. The fault this is watching
        // for is nothing like that size — a label pinned to the top of a 48px
        // bar leaves about 4px above it and 30px below.
        const int slack = qMax(2, bar->fontMetrics().descent());
        QVERIFY2(qAbs(above - below) <= slack,
                 qPrintable(QStringLiteral("\"%1\" has %2px of air above its lettering and "
                                           "%3px below, in a %4px bar (descent %5)")
                                .arg(item->text())
                                .arg(above)
                                .arg(below)
                                .arg(bar->height())
                                .arg(slack)));
        // And the bar really is taller than the lettering needs — a tall bar
        // with tall labels filling it is not what was asked for and would pass
        // the check above.
        QVERIFY2(above >= 4 && below >= 4,
                 qPrintable(QStringLiteral("\"%1\" nearly fills the %2px bar: %3px above, "
                                           "%4px below")
                                .arg(item->text())
                                .arg(bar->height())
                                .arg(above)
                                .arg(below)));
        ++measured;
    }
    QVERIFY2(measured > 0, "no menu-bar label had any ink on it to measure");
}

void TestTheme::theScaleReachesTheWindowsOwnRegions()
{
    // The end of the path §14.26's Interface scale takes: not that `px()`
    // multiplies — `theScaleTableIsWhatPxActuallyDoes` has that — but that a
    // window built afterwards is actually bigger. This is the assertion that
    // would have failed for the whole life of the preference.
    const ScaleGuard restore;
    stage(QStringLiteral("scheme-dark.json"));

    const int barAt100 = Tokens::px(QStringLiteral("region-menubar"));
    const int statusAt100 = Tokens::px(QStringLiteral("region-status"));

    Tokens::setScale(1.5);
    const int barAt150 = Tokens::px(QStringLiteral("region-menubar"));
    QVERIFY(barAt150 > barAt100);

    MainWindow window;
    window.resize(1280, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    QCOMPARE(window.menuBar()->height(), barAt150);
    QCOMPARE(window.statusBar()->height(), Tokens::px(QStringLiteral("region-status")));
    QVERIFY2(window.statusBar()->height() > statusAt100,
             qPrintable(QStringLiteral("the status bar is %1px at 150%, and was %2px at 100%")
                            .arg(window.statusBar()->height())
                            .arg(statusAt100)));
}

void TestTheme::theBarsToggleCyclesTheModeAndFollowsTheMenu()
{
    stage(QStringLiteral("scheme-dark.json"));

    // The control on its own, with no window around it. Both of these are the
    // same widgets the window builds, wired by the same two calls.
    QWidget holder;
    auto *toggle = qobject_cast<QToolButton *>(DesktopTheme::appearanceToggle(&holder));
    QVERIFY(toggle);
    QScopedPointer<QMenu> appearance(DesktopTheme::appearanceMenu(&holder));
    QVERIFY(!appearance.isNull());

    const auto names = [toggle](DesktopTheme::Mode m) {
        return toggle->text().contains(DesktopTheme::modeLabel(m));
    };

    // Auto → Light → Dark → Auto, all the way round. Auto has to be reachable
    // by clicking, or the toggle is something you can fall out of and only the
    // menu can get you back from.
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
    qApp->processEvents();
    QVERIFY(names(DesktopTheme::Mode::Auto));
    for (const DesktopTheme::Mode want : {DesktopTheme::Mode::Light, DesktopTheme::Mode::Dark,
                                          DesktopTheme::Mode::Auto}) {
        toggle->click();
        qApp->processEvents();
        QCOMPARE(DesktopTheme::mode(), want);
        QVERIFY2(names(want), qPrintable(QStringLiteral("after clicking to %1 the toggle says \"%2\"")
                                             .arg(DesktopTheme::modeLabel(want), toggle->text())));
    }

    // And the half that was actually broken. `SuiteTheme::Follower` stays quiet
    // about a write this process made — deliberately, so the two ends do not
    // chase each other — so a control listening only to the Follower would sit
    // on the bar naming a mode the window had already left. The menu got away
    // with it by re-reading on `aboutToShow`; a button on screen the whole time
    // cannot. Set the mode from the *menu*, and the button has to move.
    appearance->actions().at(1)->trigger(); // Light
    qApp->processEvents();
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Light);
    QVERIFY2(names(DesktopTheme::Mode::Light),
             qPrintable(QStringLiteral("menu set Light, toggle still says \"%1\"")
                            .arg(toggle->text())));
}

void TestTheme::theBarsToggleIsNeverCutShortWhenItsWordGrows()
{
    // JAN-1003 b: going Dark → Follow desktop left the toggle reading "…top".
    // The word grew, but the menu bar had sized its corner for "Dark" and
    // never asked again, so the new word was squeezed into the old width.
    // A bare menu bar with the same corner row the window builds — no
    // MainWindow, so the mode can be cycled cheaply.
    stage(QStringLiteral("scheme-dark.json"));
    QWidget window;
    auto *bar = new QMenuBar(&window);
    bar->addMenu(QStringLiteral("&File"));
    auto *corner = new QWidget(bar);
    auto *row = new QHBoxLayout(corner);
    row->setContentsMargins(0, 0, 0, 0);
    auto *toggle = qobject_cast<QToolButton *>(DesktopTheme::appearanceToggle(corner));
    QVERIFY(toggle);
    row->addWidget(toggle);
    bar->setCornerWidget(corner, Qt::TopRightCorner);
    window.resize(900, 200);
    bar->resize(900, bar->sizeHint().height());

    DesktopTheme::setMode(DesktopTheme::Mode::Light);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    for (const DesktopTheme::Mode m : {DesktopTheme::Mode::Dark, DesktopTheme::Mode::Auto,
                                       DesktopTheme::Mode::Light, DesktopTheme::Mode::Auto,
                                       DesktopTheme::Mode::Dark}) {
        DesktopTheme::setMode(m);
        QTRY_VERIFY2(toggle->width() >= toggle->sizeHint().width()
                         && corner->width() >= corner->sizeHint().width(),
                     qPrintable(QStringLiteral("in %1 the toggle \"%2\" is %3px wide and wants "
                                               "%4px (corner %5 of %6)")
                                    .arg(DesktopTheme::modeLabel(m), toggle->text())
                                    .arg(toggle->width())
                                    .arg(toggle->sizeHint().width())
                                    .arg(corner->width())
                                    .arg(corner->sizeHint().width())));
        // And still inside the bar, at its right-hand end.
        QVERIFY(corner->geometry().right() <= bar->width());
    }
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
}

void TestTheme::aWallpaperChangeRepaintsAnOpenWindow()
{
    // Acceptance criterion 2, and the one that needs the window to be *open*:
    // a scheme change has to reach a window that already exists, with no
    // restart. Two things make that hard and both are in the follower:
    //
    //  * matugen rewrites the scheme by writing a temp file and renaming it
    //    over the top, so the inode being watched is gone after the first
    //    change. A path watch alone follows exactly one wallpaper regeneration
    //    and then goes deaf — hence the directory watch and the re-watch on
    //    every wake, and hence this test changing the file *twice*.
    //  * `app.qss` is substituted from the tokens, so the sheet has to be
    //    re-resolved and set again; Qt keeps a stylesheet's resolved colours.
    stage(QStringLiteral("scheme-dark.json"));
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
    DesktopTheme::install();

    MainWindow window;
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    const QColor before = qApp->palette().color(QPalette::Window);
    QCOMPARE(before, QColor(0x0d, 0x0d, 0x0d));

    // JAN-456, and this is the case that claim belongs in rather than a unit
    // poke at the font table. The chrome size lives in Qt's *per-class* font
    // table, and setting a stylesheet rebuilds that table from the platform
    // theme — so every one of these regenerations is a chance to throw the
    // size away again. Jan's wallpaper moves the scheme on its own, which
    // makes it the worst shape of regression available: a window that starts
    // at the right size and shrinks its own text some minutes later with
    // nobody having touched it. Measured as ink off the grabbed window and not
    // read back out of the table, because a table holding the right number
    // while the pixels disagreed is precisely what the original bug was.
    const auto letteringHeight = [&window]() -> int {
        QMenuBar *bar = window.menuBar();
        const QImage shot = window.grab().toImage();
        const QColor fill = barPixel(&window, bar);
        if (!fill.isValid())
            return -1;
        const QPoint origin = bar->mapTo(&window, QPoint(0, 0));
        const int seam = Tokens::px(QStringLiteral("seam"), 2);
        for (QAction *item : bar->actions()) {
            const QRect r = bar->actionGeometry(item);
            if (r.isEmpty() || item->text().isEmpty())
                continue;
            const QRect band(origin.x() + r.left(), origin.y(), r.width(),
                             bar->height() - seam);
            if (!shot.rect().contains(band))
                continue;
            const QPair<int, int> ink = inkRows(shot, band, fill);
            if (ink.first < 0)
                continue;
            return ink.second - ink.first + 1;
        }
        return -1;
    };
    const int lettering = letteringHeight();
    QVERIFY2(lettering > 0, "no menu-bar label had any ink on it to measure");

    for (int pass = 0; pass < 2; ++pass) {
        // The regeneration, done the way matugen does it.
        const QString other = pass == 0 ? QStringLiteral("scheme-light.json")
                                        : QStringLiteral("scheme-dark.json");
        const QString tmp = m_live + QStringLiteral(".new");
        QFile::remove(tmp);
        QVERIFY(QFile::copy(fixture(other), tmp));
        // `std::rename` and not QFile::rename: the latter refuses to overwrite
        // an existing target, and overwriting is the whole point — matugen
        // replaces the scheme in place, so the inode the watcher holds is gone
        // while the path stays. Removing the target first would be a *different*
        // event sequence and an easier one, which would let a path-only watch
        // pass this test.
        QVERIFY2(std::rename(QFile::encodeName(tmp).constData(),
                             QFile::encodeName(m_live).constData()) == 0,
                 qPrintable(QStringLiteral("cannot replace %1").arg(m_live)));

        // The follower coalesces a burst of events behind a 120ms timer, so the
        // wait is for the palette to move rather than for a fixed delay.
        bool ok = false;
        const DesktopTheme::Resolved want = DesktopTheme::resolve(DesktopTheme::Mode::Auto);
        Q_UNUSED(ok);
        QTRY_VERIFY_WITH_TIMEOUT(
            qApp->palette().color(QPalette::Window) == want.palette.color(QPalette::Window),
            4000);

        // The palette moved; now the window. The token layer and the sheet have
        // to have followed, or the window is a correct palette behind a stale
        // stylesheet — which is what a wallpaper change looked like before this.
        QCOMPARE(Tokens::colour(QStringLiteral("surface-chrome")),
                 Flat::tone(want.palette, 0));
        QCOMPARE(Tokens::colour(QStringLiteral("pasteboard")),
                 Flat::deskColour(want.palette));
        QVERIFY(qApp->styleSheet().contains(
            Flat::tone(want.palette, 0).name(QColor::HexRgb)));

        // And paper is still paper, two wallpaper changes later.
        QCOMPARE(Tokens::colour(QStringLiteral("page")), QColor(Qt::white));

        // The chrome size, through the whole real path: the follower re-set the
        // sheet, which rebuilt the per-class table, and `restyle` has to have
        // put the size back.
        //
        // The ink is the load-bearing half of this and the table read below is
        // the cheap one, deliberately in that order. `QApplication::font(cls)`
        // answers with the default application font for a class that has no
        // entry, and this executable's process is one where `QMenuBar` has no
        // entry of its own to start with — so the table read can be satisfied
        // by the plain application font and prove nothing. The ink cannot.
        //
        // One pixel of tolerance on it and no more: the glyphs are antialiased
        // against a background that has just changed tone, so an edge row can
        // fall either side of `inkRows`' threshold. The fault being watched for
        // is a 15px face dropping back to 10.
        QCOMPARE(QApplication::font("QMenuBar").pixelSize(),
                 Tokens::px(QStringLiteral("type-base"), 14));
        const int now = letteringHeight();
        QVERIFY2(now > 0 && qAbs(now - lettering) <= 1,
                 qPrintable(QStringLiteral("the menu bar's lettering was %1px tall and is %2px "
                                           "after wallpaper change %3 — a scheme change has "
                                           "taken the chrome font back off the per-class table")
                                .arg(lettering)
                                .arg(now)
                                .arg(pass + 1)));
    }

    // Back where it started, which also proves the second change was followed
    // rather than the first one simply holding.
    QCOMPARE(qApp->palette().color(QPalette::Window), before);
}

// JAN-982, All-6. An icon is a set of pixmaps with the tones already in them,
// so one handed to a tab or a button before a switch used to keep the old
// theme's ink: Jan's "the tab bar changes on the next style". Every chrome
// icon already on the open window — Studio tabs and toolbar buttons — has to
// be in the new theme's tones after one switch, with nothing rebuilt.
void TestTheme::iconsAlreadyOnTheWindowFollowALightDarkSwitch()
{
    stage(QStringLiteral("scheme-dark.json"));
    DesktopTheme::setMode(DesktopTheme::Mode::Dark);
    DesktopTheme::install();

    MainWindow window;
    window.resize(1280, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    const int side = Tokens::px(QStringLiteral("icon"), 16);
    // The fully opaque pixels of an icon. They are its two tones, plus the odd
    // blend where an accent stroke's edge lies over a solid base shape.
    const auto opaque = [side](const QIcon &icon) {
        QSet<QRgb> out;
        const QImage img = icon.pixmap(QSize(side, side), QIcon::Normal, QIcon::Off)
                               .toImage()
                               .convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                if (qAlpha(img.pixel(x, y)) == 255)
                    out.insert(img.pixel(x, y) | 0xff000000u);
        return out;
    };
    const auto tones = [] {
        return QSet<QRgb>{Tokens::colour(QStringLiteral("icon-base")).rgb(),
                          Tokens::colour(QStringLiteral("icon-accent")).rgb()};
    };

    // Collected once, before the switch, and only the ones wearing this
    // theme's ink: a swatch or a page thumbnail is a picture, not a chrome icon.
    struct Seen
    {
        QString where;
        std::function<QIcon()> icon;
    };
    QList<Seen> seen;
    const QSet<QRgb> dark = tones();
    const auto keep = [&](const QString &where, std::function<QIcon()> get) {
        const QSet<QRgb> ink = opaque(get());
        if (ink.intersects(dark))
            seen.append({where, std::move(get)});
    };
    int tabs = 0;
    for (QTabBar *bar : window.findChildren<QTabBar *>()) {
        for (int i = 0; i < bar->count(); ++i) {
            if (bar->tabIcon(i).isNull())
                continue;
            ++tabs;
            QPointer<QTabBar> b(bar);
            keep(QStringLiteral("tab \"%1\"").arg(bar->tabText(i)),
                 [b, i] { return b ? b->tabIcon(i) : QIcon(); });
        }
    }
    int buttons = 0;
    for (QToolButton *button : window.findChildren<QToolButton *>()) {
        if (button->icon().isNull())
            continue;
        ++buttons;
        QPointer<QToolButton> b(button);
        keep(QStringLiteral("button \"%1\"").arg(button->toolTip().section(QLatin1Char('\n'), 0, 0)),
             [b] { return b ? b->icon() : QIcon(); });
    }
    QVERIFY2(tabs > 0, "no Studio tab carries an icon, so there is nothing to switch");
    QVERIFY2(buttons > 0, "no tool button carries an icon, so there is nothing to switch");
    QVERIFY2(seen.size() > tabs / 2,
             qPrintable(QStringLiteral("only %1 icons were in the dark tones to begin with")
                            .arg(seen.size())));

    DesktopTheme::setMode(DesktopTheme::Mode::Light);
    qApp->processEvents();
    const QSet<QRgb> light = tones();
    QVERIFY2(!light.intersects(dark), "the two themes share an icon tone; nothing to tell apart");

    QStringList stale;
    for (const Seen &s : seen) {
        const QSet<QRgb> ink = opaque(s.icon());
        if (ink.intersects(dark) || !ink.intersects(light))
            stale << s.where;
    }
    QVERIFY2(stale.isEmpty(),
             qPrintable(QStringLiteral("%1 of %2 icons kept the dark theme's ink after switching "
                                       "to Light: %3")
                            .arg(stale.size())
                            .arg(seen.size())
                            .arg(stale.mid(0, 8).join(QStringLiteral(", ")))));

    // And the pixels the window actually shows: a tab strip grabbed after the
    // switch holds the light base tone and none of the dark one.
    for (QTabBar *bar : window.findChildren<QTabBar *>()) {
        if (!bar->isVisible() || bar->count() == 0 || bar->tabIcon(0).isNull())
            continue;
        const QImage shot = bar->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        bool newInk = false;
        bool oldInk = false;
        const QRgb lightBase = Tokens::colour(QStringLiteral("icon-base")).rgb();
        for (int y = 0; y < shot.height(); ++y)
            for (int x = 0; x < shot.width(); ++x) {
                const QRgb px = shot.pixel(x, y) | 0xff000000u;
                newInk = newInk || px == lightBase;
                oldInk = oldInk || dark.contains(px);
            }
        QVERIFY2(newInk && !oldInk,
                 qPrintable(QStringLiteral("tab strip after the switch: light ink %1, dark ink %2")
                                .arg(newInk)
                                .arg(oldInk)));
        break;
    }
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
}

// JAN-1003 (b), Jan, 24 Dec: "the tabs get confused when light/dark is
// toggled". Measured on his session: Light, then the bar's toggle to Dark, left
// every list in the Studio near-black, the asset panel's actions and combos in
// the disabled ink, and the tool rail narrower — none of which a window opened
// in Dark has. So the check is the one he makes by eye: a window switched into a
// mode is compared, widget for widget, against one opened in it.
void TestTheme::aSwitchedWindowLooksLikeOneOpenedInThatMode_data()
{
    QTest::addColumn<int>("from");
    QTest::addColumn<int>("to");
    QTest::newRow("light to dark") << int(DesktopTheme::Mode::Light) << int(DesktopTheme::Mode::Dark);
    QTest::newRow("dark to light") << int(DesktopTheme::Mode::Dark) << int(DesktopTheme::Mode::Light);
}

void TestTheme::aSwitchedWindowLooksLikeOneOpenedInThatMode()
{
    QFETCH(int, from);
    QFETCH(int, to);
    stage(QStringLiteral("scheme-dark.json"));

    struct Look
    {
        QStringList lines;
        QHash<QString, QString> by;
    };
    // What a person sees of each widget that differs between the two: the
    // colours its stylesheet and palette paint with, and the size of the bars.
    const auto look = [](MainWindow &w) {
        Look out;
        QHash<QString, int> seen;
        const auto key = [&seen](QWidget *x) {
            QString k = QString::fromLatin1(x->metaObject()->className()) + QLatin1Char('/')
                        + x->objectName();
            for (QWidget *p = x->parentWidget(); p; p = p->parentWidget())
                if (!p->objectName().isEmpty()) {
                    k += QLatin1Char('@') + p->objectName();
                    break;
                }
            return k + QLatin1Char('#') + QString::number(seen[k]++);
        };
        for (QWidget *x : w.findChildren<QWidget *>()) {
            if (!x->isVisible())
                continue;
            const QPalette pal = x->palette();
            QString v = QStringLiteral("text %1 window %2 base %3 ph %4 mid %5 en %6")
                            .arg(pal.color(QPalette::Text).name(),
                                 pal.color(QPalette::WindowText).name(),
                                 pal.color(QPalette::Base).name(),
                                 pal.color(QPalette::PlaceholderText).name(),
                                 pal.color(QPalette::Mid).name())
                            .arg(x->isEnabled());
            if (qobject_cast<QToolBar *>(x) || qobject_cast<QTabBar *>(x)
                || qobject_cast<QDockWidget *>(x))
                v += QStringLiteral(" size %1x%2 min %3 max %4")
                         .arg(x->width()).arg(x->height())
                         .arg(x->minimumWidth()).arg(x->maximumWidth());
            if (auto *view = qobject_cast<QAbstractItemView *>(x)) {
                const QImage g = view->viewport()->grab().toImage();
                if (!g.isNull())
                    v += QStringLiteral(" field %1").arg(QColor(g.pixel(g.width() - 2, g.height() - 2)).name());
            }
            const QString k = key(x);
            out.by.insert(k, v);
        }
        return out;
    };
    const auto build = [](MainWindow &w) {
        w.resize(1440, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        for (int i = 0; i < 5; ++i)
            qApp->processEvents();
    };

    DesktopTheme::setMode(DesktopTheme::Mode(to));
    DesktopTheme::install();
    Look fresh;
    {
        MainWindow window;
        build(window);
        fresh = look(window);
    }

    DesktopTheme::setMode(DesktopTheme::Mode(from));
    MainWindow window;
    build(window);
    DesktopTheme::setMode(DesktopTheme::Mode(to));
    for (int i = 0; i < 5; ++i)
        qApp->processEvents();
    const Look switched = look(window);
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);

    QStringList wrong;
    for (auto it = fresh.by.constBegin(); it != fresh.by.constEnd(); ++it) {
        const auto there = switched.by.constFind(it.key());
        if (there != switched.by.cend() && *there != *it)
            wrong << QStringLiteral("%1\n    opened:   %2\n    switched: %3").arg(it.key(), *it, *there);
    }
    std::sort(wrong.begin(), wrong.end());
    QVERIFY2(wrong.isEmpty(),
             qPrintable(QStringLiteral("%1 widgets differ from a window opened in the mode:\n%2")
                            .arg(wrong.size())
                            .arg(wrong.mid(0, 40).join(QLatin1Char('\n')))));
}

namespace {

/** How many pixels of @a r in @a shot are not @a ground — a label's ink — and
 *  the box they fill. */
QPair<int, QRect> inkOf(const QImage &shot, const QRect &r, QRgb ground)
{
    int count = 0;
    QRect box;
    for (int y = r.top(); y <= r.bottom(); ++y) {
        for (int x = r.left(); x <= r.right(); ++x) {
            const QRgb px = shot.pixel(x, y);
            const int d = qAbs(qRed(px) - qRed(ground)) + qAbs(qGreen(px) - qGreen(ground))
                          + qAbs(qBlue(px) - qBlue(ground));
            if (d > 96) {
                ++count;
                box |= QRect(x, y, 1, 1);
            }
        }
    }
    return {count, box};
}

} // namespace

// JAN-1010, Jan: "a vertical row of tabs with each view a label on its tab
// (bold label is selected tab)... like a book with tabbed pages". The geometry
// is `tst_window`'s StudioGroupRow; this is the look, which is `app.qss`'s and
// so can only be measured where the stylesheet is loaded — in Light, in Dark,
// and in a window switched from one to the other (JAN-1003 b's case).
void TestTheme::theStudioTabsAreBookTabsInEitherMode_data()
{
    QTest::addColumn<int>("mode");
    QTest::addColumn<int>("then");
    QTest::newRow("light") << int(DesktopTheme::Mode::Light) << -1;
    QTest::newRow("dark") << int(DesktopTheme::Mode::Dark) << -1;
    QTest::newRow("dark, then light") << int(DesktopTheme::Mode::Dark)
                                      << int(DesktopTheme::Mode::Light);
    QTest::newRow("light, then dark") << int(DesktopTheme::Mode::Light)
                                      << int(DesktopTheme::Mode::Dark);
}

void TestTheme::theStudioTabsAreBookTabsInEitherMode()
{
    QFETCH(int, mode);
    QFETCH(int, then);
    stage(QStringLiteral("scheme-dark.json"));
    DesktopTheme::setMode(DesktopTheme::Mode(mode));
    DesktopTheme::install();
    const auto restore = qScopeGuard([] { DesktopTheme::setMode(DesktopTheme::Mode::Auto); });

    MainWindow window;
    window.resize(1440, 1400);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();
    if (then >= 0) {
        DesktopTheme::setMode(DesktopTheme::Mode(then));
        for (int i = 0; i < 5; ++i)
            qApp->processEvents();
    }

    const QList<StudioDock *> groups = window.studioDocks();
    QVERIFY(!groups.isEmpty());
    for (StudioDock *group : groups) {
        const QString where = group->groupName();
        StudioTabs *tabs = group->tabs();
        QVERIFY2(tabs && tabs->count() >= 2, qPrintable(where));
        QTabBar *bar = tabs->tabBar();
        const bool left = tabs->tabPosition() == QTabWidget::West;

        // The whole group as painted: the page and its column of tabs.
        const QImage shot = tabs->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QPoint at = bar->mapTo(tabs, QPoint(0, 0));
        const auto inShot = [&](const QRect &r) { return r.translated(at); };
        const QWidget *page = tabs->currentWidget();
        const QRect pageRect(page->mapTo(tabs, QPoint(0, 0)), page->size());
        const QRgb panel = Tokens::colour(QStringLiteral("surface-panel")).rgb() | 0xff000000u;

        // --- every tab whole, at Jan's 1440px-tall screen: no scroll arrows,
        // nothing clipped off the end of the column.
        for (int i = 0; i < bar->count(); ++i)
            QVERIFY2(bar->rect().contains(bar->tabRect(i)),
                     qPrintable(QStringLiteral("%1 tab \"%2\" ends at %3 of a %4px column")
                                    .arg(where, bar->tabText(i))
                                    .arg(bar->tabRect(i).bottom())
                                    .arg(bar->height())));

        const int open = bar->currentIndex();
        const int other = open == 0 ? 1 : 0;
        const QRect openRect = inShot(bar->tabRect(open));
        const QRect otherRect = inShot(bar->tabRect(other));
        const QString said = QStringLiteral("%1 \"%2\"").arg(where, bar->tabText(open));
        const auto name = [](QRgb c) { return QColor(c).name(); };

        // --- attached: the column starts where the page stops, and the open
        // tab's side against the page is the page's own colour — no line, no
        // gap — down its whole length.
        QCOMPARE(left ? openRect.right() + 1 : openRect.left(),
                 left ? pageRect.left() : pageRect.right() + 1);
        const int seam = left ? openRect.right() : openRect.left();
        for (int y = openRect.top() + 2; y <= openRect.bottom() - 2; ++y)
            QVERIFY2(shot.pixel(seam, y) == panel,
                     qPrintable(QStringLiteral("%1: its page side at y=%2 is %3, the page is %4")
                                    .arg(said)
                                    .arg(y)
                                    .arg(name(shot.pixel(seam, y)), name(panel))));
        // A closed tab has its line there: it is a page behind, not this one.
        const int closedSeam = left ? otherRect.right() : otherRect.left();
        QVERIFY2(shot.pixel(closedSeam, otherRect.center().y()) != panel,
                 qPrintable(QStringLiteral("%1: a closed tab is joined to the page too").arg(where)));
        // And the open tab is filled with the page, a closed one is not.
        const QPoint inside(left ? openRect.right() - 3 : openRect.left() + 3, openRect.top() + 3);
        QCOMPARE(name(shot.pixel(inside)), name(panel));
        const QPoint closedInside(left ? otherRect.right() - 3 : otherRect.left() + 3,
                                  otherRect.top() + 3);
        QVERIFY2(shot.pixel(closedInside) != panel,
                 qPrintable(QStringLiteral("%1: a closed tab is the page's colour").arg(where)));

        // --- the label runs along the tab, and the open one is bold: the same
        // label has more ink open than closed.
        // Inside the outline and clear of its rounded corners, so the line
        // round the tab is not counted as ink — only the label is.
        const int corner = Tokens::px(QStringLiteral("radius"), 6) + 2;
        // Across, the tab's outer margin is inside its rect as well as the line.
        const int across = Tokens::px(QStringLiteral("space-1"), 2) + 3;
        const QRect label = openRect.adjusted(across, corner, -across, -corner);
        const auto openInk = inkOf(shot, label, shot.pixel(inside));
        QVERIFY2(openInk.second.height() > 2 * openInk.second.width(),
                 qPrintable(QStringLiteral("%1: label ink %2x%3")
                                .arg(said)
                                .arg(openInk.second.width())
                                .arg(openInk.second.height())));
        bar->setCurrentIndex(other);
        qApp->processEvents();
        const QImage after = tabs->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const auto closedInk = inkOf(after, label, after.pixel(inside));
        bar->setCurrentIndex(open);
        qApp->processEvents();
        QVERIFY2(openInk.first > closedInk.first * 11 / 10,
                 qPrintable(QStringLiteral("%1: %2px of ink open, %3 closed — not bold")
                                .arg(said)
                                .arg(openInk.first)
                                .arg(closedInk.first)));
    }
}

// JAN-309, and the half of JAN-256 this build was left out of. Jan sets the
// colour scheme once and expects every "just a..." window to follow; the seven
// Python applications and GRAPHICartist keep one copy of the mode for the whole
// collection in `~/.local/share/justapps/theme.json`, and until this card
// PAGEdesigner wrote a file of its own name under its own data root — the same
// path on a plain session, and a different one on Jan's (JAN-78).
//
// Two directions, and the second is the one nothing could see: a scheme picked
// *here* has to reach them, and a scheme picked *there* has to reach a window
// of ours that is already open, with no restart. `ApplicationPaletteChange`
// cannot stand in for the second — a fixed Light or Dark chosen elsewhere is
// not the desktop changing.
void TestTheme::theSchemeIsSharedWithTheRestOfTheCollectionInBothDirections()
{
    stage(QStringLiteral("scheme-dark.json"));
    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
    DesktopTheme::install();

    MainWindow window;
    window.resize(1280, 820);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QMenuBar *bar = window.menuBar();
    QVERIFY(bar);
    qApp->processEvents();

    QMenu *view = window.findChild<QMenu *>(QStringLiteral("view"));
    QVERIFY2(view, "the window has no View menu");
    QMenu *appearance = view->findChild<QMenu *>(QStringLiteral("view.appearance"),
                                                 Qt::FindDirectChildrenOnly);
    QVERIFY2(appearance, "View has no Appearance submenu");
    // The three modes; the Glass switch after them is not one (JAN-1132).
    const QList<QAction *> acts = appearance->actions().mid(0, 3);
    QCOMPARE(acts.size(), 3);
    const auto ticked = [&acts] {
        for (QAction *a : acts) {
            if (a->isChecked())
                return a->text();
        }
        return QString();
    };

    // The bytes, not a round trip through our own reader: that reader would
    // accept a spelling theirs does not, and the failure would be silent —
    // their `theme_mode()` falls back to `auto`, so the collection would go
    // back to following the desktop the next time one of the seven opened.
    const auto sharedMode = [] {
        QFile f(SuiteTheme::path());
        if (!f.open(QIODevice::ReadOnly))
            return QStringLiteral("<absent>");
        return QJsonDocument::fromJson(f.readAll())
            .object()
            .value(QStringLiteral("mode"))
            .toString();
    };

    // --- outwards: the menu moves the whole collection ---------------------

    acts.at(1)->trigger(); // Light
    QCOMPARE(sharedMode(), QStringLiteral("light"));

    acts.at(0)->trigger(); // Follow desktop
    QCOMPARE(sharedMode(), QStringLiteral("auto"));
    // And our own `theme` preference is kept in step as the shadow a machine
    // with no suite installed reads — in *its* spelling, which says "system"
    // where the shared file says `auto`. Read back off the disk, because what
    // this is for is the next launch rather than this one.
    QCOMPARE(App::loadPreferences().theme, QStringLiteral("system"));
    acts.at(2)->trigger(); // Dark
    QCOMPARE(App::loadPreferences().theme, QStringLiteral("dark"));

    // --- inwards: GRAPHICartist moves this window --------------------------

    // From the baked light set, so that the check below cannot pass because the
    // scheme this ran on happened to be dark already.
    acts.at(1)->trigger(); // Light
    QCOMPARE(Tokens::theme(), Tokens::Theme::Light);
    // Waited for rather than read straight off, and *asserted* rather than
    // assumed: a stylesheet that has been set is not yet a window that has been
    // re-polished, and that difference is the whole of "it repainted". Reading
    // the baseline one `processEvents()` after the trigger is what let this case
    // compare dark against dark below and call it a pass.
    QTRY_VERIFY2(Flat::dl(barPixel(&window, bar), Flat::tone(qApp->palette(), Flat::barRung(qApp->palette()))) < 1.0,
                 qPrintable(QStringLiteral("the menu bar is %1, not the light scheme's %2: "
                                           "this case cannot prove anything from here")
                                .arg(barPixel(&window, bar).name(),
                                     Flat::tone(qApp->palette(), Flat::barRung(qApp->palette())).name())));
    const QColor wasPaintedIn = barPixel(&window, bar);
    QVERIFY(wasPaintedIn.isValid());

    QSignalSpy moved(DesktopTheme::shared(), &SuiteTheme::Follower::modeChanged);
    QVERIFY(moved.isValid());

    // Written the way they write it — `json.dump({'mode': mode})`, no schema
    // key and no indent — so this is their file and not a fixture of ours.
    const auto writeAsTheSuiteWould = [](const QByteArray &mode) {
        QFile f(SuiteTheme::path());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"mode\": \"" + mode + "\"}");
    };

    writeAsTheSuiteWould("dark");
    // `check()` rather than waiting on the QFileSystemWatcher: a watcher is not
    // synchronous, and a case that waited on one would be a case that sometimes
    // waits forever on a filesystem that does not report.
    DesktopTheme::shared()->check();
    QCOMPARE(moved.size(), 1);
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);
    QCOMPARE(Tokens::theme(), Tokens::Theme::Dark);
    // The tick moved without the menu having been opened: a tick that is only
    // correct once somebody looks at it is a window disagreeing with itself.
    QCOMPARE(ticked(), QStringLiteral("Dark"));
    // And so did the shadow, so the next launch of this application alone
    // remembers what was picked in the other one.
    QCOMPARE(App::loadPreferences().theme, QStringLiteral("dark"));

    // The window, and not only the numbers — a tick saying Dark over a window
    // still painted light is the failure this case is here to catch, and the one
    // it did catch: the menu bar was re-stated once when the window built its
    // menus and never again, so it sat in the scheme it was born in while every
    // other surface followed. See `DesktopTheme.cpp`'s `restyle`.
    QTRY_VERIFY2(Flat::dl(barPixel(&window, bar), Flat::tone(qApp->palette(), Flat::barRung(qApp->palette()))) < 1.0,
                 qPrintable(QStringLiteral("the menu bar is %1, not %2: it did not repaint "
                                           "for a scheme set in another application")
                                .arg(barPixel(&window, bar).name(),
                                     Flat::tone(qApp->palette(), Flat::barRung(qApp->palette())).name())));
    const QColor now = barPixel(&window, bar);
    QVERIFY2(Flat::dl(now, wasPaintedIn) > Flat::ToneMinDL,
             "the window was already in this scheme, so the check above proved nothing");

    // A write of the mode that is already in force is not a change, and must
    // not be reported as one.
    writeAsTheSuiteWould("dark");
    DesktopTheme::shared()->check();
    QCOMPARE(moved.size(), 1);

    // Nothing the collection understands is "no opinion", not a scheme: a
    // half-written file must not drag an open window to light.
    QFile bad(SuiteTheme::path());
    QVERIFY(bad.open(QIODevice::WriteOnly));
    bad.write(QByteArrayLiteral("{not json"));
    bad.close();
    DesktopTheme::shared()->check();
    QCOMPARE(moved.size(), 1);
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);
    QCOMPARE(Tokens::theme(), Tokens::Theme::Dark);

    // And a scheme picked *here* does not then come back through the watcher as
    // somebody else's — the echo this would otherwise have.
    acts.at(1)->trigger(); // Light
    DesktopTheme::shared()->check();
    QCOMPARE(moved.size(), 1);
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Light);

    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
}

void TestTheme::anOlderPreferenceDoesNotDragTheCollection()
{
    // The `theme` preference is the shared file's shadow, which means it can be
    // older than the file: the collection moved while this application was
    // closed, or §14.26's Appearance combo was wired to nothing, which it was
    // until JAN-309. Dark picked elsewhere, "light" left behind here.
    stage(QStringLiteral("scheme-light.json"));
    DesktopTheme::install();

    QFile shared(SuiteTheme::path());
    QVERIFY(shared.open(QIODevice::WriteOnly));
    shared.write(QByteArrayLiteral("{\"mode\": \"dark\"}"));
    shared.close();
    DesktopTheme::shared()->check();
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);

    App::Preferences stale = App::preferences();
    stale.theme = QStringLiteral("light");
    App::setPreferences(stale);

    // Building a window reads the preferences. A window opening is not somebody
    // choosing a scheme, so the file the other seven read has to come out of it
    // untouched — writing the shadow back on launch would have moved the whole
    // collection to light, and nothing in this application would have said so.
    MainWindow window;
    window.resize(640, 480);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    qApp->processEvents();

    QFile back(SuiteTheme::path());
    QVERIFY(back.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(back.readAll())
                 .object()
                 .value(QStringLiteral("mode"))
                 .toString(),
             QStringLiteral("dark"));
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);
    QCOMPARE(Tokens::theme(), Tokens::Theme::Dark);

    DesktopTheme::setMode(DesktopTheme::Mode::Auto);
}

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"

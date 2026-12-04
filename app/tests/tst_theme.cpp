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

#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Flat.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QSignalSpy>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>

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

} // namespace

class TestTheme : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    // --- the theme guard: is this Jan's scheme, or a colour we invented?
    void schemeIsRead();
    void schemeIsReadWithoutAHash();
    void aBrokenSchemeIsNotAFault_data();
    void aBrokenSchemeIsNotAFault();
    void windowComesFromSurfaceContainer();
    void polarityIsMeasuredNotNamed();
    void anOverrideMirrorsRatherThanInvents();
    void aMirroredColourStillCompares();
    void theWorkKeepsTheSpecsColours();
    void anOverrideCannotInventAToken();
    void theModeIsRememberedAcrossLaunches();

    // --- the flat guard: tone steps, and nothing but tone steps
    void theLadderSeparates_data();
    void theLadderSeparates();
    void theDeskIsMeasuredAgainstThePage_data();
    void theDeskIsMeasuredAgainstThePage();
    void chromeHasNoGradient_data();
    void chromeHasNoGradient();
    void aPillIsAsRoundAsItsBoxGoes();
    void listsAreOneColourTheirWholeLength();

    // --- the real window, under Jan's own style
    void theStyleIsDarklyInThisTest();
    void theMenuBarFollowsTheScheme_data();
    void theMenuBarFollowsTheScheme();
    void appearanceOffersThreeModes();
    void aWallpaperChangeRepaintsAnOpenWindow();

private:
    /** A scheme fixture copied into a writable path, so
     *  `aWallpaperChangeRepaintsAnOpenWindow` can rewrite it the way matugen
     *  does — temp file, renamed over the top — without touching the
     *  repository. */
    void stage(const QString &fixtureName);

    QTemporaryDir m_dir;
    QString m_live;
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
    QVERIFY(m_dir.isValid());

    // The theme override is remembered in a shared file, and this test writes
    // it. Point the whole XDG tree at a temporary directory first, or the run
    // sets Jan's own suite-wide Appearance choice as a side effect.
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_STATE_HOME", m_dir.filePath(QStringLiteral("state")).toUtf8());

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

void TestTheme::anOverrideMirrorsRatherThanInvents()
{
    // Jan asking for a light app on his dark desktop: mirroring lightness
    // mirrors luminance, so a contrast pair the scheme designed stays a
    // contrast pair instead of being replaced by a colour we made up.
    const QColor primary(0xc2, 0xc1, 0xff);
    const QColor onPrimary(0x2a, 0x2a, 0x60);
    const QColor m1 = DesktopTheme::mirror(primary);
    const QColor m2 = DesktopTheme::mirror(onPrimary);

    // Hue and saturation untouched; only the lightness turns over.
    QCOMPARE(m1.hslHue(), primary.hslHue());
    QCOMPARE(m1.hslSaturation(), primary.hslSaturation());
    QCOMPARE(m1.lightness(), 255 - primary.lightness());

    // And the pair is still a pair: it was light-on-dark, it is now
    // dark-on-light, and the separation survived.
    QVERIFY(Flat::lstar(primary) > Flat::lstar(onPrimary));
    QVERIFY(Flat::lstar(m1) < Flat::lstar(m2));
    QVERIFY(Flat::dl(m1, m2) > 20.0);

    // Mirroring twice is the identity, give or take the rounding in HSL.
    QVERIFY(Flat::dl(DesktopTheme::mirror(m1), primary) < 1.0);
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
          QStringLiteral("surface-field"), QStringLiteral("surface-raised"),
          QStringLiteral("surface-sunken"), QStringLiteral("surface-hover"),
          QStringLiteral("surface-active"), QStringLiteral("text"),
          QStringLiteral("text-muted"), QStringLiteral("text-faint"),
          QStringLiteral("border"), QStringLiteral("border-subtle"),
          QStringLiteral("border-strong"), QStringLiteral("accent"),
          QStringLiteral("pasteboard")})
        QVERIFY2(over.contains(chrome),
                 qPrintable(QStringLiteral("--%1 is chrome and must follow the scheme")
                                .arg(chrome)));

    // Paper itself is unchanged under the override — read through `Tokens`,
    // which is what every call site actually asks.
    Tokens::setOverrides(over);
    QCOMPARE(Tokens::colour(QStringLiteral("page")), QColor(Qt::white));
    QCOMPARE(Tokens::colour(QStringLiteral("surface-chrome")), QColor(0x0d, 0x0d, 0x0d));
    Tokens::clearOverrides();
    QVERIFY(Tokens::overrides().isEmpty());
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
    // list. `initTestCase` has pointed XDG_DATA_HOME at a temporary directory,
    // so this is not his real choice being rewritten.
    DesktopTheme::setMode(DesktopTheme::Mode::Dark);
    QCOMPARE(DesktopTheme::mode(), DesktopTheme::Mode::Dark);

    const QString path = QDir(qEnvironmentVariable("XDG_DATA_HOME"))
                             .filePath(QStringLiteral("justapps/theme.json"));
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

// ------------------------------------------------------------ the flat guard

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
    const double vsPage = Flat::dl(desk, Flat::paper());
    const double vsWindow = Flat::dl(desk, pal.color(QPalette::Window));

    QVERIFY2(vsPage >= Flat::DeskMinDL,
             qPrintable(QStringLiteral("the desk is dL* %1 off the page — the page "
                                       "edge needs %2")
                            .arg(vsPage, 0, 'f', 2)
                            .arg(Flat::DeskMinDL)));
    QVERIFY2(vsWindow >= Flat::ToneMinDL,
             qPrintable(QStringLiteral("the desk is dL* %1 off the window it sits in")
                            .arg(vsWindow, 0, 'f', 2)));

    // On Jan's own scheme the answer is a specific colour, and it is the one the
    // screenshot he pointed at has: the desk rung on black under a #0d0d0d
    // window. Asserted exactly, because "it separates" was also true of the
    // version that was wrong.
    if (fixtureName.contains(QStringLiteral("dark"))) {
        QCOMPARE(desk, QColor(0x00, 0x00, 0x00));
        QCOMPARE(pal.color(QPalette::Window), QColor(0x0d, 0x0d, 0x0d));
    } else {
        // The light arm steps the other way — toward the text, away from the
        // paper — which is the half of JAN-217 that is a direction and not a
        // distance.
        QVERIFY(Flat::lstar(desk) < Flat::lstar(pal.color(QPalette::Window)));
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

    const QColor want = Flat::tone(r.palette, 0);
    const QColor got = barPixel(&window, bar);
    QVERIFY(got.isValid());

    // The number *and* the pixel. Handing the bar the application palette back
    // fixes the first and not the second: `darkly` does not read the palette
    // for this bar's background, so the fill has to be stated in a sheet.
    QVERIFY2(Flat::dl(got, want) < 1.0,
             qPrintable(QStringLiteral("the menu bar paints %1, the scheme's rung is %2")
                            .arg(got.name(), want.name())));
    QVERIFY2(Flat::dl(got, darklyBar) > Flat::ToneMinDL,
             qPrintable(QStringLiteral("the menu bar is still wearing darkly's %1")
                            .arg(darklyBar.name())));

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

    const QList<QAction *> acts = appearance->actions();
    QCOMPARE(acts.size(), 3);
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
    }

    // Back where it started, which also proves the second change was followed
    // rather than the first one simply holding.
    QCOMPARE(qApp->palette().color(QPalette::Window), before);
}

QTEST_MAIN(TestTheme)
#include "tst_theme.moc"

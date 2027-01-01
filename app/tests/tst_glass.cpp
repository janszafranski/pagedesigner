// Glass, Stage 2 of JAN-1123 (JAN-1129): the see-through main window, and the
// rules for when it is allowed to be see-through at all.
//
// What a test can hold down, and what it cannot. The suite runs offscreen, and
// offscreen has no desktop behind the window, so no case here can show glass
// being frosted — that is shown with photographs of the real window on Jan's
// desktop, attached to JAN-1129. What *can* be held down is every decision the
// app makes on the way: the setting and its default, the override, that an
// offscreen or photographing run is never see-through, that the glass layer of
// the stylesheet reaches nothing that floats over the page, how the desktop's
// answers are read, that a fake desktop is asked and listened to, and that the
// desk replaces what is under it rather than blending over it.

#include "TestEnvironment.h"

#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Glass.h"
#include "app/Options.h"
#include "asset/Templates.h"
#include "ui/AppDialogs.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/Ruler.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QToolTip>
#include <QAbstractItemView>
#include <QDialog>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QDockWidget>
#include <QAbstractSpinBox>
#include <QLineEdit>
#include <QLinearGradient>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPainter>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QtMath>

#include <memory>

namespace {

/** Sets an environment variable for one scope and puts back what was there. */
class EnvGuard
{
public:
    EnvGuard(const char *name, const QByteArray &value)
        : m_name(name), m_had(qEnvironmentVariableIsSet(name)), m_was(qgetenv(name))
    {
        if (value.isNull())
            qunsetenv(name);
        else
            qputenv(name, value);
    }
    ~EnvGuard()
    {
        if (m_had)
            qputenv(m_name, m_was);
        else
            qunsetenv(m_name);
    }

private:
    const char *m_name;
    bool m_had;
    QByteArray m_was;
};

/** A stand-in for Hyprland: its request socket and its event socket, in a
 *  directory laid out as `$XDG_RUNTIME_DIR/hypr/<signature>/`. Answers the four
 *  questions FrostWatch asks from the fields below. */
class FakeDesktop : public QObject
{
public:
    explicit FakeDesktop(const QString &runtime)
    {
        const QString dir = runtime + QStringLiteral("/hypr/test-signature");
        QDir().mkpath(dir);
        m_requests.listen(dir + QStringLiteral("/.socket.sock"));
        m_events.listen(dir + QStringLiteral("/.socket2.sock"));
        connect(&m_requests, &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket *s = m_requests.nextPendingConnection()) {
                connect(s, &QLocalSocket::readyRead, s, [this, s] {
                    const QByteArray request = s->readAll();
                    asked.append(request);
                    if (silent)
                        return;
                    s->write(answer(request));
                    s->flush();
                    s->disconnectFromServer();
                });
                connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        connect(&m_events, &QLocalServer::newConnection, this, [this] {
            while (QLocalSocket *s = m_events.nextPendingConnection())
                m_listeners.append(s);
        });
    }

    bool listening() const { return m_requests.isListening() && m_events.isListening(); }

    /** Says the desktop has re-read its settings, the way Hyprland does. */
    void reload()
    {
        for (QLocalSocket *s : std::as_const(m_listeners)) {
            s->write("configreloaded>>\n");
            s->flush();
        }
    }
    int listeners() const { return int(m_listeners.size()); }

    QString title;
    bool listed = true;
    bool blur = true;
    bool noBlur = false;
    bool opaque = false;
    bool silent = false;
    /** How the frost is finished: Jan's desktop's own values (JAN-1131). */
    double contrast = 0.89, brightness = 1.0, vibrancy = 0.5;
    bool finishes = true;
    /** Whether pop-ups are frosted too, and how solid their pixels must be
     *  (JAN-1152). Jan's desktop today: off, and 0.6. */
    bool popups = false;
    double popupFloor = 0.6;
    QList<QByteArray> asked;

private:
    QByteArray answer(const QByteArray &request) const
    {
        if (request == "j/clients") {
            if (!listed)
                return "[]";
            return QStringLiteral(
                       R"([{"address":"0xother","pid":1,"title":"x","size":[10,10]},)"
                       R"({"address":"0xbeef","pid":%1,"title":"%2","size":[800,600]}])")
                .arg(QCoreApplication::applicationPid())
                .arg(title)
                .toUtf8();
        }
        if (request == "j/getoption decoration:blur:enabled")
            return QByteArrayLiteral(R"({"option": "decoration:blur:enabled", "bool": )")
                   + (blur ? "true" : "false") + ", \"set\": true }";
        if (request == "j/getprop address:0xbeef no_blur")
            return QByteArrayLiteral(R"({"no_blur": )") + (noBlur ? "true" : "false") + "}";
        if (request == "j/getprop address:0xbeef opaque")
            return QByteArrayLiteral(R"({"opaque": )") + (opaque ? "true" : "false") + "}";
        if (request == "j/getoption decoration:blur:popups")
            return QByteArrayLiteral(R"({"option": "decoration:blur:popups", "bool": )")
                   + (popups ? "true" : "false") + ", \"set\": true }";
        if (request == "j/getoption decoration:blur:popups_ignorealpha")
            return QStringLiteral(R"({"option": "decoration:blur:popups_ignorealpha", "float": %1, "set": true})")
                .arg(popupFloor, 0, 'f', 6)
                .toUtf8();
        const QByteArray finish = "j/getoption decoration:blur:";
        if (finishes && request.startsWith(finish)) {
            const QByteArray name = request.mid(finish.size());
            const double v = name == "contrast"     ? contrast
                             : name == "brightness" ? brightness
                             : name == "vibrancy"   ? vibrancy
                                                    : -1;
            if (v >= 0)
                return QStringLiteral(R"({"option": "decoration:blur:%1", "float": %2, "set": true})")
                    .arg(QString::fromLatin1(name))
                    .arg(v, 0, 'f', 6)
                    .toUtf8();
        }
        return "window not found";
    }

    QLocalServer m_requests;
    QLocalServer m_events;
    QList<QLocalSocket *> m_listeners;
};

} // namespace

class TestGlass : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    // --- the setting
    void glassIsOffByDefault();
    void theSettingIsStoredAndReadBack();
    void theEnvironmentForcesGlassWithoutTouchingTheSetting();

    // --- where glass may not be used at all
    void anOffscreenWindowIsNeverSeeThrough();
    void aPhotographingRunIsNeverSeeThrough();
    void onlyAWindowMadeSeeThroughPaintsGlass();

    // --- the glass layer of the stylesheet
    void withGlassOffTheSheetIsAppQssAlone();
    void theGlassLayerResolvesEveryToken();
    void theGlassLayerReachesNothingThatFloats();

    // --- the desk replaces, it does not blend
    void theDeskIsSolidWithGlassOff();
    void theDeskReplacesWhatIsUnderItWithGlassOn();

    // --- the glass window itself (JAN-1130), built against a fake desktop
    void aGlassWindowIsOneSheet();
    void thereIsNoLineUnderTheIconBar_data();
    void thereIsNoLineUnderTheIconBar();
    void solidModeHasNoLineUnderTheIconBarEither();
    void thePageStaysSolidPaperOnGlass();
    void glassOffPaintsTheWindowAsBefore();

    // --- the pop-ups, and the first frame (JAN-1152)
    void thePopupsLayerResolvesEveryToken();
    void popupsAreMadeSeeThroughBeforeTheyExist();
    void popupsStaySolidWhereTheDesktopDoesNotFrostThem();
    void popupsWearGlassWhereTheDesktopFrostsThem_data();
    void popupsWearGlassWhereTheDesktopFrostsThem();
    void theWindowWearsGlassFromItsFirstFrame();
    void aWindowThatIsNoLongerFrostedGoesSolid();

    // --- text stays readable on any wallpaper (JAN-1131)
    void theWallpaperIsReadFromTheShellsSettings();
    void theDesktopsFinishIsRead();
    void contrastIsMeasuredTheWcagWay();
    void withoutAWallpaperTheWorstIsAssumed_data();
    void withoutAWallpaperTheWorstIsAssumed();
    void textReadsOnGlassOverEveryWallpaper_data();
    void textReadsOnGlassOverEveryWallpaper();
    void jansChosenLookStandsOnADarkMutedWallpaper();
    void secondaryTextOnGlassIsTheMainTextColour_data();
    void secondaryTextOnGlassIsTheMainTextColour();
    void theWindowReadsOverEveryWallpaper_data();
    void theWindowReadsOverEveryWallpaper();
    void aNewWallpaperIsMeasuredAgain();

    // --- the Glass switch (JAN-1132)
    void theSwitchIsGreyedOutWhereThereIsNoDesktop();
    void theSwitchIsGreyedOutWhereTheDesktopDoesNotFrost();
    void theSwitchTurnsGlassOffAndOnAndIsRemembered();
    void aSolidWindowSaysGlassStartsAtTheNextStart();
    void theOptionsPageCarriesTheSwitch();

    // --- asking the desktop
    void theDesktopsAnswersAreRead_data();
    void theDesktopsAnswersAreRead();
    void theWindowIsFoundInTheDesktopsList();
    void notHyprlandIsSolid();
    void windowsAnswersAreJudged_data();
    void windowsAnswersAreJudged();
    void onWindowsGlassFallsBackToSolidWithoutFrost();
    void aRealWindowsDesktopIsAsked();
    void aFakeDesktopThatFrostsIsBelieved();
    void aDesktopThatStopsFrostingIsNoticed();
    void aDesktopThatDoesNotFrostThisWindowIsSolid();
    void aWindowTheDesktopDoesNotListIsSolid();
    void aDesktopThatDoesNotAnswerIsSolid();

private:
    QTemporaryDir m_dir;
};

void TestGlass::initTestCase()
{
    QVERIFY(m_dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator-test"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner-glass-test"));
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
}

void TestGlass::init()
{
    qunsetenv("PAGEDESIGNER_GLASS");
    App::setPreferences(App::Preferences());
    App::Glass::setPhotographing(false);
}

void TestGlass::cleanup()
{
    App::Glass::assumeDesktopForTests(false);
    App::Glass::setPainting(false);
    App::Glass::setPhotographing(false);
    Tokens::setGlass(false);
    Tokens::setGlassPopups(false);
    App::Glass::setPopupsPainting(false);
    App::Glass::setPopupFloor(1);
    QSettings().remove(QStringLiteral("glass")); // the last answer a window kept
    App::Glass::setBackdrop(App::Glass::backdrop({}, {}));
    qunsetenv("PAGEDESIGNER_GLASS");
    App::setPreferences(App::Preferences());
    // A glass window restyles the application; put the solid sheet back for
    // the next case.
    DesktopTheme::restyle();
}

// ------------------------------------------------------------------ setting

void TestGlass::glassIsOffByDefault()
{
    // "Glass stays off by default in the code" (JAN-1123's rule for every
    // stage). Off in a fresh Preferences, off when nothing is stored, and so
    // not wanted.
    QVERIFY(!App::Preferences().glass);
    QSettings(App::preferencesPath(), QSettings::IniFormat).remove(QStringLiteral("glass"));
    QVERIFY(!App::loadPreferences().glass);
    QVERIFY(!App::Glass::wanted());
    QCOMPARE(App::Glass::whyNotSeeThrough(), QStringLiteral("glass is off"));
}

void TestGlass::theSettingIsStoredAndReadBack()
{
    App::Preferences p;
    p.glass = true;
    App::savePreferences(p);
    QVERIFY(App::loadPreferences().glass);
    QVERIFY(QSettings(App::preferencesPath(), QSettings::IniFormat)
                .value(QStringLiteral("glass"))
                .toBool());
    App::setPreferences(p);
    QVERIFY(App::Glass::wanted());

    // And off again is the default, so it is not written at all.
    p.glass = false;
    App::savePreferences(p);
    QVERIFY(!App::loadPreferences().glass);
    QVERIFY(!QSettings(App::preferencesPath(), QSettings::IniFormat)
                 .contains(QStringLiteral("glass")));
}

void TestGlass::theEnvironmentForcesGlassWithoutTouchingTheSetting()
{
    // For testing on Jan's desktop without touching Jan's settings.
    App::savePreferences(App::Preferences());
    {
        const EnvGuard on("PAGEDESIGNER_GLASS", "1");
        QVERIFY(App::Glass::wanted());
        QVERIFY(!App::preferences().glass);
    }
    QVERIFY(!QSettings(App::preferencesPath(), QSettings::IniFormat)
                 .contains(QStringLiteral("glass")));

    App::Preferences p;
    p.glass = true;
    App::setPreferences(p);
    {
        const EnvGuard off("PAGEDESIGNER_GLASS", "0");
        QVERIFY(!App::Glass::wanted());
    }
    QVERIFY(App::Glass::wanted());
}

// ---------------------------------------------------- never see-through here

void TestGlass::anOffscreenWindowIsNeverSeeThrough()
{
    // The tests, tools/guidegen, tools/bookgen and tools/howto-shots.sh all run
    // offscreen: no desktop behind the window, so nothing to frost it.
    QCOMPARE(QGuiApplication::platformName(), QStringLiteral("offscreen"));
    const EnvGuard on("PAGEDESIGNER_GLASS", "1");
    QVERIFY(App::Glass::wanted());
    QVERIFY(!App::Glass::windowMaySeeThrough());
    QVERIFY2(App::Glass::whyNotSeeThrough().contains(QStringLiteral("offscreen")),
             qPrintable(App::Glass::whyNotSeeThrough()));

    MainWindow w;
    QVERIFY(!w.testAttribute(Qt::WA_TranslucentBackground));
    QVERIFY(!w.glassActive());
    QVERIFY(!Tokens::glass());
    // So its pictures are solid whatever the setting says.
    const QImage shot = w.screenshot(QStringLiteral("window"));
    QVERIFY(!shot.isNull());
    QVERIFY(!shot.hasAlphaChannel() || shot.convertToFormat(QImage::Format_ARGB32).pixelColor(
                                           shot.width() / 2, shot.height() / 2).alpha() == 255);
}

void TestGlass::aPhotographingRunIsNeverSeeThrough()
{
    // `--screenshot` and `--howto-shots`, even on a real desktop.
    const EnvGuard on("PAGEDESIGNER_GLASS", "1");
    App::Glass::setPhotographing(true);
    QCOMPARE(App::Glass::whyNotSeeThrough(), QStringLiteral("the window is being photographed"));
    QVERIFY(!App::Glass::windowMaySeeThrough());
}

void TestGlass::onlyAWindowMadeSeeThroughPaintsGlass()
{
    // A dialog, a print preview, a bare canvas: never glass, even while the
    // main window is wearing it.
    App::Glass::setPainting(true);
    QWidget solid;
    QWidget inSolid(&solid);
    QVERIFY(!App::Glass::paints(&solid));
    QVERIFY(!App::Glass::paints(&inSolid));
    QVERIFY(!App::Glass::paints(nullptr));

    QWidget seeThrough;
    seeThrough.setAttribute(Qt::WA_TranslucentBackground);
    QWidget inSeeThrough(&seeThrough);
    QVERIFY(App::Glass::paints(&inSeeThrough));
    App::Glass::setPainting(false);
    QVERIFY(!App::Glass::paints(&inSeeThrough));
}

// ------------------------------------------------------------- the stylesheet

void TestGlass::withGlassOffTheSheetIsAppQssAlone()
{
    // "Glass off: the app looks the same as today" — the sheet is not merely
    // similar, it is app.qss and nothing else.
    QString error;
    Tokens::setGlass(false);
    const QString off = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const QString layer = Tokens::glassSheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!layer.trimmed().isEmpty());
    QVERIFY(!off.contains(layer.trimmed()));
    QVERIFY(!off.contains(QStringLiteral("QMainWindow#MainWindow")));

    Tokens::setGlass(true);
    const QString on = Tokens::stylesheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(on.startsWith(off));
    QVERIFY(on.contains(layer.trimmed()));
}

void TestGlass::theGlassLayerResolvesEveryToken()
{
    QString error;
    const QString layer = Tokens::glassSheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY2(!layer.contains(QLatin1Char('@')), qPrintable(layer));
    // Every `@glass-…` is §3.11's own colour with its solidity as alpha: the
    // panel's card, for one.
    const QColor card = Tokens::glassColour(QStringLiteral("glass-panel"));
    QVERIFY(card.isValid() && card.alpha() < 255);
    QVERIFY2(layer.contains(QStringLiteral("rgba(%1, %2, %3, %4)")
                                .arg(card.red())
                                .arg(card.green())
                                .arg(card.blue())
                                .arg(card.alpha())),
             qPrintable(layer));
}

void TestGlass::theGlassLayerReachesNothingThatFloats()
{
    // Anything that floats over the page stays solid: menus, pop-ups, flyouts,
    // dialogs, the torn-off Studio panels and the Startup Assistant. The app's
    // sheet is application-wide, so the way the glass layer keeps off them is
    // that every one of its selectors starts at the main window and goes down
    // through the docked regions. The Stage 0 trial changed the surface tokens
    // themselves, and the Startup Assistant went see-through over the page.
    QString error;
    QString layer = Tokens::glassSheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    layer.remove(QRegularExpression(QStringLiteral("\\{[^}]*\\}")));
    const QStringList selectors = layer.split(QLatin1Char(','), Qt::SkipEmptyParts);
    QVERIFY(!selectors.isEmpty());
    static const QStringList floating = {
        QStringLiteral("QDialog"),       QStringLiteral("QMenu"),
        QStringLiteral("QToolTip"),      QStringLiteral("ToolFlyout"),
        QStringLiteral("floatingPanel"), QStringLiteral("floatTitle"),
        QStringLiteral("StartupAssistant"),
    };
    for (QString selector : selectors) {
        selector = selector.simplified();
        if (selector.isEmpty())
            continue;
        QVERIFY2(selector.startsWith(QStringLiteral("QMainWindow#MainWindow")),
                 qPrintable(selector + " is not anchored in the main window"));
        for (const QString &f : floating)
            QVERIFY2(!selector.contains(f), qPrintable(selector + " reaches " + f));
    }
    // A combo box on a panel is a field and wears glass, and its drop-down
    // list — a pop-up, reached through the combo — is put back to solid by a
    // later rule of the same weight.
    const QString raised = Tokens::colour(QStringLiteral("surface-raised")).name(QColor::HexRgb);
    const QString full = Tokens::glassSheet(&error);
    const qsizetype field = full.indexOf(QStringLiteral("QMainWindow#MainWindow > QDockWidget QAbstractItemView"));
    const QRegularExpressionMatch popup =
        QRegularExpression(QStringLiteral("QMainWindow#MainWindow QComboBox QAbstractItemView\\s*\\{[^}]*background:\\s*")
                           + QRegularExpression::escape(raised))
            .match(full);
    QVERIFY2(field >= 0 && popup.hasMatch() && popup.capturedStart() > field,
             "a combo's drop-down list on a glass panel is not put back to solid");

    // And the floating panel's own rule in app.qss is solid, so the Startup
    // Assistant and a torn-off group sit on a solid surface.
    Tokens::setGlass(true);
    const QString sheet = Tokens::stylesheet(&error);
    const QString panel = Tokens::colour(QStringLiteral("surface-panel")).name(QColor::HexRgb);
    QVERIFY(QRegularExpression(QStringLiteral("#floatingPanel\\s*\\{[^}]*background:\\s*")
                               + QRegularExpression::escape(panel))
                .match(sheet)
                .hasMatch());
}

// ------------------------------------------------------------------- the desk

namespace {

/** The desk's middle pixel, painted over a pure red ground the way Qt paints a
 *  widget into its window: whatever was there first, then the widget. */
QColor deskOverRed(QWidget *viewport)
{
    QImage image(viewport->size(), QImage::Format_ARGB32);
    image.fill(Qt::red);
    viewport->render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
    return image.pixelColor(image.width() / 2, image.height() / 2);
}

} // namespace

void TestGlass::theDeskIsSolidWithGlassOff()
{
    QWidget seeThrough;
    seeThrough.setAttribute(Qt::WA_TranslucentBackground);
    CanvasView canvas(&seeThrough);
    canvas.resize(400, 300);
    const QColor desk = deskOverRed(canvas.viewport());
    QCOMPARE(desk.alpha(), 255);
    QCOMPARE(desk.rgb(), Tokens::colour(QStringLiteral("pasteboard")).rgb());
}

void TestGlass::theDeskReplacesWhatIsUnderItWithGlassOn()
{
    // Not blended over the red: replaced by the desk at its solidity. A blend
    // would leave red in it, and over a scroll the strip Qt exposes would build
    // up layer on layer — the smear the Stage 0 trial had to fix (JAN-1124).
    QWidget seeThrough;
    seeThrough.setAttribute(Qt::WA_TranslucentBackground);
    CanvasView canvas(&seeThrough);
    canvas.resize(400, 300);
    App::Glass::setPainting(true);
    const QColor first = deskOverRed(canvas.viewport());
    const QColor want = Tokens::glassColour(QStringLiteral("glass-desk"));
    QVERIFY(want.isValid() && want.alpha() < 255);
    QVERIFY(qAbs(first.alpha() - want.alpha()) <= 1);
    QVERIFY2(qAbs(first.red() - want.red()) <= 2 && qAbs(first.green() - want.green()) <= 2
                 && qAbs(first.blue() - want.blue()) <= 2,
             qPrintable(first.name(QColor::HexArgb) + " is not " + want.name()));
    // Painted twice over itself, the same pixel: nothing accumulates.
    QImage image(canvas.viewport()->size(), QImage::Format_ARGB32);
    image.fill(Qt::red);
    canvas.viewport()->render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
    canvas.viewport()->render(&image, QPoint(), QRegion(), QWidget::DrawChildren);
    QCOMPARE(image.pixelColor(image.width() / 2, image.height() / 2), first);
}

// ------------------------------------------------------- the glass window

namespace {

/** A real `MainWindow` wearing glass, offscreen: the offscreen platform is
 *  taken for a desktop (`assumeDesktopForTests`) and a fake Hyprland says it
 *  frosts the window. Everything after that is the app's own path — the window
 *  made see-through in its constructor, FrostWatch asking, `applyGlass`. */
class GlassWindow
{
public:
    /** With @a wallpaper as the shell's wallpaper, in a settings folder of the
     *  test's own — never the settings of the desktop the tests run on. A null
     *  picture is a shell that names none. */
    explicit GlassWindow(Tokens::Theme theme, const QImage &wallpaper = QImage(), bool show = true)
        : m_xdg("XDG_RUNTIME_DIR", m_runtime.path().toUtf8()),
          m_sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature"),
          m_on("PAGEDESIGNER_GLASS", "1"),
          m_config("XDG_CONFIG_HOME", m_configHome.path().toUtf8()),
          m_desktop(m_runtime.path()),
          m_was(Tokens::theme())
    {
        Tokens::setTheme(theme);
        App::Glass::setBackdrop(App::Glass::backdrop({}, {}));
        if (!wallpaper.isNull())
            setWallpaper(wallpaper, QStringLiteral("first.png"));
        App::Glass::assumeDesktopForTests(true);
        window = std::make_unique<MainWindow>();
        window->resize(1600, 1000);
        if (show)
            window->show();
    }

    /** Writes @a wallpaper as @a name and points the shell's settings at it,
     *  replacing the settings file the way a shell does. */
    void setWallpaper(const QImage &wallpaper, const QString &name)
    {
        const QString picture = m_configHome.filePath(name);
        wallpaper.save(picture);
        QDir().mkpath(m_configHome.filePath(QStringLiteral("illogical-impulse")));
        const QString settings = m_configHome.filePath(QStringLiteral("illogical-impulse/config.json"));
        QFile f(settings + QStringLiteral(".new"));
        if (f.open(QIODevice::WriteOnly))
            f.write(QStringLiteral(R"({"background": {"wallpaperPath": "%1", "thumbnailPath": ""}})")
                        .arg(picture)
                        .toUtf8());
        f.close();
        QFile::remove(settings);
        QFile::rename(f.fileName(), settings);
    }

    /** Whether the wallpaper has been measured: the backdrop is no longer the
     *  two-colour worst case. */
    static bool measured() { return App::Glass::currentBackdrop().size() > 2; }
    ~GlassWindow()
    {
        window.reset();
        App::Glass::assumeDesktopForTests(false);
        Tokens::setTheme(m_was);
    }
    bool ready() const { return m_desktop.listening(); }
    FakeDesktop &desktop() { return m_desktop; }

    /** The whole window as Qt composes it, on a clear ground: what the desktop
     *  is handed to frost behind. */
    QImage picture() const
    {
        QCoreApplication::processEvents();
        QImage image(window->size(), QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        window->render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
        return image;
    }

    std::unique_ptr<MainWindow> window;

private:
    QTemporaryDir m_runtime;
    QTemporaryDir m_configHome;
    EnvGuard m_xdg;
    EnvGuard m_sig;
    EnvGuard m_on;
    EnvGuard m_config;
    FakeDesktop m_desktop;
    Tokens::Theme m_was;
};

/** The same colour to within the rounding of one composition. */
bool same(const QColor &a, const QColor &b)
{
    return qAbs(a.alpha() - b.alpha()) <= 2 && qAbs(a.red() - b.red()) <= 2
           && qAbs(a.green() - b.green()) <= 2 && qAbs(a.blue() - b.blue()) <= 2;
}

QString argb(const QColor &c) { return c.name(QColor::HexArgb); }

/** The lowest edge of the horizontal icon bars along the top of @a w, in
 *  window coordinates, and the horizontal ruler. */
int iconBarsBottom(MainWindow *w)
{
    int bottom = -1;
    for (QToolBar *bar : w->findChildren<QToolBar *>()) {
        if (bar->parentWidget() != w || !bar->isVisible() || bar->orientation() != Qt::Horizontal
            || w->toolBarArea(bar) != Qt::TopToolBarArea)
            continue;
        bottom = qMax(bottom, bar->geometry().bottom());
    }
    return bottom;
}

/** Whether column @a x of the window is over the page, where the ruler shades
 *  the page's own extent in solid `--surface-raised` on purpose (Ruler.cpp). */
bool overThePage(MainWindow *w, int x)
{
    CanvasView *c = w->canvas();
    if (!c->publication())
        return false;
    const QRectF page = c->toViewport(c->pageRect());
    const int at = x - c->viewport()->mapTo(w, QPoint(0, 0)).x();
    return at >= qFloor(page.left()) - 1 && at <= qCeil(page.right()) + 1;
}

Ruler *horizontalRuler(MainWindow *w)
{
    for (Ruler *r : w->findChildren<Ruler *>()) {
        if (r->isVisible() && r->width() > r->height())
            return r;
    }
    return nullptr;
}

} // namespace

void TestGlass::aGlassWindowIsOneSheet()
{
    // §3.11: the window is one sheet in `--glass-sheet`, and the menu bar, the
    // icon bars, the rulers and the status bar paint nothing of their own over
    // it. So a point on each is the sheet, and see-through.
    GlassWindow g(Tokens::Theme::Dark);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive(), 5000);
    QVERIFY(Tokens::glass());
    const QImage image = g.picture();
    const QColor sheet = App::Glass::sheetColour();
    QVERIFY(sheet.alpha() < 255);

    MainWindow *w = g.window.get();
    Ruler *ruler = horizontalRuler(w);
    QVERIFY(ruler);
    const QPoint rulerAt = ruler->mapTo(w, QPoint(2, 1));
    const QPoint statusAt = w->statusBar()->mapTo(w, QPoint(w->statusBar()->width() / 2, 2));
    const QPoint menuAt = w->menuBar()->mapTo(w, QPoint(w->menuBar()->width() - 300, 4));
    for (const auto &[what, at] : {std::pair{"the ruler", rulerAt}, std::pair{"the status bar", statusAt},
                                   std::pair{"the menu bar", menuAt}}) {
        const QColor got = image.pixelColor(at);
        QVERIFY2(same(got, sheet), qPrintable(QStringLiteral("%1 at %2,%3 is %4, the sheet is %5")
                                                  .arg(QLatin1String(what))
                                                  .arg(at.x())
                                                  .arg(at.y())
                                                  .arg(argb(got), argb(sheet))));
    }
    // The desk round the page is its own tint, never less solid than the sheet.
    const QWidget *vp = w->canvas()->viewport();
    const QColor desk = image.pixelColor(vp->mapTo(w, QPoint(3, 3)));
    QVERIFY2(same(desk, App::Glass::deskColour()), qPrintable(argb(desk)));
    QVERIFY(desk.alpha() >= sheet.alpha());
}

void TestGlass::thereIsNoLineUnderTheIconBar_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light") << false;
    QTest::newRow("dark") << true;
}

void TestGlass::thereIsNoLineUnderTheIconBar()
{
    // Jan: the line under the horizontal icon bar in the concept pictures must
    // not exist (JAN-1123). With glass on, the bottom row of the icon bars, the
    // cap below them and the top of the ruler are all the one sheet: every row
    // from the last of the bar to the first of the ruler is the same colour.
    // A border, a hairline, a cap or a shadow put back between them is a row
    // that differs, and fails here.
    QFETCH(bool, dark);
    GlassWindow g(dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive(), 5000);
    MainWindow *w = g.window.get();
    const QImage image = g.picture();
    const QColor sheet = App::Glass::sheetColour();

    const int barBottom = iconBarsBottom(w);
    Ruler *ruler = horizontalRuler(w);
    QVERIFY(barBottom > 0 && ruler);
    const QRect rulerRect(ruler->mapTo(w, QPoint(0, 0)), ruler->size());
    QVERIFY2(rulerRect.top() > barBottom, "the ruler is not below the icon bars");

    // Columns across the ruler that no button on a bar covers, so what is
    // measured is the bars' own surface and not an icon.
    int columns = 0;
    for (int x = rulerRect.left() + 4; x < rulerRect.right() - 4; x += 37) {
        QWidget *above = w->childAt(x, barBottom);
        if (above && !qobject_cast<QToolBar *>(above) && above != w)
            continue;
        ++columns;
        // Down to the ruler's first two rows, except over the page, where they
        // are the ruler's own solid page extent and the cap above is measured.
        const int last = overThePage(w, x) ? rulerRect.top() - 1 : rulerRect.top() + 1;
        for (int y = barBottom; y <= last; ++y) {
            const QColor got = image.pixelColor(x, y);
            QVERIFY2(same(got, sheet),
                     qPrintable(QStringLiteral("a line under the icon bar: %1 at %2,%3 between the "
                                               "bar (bottom row %4) and the ruler (top row %5); "
                                               "the sheet is %6")
                                    .arg(argb(got))
                                    .arg(x)
                                    .arg(y)
                                    .arg(barBottom)
                                    .arg(rulerRect.top())
                                    .arg(argb(sheet))));
        }
    }
    QVERIFY2(columns >= 5, "too few clear columns under the icon bar to measure");
}

void TestGlass::solidModeHasNoLineUnderTheIconBarEither()
{
    // The card asks: if solid mode has a line there today, report it rather
    // than remove it. It has none — the cap and the ruler are the bars' own
    // `--surface-toolbar` (app.qss, `#canvasArea`; Ruler.cpp) — and this holds
    // that, so the report stays true.
    MainWindow w;
    w.resize(1600, 1000);
    w.show();
    QCoreApplication::processEvents();
    QVERIFY(!w.glassActive());
    QImage image(w.size(), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    w.render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    const int barBottom = iconBarsBottom(&w);
    Ruler *ruler = horizontalRuler(&w);
    QVERIFY(barBottom > 0 && ruler);
    const QRect rulerRect(ruler->mapTo(&w, QPoint(0, 0)), ruler->size());
    int columns = 0;
    for (int x = rulerRect.left() + 4; x < rulerRect.right() - 4; x += 37) {
        QWidget *above = w.childAt(x, barBottom);
        if (above && !qobject_cast<QToolBar *>(above) && above != &w)
            continue;
        ++columns;
        const QColor bar = image.pixelColor(x, barBottom);
        const int last = overThePage(&w, x) ? rulerRect.top() - 1 : rulerRect.top() + 1;
        for (int y = barBottom; y <= last; ++y)
            QVERIFY2(same(image.pixelColor(x, y), bar),
                     qPrintable(QStringLiteral("solid mode: %1 at %2,%3 under a bar of %4")
                                    .arg(argb(image.pixelColor(x, y)))
                                    .arg(x)
                                    .arg(y)
                                    .arg(argb(bar))));
    }
    QVERIFY(columns >= 5);
}

void TestGlass::thePageStaysSolidPaperOnGlass()
{
    // §1 rules 2 and 4: the page is solid white paper in both modes.
    GlassWindow g(Tokens::Theme::Dark);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive(), 5000);
    MainWindow *w = g.window.get();
    Doc::Publication *pub = Asset::createFromTemplate(QStringLiteral("poster-event"), QString(), w);
    QVERIFY(pub);
    w->adoptForScreenshot(pub);
    CanvasView *canvas = w->canvas();
    canvas->zoomToRect(canvas->pageRect());
    QCoreApplication::processEvents();
    const QImage image = g.picture();
    // Nowhere on the page is glass.
    const QRect page = canvas->toViewport(canvas->pageRect())
                           .toAlignedRect()
                           .intersected(canvas->viewport()->rect())
                           .translated(canvas->viewport()->mapTo(w, QPoint(0, 0)));
    QVERIFY2(!page.isEmpty(), "no page on the canvas");
    int opaque = 0, seeThrough = 0;
    for (int y = page.top() + 2; y < page.bottom() - 2; y += 7) {
        for (int x = page.left() + 2; x < page.right() - 2; x += 7) {
            const QColor c = image.pixelColor(x, y);
            (c.alpha() == 255 ? opaque : seeThrough)++;
        }
    }
    QVERIFY(opaque > 0);
    QCOMPARE(seeThrough, 0);
}

void TestGlass::glassOffPaintsTheWindowAsBefore()
{
    // "With glass off, the app looks the same as before this stage": a window
    // that is see-through but not wearing glass — the desktop is not frosting
    // it — is painted solid all over, menu bar and status bar included.
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    const EnvGuard on("PAGEDESIGNER_GLASS", "1");
    QTemporaryDir configHome;
    const EnvGuard config("XDG_CONFIG_HOME", configHome.path().toUtf8());
    FakeDesktop desktop(runtime.path());
    desktop.noBlur = true;
    App::Glass::assumeDesktopForTests(true);
    MainWindow w;
    w.resize(1600, 1000);
    w.show();
    QVERIFY(w.testAttribute(Qt::WA_TranslucentBackground));
    QTest::qWait(200);
    QVERIFY(!w.glassActive());
    QImage image(w.size(), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    w.render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    for (const QPoint at : {w.menuBar()->mapTo(&w, QPoint(w.menuBar()->width() - 300, 4)),
                            w.statusBar()->mapTo(&w, QPoint(w.statusBar()->width() / 2, 2))})
        QCOMPARE(image.pixelColor(at).alpha(), 255);
}

// ------------------------------------------------------- the Glass switch

namespace {

QAction *glassAction(MainWindow *w)
{
    return w->findChild<QAction *>(QStringLiteral("view.appearance.glass"));
}

QAction *glassNoteAction(MainWindow *w)
{
    return w->findChild<QAction *>(QStringLiteral("view.appearance.glass-note"));
}

void wantGlass(bool on)
{
    App::Preferences p = App::preferences();
    p.glass = on;
    App::setPreferences(p);
}

bool storedGlass()
{
    return QSettings(App::preferencesPath(), QSettings::IniFormat).value(QStringLiteral("glass")).toBool();
}

/** A desktop that frosts — or, with @a frosts false, one with a rule that
 *  keeps frost off this window — for a real MainWindow built with the stored
 *  setting rather than `PAGEDESIGNER_GLASS`. */
class SwitchDesktop
{
public:
    explicit SwitchDesktop(bool frosts)
        : m_xdg("XDG_RUNTIME_DIR", m_runtime.path().toUtf8()),
          m_sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature"),
          m_config("XDG_CONFIG_HOME", m_configHome.path().toUtf8()),
          desktop(m_runtime.path())
    {
        desktop.noBlur = !frosts;
        App::Glass::assumeDesktopForTests(true);
    }
    std::unique_ptr<MainWindow> open()
    {
        auto w = std::make_unique<MainWindow>();
        w->resize(1280, 820);
        w->show();
        return w;
    }

private:
    QTemporaryDir m_runtime;
    QTemporaryDir m_configHome;
    EnvGuard m_xdg;
    EnvGuard m_sig;
    EnvGuard m_config;

public:
    FakeDesktop desktop;
};

} // namespace

void TestGlass::theSwitchIsGreyedOutWhereThereIsNoDesktop()
{
    // Offscreen: no desktop to frost anything. With the setting on, the switch
    // must not look on while the window is solid — greyed out, not ticked,
    // and one line saying why. The stored setting is left as it is.
    wantGlass(true);
    MainWindow w;
    w.show();
    const App::Glass::Switch s = w.glassSwitch();
    QVERIFY(!s.available);
    QVERIFY(!s.on);
    QVERIFY2(s.note.startsWith(QStringLiteral("Not available")) && s.note.contains(QStringLiteral("offscreen")),
             qPrintable(s.note));
    QAction *glass = glassAction(&w);
    QAction *note = glassNoteAction(&w);
    QVERIFY2(glass && note, "View ▸ Appearance has no Glass switch");
    QVERIFY(glass->isCheckable());
    QVERIFY(!glass->isEnabled());
    QVERIFY(!glass->isChecked());
    QVERIFY(note->isVisible());
    QCOMPARE(note->text(), s.note);
    QVERIFY(!note->isEnabled());
    QVERIFY(!w.glassActive());
    QVERIFY(App::preferences().glass);
}

void TestGlass::theSwitchIsGreyedOutWhereTheDesktopDoesNotFrost()
{
    SwitchDesktop d(/*frosts=*/false);
    QVERIFY(d.desktop.listening());
    wantGlass(true);
    const auto w = d.open();
    QVERIFY(w->testAttribute(Qt::WA_TranslucentBackground));
    // Until the desktop has answered there is nothing to show but "not yet";
    // once it has, the answer is "no", and the switch says so.
    QTRY_VERIFY_WITH_TIMEOUT(w->glassSwitch().note.contains(QStringLiteral("does not frost this window")), 5000);
    QTest::qWait(100);
    QVERIFY(!w->glassActive());
    QVERIFY(!w->glassSwitch().available);
    QVERIFY(!glassAction(w.get())->isEnabled());
    QVERIFY(!glassAction(w.get())->isChecked());
    QVERIFY(glassNoteAction(w.get())->isVisible());
    QCOMPARE(glassNoteAction(w.get())->text(),
             QStringLiteral("Not available: the desktop does not frost this window."));
    QVERIFY(App::preferences().glass);
}

void TestGlass::theSwitchTurnsGlassOffAndOnAndIsRemembered()
{
    SwitchDesktop d(/*frosts=*/true);
    QVERIFY(d.desktop.listening());
    wantGlass(true);
    {
        const auto w = d.open();
        QTRY_VERIFY_WITH_TIMEOUT(w->glassActive(), 5000);
        QAction *glass = glassAction(w.get());
        QVERIFY(glass->isEnabled());
        QVERIFY(glass->isChecked());
        QVERIFY(!glassNoteAction(w.get())->isVisible());

        // Off: solid at once, and stored — as the default, so not written.
        glass->trigger();
        QVERIFY(!w->glassActive());
        QVERIFY(!Tokens::glass());
        QVERIFY(!glass->isChecked());
        QVERIFY(!App::loadPreferences().glass);
        QVERIFY(!QSettings(App::preferencesPath(), QSettings::IniFormat).contains(QStringLiteral("glass")));

        // On again: glass at once, because this window was built see-through.
        glass->trigger();
        QVERIFY(w->glassActive());
        QVERIFY(glass->isChecked());
        QVERIFY(storedGlass());
    }

    // A restart: the preferences read afresh from the file, a new window.
    App::setPreferences(App::loadPreferences());
    QVERIFY(App::preferences().glass);
    const auto again = d.open();
    QVERIFY(again->testAttribute(Qt::WA_TranslucentBackground));
    QTRY_VERIFY_WITH_TIMEOUT(again->glassActive(), 5000);
    QVERIFY(glassAction(again.get())->isChecked());
}

void TestGlass::aSolidWindowSaysGlassStartsAtTheNextStart()
{
    // Built with glass off, the window is solid and cannot become see-through
    // while it runs. So switching glass on is stored, the switch shows it on,
    // and the line under it says when it takes effect.
    SwitchDesktop d(/*frosts=*/true);
    QVERIFY(d.desktop.listening());
    const auto w = d.open();
    QVERIFY(!w->testAttribute(Qt::WA_TranslucentBackground));
    // The desktop is asked even so, and it is what makes the switch usable.
    QTRY_VERIFY_WITH_TIMEOUT(w->glassSwitch().available, 5000);
    QAction *glass = glassAction(w.get());
    QVERIFY(glass->isEnabled());
    QVERIFY(!glass->isChecked());
    QVERIFY(!glassNoteAction(w.get())->isVisible());

    glass->trigger();
    QVERIFY(App::preferences().glass);
    QVERIFY(storedGlass());
    QVERIFY(glass->isChecked());
    QVERIFY(!w->glassActive());
    QCOMPARE(glassNoteAction(w.get())->text(), QStringLiteral("Glass starts the next time PAGEdesigner opens."));
    QVERIFY(glassNoteAction(w.get())->isVisible());
}

void TestGlass::theOptionsPageCarriesTheSwitch()
{
    MainWindow w;
    struct Seen {
        bool found = false, enabled = false, checked = false;
        QString note;
    };
    const auto run = [&w](const App::Glass::Switch &s, App::Preferences *p, bool tick) {
        Seen seen;
        QTimer::singleShot(0, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (auto *box = dialog->findChild<QCheckBox *>(QStringLiteral("optionsGlass"))) {
                seen.found = true;
                seen.enabled = box->isEnabled();
                seen.checked = box->isChecked();
                if (auto *line = dialog->findChild<QLabel *>(QStringLiteral("optionsGlassNote")))
                    seen.note = line->text();
                if (tick)
                    box->setChecked(true);
            }
            dialog->accept();
        });
        const bool accepted = AppDialogs::options(&w, p, QStringLiteral("Appearance"), s);
        return std::pair{accepted, seen};
    };

    // Greyed out: not ticked though the setting is on, the line says why,
    // and OK leaves the setting alone.
    App::Preferences p;
    p.glass = true;
    App::Glass::Switch greyed;
    greyed.note = QStringLiteral("Not available: the desktop does not frost this window.");
    auto [ok, seen] = run(greyed, &p, /*tick=*/false);
    QVERIFY(ok);
    QVERIFY2(seen.found, "the Appearance page has no Glass switch");
    QVERIFY(!seen.enabled);
    QVERIFY(!seen.checked);
    QCOMPARE(seen.note, greyed.note);
    QVERIFY(p.glass);

    // Available and off: ticking it is what OK hands back.
    p.glass = false;
    App::Glass::Switch available;
    available.available = true;
    std::tie(ok, seen) = run(available, &p, /*tick=*/true);
    QVERIFY(ok);
    QVERIFY(seen.enabled);
    QVERIFY(!seen.checked);
    QVERIFY(seen.note.isEmpty());
    QVERIFY(p.glass);
}

// ----------------------------------------------------------- the desktop

void TestGlass::theDesktopsAnswersAreRead_data()
{
    QTest::addColumn<QByteArray>("blur");
    QTest::addColumn<QByteArray>("noBlur");
    QTest::addColumn<QByteArray>("opaque");
    QTest::addColumn<bool>("frosted");

    const QByteArray on = R"({"option": "decoration:blur:enabled", "bool": true, "set": true })";
    const QByteArray off = R"({"option": "decoration:blur:enabled", "bool": false, "set": true })";
    const QByteArray allowed = R"({"no_blur": false})";
    const QByteArray refused = R"({"no_blur": true})";
    const QByteArray clear = R"({"opaque": false})";
    const QByteArray forced = R"({"opaque": true})";

    QTest::newRow("frost on, allowed for this window") << on << allowed << clear << true;
    QTest::newRow("older desktop: int, not bool") << QByteArray(R"({"int": 1})") << allowed << clear
                                                  << true;
    QTest::newRow("frost off for every window") << off << allowed << clear << false;
    QTest::newRow("Jan's rule without the exception") << on << refused << clear << false;
    QTest::newRow("forced opaque") << on << allowed << forced << false;
    QTest::newRow("window not found") << on << QByteArray("window not found") << clear << false;
    QTest::newRow("prop not found") << on << QByteArray("prop not found") << clear << false;
    QTest::newRow("no answer") << QByteArray() << QByteArray() << QByteArray() << false;
    QTest::newRow("garbage") << QByteArray("{]") << allowed << clear << false;
}

void TestGlass::theDesktopsAnswersAreRead()
{
    QFETCH(QByteArray, blur);
    QFETCH(QByteArray, noBlur);
    QFETCH(QByteArray, opaque);
    QFETCH(bool, frosted);
    QString why;
    QCOMPARE(App::Glass::judge(blur, noBlur, opaque, &why), frosted);
    QVERIFY(!why.isEmpty());
}

void TestGlass::theWindowIsFoundInTheDesktopsList()
{
    const QByteArray clients = R"([
        {"address": "0x1", "pid": 7, "title": "PAGEdesigner", "size": [3000, 1400]},
        {"address": "0x2", "pid": 42, "title": "Options", "size": [600, 400]},
        {"address": "0x3", "pid": 42, "title": "Poster — PAGEdesigner", "size": [1800, 1100]},
        {"address": "0x4", "pid": 42, "title": "Small", "size": [100, 100]}
    ])";
    // By title first: the dialogs share the process.
    QCOMPARE(App::Glass::findWindow(clients, 42, QStringLiteral("Options")),
             QStringLiteral("0x2"));
    // A title the desktop has not caught up with: the process's largest.
    QCOMPARE(App::Glass::findWindow(clients, 42, QStringLiteral("Renamed")),
             QStringLiteral("0x3"));
    // Another process's window is never this one, whatever it is called.
    QCOMPARE(App::Glass::findWindow(clients, 9, QStringLiteral("PAGEdesigner")), QString());
    QCOMPARE(App::Glass::findWindow("not json", 42, QString()), QString());
}

void TestGlass::notHyprlandIsSolid()
{
    const EnvGuard noSig("HYPRLAND_INSTANCE_SIGNATURE", QByteArray());
    QVERIFY(App::Glass::hyprlandSocketDir().isEmpty());
    QWidget window;
    App::Glass::FrostWatch watch(&window);
    watch.check();
    QTest::qWait(50);
    QVERIFY(!watch.frosted());
#ifdef Q_OS_WIN
    // Not Hyprland on Windows is Windows, which an offscreen window cannot ask.
    QCOMPARE(watch.why(), QStringLiteral("the offscreen platform has no Windows desktop to frost the window"));
#else
    QCOMPARE(watch.why(), QStringLiteral("the desktop is not Hyprland"));
#endif
}

void TestGlass::windowsAnswersAreJudged_data()
{
    // Pure, so it runs on Linux too: the same verdict from the same answers on
    // both builds (JAN-1136).
    QTest::addColumn<unsigned>("build");
    QTest::addColumn<bool>("effectsKnown");
    QTest::addColumn<bool>("effects");
    QTest::addColumn<bool>("asked");
    QTest::addColumn<long>("extend");
    QTest::addColumn<long>("backdrop");
    QTest::addColumn<bool>("frosted");
    QTest::addColumn<QString>("why");
    const long fail = long(0x80070057); // E_INVALIDARG
    QTest::newRow("version unknown") << 0u << true << true << true << 0L << 0L << false
                                     << "Windows did not say which version it is";
    QTest::newRow("Windows 10") << 19045u << true << true << true << 0L << 0L << false
                                << "this Windows (build 19045) cannot frost a window; that needs "
                                   "Windows 11 22H2, build 22621, or later";
    QTest::newRow("Windows 11 21H2") << 22000u << true << true << false << -1L << -1L << false
                                     << "this Windows (build 22000) cannot frost a window; that needs "
                                        "Windows 11 22H2, build 22621, or later";
    QTest::newRow("effects unknown") << 22621u << false << false << false << -1L << -1L << false
                                     << "Windows did not say whether transparency effects are on";
    QTest::newRow("effects off") << 26100u << true << false << false << -1L << -1L << false
                                 << "transparency effects are off in Windows Settings";
    QTest::newRow("solid window, could") << 22621u << true << true << false << -1L << -1L << true
                                         << "Windows can frost this window";
    QTest::newRow("frame refused") << 26100u << true << true << true << fail << -1L << false
                                   << "Windows would not take the window's frame over its whole area "
                                      "(0x80070057)";
    QTest::newRow("Mica refused") << 26100u << true << true << true << 0L << fail << false
                                  << "Windows would not put Mica behind this window (0x80070057)";
    QTest::newRow("frosted") << 22621u << true << true << true << 0L << 0L << true
                             << "Windows frosts this window";
}

void TestGlass::windowsAnswersAreJudged()
{
    QFETCH(unsigned, build);
    QFETCH(bool, effectsKnown);
    QFETCH(bool, effects);
    QFETCH(bool, asked);
    QFETCH(long, extend);
    QFETCH(long, backdrop);
    QFETCH(bool, frosted);
    QFETCH(QString, why);
    App::Glass::WindowsAnswer a;
    a.build = build;
    a.effectsKnown = effectsKnown;
    a.effects = effects;
    a.asked = asked;
    a.extend = extend;
    a.backdrop = backdrop;
    QString said;
    QCOMPARE(App::Glass::judgeWindows(a, &said), frosted);
    QCOMPARE(said, why);
}

void TestGlass::onWindowsGlassFallsBackToSolidWithoutFrost()
{
#ifndef Q_OS_WIN
    QSKIP("Windows' own fall-back; on Linux the same rule is held by the Hyprland cases");
#else
    // Glass on, the platform taken for a desktop, no Hyprland: FrostWatch asks
    // Windows, Windows cannot frost an offscreen window, and the window is
    // solid all over with the switch greyed out and saying why (JAN-1136).
    const EnvGuard noSig("HYPRLAND_INSTANCE_SIGNATURE", QByteArray());
    const EnvGuard on("PAGEDESIGNER_GLASS", "1");
    QTemporaryDir configHome;
    const EnvGuard config("XDG_CONFIG_HOME", configHome.path().toUtf8());
    App::Glass::assumeDesktopForTests(true);
    const auto undo = qScopeGuard([] { App::Glass::assumeDesktopForTests(false); });
    MainWindow w;
    w.resize(1600, 1000);
    w.show();
    QVERIFY(w.testAttribute(Qt::WA_TranslucentBackground));
    QTRY_VERIFY_WITH_TIMEOUT(w.glassSwitch().note.contains(QStringLiteral("no Windows desktop")), 5000);
    QVERIFY(!w.glassActive());
    const App::Glass::Switch s = w.glassSwitch();
    QVERIFY(!s.available);
    QVERIFY(!s.on);
    QImage image(w.size(), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    w.render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    for (const QPoint at : {w.menuBar()->mapTo(&w, QPoint(w.menuBar()->width() - 300, 4)),
                            w.statusBar()->mapTo(&w, QPoint(w.statusBar()->width() / 2, 2))})
        QCOMPARE(image.pixelColor(at).alpha(), 255);
#endif
}

void TestGlass::aRealWindowsDesktopIsAsked()
{
    // Only under the native `windows` platform (CI runs it once that way,
    // informationally): what a real Windows desktop answers, in the log. It
    // cannot show whether the frost *looks* right; nobody sees that screen.
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        QSKIP("needs QT_QPA_PLATFORM=windows on a Windows desktop");
    const EnvGuard noSig("HYPRLAND_INSTANCE_SIGNATURE", QByteArray());
    QWidget window;
    window.setAttribute(Qt::WA_TranslucentBackground);
    window.resize(400, 300);
    App::Glass::FrostWatch watch(&window);
    window.show();
    QTRY_VERIFY_WITH_TIMEOUT(watch.answered(), 5000);
    qInfo("Windows says: %s — %s", watch.frosted() ? "frosted" : "solid", qPrintable(watch.why()));
    if (watch.frosted())
        QCOMPARE(watch.why(), QStringLiteral("Windows frosts this window"));
}

void TestGlass::aFakeDesktopThatFrostsIsBelieved()
{
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    QVERIFY(desktop.listening());
    desktop.title = QStringLiteral("Glass test");

    QWidget window;
    window.setWindowTitle(desktop.title);
    App::Glass::FrostWatch watch(&window);
    QVERIFY(!watch.frosted()); // solid until the desktop has said otherwise
    watch.check();
    QTRY_VERIFY_WITH_TIMEOUT(watch.frosted(), 5000);
    QCOMPARE(watch.why(), QStringLiteral("the desktop frosts this window"));
    QVERIFY(desktop.asked.contains("j/getprop address:0xbeef no_blur"));
}

void TestGlass::aDesktopThatStopsFrostingIsNoticed()
{
    // The exception for PAGEdesigner is lost while the window is open: the
    // desktop re-reads its settings and the window goes solid without being
    // asked to.
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    desktop.title = QStringLiteral("Glass test");
    QWidget window;
    window.setWindowTitle(desktop.title);
    App::Glass::FrostWatch watch(&window);
    int changes = 0;
    connect(&watch, &App::Glass::FrostWatch::frostedChanged, this, [&changes] { ++changes; });
    watch.check();
    QTRY_VERIFY_WITH_TIMEOUT(watch.frosted(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(desktop.listeners(), 1, 5000);

    desktop.noBlur = true;
    desktop.reload();
    QTRY_VERIFY_WITH_TIMEOUT(!watch.frosted(), 5000);
    QCOMPARE(watch.why(), QStringLiteral("the desktop does not frost this window"));

    desktop.noBlur = false;
    desktop.reload();
    QTRY_VERIFY_WITH_TIMEOUT(watch.frosted(), 5000);
    QCOMPARE(changes, 3);
}

void TestGlass::aDesktopThatDoesNotFrostThisWindowIsSolid()
{
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    desktop.title = QStringLiteral("Glass test");
    desktop.blur = false;
    QWidget window;
    window.setWindowTitle(desktop.title);
    App::Glass::FrostWatch watch(&window);
    watch.check();
    QTRY_COMPARE_WITH_TIMEOUT(watch.why(), QStringLiteral("the desktop has frost switched off"),
                              5000);
    QVERIFY(!watch.frosted());
}

void TestGlass::aWindowTheDesktopDoesNotListIsSolid()
{
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    desktop.listed = false;
    QWidget window;
    App::Glass::FrostWatch watch(&window);
    watch.check();
    // It looks for five seconds, then gives up solid.
    QTRY_COMPARE_WITH_TIMEOUT(watch.why(), QStringLiteral("the desktop does not list this window"),
                              10000);
    QVERIFY(!watch.frosted());
}

void TestGlass::aDesktopThatDoesNotAnswerIsSolid()
{
    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    desktop.silent = true;
    QWidget window;
    App::Glass::FrostWatch watch(&window);
    watch.check();
    QTRY_COMPARE_WITH_TIMEOUT(watch.why(), QStringLiteral("the desktop did not answer"), 5000);
    QVERIFY(!watch.frosted());
}

// ------------------------------------------------ readable on any wallpaper

namespace {

/** The three wallpapers the card names: light, dark and colourful. */
QImage wallpaper(const QString &kind)
{
    QImage image(1920, 1080, QImage::Format_RGB32);
    QPainter p(&image);
    if (kind == QLatin1String("light")) {
        // A pale photograph: white sky to warm paper.
        QLinearGradient g(0, 0, 0, image.height());
        g.setColorAt(0, QColor(255, 255, 255));
        g.setColorAt(1, QColor(232, 226, 214));
        p.fillRect(image.rect(), g);
    } else if (kind == QLatin1String("dark")) {
        QLinearGradient g(0, 0, image.width(), image.height());
        g.setColorAt(0, QColor(4, 4, 8));
        g.setColorAt(1, QColor(40, 36, 46));
        p.fillRect(image.rect(), g);
    } else if (kind == QLatin1String("muted")) {
        // Dark and muted purple, as Jan's: the range his frosted wallpaper
        // measured in (JAN-1131), darkest 23,20,24 and lightest 75,61,79.
        QLinearGradient g(0, 0, image.width(), image.height());
        g.setColorAt(0, QColor(23, 20, 24));
        g.setColorAt(1, QColor(75, 61, 79));
        p.fillRect(image.rect(), g);
    } else if (kind == QLatin1String("white")) {
        p.fillRect(image.rect(), Qt::white);
    } else {
        // Colourful: bands of every hue at full strength, each wider than the
        // frost, plus white and black bands.
        const QList<QColor> bands = {QColor(255, 0, 0),   QColor(255, 255, 0), QColor(0, 255, 0),
                                     QColor(0, 255, 255), QColor(0, 0, 255),   QColor(255, 0, 255),
                                     QColor(255, 128, 0), QColor(128, 0, 255)};
        const int w = image.width() / int(bands.size());
        for (int i = 0; i < bands.size(); ++i)
            p.fillRect(i * w, 0, w + 1, image.height(), bands.at(i));
    }
    return image;
}

App::Glass::BlurFinish jansFinish()
{
    App::Glass::BlurFinish f;
    f.contrast = 0.89;
    f.brightness = 1.0;
    f.vibrancy = 0.5;
    f.known = true;
    return f;
}

/** The weakest contrast of @a text over every layer text sits on, over every
 *  colour in @a behind, with the sheet as painted now. */
double weakest(const QColor &text, const QList<QColor> &behind)
{
    double worst = 99;
    const QColor sheet = App::Glass::sheetColour();
    for (const QColor &b : behind) {
        for (const QList<QColor> &stack : App::Glass::textLayers()) {
            QColor under = App::Glass::over(sheet, b);
            for (const QColor &layer : stack)
                under = App::Glass::over(layer, under);
            worst = qMin(worst, App::Glass::contrastRatio(text, under));
        }
    }
    return worst;
}

class ThemeScope
{
public:
    explicit ThemeScope(Tokens::Theme theme) : m_was(Tokens::theme()) { Tokens::setTheme(theme); }
    ~ThemeScope() { Tokens::setTheme(m_was); }

private:
    Tokens::Theme m_was;
};

void addThemesAndWallpapers()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<QString>("wallpaper");
    for (const bool dark : {false, true})
        for (const char *kind : {"light", "dark", "colourful"})
            QTest::newRow(qPrintable(QStringLiteral("%1 glass, %2 wallpaper")
                                         .arg(dark ? QStringLiteral("dark") : QStringLiteral("light"),
                                              QLatin1String(kind))))
                << dark << QString::fromLatin1(kind);
}

double chosenSheet() { return Tokens::glassColour(QStringLiteral("glass-sheet")).alphaF(); }

} // namespace

void TestGlass::theWallpaperIsReadFromTheShellsSettings()
{
    QCOMPARE(App::Glass::wallpaperSettings(QString()), QString());
    QCOMPARE(App::Glass::wallpaperSettings(QStringLiteral("/c")),
             QStringLiteral("/c/illogical-impulse/config.json"));
    QTemporaryDir dir;
    const QString settings = dir.filePath(QStringLiteral("config.json"));
    QCOMPARE(App::Glass::wallpaperPath(settings), QString()); // no file
    const auto write = [&](const QByteArray &json) {
        QFile f(settings);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(json);
    };
    write(R"({"background": {"wallpaperPath": "/w/sky.png", "thumbnailPath": "/w/t.jpg"}})");
    QCOMPARE(App::Glass::wallpaperPath(settings), QStringLiteral("/w/sky.png"));
    // A video is shown, and measured, by its thumbnail.
    write(R"({"background": {"wallpaperPath": "/w/sea.MP4", "thumbnailPath": "/w/t.jpg"}})");
    QCOMPARE(App::Glass::wallpaperPath(settings), QStringLiteral("/w/t.jpg"));
    write(R"({"background": {}})");
    QCOMPARE(App::Glass::wallpaperPath(settings), QString());
    write("not json");
    QCOMPARE(App::Glass::wallpaperPath(settings), QString());
}

void TestGlass::theDesktopsFinishIsRead()
{
    double v = 0;
    QVERIFY(App::Glass::optionNumber(R"({"option":"decoration:blur:contrast","float":0.890000,"set":true})", &v));
    QCOMPARE(v, 0.89);
    QVERIFY(App::Glass::optionNumber(R"({"int": 3})", &v));
    QCOMPARE(v, 3.0);
    QVERIFY(!App::Glass::optionNumber("no such option", &v));

    QTemporaryDir runtime;
    const EnvGuard xdg("XDG_RUNTIME_DIR", runtime.path().toUtf8());
    const EnvGuard sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature");
    FakeDesktop desktop(runtime.path());
    desktop.title = QStringLiteral("Glass test");
    desktop.brightness = 0.8172;
    QWidget window;
    window.setWindowTitle(desktop.title);
    {
        App::Glass::FrostWatch watch(&window);
        watch.check();
        QTRY_VERIFY_WITH_TIMEOUT(watch.frosted() && watch.finish().known, 5000);
        QCOMPARE(watch.finish().contrast, 0.89);
        QCOMPARE(watch.finish().brightness, 0.8172);
        QCOMPARE(watch.finish().vibrancy, 0.5);
    }
    // A desktop that frosts but will not say how: frosted, finish not known —
    // which makes the backdrop the worst case.
    desktop.finishes = false;
    App::Glass::FrostWatch watch(&window);
    int reads = 0;
    connect(&watch, &App::Glass::FrostWatch::finishRead, this, [&reads] { ++reads; });
    watch.check();
    QTRY_COMPARE_WITH_TIMEOUT(reads, 1, 5000);
    QVERIFY(watch.frosted());
    QVERIFY(!watch.finish().known);

    // The finish is applied the way Hyprland's shaders apply it: brightness
    // under 1 darkens white, contrast under 1 lifts black.
    App::Glass::BlurFinish dim;
    dim.brightness = 0.5;
    dim.known = true;
    for (const QColor &c : App::Glass::backdrop({QColor(255, 255, 255)}, dim))
        QVERIFY2(c.red() <= 128, qPrintable(c.name()));
    App::Glass::BlurFinish flat;
    flat.contrast = 0.5;
    flat.known = true;
    for (const QColor &c : App::Glass::backdrop({QColor(40, 40, 40)}, flat))
        QVERIFY2(c.red() > 40, qPrintable(c.name()));
}

void TestGlass::contrastIsMeasuredTheWcagWay()
{
    QCOMPARE(qRound(App::Glass::contrastRatio(Qt::black, Qt::white) * 100), 2100);
    QCOMPARE(App::Glass::contrastRatio(QColor(90, 90, 90), QColor(90, 90, 90)), 1.0);
    // #767676 on white is the classic just-passing grey, 4.54 to 1.
    QCOMPARE(qRound(App::Glass::contrastRatio(QColor(0x76, 0x76, 0x76), Qt::white) * 100), 454);
    QColor half(Qt::black);
    half.setAlphaF(0.5);
    QVERIFY(qAbs(App::Glass::over(half, Qt::white).red() - 128) <= 1);
}

void TestGlass::withoutAWallpaperTheWorstIsAssumed_data()
{
    QTest::addColumn<bool>("dark");
    QTest::addColumn<double>("floor");
    // The two worst cases the card names — pure white behind dark glass, pure
    // black behind light glass — with today's text, as §3.11 records them.
    QTest::newRow("light glass") << false << 0.49;
    QTest::newRow("dark glass") << true << 0.79;
}

void TestGlass::withoutAWallpaperTheWorstIsAssumed()
{
    QFETCH(bool, dark);
    QFETCH(double, floor);
    Tokens::clearOverrides();
    const ThemeScope theme(dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    const QList<QColor> worst = {QColor(255, 255, 255), QColor(0, 0, 0)};
    // No wallpaper, or a wallpaper but no word on how the frost is finished.
    QCOMPARE(App::Glass::backdrop({}, jansFinish()), worst);
    QCOMPARE(App::Glass::backdrop({QColor(30, 30, 30)}, App::Glass::BlurFinish()), worst);
    App::Glass::setBackdrop(worst);
    QCOMPARE(qRound(App::Glass::sheetColour().alphaF() * 100), qRound(floor * 100));
    QVERIFY(weakest(Tokens::glassColour(QStringLiteral("glass-text")), worst) >= App::Glass::kTextContrast);
}

void TestGlass::textReadsOnGlassOverEveryWallpaper_data() { addThemesAndWallpapers(); }

void TestGlass::textReadsOnGlassOverEveryWallpaper()
{
    // The card's test: main and secondary text on glass, both themes, against
    // a light, a dark and a colourful wallpaper, on every layer text sits on.
    QFETCH(bool, dark);
    QFETCH(QString, wallpaper);
    Tokens::clearOverrides();
    const ThemeScope theme(dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    const QList<QColor> cells = App::Glass::wallpaperCells(::wallpaper(wallpaper), QSize(2560, 1440));
    QCOMPARE(cells.size(), (2560 / App::Glass::kCellPx) * (1440 / App::Glass::kCellPx));
    const QList<QColor> behind = App::Glass::backdrop(cells, jansFinish());
    App::Glass::setBackdrop(behind);

    const double solidity = App::Glass::sheetColour().alphaF();
    QVERIFY2(solidity >= chosenSheet() - 1e-6, "the sheet went below Jan's chosen look");
    for (const char *name : {"glass-text", "glass-text-muted"}) {
        const double got = weakest(Tokens::glassColour(QLatin1String(name)), behind);
        QVERIFY2(got >= App::Glass::kTextContrast,
                 qPrintable(QStringLiteral("%1 at sheet %2: %3 to 1").arg(QLatin1String(name)).arg(solidity).arg(got)));
    }
    // And no more solid than it has to be: a hundredth less fails somewhere,
    // unless it is Jan's own number.
    if (solidity > chosenSheet() + 1e-6) {
        QColor tint = Tokens::glassColour(QStringLiteral("glass-sheet"));
        QCOMPARE(qRound(100 * App::Glass::sheetFloor(tint, solidity - 0.01, App::Glass::textLayers(),
                                                     {Tokens::glassColour(QStringLiteral("glass-text"))},
                                                     behind)),
                 qRound(100 * solidity));
    }
    // It follows the wallpaper: light text needs more glass over a light
    // wallpaper, dark text more over a dark one.
    if (dark && wallpaper == QLatin1String("light"))
        QVERIFY2(solidity > chosenSheet() + 0.2, qPrintable(QString::number(solidity)));
    if (!dark && wallpaper == QLatin1String("light"))
        QCOMPARE(solidity, chosenSheet());
}

void TestGlass::jansChosenLookStandsOnADarkMutedWallpaper()
{
    // On a wallpaper like Jan's the look he chose already reads, so it is the
    // look he gets: the floor does not touch it.
    Tokens::clearOverrides();
    for (const Tokens::Theme t : {Tokens::Theme::Light, Tokens::Theme::Dark}) {
        const ThemeScope theme(t);
        const QList<QColor> behind = App::Glass::backdrop(
            App::Glass::wallpaperCells(wallpaper(QStringLiteral("muted")), QSize(2560, 1440)), jansFinish());
        App::Glass::setBackdrop(behind);
        QCOMPARE(App::Glass::sheetColour().alphaF(), chosenSheet());
        QVERIFY(weakest(Tokens::glassColour(QStringLiteral("glass-text")), behind) >= App::Glass::kTextContrast);
    }
}

void TestGlass::secondaryTextOnGlassIsTheMainTextColour_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light") << false;
    QTest::newRow("dark") << true;
}

void TestGlass::secondaryTextOnGlassIsTheMainTextColour()
{
    // The card: secondary labels on glass (units, hints) use the main text
    // colour. In the table, and in the window as it is styled.
    QFETCH(bool, dark);
    GlassWindow g(dark ? Tokens::Theme::Dark : Tokens::Theme::Light);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive(), 5000);
    const QColor text = Tokens::glassColour(QStringLiteral("glass-text"));
    QCOMPARE(Tokens::glassColour(QStringLiteral("glass-text-muted")), text);

    MainWindow *w = g.window.get();
    QList<QWidget *> secondary;
    for (QLabel *l : w->statusBar()->findChildren<QLabel *>())
        secondary.append(l);
    if (QLabel *hint = w->findChild<QLabel *>(QStringLiteral("hintBar")))
        secondary.append(hint);
    int inPanels = 0;
    for (QDockWidget *dock : w->findChildren<QDockWidget *>()) {
        if (dock->isFloating() || dock->parentWidget() != w)
            continue;
        for (QWidget *x : dock->findChildren<QWidget *>()) {
            if (!x->isEnabled() || !(qobject_cast<QLabel *>(x) || qobject_cast<QAbstractSpinBox *>(x)
                                     || qobject_cast<QLineEdit *>(x)))
                continue;
            // A spin box's line edit is the spin box. A label that carries a
            // colour of its own on purpose — the amber "out of gamut" warning,
            // a swatch's name in its colour — keeps it.
            if (qobject_cast<QAbstractSpinBox *>(x->parentWidget())
                || x->styleSheet().contains(QLatin1String("color")))
                continue;
            secondary.append(x);
            ++inPanels;
        }
    }
    QVERIFY2(inPanels > 10, qPrintable(QString::number(inPanels)));
    for (QWidget *x : std::as_const(secondary)) {
        x->ensurePolished();
        const QColor got = x->palette().color(x->foregroundRole());
        QVERIFY2(got.rgb() == text.rgb(),
                 qPrintable(QStringLiteral("%1 %2 is %3, glass text is %4")
                                .arg(QLatin1String(x->metaObject()->className()), x->objectName(),
                                     got.name(), text.name())));
        if (auto *e = qobject_cast<QLineEdit *>(x))
            QCOMPARE(e->palette().color(QPalette::PlaceholderText).rgb(), text.rgb());
    }
}

void TestGlass::theWindowReadsOverEveryWallpaper_data() { addThemesAndWallpapers(); }

void TestGlass::theWindowReadsOverEveryWallpaper()
{
    // The same rule measured on the real window: its picture, as Qt hands it
    // to the desktop, laid over each colour the frost can put behind it, at
    // the bars, the ruler, a card and a field — against the colour the text
    // there is really drawn in.
    QFETCH(bool, dark);
    QFETCH(QString, wallpaper);
    GlassWindow g(dark ? Tokens::Theme::Dark : Tokens::Theme::Light, ::wallpaper(wallpaper));
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive() && GlassWindow::measured(), 5000);
    const QImage image = g.picture();
    MainWindow *w = g.window.get();

    struct Spot {
        QString what;
        QPoint at;
        QColor text;
    };
    QList<Spot> spots;
    const auto ink = [](QWidget *x) {
        x->ensurePolished();
        return x->palette().color(x->foregroundRole());
    };
    QStatusBar *status = w->statusBar();
    spots.append({QStringLiteral("the status bar"), status->mapTo(w, QPoint(status->width() / 2, 2)), ink(status)});
    if (QLabel *hint = w->findChild<QLabel *>(QStringLiteral("hintBar")); hint && hint->isVisible())
        spots.append({QStringLiteral("the hint line"), hint->mapTo(w, QPoint(hint->width() - 4, 2)), ink(hint)});
    if (Ruler *r = horizontalRuler(w))
        spots.append({QStringLiteral("the ruler"), r->mapTo(w, QPoint(2, 1)),
                      Tokens::glassColour(QStringLiteral("glass-text"))});
    for (QDockWidget *dock : w->findChildren<QDockWidget *>()) {
        if (dock->isFloating() || !dock->isVisible() || dock->parentWidget() != w)
            continue;
        for (QLabel *l : dock->findChildren<QLabel *>()) {
            if (l->isVisible() && l->isEnabled() && l->text().size() > 2 && l->pixmap().isNull()) {
                spots.append({QStringLiteral("a label on a card"), l->mapTo(w, QPoint(1, 1)), ink(l)});
                break;
            }
        }
        for (QAbstractSpinBox *f : dock->findChildren<QAbstractSpinBox *>()) {
            if (f->isVisible() && f->isEnabled()) {
                spots.append({QStringLiteral("a field on a card"), f->mapTo(w, QPoint(4, 4)), ink(f)});
                break;
            }
        }
    }
    QVERIFY2(spots.size() >= 5, qPrintable(QString::number(spots.size())));
    int cards = 0;
    for (const Spot &s : std::as_const(spots)) {
        if (s.what.contains(QLatin1String("card")))
            ++cards;
        const QColor painted = image.pixelColor(s.at);
        double worst = 99;
        QColor where;
        for (const QColor &b : App::Glass::currentBackdrop()) {
            const QColor seen = App::Glass::over(painted, b);
            const double c = App::Glass::contrastRatio(s.text, seen);
            if (c < worst) {
                worst = c;
                where = seen;
            }
        }
        QVERIFY2(worst >= App::Glass::kTextContrast,
                 qPrintable(QStringLiteral("%1: %2 on %3 is %4 to 1 (painted %5, sheet %6)")
                                .arg(s.what, s.text.name(), where.name())
                                .arg(worst, 0, 'f', 2)
                                .arg(argb(painted), argb(App::Glass::sheetColour()))));
    }
    QVERIFY(cards >= 2);
}

void TestGlass::aNewWallpaperIsMeasuredAgain()
{
    // "When the wallpaper changes, the choice is made again": the shell writes
    // its settings anew, and the open window repaints its sheet as solid as the
    // new wallpaper needs.
    GlassWindow g(Tokens::Theme::Dark, wallpaper(QStringLiteral("dark")));
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive() && GlassWindow::measured(), 5000);
    QCOMPARE(App::Glass::sheetColour().alphaF(), chosenSheet());
    MainWindow *w = g.window.get();
    const QPoint at = w->statusBar()->mapTo(w, QPoint(w->statusBar()->width() / 2, 2));
    QVERIFY(same(g.picture().pixelColor(at), App::Glass::sheetColour()));

    g.setWallpaper(wallpaper(QStringLiteral("white")), QStringLiteral("second.png"));
    QTRY_VERIFY_WITH_TIMEOUT(App::Glass::sheetColour().alphaF() > 0.7, 5000);
    QVERIFY(same(g.picture().pixelColor(at), App::Glass::sheetColour()));

    // And back.
    g.setWallpaper(wallpaper(QStringLiteral("dark")), QStringLiteral("third.png"));
    QTRY_COMPARE_WITH_TIMEOUT(App::Glass::sheetColour().alphaF(), chosenSheet(), 5000);
}

// ------------------------------------------- the pop-ups, the first frame

namespace {

/** @a popup painted as Qt composes it, on a clear ground: what the desktop is
 *  handed to frost behind it. */
QImage popupPicture(QWidget *popup)
{
    popup->ensurePolished();
    QImage image(popup->size(), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    popup->render(&image, QPoint(), QRegion(), QWidget::DrawWindowBackground | QWidget::DrawChildren);
    return image;
}

/** A menu the way the app builds them, shown, with its window created. */
std::unique_ptr<QMenu> openMenu(QWidget *parent)
{
    auto menu = std::make_unique<QMenu>(parent);
    menu->addAction(QStringLiteral("New Publication"));
    menu->addAction(QStringLiteral("Open…"));
    menu->addSeparator();
    menu->addAction(QStringLiteral("A rather longer item to give the menu some width"));
    menu->popup(QPoint(40, 40));
    return menu;
}

QWidget *tooltipWindow()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (qstrcmp(w->metaObject()->className(), "QTipLabel") == 0 && w->isVisible())
            return w;
    return nullptr;
}

} // namespace

void TestGlass::thePopupsLayerResolvesEveryToken()
{
    QString error;
    const QString layer = Tokens::popupGlassSheet(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(layer.contains(QStringLiteral("QMenu")));
    QVERIFY(!layer.contains(QLatin1Char('@')));
    // In the sheet only while the window wears glass and the pop-ups do too.
    Tokens::setGlassPopups(true);
    QVERIFY(!Tokens::stylesheet().contains(layer)); // the window is solid
    Tokens::setGlass(true);
    QVERIFY(Tokens::stylesheet().endsWith(layer));
    Tokens::setGlassPopups(false);
    QVERIFY(!Tokens::stylesheet().contains(layer));
}

void TestGlass::popupsAreMadeSeeThroughBeforeTheyExist()
{
    // A pop-up, like the window, can only be see-through if it is made so
    // before its native window is created, and Qt creates a menu's, a combo
    // list's and a tooltip's on their first showing.
    GlassWindow g(Tokens::Theme::Dark);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive(), 5000);

    const auto seeThrough = [](QWidget *w) {
        return w && w->testAttribute(Qt::WA_WState_Created) && w->testAttribute(Qt::WA_TranslucentBackground)
               && w->windowHandle() && w->windowHandle()->format().hasAlpha();
    };
    const auto menu = openMenu(g.window.get());
    QTRY_VERIFY_WITH_TIMEOUT(menu->isVisible(), 5000);
    QVERIFY2(seeThrough(menu.get()), "a menu of the window");
    menu->close();

    // A right-click menu is built with no parent at all.
    QMenu loose;
    loose.addAction(QStringLiteral("Cut"));
    loose.popup(QPoint(60, 60));
    QTRY_VERIFY_WITH_TIMEOUT(loose.isVisible(), 5000);
    QVERIFY2(seeThrough(&loose), "a menu with no parent");
    loose.close();

    auto *combo = new QComboBox(g.window->statusBar());
    combo->addItems({QStringLiteral("Millimetres"), QStringLiteral("Inches")});
    combo->show();
    combo->showPopup();
    QWidget *list = combo->view()->window();
    QTRY_VERIFY_WITH_TIMEOUT(list->isVisible(), 5000);
    QVERIFY(list != g.window.get());
    QVERIFY2(seeThrough(list), "a combo box's list");
    combo->hidePopup();

    QToolTip::showText(g.window->mapToGlobal(QPoint(50, 50)), QStringLiteral("A tooltip"), g.window.get());
    QTRY_VERIFY_WITH_TIMEOUT(tooltipWindow(), 5000);
    QVERIFY2(seeThrough(tooltipWindow()), "a tooltip");
    QToolTip::hideText();

    // With glass off, a new pop-up is built exactly as before.
    const EnvGuard off("PAGEDESIGNER_GLASS", "0");
    QMenu solid;
    solid.addAction(QStringLiteral("Cut"));
    solid.popup(QPoint(60, 60));
    QTRY_VERIFY_WITH_TIMEOUT(solid.isVisible(), 5000);
    QVERIFY(!solid.testAttribute(Qt::WA_TranslucentBackground));
    solid.close();
}

void TestGlass::popupsStaySolidWhereTheDesktopDoesNotFrostThem()
{
    // Jan's desktop today: the window is frosted, its pop-ups are not
    // (`decoration:blur:popups` is off). A see-through menu there would be
    // clear glass, so it is app.qss's solid menu.
    GlassWindow g(Tokens::Theme::Dark);
    QVERIFY(g.ready());
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive() && g.desktop().asked.contains(
                                 "j/getoption decoration:blur:popups"), 5000);
    QCoreApplication::processEvents();
    QVERIFY(!Tokens::glassPopups());
    QVERIFY(!App::Glass::popupsPainting());
    const auto menu = openMenu(g.window.get());
    QTRY_VERIFY_WITH_TIMEOUT(menu->isVisible(), 5000);
    const QColor got = popupPicture(menu.get()).pixelColor(3, menu->height() / 2);
    QCOMPARE(got.alpha(), 255);
    QCOMPARE(got.rgb(), Tokens::colour(QStringLiteral("surface-raised")).rgb());
}

void TestGlass::popupsWearGlassWhereTheDesktopFrostsThem_data()
{
    QTest::addColumn<Tokens::Theme>("theme");
    QTest::newRow("light") << Tokens::Theme::Light;
    QTest::newRow("dark") << Tokens::Theme::Dark;
}

void TestGlass::popupsWearGlassWhereTheDesktopFrostsThem()
{
    QFETCH(Tokens::Theme, theme);
    GlassWindow g(theme, QImage(), false);
    QVERIFY(g.ready());
    g.desktop().popups = true;
    g.desktop().popupFloor = 0.6;
    g.window->show();
    QTRY_VERIFY_WITH_TIMEOUT(g.window->glassActive() && Tokens::glassPopups(), 5000);
    QVERIFY(App::Glass::popupsPainting());

    // The pop-up's sheet: the window's, and never less solid than the pixels
    // the desktop would otherwise throw away.
    const QColor sheet = App::Glass::popupSheetColour();
    QVERIFY2(sheet.alphaF() >= 0.6 && sheet.alpha() >= App::Glass::sheetColour().alpha(),
             qPrintable(argb(sheet)));
    QVERIFY(sheet.alpha() < 255);
    // Glass text on it reads over the worst there is behind it.
    for (const QColor &behind : {QColor(Qt::white), QColor(Qt::black)}) {
        const double ratio = App::Glass::contrastRatio(Tokens::glassColour(QStringLiteral("glass-text")),
                                                       App::Glass::over(sheet, behind));
        QVERIFY2(ratio >= App::Glass::kTextContrast, qPrintable(QString::number(ratio)));
    }

    const auto menu = openMenu(g.window.get());
    QTRY_VERIFY_WITH_TIMEOUT(menu->isVisible(), 5000);
    const QColor got = popupPicture(menu.get()).pixelColor(3, menu->height() / 2);
    QVERIFY2(same(got, sheet), qPrintable(argb(got) + " is not the pop-up sheet " + argb(sheet)));
    menu->close();

    auto *combo = new QComboBox(g.window->statusBar());
    combo->addItems({QStringLiteral("Millimetres"), QStringLiteral("Inches")});
    combo->show();
    combo->showPopup();
    QWidget *list = combo->view()->window();
    QTRY_VERIFY_WITH_TIMEOUT(list->isVisible(), 5000);
    const QImage listPicture = popupPicture(list);
    const QColor row = listPicture.pixelColor(listPicture.width() - 4, listPicture.height() - 4);
    QVERIFY2(row.alpha() < 255, qPrintable("a combo's list is solid: " + argb(row)));
    combo->hidePopup();

    // The desktop stops frosting pop-ups: they go solid, the window stays glass.
    g.desktop().popups = false;
    QTRY_COMPARE_WITH_TIMEOUT(g.desktop().listeners(), 1, 5000);
    g.desktop().reload();
    QTRY_VERIFY_WITH_TIMEOUT(!Tokens::glassPopups(), 5000);
    QVERIFY(g.window->glassActive());
    QVERIFY(!App::Glass::popupsPainting());
}

void TestGlass::theWindowWearsGlassFromItsFirstFrame()
{
    // Hyprland can only answer for a window that is on the screen. The window
    // used to open solid and turn to glass when the answer came (JAN-1152);
    // now the answer is kept, and the next start wears it before the first show.
    {
        GlassWindow first(Tokens::Theme::Dark, QImage(), false);
        QVERIFY(first.ready());
        QVERIFY(!first.window->glassActive()); // nothing kept yet: solid
        first.window->show();
        QTRY_VERIFY_WITH_TIMEOUT(first.window->glassActive(), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(QSettings().value(QStringLiteral("glass/desktopFrosts")).toBool(), 5000);
    }
    Tokens::setGlass(false);
    App::Glass::setPainting(false);
    GlassWindow next(Tokens::Theme::Dark, QImage(), false);
    QVERIFY(!next.window->isVisible());
    QVERIFY(next.window->glassActive());
    QVERIFY(Tokens::glass());
    QVERIFY(App::Glass::paints(next.window.get()));
    // Painted as glass before it was ever shown.
    const QImage before = next.picture();
    const QPoint menuAt = next.window->menuBar()->mapTo(next.window.get(),
                                                        QPoint(next.window->menuBar()->width() - 300, 4));
    QVERIFY2(same(before.pixelColor(menuAt), App::Glass::sheetColour()), qPrintable(argb(before.pixelColor(menuAt))));

    // The desktop is still asked, and agrees: nothing changes.
    next.window->show();
    QTRY_VERIFY_WITH_TIMEOUT(next.desktop().asked.contains("j/getprop address:0xbeef opaque"), 5000);
    QTest::qWait(100);
    QVERIFY(next.window->glassActive());
}

void TestGlass::aWindowThatIsNoLongerFrostedGoesSolid()
{
    // The kept answer is only a start. The desktop's own answer wins, and is
    // kept in turn, so the start after that is solid from its first frame.
    QSettings().setValue(QStringLiteral("glass/desktopFrosts"), true);
    GlassWindow g(Tokens::Theme::Dark, QImage(), false);
    QVERIFY(g.ready());
    QVERIFY(g.window->glassActive());
    g.desktop().noBlur = true;
    g.window->show();
    QTRY_VERIFY_WITH_TIMEOUT(!g.window->glassActive(), 5000);
    QVERIFY(!Tokens::glass());
    QTRY_VERIFY_WITH_TIMEOUT(!QSettings().value(QStringLiteral("glass/desktopFrosts")).toBool(), 5000);
}

QTEST_MAIN(TestGlass)
#include "tst_glass.moc"

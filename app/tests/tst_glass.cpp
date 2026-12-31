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
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/Ruler.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPainter>
#include <QRegularExpression>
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

    // --- asking the desktop
    void theDesktopsAnswersAreRead_data();
    void theDesktopsAnswersAreRead();
    void theWindowIsFoundInTheDesktopsList();
    void notHyprlandIsSolid();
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
    explicit GlassWindow(Tokens::Theme theme)
        : m_xdg("XDG_RUNTIME_DIR", m_runtime.path().toUtf8()),
          m_sig("HYPRLAND_INSTANCE_SIGNATURE", "test-signature"),
          m_on("PAGEDESIGNER_GLASS", "1"),
          m_desktop(m_runtime.path()),
          m_was(Tokens::theme())
    {
        Tokens::setTheme(theme);
        App::Glass::assumeDesktopForTests(true);
        window = std::make_unique<MainWindow>();
        window->resize(1600, 1000);
        window->show();
    }
    ~GlassWindow()
    {
        window.reset();
        App::Glass::assumeDesktopForTests(false);
        Tokens::setTheme(m_was);
    }
    bool ready() const { return m_desktop.listening(); }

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
    EnvGuard m_xdg;
    EnvGuard m_sig;
    EnvGuard m_on;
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
    const QColor sheet = Tokens::glassColour(QStringLiteral("glass-sheet"));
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
    // The desk round the page is its own tint, more solid than the sheet.
    const QWidget *vp = w->canvas()->viewport();
    const QColor desk = image.pixelColor(vp->mapTo(w, QPoint(3, 3)));
    QVERIFY2(same(desk, Tokens::glassColour(QStringLiteral("glass-desk"))), qPrintable(argb(desk)));
    QVERIFY(desk.alpha() > sheet.alpha());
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
    const QColor sheet = Tokens::glassColour(QStringLiteral("glass-sheet"));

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
    QCOMPARE(watch.why(), QStringLiteral("the desktop is not Hyprland"));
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

QTEST_MAIN(TestGlass)
#include "tst_glass.moc"

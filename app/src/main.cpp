#include "Hints.h"
#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/Glass.h"
#include "app/Build.h"
#include "app/Fonts.h"
#include "app/Migrate.h"
#include "app/Options.h"
#include "app/Session.h"
#include "app/SuiteTheme.h"
#include "app/Versions.h"
#include "app/Watchdog.h"
#include "asset/Assets.h"
#include "asset/HowTo.h"
#include "app/DesktopTheme.h"
#include "asset/Templates.h"
#include "ui/AppDialogs.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"
#include "ui/WheelGuard.h"

#include <QApplication>
#include <QByteArray>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QPixmap>
#include <QStandardPaths>
#include <QStyleHints>
#include <QImage>
#include <QTextStream>

namespace {

/** The organisation and application names build the configuration and data
 *  directories, and Jan already has both on disk:
 *
 *      ~/.config-ii/justapagecreator/PAGEdesigner.conf
 *      ~/.local/share/pagecreator/
 *
 *  Renaming either would bring the application up factory-fresh with his
 *  preferences and recent files still on disk and no longer found, so they do
 *  not change. See docs/CARRY-OVER.md §4.
 *
 *  The *display* name is a different question from those two: it is the
 *  product name from app/src/app/Build.h, which once carried a "rebuild"
 *  marker (JAN-474) and no longer does (JAN-1114). The organisation and the
 *  application are unchanged — they address a file, not a reader. */
void identify()
{
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    QGuiApplication::setApplicationDisplayName(App::Build::plainName());
    QCoreApplication::setApplicationVersion(QStringLiteral(PAGEDESIGNER_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("pagedesigner"));
}

/** Whether the command line names @a option, before any parser exists to ask.
 *
 *  `--write-icon 48:x` and `--write-icon=48:x` are the same request, and
 *  QCommandLineParser accepts both — so anything reading argv by hand has to
 *  accept both as well. */
bool namesOption(int argc, char *argv[], const char *option)
{
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg == option || arg.startsWith(QByteArray(option) + '='))
            return true;
    }
    return false;
}

/** The options that answer a question rather than open a window, and the one
 *  thing they all needed and did not have: somewhere to draw.
 *
 *  `QApplication` is constructed before the parser runs — it has to be, the
 *  parser is handed it — and a QApplication with no display aborts inside its
 *  own constructor. So every one of these died on SIGABRT, before printing a
 *  character, on a machine with no session: measured 11 December 2026,
 *  `pagedesigner --version` exited 134 with empty output and left a coredump
 *  reading "could not connect to display" (JAN-474).
 *
 *  `install.sh` already knew, and sets `QT_QPA_PLATFORM=offscreen` around its
 *  own two calls. That is the right workaround in the wrong place: it makes
 *  every caller responsible for knowing, and the caller who most needs
 *  `--version` — a person over ssh asking which of the two builds this is —
 *  is exactly the one who will not know. `--screenshot` says in its own help
 *  that a screenshot should not need a display; this is what makes that true.
 *
 *  Only ever a fallback, never an override. An explicit `QT_QPA_PLATFORM` is
 *  left exactly as it was found, and a session that has a display is not
 *  touched, so nothing about a normal launch changes. */
void platformForWindowlessOptions(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        return;
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
        || !qEnvironmentVariableIsEmpty("DISPLAY"))
        return;

    static const char *const kWindowless[] = {
        "--version", "-v", "--help", "-h", "--help-all",
        "--paths",   "--write-icon", "--screenshot", "--howto-shots",
        "--glass",
    };
    for (const char *option : kWindowless) {
        if (namesOption(argc, argv, option)) {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            return;
        }
    }
}

/** A missing or malformed specification is a build fault, not a run-time
 *  condition to degrade through: the window is built out of it, so there is no
 *  window without it. Say so plainly and stop. */
bool loadSpec(QString *error)
{
    if (!Tokens::load(error))
        return false;
    if (!UiSpec::load(error))
        return false;
    // Same rule: the window names every control after itself without this, and
    // that is the state JAN-726 ended rather than a degraded mode to ship.
    if (!Hints::load(error))
        return false;
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    // Before QApplication, because QApplication is what aborts.
    platformForWindowlessOptions(argc, argv);

    // And before it as well, for the opposite failure: the deadline on the one
    // mode that opens a window and promises to come back. Armed from argv
    // rather than from the parser below because a QApplication constructor is
    // itself something that has failed to return on this machine, and a
    // deadline the parser arms is a deadline that never starts.
    // app/src/app/Watchdog.h has the measurement.
    if (namesOption(argc, argv, "--screenshot"))
        App::Watchdog::arm("--screenshot");
    if (namesOption(argc, argv, "--howto-shots"))
        App::Watchdog::arm("--howto-shots");

    QApplication app(argc, argv);
    identify();

    QCommandLineParser parser;
    // Named here too, and with the marker: `--help` is the other way a person
    // asks which build they have, and on this machine it is the quicker one
    // because the Python app ignores both options and simply opens a window.
    parser.setApplicationDescription(
        App::Build::plainName() + QStringLiteral(" — desktop publishing. ")
        + App::Build::variant() + QStringLiteral("."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("A .pagc publication to open, or a Serif "
                                                ".ppp publication to import."));
    // Two options for the installer rather than for a person. `install.sh`
    // cannot work out either answer for itself: where the settings go is
    // QStandardPaths' decision, and the icon is an SVG this binary can
    // rasterise with the Qt it already links — which is better than depending
    // on whichever of rsvg-convert, inkscape or magick happens to be on the
    // machine.
    const QCommandLineOption pathsOption(
        QStringLiteral("paths"),
        QStringLiteral("Print where this build keeps its files, one per line, "
                       "as <what>TAB<path>. For install.sh --where and --check."));
    parser.addOption(pathsOption);
    const QCommandLineOption iconOption(
        QStringLiteral("write-icon"),
        QStringLiteral("Write the application icon as a PNG of <size>x<size> to <path>, "
                       "given as <size>:<path>. For install.sh."),
        QStringLiteral("size:path"));
    parser.addOption(iconOption);
    // And one for a person who needs a picture of the window — a review, a
    // report, the collection's site. `<surface>:<path>`, where surface is
    // `window`, `startup`, `assets`, `gallery`, `howto` or `publications`. It
    // works offscreen, which is the whole point: a screenshot should not need
    // a display.
    const QCommandLineOption shotOption(
        QStringLiteral("screenshot"),
        QStringLiteral("Write a PNG of <surface> to <path>, given as "
                       "<surface>:<path>. Surfaces: window, startup, assets, gallery, "
                       "howto, howto/<topic>, publications. Gives up after "
                       "$PAGEDESIGNER_SCREENSHOT_TIMEOUT seconds (default 300) rather "
                       "than waiting for ever."),
        QStringLiteral("surface:path"));
    parser.addOption(shotOption);
    // The How To panel's pictures (JAN-998), every one, in the theme in
    // force — tools/howto-shots.sh runs it once with PAGEDESIGNER_THEME=light
    // and once with dark, into assets/howto/.
    const QCommandLineOption howToShotsOption(
        QStringLiteral("howto-shots"),
        QStringLiteral("Write every How To picture into <dir> as <key>-light.png or "
                       "<key>-dark.png, whichever the theme in force is. For "
                       "tools/howto-shots.sh."),
        QStringLiteral("dir"));
    parser.addOption(howToShotsOption);
    // Glass (JAN-1132) is off in the code, and is switched on for one computer
    // by whoever installs it there, on purpose and once — not by install.sh,
    // which writes no settings for anybody. This stores the same setting as
    // the Glass switch in Tools ▸ Options ▸ Appearance, and opens no window.
    const QCommandLineOption glassOption(
        QStringLiteral("glass"),
        QStringLiteral("Store the Glass setting, on or off, in this account's settings and "
                       "exit without opening a window. The same switch as Tools > Options > "
                       "Appearance > Glass; for switching glass on once at installation."),
        QStringLiteral("on|off"));
    parser.addOption(glassOption);
    parser.process(app);

    if (parser.isSet(pathsOption)) {
        // Tab-separated, because a path can contain anything else.
        const auto say = [](const char *what, const QString &where) {
            QTextStream(stdout) << QLatin1String(what) << '\t' << where << '\n';
        };
        say("version", QStringLiteral(PAGEDESIGNER_VERSION));
        say("config", QFileInfo(App::preferencesPath()).absolutePath());
        say("settings", App::preferencesPath());
        say("data", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        say("recovery", App::Session::recoveryDirectory());
        say("versions", App::Versions::directory());
        say("templates", Asset::userTemplateDirectory());
        say("designs", Asset::myDesignsPath());
        say("fonts", App::Fonts::sessionFontDirectory());
        // The one setting that is under none of the roots above, because it is
        // not ours alone: the collection's colour-scheme mode (JAN-256,
        // app/src/app/SuiteTheme.h). "Which file is my theme actually in" is
        // exactly the kind of question this switch exists to answer.
        say("suite-theme", SuiteTheme::path());
        return 0;
    }

    if (parser.isSet(iconOption)) {
        const QString value = parser.value(iconOption);
        const int colon = value.indexOf(QLatin1Char(':'));
        bool ok = false;
        const int side = colon > 0 ? value.left(colon).toInt(&ok) : 0;
        const QString path = colon > 0 ? value.mid(colon + 1) : QString();
        if (!ok || side < 8 || side > 1024 || path.isEmpty()) {
            QTextStream(stderr) << "--write-icon takes <size>:<path>, e.g. 48:/tmp/i.png\n";
            return 2;
        }
        const QPixmap pixmap =
            QIcon(QStringLiteral(":/assets/brand/icon.svg")).pixmap(QSize(side, side));
        if (pixmap.isNull() || !pixmap.save(path, "PNG")) {
            QTextStream(stderr) << "could not write " << path << '\n';
            return 1;
        }
        return 0;
    }

    QString error;
    if (!loadSpec(&error)) {
        // Through AppDialogs::problem rather than QMessageBox::critical for
        // the same reason as the open paths: the static box blocks, and a run
        // with no display would sit on this one for ever instead of saying
        // that the build is incomplete and exiting 2. The icon is the only
        // thing that changes where there *is* a display.
        AppDialogs::problem(nullptr, QStringLiteral("This build is incomplete.\n\n%1").arg(error));
        return 2;
    }

    // The Python app's five renamed preference keys, once. The position is the
    // argument, from three sides: before anything reads a preference, after
    // the two installer options above because `--paths` is a question and
    // must not change the file it is asked about, and after the spec because
    // a build that cannot open a window has no business rewriting settings.
    // `app/src/app/Migrate.h` is the rest of it; `autoUpdate=false` is the key
    // that would otherwise switch Jan's update checking back on at the swap.
    //
    // The one line it has to say is written here and to stderr, like the two
    // options above, and not with qInfo inside Migrate.cpp. On this machine Qt
    // is built against journald, so qInfo and qWarning go to
    // `journalctl --user` and never to the stream the person running the
    // install is actually watching — measured, 5 December 2026. Said once, in
    // the run that did it, because that is the only run that can say it: what
    // moved, what was dropped, and where the file as it was is kept.
    const QString moved = App::Migrate::fromPython().summary();
    if (!moved.isEmpty())
        QTextStream(stderr) << moved << '\n';

    // After Migrate, so the setting is written into preferences that are
    // already this application's, and the rest of the file is kept as it is.
    if (parser.isSet(glassOption)) {
        const QString value = parser.value(glassOption).trimmed().toLower();
        if (value != QLatin1String("on") && value != QLatin1String("off")) {
            QTextStream(stderr) << "--glass takes on or off\n";
            return 2;
        }
        App::Preferences p = App::preferences();
        p.glass = value == QLatin1String("on");
        App::setPreferences(p);
        QTextStream(stdout) << "glass\t" << value << '\t' << App::preferencesPath() << '\n';
        return 0;
    }

    // §14.26's two Appearance/Accessibility metrics, into the one place every
    // metric in the window comes from. JAN-456: before this, `uiScale` and
    // `iconSize` were read from the config file, validated, shown in the
    // dialog, taken back out of it and written again — and never read by
    // anything that draws. Jan set the scale, saw nothing move, and was right.
    //
    // Here, and it has to be here: after Migrate, which is what makes the
    // preferences readable at all, and before `ModernStyle::install`, the
    // chrome font and `Tokens::stylesheet` below — all three are built *out of*
    // these numbers, once per process. That is also why the dialog now says
    // the next launch rather than the next window.
    Tokens::setScale(App::preferences().uiScale);
    Tokens::setMetric(QStringLiteral("icon"), App::preferences().iconSize);

    // The bundled typefaces, before any window exists: every family drop-down
    // and the Fonts panel are filled from QFontDatabase as they are built, and
    // a face registered after that is simply not in the list
    // (app/src/app/Fonts.h).
    App::Fonts::loadBundled();

    // Before the stylesheet, and it has to be: setStyle rebuilds the wrapper
    // Qt puts a stylesheet in, so one set first would be thrown away. The
    // stylesheet owns the surfaces; this owns the glyphs it cannot reach — the
    // tick in a check box, a combo box's chevron, a tree's branch marker.
    ModernStyle::install();

    // Before any widget exists, which is what this one needs: the guard reads
    // each control's QEvent::Polish and a widget is polished once. The fault it
    // is for is why Jan's interface scale was 2× with nobody having set it
    // (JAN-501, `app/src/ui/WheelGuard.h`).
    WheelGuard::install();

    QString qssError;
    const QString qss = Tokens::stylesheet(&qssError);
    if (!qssError.isEmpty())
        qWarning("%s", qPrintable(qssError));
    app.setStyleSheet(qss);

    // The chrome text size, JAN-461. On the application font rather than as a
    // `font-size` in `app.qss`, and the difference is not stylistic: a
    // stylesheet font-size outranks every `setFont` a widget makes, so the one
    // rule would also resize the Character panel's font previews and the font
    // picker's own list — the places that are showing you a typeface and have
    // to be left alone.
    //
    // In pixels because docs/DESIGN-TOKENS.md §2 says chrome text is sized in
    // pixels and document text in points, and never the two in one widget. A
    // widget that wants its own size still sets one; this is only the floor
    // everything inherits.
    //
    // JAN-456 moved it here, *after* the sheet, and made it a function. One
    // `app.setFont` before the sheet reached nothing on Jan's machine: Qt keeps
    // a second, per-class font table that a platform theme fills from the
    // desktop's settings, it beats the application's default font, and
    // `setStyleSheet` rebuilds it. `DesktopTheme::applyChromeFont` has the
    // whole argument, and `restyle()` calls it after every sheet it sets —
    // which is every wallpaper change, so this is the first of many rather
    // than the only one.
    DesktopTheme::applyChromeFont();

    // And now Jan's own scheme over the top of it, following his wallpaper from
    // here on — `app/src/app/DesktopTheme.h` for the whole argument.
    //
    // This replaces JAN-176's `Tokens::followPalette()` and the
    // colorSchemeChanged connection that went with it, and it is a replacement
    // rather than an addition: asking QPalette what polarity it is asks a
    // palette that, in Jan's session, never knew — the portal setting Qt
    // consults says "no preference", so the app came up Fusion grey whatever
    // his desktop was wearing (JAN-206). The follower still honours that
    // signal, so a desktop which *does* publish the setting is followed too.
    //
    // After the first setStyleSheet above, because the follower's opening
    // apply() sets the sheet again from the scheme it has just read, and the
    // stylesheet error above is worth reporting once from the spec's own
    // colours before any override is in the way.
    DesktopTheme::install();
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/brand/icon.svg")));

    // Before the window, which decides once whether it may be see-through:
    // these two runs photograph it, and a photograph has no desktop behind it
    // to frost (JAN-1129). They are offscreen already when tools/howto-shots.sh
    // runs them; this makes them solid on a real desktop too.
    App::Glass::setPhotographing(parser.isSet(shotOption) || parser.isSet(howToShotsOption));

    auto *window = new MainWindow();
    window->setAttribute(Qt::WA_DeleteOnClose);
    // The size, place and dock arrangement the last run was closed in
    // (JAN-981), before show() so the window does not open at the default and
    // then jump. Not for --screenshot, whose pictures are of the default
    // window whatever the machine taking them was last left looking like.
    const bool restoredWindow = !parser.isSet(shotOption) && !parser.isSet(howToShotsOption)
                                && window->restoreLastWindow();
    window->show();

    const QStringList files = parser.positionalArguments();
    const bool opened =
        files.isEmpty() || window->openFile(QFileInfo(files.first()).absoluteFilePath());

    if (parser.isSet(shotOption)) {
        const QString value = parser.value(shotOption);
        const int colon = value.indexOf(QLatin1Char(':'));
        const QString surface = colon > 0 ? value.left(colon) : QString();
        const QString path = colon > 0 ? value.mid(colon + 1) : QString();
        if (surface.isEmpty() || path.isEmpty()) {
            QTextStream(stderr) << "--screenshot takes <surface>:<path>\n";
            return 2;
        }
        // The open said no — openFile has already said why, on stderr when
        // there was no display to say it on. Stopping here is the difference
        // between a failed screenshot and a convincing one: carrying on would
        // photograph the empty window the failure left behind and report
        // success, which is a worse answer than no answer.
        if (!opened) {
            QTextStream(stderr) << "could not open " << files.first()
                                << " — nothing to photograph\n";
            return 1;
        }
        window->resize(1440, 900);
        // A template, so the page has something on it: a screenshot of an empty
        // A4 says nothing about the application.
        if (files.isEmpty()) {
            if (Doc::Publication *p =
                    Asset::createFromTemplate(QStringLiteral("poster-event"), QString(), window))
                window->adoptForScreenshot(p);
        }
        const QImage shot = window->screenshot(surface);
        if (shot.isNull() || !shot.save(path, "PNG")) {
            QTextStream(stderr) << "could not write " << path
                                << " (is \"" << surface << "\" a surface?)\n";
            return 1;
        }
        QTextStream(stdout) << path << '\n';
        return 0;
    }

    if (parser.isSet(howToShotsOption)) {
        const QDir dir(parser.value(howToShotsOption));
        if (!dir.mkpath(QStringLiteral("."))) {
            QTextStream(stderr) << "could not make " << dir.path() << '\n';
            return 1;
        }
        // Jan's screen height, not 900: the Studio's tabs stand down each
        // group's edge (JAN-1010) and a group squeezed into a short window
        // scrolls them, which is not the window he sees.
        window->resize(1440, 1400);
        if (Doc::Publication *p =
                Asset::createFromTemplate(QStringLiteral("poster-event"), QString(), window))
            window->adoptForScreenshot(p);
        const bool dark = DesktopTheme::isDark(app.palette().color(QPalette::Window));
        int failed = 0;
        for (const Asset::HowToTopic &topic : Asset::howToTopics()) {
            for (const Asset::HowToShot &shot : topic.shots) {
                QString why;
                const QImage image = window->howToShot(shot.target, &why);
                const QString path = dir.filePath(
                    QFileInfo(Asset::howToShotPath(shot.key, dark)).fileName());
                if (image.isNull() || !image.save(path, "PNG")) {
                    QTextStream(stderr) << shot.key << " (" << shot.target << "): "
                                        << (why.isEmpty() ? QStringLiteral("could not write")
                                                          : why)
                                        << '\n';
                    ++failed;
                    continue;
                }
                QTextStream(stdout) << path << '\n';
            }
        }
        // And the User Guide's pictures of the window (JAN-1121), into
        // `guide/` beside them: light only, because the guide is printed on
        // white, and before the dark run so nothing is taken twice.
        if (!dark) {
            const QDir guide(dir.filePath(QStringLiteral("guide")));
            guide.mkpath(QStringLiteral("."));
            QStringList parts{QString()};
            parts += Asset::windowCloseUps();
            for (const QString &part : std::as_const(parts)) {
                QString why;
                const QImage image = window->guideShot(part, &why);
                const QString path = guide.filePath(Asset::windowShotFile(part));
                if (image.isNull() || !image.save(path, "PNG")) {
                    QTextStream(stderr) << path << ": "
                                        << (why.isEmpty() ? QStringLiteral("could not write")
                                                          : why)
                                        << '\n';
                    ++failed;
                    continue;
                }
                QTextStream(stdout) << path << '\n';
            }
        }
        return failed ? 1 : 0;
    }

    if (!files.isEmpty())
        return app.exec();

    // Nothing named on the command line, so the launch sequence runs, in this
    // order and for these reasons:
    //
    //  1. **Recovery first.** A run that did not close cleanly left work
    //     behind, and offering it before anything else is opened is the only
    //     point at which the window is still empty enough to put it in.
    //  2. **Then the last session**, when the preference asks for it.
    //  3. **Then the Startup Assistant**, unless either of those found
    //     something — a person who has just recovered three publications did
    //     not ask to be shown a New Publication form.
    const bool recovered = window->offerRecovery() > 0;
    const bool reopened =
        !recovered && App::preferences().restoreLastSession && window->restoreLastSession() > 0;
    if (!recovered && !reopened) {
        // The named layout only when there is no remembered window: the
        // remembered one is that layout as the user then left it, and
        // re-applying the name would throw their changes away.
        if (!restoredWindow)
            window->applyWorkspaceLayout(window->workspaceLayout());
        if (App::preferences().showStartupAssistant)
            window->showStartupAssistant();
    }
    // The launch check, quietly: it says nothing when there is no update, and
    // Help ▸ Update Available is what shows the answer afterwards.
    if (App::preferences().checkForUpdatesOnLaunch)
        AppDialogs::checkForUpdates(
            window, [window](const QString &url) { return window->openUrl(url); },
            /*quiet=*/true);

    return app.exec();
}

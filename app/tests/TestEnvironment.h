#pragma once

#include <QByteArray>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QtEnvironmentVariables>

// The environment `app/tests/CMakeLists.txt` hands every test in its `ENVIRONMENT`
// property, applied by the test to itself so that a bare
// `./build/app/tests/tst_window <case>` behaves the way the `ctest` run does
// (JAN-544).
//
// Running one case by name is the standard way to iterate — the alternative is
// paying four minutes for the whole of `tst_window` to see one assertion — and
// without this it failed in the worst available way. An agent run has neither
// `WAYLAND_DISPLAY` nor `DISPLAY`, so Qt cannot pick a platform plugin and
// `QApplication`'s constructor calls `qFatal`. That aborts *before* QTestLib
// has printed its `********* Start testing` banner, so the entire output of the
// run is exit status 134 and not one line of text — which reads exactly like
// "the change under test crashed the window". It cost JAN-509 two runs, the
// second of which nearly took it as evidence against a correct change.
//
// This is the application's own JAN-474 fault, one layer down: `pagedesigner
// --version` died the same way, with the same empty 134, until
// `platformForWindowlessOptions` in `app/src/main.cpp` defaulted the plugin for
// it. Its closing note is the rule followed here — *"only ever a fallback,
// never an override"* — and the half it got right that a note in `docs/` cannot
// is that the caller stops having to know.
//
// Four things worth knowing before changing any of it:
//
//  * **`initMain()` is Qt's own hook for exactly this.** `QTEST_MAIN` calls it
//    before it constructs the `QApplication` — see `QTEST_MAIN_WRAPPER` in
//    `qtest.h`, and the comment above it saying so — and that is the last
//    moment at which `QT_QPA_PLATFORM` can still be read. `tst_window` writes
//    its own `main()` (app/tests/window/main.cpp) and calls `adopt()` as its
//    first statement, which is the same position.
//  * **Only where the caller has said nothing.** `QT_QPA_PLATFORM=wayland
//    ./build/app/tests/tst_readout …` still means wayland, and a run that has a
//    display keeps it: the whole value of `tst_readout` is that the same gesture
//    is *also* driven on Jan's live session, because this suite has shipped a
//    fault that passed offscreen for weeks (JAN-218's menu bar). A default that
//    could not be overridden would be a worse bug than the one it fixes.
//  * **The theme file can be defaulted too**, which was not obvious when the
//    card was raised: the path is build-tree-specific, but `PAGEDESIGNER_BINARY_DIR`
//    already carries this build tree's `app/tests` and `PAGEDESIGNER_TEST_NAME`
//    the test's own name, so the default here is byte-for-byte the path the
//    `ENVIRONMENT` property sets. This half matters more than the platform
//    plugin does: without it, a test that picks a colour scheme writes the
//    Appearance choice of every "just a..." window on the machine the run is on
//    (JAN-309, app/src/app/SuiteTheme.h) — silently, and on Jan's own desktop.
//  * **It is a default and not the registration.** `ctest` still sets all three
//    itself, so a test that stopped calling `adopt()` would keep passing under
//    `ctest` and only break by hand. `app/tests/CMakeLists.txt` is still where
//    the environment is *decided*; this is where a bare run picks it up — and
//    `tests/bare-test-invocation-test.sh` (`ctest -R bare-test-invocation`) is
//    the run that asks by hand, so that "only break by hand" is still caught.
namespace TestEnvironment {

/** Set @a name to @a value unless this process was given it already.
 *
 *  Empty counts as not given, which is `qEnvironmentVariableIsEmpty` rather
 *  than `…IsSet`: `DISPLAY=` is not a display and `QT_QPA_PLATFORM=` is not a
 *  platform plugin, and a harness that exports an empty one is the case that
 *  would otherwise get the abort this header exists to stop. */
inline void offerDefault(const char *name, const QByteArray &value)
{
    if (qEnvironmentVariableIsEmpty(name))
        qputenv(name, value);
}

/** The `ctest` environment, for a run that was not given one. */
inline void adopt()
{
    // Offscreen only where the run has no display to lose -- the same two
    // variables, asked the same way and for the same reason, as
    // `platformForWindowlessOptions` in app/src/main.cpp (JAN-474).
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
        && qEnvironmentVariableIsEmpty("DISPLAY")) {
        offerDefault("QT_QPA_PLATFORM", "offscreen");
    }
    offerDefault("QT_LOGGING_RULES", "qt.qpa.*=false");
    offerDefault("JUSTA_THEME_FILE",
                 PAGEDESIGNER_BINARY_DIR "/suite-theme/" PAGEDESIGNER_TEST_NAME ".json");
#ifdef Q_OS_WIN
    // On Windows the preferences are in the registry, under the same key for
    // a test as for the person running it, and the XDG variables the tests
    // set do not move them: `TestApp::init()` clearing its settings would
    // clear theirs. So the suite keeps them in a file of its own in the build
    // tree, as it does on Linux (JAN-1145).
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       QStringLiteral(PAGEDESIGNER_BINARY_DIR "/settings/" PAGEDESIGNER_TEST_NAME));
#endif
}

/** Whether @a path, one of the application's data paths, is inside the
 *  scratch directory @a dir that a case pointed XDG_DATA_HOME at.
 *
 *  Windows reads no XDG_DATA_HOME. There a suite that needs this runs in
 *  QStandardPaths' test mode, and its scratch is that `qttest` tree beside the
 *  person's own, emptied here so that a case starts as clean as it would in a
 *  new QTemporaryDir (JAN-1145). */
inline bool dataInScratch(const QString &path, const QString &dir)
{
#ifdef Q_OS_WIN
    Q_UNUSED(dir);
    for (const auto location : {QStandardPaths::GenericDataLocation,
                                QStandardPaths::AppDataLocation}) {
        const QString root = QStandardPaths::writableLocation(location);
        if (root.contains(QLatin1String("/qttest")))
            QDir(root).removeRecursively();
    }
    return path.contains(QLatin1String("/qttest"));
#else
    return path.startsWith(dir);
#endif
}

} // namespace TestEnvironment

/** `initMain()` for a test that takes `QTEST_MAIN`'s. Written into the class
 *  immediately after `Q_OBJECT`, where the `private slots:` that follows puts
 *  the access specifier back; `public` is not decoration, it is where Qt calls
 *  this from. */
#define PAGEDESIGNER_TEST_ENVIRONMENT \
public: \
    static void initMain() { TestEnvironment::adopt(); }

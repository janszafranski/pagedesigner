// `tst_window`'s entry point.
//
// What QTEST_MAIN expands to -- a QApplication at 96 dpi and QTest::qExec --
// except that it is one qExec per registered row group rather than one test
// object, because the suite is one `QObject` per row (JAN-714; the why is in
// app/tests/window/WindowSuite.h).
//
// One known limit of several test objects in one binary: `-o <file>` is written
// once per group, so the last group wins. `ctest` runs this unadorned and reads
// the exit status, which is the sum of the failures.
#include "../TestEnvironment.h"
#include "WindowSuite.h"

#include <QApplication>
#include <QStandardPaths>
#include <QTest>

int main(int argc, char *argv[])
{
    // Before the QApplication, because QT_QPA_PLATFORM is read in its
    // constructor and a run with no display aborts there with nothing printed
    // (JAN-544). This is the position QTEST_MAIN gives initMain().
    TestEnvironment::adopt();
#ifdef Q_OS_WIN
    // The data directory follows no XDG_DATA_HOME here, so the window's
    // templates, kits and versions go to QStandardPaths' own test tree and
    // not the person's (TestEnvironment::dataInScratch, JAN-1145).
    QStandardPaths::setTestModeEnabled(true);
#endif

    QApplication app(argc, argv);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    QTEST_SET_MAIN_SOURCE_PATH
    return WindowSuite::run(argc, argv);
}

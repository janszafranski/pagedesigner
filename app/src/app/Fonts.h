#pragma once

#include <QString>
#include <QStringList>

// The bundled typefaces — `assets/fonts/`, compiled in and registered with
// QFontDatabase before the first window is built.
//
// docs/CARRY-OVER.md §1 carries them over from the Python PAGEdesigner, where
// `install.sh` copies them into the session font directory. They are here for
// the same reason **just a... GRAPHICartist** compiles its own set in: a
// publication is not portable if its type is not. A `.pagc` carries a family
// *name*, so a poster set in Bebas Neue on one machine is set in whatever the
// fallback is on a machine without it — the line breaks move, the layout
// reflows, and nothing says why. A face inside the binary is a font picker
// that means the same thing everywhere.
//
// 64 files, every one OFL-1.1 or Apache-2.0, credited in
// `assets/fonts/README.txt` and in docs/THIRD-PARTY.md. No commercial face is
// included.
//
// The installer *also* copies them into the session font directory, so the
// rest of the collection and every other program on the machine see them too.
// That is a separate thing from this: this is what makes the application work
// before anything has been installed at all.
namespace App {
namespace Fonts {

/** Register every face in `:/assets/fonts/` with QFontDatabase.
 *
 *  Call once, from `main()`, **before** a MainWindow exists: the Fonts panel
 *  and every family drop-down are filled from `QFontDatabase::families()` as
 *  they are built, and a face registered after that is simply not in the
 *  list.
 *
 *  @returns how many files were registered. A face Qt refuses is reported on
 *  stderr and skipped — a font that will not load is a reason to start
 *  without it, never a reason not to start. */
int loadBundled();

/** The families the last `loadBundled()` added, sorted and de-duplicated: two
 *  files of one family (Poppins Regular and Bold) are one entry. Empty before
 *  it has run. */
QStringList bundledFamilies();

/** True when @a family is one of ours — what the Fonts panel badges and what
 *  Collect for Output need not go looking for on disk. */
bool isBundled(const QString &family);

/** Where the installer puts a copy for the rest of the desktop. Public so
 *  Options can show it and so the installer's `--where` and this agree about
 *  one path rather than two. */
QString sessionFontDirectory();

} // namespace Fonts
} // namespace App

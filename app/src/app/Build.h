#pragma once

#include <QString>

// Which of the two PAGEdesigners this is.
//
// Jan has two applications installed under one name. The Python one
// (`~/.local/share/pagecreator/pagecreator.py`, version 1.49-00) and this one
// share the menu name, the icon family, the mime family and — deliberately,
// docs/CARRY-OVER.md §4 — the QSettings organisation and application, so the
// settings file is literally the same file. Measured 11 December 2026: nothing
// on screen told them apart. Both window titles read
// `<file> — just a... PAGEdesigner`, differing only in where they put the
// modified marker, and `--version` printed nothing at all because it crashed
// (JAN-474).
//
// That is a reporting trap before it is a cosmetic one: "it looks like the old
// one" cannot be answered if neither window says which one it is, and Jan's own
// documents still open in the Python app, so he reaches it by the ordinary
// route of double-clicking his own work.
//
// So the strings that say which build is running live here, in one place,
// rather than being spelled out at each of the four surfaces that need them.
// `install.sh` already makes the same distinction for the menu entry — its
// `LABEL_REBUILD`, the "(rebuild)" suffix it applies unless `--replace` — and
// this is the running window learning what the installer already knew.
namespace App {
namespace Build {

/** The bare product name, with no variant marker: `just a... PAGEdesigner`.
 *
 *  This is a published string and not branding to be tidied: it is what
 *  `install.sh` calls `LABEL_PLAIN`, and the Python app's own `APP` constant.
 *  The `.pagc` producer field is *not* this — `doc/PagcFile.cpp` keeps its own
 *  `kAppName`, because a document's record of what wrote it is a format
 *  promise and must not move when a window label does. */
QString plainName();

/** What this build calls itself where a person reads it — the window title,
 *  the About box, a message box with nowhere else to say it.
 *
 *  `just a... PAGEdesigner (rebuild)`, matching the menu entry `install.sh`
 *  writes by default, so the window and the launcher agree.
 *
 *  The marker is compiled in rather than read back from the installed desktop
 *  entry, which is the other way it could be done. Two reasons: a build tree
 *  that was never installed has no entry to read, and this binary *is* the
 *  rebuild whatever the menu says about it. `install.sh --replace` is the one
 *  case where the two disagree — it takes the plain name for the menu and
 *  hides the Python entry — and in that mode there is no second app on the
 *  menu to be confused with, so the window naming itself costs nothing.
 *
 *  When the rebuild takes over for good, the suffix comes off here, once.
 *  That is the task docs/CARRY-OVER.md §5 describes, and it is not this
 *  one. */
QString displayName();

/** The implementation, for the About box: `C++17 and Qt 6`, against the
 *  Python app's PySide6. The one fact about this build that is true however it
 *  was installed and whatever the menu entry was labelled. */
QString variant();

/** `2.612-03 (rebuild)` — what `--version` prints after the application name,
 *  and what `QCoreApplication::setApplicationVersion` is given.
 *
 *  The version numbers already differ between the two builds (1.49-00 against
 *  2.612-03), but a number only tells them apart if you know which series is
 *  which, and the Python app has no `--version` to ask. The marker is there so
 *  the answer does not depend on knowing that. */
QString versionWithVariant();

} // namespace Build
} // namespace App

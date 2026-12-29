#pragma once

#include <QString>

// The name this application calls itself where a person reads it.
//
// Jan had two applications installed under one name. The Python one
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
// The answer was a "rebuild" marker on every surface. Once the Python entry
// was hidden and this became the only PAGEdesigner Jan opens, the marker had
// nothing left to tell apart, and Jan asked for it to go (JAN-1114). The name
// still lives here, once, so that the title bar, the About box and the menu
// entry `install.sh` writes cannot drift apart.

namespace App {
namespace Build {

/** The product name, `just a... PAGEdesigner` — the window title, the About
 *  box, a message box with nowhere else to say it.
 *
 *  This is a published string and not branding to be tidied: it is what
 *  `install.sh` calls `LABEL_PLAIN`, and the Python app's own `APP` constant.
 *  The `.pagc` producer field is *not* this — `doc/PagcFile.cpp` keeps its own
 *  `kAppName`, because a document's record of what wrote it is a format
 *  promise and must not move when a window label does. */
QString plainName();

/** The implementation, for the About box: `C++17 and Qt 6`, against the
 *  Python app's PySide6. The one fact about this build that is true however it
 *  was installed and whatever the menu entry was labelled. */
QString variant();

} // namespace Build
} // namespace App

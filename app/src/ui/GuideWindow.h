#pragma once

#include "../app/Collection.h"

#include <functional>

class QWidget;

// Help ▸ User Guide and Help ▸ Quick Start Guide, in a window of the
// application's own (JAN-980, All-2).
//
// The guides used to be handed to the desktop with QDesktopServices, which on
// Jan's desktop returns true and opens nothing (JAN-196, JAN-197) — so the two
// Help items he opens most were the two that did nothing. The guide is now read
// in a QTextBrowser from its HTML form (`docs/guide/*.html`, which `install.sh`
// installs beside the PDF), in a window with Back, Contents, a zoom, Print…,
// Full Screen and Close, and the Python suite's keys for them (JAN-740): Esc or
// Ctrl+W closes, Ctrl+P prints, F11 fills the screen, Ctrl+- / Ctrl++ zoom and
// Ctrl+0 goes back to 100%. Open as PDF hands the typeset copy to the desktop's
// own viewer through App::Collection::openExternal, for whoever wants it.
//
// The window is **not modal**: the guide is read beside the publication it is
// about, and nothing waits on it.
namespace GuideWindow {

/** Open @a guide, or raise the one already open — one window per guide, so
 *  pressing F1 twice does not stack two manuals. @a parent is the window it
 *  belongs to; the guide is a top-level window of its own, parented only so it
 *  goes when that does.
 *
 *  @a openExternal is what Open as PDF and the guide's web links are handed
 *  to — MainWindow::openUrl, which reports a failure itself; a seam, so a test
 *  can drive the button without a viewer appearing on the build machine.
 *
 *  @returns false when there is no HTML copy of the guide anywhere
 *  App::Collection looks; the caller then falls back to the PDF or the web. */
bool open(App::Collection::Guide guide, QWidget *parent,
          const std::function<bool(const QString &)> &openExternal);

/** The window's title, e.g. “just a… PAGEdesigner — User Guide”. Public for
 *  the tests, which find the window by it. */
QString title(App::Collection::Guide guide);

} // namespace GuideWindow

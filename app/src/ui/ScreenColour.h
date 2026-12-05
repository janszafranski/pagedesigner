#pragma once

#include <QColor>
#include <QString>

// The eyedropper: one colour, sampled off the screen.
//
// A layout application samples a colour off a logo or a photograph constantly,
// and the Python application offers it twice over — in the colour button's
// popup menu and as a button pushed into the colour dialog itself. This is
// that affordance (docs/PYTHON-GAP-AUDIT.md G6), and it is deliberately one
// function rather than a widget: the Colour Selector and the Colour panel both
// want it, and neither wants to know which of the two routes below ran.
//
// **Two routes, because one of them cannot work everywhere.**
//
//   * **The desktop portal**, on Wayland. A Wayland client cannot read another
//     client's pixels — that is the protocol's design and not a gap in it, so
//     `QScreen::grabWindow` on a foreign surface returns nothing there. The
//     session's portal is the sanctioned way in:
//     `org.freedesktop.portal.Screenshot.PickColor`, which arrived in version
//     2 of that interface and hands back one sRGB triple. The compositor draws
//     the picker, so it is the compositor's own — on Jan's Hyprland session
//     `xdg-desktop-portal-hyprland` runs `hyprpicker` for it.
//   * **A grab and a crosshair**, everywhere else. `QScreen::grabWindow(0)`
//     per screen, a frameless overlay showing that frozen snapshot, and the
//     colour under the click read out of the snapshot rather than off the live
//     screen — so what was sampled is what was shown.
//
// Where neither route is available the feature says so: `isSupported()` is
// false, `unavailable()` is the sentence explaining which reason it is, and the
// buttons that offer it are disabled with that sentence on them. A screen
// picker that silently yields black is worse than no screen picker, so `pick()`
// returns an **invalid** QColor on cancel or failure and every caller has to
// ask `isValid()`.
namespace ScreenColour {

/** Whether this session can sample a colour from the screen at all: a Wayland
 *  session needs a portal with the colour picker, anything else needs a screen
 *  that can be read. Answered once and remembered — neither fact changes
 *  inside a session. */
bool isSupported();

/** Why it is not available, as a sentence for a tooltip. Empty when it is. */
QString unavailable();

/** Sample one colour. Blocks until the user picks or cancels, and returns an
 *  invalid colour for a cancel, for a portal that refused, and for a build or
 *  a session that cannot do it — never a colour the user did not choose.
 *
 *  It takes no parent: the picker covers every screen on both routes and takes
 *  the input for itself, so there is no window for it to belong to. */
QColor pick();

} // namespace ScreenColour

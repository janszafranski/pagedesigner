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
// **The page first, always.** Picking a colour off the page PAGEdesigner is
// showing is what the button is mostly for, and it needs no screen at all: the
// window is rendered into a picture (`QWidget::grab`), shown frozen under a
// crosshair as a popup over itself, and the colour read out of that picture.
// That works on every platform and every Wayland session, portal or none
// (JAN-1036: Jan's Hyprland session had no Screenshot portal, and the button
// was disabled outright).
//
// **Other windows, where the session allows it.**
//
//   * **The desktop portal**, on Wayland. A Wayland client cannot read another
//     client's pixels — that is the protocol's design and not a gap in it. The
//     session's portal is the sanctioned way in:
//     `org.freedesktop.portal.Screenshot.PickColor`, which arrived in version
//     2 of that interface and hands back one sRGB triple.
//   * **`hyprpicker`**, on Wayland, where there is no such portal and the
//     program is installed. It is what `xdg-desktop-portal-hyprland` runs for
//     PickColor anyway.
//   * **A grab and a crosshair**, everywhere else. `QScreen::grabWindow(0)`
//     per screen, a frameless overlay showing that frozen snapshot, and the
//     colour under the click read out of the snapshot rather than off the live
//     screen — so what was sampled is what was shown. The page is on the
//     screen, so this route replaces the page route rather than following it.
//
// On Wayland the page picker comes up first and Space hands over to the
// portal or `hyprpicker`. Where neither exists the banner and the tooltip say
// so in plain words — `otherWindows()` is that sentence. `pick()` returns an
// **invalid** QColor on cancel or failure, never black, and every caller has
// to ask `isValid()`.
namespace ScreenColour {

/** Why colours cannot be picked from other windows in this session, as a
 *  sentence; empty where they can. Answered once and remembered. */
QString otherWindows();

/** The sentence for the button that offers the picker. */
QString tooltip();

/** Sample one colour. Blocks until the user picks or cancels, and returns an
 *  invalid colour for a cancel and for a picker that refused — never a colour
 *  the user did not choose.
 *
 *  It takes no parent: it finds the main window the active window belongs to
 *  and pictures that, so a dialog over the page samples the page. */
QColor pick();

} // namespace ScreenColour

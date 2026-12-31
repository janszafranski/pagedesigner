#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPalette>
#include <QString>

class QMenu;
class QMenuBar;
class QWidget;

namespace SuiteTheme {
class Follower;
}

// Jan's desktop scheme, read from the file the desktop actually writes.
//
// Ported from the suite's `desktop theme kit` (`apps/pagecreator/pagecreator.py`
// lines 55–630 in `just-a-collection-of-apps` at `aa94d58`; the measurements are
// JAN-206's and the role mapping is JAN-208's).
//
// **Why not the portal.** Qt consults one setting for light/dark —
// `org.freedesktop.appearance color-scheme` over the XDG portal — and in Jan's
// session that setting says "no preference" (uint32 0). So a Qt app in his
// session gets Fusion grey, and `Tokens::followPalette()` (JAN-176), which asks
// QPalette what polarity it is, asks a palette that never knew. That is the
// whole of JAN-206 and it is why this file exists.
//
// So the palette is built from `~/.local/state/caelestia/scheme.json`: 110
// Material You roles that caelestia and matugen regenerate from Jan's
// wallpaper. Reading it gets the polarity *and* his real colours in one move,
// instead of a second hand-maintained dark stylesheet.
//
// The portal is still honoured, through QStyleHints::colorSchemeChanged — that
// is the path that works on Windows, macOS and any desktop which publishes the
// setting, so this follows "windows dark" there without the file existing.
//
// **How it reaches the window.** This repository already owns every surface
// through `spec/tokens.json` and `app/app.qss`'s `@token` substitution, so the
// scheme is fed in as a *token override layer* (`Tokens::setOverrides`) rather
// than as a second colour system beside the first. One source of truth: the
// stylesheet, `Icons`, and every `Tokens::colour()` call site in the
// application follow the scheme together, and the document-content tokens —
// guides, handles, nodes, marks, the page itself — are deliberately *not* in the
// override, because they are the work rather than the window. Flatten the
// window, never the work (spec R10).
//
// **Where the choice is kept.** Not here, and not ours alone: the Follow
// desktop / Light / Dark *mode* is one setting for the whole collection, in
// `~/.local/share/justapps/theme.json` — see `SuiteTheme.h` for the file, and
// JAN-256 for the decision. This file is what a mode means and what a window
// does about it; that one is where it is written down and how a scheme picked
// in another "just a..." window reaches this one.
namespace DesktopTheme {

/** Follow the desktop, or override it. Auto is the default and the point:
 *  automatic is not something Jan should have to go and find. */
enum class Mode {
    Auto,
    Light,
    Dark,
};

/** 'auto' / 'light' / 'dark', and back. The strings are the suite's, because
 *  the saved file is shared with it — `SuiteTheme.h`, and this is the only
 *  place a mode is ever spelled for that file. */
QString modeKey(Mode mode);
Mode modeFromKey(const QString &key, Mode fallback = Mode::Auto);
QString modeLabel(Mode mode);

/** The `theme` preference's spelling of a mode, and back: "system", "light" or
 *  "dark" (§14.26's Appearance page).
 *
 *  A second vocabulary for the same three values, which is not something to be
 *  pleased about — but the preference is the key Jan's `PAGEdesigner.conf`
 *  already has and renaming it would lose his setting (docs/CARRY-OVER.md §4,
 *  JAN-279). "system" ⇄ `auto` is the whole of the mapping and it is the half
 *  that can go wrong silently: "system" written into the shared file would read
 *  as nonsense to the other seven applications, which fall back to `auto`. */
QString preferenceKey(Mode mode);
Mode modeFromPreference(const QString &key);

/** The file the desktop writes its live scheme into.
 *
 *  `JUSTA_SCHEME_FILE` points it somewhere else, which is how the theme guard
 *  drives it from a fixture and how a light scheme can be tried on without
 *  anybody touching Jan's desktop settings. */
QString schemePath();

/** A desktop scheme: Material You role name → colour. Empty when there is no
 *  such file, it is not JSON, or it carries no colours — every one of which is
 *  an ordinary situation on another machine rather than a fault. */
struct Scheme {
    QHash<QString, QColor> roles;
    /** 'light' or 'dark' when the file states one, else empty. Advisory: the
     *  polarity actually used is measured off the window colour. */
    QString statedMode;

    bool isEmpty() const { return roles.isEmpty(); }
};

Scheme readScheme(const QString &path = QString());

/** 'dark' or 'light' for a window colour — by lightness, never by a name.
 *
 *  A scheme called catppuccin-mocha is not dark because of what it is called;
 *  it is dark because its background is `#000000`. */
bool isDark(const QColor &window);

/** The window background the desktop's own colour files declare, read from
 *  @a configHome — or from `$XDG_CONFIG_HOME` when that is empty, which is how
 *  the application calls them. Invalid when the file is absent or says nothing.
 *
 *  These are the second and third rungs of `resolve()`'s chain, below the
 *  portal, and they are exposed for one reason: **on Jan's own desktop both of
 *  them returned nothing, and nothing in the chain could then contradict the
 *  dark default** (JAN-469). His `gtk.css` is an `@import` the reader did not
 *  follow, and his `kdeglobals` states its colours in hex the reader rejected.
 *  A guard that only drives `resolve()` cannot tell "this desktop is dark" from
 *  "this desktop was unreadable, and dark is the default" — those were
 *  byte-identical renders for a week — so the two readers are pinned against
 *  fixtures directly, including a light one that has to come back light.
 *
 *  The @a configHome argument rather than `qputenv` is deliberate: `tst_theme`
 *  builds a real window under Jan's own style, and `XDG_CONFIG_HOME` is where
 *  the platform theme reads `kdeglobals` and fontconfig reads its user
 *  configuration from, so moving it for the run would change what that window
 *  is painted and typeset with in order to relocate a fixture. */
QColor gtkWindowBackground(const QString &configHome = QString());
QColor kdeWindowBackground(const QString &configHome = QString());

/** A QPalette built from @a scheme, or an invalid-Window palette when the
 *  scheme carries no window colour — the one role the rest is hung off. */
QPalette paletteFromScheme(const Scheme &scheme, bool *ok = nullptr);

/** @a col turned over about mid-grey: its CIE L* becomes `100 - L*`, and its
 *  hue and colourfulness (a*, b*) are left exactly where they were.
 *
 *  Only for an explicit Light/Dark override the scheme on disk cannot answer —
 *  Jan asking for a dark app on a light desktop. Doing it uniformly to every
 *  role is the point: mirroring lightness mirrors luminance, so a contrast pair
 *  the scheme designed (primary against onPrimary) stays a contrast pair
 *  instead of being replaced by a colour this file invented.
 *
 *  **In L\*a\*b\* and not in HSL** (JAN-461). HSL's `S` is not a colourfulness:
 *  it is a fraction of the room left at that lightness, so the same `S` means
 *  something different at each end of the range. Jan's accent is a pale
 *  periwinkle, `#c2c1ff`, and a pale tint is `S` at or near the maximum — which
 *  on the dark side of the turn is a *fully saturated* deep colour. Mirroring
 *  it in HSL gave `#00003e`: the right hue, the right chroma in bytes, and to
 *  the eye a black. That was his light window's selection colour, its focus
 *  ring, its checked tool and half its icons — "black bits I assume are carried
 *  over from the dark mode", and he was right about where they came from. The
 *  same turn in L\*a\*b\* lands on `#252c5d`, which is a navy and reads as one.
 *
 *  A neutral is unaffected either way, so the chrome this mostly feeds — the
 *  grey ladder — moves by two or three values at most. */
QColor mirror(const QColor &col);
QPalette mirrorPalette(const QPalette &pal);

/** What the suite should wear. @a source says which input answered, for
 *  `describe()` and for the guard's report. */
struct Resolved {
    QPalette palette;
    /** False means "leave Qt's palette alone": nothing on this machine had an
     *  opinion, and inventing one would be worse than the platform default. */
    bool havePalette = false;
    bool dark = true;
    QString source;
};

Resolved resolve(Mode mode);

/** The chrome token overrides @a pal implies — what `Tokens::setOverrides` is
 *  handed. Exposed so the flat guard can measure the ladder it produces
 *  without building a window. */
QHash<QString, QColor> overridesFor(const QPalette &pal);

/** The mode in force before any menu choice. `PAGEDESIGNER_THEME` or
 *  `JUSTA_THEME` wins for one launch; otherwise the collection's shared
 *  `theme.json`, which is where the mode lives (`SuiteTheme.h`); otherwise our
 *  own `theme` preference, which is that file's shadow and all a machine with
 *  no suite installed has; otherwise Auto, because following the desktop is the
 *  default. */
Mode mode();

/** Set it, and remember it in both the places it belongs: the collection's
 *  shared `theme.json`, which moves the other seven applications, and the
 *  `theme` preference, which is read on a machine where that file does not
 *  exist. Repaints an open window rather than waiting for the next launch. */
void setMode(Mode mode);

/** Says so whenever the mode in force changes, *including* a change made in
 *  this process.
 *
 *  `SuiteTheme::Follower::modeChanged` deliberately stays quiet for a write
 *  this process made — it has to, or picking Dark here would come back through
 *  the watcher as somebody else picking Dark and the two would chase each
 *  other. That is right for anything which *reacts* to the mode and wrong for
 *  anything which *displays* it: a control showing the mode needs both halves
 *  or it sits in the corner of the window naming a mode the window has already
 *  left. `appearanceMenu` papers over the gap by re-reading on `aboutToShow`,
 *  which a menu can do because it is only ever seen while opening; a button on
 *  the menu bar is on screen the whole time and cannot.
 *
 *  Connect to this *and* to the Follower's signal to catch both directions. */
class Notifier : public QObject
{
    Q_OBJECT

Q_SIGNALS:
    void modeChanged(Mode mode);
};

/** The notifier, created on first use. Null only before there is a
 *  QApplication, like everything else parented to it here. */
Notifier *notifier();

/** Follow the desktop from now on, and keep following it — and follow the
 *  collection's shared mode file too, so a scheme picked in another "just a..."
 *  window reaches this one. Call once, before any window. Idempotent; both
 *  followers are parented to the application. */
void install();

/** The chrome text size, `--type-base`, onto the running QApplication.
 *
 *  Here rather than one `QApplication::setFont` in `main`, because JAN-218's
 *  fault has a twin in the font table and this is where that fight is fought.
 *  Qt keeps a **second, per-class font table** which a platform theme fills
 *  from the desktop's own settings, and which beats the application's default
 *  font for every widget of that class. Jan's session runs
 *  `QT_QPA_PLATFORMTHEME=kde`, so `QApplication::font("QMenuBar")` came back
 *  as his desktop's 10pt menu font while `QApplication::font()` held the 14px
 *  the spec asks for. Measured: the menu bar's lettering did not move when
 *  `--type-base` did, nor when the interface scale did — and under Fusion, the
 *  style every offscreen render used to shoot, it moved correctly. The same
 *  shape of bug as the menu bar's palette, one table over.
 *
 *  **And the table is rebuilt every time a stylesheet is set**, which is why
 *  this cannot be called once and forgotten: `QApplication::setStyleSheet`
 *  re-initialises it from the platform theme, so a call before the sheet is
 *  undone by the sheet. `restyle()` calls this immediately after every
 *  `setStyleSheet` it does, which is also every wallpaper change.
 *
 *  Only the *size* of each class font is restated. A desktop that sets a
 *  different face for its menus than for its labels is making a typeface
 *  decision; this is the spec saying how big chrome text is.
 *
 *  A class font still sits below an explicit `setFont` on a widget or an item,
 *  which is the whole reason it is done this way round rather than as a
 *  `font-size` in `app.qss`: a stylesheet rule would outrank the font pickers'
 *  own previews and the Character panel's, and those are showing you a
 *  typeface at a size they chose (docs/DESIGN-TOKENS.md §4). */
void applyChromeFont();

/** Set the application sheet again from `Tokens::stylesheet()`, through the
 *  follower when there is one so its palette passes and menu-bar restating run
 *  too. For glass going on or off (JAN-1129), which changes the sheet without
 *  changing the scheme. */
void restyle();

/** The shared file's follower, created on first use. Null only before there is
 *  a QApplication.
 *
 *  Public so a test can drive it with `check()` rather than waiting on a
 *  QFileSystemWatcher, which is not synchronous — a test that waited on one
 *  would be a test that sometimes waits forever. */
SuiteTheme::Follower *shared();

/** One line: which mode is in force, what it resolved to, and from where — so
 *  "it is still grey" can be read off the menu instead of out of a debugger. */
QString describe();

/** A Follow desktop / Light / Dark submenu, already wired. Returned rather than
 *  inserted, so the caller puts it where its own menus make sense. */
QMenu *appearanceMenu(QWidget *parent);

/** The same three modes as one button, for the far end of the menu bar: it
 *  shows the mode in force and a click advances to the next (JAN-461).
 *
 *  View ▸ Appearance already sets the mode and keeps doing so — this is not a
 *  second way to decide, it is the same `setMode()` with a shorter path to it.
 *  It exists because trying a scheme on is an *iterative* act: Jan's reason for
 *  asking was to see the window in light, which means light, dark, light again,
 *  and three menu levels each time is three levels too many.
 *
 *  Like the menu, it re-reads the mode when another "just a..." window sets it,
 *  so the button cannot sit there naming a mode the window is no longer in. */
QWidget *appearanceToggle(QWidget *parent);

/** The window's menu bar, on the ladder and following the scheme (JAN-218).
 *
 *  The one piece of chrome a third-party Qt style will take off you. Jan's
 *  style is `darkly` (via `QT_QPA_PLATFORMTHEME=kde`) and it polishes a
 *  **palette of its own** onto the bar `QMainWindow` builds — a whole palette,
 *  not one role — which beats the application's. Measured on his installed
 *  build in both schemes alike: `#1d2027` fill, `#c2c6d6` text, `#b0d281`
 *  highlight. Under Fusion the same bar follows the application palette
 *  correctly, which is why no offscreen render under Fusion ever caught it.
 *
 *  Two things to put back, and the order is load-bearing:
 *
 *   * **The sheet paints it.** Handing the bar the application palette back
 *     fixes the number and not the pixel — `darkly` does not read the palette
 *     for this bar's background and goes on painting `#1d2027` with the palette
 *     corrected under it. So the fill is stated, off the ladder.
 *   * **The palette carries the rest.** The highlight behind an open menu,
 *     disabled text, and the palette the drop-downs inherit. A sheet cannot say
 *     those without spelling out a colour per role.
 *
 *  Sheet first, then palette, and then *keep* it: Qt's stylesheet machinery
 *  saves the bar's palette before applying a sheet and restores the saved copy
 *  before applying the next one — and the copy it saved is the style's. Order
 *  alone is not sufficient, because the restore is a race the accent loses
 *  intermittently. So an event filter re-states the palette whenever it drifts.
 *
 *  **What this is worth in this application, measured rather than assumed.** The
 *  guard's own negative control (`tst_theme`, `theMenuBarFollowsTheScheme` with
 *  this function stubbed out) says the bar already follows the scheme without
 *  it — and the reason is worth writing down, because it is not the reason one
 *  would guess:
 *
 *   * `app/app.qss` has a `QMenuBar` rule, so the *fill* and the *ink* are the
 *     sheet's and Qt writes them back into the bar's palette. That is half of
 *     JAN-218 closed by a sheet this repository already had and the Python
 *     suite did not.
 *   * The accent is **not** closed by that. Measured on a plain QMainWindow
 *     under `darkly` with exactly that sheet in force: fill `#0d0d0d` ✓, ink
 *     `#e5e1e7` ✓, Highlight `#3daee9` ✗ against the scheme's `#c2c1ff`. (That
 *     fill reads `#1a1a1a` since JAN-511 floored the ladder's base; the ✓ was
 *     against L0 rather than against the literal.) A
 *     stylesheet cannot state Highlight without spelling out a colour per role.
 *   * What closes it here is `ui/ModernStyle` — the QProxyStyle under the
 *     stylesheet. A proxy does not pass `darkly`'s widget polish down to the
 *     bar, so the palette it would have pinned is never applied. Isolated by
 *     running the guard with the proxy disabled: Highlight came out `#3daee9`
 *     and the guard failed, which is what it is for.
 *
 *  So the accent is currently right by a side effect of the glyph style rather
 *  than by anybody's decision, and that is precisely why this function stays:
 *  it is the *stated* guarantee, it costs one setPalette per palette event, and
 *  it is what keeps the bar correct if `ModernStyle` is ever changed or
 *  dropped. The guard asserts the property on a real window; two independent
 *  mechanisms deliver it, and only one of them is on purpose. */
void applyToMenuBar(QMenuBar *bar);

} // namespace DesktopTheme

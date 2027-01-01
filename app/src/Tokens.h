#pragma once

#include <QColor>
#include <QHash>
#include <QString>

// spec/tokens.json, compiled into the binary.
//
// docs/DESIGN-TOKENS.md is the source of truth; tools/specgen generates the
// JSON from it. Nothing in the application writes a colour or a pixel size as
// a literal: if a token changes, the window changes on the next build with no
// C++ edit. Token names are written with their leading dashes in the document
// and without them here — `Tokens::colour("accent")` is `--accent`.
namespace Tokens {

enum class Theme {
    Light,
    Dark,
};

/** Load the compiled tokens. Returns false with @a error set when the resource
 *  is missing or malformed, which is a build fault and not something to
 *  paper over at run time. */
bool load(QString *error);

Theme theme();
void setTheme(Theme theme);
/** Follow the desktop: Dark when the palette's window colour is dark. */
void followPalette();

/** Jan's live desktop scheme, laid over the spec's two tables.
 *
 *  `app/src/app/DesktopTheme.h` is where these come from and why. The short
 *  version: the spec's colours are what PAGEdesigner looks like on a machine
 *  with nothing to follow, and the override is what it looks like on Jan's,
 *  whose wallpaper regenerates 110 Material You roles into
 *  `~/.local/state/caelestia/scheme.json`. Only **chrome** tokens are ever
 *  overridden — `--page`, the guides, the handles, the nodes and the marks keep
 *  the spec's values, because a publication must look the same here as it does
 *  on the printer's. Flatten the window, never the work (spec R10).
 *
 *  An override wins over both tables, so `colourNames()` is unaffected: a
 *  scheme cannot introduce a token the spec does not have, which is what keeps
 *  the "no token is unused, none is missing" test meaningful. */
void setOverrides(const QHash<QString, QColor> &overrides);
void clearOverrides();

/** The override in force, for the theme guard's report. Empty when the spec's
 *  own tables are what the window is wearing. */
QHash<QString, QColor> overrides();

/** The colour named @a name in the current theme, or an invalid QColor. */
QColor colour(const QString &name);

/** The metric named @a name, in logical pixels, or @a fallback.
 *
 *  Scaled by `scale()`. The spec states its metrics at 100% and §2 of
 *  docs/DESIGN-TOKENS.md is the table of what they become above it, so this is
 *  the one place the Accessibility page's interface scale is applied: every
 *  metric already in the window follows it with no per-widget arithmetic. */
int px(const QString &name, int fallback = 0);

/** The Accessibility page's interface scale — 1.0 is the spec's own numbers.
 *
 *  §14.26's `uiScale` preference, and the only route it has into a window.
 *  Clamped to the preference's own 1.0–2.0. Set it before the stylesheet is
 *  built and before the first window: a widget reads `px()` once, when it is
 *  constructed, so this is a launch-time decision and not a live one. */
void setScale(double scale);
double scale();

/** Replace the spec's own value for the metric @a name, before scaling.
 *
 *  For a preference that *is* a metric — §14.26's icon size is `--icon`, and a
 *  value in a config file that no widget reads is a dead control. Refuses a
 *  name the spec does not have, for the same reason `setOverrides` does: a
 *  preference re-states the vocabulary, it does not extend it. */
void setMetric(const QString &name, int px);

/** Every colour name in the spec, sorted — used by the stylesheet builder and
 *  by the test that proves no token is unused. */
QStringList colourNames();
QStringList metricNames();

/** The application stylesheet, with every `@token` reference in app.qss
 *  resolved against the current theme. */
QString stylesheet(QString *error = nullptr);

/** Glass (JAN-1129). While on, `stylesheet()` ends with `glassSheet()`: the
 *  main window's see-through layer, `app/glass.qss`. Off by default, and with
 *  it off `stylesheet()` is `app.qss` alone. Set by `MainWindow` when the
 *  desktop is frosting it; see `app/src/app/Glass.h`. */
void setGlass(bool glass);
bool glass();
QString glassSheet(QString *error = nullptr);

/** The pop-ups' half of glass (JAN-1152): while this and `glass()` are both on,
 *  `stylesheet()` ends with `popupGlassSheet()` as well, `app/glass-popups.qss`
 *  — the menus, combo lists and tooltips on their glass sheet. Set by
 *  `MainWindow` only when the desktop frosts pop-ups too. */
void setGlassPopups(bool glass);
bool glassPopups();
QString popupGlassSheet(QString *error = nullptr);

/** A §3.11 glass layer (`glass-sheet`, `--glass-desk`, …) in the current
 *  theme: its tint with the solidity as alpha. A token tint follows the live
 *  scheme like `colour()`. Invalid for a name the table does not have. Kept
 *  apart from `colour()`: nothing but the glass window reads these
 *  (JAN-1130). */
QColor glassColour(const QString &name);
QStringList glassNames();

} // namespace Tokens

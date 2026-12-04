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

/** The metric named @a name, in logical pixels, or @a fallback. */
int px(const QString &name, int fallback = 0);

/** Every colour name in the spec, sorted — used by the stylesheet builder and
 *  by the test that proves no token is unused. */
QStringList colourNames();
QStringList metricNames();

/** The application stylesheet, with every `@token` reference in app.qss
 *  resolved against the current theme. */
QString stylesheet(QString *error = nullptr);

} // namespace Tokens

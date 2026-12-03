#pragma once

#include <QIcon>
#include <QPixmap>
#include <QString>
#include <QStringList>

// The icon set from assets/icons/, compiled into the binary.
//
// tools/icongen draws all 396 from a geometry table (docs/ICONS.md), so there
// is no artwork file to licence and no Serif asset anywhere near this. Each
// one is a two-tone SVG whose colours are `var(--icon-base)` and
// `var(--icon-accent)`; the tone is substituted here against the current
// theme's tokens, which is why a theme change needs no second icon set.
namespace Icons {

enum class Tone {
    Normal,
    Active,
    Disabled,
};

/** True when @a id names an icon in the set. */
bool exists(const QString &id);

/** The first of @a candidates that exists, or an empty string. */
QString firstExisting(const QStringList &candidates);

QPixmap pixmap(const QString &id, int size, Tone tone = Tone::Normal);

/** @a id as a QIcon at the token icon size, with its on, active and disabled
 *  tones already in it. A missing icon returns a null QIcon rather than a
 *  question mark: a control with no icon shows its label, which is a better
 *  failure than a wall of placeholders. */
QIcon icon(const QString &id);

/** Forget the rendered pixmaps — the tones are baked into them, so a theme
 *  change has to re-render. */
void themeChanged();

/** Every icon id asked for that did not exist. The spec test reads this to
 *  prove the window names no icon the set does not have. */
QStringList missing();

} // namespace Icons

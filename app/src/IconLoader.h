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
    /** Full ink, on a surface that is still one of the ladder's rungs: a
     *  hovered button, a selected row, the selected tab of a Studio group. */
    Active,
    /** Knocked out of `--surface-active`, which is the live scheme's own
     *  `Highlight` and the one surface in the window that is not a rung
     *  (JAN-775). A checked tool is the only thing wearing it. */
    OnActive,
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
 *  failure than a wall of placeholders.
 *
 *  `QIcon::On` here is the **checked** state of a button, which §6's state
 *  matrix fills with `--surface-active`, so it carries the knocked-out tones.
 *  A widget whose "on" state is not that fill wants `tabIcon` instead. */
QIcon icon(const QString &id);

/** @a id for a control whose selected state is *not* a fill.
 *
 *  Qt spells "checked button" and "selected tab" with the same `QIcon::On`, and
 *  `app.qss` draws them on surfaces a whole polarity apart: a checked button is
 *  filled with `--surface-active`, while a selected tab is an underline, a
 *  full-ink label and the panel's own surface behind it. One QIcon cannot answer
 *  both — an `On` pixmap knocked out for the accent band is near-invisible on a
 *  white tab — so the tab strip asks for its own, where `On` is the full-ink
 *  `Tone::Active` the label beside it is also using. */
QIcon tabIcon(const QString &id);

/** Forget the rendered pixmaps — the tones are baked into them, so a theme
 *  change has to re-render. */
void themeChanged();

/** Every icon id asked for that did not exist. The spec test reads this to
 *  prove the window names no icon the set does not have. */
QStringList missing();

} // namespace Icons

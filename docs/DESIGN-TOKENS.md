# Design tokens

Our own token set for a **dense desktop publishing shell**. Nothing here is
sampled from a Serif product; the palette is built from scratch around a neutral
cool grey ramp and a single blue accent. See `docs/CLEAN-ROOM.md`.

The canonical machine-readable copy is **`spec/tokens.json`**, generated from
this document by `tools/specgen` (see §9). This markdown is the source of
truth; the JSON is a build output and is never hand-edited.

> **Shared with GRAPHICartist on purpose.** The grey ramp (§3.1), the accent and
> status colours (§3.2), the icon tones (§3.7), the type scale (§4) and the
> control metrics (§5.2) are deliberately identical to
> `~/src/graphicartist/docs/DESIGN-TOKENS.md`. The two applications ship in one
> collection and a person moving between them should not be made to re-learn how
> a spin box looks. Everything in §3.9 (press furniture) and §5.3 (regions) is
> this application's own, because a press sheet is not a drawing.
>
> JAN-336 moved the text-bearing rows of §5.2 — `--row`, `--field-h`,
> `--menu-row` and `--tab`, all to 28 — on a measurement of what chrome text
> actually is (see the end of §4). §5.2 is one of the shared blocks, so
> GRAPHICartist has to follow: JAN-337 carries it across. Until it has, the two
> documents disagree on those four rows and this is the one that was measured.

---

## 1. Principles

1. **Dense first — but dense is measured from the text, not guessed.** Chrome
   steals pixels from the page, and a DTP page is usually taller than the
   screen. Every row is as short as it can be while the text in it still has
   air: 28px menu rows, 26px toolbar buttons, 28px input controls. Until
   JAN-336 these were guessed against a chrome font the application never
   actually uses, so some were too small to fit the text and some were too
   small to bind at all; the rule is now stated as a measurement at the end of
   §4. We are
   explicitly not following touch-target guidance here; `P9` adds a Comfortable
   density mode that scales every metric token by 1.15.
2. **Two tones, no gradients.** Chrome is flat. Depth comes from 1px borders
   and one elevation shadow for floating things (flyouts, floating panels,
   popups). No bevels, no inner glows, no fake glass.
3. **The page is the only colourful thing.** Chrome is desaturated so the
   publication is never competing with the UI. The accent blue is reserved for
   selection, focus and active state — never decoration.
4. **The page is always paper.** `--page` is white in both themes. A dark-theme
   DTP app that darkens the page is lying about the output.
5. **One accent, one danger, and a fixed furniture palette.** Guides, bleed,
   margins, baselines and text-flow indicators each own one hue and never
   borrow the accent, because all of them can be on screen at once.
6. **Integer metrics only.** Every spacing and size token is a whole number of
   pixels at 100%, and every metric token is divisible by 2 so that 150%
   scaling lands on a half-pixel at worst, never a third.
7. **Document measurements are not tokens.** Millimetres, points and picas
   belong to the publication, not the theme. A token never carries a document
   unit; `--pasteboard-margin` is the one exception and it is stated in both.

---

## 2. Scale and High-DPI

All metric tokens are authored at **100% scale (1 logical px = 1 device px)**.

| Scale | Multiplier | Icon raster | Hairline border | Notes |
| --- | --- | --- | --- | --- |
| 100% | 1.00 | 16px | 1px | reference |
| 125% | 1.25 | 20px | 1px | metrics rounded to nearest even px |
| 150% | 1.50 | 24px | 2px | |
| 175% | 1.75 | 28px | 2px | |
| 200% | 2.00 | 32px | 2px | |

Rules:

- **Icons are SVG on a 16px grid** (`assets/icons/`), authored so every stroke
  sits on a half-integer coordinate with `stroke-width: 1`. At any integer or
  1.25/1.5 scale factor the strokes still land on pixel boundaries. See
  `docs/ICONS.md`.
- **Never scale a border.** Borders are drawn with the `--hairline` token,
  which resolves to `1px` below 150% and `2px` at and above it.
- **Round region metrics, don't scale them continuously.** Multiply the token
  by the scale factor, then round to the nearest even integer. `Tokens::px()`
  exposes this so no widget does it by hand.
- Chrome text is scaled by the platform font DPI; we set sizes in points for
  document text and pixels for chrome text and never mix the two in one widget.
- **Page rendering is independent of chrome scaling.** The canvas renders at
  `devicePixelRatio × zoom` from the publication's own geometry in points.
  Chrome scaling must never change where a 10pt baseline lands.

---

## 3. Colour

### 3.1 Grey ramp

One cool-grey ramp drives all chrome in both themes. The light theme walks it
upwards from `grey-050`; the dark theme walks it downwards from `grey-900`.

| Token | Hex |
| --- | --- |
| `--grey-000` | `#ffffff` |
| `--grey-025` | `#fafbfc` |
| `--grey-050` | `#f2f4f6` |
| `--grey-100` | `#e8ebee` |
| `--grey-150` | `#dde1e6` |
| `--grey-200` | `#ced4da` |
| `--grey-300` | `#b4bcc5` |
| `--grey-400` | `#929ca8` |
| `--grey-500` | `#737e8a` |
| `--grey-600` | `#5a646f` |
| `--grey-700` | `#434c55` |
| `--grey-800` | `#2f363d` |
| `--grey-850` | `#272d33` |
| `--grey-900` | `#1f242a` |
| `--grey-950` | `#14181c` |

### 3.2 Accent and status

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--accent` | `#2f6fd0` | `#5a9bf6` | selection, active tool, focus ring, checked toggle |
| `--accent-strong` | `#255ab0` | `#7cb2ff` | pressed accent surfaces |
| `--accent-hover` | `#2a66c2` | `#6ea7f8` | a filled control under the pointer |
| `--accent-press` | `#255ab0` | `#7cb2ff` | a filled control under the finger |
| `--accent-wash` | `#e4edfb` | `#1e3350` | accent-tinted backgrounds (selected rows) |
| `--danger` | `#c43b32` | `#f0736a` | destructive buttons, preflight errors |
| `--warn` | `#b4751a` | `#e3a447` | preflight warnings, validation |
| `--ok` | `#2f7d4f` | `#56b97c` | preflight pass, confirmation state |

### 3.3 Semantic surfaces — light theme

| Token | Value | Use |
| --- | --- | --- |
| `--surface-chrome` | `--grey-050` | menu bar, toolbars, dock background, status/hint bar |
| `--surface-panel` | `--grey-025` | Studio panel bodies |
| `--surface-field` | `--grey-000` | text inputs, spin boxes, galleries |
| `--surface-raised` | `--grey-000` | flyouts, popups, floating panels, menus |
| `--surface-sunken` | `--grey-100` | ruler troughs, tab strip background, slider tracks |
| `--surface-hover` | `#e9eef6` | hover on any chrome button |
| `--surface-active` | `--accent-wash` | checked / current state |

### 3.4 Semantic surfaces — dark theme

| Token | Value |
| --- | --- |
| `--surface-chrome` | `--grey-850` |
| `--surface-panel` | `--grey-800` |
| `--surface-field` | `--grey-900` |
| `--surface-raised` | `--grey-700` |
| `--surface-sunken` | `--grey-900` |
| `--surface-hover` | `#363e46` |
| `--surface-active` | `#24374f` |

### 3.5 Borders

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--border-strong` | `--grey-300` | `--grey-950` | region separators (toolbar/canvas, dock/canvas) |
| `--border` | `--grey-200` | `#1a1e23` | control outlines, panel edges |
| `--border-subtle` | `--grey-150` | `--grey-700` | internal dividers, table rules |
| `--border-focus` | `--accent` | `--accent` | 1px focus outline plus 2px offset halo |

### 3.6 Text

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--text` | `#1b2026` | `#e6eaee` | primary labels, menu items |
| `--text-muted` | `--grey-600` | `--grey-300` | secondary labels, units, hint bar |
| `--text-faint` | `--grey-400` | `--grey-500` | disabled, placeholders, ruler numerals |
| `--text-on-accent` | `#ffffff` | `#0d1217` | text on an accent fill |

### 3.7 Icon tones (two-tone)

Every icon has exactly two tones. Chrome icons inherit these:

| Token | Light | Dark | Role |
| --- | --- | --- | --- |
| `--icon-base` | `--grey-600` | `--grey-200` | the structural outline — the shape you read |
| `--icon-accent` | `#3d7ad6` | `#79aef8` | the one part that says *what this tool does* |
| `--icon-base-active` | `--accent-strong` | `#cfe2ff` | on a checked/active button |
| `--icon-accent-active` | `--accent` | `--accent` | |
| `--icon-disabled` | `--grey-300` | `--grey-600` | both tones collapse to this |

`--icon-base` is at least 4.5:1 against `--surface-chrome` in both themes, so an
icon stays legible with the accent tone dropped. High-contrast mode sets
`--icon-accent: var(--icon-base)`, which is why no two icons in the set may
differ *only* by where the accent sits (`docs/ICONS.md` §2 rule 6).

### 3.8 Page and pasteboard

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--page` | `--grey-000` | `--grey-000` | the publication page; always paper |
| `--page-shadow` | `rgba(0,0,0,.28)` | `rgba(0,0,0,.55)` | 3px offset, 8px blur under the page |
| `--pasteboard` | `#8d959e` | `#101316` | the area around the page |
| `--pasteboard-grid` | `#7d858e` | `#191d21` | 64px reference squares, off by default |
| `--spread-gutter` | `#b4bcc5` | `#2a3036` | the 1px seam between facing pages |
| `--page-inactive` | `#f0f1f3` | `#e8eaec` | the non-current page of a spread |

The grid, the baselines and the margin lines are drawn **on the page** and so do
not darken with the theme — `--page` is white in both, and a dark grid value
reads as near-black rules on white paper. Furniture drawn on the **pasteboard**
does follow the theme. This is the single most common theming mistake in a DTP
app and it is worth the two tables.

### 3.9 Press furniture

Everything a publication can show at once, each with its own hue so none of them
is ambiguous. Nothing here borrows `--accent`, because selection has to stay
distinguishable from a guide the selection is snapped to.

| Token | Value | Use |
| --- | --- | --- |
| `--guide` | `#d8453c` | ruler guides |
| `--guide-selected` | `#f08a84` | a guide picked up by the Guide tool |
| `--guide-sticky` | `#b02e26` | a guide with objects stuck to it |
| `--guide-dynamic` | `#1f9e8a` | dynamic guides and snap indicators |
| `--guide-margin` | `#9db7e0` | page margin guides |
| `--guide-rowcol` | `#c0a6e8` | row and column layout guides |
| `--guide-bleed` | `#e08a3c` | bleed area guides |
| `--baseline` | `#8fc3d8` | baseline grid rules |
| `--grid-dot` | `#c6ccd2` | dot grid |
| `--grid-major` | `--grey-200` | every fifth dot-grid division |
| `--frame-edge` | `#9aa4af` | a text or picture frame's own outline |
| `--frame-column` | `#c3cbd3` | column blinds inside a frame |
| `--frame-inset` | `#d2d8de` | frame padding boundary |
| `--flow-link` | `#1f7ad6` | the arc drawn between linked text frames |
| `--flow-overflow` | `--danger` | the overflow indicator under a full frame |
| `--anchor-mark` | `#7a52c4` | an anchored object's anchor point in text |
| `--wrap-outline` | `#2f7d4f` | the editable text-wrap outline |
| `--crop-outline` | `#b4751a` | the crop outline, distinct from the wrap outline |
| `--master-tint` | `rgba(47,111,208,.07)` | wash over master-page objects seen from a page |
| `--locked-handle` | `--grey-400` | handles on a locked object |
| `--selection` | `--accent` | selection bounding box |
| `--selection-group` | `#7a52c4` | a group's bounding box, inside which members tint |
| `--handle-fill` | `--grey-000` | resize handles |
| `--handle-stroke` | `--accent` | |
| `--handle-shape` | `#d8453c` | a Smart Shape's parametric slider handle |
| `--node-sharp` | `#d8453c` | node types, Curve context toolbar |
| `--node-smooth` | `#2f6fd0` | |
| `--node-symmetric` | `#2f7d4f` | |
| `--fill-path` | `#1b2026` | the on-canvas gradient fill path |
| `--printable-area` | `rgba(196,59,50,.06)` | wash over the non-printable margin in Print Preview |

Why `--crop-outline` and `--wrap-outline` are different colours: X9 keeps the
crop outline and the wrap outline as two separate editable curves on one object
(`docs/FEATURE-PARITY.md` §E, §G). Two editable curves in one hue is unusable.

### 3.10 Colour-space marks

Swatches carry a mark rather than a tint, because a tinted swatch lies about the
colour it is showing.

| Token | Value | Use |
| --- | --- | --- |
| `--mark-spot` | `#1b2026` | the dot on a spot-colour swatch |
| `--mark-global` | `--grey-000` | the triangle on a global/linked colour |
| `--mark-out-of-gamut` | `--warn` | a corner flag when RGB is outside the output profile |
| `--mark-registration` | `#1b2026` | the registration-colour ring |
| `--mark-overprint` | `#7a52c4` | the overprint marker |

---

## 4. Typography

Dense desktop UI, so one family and five sizes. No bundled webfont for chrome —
we use the platform UI face so the window matches the host desktop. The 65
bundled typefaces (`docs/CARRY-OVER.md` §1) are *document* fonts and never
appear in chrome.

| Token | Value |
| --- | --- |
| `--font-ui` | platform UI sans — `Inter`, `Segoe UI Variable Text`, `Segoe UI`, `SF Pro Text`, `Noto Sans`, `DejaVu Sans`, sans-serif |
| `--font-mono` | `JetBrains Mono`, `Cascadia Mono`, `SF Mono`, `DejaVu Sans Mono`, monospace |
| `--font-doc-fallback` | `Noto Serif` — substituted body face when a publication names a font that is not installed |

| Token | Size | Line | Weight | Use |
| --- | --- | --- | --- | --- |
| `--type-xs` | 10px | 12px | 400 | ruler numerals, swatch captions, page-number badges |
| `--type-sm` | 11px | 14px | 400 | toolbar labels, panel bodies, status bar, hint bar |
| `--type-md` | 12px | 16px | 400 | menu items, dialog bodies, tree rows |
| `--type-lg` | 13px | 18px | 600 | panel group titles, dialog section headings |
| `--type-xl` | 18px | 24px | 600 | Startup Assistant headings only |
| `--type-num` | 11px | 14px | 400 | numeric fields — tabular figures, `font-variant-numeric` |

`--type-num` exists because a spin box whose digits change width makes a
toolbar jitter as a value is dragged. Every `spin`, `slide` and ruler readout
uses it.

**The sizes in that table are not what chrome text actually measures, and the
metrics below are sized against what it does.** `app/app.qss` sets no
`font-size` at all, deliberately: §4's first line says we use the platform UI
face so the window matches the host desktop, and a size of our own would
override the one the desktop was asked for. So the only places the five sizes
above are applied are the ones the application draws itself — the ruler
numerals, the on-canvas live-feedback readout, the page-number badges. Chrome
widgets get whatever the desktop's UI font resolves to, which on Jan's session
(JAN-336) is **a 20 px line box**, not the 14 px `--type-sm` implies.

**So the rule for every text-bearing row in §5.2 and §5.3 is: clear the line box
with 4 px of air above and below it.** 20 + 4 + 4 = **28**, which is why `--row`,
`--field-h`, `--menu-row`, `--tab`, `--region-menubar` and `--region-hint` are
all 28, and `--region-status` is 32 because it has to hold a 28 px field.

**Be careful how you read the old numbers, because the two kinds of token
failed differently and only one of them was visibly squashing anything.**

*The fixed heights were really that small.* `--region-status`, `--region-hint`
and `--region-menubar` reach the widget through `setFixedHeight`, so 24, 22 and
24 were exactly what got rendered — a 22 px hint bar really was holding a 20 px
line of text with one pixel either side. Measured off the running window at
3440×1440 before and after: status bar 24 → 32 px, hint bar 22 → 28 px.

*The `min-height` ones were not.* `--row` and `--tab` reach the widget through
`app.qss` as `min-height`, which is a **floor, not a height**: Qt renders
`max(min-height, sizeHint)`. At 20 px, `--row` sat *below* the natural size of a
row (≈27 px here) and was therefore doing nothing at all — the token looked like
a decision and was inert. At 28 it binds, and the row height becomes ours again.
So the gain there is a couple of pixels and, more usefully, a number that means
something.

And a thing neither token touches: the labelled fields in a Studio panel
(`Font`, `Size`, `Tracking` …) are **not** sized from `--field-h`. That token is
only applied where some widget calls `Tokens::px("field-h")` by hand — the
status-bar controls and two list widgets. The panel fields are content-sized by
Qt at ≈30 px and this change leaves them alone. The air between those rows comes
from the panel's own layout instead, and **that** is what answers the right-hand
dock: `--space-panel-row` in §5.1, 4px to 8px, which is where Jan's "especially
on the right tab" was actually fixed.

**Getting that 20 px is the fiddly part, because four different settings on that
machine will answer the question and only the last one is the one Qt obeys.**

| Where you look | Answer | In force? |
| --- | --- | --- |
| `gsettings get org.gnome.desktop.interface font-name` | `Adwaita Sans 11` | no — nothing bridges GSettings to Qt here |
| `fc-match` | `Noto Sans`, Qt's generic fallback at 9 pt → 17 px | no |
| `~/.config/kdeglobals` | no `font=`, so Plasma's default Noto Sans 10 → 18 px | no — **wrong `kdeglobals`** |
| `~/.config-ii/kdeglobals` ▸ `font=Google Sans Flex,11,…,Medium` | **20 px** | **yes** |

Two things have to line up for the last row. `~/.config-ii/hypr/hyprland/env.lua:12`
sets `QT_QPA_PLATFORMTHEME=kde` and `KDEPlasmaPlatformTheme6.so` is installed,
so Qt takes its font from `kdeglobals` rather than from fontconfig — and the
session also sets **`XDG_CONFIG_HOME=/home/jan/.config-ii`**, so the
`kdeglobals` it reads is *not* the one in `~/.config`. `app/tests/CMakeLists.txt`
already knew this about the *style* (`widgetStyle=Darkly` is in the same file);
it governs the font the same way. Note also that `Google Sans Flex` is not
installed, so fontconfig substitutes Noto Sans at the requested 11 pt — the
*size* is what survives, and the size is what sets the line box.

`ModernStyle::install()` does not disturb any of it: it replaces the *style*,
and the font comes from the platform theme.

Measure it the way the application sees it — session environment, session
compositor, nothing stubbed:

    env HOME=/home/jan XDG_CONFIG_HOME=/home/jan/.config-ii \
        XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
        QT_QPA_PLATFORM='wayland;xcb' QT_QPA_PLATFORMTHEME=kde ./probe
    # QFontMetrics(qApp->font()).lineSpacing() -> 20;  QLabel sizeHint -> 21

Drop `XDG_CONFIG_HOME` and it reads 18; drop `QT_QPA_PLATFORMTHEME` as well and
it reads 17. Both are measurements of a session nobody runs. If `font=` in
`~/.config-ii/kdeglobals` changes, or a platform theme stops being used, these
six tokens are sized against that 20 px and nothing else — re-measure them.

---

## 5. Metrics

### 5.1 Spacing

| Token | px | Use |
| --- | --- | --- |
| `--space-0` | 0 | |
| `--space-1` | 2 | inside a control, between an icon and its arrow |
| `--space-2` | 4 | between controls in a toolbar group |
| `--space-3` | 6 | toolbar end padding |
| `--space-4` | 8 | panel body padding, dialog control gap |
| `--space-5` | 12 | between panel sections |
| `--space-6` | 16 | dialog margin |
| `--space-7` | 24 | Startup Assistant gutters |
| `--space-panel-row` | 8 | the gap **between** rows down a panel |

`--space-panel-row` is a token of its own rather than a use of `--space-4`
because the two answer different questions. Within one row — a label and the
field it names — `--space-2` is right: the parts belong together and the gap
says so. Down a column of twenty rows of 20px text it is not, and the Studio
dock at 3440 × 1440 read as a block of prose rather than a list of controls.
That is Jan's "especially on the right tab… add a bit of line spacing"
(JAN-336), and the gap is one of only two places the air can come from: **Qt
Style Sheets parse `line-height` and then ignore it**, so a line value in a type
scale is a mockup number. On screen the air in a panel is the gap between its
rows and the height of each row, and nothing else.

Anything stacking rows down a panel uses this; anything spacing one row's own
parts does not. It replaced four different numbers — `--space-2` in the text
panels, `--space-3` in Layers, Pages and Object, a bare `4` in Preflight,
Assets, Images and Colour, and `padding() / 2` in the chart panels — which is
why the gap had never really been a decision anywhere.

**8 is GRAPHICartist's `--sp-panel-row`, deliberately** (`mockups/tokens.css`
there, JAN-337). Jan asked for one metric across the collection, so the number
is shared and only the prefix differs. The rest of the suite, including the seven
Python applications that have no spacing token at all, is JAN-353.

Its sibling there, `--sp-row-pad`, has no counterpart here and should not get
one. GRAPHICartist's list rows are content-sized, so padding on the item is the
only way to give them air; ours are floored by `--row` (§5.2) at 28px, which is
already 8px round a 20px line box where that change bought GRAPHICartist 23px.
Same pitch, reached from the other end — and adding padding on top of a
`min-height` would stack, since Qt's box model measures `min-height` against the
content rect.

### 5.2 Controls

| Token | px | Notes |
| --- | --- | --- |
| `--btn` | 26 | square toolbar button, 16px icon centred |
| `--btn-arrow` | 11 | the dropdown half of a `split` |
| `--btn-sm` | 20 | panel-header buttons, 16px icon, 2px air |
| `--field-h` | 28 | every `drop` / `combo` / `spin` / `slide` / `text` |
| `--field-w-num` | 56 | a length or size field, e.g. `210 mm` |
| `--field-w-num-sm` | 44 | a percentage or count, e.g. `100%`, `3` |
| `--field-w-angle` | 52 | `-12.5°` |
| `--field-w-pt` | 48 | a point value, e.g. `10.5 pt` |
| `--field-w-font` | 160 | the `fontbox` |
| `--field-w-style` | 140 | the `stylebox` |
| `--field-w-wide` | 120 | fill type, line style, chart type |
| `--swatch` | 22 | a colour button |
| `--swatch-cell` | 20 | a cell in the Swatches panel grid |
| `--gallery-cell` | 44 | a cell in a toolbar `gallery` popup |
| `--asset-cell` | 72 | a cell in the Assets / Gallery panel grid |
| `--page-thumb-w` | 64 | a page thumbnail in the Pages panel |
| `--row` | 28 | a `tree` or list row inside a panel |
| `--menu-row` | 28 | a menu item row |
| `--menu-gutter` | 20 | the check/icon column of a menu |
| `--tab` | 28 | a Studio tab-strip tab |
| `--sep` | 7 | a `sep`: 1px rule with 3px either side |
| `--indent` | 12 | one `tree` indent level |
| `--toggle-col` | 16 | a per-row toggle column in a `tree` |
| `--indicator` | 14 | the tick box of a `check`, a menu check and an item-view check |
| `--scrollbar` | 12 | a scroll bar, both the painted bar and the room left for it |
| `--slider-track` | 4 | |
| `--slider-thumb` | 12 | |
| `--handle` | 7 | an on-canvas resize handle |
| `--handle-hit` | 11 | its hit area |
| `--hairline` | 1 | 2 at 150% and above |
| `--radius` | 3 | buttons, fields, panels |
| `--radius-lg` | 6 | floating panels, dialogs, popups |

### 5.3 Regions

Stated at 100%. The authority on how they compose is `docs/UI-SPEC.md` §2.

| Token | px | Notes |
| --- | --- | --- |
| `--region-title` | 30 | 56 when the Publications tab strip is showing |
| `--region-menubar` | 28 | one line of chrome text, with air |
| `--region-toolbar` | 32 | each of the three toolbar rows |
| `--region-context` | 32 | the context toolbar; never hidden |
| `--region-tools` | 34 | the Tools rail, left edge |
| `--region-tools-2col` | 60 | the two-column Tools rail preference |
| `--region-ruler` | 20 | horizontal and vertical |
| `--region-studio` | 272 | the Studio dock |
| `--region-studio-min` | 220 | |
| `--region-studio-max` | 480 | |
| `--region-studio-rail` | 26 | collapsed Studio |
| `--region-bottom` | 148 | the bottom dock (Chart Data, WritePlus preview) |
| `--region-bottom-grip` | 12 | collapsed bottom dock |
| `--region-status` | 32 | holds a `--field-h` control, so it has to clear 28 |
| `--region-hint` | 28 | one line of chrome text, with air |
| `--region-canvas-min-w` | 320 | the window stops shrinking past this |
| `--region-canvas-min-h` | 240 | |
| `--window-min-w` | 1024 | |
| `--window-min-h` | 700 | |
| `--pasteboard-margin` | 92 | 24 mm at 100%; the minimum air around the page |

`--pasteboard-margin` is the one token stated in a document unit. It is
`24 mm`, rounded to 92px at 96 dpi and 100% zoom, and the renderer computes it
from the millimetre value so it stays 24 mm of paper at every zoom level. The
actual pasteboard is `max(24 mm, 10% of the page dimension)` on each side, so
a business card does not float in a field and a B1 poster still has air.

### 5.4 Elevation

| Token | Value | Use |
| --- | --- | --- |
| `--shadow-flyout` | `0 2px 8px rgba(0,0,0,.18)` | menus, flyouts, popups, `gallery` grids |
| `--shadow-float` | `0 6px 20px rgba(0,0,0,.22)` | floating Studio panels, modeless dialogs |
| `--shadow-modal` | `0 12px 40px rgba(0,0,0,.30)` | modal dialogs and the modal studios |
| `--shadow-page` | `3px 3px 8px var(--page-shadow)` | under the page on the pasteboard |

Four shadows, and nothing else in the chrome casts one.

### 5.5 Motion

| Token | ms | Use |
| --- | --- | --- |
| `--motion-instant` | 0 | anything tracking the pointer: drag, resize, slider |
| `--motion-fast` | 90 | hover and press feedback, toggle state |
| `--motion-flyout` | 120 | a flyout or popup opening |
| `--motion-panel` | 160 | a dock collapsing, a panel floating or re-docking |
| `--motion-page` | 180 | a page change in the Pages panel |

Nothing on the canvas animates. A page that eases into position is a page you
cannot measure against a ruler, and the whole point of this application is
measuring. `--motion-page` animates the *thumbnail* selection, not the view.
All five collapse to 0 when the desktop asks for reduced motion.

---

## 6. State matrix

Every interactive chrome control resolves its appearance from this table and
nothing else. There are no per-widget exceptions.

| State | Background | Border | Icon | Text |
| --- | --- | --- | --- | --- |
| rest | transparent | none | `--icon-base` / `--icon-accent` | `--text` |
| hover | `--surface-hover` | `--border-subtle` | unchanged | `--text` |
| press | `--surface-sunken` | `--border` | unchanged | `--text` |
| checked | `--surface-active` | `--border` | `--icon-base-active` / `--icon-accent-active` | `--text` |
| checked + hover | `--surface-active` over `--surface-hover` | `--border` | active tones | `--text` |
| focus | as the state beneath | `--border-focus` | unchanged | `--text` |
| disabled | transparent | none | `--icon-disabled` | `--text-faint` |
| field rest | `--surface-field` | `--border` | — | `--text` |
| field focus | `--surface-field` | `--border-focus` | — | `--text` |
| field invalid | `--surface-field` | `--danger` | — | `--danger` |
| field mixed | `--surface-field` | `--border` | — | `--text-faint`, shows `—` |

**Mixed** is the state a numeric field takes when several objects are selected
and they disagree. It shows an em dash, not a blank and not the first object's
value; typing into it applies to all of them. Every `spin`, `slide`, `drop`,
`combo` and `swatch` on the context toolbar has to implement it, which is why
it is in the shared matrix rather than described per control.

---

## 7. Density modes

| Mode | Multiplier | Applies to |
| --- | --- | --- |
| Compact | 0.92 | `--btn`, `--field-h`, `--row`, `--menu-row`, `--tab`, region heights |
| Default | 1.00 | — |
| Comfortable | 1.15 | the same set |

Colour, type and icon tokens never scale with density; only the metrics in
§5.2 and §5.3 marked above. Icon geometry is unchanged — a Comfortable 30px
button holds the same 16px icon with more air, because 18.4px is not a pixel
grid.

---

## 8. Contrast audit

Every pairing the chrome actually uses, measured against WCAG 2.2: 4.5:1 for
body text, 3:1 for large text and non-text indicators (1.4.11).

| Pair | Light | Dark | Floor | |
| --- | --- | --- | --- | --- |
| `--text` on `--surface-chrome` | 14.9:1 | 11.5:1 | 4.5 | pass |
| `--text` on `--surface-panel` | 15.8:1 | 10.1:1 | 4.5 | pass |
| `--text-muted` on `--surface-chrome` | 5.5:1 | 7.2:1 | 4.5 | pass |
| `--text-muted` on `--surface-panel` | 5.8:1 | 6.4:1 | 4.5 | pass |
| `--text-faint` on `--surface-field` | 2.8:1 | 3.8:1 | 3.0 | **light theme misses** |
| `--text-on-accent` on `--accent` | 4.9:1 | 6.7:1 | 4.5 | pass |
| `--icon-base` on `--surface-chrome` | 5.5:1 | 9.3:1 | 3.0 | pass |
| `--icon-base` on `--surface-raised` | 6.0:1 | 5.8:1 | 3.0 | pass |
| `--icon-accent` on `--surface-chrome` | 3.8:1 | 6.1:1 | 3.0 | pass |
| `--icon-accent` on `--surface-raised` | 4.2:1 | 3.8:1 | 3.0 | pass, tightest in the set |
| `--border` on `--surface-chrome` | 1.4:1 | 1.2:1 | — | decorative, exempt |
| `--guide` on `--page` | 4.3:1 | 4.3:1 | 3.0 | pass |
| `--guide-bleed` on `--page` | 2.7:1 | 2.7:1 | 3.0 | **fails as a hairline** |
| `--baseline` on `--page` | 1.9:1 | 1.9:1 | 3.0 | **fails as a hairline** |

Three rows miss their floor, and each one is a deliberate, bounded exemption.

**`--text-faint` on `--surface-field`, light theme, 2.8:1.** This is the
disabled and placeholder tone. WCAG 2.2 exempts inactive controls from 1.4.3
and 1.4.11 outright — a disabled control that looks enabled is the worse
failure. It is only used where something *else* carries the meaning: a disabled
button still has its icon in `--icon-disabled`, a placeholder is replaced by the
value the moment you type. It is never the only thing conveying information.

**`--guide-bleed` on `--page`, 2.7:1, and `--baseline` on `--page`, 1.9:1.**
A bleed guide and a baseline grid are *background reference marks* ruled across
the whole page, and at 3:1 they obscure the artwork they exist to help you
position. They fall under 1.4.11's incidental clause only as long as nothing
depends on seeing them, which is why each has a numeric equivalent — bleed in
Publication Setup (§14.2), baseline spacing in the Paragraph panel — and why
both can be raised to the contrast-safe pair (`--guide` and `--grid-major`) by
Tools ▸ Options ▸ Accessibility ▸ High contrast guides.

`tools/specgen --check` recomputes every ratio in this table from §3 and fails
the build if a stated number drifts by more than 0.05. So the three exemptions
above stay the only three: move a grey and the build tells you.

---

## 9. How the tokens reach a widget

```
docs/DESIGN-TOKENS.md          this document, the source of truth
   │  tools/specgen (host tool, built and run by cmake --build)
   ├─► spec/tokens.json        every token, both themes, machine-readable
   └─► app/generated/Tokens.inc   a C++ table: Tokens::colour(Token::Accent)
```

`app/src/Tokens.cpp` reads the generated table and builds two things:

1. a `QPalette` per theme, applied to the whole application; and
2. a QSS string with every token substituted, so a stylesheet rule can say
   `background: @surface-chrome` and never a literal hex.

**No literal colour, size or duration may appear anywhere in `app/src/`.**
`tools/specgen --check-qss` greps for hex literals and bare pixel constants in
the widget sources and fails the build on a hit; the exempt list is the
generated table itself and the icon fallbacks in `assets/icons/*.svg`. This is
the check that makes the dark theme work without a second pass, and it is
cheaper to enforce from the first commit than to retrofit.

Theme selection follows the desktop (`QStyleHints::colorScheme`), with an
explicit override in Tools ▸ Options ▸ Appearance.

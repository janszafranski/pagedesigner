# Icon set

419 icons, 16×16 SVG, two-tone, drawn by us. The source of truth is the
geometry table in `tools/icongen/icons_*.cpp`; everything in `assets/icons/` is
generated from it.

```
flock /var/tmp/paperclip-build.lock cmake --build build -j2  # regenerates the whole set
./build/tools/icongen assets/icons                          # the same thing, by hand
./build/tools/icongen assets/icons --check                  # lint only, writes nothing
ctest --test-dir build -R icons-lint                        # the lint as a test
```

Commit the table change and the regenerated SVGs together.

> **Clean-room.** Every path in this set was written from scratch as geometry in
> the builder. Nothing is traced, auto-vectorised or sampled from a Serif asset,
> and nothing here imitates Serif's icon artwork. We match the *register* —
> 16px, flat, two-tone, dense toolbar — because that is what a toolbar this
> dense needs, not the drawings. See `docs/CLEAN-ROOM.md`.

---

## 1. Why generated

419 icons have to agree on a 16px grid, a 1px stroke, half-pixel alignment and a
two-tone class contract. A table enforces that; 419 separately hand-edited files
drift within a week. It also means a restyle — a different stroke weight, a
three-tone variant for a high-contrast theme, a 20px grid for the Comfortable
density mode — is one change to the emitter rather than 419 edits.

It is written in **C++17 with no Qt dependency**, built and run by
`cmake --build`, so a clean checkout regenerates the set with nothing installed
but CMake and a compiler. GRAPHICartist's equivalent is a Node script; this
project has no other reason to want Node, and a Qt application that needs a
second language toolchain to build is a worse trade than the hundred lines of
string building it saves.

The builder emits five things into `assets/icons/`:

| File | Use |
| --- | --- |
| `<name>.svg` | one standalone file per icon, self-contained |
| `sprite.svg` | every icon as `<symbol id="ic-<name>">` |
| `index.json` | `{ name, category, label, hint }` — tooltips, hint bar, and the spec lint |
| `icons.qrc` | the Qt resource file `P1` compiles the set in with |
| `contact-sheet.html` | every icon at 32px and 16px, both themes, for review |

---

## 2. Drawing rules

Non-negotiable, and enforced by the lint in §6.

1. **16×16 viewBox. Live area 1.5 → 14.5.** The outer 1.5px is bleed; nothing
   load-bearing goes there. A 16px icon centred in a 26px button then has a
   comfortable 5px of air.
2. **Strokes sit on half-integers, fills on integers.** A 1px stroke centred on
   `x.5` covers exactly one device pixel at 100%. A stroke on `x.0` straddles
   two and goes grey.
3. **One stroke weight: 1.** The exceptions are deliberate and all in the
   `mode-cap-*`, `mode-join-*`, `mode-stroke-*`, `tbl-cell-border`,
   `act-apply-to-line` and `panel-line` families, where the *stroke itself* is
   the subject and a 1px sample would show nothing. They use the `STROKE()`
   helper, which adds a modifier class (`w2-6` for 2.6) — see §3 for why it is
   a class and never an attribute or an inline `style`.
4. **Exactly two tones.** See §3.
5. **Round caps and joins.** Set once in the emitted `<style>`, never per path,
   except in the three `mode-cap-*` icons whose subject is the cap.
6. **Silhouette identifies the icon.** Drop the accent tone and the icon must
   still be unambiguous — that is what high-contrast mode does. No two icons may
   differ *only* in where the accent sits.
7. **`shape-rendering="geometricPrecision"`.** Renderers otherwise snap curves
   inconsistently between zoom levels.
8. **No type in icons.** `text-bold`, `text-italic`, `text-underline`,
   `text-strikethrough` and `text-numbering` depict letterforms and digits, and
   they are drawn as geometry, not set in a font. They are the only five.

---

## 3. The two-tone contract

| Tone | Means | Class |
| --- | --- | --- |
| **base** | the structure — the thing you recognise the icon by | `b` stroke, `bf` fill |
| **accent** | the one part that says *what this does* | `a` stroke, `af` fill |

The accent is a single idea per icon, not decoration:

| Icon | Base | Accent |
| --- | --- | --- |
| `tool-pencil` | the pencil body | the nib — where the ink comes out |
| `tool-square-crop` | the two crop brackets | the region you keep |
| `tool-shadow` | the object | its shadow |
| `tool-guide` | the page | the guide, and the handle that selects it |
| `shape-*` | the shape's outline | its parametric slider handle |
| `frame-link-frames` | the two frames | the flow between them |
| `align-left` | the objects | the edge they line up on |
| `mode-node-symmetric` | the curve and its node | the two equal control handles |
| `page-dot-grid` | the grid | the division under the pointer |

Colour comes from CSS custom properties, so icons restyle with the theme:

```css
.b,.a{fill:none;stroke-linecap:round;stroke-linejoin:round;stroke-width:1}
.b { stroke: var(--icon-base,   #5a646f) }
.a { stroke: var(--icon-accent, #3d7ad6) }
.bf{ fill:   var(--icon-base,   #5a646f); stroke: none }
.af{ fill:   var(--icon-accent, #3d7ad6); stroke: none }
```

Anything else about a stroke is a **modifier class** after the tone class —
`class="b dash"`, `class="a w2-6"`, `class="b w2-8 cap-butt"` — and icongen
adds a rule for each one the file uses, after the five above so it wins:

| class | rule | helper |
|---|---|---|
| `dash` | `stroke-dasharray:2 1.6` | `DASH` — a guide, a hidden edge, a marquee |
| `w2-6` | `stroke-width:2.6` | `STROKE(2.6)` |
| `cap-butt` / `-round` / `-square` | `stroke-linecap:…` | the `mode-cap-*` samples |
| `join-miter` / `-round` / `-bevel` | `stroke-linejoin:…` | the `mode-join-*` samples |

**Never a stroke attribute or an inline `style` on an element.** Qt 6.9's SVG
renderer — the one the Windows build ships — draws *no stroke at all* for a
class-styled element that carries either: `stroke-dasharray="2 1.6"` and
`style="stroke-width:2.6"` alike. Qt 6.12 draws them, so nothing looked wrong
on Linux while 55 elements in 42 icons were blank on Windows, and Rectangle
Select and Ellipse Select drew as the same square (JAN-1074). The lint in §6
refuses one, and `tst_assets`'s `everyElementOfEveryIconDrawsSomething`
renders each element on its own under whatever Qt the build has.

The literal fallbacks are the light-theme values, so a standalone `.svg` opened
on its own still looks right. Inside the application the tokens from
`docs/DESIGN-TOKENS.md` §3.7 take over, including the `-active` and `-disabled`
variants driven by button state.

**High-contrast mode** sets `--icon-accent: var(--icon-base)`. Rule 6 is what
makes that safe, and the lint enforces the other half: an icon with no
base-toned element at all would come out blank, so it fails the build.

---

## 4. Categories

| Prefix | Count | Covers |
| --- | --- | --- |
| `tool-` | 38 | every slot and flyout member on the Tools rail (UI-SPEC §7.1) |
| `shape-` | 27 | the 24 Smart Shapes plus the three picture-frame-only shapes |
| `std-` | 19 | the Standard toolbar (§4) |
| `attr-` | 5 | the Attributes toolbar controls that are not tool aliases (§5, §16.3) |
| `arr-` | 13 | the Arrange toolbar (§6) |
| `pub-` | 4 | the Publications toolbar (§6.1) |
| `page-` | 17 | the Pages and master-page bars (§9.1, §9.35) |
| `guide-` | 13 | the Guide bar (§9.8) — X9's selectable ruler guides |
| `view-` | 6 | the Pan and Zoom bars (§9.6, §9.7) |
| `sel-` | 3 | the Lasso bar (§9.4) |
| `rot-` | 1 | the Rotate bar (§9.5) |
| `line-` | — | the Pencil, Pen and Straight Line bars share the `attr-`/`fill-` families |
| `text-` | 28 | the Text bar (§9.12), artistic text and path text |
| `frame-` | 10 | the Frame bar (§9.11): linking, flow, autofit |
| `tbl-` | 18 | the Table bar (§9.13) |
| `cht-` | 8 | the Chart bar (§9.14) |
| `cal-` | 10 | the Calendar bar (§9.15) |
| `pic-` | 14 | the Picture and Picture Frame bars (§9.16, §9.17) |
| `qr-` | 2 | the QR Code bar (§9.20) |
| `node-` | 8 | the Curve bar (§9.25) — PagePlus has no Node tool |
| `obj-` | 9 | the generic object run (§9.2, §9.3, §9.33) |
| `align-` | 14 | align and distribute, on the bar and in the Align panel |
| `fill-` | 5 | the Fill bar (§9.26) |
| `trans-` | 1 | the Transparency bar (§9.27) |
| `shadow-` | 3 | the Shadow bar (§9.28) |
| `warp-` | 5 | the Mesh Warp bar (§9.29) |
| `conn-` | 6 | the Connector and Connection Point bars (§9.30, §9.31) |
| `link-` | 3 | the Hyperlink bar (§9.32) |
| `crop-` | 3 | the crop and wrap outlines (§9.18, §9.19) |
| `fx-` | 2 | the filter-effects overlay (§10) |
| `fx3d-` | 3 | Instant 3D (§9.34) |
| `panel-` | 21 | one per Studio panel, used on the dock tab strip (§11.1) |
| `act-` | 61 | panel actions, shared across panels (§11.4) |
| `mode-` | 36 | the members of every `radio` run |

A `mode-` icon exists because a `radio` run is a *choice between siblings*: its
members have to be distinguishable from each other at 16px, which a generic icon
borrowed from elsewhere in the set is not. An `act-` icon is the opposite case:
the panel supplies the noun, so one `act-new` serves Pages, Layers, Text Styles,
Swatches and Schemes rather than five New icons that differ only by what they
are adding.

**The spec names the icon; the spec does not list it.** A control's icon id is
*derived* from its label — `UI-SPEC.md` §1.3 and §11.4 give the rule — so a
control cannot exist without an icon id, and a control whose icon file is
missing fails `specgen` rather than silently rendering a blank button. That is
how all 419 of these are kept in use: `specgen` resolves every control in the
spec to an id and checks the file exists.

### 4.1 Tool coverage against the parity list

`tools/specgen` checks this mechanically: every row of
`docs/FEATURE-PARITY.md` §B must resolve either to a Tools-rail slot (which
implies a `tool-` icon) or to a context-toolbar section. The one row that takes
the second route is **Node / Curve edit**, because PagePlus edits nodes with the
Pointer and the Curve context toolbar rather than a Node tool — see UI-SPEC
§7.1 and §16.4.

---

## 5. Using them

**In the application** — the Qt resource built from `icons.qrc`:

```cpp
const QIcon icon = Icons::get("tool-pointer");   // ":/icons/tool-pointer.svg"
```

A bare icon button takes its accessible name from `index.json`'s `label`; a
button that already has a visible label gets the icon as decoration.

**Hint bar.** `index.json`'s `hint` is the one-line string the hint bar shows on
hover (UI-SPEC §13.6). Every icon in the set has one, and the lint fails without
it — an icon with no hint is a control the hint bar goes blank over.

**Sizes.** Only 16 and 12. `--icon` (16) in toolbars and tab strips, `--icon-sm`
(12) inside panels and for tree chevrons. 12px is the same geometry scaled —
acceptable because every stroke is on a half-integer and 12/16 = 0.75 keeps them
there at 1.33× DPR and above. Below that the renderer uses 16px in a 20px button
instead of scaling down.

Above 16, the loader never scales by a fraction of the grid. `--icon` and the
Appearance ▸ Icon size preference (16, 20 or 24) size the *box*; the art inside
it is drawn at the largest whole multiple of 16 device pixels that fits, centred.
So 20px at 100% is the 16px art with 2px of air, and 20px at 200% is the 32px
art. Drawing the 16px grid at 20 (×1.25) put every 1px line across two pixel
columns and the whole set read as bold — JAN-991. `tst_theme`'s
`anIconsOnePixelLineIsOnePixelAtEveryIconSize` holds it.

---

## 6. Lint

`icongen --check` runs over the table and exits non-zero on any of:

- an element with no tone class, or a class that is not `b` / `a` / `bf` / `af`,
  or a modifier after it that is not one of §3's;
- a `style`, `stroke-*` or `fill-*` attribute on an element: paint goes through
  classes only, because Qt 6.9 drops the whole stroke otherwise (§3);
- a fill class on an **open** subpath — a `fill` class carries `stroke: none`,
  so an unclosed path renders *nothing*. Silent, and the single most common
  mistake while drawing a set this size;
- an icon with no base-toned element, which would be blank in high-contrast
  mode;
- a non-finite coordinate, or an absolute coordinate outside 0…16. Path data is
  exempt from the bounds check because relative commands legitimately carry
  negative deltas;
- a duplicate name, a missing label, a missing hint, no geometry, more than
  twelve elements, or a name that does not start with its category;
- **two icons with identical geometry.** Two names for one drawing is worse
  than two that merely look alike, and it is the thing a human reviewing a
  contact sheet reliably misses in a set this size. It caught five while this
  set was being drawn.

Current status: **419/419 pass.**

What lint cannot catch, and so needs a human: two icons with the same
*silhouette* but different geometry. Open `assets/icons/contact-sheet.html` and
look at it at 16px before adding to the set.

---

## 7. Adding an icon

1. Add an entry to the right `tools/icongen/icons_*.cpp`:
   `I(t, "name", "category", "Label", "Hint-bar string", { elements })`.
2. Use the `p` / `r` / `c` / `l` / `pg` helpers and the shared fragments
   (`frame`, `page`, `lines`, `star`, `polyN`). They take the tone class as the
   first argument, which keeps the two-tone contract visible at the call site.
3. `flock /var/tmp/paperclip-build.lock cmake --build build -j2`.
4. Open the contact sheet and check it at 16px against its neighbours. The
   question to answer is "could I confuse this with anything already in the
   set?", not "is this pretty".
5. Commit the table, the SVGs, `sprite.svg`, `index.json`, `icons.qrc` and the
   contact sheet together.

If an icon needs more than about eight elements to read, the idea is wrong, not
the execution. Simplify the idea.

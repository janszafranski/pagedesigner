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
> The glass table (§3.11) is written so GRAPHICartist can take its token names
> and its layers (JAN-1123, Stage 7). Its sheet and desk tints are Jan's
> wallpaper, chosen by eye on this application, and are this application's alone
> until GRAPHICartist chooses its own.

---

## 1. Principles

1. **Dense first.** Chrome steals pixels from the page, and a DTP page is
   usually taller than the screen. Every row is as short as it can be while
   staying clickable *and legible*: 28px menu rows, 28px toolbar buttons, 26px
   input controls, each holding one line of 14px text. We are explicitly not
   following touch-target guidance here; `P9` adds a Comfortable density mode
   that scales every metric token by 1.15.
2. **Flat in solid mode, glass in glass mode; the page is paper in both.**
   The interface has two modes and this rule is different in each.

   - **Solid mode** is the default, and it is the look every picture of the
     window is taken in. Chrome is flat. Surfaces are told apart by tone;
     *regions* are told apart by a flat seam (`--border-hard`, §3.5), which is
     a band and not an outline, and which is a tone like everything else here —
     the darkest the scheme has, not a literal black. No bevels, no inner
     glows, no gradients, nothing see-through, and no control outlined at rest.
   - **Glass mode** makes the chrome see-through so the desktop frosts what is
     behind the window (§3.11). It is the look Jan chose by eye from real
     photographs on 30 December 2026 (JAN-1134): the whole window is **one
     tinted sheet**, the bars sit on it with nothing of their own, the Studio
     panels are rounded **cards** on it with a light rim, and the window has a
     light **rim** of its own that fades down its height. That rim is the one
     highlight along an edge and the one gradient glass mode has; the cards'
     rims are the one outline at rest. Still no bevels, no inner glows, and no
     control outlined at rest. **The application never paints frost of its
     own** — no blurred copy of the wallpaper and no grain or noise. The desktop
     does the frosting or there is no glass (JAN-1124, Route A).
   - **The page is solid paper in both modes**, and so is everything that is
     part of the publication — pictures, guides, frames, the text on the page.
     See rule 4.

   The **seam under the menu bar is the same solid band in both modes.** There
   is **no line under the horizontal icon bar** in glass mode: the icon bar
   meets what is below it by tone only (§3.11).

   This used to end *"One elevation shadow for floating things (flyouts,
   floating panels, popups)"*, and there is no such shadow and never was: a Qt
   stylesheet has no `box-shadow`, nothing here calls
   `QGraphicsDropShadowEffect`, and unlike GRAPHICartist this document does not
   even carry an `--elev-*` token for one to be drawn from. A float is told from
   what it floats over by its own hairline in `--border`. Struck rather than
   reconciled, for the same reason GRAPHICartist's matching sentence was
   (JAN-871): this is the paragraph the guards and the next reader start from.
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
| 100% | 1.00 | 20px | 1px | reference |
| 125% | 1.25 | 24px | 1px | metrics rounded to nearest even px |
| 150% | 1.50 | 30px | 2px | |
| 175% | 1.75 | 36px | 2px | |
| 200% | 2.00 | 40px | 2px | |

Rules:

- **Icons are SVG on a 16px grid** (`assets/icons/`), authored so every stroke
  sits on a half-integer coordinate with `stroke-width: 1`. At any integer or
  1.25/1.5 scale factor the strokes still land on pixel boundaries. See
  `docs/ICONS.md`. They are *drawn* at `--icon` (20px since JAN-461), which is
  the 16px grid at 1.25 — a scale the grid was authored to survive.
- **Never scale a border.** Borders are drawn with the `--hairline` token,
  which resolves to `1px` below 150% and `2px` at and above it. A **seam** is
  not a border and does not follow this: `--seam` and `--region-seam` are the
  width the band is meant to read at, and scale with the rest.
- **Round region metrics, don't scale them continuously.** Multiply the token
  by the scale factor, then round to the nearest even integer, breaking a tie
  towards even — that last clause is what makes `--icon` 24px at 125% rather
  than 26px, and 36px at 175%. `Tokens::px()` exposes this so no widget does it
  by hand.
- Chrome text is scaled by the platform font DPI; we set sizes in points for
  document text and pixels for chrome text and never mix the two in one widget.
- **Page rendering is independent of chrome scaling.** The canvas renders at
  `devicePixelRatio × zoom` from the publication's own geometry in points.
  Chrome scaling must never change where a 10pt baseline lands.

Where the scale comes from, and when it arrives (JAN-456). It is §14.26's
**Accessibility ▸ Interface scale**, 100%–200%, and `main.cpp` hands it to
`Tokens::setScale` before the application stylesheet, the chrome font or the
first window is built. Until JAN-456 it was handed to nothing: the preference
was read from the config file, bounds-checked, shown in the dialog, taken back
out of it and written again — and no widget ever asked for it. The same was
true of **Appearance ▸ Icon size**, which *is* `--icon` and now reaches it
through `Tokens::setMetric`; its default is that token's own 20px, so a launch
cannot quietly undo the size JAN-461 settled on.

A metric is read once, when the widget holding it is constructed, and the
stylesheet and the chrome font are built once per process. So both controls
take effect **at the next launch** — not at the next window, which is what the
dialog used to promise and could not deliver. The table above is asserted
against `Tokens::px` itself by `tst_theme`'s
`theScaleTableIsWhatPxActuallyDoes`, so a row moved here without the code
moving with it fails the suite.

Five metrics do **not** follow the scale, and they are the last two rules above
rather than exceptions to them. `--pasteboard-margin` is 24 mm of paper, the
one token stated in a document unit. `--window-min-w`, `--window-min-h`,
`--region-canvas-min-w` and `--region-canvas-min-h` are measured against *the
screen*: at 150% a scaled `--window-min-w` is 1536px, wider than the 1440
Jan works on, so asking for bigger text would have given him a window with a
minimum size larger than the display and no way to put it down.

---

## 3. Colour

### 3.1 Grey ramp

One cool-grey ramp drives all chrome in both themes. The light theme walks it
upwards from `grey-100`; the dark theme walks it downwards from `grey-900`.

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
| `--grey-750` | `#394149` |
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
| `--surface-chrome` | `--grey-100` | menu bar, dock background, status bar |
| `--surface-toolbar` | `--grey-150` | the icon bars, the ruler, the band round a Studio group, a Studio group's heading, the hint bar, and a view that lives in an icon bar |
| `--surface-panel` | `--grey-050` | Studio panel bodies |
| `--surface-field` | `--grey-000` | text inputs, spin boxes, galleries |
| `--surface-raised` | `--grey-000` | flyouts, popups, floating panels, menus |
| `--surface-sunken` | `--grey-150` | ruler troughs, tab strip background, slider tracks |
| `--surface-hover` | `#dbe4f2` | hover on any chrome button |
| `--surface-active` | `#cfdef5` | checked / current state |

**The light ladder was moved down a rung** (JAN-461). It used to be `--grey-050`
/ `--grey-025` / `--grey-000` for chrome, panel and field — three rungs inside
the top four L\* of the range, because a fixed step in bytes near white is
almost no step in lightness (the same 13/255 that is dL\* 3.6 off black is
dL\* 0.5 off white). The field sat **dL\* 1.4** off the panel, under
`Flat::ToneMinDL`, so there was no visible box round a combo box at all.

That did not show while every field wore a `--border` outline. With the outlines
gone (§1.2) the fill is the whole of what says a control is there, and "Noto
Serif" in a property panel was muted text floating on nothing. So chrome and
panel each drop a rung and the field keeps white: 92.6 / 96.1 / 100, which
separates every pair by dL\* 3.5 or more and gives the light theme the same
spread the dark one has always had. `--surface-sunken`, `--surface-hover` and
`--surface-active` follow them down, or they would land on the surfaces they
have to be seen against — `--accent-wash` on the new chrome is dL\* 0.6, which
is a checked toolbar button you cannot tell from an unchecked one. The wash
itself is unchanged, because it is shared with GRAPHICartist (§3.2) and it is
still right where it is used, on a white field behind a selected row.

`DesktopTheme::overridesFor` applies the same floor to the live desktop scheme,
where `QPalette::Base` is free to come back equal to the window — and on Jan's
scheme does, which is the same fault arriving by the other road.

### 3.4 Semantic surfaces — dark theme

| Token | Value |
| --- | --- |
| `--surface-chrome` | `--grey-850` |
| `--surface-toolbar` | `--grey-750` |
| `--surface-panel` | `--grey-800` |
| `--surface-field` | `--grey-900` |
| `--surface-raised` | `--grey-700` |
| `--surface-sunken` | `--grey-900` |
| `--surface-hover` | `#363e46` |
| `--surface-active` | `#24374f` |

**`--surface-toolbar` is new in JAN-361** and it is Jan's own ask, on the
window as installed: *"make the icon toolbars grey instead of black (leave the
menu colour black) and also make the borders inside the right tab the same
grey"*. The bars that hold icons used to share `--surface-chrome` with the menu
bar, so on his near-black scheme the whole top of the window was one black
field with three rows of icons floating in it and no edge anywhere — and the
only thing in the window he had ever asked to *keep* black was the menu.

So the icon bars are **a rung off the window toward the ink**, which is the same
direction every other surface in this section steps in and needs no second rule:
on a dark scheme that is lighter — "grey instead of black", which is the ask —
and on a light one it is darker.

**How far off the window is JAN-509**, and it is the second time Jan has sized
this by eye on the installed window. JAN-361 put the live scheme's bars on the
ladder's **L3** rung and the dark table's on `--grey-700`, which on his
near-black window is `#363636`; he has now looked at that and asked for the
other direction — *"make the icon bars darker grey... make the borders in the
tab darker grey"*. Both halves of that sentence are this one token, which is the
point of §3.4's next paragraph, so they move together and cannot disagree.

The live scheme drops to **L2**, `#323233` on his window — this figure read
`#282828` when JAN-509 landed and was wrong twice over: L2 off his raw `#0d0d0d`
window is `#272627`, and since JAN-511 floored the base the rungs are counted
from (below) it is `#323233`. The dark table drops
to `--grey-750`, which is a rung added for this: `--grey-800` is
`--surface-panel`, so the obvious move would have put the band round a Studio
group at dL\* **0.00** off the panel body inside it and re-opened the fault
JAN-270, JAN-461 and JAN-503 were each a pass at. At `--grey-750` the bar is
dL\* 4.88 off the panel, 8.98 off the chrome and 4.74 off `--surface-raised`,
which stays on `--grey-700`.

That last number is the one thing the JAN-361 note had to argue away and no
longer does: the bars and the thing that opens *over* the bars used to share a
rung on both the dark table and the live ladder, and now neither shares. A menu
over a toolbar is a tone step off it, which is what every other row here means
by a surface. The light table is unchanged — `--grey-150` is already the darker
direction on a light scheme, and the rung below it is `--surface-sunken`.

**JAN-509's second pass takes three more surfaces onto it**, and each was named
by Jan off the installed window rather than found by us: the **hint bar** (*"the
first line... make it match the grey borders"*), a **Studio group's heading**
(*"the block headings: Assets, Pages, Character, colour etc should also be the
same grey"*), and **a view that lives in an icon bar** (*"the last ends with a
black band/row"* — §9.1's Colour Scheme gallery, which was taking
`--surface-field` because galleries are listed with the text inputs two rows up).

The pattern across all three is one thing worth stating once: a token names a
*kind of surface*, and the kind is decided by what a thing sits in, not by what
class it is. A gallery on a panel is a field and is sunk into the panel; the
same gallery in a toolbar is cut out of the chrome, so the chrome is what it
wears. The hint bar and the heading were on `--surface-sunken` and
`--surface-chrome`, two tokens that both resolve to the same near-black on Jan's
own scheme — which is how three separately-reasoned choices arrived as one black
slab in his screenshot.

The **status bar stays on `--surface-chrome`**, deliberately. Jan named the
first of his two bottom rows and only the first, and two rows in the bars' grey
is one row again; the tone step between the two tokens is what tells them apart,
which is the same step §3.4 measures between the menu bar and the icon bars.

The same colour is what the band round a Studio group is drawn in, and that
second half is what makes this a token rather than one more value: Jan asked for
the bars and the dock's borders to be the *same* grey, so they are one token and
cannot drift apart. `--border-hard` keeps the seams it already had — the menu
bar's own underside, the `--region-cap` band between the chrome and the ruler
block, a tab pane's top and the tooltip — because those are joinery between a
region and something that is not chrome, which is the distinction §3.5 draws.
The Tools rail's own right edge was in that list until JAN-503 (*"remove the
lines around the icon bars"*) and is not a seam any more: the cap beside the
rulers was already drawing that edge, and an icon bar is told from its
neighbours by this tone step alone.

**It has to clear two surfaces, not one**, and the first draft of it did not.
`--grey-050` was the obvious light value — a rung the *other* way, toward the
paper — and `theIconBarsAreTheirOwnSurface` failed it at dL\* 0.00: that is
`--surface-panel` exactly, so the band round a Studio group would have been
drawn in the colour of the panel it is laid on and the light theme would have
lost the edge this card is about. A surface that is also a band is measured
against the bar above it *and* against the panel inside it.

**The live ladder has a floor at the dark end** (JAN-511, porting JAN-471 from
the Python suite). Everything above is a *relative* step off `QPalette::Window`,
and a relative ladder has nothing to be relative to at L\* 0. The step is 6% of
the way from a surface to the text, so what it buys is proportional to the
distance left, and sRGB is at its least linear right at black: off a pure
`#000000` window — which a scheme carrying only `background` resolves to — the
first rung is **+4.32 dL\***, the thinnest first rung any reference palette gets,
and the whole of the chrome then sits inside the bottom L\* 12 of the range. That
clears `Flat::ToneMinDL`, so the flat guard's rung-against-rung check never saw
it; what it is is the black band Jan photographed on the launcher.

So `Flat::ladderBase` lifts the window toward the ink until it clears
`Flat::LadderMinLStar` (**L\* 6.0**), up to `Flat::LadderMaxLift` (**4**) steps,
and every rung — `Flat::tone`, and each `L(n)` in `DesktopTheme::overridesFor` —
counts from there. The base moves and the rungs move with it, so the 6% spacing
they were designed with is kept; lifting one surface instead trebles that one
gap and makes it the odd one out, which is the shape JAN-471 was rejected as.

L\* 6.0 is under the L\* 7.07 of the Zoom dark screenshot the whole look was
measured off, so the reference image's own tone does not move and every earlier
judgement against it stays comparable. What moves is only the schemes darker
than that screenshot:

| scheme | window | was | floored base | lift |
| --- | --- | --- | --- | --- |
| catppuccin mocha, Jan's own | `#0d0d0d` | L\* 3.64 | `#1a1a1a`, L\* 9.26 | 1 step |
| mocha, no `surfaceContainer` | `#0a0a0a` | L\* 2.74 | `#171717`, L\* 7.74 | 1 step |
| the light fixture's Dark arm | `#1c1105` | L\* 5.94 | `#281d12`, L\* 11.75 | 1 step |
| pure `#000000` (`background` only) | `#000000` | L\* 0.00 | `#1f1f1f`, L\* 11.76 | 2 steps |
| grey text on black | `#000000` | L\* 0.00 | `#171717`, L\* 7.74 | 3 steps |

The Dark-arm row is this repository's `DesktopTheme::mirror`; the suite's own
mirror of the same fixture lands on `#1e0e04`, L\* 5.41, so its table reports
`#2a1b11` / L\* 11.39 for that one row. Two transforms, the same conclusion.

Every light scheme comes back **byte for byte**, because the clamp cannot be
entered from above: the five light reference palettes, the two static tables in
§3.3 and §3.4, and `--page` and everything else in §3.8 are all untouched.
`tst_theme`'s `theLaddersBottomRungHasSomewhereToBe` and
`aSchemeAboveTheFloorIsNotMovedAtAll` are the two halves of that, measured on
the ten palettes the suite's `tools/check-flat.py` uses and one more of our own
— grey text on black, which is the scheme that needs three steps to get out.

The **desk** is not counted off the base, and that is not an oversight: it is
derived from the document it holds (§3.8, JAN-217) and the seam off the chrome
the band is cut into (§3.5, JAN-461), so both come back unmoved on every scheme
— Jan's desk is still `#3d3d3d` and his seam still `#000000`. Flooring the
ladder widens the gap between the desk and the panel beside it and closes none.

### 3.5 Borders

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--border-hard` | `--grey-300` | `#000000` | the flat seam between two regions |
| `--border-strong` | `--grey-300` | `--grey-950` | region separators (toolbar/canvas, dock/canvas) |
| `--border` | `--grey-200` | `#1a1e23` | the ladder's L1 rung since JAN-509; no longer drawn as a line |
| `--border-subtle` | `--grey-150` | `--grey-700` | internal dividers — the menu separator, and nothing else |
| `--border-focus` | `--accent` | `--accent` | 1px focus outline plus 2px offset halo |

`--border-hard` is the one colour token that is **off the end of the tone
ladder rather than on it**. JAN-461: a hairline one rung off its surface is a
line you cannot see on a dark scheme, and what Jan asked for is a *structural*
edge — the window's regions separated by a flat band that reads as joinery, the
way a press sheet is trimmed. It is drawn at `--seam` between two chrome regions
and at `--region-seam` round the Studio dock, and it is what the desk is made
dark grey (§3.8) to be read against. Everywhere else the rule is unchanged:
surfaces are told apart by tone, and `--border`, `--border-subtle` and
`--border-strong` stay inside the ladder the flat guard measures — and since
JAN-461's third pass none of them is drawn as a visible line at rest, which is
what the fields and the toolbar separators lost.

**It is off the end of the ladder; it is not black.** It was `#000000` in both
themes for one pass, which is right on Jan's own near-black scheme and is the
old-fashioned look on a light one — black joinery on near-white chrome is an
outlined window, and it is where "black bits carried over from the dark mode"
came from. So the band is `SeamMinDL` *below the chrome*, away from the paper:
on a dark theme there is no headroom that way and it stays `#000000`, and on the
light one it lands on `--grey-300`, which clears the light chrome by dL\* 20 and
the light desk (§3.8) by dL\* 15. `Flat::seamColour` is the run-time half of the
same rule, for the band the live desktop scheme produces — it takes its hue off
the scheme, so a warm wallpaper gets warm joinery.

### 3.6 Text

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--text` | `#1b2026` | `#e6eaee` | primary labels, menu items |
| `--text-muted` | `--grey-600` | `--grey-300` | secondary labels, units, hint bar |
| `--text-faint` | `--grey-400` | `--grey-500` | disabled, placeholders, ruler numerals |
| `--text-on-accent` | `#ffffff` | `#0d1217` | text on an accent fill |
| `--text-on-active` | `--text` | `--text` | text on `--surface-active` |

`--text-on-active` is `--text` in both themes here and is still its own token,
because `--surface-active` is the one surface a live desktop scheme does not get
to be a rung of the ladder. The override picks this ink by WCAG contrast against
that fill (`Flat::inkOn`) rather than off the window, which is JAN-775 — Jan's
*"selected highlight dark over dark icon"*. In the two static themes above the
fill is a wash a rung off the panel, so the window's own ink is the right answer
and this resolves to it byte for byte.

**And the fill itself is held to the bar it is cut into (JAN-886).** A wallpaper
may hand back a `Highlight` far darker than its own chrome — Jan's light mode is
`mirrorPalette`'s turn of catppuccin-mocha and comes out `#252c5d` at L\* 20
under a toolbar at L\* 87. Knocking a pale glyph out of that is *readable* and is
still a solid block to look at, because the plate is the large mark and a 16px
glyph is the small one: measured off the installed binary, the plate was 71% of a
checked toolbar toggle and the glyph 6% of it. So where the scheme's highlight
drops more than `Flat::PlateMaxDrop` below `--surface-toolbar`, the override
fills this token with a *tint* of that highlight instead — walked out from the
ladder's base until it clears `Flat::DeskMinDL` off both the toolbar and the
panel, and no further than leaves the window's ink readable on it. `Flat::inkOn`
then returns the window's own ink with no second branch, which is the shape a
dark scheme already had: a pale plate carrying a full-ink glyph, inside the
saturated `--accent` edge `app.qss` draws round a checked control. The rule is
deliberately one-sided — a light chip in a dark field is lit, a dark block in a
light field is a hole — and `tst_theme`'s `aCheckedPlateIsNotAHoleInTheBar`,
`aPlateTheSchemesOwnHighlightCanCarryIsLeftAlone` and
`aCheckedToolIsAnIconAndNotABlock` hold all three halves of it, the last on the
pixels of a real window.

### 3.7 Icon tones (two-tone)

Every icon has exactly two tones. Chrome icons inherit these:

| Token | Light | Dark | Role |
| --- | --- | --- | --- |
| `--icon-base` | `--grey-600` | `--grey-200` | the structural outline — the shape you read |
| `--icon-accent` | `#3d7ad6` | `#79aef8` | the one part that says *what this tool does* |
| `--icon-base-active` | `--accent-strong` | `#cfe2ff` | hovered, or the selected tab of a group |
| `--icon-accent-active` | `--accent` | `--accent` | |
| `--icon-base-on-active` | `--icon-base-active` | `--icon-base-active` | knocked out of `--surface-active`, on a checked button |
| `--icon-accent-on-active` | `--icon-accent-active` | `--icon-accent-active` | |
| `--icon-disabled` | `--grey-300` | `--grey-600` | both tones collapse to this |

The `-on-active` pair exists for the reason `--text-on-active` does, and takes
its detail tone **off the ink rather than off the accent**: on a checked control
the fill already is the accent, so an accent-derived detail tone is the one part
of the icon certain to be invisible. A glyph whose outline survives and whose
detail does not is a filled shape, which is the other half of Jan's *"3 icons
everywhere are blocks"*. Qt spells "checked button" and "selected tab" with the
same `QIcon::On`, so a tab strip asks `Icons::tabIcon` for the full-ink pair
instead — a tab is an underline and a label over the panel's own surface, not a
fill.

`--icon-base` is at least 4.5:1 against `--surface-chrome` in both themes, so an
icon stays legible with the accent tone dropped. High-contrast mode sets
`--icon-accent: var(--icon-base)`, which is why no two icons in the set may
differ *only* by where the accent sits (`docs/ICONS.md` §2 rule 6).

### 3.8 Page and pasteboard

| Token | Light | Dark | Use |
| --- | --- | --- | --- |
| `--page` | `--grey-000` | `--grey-000` | the publication page; always paper |
| `--page-shadow` | `rgba(0,0,0,.28)` | `rgba(0,0,0,.55)` | 3px offset, 8px blur under the page |
| `--pasteboard` | `#8d959e` | `#3d4146` | the area around the page |
| `--pasteboard-grid` | `#7d858e` | `#4b5057` | 64px reference squares, off by default |
| `--spread-gutter` | `#b4bcc5` | `#2a3036` | the 1px seam between facing pages |
| `--page-inactive` | `#f0f1f3` | `#e8eaec` | the non-current page of a spread |

The dark theme's desk is a **dark grey and not a near-black** (JAN-461). It used
to be `#101316`, which on Jan's near-black scheme left the desk, the chrome
round it and the black seam between them as one unbroken field — he could not
see where the canvas ended. The desk is the largest flat area in the window and
it is the thing both the page edge *and* the seam are read against, so it has to
sit clear of both. `Flat::SeamMinDL` is the run-time half of the same rule, for
the desk the live desktop scheme produces — and on a light scheme it is the
*seam* that moves rather than the desk, because the desk is already pinned near
the paper by the page edge and the band has the whole range below the chrome to
move into.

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
| `--position-locked-handle` | `#e0a63b` | handles and badge on an object locked in position only |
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

### 3.11 Glass

Glass mode (§1 rule 2) makes the window see-through and lets the desktop frost
what is behind it. Jan chose that route on 30 December 2026 (JAN-1124, Route A),
and it decides what a glass token can mean: the application does not paint frost
and cannot ask for more of it in one place than another. All it can choose,
layer by layer, is **a tint and how solid that tint is painted**.

Jan then chose the look itself by eye, from real photographs of the window on
his own desktop: **strong glass in both themes, no grain** (JAN-1134, 30
December 2026). The numbers below are that choice, exactly as photographed. They
were tuned by eye on purpose, and that is Jan's call, not an oversight: a floor
computed for the worst wallpaper there is would put light glass back near the
"subtle" look he did not pick, so on light glass readability comes first from
darker text (the text rows below). The app adds solidity only when the
wallpaper actually behind the window needs it ("Readable on any wallpaper",
below).

**How the window is built.** The window is one **sheet**, painted once in one
tint (`--glass-sheet`). The menu bar, the icon bars, the Tools rail, the rulers,
the hint line and the status bar paint nothing of their own over it, so all
seven are one tint at one solidity and cannot drift apart. A Studio panel is a
**card** painted *over* the sheet (`--glass-panel`), with a rim and a gap round
it. A field or a list in a panel is one more layer painted over the card
(`--glass-field`). The area round the page *replaces* the sheet with its own tint
and solidity (`--glass-desk`).

- **Tint** is the colour a layer is painted, per theme: a colour token, which
  resolves per theme and follows the live desktop scheme (§3.4), or a literal.
  The sheet and the desk are literals: they are the wallpaper's purple, taken
  from Jan's wallpaper, and are on no ramp in this document. A layer painted over
  another is white or black, lifting or sinking what is under it.
- **Light** and **Dark** are the **solidity** in each theme: the fraction of the
  tint that is painted, from `0` (nothing) to `1` (fully solid). A fraction and
  not a percentage so it multiplies straight into an alpha. The two themes
  differ: light glass is more solid than dark.

| Token | Light tint | Light | Dark tint | Dark | Region |
| --- | --- | --- | --- | --- | --- |
| `--glass-sheet` | `#f6f0fa` | `0.45` | `#181320` | `0.25` | the one sheet under the whole window: the menu bar, the icon bars, the Tools rail, the rulers, the hint line and the status bar wear it and paint nothing of their own |
| `--glass-desk` | `#9690a0` | `0.72` | `#0f0c14` | `0.56` | the area around the page, painted in place of the sheet |
| `--glass-panel` | `#ffffff` | `0.28` | `#ffffff` | `0.06` | a Studio panel's card, painted over the sheet |
| `--glass-panel-rim` | `#ffffff` | `0.71` | `#ffffff` | `0.24` | the card's 1px rim |
| `--glass-tab` | `#ffffff` | `0.16` | `#ffffff` | `0.05` | a Studio panel tab at rest, over the card |
| `--glass-tab-selected` | `#ffffff` | `0.43` | `#ffffff` | `0.13` | the open Studio panel tab |
| `--glass-tab-border` | `#000000` | `0.16` | `#ffffff` | `0.11` | a Studio panel tab's 1px border |
| `--glass-field` | `#ffffff` | `0.35` | `#000000` | `0.20` | input boxes and lists inside a panel, over the card |
| `--glass-edge` | `#ffffff` | `0.71` | `#ffffff` | `0.35` | the window's rim, at the top of the window |
| `--glass-text` | `#000000` | `1` | `--text` | `1` | text anywhere in the glass window: on the bars, the rail, the cards, the tabs and the fields |
| `--glass-text-muted` | `#000000` | `1` | `--text` | `1` | secondary text anywhere in the glass window — the hint line, the status bar, the ruler's numerals, units, hints in empty fields, group titles, tabs — the same colour as ordinary text (JAN-1131) |
| `--glass-text-faint` | `#565656` | `1` | `#6e6e6e` | `1` | dimmed text anywhere in the glass window |

**The shapes that go with the table**, fixed numbers rather than metric tokens
because the gap and the window rim are odd and §1 rule 6 keeps metric tokens
even: a card has corner radius `10` and a gap of `5`px round it; the window rim
is `1.5`px wide with corner radius `18`, full strength at the top, 55% of it a
quarter of the way down and 35% of it at the bottom (`App::Glass` in
`app/src/app/Glass.h`). No grain: Jan dropped it.

**Text on glass.** Measured on the no-grain photographs at their weakest spot,
today's text on the light bars is 4.0 to 1 and secondary text 3.1 — under §8's
4.5. Text there has to be `10,10,10` or darker to reach 4.5, and pure black
reaches 4.9, so on light glass both are black: secondary text on a light bar
cannot be a lighter shade than ordinary text. Dimmed text nearly vanished
(`--text-faint` was 1.1 on a light panel and 1.3 on a dark one), so glass has its
own: `#565656` gives about 2 to 1 on a light bar and 2.9 on a light panel, and
`#6e6e6e` about 3.2 on a dark bar and 2.8 on a dark panel — about what solid mode
has today. Dark glass keeps today's ordinary text. Solid mode keeps its own
text colours.

**Secondary text on glass is ordinary text** (JAN-1131): the hint line, the
status bar, the ruler's numerals, units, the hints in empty fields, group titles,
tabs and column headings. On solid surfaces a lighter shade is safe because the
surface is fixed; on glass the surface moves with the wallpaper, and on light
glass there was no room for one at all.

**Readable on any wallpaper** (JAN-1131). The solidities above are Jan's chosen
look and a *starting point*: the sheet is painted at that solidity or at the
least solidity where text reads, whichever is more solid, and never less. The
desk is never less solid than the sheet. The rule is §8's 4.5 to 1 for ordinary
and secondary text, on every layer text sits on — the sheet itself (bars, rail,
rulers, hint line, status bar), a card, a card with a tab at rest or open, and a
card with a field — calculated against every colour the frost can put behind the
window, aiming at 4.6 so rounding in the desktop's blending cannot take it under.
`App::Glass::sheetColour()` in `app/src/app/Glass.h`.

- **What is behind the glass.** As Jan's desktop is set, the frost only ever
  shows the wallpaper (`decoration:blur:xray`), so that is what is planned for.
  The app reads which wallpaper the desktop shell shows from the shell's own
  settings, `background.wallpaperPath` in
  `$XDG_CONFIG_HOME/illogical-impulse/config.json` (a video's thumbnail for a
  video), scales it to cover the screen as the shell does, and averages it into
  32px cells — finer than the frost, so its extremes are at least as extreme as
  anything the frost can show. It asks Hyprland how the frost is finished
  (`decoration:blur:contrast`, `brightness`, `vibrancy`) and applies that the
  way Hyprland's shaders do, with the saturation boost at none, half and all of
  what it can add. Its `noise` is left out: a grain of a few levels either way,
  pixel by pixel, that averages out across a letter.
- **When it cannot find out** — another shell, no settings file, a wallpaper
  that will not load, a desktop that does not say how it finishes the frost —
  the backdrop is the worst there is, pure white and pure black. That puts dark
  glass at `0.79` and light glass at `0.49` with this table's text. The text
  follows the live desktop scheme (§3.4), and the floor is worked out from the
  text actually in use: on Jan's scheme dark text is a little less bright, and
  the worst case for dark glass is `0.82`.
- **When the wallpaper changes** the settings file changes, the app sees it (and
  a change to the picture itself, and the desktop re-reading its settings) and
  works the solidity out again.
- **On Jan's wallpaper today** (dark, muted purple) the chosen `0.45` and `0.25`
  already read, so the look he chose is the look he gets.
- **What it does not see:** anything the shell draws on the wallpaper (a clock
  or weather widget), and any window behind the glass if `xray` is ever turned
  off. Dimmed (disabled) text is not held to 4.5, as in solid mode.

**"Frosted more heavily" around the page means "more solid".** Under Route A the
desktop frosts the whole window by one amount. What the application *can* do is
let less of the frosted desktop through, so the desk is more solid than the
sheet the chrome wears (light `0.72` against `0.45`, dark `0.56` against `0.25`),
and the publication stays the subject.

**A field is more solid than the panel it sits in**: it is one more layer over
the card, so it is the card's lift and then some, in the colour that keeps its
contents crisp — white on light glass, black on dark.

**What is never glass.** The page (`--page`) and everything drawn on it — the
publication is solid paper in both modes (§1 rules 2 and 4), so no row in this
table may name `--page` as its tint and `tools/specgen` fails one that does.
Flyouts, dialogs, torn-off panels and the Startup Assistant stay solid.

**Pop-ups are glass only where the desktop frosts pop-ups** (JAN-1152). The
menus (the menu bar's, the right-click menus, the icon bars' and the float
bar's pull-downs), a combo box's list and the tooltips wear the window's sheet
(`App::Glass::popupSheetColour()`) with glass text over it (`app/glass-popups.qss`),
keeping their edge and their solid highlighted row. But Hyprland frosts a
window's pop-ups by one switch for every application, `decoration:blur:popups`,
which does not look at a window's `no_blur` rule, and it throws away any pixel
of a frosted pop-up less solid than `decoration:blur:popups_ignorealpha` — so
the app asks for both, paints a pop-up's sheet at least a hundredth above that
floor, and with the switch off (Jan's desktop until it is turned on, the shell's
default) keeps every pop-up solid, as it always was. On Windows pop-ups stay
solid: only the main window asks for Mica.

**The seams.** The seam under the menu bar stays, solid, in glass mode exactly as
in solid mode: it is `--border-hard` at `--seam`, and it has no glass token
because it is not glass. **There is no line under the horizontal icon bar.** In
glass mode the icon bar, the cap below it and the ruler are all the one sheet,
and no seam, hairline, cap or shadow is drawn there (`tst_glass` fails if one
comes back). Jan's approved concept pictures show a thin line in that place and
he has said it must not exist. In solid mode that edge is the `--region-cap`
band of §5.3 in `--surface-toolbar`, the bars' own grey, so solid mode has no
line there either, and is unchanged by this section.

**Shared with GRAPHICartist.** The token names and the layers are written so
GRAPHICartist can take this table (JAN-1123, Stage 7): one sheet, cards on it,
fields on the cards, the desk in place of the sheet. The sheet and desk tints are
Jan's wallpaper and not the grey ramp of §3.1, so they are a choice GRAPHICartist
makes again with its own photographs, not a value it inherits. The tints are
fixed per theme for now; deriving them from the live desktop scheme would mean
reading desktop settings while the app runs, which is a separate question.

**Who reads it.** `tools/specgen` generates the table into `spec/tokens.json` as a
`glass` object of its own, beside `colour` and not in it, so it never reaches the
colour table or the palette. `Tokens::glassColour()` reads it, and `app/glass.qss`
names it as `@glass-…`; both only while the main window wears glass (§3.12).

### 3.12 The see-through window

The window half of glass mode (JAN-1129, Stage 2). It decides *whether* the
window wears glass; §3.11 is what it wears.

- **One stored setting, off by default:** `glass` in the preferences file
  (`App::Preferences::glass`). `PAGEDESIGNER_GLASS=1` forces it on for one run
  and `=0` forces it off, without touching the file. The Options switch is a
  later stage.
- **The window is made see-through only before it exists**, so only when glass
  is wanted, the platform is a Wayland desktop, and the run is not
  photographing (`--screenshot`, `--howto-shots`). The offscreen platform — the
  tests, `tools/guidegen`, `tools/bookgen`, `tools/howto-shots.sh` — is never
  see-through, and every picture the window takes of itself is taken solid.
- **See-through is not glass.** Until the desktop says it is frosting this
  window, every surface is painted solid and the window is pixel-for-pixel the
  solid look. The app asks Hyprland over its own socket —
  `getoption decoration:blur:enabled`, then `getprop <window> no_blur` and
  `getprop <window> opaque` — and wears glass only on a clear "frosted". No
  answer, a window it does not list, or a desktop that is not Hyprland is
  solid. It asks again when the desktop re-reads its settings
  (`configreloaded`) and when the window is activated. `app/src/app/Glass.h`.
- **Glass from the first frame** (JAN-1152). Hyprland can only answer for a
  window that is already on the screen, and waiting for it opened the window
  solid and turned it to glass about a quarter of a second later (233–267 ms,
  measured). So the last answer is kept (`glass/desktopFrosts` in the app's
  settings) and the next start wears it before its first show; the desktop is
  asked as before and a different answer wins and is kept in turn. The price:
  the first start after the desktop stops frosting PAGEdesigner shows unfrosted
  glass until the answer comes, at the sheet's worst-case solidity.
- **What wears glass:** the docked chrome only, through `app/glass.qss`, which is
  appended to `app.qss` while glass is on. Every selector in it starts at
  `QMainWindow#MainWindow`, so the Startup Assistant, torn-off panels, flyouts
  and dialogs keep their solid surfaces (`tst_glass` holds this); the pop-ups
  have their own layer, `app/glass-popups.qss`, under the rule in §3.11. The desk
  and the rulers paint themselves, and replace what is under them
  (`CompositionMode_Source`) rather than blend over it, so a scroll cannot
  smear. They and the sheet read §3.11 through `Tokens::glassColour()`.
- **Changing the setting** while the app is open takes effect at once in a window
  that was opened with glass on (off, and on again). Turning it on in a window
  opened with it off takes effect at the next start: a window cannot be made
  see-through once its native window exists, and recreating a running main
  window's native window is not safe.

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
| `--type-xs` | 12px | 14px | 400 | ruler numerals, swatch captions, page-number badges |
| `--type-sm` | 13px | 16px | 400 | toolbar labels, panel bodies, status bar, hint bar |
| `--type-md` | 14px | 18px | 400 | menu items, dialog bodies, tree rows |
| `--type-lg` | 16px | 20px | 600 | panel group titles, dialog section headings |
| `--type-xl` | 22px | 28px | 600 | Startup Assistant headings only |
| `--type-num` | 13px | 16px | 400 | numeric fields — tabular figures, `font-variant-numeric` |

`--type-num` exists because a spin box whose digits change width makes a
toolbar jitter as a value is dragged. Every `spin`, `slide` and ruler readout
uses it.

The scale moved up two points across the board in JAN-461. "Dense first" (§1
rule 1) is about *rows*, not about type: a 24px menu row set in 11px is not
dense, it is small, and on a 1440-wide screenshot of the real window Jan could
not read the menu bar. The row metrics in §5.2 moved with it, so the density is
unchanged — every row still holds exactly its one line of text and its icon,
with the same air round them as before.

`--type-base` and `--type-fine` (§5.2) are this table's `--type-md` and
`--type-xs` as numbers the application can read. Only the metric tables are
flattened into `Tokens::px`, and the two sizes the C++ sets by hand have to come
from somewhere: the chrome font is set on `QApplication` rather than in the
stylesheet — a `font-size` in QSS outranks every `setFont` a widget makes, which
would take the font pickers' own previews with it — and the ruler paints its
numerals itself. Move a size here and move it in §5.2; nothing else in the five
needs a number at run time.

One `QApplication::setFont` is not enough to do it, which JAN-456 found the
hard way. Qt keeps a **second, per-class font table**; a platform theme fills
it from the desktop's own settings, and it beats the application's default
font. On Jan's session — `QT_QPA_PLATFORMTHEME=kde` —
`QApplication::font("QMenuBar")` was his desktop's 10pt menu font while
`QApplication::font()` held this table's 14px, so neither `--type-base` nor the
interface scale moved a single letter in the menu bar. Under Fusion, which is
what every offscreen render the suite had ever shot used, it worked correctly:
the same shape as JAN-218, one table over. `DesktopTheme::applyChromeFont`
restates the *size* against every class a theme is allowed to claim, leaving
each class's family alone, and it is called after **every** `setStyleSheet` —
setting a sheet is what rebuilds the table, and Jan's wallpaper re-applies the
sheet on its own. `tst_theme`'s
`theChromeTextIsTheSpecsSizeAndNotTheDesktops` holds both halves.

---

## 5. Metrics

### 5.1 Spacing

| Token | px | Use |
| --- | --- | --- |
| `--space-0` | 0 | |
| `--space-1` | 2 | inside a control, between an icon and its arrow |
| `--space-2` | 4 | between controls in a toolbar group |
| `--space-3` | 6 | toolbar end padding, panel row gap |
| `--space-4` | 8 | panel body padding, dialog control gap |
| `--space-5` | 12 | between panel sections |
| `--space-6` | 16 | dialog margin |
| `--space-7` | 24 | Startup Assistant gutters |

### 5.2 Controls

| Token | px | Notes |
| --- | --- | --- |
| `--icon` | 20 | the icon inside a chrome button, and the raster `--btn` is sized round; §14.26's Appearance ▸ Icon size replaces it |
| `--btn` | 28 | square toolbar button, 20px icon centred |
| `--btn-arrow` | 11 | the dropdown half of a `split` |
| `--btn-sm` | 24 | panel-header buttons, 20px icon, 2px air |
| `--field-h` | 26 | every `drop` / `combo` / `spin` / `slide` / `text` |
| `--field-w-num` | 64 | a length or size field, e.g. `210 mm` |
| `--field-w-num-sm` | 50 | a percentage or count, e.g. `100%`, `3` |
| `--field-w-angle` | 58 | `-12.5°` |
| `--field-w-pt` | 54 | a point value, e.g. `10.5 pt` |
| `--field-w-font` | 160 | the `fontbox` |
| `--field-w-style` | 140 | the `stylebox` |
| `--field-w-wide` | 120 | fill type, line style, chart type |
| `--swatch` | 26 | a colour button |
| `--swatch-cell` | 20 | a cell in the Swatches panel grid |
| `--gallery-cell` | 44 | a cell in a toolbar `gallery` popup |
| `--asset-cell` | 72 | a cell in the Assets / Gallery panel grid |
| `--page-thumb-w` | 64 | a page thumbnail in the Pages panel |
| `--row` | 24 | a `tree` or list row inside a panel |
| `--menu-row` | 28 | a menu item row |
| `--menu-gutter` | 24 | the check/icon column of a menu |
| `--tab` | 28 | a Studio tab-strip tab |
| `--sep` | 7 | a `sep`: 1px rule with 3px either side |
| `--indent` | 12 | one `tree` indent level |
| `--toggle-col` | 16 | a per-row toggle column in a `tree` |
| `--indicator` | 16 | the tick box of a `check`, a menu check and an item-view check |
| `--scrollbar` | 8 | the room a scroll bar takes, at rest and hovered alike |
| `--scrollbar-inset` | 2 | the strip either side of the thumb at rest, so the thumb is 4px |
| `--slider-track` | 4 | |
| `--slider-thumb` | 12 | |
| `--handle` | 7 | an on-canvas resize handle |
| `--handle-hit` | 11 | its hit area |
| `--hairline` | 1 | 2 at 150% and above |
| `--seam` | 2 | a flat `--border-hard` edge between two chrome regions |
| `--radius-sm` | 3 | a box too small for 6: a list or tree row, a spin button |
| `--radius` | 6 | buttons, fields, panels |
| `--radius-lg` | 6 | floating panels, dialogs, popups |
| `--radius-pill` | 999 | as round as the box goes — never written out; see below |
| `--type-base` | 14 | the chrome text size, set on `QApplication`; §4's `--type-md` in pixels |
| `--type-fine` | 12 | ruler numerals and swatch captions; §4's `--type-xs` in pixels |

`--seam` is not a hairline and is deliberately not derived from one. A hairline
is a *rule* — it divides two things that are already the same kind of thing, and
it scales with the display so it stays one device line. A seam is **joinery**:
it is as wide as it is because it has to read as a deliberate black band at any
size, and it never thins to a hairline at 100%. `--region-seam` (§5.3) is the
wider one, round a Studio group and a float.

#### The radius and scroll-bar rows are not ours alone (JAN-871)

`--radius-sm`, `--radius`, `--radius-lg`, `--radius-pill`, `--scrollbar` and
`--scrollbar-inset` are **`spec/shared-metrics.json`**, one table committed
byte-identical to this repository, `graphicartist` and
`just-a-collection-of-apps`. `tst_theme`'s
`theThreeBuildsShareOneRadiusVocabulary` fails a value in this table or in
`spec/tokens.json` that disagrees with it, and
`just-a-collection-of-apps`' `tools/check-metrics.py --ga DIR --pd DIR` fails
when the three copies of the table are not the same bytes.

It exists because the three had drifted with nothing comparing them. A control
was 6 in the Python suite, **3 here** and 4 in GRAPHICartist; a dialog was 6, 6
and 8. So the same button was three shapes across three applications Jan runs
side by side — while the colour half of JAN-204 had already converged on twenty
identical `QPalette` roles and one 6% ladder. Three green guards in three
repositories is exactly how that survived.

The scale adopted is the Python suite's: it is the build Jan has had installed
since 4 December without objecting to it, and the only one of the three that had
a pill at all. What moved here is `--radius` 3 → 6, `--scrollbar` 10 → 8 and
`--scrollbar-inset` 3 → 2; `--radius-lg` was already 6, and `--radius-sm` and
`--radius-pill` are new.

`--radius-sm` is new rather than inherited, and it is a correction to the
*"one small radius, everywhere"* the slider rule used to cite: at 3 that was one
number doing two jobs, and at 6 it stops being able to. On anything under 12 a 6
is not a rounder corner but most of a circle — and in a stylesheet a *square*
one, because Qt drops a radius above half the box instead of clamping it. Three
things moved onto it rather than following `--radius` up: a `tree` or list row
(`QAbstractItemView::item`, 24px), and `ModernStyle`'s **tick box** (16px) and
**focus ring**, both of which drew at `--radius` and would otherwise have become
squircles. All three are 3 today and were 3 yesterday, which is the point: the
small radius did not change, it stopped sharing a name with the one that did.
GRAPHICartist draws the same tick box and the same ring at its own
`--radius-sm`, so the two windows agree about what a tick box is.

`--radius-lg` being the same 6 as `--radius` is the suite's reading and not two
tokens quietly merged: a menu is a card that happens to be above the window.
Both names stay, because they are two different questions and a future answer
may differ again.

#### `--radius-pill`, and why it is never written out

999 is the CSS idiom: a browser clamps an over-large radius to half the box and
gives you a pill. **Qt does not clamp — it drops the rounding entirely.**
Measured on a 24px button, 12 rounds and 13 is already a square corner, so a
literal `999px` in a stylesheet draws a rectangle (JAN-216, in the Python suite,
where it cost four sites).

`Flat::RadiusPill` has been in this build since JAN-511 and had **no uses**, so
the token existed and the shape did not. It has them now, and `app.qss` reaches
them through **`@@pill-<metric>`**, which `Tokens::stylesheet` resolves to
`Flat::pill()` of that metric — the clamp, applied to the box the pill is
actually drawn on. There are three, and they are the three sub-controls the
Python suite makes pills of:

| reference | box | drawn |
| --- | --- | --- |
| `@@pill-scroll-rest` | `--scrollbar` − 2 × `--scrollbar-inset` = 4 | 2 |
| `@@pill-slider-track` | `--slider-track` = 4 | 2 |
| `@@pill-slider-thumb` | `--slider-thumb` = 12 | 6 |

`scroll-rest` is the one box that is not itself a token, because the thumb at
rest is a derivation and the shared table checks it as one. It is computed from
the two scroll-bar tokens, so moving `--scrollbar` moves the pill with it.

The suite's segmented tab strip is **not** a pill, which is worth saying because
it is easy to assume from JAN-204's screenshot: `QTabBar::tab` there is
`FLAT_R_CARD`, a 6px card, and a Studio tab here is the same 6px card. The pill
is a scroll thumb and a slider, in all three builds.

A scroll bar is a line until it is pointed at. `--scrollbar` is the room it
takes and does not change with state — a bar that grew under the pointer would
reflow the view it is scrolling — and `--scrollbar-inset` is how much of that
room is left empty either side of the thumb at rest, which leaves a 4px line.
Hovering the bar drops the inset and the thumb fills the 8px. Jan, 5 December,
across all three code bases: *"The scroll bars throughout the new apps seems too
wide. Make them narrower (possibly practically just lines that grow when hovered
over)."* This application was the widest of the three and the one he will have
been looking at: a 12px bar with a 12px thumb in it, on a painted
`--surface-sunken` track. The track is gone with it; what is behind the bar
shows through.

The inset is **the bar's own padding**, not a margin on the thumb, and that is
forced rather than chosen. Qt will not carry a widget-level `:hover` into a
sub-control — `QScrollBar:hover::handle` is not a selector it honours, measured
on Qt 6.12 — and `QScrollBar::handle:hover` only fires with the pointer inside
the thumb's own rect, which at 4px wide is a target nobody hits on purpose.
Padding on the `QScrollBar` rule shrinks the groove the thumb is laid out in,
and `QScrollBar:…:hover` on that same rule fires anywhere over the bar's full
width, which is the behaviour the paragraph above describes.

### 5.3 Regions

Stated at 100%. The authority on how they compose is `docs/UI-SPEC.md` §2.

| Token | px | Notes |
| --- | --- | --- |
| `--region-title` | 30 | 56 when the Publications tab strip is showing |
| `--region-menubar` | 48 | double, JAN-461 — the one region that is not sized by what it holds |
| `--region-toolbar` | 32 | each of the three toolbar rows |
| `--region-context` | 32 | the context toolbar; never hidden |
| `--region-tools` | 34 | the Tools rail, left edge |
| `--region-tools-2col` | 60 | the two-column Tools rail preference |
| `--region-ruler` | 20 | horizontal and vertical |
| `--region-studio` | 320 | the Studio dock |
| `--region-studio-min` | 260 | |
| `--region-studio-max` | 480 | |
| `--region-studio-rail` | 26 | collapsed Studio |
| `--region-bottom` | 148 | the bottom dock (Chart Data, WritePlus preview) |
| `--region-bottom-grip` | 12 | collapsed bottom dock |
| `--region-status` | 28 | |
| `--region-hint` | 26 | |
| `--region-seam` | 4 | the band round a Studio group and a float |
| `--region-studio-gap` | 15 | the band the dock layout drags between two Studio groups |
| `--region-cap` | 4 | the seam between the rulers and the chrome above and left of them |
| `--region-canvas-min-w` | 320 | the window stops shrinking past this |
| `--region-canvas-min-h` | 240 | |
| `--window-min-w` | 1024 | |
| `--window-min-h` | 700 | |
| `--pasteboard-margin` | 92 | 24 mm at 100%; the minimum air around the page |

The Studio went from 272 to 320 in JAN-461, and that is arithmetic rather than
taste: a group's tab strip holds three or four tabs of icon-plus-label, the
labels are now 14px, and at 272 the third tab was clipped to `Prefl ‹ ›` on
every group. A tab strip that overflows is a panel you have to go looking for.
The `--region-seam` band round each group costs 8px of the width as well.

`--region-studio-gap` is **15 because of what it adds up to**, and that is the
only reason. Jan, 11 December: *"the black gaps between the sections on the
right tab need to be much wider... about 0.5cm"*. What a person sees between two
stacked Studio groups is the upper group's own `--region-seam` and the separator
the dock layout drags, touching and in the same colour, so the band is
`4 + 15 = 19px` — and 19px is 0.5 cm at 96 dpi (0.5 cm is 0.1969 in, 18.9 px).

It reaches the layout through `PM_DockWidgetSeparatorExtent`, and Qt reads that
metric **once for the whole dock layout** — so for as long as the hint bar was a
dock, this number was also the empty band at the base of the window, measured
`y 832-846, #1a1a1a` on Jan's session at `c62dd25` and asked to be removed three
times. The hint bar is a toolbar now and a toolbar area has no separator, so the
two no longer share a number and neither can be fixed at the other's expense
(JAN-596, UI-SPEC §13.6).

**The lower group's seam is not part of it**, and assuming it was is how this
first came out at 15px against an ask for 19. A group's band is drawn round the
`#dockGroup` wrapper and the wrapper sits *below* the group's title bar, so what
follows the separator is the title bar of the group beneath, not its border. The
arithmetic looked right on paper and the band on screen was four pixels short of
it; it took a pixel scan of a real render to see, and
`theChromeRoundTheWorkHasTheAirAskedFor` measures the rendered band now rather
than summing tokens.

Widening `--region-seam` instead would have
been the obvious edit and the wrong one: it is drawn on all four sides of every
group, so it would have taken 0.5 cm off the dock's usable width twice over and
put the tab strips back to the clipping the paragraph above is about.

`--region-cap` is the seam between the rulers and the chrome above and to the
left of them, and it is the other half of the same ask: *"the ruler top and
left need a cap between them and the icons"*, and *"drop the left side icons a
bit so they dont run into the horizontal icons"*. The horizontal ruler used to
begin in the pixel below the context toolbar and the vertical one in the pixel
beside the Tools rail, so a 20px strip of numerals read as one more row of
chrome rather than as the edge of the work. It is a layout margin on the canvas
area rather than a border on anything — `MainWindow::buildCanvasArea` is where
it is spent — and `--border-hard` is what shows through it. It was the bars'
own grey for one build, which measured as no cap at all: grey air under a grey
toolbar is a toolbar 4px taller.

`--field-w-font` is a **minimum and not a fixed width**, and the Character
panel is where that matters. An editable `QComboBox` sizes its own minimum to
the longest item it holds; the fontbox holds every family on the machine, so
on a laptop with the Noto set installed its minimum was wider than the dock and
the panel grew a horizontal scroll bar under it with the chevron clipped off
the right edge. The row stretches the fontbox past 160 whenever there is room —
it may just not *demand* more than the token (JAN-450).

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
| checked | `--surface-active` | `--border` | `--icon-base-on-active` / `--icon-accent-on-active` | `--text-on-active` |
| checked + hover | `--surface-active` over `--surface-hover` | `--border` | the `-on-active` tones | `--text-on-active` |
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
| `--text` on `--surface-chrome` | 13.7:1 | 11.5:1 | 4.5 | pass |
| `--text` on `--surface-panel` | 14.9:1 | 10.1:1 | 4.5 | pass |
| `--text-muted` on `--surface-chrome` | 5.0:1 | 7.2:1 | 4.5 | pass |
| `--text-muted` on `--surface-panel` | 5.5:1 | 6.4:1 | 4.5 | pass |
| `--text-faint` on `--surface-field` | 2.8:1 | 3.8:1 | 3.0 | **light theme misses** |
| `--text-on-accent` on `--accent` | 4.9:1 | 6.7:1 | 4.5 | pass |
| `--text-on-active` on `--surface-active` | 12.0:1 | 10.0:1 | 4.5 | pass |
| `--icon-base-on-active` on `--surface-active` | 4.9:1 | 9.2:1 | 3.0 | pass |
| `--icon-base` on `--surface-chrome` | 5.0:1 | 9.3:1 | 3.0 | pass |
| `--icon-base` on `--surface-raised` | 6.0:1 | 5.8:1 | 3.0 | pass |
| `--icon-accent` on `--surface-chrome` | 3.5:1 | 6.1:1 | 3.0 | pass |
| `--icon-accent` on `--surface-raised` | 4.2:1 | 3.8:1 | 3.0 | pass, tightest in the set |
| `--border` on `--surface-chrome` | 1.2:1 | 1.2:1 | — | decorative, exempt |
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

This table can only audit the two themes in §3, and a machine with a desktop
scheme to follow runs neither of them: `DesktopTheme::overridesFor` recolours
every chrome token off the live palette. The two `-on-active` rows are therefore
the *static* half of the claim; the live half is
`TestTheme::theSelectedFillCarriesInkThatReadsOnIt`, which measures the same
floors against each scheme fixture and both mirrorings, and which exists because
JAN-775 is a light scheme (window L\* 94) whose `Highlight` is L\* 40, below
every one of its own four chrome rungs — a case no table of two polarities can
contain.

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
explicit override in Tools ▸ Options ▸ Appearance and in View ▸ Appearance.

That override is **one setting for the whole "just a…" collection**, not this
application's own: it is kept in `~/.local/share/justapps/theme.json` as
`{"mode": "auto"|"light"|"dark"}`, which the seven Python applications and
`just a… GRAPHICartist` read and write too (JAN-256, JAN-309). So a scheme
picked in any of their windows moves this one while it is open, and a scheme
picked here moves theirs. `PAGEdesigner.conf`'s `theme` key — "system", "light"
or "dark" — shadows that file, and is what a machine with none of the rest of
the collection installed reads on its next launch. `app/src/app/SuiteTheme.h`
carries the reasoning, including why the path is expanded from `$HOME` rather
than from `XDG_DATA_HOME`.

**An override the desktop scheme cannot answer is mirrored, in L\*a\*b\*.** Jan
runs a dark scheme and asks for a light window; there is no light scheme on disk
to read, so every palette role is turned over about mid-grey — `L*` becomes
`100 - L*`, with `a*` and `b*` carried across untouched. Mirroring lightness
mirrors luminance, so a contrast pair the scheme designed stays a contrast pair
rather than being replaced by a colour this application invented.

The space matters and JAN-461 is what it cost. This was done in HSL first, which
preserves `S` — and `S` is not a colourfulness, it is a *fraction of the room
left at that lightness*. A pale tint is `S` near the maximum, and the same `S`
low down the range is a fully saturated deep colour: his `#c2c1ff` accent
mirrored to `#00003e`, which has the right hue and the right chroma in bytes and
is a **black** to look at. That one number was the light window's selection
fill, its focus ring, its checked tool and the accent half of every two-tone
icon — the "black bits carried over from the dark mode". In L\*a\*b\* the same
turn lands on `#252c5d`, a navy that reads as one. A neutral mirrors to within
two or three values either way, so the grey ladder — which is nearly all of the
chrome — is unmoved by the change.

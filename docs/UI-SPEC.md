# UI specification

What the application looks like, region by region and control by control, so
`P1` is assembly rather than guesswork.

- Metrics come from `docs/DESIGN-TOKENS.md` §5 and are stated at **100% scale**.
- Behaviour is derived from the published PagePlus user guides in
  `docs/reference/`. Page references are `(x9. NN)` for
  `pageplus-x9-user-guide.pdf` and `(x5. NN)` for `pageplus-x5-user-guide.pdf`.
  Where only the longer X5 guide describes something X9 still has, the X5
  reference is given.
- Labels here are **our** wording. Where a PagePlus term is the clearest name
  for a thing, `docs/CLEAN-ROOM.md`'s rename table applies and our term is used
  throughout. Internal notes may still say "QuickShape" when naming the thing
  we are matching.
- Icon ids resolve to files in `assets/icons/` — see `docs/ICONS.md` §5 for how
  a control's icon id is derived from its label rather than listed per row.

> **Clean-room.** Nothing in this document is copied from a Serif binary,
> resource file or source. It is a description of layout and interaction derived
> from published documentation, written by us, using our own labels, our own
> metrics and our own icon set.

---

## 1. Conventions

### 1.1 Control vocabulary

Every control in this spec is one of these. There are no others; if a new
interaction is needed it gets added here first. `tools/specgen` rejects any
control whose type is not in one of the two tables below, so this really is
closed.

**Toolbar controls.** The only things that may appear on the Standard,
Attributes, Arrange or context toolbars.

| Code | Control | Metrics |
| --- | --- | --- |
| `btn` | momentary icon button | 26×26, 16px icon |
| `tgl` | sticky toggle button | 26×26 |
| `radio` | mutually exclusive run of `tgl` | 26×26 each, no gap within the run |
| `split` | split button: the icon half re-applies the current value, an 11px arrow half opens a menu, flyout or gallery | 26+11 |
| `drop` | dropdown list | 22 tall, width per content |
| `combo` | editable dropdown — type a value or pick one | 22 tall |
| `spin` | numeric field with up/down steppers | 22 tall, widths in tokens §5.2 |
| `slide` | numeric field with an 11px arrow revealing a horizontal slider popup | 22 tall |
| `swatch` | colour button, opens the colour popup | 22×22 |
| `gallery` | dropdown grid of thumbnails | 44px cells |
| `fontbox` | editable font-name combo whose rows render in their own typeface, with hover in-situ preview on the page (x9. 60) | 22 tall, 160 wide, 20px popup rows |
| `stylebox` | editable text-style combo whose rows render in their own formatting, ending in the Clear Formatting / Reapply Styles commands; typing a new name and pressing Enter defines a style from the selection (x5. 136) | 22 tall, 140 wide |
| `text` | single-line text field | 22 tall |
| `label` | static text, `--text-muted` | — |
| `sep` | vertical 1px rule with 3px either side | 7 wide |

`slide` is used wherever a guide describes a value that is dragged rather than
typed — Feather, Opacity, Blur, Tracking. It accepts typed input too; the
slider is an affordance, not the only path.

`fontbox` and `stylebox` are the two types this application has that
GRAPHICartist does not. Both exist because the guides describe the control
rendering its own content — a font list showing each face in that face, a style
list showing each style formatted — and a `combo` that renders its rows in the
chrome font is a different control, not a styling detail.

**Panel controls.** Panels get six more, because a 320px-wide body can hold
two-dimensional controls a 32px row cannot. They are panel-only: none of them
may appear on a toolbar.

| Code | Control | Metrics |
| --- | --- | --- |
| `grid` | scrollable grid of cells — swatches, thumbnails, page or asset previews | cell size per panel; 2px gutter; 1px cell border |
| `tree` | indented list with expanders and per-row toggle columns | 20px rows, 12px indent per level, 16px toggle columns |
| `strip` | horizontal scrolling list of numbered thumbnails | 64px cells, 8px gutter, horizontal scroll only |
| `sheet` | spreadsheet grid: editable cells, row and column headers, formula entry | 20px rows, 64px default column, headers 20px |
| `curve` | editable 2-D curve: draggable points over a grid with a numeric readout | ≥96 tall, full panel width, 8px margin |
| `spectrum` | 2-D colour field: hue across, white along the top edge and black along the foot; click or drag picks the colour under the pointer | ≥140 tall, full panel width, 1px border |
| `anchor` | 3×3 radio grid picking a bounding-box or page reference point | 48×48, 16px cells |
| `check` | labelled checkbox | 16px box, 20px row |
| `seg` | segmented run of text buttons — a `radio` whose members are words, not glyphs | 22 tall, 20px label padding |
| `compound` | a named cluster of the above whose internal layout is specified where it is used | per use |

`check` and `seg` exist so that a boolean or a short word-choice inside a
320px panel is not forced to invent a glyph. A `tgl` and a `radio` on a toolbar
must be iconic because there is no room for a label; in a panel there is, and
"Keep With Next" as a checkbox is clearer than any 16px drawing of the idea.
Neither may appear on a toolbar.

`compound` is the escape hatch and it is spelled out at each use. There are
three in the whole spec: the Colour panel's line/fill swatch pair, the Pages
panel's two-window split, and the Transform panel's position/size block.

### 1.2 Units

Length fields take the publication's measurement unit (§13.1) and accept any
unit suffix on input — `12mm`, `0.5in`, `3p6`, `18pt`, `2cm` — converting on
commit. Line widths are always points, with the literal `Hairline` accepted
(x5. 199). Angles are degrees to one decimal. Percentages are integers unless
noted. Text sizes are points to one decimal.

A field showing a value that differs across a multiple selection shows an em
dash; see tokens §6 for the **mixed** state.

### 1.3 Reading the context-toolbar tables

Controls are listed **in left-to-right order**. `Zone` is the collapse group
(§8.2). `sel` in Notes means the control enables only with a selection. `sub`
means it enables only with a sub-selection — a node, a cell, a range of text.
A row whose Control cell is `` `sep` `` is a separator and carries no number.

Each §9 section states an `Icons:` prefix. A `btn`, `tgl`, `radio` or `split`
row's icon id is that prefix plus the slug of its label, unless the Notes cell
names one explicitly in backticks. `tools/specgen` resolves every row this way
and fails if the resulting file does not exist in `assets/icons/`.

---

## 2. Window regions

### 2.1 Layout

```
┌──────────────────────────────────────────────────────────────────────────────┐
│ ▣ just a… PAGEdesigner — untitled-1.pagc                      ─  □  ✕       │ 30  title bar
├──────────────────────────────────────────────────────────────────────────────┤
│ File Edit View Insert Format Table Text Tools Arrange Window Help           │ 48  menu bar
├──────────────────────────────────────────────────────────────────────────────┤
│ [new][open][save]│[pdf][print][preview]│[cut][copy][paste]│[undo][redo]│[⌕] │ 32  Standard
├──────────────────────────────────────────────────────────────────────────────┤
│ [fill][line][width][style][fx][3D][crop]│ … │[order][align][group][join]    │ 32  Attributes + Arrange
├──────────────────────────────────────────────────────────────────────────────┤
│ CONTEXT TOOLBAR — swaps completely per selection type, then per active tool  │ 32  context toolbar
├────┬────────────────────────────────────────────────────────┬────────────────┤
│    │ ░░░░░░░░░░░░░░░ horizontal ruler ░░░░░░░░░░░░░░░░░░░░░ │ ╔════════════╗ │ 20  ruler
│ ▣  ├──┬─────────────────────────────────────────────────────┤ ║ Pages │Lay…║ │ 28  tab strip
│ ▣▸ │▓▓│                                                     │ ╟────────────╢ │
│ ▣  │▓▓│   ┌ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ┐  bleed      │ ║  group 1   ║ │
│ ▣  │▓▓│   │ ┌───────────────────────────────┐ │             │ ╚════════════╝ │
│ ── │▓▓│   │ │ ·  ·  ·  ·  ·  ·  ·  ·  ·  ·  │ │  margin     │ ╔════════════╗ │
│ ▣▸ │▓▓│   │ │ ·                          ·  │ │             │ ║ Char │Para ║ │
│ ▣  │▓▓│   │ │ ·        PAGE  1           ·  │ │             │ ╟────────────╢ │
│ ── │▓▓│   │ │ ·                          ·  │ │             │ ║  group 2   ║ │
│ ▣▸ │▓▓│   │ │ ·  ·  ·  ·  ·  ·  ·  ·  ·  ·  │ │             │ ╚════════════╝ │
│ ── │▓▓│   │ └───────────────────────────────┘ │             │ ╔════════════╗ │
│ ▣▸ │▓▓│   └ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ┘             │ ║ Swatch│Sty…║ │
│ ▣  │▓▓│                                                     │ ╟────────────╢ │
│ ▣  │▓▓│              pasteboard                             │ ║  group 3   ║ │
│ …  │▓▓│                                                     │ ╚════════════╝ │
├────┴──┴─────────────────────────────────────────────────────┴────────────────┤
│ ═════════════════ bottom dock grip (collapsed) ══════════════════════════════│ 12
├──────────────────────────────────────────────────────────────────────────────┤
│ Pointer │ ⌖ 142.0, 88.5 mm │ Master A │ ◀◀ ◀ 1/12 ▶ ▶▶ + │ ⊞⌶⌁ │ ⊖─●─⊕ 100%▾ │ 28  status bar
├──────────────────────────────────────────────────────────────────────────────┤
│ Click to select an object. Drag a handle to resize; Shift keeps proportions.  │ 26  hint bar
└──────────────────────────────────────────────────────────────────────────────┘
  34      20                                                        320
tool rail v.ruler                                                 Studio dock
```

### 2.2 Region metrics

| Region | Size | Resizable | Collapsible | Notes |
| --- | --- | --- | --- | --- |
| Title bar | 30 h | — | — | frameless; grows to 56 to host the Publications tab strip when more than one publication is open |
| Menu bar | 48 h | — | — | double height (JAN-461); items centred in it |
| Standard toolbar | 32 h | — | yes (View ▸ Toolbars) | §4's default set, not all twenty-two of its controls (§4.1, JAN-476) |
| Attributes toolbar | 32 h | — | yes | shares row 2 with Arrange, left-aligned; **off by default** (§5, JAN-476) |
| Arrange toolbar | 32 h | — | yes | shares row 2 with Attributes, right-aligned; **off by default** (§6, JAN-476) |
| Context toolbar | 32 h | — | yes (View ▸ Toolbars) | the primary control surface, and the only row on by default beside Standard; hidden while it would be §9.1's publication bar (§8.1, JAN-476) |
| Tools rail | 34 w | no | yes | left edge, full height between context toolbar and status bar |
| Horizontal ruler | 20 h | — | yes (Ctrl+R) | |
| Vertical ruler | 20 w | — | yes (Ctrl+R) | |
| Canvas | flex | — | — | min 320×240 before the dock is forced to collapse |
| Studio dock | 320 w | 260–480 | yes → 26 rail | right edge; 272 until JAN-461, where four 14px tab labels stopped fitting |
| Bottom dock | 148 h | 96 – 50% of canvas | yes → 12 grip | hosts Chart Data, Charts, Images and Story — Story is the WritePlus row, the same galley §14.5 holds (JAN-683) |
| Status bar | 28 h | — | no | |
| Hint bar | 26 h | — | yes (Tools ▸ Options) | |

Minimum window **1024 × 700**. At 1280 × 800 the canvas viewport is
**974 × 582** with the bottom dock collapsed, which shows an A4 portrait page
at 61% — so the default zoom on a new A4 publication is Fit Page, not 100%.

### 2.3 Region priority when space runs out

1. Bottom dock collapses to its grip.
2. Studio dock collapses to its 26px rail.
3. Attributes and Arrange collapse into one chevron popup each, in that order
   — if they are on at all, which by default they are not (§5, §6).
4. Tools rail scrolls (§7.4) — it never wraps to two columns automatically;
   two-column is a user preference.
5. Context toolbar overflows into a chevron popup (§8.2).
6. Rulers hide.

The canvas is never allowed below 320×240; past that the window itself stops
shrinking. The context toolbar is never the thing that gives way *for space*,
because on every other row the controls also exist in a menu and on the
context toolbar some of them do not: it overflows into a chevron rather than
going. §8.1's rule is a different thing — a bar hidden because there is
nothing for it to be about is not a bar that has given way.

---

## 3. Menu bar

48px tall, 14px text, 8px horizontal padding per item. Alt-accelerators on the
underlined letter. Menus are 28px rows with a 24px left gutter for the
check/icon column and right-aligned shortcut text in `--text-muted`.

Read the Contents column as a `·`-separated sequence. `—` is a separator.
`Label ▸ (a, b, c)` is a submenu. A trailing `[Key]` is the shortcut.

| Menu | Contents |
| --- | --- |
| **File** | New… `[Ctrl+N]` · New from Template… · Theme Colours… · Open… `[Ctrl+O]` · Open Recent ▸ · Startup Assistant… · — · Close `[Ctrl+W]` · Save `[Ctrl+S]` · Save As… `[Ctrl+Shift+S]` · Version History… · Save as Template… · Import Templates… · — · Publication Setup… `[Ctrl+Shift+P]` · Resize Publication… · Layout Guides… · — · Import ▸ (Text File…, Picture…, PDF…, PagePlus Publication…, From Canva…) · Export ▸ (PDF… `[Ctrl+E]`, eBook…, Picture…, EPS…, For Canva…) · Collect for Output… · — · Preflight Check… `[Ctrl+F9]` · Print/PDF Preview `[Ctrl+Alt+P]` · Print… `[Ctrl+P]` · — · Send by Email… · Publish ▸ (Publish to Social Media…, Open Social Scheduler) · Properties… · — · Exit `[Ctrl+Q]` |
| **Edit** | Undo `[Ctrl+Z]` · Redo `[Ctrl+Y]` · Undo History… · — · Cut `[Ctrl+X]` · Copy `[Ctrl+C]` · Paste `[Ctrl+V]` · Paste Special… `[Ctrl+Shift+V]` · Paste Format `[Ctrl+Alt+V]` · Delete `[Del]` · — · Duplicate `[Ctrl+D]` · Replicate… `[Ctrl+Shift+D]` · — · Select All `[Ctrl+A]` · Deselect All `[Ctrl+Shift+A]` · Invert Selection · Select ▸ (Objects on Page, Objects on Layer, Within Group, Next Object `[Tab]`, Previous Object `[Shift+Tab]`, Grow, Similar, Reselect) · Modify Selection ▸ (Expand…, Contract…, Feather…, Border…, Smooth…) · — · Find and Replace… `[Ctrl+H]` · Find Next `[F3]` · — · Edit in Cutout… · Edit in Photo Filters… · Magic Eraser… · Magic Expand… · Upscale… · Magic Grab… · Edit in PAINTcanvas… · Edit Story… `[Ctrl+Shift+W]` |
| **View** | Zoom In `[Ctrl+=]` · Zoom Out `[Ctrl+-]` · Actual Size `[Ctrl+1]` · Fit Page `[Ctrl+0]` · Fit Page Width `[Ctrl+2]` · Fit Spread `[Ctrl+3]` · Zoom Selection `[Ctrl+4]` · Previous Zoom `[Ctrl+5]` · — · Facing Pages · Booklet View · Multi-page View ▸ (1 × 2, 2 × 2, 2 × 3, 3 × 3, Custom…) · — · Rulers `[Ctrl+R]` · Ruler Guides · Margin Guides · Row and Column Guides · Bleed Guides · Clean Design · Dot Grid `[Ctrl+']` · Baseline Grid `[Ctrl+Shift+']` · — · Snapping `[Ctrl+;]` · Snap To ▸ (Grid, Guides, Margins, Objects, Dynamic Guides) · — · Crosshair · Frame Edges · Text Flow Indicators · Formatting Marks `[Ctrl+Shift+8]` · Master Page Objects · — · Toolbars ▸ (Standard, Attributes, Arrange, Tools, Publications, Context) · Studio ▸ · Hint Bar · Status Bar · Page Notes · — · Present `[Shift+F5]` · Full Screen `[F11]` · Workspace ▸ (Default, Typography, Layout, Save Layout…, Manage Layouts…) |
| **Insert** | Page… `[Ctrl+Shift+N]` · Master Page… · Headers and Footers… · — · Picture ▸ (From File… `[Ctrl+Shift+I]`, From Library…, Create with AI…, Empty Picture Frame, From Scanner…) · Picture Grid… · Place PDF… · — · Text File… `[Ctrl+T]` · Placeholder Text `[F5]` · — · Table… `[Ctrl+Shift+T]` · Chart… · Calendar… · QR Code… · — · Asset… · Gallery Item… · Banner… · Credits… · — · Page Number · Page Count · Date and Time… · User Detail ▸ · Variable ▸ · Special Character ▸ (Em Dash, En Dash, Non-breaking Space, Non-breaking Hyphen, Optional Hyphen, Em Space, En Space, Thin Space) · Symbol… · — · Column Break `[Ctrl+Return]` · Frame Break `[Alt+Return]` · Page Break `[Ctrl+Shift+Return]` · — · Footnote… `[Ctrl+Alt+F]` · Endnote… · Footnote and Endnote Options… · — · Cross-reference… · Anchor… · Hyperlink… `[Ctrl+K]` · — · Table of Contents… · Index… · Mail and Photo Merge Field ▸ |
| **Format** | Character… `[Ctrl+Alt+C]` · Paragraph… `[Ctrl+Alt+M]` · Bullets and Numbering… · Tabs… · — · Text Styles ▸ · Text Style Palette… · Clear Formatting · Reapply Style · — · Bold `[Ctrl+B]` · Italic `[Ctrl+I]` · Underline `[Ctrl+U]` · Strikethrough · Case ▸ (Sentence, lower, UPPER, Title, tOGGLE, Small Caps) · Superscript `[Ctrl+Shift+=]` · Subscript `[Ctrl+Shift+-]` · OpenType Features ▸ · — · Align Left `[Ctrl+Shift+L]` · Align Centre `[Ctrl+Shift+E]` · Align Right `[Ctrl+Shift+R]` · Justify `[Ctrl+Shift+J]` · — · Line and Border… · Fill… · Transparency… · Filter Effects… · Instant 3D… · Alt Text… · — · Object Style ▸ (Apply, Save as Style…, Clear) · Format Painter `[Ctrl+Shift+F]` · — · Colour Schemes… · Brand Kit… · Replace Colour… · — · Page Number Format… |
| **Table** | Insert Table… · — · Insert ▸ (Rows Above, Rows Below, Columns Left, Columns Right) · Delete ▸ (Rows, Columns, Table) · Select ▸ (Cell, Row, Column, Table) · — · Merge Cells · Split Cells… · — · Row Height… · Column Width… · Distribute Rows Evenly · Distribute Columns Evenly · AutoFit to Contents · — · Cell Properties… · Borders and Fills… · Table Format… · Save Format… · — · Sort… · Insert Function… · Recalculate `[F9]` · — · Convert Text to Table… · Convert Table to Text… |
| **Text** | Text Frame Properties… · Frame Columns… · — · Link Frames · Unlink Frame · AutoFlow · Auto-frame · — · Fit Text · Enlarge Text to Fit · Shrink Text on Overflow · Autofit Options ▸ (No Autofit, Shrink on Overflow, Autofit, Auto-frame) · — · Text Wrap… · Edit Wrap Outline · — · Anchor Object… · Anchor Properties… · — · Baseline Grid… · Lock to Baseline · — · Path Text ▸ (None, Straight, Top Circle, Bottom Circle, Freehand, Curved) · — · Spell Check… `[F7]` · Spell as You Type · AutoCorrect… · Hyphenation… · Language ▸ · Word Count… · Translate Publication… · — · Fill with Placeholder Text · Edit Story… |
| **Tools** | Options… · — · Resource Manager… · Event Manager… · Mail and Photo Merge ▸ (Create Merge List…, Merge to Print…, Merge to Publications…, Merge to Labels…) · BookPlus… · — · Table Formats… · Colour Schemes… · Replace Colour… · — · Update Object Default · Save Defaults… · — · Convert to ▸ (Curves, Picture, Table, Text Frame, Artistic Text) · — · Launch Another just a… App ▸ |
| **Arrange** | Bring to Front `[Ctrl+Shift+]]` · Forward One `[Ctrl+]]` · Back One `[Ctrl+[]` · Send to Back `[Ctrl+Shift+[]` · — · Align and Distribute… · Align ▸ (Left Edges, Centres Horizontally, Right Edges, Top Edges, Middles Vertically, Bottom Edges, Centre on Page) · Distribute ▸ (Space Evenly Across, Space Evenly Down) · Tidy Up `[Ctrl+Alt+T]` · — · Group `[Ctrl+G]` · Ungroup `[Ctrl+Shift+G]` · Enter Group · Leave Group · — · Lock Object `[Ctrl+L]` · Lock Position · Unlock All `[Ctrl+Alt+L]` · — · Rotate Left · Rotate Right · Rotate 180° · Flip Horizontal · Flip Vertical · Rotate and Shear… · — · Convert to Curves · Combine Curves · Join Outlines ▸ (Add, Subtract, Intersect, Exclude) · Crop to Shape · Crop to Selection · Split · — · Move Repeated Objects to Master Page… |
| **Window** | New Window · — · Cascade · Tile Horizontally · Tile Vertically · — · Open Publications ▸ · — · Close All |
| **Help** | Welcome Screen… · — · User Guide `[F1]` · Quick Start Guide · How To Panel · — · Update Available · Check for Updates… · Settings… · — · About just a… PAGEdesigner · — · Buy Me a Coffee ☕ |

A command reachable from two menus lists its shortcut **once**, at the route
the binding is documented against — Insert ▸ Picture ▸ From File carries
`Ctrl+Shift+I`, File ▸ Import ▸ Picture does not. The application shows it in
both places; this table is the register of bindings, and a binding listed twice
is how a conflict hides. `tools/specgen` fails the build on a repeat.

Notes on the three shortcut choices that differ from convention:

- **`Ctrl+L` is Lock Object**, not Align Left. Jan's current PAGEdesigner binds
  it that way (`docs/CARRY-OVER.md` §2) and retraining a binding he already has
  in his fingers is a worse outcome than deviating from word processors. Text
  alignment therefore takes the `Ctrl+Shift+` row.
- **`F9` is Recalculate**, because a table with spreadsheet functions wants a
  one-key recalculate; Preflight moves to `Ctrl+F9`.
- **`F5` and `F7`** are Placeholder Text and Spell Check, carried across
  unchanged from the current app.

**Insert ▸ Break carries three bindings and not one.** This table said Page
Break `[Ctrl+Return]` and left the other two blank until JAN-862, which is a
transcription slip rather than a choice: both guides give all three in one
sentence — "To flow text to the next column (Column Break), frame (Frame Break)
or page (Page Break): Press Ctrl+Return, Alt+Return or Ctrl+Shift+Return,
respectively" (x9. 60, x5. 118) — so `Ctrl+Return` is the *column* break and
the page break is `Ctrl+Shift+Return`. Nothing else in this document, and no
other reading of the guides, put `Ctrl+Return` on the page break.

**File ▸ Publish** is the current app's, not PagePlus's (JAN-995). Jan asked for it in
his own words: *"on PAGE add a menu to 'publish' … one publish is to publish the
document to social media, and the other option to launch a new mini app which is
a scheduler for posting to social media."* Publish to Social Media… renders the
pages at each platform's size and hands them to `socialscheduler`, the
collection's SOCIALscheduler, which owns the accounts and the logins; Open
Social Scheduler launches it, or says how to install it. It was a menu of its
own between Arrange and Window, then a button at the bar's end as well
(JAN-1003); Jan asked on 24 Dec for it *"inside the 'file' menu, after 'send by
email'"* (JAN-1012), so it is a File submenu now and nowhere else.

The Help menu is item for item the one `docs/CARRY-OVER.md` §1 requires,
including Buy Me a Coffee in last place.

Three items in this table are the current app's rather than PagePlus's, and
they are here for the reason `docs/CARRY-OVER.md` §1 gives: From Canva… and For
Canva…, Picture ▸ From Library…, and **Picture ▸ Create with AI…** — which is
also what the Python app calls it. Create with AI… takes a description and
makes a picture from the one free provider; it has no settings, because
JAN-284 settles that this application carries the feature and not the
provider picker or the API-key fields that came with it.

---

## 4. Standard toolbar

32px row, 26px buttons, 7px separators, 6px end padding. Left-aligned; the
search box is right-aligned and takes the remaining width to a maximum of 220.

| # | Control | Type | Icon | Shortcut | Default |
| --- | --- | --- | --- | --- | --- |
| 1 | New | `split` | `std-new` | `Ctrl+N` | ● |
| 2 | Open | `split` | `std-open` | `Ctrl+O` | ● |
| 3 | Save | `btn` | `std-save` | `Ctrl+S` | ● |
| | `sep` | `sep` | | | |
| 4 | Publication Setup | `btn` | `std-publication-setup` | `Ctrl+Shift+P` | |
| 5 | Preflight Check | `btn` | `std-preflight` | `Ctrl+F9` | |
| 6 | Print/PDF Preview | `btn` | `std-preview` | `Ctrl+Alt+P` | |
| 7 | Print | `btn` | `std-print` | `Ctrl+P` | |
| 8 | Publish PDF | `split` | `std-pdf` | `Ctrl+E` | ● |
| | `sep` | `sep` | | | |
| 9 | Cut | `btn` | `std-cut` | `Ctrl+X` | ● |
| 10 | Copy | `btn` | `std-copy` | `Ctrl+C` | ● |
| 11 | Paste | `split` | `std-paste` | `Ctrl+V` | ● |
| 12 | Format Painter | `tgl` | `std-format-painter` | `Ctrl+Shift+F` | |
| | `sep` | `sep` | | | |
| 13 | Undo | `split` | `std-undo` | `Ctrl+Z` | ● |
| 14 | Redo | `split` | `std-redo` | `Ctrl+Y` | ● |
| | `sep` | `sep` | | | |
| 15 | Zoom | `combo` | — | — | ● |
| 16 | Zoom Out | `btn` | `std-zoom-out` | `Ctrl+-` | |
| 17 | Zoom In | `btn` | `std-zoom-in` | `Ctrl+=` | |
| 18 | Fit Page | `btn` | `std-fit-page` | `Ctrl+0` | ● |
| | `sep` | `sep` | | | |
| 19 | Clean Design | `tgl` | `std-clean-design` | — | ● |
| 20 | Studio | `split` | `std-studio` | — | ● |
| 21 | Workspace | `drop` | — | — | |
| 22 | Find | `text` | `std-find` | `Ctrl+H` | ● |

The `split` arrows: New opens the page-setup gallery, Open the recent list,
Publish PDF the PDF profile list, Paste the Paste Special menu, Undo and Redo
the named undo history (parity §I), Studio the panel show/hide list.

`Format Painter` is a toggle rather than a button because X9's copies object
*and* text formatting and stays armed until dismissed (x9. 66).

`Clean Design` is on this toolbar and not only on the View menu because its
*state* is half of what it is for — PagePlus's own tutorial reads it off the
row rather than off a menu ("we can see this on the standard toolbar where the
button is highlighted; this means that the page margins and guides are not
currently displayed", `6d1h64D-Uq4`). It is the same command as View ▸ Clean
Design and takes that item's action, so the tick and the pressed button cannot
disagree. What it hides is the four kinds of layout guide §13.3 names, saved
and put back — not a twelfth view option with a paint of its own (JAN-804).

### 4.1 The default set

The **Default** column is the row a window opens with: the fourteen marked ●,
with the separators between them closed up. The other eight are specified
controls of this toolbar and nothing here unspecifies them — they are what a
later customise-the-toolbar card has to offer — but they are not on the row by
default, because a strip of twenty-two small glyphs reads as a wall rather
than as a set of commands (JAN-476, Jan's own words on JAN-450: "two dense
rows of ~40 tiny icons across the top").

The eight are the ones that lose least by being a menu away, and the test of
that is mechanical rather than a matter of taste: **every control left out of
the default set is a command on a menu in §3**, with its shortcut, and
`specgen` fails the build if one is not. Nothing becomes unreachable by being
dropped from this row.

## 5. Attributes toolbar

Row 2, left-aligned. This is where PagePlus keeps object appearance (x9. 17).
Every control here acts on the selection and disables without one, except the
three tool-activating `split`s, which arm a tool and so are always enabled.

**Off by default** (JAN-476). Every control on this bar is about a selected
object, and a selected object already brings the context toolbar — which
carries this bar's primary properties for the type that is selected. A
permanent row that is grey until something is selected is a picture of a
toolbar rather than one, so it is off until View ▸ Toolbars ▸ Attributes asks
for it, and then it stays on.

| # | Control | Type | Icon | Notes |
| --- | --- | --- | --- | --- |
| 1 | Fill | `split` | `tool-fill` | swatch half applies, arrow opens the fill gallery; arms the Fill tool (§9.26) |
| 2 | Line Colour | `split` | `attr-line-colour` | |
| 3 | Line Width | `combo` | — | pt, accepts `Hairline` |
| 4 | Line Style | `drop` | — | None, Single, Calligraphic, 5 dashed, 3 double (x5. 199) |
| 5 | Line Ends | `drop` | — | arrowheads, diamonds, quills (parity §H) |
| | `sep` | `sep` | | |
| 6 | Transparency | `split` | `tool-transparency` | arms the Transparency tool (§9.27) |
| 7 | Shadow | `split` | `tool-shadow` | arms the Shadow tool (§9.28) |
| 8 | Filter Effects | `btn` | `attr-filter-effects` | opens the effects dialog (§14.6) |
| 9 | Instant 3D | `tgl` | `attr-instant-3d` | switches the bar to §9.34 |
| | `sep` | `sep` | | |
| 10 | Crop | `split` | `tool-square-crop` | arrow: Square Crop, Irregular Crop, Crop to Shape, Remove Crop (x5. 80) |
| 11 | Warp | `split` | `tool-mesh-warp` | arrow: preset envelopes, Reattach Warp, Remove Warp (x5. 93) |
| | `sep` | `sep` | | |
| 12 | Object Style | `split` | `attr-object-style` | arrow opens the Styles gallery |
| 13 | Text Wrap | `btn` | `attr-text-wrap` | |

## 6. Arrange toolbar

Row 2, right-aligned, separated from Attributes by the flexible gap.

**Off by default** (JAN-476), and of the three rows this is the one with the
least to lose: all thirteen of its controls are disabled with nothing
selected, twelve of the thirteen are on the Arrange menu with their shortcuts
(Align Objects is the exception), and the four reached for most — Bring to
Front, Send to Back, Group, Lock Object — are on §9.2's generic object run,
which appears the moment there is an object to arrange. View ▸ Toolbars ▸
Arrange puts the row back.

| # | Control | Type | Icon | Shortcut |
| --- | --- | --- | --- | --- |
| 1 | Bring to Front | `btn` | `arr-front` | `Ctrl+Shift+]` |
| 2 | Forward One | `btn` | `arr-forward` | `Ctrl+]` |
| 3 | Back One | `btn` | `arr-backward` | `Ctrl+[` |
| 4 | Send to Back | `btn` | `arr-back` | `Ctrl+Shift+[` |
| | `sep` | `sep` | | |
| 5 | Align Objects | `split` | `arr-align` | — |
| 6 | Join Outlines | `split` | `arr-join` | — |
| | `sep` | `sep` | | |
| 7 | Group | `btn` | `arr-group` | `Ctrl+G` |
| 8 | Ungroup | `btn` | `arr-ungroup` | `Ctrl+Shift+G` |
| 9 | Lock Object | `tgl` | `arr-lock` | `Ctrl+L` |
| | `sep` | `sep` | | |
| 10 | Rotate Left | `btn` | `arr-rotate-left` | — |
| 11 | Rotate Right | `btn` | `arr-rotate-right` | — |
| 12 | Flip Horizontal | `btn` | `arr-flip-h` | — |
| 13 | Flip Vertical | `btn` | `arr-flip-v` | — |

### 6.1 The Publications toolbar

§3's View ▸ Toolbars names **five** toolbars — Standard, Attributes, Arrange,
Tools, Publications — and §4 to §6 specified three of them. This is the fourth,
and it is here rather than in a section of its own because the numbering has
nowhere between §6 and §7 to put one; §7 is the Tools rail and every
cross-reference in this document to §6 means the Arrange table above.

It is the one toolbar that is about **publications** rather than about what is
on a page: which ones are open, moving between them, and the book they form.
Everything on it is a command the Window, File and Tools menus already have,
so the bar and the menus are one set of commands.

Hidden by default, below the Arrange toolbar's row when shown. A person with
one publication open has nothing to switch between, which is why it is not on
until asked for.

| # | Control | Type | Icon | Shortcut |
| --- | --- | --- | --- | --- |
| 1 | Publication | `drop` | — | — |
| 2 | Previous Publication | `btn` | `pub-previous` | — |
| 3 | Next Publication | `btn` | `pub-next` | — |
| | `sep` | `sep` | | |
| 4 | Close Publication | `btn` | `pub-close` | — |
| 5 | Properties | `btn` | `act-properties` | — |
| | `sep` | `sep` | | |
| 6 | BookPlus | `btn` | `pub-book` | — |

The Publication `drop` lists every open publication by name, with the current
one chosen; picking another brings its window to the front. Previous and Next
step through the same list, and are disabled when there is only one — which is
the honest state of a toolbar about a set of one, and better than two buttons
that do nothing.

## 7. Tools rail

### 7.1 Order and grouping

34px wide, 26px buttons centred, 7px separators, 4px pad top and bottom. A
slot with members is a flyout: press and hold, or click the 5px corner
triangle, to open it; the slot then takes the chosen member's icon and the
member becomes what a plain click activates (x5. 202).

19 buttons + 6 separators = **544px** tall.

| # | Tool | Flyout members | Key |
| --- | --- | --- | --- |
| 1 | **Pointer** ▸ | Pointer · Lasso · Polygonal Lasso · Rectangle Select · Ellipse Select · Magic Wand · Rotate | `P` |
| 2 | Pan | — | `H` |
| 3 | Zoom | — | `Z` |
| 4 | Guide | — | `G` |
| | `sep` | — | |
| 5 | **Artistic Text** ▸ | Artistic Text · Straight Path Text · Curved Path Text · Freehand Path Text | `A` |
| 6 | Frame Text | — | `T` |
| | `sep` | — | |
| 7 | **Table** ▸ | Table · Chart · Calendar | `B` |
| | `sep` | — | |
| 8 | **Picture Frame** ▸ | Rectangle Frame · Rounded Frame · Ellipse Frame · Diamond Frame · Hexagon Frame · Star 5 Frame · Heart Frame · Arch Frame · Bevel Frame · Chevron Frame · Cloud Frame · Pennant Frame · Seal Frame · Speech Bubble Frame | `F` |
| 9 | Picture | — | `I` |
| 10 | **Square Crop** ▸ | Square Crop · Irregular Crop | `C` |
| 11 | QR Code | — | `Q` |
| | `sep` | — | |
| 12 | **Pencil** ▸ | Pencil · Pen · Straight Line · Brush · Eraser | `N` |
| 13 | **Smart Shapes** ▸ | Rectangle · Ellipse · Triangle · Right Triangle · Diamond · Pentagon · Hexagon · Octagon · Star 5 · Star 6 · Arrow · Double Arrow · Chevron · Cross · Parallelogram · Trapezoid · Heart · Lightning · Speech Bubble · Cloud · Starburst · Seal · Ribbon · Pennant | `S` |
| | `sep` | — | |
| 14 | **Fill** ▸ | Fill · Eyedropper | `L` |
| 15 | Transparency | — | `Y` |
| 16 | Shadow | — | `W` |
| 17 | Mesh Warp | — | `M` |
| | `sep` | — | |
| 18 | **Connector** ▸ | Connector · Elbow Connector · Connection Point | `K` |
| 19 | Hyperlink | — | `U` |

The 24 Smart Shapes are the set the current app already ships
(`QUICKSHAPES`, `docs/CARRY-OVER.md` §2) — it is Jan's own list, it is the
right length, and reusing it means the shape geometry is already written.

**There is no Node tool.** PagePlus does node and curve editing with the
Pointer tool plus the Curve context toolbar (x5. 199, §9.25 here), and the
parity list's "Node / Curve edit" row is satisfied there rather than by a rail
slot. Adding a separate Node tool would be a nicer drawing application and a
less faithful page-layout one.

### 7.2 Flyout behaviour

- Press and hold 320ms, or click the corner triangle, to open.
- The flyout opens to the right, `--shadow-flyout`, one 26px row per member
  with a 16px icon and the member label in `--type-sm`.
- The Picture Frame and Smart Shapes flyouts open as a `gallery` instead — 6
  columns of 44px cells — because 14 and 24 members in a vertical list are a
  scroll, not a choice.
- Repeating the slot's key cycles through its members; `Shift` plus the key
  cycles backwards.
- Choosing a member sets it as the slot's default, persisted per workspace
  layout.

### 7.3 Active tool indication

The active slot takes the `checked` state from tokens §6. A tool armed from
somewhere else — the Attributes toolbar's Fill, Crop or Warp `split` — shows
checked on its rail slot too, so there is exactly one place to look to answer
"what is the pointer going to do".

### 7.4 Rail overflow

Below 580px of available height the rail scrolls: a 12px chevron appears at top
and bottom, the wheel scrolls it, and the active tool is always scrolled into
view. It never wraps to two columns on its own; View ▸ Toolbars ▸ Tools ▸ Two
columns is a user preference that sets the rail to 60px wide.

---

## 8. Context toolbar — mechanics

### 8.1 What drives it

PagePlus's context toolbar is driven by the **selection first** and the active
tool second, which is the opposite of a drawing application and is the single
most important thing to get right in `P1`. With nothing selected it is the
Pages bar (§9.1) — publication setup, layout guides, master pages, user
details (x5. 150) — not an empty strip.

**And with nothing selected the row is hidden rather than shown** (JAN-476).
The bar is still built, and it is still §9.1's; what changes is that a window
at rest shows one toolbar row instead of two. The reasoning is the same one
that takes §5 and §6 off by default: a *context* toolbar with no context is a
permanent strip wearing the word, and §9.1's controls are all about the
publication rather than about the page in front of you, so a person who wants
them is going looking rather than reaching. Three things make that safe:

- View ▸ Toolbars ▸ Context shows the row, and once that tick has been
  touched the bar stays where it was put — the selection stops moving it.
- Every live control on §9.1 has a second route: Publication Setup, Paper
  Size, both Orientations and Publication Scale are §14.2's dialog; Layout
  Guides, Dot Grid, Baseline Grid and Snapping are on the File and View
  menus; Master Pages, Edit Master Page and Assign Master are the Pages
  panel's own strip and drop-down (§11.3); Measurement Unit is the status
  bar's (§13.5); Colour Scheme is Format ▸ Colour Schemes and the Schemes
  panel; Preflight Check is File ▸ Preflight Check.
- The bar comes straight back the moment anything is selected or a modal or
  creation tool is armed, which is every state in §8.1's list but the last.

§9.35's master-page bar is *not* covered by this: editing a master is a mode
rather than a rest state, and the bar is what says you are in it.

Resolution order, first match wins:

1. A **modal tool** is active — Zoom, Pan, Guide, Crop, Fill, Transparency,
   Shadow, Mesh Warp, Connector, Connection Point, Hyperlink, Magic Wand,
   Brush, Eraser, Eyedropper. The tool's own bar shows (§9.6–9.8, 9.18–9.19,
   9.26–9.31, 9.36–9.39).
2. A **sub-selection** exists — a caret or range in text, a selected table
   cell, a selected curve node. The Text (§9.12), Table (§9.13) or Curve
   (§9.25) bar shows.
3. A **creation tool** is active with nothing drawn yet — Pencil, Pen, Straight
   Line, Smart Shapes, Artistic Text, Frame Text, Table, Chart, Calendar,
   Picture, Picture Frame, QR Code. The tool's bar shows so properties can be
   set *before* drawing (x9. 57: "Set initial text properties … before typing").
4. An **object is selected** under the Pointer. The bar for that object type
   shows, with the generic object run (§9.2) appended.
5. Several objects are selected. §9.3.
6. Nothing is selected. §9.1 — or §9.35 if a master page is being edited.

### 8.2 Zones and collapse order

One 32px row. Every control belongs to a zone, and zones collapse into a
chevron popup from the right as width runs out:

| Zone | Holds | Collapses |
| --- | --- | --- |
| A | what this object or tool *is* — type, preset, mode | never |
| B | its primary numeric and colour properties | fifth |
| B2 | secondary properties of the same kind | fourth |
| C | actions that change the object | third |
| D | launchers into a studio, dialog or panel | first |

Within a zone, controls collapse right-to-left. A collapsed zone becomes a
single 26px chevron `btn` whose popup is the zone laid out vertically at
`--shadow-flyout`. A zone with one control collapses to that control, not to a
chevron.

### 8.3 Shared behaviours

- Every numeric field commits on Enter, Tab or focus loss, and reverts on Esc.
- Every numeric field accepts arithmetic on commit: `210/2`, `12mm+3pt`.
- Up/down arrows step by the field's unit; `Shift` steps ×10, `Alt` ×0.1.
- Dragging on a `spin`'s label scrubs the value — the live-feedback behaviour
  X9 added for resize, rotate and table row insertion (x9. 10) applies to
  the toolbar too, not just to on-canvas handles.
- Every `swatch` popup carries the publication palette, the current scheme's
  colours, and More Colours… into the Colour Selector.
- Every control on the bar has a hint-bar string (§13.6) and a tooltip; they
  are different strings and both come from `assets/icons/index.json`.
- A control that cannot apply is disabled, never hidden. The bar's geometry
  must not move as a selection changes within one type.

### 8.4 Persistence

Values set on a context toolbar with nothing selected are the **object
defaults** for that type and are saved with the publication (x9. 20). Tools ▸
Save Defaults promotes them to global defaults for new publications. This is
why §8.1 step 3 exists at all: the bar has to be usable before the object is
drawn, because setting it then is how defaults are authored.

---

## 9. Context toolbar — per tool and per selection

Every row in every table below is a control that must exist in `P1`. 35
sections, because PagePlus puts most of its controls here and a summary would
be a different application.

### 9.1 Pages — nothing selected

`Icons: page`. The default bar. This is the publication's own control surface,
and it is what a blank page shows once View ▸ Toolbars ▸ Context asks for the
row — by default a window at rest hides it rather than carrying it (§8.1,
JAN-476) (x5. 33, x9. 26).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Publication Setup | `btn` | A | | | `std-publication-setup`, opens §14.2 |
| 2 | Paper Size | `drop` | A | A4, A3, A5, Letter, Legal, Tabloid, …, From Printer, Custom… | A4 | printer-derived sizes suffixed "(from printer)" |
| 3 | Publication Orientation | `split` | A | Portrait Publication, Landscape Publication | Portrait | applies to every page (x9. 26) |
| 4 | Page Orientation | `split` | A | Portrait Page, Landscape Page | Portrait | applies to the current page only |
| | `sep` | `sep` | | | | |
| 5 | Measurement Unit | `drop` | B | mm, cm, in, pt, pc, px | mm | per publication |
| 6 | Publication Scale | `combo` | B | 1:1, 1:2, 1:5, 1:10, 1:20, 1:50, 1:100, Custom… | 1:1 | |
| 7 | Layout Guides | `btn` | B2 | | | opens §14.3 |
| 8 | Dot Grid | `tgl` | B2 | | off | |
| 9 | Baseline Grid | `tgl` | B2 | | off | |
| 10 | Snapping | `tgl` | B2 | | on | |
| | `sep` | `sep` | | | | |
| 11 | Master Pages | `btn` | C | | | opens the Pages panel's master window (x9. 32) |
| 12 | Edit Master Page | `drop` | C | the publication's named masters | Master A | switches the canvas to §9.35 |
| 13 | Assign Master | `drop` | C | the publication's named masters, None | — | assigns to the current page or spread |
| 14 | Set User Details | `btn` | C | | | opens §14.12 (x5. 149) |
| | `sep` | `sep` | | | | |
| 15 | Colour Scheme | `gallery` | D | the installed schemes | the publication's | |
| 16 | Preflight Check | `btn` | D | | | `std-preflight`, opens the Preflight panel (§11.3) |

### 9.2 Pointer — one object selected

`Icons: obj`. The generic object run. Appended to every type-specific bar in
§9.11 onwards, after that bar's own zone C, unless a row says otherwise.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | X | `spin` | B | | — | sel, page coordinates in ruler units |
| 2 | Y | `spin` | B | | — | sel |
| 3 | Width | `spin` | B | | — | sel |
| 4 | Height | `spin` | B | | — | sel |
| 5 | Lock Aspect | `tgl` | B | | on | sel |
| 6 | Rotation | `spin` | B2 | −360 … 360 | 0 | sel, degrees |
| | `sep` | `sep` | | | | |
| 7 | Bring to Front | `btn` | C | | | sel, `arr-front` |
| 8 | Send to Back | `btn` | C | | | sel, `arr-back` |
| 9 | Group | `btn` | C | | | sel, `arr-group` |
| 10 | Lock Object | `tgl` | C | | off | sel, `arr-lock` |
| 11 | Text Wrap | `btn` | C | | | sel, `attr-text-wrap`, opens §14.9 |
| 12 | Convert To | `split` | C | Curves, Picture, Table, Text Frame, Artistic Text | — | sel, drops down Tools ▸ Convert to |
| | `sep` | `sep` | | | | |
| 13 | Transform | `btn` | D | | | sel, `panel-transform`, shows the Transform panel |
| 14 | Object Style | `gallery` | D | the Styles panel's presets | — | sel |

### 9.3 Pointer — several objects selected

`Icons: obj`. Replaces §9.2 entirely. Numeric fields show the selection's
bounding box and the **mixed** state per field (tokens §6).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Objects | `label` | A | | | "4 objects selected" |
| 2 | X | `spin` | B | | — | moves the whole selection |
| 3 | Y | `spin` | B | | — | |
| 4 | Width | `spin` | B | | — | scales the whole selection |
| 5 | Height | `spin` | B | | — | |
| 6 | Lock Aspect | `tgl` | B | | on | |
| | `sep` | `sep` | | | | |
| 7 | Align Left Edges | `btn` | C | | | `align-left` |
| 8 | Align Centres Horizontally | `btn` | C | | | `align-hcentre` |
| 9 | Align Right Edges | `btn` | C | | | `align-right` |
| 10 | Align Top Edges | `btn` | C | | | `align-top` |
| 11 | Align Middles Vertically | `btn` | C | | | `align-vcentre` |
| 12 | Align Bottom Edges | `btn` | C | | | `align-bottom` |
| 13 | Space Evenly Across | `btn` | C | | | `align-space-h` |
| 14 | Space Evenly Down | `btn` | C | | | `align-space-v` |
| 15 | Relative To | `drop` | C | Selection, Page, Margins, First Object, Last Object | Selection | |
| | `sep` | `sep` | | | | |
| 16 | Group | `btn` | C | | | `arr-group` |
| 17 | Join Outlines | `split` | C | Add, Subtract, Intersect, Exclude | Add | |
| 18 | Combine Curves | `btn` | C | | | |
| 19 | Crop to Shape | `btn` | C | | | the topmost object crops the rest |
| | `sep` | `sep` | | | | |
| 20 | Align and Distribute | `btn` | D | | | `panel-align`, shows the Align panel |

### 9.4 Lasso

`Icons: sel`. Freehand marquee selection (x5. 65). Also the bar of the Rectangle Select and Ellipse Select tools, which are the same tool with a box or an ellipse instead of a loop (JAN-1047, JAN-1059). A drag that starts on a picture leaves marching ants on its pixels, which Fill, Delete, Cut, Copy and the colour panels then keep inside; a drag that starts anywhere else selects objects. The keys held when the button goes down decide the mode: Shift adds, Alt or Ctrl subtracts, Shift with Alt intersects. With no ants on show — or pressed again after the press — Shift makes the box a square (the ellipse a circle) and Alt or Ctrl draws it out from the press point; Space held while dragging moves the box. A selection is soft-edged (JAN-1063, PhotoCraft's mask): with Anti-alias on, a loop's or an ellipse's edge pixels are partly selected, and Feather softens a new area further; Fill, Delete, Cut, Copy and the colour panels act on each pixel by how much of it is selected, and the ants go round the pixels at least half selected. Esc, Deselect All, a click away or a Cut clears the ants, and Edit ▸ Select ▸ Reselect brings them back. Edit ▸ Modify Selection Expands, Contracts, Feathers, Borders or Smooths the selection by a radius of the picture's pixels; Edit ▸ Select ▸ Grow adds the joined pixels within the Magic Wand's Tolerance of a selected colour, and Similar every such pixel of the picture. The Polygonal Lasso shares the bar too (JAN-1060): each click adds a corner, and a click on the first corner (the cursor shows a ring there) or on the last, Enter, a double-click or a Ctrl-click closes the outline. Backspace or Delete takes back the last corner, Esc drops the outline, Shift puts the next corner on the nearest 45° line, and the first click's Shift, Alt or Ctrl sets the mode as the Lasso's do. Inside the ants, with any of these tools or the Magic Wand, a drag moves the ants and Ctrl-drag moves the pixels inside them, leaving transparency behind (Ctrl+Alt-drag moves a copy), one undo step each; Esc during the drag drops it. With ants on show, Arrange ▸ Flip Horizontal, Flip Vertical, Rotate Left, Rotate Right and Rotate 180° turn the pixels inside them about their middle rather than the picture (JAN-1062).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Selection Mode | `radio` ×4 | A | Replace, Add, Subtract, Intersect | Replace | `mode-select-replace`, `mode-select-add`, `mode-select-subtract`, `mode-select-intersect` |
| 2 | Enclose Entirely | `tgl` | A | | on | off selects anything the loop touches |
| 3 | Cross Layers | `tgl` | A | | off | otherwise the current layer only |
| 4 | Include Locked | `tgl` | A | | off | |
| 5 | Anti-alias | `tgl` | A | | on | `act-anti-alias`; a loop's, a polygon's and an ellipse's edge pixels are selected by how much of them is inside; a box's edges are straight |
| 6 | Feather | `slide` | A | 0 … 250 px | 0 | the new area's edge softened by a Gaussian of that many of the picture's pixels before it combines |
| | `sep` | `sep` | | | | |
| 7 | Crop to Selection | `btn` | C | | | `tool-square-crop`; Arrange ▸ Crop to Selection, enabled while there are marching ants (JAN-1076) |

### 9.5 Rotate

`Icons: rot`. Rotate and shear about a movable centre (x5. 76).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Angle | `spin` | A | −360 … 360 | 0 | sel |
| 2 | Constrain | `drop` | A | Free, 15°, 45°, 90° | 15° | the Shift-drag increment |
| 3 | Centre | `drop` | A | Centre, Top Left, Top, Top Right, Left, Right, Bottom Left, Bottom, Bottom Right, Custom | Centre | the pivot can also be dragged on the page |
| 4 | Centre X | `spin` | B | | — | sel |
| 5 | Centre Y | `spin` | B | | — | sel |
| | `sep` | `sep` | | | | |
| 6 | Shear X | `spin` | B2 | −89 … 89 | 0 | sel, degrees |
| 7 | Shear Y | `spin` | B2 | −89 … 89 | 0 | sel |
| | `sep` | `sep` | | | | |
| 8 | Rotate Left | `btn` | C | | | sel, `arr-rotate-left` |
| 9 | Rotate Right | `btn` | C | | | sel, `arr-rotate-right` |
| 10 | Reset Rotation | `btn` | C | | | sel |

### 9.6 Pan

`Icons: view`.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Zoom | `combo` | A | 25 … 2000% | 100% | |
| 2 | Fit Page | `btn` | A | | | `std-fit-page` |
| 3 | Fit Page Width | `btn` | A | | | |
| 4 | Fit Spread | `btn` | A | | | |
| 5 | Go to Page | `spin` | B | 1 … page count | 1 | |

Holding `Space` with any other tool active arms Pan for the duration of the
drag without changing the bar.

### 9.7 Zoom

`Icons: view`. Click in, Shift-click out, drag a region (x5. 47).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Zoom | `combo` | A | 25 … 2000% | 100% | |
| 2 | Zoom Out | `btn` | A | | | `std-zoom-out` |
| 3 | Zoom In | `btn` | A | | | `std-zoom-in` |
| | `sep` | `sep` | | | | |
| 4 | Actual Size | `btn` | B | | | |
| 5 | Fit Page | `btn` | B | | | `std-fit-page` |
| 6 | Fit Page Width | `btn` | B | | | |
| 7 | Fit Spread | `btn` | B | | | |
| 8 | Zoom Selection | `btn` | B | | | sel |
| 9 | Previous Zoom | `btn` | B | | | |
| | `sep` | `sep` | | | | |
| 10 | Multi-page View | `split` | C | 1 × 2, 2 × 2, 2 × 3, 3 × 3, Custom… | 1 × 2 | drag the array from the flyout (x5. 47) |

### 9.8 Guide

`Icons: guide`. X9's selectable ruler guides — the headline ease-of-use change
(x9. 10): move, duplicate, copy to another page, distribute or delete several
guides at once.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Guides | `label` | A | | | "2 guides selected" |
| 2 | Orientation | `radio` ×2 | A | Horizontal, Vertical | — | sel |
| 3 | Position | `spin` | B | | — | sel, in ruler units; the Transform panel shows it too (x9. 10) |
| | `sep` | `sep` | | | | |
| 4 | New Horizontal Guide | `btn` | C | | | |
| 5 | New Vertical Guide | `btn` | C | | | |
| 6 | Duplicate Guide | `btn` | C | | | sel |
| 7 | Copy to Page | `drop` | C | every page and master | — | sel (x9. 10) |
| 8 | Space Evenly | `btn` | C | | | sel, needs 3 or more |
| 9 | Sticky | `tgl` | C | | off | sel; objects snapped to the guide follow it |
| 10 | Lock Guides | `tgl` | C | | off | |
| 11 | Delete Guide | `btn` | C | | | sel |
| | `sep` | `sep` | | | | |
| 12 | Show Ruler Guides | `tgl` | D | | on | independent of margin, row/column and bleed guides (x9. 10) |
| 13 | Show Margin Guides | `tgl` | D | | on | |
| 14 | Show Row and Column Guides | `tgl` | D | | on | |
| 15 | Show Bleed Guides | `tgl` | D | | on | |
| 16 | Layout Guides | `btn` | D | | | `page-layout-guides`, opens §14.3 |

### 9.9 Artistic Text

`Icons: text`. Text that scales as artwork and takes fills, transparency and
effects (x9. 57). The full Text bar (§9.12) replaces this one once there is a
caret in the text.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Style | `stylebox` | A | the publication's text styles | Normal | |
| 2 | Font | `fontbox` | A | installed fonts | the object default | hover previews in situ (x9. 60) |
| 3 | Size | `combo` | A | 6 … 1638 pt | 32 pt | |
| | `sep` | `sep` | | | | |
| 4 | Bold | `tgl` | B | | off | `text-bold` |
| 5 | Italic | `tgl` | B | | off | `text-italic` |
| 6 | Underline | `tgl` | B | | off | `text-underline` |
| 7 | Fill | `swatch` | B | | black | the text's fill, not the object's |
| 8 | Line Colour | `swatch` | B | | none | |
| | `sep` | `sep` | | | | |
| 9 | Align | `radio` ×4 | B2 | Left, Centre, Right, Justify | Left | |
| 10 | Tracking | `slide` | B2 | −200 … 200 | 0 | per mille |
| | `sep` | `sep` | | | | |
| 11 | Path Text | `split` | C | None, Straight, Top Circle, Bottom Circle, Freehand, Curved | None | sel (x5. 115) |
| 12 | Convert to Curves | `btn` | C | | | sel, `obj-convert-to-curves` |
| | `sep` | `sep` | | | | |
| 13 | Character | `btn` | D | | | `panel-character`, shows the Character panel |
| 14 | Instant 3D | `tgl` | D | | off | sel, `attr-instant-3d` |
| 15 | Text Effects | `split` | D | None, Echo, Hollow, Splice, Neon, Glitch, Background Box | None | sel, `text-effects`; drops down the looks, the current one ticked; one click puts a look on the text, built from §14.6's filter effects in the text's colour, so Edit Effects adjusts it and None takes it off (JAN-1080) |
| 16 | Curve | `slide` | D | −100 … 100 | 0 | sel; bends the text from straight (0) up over a circle (+) or down round one (−), all the way round at ±100, keeping its size and centred on the arc; a drag of its slider is one undo step (JAN-1081) |

### 9.10 Path Text

`Icons: text`. Artistic text on a path, for the three path-text tools and for a
text object with a path applied. Zones A and B are §9.9's; only C differs.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 17 | Path Position | `slide` | C | 0 … 100% | 0 | sel, distance along the path |
| 18 | Path Side | `radio` ×2 | C | Above, Below | Above | sel, `mode-path-above`, `mode-path-below` |
| 19 | Flip Path | `btn` | C | | | sel |
| 20 | Path Fit | `drop` | C | None, Stretch to Path, Fit to Path | None | sel, X9's intelligent text fitting |
| 21 | Show Path | `tgl` | C | | off | sel; the path itself is normally invisible |
| 22 | Path - None | `btn` | C | | | sel, removes the path and keeps the text (x5. 118) |

### 9.11 Frame Text

`Icons: frame`. The story container. This is the densest bar in the
application (x5. 169, x9. 48).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Text Frame Properties | `btn` | A | | | opens §14.8 |
| 2 | Columns | `spin` | A | 1 … 20 | 1 | |
| 3 | Gutter | `spin` | A | | 4 mm | |
| 4 | Balance Columns | `tgl` | A | | off | |
| | `sep` | `sep` | | | | |
| 5 | Frame Inset | `spin` | B | | 2 mm | all four sides; the dialog sets them separately |
| 6 | Vertical Alignment | `radio` ×4 | B | Top, Centre, Bottom, Justify | Top | `mode-valign-top`, `mode-valign-centre`, `mode-valign-bottom`, `mode-valign-justify` |
| 7 | Rotation | `spin` | B | −360 … 360 | 0 | sel |
| | `sep` | `sep` | | | | |
| 8 | Text Sizing | `split` | B2 | Fit Text, Enlarge Text to Fit, Shrink Text on Overflow | Fit Text | once-off operations (x5. 171) |
| 9 | Autofit Options | `split` | B2 | No Autofit, Shrink on Overflow, Autofit, Auto-frame | No Autofit | continuous; Auto-frame creates and removes frames and pages as content grows (x9. 54) |
| | `sep` | `sep` | | | | |
| 10 | Link Frames | `btn` | C | | | sel |
| 11 | Unlink Frame | `btn` | C | | | sel |
| 12 | AutoFlow | `btn` | C | | | sel, fills the whole chain (x5. 169) |
| 13 | Previous Frame | `btn` | C | | | sel, `act-flow-prev` |
| 14 | Next Frame | `btn` | C | | | sel, `act-flow-next` |
| 15 | Convert to Table | `btn` | C | | | sel, by detected delimiter (x9. 10) |
| | `sep` | `sep` | | | | |
| 16 | Edit Story | `btn` | D | | | sel, opens the story editor (§14.5) |
| 17 | Text Wrap | `btn` | D | | | sel, `attr-text-wrap` |
| 18 | Paragraph | `btn` | D | | | `panel-paragraph`, shows the Paragraph panel |
| 19 | Text Effects | `split` | D | None, Echo, Hollow, Splice, Neon, Glitch, Background Box | None | sel, `text-effects`; §9.9's, on the frame as a whole (JAN-1080) |

### 9.12 Text — caret or range in text

`Icons: text`. Shown whenever there is an insertion point, in frame text,
artistic text, table text, index text or TOC text (x9. 61).

Clicking in text climbs a three-step ladder: **single** places the caret,
**double** selects the word, and **triple** the whole story — Jan's "double
click a word, then the whole text is selected" (JAN-1150). JAN-931 had Serif's
four steps, the paragraph at the third click and the story at the fourth ("I'll
click once to select the text frame and then quadruple click to select all of
the existing text"); a fourth click still selects the story. That step is the
*story* and not the frame under the pointer, so it takes in every linked frame
of the chain, the same text `Ctrl+A` and `Shift+Backspace` take while the caret
is in it (JAN-1150: Shift+Backspace selects and deletes nothing). `CanvasView` counts the clicks of the burst
itself, in both `mousePressEvent()` and `mouseDoubleClickEvent()`, because Qt
hands a widget the second and fourth clicks of a burst as double-clicks and the
third and fifth as ordinary presses; the count resets once two clicks are
further apart than the platform's double-click interval, or further apart on the
page than its drag distance, which are the two questions Qt's own double-click
detection asks.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Style | `stylebox` | A | paragraph and character styles, then Clear Formatting, Reapply Style, Apply to Character, Apply to Paragraph, Apply to Both | Normal | typing a new name defines a style from the selection (x5. 136) |
| 2 | Font | `fontbox` | A | installed fonts | — | OpenType and TrueType marked; hover previews in situ |
| 3 | Size | `combo` | A | 6 … 1638 pt | — | |
| | `sep` | `sep` | | | | |
| 4 | Bold | `tgl` | B | | off | |
| 5 | Italic | `tgl` | B | | off | |
| 6 | Underline | `tgl` | B | | off | |
| 7 | Strikethrough | `tgl` | B | | off | |
| 8 | Text Colour | `swatch` | B | | — | |
| 9 | Highlight | `swatch` | B | | none | |
| | `sep` | `sep` | | | | |
| 10 | Align | `radio` ×4 | B2 | Left, Centre, Right, Justify | Left | |
| 11 | Line Spacing | `slide` | B2 | 50 … 500% | 100% | |
| 12 | Space Before | `spin` | B2 | | 0 | |
| 13 | Space After | `spin` | B2 | | 0 | |
| 14 | Tracking | `slide` | B2 | −200 … 200 | 0 | |
| 15 | Kerning | `slide` | B2 | −200 … 200 | 0 | GPOS pair kerning when the font has it (x9. 10) |
| 16 | Baseline Shift | `spin` | B2 | −200 … 200 pt | 0 | |
| 17 | Horizontal Scale | `spin` | B2 | 10 … 500% | 100% | |
| | `sep` | `sep` | | | | |
| 18 | Bulleted List | `tgl` | C | | off | `text-bullets` |
| 19 | Numbered List | `tgl` | C | | off | `text-numbering` |
| 20 | Decrease Level | `btn` | C | | | `text-level-down` |
| 21 | Increase Level | `btn` | C | | | `text-level-up` |
| 22 | Decrease Indent | `btn` | C | | | |
| 23 | Increase Indent | `btn` | C | | | |
| 24 | Superscript | `tgl` | C | | off | |
| 25 | Subscript | `tgl` | C | | off | |
| 26 | Case | `split` | C | Sentence, lower, UPPER, Title, tOGGLE, Small Caps | — | |
| 27 | OpenType | `split` | C | the features the font actually offers, each with sample text and hover preview | — | empty and disabled when the font offers none (x5. 128) |
| 28 | Lock to Baseline | `tgl` | C | | off | |
| | `sep` | `sep` | | | | |
| 29 | Character | `btn` | D | | | `panel-character`, shows the Character panel |
| 30 | Paragraph | `btn` | D | | | `panel-paragraph`, shows the Paragraph panel |
| 31 | Text Styles | `btn` | D | | | `panel-text-styles`, shows the Text Styles panel |
| 32 | Spell Check | `btn` | D | | | opens §14.14 |
| 33 | Insert Field | `split` | D | Page Number, Page Count, Date and Time, User Detail, Variable, Cross-reference, Special Character | — | |
| 34 | Insert Note | `split` | D | Footnote…, Endnote…, Footnote and Endnote Options… | Footnote… | opens §14.43; the mark goes in at the caret and the note at the foot of the page that mark lands on, and it moves with the mark when the text reflows (JAN-701) |

### 9.13 Table

`Icons: tbl`. Shown for a selected table and for a cell selection within one
(x9. 68). Spreadsheet functions and sorting live here, not in a dialog.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Table Format | `gallery` | A | the preset AutoFormats plus the user's saved ones | Default | |
| 2 | Save Format | `btn` | A | | | sel, adds to the gallery |
| | `sep` | `sep` | | | | |
| 3 | Rows | `spin` | B | 1 … 999 | 4 | |
| 4 | Columns | `spin` | B | 1 … 99 | 3 | |
| 5 | Row Height | `spin` | B | | — | sub |
| 6 | Column Width | `spin` | B | | — | sub |
| 7 | Cell Fill | `swatch` | B | | none | sub |
| 8 | Cell Border | `split` | B | All, Outer, Inner, Top, Bottom, Left, Right, None | All | sub |
| 9 | Border Width | `combo` | B | | 0.5 pt | sub |
| 10 | Border Colour | `swatch` | B | | black | sub |
| | `sep` | `sep` | | | | |
| 11 | Insert Rows Above | `btn` | C | | | sub, `tbl-row-above` |
| 12 | Insert Rows Below | `btn` | C | | | sub, `tbl-row-below` |
| 13 | Insert Columns Left | `btn` | C | | | sub, `tbl-col-left` |
| 14 | Insert Columns Right | `btn` | C | | | sub, `tbl-col-right` |
| 15 | Delete Rows | `btn` | C | | | sub |
| 16 | Delete Columns | `btn` | C | | | sub |
| 17 | Merge Cells | `btn` | C | | | sub |
| 18 | Split Cells | `btn` | C | | | sub |
| 19 | Distribute Rows Evenly | `btn` | C | | | sub |
| 20 | Distribute Columns Evenly | `btn` | C | | | sub |
| 21 | AutoFit to Contents | `btn` | C | | | sel |
| | `sep` | `sep` | | | | |
| 22 | Cell Format | `drop` | C | General, Number, Currency, Percentage, Date, Time, Text | General | sub |
| 23 | Decimals | `spin` | C | 0 … 9 | 2 | sub |
| 24 | Insert Function | `split` | C | Sum, Average, Count, Min, Max, Product, Median, Round, If, More… | Sum | sub |
| 25 | Recalculate | `btn` | C | | | sel |
| 26 | Sort | `btn` | C | | | sel, opens §14.10 |
| 27 | Convert Table to Text | `btn` | C | | | sel |
| | `sep` | `sep` | | | | |
| 28 | Table Formats | `btn` | D | | | opens §14.4 |

### 9.14 Chart

`Icons: cht`. A chart is a live view of table data (x9. 71).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Chart Type | `gallery` | A | Column, Stacked Column, Bar, Stacked Bar, Line, Area, Pie, Doughnut, Scatter, Bubble, Radar, Mixed | Column | swapping type keeps the data (x9. 72) |
| 2 | Chart Style | `gallery` | A | the Styles panel's chart presets | Default | |
| | `sep` | `sep` | | | | |
| 3 | Data Range | `text` | B | | all | sel, e.g. `A1:D12` |
| 4 | Series In | `radio` ×2 | B | Rows, Columns | Rows | sel |
| 5 | First Row is Header | `tgl` | B | | on | sel |
| 6 | First Column is Header | `tgl` | B | | on | sel |
| | `sep` | `sep` | | | | |
| 7 | Legend | `split` | B2 | None, Top, Bottom, Left, Right | Right | sel |
| 8 | Data Labels | `tgl` | B2 | | off | sel |
| 9 | Gridlines | `tgl` | B2 | | on | sel |
| 10 | Axis Titles | `tgl` | B2 | | off | sel |
| | `sep` | `sep` | | | | |
| 11 | Chart Data | `btn` | D | | | sel, `panel-chart-data`, shows the Chart Data panel in the bottom dock |
| 12 | Chart Settings | `btn` | D | | | sel, `panel-charts`, shows the Charts panel |

### 9.15 Calendar

`Icons: cal`. Table-based, so §9.13's cell controls also apply when a cell is
selected (x9. 74).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Month | `drop` | A | January … December | the current month | |
| 2 | Year | `spin` | A | 1900 … 2999 | the current year | also settable once for the whole publication via User Details |
| 3 | Calendar Format | `gallery` | A | the preset calendar AutoFormats | Default | |
| | `sep` | `sep` | | | | |
| 4 | Week Starts | `drop` | B | Monday … Sunday | Monday | |
| 5 | Layout | `radio` ×3 | B | Month to View, Week to View, Year to View | Month to View | |
| 6 | Show Week Numbers | `tgl` | B | | off | |
| 7 | Show Adjacent Months | `tgl` | B | | on | |
| | `sep` | `sep` | | | | |
| 8 | Edit Calendar | `btn` | C | | | sel, opens §14.11 |
| 9 | Calendar Events | `btn` | C | | | sel, opens the Event Manager (§14.13) |
| 10 | Show Public Holidays | `tgl` | C | | off | |
| 11 | Region | `drop` | C | the installed holiday regions | the desktop locale | |
| 12 | Show Personal Events | `tgl` | C | | on | |
| 13 | Event Types | `split` | C | Business, Personal, World — each colour-coded and switchable per publication | all | X9's event types (x9. 10) |

### 9.16 Picture Frame

`Icons: pic`. An empty frame a picture is later dropped into (x9. 82).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Frame Shape | `gallery` | A | the 14 flyout shapes plus the user's saved frames | Rectangle | |
| 2 | Photo Border | `gallery` | A | the installed photo-based borders, None | None | savable (parity §H) |
| | `sep` | `sep` | | | | |
| 3 | Frame Properties | `btn` | B | | | sel, opens §14.7 |
| 4 | Scaling | `drop` | B | Scale to Minimum, Scale to Maximum, Stretch to Fit, No Scale | Scale to Maximum | x5. 173 |
| 5 | Horizontal Alignment | `radio` ×3 | B | Left, Centre, Right | Centre | `mode-halign-left`, `mode-halign-centre`, `mode-halign-right` |
| 6 | Vertical Alignment | `radio` ×3 | B | Top, Middle, Bottom | Middle | `mode-valign-top`, `mode-valign-middle`, `mode-valign-bottom` |
| | `sep` | `sep` | | | | |
| 7 | Insert Picture | `btn` | C | | | sel, `tool-picture` |
| 8 | Picture from Library | `btn` | C | | | sel, the shared image library — CARRY-OVER §1 |
| 9 | AutoFlow Pictures | `btn` | C | | | fills a sequence of empty frames |
| 10 | Save as Frame Shape | `btn` | C | | | sel |

### 9.17 Picture

`Icons: pic`. A placed picture (x9. 80).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Link State | `radio` ×2 | A | Embedded, Linked | Linked | `mode-embedded`, `mode-linked` |
| 2 | Resolution | `label` | A | | | effective dpi at the placed size; `--warn` below 150, `--danger` below 96 |
| | `sep` | `sep` | | | | |
| 3 | Brightness | `slide` | B | −100 … 100 | 0 | |
| 4 | Contrast | `slide` | B | −100 … 100 | 0 | |
| 5 | Opacity | `slide` | B | 0 … 100% | 100% | |
| 6 | Greyscale | `tgl` | B | | off | |
| 7 | Auto Levels | `btn` | B | | | sets the Levels filter's three values from the picture |
| 8 | Auto Contrast | `btn` | B | | | the same stretch with the midtone left alone |
| | `sep` | `sep` | | | | |
| 9 | Pan Within Frame | `tgl` | B2 | | off | sel |
| 10 | Zoom Within Frame | `slide` | B2 | 100 … 800% | 100% | sel |
| 11 | Replace Picture | `btn` | B2 | | | sel |
| 12 | Relink | `btn` | B2 | | | sel, linked only |
| | `sep` | `sep` | | | | |
| 13 | Square Crop | `btn` | C | | | sel, `tool-square-crop`, arms §9.18 |
| 14 | Irregular Crop | `btn` | C | | | sel, `tool-irregular-crop`, arms §9.19 |
| 15 | Crop to Shape | `split` | C | the Smart Shape set | — | sel, `obj-crop-to-shape` |
| 16 | Remove Crop | `btn` | C | | | sel |
| 17 | Straighten | `slide` | C | −45 … 45 | 0 | sel, degrees |
| 18 | Red-eye | `btn` | C | | | sel |
| 19 | Spot Repair | `tgl` | C | | off | sel |
| 20 | Magic Eraser | `btn` | C | | | sel, opens §14.47 |
| 21 | Magic Expand | `btn` | C | | | sel, opens §14.48 |
| 22 | Upscale | `btn` | C | | | sel, opens §14.49 |
| 23 | Magic Grab | `btn` | C | | | sel, opens §14.50 |
| | `sep` | `sep` | | | | |
| 24 | Cutout | `btn` | D | | | sel, opens §14.15 |
| 25 | Photo Filters | `btn` | D | | | sel, opens §14.16 |
| 26 | Edit in PAINTcanvas | `btn` | D | | | sel, hands the picture to the editor §14.26 names and takes the saved result back |
| 27 | Export as Picture | `btn` | D | | | sel |

Controls 7 and 8 are the one-click half of X9's adjustments (`XwASjhI7g8I`:
"use the controls on this toolbar to increase and decrease brightness and to
apply auto levels, auto contrast adjustments"). Both write a **Levels** filter
into the stack §14.16 edits — not a second, parallel adjustment — so what they
did is visible as three numbers afterwards and is one undo entry. Auto Levels
sets black point, white point *and* gamma; Auto Contrast sets the two end
points and leaves gamma at 1, which is the difference between the two commands
and the only difference a single tone curve can carry.

### 9.18 Square Crop

`Icons: crop`. Crops by dragging the eight handles (x9. 83). Chosen with marching ants on a picture, it crops the frame to the ants' bounds at once — the pixels stay where they are and the handles still move every edge — and drops the ants; the Irregular Crop does the same and takes the ants' shape as its outline. Arrange ▸ Crop to Selection does the Irregular Crop's version from any tool (JAN-1066, PhotoCraft's Crop with a selection). Chosen with no picture selected, the hint line says to click one; a control on this bar or §9.19's that cannot act on what is selected says why there instead of doing nothing (JAN-1076). The tool is not the only way to crop: with the Pointer, **Shift held at the press** on one of a selected picture's eight handles makes that drag a Crop Frame drag, free in aspect, instead of a resize (JAN-1105). The mode is fixed at mouse-down: letting Shift go mid-drag still crops, and Shift pressed only after a resize has begun keeps proportions as before. While Shift is held with an unlocked, unrotated picture selected, the eight squares are drawn as crop marks in `--crop-outline` and the pointer over them is the Square Crop cursor. One drag is one undo entry, *Crop Picture*. And under a selection tool, ants on a picture hide that picture's handles: the area is a region of its pixels, not the object picked up.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Crop Mode | `radio` ×2 | A | Crop Frame, Crop Content | Crop Frame | `mode-crop-frame`, `mode-crop-content` |
| 2 | Aspect | `drop` | A | Free, Original, Square, 4:3, 3:2, 16:9, Custom… | Free | |
| 3 | Feather | `slide` | B | 0 … 100 pt | 0 | applied outside the crop outline (x5. 80) |
| 4 | Crop Left | `spin` | B2 | | 0 | sel, in Crop Frame moves that edge of the frame and keeps the pixels put, in Crop Content slides the picture — one that cannot change says why on the hint line (JAN-1076) |
| 5 | Crop Right | `spin` | B2 | | 0 | sel |
| 6 | Crop Top | `spin` | B2 | | 0 | sel |
| 7 | Crop Bottom | `spin` | B2 | | 0 | sel |
| | `sep` | `sep` | | | | |
| 8 | Irregular Crop | `btn` | C | | | `tool-irregular-crop`, switches to §9.19 |
| 9 | Crop to Selection | `btn` | C | | | `tool-square-crop`; Arrange ▸ Crop to Selection, enabled while there are marching ants — Select ▸ Reselect brings them back with this tool chosen (JAN-1076) |
| 10 | Remove Crop | `btn` | C | | | sel, `pic-remove-crop` |
| 11 | Edit Wrap Outline | `btn` | C | | | sel, `crop-edit-wrap-outline`; the wrap outline is a separate curve from the crop outline |

### 9.19 Irregular Crop

`Icons: crop`. The Curve bar (§9.25) appears to the right of this one, because
the crop outline is an editable curve (x9. 84).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Outline Preset | `gallery` | A | the Smart Shape set, Trace Picture | Rectangle | |
| 2 | Feather | `slide` | B | 0 … 100 pt | 0 | |
| 3 | Reset Outline | `btn` | C | | | sel |
| 4 | Remove Crop | `btn` | C | | | sel, `pic-remove-crop` |
| 5 | Copy to Wrap Outline | `btn` | C | | | sel; the one operation that deliberately links the two curves |

### 9.20 QR Code

`Icons: qr`. X9's QR codes (x9. 91). The content dialog opens on insert and on
double-click; the bar is what is available without reopening it.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Code Type | `drop` | A | Plain Text, Internet Page, Email, Telephone, SMS, VCard, VEvent | Internet Page | |
| 2 | Content | `text` | A | | — | the single-field types edit in place |
| 3 | Edit Content | `btn` | A | | | opens §14.17 for the multi-field types |
| | `sep` | `sep` | | | | |
| 4 | Error Correction | `drop` | B | Low, Medium, Quartile, High | Medium | |
| 5 | Quiet Zone | `spin` | B | 0 … 8 | 4 | modules |
| 6 | Foreground | `swatch` | B | | black | |
| 7 | Background | `swatch` | B | | white | |
| 8 | Lock Square | `tgl` | B | | on | keeps the aspect square, as X9 recommends |

### 9.21 Pencil

`Icons: line`. Freehand with curve fitting (x5. 198).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Smoothness | `slide` | A | 0 … 100% | 50% | how hard the curve fit pulls |
| 2 | Line Colour | `swatch` | B | | black | |
| 3 | Line Width | `combo` | B | | 1 pt | accepts `Hairline` |
| 4 | Line Style | `drop` | B | None, Single, Calligraphic, 5 dashed, 3 double | Single | |
| 5 | Line Ends | `drop` | B | the arrowhead set | None | |
| 6 | Fill | `swatch` | B2 | | none | applies when the curve closes |
| | `sep` | `sep` | | | | |
| 7 | Close Curve | `btn` | C | | | sel, `node-close-curve` |
| 8 | Smooth | `btn` | C | | | sel, `node-smooth-selection`, re-fits the whole curve |

### 9.22 Pen

`Icons: line`. Bézier drawing. The three segment modes have number-key
shortcuts, as the guide states (x5. 198).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Segment Type | `radio` ×3 | A | Straight `1`, Bézier `2`, Smooth `3` | Bézier | `mode-seg-straight`, `mode-seg-bezier`, `mode-seg-smooth` |
| 2 | Line Colour | `swatch` | B | | black | |
| 3 | Line Width | `combo` | B | | 1 pt | |
| 4 | Line Style | `drop` | B | as §9.21 | Single | |
| 5 | Line Ends | `drop` | B | the arrowhead set | None | |
| 6 | Fill | `swatch` | B2 | | none | |
| | `sep` | `sep` | | | | |
| 7 | Close Curve | `btn` | C | | | sel, `node-close-curve` |
| 8 | Break Curve | `btn` | C | | | sub, `node-break-curve` |

### 9.23 Straight Line

`Icons: line`.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Constrain | `drop` | A | Free, 15°, 45°, 90° | 15° | the Shift-drag increment |
| 2 | Line Colour | `swatch` | B | | black | |
| 3 | Line Width | `combo` | B | | 1 pt | |
| 4 | Line Style | `drop` | B | as §9.21 | Single | |
| 5 | Line Ends | `drop` | B | the arrowhead set | None | |
| 6 | Line End Scale | `spin` | B2 | 10 … 400% | 100% | x5. 199 |
| 7 | Length | `spin` | B2 | | — | sel |
| 8 | Angle | `spin` | B2 | −360 … 360 | — | sel |

### 9.24 Smart Shapes

`Icons: shape`. One bar for all 24 members. Zone A's second control is the
reason PagePlus calls this always-at-hand: it swaps the shape in place without
redrawing it (x5. 202).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Shape | `gallery` | A | the 24 Smart Shapes | Rectangle | swaps a selected shape in place |
| 2 | Shape Parameter 1 | `slide` | A | 0 … 100% | per shape | the first on-canvas slider handle; label and range come from the shape |
| 3 | Shape Parameter 2 | `slide` | A | 0 … 100% | per shape | shown only when the shape has a second |
| | `sep` | `sep` | | | | |
| 4 | Fill | `swatch` | B | | none | |
| 5 | Line Colour | `swatch` | B | | black | |
| 6 | Line Width | `combo` | B | | 1 pt | |
| 7 | Line Style | `drop` | B | as §9.21 | Single | |
| 8 | Corner | `drop` | B2 | Mitre, Round, Bevel | Mitre | |
| 9 | Join | `drop` | B2 | Mitre, Round, Bevel | Mitre | |
| | `sep` | `sep` | | | | |
| 10 | Convert to Curves | `btn` | C | | | sel, `obj-convert-to-curves`; parameters are lost, and the bar says so in the hint |
| 11 | Save as Shape | `btn` | C | | | sel, `act-save-shape` |

### 9.25 Curve — a node or segment selected

`Icons: node`. The bar that stands in for a Node tool (x5. 199, 203). It
appears under the Pointer when a curve node is selected, and to the right of
§9.19 when an irregular crop outline is being edited.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Nodes | `label` | A | | | "2 of 14 nodes" |
| 2 | Node Type | `radio` ×3 | A | Sharp, Smooth, Symmetric | — | sub, `mode-node-sharp`, `mode-node-smooth`, `mode-node-symmetric` |
| 3 | Segment Type | `radio` ×2 | A | Straight, Curved | — | sub, `mode-seg-straight`, `mode-seg-curved` |
| | `sep` | `sep` | | | | |
| 4 | Node X | `spin` | B | | — | sub |
| 5 | Node Y | `spin` | B | | — | sub |
| | `sep` | `sep` | | | | |
| 6 | Add Node | `btn` | C | | | sub |
| 7 | Delete Node | `btn` | C | | | sub |
| 8 | Join Nodes | `btn` | C | | | sub, needs two endpoints |
| 9 | Break Curve | `btn` | C | | | sub |
| 10 | Close Curve | `btn` | C | | | sel |
| 11 | Reverse Curve | `btn` | C | | | sel |
| 12 | Smooth Selection | `btn` | C | | | sub |
| 13 | Select All Nodes | `btn` | C | | | sel |

### 9.26 Fill

`Icons: fill`. On-canvas gradient handles plus the bar (x9. 103). A click recolours what is under the pointer with the foreground colour, a right-click with the background colour (JAN-1029): the part of an object it is on — its fill, its line or the letter of text — a flood fill of a picture's pixels within the Tolerance, or, on bare page, the page's background (JAN-1046). A transparent pixel of a selected picture, or one with marching ants, is that picture's, and the fill takes every transparent pixel it touches whatever colour they hide; an unselected picture's transparency is the page under it (JAN-1058). A drag across an object sets a gradient.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Foreground Colour | `swatch` | A | | black | what a click with the Fill tool fills with (JAN-1029) |
| 2 | Background Colour | `swatch` | A | | white | what a right-click with the Fill tool fills with (JAN-1029) |
| 3 | Swap Colours | `btn` | A | | | `act-swap-all`, swaps the foreground and background colours |
| 4 | Tolerance | `slide` | A | 0 … 100% | 25% | how far a click spreads into neighbouring colours, on a picture's pixels and on matching colours (JAN-1046) |
| 5 | Contiguous | `tgl` | A | | on | `act-contiguous`; on fills only the connected region under the pointer, off every matching colour in what was clicked (JAN-1046) |
| 6 | Anti-alias | `tgl` | A | | on | `act-anti-alias`; on blends the pixels just outside a picture fill partly, so its edge is smooth rather than stair-stepped (JAN-1058) |
| | `sep` | `sep` | | | | |
| 7 | Fill Type | `drop` | A | None, Solid, Linear, Radial, Conical, Ellipse, Square, Three Colour, Four Colour, Plasma, Bitmap | Solid | |
| 8 | Start Colour | `swatch` | B | | — | sel; the popup ends in More Colours… (x9. 104) |
| 9 | End Colour | `swatch` | B | | — | sel, gradient types only |
| 10 | Key Colour | `swatch` | B | | — | sub, the selected gradient stop |
| 11 | Tint | `slide` | B | −100 … 100% | 0 | sel |
| | `sep` | `sep` | | | | |
| 12 | Bitmap | `gallery` | B2 | the installed bitmap fills plus the user's pictures | — | Bitmap type only |
| 13 | Scale | `slide` | B2 | 10 … 1000% | 100% | Bitmap type only |
| 14 | Rotation | `spin` | B2 | −360 … 360 | 0 | sel |
| 15 | Repeat | `drop` | B2 | None, Tile, Mirror, Pad | Tile | Bitmap type only |
| | `sep` | `sep` | | | | |
| 16 | Add Stop | `btn` | C | | | sub |
| 17 | Delete Stop | `btn` | C | | | sub |
| 18 | Reverse Gradient | `btn` | C | | | sel |
| 19 | Reset Fill Path | `btn` | C | | | sel |
| | `sep` | `sep` | | | | |
| 20 | Edit Fill | `btn` | D | | | sel, opens the gradient editor |
| 21 | Swatches | `btn` | D | | | `panel-swatches`, shows the Swatches panel |

### 9.27 Transparency

`Icons: trans`. The same gradient types applied to opacity (x9. 108).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Transparency Type | `drop` | A | None, Solid, Linear, Radial, Conical, Ellipse, Square, Three Colour, Four Colour, Plasma, Bitmap | None | |
| 2 | Opacity | `slide` | B | 0 … 100% | 100% | sel |
| 3 | Start Opacity | `slide` | B | 0 … 100% | 100% | sel, gradient types only |
| 4 | End Opacity | `slide` | B | 0 … 100% | 0% | sel, gradient types only |
| 5 | Key Opacity | `slide` | B | 0 … 100% | — | sub, the selected stop |
| | `sep` | `sep` | | | | |
| 6 | Bitmap | `gallery` | B2 | the installed transparency bitmaps | — | Bitmap type only |
| 7 | Scale | `slide` | B2 | 10 … 1000% | 100% | Bitmap type only |
| 8 | Rotation | `spin` | B2 | −360 … 360 | 0 | sel |
| | `sep` | `sep` | | | | |
| 9 | Add Stop | `btn` | C | | | sub, `fill-add-stop` |
| 10 | Delete Stop | `btn` | C | | | sub, `fill-delete-stop` |
| 11 | Reverse Transparency | `btn` | C | | | sel, `fill-reverse-gradient` |
| 12 | Remove Transparency | `btn` | C | | | sel |
| | `sep` | `sep` | | | | |
| 13 | Transparency Panel | `btn` | D | | | `panel-transparency`, shows the Transparency panel |

### 9.28 Shadow

`Icons: shadow`. Five on-canvas handles, each mirrored by a bar control
(x5. 212: blur, origin, opacity, colour, scaling).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Shadow Kind | `radio` ×2 | A | Basic, Skewed | Basic | origin at the centre or at the edge |
| 2 | Colour | `swatch` | B | | 50% black | sel |
| 3 | Opacity | `slide` | B | 0 … 100% | 60% | sel |
| 4 | Blur | `slide` | B | 0 … 100 pt | 4 pt | sel |
| 5 | Offset X | `spin` | B | | 2 mm | sel |
| 6 | Offset Y | `spin` | B | | 2 mm | sel |
| | `sep` | `sep` | | | | |
| 7 | Scale X | `slide` | B2 | 10 … 400% | 100% | sel |
| 8 | Scale Y | `slide` | B2 | 10 … 400% | 100% | sel |
| 9 | Shear | `spin` | B2 | −89 … 89 | 0 | sel, Skewed only |
| | `sep` | `sep` | | | | |
| 10 | Remove Shadow | `btn` | C | | | sel |
| 11 | Filter Effects | `btn` | D | | | sel, `attr-filter-effects`, opens §14.6 for the full effect stack |

### 9.29 Mesh Warp

`Icons: warp`. Perspective, slant and bulge envelopes (x5. 93).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Preset Warp | `gallery` | A | Perspective Left, Perspective Right, Perspective Top, Perspective Bottom, Slant, Bulge, Pinch, Arch Up, Arch Down, Wave, Flag, Custom | Perspective Left | |
| 2 | Mesh | `drop` | A | 2 × 2, 3 × 3, 4 × 4 | 2 × 2 | |
| 3 | Enable Warp | `tgl` | A | | on | the guide's Disable Warp, inverted so the control reads positively |
| 4 | Warp Fills | `tgl` | B | | on | whether the warp extends to a gradient or bitmap fill and to a bitmap's pixels |
| | `sep` | `sep` | | | | |
| 5 | Node Type | `radio` ×2 | B2 | Sharp, Smooth | Smooth | sub, `mode-node-sharp`, `mode-node-smooth` |
| 6 | Node X | `spin` | B2 | | — | sub |
| 7 | Node Y | `spin` | B2 | | — | sub |
| | `sep` | `sep` | | | | |
| 8 | Reset Mesh | `btn` | C | | | sel |
| 9 | Reattach Warp | `btn` | C | | | sel |
| 10 | Remove Warp | `btn` | C | | | sel |

### 9.30 Connector

`Icons: conn`. Links shapes; the link survives repositioning (x5. 232).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Connector Type | `radio` ×3 | A | Straight, Elbow, Curved | Elbow | `mode-conn-straight`, `mode-conn-elbow`, `mode-conn-curved` |
| 2 | Routing | `drop` | A | Automatic, Horizontal First, Vertical First | Automatic | Elbow only |
| 3 | Line Colour | `swatch` | B | | black | |
| 4 | Line Width | `combo` | B | | 1 pt | |
| 5 | Line Style | `drop` | B | as §9.21 | Single | |
| 6 | Start End | `drop` | B | the arrowhead set | None | |
| 7 | End End | `drop` | B | the arrowhead set | Arrow | |
| 8 | Corner Radius | `spin` | B2 | 0 … 40 pt | 4 pt | Elbow only |
| | `sep` | `sep` | | | | |
| 9 | Reroute | `btn` | C | | | sel |
| 10 | Detach | `btn` | C | | | sel |
| 11 | Show Connection Points | `tgl` | D | | off | |

### 9.31 Connection Point

`Icons: conn`. Adds the points a connector may attach to (x5. 232).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Point X | `spin` | A | 0 … 100% | — | sub, as a fraction of the shape's bounding box |
| 2 | Point Y | `spin` | A | 0 … 100% | — | sub |
| 3 | Direction | `drop` | A | Any, Left, Right, Up, Down | Any | sub |
| 4 | Add Point | `btn` | C | | | sel |
| 5 | Delete Point | `btn` | C | | | sub |
| 6 | Reset Points | `btn` | C | | | sel, back to the shape's four defaults |

### 9.32 Hyperlink

`Icons: link`.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Target Kind | `drop` | A | Page, Anchor, Internet Page, Email, File, PDF Action | Page | |
| 2 | Target | `combo` | A | the targets of that kind in the publication | — | |
| 3 | Tooltip | `text` | B | | — | the PDF tooltip for the link |
| 4 | Open In | `drop` | B | Same Window, New Window | Same Window | Internet Page only |
| | `sep` | `sep` | | | | |
| 5 | Apply | `btn` | C | | | sel, `act-apply` |
| 6 | Remove Hyperlink | `btn` | C | | | sel |
| 7 | Hyperlink Manager | `btn` | D | | | lists every hyperlink in the publication (parity §I) |

### 9.33 Group

`Icons: obj`. Replaces §9.2 when the selection is a group. The group's own
bounding box is `--selection-group`.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Group | `label` | A | | | "Group of 6" |
| 2 | X | `spin` | B | | — | |
| 3 | Y | `spin` | B | | — | |
| 4 | Width | `spin` | B | | — | |
| 5 | Height | `spin` | B | | — | |
| 6 | Lock Aspect | `tgl` | B | | on | |
| 7 | Scale Line Widths | `tgl` | B2 | | on | whether resizing a group scales its strokes |
| 8 | Scale Text | `tgl` | B2 | | on | |
| | `sep` | `sep` | | | | |
| 9 | Enter Group | `btn` | C | | | |
| 10 | Ungroup | `btn` | C | | | `arr-ungroup` |
| 11 | Lock Object | `tgl` | C | | off | `arr-lock` |

### 9.34 Instant 3D

`Icons: fx3d`. Shown while the Attributes toolbar's Instant 3D toggle is on,
replacing zones A to C of whatever bar was there (x5. 212). The bar's contents
change with the category, which is why zone A's first control is the category.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Category | `drop` | A | Bevel, Lathe, Lighting, Material | Bevel | the bar's later zones follow this |
| 2 | Profile | `gallery` | A | the bevel or lathe profiles of that category | Round | Bevel and Lathe |
| 3 | Depth | `slide` | B | 0 … 100 pt | 6 pt | Bevel and Lathe |
| 4 | Blur | `slide` | B | 0 … 100% | 20% | Bevel |
| 5 | Light 1 Angle | `spin` | B | 0 … 360 | 135 | Lighting |
| 6 | Light 1 Colour | `swatch` | B | | white | Lighting |
| 7 | Light 1 Elevation | `slide` | B | 0 … 90 | 45 | Lighting |
| 8 | Add Light | `btn` | B2 | | | Lighting, up to three |
| 9 | Ambient | `slide` | B2 | 0 … 100% | 30% | Lighting |
| 10 | Diffuse | `slide` | B2 | 0 … 100% | 60% | Material |
| 11 | Specular | `slide` | B2 | 0 … 100% | 40% | Material |
| 12 | Gloss | `slide` | B2 | 0 … 100% | 50% | Material |
| | `sep` | `sep` | | | | |
| 13 | Reset Defaults | `btn` | C | | | sel |
| 14 | Remove 3D | `btn` | C | | | sel |

### 9.35 Master page — nothing selected, editing a master

`Icons: page`. Replaces §9.1 while the canvas is showing a master page
(x9. 32). Named masters and bulk assignment are X9's additions (x9. 10).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Master | `combo` | A | the publication's masters | the current one | editable: this is where a master is renamed |
| 2 | Dual Master | `tgl` | A | | off | left and right components for facing pages (x9. 28) |
| | `sep` | `sep` | | | | |
| 3 | New Master | `btn` | C | | | |
| 4 | Duplicate Master | `btn` | C | | | |
| 5 | Delete Master | `btn` | C | | | |
| 6 | Assign to Pages | `btn` | C | | | multi-select pages, one operation (x9. 10) |
| 7 | Swap Out Master | `btn` | C | | | replaces this master across several pages at once |
| 8 | Add Additional Master | `btn` | C | | | adds this master to several pages without removing theirs |
| | `sep` | `sep` | | | | |
| 9 | Return to Page | `btn` | C | | | |
| 10 | Layout Guides | `btn` | D | | | opens §14.3 |
| 11 | Pages Panel | `btn` | D | | | `panel-pages` |

### 9.36 Magic Wand

`Icons: sel`. A click on a picture selects the pixels of a colour like the one clicked, PhotoCraft's Magic Wand (JAN-1061), and leaves the same marching ants as §9.4, which Fill, Delete, Cut, Copy and the colour panels then keep inside. Held at the click, Shift adds, Alt or Ctrl subtracts and Shift with Alt intersects; Subtract and Intersect grow only through the ants there are, and with no ants on that picture make a new selection. A transparent pixel selects only transparent pixels, whatever colour they hide. A click that leaves nothing selected says *No pixels are selected.*; one off every picture deselects. Anti-alias's fringe stays partly selected (JAN-1063), so a Fill or a Delete blends into it.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Selection Mode | `radio` ×4 | A | Replace, Add, Subtract, Intersect | Replace | `mode-select-replace`, `mode-select-add`, `mode-select-subtract`, `mode-select-intersect`; shared with §9.4 |
| 2 | Tolerance | `slide` | A | 0 … 255 levels | 32 | how far a click spreads into neighbouring colours; a change of hue counts twice a change of brightness |
| 3 | Contiguous | `tgl` | A | | on | `act-contiguous`; on selects only the connected region under the pointer, off every similar pixel of the picture |
| 4 | Anti-alias | `tgl` | A | | on | `act-anti-alias`; on takes in the pixels just round the region partly, by how near their colour is |
| 5 | Sample Size | `drop` | A | Point Sample, 3 by 3 Average, 5 by 5 Average, 11 by 11 Average, 31 by 31 Average, 51 by 51 Average, 101 by 101 Average | Point Sample | what the click compares against: the pixel, or the average of the square round it |

### 9.37 Brush

`Icons: fill`. Paints a picture's pixels in the foreground colour, PhotoCraft's Brush (JAN-1064): a press on a picture starts a stroke, the drag paints it, and the release puts it on the picture as one undo step. Dabs go down every tenth of the tip's diameter along the pointer's path, and a stroke that crosses itself does not darken. With marching ants on the picture the stroke keeps inside them; otherwise it keeps to what of the picture its frame shows. A ring the size of the tip follows the pointer — with Pixel on, the square of pixels a dab there paints. Shift-click draws a straight line from where the last stroke on that picture ended; Shift-drag holds the stroke level or upright once the pointer has moved 3 screen pixels. `[` and `]` step the size through 1, 2 … 10, 15 … 50, 60 … 100, 125 … 200, 250, 300 and then every 100 px; Shift-`[` and Shift-`]` step the hardness by quarters. On bare page it paints nothing and says to pick a picture. The vector line the Pencil draws is the Pencil's (§9.21).

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Foreground Colour | `swatch` | A | | black | the colour it paints; the Fill tool's own (§9.26) |
| 2 | Brush Size | `slide` | A | 1 … 5000 px | 20 px | the tip's diameter, in the picture's pixels |
| 3 | Hardness | `slide` | A | 0 … 100% | 100% | how much of the tip is solid before its edge fades |
| 4 | Brush Opacity | `slide` | A | 0 … 100% | 100% | the most one stroke covers what is under it |
| 5 | Pixel | `tgl` | A | | off | `tool-pencil`; the Pencil's tip — every pixel it touches in full, none partly, on the pixel grid, the opacity in steps of 1/255 |

### 9.38 Eraser

`Icons: fill`. Rubs a picture's pixels out to transparent, PhotoCraft's Eraser (JAN-1065): the Brush's stroke (§9.37), but where the Brush would put paint on, the Eraser takes the pixel's opacity down by as much — a pixel the tip covers fully at 100% Brush Opacity is gone, one it covers half is half as opaque, and its colour is kept. A press on a picture starts a stroke, the drag erases, and the release puts it on the picture as one undo step. While the stroke is being made, what it has taken away shows the frame's solid fill, or else the paper. With marching ants on the picture it erases only inside them; otherwise only what the frame shows. Shift-click, Shift-drag and the ring are the Brush's; `[` and `]` step the Eraser's own size and Shift-`[` and Shift-`]` its hardness, which the Brush does not share. In Block mode the Eraser is a hard square of 16 screen pixels, so how much it takes depends on the zoom; Brush Size, Hardness and Brush Opacity do not apply to it and `[` and `]` leave them alone. On bare page it erases nothing and says to pick a picture. To remove a whole object, select it and press Delete.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Eraser Mode | `drop` | A | Brush, Pencil, Block | Brush | Brush is the soft round tip; Pencil the Pencil's hard whole pixels (§9.37 Pixel); Block a hard square of 16 screen pixels |
| 2 | Brush Size | `slide` | A | 1 … 5000 px | 20 px | the tip's diameter, in the picture's pixels; not in Block mode |
| 3 | Hardness | `slide` | A | 0 … 100% | 100% | how much of the tip is solid before its edge fades; Brush mode only |
| 4 | Brush Opacity | `slide` | A | 0 … 100% | 100% | the most one stroke takes away; not in Block mode |

### 9.39 Eyedropper

`Icons: fill`. Picks a colour from the page, PhotoCraft's Eyedropper (JAN-1067), on the Fill tool's flyout. It reads the document, not the screen: over a picture it takes the picture's own pixels at the picture's own resolution, as its filters and cutout show them, whatever the zoom and however the frame scales it, averaged over the Sample Size with each pixel weighted by its opacity; over a shape, a line or letters it takes the colour they are painted in — a CMYK, spot or scheme colour as itself when that is what shows; on bare page the paper. No handle, guide or marching ant is ever picked. A click makes the colour the foreground colour (§9.26), shows it on the Colour panel and gives it to the selection as the Colour panel's Fill / Line / Text target says, as one undo step; marching ants are left alone. Alt-click makes it the background colour and changes nothing else. A drag keeps sampling, and the release is the one change. Where a picture is fully clear it picks nothing and keeps the colour picked so far. With the Fill tool or the Brush, Alt-click picks the foreground colour in the same way without leaving the tool. Pick from Screen (§11.3) stays for other windows.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Sample Size | `drop` | A | Point Sample, 3 by 3 Average, 5 by 5 Average, 11 by 11 Average, 31 by 31 Average, 51 by 51 Average, 101 by 101 Average | Point Sample | the square of the picture's own pixels averaged round the one under the pointer (PhotoCraft `SAMPLE_SIZES`) |
| 2 | Foreground Colour | `swatch` | A | | black | what a click picks into; the Fill tool's own (§9.26) |
| 3 | Background Colour | `swatch` | A | | white | what an Alt-click picks into; the Fill tool's own (§9.26) |

### 9.40 Picture Grid

`Icons: obj`. Replaces §9.33 when the selected group is a picture grid
(Insert ▸ Picture Grid…, §14.45, JAN-1083). The cells are empty picture frames:
dropping a picture file on one, or Insert Picture with one selected (a
double-click steps into the grid and selects the cell), fills it and crops it to the cell, and its pan
and zoom are a picture frame's. Changing Gap or Margin lays the cells out again
inside the grid's outer edge, wherever the grid has been moved or resized to.

| # | Control | Type | Zone | Values | Default | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Grid | `label` | A | | | "Picture grid of 4" |
| 2 | X | `spin` | B | | — | |
| 3 | Y | `spin` | B | | — | |
| 4 | Width | `spin` | B | | — | |
| 5 | Height | `spin` | B | | — | |
| 6 | Lock Aspect | `tgl` | B | | on | |
| 7 | Gap | `spin` | B2 | | 6 pt | the space between neighbouring cells |
| 8 | Margin | `spin` | B2 | | 0 pt | the space between the outer cells and the grid's edge |
| | `sep` | `sep` | | | | |
| 9 | Fill Cells | `btn` | C | | | puts several pictures into the empty cells in reading order, `pic-autoflow-pictures` |
| 10 | Enter Group | `btn` | C | | | |
| 11 | Ungroup | `btn` | C | | | `arr-ungroup` |
| 12 | Lock Object | `tgl` | C | | off | `arr-lock` |

---

## 10. Context toolbar — selection-type overlays

A selection that is *also* something else appends a short run to the bar it
already has, before zone D. These are additions, not replacements.

| Selection | Appended controls |
| --- | --- |
| **On a master page** | `label` Master · `btn` Edit Master (`page-edit-master`) |
| **On a non-current layer** | `drop` Layer (the page's layers) · `btn` Move to Current Layer (`act-move-to-layer`) |
| **Anchored in text** | `drop` Anchor Position (Inline, Above Line, Below Line, Fixed) · `drop` Relative To (Anchor, Column, Frame, Margin, Page) · `btn` Anchor Properties (`act-anchor-properties`) |
| **Has a hyperlink** | `btn` Edit Hyperlink (`link-edit-hyperlink`) · `btn` Remove Hyperlink (`link-remove-hyperlink`) |
| **Has filter effects** | `tgl` Effects On (`fx-effects-on`) · `btn` Edit Effects (`fx-edit-effects`) |
| **Has an object style** | `label` Style name · `btn` Update Style (`act-update-style`) · `btn` Clear Style (`act-clear-style`) |
| **Linked picture is missing** | `label` in `--danger` · `btn` Relink (`pic-relink`) · `btn` Resource Manager (`act-resource-manager`) |
| **Text overflows the frame** | `label` in `--danger` · `btn` AutoFlow (`frame-autoflow`) · `btn` Shrink Text on Overflow (`frame-shrink-text-on-overflow`) |
| **Part of a mail-merge repeating area** | `label` Merge area · `drop` Record · `btn` Merge Fields (`act-merge-fields`) |
| **Locked** | the whole bar disables except `arr-lock`, which unlocks |

The locked rule is the only one that takes controls away, and it is why
`arr-lock` is in zone C of §9.2 rather than zone D: zone D collapses first, and
an unlock button behind a chevron on a bar where nothing else works is a trap.

---

## 11. Studio dock

### 11.1 Structure

320px wide at the right edge, between the context toolbar and the status bar.
Three stacked **groups** there, each with its own 28px tab strip and its own
body. A group's height is user-draggable; group 3, at the top since JAN-1104,
takes the remainder.

**Group 4 is a column of its own down the left edge**, holding the asset
browsers and the templates. Jan has asked for it by name and repeatedly — *"the `<` icon on the
tab's blocks to move said block to the left tab... which should already be there
with assets on it"* (JAN-509, and the same sentence on JAN-507 and JAN-443). It
is not a fourth stacked group in the right-hand column and it is not an overlay:
it is the **left dock area**, which §12.4's `<` has been able to move a group
into since JAN-504 and which until now nothing was ever put in — which is why he
kept writing "the (still not there) left tab".

It reverses §16.7, and the answer to §16.7's own objection is the side. That
decision was that three browsers wanting 400px each cannot live in the Studio
dock without making it too wide for the canvas, and it is still true of the
*right-hand* column: group 4's width comes off the canvas's left edge and none
of groups 1–3 gets narrower for it.

| Group | Default height | Tabs | Side | Title |
| --- | --- | --- | --- | --- |
| **Group 3** | flex, min 440px | Colour · Swatches · Line · Transparency · Styles · Schemes | right | Appearance |
| **Group 1** | 300px | Layers · Pages · Preflight | right | Document |
| **Group 2** | 440px | Character · Paragraph · Text Styles · Fonts · Transform · Align | right | Format |
| **Group 4** | flex, min 180px | Assets · Gallery · How To · Templates | left | Library |

**The rows are in the order the groups stack, top to bottom**, and a group's
first tab is the panel it opens on. Appearance is first and Document opens on
Layers because Jan asked for both, on JAN-1104: *"the default box at the top of
the right tab open the layers as default … Default view on opening should also
have the colour box being the actual first box in the right tab"*. The numbers
did not move with the rows — they are the groups' identity, below.

**Group 1, 2, 3 and 4 are how this document refers to them, not what they are
called on screen.** A group's header is its **Title** — one word for what the
group holds (JAN-1010, Jan: *"the titles should be one word only that captures
what the contents/views have"*). It replaced JAN-453's list of the panels'
names, "Character · Paragraph +4", which said again what the tabs under it
already said. While every panel in the strip is one this row lists, the header
is the Title; a strip holding anything else is named after its first panel, and
an emptied one reads "Empty". Never a list and never a `+n`. The numbers survive
as the groups' identity, which is what the saved layouts of §12.5 and the object
names are keyed on (JAN-453).

The **bottom dock** is 148px tall across the canvas width, collapsed to its
12px grip by default:

| Mode | Tabs | Default |
| --- | --- | --- |
| **Publication** | Chart Data · Charts · Images · Story | collapsed |

Four of the panels are browsers rather than property sheets, and each wants
more than the 320px the right-hand column has. They are group 4's tabs, and
the widest of them is what sets that column's width:

| Panel | Opens as | Default width |
| --- | --- | --- |
| **Assets** | a tab of group 4, down the left edge | 420px |
| **Gallery** | a tab of group 4, down the left edge | 420px |
| **How To** | a tab of group 4, down the left edge | 320px |
| **Templates** | a tab of group 4, down the left edge | 320px |

23 panels in all. Every one has a `panel-*` tab icon and a table in §11.3.

### 11.2 Tab strip

- **A column down the group's outer edge, like the tabbed pages on the side
  of a book** (JAN-1010, Jan: *"replace this scrolling list with a vertical row
  of tabs with each view a label on its tab (bold label is selected tab)"*, the
  PagePlus X9 edge tabs). The left column's tabs stand on its left edge and the
  right column's on its right — the side away from the canvas — and a group
  moved across by §12.4's `<` or `>` takes its tabs to the new outside edge.
- Each tab is its label, running along the tab, whole: never elided. No icon —
  the edge tabs are words, as in the PagePlus picture, and an icon on each made
  a six-tab group 130px taller than its column could give it. Groups 1, 2 and
  3 start at 300px, 440px and at least 440px so every tab stands whole on a
  1440px-tall screen — the window shares the column out in proportion to
  these, so group 3's floor has to be as real as group 2's height. Group 1 was
  210px until JAN-1104 made Layers the panel it opens on: at 210 a 1068px
  window gave the layer tree three rows. Every tab is sized for its label in bold, so the column does
  not shift as the current tab moves.
- The column is `--surface-toolbar`, a closed tab `--surface-sunken`, and the
  current tab is `--surface-panel` with no edge on the page side, so it is
  joined to the body it opens. **The current tab's label is bold**; the others
  are regular weight in `--text-muted`.
- Up and Down (and Left and Right) move between tabs when the column has focus.
- When the window first shows, and after a saved layout is restored, a group
  too short for its tabs is given the shortfall by the groups in its column
  that are taller than their own tabs need — never below their own tabs, and
  nothing moves when every group already fits. A dragged separator is left
  alone after that.
- A group still too short — the column cannot hold every group's tabs — keeps
  them at full length and scrolls the column with Qt's arrows at its ends,
  rather than squeezing or clipping a label.
- Middle-click a tab to close it; View ▸ Studio re-adds it.
- Drag a tab out to float the panel, onto another group's strip to re-tab it,
  or onto the strip's left or right third to reorder.

### 11.3 Panels

Each panel's heading gives its group. Controls are in top-to-bottom order.

#### Pages — group 1, 300px

A `compound`: two stacked `strip`s, masters above and pages below, split
60/140 with a draggable divider (x9. 24).

| Control | Type | Values |
| --- | --- | --- |
| Masters | `strip` | the publication's masters, named, 64px thumbnails |
| Pages | `strip` | every page, numbered, master letter badged in the corner |
| New Page | `btn` | |
| New Master Page | `btn` | |
| Duplicate | `btn` | |
| Delete | `btn` | |
| Move Up | `btn` | |
| Move Down | `btn` | |
| Page Manager | `btn` | bulk insert and delete |
| Assign Master | `drop` | the masters, None |
| Publication Setup | `btn` | opens §14.2 |
| Thumbnail Size | `drop` | Small, Medium, Large |

Drag reorders pages. Ctrl-drag a master thumbnail onto a page assigns it
(x9. 30). Shift-click selects a range of pages so Assign Master applies to all
of them in one operation — X9's bulk master assignment.

#### Layers — group 1, 300px

Per page, not per publication (x5. 55).

| Control | Type | Values |
| --- | --- | --- |
| Layers | `tree` | one row per layer, 3 toggle columns: visible, locked, printable |
| New Layer | `btn` | |
| Duplicate Layer | `btn` | |
| Delete Layer | `btn` | |
| Merge Down | `btn` | |
| Flatten Layers | `btn` | the selected layers into the top one of them; 2+ selected |
| Flatten All | `btn` | every layer of the page into one |
| Move Up | `btn` | |
| Move Down | `btn` | |
| Move Objects to Layer | `drop` | the page's layers |
| Edit All Layers | `tgl` | whether a selection may cross layers |
| Layer Properties | `btn` | name, colour, opacity |

Ctrl-click and Shift-click select several layers. Flatten Layers and Flatten
All are on the tree's right-click menu too. Every object is kept, in the order
it painted in; a layer's opacity and lock become its objects' own. A hidden,
locked or unprinted layer in the merge, or a layer between the merged ones, is
explained before anything changes, with Cancel (JAN-1108).

#### Preflight — group 1, 300px

The panel that opens automatically when a publish finds problems (x9. 112).

| Control | Type | Values |
| --- | --- | --- |
| Issues | `tree` | grouped by severity, then by kind; each row names the page |
| Severity Filter | `seg` ×3 | Errors, Warnings, All |
| Check Now | `btn` | |
| Go to Object | `btn` | selects the object and scrolls it into view |
| Fix | `btn` | enabled for the kinds with one obvious fix |
| Help on This Issue | `btn` | |
| Checks | `btn` | which checks run, per publication |

Every row is clickable through to the object it is about. A list of sentences
is a report; a preflight check is a way of fixing things
(`docs/CARRY-OVER.md` §2).

#### Character — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Font | `fontbox` | installed fonts, hover previews in situ |
| Size | `combo` | 6 … 1638 pt |
| Style | `radio` ×4 | Bold, Italic, Underline, Strikethrough — `text-bold`, `text-italic`, `text-underline`, `text-strikethrough` |
| Text Colour | `swatch` | |
| Highlight | `swatch` | |
| Case | `drop` | Sentence, lower, UPPER, Title, tOGGLE, Small Caps |
| Position | `radio` ×3 | Normal, Superscript, Subscript — `text-normal`, `text-superscript`, `text-subscript` |
| Tracking | `spin` | −200 … 200 ‰ |
| Kerning | `spin` | −200 … 200 ‰, GPOS pairs when available |
| Baseline Shift | `spin` | −200 … 200 pt |
| Horizontal Scale | `spin` | 10 … 500% |
| Vertical Scale | `spin` | 10 … 500% |
| Language | `drop` | the installed Hunspell dictionaries |
| OpenType Features | `tree` | the features this font offers, each previewed |
| Underline Style | `drop` | None, Single, Double, Thick, Dotted, Dashed, Wavy |
| No Break | `check` |  |

#### Paragraph — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Alignment | `radio` ×4 | Left, Centre, Right, Justify — `text-left`, `text-centre`, `text-right`, `text-justify` |
| Justification | `drop` | Last Line Left, Centre, Right, Justified |
| Left Indent | `spin` | |
| Right Indent | `spin` | |
| First Line Indent | `spin` | negative hangs the first line |
| Space Before | `spin` | |
| Space After | `spin` | |
| Line Spacing Mode | `drop` | Single, 1.5, Double, Multiple, Exact, At Least |
| Line Spacing | `spin` | |
| Lock to Baseline | `check` |  |
| Baseline Grid | `btn` | opens §14.18 |
| Keep With Next | `check` |  |
| Keep Lines Together | `check` |  |
| Widow and Orphan Control | `check` |  |
| Page Break Before | `check` |  |
| Hyphenate | `check` |  |
| Hyphenation Zone | `spin` | |
| Max Consecutive Hyphens | `spin` | 0 … 9, 0 means unlimited |
| Suppress Space Between Same Style | `check` | X9's spacing options (x9. 10) |
| Keep Space Before at Frame Start | `check` | set keeps it; clear drops it, which is PagePlus's own behaviour |
| Combine Space After and Before | `check` |  |
| Tabs | `btn` | opens the tab-stop editor |

The last three are one of X9's smaller headline changes and they are easy to
miss. They are listed separately rather than as one "spacing options" button
because each is independently settable and each belongs in a text style. The
middle one reads the way it does because X9's own wording for it is "remove
suppression of 'Space before' at start of text frame/column" (x9. 10): the
suppression is PagePlus's default, so the box is the one that keeps the space,
not the one that drops it.

#### Text Styles — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Current Format | `label` | e.g. "Strong over Body" (x9. 63) |
| Styles | `tree` | paragraph styles and character styles, grouped, each row rendered in its own formatting |
| Filter | `drop` | All, Paragraph, Character, In Use |
| Apply | `btn` | |
| Apply To | `drop` | Both, Paragraph, Character |
| New Style | `btn` | |
| Update from Selection | `btn` | |
| Modify Style | `btn` | |
| Delete Style | `btn` | |
| Clear Formatting | `btn` | reverts to Normal |
| Reapply Style | `btn` | reverts to the named style, not to Normal (x5. 138) |
| Text Style Palette | `btn` | opens §14.19 |

Clear Formatting and Reapply Style are two buttons, not one, because they do
different things and the guide spends a paragraph on the distinction.

#### Fonts — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Filter | `text` | filters by name |
| Category | `seg` ×4 | Installed, Recent, Favourites, Used in Publication |
| Fonts | `tree` | each row rendered in its own face, with an OpenType or TrueType mark |
| Preview Text | `text` | what the rows render; defaults to the selection |
| Preview Size | `drop` | 12, 18, 24, 36 pt |
| Add to Favourites | `check` |  |
| Apply | `btn` | |
| Swap All Instances | `btn` | replaces one face with another throughout |
| Substitutions | `btn` | the fonts this publication names that are not installed |

Hovering a row previews that face **on the selected text on the page**, not in
the panel. That is X9's behaviour and it is the reason the panel is worth
having (x9. 60).

#### Transform — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Position and Size | `compound` | a 2×2 of X, Y, Width, Height with a lock-aspect toggle between the size pair |
| Reference Point | `anchor` | which of the nine points X and Y describe |
| Rotation | `spin` | −360 … 360 |
| Shear X | `spin` | −89 … 89 |
| Shear Y | `spin` | −89 … 89 |
| Scale X | `spin` | 10 … 1000% |
| Scale Y | `spin` | 10 … 1000% |
| Relative To | `drop` | Page, Spread, Margins, Frame, Previous Position |
| Guide Position | `spin` | the selected guide's position — X9 added this (x9. 10) |
| Apply | `btn` | |
| Reset | `btn` | |

#### Align — group 2, 440px

| Control | Type | Values |
| --- | --- | --- |
| Horizontal | `radio` ×3 | Left Edges, Centres, Right Edges — `align-left`, `align-hcentre`, `align-right` |
| Vertical | `radio` ×3 | Top Edges, Middles, Bottom Edges — `align-top`, `align-vcentre`, `align-bottom` |
| Distribute Horizontally | `radio` ×3 | Left, Centre, Right — `align-dist-left`, `align-dist-centre`, `align-dist-right` |
| Distribute Vertically | `radio` ×3 | Top, Middle, Bottom — `align-dist-top`, `align-dist-middle`, `align-dist-bottom` |
| Space Evenly Across | `btn` | |
| Space Evenly Down | `btn` | |
| Spacing | `spin` | an explicit gap instead of an even division |
| Relative To | `drop` | Selection, Page, Spread, Margins, First Object, Last Object |
| Include Page | `tgl` | |
| Apply | `btn` | |

#### Colour — group 3

A `compound`: the line/fill swatch pair sits above a model-dependent body, and
the body's controls change with the model.

| Control | Type | Values |
| --- | --- | --- |
| Target | `compound` | Fill, Line and Text, each labelled, click to target, X to swap. Shared with Swatches. Selecting only text objects arms Text; selecting anything else moves Text back to Fill (JAN-1027) |
| Model | `drop` | RGB, CMYK, HSL, Greyscale, Registration |
| Channels | `compound` | 3, 4, 3 or 1 `spin` plus slider, per model; each slider paints its own gradient |
| Hex | `text` | RGB and HSL only |
| Tint | `slide` | −100 … 100% |
| Spot Colour | `check` |  |
| Out of Gamut | `label` | shown with `--mark-out-of-gamut` when outside the output profile |
| Add to Palette | `btn` | |
| None | `btn` | |
| Pick from Screen | `btn` | the eyedropper: one colour sampled off the screen, applied to the armed target. Always picks from the page; other windows where the session allows, and says so in plain words where it does not — `ScreenColour.h` |
| Spectrum | `spectrum` | the rainbow block: hue across, white at the top, black at the foot. Dragging moves the panel's readout; releasing applies the colour, so a drag is one undo entry |
| Picked Colours | `grid` | 20px cells, the last 20 colours used |

#### Swatches — group 3

| Control | Type | Values |
| --- | --- | --- |
| Target | `seg` ×3 | Fill, Line, Text — the Colour panel's target, shared with it (JAN-1027) |
| Palette | `drop` | Publication Palette, Standard RGB, Standard CMYK, the installed spot libraries, the current scheme, then one entry per brand kit (JAN-1086) — a new publication with no palette of its own opens on the first kit |
| Swatches | `grid` | 28px cells; spot colours marked, global colours marked |
| Category | `seg` ×4 | Solid, Gradient, Bitmap, Scheme |
| Apply to Fill | `btn` | |
| Apply to Line | `btn` | |
| New Swatch | `btn` | |
| Edit Swatch | `btn` | |
| Delete Swatch | `btn` | |
| Replace Colour | `btn` | across the whole publication (x9. 99) |
| Add Used Colours | `btn` | collects every colour in the publication into the palette |

#### Line — group 3

| Control | Type | Values |
| --- | --- | --- |
| Width | `combo` | pt, accepts `Hairline` |
| Style | `drop` | None, Single, Calligraphic, 5 dashed, 3 double (x5. 199) |
| Dash Pattern | `gallery` | the five dash patterns |
| Cap | `radio` ×3 | Butt, Round, Square — `mode-cap-butt`, `mode-cap-round`, `mode-cap-square` |
| Join | `radio` ×3 | Mitre, Round, Bevel — `mode-join-mitre`, `mode-join-round`, `mode-join-bevel` |
| Mitre Limit | `spin` | 1 … 20 |
| Alignment | `radio` ×3 | Inside, Centre, Outside — `mode-stroke-inside`, `mode-stroke-centre`, `mode-stroke-outside` |
| Start End | `gallery` | arrowheads, diamonds, quills |
| End End | `gallery` | the same set |
| End Scale | `spin` | 10 … 400% |
| Calligraphic Angle | `spin` | 0 … 180, Calligraphic style only |
| Border | `gallery` | the photo-based borders, None |
| Border Width | `spin` | |

#### Transparency — group 3

| Control | Type | Values |
| --- | --- | --- |
| Type | `seg` ×4 | None, Solid, Gradient, Bitmap |
| Gradient | `gallery` | Linear, Radial, Conical, Ellipse, Square, Three Colour, Four Colour, Plasma |
| Bitmap | `grid` | 44px cells, the installed transparency bitmaps |
| Opacity | `slide` | 0 … 100% |
| Stops | `curve` | the gradient's opacity ramp, draggable stops |
| Blend Mode | `drop` | Normal, Multiply, Screen, Overlay, Darken, Lighten, Difference, Hue, Saturation, Colour, Luminosity |
| Apply | `btn` | |
| Remove | `btn` | |

#### Styles — group 3

Object styles: effects, glows, shadows, textures, materials (x5. 214).

| Control | Type | Values |
| --- | --- | --- |
| Category | `drop` | the installed style categories, My Styles |
| Styles | `grid` | 44px cells, each drawn on a sample shape |
| Filter | `text` | |
| Apply | `btn` | |
| Save Current as Style | `btn` | |
| Update Style | `btn` | |
| Delete Style | `btn` | |
| Clear Style | `btn` | leaves the object's own appearance |

#### Schemes — group 3

| Control | Type | Values |
| --- | --- | --- |
| Schemes | `grid` | 44px cells, five colour chips each |
| Current Scheme | `label` | |
| Scheme Colours | `compound` | five labelled `swatch`es, Scheme Colour 1 to 5 |
| Apply | `btn` | one click (x9. 99) |
| New Scheme | `btn` | |
| Edit Scheme | `btn` | |
| Delete Scheme | `btn` | |
| Apply to From-Scratch Publication | `btn` | assigns scheme slots to a publication that was not built from a template |

#### Chart Data — bottom dock

| Control | Type | Values |
| --- | --- | --- |
| Data | `sheet` | editable cells, row and column headers, formula entry |
| Source | `drop` | Sample Data, From Table, From File… |
| Insert Row | `btn` | |
| Insert Column | `btn` | |
| Delete Row | `btn` | |
| Delete Column | `btn` | |
| Series In | `seg` ×2 | Rows, Columns |
| Chart | `drop` | which chart in the publication these data drive |

#### Charts — bottom dock

Three buttons that swap the panel body, exactly as the guide describes
(x9. 73).

| Control | Type | Values |
| --- | --- | --- |
| Section | `seg` ×3 | Chart, Axes, Series |
| Chart Body | `compound` | type, style, title, legend position, data labels, gridlines |
| Axes Body | `compound` | per axis: title, min, max, interval, scale, format, tick marks |
| Series Body | `compound` | per series: name, colour, type, axis, plot order |

#### Images — bottom dock

| Control | Type | Values |
| --- | --- | --- |
| Pictures | `grid` | 72px cells, every picture in the publication |
| Filter | `text` | |
| Show | `seg` ×3 | All, Linked, Embedded |
| Go to Picture | `btn` | |
| Relink | `btn` | |
| Embed | `btn` | |
| Extract | `btn` | |
| Report | `btn` | the embedded/linked report (parity §G) |

#### Story — bottom dock

The WritePlus row. The **same galley** §14.5's window holds, following whatever
story the caret is in — a caret in a frame says which story, a selected text
frame only says which frame, so the caret wins the same way §8 has it. 148px is
three or four lines of body text: a row to write a sentence in and glance at,
with Open in Story Editor as the way to the window where a chapter is written.

| Control | Type | Values |
| --- | --- | --- |
| Story | `compound` | the story as one flowing column, with the caret, the selection and typing in it; laid out by the same `Text::layout()` the page uses, so the two cannot disagree about where a word breaks |
| Open in Story Editor | `btn` | §14.5, on the same story and the same caret |
| Zoom | `drop` | 75%, 100%, 125%, **150%** (default), 200% — 150% because a story editor is for reading prose rather than judging the setting, and because story text drawn near 100% loses the spaces between long words (JAN-703) |

#### Templates — group 4, 320px

Every template, so a new publication can be started from one with the
Startup Assistant closed or switched off (JAN-1018, Jan: *"add 'templates' to
the right tab so the user can still access them without using the welcome
popup"*). It is the Assistant's Templates route in a panel: the same list,
the same Theme choice, the same Start.

It is group 4's and not group 1's, and that is measured rather than chosen:
on Jan's 3440 × 1440 screen, with 46px reserved by the bar, a fourth tab in
group 1 left **all three** right-hand groups shorter than their tabs (by 1,
22 and 1px at a 1394px window), so every right-hand strip would have scrolled.
The left column has the height to spare, and Templates is a browser like
Assets and Gallery beside it.

| Control | Type | Values |
| --- | --- | --- |
| Templates | `tree` | one list, a pulldown per kind of publication — the design templates and the PagePlus templates side by side, then Theme Layouts; the user's saved templates first |
| Preview | `label` | the selected template, drawn in the chosen Theme |
| Theme | `drop` | As designed, the company Theme Colours when set (and then selected), the preset themes |
| Theme Colours | `btn` | opens File ▸ Theme Colours… |
| Start from This Template | `btn` | a new, unsaved publication from it |

The list is not split by where a template came from. A PagePlus template and
one of ours of the same kind are in the same pulldown, and every pulldown says
how many it holds.

#### Assets — group 4, 420px

The Asset Browser (x9. 36).

| Control | Type | Values |
| --- | --- | --- |
| Category | `tree` | Pictures · Graphics · Backgrounds · Picture Frames · Styles · Pages · My Designs · Brand Kit · Online |
| Assets | `grid` | 72px cells |
| Search | `text` | across packs and names; on Online, sent to the source when Enter is pressed and never per keystroke, because Openverse allows ten anonymous searches a day (JAN-1097) |
| Source | `drop` | Online only: Photos — Openverse · Icons — Iconify |
| Commercial Use Only | `check` | Online only, on by default: leaves out NC and ND works, and icon sets whose licence is NC |
| Pack | `drop` | the installed asset packs |
| Browse | `btn` | adds a pack or folder to the browser |
| Add to My Designs | `btn` | global reuse |
| Add to This Publication | `btn` | current publication only |
| AI Image… | `btn` | describe a picture and have one made — CARRY-OVER §1, the Python app's own Assets-panel button; the same command as Insert ▸ Picture ▸ Create with AI… |
| Insert | `btn` | drag onto the page also works |
| Cell Size | `drop` | Small, Medium, Large |

#### Gallery — group 4, 420px

| Control | Type | Values |
| --- | --- | --- |
| Category | `tree` | Logos · Banners · Flashes · Picture Frames · My Designs |
| Designs | `grid` | 72px cells |
| Search | `text` | |
| Insert | `btn` | |
| Add Your Own | `btn` | |
| Delete | `btn` | |

#### How To — group 4, 320px

| Control | Type | Values |
| --- | --- | --- |
| Topics | `tree` | task-oriented, grouped by what you are trying to do |
| Search | `text` | |
| Topic | `label` | the steps, rendered as a numbered list |
| Do It | `btn` | runs the command the topic is about, where there is one |
| Open User Guide | `btn` | |

### 11.4 Panel control icons

A panel's tab icon is `panel-` plus the slug of its name — 22 of them. A panel
`btn` or `tgl` takes `act-` plus the slug of its label, so the label and the
icon id cannot drift apart. A panel `radio` takes one icon per value, named in
its Values cell.

`check` and `seg` controls have no icon by definition.

Where a panel control does the same thing as something already in the set, the
alias below wins over the derived name. The create/delete/duplicate/reorder
family is deliberately generic: a 20px button inside a panel called "Layers"
does not need a layer drawn on its New button, and five hand-drawn New icons
that differ only by their noun are five chances to draw the same icon twice.

| Panel | Control | Icon |
| --- | --- | --- |
| Pages | New Page | `act-new` |
| Pages | New Master Page | `act-new-master` |
| Pages | Duplicate | `act-duplicate` |
| Pages | Delete | `act-delete` |
| Pages | Move Up | `act-move-up` |
| Pages | Move Down | `act-move-down` |
| Pages | Publication Setup | `std-publication-setup` |
| Layers | New Layer | `act-new` |
| Layers | Duplicate Layer | `act-duplicate` |
| Layers | Delete Layer | `act-delete` |
| Layers | Move Up | `act-move-up` |
| Layers | Move Down | `act-move-down` |
| Layers | Layer Properties | `act-properties` |
| Preflight | Help on This Issue | `act-help` |
| Paragraph | Baseline Grid | `page-baseline-grid` |
| Text Styles | New Style | `act-new` |
| Text Styles | Modify Style | `act-edit` |
| Text Styles | Delete Style | `act-delete` |
| Text Styles | Clear Formatting | `text-clear-formatting` |
| Text Styles | Reapply Style | `text-reapply-style` |
| Fonts | Swap All Instances | `act-swap-all` |
| Align | Space Evenly Across | `align-space-h` |
| Align | Space Evenly Down | `align-space-v` |
| Swatches | New Swatch | `act-new` |
| Swatches | Edit Swatch | `act-edit` |
| Swatches | Delete Swatch | `act-delete` |
| Styles | Save Current as Style | `act-save-style` |
| Styles | Delete Style | `act-delete` |
| Schemes | New Scheme | `act-new` |
| Schemes | Edit Scheme | `act-edit` |
| Schemes | Delete Scheme | `act-delete` |
| Schemes | Apply to From-Scratch Publication | `act-apply-scheme` |
| Chart Data | Insert Row | `tbl-row-below` |
| Chart Data | Insert Column | `tbl-col-right` |
| Chart Data | Delete Row | `tbl-delete-rows` |
| Chart Data | Delete Column | `tbl-delete-columns` |
| Images | Go to Picture | `act-go-to-object` |
| Images | Relink | `pic-relink` |
| Assets | Add to This Publication | `act-add-to-publication` |
| Assets | AI Image… | `tool-picture` |
| How To | Open User Guide | `act-open-user-guide` |

---

## 12. Docking rules

### 12.1 States

A panel is in exactly one of four states, and the state is saved per workspace
layout:

| State | Behaviour |
| --- | --- |
| **Tabbed** | in a Studio group or the bottom dock, sharing a tab strip |
| **Docked solo** | its own group in the Studio, its own full-width strip |
| **Floating** | a frameless panel laid **over the canvas area**, `--shadow-float`, resizable from any edge to its own minimum of 180×140 |
| **Rail** | collapsed to a 26px rail button; clicking opens it. **Cancelled by JAN-509** — the only three panels that were ever in this state are §11.1's group 4 now, so nothing is in it and no panel can enter it |

**Floating is a child widget, not a top-level window** — amended, and this is
the amendment (JAN-333, after JAN-269 on GRAPHICartist). It used to read "a
top-level window, always above the main window", which cannot be built on
Wayland: a client is not allowed to position its own toplevels. Qt accepts
`move()` and `setGeometry()` on one, applies the size, silently drops the
position and reports success — so every frame of a title-bar drag worked and
nothing on screen moved. Worse, a new toplevel with no compositor float rule is
*tiled*: on Jan's Hyprland, tearing a panel off shoved the publication window
aside, parked the panel beside it, and left a title bar that could not be
dragged a pixel. `QDockWidget::DockWidgetFloatable` is therefore off across the
whole window, and §12.1's float is a frameless child of the canvas area
instead — where `move()` is Qt's own arithmetic and owes the compositor nothing.
`app/src/ui/StudioDock.h` is the implementation and carries the measurement.

The Rail state above was built the same way for the same reason, and JAN-509
has since emptied it: Assets, Gallery and How To are tabs of §11.1's group 4
down the left edge, so the float is the only one of the four states that is a
frameless child of the canvas area. §16.7 carries that decision and what it
gave up.

### 12.2 Moving a group — and the tear-off, which is cancelled

**A Studio group's title bar is not a drag handle. There is no tear-off.** This
is Jan's own decision, taken on JAN-443 at 09:11 UTC on 12 December 2026 while
closing JAN-361, and it replaces the clause this section used to hold:

> I am fed up with this. Forget it and stop the 'tear off' feature... just leave
> it at the 'float' icon and implenent the \< icon to move the block to the left
> tab

So the Studio's docks carry `QDockWidget::NoDockWidgetFeatures` (JAN-504).
`DockWidgetMovable` **is** the tear-off: Qt gates the title-bar drag, the ghost
outline and double-click-to-float on that one flag, and dropping it takes all
three. A press on a group's title bar now does nothing at all.

What is left is two buttons, on the group's own title bar (§12.3's bar):

- **`<` / `>` — the side.** It moves the whole block, the group and every tab in
  it, between the two Studio columns. On the right it reads `<` and sends the
  block to the left column; on the left it reads `>` and sends it back. The
  glyph reads the side it would take you to, the way the chevron reads the state
  it would take you to. Both columns were already allowed areas, so this needed
  a button and an `addDockWidget()` and no new docking support.
- **Float.** Unchanged — §12.1's frameless child of the canvas area.

The side is part of §12.5's saved layout, carried by the docks' own names
(`studio:<group>`), and `tst_window`'s
`theTearOffIsGoneAndAButtonMovesABlockToTheOtherColumn` checks the round trip
rather than assuming it.

A block that changes column **joins** that column; it does not tab itself onto
whatever is already there. §11.1 stacks the Studio's groups down a column and
Jan calls that column "the right tab" (JAN-361: *"the black gaps between the
sections on the right tab"*), so "the left tab" above is the left **column** —
and a block that tabbed itself on landing would mean `<` then `>` left his three
sections as two plus a tab of one of them. The same button pressed twice has to
put the window back.

**Floated-panel placement on Wayland is closed, not outstanding.** If a panel
floated with the Float button appears centre-screen and cannot be dragged, that
is the accepted behaviour; §12.1 carries the measurement of why a client cannot
do better, and the `<` button above is the supported way to move a block.

Dragging a *tab* within a group's strip is untouched: that is `QTabBar`'s own
reorder and it never involved a dock feature.

### 12.3 Collapse

- Double-click a group's tab strip to collapse the group to its strip alone.
- The Studio's own chevron, at the top of the dock, collapses the whole dock to
  the 26px rail, which carries one button per panel in dock order.
- The bottom dock collapses to a 12px grip; its grip shows the current tab's
  name so a collapsed dock is not anonymous.
- A collapsed Studio still responds to View ▸ Studio ▸ *panel*: the dock
  expands and brings that panel forward.

**Each group also carries its own chevron, on its own title bar** — `^` while
the section is open, `v` while it is shrunk, the same button in the same place
(JAN-333, after JAN-270). Three things are being fixed by that one sentence.
Double-clicking the tab strip was the only gesture the clause above offered and
nothing on screen advertises it. The chevron cannot go in the panel *header*,
because the header is what a collapse hides, and a toggle that disappears at
the moment it would read "expand" is a one-way button. And the icon has to
*flip* rather than stay put, because a chevron that means "shrink" and a
chevron that means "open again" are two states of one control.

The title bar that carries it is ours and not `QDockWidget`'s stock one, which
is also where §12.1's **Float** button, §12.2's **`<` / `>`** and the group's
**Close** button now live. The Studio's docks hold no stock dock features at
all: `DockWidgetFloatable` and `DockWidgetClosable` because their buttons are on
the bar this replaces and the first of them is the JAN-269 fault, and
`DockWidgetMovable` because it is the tear-off Jan cancelled (§12.2).

### 12.4 Resize

- Group seams drag vertically; the last group absorbs the remainder.
- The dock's left edge drags horizontally within 220–480.
- Below 220 the dock snaps to the rail rather than continuing to shrink, and
  past 480 it stops, because the canvas min width (§2.3) wins.
- A panel has its own minimum height; a group cannot be dragged below the
  tallest minimum among its tabs.

### 12.5 Saved layouts

A workspace layout records: group composition and order, **which column each
group is in** (§12.2's side), each group's height, the dock width, which tab is
current in each group, panel states, floating panel geometry, toolbar
visibility, the Tools rail's flyout defaults, and the hint and status bar
visibility. It does **not** record zoom, page, measurement
unit or publication scale — those belong to the publication (x5. 25).

Three layouts ship: **Default**, **Typography** (group 2 expanded, Character
and Paragraph solo, Pages collapsed to rail) and **Layout** (Pages solo and
tall, Transform and Align in group 2, text panels on the rail). View ▸
Workspace ▸ Save Layout adds the user's own.

### 12.6 A group has a visible edge

Each Studio group is drawn inside a `--region-seam` band of `--border-hard` —
4px of flat joinery, black on a dark scheme and a mid tone of the scheme's own
on a light one — and the seam the dock layout drags between two of them is the
same band, going `--accent` under the pointer to say it is grabbable.

**This is a deliberate exception to the flat look's "no border anywhere in the
ladder"** (`app/src/app/Flat.h`, JAN-204's flat spec). It is recorded here
rather than argued again each time it comes up: Jan has asked four times for an
edge he could see round a panel, and tone alone was not telling two stacked
panels apart on his scheme.

The first three answers tried to honour the ladder, drawing the edge as a 1px
`--border-subtle` hairline (JAN-270). **That is what JAN-461 rejected**, with
the screenshot marked up: a tone step is two or three L*, and a 1px line of it
across a 272px panel, against a near-black desk, is not an edge. The exception
is now an exception to the ladder as well as to the rule — `--border-hard` sits
off the end of it rather than on a rung — and it is bounded by being
*structural*: a seam separates two **regions** of the window, and only the
Studio groups, the menu bar's underside, the canvas surround and the things that
float over them have one.

**The icon bars do not, since JAN-503**: *"remove the lines around the icon
bars... these are not part of a flat ui"*. A `QToolBar` used to cut a `--seam`
under itself and the Tools rail a `--region-seam` down its right-hand edge, and
on Jan's scheme those are near-black rules laid across grey bars — a drawn line
where the rule above says a tone step belongs. What separates a bar from the
menu above it is now `--surface-toolbar` against `--surface-chrome` alone, which
`theIconBarsAreTheirOwnSurface` holds at or above `Flat::ToneMinDL`; what
separates the bottom bar and the rail from the work is JAN-361's `--region-cap`,
the band of `#canvasArea`'s own `--border-hard` that Jan asked for by name. The
rail's border was a second 4px statement of that same edge.

No control has a border; `--border`, `--border-subtle` and
`--border-strong` are unchanged and still inside the ladder the flat guard
measures (`app/tests/tst_theme.cpp`, `chromeHasNoGradient`), and since JAN-461's
second pass nothing in `app.qss` draws them as a line at rest —
`noControlIsOutlinedAtRest` is what holds that.

**Off the ladder is not the same as black**, and the second pass is where that
was settled. The band was a literal `#000000` in both themes for one release,
which is right on Jan's near-black scheme and is the old-fashioned look on a
light one: black joinery on near-white chrome is an *outlined* window, which is
the thing this whole specification is a rejection of. So the band is `SeamMinDL`
below the chrome, away from the paper — on a dark scheme there is no headroom
that way and it stays `#000000`, unchanged; on a light one it lands on a mid
tone carrying the scheme's own hue. `Flat::seamColour` is the run-time half and
`--border-hard`'s two values in the borders table of `docs/DESIGN-TOKENS.md`
are the static one.

What makes the band legible rather than a hole is the desk: on a dark scheme the
pasteboard is lifted to a dark grey and is no longer the scheme's near-black,
enforced at run time by `Flat::SeamMinDL`. On a light one the desk is already
pinned near the paper by the page edge, so it is the band that moves instead.
Only one of the two can be paid on any one scheme; `Flat::SeamReadDL` is what
has to hold on both, and `theDeskIsMeasuredAgainstThePage` measures it.

Qt reserves no layout space for a stylesheet border on a `QDockWidget`, so the
band is drawn on a wrapper inside it (`#dockGroup`) which carries the matching
margin. The same spelling is used for a float.

---

## 13. Canvas area

### 13.1 Rulers

- 20px, `--surface-sunken`, numerals in `--type-xs` / `--text-faint`.
- Units follow the publication's measurement unit (§9.1 control 5). Divisions
  are decimal for mm, cm and px; binary for in; 12ths for pc and pt.
- The origin is movable: drag from the ruler intersection to set a new zero
  point (x5. 48); double-click the intersection to reset it to the page's top
  left corner.
- A single click on the intersection switches the canvas cursor between the
  mouse pointer and the crosshair — the same preference as Options ▸ Layout's
  *Crosshair cursor*, so it is remembered. The intersection shows a small mouse
  (`view-cursor-mouse`) or a small crosshair (`view-cursor-crosshair`) for the
  one in use (JAN-992).
- Dragging from a ruler creates a ruler guide. Dragging a guide back onto a
  ruler deletes it.
- The pointer position is tracked by a 1px `--accent` marker in both rulers,
  and the selection's extent by a `--accent-wash` band.
- Ruler units are what §1.2's length fields mean, so changing the unit
  re-labels every field on the context toolbar without changing any value.

### 13.2 Page and pasteboard

- The page is `--page` with `--shadow-page`. Facing pages share a 1px
  `--spread-gutter` seam; the non-current page of a spread is `--page-inactive`.
- Pasteboard is `--pasteboard`, extending `max(24 mm, 10% of the page
  dimension)` beyond the page on each side (tokens §5.3).
- Objects may sit on the pasteboard. They belong to the spread, they are saved,
  and they do not print — the preflight check reports them separately from
  objects that merely overlap the page edge.
- Bleed, when the publication has one, draws as a `--guide-bleed` dashed
  rectangle outside the page edge, and the area between is painted at page
  brightness so artwork extending into it is visible.

### 13.3 Grid, guides, snapping

| Furniture | Colour token | Default | Notes |
| --- | --- | --- | --- |
| Dot grid | `--grid-dot` | off | every fifth division `--grid-major` |
| Baseline grid | `--baseline` | off | spacing and start offset per publication |
| Margin guides | `--guide-margin` | on | |
| Row and column guides | `--guide-rowcol` | on | |
| Bleed guides | `--guide-bleed` | on when a bleed is set | |
| Ruler guides | `--guide` | on | independently toggleable from the other four (x9. 10) |
| Sticky guides | `--guide-sticky` | off per guide | snapped objects follow the guide when it moves |
| Dynamic guides | `--guide-dynamic` | on | shown only while dragging |

Snapping is one master toggle (`Ctrl+;`) over five independent targets: grid,
guides, margins, objects and dynamic guides. Tolerance is a preference in
pixels, default 6, and is measured in screen pixels rather than document units
so it does not change with zoom.

**Clean Design** (§4 control 19, View ▸ Clean Design) is one switch over the
four guide rows above — margin, row and column, bleed, ruler. Switching it on
remembers which of the four were on and turns all four off; switching it off
puts exactly those back, so a publication with no bleed does not acquire bleed
guides by having been tidied. The four stay individually toggleable while it is
on, and turning one of them on by hand switches Clean Design off rather than
leaving a lit button over a page that is showing guides again. It owns no
colour token of its own because it draws nothing: it is the other four, all at
once.

### 13.4 On-canvas furniture

| Thing | Appearance |
| --- | --- |
| Selection | 1px `--selection` box, eight 7px `--handle-fill` / `--handle-stroke` handles |
| Group selection | 1px `--selection-group` box; members outline faintly on hover |
| Locked selection | handles drawn in `--locked-handle` and inert, and a padlock badge by the top-right handle |
| Position-locked selection | handles drawn in `--position-locked-handle`; they do not move, resize or rotate it, and a pin badge sits by the top-right handle (JAN-1085) |
| Rotation handle | a circular handle 16px above the top-middle handle |
| Centre of rotation | a 9px crosshair, draggable |
| Smart Shape handles | diamond handles in `--handle-shape`, one per parameter |
| Text frame | 1px `--frame-edge` dashed; columns `--frame-column`; inset `--frame-inset` |
| Text flow | a `--flow-link` arc between linked frames, with a direction arrow at the midpoint |
| Overflow | a 14px `--flow-overflow` badge at the frame's bottom right, showing the overflowing line count |
| Anchor | a `--anchor-mark` anchor glyph in the text, and a line to the anchored object |
| Wrap outline | `--wrap-outline` curve with square nodes when editable |
| Crop outline | `--crop-outline` curve with square nodes when editable |
| Master objects | washed with `--master-tint` and not selectable from the page |
| Live feedback | the value readout beside the pointer during resize, rotate, shape modify and table row/column insertion (x9. 10) — 11px `--type-num` on `--surface-raised`, 4px padding, 6px offset from the pointer |
| Gradient fill path | a `--fill-path` line with a square start node and a round end node |
| Guide selection | a selected guide thickens to 2px and turns `--guide-selected` |

### 13.5 Status bar

24px. Eleven segments, left to right, each separated by a 1px
`--border-subtle`:

| # | Segment | Width | Contents |
| --- | --- | --- | --- |
| 1 | Active tool | 96 | the tool's name |
| 2 | Pointer position | 140 | `⌖ 142.0, 88.5 mm` in `--type-num`, ruler units |
| 3 | Selection size | 140 | `⤢ 64.0 × 40.0 mm`, or the object count when several |
| 4 | Current layer | 96 | click to open the Layers panel |
| 5 | Current master | 96 | the master assigned to this page; click to edit it |
| 6 | Page navigation | 160 | `◀◀ ◀ 3/12 ▶ ▶▶` plus a `+` that adds a page; the number is an editable `spin` |
| 7 | View mode | 72 | Page / Spread / Booklet, as a `radio` run |
| 8 | Snapping | 78 | three `tgl`: snap, dynamic guides, lock guides |
| 9 | Units | 56 | the measurement unit as a `drop` |
| 10 | Zoom | 148 | `⊖ ──●── ⊕` slider, a `combo` showing the percentage, and Fit Page |
| 11 | Preflight | 28 | a dot in `--ok`, `--warn` or `--danger`; click opens the Preflight panel |

Segments 2, 3 and 5 collapse before segments 1, 6, 10 and 11, and the four
that never collapse are the ones you navigate with.

### 13.6 Hint bar

22px, one line, `--type-sm` in `--text-muted`, 8px left padding.

It rides in a **toolbar** in the bottom toolbar area, and not in the bottom
dock area where it started. `QDockAreaLayout` reserves a separator above every
non-empty dock area from one metric for the whole window —
`PM_DockWidgetSeparatorExtent`, which `ModernStyle` answers with
`--region-studio-gap` — so the 0.5 cm `docs/DESIGN-TOKENS.md` spends between two
Studio groups was also being spent at the base of the window, as an empty 15px
band nothing was drawn in. That band is what JAN-535, PR #58 and JAN-596 were each asked to
remove, and it is why the row is not a dock (JAN-596). A toolbar area carries
no separator, so the row costs `--region-hint` and nothing more, and it spans
the full width rather than starting at the Tools rail's right edge.

The hint derives from, in order:

1. the control under the pointer, if any — its `hint` from
   `assets/icons/index.json`;
2. the modifier-key variant of that hint while a modifier is held, so
   hovering a resize handle with `Shift` down says what `Shift` will do;
3. the drag in progress, if any — "Drag to set the gradient's start point";
4. the active tool's idle hint;
5. the selection's description, if a tool has none — "Text frame, 2 columns,
   linked to 2 more frames";
6. the publication's state when nothing else applies — "Page 3 of 12, Master A".

Per-tool idle hints:

| Tool | Hint |
| --- | --- |
| Pointer | Click to select. Drag a handle to resize; Shift+drag a picture's handle to crop it. Drag the knob above it to turn it; Ctrl-drag the centre block to move the pivot. |
| Lasso | Drag a loop over a picture to select part of it, or round objects to select them. |
| Polygonal Lasso | Click corner to corner over a picture to select a straight-sided part of it. |
| Rectangle Select | Drag a box over a picture to select part of it, or across objects to select them. |
| Ellipse Select | Drag an ellipse over a picture to select part of it, or across objects to select them. |
| Magic Wand | Click a colour in a picture to select it. Shift adds, Alt takes away. |
| Rotate | Drag to rotate. Drag the centre crosshair to move the pivot. |
| Pan | Drag to scroll the page. |
| Zoom | Click to zoom in, Shift-click out, or drag a region. |
| Guide | Click a guide to select it. Drag from a ruler to make a new one. |
| Artistic Text | Drag a box and the capitals fill its height, or click to type. Artistic text scales as artwork. |
| Frame Text | Drag to draw a text frame, then type. Text wraps and flows. |
| Straight Path Text | Click a line to run the text along it. |
| Curved Path Text | Click a curve to run the text along it. |
| Freehand Path Text | Drag a freehand path, then type along it. |
| Table | Drag to place a table, then pick a format. |
| Chart | Drag to place a chart; edit its numbers in the Chart Data panel. |
| Calendar | Drag to place a calendar, then choose its month and year. |
| Picture Frame | Drag to draw an empty frame; drop a picture into it later. |
| Picture | Drag to place a picture at a size, or click to place it at full size. |
| Square Crop | Drag a handle to crop. The picture is hidden, not deleted. |
| Irregular Crop | Drag the outline's nodes to crop to any shape. |
| QR Code | Click to place a QR code, then choose what it encodes. |
| Pencil | Drag to draw freehand. Smoothness controls the curve fit. |
| Pen | Click for corners, drag for curves. Press 1, 2 or 3 to change segment type. |
| Straight Line | Drag to draw a line. Shift constrains the angle. |
| Brush | Drag on a picture to paint its pixels. [ and ] change the size. |
| Eraser | Drag on a picture to rub its pixels out. [ and ] change the size. |
| Smart Shapes | Drag to draw. Drag the diamond handles to change the shape. |
| Fill | Click to fill what is under the pointer, right-click for the background colour. Drag for a gradient. |
| Eyedropper | Click to pick a colour from the page. Alt-click picks the background colour. |
| Transparency | Drag across the object to fade it. |
| Shadow | Drag the nodes to set blur, opacity and offset. |
| Mesh Warp | Drag a mesh node to warp the object. |
| Connector | Drag from one shape to another. The link survives moving them. |
| Elbow Connector | Drag from one shape to another; the route turns right angles. |
| Connection Point | Click a shape to add a point a connector can attach to. |
| Hyperlink | Click an object to give it a link. |

The hint bar is the cheapest parity surface in the application and the easiest
to leave empty. Every control in §4 to §11 has a string, and
`tools/specgen --check` fails the build if one is missing.

### 13.7 The mouse wheel

| Gesture | What it does |
| --- | --- |
| Wheel | Zoom in and out, about the pointer |
| `Ctrl`+wheel | Zoom in and out, about the pointer — the same step |
| `Shift`+wheel | Scroll across |

Scrolling down is the scroll bar — which §13.2's rule puts down the side exactly
when the page is taller than the window, so it is there whenever there is
anything to scroll to — and `PageUp`/`PageDown`. It is the one gesture the wheel
does not have, and the only one with somewhere else to go.

The plain wheel is deliberately **not** the desktop's usual wheel-scrolls
arrangement, and it is deliberately the same as GRAPHICartist's, which chose it
first. Two reasons, in order:

1. **One collection, one wheel.** The two applications ship together and a
    person moving between them is holding one mouse. A gesture that means zoom
    in one window and scroll in the other is worse than either choice.
2. **The zoom is the gesture of the hour.** Laying out a page is a sequence of
    "closer — now the whole page — now closer again", where scrolling is what
    the scroll bars and the Pan tool are for. PagePlus X5 put the wheel on
    scroll (`docs/reference/pageplus-x5-user-guide.txt` line 1570) and Jan
    overruled it for this collection on JAN-252; JAN-336 is where it changed.

`Ctrl`+wheel keeps the meaning it has everywhere else — every browser, Inkscape,
GIMP, VS Code — rather than the vertical scroll it was first given here.
Fighting that habit is a small irritation on every document, and a modifier that
does nothing surprising is worth more than one that does something unique.
GRAPHICartist took the same decision on JAN-360, so the two still agree. When
`Ctrl` and `Shift` are both held, `Shift` wins.

A wheel notch is one step of the Zoom combo's own table, not a continuous
factor, so the percentage a wheel lands on is one the Zoom combo could also
have been set to. Deltas smaller than a notch are banked until they make one,
which is what keeps a touchpad from crossing the whole table in a flick. A
device that reports distance rather than rotation — a touchpad, a hi-res wheel —
sends an empty `angleDelta` and puts the movement in `pixelDelta`; 50px counts
as one notch, which is Qt's three-lines-per-notch default on a 16px line and the
figure GRAPHICartist uses.

---

## 14. Modal studios and dialogs

Not panels. Each is a window, each is listed here so `P1` knows what is a
panel and what is not, and each has its own task in a later phase. A phase of
`M` is a window that was not specified until the work in
`docs/FEATURE-PARITY.md` section **M** needed it — `P9` was the last planned
phase, so what came after it is named after the list rather than after a
phase.

| # | Window | Opened from | Phase | Shape |
| --- | --- | --- | --- | --- |
| 14.1 | Startup Assistant | launch, File ▸ Startup Assistant, Help ▸ Welcome Screen | P9 | full-window; Open / New Publication / Templates / My Templates / Learn / News, and a keyword search across publication names, page sizes and template names (x9. 14). *My Templates* is the Python app's sixth route rather than X9's: a folder the user points somewhere himself, shown as his own folder tree, with unset, missing and empty each saying so (JAN-285). *Open* also offers **From Canva…**, which is `File ▸ Import ▸ From Canva…` reached from the way in rather than from the menu — it sets the choice and the window asks which file, so there stays one Canva filter and one PDF reroute (JAN-896) |
| 14.2 | Publication Setup | Standard toolbar, §9.1 | P1 | three menu options, Paper, Margins and Intent: size, orientation, booklet type, facing pages, dual masters, bleed, **publication scale**, margin / row / column guides, and the publication's destination and primary colour mode with the way through to §14.40 (`x9` p. 8) |
| 14.3 | Layout Guides | File menu, §9.8, right-click the page | P2 | margin, row, column and bleed guides |
| 14.4 | Table Formats | Tools menu, §9.13 | P7 | the preset AutoFormats and the user's own; edit before inserting |
| 14.5 | Story Editor | §9.11, Edit ▸ Edit Story `[Ctrl+Shift+W]`, the Story panel | P3 | the whole story as flowing text, independent of the frames showing it: one synthetic column the height of the story in place of the publication’s frame chain, laid out by the same `Text::layout()` the page calls. A paragraph style box, bold / italic / underline, a zoom and a readout of how many words, paragraphs, frames and pages the story runs to. Edits are the publication’s own — there is nothing to write back, because every keystroke goes through the same `TextEditor` and the linked frames reflow live (JAN-683) |
| 14.6 | Filter Effects | Attributes toolbar, Format menu | P6 | the 2D and 3D effect stack: shadow (with Copies, for an echo), glow, bevel, emboss, blur, reflection, outline, feather, background box (padding and corner radius), 3D lighting and surface |
| 14.7 | Picture Frame Properties | §9.16 | P5 | scaling, horizontal and vertical alignment within the frame |
| 14.8 | Text Frame Properties | §9.11 | P3 | General, Columns and Autofit menu options |
| 14.9 | Text Wrap | Attributes toolbar, Text menu | P3 | wrap mode, distance, and which side; the wrap outline is edited on the page |
| 14.10 | Sort | §9.13 | P7 | up to three sort keys, each ascending or descending |
| 14.11 | Calendar Properties | §9.15 | P7 | month, year, layout, week start, events |
| 14.12 | User Details | §9.1 | P3 | Business, Home, Calendars; Global and Publication variables |
| 14.13 | Event Manager | §9.15, Tools menu | P7 | events as iCalendar, typed Business / Personal / World, import and export `.ics` |
| 14.14 | Spell Check | Text menu, `F7` | P3 | per-language, Hunspell |
| 14.15 | Cutout | §9.17, Edit menu | P5 | keep and discard brushes, uniform-background removal, feather, matte, background colour; once §14.50 Magic Grab has found an object, a fourth way, *Keep the object Magic Grab found*, keeps that object's outline, which the brushes then add to and take away from |
| 14.16 | Photo Filters | §9.17, Edit menu | P5 | filter stack, Favourites / Adjustments / Effects categories, brush masking (a filter added with marching ants on the picture starts with them as its mask, JAN-1068), savable combinations; Auto Focus (Effects) asks for the subject first in §14.50's window, opened on a guess with **Keep This Sharp** for its button, and its mask is the background; Face Retouch (Adjustments) (JAN-1094) |
| 14.17 | QR Code Content | §9.20, Insert menu | P5 | the seven code types, each with its own fields |
| 14.18 | Baseline Grid | Paragraph panel, Text menu | P3 | spacing, start offset, colour |
| 14.19 | Text Style Palette | Text Styles panel, Format menu | P3 | every style, based-on chains, list formats, Style for Increase Level |
| 14.20 | Resource Manager | Tools menu | P9 | pictures and fonts used: preview, relink, export, replace, and font usage (x5. 19) |
| 14.21 | Print/PDF Preview | Standard toolbar, File menu | P8 | its own mode, not a dialog — see §14.22 |
| 14.22 | Print | File menu | P8 | printer, range, copies, collation, scale, tile, separations, marks, bleed, layout/imposition |
| 14.23 | Publish PDF | File menu | P8 | profiles including PDF/X-1, X-1a, X-3, X-4, X-5; bookmarks; slideshow; forms; Tagged for screen readers, on for every profile but the PDF/X ones (JAN-1087): a structure tree in reading order with headings from the paragraph styles, figures with their alt text, links and fields, the document language, and the master page and decoration as artifacts; a Security tab (JAN-1088) with a password to open and a permissions password that can withhold printing, copying and editing, AES-256 (PDF 2.0, revision 6) through libqpdf, never saved, greyed out with the reason for the PDF/X profiles, which forbid encryption |
| 14.24 | Mail and Photo Merge | Tools menu | P7 | CSV, HTML tables, database files, ODBC; merge to print, publications or labels |
| 14.25 | BookPlus | Tools menu | P9 | publications as chapters, shared styles and palettes, book-wide numbering and TOC |
| 14.26 | Options | Tools menu | P9 | units, autosave interval, colour management, appearance, accessibility, snapping tolerance, the outside picture editor Edit in PAINTcanvas uses |
| 14.28 | Headers and Footers | Insert menu | P2 | a header and a footer, with a page-number field, put on a master page rather than on the page (`x5` p. 58) |
| 14.29 | Page Number Format | Format menu | P2 | the section this page starts, where its numbering begins, its style and its prefix (`x5` p. 59) |
| 14.30 | Page Manager | Pages panel | P2 | insert or delete several pages in one operation |
| 14.31 | Replicate | Edit menu `[Ctrl+Shift+D]` | P4 | step and repeat: how many across and down, the step or the gap between the copies, and a staggered row |
| 14.32 | Rotate and Shear | Arrange menu | P4 | the numeric form of the Rotate tool: angle, which of the nine points it turns about, and the two shears (`x5` p. 76) |
| 14.33 | Colour Selector | More Colours… in any colour popup, the Colour panel | P6 | one colour, in any model: RGB, CMYK, HSL, greyscale or registration, with a tint, a spot-colour box, the publication palette, the scheme colours, an out-of-gamut mark and **Pick from Screen** — the sampled colour arrives in whichever model the dialog is on |
| 14.34 | Fill | Format menu, §9.26's Edit Fill | P6 | the gradient editor: the fill type, every key colour and its position, add and delete a stop, reverse, and the bitmap gallery with its scale, rotation and repeat |
| 14.35 | Transparency | Format menu, Transparency panel | P6 | the same editor applied to opacity, plus the blend mode |
| 14.36 | Line and Border | Format menu, Line panel | P6 | two menu options: Line (width, style, cap, join, mitre, alignment, both endings, end scale, calligraphic angle) and Border (the photo-based borders, weight, which edges, tile or stretch, alignment, behind contents, scale with object, and Save Border) |
| 14.37 | Colour Schemes | Format and Tools menus, Schemes panel | P6 | the installed schemes, the five colours of the current one, create, edit and delete, and applying a scheme to a publication that was built from scratch (`x9` p. 100) |
| 14.38 | Replace Colour | Format and Tools menus, Swatches panel | P6 | the colour to replace, the colour to replace it with, and how many uses will change (`x9` p. 96) |
| 14.39 | Object Style | Format ▸ Object Style ▸ Save as Style… | P6 | the style's name and category, and which attributes it carries — fill, line, transparency, effects, border (`x5` p. 216) |
| 14.40 | Colour Management | Tools ▸ Options, Publication Setup ▸ Intent | P6 | whether colour management is on, the publication's primary colour mode, the RGB, CMYK, greyscale and display profiles, the rendering intent, black point compensation, and whether a placed picture is converted to the working space |
| 14.41 | Hyperlink | Insert ▸ Hyperlink… `[Ctrl+K]`, the Hyperlink tool, §9.32 | M | §9.32's four fields as a form: the target kind, the target, the PDF tooltip and Open In, with Apply and Remove Hyperlink — and a Browse… beside the target for the File kind, which fills in a path and does not embed the file |
| 14.42 | Hyperlink Manager | §9.32 | M | every hyperlink in the publication in page order, with Edit, Remove and a Go To that turns to the object (parity §I) |
| 14.43 | Footnotes and Endnotes | Insert menu, §9.12 | M | the note's own text, and the publication's numbering: Continuous / every page / every section, the number format including the `*`, `†`, `‡`, `§`, `¶` sequence, the number to start at, and the separator rule's length, weight and the air above it. One window for both halves because they are one question a person asks once. A note carries **no number** — it is derived from the page the reference mark landed on, which is why `Footnote Text` and `Endnote Text` are paragraph styles and the note area's font and size are the Text Styles palette's business rather than this window's (JAN-701) |
| 14.44 | Resize Publication | File menu | M | the same design on another size of page (JAN-1082): the paper sizes or a custom width and height, portrait or landscape, and whether to change this publication or open a resized copy and leave this one as it is. Every object on every page and master is scaled by one factor, the smaller of the two the sizes call for, and centred, so nothing is distorted: a picture stays in proportion, and a text frame keeps its words on the same lines because its type scales with it. An unturned rectangle that ran from one page edge to the other — a band across the page, or a whole background — is stretched along that axis to the new page's edges, and a picture that covered the whole page is stretched to cover the new one by cropping rather than distorting; a picture that is only a band keeps its proportions, because it may be artwork with words in it. Guides, margins and the layout grid follow; the bleed does not |
| 14.45 | Brand Kit | Format menu | M | the brand kits kept on this computer and offered in every publication (JAN-1086): the kits down the left with New Kit, Delete Kit, Import… and Export… (one kit to a `.pagebrand` file, logos and all); on the right the chosen kit's name, its named colours (Add Colour…, Remove Colour), its Heading, Subheading and Body fonts, and its logos (Add Logo…, Remove Logo). Nothing is saved until OK. The colours are a palette in the Swatches panel's drop-down; the fonts and logos are Assets ▸ Brand Kit, where one click on a font sets the selected text in it, or adds a heading, subheading or body text in it when nothing is selected |
| 14.45 | Picture Grid | Insert menu, §9.40 | M | a grid of empty picture frames (JAN-1083): rows and columns for a plain grid, or one of six collages of our own where some cells span several — a big picture with two or three beside or below it, a tall one between two pairs, three tall side by side — with a drawing of each, and the gap between cells and the margin round them, both of which §9.40 changes afterwards. The grid fills the page's margins and is one group, so it moves and resizes as one thing |
| 14.46 | Present and the presenter window | View menu | M | the publication's pages one at a time, full screen, from the page on the canvas (JAN-1089). With a second screen the audience's screen shows only the page, and the screen the window is on shows the presenter window: this page large, the next page beside it, this page's speaker notes under that, *Page n of N*, the time since the show started (with Reset Timer), the clock, Previous, Next and End Show. With one screen the page fills it and N lays the notes over the foot of the page and takes them off again. Right, Down, Page Down, Space, Return and a click go forward; Left, Up, Page Up, Backspace and a right-click go back; Home and End go to the first and last page; after the last page comes a black end slide; Esc ends the show and leaves the window on the page it ended on. The notes are the **Notes** field under the canvas (View ▸ Page Notes shows and hides it): one per page, kept in the `.pagc` file, one undo step per run of typing, and never drawn — not on a PDF, a print, a picture or an e-book |
| 14.46 | Alt Text | Format menu, right-click an object, §14.7 | M | what a screen reader says for the selected pictures and graphics (JAN-1087): one box of words and a Decorative tick box for a rule, a border or a flourish, which empties the words and tells Preflight and the tagged PDF that there is nothing to describe. Saved in the `.pagc` as `altText` and `decorative`; written into a tagged PDF as the figure's `/Alt`, and a decorative object as an artifact. Picture Frame Properties (§14.7) carries the same two controls |
| 14.47 | Magic Eraser | §9.17, Edit menu | M | brush over something in a photograph and Erase fills it in from what is round it (JAN-1090): the picture with the brushwork as a red wash, the brush's Size, Rub out brushwork, Clear the brushwork, Erase, Start Again, and a line saying which model fills it in and how long the last fill took. Erase can be used again and again before OK; OK is one undo step, "Magic Eraser". The filling is done on this computer by LaMa (Apache-2.0), downloaded once on the first Erase after the dialog has said it is 208 MB, and kept in the application's data folder with its licence beside it; each separate patch of brushwork is filled in a 512-pixel square round it, so a small blemish is filled at full resolution. The pixels change, unlike Spot Repair's brushed blur: the result is embedded, the picture keeps its frame, pan, zoom, crop and filters, and a linked original on disk is not written over. Without ONNX Runtime the dialog says so and names the package |
| 14.48 | Magic Expand | §9.17, Edit menu | M | make a photograph bigger past its edges, the new strip made up from what is next to it (JAN-1091): grow the ticked sides (Left, Right, Top, Bottom) by a percentage, or grow to a shape (the frame's, square, 4:3, 3:2, 16:9, 3:4, 2:3, 9:16) with the picture centred; By sets how much in one press, 25% to start with and at most 50%, because the model makes up sky, wall, grass, water and texture well and does not invent new things, and a quarter at a time is what it does well. The preview shows the picture as it is with the strip about to be added hatched round it; Expand fills it and can be pressed again; Start Again and a line saying which model fills in and how long the last pass took. OK is one undo step, "Magic Expand": the frame grows by the new strips at the scale the picture is shown, and the picture is placed so that what was on the page stays exactly where it was. The picture's own pixels are not changed, only added to. The same model as §14.47 (LaMa, Apache-2.0, 208 MB, downloaded once after saying so), run along each new strip in overlapping squares twice as deep as the strip; the result is embedded and a linked original on disk is not written over |
| 14.49 | Upscale | §9.17, Edit menu | M | make a photograph two or four times bigger and sharper (JAN-1092): the picture, *Now:* its pixels and how many to the inch it is at the size it is on the page, **2 × bigger** and **4 × bigger** each with the pixels and ppi it would have, a warning, and a line saying which model does it and whether it is downloaded yet; **Upscale** runs it under a progress bar with Cancel, and Cancel there leaves the dialog open. The smaller step that reaches 300 ppi is chosen to start with, else 4 ×. When the picture is already 300 ppi or more on the page the warning says it is sharp enough for print and that upscaling makes the publication bigger without making it look sharper; it can still be done. The result is at most 64 megapixels: a step that would pass that is greyed and the warning says why. The model is Real-ESRGAN `realesr-general-x4v3` (BSD-3-Clause, 4.9 MB, the official weights in ONNX, pinned and checksummed), downloaded once after saying so and kept in the data folder under `models/realesrgan/` with its licence beside it, run on this computer's CPU in 256-pixel squares with a 16-pixel margin thrown away, so memory stays flat and no seam shows; × 2 is × 4 with each square halved as it comes back. Edges, lines and faces come out crisper and noise and JPEG blocks are cleaned; fine texture comes out smoother, and the dialog says so. Alpha is scaled smoothly, not by the model. OK is one undo step, "Upscale": the picture stays exactly the size and place it was on the page, with more pixels in it; it is embedded and a linked original on disk is not written over. Without ONNX Runtime the dialog says so and names the package |
| 14.50 | Magic Grab | §9.17, Edit menu | M | click on something in a photograph, or drag a box round it, and its outline is found (JAN-1093): the picture with everything but the object dimmed and the object's edge drawn round it, the clicks as green + and red − dots and the box dashed. A plain click or drag starts again; **Shift**-click adds a part it missed, **Alt**-click or right-click takes away a part it should leave, Shift-drag adds a box to the clicks. **Smaller** and **Bigger** step between the model's readings of one click (a part of it, a bigger part, the whole thing), smallest first; it starts on the biggest reading the model is nearly as sure of as its best (within 5 points), so a click on a face takes the person but not the ground round them, and a line says which size of how many and how sure. Specks of less than 2 % of the object, away from it, are dropped. **Lift Out** makes the object a picture of its own: a copy of the picture holding only the object, transparent round it, just above the photograph and exactly where the object was, with its frame closed in round the object when the photograph has no turn, shear, flip, shape, crop outline or filters (what the old frame hid stays hidden); the hole it leaves in the photograph is filled by §14.47's model under a progress bar with Cancel. One undo step, "Magic Grab", and the new object is selected. **Use as Cutout** keeps only the object in this picture instead: §14.15's Cutout in its *Keep the object Magic Grab found* mode, the outline kept in the publication so Cutout's keep and discard brushes adjust it after; one undo step, "Cutout". The model is MobileSAM (Apache-2.0, 44.7 MB in two files, the official weights in ONNX, pinned and checksummed), downloaded once after saying so and kept in the data folder under `models/mobilesam/` with its licence beside it, run on this computer's CPU: it reads the picture once as the dialog opens (about a second) and each click after that takes about a tenth of a second. Both pictures are embedded and a linked original on disk is not written over. Without ONNX Runtime the dialog says so and names the package |
| 14.51 | Translate Publication | Text menu | M | every story of the publication in another language, in a copy (JAN-1095): **From** (to start with, the language most of the words are marked with) and **Into** (the last one chosen, German the first time), the languages a model exists for, and a line saying how many sentences will be translated, that the translation opens as a copy in a new window and this publication is not changed, whether the pair goes through English, and what has to be downloaded first. **Translate** fetches the model if this is its first use, after saying its size and licence, and translates every sentence under a progress bar with Cancel. Every story and its footnotes and endnotes, every table cell that is typed rather than calculated, and every alt text is translated; paragraph styles and formatting are kept, each translated sentence takes the character formatting most of the sentence had (a bold word inside a sentence is not kept as bold), and the words are marked with the new language so spelling and hyphenation follow. Anchored objects, note marks, tabs and breaks stay between the sentences they were between, and words with no letters in them — numbers, prices, dates — are left as they were. The copy is named after the original with the language after it, has no file until it is saved, and runs the autofit again; a hint says what was translated, and when a frame's text no longer fits a window lists each one (page and first words), double-click to go to it. The models are Opus-MT (University of Helsinki, Apache-2.0, some also CC-BY-4.0) as int8 ONNX files, about 107 MB per language pair, pinned and checksummed, kept in the data folder under `models/opus-mt/` with the licence the original package declares beside each, and run on this computer's CPU; no text leaves the computer. A pair with no model of its own goes through English. Without ONNX Runtime the dialog says so and names the package |
| 14.52 | Version History | File menu | M | go back to an earlier save of this publication (JAN-1096): every version kept of it, newest first, each with the day (Today, Yesterday, or the date), the time to the second and a picture of page 1; the newest says it is the last save. **Restore as Copy** (or a double-click) opens the chosen version in a new window as a copy named after the publication with the date and time after it, with no file until it is saved, and a hint says when it was saved and that the publication it came from is unchanged; nothing is ever written over. A publication with nothing kept yet says that every save keeps one. A line names the folder and the rule. Every save and Save As keeps a compressed copy of exactly what was written, on this computer, in the data folder under `versions/` and not beside the file, filed under an id the `.pagc` carries, so the history follows the file through a rename or a move; Save As to a new file starts a new history. What is kept: every save from today, then the last of each day for 30 days, then the last of each week; Tools ▸ Options ▸ Saving turns it off and sets how big all of it may grow (1024 MB to start with), past which the oldest go, never the last save of any publication. No server is involved (docs/FORMATS.md §9) |
| 14.53 | Credits | Insert menu | M | where every photo and icon placed from Assets ▸ Online came from (JAN-1097): one line each — Openverse's own attribution line, or the icon, its set, its author and its licence for Iconify — under a "Credits" heading, one line per work however often it is placed, with Copy, which puts them on the clipboard, and Place as Text, which puts them in a text frame along the foot of the current page's margins. Each placed object keeps its source, the work's page, title, creator, licence and that line in the `.pagc` as `credit`, and Preflight's Missing Credit warns about a CC BY work whose line, or whose creator and licence, is in no text in the publication |
| 14.54 | Banner | Insert menu, the Gallery's Banners | M | one of the suite's own "just a…" banners as an object on the page (JAN-1154): the banners down the list, CREATORsuite first, then PAGEdesigner, GRAPHICartist, PAINTcanvas, MOVIEeditor, WEBcreator, DIGITALartist and COLLECTIONofapps, each in its own colours; three boxes for its words — the small words above ("just a…"), the bold word and the light word — filled from the banner chosen and free to retype; a preview of the result; and **Insert**, which puts it across the top of the margins as one group of editable objects (a four-colour rectangle, the small words, and the name as one text whose two words are two runs), or **Insert as Picture**, one flat 1200 × 320 picture of the same. The group keeps its proportions when resized unless Shift is held, and its words and fill are edited as any text and fill are |

### 14.27 Print/PDF Preview is a mode, not a dialog

It replaces the canvas, hides frames, guides and rulers, and puts its own
toolbars above and below the sheet (x9. 115). It is specified here rather than
in §2 because it is a different window layout:

| Region | Contents |
| --- | --- |
| Top row | Imposition toolbar: the imposition setup, the sheet it is imposed onto, and the options for that setup |
| Top row | Page Marks toolbar: crop marks, registration marks, colour bars, page information |
| Top row | Margins toolbar: printer margins |
| Top row | Printer toolbar: printer, print range, Print, Publish PDF |
| Top row | Mail and Photo Merge toolbar — hidden by default, record stepping |
| Canvas | the printer sheet as the printer will produce it |
| Bottom | page navigation, view tools, thumbnails, Close Preview |

Imposition mode drives the Imposition toolbar's own contents, which makes it a
context toolbar by another name: Standard, Book, Booklet, N-up, Tiled,
Gatefold, Z-fold, Business Card, Label. This is the one place in the
application where a second context toolbar exists, and it is why the
`ContextBar` widget must not assume there is only one of it.

Those nine are X9's named setups and they do not reach every imposition the
page setup can hold, so the bar offers four more after them: Booklet top fold,
Book top fold, Step and repeat, Half fold. The list is one table,
`Doc::Impose::printPresets()`, and §14.22's Layout tab is built from the same
one — the dialog and the preview offering different impositions would be two
answers to one question.

Which options each setup shows:

| Setup | Options |
| --- | --- |
| Standard | none; the sheet alone |
| Book, Booklet, and the two top folds | none; the sheet alone |
| N-up, Step and repeat, Business card, Label | across, down, the gap between columns and between rows, and how many regions of the first sheet to skip (`x5` p. 251's part-used label sheet) |
| Tiled | the tile overlap |
| Gatefold, Z-fold, Half fold | none; the fold is the setup |

The sheet is every setup's business and is always shown. A setup whose grid is
the paper's arithmetic — a card, a label — fills the grid in from the page size
and the sheet rather than asking for it, and re-fills it when either changes.
An imposition that cannot be done replaces the sheet count with the reason, so
that "3 × 3 of this page does not fit the sheet" is not shown as an empty
preview.

**§14.1's "full-window" is a surface in the window, not a window — amended, and
this is the amendment (JAN-452).** §14.1's Shape column says
"full-window", and Qt's answer to that — a modal `QDialog` parented on the
publication window — is the one placement a Wayland client cannot argue with.
It is the same wall §12.1's float hit above, so read that note first: a client
is not allowed to position its own toplevels, `move()` is accepted and silently
dropped, and the compositor centres a transient on its parent. The consequence
Jan reported is that **every cold start opened the welcome screen dead centre
over the page**, and no amount of geometry code shifted it — the two complaints
are one cause, which is why the tear-off on JAN-361 and the welcome screen here
are fixed in the same place rather than twice.

So the Assistant is handed to the same `FloatingPanel` host §12.1's float uses:
a frameless child of the canvas area, moved and resized by its own title bar,
where the position is Qt's own arithmetic. Three things follow from it.

- **Where it opens.** `StartupAssistant::placeCentred()` puts it in the
  **middle of the canvas area**, at the size it asks for or the room there is,
  whichever is smaller.

  *This line is JAN-509 reversing JAN-452's, and the reversal is Jan's own.*
  JAN-452 read this section as "never centred", and `placeClearOfPage()`
  measured the four strips around the page, took the roomiest, and fell back to
  the top left when none would hold it. He has now looked at that result: *"I
  noticed the welcome popup isnt centred any more. Don't like it. Put it back
  in the centre."* The later instruction wins, and the strip arithmetic is gone
  rather than left in the file unused.

  What JAN-452 was *right* about is below and stays — and it is the half that
  makes this line keepable at all. The Assistant is a child surface, not a
  toplevel. The centring he objected to on 11 Dec was **Hyprland's**, applied
  to a transient and not ours to decline; this one is Qt arithmetic inside a
  widget we own. Asking for the centre and being given the centre are only the
  same thing because of that change, which is why reversing the placement does
  not reverse the fix.
- **Where it stays.** The place he puts it is remembered in
  `App::Session::assistantPlace()` and restored on the next launch, clamped to
  the canvas area as it is then. Only a place he chose is written: saving the
  computed default back would freeze it against a window of a different size.
- **Modality is ours.** `setWindowModality()` does nothing for a widget that is
  not a window, so the input the Assistant should be swallowing is swallowed by
  an application event filter scoped to the publication window
  (`SurfaceModality` in `ui/MainWindowApp.cpp`). Scoped on purpose: a file
  dialog it opens, a combo box popup and a message box are each a window of
  their own and have to keep answering.

The wordmark is re-scaled on every resize rather than fixed at the width the
constructor used, because a banner that keeps its launch width holds the whole
surface open at that width and leaves it nowhere narrow to be put. It is also
`QSizePolicy::Ignored` horizontally, and that is not belt-and-braces: a QLabel
carrying a pixmap answers `minimumSizeHint()` with the *pixmap's* size and a
layout takes the larger of that and `minimumSize`, so clearing the minimum
width alone left the Assistant with a layout minimum of 958 × 763 — its whole
width, held open by its own banner.

**And the window is not its final size when the Assistant opens, which is the
part that actually bit.** `main()` calls `showStartupAssistant()` straight
after `show()`, and a Wayland toplevel has no real geometry until the
compositor has configured it a few frames later. Measured on Jan's Hyprland:
the canvas area was **963 × 791** when the placement ran and **1555 × 885** by
the time he saw it. Against the smaller one nothing is tall enough for the
Assistant's minimum, so the placement fell back to the top-left corner exactly
as specified — and then the window grew and left it sitting over the page, the
original complaint wearing a different hat. The arithmetic was right and the
question was asked too early. So the default is recomputed on every host
resize, and stops being recomputed the moment the surface is where *he* put it
rather than where we put it (`WelcomePlacement` in `ui/MainWindowApp.cpp`).

**That recomputation is also what makes JAN-509's centre a centre.** Centre of
963 × 791 is not centre of 1555 × 885, so a middle worked out once — before the
compositor configures the toplevel — leaves the surface up and to the left of
the middle, which is as off-centre as the placement it replaced and would read
to Jan as nothing having changed.

The general form of that, worth keeping: **a geometry read during startup on
Wayland is a guess.** Anything that measures the window to decide a placement
has to be prepared to be asked again.

---

## 15. High-DPI and scaling

- Chrome scales per tokens §2: metrics multiplied and rounded to even,
  borders switched to 2px at 150% and above, icons rasterised from SVG at the
  exact target size rather than scaled from 16px.
- The page renders at `devicePixelRatio × zoom` from the publication's own
  geometry in points. **Chrome scale never affects document layout.** A
  publication opened at 100% and at 200% must produce identical line breaks,
  and `P1`'s test suite asserts that on a fixed sample publication.
- Ruler numerals use `--type-xs` at every scale and the division spacing grows
  with the scale, so a 150% ruler has fewer labelled divisions, not smaller
  numbers.
- Tested at 100, 125, 150, 175 and 200%, and at 1024×700 in each.

---

## 16. Decisions

The choices in this spec a reasonable person would make differently, and why
they went the way they did.

### 16.1 The selection drives the bar, not the tool

GRAPHICartist's context toolbar is keyed on the active tool, because a drawing
application is a sequence of tool uses. PagePlus is keyed on the selection,
because page layout is a sequence of object edits with the Pointer active
nearly all the time — the guides describe the Pointer doing text editing, node
editing, table cell editing and picture panning, each with its own bar
(x5. 118, 199; x9. 58). §8.1's resolution order is the consequence, and
copying GRAPHICartist's `ContextBar` without changing this would produce an
application that looked right and felt wrong.

### 16.2 Three toolbar rows, with Attributes and Arrange sharing one

Five rows of chrome above the page (title, menu, Standard, Attributes, Arrange,
context) costs 182px, which on a 1366×768 laptop leaves an A4 page at 48%.
Attributes has 13 controls and Arrange 13, and both are selection-acting, so
they share row 2: Attributes left, Arrange right. Either can be hidden
independently and the other keeps the row. PagePlus itself lets the user dock
toolbars anywhere; this is the default layout, not a restriction.

### 16.3 Fill, Transparency, Shadow and Mesh Warp are on the Tools rail

The guides put them on the Attributes toolbar's flyouts (x5. 229, 93). But
they are tools — they have a pointer behaviour, on-canvas handles and a context
toolbar — and the parity list names them as tools in §B. Putting them on the
rail with the other tools, and keeping the Attributes toolbar buttons as
aliases that arm the same tool, gives one answer to "which tool is active"
(§7.3) without removing the route the guide describes.

### 16.4 No Node tool

Covered in §7.1. The short version: PagePlus edits nodes with the Pointer, and
a faithful page-layout application should too.

### 16.5 Table Formats and Resource Manager are dialogs, not panels

JAN-166 lists both among the Studio panels. In the guides they are a dialog
reached from the Tools menu (x5. 19, 162) and they behave like dialogs — a
long modal task, run occasionally, needing more than 320px. They are specified
as §14.4 and §14.20. If either should be a panel, it is a small change to
§11.1 and a note on the umbrella task; it is called out here so the
difference from the issue text is deliberate and visible rather than an
omission.

### 16.6 The 24 Smart Shapes are the current app's list

Not PagePlus's, which is longer. Jan's `QUICKSHAPES` table already covers the
shapes he uses, the geometry is already written in code we may lift
(`docs/CLEAN-ROOM.md`), and 24 fills four gallery rows exactly. Shapes can be
added to the table without touching this spec.

### 16.7 A left-hand column for Assets, Gallery and How To

Three browsers that each want 400px and up cannot live in the Studio dock
without making it too wide for the canvas. **They are a column of their own
down the left edge** — §11.1's group 4 — and not tabs of groups 1–3.

This entry used to read "they open as pinnable overlays instead — the same
decision GRAPHICartist made for its Images panel, for the same reason", and
JAN-509 is Jan rejecting that: *"the left tab... which should already be there
with assets on it"*, asked for a fourth time. The reasoning above survives
intact and is in fact what picks the side: what cannot afford 420px is the
**right-hand** column, which is pinned at `--region-studio` between the canvas
and the window edge. The left dock area is empty, the `<` of §12.4 already
moves a group into it, and 420px taken off the canvas's left is 420px no
property panel loses.

What is given up with the overlay is the **pin**, and nothing replaces it
because nothing has to: pinning existed to answer "does this panel stay after
you insert something", and a docked tab stays until it is closed. An overlay
that covered the page was also the thing making the question worth asking.

### 16.8 What this spec deliberately does not include

- **The web-authoring surface.** No Navigation Bar, Button, Form, Search Box,
  Share Buttons, HTML Code, YouTube, Map, News Feed or Photo Gallery tool; no
  Custom CSS, View HTML or SEO dialogs. `docs/FEATURE-PARITY.md` §L says why,
  and says Jan can overrule it.
- **LogoStudio.** X5 has it; X9 folds logos into the Gallery panel and the
  Asset Browser, and that is what §11.3 specifies.
- **WritePlus as a separate application.** §14.5 is a story editor window
  inside this application, not a second binary.

### 16.9 Additions beyond X8

§3's menu table is PagePlus X8's menu tree, and the application appends two
items to it that X8 had no command for. They are named here, and not only in
the source comments that add them, so that a parity audit reading §3 against a
running window finds the difference recorded as a decision rather than read as
drift.

| Route | Why it is not in §3 | Where it is added |
| --- | --- | --- |
| **View ▸ Appearance** | X8 had no opinion about a Wayland compositor's wallpaper, so writing a light/dark/follow-the-desktop submenu into X8's View menu would be putting words in its mouth. The rest of the `just a…` suite keeps the same submenu in the same place. | `MainWindow::buildMenus()`, at the foot of View after a separator (JAN-245, `0e1f619`). |
| **Tools ▸ Update Contents and Index** | X8 had no command of this name. | `MainWindow::buildMenus()`, at the foot of Tools after a separator (JAN-257). It is there because the Python PAGEdesigner's Insert ▸ Update Table of Contents is a route Jan has today, which JAN-252's condition keeps, and because `Preflight.cpp`'s `text.generated-stale` fix tells the reader to run exactly this item. |

Both are appended in code rather than written into §3, and that is the point:
the specification stays X8's tree, `tools/specgen` still generates it from §3
alone, and the test that proves the window covers the specification still asks
for every id §3 lists. These two are the only ids in the menu bar that §3 does
not list. A third addition gets a row here before it gets a line of code.

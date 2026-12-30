# Feature parity checklist

The target is **Serif PagePlus X9** — the last version, which is what Jan
meant by "around X8/9". Sections below follow the chapters of the published
X9 user guide (`docs/reference/pageplus-x9-user-guide.pdf`, 140pp), so every
line can be checked back against the source spec. Page numbers marked `X9`
refer to that guide; `X5` refers to `pageplus-x5-user-guide.pdf` (304pp),
which is the fuller English guide and the only published description of
several features X9 summarises in a sentence.

`P0`–`P9` tags are the delivery phase that owns the line. A line with no tag
belongs to the phase named in its section heading.

**Tick a box only when the behaviour works in the running app, driven by a
test — not when the code exists.** Commit the tick with the code.

`P1` (JAN-167) landed the window, the publication model, the canvas, `.pagc`
and the `.ppp` import. `P2` (JAN-168) landed section **D** — pages, masters,
layers, guides, snapping, page numbering and the imposed booklet view — and
the lines in **A**, **C** and **L** that depended on it. `P3` (JAN-169) landed
section **E** — text frames, the story model, linking and AutoFlow, the
typography, the styles, the wrap, the lists, spelling and hyphenation — and
the lines in **A**, **B** and **L** that depended on it. `P4` (JAN-170)
landed section **I** — every operation on an object, the curve engine under
the drawing tools, the Smart Shapes, the mesh warp, the Transform and Align
panels and the undo census — and section **B**'s `P4` tools. `P5` (JAN-171)
landed section **G** — picture frames and the four scaling modes, both crop
tools, the cutout, the photo-filter stack, the retouching, QR codes, the
shared picture library and the Images panel — and the lines in **A**, **B**
and **L** that depended on it. `P6` (JAN-172) landed section **H** — the
colour pipeline, fills, transparency, the sixteen effects, Instant 3D, object
styles, photo borders and ICC. `P7` (JAN-173) landed section **F** — tables
and the spreadsheet in them, charts, calendars, the event store, the mail and
photo merge, contents lists, indexes and connectors. `P8` (JAN-174) landed
section **J** — the preflight check, the print job, our own PDF writer and its
five PDF/X profiles, EPUB, EPS, picture export, collect-for-output and the
Canva bridge. `P9` (JAN-175) landed sections **K** and **L** — the Startup
Assistant, the asset and gallery browsers, the design templates and theme
layouts, the 698, the preferences, the Help menu, the bundled typefaces,
autosave and crash recovery, workspace layouts, the guides, Check for Updates,
the installer, keyboard parity and the 100-page performance line.

**`P9` was the last planned phase, so section M at the foot of this document
is the list of what was still owed** — and all twelve of its lines have landed:
eleven were JAN-209, and the twelfth needed an export command in GRAPHICartist
before it could land here, which it has ([JAN-215](/JAN/issues/JAN-215) there,
[JAN-207](/JAN/issues/JAN-207) here). The test that used to assert which
commands were disabled now asserts that **none** is.

*This paragraph said "leaving the one that is blocked on another board" until
2026-12-14 (JAN-596), which was true when it was written and stopped being true
when `.jai` placement landed. Section M itself was updated and this summary of
it was not — so the document disagreed with itself, and the stale half was the
half at the top that gets read first.*

Every tick is held up by a test in `app/tests/` that drives the running window
or the running model — `ctest` fails if one stops being true.

---

## A. Application frame and chrome `P1`

> Sections A and B are now specified in **`docs/UI-SPEC.md`** (`P0`, JAN-166):
> region metrics (§2), the menu bar item for item (§3), the Standard,
> Attributes and Arrange toolbars (§4–§6), the Tools rail and its flyouts
> (§7), the context toolbar for all 35 tool and selection states (§8–§10),
> the 22 Studio panels and the docking rules (§11–§12), and the status and
> hint bars (§13). `docs/DESIGN-TOKENS.md` holds the metrics it is stated in
> and `docs/ICONS.md` the icon set it names (416: 402 came with section **M**'s four Publications-toolbar icons, `act-pick-from-screen` with the eyedropper of audit gap **G6**, `pic-edit-in-paintcanvas` with the round trip of audit gap **G8**, `panel-story` with `act-open-in-story-editor` for §14.5's Story Editor and its panel (JAN-683), `text-insert-note` with §9.12's Insert Note for §14.43's footnotes (JAN-701), and `std-clean-design`, `pic-auto-levels` and `pic-auto-contrast` with the three commands the PagePlus captions found, JAN-804).
>
> **The spec is the thing you build against, not evidence that it is built.**
> A box below is ticked only where the behaviour works in the running window,
> driven by a test.

**This section's notes were audited in section M** and
`tst_window::parityAsOwnNotesAreStillTrue` is the audit, written as a test so
they cannot go stale again. It asserts that every control the Standard,
Attributes, Arrange and Publications toolbars specify has something behind it
and carries no "— P6" tooltip; that every one of the 22 Studio panels is a
real panel and not the specification built and disabled; that every one of
§13's eleven segments is built and live; and that the tool feedback covers all
four of its quarters.

**It found eight faults**, every one of them a control the notes below had
been claiming for phases:

1. §13's **cursor-position** segment was built and never written to. The note
   had claimed it since `P2`.
2. §13's **preflight dot** was a disabled label saying "Preflight — P8", and
   `P8` landed long ago.
3. The **Preflight panel** re-ran a whole-publication preflight on *every*
   `changed()` signal — one per keystroke, over every object on every page.
4. §4's **Zoom** combo, **Workspace** drop-down and **Find** field were built
   and disabled, because `actionForControl()` can only adopt an action for a
   button and none of the three is one. The note had claimed the zoom controls
   since `P1` and Find since `P3`.
5. §4's **Studio** split button and **View ▸ Studio** itself were dead: §3
   specifies Studio as a *submenu* with its contents filled in at run time,
   `buildMenus()` disables a submenu with no items, and the window had wired
   `view.studio` as a checkable toggle — which a submenu's action never
   triggers. §11.2's "View ▸ Studio re-adds it" had nothing behind it.
6. §4's **Format Painter** had no action behind it at all (`actionForControl`
   had no entry), and `format.format-painter` was never made checkable
   although `toggleFormatPainter()` has always set a checked state on it.
7. §5's **Text Wrap** mapped to `format.text-wrap`, which is not an id this
   window has — it is `text.text-wrap`. Disabled since `P3`.
8. §5's **Crop** and **Warp** split buttons were disabled with "— P6" in
   their tooltips, and so were the eleven §5 controls that `P6` *did* wire:
   `connectAttributeControls()` enables them and never took the phase tooltip
   off.

All eight are fixed. *Workspace layouts, High-DPI and restore last session*
landed with `P9`.

- [x] Title bar, menu bar: File, Edit, View, Insert, Format, Table, Text, Tools, Arrange, Window, Help (Publish is a File submenu, JAN-1012)
- [x] **Standard** toolbar: new/open/save, print, publish PDF, cut/copy/paste, undo/redo, zoom
      <br>`P1`: built from the specification, and New, Open, Save, Publication Setup, Undo and Redo are live and share the menu's actions. `P3` made Cut, Copy and Paste live for text; `P4` made them live for objects too, in a MIME type of our own that carries the story behind a copied frame and the group a copied shape was in. `P8` brought Print, Preflight, Preview and Publish PDF.
      <br>Section **M** closed the four this note had been claiming without them working: the **zoom** combo (which now also follows the canvas, so it and the status bar's zoom cannot show two different numbers), the **Workspace** drop-down, the **Find** field — the first match anywhere in the publication, turned to and selected, with Edit ▸ Find and Replace still there for replacing — and the **Studio** split button, which is dead if View ▸ Studio is. **Format Painter** had no action behind it and is now the menu's own, checkable, so the tick shows while the painter is loaded.
- [x] **Attributes** toolbar: fill, line, line width/style, filter effects, crop tools (`X9` p. 17)
      <br>`P1`: present, in the specified order, and every control disabled. `P6` wired the appearance run — fill, both line colours, width, style, ends, transparency, shadow, Instant 3D and the object style.
      <br>Section **M** closed the rest: §5's **Crop** split button arms the Square Crop tool and offers the other three (`X5` p. 80), **Warp** arms the Mesh Warp tool and offers §9.29's preset envelopes, and **Text Wrap** was pointing at an action id this window does not have. The eleven controls `P6` did wire were still showing "— P6" in their tooltips, because enabling a control does not take the builder's phase tooltip off it; `tidyToolbarTooltips()` now does, for every toolbar, and the audit test refuses a live control that still claims to be waiting.
- [x] **Arrange** toolbar: align objects, join outlines, group/ungroup, order
      <br>`P4`: every one of its thirteen controls is live and shares the Arrange menu's actions, so the bar and the menu cannot disagree.
- [x] **Publications** toolbar (§3's View ▸ Toolbars names five; §4–§6
      specified three)
      <br>Section **M** specified it — **`docs/UI-SPEC.md` §6.1**, written
      before any code, which is what the note in section M asked for — and
      then built it. It is the one toolbar about *publications* rather than
      about what is on a page: which ones are open, moving between them, and
      the book they form. Hidden by default, because a person with one
      publication open has nothing to switch between; its two stepping buttons
      are disabled rather than inert when there is only one. Close, Properties
      and BookPlus take the File and Tools menus' own actions, and the
      publication list is put in step by Window ▸ Open Publications' own
      rebuild so the menu and the bar cannot fall out of step. Four new icons,
      `pub-*` (`docs/ICONS.md`), taking the set to 402 — 403 since G6's
      eyedropper, and 410 today, the last of them `pic-edit-in-paintcanvas`
      for G8's round trip.
- [x] **Context toolbar** below the standard toolbar that fully swaps contents per active tool and per selection type — this is the backbone of the whole UI
- [x] Vertical **Tools** toolbar, left edge, with flyout groups
- [x] Right-hand **Studio** dock: tabbed, collapsible, detachable, re-dockable, remembered per workspace layout
      <br>`P2`: the three specified groups, their panels and their tab icons are there, and the docks are collapsible, detachable and re-dockable. `P5` added §12's **bottom dock** — Chart Data, Charts and Images — which until then was in the specification and not in the window. Every panel scrolls, so a tall one shrinks with its dock instead of making the three groups overlap each other (JAN-200), and each group opens at the height §11 gives it. `P9` added the three §16.7 **rail
      overlays** — Assets, Gallery and How To — which open over the canvas
      rather than in the dock, because three browsers each wanting 320-420px
      would make a 272px dock too wide for the canvas; and the layout is
      remembered, per the saved workspace layouts above.
      <br>Section **M** audited it and ticked it: **all 22 panels are real
      panels**, which the audit asserts by class rather than by whether a
      control happens to be enabled. It also built **View ▸ Studio**, which
      §3 specifies as a submenu and §11.2 relies on — one checkable item per
      panel, taking its tab away and putting it back *where it was*, plus Show
      All Panels and Hide the Studio. It had been wired as a toggle and so was
      dead, and the Standard toolbar's Studio button with it. The seven panels
      that named themselves `imagesPanel`, `preflightPanel` and so on now
      carry `panel:<id>` like the other fourteen, so "which panel is this" has
      one answer however the panel was made.
      <br>**"detachable" was a word in this box and not a thing on the
      screen**, and JAN-333 is where that was fixed — carrying GRAPHICartist's
      JAN-269 and JAN-270 across, because nothing in this application had them.
      Three separate faults, all three present in the build Jan opened. §12.1's
      float was `QDockWidget::DockWidgetFloatable`, which makes a torn-off
      group a **desktop window**: a Wayland client cannot position one of
      those, so on Jan's Hyprland the panel was tiled beside the publication
      and its title bar could not be dragged a pixel. It is now a frameless
      **child of the canvas area** — for the reason §12.1 records,
      which were already built that way — and the flag is off across the whole
      window. §12.3's collapse had **no control at all**: each group now
      carries a chevron on a title bar of our own, `^` open and `v` shrunk, on
      the one part of the group a collapse leaves on screen. And each group is
      drawn inside a 1px `--border-subtle` edge with a `--surface-sunken`
      trough in the seam, which is a deliberate exception to the flat look's
      "no border" recorded in §12.6 and in `app/src/app/Flat.h`.
      <br>**This box does not rest on the `offscreen` run.** That is the whole
      lesson of JAN-269: the GRAPHICartist tear-off test passed for months
      under `QT_QPA_PLATFORM=offscreen`, where there is no compositor to refuse
      a window position, so the checklist ticked a feature that had never once
      worked on Jan's desk. `tst_window`'s case asserts the one thing
      `offscreen` can usefully say here — that no float is a top-level widget,
      so there is nothing for a compositor to place — and the drag itself was
      driven by hand on the real session.
      <br>**"detachable" no longer means dragged.** JAN-504: Jan cancelled the
      tear-off outright — *"Forget it and stop the 'tear off' feature... just
      leave it at the 'float' icon and implenent the \< icon to move the block
      to the left tab"* — so the Studio's docks carry
      `QDockWidget::NoDockWidgetFeatures` and a press on a group's title bar
      does nothing at all. Detach is the **Float** button, re-dock is the
      float's own **Dock** button, and a group changes column through a new
      `<` / `>` on the same bar. The box stays ticked and all three behaviours
      are still there; what is gone is the gesture, which had never worked on
      his desktop. UI-SPEC §12.2 carries the decision.
- [x] Status bar: cursor position in ruler units, page navigation, zoom controls, snapping toggles
      <br>`P2`: the tool name, the selection size, the current layer, the current master, page navigation, the view mode, the three snapping toggles, the unit picker and the zoom controls, and the layer and master segments click through to the Layers panel and to editing that master.
      <br>Section **M** closed the two that were not: the **cursor position**, which was built and never written to, and now reports the pointer in the publication's unit *and* its scale; and §13's **preflight dot**, which was a disabled label saying "— P8". The dot lights `--ok`, `--warn` or `--danger` from the Preflight panel's last report and goes **dim** when the publication changes, because a check that is out of date is worse than none; clicking it runs one and opens the panel. It deliberately does not run a check of its own — `refreshStatusBar()` is called on every pointer move. The audit also found the panel re-running a whole-publication preflight on every `changed()` signal, which is one per keystroke; it now coalesces them.
- [x] **Hint bar**: one-line contextual help for the hovered control or active tool
- [x] **Tool feedback** — resizing, rotating, shape modifying and table row/column insertion report live values on the object as they change (X9 new feature)
      <br>`P4`: resizing, moving, rotating, shearing, warping and modifying a
      Smart Shape all report their value beside the pointer as they change
      (§13.4's live feedback). Section **M** added the fourth quarter: row and
      column insertion is a *command* rather than a drag, so it reports what
      the grid has **become** the moment it becomes it — "+2 rows · 6 × 3",
      where every other drag's readout appears. Deletion reports the same way,
      with a minus, because the same question is being answered.
      <br>**JAN-375 found this box ticked off a getter.** Every one of those
      gestures did compute its line, and the only places that *read* the line
      were `tst_window`'s assertions and a small box the canvas drew beside the
      pointer — anchored to `QCursor::pos()`, so under the hand holding the
      mouse. The **Hintline**, which is where X9 reports tool feedback and
      where `CanvasView::hint()` already delivered a line, never saw it.
      `CanvasView::feedbackChanged()` now carries it there: a drag **borrows**
      the Hintline for the length of the gesture and gives it back to the
      tool's own hint on release. Whichever of the two spoke last holds the
      line, deliberately rather than by accident: row and column insertion
      reports a *command* and so has no release to clear it, and a readout that
      outranked hints would silence every hint after one of those.
      `tst_hintline` is the reason to believe it — press → move → move →
      release on the real window, with the Hintline
      photographed idle, held and released, and the **pixels** compared, not
      just the string. Reading the getter is exactly the test that let this sit
      dead for four phases.
- [x] Measurement units and publication scale, per publication
      <br>`P1`: the unit is per publication, lives in the status bar, changes the rulers and every readout, and moves nothing on the page. Section **M** landed the **publication scale** beside it: §14.2's Scale field, chosen from the draughtsman's list or typed as a ratio, and a *second lens* in front of the unit — `Units::fromPoints()` and its three siblings take it, so a 1:50 drawing's rulers count in 500mm steps and the status bar, the Transform panel, §9.2's geometry fields and the tool feedback all report the building rather than the paper. Nothing moves when it changes, exactly as with the unit, and the page size and margins stay the paper's because the paper is the paper.
- [x] Rulers (movable origin), ruler guides, dynamic guides, dot grid, snapping, pasteboard around the page
- [x] X9's **multi-page view** — 1 × 2, 2 × 2, 2 × 3, 3 × 3 and a custom grid
      <br>Section **M**: a fourth `CanvasView::ViewMode`, laying out the
      **block** the current page falls in rather than every page of the
      publication — "four pages at a time" is the point of it, and a 100-page
      scroll would be the Pages panel with the wrong zoom. Every page in the
      grid is editable: clicking one makes it current, the way clicking the
      other page of a spread does. §3's View menu has the five grids and
      §9.7's control 10 drops down the same five, so the bar and the menu are
      one set of commands. §13's view-mode run is Page / Spread / Booklet and
      shows **none** of the three while the canvas is in the fourth, rather
      than claiming a mode it is not in.
- [x] Saved workspace layouts; High-DPI crispness at 100/125/150/200%
      <br>`P9`: three built-in arrangements — Default, Typography, Layout — and
      as many of the user's own as they save. A built-in is a **preset the
      window builds** rather than a stored `saveState()` blob, which would stop
      being right the moment a panel was added. Icons render at device
      resolution and every stroke in the set is on a half-integer, which is
      what keeps 12px and 16px crisp at 1.25× and above (`docs/ICONS.md` §5).
- [x] Restore last session on launch
      <br>`P9`: off by default, on in Options ▸ General. The last window out
      writes the list, because one written by each in turn would end up holding
      only the last to close.
- [x] Full keyboard shortcut parity `P9`
      <br>`tst_window::everySpecifiedShortcutIsBoundExactlyOnce` walks the
      specification's whole register, asserts every binding is on its action,
      and asserts **no two commands claim the same keys** — including the Tools
      rail's single-key shortcuts. A conflict is the one fault that cannot be
      noticed by using the application, which is why it is asserted rather
      than tried. The three deliberate departures from convention
      (`Ctrl+L` for Lock, `F9` for Recalculate, `F5`/`F7` carried across) are
      asserted to be the way UI-SPEC §3 says.

### Studio panels

Each has its entry in `docs/UI-SPEC.md` §11.3 and still needs its own test.
The spec documents 22 panels; the nine below are the ones with a parity line
of their own.

| Panel | Phase | What it is for |
| --- | --- | --- |
| Pages | P2 | page thumbnails, add/remove/reorder, master assignment |
| Layers | P2 | per-page layers, order, lock, hide |
| Transform | P4 | numeric position, size, rotation, shear — and guide position (X9 new) |
| Align | P4 | align and distribute |
| Colour | P6 | fill / line / text colour, colour models |
| Swatches | P6 | palettes, publication palette, gradient and bitmap fills |
| Styles | P6 | object styles: effects, glows, shadows, textures, materials |
| Text Styles | P3 | paragraph and character styles |
| Fonts | P3 | installed fonts, recent, favourites, in-situ preview on hover |
| Character / Paragraph | P3 | full text property control |
| Assets | P9 | asset browser: pictures, graphics, backgrounds, frames, styles — a tab of §11.1's left-hand group 4 (§16.7) |
| Images | P5 | every picture in the publication: relink, embed, extract, report |
| Gallery | P9 | ready-made logos, flashes, picture frames — a tab of group 4 |
| How To | P9 | task-oriented help feed, with a Do It that runs the command — a tab of group 4 |
| Story | P3 | the bottom dock's WritePlus row: the story under the caret as one flowing column, and the way to §14.5 (JAN-683) |

## B. Tools toolbar — complete tool list

Taken from the guides' tool references. Each needs its own context toolbar;
all of them have one in `docs/UI-SPEC.md` §9, and `tools/specgen` fails the
build if a row here stops resolving to a Tools-rail slot or a context toolbar.

| Tool | Phase | Notes |
| --- | --- | --- |
| Pointer | P1 | select, move, scale; multi-select; smart proportional sizing |
| Rotate | P4 | rotate + shear, custom centre of rotation |
| Pan | P1 | |
| Zoom | P1 | click in, Shift-click out, drag a region |
| **Guide** | P2 | X9's selectable guides: move, duplicate, copy/paste to another page, distribute or delete several guides at once (X9 new feature) |
| Artistic Text | P3 | scales as artwork when resized |
| Frame Text (Creative Frame Text) | P3 | the story container; links to other frames |
| Text on a Path | P3 | `X5` p. 114 |
| Table | P7 | |
| Calendar | P7 | |
| Chart | P7 | |
| Picture Frame | P5 | an empty frame a picture is later dropped into |
| Picture | P5 | place a picture directly |
| Square Crop / Irregular Crop | P5 | crop and clip to shape |
| Pencil | P4 | freehand with curve fitting |
| Pen | P4 | Bézier, click/drag segments |
| Straight Line | P4 | |
| QuickShapes flyout → **Smart Shapes** | P4 | parametric shapes with slider handles |
| Node / Curve edit | P4 | sharp/smooth/symmetric nodes, add/delete, join, break, close |
| Fill | P6 | drag on-canvas gradient handles |
| Transparency | P6 | the same gradient types applied to opacity |
| Shadow | P6 | on-canvas drop-shadow handles, basic and skewed |
| Mesh Warp | P4 | perspective, slant and bulge envelopes |
| Connector | P7 | links shapes; links survive repositioning |
| Hyperlink | P8 | landed in section **M**: click an object to give it a link (§9.32) |
| QR Code | P5 | X9 new feature |

`P1` landed Pointer, Pan and Zoom; `P2` the Guide tool; `P3` Artistic Text,
Frame Text and Text on a Path. `P4` landed the Rotate tool, the Lasso, the
Pencil, the Pen, the Straight Line, the 24 Smart Shapes, node and curve
editing and Mesh Warp. **`P5` landed Picture Frame with all fourteen of its
shapes, Picture, Square Crop, Irregular Crop and QR Code** — eighteen of the
twenty-six rows above have now landed, and the eight that have not are on the
rail, disabled, each saying the phase that brings it. A tool's own context
toolbar landed with it. The eight still owed were Table, Chart, Calendar and
Connector (`P7`), Fill, Transparency and Shadow (`P6`), and Hyperlink
(`P8`) — **all twenty-six have landed now**, Hyperlink last, in section
**M**.

Rows and rail slots are not the same count: the rail is 19 slots because
eight of them are flyouts, and Smart Shapes alone holds 24 members. Text on a
Path is a row of its own here and reached through the Artistic Text tool's
context toolbar, which is where `P3` put it.

## C. Getting started and the publication `P1`

- [x] New publication from a page setup: paper size, orientation, margins, bleed, facing pages / spreads
      <br>`P2`: Publication Setup has the publication type, the stock sizes
      for each, orientation, facing and dual master pages, the margins and the
      bleed — and the page-size and orientation controls are on the Pages
      context toolbar too. `P9` added the setup step **before** the
      publication: the Startup Assistant's New Publication route, which is
      where X9 puts it. Ticked.
- [x] **Auto-imposition** setups (`X5` p. 33): small publications (business cards, labels), folded (booklets, greetings cards), large (banners, posters) — with the imposition honoured at print time
      <br>`P2`: the setups are there and the imposition is computed and previewed
      — booklets and books (side and top fold), N-up and step-and-repeat for
      cards and labels, tiling for banners and posters, and panels for folded
      leaflets, over a stock table of paper sizes, Avery label codes, card and
      leaflet types. A 32-page booklet imposes to 8 sheets in the right order
      (`app/tests/tst_imposition.cpp`) and View ▸ Booklet View shows it.
      <br>`P8` made printing honour it: `Out::sheets()` imposes the
      publication, `Out::paintSheet()` places and turns each page on the
      sheet, and the printer path is those two functions and no third one —
      so a 32-page booklet prints as sixteen sides of eight sheets
      (`tst_publish::aThirtyTwoPageBookletPrintsSixteenSidesOfEightSheets`).
      <br>**JAN-224** finished the other half of the line, which was
      *choosing* an imposition at print time. `X5` p. 249 is explicit that a
      publication set up as plain pages can still be imposed, and §14.27's
      Imposition toolbar names the setups: Standard, Book, Booklet, N-up,
      Tiled, Gatefold, Z-fold, Business card, Label — now a table in
      `Doc::Impose::printPresets()` that the toolbar and the Print dialog's
      Layout tab both build themselves out of, with the sheet to impose onto
      and the options each setup uses (the grid, the gutters, the part-used
      label sheet, the tile overlap). A card or a label sheet works its own
      grid out from the paper (`gridThatFits()`), so nobody types 2 × 5; an
      imposition that will not fit says why instead of printing nothing
      (`Out::impositionError()`). Driven in the running window by
      `tst_window::thePrintPreviewIsAModeWithItsOwnToolbars`, and on paper by
      `tst_publish::plainPagesAreGangedUpOntoTheSheetChosenAtPrintTime` and
      `aPosterIsTiledOntoTheSheetChosenAtPrintTime`, which count the ink in
      each region of the imposed sheet. Ticked.
- [x] Open, save, Save As; recent file history
- [x] **Save a publication as a template**
      <br>`P9`: a template is a `.pagc` in the session data directory and
      nothing else, so it opens, edits and re-saves with no second format —
      and the Startup Assistant's Templates route offers it under Saved from a
      Publication. *My Templates* is the route next door, and a folder of the
      user's own (JAN-285): two things under one name is how a person comes to
      look in the wrong one.
- [x] **A folder of your own on the Startup Assistant** — the Python
      PAGEdesigner's **My Templates** route (`pagecreator.py:9830`), which Jan
      asked for back on JAN-285
      <br>`P9`: one preference, `templatesFolder` — the name the Python
      application wrote, so the swap carries it with no migration — and one
      route beside Templates, Learn and News. Unset, missing and empty each
      get a sentence rather than an empty list: he keeps his libraries on an
      external drive, and a folder on an unplugged drive must read as *absent*
      and not as *empty*. What it offers out of the folder is **his own folder
      tree**, not one flat heading per folder: measured on his real library,
      the 713 sit in 98 folders across four depths and three of those folders
      are called `0-10`, `18-21` and `30-80`, so the last folder alone is not
      a heading a person can use. Driven by
      `tst_window::myTemplatesSaysSomethingUsefulInAllFourStates`,
      `hisOwnFoldersShowAsFoldersAndNotAsOneFlatHeading` and
      `aTemplateFromTheUsersOwnFolderBecomesANewPublication`, with the walk
      itself under `tst_assets::theChainIsEveryFolderHeFiledItUnderAndNotJustTheLast`.
      Ticked.
- [x] Updating and saving defaults — object defaults set from a selected object (`X9` p. 20)
      <br>`P9`: Tools ▸ Update Object Default takes the selected object's
      *appearance* — a default that carried the box and the words would make
      every new shape a copy of this one. Save Defaults promotes it, and the
      page setup with it, to what a new publication starts as.
- [x] Autosave and crash recovery
      <br>`P9`: a recovery copy is a `.pagc` and nothing else, so recovering is
      opening; a sidecar carries what it is and when, because a hashed file
      name cannot say. A clean close and a save both take it away — the copy
      exists for the run that does not get there. The dialog offers every copy,
      ticks the ones newer than their originals, and never chooses for you.
- [x] Multiple publications open at once, Window menu
- [x] Our own document format, versioned, with a written schema in `docs/FORMATS.md`
- [x] Open a Serif **`.ppp`** publication: read-only on the original, imported onto a new unsaved publication (see `docs/CLEAN-ROOM.md`)
      <br>JAN-251 closed the two things the tick was covering for: a picture the
      publication only **names**, which Serif linked out of its own install tree
      and kept nothing but the path for, now resolves through
      `serif.themeassets` against a copy of that tree and is counted and
      reported; and a Serif metafile (`.smf`) — a display list, not a picture
      format — now comes across as SVG with the publication's scheme colours in
      it. The copy of the install tree **ships**: `assets/theme-assets/`,
      fourteen files, the one named exception to "no Serif content ships"
      (`docs/THIRD-PARTY.md` §2.2), so the tick does not depend on which
      machine the import runs on. Only `webplus-x8` is in it, so the 27
      templates that name `PagePlus\X4` paths still come in named and undrawn
      until that media is mined (JAN-273). `docs/FORMATS.md` §4.3.
- [x] Place / import a **PDF** as publication content, and **PDF pass-through** for a placed PDF (X9 new feature)
      <br>`P1`: Insert ▸ Place PDF places a page of a PDF at its true size and the
      canvas renders it — driven from the running window since section **M**,
      file chooser and all
      (`tst_window::insertPlacePdfPutsAPdfPageOnThePageAtItsTrueSize`, which
      also counts the placed page's own ink on the canvas).
      <br>Section **M** landed **pass-through** (`docs/FORMATS.md` §5.1): the
      source page becomes a Form XObject in the exported PDF, its content and
      the transitive closure of its resources copied in, every stream but the
      content **byte for byte with its filters on** — a JPEG in the source is
      the same JPEG out. Qt could not do it, so `app/src/out/PdfRead.cpp` is a
      PDF *reader*: a lexer, a cross-reference table of both kinds — the
      classic `xref` and the 1.5 stream, with object streams and the hybrid
      `/XRefStm` — and a page tree walk that resolves what a page inherits.
      The form lands in **paint order**, so a placed PDF with a caption over
      it comes out with the caption over it. It falls back to the raster
      rather than being wrong: an object that is cropped, warped, faded or
      filtered, or a source this build cannot decode, is drawn the way `P1`
      drew it and the export says which in its warnings. Off for the five
      **PDF/X** profiles, because copying an arbitrary PDF's objects into a
      file that claims a conformance is copying claims nobody has checked.
- [x] Import word-processor text: RTF, DOCX, ODT, plain text
      <br>`P3`: Insert ▸ **Text File** reads plain text — UTF-8 or the local
      encoding, whichever the file actually is — and **RTF**, unwrapped to its
      words. It goes into the frame being edited, or into a new frame inside
      the margins which AutoFlow then fills.
      <br>Section **M** added **DOCX** and **ODT**, and the decision the note
      here used to ask for turned out to have been made already: `out/Zip.cpp`
      has *read* a ZIP's central directory and inflated its entries since `P8`
      put the Canva bridge's `.pptx` import through it, so neither needed a
      dependency. Both are the **words**, in paragraphs, which is the same
      bargain the RTF reader strikes: a word processor's styles, numbering and
      sections are a model of their own and reading one in properly is a
      different job from reading the manuscript in. Namespaces are ignored on
      purpose — a `.docx` from Word, from LibreOffice and from Pages prefixes
      differently and all three mean `w:p` — and whole subtrees that are not
      text are skipped, because DOCX keeps its tab **stops** in
      `w:pPr/w:tabs/w:tab` and they would otherwise read as tab characters in
      the manuscript.

## D. Pages `P2`

Landed by JAN-168. `app/src/doc/Imposition.{h,cpp}` is the page-order
arithmetic, `app/src/doc/Snapping.{h,cpp}` the snapping model, and
`app/src/ui/{PagesPanel,LayersPanel,Dialogs,Render}.cpp` the surfaces.

- [x] Setting up a publication: size, orientation, margins, bleed, row/column guides
- [x] Adding, removing, duplicating and rearranging pages; drag-to-reorder in the Pages panel
- [x] **Master pages**: multiple masters per publication, assign to one page or to many at once
- [x] **Named** master pages, and swap-out / add-additional master across several pages in one operation (X9 new feature)
- [x] Master page objects editable only on the master; promote repeated page objects to a master
- [x] **Layers** per page: create, reorder, lock, hide, move objects between layers; each object and group listed under its layer, front to back, and selected on the page with a click (X5 p. 48; JAN-1045)
- [x] Guides: ruler guides, sticky guides (snapped objects follow the guide), dynamic guides
- [x] Ruler guides viewable independently of margin, row/column and bleed guides (X9 new feature)
- [x] **Clean Design**: one button that hides the margins and all the guides together, and brings back the ones that were showing
      <br>Found by [JAN-804](/JAN/issues/JAN-804) in the captions of
      `6d1h64D-Uq4` — "clean design is switched on and we can see this on the
      standard toolbar where the button is highlighted" — against eleven
      separate toggles here and nothing combining them. It is §4 control 19 and
      View ▸ Clean Design, one action on two surfaces, over §13.3's four kinds
      of layout guide. It **saves and restores the set** rather than turning all
      four on afterwards, so a publication with no bleed does not acquire bleed
      guides by having been tidied; and showing one of the four by hand
      switches it off, because a lit button over a page that is drawing guides
      again is the kind of control this tree calls a lie.
      `tst_window::pages/ViewMenuRow::cleanDesignHidesTheGuidesTogetherAndPutsBackWhatWasShowing`.
- [x] **Position a guide from the Transform panel** (X9 new feature: "for precision
      placement, use the Transform tab to position guides")
      <br>`TransformPanel`'s guide field — `app/src/ui/ObjectPanels.cpp` reads
      `CanvasView::guideSelection()`, refreshes from the selected guide in the
      publication's unit and scale, and on `editingFinished` moves *every* selected
      guide inside one `UndoStack` entry. It is the same measurement as §9.8's
      Position spin, reached from §11.3's panel rather than from the Guide tool's
      own context bar, and it answers to the guide selection and not to the object
      selection the rest of that panel reads.
      `tst_window::objects-transform/TransformPanelRow::theTransformPanelPositionsTheSelectedGuides`
      drives it in **centimetres at 1:50**, because in the default millimetres at
      full size a conversion that had dropped the unit or the publication scale
      would still read right; and it presses undo **once** over a two-guide move,
      which is the half a field like this gets wrong.
      <br>Found by [JAN-596](/JAN/issues/JAN-596) auditing this document against X9's
      own new-features list (guide p. 4-6) rather than against itself — this was the
      only one of X9's sixteen with no line here, and the reason it had none is that
      it was *done*, which is the one case a checklist cannot catch. It was then the
      last unticked box on this list, because the rule at the top is that a box is
      ticked by a test and not by the source, and the behaviour was built with
      nothing driving it. [JAN-971](/JAN/issues/JAN-971) wrote the test, and the
      tick came with it.
- [x] Dot grid; snap to grid, guides, margins and objects
- **Not built: X9's Ruler Guides dialog, and the guide *pattern* typed into
  it.** `6d1h64D-Uq4`'s last third types five positions a centimetre apart into
  one dialog with separate horizontal and vertical sections. That dialog is not
  here and is not planned, because the thing it is used for is already shorter
  without it. §9.8's Guide bar gives a numeric **Position** spin in ruler units,
  New Horizontal and New Vertical Guide, Duplicate Guide, and **Space Evenly**
  over three or more selected guides — so five guides a centimetre apart is
  five guides pulled off the ruler roughly, **two** typed positions and one
  button, against five typed positions and five Adds in X9. Equally spaced
  guides are the case the pattern exists for, and `distributeGuides()` does it
  per axis, which is what X9's two sections amount to.
  <br>*Roughly* is load-bearing and is stated rather than glossed:
  `Publication::distributeGuides()` spaces a set **between its own outermost
  two**, so the two positions that get typed have to be the ends — which they
  are when the guides were dragged into the band they are wanted in, and that
  is how a guide gets onto a page. Guides all still sitting where New Guide put
  them, down the middle of the page, are *not* that case, and there the saving
  is nil.
  <br>Looked at and declined on [JAN-804](/JAN/issues/JAN-804) rather than left
  out by nobody having looked, which is what that card asked for — and the walk
  is driven rather than asserted from the source, because "we already have
  that" is the claim a checklist is worst at:
  `tst_window::pages/GuideRow::theGuideBarPlacesAndSpacesGuidesWithoutADialog`.
  What would reopen it is a *different* complaint from the one the caption
  makes — guides at positions that are **not** evenly spaced, typed in one go —
  and that is a dialog, not a missing capability.
- [x] **Page numbering**: fields, sections, restart numbering, formats; headers and footers
- [x] Navigating pages: first/previous/next/last, go-to-page, page/spread view, facing pages
- [x] Booklet / imposed preview of the page order

## E. Text `P3`

Landed by JAN-169. The module is **`app/src/text/`** — the story, the styles,
the flow, hyphenation, spelling, find and replace, text on a path and the font
catalogue — with **`app/src/doc/TextFlow.cpp`** as the only code that knows
both the text and the publication, **`app/src/ui/TextEditor.cpp`** as the
caret, and **`app/src/ui/TextPanels.cpp`** and **`TextDialogs.cpp`** as the
surfaces. `app/tests/tst_text.cpp` drives the model and the flow;
`app/tests/window/` drives the window.

The flow is a **pure function** of the document: it measures at a fixed
internal oversample rather than at the screen's resolution, so the same
publication gives the same line breaks on any machine, in a thumbnail, and in
a headless test. That is what makes "no reflow drift on reopen" an assertion
rather than a hope, and it is asserted —
`tst_window::aHundredPageBookFlowsAndReopensIdentically` lays out a hundred
pages, saves, reopens, and compares every line's start and baseline.

- [x] **Text frames**: create, position, rotate, resize; frame margins and inset
- [x] **Multi-column** frames with gutter and column balancing
- [x] **Flowing text through frames**; the story as a model separate from the frames that show it
- [x] **Linking text frames**: link, unlink, reflow on edit, the overflow indicator
- [x] **AutoFlow** — fill a chain of frames in one operation
- [x] **Auto-flowing text frames**: frames and pages are created or removed as content grows or shrinks, word-processor style (X9 new feature)
- [x] **Fitting text to frames**: autofit, shrink-on-overflow, scale-to-fit
- [x] **Artistic text** — scales as artwork; takes fills, transparency and effects
      <br>`P3`: it scales as artwork, it is set from the story model like
      everything else, and it takes a fill. `P6` landed transparency and
      filter effects for every object, and section **M** ticked the line by
      driving them on artistic text specifically —
      `tst_window::artisticTextTakesAFillTransparencyAndEffects` sets the fill,
      fades it with the Transparency panel's gradient and **counts the ink on
      the canvas** before and after, adds an Outer Glow from Format ▸ Filter
      Effects, and reopens the saved file with both still on it.
- [x] **Text on a path**, with intelligent text fitting
- [x] **Footnotes and endnotes** — §14.43: a mark at the caret, the note at the
      foot of the page **the mark lands on**, and it moves with the mark when
      the text reflows. Numbering continuous, per page or per section; digits,
      roman, letters or the `*` `†` `‡` `§` `¶` sequence; a separator rule above
      the note area, which is styled by the `Footnote Text` and `Endnote Text`
      paragraph styles. Endnotes collect after the story.
      <br>JAN-701, off the forum register's §1a — *"has still failed to produce
      a solution for footnotes/endnotes and cannot match the convenience of
      PagePlus's WritePlus"*, and another user who has run **1,000+ real
      footnotes** through one project.
      <br>This is a **layout** feature and not a text-model one, and the hard
      part is one sentence long: **the height of a column depends on which notes
      landed in it, and which notes landed in it depends on where the column
      broke.** So `run()`'s column body is now `Flow::layoutColumn()`, lifted
      out whole so that a column can be laid *again* with a shorter bottom —
      lay it, see which marks broke in, reserve their notes, lay it again. It
      terminates without a guard: the reserve only ever grows, and a taller
      reserve can only take lines *off* a column, so the mark set shrinks
      monotonically and is bounded by the note count. Reserving a fixed slab, or
      room for every note in the story, would both be wrong on the first page
      that has no notes — and `tst_text::aPageWithNoNotesGivesUpNoRoom` is the
      assertion that they are not what happens.
      <br>A note carries **no number**. It carries an identity, a kind and its
      own paragraphs, and the number is derived by a pass over the flow, because
      under per-page numbering the number is a function of where the mark landed
      and a model that stored it would be storing a conclusion it cannot keep
      true. `Text::noteScopeKey()` is the whole extension point: `PerChapter` is
      already a value in the enum and answers like Continuous, so the book
      facility adds a case and not a file-format change.
      <br>The note's text is a story in miniature laid out by the same
      `Text::layout()` — real styles, real hyphenation, real line breaking, no
      second engine and no note-text renderer — and the lines come back as
      ordinary `Text::Line`s in page coordinates, so `Render::paintLine()` draws
      them and the canvas, the PDF, the print job, the EPS and the page
      thumbnail carry notes without any of them knowing notes exist. In the PDF
      a reference mark is a live link wherever its note is not on the mark's own
      page.
      <br>`tst_text::theNoteMovesWithTheMarkWhenTheTextReflows` edits a paragraph
      *above* a mark and asserts the note changed page, which is the whole
      feature in one case; `aThousandFootnotesLayOutWithoutAStall` runs the
      register's own number — **1,000 footnotes over 400 pages in 3.1 s**,
      numbered 1 to 1,000 with no gap and no repeat, every note on its own
      mark's page, and no body line inside a strip its notes asked for.
- [x] Editing on the page: caret, selection, drag-and-drop text, Find and Replace
- [x] **The Story Editor** (WritePlus) — §14.5: the whole story as flowing text,
      independent of the frames showing it
      <br>JAN-683, off the Serif forum register's top row. A story split across
      five linked frames on four pages is one piece of writing, and §14.5 had
      been a **specified row with nothing behind it** since `P3`: what Edit
      Story opened was a `QPlainTextEdit` holding `Story::plainText()`, which
      is not flowing text, shows no style, and — because writing a change back
      `flatten()`ed the runs of every paragraph the person had touched — threw
      away the local character formatting of the paragraph around a corrected
      word. Lossy, and the opposite of the row.
      <br>What it is now costs one new idea and no second text engine.
      `Text::layout()` is a pure function of (story, frame rectangles,
      options), so "independent of the frames showing it" is the **same call
      with one synthetic column** the height of the whole story in place of the
      publication's chain — same line breaking, same hyphenation, same styles,
      same fonts, measured at the same fixed oversample. The caret is the page's
      own: `TextEditorHost` is the seam, seven questions wide, and the galley
      and the canvas answer it differently and share everything else, so typing,
      selection, AutoCorrect, the clipboard, the styles and the undo merging are
      one implementation rather than two that drift.
      <br>Nothing is written back on close, because nothing was held back:
      every keystroke goes through `Doc::Publication::setStory()`, the canvas
      repaints on `changed()`, and the linked frames reflow live. The bottom
      dock's **Story** panel is the same galley — §2.2's token note has said
      since `P1` that the dock hosts "the WritePlus preview" and this is it,
      the same widget and not a second one, because a preview that broke its
      lines somewhere else would be a third answer to where a word breaks.
      <br>`tst_window::theStoryEditorShowsOneStoryWhateverFramesShowIt` opens it
      on a story flowing through three linked frames across two pages, asserts
      the galley holds **one** column where the page holds three frames and
      that every paragraph is in it, types into the middle of it, and checks
      the **third frame's** text changed on the page — which is the round trip
      and the reflow in one assertion.
- [x] Text properties: font, size, weight, colour, case, tracking, **GPOS kerning** (X9 new feature), baseline shift, scale
- [x] **OpenType features** — Format ▸ OpenType Features, §9.12's control 27
      <br>Section **M**. A `features` field on `Text::CharFormat`, applied in
      `ResolvedChar::font()` through Qt 6.7's `QFont::setFeature` — which is
      the one place a font is built for story text, so the layout **measures**
      the text it draws. Which features a font offers is a question about its
      GSUB and GPOS tables that Qt does not answer, so
      `Text::featuresOffered()` answers it the way a person would: set each
      feature on and off over a sample the feature would change, and see
      whether the face draws anything differently. A face that does not
      implement small caps draws the sample identically either way and is
      reported as not offering them, which is a true answer to the question
      the menu is really asking. The table is `X5` p. 128's list and
      deliberately **omits `kern`**: GPOS kerning has a control of its own,
      and one property set from two places disagrees with itself. Built
      against a Qt older than 6.7 the submenu says so rather than offering
      features that would do nothing.
- [x] Paragraph properties: alignment, indents, space before/after, line spacing, keeps, widow/orphan control, hyphenation
- [x] X9's **spacing options**: suppress spacing between paragraphs of the same style; remove suppression of "space before" at the start of a frame/column; combine "space after" and "space before" between adjacent paragraphs (X9 new feature)
- [x] **Baseline grid**, and lock-to-baseline
- [x] **Text styles**: paragraph and character styles, based-on chains, update-from-selection
- [x] **Text wrap** around objects, with the crop outline and the wrap outline kept separate, and the wrap outline editable
- [x] **Anchored objects**: anchor pictures, shapes, tables, artistic text and nested frames into text, with horizontal/vertical positioning relative to the anchor, column, frame, margin or page
- [x] Bulleted and numbered lists, multi-level schemes, list formats in text styles
- [x] **Format Painter**, copying object formatting *and* text formatting (X9 new feature)
- [x] **Convert frame text to table** by detected delimiter (comma, tab, …) (X9 new feature)
      <br>`P7` landed `Content::detectDelimiter()`, the conversion and both
      menu routes — Table ▸ Convert Text to Table and Tools ▸ Convert to ▸
      Table — and section **M** ticked the line by driving them:
      `tst_window::frameTextConvertsToATableAtTheDetectedDelimiter` asserts
      the dialog **arrives with the delimiter the text actually uses**, that
      Columns is live only for a paragraph list (every other separator already
      says where a row ends), and that the conversion is one undo entry that
      gives the frame back.
- [x] Insert: cross-references, user details, variables, special characters, date/time
      <br>`P3` landed the eight **special characters** and the column, frame
      and page breaks beside them; `P7` the contents list a cross-reference
      points into. `P9` landed the rest: **cross-references** by page with four
      wordings, the twelve **user details** §14.12 collects, the publication's
      own **variables** — which beat a global detail of the same name, because
      a variable set in the job is set deliberately — **date and time** in ten
      formats with the option of a field that re-reads the clock, and a
      **Symbol** map over the eight Unicode blocks a page-layout application
      actually reaches for.
- [x] **Spell check** and **hyphenation** via **Hunspell** dictionaries, cross-language (X9 new feature); spell-as-you-type, auto-correct
      <br>Both read the system's dictionaries and neither ships one
      (`docs/STACK.md`). With none installed, hyphenation hyphenates nothing
      and the Hyphenation dialog names every directory it looked in; spell
      check says it has no dictionary rather than passing everything. The
      hyphenation algorithm is Liang's, implemented over the Hunspell family's
      `hyph_*.dic` pattern files rather than linked, so it is deterministic and
      testable with no dictionary present.
- [x] Font substitution when a publication names a font that is not installed
- [x] Fonts panel: installed set, recently used, favourites, hover for in-situ preview, swap-all-instances

## F. Tables, charts and calendars `P7`

- [x] **Tables**: preset formats, custom AutoFormats (savable), insert/delete rows and columns, merge/split cells, cell borders and fills
- [x] Table context toolbar: sort data, format cells, spreadsheet **functions** and calculations
- [x] **Charts** from table data: the chart types X9 offers, axis and legend control, live update from the table
- [x] **Calendars**: month-to-view, table-based, year update, public holidays
- [x] **Event Manager**: events stored as **iCalendar** files, event *types* (business, personal, world) each colour-coded and switchable per publication; import any `.ics`; export events (X9 new feature)
- [x] **Mail and Photo Merge**: read from CSV, HTML tables, database files, ODBC; merge to print or to separate publications; labels and letters
- [x] QR code fields in a mail merge (X9 new feature)
- [x] **Table of contents** and **index** generation, and update-in-place
- [x] **Connectors** for organisation charts and family trees; links maintained when shapes move
- [x] **BookPlus**: treat separate publications as chapters, shared styles and palettes, book-wide numbering, book-wide TOC/index, output to print and PDF `P9`
      <br>§14.25. A book is a **list of publications** and the two decisions
      about them, saved as `.pagb` — deliberately not a container, because a
      chapter is a file somebody is still editing and copying it into a book
      would make two of it.

## G. Pictures `P5`

Landed by JAN-171. The model is **`app/src/pic/`** — `ImageStore.{h,cpp}` is
the format table, the reader and the decoded-picture cache, `Picture.{h,cpp}`
is where a picture sits in its frame, `PhotoFilter.{h,cpp}` the filter stack,
`Cutout.{h,cpp}` the background removal, `Mask.{h,cpp}` the brush both of them
use, `QrCode.{h,cpp}` the encoder and the seven content types, and
`PictureLibrary.{h,cpp}` the shared `just a...` folders, and
`JaiRender.{h,cpp}` the one picture this application does not read itself — a
GRAPHICartist drawing, rendered by GRAPHICartist. `doc/Pictures.cpp` is
Publication's third half: placing, embedding, relinking, updating, the report
and AutoFlow. The surfaces are **`app/src/ui/CanvasPictures.cpp`** (the two
crop tools and panning within a frame), **`PictureDialogs.cpp`** (§14.7,
§14.15, §14.16, §14.17 and the library picker), **`ImagesPanel.cpp`** and
**`MainWindowPictures.cpp`** (the menu items and §9.16–§9.20).
`app/tests/tst_pictures.cpp` drives the model and `tst_window` the running
window.

- [x] **Picture frames**: place an empty frame, drop a picture in, pan/zoom/scale within the frame
- [x] AutoFlow pictures into a sequence of frames
- [x] Import: PNG, JPEG, TIFF, BMP, GIF, **WebP** (import *and* export — X9 new feature), SVG, PDF, PSD, camera RAW
- [x] Embed or link a placed picture; relink, update and the embedded/linked report
- [x] **Place a DrawPlus X8 design as its project file**, embedded or linked, updating without re-import (X9 new feature) — our equivalent is **just a... GRAPHICartist**'s `.jai`, not `.dpp`. *A helper process, not a second renderer: `graphicartist --export page.svg drawing.jai`, placed as a linked picture (`docs/FORMATS.md` §6, `pic/JaiRender.cpp`, `tst_jai`). SVG, so a vector design stays vector, and measured off the exported `viewBox` at 96 dpi. The export command itself was [JAN-215](/JAN/issues/JAN-215), on GRAPHICartist's board where it belonged; this side is [JAN-207](/JAN/issues/JAN-207). Effects SVG cannot express are left out by that exporter and named by it — `docs/FORMATS.md` §6.4.*
- [x] **Cropping**: square crop, irregular crop, crop to shape; crop outline separate from wrap outline; Shift-drag a selected picture's handle with the Pointer to crop it ([JAN-1105](/JAN/issues/JAN-1105)); crop to the marching ants with Arrange ▸ Crop to Selection ([JAN-1066](/JAN/issues/JAN-1066)); a crop hides what it cuts off and never squashes the picture ([JAN-1049](/JAN/issues/JAN-1049))
- [x] **Cutout** (PagePlus's Image Cutout Studio): brush to keep or discard, uniform-background removal, feather and matte; keep the object Magic Grab found (JAN-1093)
- [x] **Photo Filters** (PhotoLab): non-destructive adjustment and effect filters — brightness, contrast, levels, curves, hue/saturation with colourise, white balance, red-eye, Face Retouch (skin smoothed, its edges kept, JAN-1094), plus creative/artistic effects and Auto Focus (the background behind the subject a local MobileSAM finds blurred, JAN-1094); brush-based masking to apply a filter to part of a picture; savable favourite filter combinations
- [x] Retouching: straighten, crop, red-eye, spot repair, Magic Eraser (brush over something and it is filled in by a local model, JAN-1090), Magic Expand (the photo grown past its edges by the same model, JAN-1091), Upscale (two or four times bigger and sharper by a local Real-ESRGAN, JAN-1092), Magic Grab (click on something to lift it out as a picture of its own, the hole filled in, by a local MobileSAM, JAN-1093)
- [x] Image adjustments on the context toolbar for the common cases
- [x] **Auto Levels and Auto Contrast** on the picture context toolbar, one click each
      <br>Found by [JAN-804](/JAN/issues/JAN-804) in the captions of
      `XwASjhI7g8I` — "use the controls on this toolbar to increase and
      decrease brightness and to apply auto levels, auto contrast adjustments"
      — against a bar that had the two sliders and no one-click anything. Both
      write a **`Levels` filter** into the stack §14.16 edits rather than a
      second, parallel adjustment: one undo entry, and three numbers to go back
      and change afterwards. The measurement is taken from the picture's own
      pixels with the stack applied *except* its Levels filter, and the new
      filter replaces that one — so clicking twice is the same answer twice and
      not a stretch of an already-stretched picture. Black and white come from
      the 0.5% clip points of the luminance histogram over the **opaque** pixels
      only, because one blown highlight is enough to make an outright-extremes
      stretch the identity and a straightened picture's transparent corners
      would otherwise set the black point.
      <br>Auto Levels sets black point, white point *and* gamma; Auto Contrast
      sets the two end points and leaves gamma at 1. That is the whole
      difference between them, and it is the whole difference a single tone
      curve can carry: `FilterKind::Levels` applies one LUT to all three
      channels, so the per-channel stretch that would also take out a colour
      cast is **not** expressible — it needs a three-channel Levels filter that
      an already-written `.pagc` would still have to read. Named here rather
      than left as a surprise.
      `tst_window::pictures/PictureToolRow::autoLevelsAndAutoContrastSetTheLevelsFilterFromThePicture`.
- [x] **QR codes**: text, URL, email, telephone, SMS, VCard, VEvent (X9 new feature)
- [x] Export any object or selection as a picture

## H. Colour, fills, transparency and effects `P6`

Landed by JAN-172, and it is the section with a **design** in it rather than a
feature list: Qt's `QColor` is three 8-bit channels and this is a print
application, so the whole of this section rests on a colour pipeline that
carries CMYK and spot values losslessly from entry to separation with RGB as a
display-time projection only.

**`app/src/colour/`** is that pipeline — `Colour.{h,cpp}` the value and its
spaces, `Palette.{h,cpp}` the spot inks and the publication palette,
`Scheme.{h,cpp}` the five numbered slots, `Pipeline.{h,cpp}` the two ends
(`display()` to a QColor, `separate()` to coverage per plate) and
`Cms.{h,cpp}` ICC through LittleCMS. **`colour/Fill.{h,cpp}`** is fills,
transparency, strokes and photo borders; **`doc/Effects.{h,cpp}`** the sixteen
2D effects and the 3D surface; **`doc/ObjectStyle.{h,cpp}`** the named styles;
**`doc/Colours.cpp`** Publication's colour half. The surfaces are
**`ui/Paint.cpp`** (fills, strokes, endings and borders as brushes and pens),
**`ui/Filters.cpp`** (the effect stack and the lit 3D surface),
**`ui/CanvasColour.cpp`** (the Fill, Transparency and Shadow tools and their
on-canvas handles), **`ui/ColourPanels.cpp`** (the six panels),
**`ui/ColourDialogs.cpp`** (the nine dialogs) and
**`ui/MainWindowColour.cpp`** (the menus, the Attributes bar and §9.26–§9.34).
`app/tests/tst_colour.cpp` drives the model and the renderer and
`tst_window` the running window; `docs/FORMATS.md` §2.6 and §2.7 are the
schema, and the format version went to 3 because of it.

- [x] Solid fills: line and fill colour, RGB / **CMYK** / HSL / greyscale, tints
      <br>A colour is stored **in the space it was authored in** and converted
      nowhere on the way to a plate. `Ink::Colour` holds the space and its own
      channels; a tint is part of the colour and is applied in that space, so
      a tinted CMYK colour is still CMYK. Registration is its own space rather
      than four 100s that something might helpfully convert.
- [x] **Spot colours**, and the publication palette that collects every colour used
      <br>A spot colour is a *reference*: the ink's definition lives once in
      the palette and the object holds its name and a tint, which is what
      makes "40% of House Gold" survive a save and separate onto one plate. An
      ink the palette has lost still separates — losing a swatch must not lose
      a plate. No third-party ink book is shipped (docs/FORMATS.md §2.6).
- [x] **Replace colour** across the publication
      <br>`Publication::replaceColour()` walks every object on every page and
      master, every text run, the named text styles, the palette and the
      scheme. It is the operation a screen-colour pipeline cannot do at all:
      "every use of this exact CMYK value" is not a question an `#rrggbb` can
      answer.
- [x] **Colour schemes**: preset schemes, apply with one click, customise, create new, apply to a from-scratch publication
      <br>Paint-by-numbers, as `X9` p. 97 describes it: the object holds the
      *number*, the publication holds the scheme, and `setScheme()` repaints
      every object that used a number without touching one of them. Fourteen
      presets, generated from a hue recipe rather than copied. A publication
      built from scratch is given numbers by use — the commonest colour
      becomes scheme colour 1 — which is `X9` p. 100's own route.
- [x] **Gradient fills**: linear, radial, conical, ellipse, square, plasma — with on-canvas handles and a gradient editor
      <br>Eleven fill types, §9.26's list exactly, including the three- and
      four-colour corner fills. The fill path is held in the object's **unit
      box**, so a gradient survives a resize, a rotation and a flip with no
      arithmetic of its own; the Fill tool drags it on the page and §14.34
      edits it in a dialog, and they are the same four numbers.
- [x] **Bitmap fills**, including from the user's own pictures
      <br>24 generated textures, or `asset:` and a path for the user's own.
      Every library bitmap is a closed-form function of position with a fixed
      hash in place of a seed, so the same name is the same bitmap on every
      machine and on the press — and there is no artwork to licence.
- [x] **Transparency**: solid, gradient and bitmap, with the same on-canvas handles
      <br>"Fills that use disappearing ink instead of colour" (`X9` p. 106),
      so it shares the fill's types, its path and its handles, and the
      Transparency tool is the Fill tool with opacity in place of colour. Eleven
      blend modes; the four non-separable ones are stored and are drawn as
      Normal on screen, because reading the backdrop is something a QPainter
      cannot do and `P8`'s PDF can.
- [x] Line properties: width, dash, cap, join, **line endings** — arrowheads, diamonds, quills
      <br>A line holds a **fill** rather than a colour, because X9's gradients
      apply to an outline as readily as to a shape, and a transparency of its
      own. Eleven line styles — five dashed and three double — a hairline that
      is a width rather than a small number, the three stroke alignments, and
      fourteen endings at either end with their own scale.
- [x] **2D filter effects**: shadow, glow, bevel, emboss, blur, reflection, outline, feather — non-destructive, original object editable
      <br>`X5` p. 204's sixteen, each a function of the object's own coverage:
      the renderer draws the object into a layer and `Filters::apply()` does
      the rest, so the object underneath is untouched and an effect is a
      setting to go back and change. Switching the stack off restores the page
      byte for byte with every setting kept, which is what the test asserts.
- [x] **3D filter effects**: lighting and surface, multiple coloured light sources, pattern/function surface contours, 3D transparency and reflection maps
      <br>A real height field, lit: the distance transform of the object's
      coverage through a bevel or lathe profile, plus a bump function or a
      bitmap, shaded by up to three coloured lights with ambient, diffuse,
      specular and gloss, an environment map for reflections, and `X5`
      p. 210's independent transparency on the flat and the reflective areas.
- [x] **Instant 3D**: bevel and lathe profiles on shapes and artistic text, with directional lighting
      <br>The same machinery from the Attributes toolbar's toggle, which
      swaps the context bar to §9.34. Eight bevel profiles and eight lathe
      profiles; a lathe is a solid of revolution rather than an emboss, so a
      turned object stands proud of its sides.
- [x] **Object styles** panel: preset styles, customise, save your own
      <br>An object stores the style's **name**, not a copy of its attributes,
      so redefining a style repaints every object using it (`X5` p. 214) — and
      a style says which attributes it carries, so a style that is only a
      shadow leaves an object's own fill alone. 30-odd presets in eight
      categories, built from the effect model rather than from artwork.
- [x] **Photo-based borders** applied to text frames, tables and pictures; savable custom borders
      <br>`X5` p. 196's whole set: twelve generated border designs, a weight,
      which edges, tile or stretch, the three alignments, behind-contents and
      scale-with-object. A border is on the object rather than in its stroke
      because it applies to a text frame and a picture as much as to a shape.
- [x] Colour management: ICC profiles for display and output
      <br>End to end: the working RGB, CMYK and greyscale profiles, the display
      profile, the four rendering intents, black point compensation, and the
      decision about converting a placed picture's embedded profile into the
      working space (`X5` p. 680). LittleCMS is optional the way Hunspell is —
      without it the application uses the textbook conversions and **says so**
      rather than pretending. The out-of-gamut mark is only shown when there
      is an output profile to be out of the gamut of.

## I. Objects `P4`

Landed by JAN-170. The geometry is **`app/src/doc/`** — `Curve.{h,cpp}` is the
node model and every node operation, `SmartShape.{h,cpp}` the 24 parametric
shapes, `MeshWarp.{h,cpp}` the warp envelopes, and `Arrange.cpp` is
Publication's second half: order, alignment, groups, the transforms,
duplicate and replicate, and the boolean operations. The surfaces are
**`app/src/ui/CanvasTools.cpp`** (the tools and the on-canvas handles),
**`ObjectPanels.cpp`** (Transform and Align) and
**`MainWindowObjects.cpp`** (the Arrange menu, the Arrange toolbar and the
object context toolbars). `app/tests/tst_objects.cpp` drives the model and
`app/tests/window/` the running window.

- [x] Select: click, Shift-click, marquee, select-all, select-within-group, Tab through objects
- [x] Move, resize (with and without proportion lock), rotate, shear, flip horizontal/vertical
- [x] Order: front, forward, backward, back
- [x] Align and distribute, to each other and to the page
- [x] Group / ungroup; enter a group to edit one member
- [x] Lock / unlock
- [x] Snapping to grid, guides, margins and other objects, with a snapping tolerance
- [x] Duplicate, replicate (step-and-repeat)
- [x] **Convert to curves**, **combine curves**, **join outlines**, **crop to shape**
- [x] **Mesh warp** envelopes: perspective, slant, bulge
- [x] **Undo / redo across every operation**, with a named undo history
      <br>Every operation is undoable because undo is a snapshot of the whole
      publication rather than one inverse per operation (`UndoStack`'s own
      note explains why), and **the census test proves it**:
      `tst_window::theUndoCensusCoversEveryObjectOperation` performs every
      object command on the running window and asserts each pushes exactly one
      named entry whose undo restores the publication byte for byte and whose
      redo reapplies it. The census is checked against the actions the window
      reports as live, so an operation added without a case **fails the
      test**; `everyCanvasGestureIsOneUndoEntry` does the same for the nine
      gestures that are not commands, and
      `theModalObjectDialogsAreOneUndoEntryEach` for Replicate (§14.31) and
      Rotate and Shear (§14.32), which the census loop cannot trigger-and-read
      because they wait on `exec()`. Between the three there is no object
      operation whose undo entry nothing asserts. Edit ▸ Undo History shows
      the named stack.
- [x] Hyperlink any object; a panel listing every hyperlink in the publication `P8`
      <br>`P8` tagged this line and landed only the PDF end of it. Section
      **M** finished it: `Doc::linkKind()` reads one stored string as §9.32's
      six kinds of target — a page, a named object, a web page, an email
      address, a file or one of PDF's own named actions — the Hyperlink tool
      gives a link to whatever it is clicked on, §9.32's bar and §14.41's
      dialog are the same operation on the same model, and §14.42's
      **Hyperlink Manager** lists every link in the publication in page order
      with Edit, Remove and a Go To that turns to the object. The writer emits
      the right PDF for each kind rather than a URI with one of our prefixes
      in it, the Tooltip becomes the annotation's `/Contents`, and an anchor
      whose object has gone produces no annotation rather than a hole in the
      page.

## J. Publishing and sharing `P8`

- [x] **Preflight check**: the problems X9 reports — overflowing text, missing or low-resolution pictures, objects off the page or in the bleed, RGB in a CMYK job, missing fonts, overprint issues — each one clickable through to the object
- [x] **Interactive Print/PDF Preview**: imposition, tiling, scaling, fit-to-page, thumbnails, mail-merge record stepping, print/PDF from inside the preview
- [x] **Printing**: printer selection, page range, copies, collation, scale, tile, print selection, separations, crop and registration marks, bleed
- [x] **Publish PDF**: profiles and options including **PDF/X-1**, **PDF/X-1a**, **PDF/X-3**, and X9's **PDF/X-4** and **PDF/X-5** (which carry transparency)
      <br>Section **M** added **pass-through** for a placed PDF to the writer
      (parity C, `docs/FORMATS.md` §5.1) and the checkbox the Publish PDF
      dialog offers it with. It is off for the five PDF/X profiles: a PDF/X
      file makes claims about what is in it and copied objects have not been
      checked against them, and the rule this writer has followed since `P8`
      is that it does not produce a file claiming a conformance it does not
      have.
- [x] PDF **bookmarks** from the TOC or outline; PDF **slideshow**
- [x] **PDF forms**: form fields, submit, collect data (`X5` ch. 10)
- [x] **eBook publishing**: EPUB and the Kindle route X9 offers
- [x] **EPS export** with compatibility, colour and overprint settings (X9 new feature)
- [x] Export as a picture: PNG, JPEG, TIFF, GIF, BMP, WebP, SVG — selection / page / whole publication / custom area, with DPI and transparency control
- [x] Share by email
- [x] Collect-for-output: gather linked pictures and fonts beside the publication

## K. Assets, templates and the way in `P9`

Landed by JAN-175, every line.
The model is **`app/src/asset/`** — `Design.{h,cpp}` is the one thing all four
browsers are made of (objects in a box, plus the words their text frames
hold), `Assets.{h,cpp}` the Asset Browser's seven categories, `Gallery.{h,cpp}`
the logos, flashes and frames, `Templates.{h,cpp}` Jan's eighteen layouts and
the theme layouts over them, `PagePlusPack.{h,cpp}` the 698, and
`HowTo.{h,cpp}` the topic feed. **`app/src/app/`** is the application's own
services — `Options` the preferences, `Fonts` the bundled typefaces, `Session`
autosave and workspace layouts, `Update` Check for Updates, `Collection` the
guides and the siblings. The surfaces are **`ui/StartupAssistant.cpp`**
(§14.1), **`ui/AssetPanels.cpp`** (§16.7's three browsers, §11.1's group 4),
**`ui/AppDialogs.cpp`** (§14.26, §14.20, §14.25 and the small ones) and
**`ui/MainWindowApp.cpp`** (the Help menu, the Window menu, the workspace
layouts and the Insert items sections A, C and E left to this phase).
`app/tests/tst_assets.cpp` and `tst_app.cpp` drive the model;
`tst_window` drives the running window.

**Everything the application ships in the browsers is generated**, the same
way the icon set and the texture library are: `docs/CLEAN-ROOM.md` puts
Serif's asset-pack artwork out of *this repository*, and a library of drawings
is megabytes of resource for something a function can produce at the size it
is wanted. An asset arrives on the page as real, editable objects — and in
**scheme colours**, so a theme change repaints it rather than leaving it the
one thing on the page that did not follow.

**Jan's own packs are read beside them** (JAN-532, `asset/Packs.{h,cpp}`,
`tools/ppack-read.py`). He owns PagePlus X8 and WebPlus X8 and the packs are
on his disk, so the Asset Browser offers their 828 artwork assets where they
are — on the same terms as the 698 templates and for the same reason. Nothing
from a pack is committed or compiled in, and a machine without the archive has
no pack items rather than a grid of cells it cannot draw.

- [x] **Startup Assistant**, with X9's routes: Open (with recent history), **New Publication** from a page setup, **Templates**, Learn, News, and a keyword **search** box that filters across publication names, page sizes and template names
- [x] **Design templates**, browsable by family and kind, with a preview
      <br>Jan's eighteen from `page_templates.py`, ported layout for layout —
      in points rather than 96-dpi pixels (the conversion is exact) and in
      scheme numbers rather than `#rrggbb`. The preview is drawn through
      `Render::thumbnail()` on a scratch publication, so it cannot differ from
      what starting from the template gives.
- [x] **Theme layouts**: pick a theme, pick publication types and layout options within it, use several layouts as new pages, fill picture placeholders with your own pictures
      <br>One theme per preset scheme, each with a type pairing. A theme change
      is `setScheme()` and nothing else, and the test asserts the pages come
      out byte-identical across one — which is what makes it a theme rather
      than eighteen redrawings.
- [x] **Asset Browser**: pictures, graphics, backgrounds, picture frames, styles, by pack, searchable; drag onto the page
      <br>The seven categories §11.3 names: the shared `just a...` picture
      library, 36 graphics, 32 backgrounds, 26 picture frames, the preset
      object styles, the page layouts and My Designs — plus the publication's
      own designs, which travel with the file (`.pagc` version 4). A Styles
      asset is *applied* rather than placed, and a background covers the page
      and goes to the back.
      <br>And, where Jan's archive is on the machine, **Serif's own packs**:
      646 clip art and silhouettes into Graphics, 93 into Backgrounds and 89
      into Picture Frames, out of the 40 `.ppack`/`.wpack` that carry no web
      class (JAN-506's scope, JAN-505's corpus, JAN-532's reader). A pack's
      clip art becomes **curves**, not a picture of curves, so it is editable
      the moment it is on the page; its tags are what the search box reaches;
      and the grid is drawn from Serif's own 100 × 100 thumbnails, so browsing
      828 assets reads no object trees at all. `docs/FORMATS.md` §4.4.
- **Not built: the Asset Browser's Add All button.** `_HmMAJw2fqQ` uses it
  twice — "we can click the add all button and that will add all the assets
  within a particular category", for the grunge backgrounds and then for the
  aperture theme's graphics — and there is no `Add All` here.
  <br>What Add All does in X9 is cross a boundary this application does not
  have. X9's Asset Browser is a **modal dialog** and the Assets **tab** is a
  separate shortlist: you browse in the dialog, check the assets you want, close
  it, and drag from the tab. Add All checks a whole category at once, so that
  forty assets reach the tab in one click instead of forty. `AssetsPanel` *is*
  both — the browser and the tab in one panel, with the grid itself draggable
  onto the page (§11.3, parity K's own line above) — so the shortlist Add All
  fills does not exist, and the step it saves is a step nobody here takes. The
  caption's own job, "graphics from a particular theme called aperture", is the
  **Pack** drop-down: set it to the pack and the grid is those graphics and
  nothing else, with no adding at all.
  <br>Looked at and declined on [JAN-804](/JAN/issues/JAN-804). The reading that
  would make it buildable — Add All *inserts* a category onto the page — is not
  what X9's button does and not what the caption shows, and forty graphics
  stacked in the middle of the page is not a workflow. What would reopen it is
  X9's two-stage model arriving here for some other reason; the shortlist would
  then want a way to be filled a category at a time, and this is that way.
- [x] **Gallery**: ready-made logos, flashes and picture frames; add your own designs
      <br>Eight logos, eight flashes and six decorative frames, each several
      objects that arrive grouped — a logo should be a logo, not three loose
      shapes.
- [x] Jan's **698 PagePlus X8 Premium templates** offered in the Startup Assistant, with the preview JPEG for each — the catalogue already exists (`pageplus-templates.json`, JAN-159)
      <br>Read from the archive on disk, catalogue included: **nothing from the
      pack is committed or compiled in**, which is what docs/CLEAN-ROOM.md
      requires. A machine without the archive has no PagePlus section rather
      than a section of templates it cannot open. Picking one goes through
      `P1`'s `.ppp` import — read-only on the original, onto a new unsaved
      publication.
- [x] Preferences dialog; measurement units; autosave interval; colour management settings
      <br>§14.26, nine pages, editing a copy so that Cancel is Cancel. Only
      what differs from a default is written, so a default that improves later
      reaches a user who never touched it. The last page lists **where every
      file is** — which is the JAN-78 fix made visible.
- [x] Bundled fonts installed to the session font directory
      <br>**64 files** (the line said 65, which was a count of the directory
      listing: `README.txt` is not a typeface). Compiled into the binary *and*
      installed, which are two different jobs: compiled in is what makes the
      font picker mean the same thing before anything is installed, and
      installed is what lets the rest of the desktop see them.
- [x] User Guide and Quick Start guide, opened from the Help menu
      <br>Looked for beside the binary, in the data directory and in the source
      tree's `docs/guide/`. Not installed is said out loud, with the places it
      looked and the online copy offered — never a menu item that opens
      nothing.
      <br>**`tools/guidegen`** regenerates them, which is what
      docs/CARRY-OVER.md §1 asks for rather than a rewrite: a 35-page User
      Guide and a two-page Quick Start, HTML *and* PDF. It links
      `pagedesigner-core`, so the menus, the shortcuts, the tools, the panels,
      the templates, the themes and the paths in it are read out of the same
      code the window is built from — a menu item added tomorrow is in the
      guide the next time it is built. `ctest -R guides-lint` fails when the
      copy on disk is not what this build would write.
- [x] **Check for Updates**, from `just-a-collection-of-apps`
      <br>From **this** repository: the Python app downloads one `.py` over
      itself and a compiled binary cannot, so the mechanism carries over and
      the source changes (docs/CARRY-OVER.md §1). Versions compare by
      component, because `2.612-10` is newer than `2.612-09` and a string
      comparison says otherwise; an answer that is not a version never
      announces an update.
- [x] Installer, uninstaller, `.desktop` entry, MIME type, icon set, `--where` / `--check`
      <br>`install.sh` and `uninstall.sh`. The destinations come from the
      **collection's own `tools/xdg-session-paths.sh`, found rather than
      copied** — `tools/session-paths.sh` looks for it in the collection first
      and says which copy it used, and `tools/vendor/` holds a byte-identical
      fallback for a machine that has this repository and not the collection.
      That is the JAN-78 fix: an installer that trusts `$HOME` installs an
      application that comes up factory-fresh on a session like Jan's, and
      reports success while doing it. The licensed typefaces go through the
      collection's own `jaca_install_licensed_fonts`, because they belong to the
      whole suite; `--check` is written here rather than reused, because
      `install-common.sh`'s asks whether an interpreter can import PySide6,
      which is not a question about a compiled binary.
      <br>`--where` asks the **installed binary** where it keeps its settings
      rather than guessing, through a new `--paths`; the icon is rasterised by
      the binary's own Qt through `--write-icon`, so there is no dependency on
      whichever of rsvg-convert, inkscape or magick is on the machine.
      `ctest -R install-destinations` drives all of it end to end: `--where`,
      install, `--check` passing *and* failing, and uninstall — and asserts
      that uninstall leaves the settings, the templates and the designs alone.
- [x] Performance: a 100-page publication stays responsive; off-screen culling; large-picture handling
      <br>`tst_window::aHundredPageBookStaysResponsive` builds a hundred pages
      with text and shapes on every one, then asserts that turning to pages
      81–100 is not slower than turning to pages 1–20 — which is what culling
      means and what a renderer that walked every page would fail. The round
      trip through the file and one thumbnail of page 100 are timed too.

### Also landed here, from earlier sections

`P9` owns the lines other sections tagged for it:

- **A**: full keyboard shortcut parity (asserted, including that no two
  commands claim the same keys), saved workspace layouts, restore last session,
  the Studio remembering a layout.
- **C**: a page setup on File ▸ New — through the Startup Assistant, which is
  where X9 puts it — Save as Template, object defaults, autosave and crash
  recovery.
- **E**: Insert ▸ Date and Time, User Detail, Variable, Symbol and
  Cross-reference.
- **F**: BookPlus (§14.25) — publications as chapters, shared styles and
  palettes, numbering across the book.
- **§14.20** Resource Manager: every picture *and* every font the publication
  uses, with the three font states that matter at the printer — bundled with
  the application, installed on this machine only, or missing.

## L. Carried over from the current Python PAGEdesigner

These are not PagePlus features. They exist in
`apps/pagecreator/pagecreator.py` because Jan asked for them, and the rebuild
owes them too. The full inventory, with line references and the decision for
each, is in **`docs/CARRY-OVER.md`**; this is the checklist.

- [x] Welcome / Startup Assistant screen with "Show this when PAGEdesigner opens" `P9`
- [x] Help menu: User Guide, Quick Start Guide, Check for Updates, Settings, About, Buy Me a Coffee `P9`
      <br>Item for item and in that order, with Buy Me a Coffee last and
      Jan's own link in it. The buy-me-a-coffee *button* on the tool rail
      deliberately does not come across, and the test asserts the rail has no
      slot for one.
- [x] The bundled typefaces `P9`
      <br>**64 files**, not 65 — see section K. All OFL-1.1 or Apache-2.0
      (`docs/THIRD-PARTY.md`).
- [x] Open a `.ppp` publication `P1`
      <br>Ticked here now that `tst_ppp` drives it; section C has carried the
      tick since `P1`.
- [x] Place a PDF `P1`
      <br>`P1` built it and nothing drove it from the running window, so it
      stayed unticked — the rule is the rule. Section **M** drove it: Insert ▸
      Place PDF…, the window's own file chooser, the page at its true size in
      points, one undo entry, and the placed page's ink counted on the canvas.
      Section C's line carries the other half, PDF pass-through.
- [x] Import **from Canva** (PowerPoint / PDF / image) `P8`
- [x] Export **for Canva** (PowerPoint / PDF / images) `P8`
- [x] Picture from the shared **Image Library**, and the `just a...` shared folders in Documents and Pictures `P5`
- [x] Fill with placeholder text (F5) `P3`
- [x] Insert → Chart, Calendar, Mail Merge, Table of Contents, Asset `P7` — QR Code landed with `P5`
      <br>The first four landed with `P7`; **Asset** landed here, as the
      Assets browser Insert ▸ Asset opens.
- [x] Launch a sibling `just a...` app, or explain how to install it `P9`
      <br>Every sibling is listed whether it is installed or not: a menu that
      hid what is missing could not explain how to get it, which is the whole
      of what this line asks for.
- [x] Crosshair cursor, baseline grid and baseline-set, booklet view `P2`
- [x] Move Repeated Objects to Master Page… `P2`
- [x] Text style presets and the Lists/Bullets submenu `P3`
- [x] Replace Colour, Picture Fill, Transparency Gradient dialogs `P6`
      <br>All three landed with `P6` (§14.38, §14.34's bitmap gallery and
      §14.35) and all three are in `tst_window`'s modal-dialog census; the
      tick was owed here.
- [x] Spell check (F7) `P3`
- [x] The `.pagc` publications Jan has already saved must still open `P1`
      <br>`tst_pagc` reads a version 1 file in the shape the Python app wrote
      — `app`/`version`/`site`, geometry in 96-dpi pixels — and converts it.
      The tick was owed here too.

### Deliberately *not* carried over

The web-authoring inheritance. The current app is WEBcreator's codebase, and
these are its organs, not a DTP app's:

Navigation Bar, Button, Form, Search Box, Share Buttons, HTML Code, YouTube
Video, Google Map, News Feed, Photo Gallery, Custom CSS, View HTML, This
Page's SEO, Site-wide SEO, Auto-generate SEO, Insert → Contact Details,
Buy-me-a-coffee *button*, publish-to-HTML, link checking.

If Jan wants a website, **just a... WEBcreator** is the app for it and it is
better at it. Any of these lines can be moved back up into section L by
saying so on JAN-163.

---

## M. What is still owed after `P9`

`P9` was the last planned phase, so this was the list — twelve lines, written
down because a list of boxes at the bottom of a 700-line document is a list
nobody reads, and because writing it down is what stops it growing. **All
twelve have landed.** Eleven were JAN-209, this section's own work. The
twelfth was never this board's to land on its own — placing a `.jai` needed an
export command in GRAPHICartist first — and it landed once that command did:
[JAN-215](/JAN/issues/JAN-215) there, [JAN-207](/JAN/issues/JAN-207) here.

`tst_window::everyActionIsEitherLiveOrSaysWhichPhaseOwnsIt`'s list of owed
commands is now **empty**: every command `spec/ui-spec.json` names does
something. The list stays in that test rather than being deleted with its last
entry — an empty list that is asserted against is the only way "nothing is
owed" is a test rather than a claim.

And `tst_window::parityAsOwnNotesAreStillTrue` is the audit section A's notes
asked for, written as a test so they cannot go stale again: every toolbar
control has something behind it and carries no phase tooltip, all 22 Studio
panels are real panels, all eleven status segments are live, and the tool
feedback covers its four quarters. It found eight faults; section **A** lists
them and they are fixed.

**What landed where**, so this table can be empty without the record going
with it: Hyperlink and its Manager in **I** (and §14.41, §14.42); place a PDF
in **C** and **L**; convert text to table and artistic text's transparency and
effects in **E**; publication scale, the multi-page view, the Publications
toolbar (§6.1) and the five audited notes in **A**; OpenType features in
**E**; DOCX and ODT in **C**; PDF pass-through in **C** (`docs/FORMATS.md`
§5.1); and the `.jai` in **G** (`docs/FORMATS.md` §6).

| What | Line | Why it is not done |
| --- | --- | --- |

*Nothing. The table is empty, and it is left standing with its heading for the
same reason the owed-commands list is: an empty list that something still
points at is the only way "nothing is owed" reads as a fact rather than as a
tidy-up.*

## N. Added since the book was built (25–29 December 2026)

What changed for the person using it between the Lulu book's build
(25 Dec 2026, 12:41 UTC) and [JAN-1110](/JAN/issues/JAN-1110). Each is in the
How To panel and the User Guide as well as here.

- [x] **Right-click menu** on canvas objects and the empty page; the Menu key opens it too ([JAN-1028](/JAN/issues/JAN-1028))
- [x] **Fill tool fills by clicking**: what is under the pointer, foreground colour on a click, background on a right-click, with Tolerance, Contiguous and Anti-alias ([JAN-1029](/JAN/issues/JAN-1029), [JAN-1046](/JAN/issues/JAN-1046), [JAN-1058](/JAN/issues/JAN-1058)); a strip of page beside a picture fills too, and Frame Fill and the Brush say why when they cannot show ([JAN-1102](/JAN/issues/JAN-1102))
- [x] A colour picked for selected text goes to its letters ([JAN-1027](/JAN/issues/JAN-1027)); every canvas tool has its own cursor ([JAN-1035](/JAN/issues/JAN-1035))
- [x] **Pixel selections** on pictures: Lasso, Polygonal Lasso, Rectangle Select, Ellipse Select and Magic Wand, with Shift/Alt/Ctrl to add, subtract and intersect ([JAN-1047](/JAN/issues/JAN-1047), [JAN-1054](/JAN/issues/JAN-1054), [JAN-1059](/JAN/issues/JAN-1059), [JAN-1060](/JAN/issues/JAN-1060), [JAN-1061](/JAN/issues/JAN-1061)); move, flip and turn the selected pixels ([JAN-1062](/JAN/issues/JAN-1062)); Anti-alias, Feather, Modify Selection, Grow, Similar and Reselect ([JAN-1063](/JAN/issues/JAN-1063)); an area selected over a picture is a region to fill or delete, not the object ([JAN-1105](/JAN/issues/JAN-1105))
- [x] **Brush**, **Pencil** pixel mode and **Eraser** on a picture's own pixels ([JAN-1064](/JAN/issues/JAN-1064), [JAN-1065](/JAN/issues/JAN-1065)); **Eyedropper** reads the picture's own pixels ([JAN-1067](/JAN/issues/JAN-1067))
- [x] Photo Filters change only the area inside the marching ants ([JAN-1068](/JAN/issues/JAN-1068)); **Hue/Saturation** with Lightness and Colourise ([JAN-1069](/JAN/issues/JAN-1069)); % parameters shown as percentages ([JAN-1079](/JAN/issues/JAN-1079))
- [x] Every crop control crops or says why; Crop to Selection on the bars ([JAN-1076](/JAN/issues/JAN-1076))
- [x] The Picture tool asks for its picture, then places it ([JAN-1051](/JAN/issues/JAN-1051)); a connector follows the shapes it joins ([JAN-1052](/JAN/issues/JAN-1052))
- [x] **Text boxes**: word keys, double/triple click, size from the panel, drag to move ([JAN-1055](/JAN/issues/JAN-1055), [JAN-1072](/JAN/issues/JAN-1072), [JAN-1073](/JAN/issues/JAN-1073), [JAN-1071](/JAN/issues/JAN-1071)); **Convert to Artistic Text** ([JAN-1070](/JAN/issues/JAN-1070))
- [x] **Artistic Text**: a drawn box sets the capitals' height, a click types at a caret with no box, right-click **Properties…** for font, size, fill and letter outline ([JAN-1106](/JAN/issues/JAN-1106)); **Text Effects** Echo, Hollow, Splice, Neon, Glitch, Background Box ([JAN-1080](/JAN/issues/JAN-1080)); **Curve** bends the line up to a full circle ([JAN-1081](/JAN/issues/JAN-1081))
- [x] A new shape is never the desktop theme's colour; Format ▸ Fill has a Colour row with Choose… ([JAN-1107](/JAN/issues/JAN-1107))
- [x] **Turn knob** on a stalk above the selection, soft snap on the quarters, Shift for 15° steps, Ctrl-drag the centre block to move the pivot ([JAN-1103](/JAN/issues/JAN-1103), replaced by [JAN-1112](/JAN/issues/JAN-1112)); all eight handles resize
- [x] **Layers panel** opens under Colour, with eye/lock/printer columns, drag to restack and Move to ([JAN-1104](/JAN/issues/JAN-1104)); **Flatten Layers** and **Flatten All** with Ctrl/Shift multi-select ([JAN-1108](/JAN/issues/JAN-1108)); each object listed under its layer ([JAN-1045](/JAN/issues/JAN-1045))
- [x] **File ▸ Version History…**: every save keeps a compressed copy on this computer, listed with date, time and page preview; Restore opens one as a copy; the history follows a renamed or moved file; every save today, one a day for a month, then one a week, under a size limit in Options ([JAN-1096](/JAN/issues/JAN-1096))
- [x] **Text ▸ Translate Publication…**: every story, note, table cell and alt text in another language, in a copy, styles kept and the frames that no longer fit listed, by Opus-MT run on this computer ([JAN-1095](/JAN/issues/JAN-1095))
- [x] **File ▸ Resize Publication…** ([JAN-1082](/JAN/issues/JAN-1082)); **Insert ▸ Picture Grid…** and dragging picture files in from a file manager ([JAN-1083](/JAN/issues/JAN-1083))
- [x] **Arrange ▸ Tidy Up** ([JAN-1084](/JAN/issues/JAN-1084)); **Arrange ▸ Lock Position** ([JAN-1085](/JAN/issues/JAN-1085)); **Format ▸ Brand Kit…** ([JAN-1086](/JAN/issues/JAN-1086))
- [x] **Alt text**, accessibility checks in Preflight and tagged PDF ([JAN-1087](/JAN/issues/JAN-1087)); a password on an exported PDF ([JAN-1088](/JAN/issues/JAN-1088))
- [x] File ▸ Export ▸ As Picture asks once ([JAN-1050](/JAN/issues/JAN-1050)); the name has no "(rebuild)" suffix ([JAN-1114](/JAN/issues/JAN-1114))

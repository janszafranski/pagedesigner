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
and **L** that depended on it. Every tick is
held up by a test in `app/tests/` that drives the running window or the
running model — `ctest` fails if one stops being true.

---

## A. Application frame and chrome `P1`

> Sections A and B are now specified in **`docs/UI-SPEC.md`** (`P0`, JAN-166):
> region metrics (§2), the menu bar item for item (§3), the Standard,
> Attributes and Arrange toolbars (§4–§6), the Tools rail and its flyouts
> (§7), the context toolbar for all 35 tool and selection states (§8–§10),
> the 21 Studio panels and the docking rules (§11–§12), and the status and
> hint bars (§13). `docs/DESIGN-TOKENS.md` holds the metrics it is stated in
> and `docs/ICONS.md` the 396-icon set it names.
>
> **The spec is the thing you build against, not evidence that it is built.**
> A box below is ticked only where the behaviour works in the running window,
> driven by a test.

**What this section's unticked lines still owe**, now that `P1` to `P4` have
been through them:

- *Status bar*: eleven of its twelve live controls work — the tool, the cursor
  position, the selection size, the current layer, the current master, page
  navigation, the view mode, the three snapping toggles, the unit picker and
  the zoom. The preflight dot is `P8`, and the line is ticked when it lights.
- *Tool feedback*: every drag reports its value since `P4`; the table half of
  the line waits for tables (`P7`).
- *Workspace layouts, High-DPI, restore last session*: not started. Icons do
  render at device resolution, which is the first half of the High-DPI line.

- [x] Title bar, menu bar: File, Edit, View, Insert, Format, Table, Text, Tools, Arrange, Window, Help
- [ ] **Standard** toolbar: new/open/save, print, publish PDF, cut/copy/paste, undo/redo, zoom
      <br>`P1`: built from the specification, and New, Open, Save, Publication Setup, Undo, Redo, the zoom controls and the Studio toggle are live and share the menu's actions. `P3` added **Find** and made Cut, Copy and Paste live for text; `P4` made them live for objects too, in a MIME type of our own that carries the story behind a copied frame and the group a copied shape was in. Print and Publish PDF are `P8`; every control that is not live is disabled and says which phase brings it.
- [ ] **Attributes** toolbar: fill, line, line width/style, filter effects, crop tools (`X9` p. 17)
      <br>`P1`: present, in the specified order, and every control disabled. `P5` landed the crop tools themselves — they are on the Tools rail and on §9.17's Picture bar; the Attributes bar's own crop split button still waits with fill, line and effects for section H (`P6`), because those four share one row and are wired together.
- [x] **Arrange** toolbar: align objects, join outlines, group/ungroup, order
      <br>`P4`: every one of its thirteen controls is live and shares the Arrange menu's actions, so the bar and the menu cannot disagree.
- [x] **Context toolbar** below the standard toolbar that fully swaps contents per active tool and per selection type — this is the backbone of the whole UI
- [x] Vertical **Tools** toolbar, left edge, with flyout groups
- [ ] Right-hand **Studio** dock: tabbed, collapsible, detachable, re-dockable, remembered per workspace layout
      <br>`P2`: the three specified groups, their panels and their tab icons are there, and the docks are collapsible, detachable and re-dockable. `P5` added §12's **bottom dock** — Chart Data, Charts and Images — which until then was in the specification and not in the window. **Pages**, **Layers**, **Character**, **Paragraph**, **Text Styles**, **Fonts**, **Transform**, **Align** and — since `P5` — **Images** are real panels; the rest are built from the specification and disabled until the phase that owns each. Remembering a layout is `P9`.
- [ ] Status bar: cursor position in ruler units, page navigation, zoom controls, snapping toggles
      <br>`P2`: the tool name, the cursor position, the selection size, the current layer, the current master, page navigation, the view mode, the three snapping toggles, the unit picker and the zoom controls are all live, and the layer and master segments click through to the Layers panel and to editing that master. The preflight dot is `P8`.
- [x] **Hint bar**: one-line contextual help for the hovered control or active tool
- [ ] **Tool feedback** — resizing, rotating, shape modifying and table row/column insertion report live values on the object as they change (X9 new feature)
      <br>`P4`: resizing, moving, rotating, shearing, warping and modifying a
      Smart Shape all report their value beside the pointer as they change
      (§13.4's live feedback). Table row and column insertion is section **F**
      (`P7`), which is the one quarter of this line still owed.
- [ ] Measurement units and publication scale, per publication
      <br>`P1`: the unit is per publication, lives in the status bar, changes the rulers and every readout, and moves nothing on the page. Publication scale is in the model and in the file but has no control yet.
- [x] Rulers (movable origin), ruler guides, dynamic guides, dot grid, snapping, pasteboard around the page
- [ ] Saved workspace layouts; High-DPI crispness at 100/125/150/200%
- [ ] Restore last session on launch
- [ ] Full keyboard shortcut parity `P9`

### Studio panels

Each has its entry in `docs/UI-SPEC.md` §11.3 and still needs its own test.
The spec documents 21 panels; the eight below are the ones with a parity line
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
| Assets | P9 | asset browser: pictures, graphics, backgrounds, frames, styles |
| Images | P5 | every picture in the publication: relink, embed, extract, report |
| Gallery | P9 | ready-made logos, flashes, picture frames |
| How To | P9 | task-oriented help feed |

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
| Hyperlink | P8 | |
| QR Code | P5 | X9 new feature |

`P1` landed Pointer, Pan and Zoom; `P2` the Guide tool; `P3` Artistic Text,
Frame Text and Text on a Path. `P4` landed the Rotate tool, the Lasso, the
Pencil, the Pen, the Straight Line, the 24 Smart Shapes, node and curve
editing and Mesh Warp. **`P5` landed Picture Frame with all fourteen of its
shapes, Picture, Square Crop, Irregular Crop and QR Code** — eighteen of the
twenty-six rows above have now landed, and the eight that have not are on the
rail, disabled, each saying the phase that brings it. A tool's own context
toolbar landed with it. The eight still owed are Table, Chart, Calendar and
Connector (`P7`), Fill, Transparency and Shadow (`P6`), and Hyperlink
(`P8`).

Rows and rail slots are not the same count: the rail is 19 slots because
eight of them are flyouts, and Smart Shapes alone holds 24 members. Text on a
Path is a row of its own here and reached through the Artistic Text tool's
context toolbar, which is where `P3` put it.

## C. Getting started and the publication `P1`

- [ ] New publication from a page setup: paper size, orientation, margins, bleed, facing pages / spreads
      <br>`P2`: Publication Setup now has the publication type, the stock sizes
      for each, orientation, facing and dual master pages, the margins and the
      bleed — and the page-size and orientation controls are on the Pages
      context toolbar too. Owed: a setup step on File ▸ **New** rather than only
      after it, which arrives with the Startup Assistant (`P9`).
- [ ] **Auto-imposition** setups (`X5` p. 33): small publications (business cards, labels), folded (booklets, greetings cards), large (banners, posters) — with the imposition honoured at print time
      <br>`P2`: the setups are there and the imposition is computed and previewed
      — booklets and books (side and top fold), N-up and step-and-repeat for
      cards and labels, tiling for banners and posters, and panels for folded
      leaflets, over a stock table of paper sizes, Avery label codes, card and
      leaflet types. A 32-page booklet imposes to 8 sheets in the right order
      (`app/tests/tst_imposition.cpp`) and View ▸ Booklet View shows it.
      **Honouring it at print time is `P8`**, which is why this is not ticked.
- [x] Open, save, Save As; recent file history
- [ ] **Save a publication as a template**
- [ ] Updating and saving defaults — object defaults set from a selected object (`X9` p. 20)
- [ ] Autosave and crash recovery
- [x] Multiple publications open at once, Window menu
- [x] Our own document format, versioned, with a written schema in `docs/FORMATS.md`
- [x] Open a Serif **`.ppp`** publication: read-only on the original, imported onto a new unsaved publication (see `docs/CLEAN-ROOM.md`)
- [ ] Place / import a **PDF** as publication content, and **PDF pass-through** for a placed PDF (X9 new feature)
      <br>`P1`: Insert ▸ Place PDF places a page of a PDF at its true size and the
      canvas renders it. Pass-through belongs with PDF export in `P8` —
      see `docs/FORMATS.md` §5.
- [ ] Import word-processor text: RTF, DOCX, ODT, plain text
      <br>`P3`: Insert ▸ **Text File** reads plain text — UTF-8 or the local
      encoding, whichever the file actually is — and **RTF**, unwrapped to its
      words. It goes into the frame being edited, or into a new frame inside
      the margins which AutoFlow then fills. DOCX and ODT are zipped XML and
      Qt has no public zip reader, so they need a decision about a dependency
      rather than more text code: the line stays unticked until that is made.

## D. Pages `P2`

Landed by JAN-168. `app/src/doc/Imposition.{h,cpp}` is the page-order
arithmetic, `app/src/doc/Snapping.{h,cpp}` the snapping model, and
`app/src/ui/{PagesPanel,LayersPanel,Dialogs,Render}.cpp` the surfaces.

- [x] Setting up a publication: size, orientation, margins, bleed, row/column guides
- [x] Adding, removing, duplicating and rearranging pages; drag-to-reorder in the Pages panel
- [x] **Master pages**: multiple masters per publication, assign to one page or to many at once
- [x] **Named** master pages, and swap-out / add-additional master across several pages in one operation (X9 new feature)
- [x] Master page objects editable only on the master; promote repeated page objects to a master
- [x] **Layers** per page: create, reorder, lock, hide, move objects between layers
- [x] Guides: ruler guides, sticky guides (snapped objects follow the guide), dynamic guides
- [x] Ruler guides viewable independently of margin, row/column and bleed guides (X9 new feature)
- [x] Dot grid; snap to grid, guides, margins and objects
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
`app/tests/tst_window.cpp` drives the window.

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
- [ ] **Artistic text** — scales as artwork; takes fills, transparency and effects
      <br>`P3`: it scales as artwork, it is set from the story model like
      everything else, and it takes a fill. Transparency and filter effects are
      section **H** (`P6`), so the line is not ticked.
- [x] **Text on a path**, with intelligent text fitting
- [x] Editing on the page: caret, selection, drag-and-drop text, Find and Replace
- [x] Text properties: font, size, weight, colour, case, tracking, **GPOS kerning** (X9 new feature), baseline shift, scale
- [x] Paragraph properties: alignment, indents, space before/after, line spacing, keeps, widow/orphan control, hyphenation
- [x] X9's **spacing options**: suppress spacing between paragraphs of the same style; remove suppression of "space before" at the start of a frame/column; combine "space after" and "space before" between adjacent paragraphs (X9 new feature)
- [x] **Baseline grid**, and lock-to-baseline
- [x] **Text styles**: paragraph and character styles, based-on chains, update-from-selection
- [x] **Text wrap** around objects, with the crop outline and the wrap outline kept separate, and the wrap outline editable
- [x] **Anchored objects**: anchor pictures, shapes, tables, artistic text and nested frames into text, with horizontal/vertical positioning relative to the anchor, column, frame, margin or page
- [x] Bulleted and numbered lists, multi-level schemes, list formats in text styles
- [x] **Format Painter**, copying object formatting *and* text formatting (X9 new feature)
- [ ] **Convert frame text to table** by detected delimiter (comma, tab, …) (X9 new feature)
      <br>Tables are section **F** (`P7`). The delimiter detection has nothing
      to convert into until there is a table to put it in.
- [ ] Insert: cross-references, user details, variables, special characters, date/time
      <br>`P3`: the eight **special characters** the specification lists are
      live, and so are the column, frame and page breaks beside them. Cross-
      references and the table of contents they point into are `P7`; user
      details, variables and date/time are `P9`'s preferences and mail merge.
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

- [ ] **Tables**: preset formats, custom AutoFormats (savable), insert/delete rows and columns, merge/split cells, cell borders and fills
- [ ] Table context toolbar: sort data, format cells, spreadsheet **functions** and calculations
- [ ] **Charts** from table data: the chart types X9 offers, axis and legend control, live update from the table
- [ ] **Calendars**: month-to-view, table-based, year update, public holidays
- [ ] **Event Manager**: events stored as **iCalendar** files, event *types* (business, personal, world) each colour-coded and switchable per publication; import any `.ics`; export events (X9 new feature)
- [ ] **Mail and Photo Merge**: read from CSV, HTML tables, database files, ODBC; merge to print or to separate publications; labels and letters
- [ ] QR code fields in a mail merge (X9 new feature)
- [ ] **Table of contents** and **index** generation, and update-in-place
- [ ] **Connectors** for organisation charts and family trees; links maintained when shapes move
- [ ] **BookPlus**: treat separate publications as chapters, shared styles and palettes, book-wide numbering, book-wide TOC/index, output to print and PDF `P9`

## G. Pictures `P5`

Landed by JAN-171. The model is **`app/src/pic/`** — `ImageStore.{h,cpp}` is
the format table, the reader and the decoded-picture cache, `Picture.{h,cpp}`
is where a picture sits in its frame, `PhotoFilter.{h,cpp}` the filter stack,
`Cutout.{h,cpp}` the background removal, `Mask.{h,cpp}` the brush both of them
use, `QrCode.{h,cpp}` the encoder and the seven content types, and
`PictureLibrary.{h,cpp}` the shared `just a...` folders. `doc/Pictures.cpp` is
Publication's third half: placing, embedding, relinking, updating, the report
and AutoFlow. The surfaces are **`app/src/ui/CanvasPictures.cpp`** (the two
crop tools and panning within a frame), **`PictureDialogs.cpp`** (§14.7,
§14.15, §14.16, §14.17 and the library picker), **`ImagesPanel.cpp`** and
**`MainWindowPictures.cpp`** (the menu items and §9.16–§9.20).
`app/tests/tst_pictures.cpp` drives the model and `tst_window.cpp` the running
window.

- [x] **Picture frames**: place an empty frame, drop a picture in, pan/zoom/scale within the frame
- [x] AutoFlow pictures into a sequence of frames
- [x] Import: PNG, JPEG, TIFF, BMP, GIF, **WebP** (import *and* export — X9 new feature), SVG, PDF, PSD, camera RAW
- [x] Embed or link a placed picture; relink, update and the embedded/linked report
- [ ] **Place a DrawPlus X8 design as its project file**, embedded or linked, updating without re-import (X9 new feature) — our equivalent is **just a... GRAPHICartist**'s `.jai`, not `.dpp`. *Blocked on GRAPHICartist: `.jai` is a ZIP of that application's own document model, and drawing one here would mean a second copy of its renderer. The honest route is a document-export command in GRAPHICartist — `--export page.png` — called as a helper process, the way `tools/ppp-read.py` is. That build does not have one yet (it has `--screenshot`, which renders its window). Raised separately; the placement, linking and update machinery in `doc/Pictures.cpp` is the same for a `.jai` as for a photograph once something can render it.*
- [x] **Cropping**: square crop, irregular crop, crop to shape; crop outline separate from wrap outline
- [x] **Cutout** (PagePlus's Image Cutout Studio): brush to keep or discard, uniform-background removal, feather and matte
- [x] **Photo Filters** (PhotoLab): non-destructive adjustment and effect filters — brightness, contrast, levels, curves, white balance, red-eye, plus creative/artistic effects; brush-based masking to apply a filter to part of a picture; savable favourite filter combinations
- [x] Retouching: straighten, crop, red-eye, spot repair
- [x] Image adjustments on the context toolbar for the common cases
- [x] **QR codes**: text, URL, email, telephone, SMS, VCard, VEvent (X9 new feature)
- [x] Export any object or selection as a picture

## H. Colour, fills, transparency and effects `P6`

- [ ] Solid fills: line and fill colour, RGB / **CMYK** / HSL / greyscale, tints
- [ ] **Spot colours**, and the publication palette that collects every colour used
- [ ] **Replace colour** across the publication
- [ ] **Colour schemes**: preset schemes, apply with one click, customise, create new, apply to a from-scratch publication
- [ ] **Gradient fills**: linear, radial, conical, ellipse, square, plasma — with on-canvas handles and a gradient editor
- [ ] **Bitmap fills**, including from the user's own pictures
- [ ] **Transparency**: solid, gradient and bitmap, with the same on-canvas handles
- [ ] Line properties: width, dash, cap, join, **line endings** — arrowheads, diamonds, quills
- [ ] **2D filter effects**: shadow, glow, bevel, emboss, blur, reflection, outline, feather — non-destructive, original object editable
- [ ] **3D filter effects**: lighting and surface, multiple coloured light sources, pattern/function surface contours, 3D transparency and reflection maps
- [ ] **Instant 3D**: bevel and lathe profiles on shapes and artistic text, with directional lighting
- [ ] **Object styles** panel: preset styles, customise, save your own
- [ ] **Photo-based borders** applied to text frames, tables and pictures; savable custom borders
- [ ] Colour management: ICC profiles for display and output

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
`app/tests/tst_window.cpp` the running window.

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
- [ ] Hyperlink any object; a panel listing every hyperlink in the publication `P8`
      <br>The Hyperlink tool is `P8` in section **B** and §9.32, and PDF is
      where a hyperlink goes, so this line is `P8`'s rather than this
      section's phase.

## J. Publishing and sharing `P8`

- [ ] **Preflight check**: the problems X9 reports — overflowing text, missing or low-resolution pictures, objects off the page or in the bleed, RGB in a CMYK job, missing fonts, overprint issues — each one clickable through to the object
- [ ] **Interactive Print/PDF Preview**: imposition, tiling, scaling, fit-to-page, thumbnails, mail-merge record stepping, print/PDF from inside the preview
- [ ] **Printing**: printer selection, page range, copies, collation, scale, tile, print selection, separations, crop and registration marks, bleed
- [ ] **Publish PDF**: profiles and options including **PDF/X-1**, **PDF/X-1a**, **PDF/X-3**, and X9's **PDF/X-4** and **PDF/X-5** (which carry transparency)
- [ ] PDF **bookmarks** from the TOC or outline; PDF **slideshow**
- [ ] **PDF forms**: form fields, submit, collect data (`X5` ch. 10)
- [ ] **eBook publishing**: EPUB and the Kindle route X9 offers
- [ ] **EPS export** with compatibility, colour and overprint settings (X9 new feature)
- [ ] Export as a picture: PNG, JPEG, TIFF, GIF, BMP, WebP, SVG — selection / page / whole publication / custom area, with DPI and transparency control
- [ ] Share by email
- [ ] Collect-for-output: gather linked pictures and fonts beside the publication

## K. Assets, templates and the way in `P9`

- [ ] **Startup Assistant**, with X9's routes: Open (with recent history), **New Publication** from a page setup, **Templates**, Learn, News, and a keyword **search** box that filters across publication names, page sizes and template names
- [ ] **Design templates**, browsable by family and kind, with a preview
- [ ] **Theme layouts**: pick a theme, pick publication types and layout options within it, use several layouts as new pages, fill picture placeholders with your own pictures
- [ ] **Asset Browser**: pictures, graphics, backgrounds, picture frames, styles, by pack, searchable; drag onto the page
- [ ] **Gallery**: ready-made logos, flashes and picture frames; add your own designs
- [ ] Jan's **698 PagePlus X8 Premium templates** offered in the Startup Assistant, with the preview JPEG for each — the catalogue already exists (`pageplus-templates.json`, JAN-159)
- [ ] Preferences dialog; measurement units; autosave interval; colour management settings
- [ ] Bundled fonts installed to the session font directory
- [ ] User Guide and Quick Start guide, opened from the Help menu
- [ ] **Check for Updates**, from `just-a-collection-of-apps`
- [ ] Installer, uninstaller, `.desktop` entry, MIME type, icon set, `--where` / `--check`
- [ ] Performance: a 100-page publication stays responsive; off-screen culling; large-picture handling

## L. Carried over from the current Python PAGEdesigner

These are not PagePlus features. They exist in
`apps/pagecreator/pagecreator.py` because Jan asked for them, and the rebuild
owes them too. The full inventory, with line references and the decision for
each, is in **`docs/CARRY-OVER.md`**; this is the checklist.

- [ ] Welcome / Startup Assistant screen with "Show this when PAGEdesigner opens" `P9`
- [ ] Help menu: User Guide, Quick Start Guide, Check for Updates, Settings, About, Buy Me a Coffee `P9`
- [ ] The 65 bundled typefaces `P9`
- [ ] Open a `.ppp` publication `P1`
- [ ] Place a PDF `P1`
- [ ] Import **from Canva** (PowerPoint / PDF / image) `P8`
- [ ] Export **for Canva** (PowerPoint / PDF / images) `P8`
- [x] Picture from the shared **Image Library**, and the `just a...` shared folders in Documents and Pictures `P5`
- [x] Fill with placeholder text (F5) `P3`
- [ ] Insert → Chart, Calendar, Mail Merge, Table of Contents, Asset `P7` — QR Code landed with `P5`
- [ ] Launch a sibling `just a...` app, or explain how to install it `P9`
- [x] Crosshair cursor, baseline grid and baseline-set, booklet view `P2`
- [x] Move Repeated Objects to Master Page… `P2`
- [x] Text style presets and the Lists/Bullets submenu `P3`
- [ ] Replace Colour, Picture Fill, Transparency Gradient dialogs `P6`
- [x] Spell check (F7) `P3`
- [ ] The `.pagc` publications Jan has already saved must still open `P1`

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

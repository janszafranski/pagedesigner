# just a... PAGEdesigner

A desktop-publishing application, rebuilt from the ground up as a clean-room
reimplementation of the feature set and working style of Serif PagePlus X9
(the last version, 2015; discontinued, Windows-only).

Goal: the same tools, the same panel/toolbar layout, the same workflow — on
Linux, with a codebase we own. Lay out a page, flow text through linked
frames, place and crop pictures, build tables and calendars, run a preflight
check, and publish a press-ready PDF.

## Status

**P9 is done, and it was the last planned phase: you can install it, open your
own publications, and reach for it.**

The way in is a **Startup Assistant** with X9's five routes and a keyword
search that reaches publication names, page sizes — typing `210 297` finds the
A4 layouts either way up — and template names. Behind it: **eighteen design
templates**, ported layout for layout from the Python PAGEdesigner and set in
*scheme numbers* rather than fixed colours, so a **theme** is a one-click
repaint and not eighteen redrawings; **fourteen themes**; and Jan's **698
PagePlus X8 Premium templates** with Serif's own preview for each, read from
the archive on his disk and never shipped.

Three browsers that open over the canvas and can be pinned — the **Asset
Browser** (seven categories, everything generated from the Smart Shape table
and the texture library, so there is nothing to licence and an asset arrives as
real editable objects in your own scheme colours), the **Gallery** (logos,
flashes and decorative frames, each arriving grouped), and **How To** (24 task
topics, each with a *Do It* button that runs the command it is about).

Around them, the things that make an application an application: **Options** in
nine pages, the last of which lists where every file on the machine is;
**autosave and crash recovery**; **saved workspace layouts** and
restore-last-session; the **Help menu item for item** with Buy Me a Coffee
last; **64 bundled typefaces** compiled in *and* installed; a **35-page User
Guide and a Quick Start, generated from the application's own specification**
so they cannot describe a window this build no longer has; **Check for
Updates**; and an **installer** whose destinations come from the collection's
own XDG resolver — found rather than copied — with `--where`, `--check` and an
uninstaller that takes the application away and leaves your work.

Two assertions worth the space they take: **keyboard parity is asserted**, not
hoped — every binding in the specification is on its action and no two commands
claim the same keys, tool keys included — and a **100-page publication** is
built, saved, reopened and redrawn in a test that asserts turning to pages
81–100 is no slower than turning to pages 1–20.

`docs/FEATURE-PARITY.md` §M is the honest list of what is still owed, and a
test asserts the window's disabled commands are exactly the first four of it.

**P8 is done: the output.** For a page-layout application this is not an
afterthought, it is the product, and the test of it is a file a printer
accepts.

- A **preflight check with 43 checks** against the Python app's four, across
  Document, Text, Pictures, Colour, Geometry and Output. Every issue carries
  the object and the page it is about, so double-clicking a row turns to the
  page and selects the thing at fault. The thresholds are a *profile* — 150
  dpi for a press and 96 for a laser, 300% ink on coated stock and 240% on
  newsprint — so the checks never change and the job decides what counts.
- **A PDF writer of our own**, because `QPdfWriter` cannot write the file this
  application owes its users: PDF/X needs an OutputIntent, XMP and a TrimBox,
  and a spot ink needs a `/Separation` colour space that Qt has no way to
  emit. It is a `QPaintEngine`, so `Render::paintPage()` — the renderer the
  canvas uses — writes the PDF, and a page in the file cannot differ from the
  page on screen. Nine profiles, five of them standards: **PDF/X-1, X-1a,
  X-3, X-4 and X-5.** Bookmarks, slideshows, hyperlinks and AcroForm fields.
- **Printing**: page ranges, copies, collation, scale, fit, tiling, every
  imposition, separations with the spot plates intact, crop and registration
  marks, colour bars, page information, bleed, negative and mirror.
- **A Print/PDF Preview that is the print job** rather than a picture of one:
  it calls the same `Out::sheets()` and `Out::paintSheet()` the printer and
  the PDF writer call, which is the only way a preview can be trusted.
- **EPUB** reflowable or fixed-layout, **EPS** with spot separations and a
  preview, picture export in seven formats, **collect for output** that
  relinks the copy it makes, and the **Canva bridge both ways**.

The acceptance test is a press-ready PDF/X-4 of a bled, spot-coloured 32-page
booklet, and three external tools agree about it: `qpdf --check` finds no
errors, `pdfinfo` reads it as PDF/X-4 (ISO 15930-7), and Ghostscript both
interprets every content stream with errors fatal and separates it into five
plates — Cyan, Magenta, Yellow, Black and the spot.

**P7 is done: tables, charts, calendars and the merge.** A table with a
working spreadsheet in it, charts that are a live view of table data rather
than a copy, calendars that are tables (because `X9` p. 74 says they are),
an event store in iCalendar, connectors that keep hold when their shapes
move, a contents list and an index that rebuild, and a mail and photo merge
that reads CSV, HTML tables, database files and ODBC.

**P6 is done: the application knows what ink is.** A colour is stored in the
space it was authored in — RGB, CMYK, HSL, greyscale, registration, a named
spot ink or a scheme number — and it stays that way from the moment it is typed
to the moment it reaches a plate. RGB is a projection taken at the last
possible instant, when something has to put pixels on a screen, and nothing
upstream of a `QPainter` ever sees one. That is the whole design of the phase,
and it is why a document authored in CMYK with two spot colours separates onto
six plates with the numbers that were typed and no drift.

On top of it: eleven fill types with on-canvas gradient handles and generated
bitmap textures, the same eleven applied to opacity as transparency with
blend modes, eleven line styles with fourteen line endings and photo-based
borders, the sixteen 2D filter effects and a real lit 3D surface with bevel and
lathe profiles, object styles that repaint every object using them when the
style changes, colour schemes that repaint the publication in one click,
Replace Colour across every object and every text run, and ICC colour
management end to end — with the honest admission, where LittleCMS is not
installed, that the conversions are the textbook ones.

**P5: pictures go in, sit where you put them, and are fixed without
leaving the app.** Place a photograph or draw an empty frame in any of fourteen
shapes and drop one in later; pan and zoom it inside its frame; crop it square
by its handles or irregularly by dragging the nodes of an outline; take the
background out; run a stack of filters over it, or over only the part you
brushed; straighten it, fix the red eyes, repair a spot; link it or embed it,
relink it when it moves and re-read it when it changes; and put a QR code on
the page that holds a web address, an email, a phone number, an SMS, a contact
card or a calendar event.

The thing that makes the picture half of it hold together: **a picture's frame
and its content are two rectangles, and everything that moves a picture is a
statement about the relationship between them.** The scaling mode, the
alignment, the pan, the zoom, both square-crop modes, the four crop readouts
and the effective-dpi warning all go through one `Pic::contentRect()`, so they
cannot disagree about where the picture is.

**P4 draws, and it arranges.** You can pull a freehand line with the Pencil,
place a Bézier by hand with the Pen, drag a Smart Shape's slider handle, turn
and shear a selection, bulge a picture through a mesh warp, align and
distribute a row of objects against six references, combine two outlines into
one, group them, step inside the group, cut them and paste them back — and take
every one of those off the page again in one undo.

What makes that possible: **a rectangle, an ellipse, a Smart Shape and a
hand-drawn curve differ only in the path they produce.** One `localPath()` and
one `transform()` are what the bounds, the hit test, the renderer and the
handles all agree about, so an operation written once works on every kind of
object.

P3's foundation holds under it: **the story is held apart from the frames that
show it.** A text frame holds a story id and nothing else about the text.
Delete a frame from the middle of a chain and no character moves, because the
characters were never in the frame.

What works, in one list:

- the window **built from `spec/ui-spec.json`** — all 11 menus and 293 items,
  the Standard, Attributes and Arrange toolbars, the context toolbar swapping
  per tool and per selection, the 19-slot Tools rail with its flyouts, the
  three Studio dock groups, the bottom dock, their 21 panels, the status bar
  and the hint bar;
- the **publication model**: pages, masters, spreads with facing pages,
  objects, the five measurement units, and a snapshot undo stack that coalesces
  a drag into one entry;
- **pages**: add, remove, duplicate, reorder and bulk-manage them, with a real
  **Pages panel** of live thumbnails, drag-to-reorder and bulk master
  assignment;
- **master pages**: several per publication, named, assignable to many pages at
  once, swapped out or added under the ones a page already has, with a per-page
  override — and **Move Repeated Objects to Master Page**, carried over from the
  Python app;
- **layers**, per page: create, duplicate, reorder, merge, lock, hide, keep off
  the press, and move objects between them;
- **guides**: dragged off the rulers, selected and moved with the **Guide
  tool**, duplicated, copied to another page, spaced evenly, locked, and
  **sticky** so the objects snapped to them follow;
- **snapping** over five independent targets — grid, guides, margins, objects
  and dynamic guides — at a tolerance measured in screen pixels, with the dot
  grid and the baseline grid;
- **page numbering**: fields on a master, sections, restarts, Arabic, Roman and
  alphabetic formats with a prefix, and a headers-and-footers dialog;
- **auto-imposition**: booklets and books, N-up and step-and-repeat for cards
  and labels, tiling for posters and banners, panels for folded leaflets — over
  a stock table of paper sizes, Avery label codes and card types — and a
  **booklet view** that shows the sheets as they print;
- the **canvas**: page, spread and booklet layouts, pasteboard, rulers with a
  movable origin, fit page / fit spread / fit width / 1:1 / marquee / wheel
  zoom, pan, and the Pointer tool with eight resize handles;
- **`.pagc`**, versioned, schema in [`docs/FORMATS.md`](docs/FORMATS.md) — and
  it opens the files the Python PAGEdesigner wrote, converting 96-dpi pixels to
  points and saying what it could not place;
- **`.ppp`, read-only**, through the existing `serif-linux` reader;
- **placing a PDF** at its true size;
- **text**: frames with columns, gutters and balancing; the **story model**,
  with linking, unlinking, **AutoFlow** and X9's **auto-flowing frames** that
  make and remove pages as the text grows and shrinks; autofit and
  shrink-on-overflow; **artistic text** and **text on a path**; the caret,
  selection and drag-and-drop editing across a chain of frames;
- **typography**: every character and paragraph property, **GPOS kerning**,
  tracking, baseline shift, horizontal and vertical scale, the seven underline
  styles; justification, keeps, widow and orphan control, X9's three **spacing
  options**, the **baseline grid** and lock-to-baseline;
- **text styles**, paragraph and character, with based-on chains,
  update-from-selection and a next-style;
- **text wrap** — square, tight, jump, left, right — with the wrap outline a
  separate, editable thing from the object's shape and from any crop;
- **anchored objects**, inline or above or below the line, following the text
  across a page;
- bulleted and **numbered lists** with multi-level schemes;
- **Find and Replace** across the publication, and X9's **Format Painter**
  carrying object formatting *and* text formatting;
- **Hunspell** spell check, spell-as-you-type and AutoCorrect, and
  **hyphenation** by Liang's algorithm over the Hunspell family's pattern
  files — both reading the system's dictionaries, and both saying so plainly
  when there are none;
- **font substitution on open**, and a **Fonts panel** with recents,
  favourites, hover preview in the text on the page and swap-all-instances;
- **Fill with Placeholder Text** (`F5`) and **Import Text File** (plain text
  and RTF), carried over from the Python app;
- **curves**: nodes with a handle either side and several subpaths to one
  object, and the whole of node editing — sharp, smooth and symmetric nodes,
  add without changing the shape, delete, join, break, close, reverse,
  smooth — with the **Pencil**'s freehand fit, the **Pen**, the **Straight
  Line** and its constrain increment, and the four boolean operations behind
  **Join Outlines**;
- **Smart Shapes**: all 24 of the rail's shapes, each with up to two
  parameters and an on-canvas slider handle travelling along a line in its own
  box — one slider, one handle and one JSON field for all 24;
- **mesh warp**: a grid of control points over an object, eleven presets and
  Custom, bilinear or Catmull-Rom, extrapolating past its own edges so an
  undragged smooth mesh is exactly the identity rather than nearly it;
- the **Arrange menu** entire: order, align and distribute against six
  references, groups, lock, rotate, shear, flip, duplicate, **Replicate**,
  **Convert to Curves**, **Combine**, **Join Outlines**, **Crop to Shape** and
  **Split** — with the **Transform** and **Align** panels beside it;
- **groups behave as one thing**: a click takes the group, a double-click or
  **Enter Group** steps inside it, Escape steps back out, and the z-order
  gathers a group's members so nothing can sit between them;
- the **Rotate tool** (corners turn, sides shear, a draggable centre), the
  **Mesh Warp tool**, node editing under the Pointer, the **Lasso** with
  Replace/Add/Subtract, Enclose Entirely and Include Locked, the **Magic
  Wand**, which selects a picture's pixels by colour, the **Brush**, which
  paints them, soft-edged or a pencil's hard pixels, the **Eraser**, which
  rubs them out to transparent, and the **Eyedropper**, which picks a colour
  from a picture's own pixels or a shape's own colour, not from the screen —
  plus X9's **tool
  feedback**, the live readout beside the pointer while something is being
  resized, turned, warped or modified;
- an **object clipboard** in a MIME type of our own, holding a fragment of a
  publication rather than text or a picture: a copied text frame brings its
  story, a copied shape the group it was in, two frames of one linked story
  paste as two frames of *one* story, and everything arrives with a fresh id;
- **Edit ▸ Undo History**, a view over the real stack rather than a second
  copy of it that could drift;
- **pictures**: placed at their own size or drawn to a frame, in any of
  **fourteen frame shapes**, with the four scaling modes, six alignments, and
  pan and zoom within the frame; **AutoFlow** a folder of photographs into the
  empty frames; **embed or link**, relink a file that has moved, and re-read
  one that has changed — with the **Images panel** and its report saying which
  are missing, which have moved on and which are too coarse to print;
- **ten picture formats** — PNG, JPEG, TIFF, BMP, GIF, WebP, SVG, PDF,
  Photoshop and the camera-RAW family — as a table and a probe rather than ten
  decoders, so the application knows what it can actually read on the machine
  it is running on and names the package that brings the rest;
- **cropping**: square by the handles in both of X9's modes, irregular by
  dragging the nodes of an editable outline, to any Smart Shape, or traced
  round the subject — with a feathered edge, and the crop outline kept a
  separate thing from the wrap outline;
- **Cutout**: a uniform background, the background connected to the edges, or
  keep-and-discard brushes — with feather and a matte, and all of it
  **non-destructive**, so it can be reopened a week later and the brush eased
  off;
- **Photo Filters**: nineteen filters in a stack whose order matters, each
  brushable onto part of the picture, with savable favourite combinations —
  also non-destructive, so a brightness of +20 is a number to go back and
  change rather than a second copy of the photograph;
- **retouching**: straighten inside the frame, red-eye, and spot repair;
- **QR codes** that hold what they say rather than a picture of it: plain
  text, a web address, an email, a telephone number, an SMS, a vCard or an
  iCalendar event, at any of the four error-correction levels, encoded to
  ISO/IEC 18004 and checked against an independent decoder;
- the shared **`just a...` picture library**, read where it lives and shared
  with the other apps in the collection;
- **Export as Picture** at 300 dpi — the selection, or the whole page — and
  **Tools ▸ Convert to ▸ Picture**.

A command the specification names but this phase does not implement is present
and **disabled**, with the phase that brings it in its tooltip. The window is
the specified window from the first phase; what is not built says so.

Every parity section — A through L — is owned by a phase that has landed:
A, B, C, D, E, F, G, H, I and J by P1 to P8, and K and L by P9. They are
complete apart from the individual lines §M lists, each of which says in
place why it is still owed.

One section J line is owed and says why in place: **text in a published PDF
is written as outlines rather than as text.** The marks on the page are
exactly right and the PDF/X font clause is satisfied trivially, which is why
every DTP application offers it as "text as curves" — but the text cannot be
searched or copied. Real glyphs need the glyph indices Qt only exposes
through private API, so it is a text-engine change rather than a PDF one.
The Publish PDF dialog says so rather than leaving it to be discovered.

One section G line is owed and says why in place: **placing a GRAPHICartist
`.jai` design** needs that application to be able to export a picture from a
document, which its current build cannot do. The placement, linking and
update machinery is the same for a `.jai` as for a photograph the moment
something can render one.

The umbrella task is [JAN-163](/JAN/issues/JAN-163); P0 is
[JAN-166](/JAN/issues/JAN-166), P1 is [JAN-167](/JAN/issues/JAN-167), P2 is
[JAN-168](/JAN/issues/JAN-168), P3 is [JAN-169](/JAN/issues/JAN-169), P4 is
[JAN-170](/JAN/issues/JAN-170), P5 is [JAN-171](/JAN/issues/JAN-171), P6 is
[JAN-172](/JAN/issues/JAN-172), P7 is [JAN-173](/JAN/issues/JAN-173), P8 is
[JAN-174](/JAN/issues/JAN-174) and P9 is [JAN-175](/JAN/issues/JAN-175).

Read, in this order:

| Document | What it settles |
| --- | --- |
| [`docs/CLEAN-ROOM.md`](docs/CLEAN-ROOM.md) | **Read this before writing any code.** What we may and may not look at. |
| [`docs/STACK.md`](docs/STACK.md) | C++17 + Qt 6 Widgets. A compiled program, not a web application. |
| [`docs/FEATURE-PARITY.md`](docs/FEATURE-PARITY.md) | Every behaviour we owe, by guide chapter, with the phase that owns it. |
| [`docs/UI-SPEC.md`](docs/UI-SPEC.md) | The whole interface, region by region and control by control. P1 is assembly against this. |
| [`docs/DESIGN-TOKENS.md`](docs/DESIGN-TOKENS.md) | Colour, metric, type and spacing tokens, light and dark. |
| [`docs/ICONS.md`](docs/ICONS.md) | The icon set, and how to add to it. |
| [`docs/CARRY-OVER.md`](docs/CARRY-OVER.md) | What the existing Python PAGEdesigner has that PagePlus did not, and which of it comes across. |
| `docs/reference/` | Serif's own published guides — our behavioural spec. |

## Building and installing

```sh
cmake -S . -B build
flock /var/tmp/paperclip-build.lock cmake --build build -j2  # the app, icons, spec
ctest --test-dir build                                      # lints, model, window
cmake --install build --prefix ~/.local                     # binary, .desktop, MIME
```

Or, the supported way, which puts it where your desktop session will find it:

```sh
cmake -S . -B build
flock /var/tmp/paperclip-build.lock cmake --build build -j2
./install.sh                # install or upgrade, as "just a... PAGEdesigner"
./install.sh --replace      # the same, and hide the Python build's menu entry
./install.sh --restore      # show the Python build's entry again
./install.sh --where        # print the destinations, and where each came from
./install.sh --check        # does the install match this checkout, and is it
                            # where your session looks?
./install.sh --force        # install even when `main` has commits this tree
                            # has not — a one-off, and recorded as one
./uninstall.sh              # take it away, and leave your work
```

The binary comes from `build/` unless you say otherwise — `./install.sh
--build-dir <dir>`, or `PAGEDESIGNER_BUILD_DIR` in the environment. `ctest`
passes its own binary directory in that way, so `ctest -R install-destinations`
passes from an out-of-tree build and not only from `<source>/build`.

**`-j2`, and the `flock`, are not decoration.** This builds on one desktop that
is also Jan's, 8 cores and 16 GB shared by every agent run, the Paperclip server
and Postgres. `cmake --build build` with no `-j` is one compiler per core under
Ninja, and one `cc1plus` translation unit in this tree was measured at 998 MB:
eight of them is more memory than everything here has to spend, which is how a
2.7 s test case came back at 312 s with 12 GB in swap and read as a regression
in the theme code. The lock is a single path on the machine — not in the
checkout, where a worktree per branch means a lock per branch and nothing
contending — so a PAGEdesigner compile also queues behind a GRAPHICartist one.
`PAPERCLIP_BUILD_LOCK` overrides the path. Agents should go through
`guarded-build.sh` in the `machine-capacity-and-measurement-trust` skill, which
takes the same lock, hardcodes `-j2`, and refuses to start while the box is in
swap so that a timing it produces is evidence:

```sh
SKILLDIR=/home/jan/.paperclip/instances/default/skills/e09016e9-2b96-4f9b-896a-4228c50f893c/machine-capacity-and-measurement-trust

bash "$SKILLDIR/guarded-build.sh" build --target tst_spec       # cmake --build build -j2 --target tst_spec
bash "$SKILLDIR/guarded-build.sh" --cmd ./build/tests/tst_spec  # a test binary, under the same lock
```

`bash <path>`, not the path alone: the skill files are materialized mode `0644`,
so executing one directly is exit **126**. And put **only the path** in the
variable — the common agent shell is zsh, which does not word-split an unquoted
expansion, so `GUARD="bash $SKILLDIR/guarded-build.sh"; $GUARD …` is parsed as a
single command *name* and dies at exit **127 before the guard is ever reached**
(and `~` does not expand inside the quotes either). A 127 naming
`guarded-build.sh` is that trap, not a missing guard, and is never a reason to
fall back to a bare `cmake --build` — see `CLAUDE.md` for the full rules.

**One case by name.** `./build/app/tests/tst_window <caseName>` runs a single
case, which is how you iterate without paying four minutes for the whole of
`tst_window`; `-functions` lists them all. It needs nothing in the environment.
That is worth saying because it was not true until JAN-544: `ctest` gives every
test the platform plugin and the theme-file override it needs through an
`ENVIRONMENT` property, a bare invocation got none of it, and with no display to
fall back on the run aborted with **exit 134 and not one line of output** —
inside `QApplication`'s constructor, before QTestLib's banner, so a core dump
with nothing in it was the whole of the report. Each test now defaults that
environment for itself where the caller has given it none
(`app/tests/TestEnvironment.h`), and `ctest -R bare-test-invocation` is the run
that proves it still does — every test binary, with the variables stripped and
no display, asked to list its cases.

**The name.** "just a... PAGEdesigner" — the same name the Python build's entry
carries. A plain install never touches that entry. Two entries with one name is
worse than no entry at all, so the install warns when the Python one is still
showing; `--replace` **hides** it rather than deleting it — it belongs to
another repository — and `--restore` puts it back. `--check` measures the
collision rather than trusting it. (Until JAN-1114 the default install added a
suffix to keep the two apart; the Python entry is hidden now, and Jan asked
for the suffix to go.)

The destinations are resolved from the desktop **session's** environment and
never from the shell the installer runs in, by the collection's own
`tools/xdg-session-paths.sh` — *found* rather than copied, which is the JAN-78
fix as this project was asked to make it. `tools/session-paths.sh` says why,
and `./install.sh --where` says which copy it used.

**The branch.** An install replaces the whole application and not just the
change the branch you are on made to it, so installing from a tree that `main`
has moved past takes other people's landed work off the machine and says
nothing — which is what happened to four of the seven Python applications on
5 December, with nine worktrees of this fleet live at the time. So an install
**refuses** to run from a tree that is not a descendant of `main`, names the
commits that would be lost, and offers `--force` for a deliberate one-off; and
every install writes `.installed-from` beside its payload, naming the commit,
the branch and the worktree it came from, which `--where` prints and `--check`
reports against the checkout you are standing in. `cmake --install` is guarded
the same way, through `app/CMakeLists.txt`, with `INSTALL_SOURCE_GUARD_FORCE=1`
as the escape it has no flag for. `tools/install-source-guard.sh` is all of it,
and the reasoning; the collection's `tools/test-install-guard.sh` is the suite,
and it keeps this copy byte-for-byte identical to the other two.

Needs Qt 6.5 or newer with Widgets, Network, Svg, PrintSupport, Pdf and Test.
To build only the generators — which need nothing but CMake and a C++17 compiler —
configure with `-DPAGEDESIGNER_BUILD_APP=OFF`.

Reading a Serif `.ppp` additionally needs `python3` and Jan's `serif-linux`
reader; the application finds it at `$PAGEDESIGNER_SERIF_LINUX`, then
`~/Documents/Development/serif-linux`, then
`/usr/share/pagedesigner/serif-linux`, and says so plainly when it finds none.

A `.ppp` can also *name* a picture it does not carry — Serif linked its own
theme backgrounds, social icons and placeholders out of its install tree and
kept only the path. Those resolve against `assets/theme-assets/`, which is in
this repository and is installed beside the reader: fourteen files, 253 KiB,
the one named exception to "no Serif content ships" and the only Serif content
whose absence would make a file *you* opened come in wrong — silently, as blank
frames (`docs/THIRD-PARTY.md` §2.2, `assets/theme-assets/README.md`).
`$SERIF_THEME_ASSETS` overrides where it is looked for. `docs/FORMATS.md` §4.3.

There is no manual step and no second language toolchain in the build: both
generators are C++17 host tools built by the same CMake project.

| Input | Tool | Output |
| --- | --- | --- |
| `tools/icongen/icons_*.cpp` | `icongen` | `assets/icons/` — 436 SVGs, `sprite.svg`, `index.json`, `icons.qrc`, `contact-sheet.html` |
| `docs/UI-SPEC.md` | `specgen` | `spec/ui-spec.json` |
| `docs/DESIGN-TOKENS.md` | `specgen` | `spec/tokens.json` |
| the specification, `app/src/asset/`, `app/src/app/` | `guidegen` | `docs/guide/` — the User Guide and the Quick Start, HTML and PDF |

`guidegen` links the application's own core, which is what makes "the guide
describes this build" true rather than hoped: a menu item added tomorrow is in
the guide the next time `cmake --build build --target guides` runs, and
`ctest -R guides-lint` fails while it is not.

Every generated artefact here is a function of the repository and of nothing
else — not of the machine that generated it. The guide's **Where** table is
the one place that could have gone the other way, and it prints the XDG roots
(`$XDG_DATA_HOME/…`) rather than this session's resolution of them: a printed
path from somebody else's session is worse than no path at all, and an
artefact that depends on the environment turns its own lint into a test of
whoever generated it. `guidegen` refuses to write a guide containing the
session's own directories, and `ctest -R guides-portable` runs the lint again
under a different `$HOME` and different XDG directories. `pagedesigner
--paths` and **Tools ▸ Options ▸ Where** are where the resolved answer lives.

That includes the two PDFs, which are the files `install.sh` actually installs.
Qt stamps the clock into a finished PDF, and numbers its embedded font subsets
in the order of a hash table the OS seeds afresh every run — so the same guide
printed twice used to differ in most of its bytes, which left the lint nothing
to compare and committed a fifth of a megabyte of binary on every regeneration.
Both are pinned, so regenerating the guides without changing them now leaves
`git status` empty and a stale PDF fails `guides-lint` exactly as a stale HTML
file does.

A **count** out of the user's own folders is the same mistake as a path out of
them, and it hid for longer: the Asset Browser's Pictures row and the
Gallery's My Designs row list the user's own library, so the committed guide
recorded the generating machine's file count and `guides-lint` then failed for
everybody whose library was not empty. Those rows now read "yours" by which
category they are rather than by how many it happens to hold, and `ctest -R
guides-populated` runs the lint a third time under a `$HOME` with a picture in
it — the case neither run above can catch, because where the user's folders
are empty a count and "yours" agree.

The Asset Browser's other three counts went the same way for a second reason
as soon as it learned to read Serif's asset packs: Graphics, Backgrounds and
Picture Frames hold the packs' artwork too where Jan's archive is attached, so
the guide recorded 679 graphics on his machine and 33 everywhere else. A
committed guide says what this repository *draws*, so `guidegen` reads no
packs at all — one `qputenv` in `main()` beside the ones that pin the time
zone and the hash seed, rather than a discount in every table that might ever
count one — and `tst_ppack` runs `guidegen --check` with a pack of its own
making in reach and then with none, which has to come out the same both times.

The markdown and the geometry table are the source of truth. The JSON and the
SVGs are build outputs and are never hand-edited — but they *are* committed,
so a reader of the repository can see what the spec resolves to without
building it.

## Committing

Work goes on a branch named after its issue and lands on `main` by merge, and
there is a hook in the repository that holds to it:

```sh
tools/githooks/install.sh             # once per clone, and again after a hook changes
tools/githooks/install.sh --status    # is what is installed what is in the tree?
```

It installs `tools/githooks/pre-commit`, which refuses a direct commit onto
`main`. Branch commits and merges are untouched — git runs `pre-merge-commit`
for a merge, so landing a reviewed branch still works, and a merge that
conflicts and is finished off with `git commit` is let through too — and `git
commit --no-verify` is there when you mean it.

It is worth one sentence on why that hook is *copied* into the repository's
`hooks` directory rather than pointed at with `core.hooksPath`. A relative
`core.hooksPath` resolves against each worktree's own checked-out tree, so the
guard would exist only on the branches that happen to contain it, and would be
missing exactly where it is wanted — on a worktree sitting on `main`. The
copy applies to every worktree whatever each has checked out. Measured both
ways on JAN-301.

Six unreviewed commits reached a workspace's `main` in ninety minutes on
5 December 2026, which is what the guard is for (JAN-290, JAN-301).

### Saying which files you are writing

The same hook carries a second, independent check, and the reason is the other
half of the same problem. Eight worktrees here share one `.git`, and one of
them — `_default` — is handed to whichever run has no branch of its own. Three
separate runs have now been given it still carrying the previous run's
uncommitted work; the third time, twelve modified files belonging to JAN-309.
A run that then types `git add -A`, or `git commit -a`, commits all twelve
under the wrong issue, and nobody is told.

```sh
tools/claim-paths.sh app/src/ui/MainWindowApp.cpp app/tests/tst_theme.cpp
tools/claim-paths.sh --add docs/UI-SPEC.md
tools/claim-paths.sh --list                      who holds what
tools/claim-paths.sh --release                   when you are done
```

No lock fixes this. A lock works for a build because a build is an interval —
take, build, release — but an edit is held across a whole session, and what
goes wrong is not two writers at one instant, it is one writer staging
another's unfinished work. Saying so out loud does fix it. A claim is a note in
the shared `.git` directory naming the paths a run owns, which makes two things
possible: a second claim on the same path is refused *at claim time*, before
either side has done any damage, and `pre-commit` can refuse a commit that
stages a path somebody else still holds.

Claiming is voluntary; honouring a claim is not. Claim nothing and you are left
alone, but you still cannot commit over somebody else's claim — so this is
worth something from the first run that uses it and does not need everyone to
adopt it at once, which is also what makes it safe to install over work already
in flight. Claim something and `pre-commit` also holds you to your own list,
which is what catches `git add -A` and `git commit -a` sweeping up whatever
else is lying in the tree. A directory claim covers what is under it.

The claim registry lives beside the repository's own `.git`, and the helper
resolves it from *its own* location rather than from the working directory, so
running another checkout's copy of the script cannot file a claim here. That
mismatch is refused outright (JAN-611, JAN-623).

```
PAGEDESIGNER_CLAIM_TTL_HOURS=8      how long before a claim is assumed abandoned
PAGEDESIGNER_SKIP_CLAIM_CHECK=1     commit anyway, and say why in the message
```

The override is for the claim check only; the main-guard above answers to
`--no-verify` and nothing else. The two are complements and each is blind to
what the other catches, which is why they share one hook rather than one
replacing the other. Merges, rebases, cherry-picks and reverts are skipped by
the claim check: they stage what the operation replays, which is nobody's
`git add`.

Both checks have a test suite, and it is not decoration — of the sixteen cases
written for the sibling project, two found bugs that reading the code had not,
including a bare `case` that made the guard refuse every commit it was asked
about. Folding two guards into one hook is exactly where the next such mistake
would hide:

```sh
tools/githooks/test-guard.sh         # the two guards, against a throwaway repository
tools/tests/claim-paths.test.sh      # where the registry is allowed to live
```

None of this is as good as a checkout per run. It is what is available without
one — see JAN-340, JAN-347 and JAN-348.

### Landing — the other half of committing

A commit on a branch is not work anybody can run. The branch has to reach
`main`, and the check for that is one line:

```sh
git merge-base --is-ancestor <head> origin/main
```

That is the line nobody runs. Nine cards were closed `done` on work that never
landed — JAN-212, JAN-233, JAN-268, JAN-200, JAN-339, JAN-352, JAN-540,
JAN-251, JAN-504 — and every one was found by somebody who happened to look,
up to eight days later (JAN-557).

So it is asked mechanically instead:

```sh
tools/merge-audit.py                    # every closed card, every repository
tools/merge-audit.py --issue JAN-251    # one card, before closing it
tools/merge-audit.py --since 2026-12-01 # only cards closed since a date
```

It reads the board's closed cards and their `pull_request`, `branch` and
`commit` work products, resolves each head commit, and asks GitHub whether it
is an ancestor of that repository's default branch. Exit status is the answer:
`0` read, and landed; `1` something is stranded; `2` the audit could not run;
`3` it ran and could not answer every row. Only `0` is a pass — `unknown` used
to fall between the stranded set and the landed one and exit `0`, so a run that
verified nothing read as "safe to close" (JAN-635). A merged pull request counts
as landed even though a squash rewrites the commit, and a work product may record
`metadata.landedAs: "<sha>"` for work re-landed by hand — a claim the audit
verifies rather than believes. A work product's own `status` field is never
trusted; `status: "merged"` on a head that is not an ancestor is the exact lie
being looked for.

A card takes the worst of its work products, which let a record the card had
already replaced outvote one that landed: JAN-630 carried a merged pull request
and a phantom branch with no `url` and no `externalId`, and read undetermined on
the strength of the phantom. A work product marked `metadata.doNotLand` that
names a `metadata.supersededBy` is therefore `retired` and stops voting — but
only once the audit has checked the replacement it names and found *that*
landed, on the same card. The retirement rests on the replacement's measured
verdict, never on either record's `status`, and setting the dead one's status to
`archived` correctly does not move the verdict. Retired rows are listed in the
report rather than dropped, and count neither for nor against the card.

Retirement needs a replacement, and some work has none. The first board-wide
sweep ended with three rows that were live, unlanded, re-measured and correctly
red, with nothing anywhere to retire them against: `jan65-rust-spike`, on a
feature that has never worked, and `jan-51/audiveris-step-timeout` — both in
repositories parked on 2026-12-03. The gate sat at `1` on work nobody intends to
do, and the ways out of that were all lies. So the board's own decision gets a
verdict, `withdrawn`, and is kept apart from everything the tool measures: a
record carrying `metadata.withdrawn` with a **`reason`** and a **`decidedBy`**
stops voting and is printed in its own section of the report with the decision
and the decider beside it, still described as the unmerged branch it still is.
It is fenced on both sides, because a clearance that needs no evidence is how a
genuinely stranded card would be tidied away: `status: "archived"` and a bare
`withdrawn: true` buy nothing, half a decision buys nothing, a measurement is
never overwritten, and — as with retirement — a card cleared by nothing but
decisions is undetermined rather than green, because it has been read by nobody.
Deleting `metadata.withdrawn` brings the row back exactly as it was.
`ctest -R merge-audit-withdraw` holds the fence (JAN-675).

An answer is only as good as the repository it was asked of. That comes from
the work product's `url`, an `owner/repo#ref` `externalId`, its own
`metadata.repository`, or a sibling work product naming one of those — and only
as a last resort from the checkout of the project the card is filed in, which
is the one pure guess of the five. A card can be filed in this project because
this is where the agents' tooling lives while its branch is in another
repository, and then the wrong remote can only answer "the ref has gone
missing", which reads as stranded work rather than as a misdirected question.
Eight work products across seven cards were being asked of the wrong remote, or
of none, until `metadata.repository` was read (JAN-609, JAN-618). Any verdict
but `landed` now names where the repository came from, and
`ctest -R merge-audit-repo` holds the order.

The ref it asks about is ranked the same way and had the same hole one field
over: with `externalId` null the audit read no ref at all, and seven products on
six cards whose branch or sha is recorded only in `metadata` reported "no
checkable GitHub repo/ref" — a gap in the audit printed as a gap in the record.
A ref now comes from `url`, from an `owner/repo#ref` or `owner/repo@ref`
`externalId`, from a `metadata.url`, and then from the field metadata uses for
that kind of product: `number` for a pull request, `branch` for a branch, a sha
for a commit. Six of the seven became verified verdicts, all `landed`
(JAN-625). A **`commit` never takes a branch name for a ref**, however plainly
one is recorded — 52 of them record `metadata.branch` — because
`commits/master` answers about the tip of master, which is an ancestor of the
default branch by construction, and would report an unpushed commit as landed.
That is the one way this tool could be worse than not running it, so it is a
test case rather than a comment.

Both of those made the reader better at a record that was already written. They
do nothing for a record written without the field that makes it readable, and
most of them are. Of the 449 git work products on `done` cards, **48 rows across
39 cards recorded a sha or a branch and no repository at all** — `url` null on
45, `metadata.repository` absent on 47, so all five routes above came back empty
and the audit could only answer `unresolved`, which is not a pass (JAN-682). The
shape is always the same: an agent recorded the sha it had just committed and
never recorded which repository it committed to. None of it was lost work. A
`git log --all` across the local checkouts placed 54 of the 55 rows in seconds,
and once the repository was recorded 44 of them resolved to `landed` and 8 to
`stranded` — verdicts about the work instead of about the record. The 55th is in
a git repository with no remote of any kind, which is the honest answer and a
different finding.

So the record is now written off the checkout, where the repository is a fact
rather than something to remember:

```sh
tools/record-git-work-product.py --issue JAN-682 --type branch \
    --repo /home/jan/src/graphicartist --ref jan682-widget-row
tools/record-git-work-product.py --issue JAN-682 --type commit \
    --repo . --ref 1a2b3c4 --dry-run
```

It reads `owner/repo` off that checkout's GitHub remote, resolves the ref to a
full sha, and writes the repository into `externalId`, `url` **and**
`metadata.repository` — the first three routes `parse_ref` reads. A `commit`
records the resolved sha and never a branch name; a `branch` records
`metadata.headCommit` as well as its name, which is the only thing left to ask
about once the branch is deleted, and is what rescued three of JAN-682's rows.
`POST /work-products` is Paperclip's and cannot be made to refuse a
repository-less record, so the refusal is here: **a checkout with no GitHub
remote gets no `branch` or `commit` record at all** (exit 64), because such a
record is not a weaker record, it is a question nobody can be asked. Record the
work as an `artifact` with the path in its summary instead; that claims no
repository and is not audited as though it did. `ctest -R record-git-work-product`
holds the two tools to one contract by round-tripping every body it writes
through the audit's own `parse_ref`.

Two record shapes from that sweep are worth naming, because both read as lost
work and neither was. A **local filesystem path in the repo half of
`externalId`** (`/home/jan/src/graphicartist#jan592-...`) outranks a correct
`metadata.repository`, so the audit went and asked a remote that does not exist.
And a **`file:///home/jan/src/...` url** is not a weaker url: `parse_ref` stops
on a non-github url before it reads any metadata, so it defeats the rest of the
record too.

It also has to be able to ask at all. It reached GitHub only through `gh api`,
so in a run with no managed GitHub identity every call failed and every row came
back `undetermined` — which reads as stranded work. It read that way to an agent
on 2026-12-14, which told Jan that JAN-609 was `done` on a branch that had never
been pushed and asked him to reopen it; the branch had been pushed and merged
two weeks earlier (JAN-635). So there are two transports underneath it, and they
are not interchangeable.

**Anonymous `api.github.com`** comes first, because these repositories are
public and the REST API answers a credential-less GET perfectly well — it is the
authenticated read without the credential, pull requests included. That last
part is the whole reason it exists: a branch merged and then deleted is the
*normal* end state of merged work, and it leaves no ref and no ancestry to read,
so only the PR says it landed. JAN-552 came back `undetermined` for work that
had merged two days earlier as PR #20, with the branch deleted on merge — two
independent reasons to find nothing and no way to tell either from a real
verdict (JAN-590). Its limit is 60 requests an hour, which is a single-card gate
run many times over and a board-wide sweep not once.

**The git protocol** comes last and has the opposite trade: anonymous
`ls-remote` plus a blobless fetch of `https://github.com/<owner>/<repo>.git`
needs no token and is on no quota at all (JAN-604), so it keeps answering when
nothing else does, and it settles ref existence, tip shas and ancestry exactly —
but it cannot see a pull request.

Which transport answered is on the report, because a verdict reached without the
API is still a verdict and a reader should be able to see which one it was. Two
limits are stated rather than papered over. Pull requests are invisible to the
git protocol, so a branch that is still on the remote with a head that is not an
ancestor stays *undetermined* — a squash or rebase merge leaves exactly that
shape, and only the API can tell them apart; reaching that row at all means the
anonymous quota was spent too, since an anonymous read does see pull requests.
And only public repositories can be read without an identity by either
transport; a private one answers the git probe by asking for a username, so that
row says the repository could not be read anonymously and this run has no
identity, never that the ref is gone. `ctest -R merge-audit-transport` and
`ctest -R merge-audit-anon` stub all three transports and hold this without a
network or a credential.

Falling back is not free, so the audit will not do it on a guess. `gh` failing
for want of a credential is remembered once and not re-paid for on every one of
hundreds of reads — but that latch is **confirmed against `gh` itself** before it
is believed, because a single invocation can fail that way while the run's
identity is perfectly alive: under this sweep's own concurrency the Paperclip
launcher intermittently loses the race to fetch the token and the call runs
bare, printing exactly the wording a dead identity prints. Taking that one
reading at face value downgrades every later row to a transport that cannot see
pull requests, which silently turns `stranded` rows into `undetermined` ones —
the gate under-reporting the one thing it exists to find. Measured on
2026-12-15: two sweeps minutes apart on the same live token reported 2 stranded
cards and then 10. A transient read — the launcher's
`broker_transport_unavailable`, or a 5xx from GitHub — is retried once instead,
and a board-wide sweep now returns the same verdicts run to run.

What a caller actually acts on is the exit status, and that had the inverse of
the same fault. `0` meant "nothing stranded", and `unknown` was not stranded —
so the credential-less run that reported `undetermined` for every row **exited
0**, and a gate reading `0` as "safe to close" closed every card it checked
without having checked any of them. An audit that passes vacuously is not an
audit. `0` now means *read, and landed*; anything unanswered is `3`, which is
non-zero and deliberately not `1`, because "nobody knows yet, re-run this with
credentials" and "reopen this card" are different instructions and conflating
them is how JAN-635 started. `2` still means the audit could not run at all. The
report prints the status it is about to exit with, so a reader does not have to
infer it from prose (JAN-635).

**The rule it exists to enforce:** a card whose work sits in an unmerged branch
or an open pull request is `in_review`, not `done`. The pull request *is* the
review. `done` means a person can run it — verified, not assumed.

### The class the merge audit cannot see

That audit asks whether a head commit is an ancestor of the default branch, and
that question cannot be asked of work with no head commit. JAN-843: JAN-661's
undo-selection fix was reported `done` *and verified* while existing only as
five staged files in the `_default` worktree — no branch, no commit, no ref of
any kind. `merge-audit.py` resolves a card's work products against a ref, found
none, and said nothing, so the card read as landed. A branch count cannot see
this class either, because there is no branch to count.

```sh
tools/worktree-sweep.sh                 # every worktree sharing this .git
tools/worktree-sweep.sh app/src docs    # or only these paths
tools/tests/worktree-sweep.test.sh      # eight cases, throwaway repositories
```

`0` nothing, `1` source changes are **staged** somewhere — in an index, in no
commit, on no remote — `3` uncommitted but none of it staged, or a registered
worktree that could not be read, `2` the sweep could not run. The 1/3 split is
`merge-audit.py`'s, for its reason: "this is broken" and "look at this" are
different instructions.

Two details are load-bearing, because getting them wrong is what made a
hand-rolled sweep of this fleet read clean while two worktrees were holding
work. A linked worktree's `.git` is a **file**, so `find <roots> -type d -name
.git` matches only full clones — that sweep saw 3 of 51 checkouts, which is why
worktrees are enumerated from git itself. And an unresolved merge (`UU`) is
staged work *and* a worktree nobody can commit from, so scoring only `^[MARD]`
calls it clean. Both have a case in the test file.

What the sweep cannot tell you is whether staged work is *lost* or merely
*debris*: content already on `main` by another route looks identical in an
index. Both were live when this landed — JAN-661's five files were real, and a
half-finished merge in `/var/tmp/jan655-combined` held 847 staged lines that
were already on `main`. So the sweep names the worktree and a person reads the
diff; it does not guess (JAN-821).

## Why a rebuild and not a patch

There is already a **just a... PAGEdesigner** on Jan's disk:
`~/src/just-a-collection-of-apps/apps/pagecreator/pagecreator.py`, version
1.48-00, 16,596 lines of PySide6 in one file. It works, Jan uses it, and it
has real features PagePlus never had (see `docs/CARRY-OVER.md`).

It is also, by lineage, **WEBcreator with a print coat of paint**. Its tool
rail still offers Navigation Bar, Form, Search Box, Share Buttons, HTML Code,
YouTube Video, Google Map and News Feed; its menus still carry Custom CSS,
View HTML and three SEO dialogs; its document model is a *site* of *pages*
with a `.pagc` extension, and its native export path is HTML. A DTP
application's document is a press sheet, not a website, and the two models
disagree about almost everything that matters downstream — colour (CMYK and
spot, not sRGB), units (points and millimetres, not pixels), bleed, overprint,
imposition, text that flows between linked frames across spreads.

So the same conclusion as **just a... GRAPHICartist** reached about
DRAWmaster: rebuild, and carry the good parts forward deliberately. The
existing app is not deleted and not frozen — it keeps working and keeps being
installable until this one can replace it.

## Naming

The app is **just a... PAGEdesigner**, which is what the current app already
calls itself (`APP = "just a... PAGEdesigner"`) and what the collection's
site page is named (`docs/pagedesigner.html`). It is **not** renamed the way
DRAWmaster became GRAPHICartist — that rename was Jan's instruction on
JAN-145/JAN-147 about *that* app, and no equivalent instruction exists here.

Two legacy spellings live on disk and are deliberately left alone for now:

- the directory and binary name **`pagecreator`**, and the organisation
  string **`justapagecreator`**, which `QSettings` and `QStandardPaths`
  build the config and data directories from;
- the document extension **`.pagc`**, which every publication Jan has saved
  is named with.

An extension is a compatibility promise rather than branding, and renaming a
settings directory moves a person's preferences out from under them. If
either is to change it needs its own decision and a migration, the way
`Migrate::legacyDirectories()` does it in GRAPHICartist.

## Layout

```
just-a-pagedesigner/
├── app/                  the application: C++17, Qt 6 Widgets      (P1)
│   ├── app.qss           the stylesheet, written in design tokens
│   ├── src/
│   │   ├── doc/          Units, Publication, UndoStack, PagcFile, PppImport,
│   │   │                 Imposition, Snapping                      (P2)
│   │   │                 TextFlow — the publication's half of the text (P3)
│   │   │                 Curve, SmartShape, MeshWarp, Arrange      (P4)
│   │   │                 Pictures — placing, linking, the report   (P5)
│   │   │                 Effects, ObjectStyle, Colours             (P6)
│   │   ├── colour/       Colour, Palette, Scheme, Pipeline, Cms, Fill
│   │   │                 — the print colour pipeline               (P6)
│   │   ├── content/      Table, Formula, Chart, Calendar, Events, Toc,
│   │   │                 Connector, Merge                          (P7)
│   │   │                 Form — PDF form fields                    (P8)
│   │   ├── out/          Preflight, PrintJob, Pdf, PdfDevice, PdfExport,
│   │   │                 Epub, Eps, PictureExport, Collect, Canva,
│   │   │                 Zip — everything that leaves the app      (P8)
│   │   ├── pic/          ImageStore, Picture, PhotoFilter, Cutout,
│   │   │                 Mask, QrCode, PictureLibrary              (P5)
│   │   │                 Texture — generated fills and borders     (P6)
│   │   ├── text/         Story, TextFormat, TextStyles, TextLayout,
│   │   │                 Hyphenator, SpellChecker, FindReplace,
│   │   │                 PathText, Placeholder, FontCatalogue      (P3)
│   │   ├── ui/           MainWindow, CanvasView, Ruler, Render,
│   │   │                 PagesPanel, LayersPanel, Dialogs          (P2)
│   │   │                 TextEditor, TextPanels, TextDialogs       (P3)
│   │   │                 CanvasTools, ObjectPanels,
│   │   │                 MainWindowObjects                         (P4)
│   │   │                 CanvasPictures, PictureDialogs,
│   │   │                 ImagesPanel, MainWindowPictures           (P5)
│   │   │                 Paint, Filters, CanvasColour, ColourPanels,
│   │   │                 ColourDialogs, MainWindowColour           (P6)
│   │   │                 ContentPanels, ContentDialogs, MergeDialogs,
│   │   │                 CanvasContent, MainWindowContent          (P7)
│   │   │                 OutputDialogs, PrintPreview,
│   │   │                 MainWindowOutput                          (P8)
│   │   └── *.cpp         Tokens, UiSpec, IconLoader — the spec, loaded
│   └── tests/            units, model, imposition, format, text, objects,
│                         pictures, colour, content, publish, the window
├── assets/
│   ├── brand/icon.svg    the application icon                      (P1)
│   └── icons/            436 generated SVGs, sprite, index, .qrc   (P0)
├── docs/                 the specification, and Serif's guides
│   ├── UI-SPEC.md  DESIGN-TOKENS.md  ICONS.md                      (P0)
│   ├── FORMATS.md        .pagc, .ppp and PDF, and why each is so   (P1)
│   └── reference/
├── packaging/            .desktop and the MIME definition          (P1)
├── spec/                 ui-spec.json, tokens.json — generated     (P0)
├── tests/                tst_spec.cpp — the generators' own test   (P0)
└── tools/
    ├── claim-paths.sh    say which files this run is writing
    ├── githooks/         the commit guard, its installer, its tests
    ├── icongen/          the icon geometry table and its emitter   (P0)
    ├── merge-audit.py    did the closed work actually land?
    ├── ppp-read.py       the Serif reader, as a helper process     (P1)
    └── specgen/          docs/*.md -> spec/*.json, and the lints   (P0)
```

Nothing in `app/src` hard-codes a menu, a tool order, a toolbar, a panel or a
colour. The specification and the tokens are compiled in as Qt resources and
read at start-up, so changing `docs/UI-SPEC.md` or `docs/DESIGN-TOKENS.md` and
rebuilding changes the window with no C++ edit.

# just a... PAGEdesigner

A desktop-publishing application, rebuilt from the ground up as a clean-room
reimplementation of the feature set and working style of Serif PagePlus X9
(the last version, 2015; discontinued, Windows-only).

Goal: the same tools, the same panel/toolbar layout, the same workflow — on
Linux, with a codebase we own. Lay out a page, flow text through linked
frames, place and crop pictures, build tables and calendars, run a preflight
check, and publish a press-ready PDF.

## Status

**P2 is done: it is a page-layout application.** It opens a window built from
the P0 specification, lays out a page, saves it, and opens it again — and now
it has pages, master pages, layers, guides, snapping, page numbering and an
imposed booklet preview. You can set up a 32-page A5 booklet, see the eight
sheets it prints as in the right order, pull guides off the rulers, snap
objects to them, put a page-number field on a master and watch every page
number itself.

What works, in one list:

- the window **built from `spec/ui-spec.json`** — all 11 menus and 293 items,
  the Standard, Attributes and Arrange toolbars, the context toolbar swapping
  per tool and per selection, the 19-slot Tools rail with its flyouts, the
  three Studio dock groups and their 21 panels, the status bar and the hint bar;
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
- **placing a PDF** at its true size.

A command the specification names but this phase does not implement is present
and **disabled**, with the phase that brings it in its tooltip. The window is
the specified window from the first phase; what is not built says so.

The umbrella task is [JAN-163](/JAN/issues/JAN-163); P0 is
[JAN-166](/JAN/issues/JAN-166), P1 is [JAN-167](/JAN/issues/JAN-167) and P2 is
[JAN-168](/JAN/issues/JAN-168).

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
cmake --build build                         # the app, the icons and the spec
ctest --test-dir build                      # lints, the model, the running window
cmake --install build --prefix ~/.local     # binary, .desktop, MIME, icon
```

Needs Qt 6.5 or newer with Widgets, Svg, PrintSupport, Pdf and Test. To build
only the generators — which need nothing but CMake and a C++17 compiler —
configure with `-DPAGEDESIGNER_BUILD_APP=OFF`.

Reading a Serif `.ppp` additionally needs `python3` and Jan's `serif-linux`
reader; the application finds it at `$PAGEDESIGNER_SERIF_LINUX`, then
`~/Documents/Development/serif-linux`, then
`/usr/share/pagedesigner/serif-linux`, and says so plainly when it finds none.

There is no manual step and no second language toolchain in the build: both
generators are C++17 host tools built by the same CMake project.

| Input | Tool | Output |
| --- | --- | --- |
| `tools/icongen/icons_*.cpp` | `icongen` | `assets/icons/` — 396 SVGs, `sprite.svg`, `index.json`, `icons.qrc`, `contact-sheet.html` |
| `docs/UI-SPEC.md` | `specgen` | `spec/ui-spec.json` |
| `docs/DESIGN-TOKENS.md` | `specgen` | `spec/tokens.json` |

The markdown and the geometry table are the source of truth. The JSON and the
SVGs are build outputs and are never hand-edited — but they *are* committed,
so a reader of the repository can see what the spec resolves to without
building it.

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
│   │   ├── ui/           MainWindow, CanvasView, Ruler, Render,
│   │   │                 PagesPanel, LayersPanel, Dialogs          (P2)
│   │   └── *.cpp         Tokens, UiSpec, IconLoader — the spec, loaded
│   └── tests/            units, model, imposition, format, the running window
├── assets/
│   ├── brand/icon.svg    the application icon                      (P1)
│   └── icons/            396 generated SVGs, sprite, index, .qrc   (P0)
├── docs/                 the specification, and Serif's guides
│   ├── UI-SPEC.md  DESIGN-TOKENS.md  ICONS.md                      (P0)
│   ├── FORMATS.md        .pagc, .ppp and PDF, and why each is so   (P1)
│   └── reference/
├── packaging/            .desktop and the MIME definition          (P1)
├── spec/                 ui-spec.json, tokens.json — generated     (P0)
├── tests/                tst_spec.cpp — the generators' own test   (P0)
└── tools/
    ├── icongen/          the icon geometry table and its emitter   (P0)
    ├── ppp-read.py       the Serif reader, as a helper process     (P1)
    └── specgen/          docs/*.md -> spec/*.json, and the lints   (P0)
```

Nothing in `app/src` hard-codes a menu, a tool order, a toolbar, a panel or a
colour. The specification and the tokens are compiled in as Qt resources and
read at start-up, so changing `docs/UI-SPEC.md` or `docs/DESIGN-TOKENS.md` and
rebuilding changes the window with no C++ edit.

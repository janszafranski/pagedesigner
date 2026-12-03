# just a... PAGEdesigner

A desktop-publishing application, rebuilt from the ground up as a clean-room
reimplementation of the feature set and working style of Serif PagePlus X9
(the last version, 2015; discontinued, Windows-only).

Goal: the same tools, the same panel/toolbar layout, the same workflow — on
Linux, with a codebase we own. Lay out a page, flow text through linked
frames, place and crop pictures, build tables and calendars, run a preflight
check, and publish a press-ready PDF.

## Status

Seeded. This repository currently holds the reference material and the
specification documents; no application code yet. The umbrella task is
[JAN-163](/JAN/issues/JAN-163).

Read, in this order:

| Document | What it settles |
| --- | --- |
| [`docs/CLEAN-ROOM.md`](docs/CLEAN-ROOM.md) | **Read this before writing any code.** What we may and may not look at. |
| [`docs/STACK.md`](docs/STACK.md) | C++17 + Qt 6 Widgets. A compiled program, not a web application. |
| [`docs/FEATURE-PARITY.md`](docs/FEATURE-PARITY.md) | Every behaviour we owe, by guide chapter, with the phase that owns it. |
| [`docs/CARRY-OVER.md`](docs/CARRY-OVER.md) | What the existing Python PAGEdesigner has that PagePlus did not, and which of it comes across. |
| `docs/reference/` | Serif's own published guides — our behavioural spec. |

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

## Layout (planned)

```
just-a-pagedesigner/
├── app/                  the application: C++17, Qt 6 Widgets, CMake
│   ├── src/
│   └── tests/
├── docs/                 the specification, and Serif's guides
│   └── reference/
├── spec/                 machine-readable spec: tokens, UI metrics, icons
├── assets/               icons, fonts, templates
└── tools/                build and check scripts
```

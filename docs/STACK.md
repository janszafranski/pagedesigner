# Stack decision: a native program, not a web application

**C++17 and Qt 6 Widgets.** One compiled binary, native widgets, no web
runtime, no JavaScript, no HTML in the shipped product. Built with CMake,
tested with `Qt6::Test`.

## This is settled, not open

It was settled on the sibling project, by Jan, directly:

> "You do realise that I want a stand-alone program... and not a webapp"
> — Jan, JAN-127

> "Better still... is the electron one an html app? if so...please delete it,
> Stick with the QT" — Jan, JAN-127

GRAPHICartist started on Electron, built a whole TypeScript/pnpm application,
and deleted it. That cost a phase. **Do not spend it again here.** See
`~/src/graphicartist/docs/STACK.md` for the full account.

Electron does produce something you install and double-click, so it is a
"desktop app" by the usual loose definition — but it is a web application in a
window: a Chromium renderer drawing a DOM, with the start-up cost, the memory
floor, the font rendering and the input latency that come with it. That is not
what was asked for.

## Why Qt suits this application in particular

A DTP app is a worse fit for the web stack than a drawing app is:

- **Typography is the product.** Frame text, linked frames, baseline grids,
  GPOS kerning, hyphenation and widow/orphan control need a text engine we can
  drive line by line and measure exactly. Qt gives us `QTextLayout` and
  `QRawFont` at that level. A browser gives us CSS, which decides line breaking
  for us and will not tell us where it put the baselines.
- **Print is the output.** `QPdfWriter`, `QPrinter` and `QPageLayout` are
  print-first APIs with points, millimetres, margins and page sizes as native
  concepts. Printing from a browser is printing a web page.
- **Pictures are large and many.** A 100-page publication with linked
  full-resolution photographs wants `QImage` and explicit memory control, not a
  renderer process.

## Optional system libraries degrade the feature, they do not fail the build

Everything but Qt and zlib is found at configure time and **optional**. A
machine without one of them builds, runs, and says which package would bring
the feature back; it never fails to compile and never fails silently. Each has
one function reporting which build this is, and the feature's own UI reads it.

| Library | Without it | Reports itself as |
| --- | --- | --- |
| **Hunspell** | Spell Check says it has no dictionary rather than passing every word | `Text::SpellChecker::isSupported()` |
| **Qt SQL** | Photo Merge offers CSV and HTML tables and says why there is no database tab | `Content::databaseSupported()` |
| **LittleCMS 2** | the textbook colour conversions, and the Colour panel says so | `Ink::Cms::isSupported()` |
| **Qt D-Bus** | on Wayland, Pick from Screen still picks from the page, and from other windows only through `hyprpicker` if it is installed — the portal is the sanctioned way to sample another client's pixels there | `ScreenColour::otherWindows()` |
| **jxrlib** | a `.wdp` places as an empty frame naming the package, instead of a picture | `Pic::JxrDecode::isSupported()` |
| **qpdf** | the Publish PDF dialog's Security tab is greyed out and names the package, and no PDF can be given a password | `Out::pdfEncryptionSupported()` |

Dictionaries, ICC profiles and ink books are system or user files and are never
vendored — `docs/CLEAN-ROOM.md`. **jxrlib is a library and not data**, and is
listed here for the other reason: JPEG XR is the one format in
`pic/ImageStore.h`'s table that neither Qt nor any of its plug-ins reads, and
Serif's own PagePlus publications keep their bitmaps in it — 232 of them across
Jan's archive, in eleven `.ppp`. Without it one of those opens with a grey box
where a photograph should be. It is linked rather than driven as a `JxrDecApp`
process because a decode happens on the way to a repaint; `pic/JxrDecode.h` has
the full argument.

**Which files, measured.** JAN-248 said the 698 PagePlus X8 templates keep
their bitmaps in JPEG XR. Every `.ppp` in the archive was opened and its members
sniffed by magic number, and they do not: the 698 hold 882 JPEG and 150 PNG
between them and not one JPEG XR. It is Jan's own publications that need this,
which also means it is parity section G's picture import this answers and not
section K's templates.

## Not decided here

These are `P1` decisions, to be written down in `docs/FORMATS.md` when they
are made, not assumed now:

- **Colour.** CMYK, spot colour and ICC profiles are parity requirements
  (section H) and Qt's `QColor` is RGB. The colour pipeline is its own design
  problem — likely our own colour model with `QColor` used only at the point of
  painting to screen, and LittleCMS for profile conversion.
- **The document format.** Ours, versioned, with a written schema. It is not
  `.ppp` and it is not HTML. It must open the existing `.pagc` files — see
  `docs/CARRY-OVER.md` §4.
- **How `.ppp` is read.** The reader already exists in Python
  (`~/Documents/Development/serif-linux/serif/pageplus.py`). Calling it as a
  helper process that writes our format is almost certainly cheaper than
  porting it, and it keeps one parser rather than two. Decide and record it.
- **Hunspell**, for spell check and hyphenation: system libraries, not
  vendored dictionaries. See `docs/CLEAN-ROOM.md`.

## What to copy from GRAPHICartist rather than reinvent

That project solved a set of problems this one has too. Read it first:

| Want | Where in `~/src/graphicartist` |
| --- | --- |
| CMake layout for a Qt 6 Widgets app with tests | `app/CMakeLists.txt` |
| Icon generation from a geometry table, no artwork files to licence | `tools/build-icons.mjs`, `docs/ICONS.md` |
| Design tokens → QSS, light/dark following the desktop | `docs/DESIGN-TOKENS.md`, `tools/build-tokens.mjs` |
| UI spec as a document *and* as machine-readable JSON | `docs/UI-SPEC.md`, `tools/build-ui-spec.mjs`, `spec/ui-spec.json` |
| Checks that keep the app honest | `tools/check-*.mjs` — app name, brand, QSS coverage, undo coverage, fonts, native layout |
| Undo across every operation, and the census that proves it | `tools/check-undo-coverage.mjs` |
| Settings-directory migration on rename | `app/src/Migrate.cpp` |
| Version numbering `decade.year+month-increment` | `docs/VERSIONING.md`, `tools/version.mjs` |

The two apps ship in one collection. Where a thing can be shared, share it.

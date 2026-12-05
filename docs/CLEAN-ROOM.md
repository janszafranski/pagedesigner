# Clean-room rules

Jan asked for the Serif apps to be rebuilt "from the ground up / in a cold
room" (JAN-126, carried forward to this project by JAN-163). That is a working
method, and it is not optional. Every contributor follows it.

These rules are the same ones **just a... GRAPHICartist** works under, with
the PagePlus-specific terms filled in. If the two documents ever disagree,
they are both wrong and the question goes to the umbrella task.

## Allowed inputs

- The **published PagePlus user guides** in `docs/reference/` — Serif's own
  description of what each tool does. This is our behavioural specification.
  - `pageplus-x9-user-guide.pdf` (140pp, English) — **primary**. X9 is the
    last version; Jan asked for "around X8/9".
  - `pageplus-x5-user-guide.pdf` (304pp, English) — the most comprehensive
    English guide. Deeper than X9 on master pages, text flow, tables and PDF
    export. Use it for detail X9 summarises, not for features X9 dropped.
  - `serif-video-transcripts.md` — transcripts of Serif's own published
    tutorial videos.
- Published marketing pages, manuals, tutorials and help text describing
  behaviour.
- Screenshots **used to measure layout** (panel widths, control order, row
  heights) and to understand workflow.
- Open file-format and graphics standards: PDF (incl. PDF/X), EPS, SVG, PNG,
  JPEG, TIFF, WebP, OpenType, EPUB, iCalendar, Hunspell dictionaries.
- Our own existing code: `apps/pagecreator/pagecreator.py` in
  `just-a-collection-of-apps` is Jan's, and anything in it may be read,
  ported or lifted outright. See `docs/CARRY-OVER.md`.

## Forbidden inputs

- Disassembling, decompiling or reverse-engineering any Serif binary.
- Copying any Serif source code, if it ever surfaced.
- Shipping any Serif asset: icons, cursors, fill and texture bitmaps, gallery
  and asset-pack artwork, sample publications, help text, or UI strings copied
  verbatim.

## The `.ppp` exception, and why it is one

GRAPHICartist's rules forbid reading Serif's proprietary `.dpp` without its
own decision. For PagePlus that decision **has already been made and acted
on**, repeatedly and at Jan's request, and the work exists:

- `~/serif-archive/` — the whole archive, swept off Jan's NAS under JAN-81 /
  JAN-85, with `MANIFEST.json` and provenance.
- `~/Documents/Development/serif-linux/` — the reader. It parses `.ppp` and
  routes publications into Scribus (JAN-87, JAN-89, JAN-94, JAN-95, JAN-96).
- `~/serif-archive/pageplus-templates/` — **698** PagePlus X8 Premium
  templates with a preview JPEG for every one, catalogued into
  `pageplus-templates.json` (JAN-159).

That reader was built from the file format, not from a binary, and Jan's own
publications are the reason it exists: he has work in `.ppp` and wants to open
it. So **reading `.ppp` is in scope here** — through the existing
`serif-linux` reader, not through a second parser written from scratch.

The limits that still hold:

- **Read, never write.** We do not write `.ppp`. Our format is our own.
- **Never in place.** Opening a `.ppp` is an import onto a new, unsaved
  publication. The original file is not touched, and the Open dialog's
  `.ppp` path is read-only on the source, exactly as the current app does it.
- **No Serif content ships, with one named exception.** The 698 templates are
  Jan's licensed copies and they live on his disk; the app reads them from
  `~/serif-archive` (or the copy an installer places). They are not committed
  to a public repository, and neither is any Serif icon, cursor, texture,
  border, asset-pack graphic, sample publication, help text or UI string
  (`docs/THIRD-PARTY.md` §2.3).

  The exception, decided by Jan on 5 December 2026 under JAN-251, is the
  **fourteen install-tree pictures a `.ppp` can only *name*** — Serif's own
  theme backgrounds, social icons and placeholders, off Jan's own WebPlus X8
  media, 253 KiB, committed at `assets/theme-assets/` and installed beside the
  `.ppp` helper. The rule above is about not redistributing Serif's product;
  these fourteen are the only files whose absence makes a document the **user**
  chose to open import *wrong* — silently, as blank frames — because the
  publication kept the path and never the pixels. The alternative was resolving
  them off whatever machine the import happened to run on, and that made the
  same file import differently in two places. `docs/THIRD-PARTY.md` §2.2 is the
  reasoning in full, `assets/theme-assets/README.md` the provenance, and
  `docs/FORMATS.md` §4.3 how they come across.

  **That is the whole of the exception**: those files, that directory. Anything
  else of Serif's still does not ship, and adding to it needs its own decision
  from Jan, recorded the same way.

## What "looks the same" means here

We reproduce **layout, information architecture and interaction** — tool
order, panel docking, context-toolbar behaviour, what each slider does,
keyboard shortcuts, the hintline at the bottom. We draw **our own** icon set
in the same visual register (16px, flat, two-tone) and write **our own**
labels and tooltips.

Where PagePlus wording is the clearest possible name for a thing, we rename it
in the UI and keep the Serif term only in internal notes and in
`docs/FEATURE-PARITY.md`:

| PagePlus term | Our UI term |
| --- | --- |
| QuickShapes | Smart Shapes |
| Studio tabs | Panels (the right-hand dock is the "Studio") |
| Hintline | Hint bar |
| Cutout Studio | Cutout |
| PhotoLab | Photo Filters |
| Assets tab / asset packs | Asset Browser |
| Startup Assistant | Startup Assistant *(kept — it is the name Jan's current app already uses on its own Welcome screen, and it is descriptive rather than distinctive)* |

The two renames GRAPHICartist already settled (**Smart Shapes**, **Photo
Filters**) are kept identical here on purpose: the two apps sit in one
collection and a person moving between them should not have to learn two words
for one thing.

Functional imitation of a discontinued product is ordinarily fine; copied
artwork, copied text and copied code are what create exposure. Keep the line
exactly there. If a task seems to require crossing it, stop and raise it on
the umbrella task instead of improvising.

## Open questions for Jan

1. **Distribution.** Personal/internal use is assumed, as with the rest of the
   collection. The 698-template pack must not be published even if the code is.
2. **Hunspell dictionaries.** X9's spell check and hyphenation are Hunspell.
   Linking the system Hunspell is clean; shipping dictionaries means shipping
   their licences (mostly LGPL/MPL), so the default is to use what the distro
   provides and say so when it is missing.

## Third-party code

Every vendored dependency goes in `docs/THIRD-PARTY.md` with its licence.
MIT / BSD / Apache-2.0 / ISC only in shipped code. Qt 6 is used under LGPL-3
with dynamic linking, as GRAPHICartist does. No code of unknown provenance,
including anything that looks like it was lifted from a commercial product.

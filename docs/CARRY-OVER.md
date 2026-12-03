# What comes across from the current PAGEdesigner

Jan's instruction on JAN-163:

> Recreate the pageplus app, incorporating all the additional/new stuff in the
> current PAGE app.

So this document is the inventory of "the additional/new stuff". The source
is the app on his disk:

```
~/src/just-a-collection-of-apps/apps/pagecreator/pagecreator.py
```

**Version 1.48-00**, 16,596 lines of PySide6 in one file, plus
`page_assets.py` (99) and `page_templates.py` (251). Audited at
`2026-12-03`. Line numbers below are from that file at that date; re-grep
rather than trusting them if the file has moved on.

It is Jan's own code. `docs/CLEAN-ROOM.md` puts no limit on it: read it,
port it, lift it outright.

---

## 1. Features PagePlus never had — carry them

| Feature | Where it is now | Phase | Note |
| --- | --- | --- | --- |
| **Welcome / Startup Assistant** with "Show this when PAGEdesigner opens" | `startup()` :14954, checkbox :8266 | P9 | Jan built this himself and asked for it on the DRAW app too (JAN-145). It is the first thing he sees. |
| **Help menu**: Welcome Screen, User Guide, Quick Start Guide, Update Available, Check for Updates…, Settings…, About, **Buy Me a Coffee ☕** | menu built :9420–9436 | P9 | The whole menu carries, item for item, in that order. |
| **Self-update from GitHub** | `check_updates()` :16396, `UPDATE_REPO`/`UPDATE_BRANCH`/`UPDATE_PATH` :359 | P9 | Updates from `janszafranski/just-a-collection-of-apps`. The rebuild lives in **its own** repository, so the update source changes — the mechanism does not. |
| **Import from Canva** (PowerPoint / PDF / image) | `import_canva()` :16124 | P8 | Canva is where Serif's customers went. This is the bridge back. |
| **Export for Canva** (PowerPoint / PDF / images) | `export_canva()` :15966 | P8 | |
| **Shared `just a...` folders** in Documents and Pictures, created on demand | `:45–47` | P5 | One picture library across the whole collection. |
| **Picture from Library…** — the shared image-library picker | `picture_from_library()` :12348, swatch grid :156 | P5 | |
| **Fill with Placeholder Text** (F5) | `fill_placeholder_text()` :11272 | P3 | |
| **Launch a sibling `just a...` app**, or explain how to install it | `:11186` | P9 | The collection behaving as a collection. |
| **Insert → QR Code** | `qr_dialog()` :13225 | P5 | X9 has QR codes too, but this implementation is ours and works. |
| **Crosshair cursor** toggle | `a['crosshair']` | P2 | Not a PagePlus feature. |
| **Move Repeated Objects to Master Page…** | `move_common_to_master()` :14768, action :9410 | P2 | Finds objects repeated across pages and offers to promote them. PagePlus makes you do this by hand. |
| **65 bundled typefaces** | `apps/pagecreator/fonts/` | P9 | Installed to the session font directory by `install.sh`. |
| **User Guide and Quick Start**, as HTML *and* PDF | `manual.html` 2.5 MB, `manual.pdf`, `quickstart.html`, `quickstart.pdf`; built by `tools/build-pagemanual.py` | P9 | Real documentation already written for this app. Regenerate it against the new app; do not start a new manual from nothing. |
| **Windows installer** | `install.ps1`, and `tools/build-windows-exe.ps1` | P9 | Out of scope until the Linux app works, but it exists and Jan's site has a Windows button. |
| **`--where` / `--check`** on the installer, and XDG session-path resolution | `install.sh`, `tools/install-common.sh`, `tools/xdg-session-paths.sh` | P9 | This is the JAN-78 fix. Jan's session uses `XDG_CONFIG_HOME=/home/jan/.config-ii`; an installer that trusts `$HOME` installs into the wrong place and reports success. **Reuse the collection's shared scripts, do not write new ones.** |

## 2. PagePlus features the current app already implements — port, don't redesign

Each of these is a working implementation to read before building the real
one. They are the current app's own, simpler take on a PagePlus feature; the
parity line in `docs/FEATURE-PARITY.md` is the standard, and these are the
head start.

| Feature | Where it is now | Parity section |
| --- | --- | --- |
| Open a Serif `.ppp` publication | `open_ppp()` :8672 | C |
| Place a PDF | `a['placepdf']` | C |
| Master pages, multiple, named | `cur_master()`, `master_of()`, `:14508` | D |
| Booklet view | `a['booklet']` | D |
| Baseline grid and baseline-set | `a['baseline']`, `a['baselineset']` | D |
| Rulers, grid, snap, smart guides, ruler guides | `a['rulers']`/`grid`/`snap`/`smartguides`/`guides`, ruler context menu :8049 | D |
| Page numbering field | `a['pagenum']` | D |
| Frame text, artistic text, autoflow, linked frames | `TOOLS` `text`/`artistic`, `autoflow_text()` :11508, `flow_next`/`flow_head` | E |
| Text frame columns | `text_columns_dialog()` :11293 | E |
| Character dialog, text style presets, lists/bullets | `character_dialog()` :11312, `TEXT_STYLE_PRESETS` :6950, `list_*` actions | E |
| Find and Replace | `find_replace_dialog()` :13688 | E |
| Spell check (F7) | `spell_dialog()` :13617 | E |
| Tables | `TOOLS` `table` | F |
| Charts | `chart_dialog()` :13184 | F |
| Calendar wizard | `calendar_wizard()` :13162 | F |
| Mail merge | `mail_merge()` :13311 | F |
| Table of contents, and update | `insert_toc()` :13765, `update_toc()` :13787 | F |
| Picture frames and pictures | `TOOLS` `picture` | G |
| **Cutout** (Image Cutout Studio) | `cutout_studio()` :12122 | G |
| **Photo Filters** (PhotoLab) | `open_photolab()` :12141 | G |
| Adjust Picture submenu | `:10971` | G |
| Colour schemes | `scheme_dialog()` :13935, and the 698-template catalogue's `schemes` | H |
| Replace Colour | `replace_colour_dialog()` :14029 | H |
| Picture (bitmap) fill | `bitmap_fill_dialog()` :14073 | H |
| Transparency gradient | `transparency_gradient_dialog()` :13902 | H |
| QuickShapes gallery | `QUICKSHAPES` :2604, `insert_quickshape()` :11122 | B, I |
| Align, distribute, order, group, lock | `align()` :14659, `distribute()` :14684, `:9400–9412` | I |
| **Preflight check** | `preflight()` :15609 | J |
| **Interactive Print/PDF Preview** with imposition | `print_preview_dialog()` :15661, `_render_sheet_image()` :15643 | J |
| Print | `a['printdoc']` | J |
| Export PDF | `export_pdf()` :15826 | J |
| **Export eBook (EPUB)** | `export_ebook()` :15759 | J |
| Export as picture (PNG / JPEG) | `export_picture()` :16012 | J |
| Asset insert dialog | `insert_asset_dialog()` :13280 | K |
| 698 PagePlus X8 templates, catalogued | `pageplus-templates.json` (698 rows, 379 KB), `page_templates.py` | K |

### What the preflight check currently catches

Worth stating, because section J's parity line is wider than this and the gap
is the work:

1. an object extending past the page edge (±2 px tolerance);
2. a picture frame with no picture;
3. a picture below **150 dpi** at its placed size (300 dpi named as ideal);
4. a text frame whose text overflows — skipping frames in a flow chain.

Missing, and owed: missing or unresolvable linked pictures, RGB in a CMYK
job, missing fonts, spot-colour and overprint problems, objects in the bleed
as distinct from off the page, and — the big one — **each issue clickable
through to the object it is about**. A list of sentences is a report; a
preflight check is a way of fixing things.

## 3. Not carried over: the web-authoring inheritance

The current app is **WEBcreator's codebase with a print coat of paint**. Its
`TOOLS` table still offers Navigation Bar, Button, Form, Search Box, Share
Buttons, HTML Code, YouTube Video, Google Map, News Feed and Photo Gallery.
Its menus still carry Custom CSS, View HTML, This Page's SEO, Site-wide SEO
and Auto-generate SEO. Its document model is a **site** of **pages** with
`masters`, its native export path is HTML, and it has a link checker
(`:13100`, `:13129`). The app already knows which of its own tools are the
web ones: `WEB_TOOLS` at `:6946` names them.

None of that comes across. A desktop-publishing application's document is a
press sheet: CMYK and spot colour, points and millimetres, bleed, overprint,
imposition, and text that flows between linked frames across spreads. A
website's document is a tree of HTML pages in sRGB pixels. The two models
disagree about nearly everything downstream of the canvas, and carrying the
web one forward is exactly how the current app ended up with three SEO
dialogs in a print app.

If Jan wants a website, **just a... WEBcreator** is the app for it, it is in
the same collection, and it is better at it.

**This is a recommendation, not a decision taken over his head.** Any line
here can be moved up into section 1 by saying so on JAN-163.

## 4. Two things on disk that must not move

| Thing | Why |
| --- | --- |
| **`.pagc`** — the document extension (`EXT = ".pagc"` :40) | Every publication Jan has saved is named with it. An extension is a compatibility promise, not branding. The new app opens `.pagc`. |
| **`justapagecreator`** — the `QSettings` organisation (`ORG` :39), and the `pagecreator` directory name | `QStandardPaths` builds the config and data directories out of these: `~/.config-ii/justapagecreator/PAGEdesigner.conf` and `~/.local/share/pagecreator/` exist and hold Jan's preferences and recent files. Rename them and the app comes up factory-fresh — nothing lost, nothing found. If they are ever to change, it needs a migration like GRAPHICartist's `Migrate::legacyDirectories()`. |

Confirmed present on disk at audit time:

```
~/.config-ii/justapagecreator/PAGEcreator.conf
~/.config-ii/justapagecreator/PAGEdesigner.conf
~/.local/share/pagecreator/
~/.local/state/PAGEdesignerstaterc
```

## 5. The current app is not deleted and not frozen

It works, Jan uses it, and it stays installable and updatable until the
rebuild can replace it. Nothing in this project touches
`apps/pagecreator/`. When the new app is ready to take over, that is its own
task — the way JAN-156 and JAN-161 handled it for GRAPHICartist — and it
includes the collection's site pages and launcher entry.

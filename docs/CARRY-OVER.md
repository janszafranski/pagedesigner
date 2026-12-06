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

It has moved on: at `2026-12-04` the file is **1.49-00**, 18,139 lines. Line
numbers in **section 2's `.ppp` row and its note**, and in **section 3.1**,
are from that revision — they were measured for JAN-249 and are not
interchangeable with the 1.48-00 numbers in the rest of this document.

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
| **Edit in PAINTcanvas** — the selected picture written out, opened in another editor, and the saved result taken back onto the page, by all three of its routes: the permanent **Apps** toolbar (:11078), the Assets panel's button (:11815) and the right-click menu on a picture asset (:16465) | `edit_in_paint()` :12484, `_watch_paint_edit()` :12523, the editor named by `imagePainterCmd` :18090 | JAN-356 | **This row was missing, and the gap audit's §8 table was one line short for the same reason** — the inventory of "the additional/new stuff" did not have it either, so nothing downstream could count it. Line numbers here are from **1.49-00 at 18,210 lines, 5 December**, and not from either revision this document's header names. Carried whole, including the offer to install PAINTcanvas when it is not there. Two things are deliberately **better** than the original rather than the same: the picture that comes back is one undo entry (`_reimport_paint()` :12534 never `commit()`s, so in the Python app it cannot be undone at all), and an embedded picture comes back **embedded** rather than leaving the publication linked to a file in `/tmp`. `imagePainterCmd` is read under its own name, so unlike the five keys in `docs/PYTHON-GAP-AUDIT.md` §3.1 there is nothing to migrate. |
| **Create with AI…** — a picture from a description, by both of its routes: the picture-replace flow (`pick_picture()` :13530) and the Assets panel's AI image button (`asset_add_ai()` :13824) | `ai_generate_image()` :1613, `ai_picture()` :14023 | JAN-284 | **The feature carries; the provider picker does not.** The Python app offers three providers and two of them want the user's own API key, kept in `PAGEdesigner.conf` and typed into a settings page. Jan settled JAN-284 as `build_pollinations`: carry Pollinations, which is free and needs no account, no sign-in and no key, and have **no credential field anywhere in this application or its settings file**. `Pic::Ai` is the whole of it — and it was measured against the live endpoint before being built on: keyless still works, and the free tier's price is one picture every 45 seconds per address, which the window reports as a wait rather than as an HTTP code. |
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
| Open a Serif `.ppp` publication | `open_pageplus()` :16631, `import_pageplus_file()` :7858 | C — and see the note below |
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

### What the `.ppp` import does not bring across yet

Found while measuring JAN-249 and recorded here because it was nearly
mis-filed as part of the WebPlus exclusion (section 3.1). Parity line C,
`docs/FEATURE-PARITY.md:304`, is ticked, and these two are still open:

1. **Theme assets.** A `.ppp` can *name* a picture without containing it —
   Serif linked it out of its own install tree and kept only the path. The
   Python importer resolves those through `serif.themeassets`, falling back to
   the copy bundled at `assets/theme-assets` in the collection, which is what
   makes a themed background draw on a machine that is not Jan's
   (`wpp_theme_assets()` :7399, `theme_asset()` :7922, the `themed` count
   reported to the user at :16657). `tools/ppp-read.py` resolves only pictures
   whose bytes are inside the container (`obj.image_part in images`); a named
   one becomes an empty frame carrying its filename. The rebuild also has no
   `assets/theme-assets` — the Python collection's copy is 15 files, 296 KB.
2. **`.smf` Serif metafiles.** A metafile is not a picture format, it is a
   little display list; `serif.metafile` draws one as SVG. The Python importer
   converts them, both embedded (:7894) and as theme assets (:7930), applying
   the publication's scheme colours, and rescales `pt`→`px` by 96/72 —
   `wpp_metafile_svg()` :7421. Five of the 15 bundled theme assets *are*
   `.smf`. `tools/ppp-read.py` has no metafile path at all, so that vector
   artwork drops.

Both are bounded: `serif.metafile` and `serif.themeassets` are already in the
serif-linux checkout that `tools/ppp-read.py:45 find_reader()` locates, so
this is helper-side work plus shipping and installing the asset copy — not a
new reader.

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

### 3.1 Opening a Serif WebPlus `.wpp` site — out, and why

The current app **opens WebPlus sites**: `Open &WebPlus Site…` (Ctrl+Shift+O)
at `:10811`, the GUI layer at `:16536–16592`, and the translation in the
`# Opening a Serif WebPlus site (.wpp)` block at `:7300–8039`. The Qt rebuild
has none of it — `grep -rniE 'wpp|webplus' app/src docs spec` returns nothing.
This was never a deferred line; until JAN-249 it was not on this list at all.

**Decision (JAN-249, Staff Manager): the Qt PAGEdesigner does not read `.wpp`.
WEBcreator owns it.** Three reasons:

* **Nothing is lost.** The Python PAGEdesigner keeps the feature and **stays
  installed** (section 5) — the capability is in the collection either way.
  Porting it would buy a *second* copy of it.
* **The collection already has the app whose job this is.** The Python
  WEBcreator/WEBwriter reads `.wpp` and `.wpack` today (JAN-120), and
  WebPlus X8 is **its** parity target. PagePlus X9 `.ppp` is this app's.
  The capability is recorded on **JAN-225** so it lands on the WEB checklist.
* **It is section 3's own consequence.** What a `.wpp` reader *returns* is the
  web document model this section already excludes — a site tree of HTML
  pages, navigation bars, HTML text. The expensive half of the port is not the
  reading (`serif.webplus` does that); it is the model that was excluded above.

**Reversible in one line.** If Jan wants it in PAGE too, say so on JAN-249 or
JAN-163 and this becomes a port plus a note; it was flagged to him when the
call was made.

#### Not covered by this exclusion — audit note

The measurement that raised JAN-249 counted "16 top-level `WPP_*`/`wpp_*`
definitions" as the WebPlus feature. **They are not all WebPlus.** The
`.ppp` reader (`import_pageplus_file` :7858) lives in the same block and uses
eight of them — `wpp_reader`, `WPP_PX`, `_wpp_box`, `_wpp_text_html`,
`_wpp_text_face`, `WPP_METAFILE`, `wpp_metafile_svg`, `wpp_theme_assets`.
They carry a `wpp_` prefix only because the WebPlus reader was written first
and the PagePlus one was built on it.

Genuinely WebPlus-only, and therefore the whole of what is excluded here:
`WPP_EXT`, `WPP_UNDISPLAYABLE`, `_wpp_nav_style`, `import_webplus_file`,
`wpp_summary`, plus the entry point at `:10811`/`:16536–16592`. Reader
discovery (`wpp_reader_root`, `WPP_READER_DIRS`, `WPP_READER_BUNDLED`) serves
both and is solved differently in the rebuild, by `tools/ppp-read.py`'s
`find_reader()`.

So **theme assets and `.smf` metafiles are not excluded** — they belong to the
`.ppp` import, which is in scope. See the note under section 2.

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

The names did not move, so no directory needed migrating — but five of the
*keys inside* that one shared file did, which is the same shape of loss by a
smaller door. `showStartup`, `units`, `smartguides`, `autoUpdate` and `recent`
are what the Python app writes; this build reads `showStartupAssistant`,
`unit`, `dynamicGuides`, `checkForUpdatesOnLaunch` and `recentFiles`.
`App::Migrate::fromPython()` carries them once, on the first run, and
`app/src/app/Migrate.h` is the argument for every part of how
(JAN-279, measured in `docs/PYTHON-GAP-AUDIT.md` §3.1 and §3.2).

## 5. The current app is not deleted and not frozen

It works, Jan uses it, and it stays installable and updatable until the
rebuild can replace it. Nothing in this project touches
`apps/pagecreator/`. When the new app is ready to take over, that is its own
task — the way JAN-156 and JAN-161 handled it for GRAPHICartist — and it
includes the collection's site pages and launcher entry.

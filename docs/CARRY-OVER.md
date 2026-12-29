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

### The two pictures the `.ppp` import used not to bring across

Found while measuring JAN-249 and recorded here because it was nearly
mis-filed as part of the WebPlus exclusion (section 3.1). Parity line C in
`docs/FEATURE-PARITY.md` was ticked, and these two were open:

1. **Theme assets.** A `.ppp` can *name* a picture without containing it —
   Serif linked it out of its own install tree and kept only the path. The
   Python importer resolves those through `serif.themeassets`, falling back to
   the copy bundled at `assets/theme-assets` in the collection, which is what
   makes a themed background draw on a machine that is not Jan's
   (`wpp_theme_assets()` :7399, `theme_asset()` :7922, the `themed` count
   reported to the user at :16657). `tools/ppp-read.py` resolved only pictures
   whose bytes are inside the container (`obj.image_part in images`); a named
   one became an empty frame carrying its filename.
2. **`.smf` Serif metafiles.** A metafile is not a picture format, it is a
   little display list; `serif.metafile` draws one as SVG. The Python importer
   converts them, both embedded (:7894) and as theme assets (:7930), applying
   the publication's scheme colours, and rescales `pt`→`px` by 96/72 —
   `wpp_metafile_svg()` :7421. Five of the fourteen theme assets *are* `.smf`.
   `tools/ppp-read.py` had no metafile path at all, so that vector artwork
   dropped.

**Both are done — JAN-251.** `docs/FORMATS.md` §4.3 is the standing
description; what is worth keeping here is where the port does and does not
follow the Python:

- **The pictures ship, after all — and that is a decision, not a default.**
  The plan said ship `assets/theme-assets`. The first pass did not, because
  `docs/THIRD-PARTY.md` and `docs/CLEAN-ROOM.md` both said in so many words
  that no Serif asset ships and no Serif content is committed, and these
  fourteen files are Serif's own install-tree artwork; it resolved them off
  whichever machine the import ran on instead. **Jan reversed that on
  5 December 2026** and the two documents were rewritten to record the
  exception rather than be contradicted by the tree — `docs/THIRD-PARTY.md`
  §2.2 is now the reasoning in full and §2.3 is what still does not ship.

  The argument that carried it: a resolved-at-run-time asset makes the *same
  file import differently on two machines*, which is the one thing an importer
  must not do, and these fourteen are the only Serif content whose absence
  makes a document the **user** chose to open come in wrong rather than just
  leaving a section of the asset browser empty. 253 KiB, Jan's own licensed
  media. It also settles a disagreement: the Python collection has committed
  its copy since the X8 media was mined, and the two projects differing about
  the same fourteen files was part of why this was a question at all.
- **No `pt`→`px` conversion.** The Python app scales a metafile's `width` and
  `height` by 96/72 because it works in pixels. `docs/FORMATS.md` §1 is that
  this one works in **points**, which is the unit `serif.metafile` already
  writes, so copying the conversion across would lay every metafile out a
  third too large. Only the `pt` suffix is dropped, because Qt reads
  `11.242pt` as 11 user units and a browser reads it as 15.
- **Nothing in the corpus exercises it yet, and that was measured.** Across
  all 754 `.ppp` files on this machine — Jan's 41 documents and the 713
  templates — **none** resolves against the shipped install trees, and
  **none** embeds a `.smf`. `assets/theme-assets` holds `webplus-x8` only: 27
  templates do name install-tree paths, but into `PagePlus\X4` and
  `PagePlus\X4Template`, whose media has never been mined. So the Python app's
  `.ppp` import draws no theme asset today either, and the parity gap was in
  the code rather than in anything Jan can see. The plumbing is right, tested
  (`tst_ppp::aNamedThemeAssetIsResolvedAndAMetafileBecomesSvg`, which builds a
  `.ppp` that names `MR10005.smf` and checks the pixels come back), and the
  day the X4 media is mined into `pageplus-x4/` the import lights up with no
  further work. **Mining it is JAN-273**, raised rather than left as a note
  here, because a note in a document is where things go to be forgotten.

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
`.ppp` import, which is in scope, and JAN-251 brought both across. See the
note under section 2, and `docs/FORMATS.md` §4.3.

### 3.2 Serif `.wpack` / `.ppack` asset packs — measured, not excluded

JAN-245 §3 asks for "the `.wpack` reader work (JAN-116, JAN-187)" to come
across from GRAPHIC, and the Asset Browser (`asset/Assets.h`) is where it
would land. Neither that issue nor this document had ever said what is in the
packs, so `tools/wpack-read.py --survey` was written to say it. Measured over
every `.wpack` on Jan's machine:

| | |
| --- | --- |
| packs | **120**, all under `~/serif-archive/installers/webplus-x8-disc/Assets/` |
| written by | **WebPlus**, all 471 `SaveHistory` entries, not one of them PagePlus |
| assets inside them | 6,704 SerifXML object trees |
| pictures | 5,147, of which **4,417 are JPEG XR** (3,840 `.wdp` + 577 `.jxr`) |
| carrying a `Web*`/`Css*`/`Button*` class | **111 of 120** |

Two things follow, and they point in opposite directions.

**111 of the 120 are already excluded by section 3.** Their `Class.List` names
`WebBackgroundInfo`, `WebExportInfo`, `CssPropertiesObject`, `ButtonObject` —
a page background that is a CSS rule, a navigation button, an export cache
keyed by URL. That is the web document model section 3 declines, and a reader
for them would be WEBcreator's under JAN-249.

**Nine are not.** `Graphics/Flags`, `Graphics/Smilies`, `Icons/Detail`,
`Picture Frames/Picture Frames`, `Separators/Separators` and the four
`Silhouettes` packs carry no web class at all — only `S2DCurve`,
`PolyCurveObject`, `QuickShape`, `GroupObject`, `CFillSolid`, `CFillLinear`,
`PictureObject`, `DecorationObject`. That is this app's own object model, and
`Picture Frames` lands squarely on the Asset Browser's own Picture Frames
category. They are vector artwork that happens to have been shipped with a
web application.

**The packs that would actually be in scope were not on this machine** when
the table above was measured — the WebPlus X8 disc was the only install media
extracted into the archive. JAN-505 has since fetched PagePlus X8's own packs
off Jan's Seagate drive, and they are a different corpus; the numbers are
below.

#### The PagePlus corpus, measured on JAN-505

`ESDPK-PPX8-PagePlusX8-en-GB.exe` (1.20 GiB, read-only mount, `7z` only, drive
unmounted again) ships **79 asset packs under `Asset Packs/`, and they are
`.ppack`** — `.wpack` is WebPlus's extension, `.ppack` is PagePlus's. The
container is the same Zip and `tools/wpack-read.py` reads it unchanged;
`--survey` now walks both. All 79 verify against the sha256s this archive
recorded for them on 7 November 2026, and they live at
`~/serif-archive/installers/pageplus-x8-disc/`, nothing committed here.

| | |
| --- | --- |
| packs | **79**, 0 unreadable, 735 MiB |
| written by | **nothing** — not one pack carries a `SaveHistory`, so the media is the only evidence of the writer |
| assets inside them | 7,780 SerifXML object trees |
| pictures | 7,988, of which **7,322 are JPEG XR** (6,944 `.wdp` + 378 `.jxr`) |
| carrying a `Web*` class | **48 of 79** |

That last row is the surprise, and it is the one that matters here: all 48 are
the `Theme Layouts` packs, and they name `WebBackgroundInfo` and
`WebPageProperties` (one also `WebExportInfo`). PagePlus X8 published web sites
as well as print, so its theme layouts carry the web page model this section
declines — and not incidentally: 102 of the 137 asset trees in
`Theme Layouts/Editorial/Clean.ppack` reference it.

The **31 artwork packs are clean** — `Backgrounds` (6), `Clipart` (12),
`Picture Frames` (8) and `Sillhouettes` (5), with **759 assets and 746 JPEG XR
pictures** of nothing but this app's own object model (`S2DCurve`,
`PolyCurveObject`, `QuickShape`, `PictureObject`, `DecorationObject`,
`SMetaFile*`). The two categories they land on, Picture Frames and Clipart,
are already the Asset Browser's own.

So this is no longer a scope call and no longer a gap. **JAN-506 decided it on
12 December 2026**: build the reader against the PagePlus X8 packs, now that
JAN-505 has read the drive, and let the nine non-web WebPlus packs fall out as
a free extra or not at all, on the evidence. The 111 web `.wpack` and the 48
web `.ppack` stay out — WEBcreator's under JAN-249. That leaves the reader a
**40-pack corpus — 1,102 assets, 938 JPEG XR pictures** (31 PagePlus packs
with 759 and 746, nine WebPlus packs with 343 and 192) — to be built against,
and it is sequenced, not pending a decision.

One piece is not obtainable: the two `ESD_PagePlusContent_*` content packs are
0-byte placeholders in every copy on the drive, so they are not part of this
corpus. `installers/README.md` records it.

#### Built, on JAN-532 — and what the corpus turned out to hold

The reader exists: `tools/ppack-read.py` translates a pack asset into an
`Asset::Design`, `app/src/asset/Packs.h` offers them to the Asset Browser, and
`docs/FORMATS.md` §4.4 is the format note. Three of the seven categories
receive them — Graphics, Backgrounds and Picture Frames — and a machine
without Jan's archive has no pack items rather than a grid of cells it cannot
draw.

Converting all 40 packs corrected one number in the table above. **1,102 was
every `.xml` member**, which is what `tools/wpack-read.py` counts, and that
includes each pack's `Root.xml`, `summary.xml` and `resources.xml`, the nine
WebPlus packs' per-asset `resources/*.xml`, and the 20 `pp-settings` parts
that hold document settings rather than artwork. The **placeable** assets —
the ones with an object tree that becomes something on a page — are **828**:

| | packs | placeable assets | objects they become |
| --- | --- | --- | --- |
| PagePlus X8 `.ppack` | 31 | 663 | 15,839 |
| WebPlus X8 `.wpack` | 9 | 165 | 2,793 |
| **in scope** | **40** | **828** | **18,632** |

By category: 646 Graphics, 93 Backgrounds, 89 Picture Frames. Two of the nine
WebPlus packs are worth naming. `Separators/Separators.wpack` holds nothing
but `pp-settings` and so contributes none at all; and `Picture Frames.wpack`
files its nine picture frames under `pp-layouts`, the directory the theme
packs use for drop-on-page layout blocks, so the category is taken from what
the asset holds rather than from the directory Serif filed it in.

Every one of the 828 converts, with no errors and no empty designs. Fifteen
records in the whole corpus have no model here and are named rather than
dropped — `docs/FORMATS.md` §4.4 lists them.

#### A citation corrected while measuring

JAN-245 §3 reads "the JPEG XR decode path so template pictures are real and
not grey placeholder boxes (JAN-115/165/237 — `jxrlib`, 4,417 pack graphics)",
which reads as though the 698 X8 templates held 4,417 JPEG XR pictures. They
hold **none** — every bitmap in them is JPEG or PNG (measured on JAN-262).
The 4,417 is this corpus's, confirmed to the digit by the survey above. The
two facts were never in conflict; they are about different files.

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

### 4.1 The name a person reads is a third thing, and it did move

Sharing the settings file is the point of §4. Sharing the *name on screen* was
an accident, and JAN-474 measured what it cost: both applications put
`<file> — just a... PAGEdesigner` in the title bar, differing only in which
side of the file name the modified marker went, and `pagedesigner --version`
aborted on SIGABRT before printing anything. There was no way, from a window
or from a shell, to answer "which one is open?" — and it is Jan's own
double-click that decides, so the answer was not guessable either.

So for a while the display name carried a variant marker, and the
organisation and application did not change. They are different questions:
`justapagecreator` and `PAGEdesigner` address a file, and §4 is why they must
not move; `QGuiApplication::setApplicationDisplayName` addresses a reader.

The marker came off on 29 December 2026 (JAN-1114): the Python entry is hidden,
this is the only PAGEdesigner Jan opens, and he asked for the suffix to go
everywhere. `app/src/app/Build.h` still owns the name for the window title,
About box and `--help` banner, and `install.sh`'s `LABEL` is the same string,
so the window and the menu entry cannot drift apart.

Two things that never took the marker:

- **Producer strings in output.** `doc/PagcFile.cpp`'s `kAppName`, the EPS
  `%%Creator`, the PDF profile descriptions, the iCalendar `PRODID`, the
  BookPlus `app` field. A document's record of what wrote it is a format
  promise, and `tst_pagc` pins it — the `.pagc` MIME magic matches on that
  exact string.
- **The Startup Assistant's wordmark**, which is a picture rather than text.
  Its window title and accessible name say which build it is; what the
  artwork should say is a design question.

Also measured there, and the reason §4 should not be read as a licence to
separate the two applications later: the clobbering hazard a shared settings
file suggests is not actually occurring. Of the Python app's 27 keys and this
build's 24, **the only names both write are `updateRepo` and `updateBranch`**,
which mean the same thing in both. Python's window `geometry` and `state` are
top-level; this build keeps its own under `layout/<name>/`. Nothing is
overwriting anything, so there is no hazard here worth paying §4's price to
fix.

### 4.2 A path reachable from the command line may not put up a blocking dialog

`QMessageBox::warning`, `::critical` and friends are *blocking* calls: each
runs its own event loop and returns when a button is pressed. That is correct
inside a window, and a trap anywhere a run with no display can reach, because
offscreen there is no button and no press, so the call never returns.

`MainWindow::openFile` is such a path — `pagedesigner <file>` goes straight
to it — and it was reporting both of its failures that way. Measured 11
December 2026: `pagedesigner --screenshot window:… valposter.ppp`, on a `.ppp`
whose import failed, sat in `ppoll` for **sixteen minutes** on 1.3 seconds of
CPU. No PNG, not one character of output, killed rather than finished. It held
the machine-wide build lock throughout, so every build on the box queued
behind a one-line error message nobody could read (JAN-474).

So those paths go through `AppDialogs::problem()`, which shows the modal when
there is someone who can dismiss it and writes the same words to stderr when
there is not. The rule it exists to keep: **if a command-line invocation can
reach the code, the error has to be sayable without a window.** `--screenshot`
of a file that would not open now exits 1 with the reason on stderr, in about
four seconds.

This matters more since JAN-474 than it did before it, because the same change
set made `--screenshot` select the offscreen platform for itself. Before that
a run with no display aborted in QApplication's constructor and never got far
enough to hang. Reaching the dialog is the fix working.

### 4.3 And a deadline, for the call site nobody thought of

§4.2 is a rule about call sites, and `AppDialogs::problem()` keeps it at the
two that were known to break it. There are around seventy blocking `exec()`
calls under `app/src/ui/`, and the one that hangs a screenshot next will be the
one nobody expected a screenshot to reach — so `--screenshot` also carries a
hard deadline, `App::Watchdog` (`app/src/app/Watchdog.h`).

It is a sleeping thread rather than a `QTimer`, because a timer fires from an
event loop and so is answerable to the very thing it is watching. After
`$PAGEDESIGNER_SCREENSHOT_TIMEOUT` seconds — 300 by default, against a real
screenshot of 1.9s empty and 4.2s with a poster imported — it says what was
being done, that nothing was written and how to change the number, and exits
**124**, the status GNU `timeout` would have used. `0` removes the deadline,
for a run under a debugger.

JAN-479 is why: the hang in §4.2 was reported a second time, from a stale
installed binary, nine days after it was fixed. The import was never a suspect
— `Doc::PppImport::read` bounds its reader at ten seconds to start and sixty to
finish — but a caller who gets no output and no exit status cannot tell a hung
dialog from a slow import, and spent a run's budget finding out. The deadline
is what makes that question answerable from the exit status alone.
`ctest -R windowless` holds both halves down.

## 5. The current app is not deleted and not frozen

It works, Jan uses it, and it stays installable and updatable until the
rebuild can replace it. Nothing in this project touches
`apps/pagecreator/`. When the new app is ready to take over, that is its own
task — the way JAN-156 and JAN-161 handled it for GRAPHICartist — and it
includes the collection's site pages and launcher entry.

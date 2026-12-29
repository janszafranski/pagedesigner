# Everything the Python PAGEdesigner does that this build does not

Jan, on JAN-252, on how the Qt build reaches his machine:

> *"Wait until it has the flat look, then install it replacing the former
> (after you have taken everything added to it that is still missing on the
> new one)"*

The parenthesis is a condition, and this document is the answer to it. It is
**not** `docs/FEATURE-PARITY.md`: that measures this build against PagePlus X8,
153 lines of it, and PagePlus X8 is not the application Jan opens. The Python
`apps/pagecreator` is. A line can be ticked in the parity document and still be
a thing Jan loses on the day the menu entry changes hands.

Nor is it `docs/CARRY-OVER.md`, which is the *inventory* taken when this rebuild
started — the list of what was to be brought across, with a phase against each.
This is the audit of the finished article against the running original.

**Nothing may be lost silently.** Every line below is one of:

| | |
| --- | --- |
| **present** | this build does it, usually under PagePlus's name for it |
| **ported** | it was carried across as its own piece of work, with the issue |
| **dropped** | deliberately, with the reason written down — JAN-249's `.wpp` exclusion is the model |
| **gap** | this build does not do it, and that is not on purpose |

---

## 1. How it is measured

Not by reading 18,139 lines of Python against 106,443 of C++. By building both
windows and walking them:

```sh
flock /var/tmp/paperclip-build.lock cmake --build build -j2 --target surfacedump
QT_QPA_PLATFORM=offscreen ./build/app/surfacedump > /tmp/qt.json

# PC_SRC absolute, and a throwaway XDG_CONFIG_HOME: see the two notes below.
PC_SRC=/home/jan/.local/share/pagecreator/pagecreator.py \
XDG_CONFIG_HOME=$(mktemp -d) \
QT_QPA_PLATFORM=offscreen python3 tools/surfacedump/python-surface.py > /tmp/py.json

python3 tools/surfacedump/surface-diff.py /tmp/py.json /tmp/qt.json
```

**Pass `PC_SRC`, and point `XDG_CONFIG_HOME` somewhere throwaway.** The script
defaults `PC_SRC` to `expanduser("~/.local/share/pagecreator/pagecreator.py")`,
which resolves against whatever `$HOME` the caller has — under an agent's
temporary `$HOME` that is a `FileNotFoundError`, the JAN-83 shape again. And
the dump *constructs* `MainWindow`, which is the same `QSettings(ORG,
'PAGEdesigner')` object §3 is about: run it against Jan's real
`XDG_CONFIG_HOME` and the measurement can write to the file it is measuring.
Both runs behind this document were checked with `md5sum` of
`/home/jan/.config-ii/justapagecreator/PAGEdesigner.conf` before and after, and
it was untouched.

`tools/surfacedump/` is that instrument: `main.cpp` links `pagedesigner-core`
and reports this build's own menus, bars, panels and rail; `python-surface.py`
reports the installed Python app's; `surface-diff.py` matches them by label and
prints the nearest candidates for whatever did not match. The adjudication of
those candidates is this document, and it is re-runnable — which is the point.
An impression cannot be re-run.

Two traps are worth knowing, because each produces a confident wrong answer:

- **`processEvents()` on the Python side never returns.** Its
  `MainWindow.__init__` queues `after_show()`, which opens the Startup
  Assistant *modally*.
- **The tool rail is not `TOOLS`.** Ten of the Python app's thirty tool entries
  are in `WEB_TOOLS` and hidden in its print build — *"kept in the engine so
  files that already contain them still open — just not offered as something to
  add"* (`pagecreator.py:8447`). Reporting the constant invents ten gaps that
  neither application has. It also corroborates JAN-249's `.wpp` exclusion from
  the other side: the Python app agrees that the web half is not this app's.

Measured on 4 December 2026: Python `1.49-00` as installed at
`~/.local/share/pagecreator/pagecreator.py` (byte-identical to the checkout),
against this repository at `9cbc713`.

§3 onwards are instalment two, measured on 5 December 2026 against the same
Python source and this repository at `4e5504c`. Those dimensions are not walked
windows — they are read off the two sources and off Jan's own settings file, and
each table below names the line it was read from so the reading can be checked
rather than believed.

---

## 2. The clickable surface

| | Python | this build |
| --- | ---: | ---: |
| menus | 7 | 11 |
| menu entries, submenus included | 168 | 376 |
| Studio panels | 12 | 18 |
| tools on the rail | 10 | 19 |

**89** of the 168 Python entries have a same-named entry here. The other **77**
are adjudicated below — every one of them, because "the rebuild is bigger" is
not an argument and the 77 is where the answer actually lives.

### 2.1 Renamed, and present

PagePlus X8's own vocabulary, which this build follows because the
specification is X8's menu tree.

| Python | this build |
| --- | --- |
| File ▸ Open PagePlus… | File ▸ Import ▸ PagePlus Publication… |
| File ▸ From Canva (PowerPoint / PDF / Image)… | File ▸ Import ▸ From Canva… |
| File ▸ Export ▸ As Picture (PNG / JPEG…)… | File ▸ Export ▸ Picture… |
| File ▸ Export ▸ For Canva (PowerPoint / PDF / Images)… | File ▸ Export ▸ For Canva… |
| File ▸ Document Setup… | File ▸ Publication Setup… `[Ctrl+Shift+P]` |
| File ▸ Quit | File ▸ Exit `[Ctrl+Q]` |
| Edit ▸ Find & Replace… `[Ctrl+H]` | Edit ▸ Find and Replace… `[Ctrl+H]` — same key, plus Find Next `[F3]` |
| View ▸ Snap to Grid | View ▸ Snap To ▸ Grid |
| View ▸ Smart Guides | View ▸ Snap To ▸ Dynamic Guides |
| View ▸ Guides & Columns… | File ▸ Layout Guides… |
| View ▸ Baseline Grid Spacing… | Text ▸ Baseline Grid… |
| View ▸ Apps | Tools ▸ Launch Another just a… App ▸ (six apps) |
| Insert ▸ Page Number Field | Insert ▸ Page Number (and Page Count) |
| Insert ▸ Picture from Library… | Insert ▸ Picture ▸ From Library… |
| Insert ▸ Mail Merge… | Tools ▸ Mail and Photo Merge ▸ (four) and Insert ▸ Mail and Photo Merge Field |
| Format ▸ Text Frame Columns… | Text ▸ Frame Columns… |
| Format ▸ Autoflow Text | Text ▸ AutoFlow |
| Format ▸ Colour Scheme… | Format ▸ Colour Schemes… (and the Schemes panel) |
| Format ▸ Cutout Studio… | Edit ▸ Edit in Cutout… |
| Format ▸ PhotoLab… | Edit ▸ Edit in Photo Filters… |
| Format ▸ Check Spelling… `[F7]` | Text ▸ Spell Check… `[F7]` — same key, plus Spell as You Type |
| Arrange ▸ Lock / Unlock `[Ctrl+L]` | Arrange ▸ Lock Object `[Ctrl+L]` and Unlock All `[Ctrl+Alt+L]` |

### 2.2 Reached somewhere other than a menu

| Python | this build |
| --- | --- |
| Insert ▸ Artistic Text | the rail: **Artistic Text (A)** |
| Insert ▸ Creative Frame Text | the rail: **Frame Text (T)** |
| Insert ▸ Rectangle, Insert ▸ Ellipse | the rail: **Smart Shapes (S)**, rectangle and ellipse presets |
| Insert ▸ QuickShapes ▸ (22 presets) | the rail: **Smart Shapes (S)** — see below |
| Format ▸ Picture Fill… / Remove Picture Fill | Format ▸ Fill… — `Fill::Kind::Bitmap`, the picture linked by path, `None` to remove |
| Format ▸ Transparency Gradient… / Remove | Format ▸ Transparency… |

**The shape set is identical, not merely similar.** `app/src/doc/SmartShape.cpp`
defines 24 presets and `pagecreator.py:3918` lists 24, in the same order, one
for one:

```
rectangle ellipse triangle right-triangle diamond pentagon hexagon octagon
star-5 star-6 arrow double-arrow chevron cross parallelogram trapezoid
heart lightning speech-bubble cloud starburst seal ribbon pennant
```

The Python app's Line tool is the third leaf of this build's **Pencil (N)**
flyout — Pencil · Pen · Straight Line (§9.23) — and its Hand tool is **Pan
(H)**.

### 2.3 One dialog instead of ten items

| Python | this build |
| --- | --- |
| Format ▸ Lists / Bullets ▸ disc · circle · square · 1.2.3. · a.b.c. · A.B.C. · i.ii.iii. · I.II.III. · Remove list | Format ▸ **Bullets and Numbering…** — all nine are reachable: `ListKind` None/Bulleted/Numbered, the five `NumberFormat`s (Arabic, I/i, A/a), nine levels, start-at, prefix and suffix. **One difference worth naming:** the bullet glyph is a *typed* character (`bullets:character`, `TextDialogs.cpp:390`) and not a pick-one-of-three, so • ◦ ▪ are each one keystroke away rather than one click. Capability equal, affordance thinner. |
| Format ▸ Text Styles ▸ Heading 1 · Heading 2 · Heading 3 · Body · Caption | Format ▸ **Text Styles** ▸ — filled from the style sheet, which defines Heading 1/2/3 (19.5/15/12 pt), Body and Caption (`app/src/text/TextStyles.cpp:103-155`); also the Text Styles panel and Format ▸ Text Style Palette… |
| Arrange ▸ Align ▸ Align Left Edges · Align Centres Horizontally · Align Right Edges · Align Top Edges · Align Middles Vertically · Align Bottom Edges · Centre on Page Horizontally | Arrange ▸ **Align** ▸ Left Edges · Centres Horizontally · Right Edges · Top Edges · Middles Vertically · Bottom Edges · Centre on Page — the same seven without the word "Align" repeated inside a menu called Align, plus Align and Distribute… and Distribute ▸ |

### 2.4 Gaps — this build does not do it, and not on purpose

Two, and they are the same shape: the model can do it, the window offers no way
to ask.

#### G1 · Update Contents and Index has no path through the window — JAN-257

Python: **Insert ▸ Update Table of Contents**.

Here, `MainWindow::updateGeneratedText()` exists
(`app/src/ui/MainWindowContent.cpp:363`), commits an undo step labelled *"Update
Contents and Index"*, and is covered by `app/tests/window/content.cpp` ▸
`aContentsListAndAnIndexGenerateAndUpdate`. Nothing in the
menu bar or on a toolbar reaches it. The only way to it is the Preflight
panel's own fix button (`app/src/ui/PreflightPanel.cpp:267`) — and the preflight
check's message tells the reader to

> *"Run Tools ▸ Update Contents and Index."* — `app/src/out/Preflight.cpp:484`

which is a menu item that **does not exist**. So the one instruction the
application gives about this points at nothing.

#### G2 · A page cannot be renamed — JAN-258

Python: **Format ▸ Page Properties… ▸ Page name**.

Here, `Publication::setPageTitle()` exists (`Publication.h:697`,
`Publication.cpp:1396`) and `Page::title` is saved, loaded and shown by the
Pages panel (`PagesPanel.cpp:428`). Its only caller in the repository is
`tst_model.cpp:555`. There is no dialog, no inline edit and no context item: a
page keeps the name it was created with.

### 2.5 Dropped, with the reason

The rest of Python's Page Properties dialog, which has four fields. Master page
is **present** (the Pages panel's Assign Master, and `Page::masterIds` holds a
list because X9 can stack two). The other two:

| Python field | why it is not here |
| --- | --- |
| **Page height**, with "Document default" as its zero | A per-page height is a *web* idea, inherited from the application WEBcreator grew out of — a page as tall as its content. A print publication's pages are all the publication's size; that is what a signature, an imposition and a trim mark all assume, and PagePlus has no per-page size either. `Page` deliberately has no height. |
| **Background colour**, with "None = use the master's" | PagePlus's own answer, and so this build's: a background is an **object** — a rectangle on the page or, for the whole publication, on the master. That makes it fillable, gradient-able and effect-able, which a colour field is not. Nothing is lost; it is reached by drawing instead of by typing. |

### 2.6 Panels and the rail

Every one of the Python app's twelve Studio panels is here — Align, Fonts,
Layers, Line, Pages, Paragraph, Preflight, Schemes, Swatches, Text Styles,
Transform, Transparency — and this build adds Character, Colour, Styles, Chart
Data, Charts and Images, plus Assets, Gallery and How To in the left-hand group.
Nothing on this dimension to close.

---

## 3. Preferences — what Jan has set, and what reaches the new window

This is the dimension with the sharpest edge on it, because it is the only one
where a thing can be lost *without anybody clicking anything*. Both
applications are `QSettings(ORG, 'PAGEdesigner')` with the same organisation —
`pagecreator.py:39` says `ORG = "justapagecreator"` and
`app/src/app/Options.h` says the same and says why — so **they share one file**
and the question is not where the file is but whether the new reader asks for
the key the old writer wrote.

Measured on 5 December 2026 against the file Jan actually has, which is
`/home/jan/.config-ii/justapagecreator/PAGEdesigner.conf` and not
`~/.config/...`: his session sets `XDG_CONFIG_HOME=/home/jan/.config-ii`, which
is the JAN-78 fix Options.h's last paragraph is about. There is a second,
nearly empty file at `~/.config/justapagecreator/PAGEdesigner.conf` holding one
line — written by a run that did not have his environment — and it is a
decoy; the live one is `.config-ii`.

### 3.1 Every key the Python app writes, against every key this build reads

Python's writers are `pagecreator.py`; this build's reader is
`App::loadPreferences()` (`app/src/app/Options.cpp:118`), plus four other
sites that own their own keys (`Session.cpp`, `MainWindow.cpp`,
`FontCatalogue.cpp`, `PhotoFilter.cpp`).

| Python key | written at | this build | verdict |
| --- | --- | --- | --- |
| `showStartup` | `10192`, read `9768` | reads **`showStartupAssistant`** (`Options.cpp:124`) | **gap** — different name, so the Startup Assistant checkbox does not travel. Both default to `true`, so Jan's *current* value survives by coincidence; the moment he unticks it in the Python app before the swap, the tick comes back. |
| `units` | `11126`, read `10571` | reads **`unit`** (`Options.cpp:122`) | **gap** — different name. Jan has `units=px`; the new window would come up in millimetres. The *value* is understood: `Units::token(Pixels)` is `"px"` (`Units.cpp:81` → `suffix()`), so a one-line migration is all this needs. |
| `smartguides` | `16448`, read `10574` | reads **`dynamicGuides`** (`Options.cpp:138`) | **gap** — different name. Both default `true`. |
| `autoUpdate` | `18064`, read `18026` | reads **`checkForUpdatesOnLaunch`** (`Options.cpp:167`) | **gap, and the worst of them.** Jan's file says `autoUpdate=false` — he turned it off deliberately. This build defaults `checkForUpdatesOnLaunch` to `true`, so the swap would silently *switch his update checking back on*. A preference a person has gone and changed is exactly the kind that must not be reverted by an install. |
| `updateRepo` | read `17887` | reads **`updateRepo`** (`Options.cpp:164`) | **present** — same name, carries across. |
| `updateBranch` | `18062`, read `17890` | reads **`updateBranch`** (`Options.cpp:165`) | **present** — same name. |
| `updatePath` | `18063`, read `17891` | no equivalent | **dropped**, with the reason: it is the path of the Python *script* the updater overwrites in place. A compiled application does not update itself by replacing one file, and `app/src/app/Update.cpp` carries the mechanism, not the source (`docs/CARRY-OVER.md` §1). Nothing for Jan to lose; the key is meaningless off the Python app. |
| `rulers` | `16407`, read `10818` | no preference; the action defaults checked (`MainWindow.cpp:3379`) | **present in effect.** Jan has `rulers=true` and the new window shows rulers out of the box. A *hidden* ruler would not travel, which is the same shape of near-miss as `showStartup`. |
| `grid`, `snap`, `baseline` | `16419`, `16445`, `16422`/`16440` | View ▸ Grid, View ▸ Snap To ▸ Grid, Text ▸ Baseline Grid exist; none is persisted | **gap, small and shared.** These three are *view* toggles that the Python app happens to remember and this build does not — neither for Python's keys nor under its own. Jan has none of the three set, so nothing of his is lost today. |
| `pin_left`, `pin_right` | `12050`, read `12041` | no equivalent — this build's dock pinning lives inside `restoreState()` and in the `workspaceLayouts` group (`Session.cpp:56`) | **dropped**, with the reason: the two applications do not have the same docks, so a boolean per side cannot mean the same thing in both. Jan has both `true`, which is this build's default (docks pinned, not auto-hiding). |
| `geometry`, `state` | `17994`, `18111`, read `12053` | `Session.cpp` reads geometry and state **inside** `workspaceLayouts/<name>/`, never at the top level | **dropped**, with the reason: a `restoreState()` blob is keyed to its own window's object names and `LAYOUT_VERSION`; handing the Python window's blob to this one would at best be ignored and at worst place docks that do not exist. The window size resets once, on the first run. The two stale top-level keys are harmless — nothing reads them. |
| `recent` | `16457`, read `16452` | reads **`recentFiles`** (`MainWindow.cpp:85`) | **gap** — different name, so Open Recent starts empty. See §3.2: in Jan's file this one is better lost than carried. |
| `templatesFolder` | `9923`, read `9821` | reads **`templatesFolder`** (`Options.cpp:130`) | **closed, and the one row on this table with nothing to migrate.** Python's Startup Assistant has a "My Templates" folder a person points somewhere, defaulting to `~/Documents/pageplus-templates`. Jan has not set it, so nothing is lost at the swap — but the *affordance* had no counterpart here, and that is a dialogs-dimension line as much as a preferences one. He picked `add_it` on JAN-252 (5 December); it is **built** as JAN-285 and lands on `main` with that merge, reading the folder back under **Python's own key name** (`Options.h: myTemplatesFolder`, key `templatesFolder`) precisely because both applications share one `PAGEdesigner.conf` — so a key read under the name it was written under needs no migration step at all. The thing JAN-279 has to do five times, this row does for free. See §6.4 G7, including what this line originally overstated. |
| `serifRoot` | `16554`, `16589`, `16650`, `16701`, read `16539` | no equivalent | **gap, low stakes.** Where the Python app last found a Serif installation to import from. Jan has not set it. |
| `pppDir`, `wppDir`, `canvaDir`, `importDir`, `placePdfDir`, `publishDir` | `16639`, `16565`, `17670`, `16503`, `12922`, `17745` | one key, **`lastDirectory`** (`MainWindow.cpp:4830`) | **present, deliberately narrower.** Six per-errand last-folders against one. Jan has none of the six set. `wppDir` is `.wpp`'s and goes with JAN-249. |
| `bmcUrl` | `12792`, read `12783` | `App::Collection::coffeeUrl()` is a constant — `https://buymeacoffee.com/IryQXWM5Id` (`Collection.cpp:116`) | **present, as a constant rather than a setting.** It is Jan's own URL and the same one. Jan has not overridden it. |
| `imagePainterCmd` | `18129`, read `12478` — re-measured, see §6.4 G8 | reads **`imagePainterCmd`** (`Options.cpp:135`, written `206`) | **present, same name** — JAN-356. The command the Python app shells out to for "edit this picture elsewhere". This build has Edit ▸ Edit in Photo Filters… and Edit in Cutout… of its own, which is why nothing asked for it — but an external editor is not the same thing as a built-in one, and the affordance over this key is **G8**. Read under the Python app's own name rather than renamed, so this is the one carried key with **nothing to migrate**: the two applications share one file. Jan has not set it. |
| `aiProvider`, `aiOpenAIKey`, `aiStabilityKey` | `18057`, `18059`, `18060` | nothing in `app/src/` mentions any of them | **gap, and the largest single one on this dimension — now answered, and answered in two halves.** The Python app has a picture generator with a provider choice (`pollinations` by default) and two API-key slots. Jan has **not** set either key in the live file, so no credential is at risk. He picked `build_pollinations` on JAN-252 (5 December): the *feature* is **built** (JAN-284), and the two key slots are **dropped** with his reason — free provider only, no API keys and no account fields. So `aiProvider` carries in effect as the single provider there is, and `aiOpenAIKey` / `aiStabilityKey` are deliberately absent rather than missing. See §6.4 G5. |

Keys this build reads that the Python app never wrote — `restoreLastSession`,
`recentCount`, `showHowTo`, `autosave`, `autosaveMinutes`, `keepBackup`,
`snapTolerance`, `crosshairCursor`, `theme`, `iconSize`, `showTooltips`,
`showHintBar`, `uiScale`, `largeHandles`, `highContrastSelection`, `colour`,
`lastSeenVersion`, `newPublication`, the `details` group, `lastSession`,
`workspaceLayout`, `fonts/recent`, `fonts/favourites`,
`photoFilterFavourites` — are all additions, each taking its struct default on
a machine that has never seen them. Nothing to adjudicate: a key that was
never written cannot be lost.

### 3.2 What is in Jan's file right now

Ten keys. Verbatim, with the two byte-array blobs elided:

```
[General]
autoUpdate=false
geometry=@ByteArray(...)
lastDirectory=/tmp/paperclip-run-jan-245-725ae56d-e2d-M3ll4r
pin_left=true
pin_right=true
recentFiles=/tmp/paperclip-run-jan-245-725ae56d-e2d-M3ll4r/jans-fonts-control.pagc, …/jans-fonts.pagc
rulers=true
showStartup=true
state=@ByteArray(...)
units=px
```

Two of those ten are **not Jan's at all**, and they are the two written in this
build's own key names: `lastDirectory` and `recentFiles` point into
`/tmp/paperclip-run-jan-245-…`, an agent's temporary directory that no longer
exists. That is JAN-83 reaching Jan's real configuration file: a run with his
`XDG_CONFIG_HOME` but an agent's `$HOME` saved two throwaway test publications
and they are now the whole of his Open Recent. After the swap the first thing
File ▸ Open Recent would offer him is two files in a deleted temp folder.
They want clearing as part of the install, not carrying.

So the install owes three things on this dimension, and only three:

1. **Read the five renamed keys once** — `showStartup` → `showStartupAssistant`,
   `units` → `unit`, `smartguides` → `dynamicGuides`, `autoUpdate` →
   `checkForUpdatesOnLaunch`, `recent` → `recentFiles` — taking the Python
   value only where this build's own key is absent, so a later edit here always
   wins. `autoUpdate=false` and `units=px` are the two that actually change
   what Jan sees.
   **Built**, JAN-279: `App::Migrate::fromPython()`
   (`app/src/app/Migrate.h`), called from `main()` before anything reads a
   preference.
2. **Clear the two JAN-83 leftovers**, rather than migrate them.
   **Built**, JAN-279, in the same pass and by the only rule that can be
   stated without naming a temporary directory: a recent file has to exist on
   disk, and a `lastDirectory` has to be a directory. Both of Jan's point into
   a `/tmp` folder that was deleted, so both go.

   Two notes on how, because both were decisions:

   * **It is in the application, not in `install.sh`.** The script writes no
     settings at all — `--where` says so and says why: where they go is
     QStandardPaths' decision and only the binary can answer it. It also
     settles the decoy for nothing. Nothing in `Migrate.cpp` names a path, so
     the only file it can ever touch is the one the same run would read and
     write anyway; a run without Jan's `XDG_CONFIG_HOME` migrates the empty
     `~/.config` file and finds nothing in it.
   * **It is one-shot, with a `migratedFrom=python` marker, and it leaves the
     Python keys alone.** `pagecreator` still runs from a terminal after the
     swap and needs its own names, which is exactly why a second migration
     must not happen: Jan ticks update checking back on here, Python writes
     `autoUpdate=false` again next week, and a migration that ran twice would
     take it straight back off.

   Both are driven from a copy of Jan's own ten-key file, committed as
   `app/tests/fixtures/jans-PAGEdesigner.conf` —
   `tst_app::jansOwnFileCarriesAcrossAndHisLeftoversGo`.
3. **Write down `aiProvider`/`aiOpenAIKey`/`aiStabilityKey` and
   `imagePainterCmd` as dropped, with a reason**, or build them. They are
   unset in Jan's file either way, so this is a paperwork decision and not a
   data-loss one.

   **Both halves are now answered, and both were built rather than dropped.**
   The AI keys went to Jan, who said build it: one provider and **no key
   fields at all**, with the reason written into `pic/AiImage.h` (JAN-284,
   G5). `imagePainterCmd` was built as **G8** (JAN-356) — and it is the only
   key on this dimension that needed *nothing* adding to
   `Migrate::fromPython()`, because it is read under the Python app's own name
   out of the file the two applications share. All three of the things this
   dimension owed are discharged; none of them is still a decision.

---

## 4. File formats

`docs/FORMATS.md` is this build's own format table; the question here is only
whether anything the Python app opens, places, saves or exports has no answer.
Measured by taking every quoted filter string out of `pagecreator.py` (21 of
them) and every one out of `app/src/` and matching them.

### 4.1 The publication itself

| | Python | this build |
| --- | --- | --- |
| native | `.pagc` — `EXT = ".pagc"` (`pagecreator.py:40`), dialog filter *"PAGEdesigner publications (*.pagc)"* (`16733`) | **the same extension and the same dialog words** (`PagcFile.cpp:276,281`) |

**This is the line the whole swap rests on and it is clean.**
`docs/FORMATS.md:9` says this build reads `.pagc` versions 1, 2, 3 and 4 and
writes 4, and §3 of that document — *"`.pagc`, version 1 — the Python
PAGEdesigner's files"* — is the Python schema written out. Every publication
Jan has made in the Python app opens in this one, under the same name, from the
same dialog. He does not have to convert anything and nothing is read-only.

### 4.2 Open, import and place

| Python filter | `pagecreator.py` | this build | verdict |
| --- | ---: | --- | --- |
| `PagePlus publications (*.ppp)` | `16637` | `Serif PagePlus publications (*.ppp *.PPP)` — and the uppercase variant Serif's own discs use | **present** |
| `PDF documents (*.pdf)` (Place PDF) | `12920` | `PDF documents (*.pdf)`, and PDF is row 8 of the picture table (`ImageStore.cpp:45`) so a PDF places as a picture too | **present** |
| `Pictures (*.png *.jpg *.jpeg *.gif *.webp *.svg *.bmp *.tif *.tiff)` | `13803`, and five narrower picture pickers at `1492`, `13542`, `14251`, `15851`, `15924` | `Pic::openFilter()`, built from the twelve-row format table — the nine Python suffixes plus Photoshop, camera RAW (31 suffixes), JPEG XR and GRAPHICartist `.jai` | **present**, a superset |
| `All importable (*.ppp *.pdf *.pptx *.png *.jpg *.jpeg *.svg)` | `10178` | File ▸ Import ▸ has a named item per format rather than one combined filter | **present**, renamed — §2.1's pattern |
| `Canva-compatible files (*.pptx *.pdf *.png *.jpg *.jpeg *.svg)` | `17667` | `Everything Canva writes (*.pptx *.pdf *.png *.jpg *.jpeg *.svg)` — the same six | **present**, renamed |
| `From Canva — PowerPoint (*.pptx)` / `Images (…)` | `10180` | `PowerPoint presentations (*.pptx)` | **present** |
| `CSV files (*.csv)` (mail merge) | `14845` | `Delimited text (*.csv *.tsv *.txt)` | **present**, a superset |
| `Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)` (the fill-picture picker) | `15643` | the format table again — and JAN-259 is exactly this pattern on this build's side | **present** |
| `Documents (*.pdf *.doc *.docx *.odt *.xls *.xlsx *.ods *.ppt *.pptx *.zip *.txt *.mp3 *.mp4 *.jpg *.png)` | `14419` | the same fifteen, behind the Hyperlink dialog's **Browse…** — see **G3** below | **ported**, JAN-280 (the filter; not the embedding behind Python's button) |
| `WebPlus publications (*.wpp)` | `16563` | — | **dropped**, `docs/CARRY-OVER.md` §3.1, JAN-249 |

Formats this build opens that the Python app has no idea about — `.pagb` books,
EPS, ICC profiles, iCalendar, HTML, Word and OpenDocument text, database files,
font files, Photoshop, camera RAW, JPEG XR, `.jai` — need no adjudication in
this direction.

### 4.3 Save and export

| Python | `pagecreator.py` | this build | verdict |
| --- | ---: | --- | --- |
| `PAGEdesigner publications (*.pagc)` | `16733` | the same | **present** |
| `PDF documents (*.pdf)` | `17408` | File ▸ Publish as PDF… — section J, far wider | **present** |
| `EPUB eBooks (*.epub)` | `17298` | `EPUB books (*.epub)` | **present** |
| `PowerPoint presentations (*.pptx)` (For Canva) | `17536` | `PowerPoint (*.pptx);;PDF (*.pdf);;Pictures (…);;` | **present**, a superset |
| Export As Picture: `PNG`, `JPEG`, `TIFF`, `BMP`, `WebP` image | `17644-17645` | `Pic::saveFilter()` — every table row with `canWrite`, which is QImageWriter's writable set: the five plus GIF | **present**, a superset |

### 4.4 The two gaps this dimension found

#### G3 · A file link has to be typed — no Browse… — **built, JAN-280**

Python's hyperlink dialog offers *"A document (PDF, Word…)"* with an **Add a
File…** button (`pagecreator.py:14416`) and that fifteen-suffix `Documents (…)`
filter (`pagecreator.py:14419`). Here, `Doc::LinkKind::File` exists
(`Hyperlink.h:31`), is one of the seven kinds §9.32's drop-down offers
(`Dialogs.cpp:934`), is the one kind PDF lets Open In travel with
(`Dialogs.cpp:1015-1019`) — and its target was `setEditable(true)` with no
Browse button anywhere in `Dialogs.cpp`. The path was typed.

Two notes kept this honest. The capability was **not** missing, so this was the
same shape as §2.3's bullet glyph: equal in what it can do, thinner in how it
is asked for. And the two are not the same idea underneath — Python *embeds*
the chosen file into the publication as a base64 `data:` asset, which is a
WEBcreator inheritance of exactly the kind JAN-249 excluded, whereas this build
links a path on the machine the publication is read on, which is what PDF
actually carries. **The gap was the missing file picker, not the missing
embedding**, and it was fixed as the former.

What is there now: a **Browse…** beside the Target field, shown for the `File`
kind and for no other, opening `QFileDialog::getOpenFileName` with Python's
fifteen suffixes copied across unchanged and `All files (*)` behind them. It
starts in the folder of whatever is already typed, so a near-miss is corrected
where it stands, and otherwise in `lastDirectory` — read and not written, since
that key is where the *publication* lives and choosing a document to link to is
not the application moving house. The field stays editable: the picker is an
offer, not a gate.

And the embedding stayed behind. What is stored is `file:` + the path, as
`PageObject::link` has stored every kind of target since `P1`; the publication
gains no asset, which is the last assertion in `app/tests/window/objects-links.cpp` ▸
`theHyperlinkDialogBrowsesForAFileRatherThanAskingForItToBeTyped`.

#### G4 · Centimetres is not one of the units — **closed**, JAN-281

Python's ruler offers five: `UNITS = ('px', 'cm', 'mm', 'in', 'pt')`
(`pagecreator.py:8668`). This build offered five too — millimetres, points,
inches, picas, pixels — but they were not the same five: picas in,
**centimetres out**. `grep -i centimet app/src/` was empty.

Jan has `units=px`, so nothing of his was lost. It was a gap rather than a drop
all the same, and a wider one than the Python dimension shows: PagePlus's own
default unit is centimetres (`docs/reference/pageplus-x5-user-guide.txt:1995`),
so a person arriving from either application may go looking for it.

Closed as the audit said it would be: `Units::Unit::Centimetres`, and one row
each in `toPoints()` (72/2.54, which is ten millimetres exactly),
`suffix()`, `name()` and `decimals()` — `Units.h:15-22`, `Units.cpp`.
`token()` returns the suffix, so the token is `cm` and no fifth row was
needed; the drop-down order comes from `all()`, where it sits beside
millimetres. Three decimals rather than millimetres' two, so a cm field states
the same hundredth of a millimetre a mm field does and switching unit cannot
round the geometry a person then commits.

Nothing else needed touching, and that is the measurement worth recording:
the Preferences ▸ Units drop-down (`AppDialogs.cpp:102`), the status bar's
units drop-down (`MainWindow.cpp:2514`), the context bar's Measurement Unit
(`MainWindow.cpp:1359`) and all ten unit-bearing spin boxes build themselves
from `Units::all()`, `Units::suffix()` and `Units::decimals()` rather than from
lists of their own — so the new unit arrived in every one of them with no edit.
That is the JAN-259 failure mode not repeating.

One thing the Python dimension did not show: `App::Migrate` copies Jan's
`units` value across verbatim, and `Units::fromToken` silently fell back to
millimetres for anything it did not know. A Python user with `units=cm` would
have been moved to millimetres without being told. All five of Python's tokens
now resolve, which `tst_units` asserts by name.

---

## 5. Help and guides — restated with its measurement

Audited 4 December 2026 and reported clean in a comment; the condition says
this document, so here it is.

| | Python | this build | verdict |
| --- | --- | --- | --- |
| the Help menu, item for item | Jan's own order | the same order | **present** |
| Buy Me a Coffee | `bmcUrl`, defaulting to Jan's | `App::Collection::coffeeUrl()` → `https://buymeacoffee.com/IryQXWM5Id` (`Collection.cpp:116`) — the identical URL | **present** |
| the hidden "Update Available" item | shown only once a check has seen a newer version | `Preferences::lastSeenVersion` (`Options.h`) holds what the last check saw, so the item can appear without going to the network | **ported** |
| the updater itself | overwrites `updatePath` in place | `app/src/app/Update.cpp` — the mechanism carried over, the source not (`docs/CARRY-OVER.md` §1) | **ported**, and `updatePath` is §3.1's one drop |
| `manual.html` / `manual.pdf`, `quickstart.html` / `quickstart.pdf` | four files beside `pagecreator.py` | `docs/guide/` | **present** — the four *files*. The *window* they open in is not the same, and §6.3 is where that is adjudicated. |

---

## 6. Dialogs

Instalment three, measured 5 December 2026 against the same two sources and
this repository at `95eeb49`.

A dialog is not on a menu, so §2's instrument cannot see it. These were counted
by reading the two sources for the call that gives a window its title —
`setWindowTitle` on the Python side, plus its two title-taking helpers
`form_dialog` (`pagecreator.py:9641`) and `library_picker` (`:1466`); and on
this side `setWindowTitle` plus the four helpers that pass a title through
(`makeDialog` in `ContentDialogs.cpp:49` and `MergeDialogs.cpp:33`,
`panelDialog`/`makeDialog` in `TextDialogs.cpp:46`, `askLength` in
`ContentDialogs.cpp:595`, `reportResult` in `OutputDialogs.cpp:1452`). Call
sites, not grep totals: a helper is counted once per caller, because that is
once per window a person can be looking at.

| | Python | this build |
| --- | ---: | ---: |
| dialogs, by title | 69 | 93 |
| of those, reachable in the print build | **45** | 93 |

**Measured against `main` at `95eeb49`, and that qualification is load-bearing.**
The first pass of this section was taken from a working tree that had JAN-258's
branch checked out underneath it, and it reported 92 dialogs including a **Page
Properties** window that is not on `main` at all. Every line number below was
re-read against `main` afterwards. The lesson is the one §1 already gives for
`PC_SRC`: name the commit, then check the citation against it, because a shared
working tree is not a commit.

### 6.1 Twenty-four of Python's sixty-nine cannot be opened at all

The trap §1 warns about on the tool rail is worse on this dimension, and it has
to be cleared before any of the rest means anything. **Twenty-four** of the
Python app's dialogs are the WEBcreator half, and none of them has a trigger in
the print build:

- **Nine** are opened by a `WEB_TOOLS` tool — Navigation Bar, Share Buttons,
  Edit Form, Search Box, Edit HTML Fragment, YouTube Video, Google Map,
  News Feed, Photo Gallery. `WEB_TOOLS` is the ten ids hidden from the rail
  (`pagecreator.py:8447`); the rail as built is ten entries and holds none of
  them.
- **Thirteen** are the publishing and SEO set — Publish your site, Your site is
  ready — put it online, Netlify deploy, GitHub publish, Live site updated,
  Check Links, Import Website, Open WebPlus Site, Site-wide SEO,
  SEO — *page*, Auto-generate SEO, Add News from a Link, and Preview — *file*
  (`DevicePreviewDialog`, the Website / Tablet / Phone widths, `:16796`).
- **Two** are reachable in neither build: Custom CSS and Insert Index Page.
  Both have a `QAction` built in `build_menus` (`:10832`, `:10783`) that is
  then never added to a menu, a toolbar or a context menu. The comment above
  the Custom CSS action still says it is created early *"so it can appear both
  in the Insert menu and on the left tool rail"*; it appears in neither. Insert
  Index Page builds *"a grouped, hyperlinked index of every other page in the
  **site**"* (`:14897`) — a sitemap, not a print index, and not the same thing
  as §2.4's G1.

This was verified rather than assumed, and the assumption it replaces was mine:
the menu bar has **no** web entries to adjudicate. `build_menus` has no
print/web conditional in it at all (`:10825`) — the web items are simply never
passed to `menu()`. Re-running §1's instrument reproduces instalment one's
figures exactly — 7 menus, 168 entries, 10 tools — and none of the 168 is a web
entry, so §2's adjudication has no hole in it. The web half is **dropped**, by
the same reasoning and the same owner as JAN-249's `.wpp`: WEBcreator owns it.

The honest denominator for this dimension is therefore **45**, not 69.

### 6.2 Present, most of them under X8's name

Forty of the forty-five — the forty-first is G2, below. The renames follow
§2.1's rule: PagePlus X8's vocabulary, because the specification is X8's menu
tree.

| Python | this build |
| --- | --- |
| Settings | **Options** (`AppDialogs.cpp:89`) |
| Document Setup | **Publication Setup** (`Dialogs.cpp:89`) |
| Guides & Columns | **Layout Guides** (`Dialogs.cpp:374`) |
| Insert Page | **Page Manager** (`Dialogs.cpp:459`) |
| Create Table | **Insert Table** (`ContentDialogs.cpp:161`) |
| Edit Table | **Table Formats** (`ContentDialogs.cpp:211`) |
| Frame Properties | **Text Frame Properties** (`TextDialogs.cpp:138`) / **Picture Frame Properties** (`PictureDialogs.cpp:227`) — two, because the controls are not the same |
| Cutout Studio | **Cutout** (`PictureDialogs.cpp:349`) |
| PhotoLab — Adjust Picture | **Photo Filters** (`PictureDialogs.cpp:486`) |
| Colour Scheme | **Colour Schemes** (`ColourDialogs.cpp:1487`) |
| Picture / Texture Fill | **Fill** — `Fill::Kind::Bitmap` (`ColourDialogs.cpp:470`); its picture filter was JAN-259 |
| Linear / Radial Gradient | **Fill** / **Line Fill**, gradient kinds (`ColourDialogs.cpp:470`) |
| Transparency Gradient | **Transparency** (`ColourDialogs.cpp:726`) |
| Export PDF | **Publish PDF** (`OutputDialogs.cpp:753`) |
| Export As Picture | **Export as Picture** (`OutputDialogs.cpp:980`) |
| Find & Replace | **Find and Replace** (`TextDialogs.cpp:847`) |
| Transform | **Rotate and Shear** (`Dialogs.cpp:849`) and the Transform panel |
| QR Code | **QR Code Content** (`PictureDialogs.cpp:747`) |
| Calendar | **Calendar Properties** (`ContentDialogs.cpp:783`) |
| Chart | the **Chart Data** and **Charts** panels (§2.6) |

The rest are title-for-title: Character, Baseline Grid
(`TextDialogs.cpp:565`), Spell Check, Replace Colour, Filter Effects, Table of
Contents, Convert Text to Table, Preflight Check, Print, Print / PDF Preview,
Picture from Library, Move Repeated Objects to Master Page, About, the colour
selector and the Startup Assistant.

**And one that is not present on `main`: Page Properties.** Python's is
`form_dialog(self, 'Page Properties', …)` (`:15055`); the window here, with the
page-name field that renames a page, is commit `ae5d65a` on the
`jan-258-page-rename` branch and `grep pageProperties app/src/ui/Dialogs.cpp`
on `main` finds nothing. So **§2.4's G2 is still open on `main`** even though
JAN-258 is marked done: the work exists, it was never merged, and JAN-268 is
the card for cherry-picking it. This section nearly recorded it as present,
which is precisely the failure the audit is supposed to prevent — a line ticked
against work that is not in the build Jan would be given.

Two lines the issue asked for by name:

- **The Startup Assistant's sections.** Python offers four routes — Design
  Templates, My Templates, New Publication, Open (`:9697-9700`). This build
  offers five, plus a sixth the route list does not show: Open, New, Templates,
  Learn, News (`StartupAssistant.cpp:106`) and typing, which is *"a route of
  its own"* (`:166`). Design Templates → **Templates**, New Publication →
  **New**, Open → **Open**. Learn, News and Search are additions. **My
  Templates is the one with no counterpart** — G7 below.
- **The Cutout / PhotoLab studios.** Both present, renamed, and reached from
  Edit rather than Format — §2.1 already has the menu side of that.

### 6.3 Different in shape, with the reason

| | Python | this build | why |
| --- | --- | --- | --- |
| **Crop Picture** | a modal dialog (`:13561`) | no dialog — cropping happens on the canvas, and the undo entry is called *Crop Picture* (`CanvasPictures.cpp:199`, `:614`) | the same §2.2 shape: reached somewhere other than a dialog. Dragging a crop beats typing one, and PagePlus's own Crop tool works this way. |
| **Add a picture** | a three-button question box — From a file… / Create with AI… / Cancel (`:13532`) | no chooser: Insert ▸ Picture ▸ From File… · From Scanner… · From Library… are separate menu items | a box asking which *kind* of picture is only needed because Python has one entry point. Three menu items are the same choice made before the click instead of after. The *AI* branch is G5 — the chooser's absence is not the gap, the branch behind it is. |
| **User Guide**, **Quick Start Guide** | an in-app window — `QPdfView` for the PDF, `QWebEngineView` for the HTML, falling back to the system viewer (`:12732-12760`) | an in-app window, `ui/GuideWindow.*`: the HTML guide in a `QTextBrowser`, with Back, Contents, a zoom, Print…, Full Screen, Close and Open as PDF, and the Python window's keys (Esc/Ctrl+W, Ctrl+P, F11, Ctrl±, Ctrl+0). Only the PDF installed → the desktop's viewer through `App::Collection::openExternal` (`xdg-open` first); neither → the online copy, naming every path it looked in | **carried, without QtWebEngine.** This row used to say "dropped": the guides were handed to `QDesktopServices::openUrl`, on the grounds that it honours the reader Jan has chosen. On Jan's desktop that call returns true and opens nothing (JAN-196/197), so both Help items did nothing at all (JAN-976 All-2). The window was brought back on JAN-980. The guide HTML is simple enough for `QTextBrowser`, so `QtWebEngine` — a ~150 MB dependency — still stays out. |
| **Master Page Properties** | Name + Background (`:16092`) | Name is the context bar's editable Master combo, §9.35 (`MainWindow.cpp:1563-1570`, undo *Rename Master Page*); Background is §2.5's dropped field | a master page **can** be renamed here, so this is not a second JAN-258: `setMasterName` has a real caller, which is the thing JAN-258 was about. |
| **the colour selector** | `QColorDialog` with an eyedropper pushed into it (`:9583`) | **Colour Selector** (`ColourDialogs.cpp:166`) — RGB, CMYK, HSL, Greyscale and Registration models, per-channel values, hex and a ±100 % tint | far wider, because a print application needs CMYK and a separation name. One affordance was missing from it all the same — G6, **since built**. |

### 6.4 The four gaps this dimension found

#### G5 · Create an image with AI — reachable in the print build, and absent here

`ai_picture()` (`pagecreator.py:14023`) opens **Create an image with AI**, a
prompt box over `ai_generate_image()` (`:1613`) with a provider choice —
Pollinations by default, free and accountless, with OpenAI and Stability behind
the two API keys. It is reachable in the print build **two ways**, neither of
them a web tool:

- the picture object's own affordances — the context bar's *Replace Picture…*
  (`:12322`), the right-click menu's *Replace Picture…* (`:16393`), and
  double-clicking a picture (`:12650`, `:12710`, `:12999`) — all of which call
  `pick_picture()`, whose question box offers *Create with AI…* (`:13536`);
- the **Assets** panel's *AI image…* button (`:11745`). The Assets dock is one
  of this build's own fourteen, so that panel is not web-only either.

`grep -rni 'pollinations\|stability\|openai' app/src/` is empty. This build has
no such feature.

This changes §3.1's reading of `aiProvider` / `aiOpenAIKey` /
`aiStabilityKey`. There, with only the settings file to go on, it looked like
paperwork: the keys are unset in Jan's file, so no credential and no data are
at risk. Measured from this side it is an **affordance Jan can reach today in
two clicks and will not be able to reach after the swap** — which is precisely
what his parenthesis is about. Still no data loss; now a feature decision, and
his rather than mine: build it, or drop it with a reason. It is the largest
single gap in this audit.

**Jan's answer, 5 December, JAN-252: `build_pollinations` — build it, free
provider only, no API keys and no account fields.** It is **built** as JAN-284,
on `origin/jan-284-ai-pictures` (`405e5b6`, `884c775`) and not yet on `main`,
which is a `git log` statement and not a `git status` one (§6.2). Both of
Python's routes are there — the picture's *Replace Picture…* and the Assets
panel — behind one **Create with AI** dialog (`PictureDialogs.cpp:1016`), and
the provider picker and the two key slots are **dropped** with his reason, so
this application has no credential field anywhere in it. The free endpoint was
measured against rather than assumed (`pic/AiImage.h`): no key of any kind
answers `200 image/jpeg`, one picture per 45 seconds per address with the
refusals named, and the free tier marks its own output whatever `nologo=true`
asks — which the dialog says in advance rather than letting Jan find it in the
corner of a page. Where it lands and whether it is installed are his two
remaining questions on JAN-252 (`ai_branch`, `ai_install`), not this document's.

#### G6 · A colour cannot be picked off the screen — **built, JAN-282**

Python's colour button offers **Pick from screen** twice over — in its popup
menu (`:9575`) and as a button pushed into the colour dialog itself, which is
why that dialog is built non-statically and the comment there says so
(`:9583-9590`).

When this was measured, `grep -rni 'grabWindow\|eyedropper\|pick.*screen'
app/src/` found nothing and the one `#include <QScreen>` in the tree was
`MainWindowApp.cpp`'s, for geometry. There is now a **Pick from Screen** in
both places Python has one: in the Colour Selector beside its preview
(`ColourDialogs.cpp:290`) and on the Colour panel beside *Add to Palette*
(`ColourPanels.cpp:471`) — the panel is this build's answer to Python's
popup-menu entry, there being no colour popup *menu* here for it to live in.
The sampled colour arrives in whichever model the dialog is already on rather
than switching it to RGB, because somebody who came here for CMYK wants a CMYK
number back; on the panel it goes to the armed target like any other colour.
The dialog around it is much the stronger of the two, so this was always one
button and not a colour model.

**The Wayland question, measured — and this is the part worth writing down.**
`QScreen::grabWindow` is the wrong instrument for Jan's session. A Wayland
client cannot read another client's pixels — the protocol's design, not a gap
in it — so a grab there reaches this application's own windows and nothing
else, which is an eyedropper that works on everything except the logo being
sampled. The session's desktop portal is the sanctioned way in, and on Jan's
machine it is there: `org.freedesktop.portal.Screenshot` answers at **version
2** on the session bus, which is the version that has `PickColor`, and
`xdg-desktop-portal-hyprland` 1.4.1 serves it by running `hyprpicker`
(`/usr/bin/hyprpicker`, installed). Measured by calling it: `PickColor`
returned the handle
`/org/freedesktop/portal/desktop/request/1_2107/jan282probe` — the path derived
from the caller's own bus name and the `handle_token` it sent, which is exactly
what `ScreenColour.cpp` subscribes to *before* it asks, so the reply cannot
arrive before the listener does — and `hyprpicker --format=rgb --no-fancy` came
up on the screen. The probe was cancelled there rather than taking a colour.

So **not a drop**. `ScreenColour.h` keeps the two routes apart: the portal in a
Wayland session, a grab and a crosshair with a loupe anywhere else. Where
neither is available — a Wayland session whose portal is missing or older than
version 2, a build without Qt's D-Bus module, a platform whose screen cannot be
read — both buttons are **disabled and carry the reason as their tooltip**, and
`ScreenColour::pick()` returns an *invalid* colour rather than a colour nobody
chose. A Pick from Screen that silently hands back black is the failure this
avoids, and it is the side `tst_window` pins, because the suite runs offscreen
where neither route exists.

One icon, `act-pick-from-screen`, takes the set to 403.

#### G7 · My Templates — no folder of Jan's own that he points at

**My Templates** is one of Python's four Startup Assistant routes (`:9698`): a
folder a person points somewhere, kept in `templatesFolder` and defaulting to
`~/Documents/pageplus-templates` (`:9923`, read `:9821`). This build's
Assistant has a **Templates** route, and it is the 698 X8 templates
(`StartupAssistant.cpp:106`, `PagePlusPack.cpp`) — the packs it finds for
itself. There is no route to a folder of the person's own, and no preference
naming one.

§3.1 found this from the settings side and called it *"a dialogs-dimension line
as much as a preferences one"*. It is the same single gap seen twice, and it is
counted once, here. Jan has not set `templatesFolder`, so nothing of his is
lost at the swap; the affordance has no counterpart.

**A correction to the sentence above, found on 5 December while recording Jan's
answer.** "There is no route to a folder of the person's own" was overstated.
The Assistant's Templates route has carried a **My Templates** node since P9
(`StartupAssistant.cpp:553`, `cc06b69`), fed by `Asset::userTemplates()` out of
`Asset::userTemplateDirectory()` — `…/templates` under the application's own
data directory, which *Save as Template* writes to and the Folders page names
(`AppDialogs.cpp:306`). So a person's own templates were always listed. What
was genuinely absent is Python's `templatesFolder`: **a folder Jan points at**,
anywhere he likes, and a preference naming it. That is the gap, and it is
narrower than this section first claimed — the kind of over-reading §6.2 is
about, caught the same way, by reading `main` rather than an impression.

**Jan's answer, 5 December, JAN-252: `add_it`.** Built as JAN-285 (`9a1af25`)
and **landed on `main` by this merge**. It was written here as a branch first,
because its card read *done* while its commit sat on `origin/jan-285-my-templates`
alone — exactly the G2 shape §6.2 warns about, and caught by §6.2 rather than
by anyone noticing. The commit adds the pointed folder as a preference and a
**sixth** Assistant route over it (`routes()` is
`{Open, New, Templates, Mine, Learn, News}`, `StartupAssistant.cpp:110`);
"a fifth route" counted Python's four rather than this build's five.

#### G8 · Edit in PAINTcanvas — the picture handed to another editor and taken back — **built, JAN-356; merged and installed 14 December, `b95e749`** (§8.3)

**The eighth, and it is the one this document went to press without.** Found
from the settings side in §3.1 as `imagePainterCmd` and named in §3's own
instruction 3, it was then left out of §8's table — so the table that claims to
be the complete list of what stands between this audit and the parenthesis was
one affordance short, and §8's closing sentence counted it short too. That is
the fault being corrected here, and it is worth being plain about the shape of
it: a gap found in one dimension has to be *counted* in another, and the
counting is where this one fell through.

`edit_in_paint()` (`pagecreator.py:12484`) writes the selected picture out,
opens it in another editor, watches the file and puts the saved result back on
the page. **Re-measured against the file as it is now** — `1.49-00`, **18,210** lines,
5 December, and the installed copy at
`~/.local/share/pagecreator/pagecreator.py` is still byte-identical to the
checkout (`md5sum` agrees, which is the §1 check) — because the numbers this
gap was raised with were a revision old and every one of them had moved by
about twenty lines. §1's own instruction is to re-grep rather than trust them,
and it earns its keep here. Note that the file is longer than the 18,139 lines
§1 and `docs/CARRY-OVER.md`'s header name, so neither document's numbers are
interchangeable with these.

It is reachable three ways, which is **G5's shape exactly** and why it is
counted on this dimension rather than on §2's: not one of them is a menu entry,
so none is among Python's 168.

| route | where | and the correction |
| --- | --- | --- |
| the **Apps** toolbar | `:11078`–`:11084` | this was raised as *"the picture object's context bar"* and it is not one. `QToolBar('Apps')` is a **permanent top toolbar** holding two buttons, *Edit in PAINTcanvas* and *WEBcreator*, with the text beside the icon. So the affordance is not tucked into a selection-dependent bar at all: it is one of the two most prominent buttons in the window, and the rebuild's answer has to be at least as reachable as a menu item. |
| the **Assets** panel's button | `:11815`–`:11818` | beside *Browse…*, *Open…* and *AI image…* — the same panel G5's AI button is on, and one of this build's own fourteen docks. |
| the **right-click** menu on a picture asset | `:16465` | the only one of the three that is given the asset key directly rather than reading the selection. |

The editor is configurable — `imagePainterCmd`, written at `:18129` and read at
`:12478`, with the Settings field at `:18090` whose placeholder is *"paint (just
a… PAINTcanvas)"*, so blank means PAINTcanvas — and it offers to install
PAINTcanvas when it is missing (`:12489`). The promise it makes is at `:12520`:
*"Editing “%s” in PAINTcanvas — save there (Ctrl+S) and it updates here."*

`grep -rn 'imagePainterCmd' app/src/` was empty and `paintcanvas` appeared
once, in `Collection.cpp:29` — the Launch Another just a… App list, which
starts the application but does not hand it a picture.

**Measured before costing it, and the measurement changed the answer.** Three
quarters of the round trip was already built, in two named undoable steps:

- `Publication::extractPicture()` (`doc/Pictures.cpp:255`) writes an embedded
  picture out **and relinks to it**, and its own comment says what for — *"the
  picture is now a file that can be edited in another application and updated
  here"*;
- `Publication::updateChangedPictures()` (`:309`) re-reads every linked picture
  whose file has moved on, forgetting the decoded copy, as the one undo entry
  *Update Pictures*.

Both are reachable today, as **Extract** and **Update** in the Images panel and
in the Resource Manager. So this build already did the data half of the round
trip, in three steps a person drives by hand. What was absent was the
convenience and the preference: hand the file to the editor for me, and notice
when I save instead of making me come back and click Update.

**Built, and it is a composition rather than new machinery.**
`App::Collection::pictureEditor()` resolves the editor — the collection's own
PAINTcanvas unless `imagePainterCmd` names something else, out of the same
sibling table the Launch Another just a… App menu reads, so there is one
opinion in the application about what is installed. The install offer is kept,
and the key is editable as *Edit pictures in* on §14.26's General page. One
icon, `pic-edit-in-paintcanvas`, takes the set to 404.

**Two surfaces, and they are the two its siblings have.** Edit ▸ **Edit in
PAINTcanvas…** and a §9.17 context-bar button — exactly where Edit in Cutout…
and Edit in Photo Filters… are, which §2.1 already records as this build's
answer to Python's *Format ▸ Cutout Studio…* and *Format ▸ PhotoLab…*. Python's
three routes are not matched one for one on purpose: there is no on-canvas
right-click menu in this build at all (§2.2's shape, and `grep -rn
'ContextMenuPolicy' app/src/ui/` finds one, the Pages panel's), and a permanent
top toolbar of two buttons is a window this application does not have. What the
measurement above demands is that the affordance be *no less* reachable than a
menu item, and a menu item plus the bar that appears whenever a picture is
selected is more reachable than one of the two, not fewer.

Three things it does that the Python app does not, each a decision and not an
embellishment:

| | |
| --- | --- |
| **the re-import is undoable** | `_reimport_paint()` (`:12534`) does not call `self.commit()` — compare `adjust_picture()` (`:12549`) immediately below it, which does. So in the Python app a picture that comes back from PAINTcanvas **cannot be undone**. Here it is one entry, *Edit in PAINTcanvas*, which is the bar every other operation in this build is held to. |
| **an embedded picture comes back embedded** | Python always exports a copy; this build sends a **linked** picture to the editor as the file it already links to, and an **embedded** one out to a temporary file and back in embedded — relink first and embed second, inside one `begin()`/`commit()`. Relinking first is what keeps the pan, the zoom, the crop and the filters, because relink is the operation that deliberately keeps them. A round trip that quietly turned a self-contained publication into one linking into `/tmp` would be a worse bug than the missing affordance. |
| **a missing linked file says so** | editing a linked picture whose file has gone is a Relink and not an edit, and naming which is more use than opening an editor on nothing. |

**One thing it deliberately does not do, and the reason is a cache invariant.**
An embedded picture comes back as a *new* asset rather than new bytes written
under the key it already had — which leaves the pre-edit version in
`assets()`, and `toJson()` writes every asset, so it stays in the saved file.
The obvious tidier answer is wrong here: asset keys are content-addressed, and
`Pic::Store::raw()` relies on precisely that to cache an embedded picture when
there is no file to stat — *"the source string already changes when the bits
do"* (`ImageStore.cpp:678`). New bytes under the old key would be served from
the copy decoded before the edit, so the picture would come back and the page
would not show it. The same leftover is true of Replace Picture and of Convert
to Picture, which is why collecting unreferenced assets is a question about the
model and not about this command. `Publication::setAsset()` has **no caller in
`app/src/`** and this did not become its first one.

Two things kept **exactly** as Python has them, because both are load-bearing:
the 400 ms wait before reading a saved file, since an editor writes in more
than one step and the first truncates (`:12531`–`:12532`); and the
`imagepainter` sentinel, which is how the Python app spells *"our own
editor"* — the word names the Serif program PAINTcanvas stands in for, and a
settings file already holding it must not send this looking for a command
nobody has (`:12479`).

**And `imagePainterCmd` needed no migration at all**, which is the one line of
§3.1's reading that this corrects. It is read and written under the Python
app's own name, not renamed; both applications are
`QSettings("justapagecreator", "PAGEdesigner")` and so share one file, so
reading the same name **is** the carry-across. Unlike the five keys
`Migrate::fromPython()` has to copy, there is nothing to copy. Jan has not set
it, so nothing of his was at risk either way — this was always an affordance
item and never a data one.

---

## 7. The dimensions that were already clean

| | |
| --- | --- |
| **Fonts** | measured, clean: 65 faces in `assets/fonts/`, name set identical to `apps/pagecreator/fonts/` (`comm -23` empty), and Jan's own recovered Windows faces proven to render in the running window (JAN-245, 4 December). |
| **Templates and assets** | the 698 X8 templates are offered (`PagePlusPack.cpp`, 713 `.ppp` on disk). The pictures inside them were JAN-248, now merged. `.ppp` theme assets and `.smf` metafiles are JAN-251. |
| **`.wpp` / WebPlus** | **dropped**, with its reason, in `docs/CARRY-OVER.md` §3.1 (JAN-249). Staff Manager's call, confirmed: WEBcreator owns it. §6.1 corroborates it from a third side: the Python app's own print build cannot open its web dialogs either. |

---

## 8. What this means for the name

PagePlus parity is 153/153, but that is not what earns the plain menu entry —
this document is.

Settled since instalment one: **the destination is replacement**, not two
entries. Jan answered the `pagedesigner_menu` question on JAN-252 twice — in
his own words on 4 December (*"Wait until it has the flat look, then install it
replacing the former (after you have taken everything added to it that is still
missing on the new one"*) and by picking `replace` on 5 December. Retired means
hidden and reversible, exactly as the GRAPHICartist entry is: `pagecreator`
still runs from a terminal, `install.sh --restore` puts the menu entry back,
and nothing is deleted.

**Every dimension §3 owed now has its measurement.** The clickable surface,
preferences, file formats, help, dialogs, fonts, templates and `.wpp` each say
present, ported, dropped-with-a-reason or gap. That was the condition, and the
measuring part of it is met.

What stands between this audit and the parenthesis — and, since **the swap has
happened**, where each line stood when it happened. Measured against
`main` at `a5cb8c7` and against the first installed build, `7b27f67`, on
5 December. That column is a record of the 11:46 install and not of the
binary Jan is running: it was replaced at 15:01, and §8.2 re-measures every
line against what is actually on his disk.

| | | in the build installed at 11:46 |
| --- | --- | --- |
| **G1** Update Contents and Index unreachable | JAN-257 — **merged** | yes |
| the bitmap-fill and photo-border picture filters | JAN-259 — **merged** | yes |
| the `pagecreator` installer un-hiding the entry on its next run | JAN-254 — **merged**, and replayed against a stamped entry on the day of the swap: both appended lines survive a `pagecreator` reinstall | yes |
| **G2** a page cannot be renamed | **merged since**, JAN-268 — and it reached the installed build by cherry-pick (`4501b8a`) before it reached `main`, which is why §6.2's lesson is in this document twice | yes, proven by `aPageIsRenamedFromThePagesPanel()` |
| **the five renamed preference keys**, and `autoUpdate=false` above all | §3.1 — **built and merged**, JAN-279 (`2a7adda`): `App::Migrate::fromPython()`, once, after a backup. **This was the gate** | yes — and exercised end to end against a copy of Jan's real file |
| **the two JAN-83 leftovers** in Jan's `recentFiles` and `lastDirectory` | §3.2 — **built and merged**, JAN-279, in the same pass | yes, both dropped as unreachable paths |
| **G3** a file link has to be typed | §4.4 — **built and merged**, JAN-280 (`72eee7c`): *Browse…* beside the Hyperlink dialog's Target for the `File` kind, with Python's own fifteen-suffix filter — and the path, not the file's bytes | yes |
| **G4** no centimetres | §4.4 — **built and merged**, JAN-281 (`895dd46`): `Units::Unit::Centimetres`, and every units drop-down and spin box took it from the table unedited | yes |
| **G5** Create an image with AI | §6.4 — **answered `build_pollinations`, built and merged**, JAN-284, merged to `main` as `15e8d79`. (This cell read *"on `origin/jan-284-ai-pictures`, where it lands is Jan's open question"* until 14 December, by which time it had been on `main` for days — see §8.3) | **no** |
| **G6** no screen colour picker | §6.4 — **built and merged**, JAN-282 (`2c2e85b`): *Pick from Screen* in the Colour Selector and on the Colour panel, through the session's desktop portal on Wayland | **no** — it merged after the installed binary was built |
| **G7** no My Templates folder Jan points at | §6.4 — **answered `add_it`, built and merged**, JAN-285 (`9a1af25`), landed on `main` by this merge | **no** — it merged after the installed binary was built |
| **G8** Edit in PAINTcanvas — no picture handed to another editor and taken back | §6.4 — **built**, JAN-356/JAN-371 (`fe3478f`), and rebased onto `main` as JAN-565 after sitting 123 commits behind. **This line is the one this table went to press without**: §3.1 found it, §3's instruction 3 named it, and §8 did not carry it, which is why the closing sentence below used to count one affordance short. Unlike G5 and G7 it was **built before it was put to Jan**, which is the whole of why it did not land with its siblings — see §6.4 G8. **Merged to `main` as `b95e749` on 14 December** (PR #65), on Jan's instruction that both rebuilds carry everything the original Serif applications have; §8.3 measures it in the installed binary | **no** |

So the installed build carries the gate and four of the eight G-lines, and
four affordances — G5, G6, G7, G8 — exist in commits it was built before. That is
precisely the shape Jan chose: `migration_only`, *"install once the preference
migration is in, the affordances land afterwards as updates against the
installed build"*. G6 is the first of those updates owed, and it is owed as a
reinstall rather than as work.

The three open items as this document first listed them, and they are not
equal:

- **The two preference items were the install itself** — `autoUpdate=false`
  and `units=px` are the only things on this list that change what Jan sees on
  his first run, and nothing but the install could carry them. JAN-279 does,
  once and after a backup (§3.1, §3.2).
- **G2 is finished work that is not in the build** — a cherry-pick, JAN-268,
  and the cheapest item on the list.
- **G3, G4 and G6 were each a small piece of work, and all three are built.**
  G3 (JAN-280) was the file picker this audit costed it at, and the thing worth
  keeping from it is what was deliberately left out: Python's **Add a File…**
  embeds the chosen file in the publication, this build's **Browse…** only
  fills in its path. G4 (JAN-281) was the enum value this audit costed it at,
  and the measurement worth keeping is what it did *not* need — every units
  drop-down and every unit-bearing spin box reads the same table, so a sixth
  unit arrived in all of them with no edit. G6 (JAN-282) was **not** the
  `grabWindow` this audit costed it at: Jan's session is Wayland, where a
  client cannot read another client's pixels, so the colour comes through the
  session's desktop portal — measured against his own, in §6.4.
- **G5 and G7 were decisions before they were work**, because both are features
  this build chose not to have. Whether *chose* was the right word there was
  Jan's to say and not mine, so both were put to him rather than guessed at —
  and he said build the one and add the other. Each is written up where it was
  measured: G5 in §6.4, including that the free provider marks its own output;
  G7 in §6.4, including the sentence this document had overstated.
- **G8 was never listed at all, and that is its own lesson.** It was measured
  on this dimension's own terms — found in §3.1, named in §3's instruction 3 —
  and then not carried into the table that counts. A gap found while measuring
  one dimension and owed by another is exactly the one that falls through, so
  the answer is not "look harder" but **count where it is owed, not where it
  was found**: G8 is written up in §6.4 beside G5, whose shape it shares, and
  it has a row here. It is also the one line of this list that turned out to
  be *cheaper* than the audit costed it at rather than different in kind —
  three quarters of it was already built, which is in §6.4.

Not one of them loses Jan any **data** at the swap, and that is the thing
worth being clear about: "nothing may be lost silently" came down to five
renamed preference keys, one unmerged commit and six affordances — and the
keys are the only one of the three that no screenshot would have revealed.
Six, not five: the count in this sentence was wrong until G8 was written down,
and it was wrong in the direction that matters, because the affordance it
missed was one nobody was tracking.

### 8.1 The swap, as it was actually done — 5 December, 11:46

Jan loosened his own condition before the tail of that list was closed, and did
it deliberately: asked whether to hold the install until every item was shut or
to install once the migration was in and fix the rest against the installed
build, he picked **`migration_only`** (JAN-252, 5 December), releasing G3, G4
and G6 by name. The audit's measuring half was already complete — every
dimension §3 owed says present, ported, dropped-with-a-reason or gap — so what
he relaxed was the porting tail, not the measurement. The gate was one commit:
`2a7adda`, the preference migration.

`install.sh --replace`, from `7b27f67` (`origin/jan-260-install`: the migration,
`ae5d65a` cherry-picked, this document). Measured afterwards rather than
assumed, and re-measured on the same day:

| | |
| --- | --- |
| `~/.local/bin/pagedesigner` | 2.612-03, 21,344,744 bytes, installed 11:46 |
| `…/applications/pagedesigner.desktop` | `Name=just a... PAGEdesigner` — the plain name; `desktop-file-validate` clean |
| `…/applications/pagecreator.desktop` | `NoDisplay=true` and `X-PAGEdesigner-Hidden-By=pagedesigner` appended, **and nothing else changed** — its `Name` and `Exec` are the lines it always had |
| entries whose `Name` mentions PAGEdesigner | two, of which **exactly one is visible**: the new one |
| `tst_app` / `tst_window` | 26 / 0 and 149 / 0 on the installed tree |

**Hidden, not deleted, and the reversal is a measurement too.** `install.sh`
touches exactly one `pagecreator` path, the `.desktop`; it never goes near
`~/.local/bin/pagecreator` or the 18,142-line
`~/.local/share/pagecreator/pagecreator.py`. `--restore`
strips exactly the two appended lines (`install.sh:120`), and `pagecreator`
still runs from a terminal meanwhile. The two applications share one
`PAGEdesigner.conf`, which is why the migration **copies** rather than renames:
`autoUpdate=false` and `checkForUpdatesOnLaunch=false` both end up in the file,
so the retired app's preferences are still there to be read and *"it still runs
from a terminal"* is not hollow.

Two things the swap did not take with it, each raised as its own card rather
than fixed quietly: a `.ppp` still double-clicks into the retired app, because
`mimeapps.list` is not part of what `--replace` writes and a `xdg-mime` write
would land somewhere `--restore` does not read; and `install.sh --check`
reports one false problem after a `--replace`, because it builds its reference
by re-invoking itself with no arguments and so compares the plain name against
the suffixed one (fixed by JAN-314; the suffix itself is gone since JAN-1114).

### 8.2 Jan's verdict, and the build he is actually running

The half no measurement could supply has arrived, and it is a **no**. Asked on
JAN-252 whether the window looks right, with the installed build photographed
on his real dark scheme, he answered *"Opened it — the look is still wrong,
I'll say what in a comment"* (5 December, 16:47). Offered the three faults
measured in the source rather than having to type them, he answered *"Yes — the
same three things, nothing to add"* (17:49):

- **no outline round a studio panel** — a hairline under the title bar and
  nothing else;
- **no shrink/expand chevron** anywhere in the code;
- **tear-off is the stock Qt kind**, which on his Wayland session becomes a
  tiled window that cannot be dragged — the same fault JAN-269 fixed in
  GRAPHICartist that morning.

All three were fixed in GRAPHICartist on 5 December and **none of it carried
across**; they are the same three complaints he made there, against a different
application. That is **JAN-333**.

**This does not reverse the swap, and it is not a condition that was skipped.**
His own `migration_only` answer put the install ahead of the tail of the gap
list deliberately, and a defect found by opening the installed window is
exactly what that shape produces: the entry stands, `pagecreator` stays hidden
and reversible, and the look is repaired against the installed build the way
G5, G6 and G7 were. What this document has to stop saying is that his
judgement is pending.

**The installed binary is no longer the 11:46 one.** It was replaced at 15:01
by JAN-284's install, built from `15e8d79`, and that moved three of §8's
`no`s. Measured out of the binary on Jan's disk rather than inferred from
commits — `/home/jan/.local/bin/pagedesigner`, 21,435,672 bytes, 2.612-03,
15:01:34:

| | in the build installed at 15:01 |
| --- | --- |
| **G1**–**G4**, the gate, the two JAN-83 leftovers | yes, as at 11:46 |
| **G5** Create an image with AI | **yes** — `Create with AI…` and the free provider's endpoint are both in it |
| **G6** no screen colour picker | **yes** — `Pick from Screen`, which is what the eyedropper is called in the UI; `eyedropper` appears only in source comments, which is why it reads as absent to anyone grepping the user-facing name |
| **G7** no My Templates folder Jan points at | **no** — `Asset::userTemplates()` is in it, and has been since P9, but Python's `templatesFolder` key is not, and a folder Jan points at is the actual gap. JAN-285 lands on `main` by this merge, so like G6 it is owed as a reinstall rather than as work |
| **G8** Edit in PAINTcanvas | **no** — and the discriminator is the *preference*, not the name: `imagePainterCmd` is absent from the binary in both encodings, while `PAINTcanvas` is present exactly once and as plain ASCII, which is the `const char*` sibling table `Collection.cpp:29` builds the Launch Another just a… App menu from. One occurrence is the launcher entry; the round trip would bring the key. JAN-356 is built, rebased onto `main` as JAN-565, and like G5–G7 it is owed as a reinstall once it merges |

Two traps worth writing down, because both nearly produced a false alarm here.
The first: these strings are `QStringLiteral`s, so they are stored UTF-16 and a
plain ASCII `strings` reports five of the seven **absent**. `strings -a -e l`
finds all of them. The second is the other half of the same lesson, and G8's
row is where it bit: a `const char*` table is *not* UTF-16, so
`strings -a -e l` misses `PAINTcanvas` entirely and the plain `strings` finds
it — and a label that lives only in the embedded `ui-spec.json` is inside a
compressed resource and is in neither list. **Read both encodings, and do not
take a missing label for a missing feature.** Grep the artefact for what the
artefact actually contains.

**And the menu entry §8.1 measured had one line wrong in it.** `install.sh`
rewrote the entry's `Name` with an unaddressed `sed`, and the shipped entry has
two `Name=` lines — so `[Desktop Action NewPublication]` was relabelled with
the application's own name, and right-clicking the launcher offered *"just a...
PAGEdesigner"* where it should have offered *"New Publication"*. On the entry
Jan accepted this swap in order to have **one** clean name, that is the fault
arriving one level down. `desktop-file-validate` exits 0 on it, so nothing
flagged it. The substitution is now addressed to the `[Desktop Entry]` group
(JAN-320), the installer test reads `Name` out of the action's group in both
install modes, and the entry already on Jan's disk was repaired in place to
byte-match what the fixed installer emits — a reinstall was not needed for one
line, and reinstalling would have replaced a 15:01 binary with an older build.
`install.sh --check`'s false problem after a `--replace`, recorded in §8.1, is
fixed in the same pass (JAN-314): the reference install is built in the mode
that is installed. The `.ppp` association is still the retired app's, still for
the reason §8.1 gives, and still its own card.

### 8.3 All eight, in the build on his disk — 14 December, 14:07

G8 was the last of the eight with no answer in this build. It merged as
**`b95e749`** (PR #65, JAN-565, landing JAN-356/JAN-371) and the binary was
reinstalled from it the same hour, so for the first time **every G-line is in
the application Jan actually runs**. Jan's instruction on JAN-596 is what
settled it: *"both apps should reflect everything, and more, that exists in the
original serif apps"* — which is the question §3.1 had been calling *"a gap,
needs a decision"* since 5 December, answered.

`install.sh --check` → *matches this checkout and is where your session looks*,
`installed from b95e7495b656`; `.installed-from` and `git rev-parse origin/main`
are the same commit. Measured out of
`/home/jan/.local/bin/pagedesigner`, 138,912,008 bytes, 2.612-03, 14:07:32 —
**read in both encodings**, per the trap above:

| | in the build installed at 14:07 | what was grepped |
| --- | --- | --- |
| **G1** Update Contents and Index | **yes** | `Update Contents and Index` ×3, UTF-16 |
| **G2** a page cannot be renamed | **yes** | `Page name`, and `rename` ×6, UTF-16 |
| **G3** a file link has to be typed | **yes** | `Browse` ×8 UTF-16 / ×4 ASCII |
| **G4** no centimetres | **yes** | `Centimetres`, UTF-16 |
| **G5** Create an image with AI | **yes** | `Create with AI` ×2 UTF-16, key `aiProvider` UTF-16 |
| **G6** no screen colour picker | **yes** | `Pick from Screen` ×2, UTF-16 |
| **G7** no My Templates folder | **yes** — the gap §8.2 recorded is closed | key **`templatesFolder`** UTF-16 ×1, `My Templates` ×3 UTF-16. §8.2 found the key absent; it is present now |
| **G8** Edit in PAINTcanvas | **yes** | `Edit in PAINTcanvas` ×2 UTF-16, action id `edit.edit-in-paintcanvas`, icon `pic-edit-in-paintcanvas.svg`, key **`imagePainterCmd`** UTF-16 ×1 |

**G8's own discriminator, the one §8.2 named, has flipped.** That row said the
preference and not the label was the test — *"`imagePainterCmd` is absent from
the binary in both encodings, while `PAINTcanvas` is present exactly once and as
plain ASCII, which is the sibling table `Collection.cpp:29` builds the Launch
Another just a… App menu from"*. Today `imagePainterCmd` is **present** in
UTF-16 and `PAINTcanvas` appears **four** times in ASCII rather than once. The
round trip brought the key, exactly as that row predicted it would.

One correction this section exists to carry, because it is the same fault
§8.2's own trap note is about and it was made again on 14 December. The two
cells above it in §8 were read as current when both are explicitly *dated
snapshots* — §8 of the 11:46 install, §8.2 of the 15:01 one — and G5's
**work**-status cell had separately gone stale on `main`. A snapshot is
corrected by taking a new one, not by editing the old, which is why this is
§8.3 and why §8 and §8.2 are left as they were written. **Read the date on a
measurement before reading the measurement.**

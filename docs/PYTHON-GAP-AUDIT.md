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
cmake --build build --target surfacedump
QT_QPA_PLATFORM=offscreen ./build/app/surfacedump > /tmp/qt.json
QT_QPA_PLATFORM=offscreen python3 tools/surfacedump/python-surface.py > /tmp/py.json
python3 tools/surfacedump/surface-diff.py /tmp/py.json /tmp/qt.json
```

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
Contents and Index"*, and is covered by `tst_window.cpp:7494`. Nothing in the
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
Data, Charts and Images, plus the Assets, Gallery and How To rail overlays.
Nothing on this dimension to close.

---

## 3. Dimensions still to measure

This document is instalment one: the surface a person clicks. The condition Jan
wrote is wider than that, and these are the dimensions not yet measured. Each
is a line that must say present / ported / dropped / gap before the install in
JAN-252 happens.

| | what is still owed |
| --- | --- |
| **File formats** | started, not finished. One line already found: the bitmap-fill and photo-border pickers hardcode `Pictures (*.png *.jpg *.jpeg *.tif *.tiff *.webp *.bmp)` (`ColourDialogs.cpp:644,1163`) while `Pic::openFilter()` — the one answer to "what can this installation place" — also covers GIF, SVG, PDF, Photoshop, camera RAW and GRAPHICartist `.jai`. Python's own picture pickers take `.gif` and `.svg`. The two sites should ask the format table. **JAN-259.** |
| **Dialogs** | the Python app's dialogs by title against this build's, including the Startup Assistant's sections and the Cutout / PhotoLab studios. |
| **Preferences** | Python's `QSettings` keys against `app/src/app/Options.h`: anything Jan has set that would not survive. |
| **Help and guides** | audited on 4 December and reported clean — item for item in Jan's order, Buy Me a Coffee on the same URL, the hidden "Update Available" item and the ported updater. To be restated here with its measurement. |
| **Fonts** | audited and clean: 65 faces in `assets/fonts/`, name set identical to `apps/pagecreator/fonts/` (`comm -23` empty), and Jan's own recovered Windows faces proven to render in the running window (JAN-245, 4 December). |
| **Templates and assets** | the 698 X8 templates are offered (`PagePlusPack.cpp`, 713 `.ppp` on disk). The pictures inside them are JAN-248. `.ppp` theme assets and `.smf` metafiles are JAN-251. |
| **`.wpp` / WebPlus** | **dropped**, with its reason, in `docs/CARRY-OVER.md` §3.1 (JAN-249). Staff Manager's call, confirmed: WEBcreator owns it. |

---

## 4. What this means for the name

PagePlus parity is 153/153, but that is not what earns the plain menu entry —
this document is. Two gaps (G1 → JAN-257, G2 → JAN-258) and one format-filter line (JAN-259) stand between
the audit and *"everything added to it that is still missing on the new one"*,
and the dimensions in §3 are not yet measured. Until they are, the Python entry
stays visible and this build keeps its own. The install itself is JAN-260, and
it is blocked on those three and on JAN-254 — the `pagecreator` installer would
otherwise un-hide the Python entry on its next run.

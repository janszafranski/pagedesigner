# Third-party code and data

`docs/CLEAN-ROOM.md`'s rule: every vendored dependency is listed here with its
licence, and **MIT / BSD / Apache-2.0 / ISC only in shipped code**.

Two kinds of thing are on this page and they are not the same kind of thing:
**libraries**, which are linked and are not in this repository, and **data**,
which is in it and is redistributed.

---

## 1. Libraries — linked, not vendored

Nothing here is copied into the repository. Each is a system library the build
finds, and every one but Qt is optional: the application says what it cannot do
rather than failing to build.

| Library | Licence | Linking | What it is for |
| --- | --- | --- | --- |
| **Qt 6** (Core, Gui, Widgets, Network, Svg, PrintSupport, Pdf, Test, Sql) | LGPL-3.0 | dynamic | the application. Dynamic linking is the condition of the LGPL and is what GRAPHICartist does too. |
| **zlib** | zlib licence | dynamic | the raw deflate streams a ZIP entry holds — EPUB and the Canva bridge's PowerPoint file (`out/Zip.cpp` explains why Qt's `qCompress` cannot be used) |
| **Hunspell** | LGPL-2.1 / GPL-2.0 / MPL-1.1 tri-licence | dynamic, **optional** | spell check. A build without it says it has no dictionary rather than passing everything. |
| **LittleCMS 2** | MIT | dynamic, **optional** | ICC colour management. A build without it uses the textbook conversions and **says so**. |
| **jxrlib** | BSD-2-Clause | dynamic, **optional** | decoding JPEG XR (`.wdp`), which is what Serif's own PagePlus publications keep their bitmaps in — 232 of them across Jan's archive. A build without it places those pictures as empty frames and names the package. |
| **qpdf** (libqpdf) | Apache-2.0 | dynamic, **optional** | a password on a published PDF (JAN-1088): AES-256, the PDF 2.0 security handler, revision 6. A build without it greys out the Publish PDF dialog's Security tab and names the package. |
| **ONNX Runtime** | MIT | opened at run time, **optional** | runs Magic Eraser's and Magic Expand's model, Upscale's, Magic Grab's and Translate Publication's (JAN-1090, JAN-1091, JAN-1092, JAN-1093, JAN-1095). Only its headers are used to build; the library is opened when Magic Eraser first needs it, so a machine without it starts as before and Magic Eraser names the package. |

**No dictionary is shipped.** `docs/STACK.md` settles that: Hunspell
dictionaries are mostly LGPL/MPL and shipping them means shipping their
licences, so the application reads whatever the distribution provides and names
the directories it looked in when there is nothing there.

**No ICC profile is shipped**, for the same reason.

**No model is shipped.** Magic Eraser's model, LaMa (Suvorov et al.,
`advimman/lama`, Apache-2.0) in Carve's ONNX port (`Carve/LaMa-ONNX`,
Apache-2.0, `lama_fp32.onnx`, 208 MB), is downloaded on the first Erase after
the dialog has said how big it is. The URL is pinned to a commit and the file
to a SHA-256, and LaMa's licence text is written beside it as `LICENSE.txt`,
with a `SOURCE.txt` saying where it came from, in the application's data folder
under `models/lama/`. MI-GAN was the first choice and is not used: its authors'
README (Picsart-AI-Research/MI-GAN, revised 28 December 2026) says the MIT
licence covers their code only and that the weights, in any format, are for
"research or evaluation purposes only".

Upscale's model, Real-ESRGAN `realesr-general-x4v3` (Xintao Wang et al.,
`xinntao/Real-ESRGAN`, BSD-3-Clause, 4.9 MB), is downloaded the same way on its
first use, into `models/realesrgan/`, with Real-ESRGAN's own `LICENSE` beside it
fetched at a pinned commit. The file is the ONNX export at
`vlad-grig/realesr-general-x4v3-onnx` (pinned commit `0e95d93`, SHA-256
`7b10e800…`) of the official v0.2.5.0 `realesr-general-x4v3.pth` (SHA-256
`8dc7edb9…`). That was checked rather than taken on trust (JAN-1092): every one
of the `.pth`'s 101 weight tensors is in the ONNX file byte for byte, and its
output matches an independent reimplementation of the network from the `.pth`
to within 1/255.

Magic Grab's model, MobileSAM (Chaoning Zhang et al., `ChaoningZhang/MobileSAM`,
Apache-2.0, 44.7 MB in two files), is downloaded the same way on its first use,
into `models/mobilesam/`, with MobileSAM's own `LICENSE` beside it fetched at a
pinned commit. The files are the ONNX export at `Acly/MobileSAM` (pinned commit
`0d3b403`): `mobile_sam_image_encoder.onnx` (SHA-256 `580f5fb6…`) and
`sam_mask_decoder_multi.onnx` (SHA-256 `8976b90a…`), made from the official
`weights/mobile_sam.pt` (SHA-256 `6dbb9052…`). That was checked rather than
taken on trust (JAN-1093): every weight of the checkpoint is in them — byte for
byte, or transposed where ONNX keeps a matrix the other way round, or (for the
27 convolutions with a batch norm after them) folded into the convolution to
within 1.5 × 10⁻⁵ — except the ImageNet classifier head that SAM never uses.

Translate Publication's models are **Opus-MT** (Jörg Tiedemann and Santhosh
Thottingal, University of Helsinki, `Helsinki-NLP/opus-mt-<from>-<to>`), one per
direction of a language pair, about 107 MB each. Every one declares Apache-2.0
on its model card; `en-de`, `ru-en` and `zh-en` declare CC-BY-4.0 as well and
carry LICENSE files of their own. They are downloaded on first use of a pair,
after saying its size and licence, into `models/opus-mt/<from>-<to>/`, with that
pair's LICENSE (its own file at the original's pinned commit, or the Apache-2.0
text) and a SOURCE.txt naming the original and its commit beside them. The
files are the int8 ONNX exports at `Xenova/opus-mt-<from>-<to>`, pinned by
commit with a SHA-256 for each (`app/src/text/Translate.cpp`). Argos
Translate, the card's first choice, uses the same kind of Marian model in
CTranslate2's format; CTranslate2 is not packaged for this machine's
distribution, so these run on ONNX Runtime instead and SentencePiece's
tokenising is written in the application. Nothing else is added.

**No ink book is shipped.** A spot colour is defined by the user or read out of
a file; Pantone's and the other libraries' values are not ours to
redistribute (`docs/FORMATS.md` §2.6).

---

## 2. Data — in this repository, and redistributed

### 2.1 The bundled typefaces — `assets/fonts/`

**64 files**, compiled into the binary and installed into the session font
directory. Every one is freely redistributable under an open licence, and each
font file carries its own licence in its `name` table:

- **SIL Open Font License 1.1** — the great majority: Abril Fatface, Alegreya
  Sans SC, Alex Brush, Alfa Slab One, Amatic SC, Anton, Archivo Black, Arvo,
  Bangers, Bebas Neue, Berkshire Swash, Bitter, Bowlby One SC, Bungee, Carrois
  Gothic SC, Caveat, Chewy, Cinzel, Cinzel Decorative, Comfortaa, Cormorant,
  Courgette, Dancing Script, DM Serif Display, Finger Paint, Fjalla One,
  Flamenco, Fredericka the Great, Fredoka, Glegoo, Great Vibes, Henny Penny,
  Julius Sans One, Kaushan Script, Lato, Lobster, Lobster Two, Monoton,
  Montserrat, Nixie One, Nunito, Oswald, Pacifico, Passion One, Patrick Hand
  SC, Playfair Display, Poppins, Racing Sans One, Raleway, Righteous,
  Sacramento, Staatliches, Sue Ellen Francisco, Teko, Work Sans, Yeseva One,
  Zilla Slab.
- **Apache License 2.0** — Just Another Hand, Permanent Marker, Roboto Slab,
  Rock Salt, Special Elite.

Source: the open-licence faces Serif's own packages bundled, plus a curated set
from the Google Fonts project. `assets/fonts/README.txt` travels with them and
is installed beside them. **No commercial or non-redistributable face is
included**, and none of Jan's own licensed typefaces are in this repository —
those live on his disk and the collection's installer puts them in place
(`tools/install-common.sh`'s `jaca_install_licensed_fonts`).

Why they are compiled in rather than only installed: a publication carries a
family *name*, so a poster set in Bebas Neue reflows on a machine that has not
got it and nothing says why (`app/src/app/Fonts.h`).

### 2.2 Serif's install-tree pictures — `assets/theme-assets/`

**14 files, 253 KiB, Serif's own artwork, committed.** They are the **one named
exception** to §2.3's first bullet and to `docs/CLEAN-ROOM.md`'s "no Serif
content ships", decided by Jan on 5 December 2026 (JAN-251). It is a real
exception and it is written down here rather than left implicit in the tree.

**What they are.** The theme backgrounds, social-media icons and placeholders a
`.ppp` can only *name*: Serif linked them out of its own install directory and
kept nothing but an absolute Windows path (`Embedded="0"`), so the pixels were
never in the publication. They came off Jan's own WebPlus X8 install media
(JAN-107, 7 November 2026; nothing was executed to get them). The set is not a
selection by judgement — it is every install-tree path named by any document in
`~/serif-archive/documents`. `assets/theme-assets/README.md` is the full
provenance and layout; `docs/FORMATS.md` §4.3 is how they come across.

**Why the exception.** Every other piece of Serif content this application
touches is content the *user* chose to open. These fourteen are the only files
whose absence makes a file the user chose to open come in **wrong** — silently,
as blank frames — so they are load-bearing for correctness rather than
decoration. They are also tiny (253 KiB against the templates' gigabytes), they
are Jan's own licensed media, and resolving them at run time instead made the
import's result depend on which machine it ran on, which is the opposite of
what an importer should do. Committing them also aligns this repository with
the Python collection, which has had a committed copy since the media was
mined.

**How they are handled.** `install.sh` and the CMake install both place the tree
beside the `.ppp` helper, unconditionally and whole — the layout under the root
is one directory per installed product, so it *is* the lookup and a flattened
copy would resolve nothing. `tools/ppp-read.py`'s `theme_asset_roots()` looks
beside the installed helper, then in the source tree, then in the system data
directories; `$SERIF_THEME_ASSETS` overrides the lot.

**What the exception is not.** It is these files and this directory. It is not a
licence to add any other Serif content: §2.3 still holds for every item in it.

### 2.3 What is **not** here

- **No other Serif asset of any kind**: no icon, cursor, texture, border,
  gallery or asset-pack artwork, no sample publication, no help text, no UI
  string copied verbatim. `docs/CLEAN-ROOM.md` forbids it, and everything that
  would otherwise have come from one is generated instead — the 396 icons from a
  geometry table (`docs/ICONS.md`), the textures and borders from closed-form
  functions (`app/src/pic/Texture.h`), the assets, gallery items and design
  templates from the object model (`app/src/asset/Assets.h`). The fourteen
  install-tree pictures in §2.2 are the only exception, and it is a named one.
- **Jan's 698 PagePlus X8 Premium templates**, and their catalogue. They are
  his licensed copies; the application reads them from `~/serif-archive` or
  wherever `PAGEDESIGNER_PAGEPLUS_TEMPLATES` points, and a machine without
  them simply has no PagePlus section (`app/src/asset/PagePlusPack.h`). §2.2
  does not reach them: they are gigabytes, and a machine without them is
  missing a *section of the asset browser*, not drawing a user's own file
  wrong.
- **The `.ppp` reader.** `tools/ppp-read.py` is a thin helper that calls the
  `serif` package out of Jan's own `serif-linux` project — his code, read
  rather than vendored (`docs/FORMATS.md` §4).

---

## 3. Ported code

Code that was read and carried across function by function, rather than only
studied. Each ported function names its source file and function in a comment
beside it, and the pull request that brought it in cites them too.

### 3.1 PhotoCraft — MIT

PhotoCraft, Copyright (c) 2026 ArtCraft Team and the PhotoCraft contributors,
MIT. Upstream: `storytold/photocraft` at commit `0214f0e` (dual MIT OR
Apache-2.0; taken here under MIT).

| Here | From PhotoCraft | Card |
| --- | --- | --- |
| `app/src/pic/FloodFill.cpp` — the transparent-pixels rule in `distance`, `fringeCoverage`, `blendOver` and the fringe pass of `floodFill` | `crates/algo/src/selection.rs`: `region_levels_by_rule` (`MatchRule::Bucket`), `fringe_coverage`, `FRINGE_LEVELS`, `touches_region`; `crates/algo/src/paint.rs`: `bucket_find`, `rim_ring`, `fill_region` | JAN-1058 |
| `app/src/ui/CanvasSelection.cpp` — in `selectionRelease`, a box with Alt and no ants on the picture starts a new selection; the anti-aliased ellipse edge in `fillPixelSelection`, `copyPixels` and `pixelMask` | `crates/ui-egui/src/canvas/tools/selection.rs`: `run_commit`; `crates/algo/src/selection/marquee.rs`: `ellipse_surface` | JAN-1059 |
| `app/src/ui/CanvasSelection.cpp` — what the Polygonal Lasso's closed outline selects in `closePolygon` (a two-corner line selects nothing) | `crates/ui-egui/src/canvas/tools/selection.rs`: `run_commit` (`SelectionShape::Polygon`) | JAN-1060 |
| `app/src/pic/FloodFill.cpp` — `wandMask`, `wandDistance`, `wandReference`, `touchesRegion` and the span walk in `findRegion` | `crates/algo/src/selection.rs`: `wand_region_on`, `region_levels_by_rule` (`MatchRule::WandAnyOpacity`), `wand_max_diff`, `ColorDistance::rgb_levels` (`HalvedPairsVisible`), `fringe_coverage`, `fringe_alpha`, `touches_region`; `crates/engine-core/src/cmd/selection_cmds.rs`: `magic_wand`, `wand_distance`, `wand_average`; `crates/engine-core/src/cmd/sample_cmds.rs`: `sample_rect`, `SAMPLE_SIZES` | JAN-1061 |
| `app/src/ui/CanvasWand.cpp` — `wandPress` | `crates/ui-egui/src/canvas/tools/selection.rs`: `wand_click` | JAN-1061 |
| `app/src/ui/CanvasSelection.cpp` — moving the ants and the pixels inside them: `transformSelectedPixels` (the cut, the Ctrl+Alt copy, putting the pixels down, the ants following), the release in `selectionRelease`; Arrange ▸ Flip and Rotate on the ants' pixels in `flipPixelSelection` and `rotatePixelSelection` | `crates/ui-egui/src/canvas/tools/selection.rs`: `begin_drag`, `finish_drag` (`select.float`, `select.transformSelection` with `Move Selection`); `crates/engine-core/src/cmd/select_extra_cmds.rs`: `transform_selection`; `crates/engine-core/src/cmd/transform_cmds.rs`: `edit.transform` | JAN-1062 |
| `app/src/pic/Brush.cpp` — `tipShape`, `softExp`, `Profile` (the round tip's falloff), `gridCell`, `pixelGridCentre`, `unitSquareOverlap`, `BrushStroke::lineTo` (spacing), `BrushStroke::dab` (the aliased and anti-aliased rows, small-tip area samples, coverage build-up), `BrushStroke::applyTo`, `brushSizeStep`, `brushHardnessStep` | `crates/paint/src/lib.rs`: `tip_shape`, `TIP_SHAPE`, `TIP_EDGE_PX`, `TipProfile::new`, `TipProfile::falloff`, `soft_exp`; `crates/paint/src/render.rs`: `RoundTip::row`, `rasterize_round`, `dab_axes`, `grid_center`, `SMALL_TIP_RADIUS`, `SUBPIXEL`, `one_pixel_tip`, `StrokeCoverage::accumulate`, `StrokeRenderer::composite`; `crates/paint/src/dynamics.rs`: `PathWalker::push_indexed`, `nominal_step_len`, `grid_cell`; `crates/paint/src/brush.rs`: `BrushSettings::default`; `crates/engine-paint/src/cmd/brush_cmds.rs`: `pencil_brush`, `stroke_with`; `crates/engine-paint/src/cmd/brush_key_cmds.rs`: `size_step`, `hardness_step` | JAN-1064 |
| `app/src/ui/CanvasBrush.cpp` — `brushPress`, `brushMove` (the Shift lock), `brushRelease`, `brushKey`, `paintBrush` (the ring), `axisDir`, `project`, `ringRadius` | `crates/ui-egui/src/canvas/paint_tool.rs`: `begin`; `crates/ui-egui/src/tools/stroke_constraint.rs`: `constrain`, `axis_dir`, `project`, `snap_mode`, `LOCK_DISTANCE`, `AXIS_TIE_TOLERANCE`; `crates/ui-egui/src/tools/brush_cursor.rs`: `build`; `crates/paint/src/render.rs`: `grid_square` | JAN-1064 |
| `app/src/pic/SelectionMask.cpp` — the selection as a coverage mask: `combineMasks`, `expandMask`, `contractMask`, `featherMask`, `borderMask`, `smoothMask`, `growMask`, with `morph`, `cross`, `squareExtreme`, `runExtreme` and `distanceTo` under them | `crates/engine-core/src/cmd/table/core/select_menu.rs`: `select.rect` (the combine rules, `antiAlias`, `feather`); `crates/algo/src/selection.rs`: `combine`, `coverage8`, `expand_octagon`, `contract_octagon`, `border`, `smooth`, `feather`, `ColorMatcher`; `crates/algo/src/selection/morphology.rs`: `modify`, `contract_octagon`; `crates/algo/src/matting/morphology.rs`: `morph`, `dense`, `cross`; `crates/algo/src/matting.rs`: `running_extreme`, `max_square`; `crates/algo/src/selection/distance.rs`: `edt`; `crates/algo/src/selection_blur.rs`: `smooth`, `box_median`, `feather`, `feather_sigma`, `gaussian_feather` | JAN-1063 |
| `app/src/ui/CanvasSelection.cpp` — Fill, Delete, Cut and Copy by coverage, the tools' Anti-alias and Feather in `selectPixels` and `commitSelectionArea`, `modifyPixelSelection`, `growPixelSelection`, `reselectPixels`, and Cut deselecting in `copyPixels`; `app/src/ui/CanvasWand.cpp` — the wand's fringe kept as coverage | `crates/engine-core/src/cmd/selection_cmds.rs`: `modify`, `grow_similar`; `crates/engine-core/src/cmd/extra_cmds.rs`: `select.reselect`, `reselect_target`; `crates/engine-core/src/cmd/edit_cmds.rs`: `edit.cut` | JAN-1063 |
| `app/src/pic/Brush.cpp` — the Eraser: `blockEdge`, `blockSquare`, the Block's spacing and end dab in `BrushStroke::BrushStroke` and `BrushStroke::lineTo`, the Block dab in `BrushStroke::dab`, the erase branch of `BrushStroke::applyTo` | `crates/paint/src/render.rs`: `StrokeRenderer::composite` (the `b.erase` branch), `block_square`, `MIN_BLOCK_EDGE`; `crates/engine-paint/src/cmd/brush_cmds.rs`: `block_brush`, `block_size`, `BLOCK_SCREEN_PX`, `pencil_brush` (the Eraser's Pencil keeps its opacity) | JAN-1065 |
| `app/src/ui/CanvasBrush.cpp` — `setEraserMode`, the Block's ring in `paintBrush`, Block mode ignoring [ and ] in `brushKey` | `crates/ui-egui/src/tools/eraser_ui.rs`: `pencil_mode`, `block_mode`, `block_mode_ignores_key`, `block_size`; `crates/ui-egui/src/state/tool_options.rs`: `eraser_mode`, `default_eraser_mode` | JAN-1065 |
| `app/src/ui/CanvasPictures.cpp` — `cropToPixelSelection`, and choosing a crop tool with ants on show in `CanvasView::setTool`: the frame starts at the selection's bounds (any pixel it touches) and the ants go | `crates/engine-core/src/cmd/image_cmds.rs`: `crop_with` (`selection.content_bounds()`, `doc.selection = None`); `crates/ui-egui/src/tools/crop_ui.rs`: `apply`, `apply_commit`; craft-libs `crates/draw/src/ui/crop/tool.rs`: `CropTool` (with a selection the default frame is its bounds) | JAN-1066 |
| `app/src/ui/PictureDialogs.cpp` — in `photoFilters`, a filter added with ants on the picture takes them as its mask, so the preview and the page change only inside them; `app/src/pic/Mask.cpp` — the mask's `coverage`, in `Mask::rasterise` and `Mask::setCoverage` | `crates/ui-egui/src/dialogs/adjust_preview.rs`: `base_document`, `preview_document`, `region` (the selection as the preview layer's mask); `crates/engine-core/src/cmd/adjust_params.rs`: `destructive_adjust` (the selection passed to `pixels::adjust_surface_with_profile`) | JAN-1068 |
| `app/src/doc/Arrange.cpp` — `Publication::convertTextObject`, frame → artistic text: each wrap inside a paragraph becomes a return in place of the space it broke at, and the text the frame could not show is dropped | `crates/engine-core/src/cmd/type_extra_cmds.rs`: `to_point` (the soft wraps to hard returns, #18340; the hidden lines dropped, #18341) | JAN-1070 |
| `app/src/pic/PhotoFilter.cpp` — the Hue/Saturation filter: `rgbToHsl`, `hueRgb`, `hslToRgb`, `hueSaturation` and its table entry (Hue −180..180°, Saturation and Lightness −100..100%, Colourise with its own hue 0..360°); `app/src/ui/PictureDialogs.cpp` — ticking Colourise starts Saturation at 25% | `crates/compose/src/adjust/color.rs`: `hue_saturation_in` (the `lighten`, hue rotate and `scale` lambdas, the Colorize branch), `rgb_to_hsl`, `hsl_to_rgb`, `hue_rgb`; `crates/engine-core/src/cmd/table/image/adjustments.rs`: `hueSaturation` (its parameters, `masterValues` and `colorizeValues`) | JAN-1069 |
| `app/src/pic/Sample.cpp` — `kSampleSizes`, `sampleRect`, `sampleColour` (the Point Sample and the alpha-weighted average) | `crates/engine-core/src/cmd/sample_cmds.rs`: `SAMPLE_SIZES`, `sample_rect`, `sample_color`, `sample_color_at`, `average` | JAN-1067 |
| `app/src/ui/CanvasEyedropper.cpp` — `sampleColourAt` (a picture's own pixels at the document point), `eyedropperPress` (Alt with the Fill tool and the Brush), `eyedropperSample` (Alt sets the other colour); the Alt cursor in `toolCursorName` (`app/src/ui/CanvasView.cpp`) | `crates/ui-egui/src/canvas/sampling.rs`: `eyedropper_pick`, `pick`, `sample_color`; `crates/ui-egui/src/canvas/eyedropper_tool.rs`: `press`, `drag`, `apply`, `set_color`, `with_press_alt`, `stand_in_tool` | JAN-1067 |

PhotoCraft's gesture code lives in its companion repository, **craft-libs**,
Copyright (c) 2026 ArtCraft Team and the craft-libs contributors, MIT.
Upstream: `storytold/craft-libs` at commit `a7a019e` (dual MIT OR
Apache-2.0; taken here under MIT). Its licence is the MIT text below with that
copyright line.

| Here | From craft-libs | Card |
| --- | --- | --- |
| `app/src/ui/CanvasSelection.cpp` — the Polygonal Lasso: `polygonPress`, `polygonMods`, `polygonCorner`, `polygonNearStart`, `closePolygon`, `cancelPolygon`, `retractPolygonCorner`, `polygonStep`; its keys and double-click in `app/src/ui/CanvasView.cpp`; the close cursor in `app/src/ui/ToolCursors.cpp` | `crates/imaging/src/ui/select/polygon.rs`: `PolygonLassoTool` (`press`, `key`, `cursor`); `crates/behavior/src/geometry/draft.rs`: `OutlineDraft` (`press`, `held`, `shift_step`, `follow`, `close`, `close_at`, `cancel`, `retract`, `near_start`, `close_reach`); `crates/behavior/src/geometry/lock.rs`: `polygon_step` | JAN-1060 |
| `app/src/ui/CanvasSelection.cpp` — which drag a press inside the ants starts, in `antsPress`; the move cursor there in `hoverCursorName` (`app/src/ui/CanvasView.cpp`) | `crates/imaging/src/ui/select/drag.rs`: `drag_kind`, `cursor_over` | JAN-1062 |
| `app/src/ui/CanvasEyedropper.cpp` — the gesture: `eyedropperPress`, `eyedropperMove` and `eyedropperRelease` (a press samples, a drag keeps sampling, a clear pixel keeps the colour picked so far) | `crates/color-ui/src/ui/eyedropper.rs`: `EyedropperTool` (`press`, `drag`, `release`, `sample_at`), `EyedropperOptions::default` (Point Sample), `SampleSize` | JAN-1067 |

```text
MIT License

Copyright (c) 2026 ArtCraft Team and the PhotoCraft contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### 3.2 craft-libs — MIT

PhotoCraft's gesture code is in its own repository. craft-libs, Copyright (c)
2026 ArtCraft Team and the craft-libs contributors, MIT. Upstream:
`storytold/craft-libs` at commit `a7a019e` (dual MIT OR Apache-2.0; taken here
under MIT).

| Here | From craft-libs | Card |
| --- | --- | --- |
| `app/src/ui/CanvasSelection.cpp` — `resolveMode`, `marqueeBox`, `selectionPress`, `followMarquee` | `crates/behavior/src/geometry/selection_op.rs`: `SelectionOperation::resolve`; `crates/behavior/src/geometry/marquee.rs`: `Constraint::marquee_corners`, `MarqueeGesture::follow`, `square_and_centre`, `size_to`; `crates/imaging/src/ui/select/marquee.rs`: `MarqueeTool::press` | JAN-1059 |

```text
MIT License

Copyright (c) 2026 ArtCraft Team and the craft-libs contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 4. The rule, restated

If a change would add a dependency, it goes in the table above with its licence
**in the same commit**. If the licence is not MIT, BSD, Apache-2.0, ISC, zlib
or an OFL for data, it does not go in without a decision on the umbrella task.
Anything of unknown provenance — including anything that looks as though it was
lifted from a commercial product — does not go in at all.

# File formats

What this application reads and writes, and why each decision was taken that
way. The decisions `docs/STACK.md` left open under "Not decided here" are
settled below — colour, the last of them, was settled by `P6` and is §2.6.

| | Extension | Read | Write |
| --- | --- | --- | --- |
| Our publication | `.pagc` | yes, versions 1, 2, 3 and 4 | version 4 |
| Serif PagePlus | `.ppp` | yes, read-only | **never** |
| PDF | `.pdf` | placed on a page | `P8` |

---

## 1. The unit everything is in

**Points — 1/72 inch.** Every coordinate, size, margin, bleed, line width and
font size in the model and in the file is a point.

It is what PostScript, PDF, `QPageLayout` and `QPdfWriter` all count in, so
placing a PDF and printing a page need no conversion and cannot drift. The
measurement unit a person reads and types through — millimetres, centimetres,
points, inches, picas, pixels — is a property of the publication and a **lens**,
never a stored value: changing it moves nothing on the page.
`app/src/doc/Units.h`.

Pixels are 96 to the inch, the CSS reference pixel. That is not an arbitrary
choice: it is the unit the Python PAGEdesigner's files are written in, and
96 dpi makes the conversion exact rather than approximate.

The y axis runs **down** from the top-left corner of the page, as Qt's does and
as PagePlus's does. Objects are in page coordinates; the pasteboard is simply
negative coordinates and coordinates past the page size, and is not a
coordinate system of its own.

## 2. `.pagc`, version 4 — what we write

UTF-8 JSON, indented, one object at the root. Written atomically (`QSaveFile`:
a temporary beside the target, renamed on commit), so an interrupted save
leaves the previous publication intact rather than half a new one.

```json
{
  "app": "just a... PAGEdesigner",
  "format": { "name": "pagc", "version": 4 },
  "history": "5d0c3a8e-2f41-4b7a-9a61-0e7d2c94b1f3",
  "publication": {
    "name": "Olivish Menu",
    "unit": "mm",
    "scale": 1.0,
    "currentPage": 0,
    "page": {
      "width": 595.276, "height": 841.89,
      "facingPages": false,
      "margins": { "left": 42.52, "right": 42.52, "top": 42.52, "bottom": 42.52 },
      "bleed": 8.504,
      "layoutGuides": { "rows": 0, "columns": 3,
                        "rowGutter": 0, "columnGutter": 14.17 },
      "gridSpacing": 14.17,
      "baselineSpacing": 16.8,
      "baselineStart": 42.52,
      "imposition": { "kind": "booklet", "mode": "side-fold-booklet",
                      "stock": "a5" }
    },
    "masters": [ { "id": "7f3a1c20", "name": "Master A",
                   "objects": [], "guides": [ … ] } ],
    "pages":   [ { "id": "0b9d44e1", "title": "Page 1",
                   "master": "7f3a1c20", "objects": [ … ],
                   "layers": [ { "id": "4c11e907", "name": "Layer 1" } ],
                   "guides": [ … ] } ],
    "assets":  { "0123456789ab": "data:image/png;base64,…" },
    "stories": [ { "id": "4b21e0aa", "frames": ["a41f8c02", "9d7c1140"],
                   "autofit": "shrink-on-overflow", "fitScale": 86.4,
                   "paragraphs": [ … ] } ],
    "textStyles": { "styles": [ … ], "base": { … }, "baseParagraph": { … } }
  }
}
```

`app` is first in the file on purpose: the MIME magic in
`packaging/pagedesigner-mime.xml` matches on it, which is what tells a `.pagc`
apart from any other JSON a file manager meets.

`history` names the file's File ▸ Version History (§9). It is not part of the
publication — a reader that ignores it loses nothing of the document — and a
file from before JAN-1096 has none until it is next saved. Save As gives the
new file a new one, so the two files have histories of their own.

### 2.1 An object

```json
{
  "id": "a41f8c02",
  "type": "text",
  "name": "Headline",
  "x": 42.5, "y": 56.25, "w": 240.0, "h": 180.0,
  "rotation": 0.0,
  "opacity": 1.0,
  "locked": false,
  "hidden": false,
  "fill": { "type": "solid", "colour": { "space": "rgb", "r": 1, "g": 1, "b": 1 } },
  "line": { "fill": { "type": "solid", "colour": { "space": "cmyk", "k": 1 } },
            "width": 0.5 },
  "cornerRadius": 0.0,
  "text": "Olivish\nSmall plates",
  "source": "asset:0123456789ab",
  "sourcePage": 1,
  "style": {
    "family": "Noto Sans", "size": 12.0,
    "bold": false, "italic": false, "underline": false,
    "lineHeight": 1.4, "colour": { "space": "rgb", "r": 0.106, "g": 0.125, "b": 0.149 },
    "align": "left", "inset": 2.0,
    "columns": 1, "columnGap": 12.0
  }
}
```

`type` is one of `rect`, `ellipse`, `line`, `text`, `artistic`, `picture`,
`pdf`, `shape` and `curve`. `layer`, `stuckTo` and `field` are the `P2`
additions; `story`, `balanceColumns`, `wrap`, `path` and `anchor` are `P3`'s;
`shearX`, `shearY`, `flipH`, `flipV`, `curve`, `shape`, `shapeParameters`,
`mesh`, `group` and `clip` are `P4`'s (§2.4); `fill`, `line`, `transparency`,
`border`, `effects` and `objectStyle` are `P6`'s (§2.6 and §2.7). All are
written only when they are set. A key at its default is **left out**, which keeps a file readable and
makes a diff of two saves show only what changed.

`positionLocked` is Arrange ▸ Lock Position (JAN-1085): `true` fixes where the
object sits, its size and its angle, and leaves everything else editable. It is
separate from `locked`, which fixes everything. A file without the key reads as
not position-locked, so every file written before it opens as it was.

`pivot` is a centre of rotation that has been dragged off the middle of the
object (JAN-1103): `{ "x": 12.5, "y": -4 }`, in points from the box centre, in
the object's own frame before its rotation, shear and flip — so it stays on the
same spot of the object when the object is moved, turned or resized. Without
the key the object turns about its box centre. It is kept for an object
selected on its own; a centre moved for several objects at once is not saved.

`altText` and `decorative` are Format ▸ Alt Text… (JAN-1087): `altText` is
what a screen reader says for the object and what a tagged PDF writes as the
figure's `/Alt`; `decorative: true` says it carries no meaning, so a tagged PDF
marks it as an artifact and Preflight does not ask for words. A decorative
object has no `altText`. A file without either key reads as undescribed and not
decorative, so every file written before them opens as it was.

`credit` is where a photo or icon placed from Assets ▸ Online came from
(JAN-1097): `{ "source": "Openverse", "url": …, "title": …, "creator": …,
"creatorUrl": …, "licence": "CC BY 2.0", "licenceUrl": …, "attribution": … }`,
each key only when it has a value. `url` is the work's own page, `licence` is
written as people write it, and `attribution` is the line to print — Openverse's
own, or the icon, its set, its author and its licence for Iconify. Insert ▸
Credits… lists them, and Preflight's `picture.missing-credit` reads `licence`:
a Creative Commons licence with BY in it asks for the line on the page. An
object without the key came from somewhere else and has no credit to give.

`path` is text on a path: `{ "kind": "top-circle" }`, with `fit` and `points`
when they are set. Its `kind` is `straight`, `top-circle`, `bottom-circle`,
`freehand`, `curved` or `arc`. `arc` is §9.9's Curve slider, and only `arc`
carries `curve`, a whole number from −100 to 100 (JAN-1081):
`{ "kind": "arc", "curve": 40 }`. Positive bends the text up and negative bends
it down. The circle is sized to the text, not to the box, so a reader takes
the text's own length as the arc's. A value outside the range is clamped.

`fill` and `line` are absent when there is none. That is a deliberate
difference from version 1, which wrote `""` for "no fill" and used a zero
stroke width to mean "no line" — two ways of saying the same thing, and a
reader has to know both. From version 3 both are objects rather than colour
strings; §2.6 is why, and a string still reads.

`source` is either a filesystem path or `asset:<key>`, naming an entry in
`assets`. Assets are `data:` URIs keyed by the first twelve hex digits of the
SHA-1 of their content, so embedding the same picture twice stores it once.
`sourcePage` is which page of a placed PDF is shown.

### 2.2 A story, and why it is not in the object

```json
{
  "id": "4b21e0aa",
  "frames": ["a41f8c02", "9d7c1140", "f0e1d2c3"],
  "autofit": "shrink-on-overflow",
  "fitScale": 86.4,
  "baseStyle": "Body",
  "paragraphs": [
    { "text": "A heading", "style": "Heading 1" },
    { "text": "Body copy with one bold word in it.",
      "format": { "align": "justify", "hyphenate": true },
      "runs": [ { "n": 22 },
                { "n": 4, "format": { "bold": true } },
                { "n": 9 } ] }
  ]
}
```

**Stories are at the publication level, not inside the object.** A story is a
continuous piece of writing; a text frame is a window onto part of one, and a
chain of linked frames is several windows onto the same story. Put the words
in the frame and "delete the middle frame and the text reflows into the ones
that are left" is unimplementable — so the words are in the story and the
frame holds a `story` id and nothing else about the text.

`frames` is the chain, in flow order, and it lives on the story because it is
a property of the story's flow rather than of any one frame. The ids in it are
object ids; a frame that names a story missing from its chain is appended to
it on open, and a story nothing refers to is dropped, so a hand-edited file
still opens (`Publication::adoptLooseText`).

A paragraph is its text, the paragraph style it names, its own local paragraph
formatting, and the runs that tile its text. **Every property is optional and
absent means "inherit"** — that is what makes a style sheet work, and it is
why a bold flag is either `true`, `false` or not there at all. `runs` is left
out entirely when one unformatted run covers the paragraph, which is the
common case and would otherwise double the size of a plain file.

`fitScale` is a **result**, not a setting: it is what autofit or
shrink-on-overflow settled on. It is written because a reopened publication
has to look identical without re-deriving it.

A text object written before `P3` has its words in `text` and no `story`. It
gets one on open, taking the object's own `style` as the story's starting
formatting rather than discarding it — so the first save after opening such a
file normalises it and every save after that is byte-identical.

### 2.3 The style sheet

```json
"textStyles": {
  "base": { "family": "Noto Serif", "size": 11, "colour": "#1b2026",
            "language": "en_GB", "gposKerning": true },
  "baseParagraph": { "align": "left", "lineSpacingMode": "multiple",
                     "lineSpacing": 1 },
  "styles": [
    { "name": "Normal", "kind": "paragraph", "builtIn": true,
      "character": { "family": "Noto Serif", "size": 11 },
      "paragraph": { "lineSpacing": 1.2 } },
    { "name": "Heading 1", "kind": "paragraph", "basedOn": "Normal",
      "next": "Body", "builtIn": true,
      "character": { "bold": true, "size": 19.5 },
      "paragraph": { "spaceBefore": 14, "keepWithNext": true } }
  ]
}
```

`base` and `baseParagraph` are written as **formats** rather than as resolved
values, so the file says "11pt Noto Serif" and not every field of every
property. A later version that adds a property reads an older file with that
property at its own default.

`basedOn` is the inheritance chain and `next` is the style the paragraph after
this one takes. A `builtIn` style is one the application ships: it can be
edited and renamed but not deleted, and `Normal` is the root of every chain.

### 2.4 The `P4` geometry: curves, Smart Shapes, warps and groups

```json
{
  "id": "7c20ab41", "type": "curve",
  "x": 60, "y": 90, "w": 120, "h": 80,
  "shearX": 0, "shearY": 0, "flipH": false, "flipV": false,
  "curve": {
    "fillRule": "even-odd",
    "subpaths": [
      { "closed": true,
        "nodes": [
          { "p": [0, 0], "o": [20, 0], "t": "smooth" },
          { "p": [120, 80], "i": [-20, 0], "t": "symmetric" }
        ] }
    ]
  }
}
```

**A curve** is a list of subpaths, each a list of nodes. `p` is the node, `i`
and `o` are its two control handles **as offsets from it**, and `t` is
`sharp` (the default, left out), `smooth` or `symmetric`. A handle at the
origin is left out, and a node with neither handle is a corner with straight
segments either side. `fillRule` is `even-odd` or absent for winding — Combine
Curves sets even-odd, which is what makes two overlapping outlines a ring
rather than a disc. There are several subpaths because that operation exists:
a doughnut is one object with two outlines.

Node coordinates are in the **object's own** space, with the box's top left at
the origin, and the box is the curve's bounding box. So moving an object moves
nothing but its `x`/`y`, and resizing one scales its nodes.

**A Smart Shape** is `"type": "shape"` with `shape` naming one of the 24
(`rectangle`, `star-5`, `speech-bubble`, …) and `shapeParameters` an array of
numbers in 0…1, in the shape's own order. Parameters are normalised on purpose:
one slider, one on-canvas handle and one JSON field then serve all 24, and the
meaning of each number belongs to the shape rather than to the format. A file
missing a parameter the shape has reads it at the shape's default, so a
rectangle written before the corner radius existed is not a sharp-cornered
rectangle by accident.

**A mesh warp** is `mesh`: `columns` and `rows` are **cells**, and `points` is
a flat array of `(rows + 1) × (columns + 1)` x, y pairs, row by row, in the
object's own coordinates. `preset` names the gallery entry it came from, or
`custom`. `enabled`, `warpFills` and `smooth` default to true and are written
only when false. A mesh whose point count does not match its grid is dropped
on load: the object is then exactly what it was before it was warped, which is
the right way for that to fail.

**A group** is a row in a page's or master's `groups` list — `id`, `name`,
`parent` for a nested group, `scaleLineWidths` / `scaleText`, and
`keepProportions`, written only when true, for a group that resizes in
proportion unless Shift is held (a banner, JAN-1154) — and an
object names the group it is in with `group`. A group is a *name for a set of
objects*, not a container of them: the objects stay in the page's one flat list
in paint order. That is what makes grouping four things leave the page looking
exactly as it did, and what stops a group from having a z-order of its own that
its members could contradict. A `group` naming a row that is not there, a
`parent` chain that loops, and a group nothing is in are all dropped on load.

**A crop** is `clip`, a curve in the object's own coordinates. It is kept apart
from `wrap.outline` deliberately: one is what you see and the other is where
the text goes (parity E).

### 2.5 The `P5` pictures: placement, crop, filters, cutout and QR codes

```json
{
  "id": "a41c7b02", "type": "picture",
  "x": 60, "y": 90, "w": 240, "h": 160,
  "source": "/home/jan/Pictures/just a.../pier.jpg",
  "picture": {
    "link": "linked", "fit": "scale-to-maximum", "alignment": 132,
    "panX": -12, "panY": 0, "zoom": 1.4, "straighten": -1.5,
    "fileSize": 4812233, "fileModified": 1796131200,
    "pixelWidth": 4032, "pixelHeight": 3024,
    "filters": { "filters": [
      { "kind": "brightness", "values": [0.12] },
      { "kind": "blur", "values": [6],
        "mask": { "strokes": [ { "points": [0.4, 0.6, 0.5, 0.62],
                                 "radius": 0.08, "hardness": 0.7 } ] } }
    ] },
    "cutout": { "mode": "connected-to-edge", "tolerance": 0.12, "feather": 0.004 }
  }
}
```

**A picture's bits** are either linked or embedded, and `source` says which:
a filesystem path, or `asset:<key>` naming an entry in the publication's
`assets` map, which is a `data:` URI. That is the form the Python
PAGEdesigner's files already use, which is why it is the form here
(docs/CARRY-OVER.md §4). `link` repeats it in words because `embed` and
`extract` are operations a person runs and the state is worth being explicit
about.

**`fileSize` and `fileModified`** are what the linked file looked like when it
was last read. Update-on-change compares both: a file restored from a backup
has a new modification time and the same contents, and a file edited in place
can keep its size, so one of the two on its own would miss a case.

**`pixelWidth` and `pixelHeight`** are the picture's own dimensions,
remembered. Without them the effective-resolution readout and the preflight
check would have to decode every picture in the publication to draw a list.

**Where the picture sits in its frame** is `fit`, `alignment`, `panX`/`panY`
and `zoom`, and those four are the *only* place it is recorded. There are no
crop insets: how much is cropped off each edge is worked out from where the
content lands, so §9.18's four Crop boxes, §9.17's Pan and Zoom, §9.16's
Scaling and Alignment and the resolution readout cannot disagree about where
the picture is. `alignment` is a `Qt::Alignment` bitmask; only its horizontal
and vertical components are read. `straighten` turns the picture **inside** the
frame, which is what makes it straightening rather than rotating.

**An empty picture frame** is a picture with no `source`. There is no separate
type for one, because a frame and the picture in it are the same object at two
moments. A frame with a `shape` is one of §9.16's fourteen shaped frames, and
`shape` is a Smart Shape id — one shape table serves the shapes and the frames.

**A filter stack** is a list, bottom first, and the order is user-visible: a
blur under a posterise is not a posterise under a blur. Each filter is a
`kind`, its `values` in the filter's own parameter order, `off` when it is
switched off, and a `mask` when it has been brushed. A filter with no mask
applies to the whole picture.

**A brush mask** is **strokes, not a bitmap**: `points` is a flat array of x, y
pairs in normalised image coordinates, `radius` and `feather` are fractions of
the picture's longer side, and `subtract` marks a stroke that rubs out. A
bitmap mask would be stored at one resolution and wrong at every other — soft
in a thumbnail, blocky at 400% — and would put a megabyte of base64 in the file
for every brushed filter.

**A cutout** is `mode` (`uniform-colour`, `connected-to-edge` or `brushed`),
a `background` colour or none for "sample the corners", a `tolerance`, `keep`
and `discard` masks, a `feather` and a `matte`. Like the filters it is
non-destructive: the strokes are the document and the transparent picture is
computed when it is drawn, so a cutout can be reopened a week later and the
brush eased off.

```json
{
  "id": "0e4f91aa", "type": "qr-code",
  "x": 430, "y": 640, "w": 96, "h": 96,
  "qr": {
    "content": { "type": "email",
                 "fields": { "Address": "jan@example.com", "Subject": "Hello" } },
    "ecc": "high", "quietZone": 4, "lockSquare": true
  }
}
```

**A QR code** stores **what it says, not a picture of one**: the content type,
its named fields, the error-correction level, the quiet zone and the two
colours. The modules are generated when it is drawn, so a code in a
publication is as editable as a paragraph and as sharp as the page it prints
on. The seven content types each have their own field names
(`QrContent::fieldsFor()`), and the string that goes into the code is assembled
to other people's conventions — `mailto:` is RFC 6068, a contact card is vCard
3.0 and an event is an iCalendar `VEVENT`.

### 2.6 The `P6` colour pipeline: a colour is not a string

`format.version` went to **3** in this phase, and the reason is here (it is
**4** now — see §2.8). Up to version 2 a colour was `"#rrggbb"`. That is a screen colour, and this is a
print application: it cannot hold "60% cyan, 25% magenta, 0% yellow, 8%
black", and it cannot hold "House Gold at 40%" at all. A publication that
stored its colours that way and converted them on the way out would have
already thrown away the two things the printer needs — the author's own ink
values, and the identity of every spot ink.

So a colour is **an object, in the space it was authored in**:

```json
{ "space": "cmyk", "c": 0.6, "m": 0.25, "y": 0, "k": 0.08 }
{ "space": "rgb",  "r": 0.106, "g": 0.125, "b": 0.149 }
{ "space": "hsl",  "h": 205, "s": 0.7, "l": 0.42 }
{ "space": "grey", "k": 0.4 }
{ "space": "spot", "ink": "House Gold", "tint": 40 }
{ "space": "scheme", "slot": 2 }
{ "space": "registration" }
"none"
```

Channels are fractions, 0…1, whatever the control in front of the user shows:
60% cyan is `0.6`, and six decimal places are written, so the number that comes
back out of the file is the number that was typed. Hue is in degrees. `tint`
is −100…100 per cent, X9's shade/tint slider (`x9` p. 95), and `alpha` is
written only when it is not 1.

The rules that make the pipeline lossless, each of them tested in
`app/tests/tst_colour.cpp`:

- **The space is stored, never inferred.** A CMYK colour is CMYK in the file,
  on the page and on the plate. Nothing converts it on the way.
- **A tint is part of the colour**, not a second colour. It is applied in the
  colour's own space — less ink for CMYK, more black for a shade — so a tinted
  CMYK colour is still CMYK.
- **A spot ink is a reference**, and its definition lives once, in the
  palette. An ink the palette has lost still separates onto its own plate: a
  missing swatch must not lose a plate.
- **A scheme slot is a reference too.** The object holds the *number*, the
  publication holds the scheme, and that indirection is the whole feature
  (`x9` p. 97's paint-by-numbers). A resolved colour would be repainted once
  and never again.
- **RGB is display-time only.** `Ink::display()` is the only function in the
  application that turns a publication's colour into a `QColor`, and nothing
  stores what it returns.
- **Separation is the other end**, not an export format: `Ink::separate()`
  answers with coverage per plate — the four process plates, plus one per spot
  ink.

A **string** is still read, and is the only shape a version 1 or 2 file has:
`"#rrggbb"` reads as `{"space": "rgb", …}` and `""` or `"none"` as no colour.
It is marked RGB because that is what it was; no CMYK is invented for it,
because an invented value would be indistinguishable from an authored one the
next time the file was read.

**The palette** is the publication's own, saved with it:

```json
"palette": {
  "id": "publication", "name": "Publication Palette",
  "swatches": [ { "name": "House Blue", "colour": { … }, "global": true },
                { "colour": { "space": "cmyk", "c": 0.6, "m": 0, "y": 0.3, "k": 0.1 } } ],
  "inks": [ { "name": "House Gold",
              "alternate": { "space": "cmyk", "c": 0.2, "m": 0.3, "y": 0.8, "k": 0.1 },
              "overprint": false } ]
}
```

A swatch may be unnamed — that is a colour collected automatically from use,
which is what X9's Publication Palette does (`x9` p. 95). An ink's
`alternate` is what it falls back to where it cannot have a plate of its own:
on screen, in an RGB export, and in a four-colour job whose printer asked for
the spots to be converted. `overprint` is a property of the ink rather than of
the object, because that is what it is — a varnish overprints and an opaque
metallic does not.

**No third-party ink book is shipped.** A commercial matching system's names
and values are that company's data, and shipping them is exactly what
`docs/CLEAN-ROOM.md` forbids. The application ships seven generic trade inks
named by what they are — Gold, Silver, two fluorescents, Opaque White and two
varnishes — and the user defines the rest.

**The scheme** is five numbered colours, and the publication records which
scheme it is on:

```json
"scheme": { "id": "harbour", "name": "Harbour",
            "colours": [ { … }, { … }, { … }, { … }, { … } ] }
```

The guide describes eleven colours of which five are mainly used; the other
six are PagePlus's hyperlink and visited-link colours, which belong to its web
output and not to a page, so five is what the model carries. The preset
schemes are **generated from a recipe** — a base hue, then a dark neutral, the
base, a light wash, the complement and a muted neighbour — rather than listed,
which keeps the set consistent and means no other product's palette was looked
at to produce it.

**Colour management** is a publication setting, and profiles are referred to by
path rather than embedded: a profile is the printer's, it is often megabytes,
and a publication carrying a copy would go stale the moment the printer sent a
new one. `P8`'s PDF/X export embeds the output profile in the PDF, which is
where it belongs.

```json
"colourManagement": {
  "enabled": true, "primary": "cmyk",
  "rgbProfile": "/usr/share/color/icc/sRGB.icc",
  "cmykProfile": "/home/jan/profiles/press.icc",
  "intent": "relative", "blackPointCompensation": true, "convertImages": true
}
```

### 2.7 The `P6` appearance: fills, lines, transparency, effects and styles

An object's `fill` and `line` are objects from version 3 on, and a string in
every earlier file. The keys did not have to change name, because JSON can
tell a string from an object and the reader takes both:

```json
"fill": { "type": "linear",
          "stops": [ { "at": 0, "colour": { "space": "cmyk", "c": 0.8, "m": 0.2, "y": 0, "k": 0 } },
                     { "at": 1, "colour": { "space": "spot", "ink": "House Gold", "tint": 30 } } ],
          "path": [0.3, 0.4, 0.9, 0.4],
          "rotation": 15 },
"line": { "fill": { "type": "solid", "colour": { … } },
          "width": 3.5, "style": "dash-dot", "cap": "round", "join": "bevel",
          "alignment": "outside", "startEnding": "quill", "endEnding": "diamond-hollow",
          "endingScale": 240, "transparency": { "type": "solid", "opacity": 0.75 } },
"transparency": { "type": "radial", "stops": [ { "at": 0, "opacity": 1 },
                                               { "at": 1, "opacity": 0.2 } ],
                  "blend": "multiply" },
"border": { "name": "border-deco", "width": 9, "left": false, "stretch": true,
            "behindContents": true, "colour": { … } },
"effects": { "effects": [ { "kind": "drop-shadow", "blur": 7, "offsetY": 9 } ],
             "threeD": { "on": true, "bevel": "chisel", "depth": 14 } },
"objectStyle": "House Panel"
```

The decisions worth knowing:

- **A solid fill writes one `colour`**, not a one-entry `stops` list. It is the
  commonest thing in any publication and it should read as what it is.
- **The fill path is in the object's own unit box** — 0…1 across and 0…1 down
  — and not in points. That is what makes a gradient survive a resize, a
  rotation and a flip with no arithmetic of its own, and a handle outside 0…1
  is a gradient that starts off the object. It is absent when the fill is
  using the default path for its type, which is what §9.26's Reset Fill Path
  restores.
- **A line holds a fill**, because X9's gradients apply to an outline as
  readily as to a shape, and a transparency of its own, because the
  Transparency panel's Fill/Line pair says they are separate. The width is in
  the line rather than beside it; a version 1 or 2 file's `lineWidth` is read
  into it, and a line colour with no width at all becomes the half-point rule
  those files meant by it.
- **An effect writes only what differs from its own kind's defaults**, so a
  drop shadow that was left alone is two keys rather than sixteen.
- **An object stores its style's name**, not a copy of the style's attributes.
  Changing the style's definition repaints every object using it, which is the
  whole reason to have one (`x5` p. 214) — and a style says which attributes
  it carries by which keys are present, so a style that is only a shadow
  leaves an object's own fill alone.
- **Transparency and `opacity` multiply.** `opacity` is §9.2's uniform figure
  and `transparency` is §9.27's gradient or bitmap; neither can express the
  other, and the specification has both.
- **Bitmap fills, transparency bitmaps and photo borders name a texture** in
  the library (`metal-brushed`, `halftone`, `border-deco`), or `asset:<key>`
  or a path for one of the user's own pictures. The library's bitmaps are
  **generated**, not stored: each is a closed-form function of position with a
  fixed hash in place of a seed, so the same name is the same bitmap on every
  machine, at every size, on screen and on the press. Nothing is shipped and
  nothing is licensed.

`primary` is the publication's primary colour mode from Publication Setup ▸
Intent (`x9` p. 10) — what a new colour is authored in, not a conversion
applied to anything. `convertImages` is `X5`'s "allow or ignore image colour
conversion to the document's working space" (`x5` p. 680). Management is
**off** by default and the textbook conversions in `Colour.cpp` are used
instead; that is a real mode, not a failure, and `Ink::Cms::isManaged()` says
which one is running so that nothing has to guess.

### 2.2 What is written where

Objects live on a page or on a master. Master objects are drawn under the
page's own.

**Masters.** `master` names the first master a page is on and `masters` the
whole list, because X9 can put a second master under a page without replacing
the first. Both are written: a reader that only knows `master` — and version 2
as first published was one — still reads the right one rather than none. A
master with `"dual": true` carries a second set of objects in `rightObjects`,
used on the right-hand page of a spread. A page's `overrides` lists the ids of
the master objects it has taken an editable copy of; those are not drawn from
the master on that page.

**Layers** are a list inside a page, in paint order from the bottom up, and an
object names its layer in `layer`. An object with no `layer`, or one naming a
layer the file does not have, is put on the bottom layer — which is what every
file written before layers existed gets.

**Guides** are a list on a page and on a master: `axis` is `h` or `v`, `at` is
the position in points, and `sticky` says whether the objects snapped to it
follow when it moves. An object's `stuckTo` names the guides it is snapped to.

**Sections.** A page that starts one carries `section`: `start`, `name`,
`continue`, `startNumber`, `style` (`arabic`, `roman-upper`, `roman-lower`,
`alpha-upper`, `alpha-lower`) and `prefix`. A page-number or page-count field
is an object with `"field": "page-number"` or `"page-count"`; its `text` is
ignored and the string comes from the publication.

**Speaker notes.** A page with notes carries `notes`, a plain string with `\n`
between lines (JAN-1089). It is what View ▸ Present shows the speaker, and it is
never drawn: no renderer reads it, so it is not in a PDF, a print, a picture or
an e-book. A page without notes has no `notes` key, so a file with none is
byte-for-byte what it was before the key existed, and an older reader ignores
the key rather than refusing the file.

**Imposition.** `page.imposition` is the auto-imposition setup: `kind` is one
of `regular`, `booklet`, `small`, `large`, `folded`; `mode` is how the pages
lay onto the sheet (`none`, `side-fold-booklet`, `side-fold-book`,
`top-fold-booklet`, `top-fold-book`, `n-up`, `step-and-repeat`, `tiled`,
`folded`); `stock` names the entry in the stock table the size came from, and
is absent for a custom size. `sheetWidth`/`sheetHeight`, `across`/`down`,
`gapX`/`gapY` and `panels` are written only when they are not the defaults.

`assets` is sorted by key when written, so two saves of the same publication
are the same bytes. So are `designs` and `variables` (§2.8).

### 2.8 The `P9` publication: its own designs and its own variables

Two optional top-level keys, and the reason `format.version` is **4** from
this phase on.

```json
{
  "designs": {
    "house-logo": {
      "name": "House Logo",
      "design": { "w": 280, "h": 68, "objects": [ { "type": "smart-shape", … } ] }
    }
  },
  "variables": { "Client": "Harbour & Co.", "Job Number": "2026-114" }
}
```

**`designs`** is the Assets panel's *Add to This Publication* (`X9` p. 36, and
parity K's Asset Browser). A design kept here travels with the file; one kept
in **My Designs** — `<app data>/assets/my-designs.json`, the same shape
without the publication round it — travels with the machine. That is the whole
difference between the two buttons, and it is why the publication carries the
geometry rather than a reference to a library the next machine may not have.

A design is `{ "w", "h", "objects": [ … ] }` where each object is §2.1's
object with one addition: an optional `"words"` of
`{ "text", "character", "paragraph" }`, which is the text a text object holds
and the formats it is set in. The words are beside the object rather than in
it because a frame's text belongs to a *story* (§2.2) and a story belongs to a
publication — so a design holds the words and `Asset::place()` makes the story
at the moment the design lands on a page.

**`variables`** is Insert ▸ Variable, and the publication half of §14.12's
User Details. The global details live in the preferences, because "my own
address" belongs to the machine; these live in the file, because "the client's
name" belongs to the job.

Both are omitted entirely when empty, so a publication that uses neither is
byte-identical to the version 3 file it would have been — which is what makes
the version bump about readers rather than about writers. A build that reads
only version 3 would open such a file, drop both keys and lose them on the
next save; refusing the file is the honest outcome, and the version number is
the only thing that produces it (§2.3).

### 2.3 The version number is the only thing a reader may branch on

`format.version` is a plain integer. The application version in `VERSION` is a
**date stamp** in the collection's `decade.year month - increment` scheme
(`2.612-01` is the first December 2026 build; the scheme is written down in
`~/src/graphicartist/docs/VERSIONING.md` and shared) and says nothing at all
about compatibility. A file whose `format.version` is **higher** than
this build reads is **refused**, not half-read: half-reading loses the half it
did not understand on the next save.

## 3. `.pagc`, version 1 — the Python PAGEdesigner's files

`.pagc` does not change name and is not migrated away. Every publication Jan
has saved is named with it, and an extension is a compatibility promise
(`docs/CARRY-OVER.md` §4). So the reader takes two shapes of file.

Version 1 has no `format` key. It is `{"app", "version", "site"}` — or the
`site` object on its own, which the Python app also accepts
(`load_path` reads `data.get('site', data)`). It is recognised by that.

### 3.1 What the conversion does

| Version 1 | Becomes | Note |
| --- | --- | --- |
| geometry in 96-dpi pixels | points, × 0.75 | exact; A4 is 794 × 1123 px there |
| `size` in pixels | point size, × 0.75 | a 16px font is a 12pt font — the same size on paper |
| `html` on a text object | `text` | through `QTextDocument`, so entities, `<br>` and nested markup come out as the characters they stand for |
| `type: "shape"` + `shape: "ellipse"` | `ellipse` | one version 1 kind covered both |
| `fill: ""` | no `fill` key | |
| `strokeW: 0` | no `line` key | |
| `src: "0123456789ab"` | `source: "asset:0123456789ab"` | twelve hex digits is an asset key; anything else is a path |
| `rot`, `pad`, `lh`, `cols`, `colgap` | `rotation`, `style.inset`, `style.lineHeight`, `style.columns`, `style.columnGap` | |
| no margins or bleed | the defaults a new publication gets | margins are guides, so nothing on the page moves |
| `nav`, `button`, `form`, `search`, `share`, `html`, `youtube`, `map`, `newsfeed`, `gallery`, `table`, `chart`, `qr` | **dropped, and reported** | |

That last row is the one to be honest about. Those are the web objects the
Python app inherited from WEBcreator and they have no place in a press sheet
(`docs/CARRY-OVER.md` §3). They are **not** silently discarded: the reader
returns the list of kinds it could not place and the window says so in the hint
bar. `table`, `chart` and `qr` are real publishing objects and will be modelled
in `P7` and `P5`; until then they are in the same list, for the same reason.

### 3.2 Opening one does not overwrite it

A converted file is loaded with **no path** and marked modified, so the first
Ctrl+S asks where to put it. A version 1 file is never quietly rewritten as
version 3 under its own name. A **version 2** file is a file of ours and does
open in place: it is the same document model with every colour as an `#rrggbb`,
so saving it writes version 3 over it and loses nothing.

## 4. `.ppp` — Serif PagePlus, read-only

The rules are `docs/CLEAN-ROOM.md`'s and all three are enforced in code: the
original is opened read-only, nothing is written beside it, and the result is a
**new unsaved publication**.

### 4.1 Why it is a helper process

The decision `docs/STACK.md` left open. **It is a helper process, not a port.**

`serif.pageplus` in `~/Documents/Development/serif-linux` already parses
SerifXML, was built from the file format rather than from a binary, is tested
against Jan's own archive, and is what the other three recreations in that
project read Serif documents with. Porting it to C++ would give this project a
second parser to keep correct for no gain. Calling it gives it one.

`tools/ppp-read.py` is that call. It takes a `.ppp` and prints a version 2
`publication` object on stdout; `app/src/doc/PppImport.cpp` runs it and loads
the result. The helper is installed to
`${CMAKE_INSTALL_DATADIR}/pagedesigner/ppp-read.py` and is looked for beside
the binary first, then there, then — so a build run out of the tree works with
no install step — in the source tree it was built from.

It finds the reader at `$PAGEDESIGNER_SERIF_LINUX`, then
`~/Documents/Development/serif-linux`, then
`/usr/share/pagedesigner/serif-linux`. When it finds none, the Open dialog
leaves `.ppp` out and File ▸ Import ▸ PagePlus Publication says why rather
than failing later.

### 4.2 What comes across, and what does not

Comes across: page size and count, text frames with their story text and the
formatting of their first run, pictures (with their bytes, as embedded assets,
so the import does not depend on the `.ppp` staying where it is), shapes with
their fill and stroke, and master-layer objects onto our master.

Does not, and is reported in the import's `skipped` list:

- **Mixed formatting within a frame.** A PagePlus story carries formatting per
  run; a PAGEdesigner text object carries one style for the whole frame at this
  phase, so a frame of mixed formatting arrives as its first formatting. `P3`.
- **Pictures anchored in text.** PagePlus stores them inside the story rather
  than as page objects. They have no position until the text is laid out, so
  they are named rather than placed somewhere invented. `P3`.
- **Paths.** A `PolyCurveObject` becomes the rectangle of its bounds with its
  fill. `P4` brings the path model, and then it can become a path.
- **Groups** are dissolved, with each child's transform composed through its
  parents so it lands where it was. The grouping itself is `P4`.

`text_scale` **is** applied. PagePlus stores the factor its "shrink text to fit
the frame" settled on rather than the shrunk point sizes, so a reader that
ignores it draws every auto-fitted frame at up to twice the right size.

**The bytes of a picture are not always a picture file,** and the media type on
the asset will not tell you. `tools/ppp-read.py` names each one with Python's
`mimetypes`, which has only the container member's suffix to go on, so two of
the formats inside a `.ppp` arrive mislabelled or under-labelled. Both are
sniffed from their bytes in `pic/ImageStore.cpp` instead:

- **JPEG XR** — `images/*.wdp`. `mimetypes` has never heard of `.wdp`, so it
  arrives as `application/octet-stream`. Decoded by `pic/JxrDecode.h`.
- **A bare DIB** — `images/*.bmp`. The member is a `BITMAPINFOHEADER` and its
  pixels with **no `BM` file header**: a Windows DIB rather than a BMP *file*.
  The label `image/bmp` is right about the format and silent about the missing
  container, and Qt's BMP decoder returns a null image without those two bytes.
  The 14-byte header is put back before decoding and the pixels are untouched.
  Seven pictures in six of Jan's 1,471 publications, `valposter.ppp` among
  them — JAN-483, where one was an empty frame on an otherwise right page.

Neither is reported in `skipped`, because both decode. What *is* reported there
is any embedded picture that will not decode at all — checked after the import,
in `Doc::PppImport::read()`, because nothing earlier can know it: the helper's
job ends when the bytes are out of the container, so a picture it carried over
faithfully is not in *its* skipped list, and a picture whose asset is present
reports as a healthy embedded picture. Without that check, a format this build
has no decoder for places an empty frame and says nothing anywhere.

### 4.3 The two pictures that are not in the file

A `.ppp` can hold a picture in two ways besides the ordinary one, and the
helper handles both (JAN-251).

**A picture the publication only names.** Serif linked its own theme
backgrounds, social icons and placeholders out of its install tree and kept
nothing but an absolute Windows path: `Embedded="0"`, and the pixels were never
in the file. It is the one case where a filename recovers a picture, because
the file it names is a file Serif shipped. `serif.themeassets` is the join —
`C:\Program Files\Serif\WebPlus\X8\Images\MR10005.smf` becomes
`webplus-x8/Images/MR10005.smf` under a copy of the install trees, by rule and
not by a table — and the helper's `theme_asset_roots()` is the list of places
that copy is looked for: beside the installed helper first, then the source
tree's `assets/theme-assets`, then the system data directories.
`$SERIF_THEME_ASSETS` overrides the lot, and the reader's own search of Jan's
archive is tried before any of it — which on his machine finds
`~/serif-archive/theme-assets`, the same fourteen files byte for byte, so which
copy answers does not change what the import produces.

**The copy ships with the application.** `assets/theme-assets/` — fourteen
files, 253 KiB — is the one named exception to `docs/CLEAN-ROOM.md`'s "no Serif
content ships", because this is the only Serif content whose absence makes a
document the *user* chose to open import wrong rather than merely leaving a
section of the asset browser empty. `install.sh` and the CMake install both
place it beside the helper, unconditionally and nested, since the layout under
the root *is* the lookup. `docs/THIRD-PARTY.md` §2.2 is the reasoning;
`assets/theme-assets/README.md` is the provenance and the layout.

Only `webplus-x8` is in it. The 27 PagePlus templates that name
`PagePlus\X4` and `PagePlus\X4Template` paths still arrive as frames carrying
their filenames, because that media has not been mined (JAN-273); the day it
is, it drops in as `pageplus-x4/` and resolves with no code change. That is
also what a picture does when the reader is too old to have
`serif/themeassets.py`: named, and undrawn.

Resolved pictures are **counted and reported**: `PppImport::Result::themed`,
and a sentence on the hintline. A picture that came out of Serif's install
folder rather than out of the file the user opened should not look like one
that was in it.

**A Serif metafile, `.smf`.** Not a picture format at all: a SerifXML container
holding a flat display list of drawing records, which `serif.metafile` draws as
SVG. It comes across as an SVG data URI, so it stays vector. Two things about
it are easy to get wrong:

- *The ink is a scheme colour.* A theme graphic carries a `SchemeIndex` beside
  a baked RGB, and the colour the user saw is whatever that index means in the
  publication the graphic sits in — so the publication's scheme goes in with
  it, **whole**, gaps included. Dropping the empty entries would shift every
  colour after the first gap onto the wrong one.
- *The size needs no conversion here.* `serif.metafile` writes `width` and
  `height` in the metafile's own points, and §1 of this document is that a
  point is this application's unit, so the numbers are already right. The
  Python PAGEdesigner scales them by 96/72 because it works in pixels
  (`wpp_metafile_svg()`); doing that here would lay every metafile out a third
  too large. Only the `pt` suffix is dropped, because Qt's SVG renderer reads
  `11.242pt` as 11 user units where a browser reads it as 15 and one asset
  cannot mean two sizes. The `viewBox` is left alone — that is the drawing's
  own coordinate space.

A metafile is placed **Stretch to Fit**, alone among imported pictures: its
declared size is the drawing's own and the frame's is the publication's, and
the frame is the authority. The default would crop a band that misses its
frame by a rounding error.

### 4.4 `.ppack` / `.wpack` — Serif asset packs, read-only

A pack is the same SerifXML in the same Zip, so it is the same arrangement:
`tools/ppack-read.py` reads it through `serif.serifxml` and `serif.packtags`
out of the same checkout, and `app/src/asset/Packs.cpp` runs the helper and
turns what it says into `Asset::Design`s for the Asset Browser. The helper
installs beside `ppp-read.py` and is found the same way. JAN-532, under the
scope JAN-506 settled on 12 December 2026; `docs/CARRY-OVER.md` §3.2 has the
measurement.

`.wpack` is WebPlus's extension and `.ppack` is PagePlus's. **A pack whose
`Class.List` names a `Web*`, `Css*`, `Button*`, `Navbar*` or `Hyperlink*`
class is not read at all** — that is the web document model §3 of
`docs/CARRY-OVER.md` declines and JAN-249 gives to WEBcreator. It excludes
PagePlus's 48 `Theme Layouts` packs and WebPlus's 111 web packs, and leaves
**40 packs holding 828 placeable assets**, which come across as 18,632
objects.

Three commands: the pack's catalogue (its name, and each asset's name,
keywords and thumbnail — no geometry read, which is what makes a grid of
cells cheap), one asset as a design, and `--library` over a directory, which
is one process for a whole disc rather than one per pack.

| Serif | becomes | note |
| --- | --- | --- |
| `SMetaFileObject` → `SMetaFileResource` | a Curves object per `SMRPolyCurve` | A metafile is a display list, not a picture format. Its curves become real nodes, so a silhouette arrives editable. A median of 12 curves per asset, a mean of 31, and one of 753. |
| `BitmapObject` → `BitmapResource` | a Picture | The bytes travel as a `data:` URI and `Asset::place()` embeds them in the publication. |
| `PictureObject` + `DecorationObject` → `PSPBitmapResource` | an **empty** Picture wearing an `Ink::Border` | Which is what a picture frame is here: a frame and the picture in it are the same object at two moments. |
| `QuickShape` / `S2DQuickRect` | a Rectangle, with its corner radius | |
| `PolyCurveObject` | a Curves object | |
| `GroupObject` | its children, dissolved | `Asset::place()` groups them again on the page, which is the only moment the grouping can carry object ids. |
| `SchemeColour` index 1…5 | `Ink::Colour::schemeSlot()` | So a dropped asset takes the publication's own colours and a theme change reaches it (`X9` p. 97). |
| `SchemeColour` index 6…11 | the ink it resolves to | PagePlus's scheme has eleven colours and `Ink::Scheme` has five; the other six are its hyperlink and visited-link colours, which belong to its web output. A slot we have no sixth of would draw as nothing, so those are resolved against the pack's own embedded `ColourScheme`. |
| `SMRClipOutline` | `PageObject::clip` on each later sibling | A clip record applies to the records that follow it in its list rather than containing them. 46 of the 828 need it, 31 in `Clipart/Food & Drink.ppack`, where it is what keeps the drink inside the glass. |

Does not come across, and is named in the asset's `skipped` list. Fifteen
records in the whole corpus, and one bundle of settings that was never
artwork:

- **`SMRText` (4) and `SMRBitmap` (4)** — a metafile may hold a text run or an
  embedded bitmap, and eight records in the whole corpus do.
- **`CFillDiscreteMesh` (7)** — a mesh fill, drawn as its first key colour.
- **`SettingsAssetObject` (20)** — the whole of `pp-settings`, which is a
  bundle of document settings WebPlus applied to a *site* and has no geometry
  in it at all. `Separators/Separators.wpack` is nothing but these, so it is a
  pack with no placeable asset in it.

And one thing comes across approximated rather than skipped. **A frame's
corners**: `Ink::Border` holds one tile, drawn as the top edge and rotated for
the other three (`Paint::paintBorder`), and a PagePlus frame is a nine-slice —
a 3 × 3 grid, on all 89 of them — with its own corner artwork. `Asset::Packs`
cuts the top edge's middle cell out and gives the border that, so the frame
reads as itself along every edge and its corners are that pattern turned
rather than Serif's own corner drawing. A nine-slice border is a change to
`Ink::Border`, which is parity H's model and not the reader's to make.

Nothing from a pack is in this repository and nothing is built into the
binary. The packs are Jan's licensed copies, they stay on his disk, and a
machine without them has no pack items in the browser — not a grid of cells it
cannot draw. `$PAGEDESIGNER_SERIF_PACKS`, when set, is the **whole** search
path and may name more than one directory.

The Assets panel's **Browse** adds a pack somewhere else — a `.ppack` or
`.wpack` chosen on disk, or several, which is how a folder is added. Each is
kept in the application's settings (`assets/addedPacks`) and read as one more
root, a single pack being a library of one to `ppack-read.py --library`; the
same rules apply to it, read-only and nothing written beside it. When
`$PAGEDESIGNER_SERIF_PACKS` is set these are left out too, because "the whole
search path" is what keeps `guidegen` from counting what the machine it runs
on happens to have (JAN-797).

**Measured against Serif's own thumbnails.** Each pack ships a 100 × 100
bitmap per asset — the picture the application that wrote it drew — so the
conversion was checked against them rather than by eye alone: over a sample of
51 clip-art and silhouette assets, rendered and compared shape for shape, a
median intersection-over-union of **0.96**, with the residual dominated by how
Serif framed its own thumbnails and by sub-pixel registration of fine detail.

**The member names are NUL-terminated**, which is the one thing about these
Zips that catches a reader out. A ZIP name is a counted string, so the
terminator is Serif's own addition: every member of a `.ppack` has its
`nameLength` one byte longer than its name, with a trailing `\0` —
`bin/00000000.bin\0`, length 17. Python's `zipfile` truncates at the first NUL
and so does `Out::Zip` (JAN-245); a reader that does not will find that *no*
member matches by name, which is not an error anywhere and looks exactly like
a pack full of empty members. That is what it cost before it was found: the
Asset Browser's grid fell through from Serif's thumbnail to converting the
object tree, one helper process per cell, and one `MainWindow` on Jan's
machine took **98.9 seconds** to build instead of 3.4.

**What a window costs now**, measured by phase with `tst_window
theStudioIsTheSpecifiedStudio` under Jan's `HOME` (JAN-541). The 3.4 s that
remained after the names were fixed was three costs and not one:

| | before | what it is |
|---|---|---|
| the catalogue | 1,210–2,614 ms | `--library`: 828 XML parts, parsed in Python |
| the thumbnails | ~700 ms | 646 JPEG XR decodes, one per Graphics cell |
| the Zip reads | ~300 ms | the whole archive, once per cell |

So the slurp the ticket named was the smallest of the three. Each of them is
answered where it arises, and any one left alone would keep a window over a
second:

- `Out::Zip::read()` reads **where a member lies** — end record, central
  directory, member — so a member costs three seeks whatever the archive
  weighs. The browser reads one per cell and the packs run to 44 MB.
- The catalogue is **kept between runs** in the user's cache directory,
  against the size and modification time of every pack under the roots. It
  holds names, Serif's own keywords and member paths, and no artwork; the
  rules above are untouched, since the `.ppack` is not written and nothing is
  written beside it.
- The grid draws **the cells that are in view** — about twenty of the 646,
  with a page either side — and `Packs::preview()` keeps what it decodes
  within a bounded cache, so the second fill of a category is free.

```
                    packs on     with the packs disabled
first run ever      1,607 ms     273 ms
every run after       292 ms     270 ms
```

### 4.5 Running the tests that read Serif files

`tst_ppp` and `tst_ppack` are the two suites that need something this
repository does not carry, so they are the two that have to say whether they
got it. **An unreachable corpus fails `initTestCase()`** and so fails the
binary and `ctest` — it does not skip (JAN-838).

What each of them needs, and where it looks:

| | what | looked for at |
|---|---|---|
| **the reader** | a `serif-linux` checkout — `serif/serifxml.py` for the packs, `serif/themeassets.py` and `serif/metafile.py` and `corpus/synthetic/fixture-publication.ppp` for the publications | `$PAGEDESIGNER_SERIF_LINUX`, then the path `cmake` built in, then `~/Documents/Development/serif-linux`, then `/usr/share/pagedesigner/serif-linux` |
| **Jan's archive** | `installers/pageplus-x8-disc`, for the two cases that measure the 600-odd assets JAN-505 counted | `~/serif-archive` only |

**The reader is required; the archive is announced.** The reader is a checkout
rather than private media and sixteen of the eighteen cases that used to skip
needed it, so a run without it is a failure. The archive is on "every machine
but Jan's", and `Packs::packRoots()` expands `~/serif-archive` out of
`QDir::homePath()` with no variable that moves it — so a run that cannot reach
it skips those two cases, reports a pass, and prints a banner naming them.
`app/tests/SerifCorpus.h` is where that split is argued.

So, to run them:

```bash
# Normally nothing. `cmake -S . -B build` builds the reader's path in -- out of
# the account's home rather than $HOME, so this holds under an agent harness
# too -- and says which path it found. Check that line if a run surprises you.
bash "$SKILLDIR/guarded-build.sh" --cmd ctest --test-dir build -R 'tst_ppp$|tst_ppack'

# A checkout somewhere else, or one that has moved since the tree was configured:
PAGEDESIGNER_SERIF_LINUX=/path/to/serif-linux ctest --test-dir build -R tst_ppp

# A machine that genuinely has no checkout. Both suites then skip as they did
# before JAN-838 and report a pass -- and say in their output that they did.
PAGEDESIGNER_ALLOW_SKIPPED_CORPUS=1 ctest --test-dir build
```

`cmake -S . -B build -DPAGEDESIGNER_SERIF_LINUX_DIR=` pins the built-in path
empty, which is what a tree configured on a machine without a checkout gets —
and the only way to watch the guard fire on a machine that has one.
`-UPAGEDESIGNER_SERIF_LINUX_DIR` puts the search back.

**Why it is a failure and not a skip.** On `3e91ee1` the same two binaries, on
the same commit, were `11 passed, 0 skipped` and `15 passed, 0 skipped` with
the corpus in reach — and `5 passed, 6 skipped` and `3 passed, 12 skipped`
under a harness that rewrites `HOME`, where `ctest` said *100% tests passed*
and exited 0. **Eighteen of twenty-six cases did not run and the suite called
it a pass**, one of them `everyEmbeddedPictureOfTheFixtureDraws`, which is the
regression test over JAN-483. The 0.19 s against 0.90 s was the only hint, and
nobody reads test durations. It is the failure `CLAUDE.md` is about: the run
does not refuse, it *fabricates evidence*.

## 5. PDF

A placed PDF is an object of type `pdf` whose `source` is the path to the file
and whose `sourcePage` is the page shown. It is **linked, not embedded**: a
publication is not the place to keep a copy of a 40 MB prospectus, and the
preflight check (`P8`) is where a missing link is caught.

A PDF page is already in points, so a placed PDF arrives at its true size,
shrunk to the margins only if it would not otherwise fit. Rendering on screen
is `QPdfDocument`.

### 5.1 Pass-through

**PDF pass-through** — exporting a placed PDF as the vector artwork it is
rather than as a raster of it — landed with section **M** of
`docs/FEATURE-PARITY.md`. The source page becomes a **Form XObject** in the
output: its content stream, its `/Resources`, and the transitive closure of
every object those name, copied in and renumbered.

Qt could not do it. `QPdfDocument` renders a page and exposes nothing of the
file's structure, so the objects have to be read — `app/src/out/PdfRead.cpp`
is the reader: a lexer, a cross-reference table of **both** kinds (the classic
`xref` and the 1.5 stream, with object streams and the hybrid `/XRefStm`), and
a page tree walk that resolves the four attributes a page inherits.

Three rules the implementation turns on.

- **Every stream except the content is copied byte for byte, filters on.** A
  JPEG in the source is the same JPEG in the output, not a decode and a
  re-encode of it. The content streams are the exception and only because they
  have to be: a page may have several and they are one stream split at an
  arbitrary byte, so they are inflated, joined and re-deflated. The *marks* are
  identical either way; it is the compression that is redone.
- **The form lands in paint order.** `Render::Options::passThrough` is called
  at the point the renderer would have drawn the object, so a placed PDF with
  a caption over it comes out with the caption over it. Nothing else would
  have been true if the forms were written after the page.
- **It falls back rather than being wrong.** Bytes copied through are not
  cropped, warped, faded, bordered or filtered, so an object with any of those
  on it is drawn the way `P1` always drew it. So is a source whose content
  uses a filter this build cannot undo, or that is encrypted — and the export
  says which, once, in its warnings.

Pass-through is **off for the five PDF/X profiles**. A PDF/X file makes claims
about what is in it — no transparency for X-1a, every font embedded, every
colour in the output intent's space — and copying an arbitrary PDF's objects
into one is copying claims nobody has checked. The rule since `P8` is that
this writer does not produce a file claiming a conformance it does not have.
`PdfOptions::passThrough` and the Publish PDF dialog's own checkbox turn it off
for the rest.

## 6. `.jai` — a GRAPHICartist drawing, placed

Parity section G's other picture line: "place a DrawPlus X8 design as its
project file, embedded or linked, updating without re-import". Our equivalent
of a `.dpp` is **just a… GRAPHICartist**'s `.jai`.

### 6.1 Why it is a helper process

The same answer as §4.1's, for the same reason, and the one `docs/STACK.md`
gives for Hunspell: **one parser, one renderer.**

A `.jai` is a ZIP holding GRAPHICartist's own document model — its node types,
its colour model, its effect stack (`~/src/graphicartist/docs/FORMATS.md` §4).
Drawing one here would put a copy of that application's renderer in this
codebase, to be kept correct against a format the other project goes on
changing. So PAGEdesigner does not read a `.jai` at all. It asks GRAPHICartist
to render the document and places what comes back:

```
graphicartist --export page.svg drawing.jai
```

`app/src/pic/JaiRender.cpp` is that call. It runs headless
(`QT_QPA_PLATFORM=offscreen`), it is bounded at a minute, and it keeps the two
failure codes `--export` distinguishes — 2 is the input and 3 is the output
(that command's own FORMATS §23.8) — because one of them is the user's file and
one of them is not. Every message names the file, since the person is looking
at a publication rather than at the drawing they chose.

The command is found the way the Help menu finds a sibling to launch:
`App::Collection::commandPath("graphicartist")`, which is `~/.local/bin` and
then `$PATH`. `$PAGEDESIGNER_GRAPHICARTIST` overrides it. Never `draw` — that
is the *Python* GRAPHICartist this collection replaces, and it has no
`--export`. An older build of the rebuilt one is told apart too: it refuses
`--export` as an unknown option, and the message says it needs a newer build
rather than leaving somebody with an empty frame.

### 6.2 SVG, and the measurement that goes with it

**SVG rather than PNG**, because a vector design placed in a page layout should
stay vector where it can. What comes back is rendered at the size the frame is
drawn at, exactly as a placed `.svg` is, so zooming in on a placed drawing
sharpens it.

The drawing's size on the page comes from the exported SVG's **`viewBox`**,
which is in GRAPHICartist document pixels, times 72/96 — its documents are 96
dpi (its §23.3). An A4 drawing is 793.7 document pixels and 595.3 points, which
is A4.

It does **not** come from `QSvgRenderer::defaultSize()`. The exporter declares
the SVG's `width` and `height` in millimetres, and Qt resolves millimetres at
90 dpi: measured that way every drawing would be placed a quarter too big, for
ever. `Pic::JaiRender::kPointsPerDocumentPixel` is the constant and the comment
above it is the reason.

### 6.3 What this side did not have to write

Nothing about placing it. A `.jai` is a linked file like any other once
something can render it, so `doc/Pictures.cpp` places, embeds, relinks and
updates it against the file's size and modification time, and `Pic::Store`
caches the decoded result against both — which is what "updating without
re-import" is. Embedding it embeds the *rendering*, as embedding does for every
picture, and the publication then draws it with no GRAPHICartist and no `.jai`
anywhere.

The format sits in `Pic::formats()` with the ten import formats rather than off
to one side, so the Place Picture dialog, the preflight check and the
missing-format message all get it for free: it is readable exactly when the
command that renders it is installed, and says what to install when it is not.

### 6.4 What does not come across

**Effects SVG cannot express.** GRAPHICartist's exporter names them and leaves
them out, so a drawing with a soft shadow is placed without the shadow.
`JaiRender::Render::warnings` carries what it said; nothing shows them yet.
Making that faithful belongs in the exporter — a drawing it cannot write as
curves is one it should offer as pixels — rather than in a second rendering
path here.

## 7. `brand-kits.json` and `.pagebrand` — the brand kits (JAN-1086)

The brand kits are the machine's, not a publication's, so they are not in a
`.pagc` at all. They are one file, `assets/brand-kits.json` in the session
data directory (`QStandardPaths::AppDataLocation`), beside My Designs'
`my-designs.json`:

```json
{
  "version": 1,
  "kits": [
    {
      "id": "ladywell-press",
      "name": "Ladywell Press",
      "colours": [ { "name": "Press Red", "colour": { "space": "rgb", … } } ],
      "fonts": { "heading": "DejaVu Serif", "subheading": "…", "body": "…" },
      "logos": [ { "name": "press-mark", "data": "data:image/png;base64,…" } ]
    }
  ]
}
```

A colour is §2.6's swatch. It always has a name, and it is never `global`:
a global swatch refers by name to the publication's own palette, which no
other publication has. A font is a family name and nothing else; a kit opened
on a machine without that face keeps the name. A logo is held **in the file**
as a `data:` URI, so moving or deleting the picture it came from takes nothing
out of the kit.

Nothing in a publication refers to a kit. A brand colour is applied as the
colour it holds, a brand font is written into the story's runs like any other
family, and a logo is embedded into the publication's own `assets` when it is
placed (§2.5). So a file made with a kit opens unchanged on a machine that has
never had it, and editing a kit does not change publications already made with
it.

An exported kit, `*.pagebrand`, is one entry of that list on its own:

```json
{ "kind": "pagedesigner-brand-kit", "version": 1, "kit": { … } }
```

Import refuses a file with any other `kind`, or a `version` newer than it
reads. An imported kit whose `id` is already taken gets a new one, so
importing the same file twice gives two kits and never replaces one that may
have been edited since.

## 8. Still open

**Colour** was open until `P6` and is now §2.6: a colour is an object in the
space it was authored in, `format.version` is 3, and a version 1 or 2 file's
`"#rrggbb"` reads as RGB. That is what this section said would happen, and it
is what happened.

## 9. `versions/` — File ▸ Version History (JAN-1096)

Every save keeps a copy of what was saved, on this computer and not beside the
file: under `versions/` in the session data directory
(`QStandardPaths::AppDataLocation`), one folder per `history` (§2):

```
versions/5d0c3a8e-2f41-4b7a-9a61-0e7d2c94b1f3/
    20261230T091412345.pagc.z       the .pagc exactly as it was written, qCompress()ed
    20261230T091412345.png          page 1, at most 256 pixels, for the list
```

The stem is the save's time in UTC to the millisecond. The folder is named by
the identity written into the file, not by its path, which is why renaming or
moving the publication keeps its history.

What is kept, after every save: every version from today; for the 30 days
before, the last one of each day; before that, the last one of each week
(Monday to Sunday). Then, if every history together is bigger than Options ▸
Saving's limit, the oldest go, across all publications — but never the newest
of any. A restored version opens as a new publication with no file, and is not
written back into any of this.

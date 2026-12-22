#!/usr/bin/env python3
"""Translate a Serif `.ppack`/`.wpack` asset pack into PAGEdesigner designs.

    ppack-read.py Birds.ppack                   # the pack's catalogue, as JSON
    ppack-read.py Birds.ppack --asset pp-graphics/1
                                                # one asset, as a Design
    ppack-read.py --library DIR                 # every in-scope pack under DIR
    ppack-read.py --library Birds.ppack         # the same answer, for one pack
    ppack-read.py Birds.ppack --probe           # just say whether it reads

`tools/wpack-read.py` says *what is inside* a pack — members, classes,
`SaveHistory`. It deliberately stops there. **This is the translation it
stops short of** (JAN-532): a pack asset becomes a `Design` — objects in a box
in points, in the application's own object model — which the Asset Browser
places on the page as real, editable objects.

Why a helper process and not C++, for the third time: the SerifXML container,
its primitive value types and the pack's four-language tag lookup already
exist, are tested, and are what the other recreations in `serif-linux` read
Serif documents with — `serif.serifxml` and `serif.packtags` (JAN-116,
JAN-187). See docs/FORMATS.md §4.3 and `tools/ppp-read.py`, which is the same
arrangement for `.ppp`.

Where to find the reader, in order:
  1. $PAGEDESIGNER_SERIF_LINUX
  2. ~/Documents/Development/serif-linux
  3. /usr/share/pagedesigner/serif-linux   (what an installer would place)


The corpus this was built against
---------------------------------

JAN-506 settled the scope on 12 December 2026 and JAN-505 measured it: the
**40 packs that carry no `Web*` class** — 31 PagePlus X8 `.ppack` under
`Asset Packs/` (Backgrounds 6, Clipart 12, Picture Frames 8, Sillhouettes 5)
and the nine non-web WebPlus X8 `.wpack`. The 48 `Theme Layouts` `.ppack` and
the 111 web `.wpack` are WEBcreator's under JAN-249, and `--library` skips
them by the same `Class.List` test `wpack-read.py` uses.

An asset lives in a `pp-*` directory and that directory is its category,
except where the asset itself says otherwise — see `_category_of()`. Over the
40 packs, **828 placeable assets** come out as:

    pp-backgrounds  ->  Backgrounds      93
    pp-graphics     ->  Graphics        646
    pp-frames       ->  Picture Frames   80
    pp-layouts      ->  Picture Frames    9   (WebPlus filed them under
                                               layouts; they are frames)
    pp-settings     ->  nothing          20   (see `_SKIPPED_CLASSES`)

Four shapes of asset account for all of them, and each maps onto one thing
this application already has:

  * `BitmapObject` -> `BitmapResource`  — a photographic background. Becomes a
    Picture whose `source` is the bitmap's own bytes.
  * `SMetaFileObject` -> `SMetaFileResource` — vector clip art as a Serif
    metafile, which is a little display list and not a picture format. Its
    `SMRPolyCurve` records become Curves objects: real nodes, editable, in
    scheme colours where the record says so.
  * `PictureObject` with a `DecorationObject` -> `PSPBitmapResource` — a
    picture frame. Becomes an **empty** Picture carrying an `Ink::Border`,
    which is exactly what a picture frame is here: a frame and the picture in
    it are the same object at two moments.
  * `QuickShape`/`PolyCurveObject` inside a `GroupObject` — the vector
    backgrounds. Become Rectangles and Curves.

Nothing is decoded here. A bitmap is handed over as a `data:` URI of the
member's own bytes and `Pic::Store` decodes it, which is how `ppp-read.py`
already moves pictures and the reason `Pic::JxrDecode::looksLikeJxr()` sniffs
rather than trusting a media type — **938 of this corpus's 1,108 picture
members are JPEG XR** (`.wdp`; the rest are 113 PNG, 43 `.smf` and 14 JPEG)
and Python's `mimetypes` has never heard of `.wdp`.

The 43 `.smf` members need no `.smf` reader. A metafile resource that names
one *also* carries the same display list inline as `<Metafile>` — all 586
`SMetaFileResource`s in the corpus do — and the inline one is what is read,
so the member is a cache of something already in hand.

The clean-room rules hold here as they do for `.ppp` (docs/CLEAN-ROOM.md): the
pack is opened read-only, nothing is written beside it, and **no Serif artwork
is copied into this repository**. The packs are Jan's licensed copies, they
stay on his disk, and a machine without them has no pack section in the Asset
Browser rather than a section full of things it cannot draw.

Exit status: 0 read it, 2 could not find the reader, 3 could not read the
file, 4 bad arguments.
"""

from __future__ import annotations

import argparse
import base64
import concurrent.futures
import hashlib
import json
import os
import sys
import zipfile
from pathlib import Path
from xml.etree import ElementTree

# WebPlus writes `.wpack`, PagePlus writes `.ppack`; same Zip container.
PACK_SUFFIXES = (".wpack", ".ppack")

# A pack whose object trees use any of these is the web document model
# docs/CARRY-OVER.md §3 declines. The same test `wpack-read.py` uses, for the
# same reason: one line of `Class.List` instead of 7,780 object trees.
WEB_CLASSES = ("Web", "Css", "Button", "Navbar", "Hyperlink")

# The asset directory inside a pack is the Asset Browser category it belongs
# to — `Asset::categoryToken()`'s own tokens, so the C++ side parses no names.
CATEGORY_BY_DIRECTORY = {
    "pp-backgrounds": "backgrounds",
    "pp-graphics": "graphics",
    "pp-frames": "frames",
    "pp-layouts": "pages",
}

# Classes this reader has nothing to place, named rather than dropped: an
# import that quietly loses things is worse than one that says what it lost.
#
# `SettingsAssetObject` is the whole of `pp-settings` — 20 assets across the
# nine WebPlus packs — and it is not a drawable at all. It is a bundle of
# document settings (a colour scheme, a page background) that WebPlus applied
# to a *site*, with no geometry in it. There is nothing to put on a page.
_SKIPPED_CLASSES = {
    "SettingsAssetObject": "a bundle of document settings rather than artwork",
}

#: `Data="_bin_images\\00000000.png"` names a ZIP member: drop the `_bin_`
#: marker and turn Windows separators into ZIP ones. The same rule
#: `serif.pageplus` applies to a `.ppp`'s picture tickets.
def member_of(attribute: str | None) -> str | None:
    if not attribute:
        return None
    return attribute.replace("_bin_", "", 1).replace("\\", "/")


def find_reader() -> Path | None:
    """`serif-linux`, which holds the container reader and the tag lookup."""
    candidates = []
    env = os.environ.get("PAGEDESIGNER_SERIF_LINUX")
    if env:
        candidates.append(Path(env))
    candidates.append(Path.home() / "Documents/Development/serif-linux")
    candidates.append(Path("/usr/share/pagedesigner/serif-linux"))
    for candidate in candidates:
        if (candidate / "serif" / "serifxml.py").is_file():
            return candidate
    return None


# --------------------------------------------------------------- primitives
# Everything below needs `serif.serifxml`, so it is imported inside the
# functions' module rather than at the top: `main()` has to be able to say
# "the reader is not installed" before any of it is reached.


def _class_of(element: ElementTree.Element) -> str:
    return (element.get("_class") or "").split("::")[-1]


IDENTITY = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


def compose(outer, inner):
    """@a outer applied after @a inner, both in SVG `matrix(a b c d e f)` order.

    A group keeps its position in its own transform and its children keep
    theirs relative to the group, so dissolving a group without composing the
    two puts every child at the design's origin.
    """
    a1, b1, c1, d1, e1, f1 = outer
    a2, b2, c2, d2, e2, f2 = inner
    return (
        a1 * a2 + c1 * b2,
        b1 * a2 + d1 * b2,
        a1 * c2 + c1 * d2,
        b1 * c2 + d1 * d2,
        a1 * e2 + c1 * f2 + e1,
        b1 * e2 + d1 * f2 + f1,
    )


def map_point(matrix, x, y):
    a, b, c, d, e, f = matrix
    return (a * x + c * y + e, b * x + d * y + f)


def scale_of(matrix) -> float:
    """The uniform scale @a matrix applies, for the lengths a matrix cannot
    carry — a line width, a border's thickness.

    The geometric mean of the two axis scales, which is right for the uniform
    case (every `Scale` in this corpus is within 0.0001% of uniform) and is at
    least bounded for the rest, where a stroke has no one width anyway.
    """
    a, b, c, d, _e, _f = matrix
    sx = (a * a + b * b) ** 0.5
    sy = (c * c + d * d) ** 0.5
    product = sx * sy
    return product ** 0.5 if product > 0 else 1.0


# ------------------------------------------------------------------ colours


def _scheme_colours(element: ElementTree.Element, container) -> list[str | None]:
    """A `<scheme _class="ColourScheme">`'s eleven colours, as `#rrggbb`.

    Serif writes the scheme inline on the first object that uses it and
    `_ref`s it from the rest, which is why the container resolves it rather
    than this reading the element it was handed.
    """
    from serif.serifxml import colour_of

    resolved = container.resolve(element)
    if resolved is None:
        return []
    holder = resolved.find("Colours")
    if holder is None:
        return []
    return [colour_of(item) for item in holder.findall("_item")]


def colour_json(element: ElementTree.Element | None, container, skipped) -> dict | str:
    """One Serif `<colour>` as an `Ink::Colour`'s JSON.

    Scheme colours come across as **scheme slots** wherever they can, because
    that is what makes an asset dropped onto a page take the publication's own
    colours and repaint when the scheme changes (`X9` p. 97). The one in the
    pack is PagePlus's own and is not the publication's.

    Serif's scheme has eleven colours; `Ink::Scheme` has five, and says why:
    the other six are PagePlus's hyperlink and visited-link colours, which
    belong to its web output and not to a page. So an index of 1…5 becomes a
    slot and an index above that is resolved against the pack's **own**
    embedded `ColourScheme` and comes across as the ink it actually is. A slot
    this application has no sixth of would otherwise draw as nothing.
    """
    from serif.serifxml import apply_tint, colour_of

    if element is None:
        return "none"
    if _class_of(element) == "SchemeColour":
        raw = element.get("index")
        index = int(raw) if raw and raw.lstrip("-").isdigit() else 0
        tint = element.get("tint")
        if 1 <= index <= 5:
            out: dict = {"space": "scheme", "slot": index}
            if tint and tint not in ("0", ""):
                out["tint"] = float(tint)
            return out
        colours = _scheme_colours(element.find("scheme"), container)
        if 0 < index <= len(colours) and colours[index - 1]:
            skipped.add("a scheme colour above slot 5, taken as the ink it is")
            return apply_tint(colours[index - 1], tint) or "none"
        return "none"
    return colour_of(element) or "none"


def fill_json(holder: ElementTree.Element | None, container, skipped) -> dict | None:
    """One `<BrushFill>`/`<fill>` as an `Ink::Fill`'s JSON, or None for none.

    Solid and the two-stop ramps are what this corpus holds — `CFillNone`,
    `CFillSolid`, `CFillLinear`, and `CFillRadial` in two of the vector
    backgrounds. Anything else is named and drawn as its first key colour,
    which is a visible approximation rather than an invisible object.
    """
    if holder is None:
        return None
    kind = _class_of(holder)
    if kind in ("CFillNone", ""):
        return None

    colours = [colour_json(c, container, skipped) for c in holder.findall("colour")]
    if not colours:
        nested = holder.find(".//colour")
        if nested is not None:
            colours = [colour_json(nested, container, skipped)]
    colours = [c for c in colours if c != "none"]
    if not colours:
        return None

    if kind == "CFillSolid" or len(colours) < 2:
        if kind not in ("CFillSolid", "CFillLinear", "CFillRadial"):
            skipped.add(f"{kind}, drawn as its first colour")
        return {"type": "solid", "colour": colours[0]}

    ramp = "radial" if kind == "CFillRadial" else "linear"
    if kind not in ("CFillLinear", "CFillRadial"):
        skipped.add(f"{kind}, drawn as a {ramp} ramp")
    stops = []
    last = len(colours) - 1
    for position, colour in enumerate(colours):
        stops.append({"at": position / last, "colour": colour})
    return {"type": ramp, "stops": stops}


def line_json(
    style: ElementTree.Element | None,
    fill: ElementTree.Element | None,
    container,
    skipped,
    matrix=IDENTITY,
) -> dict | None:
    """A `<LineStyle>`/`<linestyle>` and the pen's fill as an `Ink::Stroke`.

    `CLineStyleNone` is no line. A `width` of 0 beside `CLineStyleSolid` is
    Serif's hairline, which draws; it is given the 0.25pt this application
    uses for one so that it is visible at every zoom rather than vanishing at
    some of them.
    """
    if style is None or _class_of(style) == "CLineStyleNone":
        return None
    from serif.serifxml import pt

    colour = colour_json(fill.find("colour") if fill is not None else None,
                         container, skipped)
    if colour == "none":
        return None
    width = pt(style.get("width")) * scale_of(matrix)
    return {
        "fill": {"type": "solid", "colour": colour},
        "width": round(width, 4) if width > 0 else 0.25,
    }


# ------------------------------------------------------------------- curves


def curve_json(curves: list[ElementTree.Element], matrix, even_odd: bool) -> dict | None:
    """A list of `S2DCurve` elements as a `Doc::Curve`'s JSON.

    A Serif curve is a flat point list with a parallel `types` bitfield.
    `0x20` marks a Bezier control point and anything without it is an
    on-curve node — the fact `serif.pageplus._curve_to_path` records, measured
    there across Jan's `.ppp` files: only 16, 33, 34, 36, 49, 50 and 52 occur,
    every value with `0x20` set appears in matched pairs, and 16 alone lacks
    the bit and is three times as common.

    This is a **different translation** of that fact, not a second reading of
    it. `serif.pageplus` turns the list into SVG path segments; a
    `Doc::Curve` node carries its two handles as offsets from the node and
    says whether they are collinear, because that is what the node editor
    edits. So the two control points of a cubic land on the *nodes either side
    of them* — the first as the outgoing handle of the node before, the second
    as the incoming handle of the node after — and a node whose handles come
    out collinear is marked Smooth so dragging one keeps the curve smooth.
    """
    from serif.serifxml import parse_array, pt

    subpaths = []
    for curve in curves:
        if _class_of(curve) != "S2DCurve":
            continue
        _ptype, raw_points = parse_array(curve.get("points"))
        _ttype, raw_types = parse_array(curve.get("types"))
        points = []
        for raw in raw_points:
            bits = raw.split(",")
            if len(bits) == 2:
                points.append(map_point(matrix, pt(bits[0]), pt(bits[1])))
        types = []
        for raw in raw_types:
            try:
                types.append(int(raw))
            except ValueError:
                types.append(16)
        while len(types) < len(points):
            types.append(16)

        nodes: list[dict] = []
        pending: list[tuple[float, float]] = []
        for point, flags in zip(points, types):
            if flags & 0x20:
                pending.append(point)
                continue
            node = {"p": point}
            if len(pending) >= 2 and nodes:
                before = nodes[-1]
                before["o"] = (pending[-2][0] - before["p"][0],
                               pending[-2][1] - before["p"][1])
                node["i"] = (pending[-1][0] - point[0], pending[-1][1] - point[1])
            pending = []
            nodes.append(node)

        # Serif closes a curve by repeating its first point as its last, and
        # `isClosed` is absent as often as it is present. A repeated endpoint
        # is the evidence that is always there — and leaving the duplicate in
        # would put a zero-length segment in every closed subpath, which the
        # node editor shows as two handles on top of each other.
        closed = curve.get("isClosed") == "1"
        if len(nodes) > 2 and _same(nodes[0]["p"], nodes[-1]["p"]):
            last = nodes.pop()
            if "i" in last:
                nodes[0]["i"] = last["i"]
            closed = True
        if len(nodes) < 2:
            continue
        subpaths.append({"nodes": nodes, "closed": closed})

    if not subpaths:
        return None
    for subpath in subpaths:
        for node in subpath["nodes"]:
            _mark_smooth(node)
    out: dict = {"subpaths": [_curve_node_json(s) for s in subpaths]}
    if even_odd:
        out["fillRule"] = "even-odd"
    return out


def _same(a, b, tolerance=1e-6) -> bool:
    return abs(a[0] - b[0]) < tolerance and abs(a[1] - b[1]) < tolerance


def _mark_smooth(node: dict) -> None:
    """Mark a node Smooth when its two handles came out collinear.

    Serif does not record the node's kind, only its points, so this is read
    back off the geometry — which is sound, because collinear handles are
    exactly what Smooth *means* here (`Doc::NodeType`). Without it every node
    of every imported curve is Sharp and the first handle dragged in the node
    editor breaks a curve that looked smooth.
    """
    incoming, outgoing = node.get("i"), node.get("o")
    if not incoming or not outgoing:
        return
    cross = incoming[0] * outgoing[1] - incoming[1] * outgoing[0]
    length = ((incoming[0] ** 2 + incoming[1] ** 2) ** 0.5
              * (outgoing[0] ** 2 + outgoing[1] ** 2) ** 0.5)
    if length <= 0:
        return
    # Opposite directions and collinear: the sine of the angle between them is
    # within half a degree of zero and the dot product is negative.
    dot = incoming[0] * outgoing[0] + incoming[1] * outgoing[1]
    if dot < 0 and abs(cross) / length < 0.0087:
        node["t"] = "smooth"


def _curve_node_json(subpath: dict) -> dict:
    """One subpath in `Doc::Curve`'s own JSON.

    A point is the **two-element array** `Doc::Curve`'s `pointJson()` writes,
    not an `{x, y}` object. `pointFromJson()` reads `toArray()` and an object
    gives it an empty one, so the wrong shape does not fail to parse: it loads
    every node at the origin, which draws nothing at all and counts correctly
    while doing it.
    """
    out: dict = {"nodes": []}
    if subpath["closed"]:
        out["closed"] = True
    for node in subpath["nodes"]:
        entry = {"p": [round(node["p"][0], 3), round(node["p"][1], 3)]}
        for key in ("i", "o"):
            if key in node:
                entry[key] = [round(node[key][0], 3), round(node[key][1], 3)]
        if "t" in node:
            entry["t"] = node["t"]
        out["nodes"].append(entry)
    return out


def _curve_bounds(curve: dict) -> tuple[float, float, float, float]:
    """The box a curve needs. The nodes and their handles — a handle reaching
    outside the node hull is a bulge that has to be inside the box, or the
    object's own bounds clip its artwork."""
    xs: list[float] = []
    ys: list[float] = []
    for subpath in curve["subpaths"]:
        for node in subpath["nodes"]:
            x, y = node["p"]
            xs.append(x)
            ys.append(y)
            for key in ("i", "o"):
                if key in node:
                    xs.append(x + node[key][0])
                    ys.append(y + node[key][1])
    if not xs:
        return (0.0, 0.0, 0.0, 0.0)
    return (min(xs), min(ys), max(xs), max(ys))


def _curve_to_origin(curve: dict, left: float, top: float) -> None:
    """Move a curve's nodes so the box's top left is the origin — the
    convention `Doc::Curve` states and `PageObject::box` depends on."""
    for subpath in curve["subpaths"]:
        for node in subpath["nodes"]:
            node["p"] = [round(node["p"][0] - left, 3), round(node["p"][1] - top, 3)]


# ------------------------------------------------------------------ objects


def _box(left: float, top: float, right: float, bottom: float) -> dict:
    return {
        "x": round(left, 3),
        "y": round(top, 3),
        "w": round(right - left, 3),
        "h": round(bottom - top, 3),
    }


def _picture_data(container, member: str | None, pictures: dict) -> str | None:
    """A member's bytes as a `data:` URI, registered under a key the design
    names with `asset:<key>`.

    No media type is guessed. `mimetypes` has never heard of `.wdp` and would
    label 938 of this corpus's 1,102 pictures `application/octet-stream`
    anyway, so the bytes go across as `application/octet-stream` for every
    one of them and `Pic::Store` sniffs — which it has to do regardless, and
    which `Pic::JxrDecode::looksLikeJxr()` exists for.
    """
    if not member or not container.has(member):
        return None
    from serif.serifxml import repair_picture

    payload = repair_picture(member, container.binary(member))
    # Keyed by the member's name rather than by anything about the bytes: the
    # key only has to be unique within one asset and stable across a re-read,
    # and hashing a multi-megabyte background to get one would cost more than
    # reading it did.
    key = "pack" + hashlib.sha1(member.encode("utf-8")).hexdigest()[:12]
    if key not in pictures:
        pictures[key] = ("data:application/octet-stream;base64,"
                         + base64.b64encode(payload).decode("ascii"))
    return "asset:" + key


def _metafile_objects(resource, matrix, container, pictures, skipped) -> list[dict]:
    """An `SMetaFileResource`'s records as Curves objects.

    A metafile is a display list, not a picture: nested `SMRTransform`s with
    `SMRPolyCurve` leaves. Each leaf becomes one object, which is what makes
    an imported silhouette editable instead of a drawing of one. Measured over
    the corpus's 459 metafiles: a median of 12 polycurves, a mean of 31, and
    one of 753 (`Clipart/Food & Drink.ppack`) — so a clipart asset is a group
    of a dozen or so curves and not a thousand.

    `SMRClipOutline` is honoured. It is not a container: it applies to the
    records that *follow* it in the same list and an outline with no contours
    takes it off again, measured in `serif.metafile` against `MR10006.smf`.
    This application clips per object with `PageObject::clip`, so the outline
    is copied onto each later sibling — which is the same picture and leaves
    each curve its own editable crop. 46 assets of the 828 need it, 31 of them
    in `Clipart/Food & Drink.ppack`, where the clip is what keeps the drink
    inside the glass.
    """
    metafile = resource.find("Metafile")
    if metafile is None:
        return []
    out: list[dict] = []
    _metafile_walk(metafile.find("Records"), matrix, container, skipped, out)
    return out


def _clip_curve(element, matrix) -> dict | None:
    """An `SMRClipOutline`'s contours as a `Doc::Curve`, or None for the empty
    outline that takes a clip off again.

    `Counts` says how many of the flat `Points` list belong to each contour,
    which is the only thing separating two rings of one clip from one ring
    drawn twice. The contours are polylines — a clip has no Bezier handles —
    and even-odd, so a ring clips to a ring.
    """
    from serif.serifxml import parse_array, pt

    holder = element.find("Outline")
    if holder is None:
        return None
    subpaths = []
    for group in holder.iter("Polypolygons"):
        for item in group.findall("_item"):
            _ptype, raw_points = parse_array(item.get("Points"))
            points = []
            for raw in raw_points:
                bits = raw.split(",")
                if len(bits) == 2:
                    points.append(map_point(matrix, pt(bits[0]), pt(bits[1])))
            _ctype, raw_counts = parse_array(item.get("Counts"))
            counts = [int(c) for c in raw_counts if c.lstrip("-").isdigit()]
            if not counts:
                counts = [len(points)]
            start = 0
            for count in counts:
                contour = points[start:start + count]
                start += count
                if len(contour) < 3:
                    continue
                subpaths.append({"nodes": [{"p": p} for p in contour], "closed": True})
    if not subpaths:
        return None
    return {"subpaths": [_curve_node_json(s) for s in subpaths], "fillRule": "even-odd"}


def _clip_for(clip: dict | None, left: float, top: float) -> dict | None:
    """@a clip in an object's own coordinates, given where its box starts."""
    if clip is None:
        return None
    import copy

    moved = copy.deepcopy(clip)
    _curve_to_origin(moved, left, top)
    return moved


def _metafile_walk(records, matrix, container, skipped, out: list[dict],
                   clip: dict | None = None) -> dict | None:
    if records is None:
        return clip
    from serif.serifxml import parse_transform

    for element in records:
        kind = _class_of(element)
        if kind == "SMRTransform":
            inner = compose(matrix, parse_transform(element.get("Transform")))
            # A clip set inside a transform record goes on applying after it:
            # the records are one list in Serif's reading, and the transform
            # is a frame around some of them rather than a scope.
            clip = _metafile_walk(element.find("Records"), inner, container,
                                  skipped, out, clip)
            continue
        if kind == "SMRClipOutline":
            clip = _clip_curve(element, matrix)
            continue
        if kind != "SMRPolyCurve":
            if kind:
                skipped.add(kind)
            continue
        holder = element.find("Curve")
        if holder is None:
            continue
        curve = curve_json(holder.findall("_item"), matrix,
                           element.get("FillMode") == "1")
        if curve is None:
            continue
        brush = element.find("Brush")
        pen = element.find("Pen")
        left, top, right, bottom = _curve_bounds(curve)
        _curve_to_origin(curve, left, top)
        obj: dict = {"type": "curve", **_box(left, top, right, bottom), "curve": curve}
        cropped = _clip_for(clip, left, top)
        if cropped is not None:
            obj["clip"] = cropped
        fill = fill_json(brush.find("fill") if brush is not None else None,
                         container, skipped)
        if fill:
            obj["fill"] = fill
        line = line_json(pen.find("linestyle") if pen is not None else None,
                         pen.find("fill") if pen is not None else None,
                         container, skipped, matrix)
        if line:
            obj["line"] = line
        if not fill and not line:
            # A record with neither paints nothing. Serif draws these as the
            # metafile's own default, which is a black fill for a closed
            # curve — and these are silhouettes, so black is not a guess.
            obj["fill"] = {"type": "solid", "colour": "#000000"}
        out.append(obj)


def _decoration_border(decoration, container, pictures, matrix, skipped) -> dict | None:
    """A `DecorationObject` as an `Ink::Border`.

    A PagePlus picture frame is a nine-slice: a PNG — 1200 × 1200 in 43 of the
    corpus's 89, and some other size in the rest — cut into a grid, with
    `EdgeWidths` giving the four edge thicknesses **in the bitmap's own
    pixels**. `GridWidth`/`GridHeight` are 3 and 3 and `EdgeWidthsValid` is 1
    on all 89, so the grid is not guessed at anywhere.

    The border's width in points is the object's own `weight`, which is what
    PagePlus scales the bitmap's edge to when it draws the frame; the edge
    widths themselves are a property of the picture and not of the placement.

    The nine-slice is passed on under `pack` rather than resolved. `Ink::Border`
    holds **one tile**, drawn as the top edge and rotated for the other three
    (`Paint::paintBorder`), which is a model that cannot express a frame with
    different corners from its edges. Cutting the strip needs the bitmap
    decoded, and this helper decodes nothing — so the numbers travel and
    `Asset::Packs` cuts, where the decoder already is.
    """
    from serif.serifxml import parse_array, pt

    resource = container.resolve(decoration.find("PSPBitmapResource"))
    if resource is None:
        return None
    source = _picture_data(container, member_of(resource.get("Data")), pictures)
    if source is None:
        skipped.add("a picture frame whose bitmap is not in the pack")
        return None
    width = pt(decoration.get("weight")) * scale_of(matrix)
    # `BorderFlags` is a bitfield, and only its low nibble is which edges are
    # on. Eight values occur across the corpus's 89 frames — 15, 255, 271,
    # 527, 1039, 1279, 33295, 49679 — and every one of them has all four low
    # bits set, so the high bits say something else about the decoration and
    # are left alone rather than read as a fifth and sixth edge.
    flags = decoration.get("BorderFlags")
    bits = int(flags) if flags and flags.lstrip("-").isdigit() else 0b1111
    _etype, raw_edges = parse_array(resource.get("EdgeWidths"))
    edges = [int(e) for e in raw_edges if e.lstrip("-").isdigit()]
    return {
        "name": source,
        "width": round(width, 3) if width > 0 else 12.0,
        "left": bool(bits & 0b0001),
        "top": bool(bits & 0b0010),
        "right": bool(bits & 0b0100),
        "bottom": bool(bits & 0b1000),
        "alignment": "outside",
        "pack": {
            "edges": edges if resource.get("EdgeWidthsValid") == "1" else [],
            "grid": [int(resource.get("GridWidth") or 3),
                     int(resource.get("GridHeight") or 3)],
            "size": list(_pair(resource.get("OriginalSize"), (0.0, 0.0))),
        },
    }


def convert_object(element, matrix, container, pictures, skipped) -> list[dict]:
    """One `DrawObject` as the objects it becomes. A group becomes its
    children, so the list is the return type rather than one object."""
    from serif.serifxml import parse_rect, parse_transform, pt

    kind = _class_of(element)
    if kind in _SKIPPED_CLASSES:
        skipped.add(f"{kind} — {_SKIPPED_CLASSES[kind]}")
        return []

    here = compose(matrix, parse_transform(element.get("Transform")))

    if kind == "GroupObject":
        # Dissolved, not dropped. `Asset::place()` groups a design's objects
        # back into one group when it puts them on the page, so the grouping
        # is not lost — it is re-made at the only moment it can carry object
        # ids, which is after the objects exist.
        out: list[dict] = []
        for child in element.findall("_item"):
            if _class_of(child):
                out += convert_object(child, here, container, pictures, skipped)
        return out

    if kind == "SMetaFileObject":
        resource = container.resolve(element.find("Resource"))
        if resource is None:
            skipped.add("a metafile whose records are not in the pack")
            return []
        # `Scale` is the placement's own scale and is *not* in the transform:
        # the records are in the metafile's coordinates and the object says
        # how big to draw them. A reader that ignores it draws every piece of
        # clip art at its authored size, which is 2.5× too big for the 577
        # metafile assets whose Scale is not 1.
        scale = _pair(element.get("Scale"), (1.0, 1.0))
        placed = compose(here, (scale[0], 0.0, 0.0, scale[1], 0.0, 0.0))
        return _metafile_objects(resource, placed, container, pictures, skipped)

    left, top, right, bottom = parse_rect(element.get("PathBBox")
                                          or element.get("BBox"))
    corners = [map_point(here, x, y)
               for x, y in ((left, top), (right, top), (right, bottom), (left, bottom))]
    xs = [p[0] for p in corners]
    ys = [p[1] for p in corners]
    box = _box(min(xs), min(ys), max(xs), max(ys))

    if kind == "BitmapObject":
        resource = container.resolve(element.find("BitmapResource"))
        source = _picture_data(container,
                               member_of(resource.get("Data")) if resource is not None
                               else None,
                               pictures)
        if source is None:
            skipped.add("a background whose bitmap is not in the pack")
            return []
        return [{"type": "picture", **box, "source": source}]

    if kind == "PictureObject":
        # A picture frame: an empty Picture with a border on it. The frame's
        # own `ClipArea` is its aperture and the border is what draws, so the
        # object carries no `source` — "a frame and the picture in it are the
        # same object at two moments" (`PageObject::isEmptyPictureFrame`).
        out = {"type": "picture", **box}
        decoration = element.find("FrontDecoration")
        if decoration is None:
            decoration = element.find("BackDecoration")
        border = (_decoration_border(decoration, container, pictures, here, skipped)
                  if decoration is not None else None)
        if border:
            out["border"] = border
            # A picture frame draws *outside* its aperture — the nine-slice's
            # middle cell is where the picture shows and the eight around it
            # are the frame — so the design's box has to make room for it or
            # the browser's own preview clips the frame off the asset.
            out["_outer"] = [out["x"] - border["width"], out["y"] - border["width"],
                             out["x"] + out["w"] + border["width"],
                             out["y"] + out["h"] + border["width"]]
            name = decoration.get("displayName") or ""
            if name and name != "Unnamed":
                out["name"] = name
        else:
            # Every one of the corpus's 89 picture frames wears a decoration;
            # a `PictureObject` without one has no artwork in it at all — the
            # aperture is the whole of it — so there is nothing to place.
            skipped.add("a picture frame with no decoration on it")
            return []
        return [out]

    if kind in ("QuickShape", "S2DQuickRect"):
        shape = element.find("Qs")
        shape_kind = _class_of(shape) if shape is not None else ""
        out = {"type": "rect", **box}
        if shape_kind and shape_kind != "S2DQuickRect":
            skipped.add(f"{shape_kind}, drawn as its bounding rectangle")
        elif shape is not None:
            # A rounded rectangle's single parameter is the radius as a
            # fraction of the shorter side, which is the same reading
            # `Doc::SmartShape` gives its own 0…1 parameters.
            parameter = shape.find("param")
            value = float(parameter.get("value") or 0) if parameter is not None else 0.0
            if value > 0:
                out["cornerRadius"] = round(value * min(box["w"], box["h"]) / 2.0, 3)
        fill = fill_json(element.find("BrushFill"), container, skipped)
        if fill:
            out["fill"] = fill
        line = line_json(element.find("LineStyle"), element.find("PenFill"),
                         container, skipped, here)
        if line:
            out["line"] = line
        return [out] if fill or line else []

    if kind == "PolyCurveObject":
        holder = element.find("PolyCurve")
        curve = curve_json(holder.findall("_item") if holder is not None else [],
                           here, element.get("FillMode") == "1")
        if curve is None:
            return []
        cl, ct, cr, cb = _curve_bounds(curve)
        _curve_to_origin(curve, cl, ct)
        out = {"type": "curve", **_box(cl, ct, cr, cb), "curve": curve}
        fill = fill_json(element.find("BrushFill"), container, skipped)
        if fill:
            out["fill"] = fill
        elif element.get("FillOpenCurve") == "1":
            out["fill"] = {"type": "solid", "colour": "#000000"}
        line = line_json(element.find("LineStyle"), element.find("PenFill"),
                         container, skipped, here)
        if line:
            out["line"] = line
        return [out]

    skipped.add(kind or "an object with no class")
    return []


def _pair(text: str | None, default=(0.0, 0.0)):
    """`Scale="0.4,0.4"` — a plain ratio pair, not geometry, so not divided."""
    if not text:
        return default
    parts = text.split(",")
    if len(parts) != 2:
        return default
    try:
        return (float(parts[0]), float(parts[1]))
    except ValueError:
        return default


# ---------------------------------------------------------------- catalogue


def _asset_parts(container) -> list[str]:
    """The pack's asset parts, in the order Serif numbered them.

    `pp-graphics/10.xml` sorts before `pp-graphics/2.xml` lexically, which
    would reorder every pack with ten or more assets in it — and 24 of the 40
    have more than ten.
    """
    found: list[tuple[str, int, str]] = []
    for name in container.names:
        if not name.endswith(".xml") or "/" not in name:
            continue
        directory, stem = name.rsplit("/", 1)
        if directory not in CATEGORY_BY_DIRECTORY and directory != "pp-settings":
            continue
        number = stem[:-4]
        found.append((directory, int(number) if number.isdigit() else 1 << 30, name))
    return [name for _directory, _number, name in sorted(found)]


def _preview_member(container, item: ElementTree.Element) -> str:
    """The 100×100 bitmap Serif shipped as this asset's thumbnail.

    The asset's own `<Preview>` is sometimes the definition — the nine
    WebPlus packs write it inline — and sometimes `_ref="3"` into
    `summary.xml`, which holds one `CLtBitmap` per asset. Following the
    reference answers both, and is the only form that cannot pair the wrong
    preview with an asset: matching summary entries to parts by position
    breaks on the five packs whose parts are named by GUID and therefore do
    not come in the summary's order.
    """
    resolved = container.resolve(item.find("Preview"))
    if resolved is None:
        return ""
    image = resolved.find("image") if resolved.tag != "image" else resolved
    if image is None:
        image = resolved.find(".//image")
    return (member_of(image.get("Image")) if image is not None else "") or ""


def _category_of(directory: str, item: ElementTree.Element) -> str | None:
    """Which Asset Browser category this asset belongs in.

    The `pp-*` directory it is in, except where the asset itself says
    otherwise — and one pack does. WebPlus's `Picture Frames.wpack` files its
    nine picture frames under `pp-layouts`, the directory its theme packs use
    for drop-on-page layout blocks, so the directory alone would put picture
    frames in Pages. What the asset holds is the better evidence and it is
    already parsed: a lone `PictureObject` wearing a `DecorationObject` is a
    picture frame wherever Serif filed it.
    """
    holder = item.find("Objects")
    drawn = []
    for wrapper in (holder.findall("_item") if holder is not None else []):
        element = wrapper.find("DrawObject")
        drawn.append(element if element is not None else wrapper)
    if (len(drawn) == 1 and _class_of(drawn[0]) == "PictureObject"
            and (drawn[0].find("FrontDecoration") is not None
                 or drawn[0].find("BackDecoration") is not None)):
        return "frames"
    return CATEGORY_BY_DIRECTORY.get(directory)


def _english(localised) -> list[str]:
    """A `packtags.Localised`'s values in the language Jan asked for.

    The lookup, not a translation. `de-DE` is first in document order wherever
    it exists, so a reader that took the first element answered in German for
    2,450 of the 3,418 tags on this media (`serif.packtags`).
    """
    return [value for value in localised.values if value]


def catalogue(path: Path) -> dict:
    """A pack's own description and its assets' — no geometry read.

    This is what the Asset Browser's grid needs: a name, the words that find
    it, and the 100×100 preview bitmap Serif shipped beside every asset. The
    previews come out of `summary.xml`, which carries one per asset, so a grid
    of forty cells costs one Zip open and no object trees at all.
    """
    from serif import packtags
    from serif.serifxml import SerifContainer

    with SerifContainer.open(path) as container:
        document = container.optional_part("document.xml")
        pack_name = ""
        languages: list[str] = []
        preview = None
        saved_in = ""
        if document is not None:
            localised = packtags.read_name(document)
            pack_name = (localised.values[0] if localised.values else "")
            languages = list(localised.available)
            saved_in = document.get("SavedIn") or ""
            holder = document.find("PackPreview")
            image = holder.find("image") if holder is not None else None
            if image is not None:
                preview = member_of(image.get("Image"))

        if not preview and container.has("preview.jpg"):
            # The nine WebPlus packs put the pack's own preview beside the
            # parts instead of naming it in `document.xml`.
            preview = "preview.jpg"

        assets = []
        skipped: set[str] = set()
        for name in _asset_parts(container):
            directory = name.rsplit("/", 1)[0]
            root = container.part(name)
            item = root.find("_item")
            if item is None:
                continue
            category = _category_of(directory, item)
            if category is None:
                skipped.add(f"{directory}, which holds no artwork")
                continue
            tags = _english(packtags.read_tags(item))
            display = ""
            for decoration in item.iter():
                candidate = decoration.get("displayName")
                if candidate and candidate != "Unnamed":
                    display = candidate
                    break
            assets.append({
                "id": name,
                "category": category,
                "guid": item.get("Guid") or "",
                "displayName": display,
                "keywords": tags,
                "preview": _preview_member(container, item),
            })

        _name_assets(assets, pack_name or path.stem)
        return {
            "pack": {
                "path": str(path),
                "name": pack_name or path.stem,
                "guid": (document.get("PackGuid") if document is not None else "") or "",
                "savedIn": saved_in,
                "language": packtags.choose_language(tuple(languages)) if languages else "",
                "languages": languages,
                "preview": preview or "",
            },
            "assets": assets,
            "repairs": list(container.repairs),
            "skipped": sorted(skipped),
        }


def _name_assets(assets: list[dict], pack_name: str) -> None:
    """Give every asset a name, since Serif gave none of them one.

    A pack asset has a `Guid`, a tag list and — on 56 of the corpus's 668 —
    a `displayName` on its decoration. None of those is a name a person reads
    in a grid, so one is made, in this order:

      1. the `displayName`, where there is one that is not "Unnamed";
      2. the tags this asset does **not** share with every other asset in the
         pack — "Frog Green" out of `Clipart/Animals.ppack`, whose eleven
         shared tags are "Animal", "Cartoon" and "ClipArt";
      3. the pack's name and the asset's number, for a pack where every asset
         carries identical tags — which is all five `Sillhouettes` packs, and
         is why rule 2 cannot be the only one.

    A name that still repeats within the pack is numbered, so three "Grey"
    backgrounds read as "Grey", "Grey 2" and "Grey 3" rather than as one
    entry three times. The full tag list stays in `keywords` either way: the
    name is for reading and the keywords are for finding.
    """
    if not assets:
        return
    # "the tags it does not share with every other asset" is only a reading
    # when there *are* other assets. A pack of one shares its tags with
    # nothing, and intersecting a single set with itself would leave every
    # name empty and send every asset to rule 3.
    shared: set[str] = set()
    if len(assets) > 1:
        shared = set(assets[0]["keywords"])
        for asset in assets[1:]:
            shared &= set(asset["keywords"])
    used: dict[str, int] = {}
    for number, asset in enumerate(assets, start=1):
        name = asset.pop("displayName", "")
        if not name:
            distinct = [tag for tag in asset["keywords"] if tag not in shared]
            name = " ".join(distinct)
        if not name:
            name = f"{pack_name} {number}"
        used[name] = used.get(name, 0) + 1
        asset["name"] = name if used[name] == 1 else f"{name} {used[name]}"


# ------------------------------------------------------------------- assets


def asset(path: Path, asset_id: str) -> dict:
    """One asset as an `Asset::Design` — the whole point of this tool.

    The design's box is the bounding box of what is in it and every object's
    box is relative to that corner, which is the convention `Asset::Design`
    states: "object boxes are in points relative to the design's own top-left
    corner, so a design can be placed anywhere and scaled to any size".
    """
    from serif.serifxml import SerifContainer, SerifXMLError

    with SerifContainer.open(path) as container:
        if not container.has(asset_id):
            raise SerifXMLError(f"{path.name} has no asset named {asset_id}")
        root = container.part(asset_id)
        item = root.find("_item")
        if item is None:
            raise SerifXMLError(f"{asset_id} in {path.name} holds no asset")

        pictures: dict[str, str] = {}
        skipped: set[str] = set()
        objects: list[dict] = []
        holder = item.find("Objects")
        for wrapper in (holder.findall("_item") if holder is not None else []):
            drawn = wrapper.find("DrawObject")
            source = drawn if drawn is not None else wrapper
            objects += convert_object(source, IDENTITY, container, pictures, skipped)

        if objects:
            # `_outer` is how an object says it draws beyond its own box — a
            # border does, and nothing else here does. It is consumed rather
            # than emitted: `Doc::PageObject` has no such field and works the
            # outset out from the border itself.
            outers = [one.pop("_outer", None) for one in objects]
            left = min(o["x"] if e is None else min(o["x"], e[0])
                       for o, e in zip(objects, outers))
            top = min(o["y"] if e is None else min(o["y"], e[1])
                      for o, e in zip(objects, outers))
            right = max(o["x"] + o["w"] if e is None else max(o["x"] + o["w"], e[2])
                        for o, e in zip(objects, outers))
            bottom = max(o["y"] + o["h"] if e is None else max(o["y"] + o["h"], e[3])
                         for o, e in zip(objects, outers))
            for one in objects:
                one["x"] = round(one["x"] - left, 3)
                one["y"] = round(one["y"] - top, 3)
            box = (round(right - left, 3), round(bottom - top, 3))
        else:
            box = (0.0, 0.0)

        design = {"w": box[0], "h": box[1], "objects": objects}
        return {
            "source": {"path": str(path), "asset": asset_id},
            "design": design,
            "pictures": pictures,
            "repairs": list(container.repairs),
            "skipped": sorted(skipped),
        }


# ------------------------------------------------------------------ library


def is_web(path: Path) -> bool:
    """True when the pack's `Class.List` names the web document model.

    The same one-line test `wpack-read.py` uses, repeated rather than imported
    because this tool has to work when only one of the two is installed beside
    the application.
    """
    try:
        with zipfile.ZipFile(path) as archive:
            names = [n for n in archive.namelist() if n.lower().endswith(".list")]
            if not names:
                return False
            raw = archive.read(names[0]).decode("utf-16-le", "replace")
    except (zipfile.BadZipFile, OSError):
        return False
    for entry in raw.split(";"):
        name = entry.strip().split("::")[-1].strip()
        if name.startswith(WEB_CLASSES):
            return True
    return False


def _one_pack(path: Path) -> tuple[str, str, object]:
    """One pack, decided and catalogued: what it is, its path, and the rest.

    Split out of `library()` so that a worker process can be handed one, which
    means it must not take or return anything that cannot be pickled — plain
    dicts and strings, which is all `catalogue()` produces.
    """
    from serif.serifxml import SerifXMLError

    if is_web(path):
        return ("web", str(path), None)
    try:
        return ("pack", str(path), catalogue(path))
    except (SerifXMLError, zipfile.BadZipFile, OSError) as error:
        return ("unreadable", str(path), str(error))


def library(root: Path) -> dict:
    """Every in-scope pack under @a root, each with its catalogue.

    One call, because the Asset Browser needs the whole library before it can
    draw its first cell and forty processes to get it would be forty Python
    start-ups. The web packs are reported by name rather than silently
    dropped — "not for this application" is a different answer from "not
    there".

    **The packs are read in parallel**, because this is the slowest thing the
    browser waits for and the one that cannot be skipped: over Jan's two discs
    it is 828 XML parts parsed, measured at 1.2–2.6 s, and `AssetsPanel`
    cannot fill its grid until the whole library is in (JAN-541). One pack is
    independent of every other, which is what makes it safe to divide. The
    answer is assembled in sorted path order whatever order the workers finish
    in, so two walks of one disc give the same catalogue and the same keys.
    """
    # A single pack is a library of one: what the Asset Browser's Browse adds
    # when somebody picks a pack rather than a whole disc (JAN-797).
    if root.is_file():
        found = [root] if root.suffix.lower() in PACK_SUFFIXES else []
    else:
        found = sorted(p for suffix in PACK_SUFFIXES for p in root.rglob(f"*{suffix}"))
    try:
        with concurrent.futures.ProcessPoolExecutor() as pool:
            read = list(pool.map(_one_pack, found))
    except (OSError, NotImplementedError):
        # No pool to be had — a sandbox with no shared memory, or one CPU.
        # Slower, and the same answer.
        read = [_one_pack(path) for path in found]

    packs = []
    web = []
    unreadable = []
    for kind, path, rest in read:
        if kind == "web":
            web.append(path)
        elif kind == "pack":
            packs.append(rest)
        else:
            unreadable.append({"path": path, "error": rest})
    return {
        "root": str(root),
        "packs": packs,
        "web": web,
        "unreadable": unreadable,
        "assets": sum(len(pack["assets"]) for pack in packs),
    }


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("path", type=Path,
                        help="a .ppack or .wpack, or a directory of them with --library")
    parser.add_argument("--library", action="store_true",
                        help="catalogue every in-scope pack under the directory, or the one pack")
    parser.add_argument("--asset", metavar="ID",
                        help="one asset, by the id --library gives it, as a Design")
    parser.add_argument("--probe", action="store_true",
                        help="exit 0 if it is a readable in-scope pack, 3 if not")
    arguments = parser.parse_args(argv)

    reader = find_reader()
    if reader is None:
        json.dump({"error": "The Serif reader (serif-linux) was not found. Set "
                            "PAGEDESIGNER_SERIF_LINUX to the directory that "
                            "contains serif/serifxml.py."}, sys.stdout)
        return 2
    sys.path.insert(0, str(reader))
    from serif.serifxml import SerifXMLError

    path = arguments.path.expanduser()
    if arguments.library:
        if not path.is_dir() and not path.is_file():
            print(f"{path}: not a directory or a pack", file=sys.stderr)
            return 4
        json.dump(library(path), sys.stdout)
        sys.stdout.write("\n")
        return 0

    if not path.is_file():
        json.dump({"error": f"{path} is not a file."}, sys.stdout)
        return 3

    try:
        if arguments.probe:
            if is_web(path):
                return 3
            catalogue(path)
            return 0
        if arguments.asset:
            json.dump(asset(path, arguments.asset), sys.stdout)
        else:
            json.dump(catalogue(path), sys.stdout)
    except (SerifXMLError, zipfile.BadZipFile, OSError, ElementTree.ParseError) as error:
        if not arguments.probe:
            json.dump({"error": f"{path.name} could not be read: {error}"}, sys.stdout)
        return 3
    sys.stdout.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

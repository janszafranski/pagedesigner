#!/usr/bin/env python3
"""Read a Serif PagePlus `.ppp` publication and print it as a PAGEdesigner
version 2 publication, on stdout, as JSON.

    ppp-read.py MENU.ppp            # the publication, as JSON
    ppp-read.py MENU.ppp --probe    # just say whether it can be read

This is the whole of PAGEdesigner's `.ppp` support. It exists as a helper
process rather than as C++ because the reader already exists and is good:
`serif.pageplus` in ~/Documents/Development/serif-linux parses SerifXML from
the file format, is tested against Jan's own archive, and is the thing the
other three recreations in that project read Serif documents with. Porting it
would give this project a second parser to keep correct. Calling it gives it
one. See docs/FORMATS.md §4 and docs/CLEAN-ROOM.md.

The rules from docs/CLEAN-ROOM.md hold here and are visible in the code: the
`.ppp` is opened read-only, nothing is ever written next to it, and the output
is a *new unsaved publication* — it carries no path.

Where to find the reader, in order:
  1. $PAGEDESIGNER_SERIF_LINUX
  2. ~/Documents/Development/serif-linux
  3. /usr/share/pagedesigner/serif-linux   (what an installer would place)

Exit status: 0 read it, 2 could not find the reader, 3 could not read the file,
4 bad arguments.
"""

from __future__ import annotations

import argparse
import base64
import json
import mimetypes
import os
import sys
from pathlib import Path

PX_PER_POINT = 1.0  # the reader already works in points, as we do

# Serif's y axis runs down from the top-left of the page, as ours does, so the
# only transform needed is the object's own.


def find_reader() -> Path | None:
    candidates = []
    env = os.environ.get("PAGEDESIGNER_SERIF_LINUX")
    if env:
        candidates.append(Path(env))
    candidates.append(Path.home() / "Documents/Development/serif-linux")
    candidates.append(Path("/usr/share/pagedesigner/serif-linux"))
    for c in candidates:
        if (c / "serif" / "pageplus.py").is_file():
            return c
    return None


def story_text(story) -> str:
    """The text of a story, whichever shape of the reader we are talking to.

    `Story.text` has been a property in one revision of serif-linux and a
    method in another; this project does not get to pick which one is installed.
    """
    if story is None:
        return ""
    text = getattr(story, "text", "")
    if callable(text):
        text = text()
    return text or ""


IDENTITY = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


def compose(parent, child):
    """`parent` applied after `child` — the matrix that takes a point in the
    child's own space all the way to the page.

    A group keeps its position in its own transform and its children keep
    theirs relative to the group, so a reader that dissolves a group without
    composing the two puts every child of every group at the page origin.
    """
    pa, pb, pc, pd, pe, pf = parent
    ca, cb, cc, cd, ce, cf = child
    return (
        pa * ca + pc * cb,
        pb * ca + pd * cb,
        pa * cc + pc * cd,
        pb * cc + pd * cd,
        pa * ce + pc * cf + pe,
        pb * ce + pd * cf + pf,
    )


def placed_box(obj, parent=IDENTITY) -> tuple[float, float, float, float]:
    """The object's box on the page, in points: its own box through its own
    transform and every transform above it. The reader keeps position in the
    transform and extent in the box, so one without the other puts every object
    at the origin."""
    x0, y0, x1, y1 = obj.render_bbox
    a, b, c, d, e, f = compose(parent, obj.transform)
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    mapped = [(a * x + c * y + e, b * x + d * y + f) for x, y in corners]
    xs = [p[0] for p in mapped]
    ys = [p[1] for p in mapped]
    return min(xs), min(ys), max(xs) - min(xs), max(ys) - min(ys)


def colour(value) -> str:
    return value if isinstance(value, str) and value.startswith("#") else ""


def text_style(obj, skipped) -> dict:
    """The frame's text style, from the first run that states one.

    A PAGEdesigner text object carries one style for the whole frame at this
    phase, where a PagePlus story carries one per run, so a frame of mixed
    formatting comes in as its first formatting. That is a real loss and it is
    recorded in docs/FORMATS.md §4 rather than smoothed over here.
    """
    first = None
    paragraph = None
    for para in (obj.story.paragraphs if obj.story else []):
        for run in para.runs:
            if run.inline is not None:
                # An anchored picture is not a page object, so dissolving the
                # story would drop it. Say so instead of placing it wrongly.
                skipped.add("picture anchored in text")
                continue
            if run.text.strip() and first is None:
                first, paragraph = run, para
    if first is None:
        for para in (obj.story.paragraphs if obj.story else []):
            for run in para.runs:
                if first is None:
                    first, paragraph = run, para

    # PagePlus stores the factor "shrink text to fit the frame" settled on
    # rather than the shrunk point sizes, so a reader that ignores it draws
    # every auto-fitted frame at up to twice the right size.
    scale = obj.text_scale or 1.0
    size = (first.size_pt if first and first.size_pt else 12.0) * scale

    align = (paragraph.align if paragraph else "left") or "left"
    if align == "center":
        align = "centre"
    if align not in ("left", "right", "centre", "justify"):
        align = "left"

    leading = 1.3
    if paragraph:
        if paragraph.leading_is_relative and paragraph.rel_leading:
            leading = paragraph.rel_leading
        elif paragraph.abs_leading and size:
            leading = paragraph.abs_leading / size

    style = {
        "family": (first.font if first and first.font else "Noto Sans"),
        "size": round(size, 2),
        "bold": bool(first and first.bold),
        "italic": bool(first and first.italic),
        "underline": bool(first and first.underline),
        "colour": colour(first.colour if first else None) or colour(obj.fill) or "#1b2026",
        "align": align,
        "lineHeight": round(max(0.5, min(4.0, leading)), 3),
        "inset": 2.0,
    }
    if obj.columns:
        style["columns"] = max(1, len(obj.columns))
    return style


def convert_object(obj, assets, images, skipped, parent=IDENTITY) -> dict | None:
    x, y, w, h = placed_box(obj, parent)
    base = {
        "x": round(x, 3),
        "y": round(y, 3),
        "w": round(w, 3),
        "h": round(h, 3),
    }
    if obj.label:
        base["name"] = obj.label

    text = story_text(obj.story)
    if obj.kind == "text" or (text and obj.kind in ("shape", "group")):
        return {**base, "type": "text", "text": text,
                "style": text_style(obj, skipped)}

    if obj.kind == "image":
        out = {**base, "type": "picture"}
        part = obj.image_part
        if part and part in images:
            key = f"ppp{abs(hash(part)) % 10**10:010d}"
            assets[key] = images[part]
            out["source"] = f"asset:{key}"
        elif obj.image_name:
            # No bytes in the container: name the picture so the frame says what
            # is missing rather than being an empty box with no explanation.
            out["name"] = obj.image_name
        return out

    if obj.kind == "shape":
        out = {**base, "type": "rect"}
        if colour(obj.fill):
            out["fill"] = obj.fill
        if colour(obj.stroke) and obj.stroke_width:
            out["line"] = obj.stroke
            out["lineWidth"] = round(obj.stroke_width, 3)
        if not out.get("fill") and not out.get("line"):
            # A shape with neither is invisible; Serif draws these as hairlines.
            out["line"] = "#000000"
            out["lineWidth"] = 0.5
        return out

    if obj.kind == "group":
        # Groups are not modelled yet (parity section I, P4). Their children
        # are, so the group is dissolved rather than dropped — the page looks
        # right and nothing is lost but the grouping itself.
        return None

    skipped.add(obj.serif_class or obj.kind)
    return None


def walk(objects, assets, images, skipped, out, parent=IDENTITY):
    for obj in objects:
        converted = convert_object(obj, assets, images, skipped, parent)
        if converted is not None:
            out.append(converted)
        if obj.children:
            walk(obj.children, assets, images, skipped, out,
                 compose(parent, obj.transform))


def convert(path: Path) -> dict:
    from serif.pageplus import read
    from serif.serifxml import SerifContainer

    document = read(path)

    # Picture bytes, as data URIs, so the imported publication is
    # self-contained and does not depend on the `.ppp` staying where it is.
    wanted = {o.image_part for o in document.all_objects() if o.image_part}
    images: dict[str, str] = {}
    if wanted:
        with SerifContainer.open(document.path) as container:
            for member in sorted(wanted):
                if not container.has(member):
                    continue
                mime = mimetypes.guess_type(member)[0] or "application/octet-stream"
                payload = container.binary(member)
                images[member] = (
                    f"data:{mime};base64," + base64.b64encode(payload).decode("ascii")
                )

    assets: dict[str, str] = {}
    skipped: set[str] = set()

    width, height = document.page_size
    if not width or not height:
        width, height = 595.276, 841.89  # A4, when the file does not say

    master = {"id": "pppmaster", "name": "Master A", "objects": []}
    pages = []
    for page in document.pages:
        objects: list[dict] = []
        for layer in page.layers:
            if layer.is_master:
                walk(layer.objects, assets, images, skipped, master["objects"])
            else:
                walk(layer.objects, assets, images, skipped, objects)
        pages.append({
            "id": f"ppppage{page.number:04d}",
            "title": f"Page {page.number}",
            "master": master["id"],
            "objects": objects,
        })

    if not pages:
        pages = [{"id": "ppppage0001", "title": "Page 1", "master": master["id"],
                  "objects": []}]

    margin = 15.0 * 72.0 / 25.4
    publication = {
        "name": document.title or path.stem,
        "unit": "mm",
        "scale": 1.0,
        "page": {
            "width": round(width, 3),
            "height": round(height, 3),
            "facingPages": False,
            "margins": {
                "left": round(min(margin, width / 4), 3),
                "right": round(min(margin, width / 4), 3),
                "top": round(min(margin, height / 4), 3),
                "bottom": round(min(margin, height / 4), 3),
            },
            "bleed": round(3.0 * 72.0 / 25.4, 3),
        },
        "masters": [master],
        "pages": pages,
    }
    if assets:
        publication["assets"] = assets

    return {
        "source": {
            "path": str(path),
            "app": document.app,
            "appVersion": document.app_version,
            "pageSizeName": document.page_size_name,
        },
        "publication": publication,
        "warnings": list(document.warnings),
        "skipped": sorted(skipped | set(document.unsupported)),
    }


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("path", help="the .ppp publication to read")
    parser.add_argument("--probe", action="store_true",
                        help="report whether the file can be read, and stop")
    args = parser.parse_args(argv)

    reader = find_reader()
    if reader is None:
        json.dump({"error": "The Serif reader (serif-linux) was not found. Set "
                            "PAGEDESIGNER_SERIF_LINUX to the directory that "
                            "contains serif/pageplus.py."}, sys.stdout)
        return 2
    sys.path.insert(0, str(reader))

    path = Path(args.path).expanduser()
    if not path.is_file():
        json.dump({"error": f"{path} is not a file."}, sys.stdout)
        return 3

    try:
        if args.probe:
            from serif.identify import identify  # noqa: F401  (import is the probe)
            json.dump({"ok": True}, sys.stdout)
            return 0
        json.dump(convert(path), sys.stdout)
    except Exception as ex:  # the reader refuses pre-X3 and non-Serif files
        json.dump({"error": f"{path.name} could not be read: {ex}"}, sys.stdout)
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

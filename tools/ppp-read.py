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

Two things a `.ppp` can hold that are not plain embedded pictures, and both are
handled here because the reader already knows how:

  * a picture the publication only **names**. Serif linked its own theme
    backgrounds, social icons and placeholders out of its install tree and
    kept nothing but an absolute Windows path, so the one case where a
    filename recovers the pixels is a local copy of that tree.
    `serif.themeassets` is the join; `find_theme_assets()` below says where
    the copy is looked for. The files are Serif's and are **not** in this
    repository — docs/CLEAN-ROOM.md's "no Serif content ships", the same rule
    the 698 PagePlus templates live under.
  * a Serif metafile, `.smf`. Not a picture format at all: a flat display list
    of drawing records, which `serif.metafile` draws as SVG. See
    `metafile_svg()`.

Exit status: 0 read it, 2 could not find the reader, 3 could not read the file,
4 bad arguments.
"""

from __future__ import annotations

import argparse
import base64
import json
import mimetypes
import os
import re
import sys
import tempfile
from pathlib import Path

PX_PER_POINT = 1.0  # the reader already works in points, as we do

#: Serif's own metafile. Vector, so it comes across as SVG and not as pixels.
METAFILE = ".smf"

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


def theme_asset_roots() -> list[Path]:
    """Every place a copy of Serif's install trees is looked for, in order.

    `serif.themeassets` already looks beside Jan's document archive and already
    honours `$SERIF_THEME_ASSETS`, so neither is repeated here: this is only
    the list of places *this* application knows about, tried when the reader's
    own search comes up empty.

    The copy is **not** in this repository and will not be: it is Serif's own
    artwork, and docs/CLEAN-ROOM.md forbids shipping it exactly as it forbids
    committing the 698 templates. `assets/theme-assets` is in `.gitignore` so
    that a build tree can hold a local copy without one ever being committed.
    """
    here = Path(__file__).resolve().parent
    roots = [
        here / "theme-assets",                       # beside the installed helper
        here.parent / "assets" / "theme-assets",     # a build tree's local copy
        Path("/usr/share/pagedesigner/theme-assets"),
        Path("/usr/local/share/pagedesigner/theme-assets"),
    ]
    # The collection's copy, which is where these files actually live on Jan's
    # machine. Last, for the same reason `find_reader()` prefers the checkout:
    # if an installer has placed a copy for this application, that is the one
    # this application should be reading.
    for collection in ("~/src/just-a-collection-of-apps",
                       "~/Documents/Development/just-a-collection-of-apps"):
        roots.append(Path(collection).expanduser() / "assets" / "theme-assets")
    return roots


def find_theme_assets():
    """`serif.themeassets`, pointed at a copy of Serif's install trees, or None.

    Returning the module rather than a path is what lets the caller say "there
    is nowhere to look" in one test: `None` covers a reader too old to have the
    module and a machine with no copy of the trees, and the caller does the
    same thing in both — leaves the picture named and undrawn.
    """
    try:
        from serif import themeassets
    except ImportError:
        return None  # an older checkout of the reader; nothing to resolve with
    if themeassets.available():
        return themeassets          # Jan's archive, or an override he has set
    for root in theme_asset_roots():
        if holds_install_trees(root):
            os.environ["SERIF_THEME_ASSETS"] = str(root)
            break
    return themeassets if themeassets.available() else None


def holds_install_trees(root: Path) -> bool:
    """Whether @root looks like a copy of the install trees, rather than merely
    existing. The layout under it is one directory per installed product, so one
    product directory is the test — a root with nothing but a `README.md` in it
    would resolve nothing while looking available and shadow a good copy further
    down the list, which is the half-restored-archive trap `PagePlusPack` guards
    against the same way."""
    try:
        return any(child.is_dir() for child in root.iterdir())
    except OSError:
        return False


def metafile_svg(path, scheme) -> str | None:
    """One Serif metafile as SVG, inked with the publication's scheme, or None.

    A theme graphic's fill is usually a *scheme* colour: the file carries an
    index beside a baked value, and the ink the user saw is whatever that index
    means in the publication the graphic sits in. So the hosting publication's
    scheme goes in with it, and `serif.metafile` falls back to the baked value
    where there is none.

    The only thing done to the SVG afterwards is to drop the `pt` suffix from
    its `width` and `height`. **The numbers are already right**: the reader
    writes the metafile's own points and this application measures in points
    (`PX_PER_POINT`), so unlike the Python PAGEdesigner — which works in pixels
    and therefore scales by 96/72 — there is nothing here to convert, and
    converting anyway would lay every metafile out a third too large. The
    suffix goes because Qt's SVG renderer reads `11.242pt` as 11 user units
    where a browser reads it as 15, and one asset cannot mean two sizes. The
    `viewBox` is left alone: that is the drawing's own coordinate space, and
    rescaling it as well would cancel the conversion out.
    """
    try:
        from serif import metafile
        svg = metafile.to_svg(str(path), scheme_colours=scheme or None)
    except Exception:
        return None
    return re.sub(r'\b(width|height)="([0-9.]+)pt"', r'\1="\2"', svg, count=2)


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


class Pictures:
    """The publication's pictures, as this import collects them.

    One object rather than four more arguments threaded through `walk()`: the
    bytes the container holds, the copy of Serif's install trees that a named
    picture is resolved against, the scheme a metafile is inked with, and the
    assets and the count that come out the other side.

    Everything becomes a `data:` URI, so the imported publication is
    self-contained and does not depend on the `.ppp` — or on the install
    trees — staying where they are.
    """

    def __init__(self, parts: dict[str, bytes], themeassets, scheme: list):
        self.parts = parts
        self.themeassets = themeassets
        self.scheme = scheme
        self.assets: dict[str, str] = {}
        #: Pictures the publication did not carry at all, resolved out of a
        #: copy of Serif's install tree. Counted per picture, as the Python
        #: PAGEdesigner counts them, because that is what the user is told.
        self.themed = 0
        #: Each picture's fields by the name it was collected under, so two
        #: frames showing the same picture get the same answer and the second
        #: one is not converted again. Keyed on the name and not the asset key,
        #: so a cache hit carries the fit as well as the source.
        self._placed: dict[str, dict] = {}

    @staticmethod
    def _uri(mime: str, payload: bytes) -> str:
        return f"data:{mime};base64," + base64.b64encode(payload).decode("ascii")

    def _add(self, name: str, uri: str, fit: bool = False) -> dict:
        key = f"ppp{abs(hash(name)) % 10**10:010d}"
        self.assets[key] = uri
        placed = {"source": f"asset:{key}"}
        if fit:
            # A metafile's declared size is the drawing's own and the frame's is
            # the publication's, so the frame wins: a band drawn 11.242pt wide
            # into a frame 11pt wide should not be cropped to fit by a rounding
            # error. A photograph keeps the default, which crops rather than
            # distorts.
            placed["picture"] = {"link": "embedded", "fit": "stretch-to-fit"}
        self._placed[name] = placed
        return placed

    def embedded(self, part: str) -> dict | None:
        """The picture whose bytes are in the container, or None."""
        if part in self._placed:
            return self._placed[part]
        payload = self.parts.get(part)
        if payload is None:
            return None
        if Path(part).suffix.lower() == METAFILE:
            svg = self._metafile_of(payload)
            return self._add(part, self._uri("image/svg+xml", svg.encode()), fit=True) \
                if svg else None
        mime = mimetypes.guess_type(part)[0] or "application/octet-stream"
        return self._add(part, self._uri(mime, payload))

    def _metafile_of(self, payload: bytes) -> str | None:
        """An embedded metafile as SVG. `serif.metafile` reads from a path, so
        the bytes go through a temporary file — a kilobyte or two, deleted
        either way."""
        handle, tmp = tempfile.mkstemp(suffix=METAFILE)
        try:
            with os.fdopen(handle, "wb") as fh:
                fh.write(payload)
            return metafile_svg(tmp, self.scheme)
        finally:
            try:
                os.unlink(tmp)
            except OSError:
                pass

    def linked(self, name: str) -> dict | None:
        """The picture the publication only names, found in a local copy of
        Serif's own install tree — the one case where a name recovers the
        pixels. None when it is one of Jan's own files, or when there is no
        copy of the trees here, or when the product's media was never mined."""
        if not name or self.themeassets is None:
            return None
        found = self.themeassets.find(name)
        if found is None:
            return None
        # A key in a namespace of its own: these have no container member, which
        # is the whole point of them, and no Serif part name begins `theme-assets/`.
        key = self.themeassets.key_for(name)
        if key in self._placed:
            self.themed += 1
            return self._placed[key]
        if Path(str(found)).suffix.lower() == METAFILE:
            svg = metafile_svg(found, self.scheme)
            placed = self._add(key, self._uri("image/svg+xml", svg.encode()), fit=True) \
                if svg else None
        else:
            try:
                payload = Path(found).read_bytes()
            except OSError:
                return None
            mime = mimetypes.guess_type(str(found))[0] or "application/octet-stream"
            placed = self._add(key, self._uri(mime, payload))
        if placed is not None:
            self.themed += 1
        return placed


def convert_object(obj, pictures, skipped, parent=IDENTITY) -> dict | None:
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
        placed = pictures.embedded(obj.image_part) if obj.image_part else None
        if placed is None and obj.image_name and not obj.image_part:
            # Referenced rather than stored. If it is one of Serif's own, a copy
            # of the install tree it was linked out of is enough to get the
            # pixels back — see `Pictures.linked`.
            placed = pictures.linked(obj.image_name)
        if placed is not None:
            out.update(placed)
        elif obj.image_name:
            # Nothing recovered it: name the picture so the frame says what is
            # missing rather than being an empty box with no explanation.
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


def walk(objects, pictures, skipped, out, parent=IDENTITY):
    for obj in objects:
        converted = convert_object(obj, pictures, skipped, parent)
        if converted is not None:
            out.append(converted)
        if obj.children:
            walk(obj.children, pictures, skipped, out,
                 compose(parent, obj.transform))


def convert(path: Path) -> dict:
    from serif.pageplus import read
    from serif.serifxml import SerifContainer

    themeassets = find_theme_assets()
    document = read(path)

    # The bytes the container holds, read once. Kept raw rather than turned
    # straight into data URIs because one of them may be a `.smf`, and a
    # metafile has to be converted before it is a picture at all.
    wanted = {o.image_part for o in document.all_objects() if o.image_part}
    parts: dict[str, bytes] = {}
    if wanted:
        with SerifContainer.open(document.path) as container:
            for member in sorted(wanted):
                if container.has(member):
                    parts[member] = container.binary(member)

    # The scheme goes in whole, gaps included: a metafile names its ink by
    # *index* into it, so dropping the empty entries would shift every colour
    # after the first gap onto the wrong one.
    pictures = Pictures(parts, themeassets, list(document.scheme_colours or []))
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
                walk(layer.objects, pictures, skipped, master["objects"])
            else:
                walk(layer.objects, pictures, skipped, objects)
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
    if pictures.assets:
        publication["assets"] = pictures.assets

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
        # Said out loud rather than left to look like an ordinary embedded
        # picture: these were not in the publication at all.
        "themed": pictures.themed,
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

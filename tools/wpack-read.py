#!/usr/bin/env python3
"""Read a Serif `.wpack` or `.ppack` asset pack and say what is inside it.

    wpack-read.py Footers.wpack             # one pack, as JSON
    wpack-read.py --survey DIR              # every pack under DIR, as JSON
    wpack-read.py Footers.wpack --probe     # just say whether it is a pack

`.wpack` is WebPlus's extension and `.ppack` is PagePlus's; the container is
the same, so `--survey` walks both (JAN-505 — the only packs PagePlus X8 ships
are 79 `.ppack` under `Asset Packs/`).

JAN-245 §3 asks for "the `.wpack` reader work (JAN-116, JAN-187)" to come
across from GRAPHIC, and the Asset Browser is where it would land. Before any
of it is ported, this answers the question the issue does not: **what is
actually in the packs Jan owns.**

A `.wpack` is a Zip. Inside it are
  * `document.xml` — SerifXML, `_class="AssetPack"`, with the pack's display
    name, its preview bitmap and a `SaveHistory` naming the application and
    version that wrote it;
  * one `.xml` per asset, each a SerifXML object tree;
  * `Class.List` — UTF-16LE, semicolon-separated, the set of object classes
    the pack's trees use. This is the useful one: it says in one line whether
    a pack is web artwork or vector artwork, without parsing an object tree.
  * `_bin_images/` or `images/` — the bitmaps, overwhelmingly JPEG XR.

What this tool does **not** do is translate an asset into a `Design`.
`tools/ppack-read.py` does that (JAN-532) — this one answers the question that
came first and still comes first, which is what a pack *is* before anything is
read out of it. Keeping the survey separate is what makes it able to report a
pack the reader excludes: 111 of the 120 `.wpack` and 48 of the 79 `.ppack` on
Jan's disk carry `Web*` classes, and section 3 of docs/CARRY-OVER.md excludes
the web document model.

The clean-room rules hold here as they do for `.ppp` (docs/CLEAN-ROOM.md):
the pack is opened read-only, nothing is written beside it, and no Serif
artwork is copied into this repository — the packs are Jan's licensed copies
and they stay on his disk.

There is deliberately no `ctest` case for this. The only `.wpack` corpus is
Jan's own archive, so a test over it would pass on his machine and fail
everywhere else — the fault JAN-261 exists to stop.

Exit status: 0 read it, 3 could not read the file, 4 bad arguments.
"""

from __future__ import annotations

import argparse
import json
import sys
import zipfile
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree

# A pack whose object trees use any of these is WebPlus's own: a page
# background that is a CSS rule, a navigation bar, an export cache keyed by
# URL. docs/CARRY-OVER.md §3 excludes that model, so the classes are the
# cheapest reliable test for it.
WEB_CLASSES = ("Web", "Css", "Button", "Navbar", "Hyperlink")

# The members a print publication could use, by extension.
PICTURE_SUFFIXES = (".wdp", ".jxr", ".png", ".jpg", ".jpeg", ".ico", ".smf")

# WebPlus writes `.wpack`, PagePlus writes `.ppack`; same Zip container.
PACK_SUFFIXES = (".wpack", ".ppack")


def class_list(archive: zipfile.ZipFile) -> list[str]:
    """The pack's object classes, from `Class.List`.

    The file is UTF-16LE with no BOM and the entries are separated by `;`.
    Serif prefixes some with a schema number — `0::WebBackgroundInfo` — which
    is not part of the name.
    """
    names = [n for n in archive.namelist() if n.lower().endswith(".list")]
    if not names:
        return []
    raw = archive.read(names[0]).decode("utf-16-le", "replace")
    out = []
    for entry in raw.split(";"):
        name = entry.strip().split("::")[-1].strip()
        if name:
            out.append(name)
    return sorted(set(out))


def document(archive: zipfile.ZipFile) -> tuple[str, list[str]]:
    """The pack's display name and its `SaveHistory`, from `document.xml`."""
    names = [n for n in archive.namelist() if n.lower().endswith("document.xml")]
    if not names:
        return "", []
    try:
        root = ElementTree.fromstring(archive.read(names[0]).decode("utf-8-sig", "replace"))
    except ElementTree.ParseError:
        return "", []
    name = ""
    for element in root.iter("name"):
        if element.text:
            name = element.text
            break
    history = [
        element.get("_value", "")
        for element in root.iter("_item")
        if element.get("_value")
    ]
    return name, history


def describe(path: Path) -> dict:
    """One pack, as a dictionary. Raises `zipfile.BadZipFile` if it is not one."""
    with zipfile.ZipFile(path) as archive:
        members = archive.namelist()
        classes = class_list(archive)
        name, history = document(archive)
        suffixes = Counter(Path(member).suffix.lower() for member in members)
        web = sorted(
            klass for klass in classes if klass.startswith(WEB_CLASSES)
        )
        return {
            "path": str(path),
            "name": name or path.stem,
            "writtenBy": history,
            "assets": sum(
                1
                for member in members
                if member.lower().endswith(".xml")
                and not member.lower().endswith("document.xml")
            ),
            "pictures": sum(
                count
                for suffix, count in suffixes.items()
                if suffix in PICTURE_SUFFIXES
            ),
            "jpegXr": suffixes[".wdp"] + suffixes[".jxr"],
            "members": dict(sorted(suffixes.items())),
            "classes": classes,
            "webClasses": web,
            "isWeb": bool(web),
        }


def survey(root: Path) -> dict:
    """Every pack under @a root, with the corpus totals §3.2 quotes."""
    packs = []
    unreadable = []
    found = [path for suffix in PACK_SUFFIXES for path in root.rglob(f"*{suffix}")]
    for path in sorted(found):
        try:
            packs.append(describe(path))
        except (zipfile.BadZipFile, OSError) as error:
            unreadable.append({"path": str(path), "error": str(error)})

    classes: Counter[str] = Counter()
    members: Counter[str] = Counter()
    written: Counter[str] = Counter()
    for pack in packs:
        classes.update(pack["classes"])
        members.update(pack["members"])
        for entry in pack["writtenBy"]:
            written[entry.split()[0]] += 1

    return {
        "root": str(root),
        "packs": len(packs),
        "unreadable": unreadable,
        "web": sum(1 for pack in packs if pack["isWeb"]),
        "notWeb": sorted(pack["path"] for pack in packs if not pack["isWeb"]),
        "jpegXr": sum(pack["jpegXr"] for pack in packs),
        "pictures": sum(pack["pictures"] for pack in packs),
        "assets": sum(pack["assets"] for pack in packs),
        "writtenBy": dict(written.most_common()),
        "members": dict(sorted(members.items())),
        "classes": dict(classes.most_common()),
    }


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Say what is inside a Serif .wpack/.ppack asset pack."
    )
    parser.add_argument("path", type=Path, help="a .wpack or .ppack, or a directory with --survey")
    parser.add_argument(
        "--survey",
        action="store_true",
        help="walk the directory and report every pack under it",
    )
    parser.add_argument(
        "--probe",
        action="store_true",
        help="exit 0 if it is a readable pack, 3 if it is not; print nothing",
    )
    arguments = parser.parse_args(argv)

    if arguments.survey:
        if not arguments.path.is_dir():
            print(f"{arguments.path}: not a directory", file=sys.stderr)
            return 4
        json.dump(survey(arguments.path), sys.stdout, indent=2)
        sys.stdout.write("\n")
        return 0

    try:
        pack = describe(arguments.path)
    except (zipfile.BadZipFile, OSError) as error:
        if not arguments.probe:
            print(f"{arguments.path}: {error}", file=sys.stderr)
        return 3

    if arguments.probe:
        return 0
    json.dump(pack, sys.stdout, indent=2)
    sys.stdout.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

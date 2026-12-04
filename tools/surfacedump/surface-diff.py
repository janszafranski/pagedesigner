#!/usr/bin/env python3
"""The Python PAGEdesigner's clickable surface against this build's.

    cmake --build build --target surfacedump
    QT_QPA_PLATFORM=offscreen ./build/app/surfacedump > /tmp/qt.json
    QT_QPA_PLATFORM=offscreen python3 tools/surfacedump/python-surface.py > /tmp/py.json
    python3 tools/surfacedump/surface-diff.py /tmp/py.json /tmp/qt.json

What it prints is a **candidate** list, not a verdict, and that distinction is
the whole of its honesty. Matching is by normalised label anywhere in the other
application's tree — menu-for-menu would report a hundred false gaps, because
this build follows PagePlus X8's eleven menus and the Python one has seven. A
label that does not match is then one of three things, and only a person can
say which:

  - the same command under PagePlus's name — Quit/Exit, Document Setup/
    Publication Setup, QuickShapes/Smart Shapes, Hand/Pan;
  - the same command somewhere other than a menu — Artistic Text is a tool on
    the rail here and an Insert item there;
  - something this build genuinely does not do.

So every unmatched line is printed with the three nearest things this build
*does* offer, anywhere in its menus, bars or panels, which is enough to settle
most of them by eye. The settled answers live in docs/PYTHON-GAP-AUDIT.md;
this script is how that document is kept honest when either app changes.
"""
import difflib
import json
import re
import sys


def norm(text):
    text = (text or "").lower().replace("…", "").replace("...", "").replace("&&", "&")
    return " ".join(re.sub(r"[^a-z0-9]+", " ", text).split())


def flat(items, trail=()):
    """Every entry in a menu tree, with the path that reaches it."""
    for item in items:
        path = trail + (item["label"],)
        yield path, item
        for sub in item.get("items", ()):
            yield from flat([sub], path)


def menu_entries(doc):
    out = []
    for menu in doc["menus"]:
        out += list(flat(menu["items"], (menu["menu"],)))
    return out


def corpus(doc):
    """Everywhere a command can be reached from: menus, bars, panel tabs."""
    out = []
    for path, item in menu_entries(doc):
        out.append((" > ".join(path), item["label"]))
    for bar in doc["toolbars"]:
        for label in bar["actions"] + bar.get("buttons", []):
            if label:
                out.append((f"toolbar {bar['name']}", label))
    for dock in doc["docks"]:
        for panel in dock["panels"]:
            out.append((f"panel {dock['title']}", panel))
    return out


def main(py_path, qt_path):
    py = json.load(open(py_path))
    qt = json.load(open(qt_path))

    py_items = menu_entries(py)
    qt_items = menu_entries(qt)
    qt_labels = {norm(item["label"]) for _, item in qt_items}
    qt_corpus = corpus(qt)
    qt_keys = [norm(label) for _, label in qt_corpus]

    matched, unmatched = [], []
    for path, item in py_items:
        key = norm(item["label"])
        if not key:
            continue
        (matched if key in qt_labels else unmatched).append((path, item))

    print(f"Python menu entries: {len(py_items)}   this build's: {len(qt_items)}")
    print(f"same label somewhere in both: {len(matched)}   to adjudicate: {len(unmatched)}")
    for path, item in unmatched:
        want = norm(item["label"])
        scored = []
        for (where, label), key in zip(qt_corpus, qt_keys):
            if not key:
                continue
            ratio = difflib.SequenceMatcher(None, want, key).ratio()
            wanted_words, key_words = set(want.split()), set(key.split())
            overlap = len(wanted_words & key_words) / max(1, len(wanted_words))
            scored.append((max(ratio, overlap * 0.95), label, where))
        scored.sort(reverse=True)
        shortcut = f"  [{item['shortcut']}]" if item.get("shortcut") else ""
        print(f"\n- {' > '.join(path)}{shortcut}")
        for score, label, where in scored[:3]:
            print(f"    {score:.2f}  {label}   ({where})")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])

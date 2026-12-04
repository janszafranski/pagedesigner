#!/usr/bin/env python3
"""The Python PAGEdesigner's user-facing surface, as JSON.

The other half of `surfacedump`: the same shape, read off the application Jan
actually has installed — `apps/pagecreator/pagecreator.py` from
`just-a-collection-of-apps`, at `~/.local/share/pagecreator/pagecreator.py`.
Together they produce docs/PYTHON-GAP-AUDIT.md.

    PC_SRC=~/.local/share/pagecreator/pagecreator.py \
    QT_QPA_PLATFORM=offscreen python3 tools/surfacedump/python-surface.py

Two things are worth knowing before changing it.

**It builds the window, and must not then let it run.** Every menu is built in
`MainWindow.__init__`, but `__init__` also queues `after_show()`, which opens
the Startup Assistant *modally*. One `processEvents()` and the dump never
returns — which is how this was first written, and it hung for five minutes.
There is no `processEvents()` here on purpose.

**The tool rail is not `TOOLS`.** The module-level `TOOLS` list holds thirty
entries, ten of which are in `WEB_TOOLS` and hidden in the print build ("kept
in the engine so files that already contain them still open — just not offered
as something to add"). Reporting `TOOLS` would invent ten gaps that neither
application has. The rail as built is what is reported.
"""
import importlib.util
import json
import os
import sys

SRC = os.environ.get("PC_SRC", os.path.expanduser("~/.local/share/pagecreator/pagecreator.py"))
sys.argv = [SRC]

spec = importlib.util.spec_from_file_location("pagecreator", SRC)
mod = importlib.util.module_from_spec(spec)
sys.modules["pagecreator"] = mod
spec.loader.exec_module(mod)

from PySide6.QtWidgets import (  # noqa: E402
    QApplication,
    QDockWidget,
    QTabWidget,
    QToolBar,
    QToolButton,
)

app = QApplication([])


def clean(text):
    """A label as the eye reads it — see `clean()` in surfacedump's main.cpp."""
    return (text or "").replace("&", "").split("\t")[0].strip()


def walk_menu(menu, depth=0):
    out = []
    for action in menu.actions():
        if action.isSeparator():
            continue
        entry = {
            "label": clean(action.text()),
            "shortcut": action.shortcut().toString() if not action.shortcut().isEmpty() else None,
            "checkable": action.isCheckable(),
            "enabled": action.isEnabled(),
            "visible": action.isVisible(),
        }
        sub = action.menu()
        if sub is not None and depth < 4:
            entry["items"] = walk_menu(sub, depth + 1)
        out.append(entry)
    return out


window = mod.MainWindow()
# No processEvents(): see the module docstring.

result = {
    "app": mod.APP,
    "version": getattr(mod, "VERSION", None),
    "menus": [],
    "toolbars": [],
    "docks": [],
    "tools": [],
}

for action in window.menuBar().actions():
    menu = action.menu()
    if menu is None:
        continue
    result["menus"].append({"menu": clean(action.text()), "items": walk_menu(menu)})

for bar in window.findChildren(QToolBar):
    result["toolbars"].append({
        "name": bar.windowTitle() or bar.objectName(),
        "actions": [clean(a.text()) for a in bar.actions() if not a.isSeparator()],
        "buttons": [clean(b.toolTip()) for b in bar.findChildren(QToolButton) if b.toolTip()],
    })

for dock in window.findChildren(QDockWidget):
    panels = []
    for tabs in dock.findChildren(QTabWidget):
        panels += [clean(tabs.tabText(i)) for i in range(tabs.count())]
    result["docks"].append({
        "title": dock.windowTitle(),
        "object": dock.objectName(),
        "panels": panels,
    })

# The rail as built, which is TOOLS minus WEB_TOOLS — see the module docstring.
web = getattr(mod, "WEB_TOOLS", frozenset())
for tool in getattr(mod, "TOOLS", []):
    if tool and tool[0] and tool[0] not in web:
        result["tools"].append({"id": tool[0], "label": clean(tool[1]) if len(tool) > 1 else None})

json.dump(result, sys.stdout, indent=1)

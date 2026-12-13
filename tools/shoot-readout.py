#!/usr/bin/env python3
"""Photograph the readout mid-drag, on Jan's own session: the size of a box
being sized, and (JAN-415) the position of one being moved.

JAN-369. The native PAGEdesigner's half of JAN-355, which did this for the
`just a...` collection's Python apps and said why a `QWidget::grab()` is not
the same thing:

    There is no display in an agent run, so these are `QWidget.grab()` renders
    on Qt's offscreen platform -- exact in shape and colour, but not a
    photograph of his session.

This one is a photograph. `shootreadout` -- the `pagedesigner-core` tool beside
this script -- is started on Jan's live Hyprland through the real Wayland
socket, with his own colour scheme and his own fonts; it posts a real press and
a run of real moves to the canvas and then *does not release*; and `grim`
captures the window off the compositor. So what comes out has been through the
whole stack: Hyprland, the Wayland buffer, his fonts, his palette, his display
scale.

    tools/shoot-readout.py                      # the frame drag, both readouts
    tools/shoot-readout.py --tool pointer       # the marquee instead
    tools/shoot-readout.py --mode move          # just the position readout
    tools/shoot-readout.py --out DIR --build DIR

Two things this cannot do, both of which the collection's copy ran into first.

**It cannot place the window.** Hyprland tiles a new window into whatever slot
the workspace has free and ignores `resize()`, and 0.56 refuses a float rule
from `hyprctl keyword`. Resizing Jan's layout out from under him to get a
prettier screenshot is not a trade worth making, so the drag is sized against
the canvas the window actually got, and `shootreadout` refuses rather than
photographing a box with no room beside it for a label.

**It finds its window by pid, not by title or class.** Jan has his own
PAGEdesigner open while this runs. Grabbing one of his would be both wrong and
rude, and the title is no help because the window renames itself to the
publication a moment after it maps.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

#: The two readouts the one widget draws: the size of a box being sized
#: (JAN-369) and the position of one being moved (JAN-415). A move is two
#: gestures — the box has to be drawn and released before there is anything to
#: pick up — and `shootreadout` performs both of them.
MODES = ("sizing", "move")


def hypr_env() -> dict:
    """Jan's live session: the Wayland socket and the Hyprland instance whose
    control socket actually answers. There is more than one signature left in
    the runtime directory -- the dead ones are previous logins."""
    env = dict(os.environ)
    env["XDG_RUNTIME_DIR"] = "/run/user/1000"
    env["WAYLAND_DISPLAY"] = "wayland-1"
    env["QT_QPA_PLATFORM"] = "wayland;xcb"
    base = Path("/run/user/1000/hypr")
    if not base.is_dir():
        raise SystemExit("no Hyprland runtime directory at /run/user/1000/hypr")
    for sig in sorted(base.iterdir(), key=lambda p: p.stat().st_mtime, reverse=True):
        probe = subprocess.run(
            ["hyprctl", "-i", sig.name, "version"],
            capture_output=True,
            env={**env, "HYPRLAND_INSTANCE_SIGNATURE": sig.name},
        )
        if probe.returncode == 0:
            env["HYPRLAND_INSTANCE_SIGNATURE"] = sig.name
            return env
    raise SystemExit("no live Hyprland instance answered on /run/user/1000/hypr")


def window_geometry(env: dict, pid: int) -> str | None:
    """The `grim -g` geometry of the window this run put up, found by its
    process id."""
    out = subprocess.run(["hyprctl", "clients", "-j"], capture_output=True, text=True, env=env)
    for c in json.loads(out.stdout or "[]"):
        if c.get("pid") == pid:
            x, y = c["at"]
            w, h = c["size"]
            return f"{x},{y} {w}x{h}"
    return None


def shoot(binary: Path, tool: str, box: str, mode: str, out: Path, env: dict) -> int:
    proc = subprocess.Popen(
        [str(binary), "--tool", tool, "--box", box, "--mode", mode, "--hold", "45"],
        env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    try:
        geom = None
        for _ in range(60):  # up to 30s for the window to map
            time.sleep(0.5)
            if proc.poll() is not None:
                tail = (proc.stderr.read() or "").strip()[-400:]
                print(f"the app exited before it drew ({tail})", file=sys.stderr)
                return 1
            geom = window_geometry(env, proc.pid)
            if geom:
                break
        if not geom:
            print(f"no window of pid {proc.pid} appeared on the session", file=sys.stderr)
            return 1
        # The drag is posted 2.5s after the window maps, and the canvas has to
        # repaint and the compositor has to commit the new buffer before there
        # is anything to photograph. A move is two gestures rather than one, so
        # it gets longer.
        time.sleep(6.0 if mode == "sizing" else 8.0)
        caption = ""
        if proc.poll() is not None:
            tail = (proc.stderr.read() or "").strip()[-400:]
            print(f"the drag was not held ({tail})", file=sys.stderr)
            return 1
        geom = window_geometry(env, proc.pid) or geom
        grab = subprocess.run(["grim", "-g", geom, str(out)], capture_output=True,
                              text=True, env=env)
        if grab.returncode != 0:
            print(f"grim failed -- {grab.stderr.strip()}", file=sys.stderr)
            return 1
        print(f"{out}  ({geom})")
        if caption:
            print(caption)
        return 0
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
        # Said after the window is down, because the tool prints its caption
        # the moment the drag lands and that is the line that proves it did.
        rest = (proc.stdout.read() or "").strip() if proc.stdout else ""
        for line in rest.splitlines():
            if line.startswith("HELD"):
                print("  " + line.replace("\t", "  "))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--tool", default="frame-text",
                    help="the tool to drag with; \"pointer\" marquees instead")
    ap.add_argument("--box", default="220x150", help="the box to drag out, WxH")
    ap.add_argument("--mode", choices=MODES, help="shoot one of the two readouts")
    ap.add_argument("--build", default=str(ROOT / "build"), help="the build tree")
    ap.add_argument("--out", default="/tmp/jan415",
                    help="the directory the PNGs go in")
    args = ap.parse_args()

    binary = Path(args.build) / "app" / "shootreadout"
    if not binary.exists():
        print(f"{binary} is not built -- cmake --build {args.build} --target shootreadout",
              file=sys.stderr)
        return 1
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    env = hypr_env()
    bad = 0
    for mode in ([args.mode] if args.mode else list(MODES)):
        out = out_dir / f"pagedesigner-{mode}-readout.png"
        bad += shoot(binary, args.tool, args.box, mode, out, env)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

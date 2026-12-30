#!/usr/bin/env bash
# howto-shots.sh — take every How To panel picture again (JAN-998).
#
#   tools/howto-shots.sh [--bin PATH] [--out DIR]
#
#   --bin PATH   the binary to photograph. Default: build/app/pagedesigner.
#   --out DIR    where the PNGs go. Default: assets/howto/, which is what the
#                build compiles in. The User Guide's pictures of the window go
#                to assets/guide/ whatever this says.
#
# Each picture is a crop of the real window — a menu open on an item, a tool
# on the rail, a panel, a dialog — with the thing to click ringed in the
# theme's highlight colour, taken once with PAGEDESIGNER_THEME=light and once
# with dark. The list of what to photograph is the topics' own, in
# app/src/asset/HowTo.cpp; the staging is app/src/ui/HowToShots.cpp.
#
# When the application changes, run this, rebuild, and commit what changed
# under assets/howto/. `tst_assets` fails while a topic has no picture, and
# `tst_window`'s HowToRow fails while a topic names something the window can
# no longer stage.
#
# The offscreen screen is 1920x1440 (tools/howto-shots-screen.json) rather
# than Qt's default 800x600, which is shorter than the Text menu: a menu taller
# than its screen wraps into a second column, and that is not the menu anybody
# sees. 1440 tall since JAN-1010, which is Jan's screen and the height the
# window is shot at, so a Studio group's edge tabs stand whole in the picture.
#
# At device pixel ratio 2 since JAN-1121: the screen is 3840x2880 device pixels
# and QT_SCALE_FACTOR=2 lays the same 1920x1440 out on it at two pixels to one
# (Qt's offscreen platform has no per-screen ratio of its own — a "dpr" key in
# the screen file is not read), so every picture is twice the pixels of what
# the panel shows and prints at 300 PPI in the book. Asset::kHowToShotRatio is the other half of that bargain: the panel
# divides by it, so on screen nothing is bigger than before.
#
# The run is offscreen and in a throwaway HOME, so it never puts a window on
# a screen anybody is looking at and never reads or writes anybody's settings:
# PAGEDESIGNER_THEME pins the theme for the run without writing it back to the
# shared theme file the other applications read.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bin="$root/build/app/pagedesigner"
out="$root/assets/howto"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --bin) bin="$2"; shift 2 ;;
        --out) out="$2"; shift 2 ;;
        -h|--help) sed -n '2,24p' "$0"; exit 0 ;;
        *) echo "howto-shots.sh: unknown argument $1" >&2; exit 2 ;;
    esac
done

[[ -x "$bin" ]] || { echo "howto-shots.sh: no binary at $bin — build first" >&2; exit 1; }

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT
mkdir -p -m 700 "$scratch/run"

# Taken into a fresh directory and only then moved over the old set, so a run
# that fails half way leaves the committed pictures as they were, and a shot
# that was taken out of the topics does not linger.
for mode in light dark; do
    env -i PATH="$PATH" HOME="$scratch/home" \
        XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data" \
        XDG_CACHE_HOME="$scratch/cache" XDG_RUNTIME_DIR="$scratch/run" \
        QT_QPA_PLATFORM="offscreen:configfile=$root/tools/howto-shots-screen.json" \
        QT_SCALE_FACTOR=2 PAGEDESIGNER_THEME="$mode" LANG=en_GB.UTF-8 \
        "$bin" --howto-shots "$scratch/shots" >/dev/null
done

count=$(find "$scratch/shots" -maxdepth 1 -name '*.png' | wc -l)
mkdir -p "$out"
find "$out" -maxdepth 1 -name '*.png' -delete
cp "$scratch/shots/"*.png "$out/"
echo "howto-shots.sh: $count pictures in $out"

# The User Guide's labelled picture of the window and its close-ups
# (JAN-1121), taken in the light run. Not compiled in — tools/guidegen reads
# them from here — so they are beside the How To set and not in it.
guide="$root/assets/guide"
mkdir -p "$guide"
find "$guide" -maxdepth 1 -name 'window*.png' -delete
cp "$scratch/shots/guide/"*.png "$guide/"
echo "howto-shots.sh: $(find "$scratch/shots/guide" -name '*.png' | wc -l) pictures in $guide — rebuild the guides: cmake --build build --target guides"

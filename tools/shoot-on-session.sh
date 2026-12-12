#!/usr/bin/env bash
# shoot-on-session.sh — run the window on Jan's live Hyprland and photograph
# it, without putting anything on a screen he is looking at.
#
#   tools/shoot-on-session.sh <out.png> [--bin PATH] [--config DIR] [--cases]
#
#   --bin PATH     which binary to photograph. Default: the INSTALLED one in
#                  the session's bin directory — the point of this script is
#                  usually to prove what Jan is actually running, not what the
#                  build tree holds.
#   --config DIR   XDG_CONFIG_HOME for the launched application, so a fixture
#                  layout can be restored without touching his real settings.
#   --cases        run the in-window placement cases here first, under the real
#                  wayland plugin rather than `offscreen`.
#
# Why this exists
# ---------------
# `QT_QPA_PLATFORM=offscreen` cannot refuse a window position, so it cannot
# answer "where did this end up on a desktop". JAN-269 is what that cost on the
# GRAPHICartist side: a detach/re-dock box ticked on a case that could not
# fail, while on Jan's Hyprland the torn-off panel landed wherever the
# compositor put it and could not be dragged. JAN-333 is the same three faults
# found again here, and this is the venue they have to be checked in.
#
# The only honest venue for a placement claim is a real compositor, and the
# only one available on this machine is his live session: a nested Hyprland
# cannot start (aquamarine: "Could not take control of session: Device or
# resource busy") and weston/cage/sway are not installed. So this opens a
# *headless* output, moves focus there, reads the focus back, and only then
# launches.
#
# This is a port of `graphicartist/tools/shoot-on-session.sh` and deliberately
# keeps its three hard-won facts about his session:
#
# 1. An agent run inherits NONE of the session environment: no WAYLAND_DISPLAY,
#    no XDG_RUNTIME_DIR, no HYPRLAND_INSTANCE_SIGNATURE. And /run/user/1000/hypr
#    holds a dozen stale instance directories from earlier boots, so the
#    signature has to be found by asking each socket which one answers.
#
# 2. His config uses the LUA parser. Both of these fail, and the first fails
#    *quietly* if nobody reads the exit code:
#
#        hyprctl keyword monitor ...       -> "keyword can't work with
#                                              non-legacy parsers. Use eval."
#        hyprctl dispatch focusmonitor X   -> "')' expected near 'X'"
#
#    The working form is Lua:  hyprctl dispatch "hl.dsp.focus{monitor='X'}"
#
# 3. So focus is READ BACK before anything launches, and the script exits 3
#    rather than open a window on his monitor. That check is there because an
#    earlier JAN-269 run believed it had moved focus and instead put test
#    windows in front of him for twelve seconds.
set -euo pipefail

OUT=""
CFG=""
SUITE=""
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# $HOME in an agent run is a sandbox, not /home/jan. JAN-78 is the five
# installers that got this wrong; `tools/session-paths.sh` is this project's
# answer to it, so use it rather than guessing at ~/.local/bin.
# shellcheck source=tools/session-paths.sh
. "$here/tools/session-paths.sh"
pd_resolve_session_paths "$here"
BIN="$XDGS_BIN_DIR/pagedesigner"
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CFG="$2"; shift 2 ;;
        --bin)    BIN="$2"; shift 2 ;;
        --cases)  SUITE="$here/build/app/tests/tst_window"; shift ;;
        -h|--help) sed -n '2,14p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) OUT="$1"; shift ;;
    esac
done
[ -n "$OUT" ] || { echo "usage: shoot-on-session.sh <out.png> [--bin PATH] [--config DIR] [--cases]" >&2; exit 2; }
[ -x "$BIN" ] || { echo "no such binary: $BIN" >&2; exit 2; }
command -v grim >/dev/null || { echo "grim is not installed; no way to capture the output" >&2; exit 2; }

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-1}"
unset DISPLAY

if [ -z "${HYPRLAND_INSTANCE_SIGNATURE-}" ]; then
    for s in "$XDG_RUNTIME_DIR"/hypr/*/; do
        sig=$(basename "$s")
        if HYPRLAND_INSTANCE_SIGNATURE=$sig hyprctl -j monitors >/dev/null 2>&1; then
            export HYPRLAND_INSTANCE_SIGNATURE=$sig
            break
        fi
    done
fi
[ -n "${HYPRLAND_INSTANCE_SIGNATURE-}" ] || { echo "no live Hyprland socket answered" >&2; exit 4; }
echo "hyprland instance: $HYPRLAND_INSTANCE_SIGNATURE"

j() { hyprctl -j "$@"; }
pick() { python3 -c "import json,sys;print(json.load(sys.stdin)$1)"; }
lua() { hyprctl dispatch "$1"; }
# The count is the assertion JAN-269 and JAN-333 are both about: a float lives
# INSIDE the window, so three of them still means one toplevel, not four.
tops() {
    j clients | python3 -c \
        'import json,sys;print(sum(1 for c in json.load(sys.stdin) if c["class"]=="pagedesigner"))'
}

# The whole of "did I leave his desktop as I found it", in one line.
snapshot() {
    printf 'monitors=%s workspaces=%s clients=%s focus=%s/%s' \
        "$(j monitors   | pick '.__len__()')" \
        "$(j workspaces | pick '.__len__()')" \
        "$(j clients    | pick '.__len__()')" \
        "$(j activeworkspace | pick '["monitor"]')" \
        "$(j activeworkspace | pick '["id"]')"
}

home_mon=$(j activeworkspace | pick '["monitor"]')
home_ws=$(j activeworkspace  | pick '["id"]')
echo "before: $(snapshot)"

hyprctl output create headless >/dev/null
sleep 1
HL=$(j monitors | python3 -c \
    'import json,sys;print([m["name"] for m in json.load(sys.stdin) if m["name"].startswith("HEADLESS")][-1])')
echo "virtual output: $HL"

cleanup() {
    [ -n "${APP_PID:-}" ] && kill "$APP_PID" 2>/dev/null || true
    sleep 1
    hyprctl output remove "$HL" >/dev/null 2>&1 || true
    sleep 1
    lua "hl.dsp.focus{monitor='$home_mon'}" >/dev/null 2>&1 || true
    lua "hl.dsp.focus{workspace=$home_ws}"  >/dev/null 2>&1 || true
    echo "after:  $(snapshot)"
}
trap cleanup EXIT

lua "hl.dsp.focus{monitor='$HL'}" >/dev/null
sleep 1
mon=$(j activeworkspace | pick '["monitor"]')
echo "readback: focus is $mon"
if [ "$mon" != "$HL" ]; then
    echo "REFUSING TO LAUNCH: focus is on $mon, not the virtual output $HL." >&2
    echo "Nothing was opened on Jan's screen." >&2
    exit 3
fi

if [ -n "$SUITE" ]; then
    # Every in-window placement case, not just the Studio's. The welcome screen
    # joined the list on JAN-452: it hit the same wall as §12.1's float and is
    # fixed the same way, so it has to be checked in the same venue — under
    # `offscreen` a surface that wrongly became a toplevel would still report
    # the geometry it asked for and the case would pass.
    # Each case is bounded, and a case that fails does NOT abort the run. Two
    # reasons, both learned here. A GUI case on a real compositor can wait for
    # something no one is going to do — the first JAN-452 run on this script
    # sat for 300 s and was killed holding the machine-wide build lock. And
    # under `set -e` a single red case exits before `grim` ever runs, so the
    # one artefact Jan can actually look at is lost to a test result he could
    # have read underneath it.
    for case_name in aStudioGroupHasAnEdgeAChevronAndAnInWindowFloat \
                     theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut; do
        echo "=== $case_name under QT_QPA_PLATFORM=wayland, on $HL"
        rc=0
        QT_QPA_PLATFORM=wayland timeout "${CASE_TIMEOUT:-90}" "$SUITE" "$case_name" || rc=$?
        [ "$rc" -eq 0 ] || echo "=== $case_name exit=$rc (124 = timed out)"
    done
fi

echo "=== $BIN${CFG:+, XDG_CONFIG_HOME=$CFG}"
# The application's own output goes beside the shot rather than to /dev/null.
# A screenshot shows where a thing ended up but never why, and on JAN-452 the
# why was a qWarning this script was throwing away.
echo "=== app log: $OUT.log"
env ${CFG:+XDG_CONFIG_HOME="$CFG"} QT_QPA_PLATFORM=wayland "$BIN" >"$OUT.log" 2>&1 &
APP_PID=$!
for _ in $(seq 1 60); do
    sleep 0.5
    [ "$(tops)" -ge 1 ] && break
done
sleep 4
echo "toplevels of class pagedesigner: $(tops)"
grim -o "$HL" "$OUT"
echo "wrote $OUT"

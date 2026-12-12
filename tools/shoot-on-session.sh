#!/usr/bin/env bash
# shoot-on-session.sh — run the window on Jan's live Hyprland and photograph
# it, without putting anything on a screen he is looking at.
#
#   tools/shoot-on-session.sh <out.png> [--bin PATH] [--config DIR|--safe-config]
#                             [--click X,Y] [--cases]
#
#   --bin PATH     which binary to photograph. Default: the INSTALLED one in
#                  the session's bin directory — the point of this script is
#                  usually to prove what Jan is actually running, not what the
#                  build tree holds.
#   --config DIR   XDG_CONFIG_HOME for the launched application, so a fixture
#                  layout can be restored without touching his real settings.
#   --safe-config  build that directory from his own, as a symlink farm with a
#                  sanitised `PAGEdesigner.conf`. This is what you want: it
#                  keeps his theme and drops the saved geometry, which is the
#                  only reason the window can land on his monitor. See below.
#   --click X,Y    click the left button at X,Y in the WINDOW's own coordinates
#                  before shooting; repeatable, applied in order. Added on
#                  JAN-504, which asks for a shot of a Studio block moved to
#                  the left column — a state no launch arrives in, because the
#                  only thing that produces it is a press on a button. Without
#                  this the acceptance shot cannot be taken at all.
#   --cases        run the in-window placement cases here first, under the real
#                  wayland plugin rather than `offscreen`.
#
# The application is launched with the SESSION's `$HOME` and XDG roots, which
# the resolver below supplies. Anything less is a photograph of a desktop that
# does not exist — see the launch for the whole of that fault.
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

# Qt's default handler writes to journald when it finds a journal socket, so
# redirecting the application's stderr captures an EMPTY file and the thing you
# redirected it for is in Jan's journal under his own HOME. Measured on JAN-452:
# two shots whose `$OUT.log` came back 0 bytes, and a third that explained the
# bug only because this was forced by hand. Force it here instead.
#
# Not `QT_LOGGING_TO_CONSOLE`: that is the name the JAN-452 run used, and Qt
# answers it with `Environment variable QT_LOGGING_TO_CONSOLE is deprecated,
# use QT_ASSUME_STDERR_HAS_CONSOLE and/or QT_FORCE_STDERR_LOGGING instead`.
# Exported once so it covers the `--cases` run as well as the shot: a case's
# PASS/FAIL comes from QTest on stdout, but a qWarning from the placement code
# under test goes the same journald way.
export QT_FORCE_STDERR_LOGGING=1

OUT=""
CFG=""
SAFE_CFG=""
SUITE=""
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# $HOME in an agent run is a sandbox, not /home/jan. JAN-78 is the five
# installers that got this wrong; `tools/session-paths.sh` is this project's
# answer to it, so use it rather than guessing at ~/.local/bin.
# shellcheck source=tools/session-paths.sh
. "$here/tools/session-paths.sh"
pd_resolve_session_paths "$here"
BIN="$XDGS_BIN_DIR/pagedesigner"
CLICKS=()
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CFG="$2"; shift 2 ;;
        --safe-config) SAFE_CFG=1; shift ;;
        --bin)    BIN="$2"; shift 2 ;;
        --click)  CLICKS+=("$2"); shift 2 ;;
        --cases)  SUITE="$here/build/app/tests/tst_window"; shift ;;
        -h|--help) sed -n '2,21p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) OUT="$1"; shift ;;
    esac
done
[ -n "$OUT" ] || { echo "usage: shoot-on-session.sh <out.png> [--bin PATH] [--config DIR|--safe-config] [--click X,Y] [--cases]" >&2; exit 2; }
[ -x "$BIN" ] || { echo "no such binary: $BIN" >&2; exit 2; }
command -v grim >/dev/null || { echo "grim is not installed; no way to capture the output" >&2; exit 2; }
if [ ${#CLICKS[@]} -gt 0 ]; then
    # uinput, so the pointer really moves and the click really lands — there is
    # no per-window input injection on Wayland, which is the whole reason this
    # needs a daemon. `ydotoold` runs in Jan's session; it is not something
    # this script may start.
    command -v ydotool >/dev/null || { echo "--click needs ydotool, which is not installed" >&2; exit 2; }
fi

SHOT_TMP=$(mktemp -d "${TMPDIR:-/tmp}/shoot-on-session.XXXXXX")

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

# The same count, and the monitor, for OUR window alone.
#
# Matching on the class was wrong and it failed closed, which is the only
# reason it was survivable: Jan opens the application himself, and when his own
# window is up `tops()` is already 1 before this script has launched anything —
# so the wait below returns immediately and the monitor check then reads HIS
# window, decides it is on HDMI-A-2, and refuses to shoot a window of ours that
# is sitting correctly on the headless output. Measured on JAN-361 at 23:25,
# with his 22:25 window open.
#
# `$APP_PID` is the launched process, so this is the window we are responsible
# for and the only one we may photograph or send input to.
ours() {
    j clients | python3 -c \
        "import json,sys
print(next((str(c['monitor']) for c in json.load(sys.stdin)
            if c['class']=='pagedesigner' and c.get('pid')==$1), ''))"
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
    rm -rf "$SHOT_TMP"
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

#  * HOME and the XDG roots are the session's, not this run's. This was the
#    fault that made every shot from this script evidence about a desktop that
#    does not exist: the launch named `XDG_CONFIG_HOME` and nothing else, so the
#    application inherited the agent sandbox's `$HOME` — where there is no
#    `gtk.css`, no `kdeglobals` and no `justapps/theme.json` — and `DesktopTheme`
#    fell all the way through to Fusion grey. A shot of that is not a shot of
#    Jan's scheme, and one was read as "greyed because the window has no focus".
#    The resolver above already knows the right answers and was only being asked
#    for the binary's directory.
#  * JUSTA_THEME_FILE is a *copy* of his. The mode is read from his real one, so
#    Auto resolves the way his own launch resolves it, but a run that touched the
#    Appearance control cannot leave its choice as the collection's.
# `--safe-config` builds the config root the window-monitor check below wants,
# so a caller does not have to find out about the geometry restore by putting a
# window on Jan's screen. His own config directory is 547 MB, so this is a
# symlink farm over it with ONE real file: a copy of `PAGEdesigner.conf` with
# `geometry` and `state` dropped. That way
#
#   * the theme is still his — `kdeglobals`, `gtk-4.0/gtk.css`, `darklyrc` and
#     fontconfig are all read through the links, so the window is painted and
#     typeset exactly as his own launch paints it;
#   * the window opens where the compositor puts it, which is the output we
#     asked for, because there is no saved geometry to restore;
#   * Qt's write on exit lands on the copy, so a run that collapsed or floated
#     a panel cannot leave its layout as the one Jan opens tomorrow.
if [ -n "$SAFE_CFG" ] && [ -z "$CFG" ]; then
    CFG="$SHOT_TMP/config"
    mkdir -p "$CFG"
    for entry in "$XDGS_CONFIG_HOME"/*; do
        [ -e "$entry" ] || continue
        ln -s "$entry" "$CFG/$(basename "$entry")"
    done
    rm -f "$CFG/justapagecreator"
    mkdir -p "$CFG/justapagecreator"
    if [ -r "$XDGS_CONFIG_HOME/justapagecreator/PAGEdesigner.conf" ]; then
        grep -v '^\(geometry\|state\)=' \
            "$XDGS_CONFIG_HOME/justapagecreator/PAGEdesigner.conf" \
            > "$CFG/justapagecreator/PAGEdesigner.conf"
    fi
    echo "safe config: $CFG (geometry and state dropped; his own file untouched)"
fi

# The application's own output goes beside the shot rather than to /dev/null.
# A screenshot shows where a thing ended up but never why, and on JAN-452 the
# why was a qWarning this script was throwing away. This redirect only catches
# it because QT_FORCE_STDERR_LOGGING is exported at the top of the file — on its
# own it collects an empty file. Do not drop one without the other.
echo "=== app log: $OUT.log"
echo "=== $BIN, HOME=$XDGS_HOME, XDG_CONFIG_HOME=${CFG:-$XDGS_CONFIG_HOME}"
cp -f "$XDGS_DATA_HOME/justapps/theme.json" "$SHOT_TMP/theme.json" 2>/dev/null || true
env HOME="$XDGS_HOME" \
    XDG_CONFIG_HOME="${CFG:-$XDGS_CONFIG_HOME}" \
    XDG_DATA_HOME="$XDGS_DATA_HOME" \
    XDG_STATE_HOME="$XDGS_STATE_HOME" \
    JUSTA_THEME_FILE="$SHOT_TMP/theme.json" \
    QT_QPA_PLATFORM=wayland "$BIN" >"$OUT.log" 2>&1 &
APP_PID=$!
# Waiting on OUR window and not on the count, so that a window Jan already has
# open does not satisfy the wait before ours exists — see `ours`.
for _ in $(seq 1 60); do
    sleep 0.5
    [ -n "$(ours "$APP_PID")" ] && break
done
sleep 4
echo "toplevels of class pagedesigner: $(tops) (ours is pid $APP_PID)"

# The focus check above is not enough on its own, and this is the one that is
# actually load-bearing. `MainWindow` calls `restoreGeometry()` with the
# `geometry` ByteArray out of `PAGEdesigner.conf`, which holds an ABSOLUTE
# position on `HDMI-A-2` — so Qt's saved geometry outranks the compositor's
# "open on the focused output" and the window appears in the middle of Jan's
# desktop with the focus still correctly on the headless one. Measured: 1686x1428
# at 1748,6 while `activeworkspace` reported the virtual output. It was on his
# screen for about five seconds.
#
# So the *window's own* monitor is read back, not the focus, and the shot is
# abandoned rather than taken. `--config` with a sanitised copy is how a caller
# avoids the geometry restore in the first place; this is the check that catches
# it when they have not.
win_mon=$(ours "$APP_PID")
[ -n "$win_mon" ] || win_mon=-1
hl_id=$(j monitors | python3 -c \
    "import json,sys;print(next((m['id'] for m in json.load(sys.stdin) if m['name']=='$HL'),-2))")
if [ "$win_mon" != "$hl_id" ]; then
    echo "REFUSING TO SHOOT: the window is on monitor $win_mon, not $HL (id $hl_id)." >&2
    echo "Its saved geometry put it on Jan's screen. Re-run with --config pointing" >&2
    echo "at a copy of PAGEdesigner.conf that has no 'geometry=' line." >&2
    exit 5
fi
echo "window is on $HL (monitor id $win_mon)"

# --- the clicks, if any (JAN-504) -------------------------------------------
#
# `ydotool` writes to uinput, so a click is global: it lands wherever the
# pointer is, in the compositor's own coordinate space, with no way to address a
# window. That is the same class of hazard the two refusals above exist for, and
# it is answered the same way — every point is translated out of the window's
# coordinates and then checked to be inside the headless output's rectangle
# before anything is pressed. A `--click` whose arithmetic came out over one of
# Jan's monitors would click one of HIS windows, so it is refused rather than
# clamped: an off-by-a-dock-width is a bug in the caller, and silently moving
# the press somewhere that happens to be safe would hide it and photograph the
# wrong thing.
if [ ${#CLICKS[@]} -gt 0 ]; then
    [ -S "${YDOTOOL_SOCKET:-$XDG_RUNTIME_DIR/.ydotool_socket}" ] || {
        echo "--click needs ydotoold; no socket at ${YDOTOOL_SOCKET:-$XDG_RUNTIME_DIR/.ydotool_socket}" >&2
        exit 6
    }
    read -r win_x win_y < <(j clients | python3 -c \
        "import json,sys
c=next(c for c in json.load(sys.stdin)
       if c['class']=='pagedesigner' and c.get('pid')==$APP_PID)
print(c['at'][0], c['at'][1])")
    read -r hl_x hl_y hl_w hl_h < <(j monitors | python3 -c \
        "import json,sys
m=next(m for m in json.load(sys.stdin) if m['name']=='$HL')
print(m['x'], m['y'], m['width'], m['height'])")
    echo "window at $win_x,$win_y; $HL is ${hl_w}x${hl_h} at $hl_x,$hl_y"
    for spot in "${CLICKS[@]}"; do
        gx=$(( win_x + ${spot%,*} ))
        gy=$(( win_y + ${spot#*,} ))
        if [ "$gx" -lt "$hl_x" ] || [ "$gy" -lt "$hl_y" ] \
           || [ "$gx" -ge $(( hl_x + hl_w )) ] || [ "$gy" -ge $(( hl_y + hl_h )) ]; then
            echo "REFUSING TO CLICK: window point $spot is $gx,$gy, which is outside" >&2
            echo "$HL (${hl_w}x${hl_h} at $hl_x,$hl_y) — that press would land on Jan's desktop." >&2
            exit 6
        fi
        echo "click $spot -> $gx,$gy"
        ydotool mousemove --absolute -x "$gx" -y "$gy"
        sleep 0.4
        # 0xC0 is ydotool's "left button down then up".
        ydotool click 0xC0
        sleep 1
    done
fi

grim -o "$HL" "$OUT"
echo "wrote $OUT"

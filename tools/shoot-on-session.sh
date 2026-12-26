#!/usr/bin/env bash
# shoot-on-session.sh — run the window on Jan's live Hyprland and photograph
# it, without putting anything on a screen he is looking at.
#
#   tools/shoot-on-session.sh <out.png> [--bin PATH] [--config DIR|--safe-config]
#                             [--mode light|dark|auto] [--click X,Y] [--right-click X,Y] [--cases]
#                             [--suite NAME] [-- ARG...]
#
#   --bin PATH     which binary to photograph. Default: the INSTALLED one in
#                  the session's bin directory — the point of this script is
#                  usually to prove what Jan is actually running, not what the
#                  build tree holds.
#   --config DIR   XDG_CONFIG_HOME for the launched application, so a fixture
#                  layout can be restored without touching his real settings.
#   --safe-config  build that directory from his own, as a symlink farm with a
#                  sanitised `PAGEdesigner.conf`, plus a data root whose only
#                  shadowed directory is the recovery one. This is what you
#                  want: it keeps his theme and his asset packs, drops the
#                  saved geometry — the only reason the window can land on his
#                  monitor — and keeps the kill at the end of this script out
#                  of his own files. See below.
#   --mode M       which Appearance arm to photograph — `light`, `dark` or
#                  `auto` (View ▸ Appearance ▸ Follow desktop). Sets
#                  `PAGEDESIGNER_THEME`, which `DesktopTheme::mode()` reads
#                  before anything else and which calls
#                  `SuiteTheme::pinForThisRun()`, so the launch cannot write
#                  its arm back to `~/.local/share/justapps/theme.json` —
#                  the one file seven other applications read. Without this
#                  the only way to a non-default arm was `--click` on the bar
#                  toggle, and that is not reliable: the window's width varies
#                  between launches, so a fixed coordinate misses, and a miss
#                  produces a shot that looks fine and is of the arm you
#                  already had. Two JAN-773 attempts to reach Light that way
#                  both failed and the Light shot was written off as
#                  untakeable (JAN-860).
#   --click X,Y    click the left button at X,Y in the WINDOW's own coordinates
#                  before shooting; repeatable, applied in order. Added on
#                  JAN-504, which asks for a shot of a Studio block moved to
#                  the left column — a state no launch arrives in, because the
#                  only thing that produces it is a press on a button. Without
#                  this the acceptance shot cannot be taken at all.
#
#                  Three things about `ydotool` had to be found by measuring,
#                  and each of them produced a shot that looked fine and was
#                  of a window nothing had been pressed in — so read the
#                  comments at the clicks before changing any of it: the
#                  absolute coordinates are not pixels, the default press has
#                  no duration, and a warp on its own is not motion the
#                  application ever hears about.
#   --right-click X,Y  the same with the right button, in the same order as
#                  the --click presses around it (JAN-1028, for the canvas's
#                  right-click menu). Every refusal below applies to it. The
#                  focus stays on the virtual output until the shot is taken,
#                  because handing it back closes the menu being photographed.
#                  Read the frame back before trusting the aim: on JAN-1028's
#                  launches the window settled 1402 px wide, and every press
#                  landed 460 px left of the point asked, in frame terms.
#   --cases        run the in-window placement cases here first, under the real
#                  wayland plugin rather than `offscreen`.
#   --suite NAME   the same, for every case of one test binary in
#                  `build/app/tests/`. For a suite that needs this venue
#                  throughout rather than in two places — `tst_hintline`
#                  (JAN-375) photographs the Hintline, so it wants a window a
#                  compositor really laid out.
#   -- ARG...      arguments for the binary. That is for the instruments that
#                  hold a gesture open to be photographed — `shoothintline`
#                  (JAN-375) prints which readout it is holding, which is the
#                  caption for the picture, and the launch below keeps its
#                  stdout and stderr in <out.png>.log either way.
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
MODE=""
MODE_GIVEN=""
CASES=()
ARGS=()
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# $HOME in an agent run is a sandbox, not /home/jan. JAN-78 is the five
# installers that got this wrong; `tools/session-paths.sh` is this project's
# answer to it, so use it rather than guessing at ~/.local/bin.
# shellcheck source=tools/session-paths.sh
. "$here/tools/session-paths.sh"
pd_resolve_session_paths "$here"
BIN="$XDGS_BIN_DIR/pagedesigner"
CLICKS=()
HOLD_FOCUS=
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CFG="$2"; shift 2 ;;
        --safe-config) SAFE_CFG=1; shift ;;
        --bin)    BIN="$2"; shift 2 ;;
        --mode)   MODE="$2"; MODE_GIVEN=1; shift 2 ;;
        --click)  CLICKS+=("$2"); shift 2 ;;
        --right-click) CLICKS+=("r:$2"); HOLD_FOCUS=1; shift 2 ;;
        --cases)  SUITE="$here/build/app/tests/tst_window"
                  CASES=(aStudioGroupHasAnEdgeAndAnInWindowFloat \
                         theWelcomeSurfaceIsNotADesktopWindowAndRemembersWhereItWasPut)
                  shift ;;
        --suite)  SUITE="$here/build/app/tests/$2"; CASES=(); shift 2 ;;
        --)       shift; ARGS=("$@"); break ;;
        -h|--help) sed -n '2,69p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) OUT="$1"; shift ;;
    esac
done
[ -n "$OUT" ] || { echo "usage: shoot-on-session.sh <out.png> [--bin PATH] [--config DIR|--safe-config] [--mode light|dark|auto] [--click X,Y] [--right-click X,Y] [--cases] [--suite NAME] [-- ARG...]" >&2; exit 2; }
# Spelled out rather than passed through: `DesktopTheme::mode()` accepts only
# the three `modeKey` spellings and falls back to the file for anything else, so
# a typo here would silently photograph whichever arm the collection was already
# in and the shot would look exactly as expected.
#
# An EMPTY --mode is refused too, which is why the flag being given is tracked
# apart from its value. `--mode "$arm"` with `arm` unset is the one call that
# both asks for an arm and names none, and letting it mean "his own choice"
# would be the silent wrong answer this check exists to stop.
if [ -n "$MODE_GIVEN" ]; then
    case "$MODE" in
        light|dark|auto) ;;
        *) echo "--mode takes light, dark or auto, not '$MODE'" >&2; exit 2 ;;
    esac
fi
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
# The class a Qt window reports is its executable's name, so an instrument
# built from `pagedesigner-core` counts under its own name and not the
# application's.
APPCLASS="$(basename "$BIN")"
tops() {
    j clients | APPCLASS="$APPCLASS" python3 -c \
        'import json,os,sys;print(sum(1 for c in json.load(sys.stdin) if c["class"]==os.environ["APPCLASS"]))'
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
    j clients | APPCLASS="$APPCLASS" python3 -c \
        "import json,os,sys
print(next((str(c['monitor']) for c in json.load(sys.stdin)
            if c['class']==os.environ['APPCLASS'] and c.get('pid')==$1), ''))"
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
    #
    # `--suite` leaves the list empty, which runs the whole binary as one
    # bounded case. That is for a suite every one of whose cases needs this
    # venue rather than a couple — `tst_hintline` (JAN-375), where the thing
    # under test is whether a readout reaches a surface a person can read, so
    # the photographs in it are of a window a compositor really laid out.
    for case_name in ${CASES[@]+"${CASES[@]}"}; do
        echo "=== $case_name under QT_QPA_PLATFORM=wayland, on $HL"
        rc=0
        QT_QPA_PLATFORM=wayland timeout "${CASE_TIMEOUT:-90}" "$SUITE" "$case_name" || rc=$?
        [ "$rc" -eq 0 ] || echo "=== $case_name exit=$rc (124 = timed out)"
    done
    if [ ${#CASES[@]} -eq 0 ]; then
        echo "=== $(basename "$SUITE"), every case, under QT_QPA_PLATFORM=wayland, on $HL"
        rc=0
        QT_QPA_PLATFORM=wayland timeout "${CASE_TIMEOUT:-90}" "$SUITE" || rc=$?
        [ "$rc" -eq 0 ] || echo "=== $(basename "$SUITE") exit=$rc (124 = timed out)"
    fi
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
        grep -v '^\(geometry\|state\|showStartupAssistant\)=' \
            "$XDGS_CONFIG_HOME/justapagecreator/PAGEdesigner.conf" \
            > "$CFG/justapagecreator/PAGEdesigner.conf"
    fi
    # The Startup Assistant is on by default and opens over the canvas, so
    # every shot of anything behind it starts with a click to send it away —
    # and a click is the one thing here that cannot be made reliable, since it
    # takes seconds in which the layout can change under it. Off in the copy
    # only; his own checkbox is in his own file and is not touched.
    # Into `[General]`, not onto the end: QSettings reads an un-grouped key
    # from `[General]`, and appending would drop it into whatever section
    # happens to be last in his file.
    if grep -q '^\[General\]' "$CFG/justapagecreator/PAGEdesigner.conf" 2>/dev/null; then
        sed -i '/^\[General\]/a showStartupAssistant=false' \
            "$CFG/justapagecreator/PAGEdesigner.conf"
    else
        printf '[General]\nshowStartupAssistant=false\n' \
            >> "$CFG/justapagecreator/PAGEdesigner.conf"
    fi
    echo "safe config: $CFG (geometry, state and the Startup Assistant dropped; his own file untouched)"

    # And the same treatment for the one directory under the data root that a
    # shot run writes to: `justapagecreator/PAGEdesigner/recovery`.
    #
    # Every shot ends by killing the application, which is a run that "did not
    # close cleanly", so each one leaves an autosave behind in Jan's real data
    # directory and the NEXT launch opens on the recovery dialog — a modal, over
    # the window, in the photograph, swallowing every `--click` behind it. It is
    # also litter in his own files: there was already a
    # `recovery-agentlitter-20261212` beside it when this was written, from an
    # earlier run that had to sweep up by hand.
    #
    # Only `recovery` is shadowed, and it is shadowed by shadowing the two
    # directories above it a level at a time, because everything else under the
    # data root has to stay real: the asset packs the Assets panel lists live
    # there, and a shot of an empty Assets panel is a shot of a machine that
    # does not exist.
    DATA="$SHOT_TMP/data"
    farm() {  # farm <real dir> <farm dir> <name to leave out>
        mkdir -p "$2"
        for entry in "$1"/* "$1"/.[!.]*; do
            [ -e "$entry" ] || continue
            [ "$(basename "$entry")" = "$3" ] && continue
            ln -s "$entry" "$2/$(basename "$entry")"
        done
    }
    farm "$XDGS_DATA_HOME"                                   "$DATA"                               justapagecreator
    farm "$XDGS_DATA_HOME/justapagecreator"                  "$DATA/justapagecreator"              PAGEdesigner
    farm "$XDGS_DATA_HOME/justapagecreator/PAGEdesigner"     "$DATA/justapagecreator/PAGEdesigner" recovery
    mkdir -p "$DATA/justapagecreator/PAGEdesigner/recovery"
    echo "safe data: $DATA (recovery shadowed; asset packs and the rest are his own)"
fi

# The application's own output goes beside the shot rather than to /dev/null.
# A screenshot shows where a thing ended up but never why, and on JAN-452 the
# why was a qWarning this script was throwing away. This redirect only catches
# it because QT_FORCE_STDERR_LOGGING is exported at the top of the file — on its
# own it collects an empty file. Do not drop one without the other.
echo "=== app log: $OUT.log"
echo "=== $BIN${ARGS[0]+ }${ARGS[*]-}, HOME=$XDGS_HOME, XDG_CONFIG_HOME=${CFG:-$XDGS_CONFIG_HOME}${MODE:+, Appearance=$MODE}"
cp -f "$XDGS_DATA_HOME/justapps/theme.json" "$SHOT_TMP/theme.json" 2>/dev/null || true
# PAGEDESIGNER_THEME appears only when --mode asked for an arm. Setting it
# unconditionally — to "auto", say — would be a different photograph, because it
# PINS: it would outrank the theme.json copied above instead of letting his own
# choice resolve, and every shot would be of Follow desktop whatever the
# collection says.
env HOME="$XDGS_HOME" \
    XDG_CONFIG_HOME="${CFG:-$XDGS_CONFIG_HOME}" \
    XDG_DATA_HOME="${DATA:-$XDGS_DATA_HOME}" \
    XDG_STATE_HOME="$XDGS_STATE_HOME" \
    JUSTA_THEME_FILE="$SHOT_TMP/theme.json" \
    ${MODE:+PAGEDESIGNER_THEME=$MODE} \
    QT_QPA_PLATFORM=wayland "$BIN" "${ARGS[@]}" >"$OUT.log" 2>&1 &
APP_PID=$!
# Waiting on OUR window and not on the count, so that a window Jan already has
# open does not satisfy the wait before ours exists — see `ours`.
for _ in $(seq 1 60); do
    sleep 0.5
    [ -n "$(ours "$APP_PID")" ] && break
done
sleep 4
echo "toplevels of class $APPCLASS: $(tops) (ours is pid $APP_PID)"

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
read -r hl_x hl_y hl_w hl_h < <(j monitors | python3 -c \
    "import json,sys
m=next(m for m in json.load(sys.stdin) if m['name']=='$HL')
print(m['x'], m['y'], m['width'], m['height'])")

# Anything of Jan's standing on the output we are about to press or photograph.
#
# Geometric, not `c['monitor']==$hl_id`: a window dragged here with the
# workspace it belongs to still reports the monitor that workspace is bound to,
# so the label said "monitor 0" while the thing was plainly in the frame. The
# rectangle cannot lie about it. Measured on JAN-504 — a shot came back with
# half the frame taken by his browser, his own conversation legible in it, past
# a check that had just reported the output clear.
intruders_on_hl() {
    j clients | python3 -c \
        "import json,sys
hx,hy,hw,hh = $hl_x,$hl_y,$hl_w,$hl_h
names=set()
for c in json.load(sys.stdin):
    if c.get('pid')==$APP_PID:
        continue
    x,y = c['at']; w,h = c['size']
    if x < hx+hw and x+w > hx and y < hy+hh and y+h > hy:
        names.add(c['class'] or '?')
print(','.join(sorted(names)))"
}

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
    # The layout's own extent, which is what the pointer is clamped to and so
    # what tells an aim "the pointer is pinned, not merely short".
    read -r lay_w lay_h < <(j monitors | python3 -c \
        "import json,sys
ms=json.load(sys.stdin)
print(max(m['x']+m['width'] for m in ms), max(m['y']+m['height'] for m in ms))")
    echo "window at $win_x,$win_y; $HL is ${hl_w}x${hl_h} at $hl_x,$hl_y; layout ${lay_w}x${lay_h}"
    here=$(intruders_on_hl)
    if [ -n "$here" ]; then
        echo "REFUSING TO CLICK: $HL also holds $here, which is not ours." >&2
        echo "A press on that output could land in one of Jan's windows." >&2
        exit 7
    fi
    for spot in "${CLICKS[@]}"; do
        # 0xC0 is the left button, 0xC1 the right (`--right-click`, JAN-1028).
        button=0xC0
        case "$spot" in r:*) spot=${spot#r:}; button=0xC1 ;; esac
        # Re-read the window's position for every click rather than translating
        # them all against the one reading taken above. A window arriving on
        # the headless workspace re-tiles ours under it, and the clicks of a
        # run that had already measured then land a half-window out — measured,
        # and the press went somewhere harmless only by luck.
        # The biggest of our surfaces, not the first one Hyprland happens to
        # list: an in-window panel can be its own client for as long as it is
        # up, and reading `next(...)` got the welcome panel's box one click and
        # the main window's the next — a 460 px jump between two presses of the
        # same run, which the refusal below caught.
        here=$(intruders_on_hl)
        if [ -n "$here" ]; then
            echo "REFUSING TO CLICK: $HL now holds $here, which arrived mid-run." >&2
            exit 7
        fi
        read -r win_x win_y < <(j clients | python3 -c \
            "import json,sys
ours=[c for c in json.load(sys.stdin)
      if c['class']=='pagedesigner' and c.get('pid')==$APP_PID]
c=max(ours, key=lambda c: c['size'][0]*c['size'][1])
print(c['at'][0], c['at'][1])")
        gx=$(( win_x + ${spot%,*} ))
        gy=$(( win_y + ${spot#*,} ))
        if [ "$gx" -lt "$hl_x" ] || [ "$gy" -lt "$hl_y" ] \
           || [ "$gx" -ge $(( hl_x + hl_w )) ] || [ "$gy" -ge $(( hl_y + hl_h )) ]; then
            echo "REFUSING TO CLICK: window point $spot is $gx,$gy, which is outside" >&2
            echo "$HL (${hl_w}x${hl_h} at $hl_x,$hl_y) — that press would land on Jan's desktop." >&2
            exit 6
        fi
        echo "click $spot -> $gx,$gy"
        # `ydotool mousemove --absolute` does NOT take compositor pixels, and
        # believing that it does is how the first JAN-504 acceptance shot was
        # taken of a window nothing had been pressed in. It writes ABS_X/ABS_Y
        # to a uinput device of its own, and the compositor stretches that
        # device's axis range over the WHOLE monitor layout — so the number it
        # is given means "this fraction of the desktop", and the fraction moves
        # whenever an output is added. Measured on Jan's box, HDMI-A-2 alone at
        # 3440x1440: ask for 860,360 and the pointer lands on 1721,721; ask for
        # 1719,719 and it lands on 3438,1438, i.e. exactly twice the number
        # plus one. With the headless output attached the layout is 5360 wide
        # and the factor changes again, so there is no constant to hardcode.
        #
        # So aim closed-loop: move, read the pointer back out of Hyprland,
        # correct proportionally (the mapping is linear), and only press when
        # the pointer is really within a pixel or two of the target. Refuse
        # rather than press if it will not converge — an unaimed press is the
        # one thing here that can reach Jan's own windows.
        req_x=$gx; req_y=$gy; aimed=0; prev_x=; prev_y=
        for _ in 1 2 3 4 5 6 7 8; do
            ydotool mousemove --absolute -x "$req_x" -y "$req_y"
            sleep 0.4
            read -r cur_x cur_y < <(hyprctl cursorpos | tr -d ' ' | tr ',' ' ')
            case "$cur_x$cur_y" in *[!0-9]*|'') echo "cannot read cursorpos: $cur_x,$cur_y" >&2; exit 6 ;; esac
            dx=$(( gx - cur_x )); dy=$(( gy - cur_y ))
            if [ "${dx#-}" -le 2 ] && [ "${dy#-}" -le 2 ]; then aimed=1; break; fi
            echo "  aim: asked $req_x,$req_y -> pointer $cur_x,$cur_y (off by $dx,$dy)"
            # Proportional while the pointer is moving; halve when a changed
            # request did not move it at all, which is the signature of it
            # being pinned against the end of the layout. Pinned, the reading
            # carries no information about how far past the edge the request
            # was, and the proportional step crawls — measured, eight steps and
            # still 96 px short. The pinned value is not `lay_w - 1` either
            # (Hyprland reported 5358 on a 5360-wide layout), so this tests the
            # symptom rather than a number that would have to be guessed right.
            # An axis already on target is left alone: the axes converge at
            # different rates, and "re-correcting" a y that is one pixel out
            # would walk it off the button while x is still closing.
            if [ "${dx#-}" -gt 2 ]; then
                if [ -n "$prev_x" ] && [ "$cur_x" -eq "$prev_x" ]; then
                    req_x=$(( req_x / 2 ))
                elif [ "$cur_x" -gt 0 ]; then
                    req_x=$(( gx * req_x / cur_x ))
                fi
            fi
            if [ "${dy#-}" -gt 2 ]; then
                if [ -n "$prev_y" ] && [ "$cur_y" -eq "$prev_y" ]; then
                    req_y=$(( req_y / 2 ))
                elif [ "$cur_y" -gt 0 ]; then
                    req_y=$(( gy * req_y / cur_y ))
                fi
            fi
            prev_x=$cur_x; prev_y=$cur_y
        done
        if [ "$aimed" -ne 1 ]; then
            echo "REFUSING TO CLICK: the pointer would not aim at $gx,$gy; it is at $cur_x,$cur_y." >&2
            exit 6
        fi
        # The bounds check above was on the arithmetic. This one is on the
        # pointer itself, which is the thing that is about to be pressed.
        if [ "$cur_x" -lt "$hl_x" ] || [ "$cur_y" -lt "$hl_y" ] \
           || [ "$cur_x" -ge $(( hl_x + hl_w )) ] || [ "$cur_y" -ge $(( hl_y + hl_h )) ]; then
            echo "REFUSING TO CLICK: the pointer is at $cur_x,$cur_y, outside $HL." >&2
            exit 6
        fi
        echo "  pointer on $cur_x,$cur_y"
        # A relative nudge, there and back, before the press.
        #
        # The absolute move warps the compositor's cursor — `hyprctl cursorpos`
        # proves it — but the application does not get a motion event out of
        # it, so Qt still believes the pointer is wherever it last saw it and
        # the press is delivered THERE. Measured: a press aimed at a group
        # header put the status bar into "Drop the guide on the page", which is
        # the ruler's hint, from a pointer position minutes old. One pixel of
        # relative movement makes it a real motion and the press lands under
        # the cursor.
        ydotool mousemove -x 1 -y 0
        sleep 0.2
        ydotool mousemove -x -1 -y 0
        sleep 0.2
        # 0xC0 is ydotool's "left button down then up", and `-D` is the gap
        # between the two. Without it they go out back to back in the same
        # instant and nothing downstream treats that as a click: the pointer
        # was measurably on the button, the frame showed it there, and neither
        # the menu it was over nor the button it was over did anything.
        ydotool click -D 40 "$button"
        sleep 1
    done
fi

# `grim -o` photographs an OUTPUT, not a window, so it takes whatever else is
# on that output with it. The headless one is supposed to hold nothing but the
# window this script launched — but a window opening while the shot is set up
# goes to the focused workspace, which is this one, and Hyprland tiles it
# alongside ours. Measured on JAN-504: a shot came back with half the frame
# taken by Jan's chat client, his own conversation legible in it, in a file
# meant to be uploaded to an issue. So the frame is checked before it is kept,
# and a frame with anything of his in it is refused rather than written.
# The clicks are done, so the focus can go home before the shot — and it has
# to, because every window Jan opens while the focus is here opens HERE, on a
# workspace he cannot see. It cannot go home any earlier than this: an
# unfocused window spends the first press activating itself, so a `--click`
# sent with the focus already handed back aims correctly, lands correctly, and
# does nothing — measured, the button under the pointer in the frame and the
# dock still on the right.
#
# Except after a --right-click. What it opens is a popup menu, and a Wayland
# popup is dismissed the moment its window loses focus — so handing the focus
# back here photographs the window with the menu already gone (measured on
# JAN-1028: the object selected, no menu). Then the focus stays for the second
# the shot takes and `cleanup` hands it back, as it does on every exit.
if [ -z "$HOLD_FOCUS" ]; then
    lua "hl.dsp.focus{monitor='$home_mon'}" >/dev/null 2>&1 || true
    lua "hl.dsp.focus{workspace=$home_ws}"  >/dev/null 2>&1 || true
fi

intruders=$(intruders_on_hl)
if [ -n "$intruders" ]; then
    echo "REFUSING TO SHOOT: $HL also holds $intruders, which is not ours." >&2
    echo "A frame of that output would photograph one of Jan's windows." >&2
    exit 7
fi

# The window's own rectangle, not the whole output.
#
# An output holds more than the window even when nothing else is docked on it:
# a headless output is never painted where no surface covers it, so `grim -o`
# returns whatever was last in that part of the compositor's buffer — and on
# this box that was a frame of Jan's own screen, his browser and his
# conversation in it, frozen and legible down the left third of three
# successive shots. `hyprctl clients` reports no window there, because there is
# no window there; it is the buffer, and no check against the window list can
# see it. Photographing the window's own box is the only framing that cannot
# contain anything but the window.
read -r shot_x shot_y shot_w shot_h < <(j clients | APPCLASS="$APPCLASS" python3 -c \
    "import json,os,sys
ours=[c for c in json.load(sys.stdin)
      if c['class']==os.environ['APPCLASS'] and c.get('pid')==$APP_PID]
c=max(ours, key=lambda c: c['size'][0]*c['size'][1])
print(c['at'][0], c['at'][1], c['size'][0], c['size'][1])")
echo "frame: ${shot_w}x${shot_h} at $shot_x,$shot_y"
grim -g "$shot_x,$shot_y ${shot_w}x${shot_h}" "$OUT"
echo "wrote $OUT"

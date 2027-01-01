#!/usr/bin/env bash
# windowless-options-test.sh — the options that answer a question, asked from a
# terminal with no display.
#
# Measured 11 December 2026, before the fix: `pagedesigner --version` exited
# 134 — SIGABRT — and printed nothing, and so did `--help`, `--paths` and
# `--write-icon`. QApplication is constructed before the parser runs, and a
# QApplication with nowhere to draw aborts in its own constructor. Three
# coredumps that afternoon, all "could not connect to display" (JAN-474).
#
# It matters because of what the question is. Jan has two applications called
# "just a... PAGEdesigner" — this one and the Python one — and `--version` is
# how you tell which is which from a shell. An answer that aborts is worse than
# a wrong one: the person asking concludes the binary is broken.
#
# So: no DISPLAY, no WAYLAND_DISPLAY, no QT_QPA_PLATFORM. That last one is the
# point of the test and the reason it cannot live in app/tests — the Qt test
# suite runs with QT_QPA_PLATFORM=offscreen already in the environment, which
# is precisely the workaround whose absence this is about.
#
#   ctest -R windowless
#
# Run as:  bash tests/windowless-options-test.sh <binary dir>
set -euo pipefail

# Under ctest on Windows, Git Bash inherits a PATH with C:\Windows\System32
# ahead of its own /usr/bin, so `find` and `timeout` are Windows' programs of
# the same name and not the ones this is written for (JAN-1145).
if [ -d /usr/bin ] && command -v cygpath >/dev/null 2>&1; then PATH="/usr/bin:$PATH"; fi

BUILD="${1:?usage: windowless-options-test.sh <binary dir>}"
EXE="$BUILD/app/pagedesigner"

fail() { printf 'windowless-options-test: %s\n' "$*" >&2; exit 1; }
ok()   { printf '  ok  %s\n' "$*"; }

[ -x "$EXE" ] || fail "$EXE is not built"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/pagedesigner-windowless.XXXXXX")"
# On Windows, Git Bash's `/tmp/...` is a path only MSYS programs can read; the
# application is a native program and gets `C:/...` (JAN-1145).
if command -v cygpath >/dev/null 2>&1; then WORK="$(cygpath -m "$WORK")"; fi
trap 'rm -rf "$WORK"' EXIT

# A throwaway config and data home, because --paths reports where settings go
# and must not be asked in a way that writes to the real ones.
blind() {
    env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM \
        XDG_CONFIG_HOME="$WORK/config" \
        XDG_DATA_HOME="$WORK/share" \
        "$EXE" "$@"
}

# --------------------------------------------------------------------- --version
# Captured rather than piped: a pipeline's exit status is the last command's,
# which is how a SIGABRT here reads as success.
set +e
VERSION_OUT="$(blind --version 2>"$WORK/version.err")"
VERSION_STATUS=$?
set -e

[ "$VERSION_STATUS" = 0 ] \
    || fail "--version exited $VERSION_STATUS with no display (134 is the SIGABRT this test is for); stderr: $(cat "$WORK/version.err")"
[ -n "$VERSION_OUT" ] || fail "--version printed nothing"
# The application and its number, and no "rebuild" after them: that marker
# came off everywhere when this became the only PAGEdesigner (JAN-1114).
printf '%s\n' "$VERSION_OUT" | grep -qF "PAGEdesigner $(cat "$(dirname "$0")/../VERSION")" \
    || fail "--version does not name the application and its version: $VERSION_OUT"
printf '%s\n' "$VERSION_OUT" | grep -qi 'rebuild' \
    && fail "--version still says \"rebuild\": $VERSION_OUT"
ok "--version answers without a display, and names the build"

# ------------------------------------------------------------------------ --help
set +e
HELP_OUT="$(blind --help 2>"$WORK/help.err")"
HELP_STATUS=$?
set -e

[ "$HELP_STATUS" = 0 ] \
    || fail "--help exited $HELP_STATUS with no display; stderr: $(cat "$WORK/help.err")"
printf '%s\n' "$HELP_OUT" | grep -q -- '--paths' \
    || fail "--help does not list --paths"
ok "--help answers without a display"

# ----------------------------------------------------------------------- --paths
set +e
PATHS_OUT="$(blind --paths 2>"$WORK/paths.err")"
PATHS_STATUS=$?
set -e

[ "$PATHS_STATUS" = 0 ] \
    || fail "--paths exited $PATHS_STATUS with no display; stderr: $(cat "$WORK/paths.err")"
# install.sh reads this with `sed -n "s/^settings\t//p"`, so the tab-separated
# shape is the contract and not just the format.
printf '%s\n' "$PATHS_OUT" | grep -q "^settings	" \
    || fail "--paths did not report a settings line: $PATHS_OUT"
ok "--paths answers without a display"

# ------------------------------------------------------------------ --write-icon
set +e
blind --write-icon "48:$WORK/icon.png" >/dev/null 2>"$WORK/icon.err"
ICON_STATUS=$?
set -e

[ "$ICON_STATUS" = 0 ] \
    || fail "--write-icon exited $ICON_STATUS with no display; stderr: $(cat "$WORK/icon.err")"
[ -s "$WORK/icon.png" ] || fail "--write-icon wrote no icon"
ok "--write-icon answers without a display"

# ----------------------------------------------------------------------- --glass
# The deliberate way to switch glass on for one computer at installation
# (JAN-1132): install.sh writes no settings for anybody, so this is run once,
# by hand, by whoever installs it there. It stores the one setting, keeps the
# rest of the file, opens no window, and says where it wrote.
SETTINGS="$(printf '%s\n' "$PATHS_OUT" | sed -n 's/^settings\t//p')"
[ -n "$SETTINGS" ] || fail "--paths gave no settings path to check --glass against"

# On Windows the settings are a registry key, `\HKEY_CURRENT_USER\Software\…`,
# and XDG_CONFIG_HOME does not move them: this would write the key of whoever
# runs it. So there it runs only on a CI runner, through reg.exe (JAN-1145).
# MSYS_NO_PATHCONV, or Git Bash rewrites reg's `/v` and `/f` into paths.
REGKEY=""
case "$SETTINGS" in
    '\HKEY_CURRENT_USER\'*) REGKEY="HKCU${SETTINGS#\\HKEY_CURRENT_USER}" ;;
esac
settings_seed() {
    if [ -n "$REGKEY" ]; then
        MSYS_NO_PATHCONV=1 reg delete "$REGKEY" /f >/dev/null 2>&1 || true
        MSYS_NO_PATHCONV=1 reg add "$REGKEY" /v recentCount /t REG_SZ /d 7 /f >/dev/null
    else
        mkdir -p "$(dirname "$SETTINGS")"
        printf '[General]\nrecentCount=7\n' >"$SETTINGS"
    fi
}
# The settings as name=value lines, whichever of the two they are kept in.
settings_text() {
    if [ -n "$REGKEY" ]; then
        MSYS_NO_PATHCONV=1 reg query "$REGKEY" | tr -d '\r' | awk '$2 == "REG_DWORD" { print $1 "=" strtonum($3); next }
                                  $2 ~ /^REG_/ { print $1 "=" $3 }'
    else
        cat "$SETTINGS"
    fi
}
has() { grep -q "$1" <<<"$(settings_text)"; }

if [ -n "$REGKEY" ] && [ "${GITHUB_ACTIONS:-}" != true ]; then
    ok "--glass not checked: it would write $SETTINGS, which is this account's own"
else
settings_seed
has '^glass=' && fail "the settings file has a glass line before --glass ran"

set +e
GLASS_OUT="$(blind --glass on 2>"$WORK/glass.err")"
GLASS_STATUS=$?
set -e
[ "$GLASS_STATUS" = 0 ] \
    || fail "--glass on exited $GLASS_STATUS with no display; stderr: $(cat "$WORK/glass.err")"
[ "$GLASS_OUT" = "glass	on	$SETTINGS" ] \
    || fail "--glass on did not say what it stored and where: $GLASS_OUT"
has '^glass=true$' || fail "--glass on did not store glass=true in $SETTINGS: $(settings_text)"
has '^recentCount=7$' || fail "--glass on lost the rest of the settings: $(settings_text)"
ok "--glass on stores the setting, keeps the rest, opens no window"

set +e
blind --glass off >/dev/null 2>"$WORK/glass.err"
GLASS_STATUS=$?
set -e
[ "$GLASS_STATUS" = 0 ] || fail "--glass off exited $GLASS_STATUS; stderr: $(cat "$WORK/glass.err")"
# Off is the default, and a default is not written.
has '^glass=' && fail "--glass off left a glass line: $(settings_text)"
has '^recentCount=7$' || fail "--glass off lost the rest of the settings"
ok "--glass off takes it out again"

set +e
blind --glass maybe >/dev/null 2>"$WORK/glass.err"
GLASS_STATUS=$?
set -e
[ "$GLASS_STATUS" = 2 ] || fail "--glass maybe exited $GLASS_STATUS, not 2"
grep -q 'on or off' "$WORK/glass.err" || fail "--glass maybe did not say what it takes"
has '^glass=' && fail "--glass maybe wrote a glass line"
ok "--glass refuses anything but on or off"
[ -z "$REGKEY" ] || MSYS_NO_PATHCONV=1 reg delete "$REGKEY" /f >/dev/null 2>&1 || true
fi

# ------------------------------------------------------- --screenshot of a dud
# A file the application cannot read, photographed with no display. The answer
# has to be an answer: say why and exit non-zero.
#
# Before the fix it was a hang, not a failure. `QMessageBox::warning` blocks —
# it runs its own event loop until the button is pressed — and offscreen there
# is no button, so `openFile` never returned. Measured 11 December 2026 on one
# of Jan's own posters: sixteen minutes in `ppoll` on 1.3 seconds of CPU, no
# PNG, not one character of output, killed rather than finished. It had the
# machine-wide build lock throughout, so every build on the box queued behind
# an error message nobody could read (JAN-474).
#
# Hence the `timeout`, and hence checking for 124 by name: the failure this
# guards against does not return, so a test that merely waits for it would
# hang the suite it is protecting.
printf 'this is not a PagePlus publication' >"$WORK/dud.ppp"
set +e
timeout 120 env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM \
    XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/share" \
    "$EXE" --screenshot "window:$WORK/dud.png" "$WORK/dud.ppp" \
    >"$WORK/dud.out" 2>"$WORK/dud.err"
DUD_STATUS=$?
set -e

[ "$DUD_STATUS" != 124 ] \
    || fail "--screenshot of an unreadable file did not return within 120s — this is the blocking dialog JAN-474 is about"
[ "$DUD_STATUS" != 0 ] \
    || fail "--screenshot of an unreadable file reported success; it wrote: $(cat "$WORK/dud.out")"
[ -s "$WORK/dud.err" ] \
    || fail "--screenshot of an unreadable file failed silently, so a caller has nothing to go on"
ok "--screenshot of an unreadable file says why and exits, with no display"

# ------------------------------------------------- --screenshot has a deadline
# The case above fixed the one dialog that was known to block. This is the
# deadline for the next one: `AppDialogs::problem` is one call site out of some
# seventy blocking `exec()` calls under app/src/ui/, and the one that hangs will
# be the one nobody expected a screenshot to reach (JAN-479).
#
# Proved by setting the deadline below any possible real run rather than by
# arranging a hang: a screenshot of an empty window measures 1.9s on this
# machine and 4.2s with a poster imported into it, so 0.05s cannot be reached by
# a run that is working, however fast the box. What is being checked is the
# mechanism — a non-zero status, a sentence on stderr, and no half-written PNG.
set +e
timeout 60 env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM \
    XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/share" \
    PAGEDESIGNER_SCREENSHOT_TIMEOUT=0.05 \
    "$EXE" --screenshot "window:$WORK/late.png" \
    >"$WORK/late.out" 2>"$WORK/late.err"
LATE_STATUS=$?
set -e

# 124 both ways round, and that is the point rather than a collision: the
# application answers a passed deadline with the status GNU timeout would have,
# so a caller already checking for 124 needs no second case. The outer
# `timeout 60` is what tells the two apart — it would have taken 60s.
[ "$LATE_STATUS" = 124 ] \
    || fail "--screenshot with a 0.05s deadline exited $LATE_STATUS, not 124; stderr: $(cat "$WORK/late.err")"
grep -q 'did not finish within' "$WORK/late.err" \
    || fail "--screenshot gave up without saying so; stderr: $(cat "$WORK/late.err")"
grep -q 'PAGEDESIGNER_SCREENSHOT_TIMEOUT' "$WORK/late.err" \
    || fail "the deadline message does not say how to change the deadline: $(cat "$WORK/late.err")"
[ ! -e "$WORK/late.png" ] \
    || fail "--screenshot reported a passed deadline and wrote a PNG anyway"
ok "--screenshot gives up on its deadline, says so, and exits 124"

# And the deadline must not be a new way to fail. A real screenshot has to come
# back inside the default, and `=0` has to mean no deadline rather than none
# left — a zero read as "now" would turn every screenshot into the case above.
for deadline in default 0; do
    set +e
    if [ "$deadline" = default ]; then
        timeout 120 env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM \
            XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/share" \
            "$EXE" --screenshot "window:$WORK/shot-$deadline.png" \
            >/dev/null 2>"$WORK/shot-$deadline.err"
    else
        timeout 120 env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM \
            XDG_CONFIG_HOME="$WORK/config" XDG_DATA_HOME="$WORK/share" \
            PAGEDESIGNER_SCREENSHOT_TIMEOUT=0 \
            "$EXE" --screenshot "window:$WORK/shot-$deadline.png" \
            >/dev/null 2>"$WORK/shot-$deadline.err"
    fi
    SHOT_STATUS=$?
    set -e
    [ "$SHOT_STATUS" = 0 ] \
        || fail "--screenshot of the window exited $SHOT_STATUS with the $deadline deadline; stderr: $(cat "$WORK/shot-$deadline.err")"
    [ -s "$WORK/shot-$deadline.png" ] \
        || fail "--screenshot wrote no PNG with the $deadline deadline"
    ok "--screenshot of the window finishes with the $deadline deadline"
done

# An explicit platform is still obeyed. The fallback must not become an
# override: a caller who asks for a platform has a reason, and a wrong one
# should fail loudly rather than be quietly replaced with offscreen.
#
# Qt's way of failing loudly is qFatal, so this case aborts on purpose. In a
# subshell with `ulimit -c 0`, and with the shell's own job report silenced,
# because neither belongs in the suite's output: a test that leaves a coredump
# behind every run is a test that spoils coredumps as evidence, and the three
# that opened JAN-474 were evidence.
#
# And bounded, because on Windows that qFatal is a message box that waits for
# somebody to close it (JAN-1145). A timeout still counts as obeyed: an
# override to offscreen would have printed the version and exited 0 at once.
set +e
( ulimit -c 0
  env -u DISPLAY -u WAYLAND_DISPLAY QT_QPA_PLATFORM=no-such-platform \
      timeout 30 "$EXE" --version >/dev/null 2>&1 ) 2>/dev/null
OVERRIDE_STATUS=$?
set -e
[ "$OVERRIDE_STATUS" != 0 ] \
    || fail "an explicit QT_QPA_PLATFORM was overridden rather than obeyed"
ok "an explicit QT_QPA_PLATFORM is left alone"

printf 'windowless-options-test: all options answer with no display\n'

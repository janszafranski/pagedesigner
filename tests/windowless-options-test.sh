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

BUILD="${1:?usage: windowless-options-test.sh <binary dir>}"
EXE="$BUILD/app/pagedesigner"

fail() { printf 'windowless-options-test: %s\n' "$*" >&2; exit 1; }
ok()   { printf '  ok  %s\n' "$*"; }

[ -x "$EXE" ] || fail "$EXE is not built"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/pagedesigner-windowless.XXXXXX")"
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
# The marker, not just a number: a version only tells the two builds apart if
# you already know which series is which, and the Python app has no --version
# to compare against (app/src/app/Build.h).
printf '%s\n' "$VERSION_OUT" | grep -q 'rebuild' \
    || fail "--version does not say which build this is: $VERSION_OUT"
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

# An explicit platform is still obeyed. The fallback must not become an
# override: a caller who asks for a platform has a reason, and a wrong one
# should fail loudly rather than be quietly replaced with offscreen.
#
# Qt's way of failing loudly is qFatal, so this case aborts on purpose. In a
# subshell with `ulimit -c 0`, and with the shell's own job report silenced,
# because neither belongs in the suite's output: a test that leaves a coredump
# behind every run is a test that spoils coredumps as evidence, and the three
# that opened JAN-474 were evidence.
set +e
( ulimit -c 0
  env -u DISPLAY -u WAYLAND_DISPLAY QT_QPA_PLATFORM=no-such-platform \
      "$EXE" --version >/dev/null 2>&1 ) 2>/dev/null
OVERRIDE_STATUS=$?
set -e
[ "$OVERRIDE_STATUS" != 0 ] \
    || fail "an explicit QT_QPA_PLATFORM was overridden rather than obeyed"
ok "an explicit QT_QPA_PLATFORM is left alone"

printf 'windowless-options-test: all options answer with no display\n'

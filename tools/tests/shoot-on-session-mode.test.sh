#!/usr/bin/env bash
# Does tools/shoot-on-session.sh's --mode flag refuse a spelling the
# application would not understand, and does its help still name it?
#
#   tools/tests/shoot-on-session-mode.test.sh                  # the copy in tools/
#   tools/tests/shoot-on-session-mode.test.sh <path-to-script> # or any other copy
#
# JAN-860: `--mode` pins the Appearance arm with `PAGEDESIGNER_THEME`, and
# `DesktopTheme::mode()` accepts only the three `modeKey` spellings — anything
# else falls back to the collection's `theme.json`. So a typo does not fail. It
# photographs whichever arm the collection was already in and hands back a
# picture that looks exactly like the one asked for. That is the same shape as
# the fault `--mode` exists to fix: JAN-773 tried to reach Light by clicking the
# bar toggle, the click missed because the window's width varies between
# launches, and the shot that came back was of the arm it started in.
#
# The launch itself needs a live Hyprland and cannot be tested here. What can be
# tested is everything before it, which is where the silent-wrong-answer lives.
set -euo pipefail

script="${1:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)/shoot-on-session.sh}"
[ -r "$script" ] || { printf 'not readable: %s\n' "$script" >&2; exit 2; }

fails=0
ok()   { printf 'PASS  %s\n' "$1"; }
bad()  { printf 'FAIL  %s\n' "$1"; fails=$((fails + 1)); }

# A binary that does not exist, so nothing can launch however far the argument
# handling gets. Which message comes back is what distinguishes "refused the
# mode" from "accepted the mode and stopped at the next check".
missing_bin=/nonexistent/pagedesigner
run() {
    bash "$script" /dev/null --bin "$missing_bin" "$@" 2>&1 || true
}

# 1. The three the application understands get past the mode check and stop at
#    the binary, which is the next thing checked.
for m in light dark auto; do
    out=$(run --mode "$m")
    case "$out" in
        *"no such binary"*) ok "--mode $m is accepted" ;;
        *) bad "--mode $m was not accepted: $out" ;;
    esac
done

# 2. Anything else is refused by name, before the binary check, so the message
#    says what is wrong rather than blaming the path.
for m in purple Light LIGHT system ""; do
    out=$(run --mode "$m")
    case "$out" in
        *"--mode takes light, dark or auto"*) ok "--mode '$m' is refused" ;;
        *) bad "--mode '$m' was not refused: $out" ;;
    esac
done
# `Light` and `system` are in that list on purpose. `modeFromKey` lower-cases
# before matching and `modeFromPreference` maps "system" to Auto, so both look
# plausible and neither is a `modeKey`. An empty --mode is the shape a caller
# gets from `--mode "$UNSET_VAR"`, which is exactly when a silent default hurts.

# 3. No --mode at all still works: it must not become required, because the
#    default is his own collection-wide choice and most shots want that.
out=$(run)
case "$out" in
    *"no such binary"*) ok "--mode is optional" ;;
    *) bad "the script broke without --mode: $out" ;;
esac

# 4. The help text names it. `-h` prints a fixed line range out of this script's
#    own header, so adding documentation above that range silently truncates the
#    help — which is how the range came to be moved for this flag in the first
#    place.
help=$(bash "$script" --help)
case "$help" in
    *"--mode M"*) ok "--help documents --mode" ;;
    *) bad "--help does not mention --mode" ;;
esac
case "$help" in
    *"-- ARG..."*) ok "--help is not truncated before its last entry" ;;
    *) bad "--help is truncated: the sed range in -h) is short" ;;
esac

[ "$fails" = 0 ] || { printf '\n%d check(s) failed\n' "$fails" >&2; exit 1; }
printf '\nall checks passed\n'

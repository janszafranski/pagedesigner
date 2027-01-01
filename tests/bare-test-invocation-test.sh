#!/usr/bin/env bash
# bare-test-invocation-test.sh — every test binary, run by hand rather than by
# `ctest`, with nothing in the environment.
#
# Running one case by name is how you iterate on this suite: `tst_window` alone
# is four minutes, and `./build/app/tests/tst_window <caseName>` is seconds.
# Measured 12 December 2026, before the fix: it exited **134** — SIGABRT — and
# printed nothing at all, not even QTestLib's `********* Start testing` banner.
# `ctest` gives every test a platform plugin through an `ENVIRONMENT` property,
# a bare invocation gets none of it, and a QApplication with nowhere to draw
# aborts inside its own constructor. Two runs of JAN-509 went on that, the
# second nearly taking the empty coredump as evidence against a correct change
# (JAN-544).
#
# It is the application's own JAN-474 fault one layer down, so this is that
# test's companion and is written the same way — and for the same reason it
# lives here rather than in `app/tests`: the Qt suite runs with
# `QT_QPA_PLATFORM=offscreen` already in the environment, and that variable's
# *absence* is the whole subject.
#
# Every binary rather than `tst_window` alone, because the `ENVIRONMENT`
# property is set in a `foreach` over all of them and the trap was identical for
# each. `app/tests/TestEnvironment.h` is the fix, and a test that stops calling
# it is what this notices.
#
# `-functions` rather than a case: the fault is in the QApplication, which is
# constructed before any case is chosen, so listing the cases reaches the whole
# of it in a fraction of a second per binary. What it does *not* reach is the
# `JUSTA_THEME_FILE` half of the same default — nothing observable from outside
# says which file a run resolved, and a guard that cannot fail is worse than
# none. `TestEnvironment.h` carries the reasoning for that half.
#
#   ctest -R bare-test-invocation
#
# Run as:  bash tests/bare-test-invocation-test.sh <binary dir>
set -euo pipefail

# Under ctest on Windows, Git Bash inherits a PATH with C:\Windows\System32
# ahead of its own /usr/bin, so `find` and `timeout` are Windows' programs of
# the same name and not the ones this is written for (JAN-1145).
if [ -d /usr/bin ] && command -v cygpath >/dev/null 2>&1; then PATH="/usr/bin:$PATH"; fi

BUILD="${1:?usage: bare-test-invocation-test.sh <binary dir>}"

fail() { printf 'bare-test-invocation-test: %s\n' "$*" >&2; exit 1; }
ok()   { printf '  ok  %s\n' "$*"; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/pagedesigner-bare.XXXXXX")"
if command -v cygpath >/dev/null 2>&1; then WORK="$(cygpath -m "$WORK")"; fi
trap 'rm -rf "$WORK"' EXIT

# A throwaway HOME and XDG tree as well as no display: the colour-scheme mode
# is kept in a file the whole "just a..." collection shares, resolved from
# `$HOME` (JAN-309), so a run of this test that got the default wrong must not
# be able to reach Jan's own Appearance choice to prove it.
blind() {
    env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM -u QT_LOGGING_RULES \
        -u JUSTA_THEME_FILE -u JUSTA_SCHEME_FILE \
        HOME="$WORK/home" \
        XDG_CONFIG_HOME="$WORK/config" \
        XDG_DATA_HOME="$WORK/share" \
        "$@"
}

# Under GCC the binaries are in app/tests. Under MSVC they are in app, beside
# the application, because qt_standard_project_setup() puts every executable
# in one directory on Windows so each finds the DLLs -- and app/tests holds
# only their tst_*_autogen directories (JAN-1145).
BINARIES=()
for dir in "$BUILD/app/tests" "$BUILD/app"; do
    for exe in "$dir"/tst_*; do
        [ -f "$exe" ] && [ -x "$exe" ] || continue
        case "$(basename "$exe")" in
            *.exe) ;;
            *.*) continue ;; # .pdb, .ilk, .manifest
        esac
        BINARIES+=("$exe")
    done
    [ "${#BINARIES[@]}" -eq 0 ] || break
done
[ "${#BINARIES[@]}" -gt 0 ] \
    || fail "no tst_* binaries under $BUILD/app/tests or $BUILD/app — nothing was checked"

for exe in "${BINARIES[@]}"; do
    name="$(basename "$exe")"
    # Captured rather than piped: a pipeline's exit status is the last
    # command's, which is how a SIGABRT here reads as success. And a `timeout`,
    # because a test binary that waits for something has the machine-wide build
    # lock while it does (JAN-474).
    set +e
    out="$(blind timeout 60 "$exe" -functions 2>"$WORK/$name.err")"
    status=$?
    set -e

    [ "$status" = 0 ] || fail "$name -functions exited $status with no display\
 (134 is the SIGABRT this test is for, 124 the timeout); stderr: $(cat "$WORK/$name.err")"
    # "Printed nothing" was the other half of the symptom, and an exit status on
    # its own cannot tell a listing from a silence.
    printf '%s\n' "$out" | grep -q '()' \
        || fail "$name -functions exited 0 and listed no cases"
    ok "$name lists its cases with nothing in the environment"
done

printf 'bare-test-invocation-test: %d test binaries run bare, all answered.\n' \
       "${#BINARIES[@]}"

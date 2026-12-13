#!/usr/bin/env bash
# resolver-drift-test.sh — the vendored resolver is a fallback, not a fork.
#
# `tools/vendor/xdg-session-paths.sh` is a copy of the collection's
# `tools/xdg-session-paths.sh`, kept so the installer still runs on a machine
# with no collection checkout beside it. A copy that has drifted is a second
# answer waiting to be given — silently, and only on the machines the original
# is missing from, which are the ones nobody is watching.
#
#   ctest -R resolver-not-forked
#
# This is deliberately its own test rather than an assertion inside
# `install-destinations`. The collection is *another repository's working
# tree*: it is reset, rebased and branch-switched while this suite runs, so a
# byte-comparison against it belongs to a test that can say "the collection
# moved" rather than one whose failure reads as "the installer is broken". It
# used to live in install-test.sh, where it failed the installer's 65-second
# end-to-end test in under a second for something the installer had no part in
# (JAN-423).
#
# Run as:  bash tests/resolver-drift-test.sh <repository root>
set -euo pipefail

SRC="${1:?usage: resolver-drift-test.sh <repository root>}"
VENDORED="$SRC/tools/vendor/xdg-session-paths.sh"

fail() { printf 'resolver-drift: %s\n' "$*" >&2; exit 1; }

[ -r "$VENDORED" ] || fail "$VENDORED is missing — the installer has no fallback at all"

# The same search the installer does, through the same function, so this
# compares the copy that would really be used rather than a path guessed at
# here.
# shellcheck source=../tools/session-paths.sh
. "$SRC/tools/session-paths.sh"
pd_resolve_session_paths "$SRC" >/dev/null || fail "no resolver found at all"

if [ "$PD_RESOLVER_SOURCE" = vendored ]; then
    printf 'resolver-drift: the collection is not on this machine — nothing to compare against.\n'
    exit 0
fi

if cmp -s "$PD_RESOLVER" "$VENDORED"; then
    printf 'resolver-drift: the vendored copy is identical to %s\n' "$PD_RESOLVER"
    exit 0
fi

printf 'resolver-drift: tools/vendor/xdg-session-paths.sh has drifted from the collection:\n' >&2
printf '  %s\n' "$PD_RESOLVER" >&2
printf 'Re-copy it:\n  cp %s %s\n' "$PD_RESOLVER" "$VENDORED" >&2
diff -u "$VENDORED" "$PD_RESOLVER" >&2 || true
exit 1

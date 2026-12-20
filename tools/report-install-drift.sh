#!/usr/bin/env bash
# report-install-drift.sh — what is on this machine, now that a build has moved
# on from it.
#
#   tools/report-install-drift.sh        # silent when the install is current
#
# Run from the build: app/CMakeLists.txt attaches it to the application as a
# POST_BUILD step, so every `cmake --build` that produces a new binary ends by
# asking whether the one in Jan's menu is still it.
#
# Why this file exists
# --------------------
# `install.sh --check` has answered "is what is installed what is in this
# checkout" since it was written and **nothing has ever run it**. There was no
# caller anywhere in this tree — no workflow, no hook, no script, no line of
# documentation that asks for it — so the only way the question got asked was a
# person remembering to type it, and the measurement that this closes is what
# that cost: on 20 December 2026 `~/.local/bin/pagedesigner` was built from
# `da2095d`, **seven commits behind `origin/main`**, and those seven were the
# whole of JAN-804 — Add All, Clean Design, Auto Levels, Auto Contrast, their
# four icons and the regenerated guide. JAN-804 was `done` on the board and not
# one line of it was on Jan's disk (JAN-204, JAN-900).
#
# Here and not in a workflow, because the question is about this machine's
# ~/.local and a runner does not have one. Here and not in a hook, because a
# commit is not an install and the moment that matters is this one — a fresh
# binary exists and the installed one has just become old.
#
# A warning and not a failure. Not installing is a legitimate state: most
# builds here are a build and a test suite with no intention of touching Jan's
# menu, and a red gate on that would be a red gate nobody could clear without
# installing, which is worse than the drift. What it buys is that the drift
# stops being invisible.
#
# Silent when the install is current, for the reason install-source-guard.sh
# gives: a line of reassurance on every build is a line people stop reading.
set -uo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

# A build on a foreign machine has no ~/.local/share/pagedesigner and never
# will, so there --check is right about every file it names and none of it is
# actionable. Same suppression tools/check-all.py applies to its gate note in
# the collection.
[ -z "${CI-}" ] || exit 0

# A reference install is itself a build in a throwaway tree; it must not ask
# this question about the real one.
[ -z "${PAGEDESIGNER_REFERENCE_BUILD-}" ] || exit 0

# The build directory this was called from, so that a build in `build-dbg/` asks
# about the binary IT just produced rather than about whatever is in `build/`.
# CMake passes it; a bare run falls back to install.sh's own default.
ARGS=()
[ "$#" -ge 1 ] && ARGS=(--build-dir "$1")

# The left-hand side of `&&`, so a non-zero --check neither trips errexit nor
# needs a status variable for the quiet case.
FINDINGS="$(./install.sh "${ARGS[@]}" --check 2>&1)" && exit 0

# The findings only, and truncated. On a machine with no install at all --check
# is right about every file it names and that is dozens of them, and dozens of
# lines after every build is the shape of warning that teaches people to scroll
# past this one. The count is kept so nothing is hidden.
#
# `- ` is how --check writes a finding; the rest of what it prints is its
# verdict line and then the destination report it ends every run with. A blind
# `head` took "home /home/jan" and "config /home/jan/.config-ii" into the
# warning while leaving real findings out of it.
VERDICT="$(printf '%s\n' "$FINDINGS" | head -1)"
FOUND="$(printf '%s\n' "$FINDINGS" | sed -n 's/^  - /- /p')"
COUNT=$(printf '%s\n' "$FOUND" | grep -c .)

# Quiet when the stamp's commit is the ONLY thing that differs. Every branch is
# a commit or more ahead of what is installed for most of its life -- you
# commit, and the install is behind until you install again -- so without this
# the warning fires on a build of a branch whose commits touched nothing that
# is installed. A warning on the ordinary case is one people stop reading,
# along with the real findings beside it.
#
# Safe to pass over because of what the rest of --check is: a byte comparison
# of every installed file against a reference install built from this checkout.
# If the stamp is the only finding, every installed byte already matches, and
# the commits in between touched something that is not installed. The moment
# one of them touches the payload there is a second finding and this stops
# applying. Not applied to a payload AHEAD of or DIVERGED from this checkout:
# those are another branch's install sitting on the machine (JAN-368), which is
# nobody's ordinary state.
if [ "$COUNT" -gt 0 ] && \
   ! printf '%s\n' "$FOUND" | grep -qv 'commit(s) behind this checkout'; then
    exit 0
fi
{
    echo
    echo "!! The installed pagedesigner is not this build:"
    echo "   $VERDICT"
    if [ "$COUNT" -gt 0 ]; then
        printf '%s\n' "$FOUND" | head -6 | sed 's/^/     /'
        [ "$COUNT" -gt 6 ] && echo "     ...and $(( COUNT - 6 )) more finding(s)"
    else
        # No bullets at all: --check failed to run rather than failing. What it
        # said about that is in its opening lines.
        printf '%s\n' "$FINDINGS" | sed -n '2,5p' | sed 's/^/     /'
    fi
    echo
    echo "   ./install.sh --check          the whole of it"
    echo "   ./install.sh                  puts this build in the menu and on the PATH"
} >&2

# Always. See the header: a build that compiled is a build that compiled.
exit 0

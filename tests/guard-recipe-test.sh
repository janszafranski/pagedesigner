#!/usr/bin/env bash
# guard-recipe-test.sh — no document here hands out a guard command that cannot run.
#
#   ctest -R guard-recipe
#
# Every build and every timing on this machine is supposed to go through
# `guarded-build.sh` in the `machine-capacity-and-measurement-trust` skill, and
# agents get there by copy-pasting the recipe out of a document in this
# repository. Two shapes of that recipe do not survive the paste:
#
#   GUARD="bash ~/.paperclip/.../guarded-build.sh"   # DO NOT
#   $GUARD build --target tst_spec
#
#   1. The agent shell is zsh, which does not word-split an unquoted parameter
#      expansion, so `$GUARD` is parsed as a single command *name* and dies
#      before the wrapper is entered.
#   2. `~` does not expand inside double quotes, so even under bash the path is
#      a literal tilde.
#
# Both fail as **exit 127 naming guarded-build.sh**, which reads as "the guard
# is not installed on this box" — and the documented wrong answer to that is a
# bare `cmake --build`, the exact bypass JAN-529 exists to stop: no build lock,
# no `-j2`, and no trace for the next measurement to find. README.md carried the
# broken form for as long as CLAUDE.md carried the warning against it (JAN-923).
#
# So this is a lint and not an assertion about behaviour: the guard itself is
# outside the repository and may not be on the machine at all, and what went
# wrong was never the wrapper but the sentence describing it.
#
# What is checked is the *command a reader copies*: fenced code blocks in
# Markdown, and everything in a script that is not a comment. Text that quotes
# the broken form in order to warn against it is the point of this test and not
# a violation of it — CLAUDE.md and README.md both do, and so does the `DO NOT`
# example above, which is how this test first failed its own suite.
#
# Run as:  bash tests/guard-recipe-test.sh <repository root>
set -euo pipefail

SRC="${1:?usage: guard-recipe-test.sh <repository root>}"
cd "$SRC"

fail() { printf 'guard-recipe: %s\n' "$*" >&2; exit 1; }

# Tracked text only. An untracked scratch file is nobody's instructions, and
# git ls-files keeps this off build trees and vendored copies.
mapfile -t FILES < <(git ls-files -- '*.md' '*.sh' '*.py' 2>/dev/null || true)
[ "${#FILES[@]}" -gt 0 ] || fail "no tracked documents found — is $SRC a checkout?"

# Matched in-process with bash's own `=~`. A `grep` per line is a fork per line,
# and that put a pure-text lint over 40 seconds on a box where a timing is
# evidence; this is the same two patterns at about a second.
COMMAND_IN_VARIABLE='[A-Za-z_][A-Za-z0-9_]*=("bash |'"'"'bash )'
QUOTED_TILDE='["'"'"'][^"'"'"']*~/\.paperclip'

bad=0
for f in "${FILES[@]}"; do
    [ -r "$f" ] || continue
    case "$f" in
        *.md) fenced=0 ;;   # Markdown: only what is inside ``` … ```
        *)    fenced=1 ;;   # a script: everything but its comments
    esac
    n=0
    while IFS= read -r line; do
        n=$((n + 1))
        case "$f" in
            *.md) case "$line" in '```'*) fenced=$((1 - fenced)); continue ;; esac ;;
        esac
        [ "$fenced" -eq 1 ] || continue
        # A comment is prose, the same as Markdown outside a fence — and the
        # only reason this test can document the form it rejects.
        case "${line#"${line%%[![:space:]]*}"}" in '#'*) continue ;; esac

        # A variable holding `bash <path>` instead of the path alone.
        if [[ $line =~ $COMMAND_IN_VARIABLE ]]; then
            printf '%s:%d: command-in-a-variable — put the path in the variable and call it with bash\n' \
                   "$f" "$n" >&2
            printf '    %s\n' "$line" >&2
            bad=1
        fi

        # A tilde that will never expand, in the one path that matters.
        if [[ $line =~ $QUOTED_TILDE ]]; then
            printf '%s:%d: `~` does not expand inside quotes — spell the skill path out\n' "$f" "$n" >&2
            printf '    %s\n' "$line" >&2
            bad=1
        fi
    done < "$f"
done

if [ "$bad" -ne 0 ]; then
    printf '\nThe form that works in bash and zsh both:\n' >&2
    printf '  SKILLDIR=/home/jan/.paperclip/instances/default/skills/<company>/machine-capacity-and-measurement-trust\n' >&2
    printf '  bash "$SKILLDIR/guarded-build.sh" build --target tst_spec\n' >&2
    exit 1
fi

printf 'guard-recipe: %d tracked documents, no uncopyable guard recipe.\n' "${#FILES[@]}"

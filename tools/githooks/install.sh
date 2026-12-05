#!/bin/sh
# install.sh — install this repository's git hooks into the clone you run it in.
#
#     tools/githooks/install.sh
#
# Idempotent: run it again after pulling a change to a hook, and as often as
# you like otherwise. It only ever writes the repository's own `hooks`
# directory, never the working tree and never a global git setting.
#
# Why a copy and not `core.hooksPath`: see the header of `pre-commit`. In
# short, a relative `core.hooksPath` resolves against each worktree's checked
# out tree, which would leave a worktree sitting on `main` — the one case the
# guard exists for — with no guard at all.

set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

common=$(git rev-parse --git-common-dir 2>/dev/null) || {
    printf 'install.sh: not inside a git repository.\n' >&2
    exit 1
}
# `--git-common-dir` answers relative to the current directory, not to the top
# of the tree: `.git` from the root, `../.git` from a subdirectory of it.
case $common in
    /*) ;;
    *) common=$(CDPATH= cd -- "$common" && pwd) ;;
esac

mkdir -p "$common/hooks"

status=0
for hook in pre-commit; do
    src="$here/$hook"
    dest="$common/hooks/$hook"
    if [ -f "$dest" ] && cmp -s "$src" "$dest"; then
        printf '  %-16s already current\n' "$hook"
    else
        [ -f "$dest" ] && state=updated || state=installed
        cp "$src" "$dest"
        chmod +x "$dest"
        printf '  %-16s %s\n' "$hook" "$state"
        status=1
    fi
done

printf '\nHooks live in %s\n' "$common/hooks"
if [ "$status" -eq 1 ]; then
    printf 'Edit them in tools/githooks and re-run this script; the installed\n'
    printf 'copies are not reviewed and a fresh clone will not have them.\n'
fi

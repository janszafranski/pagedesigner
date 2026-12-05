#!/bin/sh
# install.sh — install this repository's git hooks into the clone you run it in.
#
#     tools/githooks/install.sh            install, keeping anything unrecognised
#     tools/githooks/install.sh --force    overwrite a hook this did not write
#     tools/githooks/install.sh --status   what is installed, and whether it is current
#
# Idempotent: run it again after pulling a change to a hook, and as often as
# you like otherwise. It only ever writes the repository's own `hooks`
# directory, never the working tree and never a global git setting.
#
# Why a copy and not `core.hooksPath`: see the header of `pre-commit`. In
# short, a relative `core.hooksPath` resolves against each worktree's checked
# out tree, which would leave a worktree sitting on `main` — the one case the
# main-guard exists for — with no guard at all, and would leave a worktree on a
# branch predating the hook, which is the shared tree, with none either.
#
# The cost of copying is that an updated hook in the tree is not an updated
# hook on disk. Hence `--status`. "Current" is decided by comparing content —
# the installed copy with its one added marker line taken back out, against the
# file in the tree — not by an mtime and not by a recorded hash. A hash would
# mean shelling out to `git hash-object` on every check, which is a subprocess
# this does not need and, in at least one agent runner, one that never returns.
# `cmp` answers the same question from the two files in hand.
#
# The marker line is provenance, not a version: it is how `--force` can tell a
# copy this script wrote from somebody's own hook that it must not clobber.
#
# It also installs `tools/claim-paths.sh` beside the registry in the shared
# .git directory. The hook's advice names that script, which does not exist in
# a checkout whose branch predates it — and that is the shared tree more often
# than not. Advice naming a file the reader does not have reads as the guard
# being broken.

set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
top=$(CDPATH= cd -- "$here/../.." && pwd)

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

hooks_dir="$common/hooks"
helper_target="$common/paperclip-claim-paths.sh"
marker='# --- installed by tools/githooks/install.sh; edit tools/githooks, not this copy ---'

# The hooks, by name. Not a glob over this directory: `install.sh` lives in it
# and is not a hook, and a glob would cheerfully install it as one.
hooks='pre-commit'

force=0
mode=install
case "${1-}" in
    --force)  force=1 ;;
    --status) mode=status ;;
    -h|--help) sed -n '2,6p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    '') ;;
    *) printf 'install.sh: unknown option %s\n' "$1" >&2; exit 2 ;;
esac

# -F and -x so the marker is matched as a whole line and literally; it contains
# dashes and a semicolon, and one day it will contain something a basic regular
# expression cares about.
#
# The second clause is the upgrade path from JAN-301's installer, which copied
# the hook verbatim and wrote no marker at all. Without it, every clone that
# already ran that installer would be told its hook "was not installed by this
# script" and would need `--force` — friction on a routine pull, and the kind
# that gets answered by not installing. A hook that names this file in its own
# text is a copy of this file; somebody's own unrelated hook would not claim to
# be it. If that guess is ever wrong the loss is a file reconstructible from the
# tree, which is why it is an acceptable guess and overwriting a stranger's is
# not.
ours() {
    grep -qxF -- "$marker" "$1" 2>/dev/null && return 0
    grep -qF -- 'tools/githooks/pre-commit' "$1" 2>/dev/null
}

# The installed copy is the source plus exactly one marker line. Take the line
# back out and the two files are either identical or the installation is stale.
current() {
    grep -vxF -- "$marker" "$2" 2>/dev/null | cmp -s - "$1"
}

if [ "$mode" = status ]; then
    for hook in $hooks; do
        src="$here/$hook"
        dest="$hooks_dir/$hook"
        if [ ! -f "$dest" ]; then
            printf '  %-16s not installed\n' "$hook"
        elif ! ours "$dest"; then
            printf '  %-16s a hook this did not write is in the way\n' "$hook"
        elif current "$src" "$dest"; then
            printf '  %-16s current\n' "$hook"
        else
            printf '  %-16s stale — re-run tools/githooks/install.sh\n' "$hook"
        fi
    done
    if [ ! -f "$helper_target" ]; then
        printf '  %-16s not installed\n' 'claim-paths.sh'
    elif cmp -s "$top/tools/claim-paths.sh" "$helper_target"; then
        printf '  %-16s current\n' 'claim-paths.sh'
    else
        printf '  %-16s stale — re-run tools/githooks/install.sh\n' 'claim-paths.sh'
    fi
    printf '\nHooks live in %s\n' "$hooks_dir"
    exit 0
fi

mkdir -p -- "$hooks_dir"

changed=0
for hook in $hooks; do
    src="$here/$hook"
    dest="$hooks_dir/$hook"

    if [ -f "$dest" ] && ! ours "$dest" && [ "$force" -eq 0 ]; then
        printf 'install.sh: %s already exists and was not installed by this\n' "$dest" >&2
        printf '            script; left alone (--force to replace).\n' >&2
        continue
    fi

    if [ -f "$dest" ] && ours "$dest" && current "$src" "$dest"; then
        printf '  %-16s already current\n' "$hook"
        continue
    fi

    [ -f "$dest" ] && state=updated || state=installed
    # The marker goes after the shebang, not before it: a line ahead of `#!`
    # would stop the kernel recognising the file as a script at all.
    {
        head -1 -- "$src"
        printf '%s\n' "$marker"
        tail -n +2 -- "$src"
    } >"$dest.new"
    chmod +x -- "$dest.new"
    mv -f -- "$dest.new" "$dest"
    printf '  %-16s %s\n' "$hook" "$state"
    changed=1
done

if cmp -s "$top/tools/claim-paths.sh" "$helper_target"; then
    printf '  %-16s already current\n' 'claim-paths.sh'
else
    install -m 755 -- "$top/tools/claim-paths.sh" "$helper_target"
    printf '  %-16s installed beside the claim registry\n' 'claim-paths.sh'
    changed=1
fi

printf '\nHooks live in %s\n' "$hooks_dir"
if [ "$changed" -eq 1 ]; then
    printf 'Edit them in tools/githooks and re-run this script; the installed\n'
    printf 'copies are not reviewed and a fresh clone will not have them.\n'
fi

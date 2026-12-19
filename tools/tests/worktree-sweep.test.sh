#!/usr/bin/env bash
# Does tools/worktree-sweep.sh find source work that lives only in an index?
#
#   tools/tests/worktree-sweep.test.sh                  # test the copy in tools/
#   tools/tests/worktree-sweep.test.sh <path-to-script> # or any other copy
#
# JAN-843 is the case: JAN-661's fix was reported `done` and verified while
# existing only as five staged files in the `_default` worktree. tools/merge-audit.py
# resolves a card's work products against a ref, found none, and said nothing.
#
# Two of the cases below are the mistakes that made an earlier hand-rolled sweep
# of this fleet read clean when it was not, and they are the reason this has a
# test at all rather than being four lines in a run log:
#
#   * a linked worktree's `.git` is a *file*, so `find -type d -name .git` misses
#     every worktree — that sweep saw 3 of 51 checkouts;
#   * an unresolved merge (`UU`) is staged work, and a worktree nobody can commit
#     from. Reading only `^[MARD]` scores it 0 and calls the checkout clean.
#
# Everything runs against throwaway repositories in a temp directory. It never
# reads a real worktree, so it is safe to run while work is in flight.
set -euo pipefail

script="${1:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)/worktree-sweep.sh}"
[ -x "$script" ] || { printf 'not executable: %s\n' "$script" >&2; exit 2; }

# Paperclip's git wrapper forces the four ident variables to '' when no GitHub
# identity is available (JAN-612), and an empty ident outranks both `git -c` and
# repo config, so `git commit` is exit 128 for every caller. Step around it
# rather than skipping the cases that need a commit. Same probe as
# tools/tests/claim-paths.test.sh.
probe="$(mktemp -d)"
pick_git() {
    local candidate
    for candidate in "$(command -v git)" /usr/bin/git; do
        [ -x "$candidate" ] || continue
        rm -rf -- "${probe:?}/r"; mkdir -p -- "$probe/r"
        if "$candidate" -C "$probe/r" init -q 2>/dev/null \
            && GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t \
               "$candidate" -C "$probe/r" commit -q --allow-empty -m probe 2>/dev/null; then
            printf '%s\n' "$candidate"; return 0
        fi
    done
    return 1
}
GIT="$(pick_git)" || { printf 'no git on this machine can make a commit\n' >&2; exit 2; }
rm -rf -- "$probe"

export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
export GIT_AUTHOR_NAME=worktree-sweep-test GIT_AUTHOR_EMAIL=worktree-sweep-test@localhost
export GIT_COMMITTER_NAME=worktree-sweep-test GIT_COMMITTER_EMAIL=worktree-sweep-test@localhost

tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

main="$tmp/repo"
mkdir -p -- "$main/app/src" "$main/app/tests" "$main/tools"
"$GIT" -C "$main" init -q -b main
printf 'int a;\n' >"$main/app/src/CanvasView.cpp"
printf 'int t;\n' >"$main/app/tests/tst_window.cpp"
"$GIT" -C "$main" add -A
"$GIT" -C "$main" commit -q -m first
install -m 755 -- "$script" "$main/tools/worktree-sweep.sh"
"$GIT" -C "$main" add -A && "$GIT" -C "$main" commit -q -m tool

# A linked worktree, which is the shape this is really about: `.git` here is a
# file pointing into the shared directory, not a directory of its own.
"$GIT" -C "$main" worktree add -q -b side "$tmp/side"
[ -f "$tmp/side/.git" ] || { printf 'expected a .git FILE in the linked worktree\n' >&2; exit 2; }

pass=0 fail=0
ok()  { printf '  ok    %s\n' "$1"; pass=$((pass + 1)); }
bad() { printf '  FAIL  %s\n' "$1"; printf '        %s\n' "$2"; fail=$((fail + 1)); }

sweep() { # -> status, output on stdout
    local out status
    set +e
    out="$(cd "$1" && shift && "$@" 2>&1)"
    status=$?
    set -e
    printf '%s\n' "$out"
    return $status
}

# $1 name, $2 cwd, $3 expected exit, $4 text that must appear ('' for none)
check() {
    local name="$1" cwd="$2" want="$3" needle="$4"
    local out status
    set +e
    out="$(sweep "$cwd" "$main/tools/worktree-sweep.sh")"
    status=$?
    set -e
    if [ "$status" -ne "$want" ]; then
        bad "$name" "exit $status, wanted $want — $(printf '%s' "$out" | tail -2 | tr '\n' ' ')"
        return
    fi
    if [ -n "$needle" ] && ! printf '%s' "$out" | grep -q -- "$needle"; then
        bad "$name" "output does not mention '$needle'"
        return
    fi
    ok "$name"
}

printf 'worktree-sweep.sh\n  %s\n\n' "$script"

# A clean fleet exits 0. The case a gate most often breaks is the quiet one.
check 'clean worktrees exit 0' "$main" 0 'No worktree is holding source work'

# Unstaged only: real, but ordinary work in flight. 3, not 1.
printf 'int a; int b;\n' >"$tmp/side/app/src/CanvasView.cpp"
check 'unstaged source work exits 3, not 1' "$main" 3 'Modified but unstaged'

# The JAN-843 shape. `side` is a *linked* worktree, so this also fails outright
# if worktrees are discovered by walking the filesystem for .git directories.
"$GIT" -C "$tmp/side" add app/src/CanvasView.cpp
check 'staged source work in a linked worktree exits 1' "$main" 1 'Staged, in no commit'

# ...and it is found from any worktree, because the sweep reads the shared
# worktree list rather than the one checkout it happens to be standing in.
check 'found from a sibling worktree too' "$tmp/side" 1 'Staged, in no commit'

"$GIT" -C "$tmp/side" reset -q && "$GIT" -C "$tmp/side" checkout -q -- app/src

# An unresolved merge is staged work. Build one for real: two branches that
# touch the same line, merged, left conflicted.
"$GIT" -C "$tmp/side" checkout -q -b left
printf 'int left;\n' >"$tmp/side/app/src/CanvasView.cpp"
"$GIT" -C "$tmp/side" commit -q -am left
"$GIT" -C "$tmp/side" checkout -q -b right HEAD~1
printf 'int right;\n' >"$tmp/side/app/src/CanvasView.cpp"
"$GIT" -C "$tmp/side" commit -q -am right
"$GIT" -C "$tmp/side" merge -q left >/dev/null 2>&1 || true
[ "$("$GIT" -C "$tmp/side" status --porcelain -- app/src | cut -c1-2)" = 'UU' ] \
    || { printf 'expected an unresolved merge in app/src\n' >&2; exit 2; }
check 'an unresolved merge counts as staged' "$main" 1 'Staged, in no commit'
"$GIT" -C "$tmp/side" merge --abort

# Paths outside the swept set are not the sweep's business by default.
printf 'notes\n' >"$main/README-scratch.md"
"$GIT" -C "$main" add README-scratch.md
check 'changes outside app/src and app/tests are ignored' "$main" 0 'No worktree is holding'

# ...but are reported when asked for by name.
check_paths() {
    local out status
    set +e
    out="$(cd "$main" && "$main/tools/worktree-sweep.sh" README-scratch.md 2>&1)"
    status=$?
    set -e
    [ "$status" -eq 1 ] && printf '%s' "$out" | grep -q 'README-scratch.md' \
        && ok 'an explicit path argument is swept' \
        || bad 'an explicit path argument is swept' "exit $status"
}
check_paths
"$GIT" -C "$main" reset -q && rm -f "$main/README-scratch.md"

# A registered worktree whose directory is gone is said out loud, not skipped:
# if it held staged work, that work went with the directory.
rm -rf -- "$tmp/side"
check 'a deleted worktree directory is reported' "$main" 3 'the directory is gone'

printf '\n%s passed, %s failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]

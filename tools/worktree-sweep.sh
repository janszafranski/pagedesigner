#!/usr/bin/env bash
# worktree-sweep.sh — source work that exists only as an index, in no commit.
#
#   tools/worktree-sweep.sh                    # every worktree sharing this .git
#   tools/worktree-sweep.sh app/src docs       # or only these paths
#
# Exit status is the answer, so this works as a gate beside tools/merge-audit.py:
#
#   0   no worktree is holding source work out of a commit
#   1   at least one worktree has source changes **staged** — in an index, in no
#       commit, on no branch, on no remote
#   2   the sweep itself could not run
#   3   source changes exist but none are staged — unstaged or untracked only,
#       which is ordinary work in flight and wants a human's eye, not a gate's.
#       Non-zero, and deliberately not 1, for the same reason merge-audit.py
#       separates the two: "look at this" and "this is broken" are different
#       instructions.
#
# Why this file exists
# --------------------
# tools/merge-audit.py asks whether a closed card's head commit is an ancestor
# of its default branch. That question cannot be asked of work that has no head
# commit. JAN-843: JAN-661's undo-selection fix was reported `done` and verified
# while existing only as five staged files in the `_default` worktree — no
# branch, no commit, no ref of any kind. The audit resolves work products
# against a ref, found none, and said nothing; the card read as landed. A branch
# count cannot see this class either, because there is no branch to count.
#
# This is not a freak. README's "Saying which files you are writing" records
# three separate runs handed `_default` still carrying the previous run's
# uncommitted work, the third time twelve modified files. The claim registry
# stops a run committing *somebody else's* staged work under its own card. It
# does not notice when nobody commits the work at all, which is this.
#
# One trap, because it is the reason an earlier sweep of this fleet read clean
# when it was not: a linked worktree's `.git` is a **file**, not a directory, so
# `find <roots> -type d -name .git` matches only real clones and misses every
# worktree. That sweep found 3 of 51. Worktrees are enumerated from git itself.
#
# Like tools/claim-paths.sh, this resolves the repository from its *own*
# location rather than from the caller's cwd, so running one checkout's copy of
# the script by path cannot report on a different repository (JAN-611).
set -euo pipefail

here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
repo_git="$(git -C "$here" rev-parse --path-format=absolute --git-common-dir 2>/dev/null)" || {
    printf 'worktree-sweep: %s is not in a git repository\n' "$here" >&2
    exit 2
}

# Default to the compiled source and its tests: work lost here is work that
# changes what the application does. Docs and scratch files are noisier and
# losing one is cheaper, so they are opt-in rather than swept by default.
paths=("$@")
[ "${#paths[@]}" -gt 0 ] || paths=(app/src app/tests)

staged=() unstaged=() missing=()

while IFS= read -r line; do
    case "$line" in worktree\ *) ;; *) continue ;; esac
    wt="${line#worktree }"

    if [ ! -d "$wt" ]; then
        # Registered but gone. `git worktree prune` is the fix, but say so
        # rather than skipping: a worktree deleted while holding staged work
        # took that work with it, and this is the only trace left.
        missing+=("$wt")
        continue
    fi

    # `--` keeps a path that is absent from this branch from being an error,
    # so one checkout missing app/tests does not abort the sweep.
    status="$(git -C "$wt" status --porcelain -- "${paths[@]}" 2>/dev/null)" || status=''
    [ -n "$status" ] || continue

    branch="$(git -C "$wt" rev-parse --abbrev-ref HEAD 2>/dev/null || echo '?')"
    head="$(git -C "$wt" rev-parse --short HEAD 2>/dev/null || echo '?')"

    # Column 1 is the index. Anything other than space or ? there is staged —
    # including `U`, an unresolved merge, which is staged work *and* a worktree
    # nobody can commit from until it is finished or aborted.
    n_staged="$(printf '%s\n' "$status" | grep -c '^[^ ?]' || true)"
    n_total="$(printf '%s\n' "$status" | grep -c . || true)"

    if [ "$n_staged" -gt 0 ]; then
        staged+=("$wt|$branch|$head|$n_staged|$n_total")
    else
        unstaged+=("$wt|$branch|$head|0|$n_total")
    fi
done < <(git --git-dir="$repo_git" worktree list --porcelain)

row() { # "wt|branch|head|staged|total"
    local IFS='|'; read -r wt branch head st tot <<<"$1"
    printf '  %-34s %-34s %s  staged=%s of %s\n' "${wt##*/}" "$branch" "$head" "$st" "$tot"
    git -C "$wt" status --porcelain -- "${paths[@]}" | sed 's/^/      /'
}

printf '# worktree-sweep — %s worktree(s), paths: %s\n\n' \
    "$(git --git-dir="$repo_git" worktree list | grep -c .)" "${paths[*]}"

if [ "${#staged[@]}" -gt 0 ]; then
    printf '## Staged, in no commit — work a merge audit cannot see\n\n'
    for r in "${staged[@]}"; do row "$r"; done
    printf '\nCommit it on a branch of its own, or drop it deliberately. Until it is in\n'
    printf 'a commit no card citing it is `done`: there is no ref to check and nothing\n'
    printf 'for a person to run. Content already on the default branch by another\n'
    printf 'route is debris rather than loss — check before you commit, not after.\n\n'
fi

if [ "${#unstaged[@]}" -gt 0 ]; then
    printf '## Modified but unstaged, or untracked\n\n'
    for r in "${unstaged[@]}"; do row "$r"; done
    printf '\nOrdinary work in flight on an open card. Worth a look when the card that\n'
    printf 'owns the worktree is closed.\n\n'
fi

if [ "${#missing[@]}" -gt 0 ]; then
    printf '## Registered, but the directory is gone\n\n'
    for wt in "${missing[@]}"; do printf '  %s\n' "$wt"; done
    printf '\n`git worktree prune` clears the registration. If one of these held staged\n'
    printf 'work it is gone with the directory, and this line is the only trace.\n\n'
fi

if [ "${#staged[@]}" -gt 0 ]; then
    printf 'exit 1 — staged source work in no commit\n'; exit 1
elif [ "${#unstaged[@]}" -gt 0 ]; then
    printf 'exit 3 — uncommitted source work, none of it staged\n'; exit 3
elif [ "${#missing[@]}" -gt 0 ]; then
    # Not 0: a worktree that cannot be read has not been found clean, it has
    # not been read. Same reason merge-audit.py will not exit 0 on a row it
    # could not resolve — an audit that passes vacuously is not an audit.
    printf 'exit 3 — %s registered worktree(s) could not be read\n' "${#missing[@]}"; exit 3
fi

printf 'No worktree is holding source work out of a commit.\n'

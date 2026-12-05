#!/usr/bin/env bash
# test-guard.sh — drive tools/githooks/pre-commit and tools/claim-paths.sh
# through every case they are supposed to get right.
#
#     tools/githooks/test-guard.sh
#
# It builds a throwaway repository under a temporary directory, installs the
# hooks into it with tools/githooks/install.sh, and drives real commits at it
# as several different runs. It touches nothing in this repository and nothing
# in this repository's .git — the registry it reads and writes belongs to the
# throwaway.
#
# Why this is a file and not something somebody did once by hand. Of the
# sixteen cases JAN-340 ran on the sibling project, two found bugs that reading
# the code had not:
#
#   * `covers` used a bare `case`, and a `case` that matches nothing
#     *succeeds* — so it answered yes to every pair and the hook refused every
#     commit it was asked about.
#   * the conflict line printed without a trailing newline, so the first line
#     of the advice ran into it.
#
# JAN-348 then had to fold those checks into the same hook as JAN-301's
# main-guard, which is exactly where a control-flow mistake hides: two guards,
# four early returns each, one shared exit status. Running the cases by hand
# once and writing "verified" in a commit message does not survive the next
# edit. This does.
set -uo pipefail

# No editor, no pager, no credential prompt. A clean `git merge` wants an
# editor for its message and a test suite that stops to ask for one looks
# exactly like a test suite that has hung.
export GIT_EDITOR=true
export GIT_SEQUENCE_EDITOR=true
export GIT_PAGER=cat
export GIT_TERMINAL_PROMPT=0
# An identity in the environment, not in the throwaway's config: a CI or agent
# runner may export GIT_AUTHOR_NAME etc. *empty*, and an empty one in the
# environment beats a good one in the config — every commit then dies with
# "empty ident name" and none of the cases below mean anything.
export GIT_AUTHOR_NAME='Guard Test' GIT_AUTHOR_EMAIL='guard@test.invalid'
export GIT_COMMITTER_NAME='Guard Test' GIT_COMMITTER_EMAIL='guard@test.invalid'
# ...and the identity above is only ours to set if the real git is the one that
# reads it. A Paperclip runner puts a `git` wrapper ahead of the real one on
# PATH to attach managed GitHub credentials, and that wrapper *deletes*
# GIT_AUTHOR_* and GIT_COMMITTER_* before re-setting them empty — so on a run
# with no GitHub identity every commit below dies with "empty ident name", the
# throwaway never gets a first commit, and the cases cascade into nonsense
# failures that look like the hook is broken when it is not. Nothing here
# touches a remote, so the wrapper has no work to do: drop its directory from
# PATH and let the real git see our identity. The hooks under test inherit this
# PATH too, which is the point — their own `git` calls need it as much as ours.
if [ -n "${PAPERCLIP_GITHUB_LAUNCHER_DIR:-}" ] && [ -d "$PAPERCLIP_GITHUB_LAUNCHER_DIR" ]; then
    launcher="$(cd "$PAPERCLIP_GITHUB_LAUNCHER_DIR" && pwd -P)"
    clean=''
    while IFS= read -r entry; do
        [ -n "$entry" ] || continue
        resolved="$(cd "$entry" 2>/dev/null && pwd -P)" || resolved="$entry"
        [ "$resolved" = "$launcher" ] && continue
        clean="${clean:+$clean:}$entry"
    done <<EOF
$(printf '%s\n' "$PATH" | tr ':' '\n')
EOF
    export PATH="$clean"
    unset launcher clean entry resolved
fi
# No global or system config, and no inherited `-c` overrides: the throwaway's
# own config is the only one, so a developer's `commit.gpgsign` or `merge.tool`
# cannot change what these cases mean. GIT_CONFIG_COUNT is what git reads to
# know how many GIT_CONFIG_KEY_n to pick up, so clearing it clears all of them.
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null
unset GIT_CONFIG_COUNT GIT_CONFIG_PARAMETERS
# The hooks read PAPERCLIP_RUN_ID; every case sets it explicitly, so an
# inherited one from the surrounding run must not leak in as a default.
unset PAPERCLIP_RUN_ID PAPERCLIP_AGENT_ID PAPERCLIP_TASK_ID
unset PAGEDESIGNER_CLAIM_TTL_HOURS PAGEDESIGNER_SKIP_CLAIM_CHECK

cd "$(dirname "$0")/../.."
tools_dir="$PWD"

work="$(mktemp -d "${TMPDIR:-/tmp}/pd-test-guard.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT

pass=0
fail=0
failed_names=()

ok() { printf '  \033[32mok\033[0m   %s\n' "$1"; pass=$((pass + 1)); }
no() { printf '  \033[31mFAIL\033[0m %s\n' "$1"; printf '       %s\n' "$2"; fail=$((fail + 1)); failed_names+=("$1"); }

# Every assertion is "this command should succeed / should fail", so the two
# below are the whole vocabulary. They capture output so a failure can show
# what actually happened instead of just a number.
expect_ok() {
    local name="$1"; shift
    local out rc
    out="$("$@" 2>&1)"; rc=$?
    if [ "$rc" -eq 0 ]; then ok "$name"; else no "$name" "expected success, got rc=$rc: ${out//$'\n'/ | }"; fi
}
expect_fail() {
    local name="$1"; shift
    local out rc
    out="$("$@" 2>&1)"; rc=$?
    if [ "$rc" -ne 0 ]; then ok "$name"; else no "$name" "expected failure, got rc=0: ${out//$'\n'/ | }"; fi
}
expect_match() {
    local name="$1" pattern="$2"; shift 2
    local out
    out="$("$@" 2>&1)" || true
    if printf '%s' "$out" | grep -q -- "$pattern"; then
        ok "$name"
    else
        no "$name" "expected output matching /$pattern/, got: ${out//$'\n'/ | }"
    fi
}

# --- the throwaway repository ----------------------------------------------

repo="$work/repo"
mkdir -p "$repo"
cd "$repo"
git init -q -b main .
git config user.email guard@test.invalid
git config user.name 'Guard Test'
git config commit.gpgsign false

mkdir -p tools/githooks docs app/src
cp "$tools_dir/tools/claim-paths.sh" tools/claim-paths.sh
cp "$tools_dir/tools/githooks/pre-commit" tools/githooks/pre-commit
cp "$tools_dir/tools/githooks/install.sh" tools/githooks/install.sh
chmod +x tools/claim-paths.sh tools/githooks/pre-commit tools/githooks/install.sh

printf 'one\n' > app/src/one.cpp
printf 'two\n' > app/src/two.cpp
printf 'spec\n' > docs/UI-SPEC.md
git add -A
git commit -q --no-verify -m 'base'
git switch -qc jan-999-work

# Installing is itself the first thing that has to work.
printf '\ninstalling into the throwaway:\n'
expect_ok 'install.sh installs'                 tools/githooks/install.sh
expect_match 'install.sh --status says current' 'pre-commit *current' tools/githooks/install.sh --status
expect_match 'install.sh re-run is idempotent'  'already current' tools/githooks/install.sh
expect_match '--status covers claim-paths.sh'   'claim-paths.sh *current' tools/githooks/install.sh --status
[ -x .git/hooks/pre-commit ] && ok 'hook is executable in .git/hooks' \
    || no 'hook is executable in .git/hooks' 'not present or not +x'
[ -x .git/paperclip-claim-paths.sh ] && ok 'claim-paths.sh installed beside registry' \
    || no 'claim-paths.sh installed beside registry' 'not present or not +x'

# --status has to be honest about a hook that has moved on in the tree, which
# is the whole reason it exists: copying means an edit here is not an edit there.
printf '# a later edit\n' >> tools/githooks/pre-commit
expect_match '--status notices a stale hook'  'pre-commit *stale' tools/githooks/install.sh --status
expect_match 'a stale hook reinstalls as updated'  'pre-commit *updated' tools/githooks/install.sh
expect_match '...and is current again'  'pre-commit *current' tools/githooks/install.sh --status
git checkout -q -- tools/githooks/pre-commit
tools/githooks/install.sh >/dev/null

# JAN-301's installer copied the hook with no marker. A clone that ran it has
# a marker-less copy of our own guard installed, and pulling this change must
# upgrade it rather than demand --force.
printf '#!/bin/sh\n# The guard is tools/githooks/pre-commit (JAN-290, JAN-301).\nexit 0\n' \
    > .git/hooks/pre-commit
expect_match 'a marker-less copy of our own hook is stale, not foreign' \
    'pre-commit *stale' tools/githooks/install.sh --status
expect_match 'and it upgrades without --force' 'pre-commit *updated' tools/githooks/install.sh
expect_match '...and is current after the upgrade' 'pre-commit *current' tools/githooks/install.sh --status

# A hook somebody else wrote is not ours to overwrite without being told.
printf '#!/bin/sh\nexit 0\n' > .git/hooks/pre-commit
expect_match '--status reports a foreign hook'  'did not write' tools/githooks/install.sh --status
expect_match 'a foreign hook is left alone'     'left alone'    tools/githooks/install.sh
expect_match '--force replaces a foreign hook'  'pre-commit *updated' tools/githooks/install.sh --force
expect_match '...and is current after --force'  'pre-commit *current' tools/githooks/install.sh --status

# Two identities. `claim` and `commit` run as whichever is asked for; the hook
# reads PAPERCLIP_RUN_ID out of the environment exactly as it would in Paperclip.
claim()  { local who="$1"; shift; env PAPERCLIP_RUN_ID="$who" tools/claim-paths.sh "$@"; }
commit() { local who="$1"; shift; env PAPERCLIP_RUN_ID="$who" git commit -q -m "${1:-c}"; }

reset_state() {
    rm -rf .git/paperclip-claims
    git reset -q
    git checkout -q -- . 2>/dev/null || true
}

# --- claim-paths.sh, at claim time -----------------------------------------

printf '\nclaiming:\n'
reset_state
expect_ok   '1  a run claims two paths'          claim runA app/src/one.cpp docs/UI-SPEC.md
expect_fail '2  a second run is refused the same path'  claim runB app/src/one.cpp
expect_fail '3  a superset claim is refused'     claim runB app/src
expect_fail '4  a subpath of a dir claim is refused' env _=_ sh -c '
    PAPERCLIP_RUN_ID=runC tools/claim-paths.sh app 2>/dev/null &&
    PAPERCLIP_RUN_ID=runD tools/claim-paths.sh app/src/two.cpp'
expect_ok   '5  an unrelated path is claimable'  claim runB app/src/two.cpp
expect_ok   '6  --add extends a claim'           claim runA docs
expect_match '7  --list names the holder'        'runA' claim runB --list
expect_match '8  --list shows this run'          'this run (runB)' claim runB --list
expect_ok   '9  --release drops a claim'         claim runB --release
expect_ok   '10 the released path is claimable'  claim runB app/src/two.cpp

# --- the hook: somebody else's claim ---------------------------------------

printf '\nthe hook, on somebody else'"'"'s claim:\n'
reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/one.cpp
git add app/src/one.cpp
expect_fail '11 refused: stages a path another run holds'  commit runB
expect_match '12 the refusal names the path and the holder' 'app/src/one.cpp *run runA' commit runB

# The bug JAN-340's suite found: the conflict line needs its own newline or the
# advice runs into it. One blank line between the list and the advice.
expect_match '13 the refusal is not run together on one line' \
    'git restore --staged' commit runB

reset_state
claim runA app/src >/dev/null
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_fail '14 a directory claim covers a child'  commit runB

# --- the hook: outside the run's own claim ---------------------------------

printf '\nthe hook, on the run'"'"'s own claim:\n'
reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/one.cpp
printf 'edit\n' >> docs/UI-SPEC.md
git add -A
expect_fail '15 refused: stages a path this run did not claim'  commit runA
expect_match '16 the refusal names the stray path'  'docs/UI-SPEC.md' commit runA

reset_state
claim runA app/src/one.cpp docs/UI-SPEC.md >/dev/null
printf 'edit\n' >> app/src/one.cpp
printf 'edit\n' >> docs/UI-SPEC.md
git add -A
expect_ok '17 allowed: everything staged was claimed'  commit runA

# --- the hook: a run that claimed nothing ----------------------------------

printf '\nthe hook, on a run that claimed nothing:\n'
reset_state
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '18 an unclaimed run is passed through'  commit runZ

reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '19 unclaimed run, untouched path: passed through'  commit runZ

# --- the hook: a stale claim ------------------------------------------------

printf '\nthe hook, on a stale claim:\n'
reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/one.cpp
git add app/src/one.cpp
touch -d '9 hours ago' .git/paperclip-claims/runA.claim
expect_ok '20 a claim past the TTL is ignored'  commit runB
# ...and that it was the age and not something else that made the difference:
reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/one.cpp
git add app/src/one.cpp
touch -d '9 hours ago' .git/paperclip-claims/runA.claim
expect_fail '21 a longer TTL brings the same claim back'  \
    env PAGEDESIGNER_CLAIM_TTL_HOURS=24 PAPERCLIP_RUN_ID=runB git commit -q -m c

# --- the hook: the override -------------------------------------------------

printf '\nthe hook, overridden:\n'
reset_state
claim runA app/src/one.cpp >/dev/null
printf 'edit\n' >> app/src/one.cpp
git add app/src/one.cpp
expect_ok '22 PAGEDESIGNER_SKIP_CLAIM_CHECK=1 commits anyway'  \
    env PAGEDESIGNER_SKIP_CLAIM_CHECK=1 PAPERCLIP_RUN_ID=runB git commit -q -m c

# --- the hook: replayed commits --------------------------------------------
#
# A merge, rebase or cherry-pick stages what the operation replays, which is
# nobody's `git add`. Each is driven into conflict on purpose: a clean merge
# runs `pre-merge-commit`, not `pre-commit`, so only the conflicted case
# actually reaches this hook, and it is the case that would misfire.

printf '\nthe hook, on replayed commits:\n'
reset_state
git switch -q jan-999-work
git switch -qc jan-999-side
printf 'side\n' >> app/src/one.cpp
env PAPERCLIP_RUN_ID=runZ git commit -qam side
git switch -q jan-999-work
printf 'work\n' >> app/src/one.cpp
env PAPERCLIP_RUN_ID=runZ git commit -qam work
claim runA app/src/one.cpp >/dev/null
git merge -q --no-edit jan-999-side >/dev/null 2>&1 || true
printf 'resolved\n' > app/src/one.cpp
git add app/src/one.cpp
[ -e .git/MERGE_HEAD ] && ok '23 the conflicted merge is mid-flight' \
    || no '23 the conflicted merge is mid-flight' 'no MERGE_HEAD'
expect_ok '24 concluding a merge is passed through'  commit runB
rm -rf .git/paperclip-claims

reset_state
git switch -qC jan-999-rebase jan-999-work~1
printf 'rebase-me\n' >> app/src/one.cpp
env PAPERCLIP_RUN_ID=runZ git commit -qam 'to rebase'
claim runA app/src/one.cpp >/dev/null
git rebase jan-999-work >/dev/null 2>&1 || true
if [ -e .git/rebase-merge ] || [ -e .git/rebase-apply ]; then
    # A resolution that matches HEAD leaves nothing to commit, and `git commit`
    # then fails for that reason rather than because the hook refused — which
    # reads as a guard bug and is not one. Each resolution below is unique.
    printf 'resolved-rebase\n' > app/src/one.cpp
    git add app/src/one.cpp
    expect_ok '25 concluding a rebase is passed through'  commit runB
    git rebase --quit >/dev/null 2>&1 || true
else
    no '25 concluding a rebase is passed through' 'rebase did not stop on a conflict'
fi
rm -rf .git/paperclip-claims
git rebase --abort >/dev/null 2>&1 || true
git switch -q jan-999-work

reset_state
claim runA app/src/one.cpp >/dev/null
git cherry-pick jan-999-side >/dev/null 2>&1 || true
if [ -e .git/CHERRY_PICK_HEAD ]; then
    printf 'resolved-cherry\n' > app/src/one.cpp
    git add app/src/one.cpp
    expect_ok '26 concluding a cherry-pick is passed through'  commit runB
else
    no '26 concluding a cherry-pick is passed through' 'cherry-pick did not stop on a conflict'
fi
git cherry-pick --quit >/dev/null 2>&1 || true
rm -rf .git/paperclip-claims

# --- the main-guard, which must still fire ---------------------------------

printf '\nthe main-guard:\n'
reset_state
git switch -q jan-999-work
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '27 a commit on a branch is allowed'  commit runZ

git switch -q main
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_fail '28 a direct commit onto main is refused'  commit runZ
expect_match '29 the refusal explains itself'  'Refusing a direct commit onto main'  commit runZ
expect_ok   '30 --no-verify commits onto main anyway'  git commit -q --no-verify -m 'meant it'

# The two guards are independent: skipping the claim check must not skip this.
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_fail '31 SKIP_CLAIM_CHECK does not disarm the main-guard'  \
    env PAGEDESIGNER_SKIP_CLAIM_CHECK=1 PAPERCLIP_RUN_ID=runZ git commit -q -m c

# Both wrong at once: one invocation, both complaints, one refusal.
claim runA app/src/two.cpp >/dev/null
expect_match '32 on main and over a claim: main-guard reported'  \
    'Refusing a direct commit onto main'  commit runB
expect_match '33 on main and over a claim: claim reported too'  \
    'stages work another run owns'  commit runB
rm -rf .git/paperclip-claims
git reset -q --hard >/dev/null

# Concluding a *conflicted* merge onto main is the landing path the guard tells
# you to use. A clean merge never reaches pre-commit at all, so this is the only
# case where the main-guard could block a merge — and it must not.
git switch -q main
git reset -q --hard >/dev/null
git switch -qC jan-999-land main
printf 'landing\n' >> app/src/one.cpp
env PAPERCLIP_RUN_ID=runZ git commit -qam landing
git switch -q main
printf 'mainward\n' >> app/src/one.cpp
git commit -q --no-verify -am mainward
git merge -q --no-edit jan-999-land >/dev/null 2>&1 || true
if [ -e .git/MERGE_HEAD ]; then
    printf 'resolved\n' > app/src/one.cpp
    git add app/src/one.cpp
    expect_ok '34 concluding a conflicted merge onto main is allowed'  commit runZ
else
    no '34 concluding a conflicted merge onto main is allowed' 'merge did not conflict'
    git merge --abort >/dev/null 2>&1 || true
fi

# A detached HEAD is not main and is not a branch; it must not be refused by
# the main-guard, which reads a symbolic ref that is not there.
git switch -q main
git reset -q --hard >/dev/null
git switch -q --detach
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '35 a commit on a detached HEAD is allowed'  commit runZ

# --- an empty registry, and no registry ------------------------------------

printf '\nedge cases:\n'
git switch -q jan-999-work
git reset -q --hard >/dev/null
rm -rf .git/paperclip-claims
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '36 no registry at all: passed through'  commit runZ

git reset -q --hard >/dev/null
mkdir -p .git/paperclip-claims
printf 'edit\n' >> app/src/two.cpp
git add app/src/two.cpp
expect_ok '37 an empty registry: passed through'  commit runZ

git reset -q --hard >/dev/null
claim runA app/src/one.cpp >/dev/null
expect_ok '38 nothing staged: passed through'  env PAPERCLIP_RUN_ID=runA git commit -q --allow-empty -m empty

# --- verdict ----------------------------------------------------------------

printf '\n%d passed, %d failed\n' "$pass" "$fail"
if [ "$fail" -gt 0 ]; then
    printf 'failed: %s\n' "${failed_names[*]}"
    exit 1
fi

#!/usr/bin/env bash
# Does tools/workspace-reap.py see what a closed card is holding, and refuse to
# pass when it cannot?
#
#   tools/tests/workspace-reap.test.sh                  # test the copy in tools/
#   tools/tests/workspace-reap.test.sh <path-to-script> # or any other copy
#
# JAN-953 is the case: 256 directories, 111 GB, 255 of them on a closed card,
# `/home` at 83%. Three properties had to hold for that to accumulate unseen,
# and each of them is a case below, because each is a way this tool could be
# written to read clean on the same 111 GB:
#
#   * **All three kinds, or it sees a third of it.** Of the 255 stale
#     directories, 113 were linked worktrees, 59 were full clones and 79 were
#     not git at all. A linked worktree's `.git` is a *file* and a clone's is a
#     directory, so a sweep enumerating `git worktree list` finds 113 and a
#     sweep testing `-d .git` finds 59. The first case asserts all three are
#     counted, and the retire cases assert all three are removable.
#   * **Unread is never clean.** A card absent from the board read must not
#     come back "not closed", be retained, and look like caution. It is exit 2.
#   * **Exit 0 is not a resting state.** The floor/budget cases pin the three
#     thresholds, because a tool whose green is the default is
#     tools/report-install-drift.sh again — exit 0 through eleven cards while
#     the drift it was named for was present throughout.
#
# The destructive half cannot be exercised against the real board or the real
# workspace roots: doing so would delete real work to prove it can. So every
# case below runs against throwaway repositories in a temp directory, with
# `--root`, `--board-json` and `--canonical` pointing at them. It never reads a
# real workspace root and never reaches the API, so it is safe to run while
# work is in flight.
set -euo pipefail

script="${1:-$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)/workspace-reap.py}"
[ -r "$script" ] || { printf 'not readable: %s\n' "$script" >&2; exit 2; }

# Paperclip's git wrapper forces the four ident variables to '' when no GitHub
# identity is available (JAN-612), and an empty ident outranks both `git -c`
# and repo config, so `git commit` is exit 128 for every caller. Step around it
# rather than skipping the cases that need a commit. Same probe as
# tools/tests/worktree-sweep.test.sh and tools/tests/claim-paths.test.sh.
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
export GIT_AUTHOR_NAME=workspace-reap-test GIT_AUTHOR_EMAIL=workspace-reap-test@localhost
export GIT_COMMITTER_NAME=workspace-reap-test GIT_COMMITTER_EMAIL=workspace-reap-test@localhost

tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT

pass=0 fail=0
ok()  { printf '  ok    %s\n' "$1"; pass=$((pass + 1)); }
bad() { printf '  FAIL  %s\n' "$1"; printf '        %s\n' "$2"; fail=$((fail + 1)); }

# The canonical clone everything is measured against: `origin/main` has to be a
# real remote-tracking ref, so this is a bare "origin" with a clone in front.
origin="$tmp/origin.git"
"$GIT" init -q --bare -b main "$origin"
canon="$tmp/canon"
"$GIT" clone -q "$origin" "$canon"
printf 'int a;\n' >"$canon/a.cpp"
"$GIT" -C "$canon" add -A && "$GIT" -C "$canon" commit -q -m first
"$GIT" -C "$canon" push -q origin main

# One workspace root, built to hold one of each kind. Names carry the card, the
# way the real ones do.
root="$tmp/ws"
mkdir -p "$root"

# (1) a linked worktree of the canonical clone — `.git` is a FILE
"$GIT" -C "$canon" worktree add -q -b jan100-work "$root/jan100-pd"
[ -f "$root/jan100-pd/.git" ] || { printf 'expected a .git FILE in the worktree\n' >&2; exit 2; }
# (2) a full clone — `.git` is a DIRECTORY
"$GIT" clone -q "$origin" "$root/jan200-ga"
[ -d "$root/jan200-ga/.git" ] || { printf 'expected a .git DIRECTORY in the clone\n' >&2; exit 2; }
# (3) not git at all: build output plus one script that exists nowhere else
mkdir -p "$root/jan300-shots/build"
printf 'binary\n' >"$root/jan300-shots/build/app.o"
printf 'echo shoot\n' >"$root/jan300-shots/shoot.sh"
printf 'int generated;\n' >"$root/jan300-shots/build/mocs_compilation.cpp"
# (4) an open card, which must survive everything
mkdir -p "$root/jan400-open"; printf 'live\n' >"$root/jan400-open/notes.txt"
# (5) no card in the name at all — not this tool's business either way. A full
# clone parked on a *closed* card's branch, which is `pd-clean-clone` exactly:
# the branch must not be read as ownership, or standing furniture gets reaped.
"$GIT" clone -q "$origin" "$root/scratchpad"
"$GIT" -C "$root/scratchpad" checkout -q -b jan100-work-parked

board="$tmp/board.json"
cat >"$board" <<'JSON'
{"JAN-100": "done", "JAN-200": "cancelled", "JAN-300": "done",
 "JAN-400": "in_progress"}
JSON

# Every case needs both the output and the exit status, and `set -e` must not
# eat a deliberately non-zero one. `reap` leaves them in $out and $st.
out='' st=0
reap() {
    set +e
    out="$(python3 "$script" --root "$root" --board-json "$board" \
             --canonical "$(basename "$origin" .git)=$canon" \
             --filesystem "$tmp" "$@" 2>&1)"
    st=$?
    set -e
}

printf 'workspace-reap.py\n  %s\n\n' "$script"

# --- what it can see -------------------------------------------------------

# The case that would have caught the 111 GB. All three kinds, counted.
names='jan100-pd jan200-ga jan300-shots jan400-open scratchpad'
field() { # $1 = row key; reads the --json run on stdin
    python3 -c '
import json, sys
key = sys.argv[1]
rows = json.load(sys.stdin)["rows"]
by = {r["name"]: r[key] for r in rows}
print(" ".join("%s:%s" % (n, by.get(n, "MISSING")) for n in sys.argv[2:]))
' "$@"
}

reap --json --floor 0 --budget 999999
kinds="$(printf '%s' "$out" | field kind $names)"
if [ "$kinds" = 'jan100-pd:worktree jan200-ga:clone jan300-shots:plain jan400-open:plain scratchpad:clone' ]; then
    ok 'all three kinds are enumerated and classified (worktree/clone/plain)'
else
    bad 'all three kinds are enumerated and classified' "got: $kinds"
fi

# A closed card's directory is reclaimable; an open one's is not; one with no
# card in its *name* is neither — even when its branch names a closed card,
# which is the `pd-clean-clone` case the first real run of this tool found.
verdicts="$(printf '%s' "$out" | field verdict $names)"
if [ "$verdicts" = 'jan100-pd:closed jan200-ga:closed jan300-shots:closed jan400-open:open scratchpad:not-a-card' ]; then
    ok 'closed, open and not-a-card are told apart (cancelled counts as closed)'
else
    bad 'closed, open and not-a-card are told apart' "got: $verdicts"
fi

# The same tree again, said plainly: a branch may veto a removal, never
# authorise one. `scratchpad` is on jan100-work-parked and JAN-100 is `done`.
branches="$(printf '%s' "$out" | field branch scratchpad)"
if [ "$branches" = 'scratchpad:jan100-work-parked' ]; then
    ok 'a closed card on the branch does not make a nameless tree reclaimable'
else
    bad 'a closed card on the branch does not make a nameless tree reclaimable' \
        "branch read as: $branches"
fi

# --- unread is never clean -------------------------------------------------

# A card the board does not mention. The failure being tested is the plausible
# one: resolve it to "not closed", retain it, and report a clean sweep.
mkdir -p "$root/jan900-missing"
reap --floor 0 --budget 999999
if [ "$st" -eq 2 ] && printf '%s' "$out" | grep -q 'jan900-missing'; then
    ok 'a card absent from the board is exit 2, and is named'
else
    bad 'a card absent from the board is exit 2, and is named' "exit $st"
fi

# ...and `--retire` will not remove it either, however much space it holds.
# Everything else is held open for this one call, so the unresolved directory
# is the only candidate and its survival cannot be a side effect of some other
# gate — and so this does not consume the trees the retire cases below need.
cat >"$board" <<'JSON'
{"JAN-100": "in_progress", "JAN-200": "in_progress", "JAN-300": "in_progress",
 "JAN-400": "in_progress"}
JSON
reap --retire --floor 0 --budget 999999
if [ -d "$root/jan900-missing" ] && [ "$st" -eq 2 ]; then
    ok '--retire leaves an unresolved card alone and still exits 2'
else
    bad '--retire leaves an unresolved card alone' "exit $st, dir present: $([ -d "$root/jan900-missing" ] && echo yes || echo no)"
fi
rmdir "$root/jan900-missing"
cat >"$board" <<'JSON'
{"JAN-100": "done", "JAN-200": "cancelled", "JAN-300": "done",
 "JAN-400": "in_progress"}
JSON

# An unreadable board is not an empty one.
set +e
python3 "$script" --root "$root" --board-json /nonexistent/board.json >/dev/null 2>&1; st=$?
set -e
[ "$st" -eq 2 ] && ok 'a board that cannot be read is exit 2' \
                || bad 'a board that cannot be read is exit 2' "exit $st"

# A root that does not exist is not an empty root.
set +e
python3 "$script" --root "$tmp/no-such-root" --board-json "$board" >/dev/null 2>&1; st=$?
set -e
[ "$st" -eq 2 ] && ok 'a workspace root that does not exist is exit 2' \
                || bad 'a workspace root that does not exist is exit 2' "exit $st"

# --- exit 0 is not a resting state -----------------------------------------

# Everything here is tiny, so a floor above it is the only way to reach 0 — and
# reaching it must also require nothing wanting attention.
reap --floor 1 --budget 2
[ "$st" -eq 0 ] && ok 'under the floor, with nothing to flag, is exit 0' \
                || bad 'under the floor is exit 0' "exit $st"

# Floor at zero: closed cards hold *something*, which is 3 and not 0.
reap --floor 0 --budget 999999
[ "$st" -eq 3 ] && ok 'any reclaimable space above the floor is exit 3' \
                || bad 'above the floor is exit 3' "exit $st"

# Budget at zero: the serious one.
reap --floor 0 --budget 0
[ "$st" -eq 1 ] && ok 'at or above the budget is exit 1' \
                || bad 'at or above the budget is exit 1' "exit $st"

# A full filesystem is exit 1 on its own, whatever the sprawl is.
reap --floor 999999 --budget 999999 --full 0
[ "$st" -eq 1 ] && ok 'a filesystem at or over --full is exit 1 by itself' \
                || bad 'a full filesystem is exit 1' "exit $st"

# --- what --retire does, and does not, touch -------------------------------

# Uncommitted work in a closed card's tree, and a commit that is on no remote:
# the two things JAN-953 said must be snapshotted before anything is removed.
printf 'int a; int uncommitted;\n' >"$root/jan100-pd/a.cpp"
printf 'scratch\n' >"$root/jan100-pd/untracked.txt"
printf 'int b;\n' >"$root/jan200-ga/b.cpp"
"$GIT" -C "$root/jan200-ga" add -A
"$GIT" -C "$root/jan200-ga" commit -q -m 'never pushed'

snaps="$tmp/snapshots"
# A process standing in a closed card's tree: the floor somebody is on.
mkdir -p "$snaps"
( cd "$root/jan300-shots" && exec sleep 60 ) & guard=$!
sleep 0.5

reap --retire --snapshot-dir "$snaps" --floor 0 --budget 999999
retire_out="$out"
kill "$guard" 2>/dev/null || true; wait "$guard" 2>/dev/null || true

[ -d "$root/jan400-open" ] && ok '--retire leaves an open card alone' \
                           || bad '--retire leaves an open card alone' 'it was removed'
[ -d "$root/scratchpad" ] && ok '--retire leaves a directory with no card alone' \
                          || bad '--retire leaves a directory with no card alone' 'it was removed'
[ -d "$root/jan300-shots" ] && ok '--retire will not remove a tree a process is standing in' \
                            || bad '--retire will not remove a tree a process is standing in' 'it was removed'
printf '%s' "$retire_out" | grep -q 'running process is in it' \
    && ok '...and says so' || bad '...and says so' 'no such line'

[ ! -d "$root/jan100-pd" ] && ok '--retire removes a closed card'"'"'s linked worktree' \
                           || bad '--retire removes a closed card'"'"'s worktree' 'still there'
[ ! -d "$root/jan200-ga" ] && ok '--retire removes a closed card'"'"'s full clone' \
                           || bad '--retire removes a closed card'"'"'s clone' 'still there'

# `git worktree list` must not be left claiming a directory that is gone: that
# is the state tools/worktree-sweep.sh reports as "registered, but gone".
if "$GIT" -C "$canon" worktree list | grep -q 'jan100-pd'; then
    bad 'the worktree registry is left honest' 'jan100-pd is still registered'
else
    ok 'the worktree registry is left honest (git worktree remove, then prune)'
fi

# The snapshots: a patch for the uncommitted work, a bundle for the commit that
# was on no remote, and the one script from the directory that was not git.
ls "$snaps" >"$tmp/snaps.txt" 2>/dev/null || true
grep -q 'jan100-pd-UNCOMMITTED-.*\.tracked\.patch' "$tmp/snaps.txt" \
    && ok 'uncommitted tracked work is snapshotted as a patch' \
    || bad 'uncommitted tracked work is snapshotted' "$(tr '\n' ' ' <"$tmp/snaps.txt")"
grep -q 'jan100-pd-UNCOMMITTED-.*\.untracked\.tar\.gz' "$tmp/snaps.txt" \
    && ok 'untracked files are snapshotted as a tarball' \
    || bad 'untracked files are snapshotted' "$(tr '\n' ' ' <"$tmp/snaps.txt")"
grep -q 'jan200-ga-UNLANDED-.*\.bundle' "$tmp/snaps.txt" \
    && ok 'a commit that is on no remote is bundled' \
    || bad 'a commit on no remote is bundled' "$(tr '\n' ' ' <"$tmp/snaps.txt")"

# The patch has to be the work, not an empty file. A snapshot that restores
# nothing is the same silence as no snapshot.
patch="$snaps/$(grep -m1 'jan100-pd-UNCOMMITTED-.*\.tracked\.patch' "$tmp/snaps.txt")"
if [ -s "$patch" ] && grep -q 'int uncommitted' "$patch"; then
    ok 'the snapshot patch actually contains the uncommitted change'
else
    bad 'the snapshot patch contains the change' "$patch"
fi

# ...and the bundle has to carry the commit, and be restorable.
#
# `--not origin/main` makes a *thin* bundle: it holds the commits the canonical
# clone does not have and names the rest as prerequisites, which is why 18 of
# these cost 2 MB in total rather than 18 clones' worth. The price is that it
# verifies only against a repository that has those prerequisites — the
# canonical clone it was cut against. Verified there deliberately, because
# "verify it from anywhere" is a property these snapshots do not have and a
# test that asserted it would be asserting the wrong thing.
bundle="$snaps/$(grep -m1 'jan200-ga-UNLANDED-.*\.bundle' "$tmp/snaps.txt")"
if "$GIT" -C "$canon" bundle verify "$bundle" >/dev/null 2>&1 \
   && "$GIT" -C "$canon" bundle list-heads "$bundle" | grep -q .; then
    ok 'the bundle verifies against the canonical clone and carries a head'
else
    bad 'the bundle verifies against the canonical clone' \
        "$("$GIT" -C "$canon" bundle verify "$bundle" 2>&1 | tail -2 | tr '\n' ' ')"
fi

# The commit itself must come back, not just a verifiable envelope. The only
# ref in the bundle is `HEAD` — `git bundle create <out> HEAD --not origin/main`
# writes exactly what it was asked for, and `HEAD` is not under `refs/`, so a
# `refs/*` refspec matches nothing and restores nothing while looking fine.
if "$GIT" -C "$canon" fetch -q "$bundle" 'HEAD:refs/reaptest/head' 2>/dev/null \
   && "$GIT" -C "$canon" log --format=%s -1 refs/reaptest/head 2>/dev/null \
        | grep -q 'never pushed'; then
    ok 'the bundled commit is recoverable from it'
else
    bad 'the bundled commit is recoverable' 'fetch from the bundle did not restore it'
fi

# --- the unrecoverable class ----------------------------------------------

# A directory that is not git has no ref anywhere: its scripts and patches are
# the only thing in the whole sweep that cannot be recovered from a remote.
# JAN-953 found 324 such files, five of them `.patch` files held nowhere else.
rm -rf "$root/jan100-pd" "$root/jan200-ga" 2>/dev/null || true
cat >"$board" <<'JSON'
{"JAN-300": "done", "JAN-400": "in_progress"}
JSON
reap --retire --snapshot-dir "$snaps" --floor 0 --budget 999999
scratch="$(ls "$snaps" | grep -m1 'jan300-shots-SCRATCH-.*\.tar\.gz')"
if [ -n "$scratch" ] && tar -tzf "$snaps/$scratch" | grep -qx 'shoot.sh'; then
    if tar -tzf "$snaps/$scratch" | grep -q 'mocs_compilation.cpp\|app\.o'; then
        bad 'build output is excluded from the scratch archive' \
            "$(tar -tzf "$snaps/$scratch" | tr '\n' ' ')"
    else
        ok 'a non-git directory keeps its scripts and drops its build output'
    fi
else
    bad 'a non-git directory keeps its scripts' "archive: ${scratch:-none}"
fi
[ ! -d "$root/jan300-shots" ] && ok '--retire removes a closed card'"'"'s non-git directory' \
                              || bad '--retire removes a non-git directory' 'still there'

# --- --dry-run changes nothing ---------------------------------------------

mkdir -p "$root/jan500-pd"; printf 'x\n' >"$root/jan500-pd/x.txt"
cat >"$board" <<'JSON'
{"JAN-400": "in_progress", "JAN-500": "done"}
JSON
before="$(ls "$root" | sort | tr '\n' ' ')"
reap --retire --dry-run --snapshot-dir "$snaps" --floor 0 --budget 999999
after="$(ls "$root" | sort | tr '\n' ' ')"
if [ "$before" = "$after" ] && printf '%s' "$out" | grep -q 'would remove'; then
    ok '--dry-run says what it would remove and removes none of it'
else
    bad '--dry-run removes nothing' "before=[$before] after=[$after]"
fi

printf '\n%s passed, %s failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]

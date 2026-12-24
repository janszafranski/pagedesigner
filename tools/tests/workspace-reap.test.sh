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
# JAN-961 added `~/src` and `/var/tmp` to the roots, where a card's tree sits
# among standing furniture rather than alone, and the last section below is that
# card's cases. The one that matters most is the first of them: `--snapshot-dir`
# defaults to `~/src`, so **the reaper now writes its snapshots into a directory
# it sweeps**, and those snapshots carry the closed card's number. A pass that
# reaped them would delete the restore path for the removals that created
# them — the mistake this widening is most likely to cause, so it is tested as
# the reaper's own output surviving a second pass rather than as a regex.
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
#
# `--min-age-hours 0` is passed by every `--retire` case except the two that
# test the gate itself. Every fixture here is made seconds before it is swept,
# so the default two-hour gate — which exists because `/var/tmp` is where a
# running suite puts its TMPDIR — refuses all of them, and the cases that then
# fail are the removal cases, which is the gate working and not the removal
# broken. Saying it once here is clearer than back-dating twenty mtimes.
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
reap --retire --min-age-hours 0 --floor 0 --budget 999999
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

reap --retire --min-age-hours 0 --snapshot-dir "$snaps" --floor 0 --budget 999999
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
reap --retire --min-age-hours 0 --snapshot-dir "$snaps" --floor 0 --budget 999999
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

# --- JAN-988: a plain directory holding git repositories --------------------

# `/home/jan/src/jan960` exactly: a plain directory of bare repositories, one of
# them holding `filter-repo/commit-map` — no suffix, inside a git dir — and a
# clean nested clone beside them. The scratch archive kept none of it.
mkdir -p "$root/jan310-rewrite"
"$GIT" clone -q --bare "$origin" "$root/jan310-rewrite/jaca-work.git"
mkdir -p "$root/jan310-rewrite/jaca-work.git/filter-repo"
printf 'old new\naaaa bbbb\n' >"$root/jan310-rewrite/jaca-work.git/filter-repo/commit-map"
"$GIT" init -q --bare "$root/jan310-rewrite/empty.git"
mkdir -p "$root/jan310-rewrite/empty.git/filter-repo"
printf 'ref-map\n' >"$root/jan310-rewrite/empty.git/filter-repo/ref-map"
"$GIT" clone -q "$origin" "$root/jan310-rewrite/nested/dm-work"
printf 'notes\n' >"$root/jan310-rewrite/notes.md"
cat >"$board" <<'JSON'
{"JAN-310": "done", "JAN-400": "in_progress"}
JSON
reap --retire --min-age-hours 0 --snapshot-dir "$snaps" --floor 0 --budget 999999
[ ! -d "$root/jan310-rewrite" ] && ok '--retire removes a plain directory that holds git repositories' \
                                || bad '--retire removes a plain directory holding repos' "$out"
restore="$tmp/restore310"; mkdir -p "$restore"
b="$(ls "$snaps" | grep -m1 'jan310-rewrite-SCRATCH-.*\.jaca-work\.git\.bundle$' || true)"
t="$(ls "$snaps" | grep -m1 'jan310-rewrite-SCRATCH-.*\.jaca-work\.git\.gitdir\.tar\.gz$' || true)"
if [ -n "$b" ] && [ -n "$t" ] \
   && "$GIT" clone -q --mirror "$snaps/$b" "$restore/jaca-work.git" \
   && tar -xzf "$snaps/$t" -C "$restore" \
   && grep -q 'aaaa bbbb' "$restore/jaca-work.git/filter-repo/commit-map" \
   && "$GIT" -C "$restore/jaca-work.git" log --format=%s -1 main | grep -q first; then
    ok "a nested bare repo's history and its filter-repo commit-map restore from the snapshots"
else
    bad 'a nested bare repo restores from the snapshots' "bundle=${b:-none} gitdir=${t:-none}"
fi
t="$(ls "$snaps" | grep -m1 'jan310-rewrite-SCRATCH-.*\.empty\.git\.gitdir\.tar\.gz$' || true)"
if [ -n "$t" ] && tar -tzf "$snaps/$t" | grep -qx 'empty.git/filter-repo/ref-map'; then
    ok '...a repo with no refs still keeps its git dir'
else
    bad 'a repo with no refs keeps its git dir' "gitdir=${t:-none}"
fi
ls "$snaps" | grep -q 'jan310-rewrite-SCRATCH-.*\.nested__dm-work\.bundle$' \
    && ok '...and a nested non-bare clone is bundled too' \
    || bad 'a nested non-bare clone is bundled' "$(ls "$snaps" | grep jan310 | tr '\n' ' ')"
if ls "$snaps" | grep 'jan310-rewrite-SCRATCH-.*\.gitdir\.tar\.gz$' \
     | xargs -I{} tar -tzf "$snaps/{}" | grep -q '/objects/'; then
    bad 'the git dir archive leaves objects to the bundle' 'objects/ found in an archive'
else
    ok '...with objects/ left to the bundle rather than archived twice'
fi

# Uncommitted work in a nested clone is in no bundle, so the tree stays.
mkdir -p "$root/jan320-nested"
"$GIT" clone -q "$origin" "$root/jan320-nested/work"
printf 'int dirty;\n' >"$root/jan320-nested/work/a.cpp"
cat >"$board" <<'JSON'
{"JAN-320": "done", "JAN-400": "in_progress"}
JSON
reap --retire --min-age-hours 0 --snapshot-dir "$snaps" --floor 0 --budget 999999
if [ -d "$root/jan320-nested" ] && printf '%s' "$out" | grep -q 'nested repository work has uncommitted work'; then
    ok 'a nested repo with uncommitted work keeps its tree, and says so'
else
    bad 'a dirty nested repo keeps its tree' "present: $([ -d "$root/jan320-nested" ] && echo yes || echo no)"
fi
rm -rf "$root/jan320-nested"

# --- --dry-run changes nothing ---------------------------------------------

mkdir -p "$root/jan500-pd"; printf 'x\n' >"$root/jan500-pd/x.txt"
cat >"$board" <<'JSON'
{"JAN-400": "in_progress", "JAN-500": "done"}
JSON
before="$(ls "$root" | sort | tr '\n' ' ')"
reap --retire --dry-run --min-age-hours 0 --snapshot-dir "$snaps" --floor 0 --budget 999999
after="$(ls "$root" | sort | tr '\n' ' ')"
if [ "$before" = "$after" ] && printf '%s' "$out" | grep -q 'would remove'; then
    ok '--dry-run says what it would remove and removes none of it'
else
    bad '--dry-run removes nothing' "before=[$before] after=[$after]"
fi

# --- JAN-961: a root that holds standing furniture as well as card trees ----

# A second root, laid out the way `~/src` actually is: card trees whose name
# carries the card *in the middle*, a canonical clone, a symlink out, and — the
# one that matters — the snapshot directory itself.
src="$tmp/src"
mkdir -p "$src"
# The canonical clone. It has to be named after the *repository* the trees
# below resolve to — `origin`, from the bare repo's basename — or their heads
# come back "landing-unknown", get bundled against an `origin/main` they are
# already on, and `git bundle` refuses an empty bundle: a refusal that reads
# like the retain gate and is nothing of the kind.
"$GIT" clone -q "$origin" "$src/origin"
#
# Three closed trees between them produce all three snapshot kinds, so the
# second pass has one of each to refuse rather than one of one:
#   dirty           -> .tracked.patch, .porcelain, .untracked.tar.gz
#   local commit    -> -UNLANDED-<stamp>.bundle
#   not git at all  -> -SCRATCH-<stamp>.tar.gz
"$GIT" clone -q "$origin" "$src/pagedesigner-jan600-merge"
printf 'int a; int dirty;\n' >"$src/pagedesigner-jan600-merge/a.cpp"
printf 'scratch\n' >"$src/pagedesigner-jan600-merge/untracked.txt"
"$GIT" clone -q "$origin" "$src/ga-jan600-rebase"
printf 'int b;\n' >"$src/ga-jan600-rebase/b.cpp"
"$GIT" -C "$src/ga-jan600-rebase" add -A
"$GIT" -C "$src/ga-jan600-rebase" commit -q -m 'never pushed, from ~/src'
mkdir -p "$src/jaca-jan600"; printf 'x\n' >"$src/jaca-jan600/x.txt"
mkdir -p "$src/outside"; printf 'his\n' >"$src/outside/corpus.txt"
ln -s "$src/outside" "$src/jan600-link"          # a closed card's name on a symlink
printf 'live\n' >"$src/jan700-open-tree-marker"

cat >"$board" <<'JSON'
{"JAN-600": "done", "JAN-700": "in_progress"}
JSON

# `--snapshot-dir "$src"` is the real default's shape: snapshots land in a
# directory the sweep reads.
srcreap() {
    set +e
    out="$(python3 "$script" --root "$src" --board-json "$board" \
             --canonical "origin=$src/origin" --filesystem "$tmp" \
             --snapshot-dir "$src" "$@" 2>&1)"
    st=$?
    set -e
}

verdict_of() { # $1 = name; reads a --json run on stdin
    python3 -c '
import json, sys
rows = json.load(sys.stdin)["rows"]
for r in rows:
    if r["name"] == sys.argv[1]:
        print(r["verdict"]); break
else:
    print("MISSING")
' "$1"
}

srcreap --json --floor 0 --budget 999999
seen="$out"

# The regression this card is about: anchoring the card pattern at `^` read all
# 143 of these — 23.6 GB on closed cards — as "not a card's".
got="$(printf '%s' "$seen" | verdict_of pagedesigner-jan600-merge)"
[ "$got" = closed ] && ok 'a card in the middle of the name is still the card'"'"'s tree' \
                    || bad 'a card in the middle of the name is the card'"'"'s tree' "verdict: $got"

# The canonical clone is retained by the same map `landed()` resolves against,
# not by a second list — and its name carries a closed card here precisely so
# the retain is doing the work rather than "not-a-card" doing it by accident.
got="$(printf '%s' "$seen" | verdict_of origin)"
[ "$got" = retained-always ] && ok 'a canonical clone inside a swept root is retained always' \
                             || bad 'a canonical clone is retained always' "verdict: $got"

got="$(printf '%s' "$seen" | verdict_of jan600-link)"
[ "$got" = retained-always ] && ok 'a symlink is retained always, not followed' \
                             || bad 'a symlink is retained always' "verdict: $got"

# Now the one the card names: retire for real, then sweep again. The second
# pass sees the snapshots the first pass wrote, under a closed card's number,
# in a root it reads — and must refuse every one of them.
srcreap --retire --min-age-hours 0 --floor 0 --budget 999999
[ ! -d "$src/pagedesigner-jan600-merge" ] && ok '--retire removes a closed card'"'"'s tree in ~/src' \
    || bad '--retire removes a closed card'"'"'s tree in ~/src' 'still there'
[ -d "$src/origin" ] && ok '...and leaves the canonical clone standing' \
                   || bad 'the canonical clone survives --retire' 'it was removed'
if [ -L "$src/jan600-link" ] && [ -f "$src/outside/corpus.txt" ]; then
    ok '...and neither removes the symlink nor reaches through it'
else
    bad 'the symlink and its target survive' "link: $([ -L "$src/jan600-link" ] && echo yes || echo gone)"
fi

written="$(ls "$src" | grep -c 'UNCOMMITTED\|UNLANDED\|SCRATCH' || true)"
kinds_written=0
for kind in UNCOMMITTED UNLANDED SCRATCH; do
    ls "$src" | grep -q "$kind" && kinds_written=$((kinds_written + 1))
done
if [ "$kinds_written" -eq 3 ]; then
    ok "...and wrote $written snapshots of all three kinds into the root it sweeps"
else
    bad 'the first pass wrote all three snapshot kinds into the swept root' \
        "$(ls "$src" | tr '\n' ' ')"
fi

srcreap --json --retire --min-age-hours 0 --floor 0 --budget 999999
# **Seen** and **refused**, and the pair is the assertion — neither half is
# worth much alone. "Still on disk afterwards" passes just as well when the
# enumeration never looked at a file in the first place, which is safety by
# accident and holds only until somebody has a reason to enumerate files. So
# this reads both the row (seen, and verdicted) and the refusal (refused, with
# a reason), and the survival check below is the third leg.
held="$(printf '%s' "$out" | python3 -c '
import json, sys
doc = json.load(sys.stdin)
kinds = ("UNCOMMITTED", "UNLANDED", "SCRATCH")
mine = lambda rs: [r for r in rs if any(k in r["name"] for k in kinds)]
seen = mine(doc["rows"])
gone = mine(doc["retired"])
held = [r for r in mine(doc["refused"]) if "retained always" in r["why"]]
print(len(seen), len([r for r in seen if r["verdict"] == "retained-always"]),
      len(held), len(gone))')"
set -- $held
if [ "$1" -gt 0 ] && [ "$1" = "$2" ] && [ "$1" = "$3" ] && [ "$4" = 0 ]; then
    ok "the reaper's own snapshots are seen ($1), verdicted and refused by name"
else
    bad 'the snapshots are seen and refused by name' \
        "seen=$1 verdicted=$2 refused=$3 retired=$4"
fi
# And the plain question, after a pass that was told to retire everything closed.
still="$(ls "$src" | grep -c 'UNCOMMITTED\|UNLANDED\|SCRATCH' || true)"
[ "$still" = "$written" ] && ok "...and all $written survive a --retire pass over the directory holding them" \
    || bad 'the snapshots survive --retire' "wrote $written, $still left"

# --- JAN-961: /var/tmp is where a running suite puts its TMPDIR -------------

mkdir -p "$src/jan600-fresh"; printf 'x\n' >"$src/jan600-fresh/x.txt"
srcreap --retire --floor 0 --budget 999999
if [ -d "$src/jan600-fresh" ] && printf '%s' "$out" | grep -q 'written to in the last'; then
    ok 'a closed tree written to minutes ago is refused, and says so'
else
    bad 'a freshly written tree is refused' "present: $([ -d "$src/jan600-fresh" ] && echo yes || echo no)"
fi
srcreap --retire --min-age-hours 0 --floor 0 --budget 999999
[ ! -d "$src/jan600-fresh" ] && ok '...and goes once the gate is lifted' \
                             || bad 'the age gate is the only thing holding it' 'still there'

# JAN-1002: the survey's own `git status` took `.git/index.lock`, which moved the
# `.git` directory's mtime to now, so the age gate refused every plain clone as
# "written to in the last 2h (.git)" on every pass, with the gate left on.
"$GIT" clone -q "$origin" "$src/jan600-old-clone"
find "$src/jan600-old-clone" -exec touch -h -d '3 hours ago' {} +
srcreap --retire --floor 0 --budget 999999
[ ! -d "$src/jan600-old-clone" ] && ok 'a clone untouched for 3h passes the age gate the survey itself ran over' \
    || bad 'the survey does not refresh the age of the clone it reads' \
           "$(printf '%s' "$out" | grep jan600-old-clone | head -1)"

# --- JAN-961: the roots are the default, so the routine needs no new step ---

# `--root` is the diagnostic seam every case above uses, so nothing above can
# tell whether the daily run reads the two new roots at all. This asks the
# resolver directly, against a fake home: the routine runs `workspace-reap.py`
# with no arguments, and a second entry point is the thing JAN-961 asked for
# there not to be.
fake="$tmp/home"
mkdir -p "$fake/.paperclip/instances/default/workspaces/agent-a" "$fake/src"
roots="$(HOME="$fake" python3 -c '
import importlib.util, sys
spec = importlib.util.spec_from_file_location("reap", sys.argv[1])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
print(" ".join(str(p) for p in m.workspace_roots([])))
' "$script")"
case "$roots" in
    *"$fake/.paperclip/instances/default/workspaces/agent-a"*)
        case "$roots" in
            *"$fake/src"*/var/tmp*|*/var/tmp*"$fake/src"*)
                ok 'the default roots are every agent workspace, ~/src and /var/tmp' ;;
            *) bad 'the default roots include ~/src and /var/tmp' "got: $roots" ;;
        esac ;;
    *) bad 'the default roots include every agent workspace' "got: $roots" ;;
esac

# And a root that should be there and is not is exit 2, never an empty root —
# the rule the rest of this file is about, applied to the new roots.
rmdir "$fake/src"
set +e
missing="$(HOME="$fake" python3 -c '
import importlib.util, sys
spec = importlib.util.spec_from_file_location("reap", sys.argv[1])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
try:
    m.workspace_roots([])
except m.ReapError as exc:
    print("ReapError:", exc)
' "$script" 2>&1)"
set -e
printf '%s' "$missing" | grep -q 'ReapError:.*src does not exist' \
    && ok 'a missing ~/src is a refusal, not an empty root' \
    || bad 'a missing ~/src is a refusal' "got: $missing"

# --- JAN-963: a Paperclip project directory --------------------------------

# `instances/*/projects/<company>/<project>/` holds Paperclip's own managed
# checkout beside the per-card worktrees agents added there. Every case is
# about what must *not* go. The live checkout is deliberately not named
# `_default` and carries a closed card's number, so the API read is what holds
# it, not the name and not "not-a-card".
proj="$tmp/projects/co/p1"
mkdir -p "$proj"
"$GIT" clone -q "$origin" "$proj/jan700-checkout"             # Paperclip's checkout
"$GIT" -C "$canon" worktree add -q -b jan700-a "$proj/jan700-landed"
"$GIT" -C "$canon" worktree add -q -b jan700-b "$proj/jan700-dirty"
printf 'wip\n' >"$proj/jan700-dirty/wip.txt"
"$GIT" -C "$canon" worktree add -q -b jan700-c "$proj/jan700-unlanded"
printf 'int u;\n' >"$proj/jan700-unlanded/u.cpp"
"$GIT" -C "$proj/jan700-unlanded" add -A
"$GIT" -C "$proj/jan700-unlanded" commit -q -m unlanded
"$GIT" clone -q "$origin" "$proj/jan700-clone"                 # an independent clone
"$GIT" -C "$canon" worktree add -q -b jan700-d "$proj/jan700-exec" # an execution cwd
printf 'patch\n' >"$proj/jan700-loose.patch"

pboard="$tmp/pboard.json"
printf '{"JAN-700": "done"}\n' >"$pboard"
checkouts="$tmp/checkouts.json"
printf '["%s", "%s"]\n' "$proj/jan700-checkout" "$proj/jan700-exec" >"$checkouts"

projreap() {
    set +e
    out="$(python3 "$script" --project-root "$proj" --board-json "$pboard" \
             --canonical "$(basename "$origin" .git)=$canon" \
             --filesystem "$tmp" --snapshot-dir "$tmp/psnaps" "$@" 2>&1)"
    st=$?
    set -e
}

# The API cannot be read: the whole root is retained, including the one tree
# that would otherwise go.
printf 'not json' >"$tmp/broken.json"
projreap --retire --min-age-hours 0 --checkouts-json "$tmp/broken.json" --floor 0 --budget 999999
if [ -d "$proj/jan700-landed" ] && printf '%s' "$out" | grep -q "checkouts could not be read"; then
    ok 'an unreadable checkout list retains the whole project root, and says so'
else
    bad 'an unreadable checkout list retains the whole root' \
        "landed present: $([ -d "$proj/jan700-landed" ] && echo yes || echo no)"
fi

projreap --json --retire --min-age-hours 0 --checkouts-json "$checkouts" --floor 0 --budget 999999
verdicts="$(printf '%s' "$out" | python3 -c '
import json, sys
doc = json.load(sys.stdin)
v = {r["name"]: r["verdict"] for r in doc["rows"]}
print(v.get("jan700-checkout"), v.get("jan700-exec"))')"
[ "$verdicts" = "retained-always retained-always" ] \
    && ok 'checkouts the API names are retained always, whatever their name' \
    || bad 'API-named checkouts are retained always' "verdicts: $verdicts"

[ ! -d "$proj/jan700-landed" ] && ok 'a clean, landed worktree of a closed card is removed' \
                               || bad 'the clean landed worktree is removed' 'still there'
"$GIT" -C "$canon" worktree list | grep -q jan700-landed \
    && bad '...with git worktree remove' 'still registered' \
    || ok '...with git worktree remove, so it is no longer registered'

for t in jan700-checkout jan700-exec jan700-dirty jan700-unlanded jan700-clone; do
    [ -d "$proj/$t" ] && ok "$t survives --retire in a project root" \
                      || bad "$t survives --retire in a project root" 'it was removed'
done
[ -f "$proj/jan700-loose.patch" ] && ok 'a loose file in a project root survives' \
                                  || bad 'a loose file survives' 'it was removed'
[ -f "$proj/jan700-dirty/wip.txt" ] && ok '...and the dirty worktree keeps its work' \
                                    || bad 'the dirty worktree keeps its work' 'wip.txt gone'
snapped="$(ls "$tmp/psnaps" 2>/dev/null | wc -l)"
[ "$snapped" = 0 ] && ok 'nothing in a project root is snapshotted and removed' \
                   || bad 'nothing in a project root is snapshotted' "$snapped snapshots written"

# And the daily run picks project roots up by default.
mkdir -p "$fake/src"
mkdir -p "$fake/.paperclip/instances/default/projects/co/p9"
roots="$(HOME="$fake" python3 -c '
import importlib.util, sys
spec = importlib.util.spec_from_file_location("reap", sys.argv[1])
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
r = m.workspace_roots([])
print(" ".join(str(p) for p in r), "|", " ".join(str(p) for p in m.PROJECT_ROOTS))
' "$script")"
case "$roots" in
    *"projects/co/p9 "*"| "*"projects/co/p9"*) ok 'the default roots include every Paperclip project directory' ;;
    *) bad 'the default roots include every project directory' "got: $roots" ;;
esac

printf '\n%s passed, %s failed\n' "$pass" "$fail"
[ "$fail" -eq 0 ]

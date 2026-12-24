#!/usr/bin/env python3
"""What a closed card is still holding on disk, and — with `--retire` — its removal.

    workspace-reap.py                     report every root a card's tree lands in
    workspace-reap.py --markdown          a table for the board sweep
    workspace-reap.py --retire            snapshot, then remove what is closed
    workspace-reap.py --retire --dry-run  what `--retire` would do, and nothing

Exit status is the answer, so this works as a sweep step beside
tools/bypass-sweep.py and tools/worktree-sweep.sh:

    0   every root was read, every directory resolved, and what closed cards
        still hold is under `--floor`
    1   closed cards hold `--budget` or more, or the filesystem is `--full`
        or fuller — the serious one, because the next build is what fails
    2   the sweep could not run, so nothing was read and nothing is proven
    3   closed cards hold something, under `--budget`; or a closed card's tree
        is dirty or unlanded and wants a person's eye before it is reaped

Why this file exists
--------------------
Measured 22 December 2026 (JAN-953): Coding Colin's workspace root held **256
directories and 111 GB**, and 255 of the 256 belonged to a card that was
closed. `/home` was at 83% with 82 GB left, against a per-card cost of 1.3-6 GB
and several cards closing a night. Nothing was broken that morning. The failure
mode was weeks away and arrives as every build on the machine failing for a
reason that looks like something else.

Three things had to be true at once for 111 GB to accumulate unseen, and this
tool exists because each of them is still true otherwise:

**Nothing retires a worktree when its card closes.** Creating one is part of
starting work; removing one is nobody's step. The board knows which cards are
closed and the filesystem knows which directories exist, and no code joined
the two. That join is the whole of this file.

**A sweep that only enumerates git worktrees sees a third of it.**
tools/worktree-sweep.sh asks a sharper question than this one — *is work
stranded in an index, in no commit?* — and asks it of
`git worktree list`, which is the right source for that question and
structurally cannot answer this one. Of the 255 stale directories, **113 were
worktrees, 59 were full clones and 79 were not git at all** (build output,
screenshot runs, scratch harnesses). Enumerating from git would have found
113 and read clean on 67 GB. So this enumerates from the *filesystem* and
classifies afterwards, and its test asserts all three kinds are seen.

**The check must not be able to pass vacuously.** `tools/report-install-drift.sh`
exited 0 through eleven consecutive cards while the drift it was named for was
present throughout, and that is the specific outcome to design against here
(the same lesson JAN-635 cost merge-audit.py and JAN-664 cost it again). Two
things follow, and they are the reason for the exit codes above:

  * Anything unread is never counted as clean. No board, a board that answered
    a prefix, a root that cannot be listed, a directory whose card cannot be
    resolved — each is exit 2 and a name, never a silent omission. A card
    *absent* from the board read would otherwise come back "not closed", be
    retained, and look like caution.
  * Exit 0 is not a resting state. A closed card's tree is reclaimable the
    instant the card closes, so the number this reports rises on its own
    whenever the reaper is not run. It can only sit at 0 because something
    emptied it. That is the structural difference from a check whose green is
    the default.

**A workspace root is not where most of it is.** JAN-961, measured 22 December
2026, an hour after JAN-953 closed: the agent workspace roots came back
`0.00G in 0 directories` and exit 0, and that sentence was true about the roots
it read and false about the machine. `/home/jan/src` held 33 card-named
directories and 8.3 GB, and `/var/tmp` held 110 and 15.4 GB — 143 directories
and 23.6 GB, every one of them on a closed card, and all of it on `/dev/sda2`,
the same filesystem and the same budget as `/home`. It was the same false green
one directory up, so the roots below are three kinds and not one, and the
difference between them is what the retain gate is for.

Widening the roots is not "add a path", because the two new ones are not
workspace roots and must not be read as if they were:

  * **A workspace root holds nothing but card trees.** `~/src` and `/var/tmp`
    hold card trees *among* standing furniture: the three canonical clones
    `tools/land.sh` reads, a Serif corpus symlink two test suites read,
    the machine-wide build lock every compile on this box takes, and — the one
    that would be funny if it were not fatal — **JAN-953's own 46 snapshots,
    the restore path for the sweep that created them**. `retained_always`
    is the gate, it is checked before anything else, and it reports what it
    held rather than skipping it silently, because a thing that is never
    enumerated cannot be shown to have been refused.
  * **The card is not at the start of the name there.** A workspace tree is
    `jan949-pd`; a `~/src` tree is `pagedesigner-jan285-merge`, `jaca-jan787`,
    `pd-jan825`. Anchoring the card pattern — which this file used to do, for
    the stated reason that nothing should reach outside a workspace root — read
    all 33 of them as "not a card's" and retained 8.3 GB as caution. The
    pattern is unanchored now and the retain gate carries the weight the anchor
    used to.
  * **`/var/tmp` is where live runs put their TMPDIR.** A workspace tree is
    touched by its own card and nothing else; `/var/tmp/jan947-inert-*` and
    friends are scratch belonging to whatever is running now. Deleting a
    running suite's TMPDIR is the failure the machine-capacity skill opens
    with — a suite that fails in milliseconds, read for a day as a
    regression — so `--min-age-hours` refuses a tree that anything wrote to
    recently, over and above the cwd gate.

`--floor` is why 0 exists at all, and it is the lesson bypass-sweep.py records
about crying wolf: with a floor of zero this would report every night, because
a card closes every night, and a report read every night is a report skimmed
every night. Being skimmed is how the 111 GB happened. So a night's worth of
ordinary accumulation is `0`, and `3` means it has outlasted a night.

What `--retire` will not do
---------------------------
JAN-953 opened with "do not just rm -rf", and the reason is in its own table:
14 of the 256 trees were dirty, one of them 183 lines over a HEAD that was
already an ancestor of `origin/main`. Every gate below was a hand-step in that
card, which is the argument for mechanising them rather than the procedure:

  * The card must be resolved and closed. Unresolved is exit 2, not a removal.
  * No process may have its cwd inside the tree. One tree in that sweep had a
    live run in it and the card for it was the one open card on the board.
  * Dirty is snapshotted first: `git diff HEAD` as a patch, the porcelain
    status beside it, and the untracked files as a tarball — the convention
    already in `~/src`, `<repo>-<tree>-UNCOMMITTED-<stamp>.*`. Build output is
    excluded, because a 4 GB tarball of Qt objects is not a snapshot.
  * A HEAD that is not an ancestor of the canonical `origin/main` is bundled,
    `<repo>-<tree>-UNLANDED-<stamp>.bundle`, whatever the audit thinks. All 18
    such tips in that sweep turned out to be rebase scratch whose content had
    landed by another route, and the bundles cost 2 MB in total. Cheap enough
    that being sure is not worth one argument, let alone eighteen.
  * A directory that is not git at all gets its scripts, patches and notes
    archived — those have no ref anywhere and are the only unrecoverable
    class in the set. In that sweep: 324 files, 3.1 MB, including five `.patch`
    files that existed nowhere else.
  * A git repository *inside* such a directory, bare or not, is bundled with
    `--all` and its git dir archived minus `objects/` (JAN-988: eight bare
    repos and the only filter-repo commit-map for a history rewrite went with
    a 300 KB scratch archive, because none of their files has a suffix). One
    with uncommitted work, or that will not bundle, keeps its tree on disk.
  * Worktrees go with `git worktree remove`, so `git worktree list` stays
    honest; children are removed before the clone they are linked to, because
    the reverse order strands them.
  * Anything `retained_always` names is refused whatever its card says, and a
    symlink is never followed or removed: `~/src/graphicartist` points into
    `.paperclip/instances/.../projects/` and `~/src/serif-linux` into
    `~/Documents`, so following one leaves the root the sweep was given.
  * Nothing written to in the last `--min-age-hours` is removed, because
    `/var/tmp` is where a running suite's TMPDIR lives.

Canonical-clone drift is reported here too, for the reason JAN-953 gives in
its closing paragraph: `~/src/graphicartist` was 6 commits behind `origin/main`
because JAN-940's CI work landed from a worktree and nothing pulled it back,
and `tools/land.sh` needs that clone current. It is the same shape of bug —
nothing refreshes after a card closes — so it is the same mechanism's business.
`--pull-canonical` fast-forwards a clone that is clean and strictly behind, and
will not touch one that is dirty or diverged.

Environment: PAPERCLIP_API_URL, PAPERCLIP_API_KEY, PAPERCLIP_COMPANY_ID. The
board read is tools/merge-audit.py's `fetch_issues`, imported rather than
rewritten: it is the one on this machine that has been made to prove it saw
the whole board rather than a first page, and a reaper reading a prefix would
retain every card that fell off the end and call that caution.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import pwd
import tarfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent

# A plain `git status` takes `.git/index.lock` to refresh the index and drops it
# again, which moves the mtime of the `.git` directory to *now*. The survey runs
# `git status` on every tree before the age gate runs `find -newermt`, so every
# plain clone read as "written to in the last 2h (.git)" on every pass and was
# never reclaimed: 11 clones, about 16 GB, on 24 December 2026 (JAN-1002).
# Inherited by every git this script runs; it only switches off optional locks.
os.environ["GIT_OPTIONAL_LOCKS"] = "0"


def real_home() -> Path:
    """Jan's home, not the sandbox's.

    `$HOME` inside an agent run points at a per-run scratch directory under
    /tmp — measured 22 December 2026, `/tmp/paperclip-ai-<ids>` — so
    `Path.home()` resolves there and both `~/.paperclip` and `~/src` come back
    absent. A reaper that resolved its own roots to a directory that does not
    exist would exit 2 every time it ran from the place it is meant to run
    from, which is indistinguishable, after a week of nobody reading it, from
    not having been written. The passwd entry is the same in a sandbox and
    out of one; `$HOME` is only preferred when it actually holds a
    `.paperclip`, which is the case for a person running this by hand.
    """
    passwd = Path(pwd.getpwuid(os.getuid()).pw_dir)
    env = Path(os.environ.get("HOME", "")) if os.environ.get("HOME") else None
    if env and env != passwd and (env / ".paperclip").is_dir():
        return env
    return passwd

# A card is closed when no further work will be done on it. merge-audit.py's
# CLOSING_STATUSES is `("done",)` because its question is "did this land?" and
# a cancelled card was never meant to land. The question here is "will anyone
# open this directory again?", and the answer for a cancelled card is no — two
# of the trees in JAN-953's sweep were detached-HEAD rebase scratch for cards
# that had been cancelled a fortnight earlier.
CLOSED_STATUSES = frozenset({"done", "cancelled"})

# Everything else, including a status this tool has not heard of. An unknown
# status is retained and named, never reaped: a vocabulary that grew a value
# must not be read as permission to delete.
OPEN_STATUSES = frozenset({"backlog", "todo", "in_progress", "in_review", "blocked"})

# `jan953-pd`, `jan-260-install`, `jan42-accept`, `pagedesigner-jan285-merge`,
# `jaca-jan787`, `pd-jan825` -> JAN-953, JAN-260, JAN-42, JAN-285, JAN-787,
# JAN-825. Used on a directory name and on a branch name both.
#
# This was anchored at `^` until JAN-961, on the stated reasoning that
# `pd-jan932` is a hand-made clone in ~/src rather than an agent workspace tree
# and that nothing here should reach outside its roots. The second half of that
# stopped being true the moment ~/src became a root, and the first half was
# never a reason to misread the name: `~/src` and `/var/tmp` name a card's tree
# `<repo>-jan<n>-<what>`, and anchoring read all 143 of them — 23.6 GB, every
# one on a closed card — as "not a card's" and retained them as caution. What
# the anchor was really protecting is standing furniture, and `retained_always`
# protects that by name and by kind, which is the check that can be tested.
CARD_IN_NAME = re.compile(r"\bjan-?(\d+)(?![0-9])", re.IGNORECASE)
# The same pattern on a branch, where every match counts rather than the first:
# `jan726-control-hints`, `jan366-install-main-plus-369`. A tree's directory and
# its checked-out branch routinely name different cards, and the tree is only
# reclaimable when both are closed — JAN-953's `jan683-pd` sat on
# `jan726-control-hints`, and `/var/tmp/paperclip-jan504` sits on
# `jan-509-ui-round2`.
CARD_IN_BRANCH = CARD_IN_NAME

# Where a repository's canonical clone lives: the one `tools/land.sh` uses and
# the only one whose `origin/main` is worth checking a tree against. A tree
# whose repository is not in this map has no reference to be landed against,
# so its commits are bundled unconditionally.
CANONICAL = {
    "pagedesigner": Path("/home/jan/src/pagedesigner"),
    "graphicartist": Path("/home/jan/src/graphicartist"),
    "just-a-collection-of-apps": Path("/home/jan/src/just-a-collection-of-apps"),
}

# This tool's own output, and worktree-sweep.sh's and JAN-953's by-hand form of
# it: `graphicartist-jan536-chrome-UNCOMMITTED-20261222T0806Z.untracked.tar.gz`,
# `pagedesigner-jan260-install-UNLANDED-20261222T0806Z.bundle`,
# `jan374-rescue-SCRATCH-20261222T0833Z.tar.gz`,
# `desktop-manager-uncommitted-SNAPSHOT-20261205T0134Z.patch`.
#
# `--snapshot-dir` defaults to `~/src`, so every one of these carries a closed
# card's number in a directory this now sweeps. They are the restore path for
# the removals that created them, and the one class in the whole set that no
# remote has a copy of. A reaper that reaped its own snapshots would be exactly
# the hole JAN-961 was filed to stop, dug one layer deeper.
SNAPSHOT_IN_NAME = re.compile(
    r"-(UNCOMMITTED|UNLANDED|SCRATCH|SNAPSHOT|ORPHAN|ALLREFS|WORKTREE"
    r"|THIN|SELFCONTAINED)-[^/]*\d{8}(T\d{4}Z)?")

# Machine infrastructure that lives in /var/tmp because it has to live outside
# every worktree. CLAUDE.md §"Three things that look like compliance and are
# not" records why the build lock cannot be a per-worktree path: with one lock
# per inode this box ran four concurrent `cmake --build` and eight `cc1plus`.
# Removing the lock loses no data, it loses the serialisation — which is how
# load 27 and a day of phantom test failures happened. `paperclip-build-tmp` is
# the TMPDIR those builds share.
INFRASTRUCTURE_NAMES = frozenset({"paperclip-build.lock", "paperclip-build-tmp"})

# Text that is worth keeping out of a directory that is not a git repository.
# Deliberately not "everything": the 79 such directories in JAN-953's sweep
# held 67 GB, essentially all of it Qt build output and screenshot PNGs, and
# 3.1 MB of it was the scripts and patches nobody could reconstruct.
SCRATCH_SUFFIXES = (".py", ".sh", ".patch", ".diff", ".md", ".txt", ".json",
                    ".qss", ".yml", ".yaml")
SCRATCH_MAX_BYTES = 2 * 1024 * 1024
# Generated C++ is not scratch. CMake writes these into every build directory
# and they restore by configuring, not by being kept.
SCRATCH_SKIP_PARTS = frozenset({"build", "CMakeFiles", "__pycache__", ".git"})

GIB = 1024 ** 3

# JAN-963: `instances/<i>/projects/<company>/<project>/` is a root, one per
# project. Paperclip keeps each project's managed checkout there
# (`@paperclipai/server/dist/home-paths.js`, `resolveManagedProjectWorkspaceDir`:
# `<instanceRoot>/projects/<companyId>/<projectId>/<repoName|_default>`), and
# agents had been adding a linked worktree per card beside it — 16 of them,
# 24 GB, in the PAGEdesigner project on 22 December 2026.
#
# This is inside Paperclip's own directory, so it is swept more narrowly than
# the other roots, and Jan approved this rule on JAN-963:
#
#   * The checkouts Paperclip uses are read from Paperclip's API and are never
#     touched. They are not guessed. Two guesses were measured on JAN-963, and
#     each one would have deleted a live checkout. The literal name `_default`
#     is only a fallback (the collection project's checkout is
#     `just-a-collection-of-apps`). `CANONICAL` covers only one of the three
#     checkouts, because `~/src/pagedesigner` is a real clone and not a
#     symlink into here.
#   * If that read fails, every entry under every project root is retained.
#     That is the whole root, not a best guess at it.
#   * Only a *clean, landed, linked worktree* is ever removed. Here a clone, a
#     plain directory, or anything dirty or unlanded is refused, not
#     snapshotted and removed. Jan ticked "sweep the landed ones" and left
#     "the six with live work" unticked.
PROJECT_ROOTS: set[Path] = set()
# The resolved paths Paperclip names as checkouts, or None if they could not
# be read. Filled once per run by `paperclip_checkouts`.
PAPERCLIP_CHECKOUTS: set[Path] | None = set()
PAPERCLIP_CHECKOUTS_ERROR = ""


class ReapError(Exception):
    """The sweep could not run. Never a verdict about what is on disk."""


# --- the board -------------------------------------------------------------


def _merge_audit():
    """tools/merge-audit.py as a module, for its board read and nothing else.

    Imported by path because the filename has a hyphen in it. Resolved from
    *this* file's directory rather than the caller's cwd, for the reason
    tools/claim-paths.sh and tools/worktree-sweep.sh both give: running one
    checkout's copy of a script by path must not report on another checkout.
    """
    path = HERE / "merge-audit.py"
    if not path.exists():
        raise ReapError(f"{path} is missing; the board cannot be read")
    spec = importlib.util.spec_from_file_location("merge_audit", path)
    module = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(module)
    except Exception as exc:  # pragma: no cover - import-time failure
        raise ReapError(f"{path} would not import: {exc}") from exc
    return module


def card_statuses(board_json: str = "") -> dict[str, str]:
    """{"JAN-953": "in_progress", ...} for the whole board, or ReapError.

    Whole board or nothing: `fetch_issues` raises rather than returning a
    prefix, and a prefix is the one failure this tool must never survive. A
    card missing from the map resolves to "unknown", is retained, and sets
    exit 2 — so a short read turns into a loud refusal rather than a sweep
    that quietly retains everything and looks careful.

    `board_json` is the diagnostic seam, for the reason bypass-sweep.py keeps
    `--result`: the destructive half of this tool cannot be exercised against
    the real board — doing so would delete real work to prove it can — so the
    test drives it with throwaway repositories and a board of its own. It is
    an explicit argument with no default, so no ordinary run can reach it.
    """
    if board_json:
        try:
            raw = json.loads(Path(board_json).read_text())
        except (OSError, ValueError) as exc:
            raise ReapError(f"--board-json {board_json}: {exc}") from exc
        if not isinstance(raw, dict) or not raw:
            raise ReapError(f"--board-json {board_json} is not a non-empty object")
        return {str(k).upper(): str(v) for k, v in raw.items()}
    audit = _merge_audit()
    try:
        issues = audit.fetch_issues()
    except audit.AuditError as exc:
        raise ReapError(f"the board could not be read: {exc}") from exc
    statuses = {}
    for issue in issues:
        identifier = (issue.get("identifier") or "").upper()
        if identifier:
            statuses[identifier] = issue.get("status") or "unknown"
    if not statuses:
        raise ReapError("the board answered no issues at all")
    return statuses


# --- the filesystem --------------------------------------------------------


def workspace_roots(explicit: list[str]) -> list[Path]:
    """Every root a card's build tree lands in on this machine.

    The agent workspace roots, one per agent,
    `instances/<instance>/workspaces/<agentId>/`. Globbed rather than taken
    from PAPERCLIP_* because the sprawl is not confined to the agent running
    the sweep: on 22 December 2026 a second agent's root held 3.3 GB, and a
    reaper that can only see its own would have reported that as clean.

    And `~/src` and `/var/tmp`, which are where the rest of it is (JAN-961) and
    which are not workspace roots: they hold a card's trees among standing
    furniture, so see `retained_always`. Both are on `/dev/sda2` here, the same
    filesystem and the same 146 GB as `/home` — `/var/tmp` being conventionally
    "temporary" buys no separate budget.

    A root that should exist and does not is a ReapError and never an empty
    root, for the reason the whole file gives: unread is not clean.
    """
    if explicit:
        roots = [Path(p).resolve() for p in explicit]
        for root in roots:
            if not root.is_dir():
                raise ReapError(f"{root} is not a directory")
        return roots
    pattern = "instances/*/workspaces/*"
    base = real_home() / ".paperclip"
    if not base.is_dir():
        raise ReapError(f"{base} does not exist; there is nothing to sweep")
    roots = sorted(p.resolve() for p in base.glob(pattern) if p.is_dir())
    if not roots:
        raise ReapError(f"no workspace root matched {base}/{pattern}")
    # JAN-963. Globbed, and allowed to match nothing: a machine with no
    # projects has no project directory, which is not a root that went missing.
    for project in sorted(p.resolve() for p in base.glob("instances/*/projects/*/*")
                          if p.is_dir()):
        PROJECT_ROOTS.add(project)
        if project not in roots:
            roots.append(project)
    for extra in (real_home() / "src", Path("/var/tmp")):
        if not extra.is_dir():
            raise ReapError(f"{extra} does not exist; a root of the sweep is missing")
        if extra.resolve() not in roots:
            roots.append(extra.resolve())
    return roots


def paperclip_checkouts(checkouts_json: str = "") -> set[Path]:
    """Every directory Paperclip says is a checkout it uses, resolved.

    That is each project's `codebase.effectiveLocalFolder`, each project
    workspace's `cwd`, and each execution workspace's `cwd`. The last of these
    is 1247 records on 23 December 2026, which between them name the four
    checkout roots and the per-issue isolated workspaces. Everything or
    ReapError: a short read here is how a live checkout gets reaped.

    `checkouts_json` is the diagnostic seam for the same reason `--board-json`
    is one. It is a JSON list of paths.
    """
    if checkouts_json:
        try:
            raw = json.loads(Path(checkouts_json).read_text())
        except (OSError, ValueError) as exc:
            raise ReapError(f"--checkouts-json {checkouts_json}: {exc}") from exc
        if not isinstance(raw, list) or not raw:
            raise ReapError(f"--checkouts-json {checkouts_json} is not a non-empty list")
        return {Path(str(p)).resolve() for p in raw}
    audit = _merge_audit()
    company = os.environ.get("PAPERCLIP_COMPANY_ID", "")
    if not company:
        raise ReapError("PAPERCLIP_COMPANY_ID is not set; Paperclip's checkouts cannot be read")
    try:
        projects = audit.api_get(f"/companies/{company}/projects")
        executions = audit.api_get(f"/companies/{company}/execution-workspaces")
    except audit.AuditError as exc:
        raise ReapError(f"Paperclip's checkouts could not be read: {exc}") from exc
    if not isinstance(projects, list) or not isinstance(executions, list) or not projects:
        raise ReapError("Paperclip answered no projects; its checkouts are unknown")
    found = set()
    for project in projects:
        folder = (project.get("codebase") or {}).get("effectiveLocalFolder")
        if folder:
            found.add(folder)
        for workspace in project.get("workspaces") or []:
            if workspace.get("cwd"):
                found.add(workspace["cwd"])
    for workspace in executions:
        if workspace.get("cwd"):
            found.add(workspace["cwd"])
    if not found:
        raise ReapError("Paperclip named no checkout paths at all; refusing to guess")
    return {Path(p).resolve() for p in found}


def retained_in_project(entry: Path) -> str:
    """retained_always's extra clause for an entry under a project root (JAN-963)."""
    if PAPERCLIP_CHECKOUTS is None:
        return f"Paperclip's checkouts could not be read ({PAPERCLIP_CHECKOUTS_ERROR})"
    resolved = entry.resolve()
    if resolved in PAPERCLIP_CHECKOUTS:
        return "a checkout Paperclip's API names as in use"
    # An entry that *contains* a checkout Paperclip uses is just as live.
    if any(resolved in c.parents for c in PAPERCLIP_CHECKOUTS):
        return "holds a checkout Paperclip's API names as in use"
    return ""


def retained_always(entry: Path) -> str:
    """Why this entry is never a card's to reclaim, or "" if it is ordinary.

    Checked before the card is even looked up, and reported rather than
    skipped: an entry that is never enumerated cannot be shown to have been
    refused, and "the snapshots are safe because the loop ignores files" is a
    property no test can hold down. Each clause is one of the four kinds of
    standing furniture that `~/src` and `/var/tmp` hold and a workspace root
    does not.
    """
    if entry.resolve() in {p.resolve() for p in CANONICAL.values() if p.is_dir()}:
        # Reconciled with CANONICAL rather than listed a second time: these are
        # already the paths `landed()` and `canonical_drift()` resolve every
        # tree against, and two lists would be two things to keep in step.
        # Resolved, and checked before the symlink clause, because
        # `~/src/graphicartist` is both — it is a symlink into
        # `.paperclip/.../projects/` — and "a canonical clone tools/land.sh
        # reads" is the more useful of the two true answers.
        return "a canonical clone that tools/land.sh reads"
    if entry.is_symlink():
        # Reclaims nothing, and following it leaves the root. `~/src/serif-linux`
        # points at `~/Documents/Development/serif-linux`, the Serif corpus
        # `tst_ppp` and `tst_ppack` read and that is in no repository here
        # (CLAUDE.md, JAN-838).
        return f"a symlink to {os.readlink(entry)}"
    if SNAPSHOT_IN_NAME.search(entry.name):
        return "a snapshot: the restore path for an earlier removal"
    if entry.name in INFRASTRUCTURE_NAMES:
        return "machine build infrastructure (CLAUDE.md: it lives outside every worktree)"
    return ""


def classify(tree: Path) -> tuple[str, Path | None]:
    """("worktree"|"clone"|"plain", the gitdir).

    The trap tools/worktree-sweep.sh records, from the other side: a linked
    worktree's `.git` is a **file** holding `gitdir: ...`, and a clone's is a
    directory. A sweep that tests only `-d .git` classifies 113 worktrees as
    "not git at all" and never asks what branch they are on.
    """
    dot = tree / ".git"
    if dot.is_file():
        text = dot.read_text(errors="replace").strip()
        if text.startswith("gitdir:"):
            return "worktree", Path(text[len("gitdir:"):].strip())
        return "plain", None
    if dot.is_dir():
        return "clone", dot
    return "plain", None


def git(tree: Path, *args: str, check: bool = False) -> str:
    proc = subprocess.run(["git", "-C", str(tree), *args],
                          capture_output=True, text=True, timeout=120)
    if check and proc.returncode != 0:
        raise ReapError(f"git -C {tree} {' '.join(args)} -> "
                        f"{' '.join(proc.stderr.split())[:200]}")
    return proc.stdout.strip()


def disk_bytes(tree: Path) -> int:
    """`du -sb`, because that is the number that fills the disk.

    Apparent size would double-count nothing here and undercount sparse files;
    `du` counts blocks, which is what `df` will report back.
    """
    proc = subprocess.run(["du", "-sb", str(tree)],
                          capture_output=True, text=True, timeout=1800)
    first = proc.stdout.split("\t", 1)[0] if proc.stdout else ""
    return int(first) if first.isdigit() else 0


def live_cwds() -> set[Path]:
    """Every directory a running process has as its cwd.

    The one gate that cannot be derived from the board: JAN-953's sweep found
    five live processes sitting in `jan949-pd`, and JAN-949 was the single open
    card. Reading /proc is cheap and the alternative is deleting the floor
    somebody is standing on. Unreadable entries are skipped rather than
    raising: a process that exits mid-scan is not an error, and the directories
    that matter belong to processes that are still there.
    """
    out = set()
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            out.add((entry / "cwd").resolve())
        except OSError:
            continue
    return out


def touched_since(tree: Path, cutoff: float) -> str:
    """The first file under `tree` written since `cutoff`, or "".

    The gate the cwd check does not cover, and the one that `/var/tmp` makes
    necessary (JAN-961). A workspace tree is touched by its own card and
    nothing else. `/var/tmp` is where a run puts its TMPDIR, so a tree there
    can belong to a closed card, have no process standing *in* it, and still be
    written to by a suite that is running now — and the machine-capacity skill
    opens with what that looks like afterwards: a suite that fails in
    milliseconds, read for a day as a regression.

    The directory's own mtime is not the question: it changes when an entry is
    added or removed at the top level and not when a file three levels down is
    written. `find -newermt -print -quit` stops at the first hit, so this is
    cheap when something is live and costs one stat walk — the same walk `du`
    has already done — when nothing is.
    """
    proc = subprocess.run(
        ["find", str(tree), "-newermt", f"@{int(cutoff)}", "-print", "-quit"],
        capture_output=True, text=True, timeout=1800)
    return proc.stdout.strip().splitlines()[0] if proc.stdout.strip() else ""


# --- rows ------------------------------------------------------------------


def survey(roots, statuses, measure=True) -> list[dict]:
    rows = []
    for root in roots:
        try:
            children = sorted(root.iterdir())
        except OSError as exc:
            raise ReapError(f"{root} could not be listed: {exc}") from exc
        in_project = root in PROJECT_ROOTS
        for tree in children:
            why = (retained_in_project(tree) if in_project else "") or retained_always(tree)
            if why:
                rows.append({
                    "path": str(tree), "name": tree.name, "root": str(root),
                    "kind": "retained", "gitdir": "", "repo": "", "branch": "",
                    "head": "", "dirty": 0, "cards": {},
                    "verdict": "retained-always", "why_retained": why,
                    "bytes": disk_bytes(tree) if measure and tree.is_dir() else 0,
                })
                continue
            # Only a directory is ever a candidate. `~/src` and `/var/tmp` hold
            # thousands of card-named log and json files beside the trees —
            # `jan452-shoot.log`, `jan309-openapi.json` — and a reaper that
            # read a file as a card's tree would delete evidence to reclaim
            # kilobytes. The retain gate above runs on files precisely so the
            # snapshots are seen and named before this drops the rest.
            if not tree.is_dir():
                continue
            kind, gitdir = classify(tree)
            branch = head = repo = ""
            dirty = 0
            if kind != "plain":
                branch = git(tree, "rev-parse", "--abbrev-ref", "HEAD")
                head = git(tree, "rev-parse", "HEAD")
                url = git(tree, "remote", "get-url", "origin")
                repo = url.rstrip("/").removesuffix(".git").rsplit("/", 1)[-1]
                dirty = len([l for l in git(tree, "status", "--porcelain").splitlines() if l])

            # The directory name is the only thing that can make a tree a
            # card's, and the branch is only ever a reason to keep it.
            #
            # This asymmetry is deliberate and it is not symmetry badly done.
            # Measured on the first real run of this tool: `pd-clean-clone` is
            # a reusable clean checkout with no card in its name, parked on
            # `jan773-jans-own-face-guard`, and `scorescan` is a side project
            # parked on `jan-43/synth-tail`. Reading the branch as ownership
            # made both of them "a closed card's tree" and queued 2 GB of
            # standing furniture for removal. A branch is where a tree last
            # was; the name is what it is for.
            #
            # Cards named only by the branch still count against removal,
            # because they are how a tree that is somebody's current work gets
            # noticed — JAN-953's `jan683-pd` sat on `jan726-control-hints`,
            # and had JAN-726 still been open that tree had to survive.
            name_match = CARD_IN_NAME.search(tree.name)
            owner = f"JAN-{int(name_match.group(1))}" if name_match else ""
            cards = [owner] if owner else []
            for found in CARD_IN_BRANCH.finditer(branch):
                card = f"JAN-{int(found.group(1))}"
                if card not in cards:
                    cards.append(card)
            card_states = {c: statuses.get(c, "unknown") for c in cards}

            if not owner:
                verdict = "not-a-card"
            elif any(s == "unknown" for s in card_states.values()):
                verdict = "unresolved"
            elif all(s in CLOSED_STATUSES for s in card_states.values()):
                verdict = "closed"
            elif any(s in OPEN_STATUSES for s in card_states.values()):
                verdict = "open"
            else:
                verdict = "unresolved"

            rows.append({
                "path": str(tree), "name": tree.name, "root": str(root),
                "kind": kind, "gitdir": str(gitdir) if gitdir else "",
                "repo": repo, "branch": branch, "head": head, "dirty": dirty,
                "cards": card_states, "verdict": verdict,
                "bytes": disk_bytes(tree) if measure else 0,
            })
    for row in rows:
        row["paperclip_project"] = Path(row["root"]) in PROJECT_ROOTS
    return rows


def landed(row) -> str:
    """"landed" | "unlanded" | "unknown" — against the canonical origin/main.

    "unknown" is not a synonym for either. A sha the canonical clone has never
    heard of was pushed nowhere this machine can check, which is the strongest
    reason to bundle it, not the weakest.
    """
    canon = CANONICAL.get(row["repo"])
    if row["kind"] == "plain" or not row["head"] or canon is None or not canon.is_dir():
        return "unknown"
    if subprocess.run(["git", "-C", str(canon), "cat-file", "-e", row["head"] + "^{commit}"],
                      capture_output=True).returncode != 0:
        return "unknown"
    ok = subprocess.run(
        ["git", "-C", str(canon), "merge-base", "--is-ancestor", row["head"], "origin/main"],
        capture_output=True).returncode
    return "landed" if ok == 0 else "unlanded"


def canonical_drift() -> list[dict]:
    """Canonical clones that are behind, dirty or diverged from `origin/main`.

    Read-only: this fetches, because a clone that has not fetched cannot know
    it is behind, and reporting "up to date" off a stale ref is the same class
    of false green the rest of this file is about.
    """
    out = []
    for repo, path in sorted(CANONICAL.items()):
        if not path.is_dir():
            out.append({"repo": repo, "path": str(path), "state": "missing",
                        "behind": 0, "ahead": 0, "dirty": 0})
            continue
        subprocess.run(["git", "-C", str(path), "fetch", "--quiet", "origin", "--prune"],
                       capture_output=True, timeout=600)
        dirty = len([l for l in git(path, "status", "--porcelain").splitlines() if l])
        counts = git(path, "rev-list", "--left-right", "--count", "HEAD...origin/main")
        try:
            ahead, behind = (int(n) for n in counts.split())
        except ValueError:
            out.append({"repo": repo, "path": str(path), "state": "unreadable",
                        "behind": 0, "ahead": 0, "dirty": dirty})
            continue
        if behind and ahead:
            state = "diverged"
        elif behind:
            state = "behind"
        elif dirty:
            state = "dirty"
        else:
            state = "current"
        out.append({"repo": repo, "path": str(path), "state": state,
                    "behind": behind, "ahead": ahead, "dirty": dirty})
    return out


def pull_canonical(drift, dry_run=False) -> list[str]:
    """Fast-forward the clones that are clean and strictly behind. Only those.

    A dirty or diverged clone is somebody's work in progress and a
    fast-forward would either fail or silently be a merge. Those are reported
    and left, which is what JAN-953 did by hand with graphicartist.
    """
    done = []
    for row in drift:
        if row["state"] != "behind" or row["dirty"]:
            continue
        if dry_run:
            done.append(f"would fast-forward {row['repo']} by {row['behind']}")
            continue
        proc = subprocess.run(["git", "-C", row["path"], "merge", "--ff-only", "origin/main"],
                              capture_output=True, text=True, timeout=300)
        done.append(f"{row['repo']}: "
                    + ("fast-forwarded" if proc.returncode == 0
                       else "would not fast-forward: " + " ".join(proc.stderr.split())[:120]))
    return done


# --- retiring --------------------------------------------------------------


def nested_repos(tree: Path) -> list[tuple[Path, Path]]:
    """[(repository, its git dir)] for every git repository under a plain tree.

    JAN-988: `/home/jan/src/jan960` was a plain directory holding eight *bare*
    repositories — the working copies of the JAN-960 history rewrite — and the
    scratch archive kept 62 files of it and none of them, because a bare
    repository is a directory of files with no suffix. Its `filter-repo/`
    commit-map and ref-map, the only old->new SHA translation for that rewrite,
    went with the `rm -rf`. So a plain tree is searched for repositories before
    it is archived, bare ones by their shape (`HEAD`, `objects/`, `refs/`) and
    the rest by their `.git`, and a repository is not descended into once found.
    Build directories are not searched, for the reason the scratch filter skips
    them: what CMake fetches into one restores by configuring.
    """
    found = []
    for dirpath, dirnames, filenames in os.walk(tree):
        here = Path(dirpath)
        if "HEAD" in filenames and {"objects", "refs"} <= set(dirnames):
            found.append((here, here))
            dirnames[:] = []
            continue
        if ".git" in dirnames or ".git" in filenames:
            gitdir = git(here, "rev-parse", "--absolute-git-dir")
            found.append((here, Path(gitdir) if gitdir else here / ".git"))
            dirnames[:] = [d for d in dirnames if d != ".git"]
        dirnames[:] = [d for d in dirnames if d not in SCRATCH_SKIP_PARTS]
    return sorted(found)


def snapshot_nested_repos(tree: Path, name: str, snapshot_dir: Path, stamp: str,
                          dry_run=False) -> list[str]:
    """Bundle every repository under a plain tree, and archive its git dir.

    Two files per repository, because neither alone restores it. `git bundle
    create --all` carries every ref and the history behind it — what the
    top-level `clone` class gets from its UNLANDED bundle — but nothing in the
    git dir that is not an object or a ref: `filter-repo/commit-map`, `config`,
    hooks, notes a person left there. That is the JAN-988 loss exactly, so the
    git dir is also archived *minus* `objects/`, which the bundle already holds
    and which is where the size is.

    Restore: `git clone --mirror <bundle> <repo>.git`, then untar the
    `.gitdir.tar.gz` over it.

    A nested repository with uncommitted work, or one whose refs will not
    bundle, is a ReapError and the tree is not removed: its working files are
    not in any bundle, and the scratch filter would keep only the suffixed ones.
    """
    written = []
    for repo, gitdir in nested_repos(tree):
        rel = repo.relative_to(tree)
        slug = "__".join(rel.parts) or "root"
        base = snapshot_dir / f"{name}-SCRATCH-{stamp}.{slug}"
        bare = repo == gitdir
        if not bare and git(repo, "status", "--porcelain"):
            raise ReapError(f"{name}: nested repository {rel} has uncommitted work; "
                            f"not removing it")
        if dry_run:
            written.append(f"{base}.bundle (+.gitdir.tar.gz)")
            continue
        if git(repo, "for-each-ref", "--count=1"):
            proc = subprocess.run(
                ["git", "-C", str(repo), "bundle", "create", f"{base}.bundle", "--all"],
                capture_output=True, text=True, timeout=1800)
            if proc.returncode != 0:
                raise ReapError(f"{name}: nested repository {rel} would not bundle "
                                f"({' '.join(proc.stderr.split())[:160]}); not removing it")
            written.append(f"{base}.bundle")
        # A repository with no refs has no history to bundle, and its git dir
        # is still archived: that is where a filter-repo map would be.
        with tarfile.open(f"{base}.gitdir.tar.gz", "w:gz") as tar:
            tar.add(gitdir, arcname=gitdir.name,
                    filter=lambda m: None if m.name.split("/")[1:2] == ["objects"] else m)
        written.append(f"{base}.gitdir.tar.gz")
    return written


def snapshot(row, snapshot_dir: Path, stamp: str, dry_run=False) -> list[str]:
    """Everything about this tree that exists nowhere else, written to disk.

    Returns the paths written. Called before removal and never after, which is
    the only ordering that makes the removal reversible.
    """
    repo = row["repo"] or "no-repo"
    base = snapshot_dir / f"{repo}-{row['name']}-UNCOMMITTED-{stamp}"
    tree = Path(row["path"])
    written = []

    if row["dirty"]:
        if dry_run:
            written.append(f"{base}.tracked.patch (+porcelain, +untracked)")
        else:
            patch = git(tree, "diff", "HEAD")
            if patch:
                (base.with_suffix(".tracked.patch")).write_text(patch + "\n")
                written.append(str(base.with_suffix(".tracked.patch")))
            porcelain = (
                f"worktree: {tree}\nrepo: {repo}\nbranch: {row['branch']}\n"
                f"HEAD: {row['head']}\nsnapshot-utc: {stamp}\n"
                f"cards: {row['cards']}\n--- git status --porcelain ---\n"
                + git(tree, "status", "--porcelain") + "\n"
            )
            (base.with_suffix(".porcelain")).write_text(porcelain)
            written.append(str(base.with_suffix(".porcelain")))
            # Untracked, minus build output: a tarball of Qt objects is not a
            # snapshot, it is the problem again in a different directory.
            names = [n for n in git(tree, "ls-files", "--others",
                                    "--exclude-standard").splitlines()
                     if n and not n.startswith("build/") and n != "build"]
            if names:
                tgz = base.with_suffix(".untracked.tar.gz")
                with tarfile.open(tgz, "w:gz") as tar:
                    for name in names:
                        member = tree / name
                        if member.is_file():
                            tar.add(member, arcname=name)
                written.append(str(tgz))

    if row["head"] and row["landed"] != "landed":
        bundle = snapshot_dir / f"{repo}-{row['name']}-UNLANDED-{stamp}.bundle"
        if dry_run:
            written.append(f"{bundle}")
        else:
            proc = subprocess.run(
                ["git", "-C", str(tree), "bundle", "create", str(bundle),
                 "HEAD", "--not", "origin/main"],
                capture_output=True, text=True, timeout=600)
            if proc.returncode == 0:
                written.append(str(bundle))
            else:
                # Refuse to remove a tree whose commits could not be bundled.
                raise ReapError(
                    f"{row['name']}: HEAD is {row['landed']} and `git bundle` failed "
                    f"({' '.join(proc.stderr.split())[:160]}); not removing it")

    if row["kind"] == "plain":
        written += snapshot_nested_repos(tree, row["name"], snapshot_dir, stamp, dry_run)
        keep = []
        for path in tree.rglob("*"):
            if not path.is_file() or path.suffix not in SCRATCH_SUFFIXES:
                continue
            if SCRATCH_SKIP_PARTS & set(path.relative_to(tree).parts):
                continue
            try:
                if path.stat().st_size <= SCRATCH_MAX_BYTES:
                    keep.append(path)
            except OSError:
                continue
        if keep:
            tgz = snapshot_dir / f"{row['name']}-SCRATCH-{stamp}.tar.gz"
            if dry_run:
                written.append(f"{tgz} ({len(keep)} files)")
            else:
                with tarfile.open(tgz, "w:gz") as tar:
                    for path in keep:
                        tar.add(path, arcname=str(path.relative_to(tree)))
                written.append(str(tgz))
    return written


def removal_order(rows) -> list[dict]:
    """Children before the clone they are linked to.

    A worktree whose gitdir lives inside another tree *in the same sweep* is
    stranded if that tree goes first: `git worktree remove` needs the parent's
    `.git` to still be there. JAN-953's sweep had 16 such children under 10
    parents, so this is the ordinary case, not a corner.
    """
    paths = {row["path"] for row in rows}

    def nested_child(row):
        gitdir = row["gitdir"]
        return bool(gitdir) and any(
            gitdir.startswith(p + "/") for p in paths if p != row["path"])

    return sorted(rows, key=lambda r: (
        0 if (r["kind"] == "worktree" and nested_child(r)) else
        1 if r["kind"] == "worktree" else
        2 if r["kind"] == "clone" else 3,
        -r["bytes"],
    ))


def retire(rows, snapshot_dir: Path, dry_run=False,
           min_age_hours: float = 2.0) -> tuple[list[dict], list[dict]]:
    """Remove the closed trees that pass every gate. Returns (done, refused)."""
    snapshot_dir.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y%m%dT%H%MZ", time.gmtime())
    live = live_cwds()
    cutoff = time.time() - min_age_hours * 3600
    done, refused = [], []

    for row in removal_order(rows):
        tree = Path(row["path"])
        if row["verdict"] == "not-a-card":
            # Never a candidate, and there are hundreds of them in /var/tmp.
            # Listing each as a refusal would bury the refusals that mean
            # something under a page of directories nobody asked about.
            continue
        if row["verdict"] == "closed" and row.get("paperclip_project") and not (
                row["kind"] == "worktree" and row["dirty"] == 0
                and row.get("landed") == "landed"):
            # JAN-963: inside Paperclip's project directory nothing is
            # snapshotted-and-removed. A tree with work in it stays.
            refused.append({**row, "why": (
                "inside Paperclip's project directory, only a clean, landed "
                f"linked worktree is removed (this is a {row['kind']}, "
                f"{row['dirty']} dirty, {row.get('landed', 'unknown')})")})
            continue
        if row["verdict"] != "closed":
            why = (f"retained always: {row['why_retained']}"
                   if row["verdict"] == "retained-always"
                   else f"card is {row['verdict']}")
            refused.append({**row, "why": why})
            continue
        inside = sorted(str(c) for c in live
                        if c == tree or tree in c.parents)
        if inside:
            refused.append({**row, "why": f"a running process is in it ({len(inside)})"})
            continue
        fresh = touched_since(tree, cutoff) if min_age_hours > 0 else ""
        if fresh:
            refused.append({**row, "why": f"written to in the last {min_age_hours:g}h "
                                          f"({Path(fresh).name})"})
            continue

        try:
            written = snapshot(row, snapshot_dir, stamp, dry_run=dry_run)
        except ReapError as exc:
            refused.append({**row, "why": str(exc)})
            continue

        if dry_run:
            done.append({**row, "how": "would remove", "snapshots": written})
            continue

        how = ""
        if row["kind"] == "worktree" and row["gitdir"]:
            parent = row["gitdir"].split("/.git/worktrees/")[0]
            proc = subprocess.run(
                ["git", "-C", parent, "worktree", "remove", "--force", str(tree)],
                capture_output=True, text=True, timeout=600)
            how = "git worktree remove" if proc.returncode == 0 else ""
        if not how:
            # A clone, a plain directory, or a worktree git would not let go
            # of. `git worktree list` is only made dishonest by the last of
            # those, and `git worktree prune` below is the repair.
            shutil.rmtree(tree, ignore_errors=True)
            how = "rm -rf" if not tree.exists() else ""
        if not how or tree.exists():
            refused.append({**row, "why": "removal did not take"})
            continue
        done.append({**row, "how": how, "snapshots": written})

    if not dry_run:
        # Every repository a worktree was removed from, not just the canonical
        # three. JAN-961: `/var/tmp/paperclip-jan504` is a linked worktree of a
        # pagedesigner checkout under `.paperclip/instances/.../projects/`, not
        # of `~/src/pagedesigner`, so pruning only CANONICAL leaves its
        # registration behind — the "registered, but gone" state
        # tools/worktree-sweep.sh exists to report.
        parents = {canon for canon in CANONICAL.values() if canon.is_dir()}
        parents |= {Path(r["gitdir"].split("/.git/worktrees/")[0])
                    for r in done if r["kind"] == "worktree" and r["gitdir"]}
        for parent in sorted(parents):
            if parent.is_dir():
                subprocess.run(["git", "-C", str(parent), "worktree", "prune"],
                               capture_output=True, timeout=300)
    return done, refused


# --- reporting -------------------------------------------------------------


def gib(n: int) -> str:
    return f"{n / GIB:.2f}G"


def filesystem(path="/home") -> dict:
    usage = shutil.disk_usage(path)
    return {"path": path, "total": usage.total, "used": usage.used,
            "free": usage.free,
            "percent": round(100 * usage.used / usage.total) if usage.total else 0}


def summarise(rows, drift, fs, floor, budget, full) -> dict:
    by = {}
    for row in rows:
        by.setdefault(row["verdict"], []).append(row)
    reclaimable = sum(r["bytes"] for r in by.get("closed", []))
    attention = [r for r in by.get("closed", [])
                 if r["dirty"] or r["landed"] == "unlanded"]
    return {
        "reclaimable": reclaimable,
        "closed": len(by.get("closed", [])),
        "open": len(by.get("open", [])),
        "unresolved": by.get("unresolved", []),
        "not_a_card": len(by.get("not-a-card", [])),
        "retained_always": by.get("retained-always", []),
        "attention": attention,
        "over_budget": reclaimable >= budget,
        "over_floor": reclaimable >= floor,
        "disk_full": fs["percent"] >= full,
        "drift": [d for d in drift if d["state"] not in ("current",)],
    }


def as_text(rows, s, fs, drift, retired, refused, floor, budget, full) -> str:
    out = [f"# workspace-reap — {len(rows)} entr"
           f"{'y' if len(rows) == 1 else 'ies'} across "
           f"{len({r['root'] for r in rows})} root(s)", ""]
    for root in sorted({r["root"] for r in rows}):
        out.append(f"  root  {root}")
    out.append("")
    out.append(f"  {fs['path']}  {gib(fs['used'])} used of {gib(fs['total'])}, "
               f"{gib(fs['free'])} free ({fs['percent']}%)")
    out.append(f"  closed cards hold {gib(s['reclaimable'])} in {s['closed']} "
               f"director{'y' if s['closed'] == 1 else 'ies'}  "
               f"(floor {gib(floor)}, budget {gib(budget)}, full {full}%)")
    out.append(f"  retained: {s['open']} on open cards, {s['not_a_card']} not a "
               f"card's, {len(s['retained_always'])} retained always, "
               f"{len(s['unresolved'])} unresolved")
    out.append("")

    if s["retained_always"]:
        out.append("## Retained always — never a card's to reclaim, whatever its card says")
        out.append("")
        by_reason = {}
        for r in s["retained_always"]:
            by_reason.setdefault(r["why_retained"], []).append(r)
        for reason, group in sorted(by_reason.items()):
            held = sum(r["bytes"] for r in group)
            out.append(f"  {len(group):>3}  {gib(held):>8}  {reason}")
            for r in sorted(group, key=lambda r: -r["bytes"])[:3]:
                out.append(f"              {r['path']}")
            if len(group) > 3:
                out.append(f"              ... and {len(group) - 3} more")
        out.append("")

    biggest = sorted((r for r in rows if r["verdict"] == "closed"),
                     key=lambda r: -r["bytes"])[:15]
    if biggest:
        out.append("## Closed cards, largest first")
        out.append("")
        for r in biggest:
            cards = " ".join(f"{c}={st}" for c, st in r["cards"].items())
            flags = []
            if r["dirty"]:
                flags.append(f"dirty={r['dirty']}")
            if r["landed"] == "unlanded":
                flags.append("unlanded")
            if r["landed"] == "unknown" and r["kind"] != "plain":
                flags.append("landing-unknown")
            out.append(f"  {r['name']:<26} {gib(r['bytes']):>8}  {r['kind']:<8} "
                       f"{cards}{'  [' + ', '.join(flags) + ']' if flags else ''}")
        out.append("")

    if s["unresolved"]:
        out.append("## Unresolved — named, retained, and the reason for exit 2")
        out.append("")
        for r in s["unresolved"]:
            out.append(f"  {r['name']:<26} {gib(r['bytes']):>8}  "
                       + " ".join(f"{c}={st}" for c, st in r["cards"].items()))
        out.append("")
        out.append("  A card absent from the board read is not a closed card and")
        out.append("  not an open one. Nothing here was removed and nothing here")
        out.append("  is proven safe to remove.")
        out.append("")

    if s["attention"]:
        out.append("## Closed, but holding something a person should see first")
        out.append("")
        for r in s["attention"]:
            why = []
            if r["dirty"]:
                why.append(f"{r['dirty']} uncommitted")
            if r["landed"] == "unlanded":
                why.append(f"HEAD {r['head'][:9]} is not an ancestor of origin/main")
            out.append(f"  {r['name']:<26} {r['branch']:<34} {'; '.join(why)}")
        out.append("")
        out.append("  `--retire` snapshots each of these before removing it, so")
        out.append("  the work survives either way. This list is what to read")
        out.append("  afterwards, not a reason to wait.")
        out.append("")

    if s["drift"]:
        out.append("## Canonical clones that are not current")
        out.append("")
        for d in s["drift"]:
            out.append(f"  {d['repo']:<26} {d['state']:<10} behind={d['behind']} "
                       f"ahead={d['ahead']} dirty={d['dirty']}  {d['path']}")
        out.append("")
        out.append("  tools/land.sh reads these. One behind is one card's work")
        out.append("  that landed from a worktree and was never pulled back.")
        out.append("  `--pull-canonical` fast-forwards the clean ones.")
        out.append("")

    if retired:
        out.append(f"## Retired — {len(retired)}, "
                   f"{gib(sum(r['bytes'] for r in retired))}")
        out.append("")
        for r in retired:
            out.append(f"  {r['name']:<26} {gib(r['bytes']):>8}  {r['how']}")
            for path in r["snapshots"]:
                out.append(f"      snapshot  {path}")
        out.append("")
    if refused:
        out.append(f"## Not retired — {len(refused)}")
        out.append("")
        # A gate that fired outranks a card that is simply still open: the
        # first is a thing to read, the second is the ordinary state of most of
        # the board, and the retained-always set has a section of its own
        # above. `--json` carries all three, which is where the test reads
        # them.
        gated = [r for r in refused
                 if not r["why"].startswith(("card is ", "retained always: "))]
        plain = [r for r in refused if r["why"].startswith("card is ")]
        held = len(refused) - len(gated) - len(plain)
        for r in gated + plain[:20]:
            out.append(f"  {r['name']:<26} {r['why']}")
        if len(plain) > 20:
            out.append(f"  ... and {len(plain) - 20} more whose card is not closed")
        if held:
            out.append(f"  ... and {held} retained always, named above")
        out.append("")
    return "\n".join(out)


def as_markdown(rows, s, fs, retired, refused, floor, budget, full) -> str:
    out = ["### Workspace sprawl", ""]
    out.append(f"`{fs['path']}` **{fs['percent']}% full**, {gib(fs['free'])} free. "
               f"Closed cards hold **{gib(s['reclaimable'])}** across "
               f"{s['closed']} directories "
               f"(floor {gib(floor)}, budget {gib(budget)}).")
    out.append("")
    biggest = sorted((r for r in rows if r["verdict"] == "closed"),
                     key=lambda r: -r["bytes"])[:10]
    if biggest:
        out.append("| directory | size | kind | cards | note |")
        out.append("| --- | --- | --- | --- | --- |")
        for r in biggest:
            note = []
            if r["dirty"]:
                note.append(f"{r['dirty']} uncommitted")
            if r["landed"] == "unlanded":
                note.append("unlanded HEAD")
            out.append(f"| `{r['name']}` | {gib(r['bytes'])} | {r['kind']} | "
                       f"{', '.join(f'{c} {st}' for c, st in r['cards'].items())} | "
                       f"{'; '.join(note)} |")
        out.append("")
    if s["unresolved"]:
        out.append(f"**{len(s['unresolved'])} directories could not be resolved to a "
                   "card on the board** and were retained: "
                   + ", ".join(f"`{r['name']}`" for r in s["unresolved"]) + ".")
        out.append("")
    if s["drift"]:
        out.append("**Canonical clones not current** (`tools/land.sh` reads these): "
                   + ", ".join(f"`{d['repo']}` {d['state']} by {d['behind']}"
                               for d in s["drift"]) + ".")
        out.append("")
    if retired:
        out.append(f"Retired **{len(retired)}** directories, "
                   f"**{gib(sum(r['bytes'] for r in retired))}** reclaimed. "
                   f"Snapshots in `{Path(retired[0]['snapshots'][0]).parent}`."
                   if any(r["snapshots"] for r in retired) else
                   f"Retired **{len(retired)}** directories, "
                   f"**{gib(sum(r['bytes'] for r in retired))}** reclaimed.")
        out.append("")
    if s["retained_always"]:
        out.append(f"**{len(s['retained_always'])} entries are retained always** "
                   "— the canonical clones, the snapshots of earlier removals, "
                   "the machine build lock, and symlinks out of the root.")
        out.append("")
    if refused:
        gated = [r for r in refused
                 if not r["why"].startswith(("card is ", "retained always: "))]
        if gated:
            out.append("Left alone: "
                       + ", ".join(f"`{r['name']}` ({r['why']})" for r in gated[:10])
                       + ".")
    return "\n".join(out)


# --- entry point -----------------------------------------------------------


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", action="append", default=[],
                    help="a root to sweep, replacing the defaults (every "
                         "agent's workspace, ~/src and /var/tmp)")
    ap.add_argument("--min-age-hours", type=float, default=2.0, metavar="HOURS",
                    help="with --retire: refuse a tree written to this "
                         "recently (0 disables the gate)")
    ap.add_argument("--retire", action="store_true",
                    help="snapshot and remove the directories of closed cards")
    ap.add_argument("--dry-run", action="store_true",
                    help="with --retire: say what it would do, and do none of it")
    ap.add_argument("--snapshot-dir", default=str(real_home() / "src"),
                    help="where snapshots are written (default: ~/src)")
    ap.add_argument("--pull-canonical", action="store_true",
                    help="fast-forward canonical clones that are clean and behind")
    ap.add_argument("--floor", type=float, default=5.0, metavar="GIB",
                    help="below this, reclaimable space is a night's noise: exit 0")
    ap.add_argument("--budget", type=float, default=20.0, metavar="GIB",
                    help="at or above this, exit 1")
    ap.add_argument("--full", type=int, default=85, metavar="PERCENT",
                    help="at or above this filesystem use, exit 1")
    ap.add_argument("--filesystem", default="/home",
                    help="the filesystem whose fullness is the real deadline")
    ap.add_argument("--markdown", action="store_true",
                    help="emit a table for a board comment")
    ap.add_argument("--json", action="store_true",
                    help="emit the rows verbatim, for another tool")
    ap.add_argument("--board-json", default="", metavar="PATH",
                    help="diagnostic: read card statuses from a JSON object "
                         "instead of the board (see tools/tests/)")
    ap.add_argument("--project-root", action="append", default=[], metavar="PATH",
                    help="diagnostic: a root to sweep under the Paperclip project "
                         "rule (JAN-963), in addition to --root")
    ap.add_argument("--checkouts-json", default="", metavar="PATH",
                    help="diagnostic: read Paperclip's checkout paths from a JSON "
                         "list instead of the API (see tools/tests/)")
    ap.add_argument("--canonical", action="append", default=[], metavar="REPO=PATH",
                    help="the canonical clones to check against, replacing the "
                         "built-in three entirely (repeat for more than one)")
    args = ap.parse_args()

    if args.canonical:
        # Replace rather than extend. Extending would leave the three real
        # clones in the drift check, so a caller pointing this at throwaway
        # repositories — the test, or a diagnostic run — would still fetch
        # from GitHub and report on trees it was told nothing about.
        pairs = {}
        for pair in args.canonical:
            repo, _, path = pair.partition("=")
            if not repo or not path:
                print(f"workspace-reap: --canonical wants REPO=PATH, got {pair!r}",
                      file=sys.stderr)
                return 2
            pairs[repo] = Path(path).resolve()
        CANONICAL.clear()
        CANONICAL.update(pairs)

    try:
        roots = workspace_roots(args.root) if (args.root or not args.project_root) else []
        for extra in args.project_root:
            project = Path(extra).resolve()
            if not project.is_dir():
                raise ReapError(f"{project} is not a directory")
            PROJECT_ROOTS.add(project)
            if project not in roots:
                roots.append(project)
        if PROJECT_ROOTS:
            global PAPERCLIP_CHECKOUTS, PAPERCLIP_CHECKOUTS_ERROR
            try:
                PAPERCLIP_CHECKOUTS = paperclip_checkouts(args.checkouts_json)
            except ReapError as exc:
                # Not exit 2 for the whole sweep: the other roots were read and
                # the rule for them is unchanged. Every project root is retained
                # whole instead, and each entry says why.
                PAPERCLIP_CHECKOUTS, PAPERCLIP_CHECKOUTS_ERROR = None, str(exc)
        statuses = card_statuses(args.board_json)
        rows = survey(roots, statuses)
        for row in rows:
            row["landed"] = landed(row)
        drift = canonical_drift()
    except ReapError as exc:
        print(f"workspace-reap: {exc}", file=sys.stderr)
        print("Nothing was read, so nothing is proven. This is not a clean sweep.",
              file=sys.stderr)
        return 2

    pulled = pull_canonical(drift, args.dry_run) if args.pull_canonical else []
    if pulled and not args.dry_run:
        drift = canonical_drift()

    retired, refused = ([], [])
    if args.retire:
        try:
            retired, refused = retire(rows, Path(args.snapshot_dir), args.dry_run,
                                      args.min_age_hours)
        except ReapError as exc:
            print(f"workspace-reap: {exc}", file=sys.stderr)
            return 2
        if not args.dry_run:
            removed = {r["path"] for r in retired}
            rows = [r for r in rows if r["path"] not in removed]

    fs = filesystem(args.filesystem)
    floor, budget = args.floor * GIB, args.budget * GIB
    s = summarise(rows, drift, fs, floor, budget, args.full)

    if args.json:
        # The three list-valued keys are dropped from `summary` because their
        # rows are already in `rows`, verbatim and with the verdict on them;
        # repeating them doubles the output of a daily run for nothing.
        summary = {k: v for k, v in s.items()
                   if k not in ("unresolved", "attention", "drift",
                                "retained_always")}
        summary["retained_always"] = len(s["retained_always"])
        json.dump({"filesystem": fs, "rows": rows, "drift": drift,
                   "retired": retired, "refused": refused, "pulled": pulled,
                   "summary": summary},
                  sys.stdout, indent=2, default=str)
        print()
    elif args.markdown:
        print(as_markdown(rows, s, fs, retired, refused, floor, budget, args.full))
    else:
        print(as_text(rows, s, fs, drift, retired, refused,
                      floor, budget, args.full))
    for line in pulled:
        print(f"  pull-canonical: {line}")

    # Order matters: anything unread outranks any amount of space, because a
    # number computed over part of the board is not a smaller version of the
    # answer, it is a different one.
    if s["unresolved"]:
        return 2
    if s["over_budget"] or s["disk_full"]:
        return 1
    if s["over_floor"] or s["attention"] or s["drift"]:
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())

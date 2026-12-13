#!/usr/bin/env python3
"""Is the work something a person can run? — the one check nobody runs, mechanised.

    git merge-base --is-ancestor <head> origin/main

A card goes `done`, its branch is never merged, and nobody notices for a week.
JAN-557 counted nine of them. This asks the question for every card at once.

For every Paperclip issue in a closing status that carries a git work product
(`pull_request`, `branch`, `commit`), resolve the head commit and ask GitHub
whether it is an ancestor of that repository's default branch. A `done` card
whose head is not an ancestor is *stranded*: the work exists, and nobody can
run it.

Two modes:

    merge-audit.py                      sweep every `done` card, every repo
    merge-audit.py --issue JAN-251      gate one card before closing it

Exit status is the answer, so this works as a guard:

    0   every card in scope was checked, and nothing is stranded
    1   at least one card is stranded or its ref has gone missing
    2   the audit itself could not run — including the case where a single
        ref could not be read, because an unchecked card is not a clean one

`2` outranks `1`: once a read has failed the sweep is incomplete, and saying
so is more honest than a count taken from the cards that happened to answer.
`0` therefore means *checked and clean*, never *asked and heard nothing*
(JAN-590: during the GitHub-identity outage the audit exited `0` on a card it
had not managed to look at once).

Reads work without an identity. `gh api` goes first; the moment `gh` reports
that it has no credentials, the audit falls back to unauthenticated
`api.github.com`, which can read these public repositories perfectly well. The
report says which transport answered, so an anonymous verdict is visible as
one. The anonymous rate limit is 60 requests an hour, and exhausting it is a
failed read like any other: `unreadable`, exit `2`.

What counts as landed, in order:

  * the head commit is an ancestor of the default branch — the real check;
  * GitHub says the pull request is `merged` — a squash or rebase merge
    rewrites the commit, so the head of a merged PR is legitimately not an
    ancestor;
  * a merged pull request exists for the branch, same reason;
  * the work product records `metadata.landedAs: "<sha>"` and *that* commit is
    an ancestor. This is the escape hatch for work re-landed by hand under a
    different commit (JAN-200, JAN-251). It is a claim the audit verifies, not
    a claim it believes. It is consulted even when the recorded head is not on
    the remote at all, because work committed where there is no remote to push
    to can only ever have landed under some other commit.

A recorded head commit the remote has never seen is the opposite finding, and
it is reported as `missing`, exit `1`. GitHub answered; what it said is that the
work is still on one disk. That is the whole point of the audit, so it is never
filed under "no ref recorded" (JAN-590's own branch was, and exited `0`).

A work product's own `status` field is never trusted. `status: "merged"` on a
head that is not an ancestor is exactly the lie this audit is looking for, and
it is reported as such.

Board-wide and repo-agnostic: it reads the repository list from Paperclip and
talks to GitHub over `gh`, so it never needs a clone. It lives in this repo
because this is where the agents work.

Read-only throughout: `gh api` GETs and anonymous GETs, nothing that writes,
pushes, or needs the credential broker.

Environment: PAPERCLIP_API_URL, PAPERCLIP_API_KEY, PAPERCLIP_COMPANY_ID. A `gh`
on PATH is used when it has an identity and not needed when it does not.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import threading
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor

GIT_WORK_PRODUCTS = ("pull_request", "branch", "commit")
CLOSING_STATUSES = ("done",)

# compare/<base>...<head> says the head is reachable from the base.
ANCESTOR_STATES = ("identical", "behind")


class AuditError(RuntimeError):
    pass


# --- Paperclip -------------------------------------------------------------


def api_base() -> str:
    url = os.environ.get("PAPERCLIP_API_URL", "").rstrip("/")
    if not url:
        raise AuditError("PAPERCLIP_API_URL is not set")
    return url[: -len("/api")] if url.endswith("/api") else url


def api_get(path: str):
    key = os.environ.get("PAPERCLIP_API_KEY")
    if not key:
        raise AuditError("PAPERCLIP_API_KEY is not set")
    req = urllib.request.Request(
        f"{api_base()}/api{path}", headers={"Authorization": f"Bearer {key}"}
    )
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            return json.load(resp)
    except urllib.error.HTTPError as exc:
        raise AuditError(f"GET {path} -> {exc.code} {exc.read()[:200]!r}") from exc
    except OSError as exc:
        raise AuditError(f"GET {path} -> {exc}") from exc


def fetch_issues() -> list[dict]:
    company = os.environ.get("PAPERCLIP_COMPANY_ID")
    if not company:
        raise AuditError("PAPERCLIP_COMPANY_ID is not set")
    return api_get(f"/companies/{company}/issues?view=compact")


def fetch_work_products(issue_id: str) -> list[dict]:
    return api_get(f"/issues/{issue_id}/work-products")


_project_repos: dict[str, str | None] = {}


def project_repo(project_id: str) -> str | None:
    """The owner/repo a project's checkout points at, or None.

    Paperclip does not store the repository on the project record, but it does
    store the managed checkout folder — so ask git.
    """
    if project_id not in _project_repos:
        repo = None
        try:
            folder = (api_get(f"/projects/{project_id}").get("codebase") or {}).get(
                "effectiveLocalFolder"
            )
        except AuditError:
            folder = None
        if folder:
            proc = subprocess.run(
                ["git", "-C", folder, "remote", "get-url", "origin"],
                capture_output=True,
                text=True,
            )
            if proc.returncode == 0:
                repo = repo_from_url(proc.stdout.strip())
        _project_repos[project_id] = repo
    return _project_repos[project_id]


# --- GitHub ----------------------------------------------------------------


GITHUB_API = "https://api.github.com"

# `gh: Not Found (HTTP 404)` for a missing ref, `HTTP 422` for a sha GitHub has
# never seen. Anchored on gh's own status wording: the path is echoed back in
# the error, and a sha can contain "404".
_GH_ABSENT = re.compile(r"\bHTTP (?:404|422)\b|gh: Not Found")
# gh has no credentials. This is not a failure to read — these repositories are
# public — so it is the cue to stop asking gh, not the cue to give up.
_GH_NO_IDENTITY = re.compile(
    r"gh auth login|GH_TOKEN|GitHub access unavailable|No managed GitHub identity"
    r"|authentication token|\bHTTP 401\b",
    re.IGNORECASE,
)

# Which transports answered. Per row, so a verdict can say where it came from;
# globally, so the report can say so once at the top.
_row_transports = threading.local()
TRANSPORTS_USED: set[str] = set()
_transports_lock = threading.Lock()

_gh_usable = True


def note_transports(names) -> None:
    used = getattr(_row_transports, "used", None)
    if used is None:
        used = _row_transports.used = set()
    used.update(names)
    with _transports_lock:
        TRANSPORTS_USED.update(names)


def take_row_transports() -> list[str]:
    used = getattr(_row_transports, "used", None)
    _row_transports.used = set()
    return sorted(used or ())


class capture_transports:
    """What transports this block of reads used, without discarding the row's.

    Cached answers have a provenance too — it belongs to whichever row paid for
    the read — so a cache remembers it and replays it to every later hit.
    """

    def __enter__(self):
        self._outer = getattr(_row_transports, "used", set())
        _row_transports.used = set()
        self.used: list[str] = []
        return self

    def __exit__(self, *exc_info):
        self.used = sorted(_row_transports.used)
        _row_transports.used = self._outer | set(self.used)
        return False


def gh(path: str):
    """One GitHub read. None when GitHub says the thing is not there.

    `gh api` while it has an identity, anonymous `api.github.com` once it does
    not. Raises AuditError when the read could not be made at all — which the
    caller must never mistake for "nothing there", since that is how an outage
    turns into a green audit.
    """
    global _gh_usable

    if _gh_usable:
        try:
            proc = subprocess.run(
                ["gh", "api", "-H", "Accept: application/vnd.github+json", path],
                capture_output=True,
                text=True,
                timeout=120,
            )
        except FileNotFoundError:
            _gh_usable = False
        except subprocess.TimeoutExpired as exc:
            raise AuditError(f"gh api {path} -> timed out after 120s") from exc
        else:
            if proc.returncode == 0:
                note_transports(["gh"])
                return json.loads(proc.stdout) if proc.stdout.strip() else None
            stderr = proc.stderr.strip()
            if _GH_ABSENT.search(stderr):
                note_transports(["gh"])
                return None
            if not _GH_NO_IDENTITY.search(stderr):
                raise AuditError(f"gh api {path} -> {stderr[:300]}")
            _gh_usable = False

    return _anon_api(path)


def _anon_api(path: str):
    """Unauthenticated api.github.com. Enough for a public repository."""
    url = f"{GITHUB_API}/{path.lstrip('/')}"
    req = urllib.request.Request(
        url,
        headers={
            "Accept": "application/vnd.github+json",
            "User-Agent": "merge-audit",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            body = resp.read()
    except urllib.error.HTTPError as exc:
        if exc.code in (404, 422):
            note_transports(["anonymous"])
            return None
        if exc.code in (403, 429):
            raise AuditError(
                f"anonymous GET {path} -> HTTP {exc.code}: rate limited. "
                "Unauthenticated api.github.com allows 60 requests an hour; "
                "a board-wide sweep needs an authenticated `gh`."
            ) from exc
        raise AuditError(f"anonymous GET {path} -> HTTP {exc.code}") from exc
    except OSError as exc:
        raise AuditError(f"anonymous GET {path} -> {exc}") from exc
    note_transports(["anonymous"])
    return json.loads(body) if body.strip() else None


_default_branches: dict[str, tuple[str, list[str]]] = {}


def default_branch(repo: str) -> str:
    if repo not in _default_branches:
        with capture_transports() as reads:
            info = gh(f"repos/{repo}")
        if info is None:
            raise AuditError(f"repository {repo} not found")
        _default_branches[repo] = (info["default_branch"], reads.used)
    branch, transports = _default_branches[repo]
    note_transports(transports)
    return branch


_ancestor_cache: dict[tuple[str, str], tuple[bool, list[str]]] = {}


def is_ancestor(repo: str, sha: str) -> bool:
    """The check. True when sha is reachable from the repository's default branch."""
    key = (repo, sha)
    if key not in _ancestor_cache:
        with capture_transports() as reads:
            base = default_branch(repo)
            cmp = gh(f"repos/{repo}/compare/{base}...{sha}")
        if cmp is None:
            raise AuditError(f"{repo}: cannot compare {base}...{sha}")
        _ancestor_cache[key] = (cmp["status"] in ANCESTOR_STATES, reads.used)
    verdict, transports = _ancestor_cache[key]
    note_transports(transports)
    return verdict


def merged_pr_for_branch(repo: str, branch: str) -> dict | None:
    """The merged pull request whose head was this branch, if there was one.

    A merged-and-deleted branch is the normal end state of a card, not a gap in
    the record, so this is asked before anything is called undetermined.
    """
    owner = repo.split("/")[0]
    prs = gh(f"repos/{repo}/pulls?state=all&head={owner}:{branch}&per_page=100") or []
    for pr in prs:
        if pr.get("merged_at"):
            return pr
    return None


def pr_landed_detail(pr: dict) -> str:
    """How a merged PR is cited: its number and the commit it put on the base."""
    merge_sha = (pr.get("merge_commit_sha") or "")[:12]
    cite = f"PR #{pr['number']}"
    if merge_sha:
        cite += f" as {merge_sha}"
    merged_at = (pr.get("merged_at") or "")[:10]
    return f"{cite}{f', merged {merged_at}' if merged_at else ''}"


# --- Work-product parsing --------------------------------------------------

_REF_URL = re.compile(
    r"github\.com/(?P<repo>[^/]+/[^/]+?)(?:\.git)?/(?:pull|tree|commit)/(?P<ref>[^/?#]+)"
)
_REPO_URL = re.compile(r"github\.com[:/](?P<repo>[^/]+/[^/?#]+?)(?:\.git)?(?:/|$|\?|#)")


def repo_from_url(url: str | None) -> str | None:
    match = _REPO_URL.search(url or "")
    return match.group("repo") if match else None


def parse_ref(wp: dict, fallback_repo: str | None) -> tuple[str | None, str | None]:
    """(repo, ref) for a git work product.

    Work products are inconsistent about where the repository is recorded: a
    full URL, an `owner/repo#ref` externalId, a bare repo URL plus a bare ref,
    or a bare ref and nothing else. Take whichever is there, and fall back to
    the issue's own repository for the bare case.
    """
    url = wp.get("url") or ""
    match = _REF_URL.search(url)
    if match:
        return match.group("repo"), match.group("ref")

    external = (wp.get("externalId") or "").strip()
    if "#" in external:
        repo, _, ref = external.partition("#")
        if "/" in repo and ref:
            return repo, ref

    if url and "github.com" not in url:
        return None, None  # a local or non-GitHub remote; not checkable here
    ref = external.removeprefix("refs/heads/") or None
    return repo_from_url(url) or fallback_repo, ref


def landed_as(wp: dict) -> str | None:
    meta = wp.get("metadata")
    if isinstance(meta, dict):
        value = meta.get("landedAs")
        if isinstance(value, str) and value.strip():
            return value.strip()
    return None


# --- The audit -------------------------------------------------------------


def audit_work_product(issue: dict, wp: dict, fallback_repo: str | None) -> dict:
    """One work product -> one verdict row."""
    take_row_transports()  # pool threads are reused; start this row's tally clean
    row = {
        "issue": issue.get("identifier"),
        "issueId": issue.get("id"),
        "issueStatus": issue.get("status"),
        "title": issue.get("title"),
        "completedAt": issue.get("completedAt"),
        "type": wp.get("type"),
        "workProductId": wp.get("id"),
        "claimedStatus": wp.get("status"),
        "url": wp.get("url"),
        "repo": None,
        "ref": None,
        "head": None,
        "verdict": "unreadable",
        "detail": "",
        "reads": [],
    }

    repo, ref = parse_ref(wp, fallback_repo)
    row["repo"], row["ref"] = repo, ref
    if not repo or not ref:
        row["verdict"] = "unresolved"
        row["detail"] = (
            f"no checkable GitHub repo/ref: url={wp.get('url')!r} "
            f"externalId={wp.get('externalId')!r}"
        )
        return row

    try:
        _resolve(row, wp, repo, ref)
    except AuditError as exc:
        # The read failed. This is not a verdict and must never read as one:
        # `unreadable` is what makes the whole audit exit 2.
        row["verdict"] = "unreadable"
        row["detail"] = _one_line(str(exc))
    row["reads"] = take_row_transports()
    return row


def _one_line(text: str) -> str:
    """Error text fit for a table cell."""
    return " ".join(text.split())


def _resolve(row: dict, wp: dict, repo: str, ref: str) -> None:
    kind = wp.get("type")

    if kind == "pull_request":
        pr = gh(f"repos/{repo}/pulls/{ref}")
        if pr is None:
            row["verdict"] = "unresolved"
            row["detail"] = f"no PR #{ref} in {repo}"
            return
        row["head"] = pr["head"]["sha"]
        row["ref"] = f"#{ref} {pr['head']['ref']}"
        if pr.get("merged"):
            row["verdict"] = "landed"
            row["detail"] = pr_landed_detail(pr)
            return
        # Open or closed-unmerged. Either way the commit may have gone in
        # another way, so still ask the real question.
        state = "closed unmerged" if pr["state"] == "closed" else "open"
        mergeable = pr.get("mergeable_state") or "unknown"
        if _ancestor_or_landed_as(row, wp, repo, row["head"]):
            row["detail"] = f"PR {state}, but {row['detail']}"
            return
        row["verdict"] = "stranded"
        row["detail"] = f"PR {state}, mergeable_state={mergeable}"
        return

    if kind == "branch":
        branch = gh(f"repos/{repo}/branches/{ref}")
        if branch is None:
            # The branch is gone, or the externalId was a commit all along.
            # Gone is the *expected* end state — GitHub deletes the head branch
            # on merge — so ask the merged pull requests before calling this a
            # gap. JAN-590 was exactly this: a branch deleted on merge, read as
            # "no ref recorded".
            pr = merged_pr_for_branch(repo, ref)
            if pr is not None:
                row["verdict"] = "landed"
                row["head"] = pr["head"]["sha"]
                row["detail"] = f"branch deleted on merge, {pr_landed_detail(pr)}"
                return
            meta = wp.get("metadata") if isinstance(wp.get("metadata"), dict) else {}
            absent = []
            for head in (meta.get("headCommit"), ref):
                if not head or not re.fullmatch(r"[0-9a-f]{7,40}", head):
                    continue
                if gh(f"repos/{repo}/commits/{head}") is None:
                    absent.append(head)
                    continue
                row["head"] = head
                if _ancestor_or_landed_as(row, wp, repo, head):
                    row["detail"] = f"branch gone, but {row['detail']}"
                else:
                    row["verdict"] = "stranded"
                    row["detail"] = (
                        f"branch gone and {head[:9]} is not an ancestor of "
                        + default_branch(repo)
                    )
                return
            if absent:
                # The record names a head commit, and the remote has never seen
                # it. That is not a gap in the record — it is the strongest
                # evidence there is that the work never left the disk it was
                # committed on, and it reads the same as `commit` below.
                # Measured on JAN-590's own branch, which was read here as
                # "no head commit is recorded" and exited 0 with its one commit
                # sitting unpushed in the workspace.
                head = absent[0]
                row["head"] = head
                claim = landed_as(wp)
                if claim and is_ancestor(repo, claim):
                    row["verdict"] = "landed"
                    row["detail"] = (
                        f"branch never pushed, re-landed as {claim[:12]}, verified"
                    )
                    return
                row["verdict"] = "missing"
                row["detail"] = (
                    f"branch {ref} is not on the remote and its head "
                    f"{head[:9]} is not in {repo} at all — never pushed"
                )
                if claim:
                    row["detail"] += (
                        f"; metadata.landedAs {claim[:12]} is not an ancestor either"
                    )
                return
            # No branch and no head commit: there is no ref to check. Either it
            # merged and was deleted, or the record was never usable.
            row["verdict"] = "unresolved"
            row["detail"] = (
                f"branch {ref} is not on the remote and no head commit is recorded"
            )
            return
        row["head"] = branch["commit"]["sha"]
        if _ancestor_or_landed_as(row, wp, repo, row["head"]):
            return
        pr = merged_pr_for_branch(repo, ref)
        if pr is not None:
            row["verdict"] = "landed"
            row["detail"] = f"squash/rebase merged, {pr_landed_detail(pr)}"
            return
        row["verdict"] = "stranded"
        row["detail"] = "branch head is not an ancestor of " + default_branch(repo)
        return

    if kind == "commit":
        commit = gh(f"repos/{repo}/commits/{ref}")
        if commit is None:
            # A commit that is not on this remote is the case `landedAs` is
            # most needed for, not least: the work was committed where there
            # was no remote to push to and re-landed by hand, so its own sha
            # can never become an ancestor here. Ask the escape hatch before
            # giving up.
            #
            # `missing` is still the more usual answer, and it is worth
            # distrusting: JAN-559 met two records that read `missing` only
            # because their `url` named no repository, so the fallback asked a
            # remote the commit had never belonged to. Check which repository
            # is being asked before concluding anything was lost.
            claim = landed_as(wp)
            if claim and is_ancestor(repo, claim):
                row["verdict"] = "landed"
                row["detail"] = f"never pushed, re-landed as {claim[:12]}, verified"
                return
            row["verdict"] = "missing"
            row["detail"] = "commit not on the remote — never pushed"
            if claim:
                row["detail"] += f"; metadata.landedAs {claim[:12]} is not an ancestor either"
            return
        row["head"] = commit["sha"]
        if _ancestor_or_landed_as(row, wp, repo, row["head"]):
            return
        row["verdict"] = "stranded"
        row["detail"] = "commit is not an ancestor of " + default_branch(repo)
        return

    row["verdict"] = "unresolved"
    row["detail"] = f"unhandled work-product type {kind!r}"


def _ancestor_or_landed_as(row: dict, wp: dict, repo: str, sha: str) -> bool:
    """Set row to `landed` if sha is an ancestor, or a verified landedAs is."""
    if is_ancestor(repo, sha):
        row["verdict"] = "landed"
        row["detail"] = f"ancestor of {default_branch(repo)}"
        return True
    claim = landed_as(wp)
    if claim and is_ancestor(repo, claim):
        row["verdict"] = "landed"
        row["detail"] = f"re-landed as {claim[:12]}, verified"
        return True
    if claim:
        row["verdict"] = "stranded"
        row["detail"] = f"metadata.landedAs {claim[:12]} is not an ancestor either"
    return False


def issue_repo(issue: dict, wps: list[dict]) -> str | None:
    """The repository a card's bare refs belong to.

    A sibling work product that names the repository outright is the best
    evidence; the card's project checkout is the fallback.
    """
    named = {
        repo
        for wp in wps
        for repo in [repo_from_url(wp.get("url")) or _repo_from_external(wp)]
        if repo
    }
    if len(named) == 1:
        return named.pop()
    if issue.get("projectId"):
        return project_repo(issue["projectId"])
    return None


def _repo_from_external(wp: dict) -> str | None:
    external = (wp.get("externalId") or "")
    repo, _, ref = external.partition("#")
    return repo if ref and "/" in repo else None


def run_audit(issues: list[dict], workers: int) -> list[dict]:
    with ThreadPoolExecutor(max_workers=workers) as pool:
        products = list(pool.map(lambda i: fetch_work_products(i["id"]), issues))

    jobs = []
    for issue, wps in zip(issues, products):
        git_wps = [wp for wp in wps if wp.get("type") in GIT_WORK_PRODUCTS]
        if not git_wps:
            continue
        fallback = issue_repo(issue, wps)
        jobs += [(issue, wp, fallback) for wp in git_wps]

    with ThreadPoolExecutor(max_workers=workers) as pool:
        return list(pool.map(lambda job: audit_work_product(*job), jobs))


# --- Reporting -------------------------------------------------------------

BAD = ("stranded", "missing")
# A read failed. Not a verdict, and kept well away from the ones that are.
UNREADABLE = ("unreadable",)
# No checkable ref was ever recorded. A gap in the board's record, not an
# outage, and not something a later re-run will answer differently.
ODD = ("unresolved",)
# Worst first: one bad work product makes the card bad.
PRECEDENCE = ("stranded", "missing", "unreadable", "unresolved", "landed")


def issue_verdict(rows: list[dict]) -> str:
    """One card is stranded if any of its git work products is."""
    for state in PRECEDENCE:
        if any(r["verdict"] == state for r in rows):
            return state
    return "unreadable"


def exit_code(rows: list[dict]) -> int:
    """0 checked and clean, 1 something stranded, 2 the audit could not run.

    A failed read outranks a stranded card: the sweep is incomplete, so its
    counts are a floor and not an answer. Both are non-zero, so a gate reading
    only the status still refuses either way — which is the whole point.
    """
    if any(r["verdict"] in UNREADABLE for r in rows):
        return 2
    return 1 if any(r["verdict"] in BAD for r in rows) else 0


def _bucket(by_issue: dict[str, list[dict]], verdicts) -> dict[str, list[dict]]:
    """Cards with at least one work product in these verdicts, and those rows.

    Row-driven rather than card-driven, so a card carrying both a definite
    finding and a failed read is listed under each and neither row goes
    unprinted. The headline counts stay card-level, by precedence, so they
    still add up to the number of cards.
    """
    hits = {k: [r for r in v if r["verdict"] in verdicts] for k, v in by_issue.items()}
    return {k: v for k, v in hits.items() if v}


def _provenance() -> str:
    """How the verdicts were read, when it was not simply an authenticated gh."""
    if "anonymous" not in TRANSPORTS_USED:
        return ""
    if "gh" in TRANSPORTS_USED:
        return (
            "Some verdicts were read anonymously: `gh` lost its identity "
            "part-way through, so the rest went to unauthenticated "
            "api.github.com. Rows marked *(anon)* below."
        )
    return (
        "**Read anonymously throughout.** `gh` has no identity in this run, so "
        "every verdict came from unauthenticated api.github.com — fine for a "
        "public repository, and limited to 60 requests an hour. Private "
        "repositories cannot be read this way and would appear as `unreadable`."
    )


def _anon_mark(row: dict) -> str:
    return " *(anon)*" if "anonymous" in (row.get("reads") or ()) else ""


def report(rows: list[dict], scope: str, show_landed: bool = False) -> str:
    by_issue: dict[str, list[dict]] = {}
    for row in rows:
        by_issue.setdefault(row["issue"] or row["issueId"], []).append(row)

    bad = _bucket(by_issue, BAD)
    unread = _bucket(by_issue, UNREADABLE)
    odd = _bucket(by_issue, ODD)

    counts = dict.fromkeys(PRECEDENCE, 0)
    for card in by_issue.values():
        counts[issue_verdict(card)] += 1

    out = [f"# merge-audit — {scope}", ""]
    out.append(
        f"{len(by_issue)} card(s) with a git work product, "
        f"{counts['landed']} landed, "
        f"**{counts['stranded'] + counts['missing']} stranded**, "
        f"{counts['unreadable']} unreadable, {counts['unresolved']} undetermined."
    )
    if unread:
        out.append("")
        out.append(
            f"**{len(unread)} card(s) could not be checked**, so these counts "
            "are a floor, not an answer. Exit status 2."
        )
    provenance = _provenance()
    if provenance:
        out += ["", provenance]
    out.append("")

    if bad:
        out += [
            "## Stranded — `done`, but nobody can run it",
            "",
            "| card | closed | work product | head | says | the check |",
            "| --- | --- | --- | --- | --- | --- |",
        ]
        for key in sorted(bad, key=_sort_key):
            for r in bad[key]:
                out.append(
                    f"| {key} | {(r['completedAt'] or '-')[:10]} | "
                    f"{r['type']} {r['ref'] or ''} | "
                    f"`{(r['head'] or '-')[:9]}` | {r['claimedStatus'] or '-'} | "
                    f"**{r['verdict']}** — {r['detail']}{_anon_mark(r)} |"
                )
        out.append("")
        out.append(
            "A `done` card in this table should be `in_review` until its head is "
            "an ancestor of the default branch, or the work product should record "
            "a verified `metadata.landedAs`."
        )
        out.append("")

    if unread:
        out += [
            "## Unreadable — the audit could not check these",
            "",
            "| card | work product | the read that failed |",
            "| --- | --- | --- |",
        ]
        for key in sorted(unread, key=_sort_key):
            for r in unread[key]:
                out.append(f"| {key} | {r['type']} {r['ref'] or '-'} | {r['detail']} |")
        out += [
            "",
            "These are **not** verdicts. Nothing here has been shown to have "
            "landed and nothing has been shown to be stranded — the question "
            "was asked and no answer came back. Treat each as unmerged until a "
            "run that can read the remote says otherwise, and do not close a "
            "card on this table. Fix the access and re-run; if `gh` has no "
            "identity the audit already retries anonymously, so a row here "
            "means the anonymous read failed too (rate limit, network, or a "
            "private repository).",
            "",
        ]

    if odd:
        out += [
            "## Undetermined — no checkable ref recorded",
            "",
            "| card | work product | why |",
            "| --- | --- | --- |",
        ]
        for key in sorted(odd, key=_sort_key):
            for r in odd[key]:
                out.append(f"| {key} | {r['type']} {r['ref'] or '-'} | {r['detail']} |")
        out += [
            "",
            "These are gaps in the board's record rather than verdicts, and "
            "distinct from `unreadable` above: GitHub answered, and what it "
            "said is that nothing names a ref worth checking. A git work "
            "product should carry its `url` — `.../pull/N`, `.../tree/<branch>` "
            "or `.../commit/<sha>` — and a `branch` should record "
            "`metadata.headCommit`, so the question stays answerable after the "
            "branch is deleted. A merged-and-deleted branch does not land here: "
            "it is resolved from its merged pull request.",
        ]
        out.append("")

    landed = _bucket(by_issue, ("landed",))
    if landed and show_landed:
        # Gating a named card: the evidence *is* the deliverable, so cite it.
        out += [
            "## Landed — checked, and here is what says so",
            "",
            "| card | work product | head | why it counts as landed |",
            "| --- | --- | --- | --- |",
        ]
        for key in sorted(landed, key=_sort_key):
            for r in landed[key]:
                out.append(
                    f"| {key} | {r['type']} {r['ref'] or '-'} | "
                    f"`{(r['head'] or '-')[:9]}` | {r['detail']}{_anon_mark(r)} |"
                )
        out.append("")

    if not bad and not unread and not odd:
        out.append("Every card in scope was checked, and every one has landed.")
        out.append("")
    return "\n".join(out)


def _sort_key(identifier: str):
    match = re.search(r"(\d+)$", identifier or "")
    return (0, int(match.group(1))) if match else (1, 0)


# --- Entry point -----------------------------------------------------------


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Audit closed cards for work that was never merged."
    )
    parser.add_argument(
        "--issue",
        action="append",
        default=[],
        metavar="ID",
        help="audit one card by identifier (JAN-251) or uuid; repeatable. "
        "Use before setting a card to `done`.",
    )
    parser.add_argument(
        "--status",
        default=",".join(CLOSING_STATUSES),
        help=f"issue statuses to sweep (default: {','.join(CLOSING_STATUSES)}); "
        "'all' for every status",
    )
    parser.add_argument(
        "--since",
        metavar="YYYY-MM-DD",
        help="only sweep cards closed on or after this date",
    )
    parser.add_argument("--json", action="store_true", help="emit rows as JSON")
    parser.add_argument("--workers", type=int, default=8, help="parallel requests")
    args = parser.parse_args(argv)

    try:
        issues = fetch_issues()
    except AuditError as exc:
        print(f"merge-audit: {exc}", file=sys.stderr)
        return 2

    if args.issue:
        wanted = {w.strip() for w in args.issue}
        issues = [i for i in issues if i["identifier"] in wanted or i["id"] in wanted]
        missing = wanted - {i["identifier"] for i in issues} - {i["id"] for i in issues}
        if missing:
            print(f"merge-audit: no such issue: {', '.join(sorted(missing))}", file=sys.stderr)
            return 2
        scope = ", ".join(sorted(i["identifier"] for i in issues))
    else:
        statuses = (
            None if args.status == "all" else {s.strip() for s in args.status.split(",")}
        )
        if statuses is not None:
            issues = [i for i in issues if i["status"] in statuses]
        if args.since:
            issues = [i for i in issues if (i.get("completedAt") or "") >= args.since]
        scope = f"{len(issues)} {args.status} card(s)"
        if args.since:
            scope += f" closed since {args.since}"

    try:
        rows = run_audit(issues, max(1, args.workers))
    except AuditError as exc:
        print(f"merge-audit: {exc}", file=sys.stderr)
        return 2

    if args.json:
        json.dump(rows, sys.stdout, indent=1)
        sys.stdout.write("\n")
    else:
        print(report(rows, scope, show_landed=bool(args.issue)))

    status = exit_code(rows)
    if status == 2:
        sys.stdout.flush()  # the report is the context for the line below
        print(
            "merge-audit: could not check every card in scope — see Unreadable. "
            "Exiting 2: this run proves nothing about those cards.",
            file=sys.stderr,
        )
    return status


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(130)

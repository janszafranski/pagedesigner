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

    0   nothing stranded in scope
    1   at least one card is stranded or its ref has gone missing
    2   the audit itself could not run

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

A work product's own `status` field is never trusted. `status: "merged"` on a
head that is not an ancestor is exactly the lie this audit is looking for, and
it is reported as such.

Which repository to ask, in order: the work product's `url`, an
`owner/repo#ref` or `owner/repo@ref` `externalId`, a `metadata.url`,
`metadata.repository`, a sibling work product naming one of those, and only
then the checkout of the project the card is filed in. That last one is a guess
and the rest are records, because a card filed in one project can carry a
branch in another repository (JAN-609) — and asking the wrong remote can only
answer "the ref has gone missing", which reads as stranded work rather than as
a misdirected question (JAN-618). Any verdict but `landed` says which of those
the repository came from.

Which ref to ask about is ranked the same way, and ends in metadata rather than
in a guess: `url`, `externalId`, `metadata.url`, and then the field metadata
uses for this kind of product — `number` for a pull request, `branch` for a
branch, a sha for a commit (JAN-625). A commit never takes a branch name for a
ref however plainly one is recorded, because `commits/master` answers about the
tip of master and would call an unpushed commit landed.

Board-wide and repo-agnostic: it reads the repository list from Paperclip and
talks to GitHub over `gh`, so it never needs a clone. It lives in this repo
because this is where the agents work.

Board-wide means every card, which is not what one request to the issue list
returns: that route pages at 500 without saying so, and the audit read the
first page only until JAN-664. A card missing from the sweep produces no row,
which reads as a clean report rather than as a gap — so `fetch_issues` pages to
an empty page and raises rather than return a prefix.

Environment: PAPERCLIP_API_URL, PAPERCLIP_API_KEY, PAPERCLIP_COMPANY_ID, and
an authenticated `gh` on PATH.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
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


# The board's issue list is paged whether or not you ask it to be: with no
# `limit` the route answers 500 and says nothing about the rest, and the board
# has more than that. 200 is well under that default, so a page that comes back
# full is a page `limit` was honoured on.
ISSUE_PAGE_SIZE = 200
# 100 pages is 20000 cards. Reaching it means the loop is not advancing, and an
# audit that cannot say it saw the whole board must stop rather than report.
MAX_ISSUE_PAGES = 100


def fetch_issues() -> list[dict]:
    """Every issue on the board, paged — or an AuditError, never a prefix.

    `/companies/<id>/issues?view=compact` looks unpaginated and is not: it has
    an undocumented default page size of 500 (`limit` and `offset` work and are
    in no spec; `page` is accepted and ignored). The board passed 500 and the
    audit went on reading one request's worth, so 97 git work products across
    57 cards were never looked at — and because a card absent from the sweep
    produces no row at all, the report read clean (JAN-664).

    The ordering is by recency rather than by identifier, so which cards fell
    off the end moved between runs: a card dropped out of the audit by being
    quiet, which is the property the audit exists to detect.

    So page, and stop only on a page the server has *proven* empty. A short page
    is the expected signal that the next one will be empty, not the terminator
    itself — a server-side cap below `ISSUE_PAGE_SIZE` looks exactly like a
    short final page, which is this same bug one layer down. Everything that
    would make the sweep a prefix instead raises:

      * a page longer than the `limit` asked for — `limit` was ignored, so
        there is no boundary left to reason about;
      * a page identical to the one before it — `offset` was ignored;
      * `MAX_ISSUE_PAGES` without an empty page.

    Exit 2 and a loud message, because a truncated sweep is indistinguishable
    from a clean board in the report and the whole tool gates card closure.

    One race survives by construction and is worth naming: the ordering is
    mutable, so a card updated mid-sweep can move from an unread page to an
    already-read one and be missed. Rows are deduplicated by id, which covers
    the other direction. `--issue` is the gate that does not depend on this.
    """
    company = os.environ.get("PAPERCLIP_COMPANY_ID")
    if not company:
        raise AuditError("PAPERCLIP_COMPANY_ID is not set")

    issues: list[dict] = []
    seen: set[str] = set()
    previous: tuple | None = None
    offset = 0
    for _ in range(MAX_ISSUE_PAGES):
        page = api_get(
            f"/companies/{company}/issues?view=compact"
            f"&limit={ISSUE_PAGE_SIZE}&offset={offset}"
        )
        if not isinstance(page, list):
            raise AuditError(
                f"issues?offset={offset} answered {type(page).__name__}, not a list"
            )
        if len(page) > ISSUE_PAGE_SIZE:
            raise AuditError(
                f"issues?limit={ISSUE_PAGE_SIZE} answered {len(page)} issues — the "
                "server ignored `limit`, so this sweep cannot show it saw the "
                "whole board"
            )
        if not page:
            return issues
        identity = tuple(issue.get("id") for issue in page)
        if identity == previous:
            raise AuditError(
                f"issues?offset={offset} answered the same page as "
                f"offset={offset - len(page)} — the server ignored `offset`, so "
                "this sweep cannot show it saw the whole board"
            )
        previous = identity
        for issue in page:
            if issue.get("id") not in seen:
                seen.add(issue.get("id"))
                issues.append(issue)
        offset += len(page)

    raise AuditError(
        f"stopped after {MAX_ISSUE_PAGES} pages ({len(issues)} issues) without "
        "reaching an empty page; refusing to report on part of the board"
    )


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


def gh(path: str):
    """`gh api <path>`. Returns None for 404, raises for anything else."""
    proc = subprocess.run(
        ["gh", "api", "-H", "Accept: application/vnd.github+json", path],
        capture_output=True,
        text=True,
        timeout=120,
    )
    if proc.returncode != 0:
        stderr = proc.stderr.strip()
        # 404 for a missing ref, 422 for a sha GitHub has never seen.
        if "404" in stderr or "Not Found" in stderr or "HTTP 422" in stderr:
            return None
        raise AuditError(f"gh api {path} -> {stderr[:300]}")
    return json.loads(proc.stdout) if proc.stdout.strip() else None


_default_branches: dict[str, str] = {}


def default_branch(repo: str) -> str:
    if repo not in _default_branches:
        info = gh(f"repos/{repo}")
        if info is None:
            raise AuditError(f"repository {repo} not found")
        _default_branches[repo] = info["default_branch"]
    return _default_branches[repo]


_ancestor_cache: dict[tuple[str, str], bool] = {}


def is_ancestor(repo: str, sha: str) -> bool:
    """The check. True when sha is reachable from the repository's default branch."""
    key = (repo, sha)
    if key not in _ancestor_cache:
        base = default_branch(repo)
        cmp = gh(f"repos/{repo}/compare/{base}...{sha}")
        if cmp is None:
            raise AuditError(f"{repo}: cannot compare {base}...{sha}")
        _ancestor_cache[key] = cmp["status"] in ANCESTOR_STATES
    return _ancestor_cache[key]


def merged_pr_for_branch(repo: str, branch: str) -> dict | None:
    owner = repo.split("/")[0]
    prs = gh(f"repos/{repo}/pulls?state=all&head={owner}:{branch}&per_page=100") or []
    for pr in prs:
        if pr.get("merged_at"):
            return pr
    return None


# --- Work-product parsing --------------------------------------------------

_REF_URL = re.compile(
    r"github\.com/(?P<repo>[^/]+/[^/]+?)(?:\.git)?"
    r"/(?P<kind>pull|tree|commit)/(?P<ref>[^?#]+)"
)
# Which path a url has to have to be *this* product's own ref.
_URL_KIND = {"pull_request": "pull", "branch": "tree", "commit": "commit"}
_REPO_URL = re.compile(r"github\.com[:/](?P<repo>[^/]+/[^/?#]+?)(?:\.git)?(?:/|$|\?|#)")
# A bare `owner/repo`, as `metadata.repository` records it.
_REPO_NAME = re.compile(r"(?P<repo>[\w.-]+/[\w.-]+?)(?:\.git)?")
_SHA = re.compile(r"[0-9a-f]{7,40}")

# Where each kind of work product records its own ref, when `url` and
# `externalId` record none. These are field names counted off the board, not
# guesses: 381 git work products spell the same idea a dozen ways, because each
# was written by whichever agent happened to create it.
#
# The split by kind is the point. `_resolve` asks GitHub a different question
# per kind — `pulls/<ref>`, `branches/<ref>`, `commits/<ref>` — so a `commit`
# must never take its ref from `metadata.branch`, which 52 commit products
# carry: `commits/master` resolves to the *tip of master*, which is an ancestor
# of the default branch by construction. That would not read the record, it
# would fabricate a `landed` verdict for an unpushed commit, which is the exact
# failure this audit exists to catch. So a commit takes a sha or nothing.
_METADATA_REF_FIELDS = {
    "pull_request": ("number", "prNumber", "pullRequestNumber"),
    "branch": ("branch", "branchName"),
    "commit": ("sha", "commitSha", "commit", "headCommit", "shortSha"),
}

# A `branch` whose branch is gone can still be checked by the head commit it
# recorded, under any of these names.
_METADATA_HEAD_FIELDS = ("headCommit", "headSha", "commit", "sha", "localTip")


def repo_from_url(url: str | None) -> str | None:
    match = _REPO_URL.search(url or "")
    return match.group("repo") if match else None


def _url_ref(match: re.Match) -> str:
    """The ref out of a `/pull/`, `/tree/` or `/commit/` url path.

    A branch name may contain slashes, so a `tree/` ref runs to the end of the
    path rather than to the next `/`. Stopping at the first slash truncated six
    of JAN-231's branches — `fix/flyout-session-switch` to `fix`,
    `backup/split-pre-rebase-3cdae63` to `backup`, `integration/jan-61` to
    `integration` — and the audit then asked GitHub about branches by those
    names, got 404 for every one, and reported all six as "not on the remote
    and no head commit recorded". All six were on the remote, and all six were
    unmerged: a truncated ref does not read as an error, it reads as a card
    with nothing left to check.

    A pull number and a commit sha never contain a slash, so for those the
    first path segment is the ref and anything after it is `/files`, `/commits`
    or a diff anchor.
    """
    kind, ref = match.group("kind"), match.group("ref").strip("/")
    return ref if kind == "tree" else ref.split("/", 1)[0]


def _meta(wp: dict) -> dict:
    meta = wp.get("metadata")
    return meta if isinstance(meta, dict) else {}


def metadata_repo(wp: dict) -> str | None:
    """The repository the work product records for itself, or None.

    A `branch` or `commit` product written by the agents carries
    `metadata.repository`, usually as a bare `owner/repo` and sometimes as a
    clone URL. This is the branch's own record of where it lives, so it beats
    anything inferred from the card it is attached to.
    """
    value = _meta(wp).get("repository")
    if not isinstance(value, str) or not value.strip():
        return None
    value = value.strip()
    from_url = repo_from_url(value)
    if from_url:
        return from_url
    match = _REPO_NAME.fullmatch(value)
    return match.group("repo") if match else None


def metadata_head(wp: dict) -> str | None:
    """The head commit the work product records, under any of its spellings."""
    meta = _meta(wp)
    for field in _METADATA_HEAD_FIELDS:
        value = meta.get(field)
        if isinstance(value, str) and _SHA.fullmatch(value.strip()):
            return value.strip()
    return None


def metadata_ref(wp: dict) -> tuple[str | None, str | None]:
    """(repo, ref) read out of the work product's own metadata, or (None, None).

    Only reached when `url` and `externalId` name no ref at all. Two shapes:
    `metadata.url`, which names repository and ref together and is preferred
    for exactly that reason — splitting a ref off one record and a repository
    off another is how you end up asking a coherent-looking question about two
    different things; and otherwise the per-kind field in
    `_METADATA_REF_FIELDS`.

    A metadata url counts only when its path is this product's own kind. Two
    `branch` products record a `metadata.pullRequestUrl` (JAN-424, JAN-618) and
    one records a `/compare/` url, and a `.../pull/68` read as a branch ref asks
    `branches/68` — a question about nothing, answered "the ref has gone
    missing". Related is not the same as own.
    """
    meta = _meta(wp)
    match = _REF_URL.search(str(meta.get("url") or ""))
    if match and match.group("kind") == _URL_KIND.get(wp.get("type")):
        return match.group("repo"), _url_ref(match)

    for field in _METADATA_REF_FIELDS.get(wp.get("type"), ()):
        value = meta.get(field)
        if isinstance(value, int):  # `number: 37` on a pull_request
            value = str(value)
        if isinstance(value, str) and value.strip():
            return None, value.strip().removeprefix("refs/heads/")
    return None, None


def parse_ref(
    wp: dict, fallback_repo: str | None, fallback_source: str = "issue project"
) -> tuple[str | None, str | None, str]:
    """(repo, ref, where the repo came from) for a git work product.

    Work products are inconsistent about where the repository is recorded: a
    full URL, an `owner/repo#ref` externalId, a `metadata.repository`, a bare
    repo URL plus a bare ref, or a bare ref and nothing else. Take whichever is
    there, and fall back to the issue's own repository for the bare case.

    The order is how much each record is worth. A URL or an `owner/repo#ref`
    externalId is written against something outside this board. So is
    `metadata.repository` — the branch saying where it lives. The issue's
    project is the only pure assumption, and a wrong one often enough to
    matter: a card filed in one project can carry a branch in another
    repository, and then the audit asks a remote the branch was never on and
    answers "the ref has gone missing" (JAN-609, JAN-618). So the third return
    value says whether the repository was recorded or guessed, and a non-landed
    row says so out loud.

    The *ref* is ranked the same way and for the same reason (JAN-625). When
    `externalId` is null — 7 products on 6 cards — the ref is in metadata only,
    one field away from the repository JAN-618 taught this function to read,
    and a row that reads `no checkable GitHub repo/ref` over a recorded branch
    name is a gap in the audit and not in the record.
    """
    url = wp.get("url") or ""
    match = _REF_URL.search(url)
    if match:
        return match.group("repo"), _url_ref(match), "the work product URL"

    # `owner/repo#ref` and `owner/repo@ref` are two spellings of one idea: 17
    # branch and commit products on the board use `@`, 15 of them alongside a
    # url that already resolves. Honouring only `#` left the other two taking
    # the whole `owner/repo@ref` string as the ref (JAN-232, JAN-625). The
    # `/` in the owner half is what distinguishes both from `branch@sha`, which
    # two products use and which names no repository.
    external = (wp.get("externalId") or "").strip()
    for separator in "#@":
        if separator in external:
            repo, _, ref = external.partition(separator)
            if "/" in repo and ref:
                return repo, ref, "the work product externalId"

    if url and "github.com" not in url:
        return None, None, "nothing"  # a local or non-GitHub remote; not checkable
    ref = external.removeprefix("refs/heads/") or None

    meta_repo, meta_ref = (None, None) if ref else metadata_ref(wp)
    ref = ref or meta_ref

    for repo, source in (
        (repo_from_url(url), "the work product URL"),
        (meta_repo, "the metadata URL"),
        (metadata_repo(wp), "metadata.repository"),
        (fallback_repo, fallback_source),
    ):
        if repo:
            return repo, ref, source
    return None, ref, "nothing"


def landed_as(wp: dict) -> str | None:
    value = _meta(wp).get("landedAs")
    return value.strip() if isinstance(value, str) and value.strip() else None


# --- The audit -------------------------------------------------------------


def audit_work_product(
    issue: dict, wp: dict, fallback: tuple[str | None, str]
) -> dict:
    """One work product -> one verdict row."""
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
        "repoSource": None,
        "ref": None,
        "head": None,
        "verdict": "unknown",
        "detail": "",
    }

    repo, ref, repo_source = parse_ref(wp, *fallback)
    row["repo"], row["ref"], row["repoSource"] = repo, ref, repo_source
    if not repo or not ref:
        row["verdict"] = "unresolved"
        row["detail"] = (
            f"no checkable GitHub repo/ref: url={wp.get('url')!r} "
            f"externalId={wp.get('externalId')!r} "
            f"metadata.repository={metadata_repo(wp)!r}"
        )
        if not ref and wp.get("type") == "commit" and _meta(wp).get("branch"):
            # Say why the one field that is there was refused, or the next
            # person will "correct" the record by copying it into the ref.
            row["detail"] += (
                f" — metadata.branch={_meta(wp)['branch']!r} is a branch name, not "
                "this commit's sha, and resolving a commit against a branch tip "
                "would report whatever is on that branch today as landed; record "
                "`metadata.sha`"
            )
    else:
        try:
            _resolve(row, wp, repo, ref)
        except AuditError as exc:
            row["verdict"] = "unknown"
            row["detail"] = str(exc)

    # Every verdict here is about one repository, and the row names it — but
    # until JAN-618 nothing said whether that repository was read off the
    # record or assumed from the project the card is filed in. A wrong guess
    # reads as lost work rather than as a misdirected question, so when the
    # answer is anything but `landed` the row says where the repository came
    # from.
    if row["verdict"] != "landed" and repo_source == "issue project":
        row["detail"] += (
            f" — note: {repo} is not recorded on this work product, it is the "
            "checkout of the project the card is filed in; a branch in another "
            "repository should record `metadata.repository`"
        )
    return row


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
            row["detail"] = f"merged {(pr.get('merged_at') or '')[:10]}"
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
            pr = merged_pr_for_branch(repo, ref)
            if pr is not None:
                row["verdict"] = "landed"
                row["detail"] = f"branch gone, merged as PR #{pr['number']}"
                return
            for head in (metadata_head(wp), ref):
                if not head or not _SHA.fullmatch(head):
                    continue
                if gh(f"repos/{repo}/commits/{head}") is None:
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
            # No branch and no head commit GitHub knows: there is nothing left
            # to check. Either it merged and was deleted, or the record was
            # never usable — and those read differently, so say which.
            recorded = metadata_head(wp)
            row["verdict"] = "unresolved"
            row["detail"] = f"branch {ref} is not on the remote and "
            row["detail"] += (
                f"its recorded head {recorded[:9]} is not on the remote either "
                "— never pushed"
                if recorded
                else "no head commit is recorded"
            )
            return
        row["head"] = branch["commit"]["sha"]
        if _ancestor_or_landed_as(row, wp, repo, row["head"]):
            return
        pr = merged_pr_for_branch(repo, ref)
        if pr is not None:
            row["verdict"] = "landed"
            row["detail"] = f"squash/rebase merged as PR #{pr['number']}"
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


def issue_repo(issue: dict, wps: list[dict]) -> tuple[str | None, str]:
    """The repository a card's bare refs belong to, and where that came from.

    A sibling work product that names the repository outright is the best
    evidence — in its url, in an `owner/repo#ref` externalId, or in its own
    `metadata.repository`, all of which are records rather than inferences
    (JAN-618). The card's project checkout is the fallback, and only ever an
    assumption: the project a card is filed in is where the agents' tooling
    lives, not necessarily where the branch is.
    """
    named = {
        repo
        for wp in wps
        for repo in [
            repo_from_url(wp.get("url"))
            or _repo_from_external(wp)
            or metadata_repo(wp)
        ]
        if repo
    }
    if len(named) == 1:
        return named.pop(), "a sibling work product"
    if issue.get("projectId"):
        repo = project_repo(issue["projectId"])
        if repo:
            return repo, "issue project"
    return None, "nothing"


def _repo_from_external(wp: dict) -> str | None:
    external = wp.get("externalId") or ""
    for separator in "#@":
        repo, _, ref = external.partition(separator)
        if ref and "/" in repo:
            return repo
    return None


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
ODD = ("unknown", "unresolved")
# Worst first: one bad work product makes the card bad.
PRECEDENCE = ("stranded", "missing", "unknown", "unresolved", "landed")


def issue_verdict(rows: list[dict]) -> str:
    """One card is stranded if any of its git work products is."""
    for state in PRECEDENCE:
        if any(r["verdict"] == state for r in rows):
            return state
    return "unknown"


def report(rows: list[dict], scope: str) -> str:
    by_issue: dict[str, list[dict]] = {}
    for row in rows:
        by_issue.setdefault(row["issue"] or row["issueId"], []).append(row)

    bad = {k: v for k, v in by_issue.items() if issue_verdict(v) in BAD}
    odd = {k: v for k, v in by_issue.items() if issue_verdict(v) in ODD}

    out = [f"# merge-audit — {scope}", ""]
    out.append(
        f"{len(by_issue)} card(s) with a git work product, "
        f"{len(by_issue) - len(bad) - len(odd)} landed, "
        f"**{len(bad)} stranded**, {len(odd)} undetermined."
    )
    out.append("")

    if bad:
        out += [
            "## Stranded — `done`, but nobody can run it",
            "",
            "| card | closed | repository | work product | head | says | the check |",
            "| --- | --- | --- | --- | --- | --- | --- |",
        ]
        for key in sorted(bad, key=_sort_key):
            for r in bad[key]:
                if r["verdict"] not in BAD:
                    continue
                out.append(
                    f"| {key} | {(r['completedAt'] or '-')[:10]} | "
                    f"{r['repo'] or '-'} | "
                    f"{r['type']} {r['ref'] or ''} | "
                    f"`{(r['head'] or '-')[:9]}` | {r['claimedStatus'] or '-'} | "
                    f"**{r['verdict']}** — {r['detail']} |"
                )
        out.append("")
        out.append(
            "A `done` card in this table should be `in_review` until its head is "
            "an ancestor of the default branch, or the work product should record "
            "a verified `metadata.landedAs`."
        )
        out.append("")

    if odd:
        out += [
            "## Undetermined — no checkable ref recorded",
            "",
            "| card | repository | from | work product | why |",
            "| --- | --- | --- | --- | --- |",
        ]
        for key in sorted(odd, key=_sort_key):
            for r in odd[key]:
                if r["verdict"] in ODD:
                    out.append(
                        f"| {key} | {r['repo'] or '-'} | {r['repoSource'] or '-'} | "
                        f"{r['type']} {r['ref'] or '-'} | {r['detail']} |"
                    )
        out += [
            "",
            "These are gaps in the record rather than verdicts: there is no ref "
            "left to check, or nothing says which repository the ref belongs to. "
            "A git work product should carry its `url` — `.../pull/N`, "
            "`.../tree/<branch>` or `.../commit/<sha>` — and a `branch` should "
            "record `metadata.headCommit`, so the question stays answerable "
            "after the branch is deleted. A `commit` must record its sha: its "
            "`metadata.branch` is not a substitute, because resolving a commit "
            "against a branch tip reports whatever is on that branch today "
            "(JAN-625).",
            "",
            "Read the `from` column before concluding anything was lost. "
            "`issue project` means no work product named a repository and the "
            "audit asked the remote of the project the card is filed in — which "
            "is the wrong remote for a card whose branch lives elsewhere "
            "(JAN-618). Such a work product should record "
            "`metadata.repository: \"owner/repo\"`.",
        ]
        out.append("")

    if not bad and not odd:
        out.append("Every card checked is an ancestor of its default branch.")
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

    board = len(issues)

    if args.issue:
        wanted = {w.strip() for w in args.issue}
        issues = [i for i in issues if i["identifier"] in wanted or i["id"] in wanted]
        missing = wanted - {i["identifier"] for i in issues} - {i["id"] for i in issues}
        if missing:
            # Say how many cards were searched. "no such issue" over a sweep
            # that silently stopped at 500 is how JAN-664 was found, and the
            # count is what distinguishes a missing card from a missing page.
            print(
                f"merge-audit: no such issue: {', '.join(sorted(missing))} "
                f"(searched {board} cards)",
                file=sys.stderr,
            )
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
        scope = f"{len(issues)} {args.status} card(s) of {board} on the board"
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
        print(report(rows, scope))

    return 1 if any(r["verdict"] in BAD for r in rows) else 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(130)

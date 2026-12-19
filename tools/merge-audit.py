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

    0   every git work product in scope was read and is landed
    1   at least one card is stranded or its ref has gone missing
    2   the audit itself could not run
    3   the audit ran, and at least one row could not be answered

`0` means *verified landed*, never *not verified*. Before JAN-635 a run with no
GitHub identity reported `unknown` for every row and still exited `0`, because
`unknown` was in neither the stranded set nor the missing one — so a gate that
reads `0` as "safe to close" closed every card it checked without checking any
of them. An audit that passes vacuously is not an audit. Anything unanswered is
now `3`, which is non-zero and distinct from `1`: `1` says work is stranded and
wants the card reopened, `3` says nobody knows yet and wants a credentialed
re-run.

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

A card takes the worst of its work products, so a record the card had already
replaced could outvote one that landed: JAN-630 carried a merged pull request
and a phantom branch with neither `url` nor `externalId`, and the phantom's
`unresolved` made the whole card undetermined. A product marked
`metadata.doNotLand` naming a `metadata.supersededBy` is `retired` and stops
voting — but only after the audit has checked that replacement, on the same
card, and found it landed. The retirement rests on the replacement's measured
verdict and never on a `status` field, which is the thing this tool exists to
disbelieve.

`status: "archived"` is such a field, so archiving a branch record does not by
itself retire it — and a card that archived a superseded branch without
recording the chain therefore stayed red for ever, with nothing in the report
saying which half was missing (JAN-673). A set-aside row that was not retired
now says so: whether `doNotLand` is absent, whether it names no replacement,
or whether the replacement it names has not landed. The last of those is the
gaming this tool is against — archiving a record is exactly how a stranded
card could be made to look clean — so it stays counted, and the note says why.

Retirement needs a replacement, and some work has none: the board decides a
branch will never land, in a repository it has parked or on a feature it has
dropped. That is not a measurement and the audit cannot check it, so it is kept
apart from everything that is. A record carrying `metadata.withdrawn` with a
`reason` and a `decidedBy` reads `withdrawn`, stops voting, and is printed in
full in its own section with the decision beside it — never folded into
`landed`, and never silent. What stops that being the archive hole by another
name is that it cannot buy a pass: like retirement, a card with nothing left
but withdrawn rows is undetermined, because no record may vouch for itself
(JAN-675).

Board-wide and repo-agnostic: it reads the repository list from Paperclip and
asks GitHub, so it never needs the project's own clone. It lives in this repo
because this is where the agents work.

Board-wide means every card, which is not what one request to the issue list
returns: that route pages at 500 without saying so, and the audit read the
first page only until JAN-664. A card missing from the sweep produces no row,
which reads as a clean report rather than as a gap — so `fetch_issues` pages to
an empty page and raises rather than return a prefix.

Three transports, in this order, because they fail for different reasons and
can answer different questions:

  * `gh api`, while `gh` has an identity. It answers everything, pull-request
    state included, and it is the only one with a usable rate limit.
  * **anonymous `api.github.com`** once `gh` has none. These repositories are
    public, so the REST API answers a credential-less GET perfectly well — and
    it is the only transport without an identity that can see a *pull request*.
    That is what settles the normal end state of merged work: a branch merged
    and then deleted leaves no ref and no ancestry to read, and only the PR
    says it landed (JAN-590). Its anonymous quota is 60 requests an hour, which
    is a single-card gate run many times over and a board-wide sweep not once.
  * the **git protocol** — anonymous `ls-remote` and a blobless fetch over
    `https://github.com/<owner>/<repo>.git` — once the REST API is unavailable
    too, which for an anonymous sweep means the quota (JAN-604). A run with no
    managed GitHub identity used to report `undetermined` for every card, and
    undetermined reads as stranded work; it cost a wrong question to Jan about
    JAN-609, whose branch had been merged two weeks earlier (JAN-635). Plain
    git needs no token and is on no quota at all, so it keeps answering when
    nothing else does.

What each transport can and cannot prove matters, and the report says which one
answered. The git protocol settles ref existence, tip shas and ancestry exactly
— that is `landed`, `stranded` and `missing`. It cannot see pull requests at
all, so a branch that still exists with a head that is not an ancestor stays
*undetermined*: a squash or rebase merge rewrites the commit, and ruling that
out needs the API. Asserting `stranded` there would be the same overreach this
tool was opened against. An anonymous REST read has no such blind spot — it is
the authenticated read without the identity — so a row it answered is as good
as a `gh` one, and is marked *(anon)* only so the provenance is visible.

Only public repositories can be read without an identity, by either anonymous
transport. A private one answers an anonymous git probe by asking for a
username, so such a row says the repository could not be read anonymously and
this run has no GitHub identity — never that the ref is gone.

Environment: PAPERCLIP_API_URL, PAPERCLIP_API_KEY, PAPERCLIP_COMPANY_ID. A `gh`
on PATH is used while it has an identity and not needed when it does not.
"""

from __future__ import annotations

import argparse
import atexit
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from concurrent.futures import ThreadPoolExecutor

GIT_WORK_PRODUCTS = ("pull_request", "branch", "commit")
CLOSING_STATUSES = ("done",)

# The verdict for a record the card replaced. Ranked below `landed` and in
# neither the stranded nor the undetermined set, because such a row neither
# condemns its card nor vouches for it — see `retire_superseded`.
RETIRED = "retired"

# The verdict for work the board decided will not land at all. Ranked and
# treated like `RETIRED` — neither for its card nor against it — but reached by
# a decision rather than by a measurement, so it is reported separately and
# says who decided; see `withdraw_not_landing`.
WITHDRAWN = "withdrawn"

# compare/<base>...<head> says the head is reachable from the base.
ANCESTOR_STATES = ("identical", "behind")

GITHUB_API = "https://api.github.com"


class AuditError(RuntimeError):
    pass


class NoRestAPI(AuditError):
    """The REST API is not available to this run, by any credential.

    Raised once `gh` has no identity *and* the anonymous fallback cannot be
    used either — the hourly quota is spent, or the network is not there. Not a
    failure to read a particular ref, so it is the cue to ask the git protocol,
    not the cue to give up.

    Named `NoGitHubIdentity` until JAN-590 added the anonymous transport, when
    "`gh` has no credentials" stopped being the only way to get here; the alias
    below keeps the old name working.
    """


# Every `except` in this file wants "the API could not be asked", which is what
# the class above now means. Kept as an alias rather than renamed at each site
# so the diff against JAN-635 stays readable.
NoGitHubIdentity = NoRestAPI


class NotReadableAnonymously(AuditError):
    """The git protocol could not read this repository without credentials.

    GitHub answers an anonymous probe of a private *or* a nonexistent
    repository the same way — by asking for a username — so this says only what
    is known: the repository could not be read, and there is no identity to read
    it with. It must never be reported as a missing ref.
    """

    def __init__(self, repo: str, detail: str = "") -> None:
        super().__init__(
            f"{repo} could not be read anonymously and this run has no GitHub "
            "identity, so whether the ref exists is unknown — the repository is "
            "private, or it is gone" + (f" ({detail})" if detail else "")
        )


class NeedsTheAPI(AuditError):
    """This question can only be answered over the API, which is unavailable.

    Pull-request state is the whole of it: the git protocol cannot see pull
    requests, so it cannot rule out a squash or rebase merge.
    """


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


# --- Which transport answered ------------------------------------------------

# Per row, so a verdict can say where it came from; globally, so the report can
# say so once at the top. A row is audited on one pool thread, so thread-local
# is the row.
_row_reads = threading.local()
TRANSPORTS_USED: set[str] = set()
_reads_lock = threading.Lock()


def note_read(transport: str) -> None:
    reads = getattr(_row_reads, "reads", None)
    if reads is None:
        reads = _row_reads.reads = set()
    reads.add(transport)
    with _reads_lock:
        TRANSPORTS_USED.add(transport)


def take_row_reads() -> list[str]:
    reads = getattr(_row_reads, "reads", None)
    _row_reads.reads = set()
    return sorted(reads or ())


# --- GitHub over `gh api` ----------------------------------------------------

# `gh: Not Found (HTTP 404)` for a missing ref, `HTTP 422` for a sha GitHub has
# never seen. Anchored on gh's own status wording rather than a bare "404",
# because the path is echoed back in the error and a sha can contain "404".
_GH_ABSENT = re.compile(r"\bHTTP (?:404|422)\b|gh: Not Found")
# gh has no credentials at all. Checked after _GH_ABSENT: the Paperclip launcher
# prints its "GitHub access unavailable" banner on every invocation, so this
# pattern matches the stderr of a plain 404 too.
_GH_NO_IDENTITY = re.compile(
    r"gh auth login|GH_TOKEN|GitHub access unavailable|No managed GitHub identity"
    r"|authentication token|\bHTTP 401\b",
    re.IGNORECASE,
)

# Worth one more try rather than losing the row. `broker_transport_unavailable`
# is the Paperclip launcher failing to fetch the token for a single invocation —
# measured under this sweep's own concurrency — after which `gh` runs with no
# credential and says so in the no-identity wording above. 5xx is GitHub itself.
_GH_TRANSIENT = re.compile(
    r"broker_transport_unavailable|\bHTTP 5\d\d\b", re.IGNORECASE
)
_GH_RETRY_PAUSE = 1.0

_gh_usable = True
_gh_lock = threading.Lock()


def _gh_identity_is_dead() -> bool:
    """Ask `gh` itself whether it still has an identity, cheapest way there is.

    The stderr patterns above are a guess read off one failed request, and a
    wrong guess is expensive: latching `_gh_usable` false downgrades the whole
    sweep to a transport that cannot see pull requests, which turns `stranded`
    rows into `undetermined` ones. A transient 401 — the launcher loses a race
    fetching the token for one of several concurrent invocations — looks
    exactly like a dead identity in that stderr and is not one. So confirm it
    against `gh api user` before believing it.
    """
    try:
        proc = subprocess.run(
            ["gh", "api", "user"],
            capture_output=True,
            text=True,
            timeout=120,
        )
    except (OSError, subprocess.SubprocessError):
        return True
    return proc.returncode != 0


def gh(path: str):
    """One REST read. None when GitHub says the thing is not there.

    `gh api` while it has an identity, anonymous `api.github.com` once it does
    not. Raises NoRestAPI only when neither can be asked, which is the cue for
    the git protocol — never a verdict, since reporting "nothing there" for a
    read that did not happen is the fault this tool exists to prevent.
    """
    try:
        return _gh_cli(path)
    except NoRestAPI:
        return _anon_api(path)


def _gh_cli(path: str):
    """`gh api <path>`. None for a missing ref, raises for anything else.

    Raises NoRestAPI once `gh` turns out to have no credentials, and remembers
    it: a board-wide sweep is hundreds of reads and there is no point paying for
    the subprocess each time. That latch is confirmed against `gh` itself before
    it is set, because believing it wrongly costs the sweep every answer only an
    authenticated read can give. A transient failure is retried once.
    """
    global _gh_usable
    with _gh_lock:
        if not _gh_usable:
            raise NoGitHubIdentity("gh has no GitHub identity in this run")
    for attempt in (1, 2):
        try:
            proc = subprocess.run(
                ["gh", "api", "-H", "Accept: application/vnd.github+json", path],
                capture_output=True,
                text=True,
                timeout=120,
            )
        except FileNotFoundError:
            # No `gh` on PATH at all. A supported configuration now that there
            # is an anonymous transport behind it, so latch and hand over
            # rather than die on the first read.
            with _gh_lock:
                _gh_usable = False
            raise NoGitHubIdentity("no `gh` on PATH") from None
        except subprocess.SubprocessError as exc:
            # A hung `gh` is one failed read, not a verdict and not a reason to
            # lose the rest of the sweep.
            raise NoGitHubIdentity(f"gh api {path} -> {exc}") from exc
        if proc.returncode == 0:
            note_read("gh")
            return json.loads(proc.stdout) if proc.stdout.strip() else None
        stderr = proc.stderr.strip()
        if _GH_ABSENT.search(stderr):
            note_read("gh")
            return None
        retryable = bool(_GH_TRANSIENT.search(stderr))
        if _GH_NO_IDENTITY.search(stderr):
            with _gh_lock:
                # Another thread may have settled this while we waited.
                if _gh_usable:
                    _gh_usable = not _gh_identity_is_dead()
                if not _gh_usable:
                    raise NoGitHubIdentity(f"gh api {path} -> no GitHub identity")
            # The identity is alive, so this was something else wearing its
            # stderr — the launcher losing the token for this one call. Worth
            # retrying; never worth degrading the whole sweep over.
            retryable = True
        if not retryable or attempt == 2:
            raise AuditError(f"gh api {path} -> {stderr[:300]}")
        time.sleep(_GH_RETRY_PAUSE)


# --- GitHub over anonymous api.github.com ------------------------------------

# Latched for the same reason as `_gh_usable`: once the hourly quota is spent it
# stays spent for up to an hour, and a board-wide sweep should pay one round
# trip to find that out, not one per row.
_anon_usable = True
_anon_lock = threading.Lock()


def _anon_api(path: str):
    """Unauthenticated `api.github.com`. Enough for a public repository.

    The only transport without an identity that can see a pull request, which
    is why it sits ahead of the git protocol: a merged-and-deleted branch has
    no ref and no ancestry left to read, and only its PR says it landed.

    Raises NoRestAPI for anything that is not GitHub answering — a spent quota,
    a 5xx, no network — so the git protocol gets its turn. A 404 or a 422 is an
    answer and stays a verdict: GitHub was asked and said the thing is not there.
    """
    global _anon_usable
    with _anon_lock:
        if not _anon_usable:
            raise NoGitHubIdentity(
                "the anonymous api.github.com quota is spent for this run"
            )
    req = urllib.request.Request(
        f"{GITHUB_API}/{path.lstrip('/')}",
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
            note_read("anon")
            return None
        if exc.code in (403, 429):
            # Rate limited, not answered. Reporting this as a missing ref is
            # exactly how an outage becomes a green audit (JAN-590).
            with _anon_lock:
                _anon_usable = False
            raise NoGitHubIdentity(
                f"anonymous GET {path} -> HTTP {exc.code}: rate limited. "
                "Unauthenticated api.github.com allows 60 requests an hour; "
                "a board-wide sweep needs an authenticated `gh` (JAN-604)"
            ) from exc
        # Any other status is this transport failing, not GitHub answering, so
        # it hands over to the git protocol like the quota does rather than
        # ending the row. A 5xx is the case that matters: api.github.com being
        # down says nothing about whether the ref exists, and git — which is a
        # different service on no quota — was answering throughout. Ending the
        # row here would record `unknown` for a question the next rung could
        # have settled, which is this card's own fault one transport along
        # (JAN-604). No latch: a 5xx is not sticky the way a spent quota is.
        raise NoRestAPI(
            f"anonymous GET {path} -> HTTP {exc.code}, so the REST API did not "
            "answer this read"
        ) from exc
    except OSError as exc:
        raise NoGitHubIdentity(f"anonymous GET {path} -> {exc}") from exc
    note_read("anon")
    return json.loads(body) if body.strip() else None


# --- GitHub over the git protocol --------------------------------------------

# Anonymous smart-HTTP. Not the REST API, so not on its 60-request anonymous
# hourly quota (JAN-604) — the reason this transport exists.
#
# GIT_TERMINAL_PROMPT=0 is not a nicety: GitHub answers an anonymous request for
# a private or nonexistent repository with a 401, and git then asks for a
# username on the terminal. Without this the audit hangs for ever on the first
# private repo it meets.
GIT_ENV = {
    "GIT_TERMINAL_PROMPT": "0",
    "GIT_ASKPASS": "",
    "SSH_ASKPASS": "",
    # A blobless mirror is a partial clone, so an ordinary local object lookup
    # will reach out to the remote to fill a gap. Presence checks here are
    # meant to be local and conclusive.
    "GIT_NO_LAZY_FETCH": "1",
}

_GIT_NEEDS_AUTH = re.compile(
    r"could not read Username|Authentication failed|terminal prompts disabled"
    r"|Repository not found|HTTP Basic|403 Forbidden",
    re.IGNORECASE,
)
_SYMREF_LINE = re.compile(r"^ref:\s+refs/heads/(?P<branch>\S+)\tHEAD$")
_REF_LINE = re.compile(r"^(?P<sha>[0-9a-f]{40})\trefs/heads/(?P<branch>.+)$")


# An `owner/repo` and nothing else. Some work products record a local checkout
# path in the slot a repository belongs in (`/home/jan/src/graphicartist#<branch>`
# as an externalId, JAN-592), and that must not be pasted into a github.com URL
# and asked about as though it were a repository.
_VALID_REPO = re.compile(r"^[\w.-]+/[\w.-]+$")
_FULL_SHA = re.compile(r"^[0-9a-f]{40}$")


def clone_url(repo: str) -> str:
    if not _VALID_REPO.match(repo or ""):
        raise AuditError(
            f"{repo!r} is not an owner/repo, so there is no github.com "
            "repository to read; the work product records a path or a name "
            "that is not a GitHub repository"
        )
    return f"https://github.com/{repo}.git"


def git(args: list[str], timeout: int = 180) -> subprocess.CompletedProcess:
    proc = subprocess.run(
        ["git", *args],
        capture_output=True,
        text=True,
        timeout=timeout,
        env={**os.environ, **GIT_ENV},
    )
    # The Paperclip launcher prints its own banner on every git invocation. It
    # is not this command's error and would otherwise be the whole of a reported
    # detail.
    proc.stderr = "\n".join(
        line
        for line in (proc.stderr or "").splitlines()
        if not line.startswith("Paperclip: GitHub access")
    ).strip()
    return proc


_scratch: list[str] = []


def _scratch_root() -> str:
    if not _scratch:
        path = tempfile.mkdtemp(prefix="merge-audit-")
        atexit.register(shutil.rmtree, path, True)
        _scratch.append(path)
    return _scratch[0]


_mirrors: dict[str, str] = {}
_mirror_lock = threading.Lock()


def mirror(repo: str) -> str:
    """A bare, blobless local copy of `repo`, created once per run.

    `--filter=blob:none` is what makes this cheap enough to be the default
    answer rather than a last resort: the full commit graph, which is all
    ancestry needs, without a single file's contents. This repository's 260
    commits arrive in well under a second.
    """
    with _mirror_lock:
        path = _mirrors.get(repo)
        if path is None:
            path = os.path.join(_scratch_root(), repo.replace("/", "__") + ".git")
            proc = git(["init", "--quiet", "--bare", path])
            if proc.returncode != 0:
                raise AuditError(f"git init {path} -> {proc.stderr.strip()[:200]}")
            git(["-C", path, "remote", "add", "origin", clone_url(repo)])
            _mirrors[repo] = path
        return path


_remotes: dict[str, dict] = {}
_remote_locks: dict[str, threading.Lock] = {}
_remotes_lock = threading.Lock()


def _lock_for(repo: str) -> threading.Lock:
    with _remotes_lock:
        return _remote_locks.setdefault(repo, threading.Lock())


def git_remote(repo: str) -> dict:
    """`{"default": <branch>, "heads": {branch: sha}}`, read anonymously.

    One `ls-remote --symref` answers three things at once — whether the
    repository is readable at all, what its default branch is, and every branch
    with its tip — so a whole repository costs one network call where the API
    costs one per ref.
    """
    lock = _lock_for(repo)
    with lock:
        if repo in _remotes:
            note_read("git")
            return _remotes[repo]
        proc = git(["ls-remote", "--symref", clone_url(repo)])
        if proc.returncode != 0:
            stderr = proc.stderr.strip()
            if _GIT_NEEDS_AUTH.search(stderr):
                raise NotReadableAnonymously(repo)
            raise AuditError(f"git ls-remote {repo} -> {stderr[:300]}")

        heads: dict[str, str] = {}
        default = None
        for line in proc.stdout.splitlines():
            symref = _SYMREF_LINE.match(line)
            if symref:
                default = symref.group("branch")
                continue
            ref = _REF_LINE.match(line)
            if ref:
                heads[ref.group("branch")] = ref.group("sha")
        if default is None:
            # An empty repository has no HEAD to resolve and nothing to be an
            # ancestor of.
            raise NotReadableAnonymously(repo, "the remote advertised no HEAD")
        _remotes[repo] = {"default": default, "heads": heads}
        note_read("git")
        return _remotes[repo]


def git_pull_head(repo: str, number: str) -> str | None:
    """The head sha of PR `number`, or None when the remote has no such PR.

    GitHub publishes `refs/pull/<N>/head` to anonymous clients. The PR's
    *state* stays invisible, but its head commit does not — and the head is
    what merged-ness is actually decided on.
    """
    proc = git(["ls-remote", clone_url(repo), f"refs/pull/{number}/head"])
    if proc.returncode != 0:
        stderr = proc.stderr.strip()
        if _GIT_NEEDS_AUTH.search(stderr):
            raise NotReadableAnonymously(repo)
        raise AuditError(f"git ls-remote {repo} pull/{number} -> {stderr[:300]}")
    note_read("git")
    for line in proc.stdout.splitlines():
        sha, _, name = line.partition("\t")
        if name.strip() == f"refs/pull/{number}/head":
            return sha.strip()
    return None  # the remote answered, and it has no such pull request


_fetched_bases: set[str] = set()


def _fetch_default_branch(repo: str) -> str:
    """Bring the default branch's commit graph local. Returns its ref name."""
    base = git_remote(repo)["default"]
    with _lock_for(repo):
        if repo not in _fetched_bases:
            proc = git(
                [
                    "-C",
                    mirror(repo),
                    "fetch",
                    "--quiet",
                    "--filter=blob:none",
                    "--no-tags",
                    "origin",
                    f"+refs/heads/{base}:refs/heads/{base}",
                ]
            )
            if proc.returncode != 0:
                raise AuditError(
                    f"git fetch {repo} {base} -> {proc.stderr.strip()[:300]}"
                )
            _fetched_bases.add(repo)
            note_read("git")
    return base


def _have_locally(repo: str, sha: str) -> bool:
    return git(["-C", mirror(repo), "cat-file", "-e", f"{sha}^{{commit}}"]).returncode == 0


def _git_commit_on_remote(repo: str, sha: str) -> bool:
    """Does the remote have this commit?

    `uploadpack.allowAnySHA1InWant` is on for github.com, so a commit can be
    asked for by sha even when it is on no branch — which is how "pushed but
    unmerged" is told apart from "never pushed at all".

    Only by its *whole* sha, though. An abbreviation cannot be asked for over
    the wire at all, so for one of those the question becomes whether it
    resolves inside the history already fetched. Resolving means the remote has
    it; failing to resolve means only that it is not on the default branch, and
    saying more than that is what NeedsTheAPI is raised for.
    """
    if _have_locally(repo, sha):
        return True

    if not _FULL_SHA.match(sha):
        # Bring the default branch's graph local, then let git resolve the
        # abbreviation against it.
        _fetch_default_branch(repo)
        if _have_locally(repo, sha):
            return True
        raise NeedsTheAPI(
            f"the record holds an abbreviated commit {sha}, which GitHub will "
            "not serve by itself — a commit can only be asked for by its full "
            "40-character sha — and it is not in the default branch's history, "
            "so whether the remote has it at all cannot be read over the git "
            "protocol; the work product should record the full sha"
        )

    with _lock_for(repo):
        if _have_locally(repo, sha):
            return True
        proc = git(
            [
                "-C",
                mirror(repo),
                "fetch",
                "--quiet",
                "--filter=blob:none",
                "--no-tags",
                "origin",
                sha,
            ]
        )
        note_read("git")
        if proc.returncode == 0:
            return True
        stderr = proc.stderr.strip()
        if "not our ref" in stderr or _GH_ABSENT.search(stderr):
            return False
        if _GIT_NEEDS_AUTH.search(stderr):
            raise NotReadableAnonymously(repo)
        # An unknown sha is refused the same way whatever the reason; only a
        # transport failure gets here.
        if "upload-pack" in stderr or "did not send all necessary objects" in stderr:
            return False
        raise AuditError(f"git fetch {repo} {sha[:12]} -> {stderr[:300]}")


def _git_is_ancestor(repo: str, sha: str) -> bool:
    base = _fetch_default_branch(repo)
    if not _have_locally(repo, sha):
        if not _FULL_SHA.match(sha):
            # An abbreviation that does not resolve inside the default branch's
            # history is not an ancestor of it. That is the whole question here,
            # so unlike the missing-or-stranded one it needs no API.
            return False
        if not _git_commit_on_remote(repo, sha):
            # The remote has never seen it, so it is on no branch of the
            # remote, the default branch included.
            return False
    proc = git(
        ["-C", mirror(repo), "merge-base", "--is-ancestor", sha, f"refs/heads/{base}"]
    )
    if proc.returncode in (0, 1):
        note_read("git")
        return proc.returncode == 0
    raise AuditError(
        f"git merge-base --is-ancestor {sha[:12]} {base} in {repo} -> "
        f"{proc.stderr.strip()[:300]}"
    )


# --- The questions, over whichever transport can answer them ------------------

_default_branches: dict[str, str] = {}


def default_branch(repo: str) -> str:
    if repo not in _default_branches:
        try:
            info = gh(f"repos/{repo}")
            if info is None:
                raise AuditError(f"repository {repo} not found")
            _default_branches[repo] = info["default_branch"]
        except NoGitHubIdentity:
            _default_branches[repo] = git_remote(repo)["default"]
    return _default_branches[repo]


_ancestor_cache: dict[tuple[str, str], bool] = {}


def is_ancestor(repo: str, sha: str) -> bool:
    """The check. True when sha is reachable from the repository's default branch.

    A cache hit notes no transport of its own, and needs none: reaching this
    question at all means the row has already read the remote's refs through
    `git_remote` or `gh`, so it is marked either way.
    """
    key = (repo, sha)
    if key not in _ancestor_cache:
        try:
            base = default_branch(repo)
            cmp = gh(f"repos/{repo}/compare/{base}...{sha}")
            if cmp is None:
                raise AuditError(f"{repo}: cannot compare {base}...{sha}")
            _ancestor_cache[key] = cmp["status"] in ANCESTOR_STATES
        except NoGitHubIdentity:
            _ancestor_cache[key] = _git_is_ancestor(repo, sha)
    return _ancestor_cache[key]


def branch_head(repo: str, branch: str) -> str | None:
    """The branch's tip sha, or None when the remote does not have the branch."""
    try:
        info = gh(f"repos/{repo}/branches/{branch}")
        return info["commit"]["sha"] if info else None
    except NoGitHubIdentity:
        return git_remote(repo)["heads"].get(branch)


def commit_on_remote(repo: str, sha: str) -> str | None:
    """The commit's full sha if the remote has it, else None.

    Returns the resolved sha rather than a flag because a work product may
    record an abbreviated one, and the row should name the whole thing.
    """
    try:
        info = gh(f"repos/{repo}/commits/{sha}")
        return info["sha"] if info else None
    except NoGitHubIdentity:
        if not _git_commit_on_remote(repo, sha):
            return None
        proc = git(["-C", mirror(repo), "rev-parse", f"{sha}^{{commit}}"])
        return proc.stdout.strip() if proc.returncode == 0 else sha


def merged_pr_for_branch(repo: str, branch: str) -> dict | None:
    """The merged PR for a branch, if there is one.

    Raises NeedsTheAPI without an identity: the git protocol cannot see pull
    requests, and `None` here means "no merged PR exists", which would be a
    claim rather than a reading.
    """
    owner = repo.split("/")[0]
    try:
        prs = (
            gh(f"repos/{repo}/pulls?state=all&head={owner}:{branch}&per_page=100") or []
        )
    except NoGitHubIdentity:
        raise NeedsTheAPI(
            "a squash or rebase merge cannot be ruled out: pull requests are "
            "invisible to the git protocol and this run has no GitHub identity"
        ) from None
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
# The same correspondence read the other way: the kind a url path names.
_KIND_FROM_URL = {path: kind for kind, path in _URL_KIND.items()}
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


def url_kind(wp: dict) -> str | None:
    """The kind of ref the work product's own URL names, if it names one.

    Records disagree with themselves. JAN-567 carries a `commit` product whose
    url is `.../pull/18`; the board also holds `branch` products whose url is a
    pull request. The url is the better evidence of the two — it was written by
    whatever opened the pull request, where `type` is a field somebody chose off
    a list — so this is the same reasoning as never trusting `status`.

    It matters because `parse_ref` has already taken the *ref* out of that url.
    A `branch` product whose url is `.../pull/68` therefore arrives at `_resolve`
    with ref `68` and kind `branch`, and asks `branches/68`: a question about
    nothing, answered "the ref has gone missing". That is a statement about the
    record dressed up as one about the work. Since JAN-635 it is at least a loud
    one — `unresolved` is in `ODD` and exits 3 — but an unanswerable row over
    work that did land is the false alarm JAN-635 was itself opened about, and
    here the answer was readable the whole time (JAN-602).
    """
    match = _REF_URL.search(wp.get("url") or "")
    return _KIND_FROM_URL.get(match.group("kind")) if match else None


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
        "reads": [],
    }

    take_row_reads()  # whatever the pool thread read for the previous row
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

    row["reads"] = take_row_reads()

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
    # Which question to ask is read off the url before it is read off `type`,
    # because the ref in hand was read off the url too (see `url_kind`). The
    # disagreement goes in the row rather than being resolved silently: a
    # mislabelled record is worth correcting on the board, and nothing else in
    # the report would show it (JAN-602).
    kind = url_kind(wp) or wp.get("type")
    if kind != wp.get("type"):
        row["type"] = f"{wp.get('type')} (url says {kind})"

    if kind == "pull_request":
        try:
            pr = gh(f"repos/{repo}/pulls/{ref}")
        except NoGitHubIdentity:
            _resolve_pr_without_the_api(row, wp, repo, ref)
            return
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
        head = branch_head(repo, ref)
        if head is None:
            # The branch is gone, or the externalId was a commit all along.
            try:
                pr = merged_pr_for_branch(repo, ref)
            except NeedsTheAPI:
                pr = None  # settled below by the recorded head, or reported as such
            if pr is not None:
                # Cite shas, not just the PR number: a reader checking this
                # row should not have to make another API call to find out
                # what landed. The branch head is what the work product
                # recorded; the merge commit is what is on the default branch,
                # and they are different commits — conflating them has already
                # cost one wrong sha on JAN-590.
                row["verdict"] = "landed"
                row["head"] = (pr.get("head") or {}).get("sha") or row["head"]
                merge_sha = pr.get("merge_commit_sha") or ""
                row["detail"] = (
                    f"branch gone, merged as PR #{pr['number']}"
                    + (f" at {merge_sha[:12]}" if merge_sha else "")
                    + (f", {(pr.get('merged_at') or '')[:10]}" if pr.get("merged_at") else "")
                )
                return
            for candidate in (metadata_head(wp), ref):
                if not candidate or not _SHA.fullmatch(candidate):
                    continue
                resolved = commit_on_remote(repo, candidate)
                if resolved is None:
                    continue
                row["head"] = resolved
                if _ancestor_or_landed_as(row, wp, repo, resolved):
                    row["detail"] = f"branch gone, but {row['detail']}"
                else:
                    row["verdict"] = "stranded"
                    row["detail"] = (
                        f"branch gone and {resolved[:9]} is not an ancestor of "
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
        row["head"] = head
        if _ancestor_or_landed_as(row, wp, repo, head):
            return
        try:
            pr = merged_pr_for_branch(repo, ref)
        except NeedsTheAPI as exc:
            # The branch is on the remote and its head is not an ancestor. Over
            # the API that is `stranded`, because a merged PR would have been
            # found. Over the git protocol alone it is not: a squash or rebase
            # merge rewrites the commit, leaving exactly this shape. Calling it
            # stranded here would be inventing the half of the answer this
            # transport cannot see — the overreach JAN-635 was opened about.
            row["verdict"] = "unknown"
            row["detail"] = (
                f"branch head {head[:9]} is not an ancestor of "
                f"{default_branch(repo)}, and {exc}; a verified "
                "`metadata.landedAs` or a credentialed re-run would settle it"
            )
            return
        if pr is not None:
            row["verdict"] = "landed"
            row["detail"] = f"squash/rebase merged as PR #{pr['number']}"
            return
        row["verdict"] = "stranded"
        row["detail"] = "branch head is not an ancestor of " + default_branch(repo)
        return

    if kind == "commit":
        if not re.fullmatch(r"[0-9a-f]{7,40}", ref):
            # A `commit` product whose ref is not a sha at all — a branch name
            # in `externalId` is the usual cause. (A pull-request *url* under
            # this type was the other one, JAN-567, and no longer arrives here:
            # `url_kind` sends it to the `pull_request` arm.) Asking the remote
            # for it would answer "never pushed", which would be a statement
            # about the record dressed up as one about the work.
            row["verdict"] = "unresolved"
            row["detail"] = (
                f"the work product is typed `commit` but its ref {ref!r} is not "
                f"a commit sha: url={wp.get('url')!r}"
            )
            return
        head = commit_on_remote(repo, ref)
        if head is None:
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
        row["head"] = head
        if _ancestor_or_landed_as(row, wp, repo, head):
            return
        row["verdict"] = "stranded"
        row["detail"] = "commit is not an ancestor of " + default_branch(repo)
        return

    row["verdict"] = "unresolved"
    row["detail"] = f"unhandled work-product type {kind!r}"


def _resolve_pr_without_the_api(row: dict, wp: dict, repo: str, ref: str) -> None:
    """A `pull_request` work product with no identity to read the PR with.

    `refs/pull/<N>/head` is anonymous, so the head commit is still readable and
    the real question — is it an ancestor — can still be asked. What is lost is
    the PR's own `merged` flag, which is the only thing that can distinguish a
    squash or rebase merge from work that never landed.
    """
    if not re.fullmatch(r"\d+", ref or ""):
        row["verdict"] = "unresolved"
        row["detail"] = (
            f"pull request {ref!r} is not a number, and without a GitHub "
            "identity there is no API to resolve it against"
        )
        return

    head = git_pull_head(repo, ref)
    if head is None:
        row["verdict"] = "unresolved"
        row["detail"] = (
            f"the remote has no refs/pull/{ref}/head, so {repo} has no PR "
            f"#{ref} — read over the git protocol, no API"
        )
        return

    row["head"] = head
    row["ref"] = f"#{ref}"
    if _ancestor_or_landed_as(row, wp, repo, head):
        return
    row["verdict"] = "unknown"
    row["detail"] = (
        f"PR #{ref} head {head[:9]} is not an ancestor of {default_branch(repo)}, "
        "and its merged state is invisible to the git protocol, which is the "
        "only transport this run has; a squash or rebase merge would look "
        "exactly like this, so it is not called stranded"
    )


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
        rows = list(pool.map(lambda job: audit_work_product(*job), jobs))

    wps = {wp.get("id"): wp for wps in products for wp in wps}
    retire_superseded(rows, wps)
    withdraw_not_landing(rows, wps)
    return rows


def retire_superseded(rows: list[dict], wps: dict[str, dict]) -> None:
    """Stop a record the card itself retired from outvoting its replacement.

    A work product marked `doNotLand` that names a `supersededBy` is a dead
    branch the card already replaced. But a card takes the worst of its rows,
    so one such phantom — no `url`, no `externalId`, nothing left to check —
    read as undetermined over a sibling pull request that verifiably landed,
    and the card came back unverified (JAN-630).

    The replacement is not taken on trust: this only fires when `supersededBy`
    names a work product that is a row on the *same card* and whose own
    measured verdict is `landed`. Neither record's `status` is consulted —
    `status: "merged"` lying is the fault this tool exists to catch — so what
    retires a row is the sibling's verdict, never a claim about itself.
    """
    landed = {r["workProductId"]: r["issueId"] for r in rows if r["verdict"] == "landed"}
    siblings = {(r["issueId"], r["workProductId"]): r for r in rows}
    for row in rows:
        if row["verdict"] == "landed":
            continue
        wp = wps.get(row["workProductId"]) or {}
        meta = _meta(wp)
        superseder = meta.get("supersededBy")
        if not meta.get("doNotLand") or landed.get(superseder) != row["issueId"]:
            if set_aside(wp):
                row["detail"] += retirement_shortfall(row, meta, siblings)
            continue
        was = row["detail"]
        row["verdict"] = RETIRED
        row["detail"] = (
            f"the card retired this record (`doNotLand`) and named work product "
            f"{superseder} as its replacement, which is landed"
        )
        if was:
            row["detail"] += f" — before retirement this row read: {was}"


# The card's own word that it has put a record aside. Never a verdict and
# never an input to one — `status: "merged"` lying on an unmerged head is the
# fault this tool exists to catch, and `archived` is the same kind of claim.
# It selects which *explanation* to print beside a verdict already measured.
SET_ASIDE_STATUSES = ("archived",)


def set_aside(wp: dict) -> bool:
    """Has the card said, by any of its spellings, that it abandoned this?"""
    meta = _meta(wp)
    return (
        wp.get("status") in SET_ASIDE_STATUSES
        or bool(meta.get("doNotLand"))
        or bool(meta.get("notForMerge"))
    )


def retirement_shortfall(row: dict, meta: dict, siblings: dict) -> str:
    """Why a record the card abandoned is still voting, and what would retire it.

    Retirement rests on a replacement the audit has *checked* and never on a
    status, so a card can archive a branch and still find the audit reading it
    (JAN-630). Without this note the row prints `archived` in the `says` column
    beside a `stranded` verdict and no account of the difference, so the card
    reads as permanently red and the remedy — record the chain — is invisible
    (JAN-673).

    The last case is the one that must keep failing. Archiving a record is also
    how a genuinely stranded card could be made to look clean, so a replacement
    that has not landed does not retire anything; it only earns a row saying
    what is still missing.
    """
    superseder = meta.get("supersededBy")
    if not meta.get("doNotLand"):
        return (
            " — note: the card has this record set aside but it carries no "
            "`metadata.doNotLand`, so the audit still counts it. A branch the "
            "card has replaced should record `doNotLand: true` and "
            '`supersededBy: "<work product id>"` naming the replacement, which '
            "the audit retires this row against once it has found it landed"
        )
    if not superseder:
        return (
            " — note: this record is marked `doNotLand` but names no "
            "`metadata.supersededBy`, so there is no replacement to check. A "
            "retirement with nothing to point at is a record vouching for "
            "itself, which is the one thing this tool disbelieves"
        )
    replacement = siblings.get((row["issueId"], superseder))
    if replacement is None:
        return (
            f" — note: `metadata.supersededBy` names {superseder}, which is "
            "not a git work product on this card, so there is nothing for the "
            "audit to check; the replacement has to be recorded on the same "
            "card for the chain to be followable"
        )
    return (
        f" — note: `metadata.supersededBy` names {superseder}, whose own "
        f"measured verdict is `{replacement['verdict']}` and not `landed`, so "
        "the retirement is not earned yet and this row still counts. "
        "Archiving a record cannot by itself clear a card"
    )


# The fields a withdrawal has to carry. `reason` because a row that stops
# counting has to say what it was traded for, and `decidedBy` because the
# clearance is somebody's decision rather than a measurement — so the record
# names whom a reader should go and ask. A withdrawal with neither is a record
# vouching for itself, which is the one thing this tool disbelieves.
WITHDRAWAL_FIELDS = ("reason", "decidedBy")


def withdraw_not_landing(rows: list[dict], wps: dict[str, dict]) -> None:
    """Set aside work the board decided will never land, and say who decided.

    Retirement needs a replacement the audit can measure. Some work has none:
    the three rows left at the end of JAN-675 were live, unlanded and correct —
    `jan65-rust-spike` on a feature that has never worked, and
    `jan-51/audiveris-step-timeout` — in two repositories Jan parked on
    2026-12-03. Nothing superseded them, so nothing could retire them, and the
    board's own decision not to land them had no way into the record. The gate
    stayed red on work nobody intends to do.

    So this is deliberately not a measurement and does not pretend to be one. A
    withdrawn row keeps the verdict it measured in its detail, is reported in
    its own section with the decision and the decider beside it, and is never
    folded into `landed`. What stops it being the archive hole by another name:
    it takes an explicit `metadata.withdrawn` object naming both a `reason` and
    a `decidedBy` — `status: "archived"` and a bare `withdrawn: true` buy
    nothing — and, like retirement, it cannot carry a pass on its own, so
    withdrawing a card's only branch leaves that card undetermined rather than
    green.
    """
    for row in rows:
        if row["verdict"] in ("landed", RETIRED):
            continue
        decision = _meta(wps.get(row["workProductId"]) or {}).get("withdrawn")
        if not decision:
            continue
        if not isinstance(decision, dict) or not all(
            str(decision.get(field) or "").strip() for field in WITHDRAWAL_FIELDS
        ):
            row["detail"] += withdrawal_shortfall(decision)
            continue
        was = row["detail"]
        row["verdict"] = WITHDRAWN
        row["detail"] = (
            f"the board decided this will not land: {decision['reason']} — "
            f"decided by {decision['decidedBy']}"
        )
        if decision.get("decidedOn"):
            row["detail"] += f" on {decision['decidedOn']}"
        if was:
            row["detail"] += f" — the row it withdrew read: {was}"


def withdrawal_shortfall(decision) -> str:
    """Why a record claiming withdrawal is still counted, and what it is missing.

    Said only to a record that asked to be withdrawn, never to an ordinary
    stranded row — telling every red row how to stop being red is the invitation
    this tool exists to refuse.
    """
    if not isinstance(decision, dict):
        return (
            " — note: `metadata.withdrawn` is not an object, so there is no "
            "decision recorded and the audit still counts this row. A "
            "withdrawal reads `withdrawn: {\"reason\": \"<why it will never "
            'land>", "decidedBy": "<who decided>"}`; a bare flag is a record '
            "clearing itself"
        )
    missing = [f for f in WITHDRAWAL_FIELDS if not str(decision.get(f) or "").strip()]
    return (
        f" — note: `metadata.withdrawn` is missing {' and '.join(missing)}, so "
        "the audit still counts this row. A withdrawal is a decision and not a "
        "measurement, so it only stops counting once the record says what it "
        "was and whose it was"
    )


# --- Reporting -------------------------------------------------------------

BAD = ("stranded", "missing")
ODD = ("unknown", "unresolved")
# Neither set holds `RETIRED` or `WITHDRAWN`, on purpose: such a row neither
# condemns its card nor vouches for it, so it does not vote at all. Both are
# defined at the top of the file.
NON_VOTING = (RETIRED, WITHDRAWN)
# Worst first: one bad work product makes the card bad.
PRECEDENCE = ("stranded", "missing", "unknown", "unresolved", "landed") + NON_VOTING

# Exit status. A caller gates card closure on these, so they have to separate
# the two answers from the two ways of not having one (JAN-635).
EXIT_LANDED = 0
EXIT_STRANDED = 1
EXIT_CANNOT_RUN = 2
EXIT_UNDETERMINED = 3

EXIT_MEANING = {
    EXIT_LANDED: "every git work product in scope was read and is landed",
    EXIT_STRANDED: "work is stranded; the card wants reopening",
    EXIT_CANNOT_RUN: "the audit could not run",
    EXIT_UNDETERMINED: (
        "the audit ran but could not answer every row; this is not a pass, "
        "and not a claim that anything is lost"
    ),
}


def exit_code(rows: list[dict]) -> int:
    """The answer as a status, where not knowing is never `0`.

    Stranded outranks undetermined: a card with one stranded work product and
    one unreadable one wants reopening either way, and `1` is the louder of the
    two. Empty scope is `0` — there was no git work product to contradict, and
    a gate run on a documentation-only card should not fail.

    Retired rows do not vote, but they cannot carry a pass on their own either:
    retirement is only legitimate because a landing sibling vouched for it, so
    a set with nothing left but retired rows is a record contradicting itself.
    Withdrawn rows are held to the same rule for a different reason — a
    withdrawal is a decision and not a measurement, so a card cleared by nothing
    but decisions has been read by nobody (JAN-675).
    """
    voting = [r for r in rows if r["verdict"] not in NON_VOTING]
    if any(r["verdict"] in BAD for r in voting):
        return EXIT_STRANDED
    if any(r["verdict"] in ODD for r in voting):
        return EXIT_UNDETERMINED
    if rows and not voting:
        return EXIT_UNDETERMINED
    return EXIT_LANDED


def issue_verdict(rows: list[dict]) -> str:
    """One card is stranded if any of its git work products is."""
    for state in PRECEDENCE:
        if any(r["verdict"] == state for r in rows):
            return state
    return "unknown"


_ANON_NOTE = (
    "anonymous `api.github.com` — the authenticated read without the "
    "credential. It answers everything `gh` would for a public repository, "
    "pull requests included, so a row it answered is as sound as an "
    "authenticated one; its only limit is 60 requests an hour. Rows marked "
    "*(anon)*."
)

_GIT_NOTE = (
    "the **git protocol** — anonymous `ls-remote` and a blobless fetch of "
    "`https://github.com/<owner>/<repo>.git`, which settles ref existence and "
    "ancestry exactly and is on no quota. What it cannot see is pull requests, "
    "so a branch whose head is not an ancestor is reported undetermined rather "
    "than stranded: a squash or rebase merge looks the same from here. Private "
    "repositories cannot be read this way at all. Rows marked *(git)*."
)


def transport_banner() -> str:
    """Said once, at the top: which transports this run's verdicts came from.

    A verdict read without an identity is still a verdict, but a reader should
    be able to see which one it was (JAN-635, JAN-590) — and the two anonymous
    transports are not equally capable, so it names them separately.
    """
    notes = [
        note
        for transport, note in (("anon", _ANON_NOTE), ("git", _GIT_NOTE))
        if transport in TRANSPORTS_USED
    ]
    if not notes:
        return ""
    if "gh" in TRANSPORTS_USED:
        lead = (
            "Some verdicts were read without an identity: `gh` lost its "
            "credential part-way through this run, so the audit fell back to "
        )
    else:
        lead = (
            "**Read without an identity throughout.** `gh` has no credential in "
            "this run, so every verdict came from "
        )
    return lead + "; ".join(notes)


def evidence(row: dict) -> str:
    """Which transport answered this row, when it was not the authenticated one."""
    reads = row.get("reads") or ()
    marks = [f" *({t})*" for t in ("anon", "git") if t in reads]
    return "".join(marks)


def report(rows: list[dict], scope: str) -> str:
    by_issue: dict[str, list[dict]] = {}
    for row in rows:
        by_issue.setdefault(row["issue"] or row["issueId"], []).append(row)

    bad = {k: v for k, v in by_issue.items() if issue_verdict(v) in BAD}
    # A card reading `retired` or `withdrawn` has nothing left but rows that do
    # not vote, which is the degenerate record `exit_code` also refuses to pass;
    # count it undetermined.
    odd = {
        k: v
        for k, v in by_issue.items()
        if issue_verdict(v) in ODD or issue_verdict(v) in NON_VOTING
    }
    retired = [r for r in rows if r["verdict"] == RETIRED]
    withdrawn = [r for r in rows if r["verdict"] == WITHDRAWN]

    out = [f"# merge-audit — {scope}", ""]
    out.append(
        f"{len(by_issue)} card(s) with a git work product, "
        f"{len(by_issue) - len(bad) - len(odd)} landed, "
        f"**{len(bad)} stranded**, {len(odd)} undetermined."
    )
    out.append("")
    banner = transport_banner()
    if banner:
        out += [banner, ""]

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
                    f"**{r['verdict']}**{evidence(r)} — {r['detail']} |"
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
            "## Undetermined — the question could not be answered",
            "",
            "| card | repository | from | work product | why |",
            "| --- | --- | --- | --- | --- |",
        ]
        for key in sorted(odd, key=_sort_key):
            for r in odd[key]:
                if r["verdict"] in ODD:
                    out.append(
                        f"| {key} | {r['repo'] or '-'} | {r['repoSource'] or '-'} | "
                        f"{r['type']} {r['ref'] or '-'}{evidence(r)} | {r['detail']} |"
                    )
        out += [
            "",
            "**None of these says the work is lost.** Read the `why` column for "
            "which kind of gap it is. Some are gaps in the record: there is no "
            "ref left to check, or nothing says which repository the ref belongs "
            "to. A git work product should carry its `url` — `.../pull/N`, "
            "`.../tree/<branch>` or `.../commit/<sha>` — and a `branch` should "
            "record `metadata.headCommit`, so the question stays answerable "
            "after the branch is deleted. A `commit` must record its sha: its "
            "`metadata.branch` is not a substitute, because resolving a commit "
            "against a branch tip reports whatever is on that branch today "
            "(JAN-625).",
            "",
            "Others are gaps in *access*, and read differently. "
            "\"could not be read anonymously\" means the repository answered the "
            "audit's credential-less probe by asking for a username — it is "
            "private, or it does not exist — and this run has no GitHub identity "
            "to try instead; nothing is known about the ref either way. "
            "\"invisible to the git protocol\" means the head was read and is not "
            "an ancestor, but pull requests cannot be seen without the API, and "
            "a squash or rebase merge is indistinguishable from this. Reaching "
            "that row at all means the anonymous REST quota was spent too, "
            "since an anonymous read does see pull requests (JAN-590). Both "
            "want a credentialed re-run, not a reopened card (JAN-635).",
            "",
            "Read the `from` column before concluding anything was lost. "
            "`issue project` means no work product named a repository and the "
            "audit asked the remote of the project the card is filed in — which "
            "is the wrong remote for a card whose branch lives elsewhere "
            "(JAN-618). Such a work product should record "
            "`metadata.repository: \"owner/repo\"`.",
        ]
        out.append("")

    if retired:
        out += [
            "## Retired — replaced by a sibling that landed",
            "",
            "| card | work product | why |",
            "| --- | --- | --- |",
        ]
        for r in retired:
            out.append(
                f"| {r['issue'] or r['issueId']} | {r['type']} {r['ref'] or '-'} | "
                f"{r['detail']} |"
            )
        out += [
            "",
            "These rows are not counted for or against their card. Each is a "
            "record the card marked `doNotLand` and pointed at a replacement, "
            "and the audit checked that replacement and found it landed — so "
            "the dead record stops outvoting it (JAN-630). Nothing here rests "
            "on a work product's own `status`, which this tool never trusts; "
            "only the replacement's measured verdict retires a row. Such a "
            "record still wants deleting from the card.",
            "",
        ]

    if withdrawn:
        out += [
            "## Withdrawn — the board decided this will not land",
            "",
            "| card | repository | work product | head | the decision |",
            "| --- | --- | --- | --- | --- |",
        ]
        for r in withdrawn:
            out.append(
                f"| {r['issue'] or r['issueId']} | {r['repo'] or '-'} | "
                f"{r['type']} {r['ref'] or '-'} | `{(r['head'] or '-')[:9]}` | "
                f"{r['detail']} |"
            )
        out += [
            "",
            "**These rows are a decision and not a measurement, and this is the "
            "only section of this report that is.** Each is work that was "
            "measured as not landed and is still not landed; what changed is "
            "that the board said it never will — a parked repository, a dropped "
            "feature — so the audit stops asking. Nothing here was superseded: "
            "a record with a landed replacement belongs in *Retired* above, "
            "where the clearance is checkable. That is why each row has to name "
            "its `reason` and its `decidedBy`, and why the branch described here "
            "still exists and is still unmerged. If the decision is reversed, "
            "delete `metadata.withdrawn` and the row comes back exactly as it "
            "was (JAN-675).",
            "",
        ]

    if not by_issue:
        out.append("No card in scope carries a git work product; nothing to check.")
        out.append("")
    elif not bad and not odd:
        out.append("Every card checked is an ancestor of its default branch.")
        out.append("")

    # Said last, because the caller acts on the status and not on the prose.
    code = exit_code(rows)
    out.append(f"Exit {code} — {EXIT_MEANING[code]}")
    out.append("")
    return "\n".join(out)


def _sort_key(identifier: str):
    match = re.search(r"(\d+)$", identifier or "")
    return (0, int(match.group(1))) if match else (1, 0)


# --- Entry point -----------------------------------------------------------


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Audit closed cards for work that was never merged.",
        epilog="exit 0 read and landed, 1 stranded, 2 could not run, "
        "3 ran but could not answer every row. Only 0 means verified.",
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
        return EXIT_CANNOT_RUN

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
            return EXIT_CANNOT_RUN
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
        return EXIT_CANNOT_RUN

    if args.json:
        json.dump(rows, sys.stdout, indent=1)
        sys.stdout.write("\n")
    else:
        print(report(rows, scope))

    return exit_code(rows)


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(130)

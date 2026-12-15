#!/usr/bin/env python3
"""merge-audit-repo-test.py — which remote does the audit ask, and about what?

    ctest -R merge-audit-repo

`tools/merge-audit.py` answers one question — is this head an ancestor of its
default branch — and the answer is worthless if it was asked of the wrong
repository. On 2026-12-14 it was: JAN-609's `branch` work product recorded
`metadata.repository: "janszafranski/graphicartist"` in as many words, and the
audit queried `janszafranski/pagedesigner`, because `parse_ref` read the
repository from `url`, from an `owner/repo#ref` `externalId`, and otherwise
from the project the *card* was filed in — never from `metadata.repository`.
A card can be filed in the pagedesigner project because that is where the
agents' tooling lives while its branch is in another repository, and then the
audit can only answer "the ref has gone missing". That reads as stranded work
rather than as a misdirected question, which is the one confusion this tool
exists to remove (JAN-618).

The ref it asks about had the same hole one field over, and it was still open
the next day: with `externalId` null, `parse_ref` read no ref at all, and seven
products on six cards whose branch or sha is recorded in `metadata` read as
"no checkable GitHub repo/ref" — a gap in the audit reported as a gap in the
record (JAN-625). The ref cases below are that fix, and the sharp edge in it:
52 `commit` products carry `metadata.branch`, and resolving a commit against a
branch name asks GitHub about the *tip of that branch*, which is an ancestor of
the default branch by construction. Reading that field for a commit would not
recover a verdict, it would manufacture `landed` for an unpushed commit.

A third hole was behind both, and it decided whether a card was asked about at
all: `fetch_issues` was one request to a list route that pages at 500 and says
nothing about it. The board passed 500, so 97 git work products across 57 cards
were never fetched — and an unfetched card produces no row, so the report read
clean rather than short. The sweep cases cover the paging loop, the empty page
it takes as proof, and the routes that would truncate anyway (JAN-664).

And one hole in *which question* the ref is put to. `_resolve` asks a different
thing per kind — `pulls/<ref>`, `branches/<ref>`, `commits/<ref>` — and it read
the kind off `type` while reading the ref off `url`. Records disagree: a
`branch` product whose url is `.../pull/68` arrived with ref `68` and asked
`branches/68`, and a `commit` product whose url is `.../pull/18` asked
`commits/18` (JAN-567). Nothing is named either of those, so the row came back
`unresolved` and the card read as unanswerable — over work that had merged, and
whose merge the very next question would have found. JAN-635 made that loud
(`unresolved` exits 3), which turns it from a card closed on no evidence into a
gate that will not pass one; neither is the answer, and the answer was there.
The url outranks `type`, and the row says when the two disagree (JAN-602).

So these are resolution and sweep cases only. They call `parse_ref`, `url_kind`
and `issue_repo` directly with work products shaped like the board's own, drive
`fetch_issues` against stub pagers in place of `api_get`, and drive `_resolve`
with every GitHub transport replaced — so they touch neither GitHub nor
Paperclip: which remote is asked, about what, in which form, and on whose behalf
is all decided before any network call. The end-to-end check against the live
board is `tools/merge-audit.py --issue JAN-609`, which needs credentials this
suite does not have.

Run as:  python3 tests/merge-audit-repo-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import os
import re
import sys
from pathlib import Path

PROJECT_REPO = "janszafranski/pagedesigner"
BRANCH_REPO = "janszafranski/graphicartist"

failures: list[str] = []
passed = 0


def check(name: str, got, want) -> None:
    global passed
    if got == want:
        passed += 1
        return
    failures.append(f"{name}\n      expected: {want!r}\n           got: {got!r}")


def load_audit(root: Path):
    """Import merge-audit.py by path — the hyphen makes it unimportable by name."""
    path = root / "tools" / "merge-audit.py"
    if not path.is_file():
        print(f"merge-audit-repo: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location("merge_audit", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load_audit(root)

    # The JAN-609 shape, with the hand-applied `owner/repo#ref` workaround
    # removed: a bare branch name, and the repository only in metadata. This is
    # the case that was audited against the wrong remote.
    cross_project = {
        "type": "branch",
        "url": None,
        "externalId": "jan609-guard-lockstep",
        "metadata": {
            "branch": "jan609-guard-lockstep",
            "headCommit": "613fa12",
            "repository": BRANCH_REPO,
        },
    }
    check(
        "metadata.repository beats the issue's project",
        ma.parse_ref(cross_project, PROJECT_REPO),
        (BRANCH_REPO, "jan609-guard-lockstep", "metadata.repository"),
    )

    # And the same work product as the board really holds it today, with the
    # workaround still on: the externalId must keep winning, so landing this
    # fix does not change the answer for the card that found the bug.
    with_workaround = dict(cross_project, externalId=f"{BRANCH_REPO}#jan609-guard-lockstep")
    check(
        "an owner/repo#ref externalId still wins",
        ma.parse_ref(with_workaround, PROJECT_REPO),
        (BRANCH_REPO, "jan609-guard-lockstep", "the work product externalId"),
    )

    # A url that names a repository outright is written against something
    # outside this board, so it outranks metadata — which may be stale, or
    # copied from a sibling.
    check(
        "a ref URL outranks metadata.repository",
        ma.parse_ref(
            dict(cross_project, url=f"https://github.com/{PROJECT_REPO}/tree/other"),
            None,
        ),
        (PROJECT_REPO, "other", "the work product URL"),
    )
    check(
        "a bare repo URL outranks metadata.repository",
        ma.parse_ref(dict(cross_project, url=f"https://github.com/{PROJECT_REPO}"), None),
        (PROJECT_REPO, "jan609-guard-lockstep", "the work product URL"),
    )

    # The ordinary case has to stay ordinary: nothing recorded anywhere, so the
    # project's checkout is the answer — and is reported as the assumption it is.
    check(
        "a bare ref with no metadata still falls back to the project",
        ma.parse_ref({"type": "branch", "externalId": "refs/heads/jan600-x"}, PROJECT_REPO),
        (PROJECT_REPO, "jan600-x", "issue project"),
    )
    check(
        "nothing recorded and no fallback resolves to nothing",
        ma.parse_ref({"type": "branch", "externalId": "jan600-x"}, None),
        (None, "jan600-x", "nothing"),
    )

    # metadata.repository is a field like any other: it can hold junk, a clone
    # URL, or nothing at all, and a guess read out of junk is worse than an
    # honest fallback.
    for value, want in (
        (f"git@github.com:{BRANCH_REPO}.git", BRANCH_REPO),
        (f"https://github.com/{BRANCH_REPO}.git", BRANCH_REPO),
        (f"{BRANCH_REPO}.git", BRANCH_REPO),
        ("  " + BRANCH_REPO + "  ", BRANCH_REPO),
        ("graphicartist", None),          # no owner
        ("/var/tmp/jan609-ga-guard-lockstep", None),  # a local path, not a repo
        ("", None),
        (None, None),
        (42, None),
    ):
        check(
            f"metadata.repository {value!r}",
            ma.metadata_repo({"metadata": {"repository": value}}),
            want,
        )
    check("no metadata at all", ma.metadata_repo({"type": "branch"}), None)
    check("metadata is not a dict", ma.metadata_repo({"metadata": "nope"}), None)

    # A non-GitHub remote is still not checkable here, metadata or no metadata.
    check(
        "a non-GitHub url is still unresolvable",
        ma.parse_ref(dict(cross_project, url="https://git.example.com/x/y"), PROJECT_REPO),
        (None, None, "nothing"),
    )

    # A branch name with a slash in it is a branch name, not a branch name and
    # a path. JAN-231 recorded six of them and the audit truncated every one at
    # the first `/`, asked GitHub about `fix`, `backup`, `integration`,
    # `feature` and `snapshot`, got 404 for each, and reported all six as
    # "not on the remote and no head commit is recorded". All six were on the
    # remote and all six were unmerged, so the truncation did not surface as an
    # error — it emptied the card of anything left to check (JAN-666).
    for branch in (
        "fix/flyout-session-switch",
        "fix/drop-retry-all-errors",
        "integration/jan-61",
        "feature/kde-plasma-support",
        "backup/split-pre-rebase-3cdae63",
        "snapshot/worktree-2026-12-03",
        "a/b/c/deeply-nested",
    ):
        check(
            f"a tree URL keeps the whole branch {branch!r}",
            ma.parse_ref(
                {
                    "type": "branch",
                    "url": f"https://github.com/{BRANCH_REPO}/tree/{branch}",
                },
                PROJECT_REPO,
            ),
            (BRANCH_REPO, branch, "the work product URL"),
        )
    check(
        "a trailing slash is not part of the branch",
        ma.parse_ref(
            {"type": "branch", "url": f"https://github.com/{BRANCH_REPO}/tree/fix/a-b/"},
            None,
        ),
        (BRANCH_REPO, "fix/a-b", "the work product URL"),
    )

    # A pull number and a sha never contain a slash, so for those the extra
    # path segments GitHub appends to a deep link are not part of the ref:
    # `pulls/68/files` is a question about nothing.
    for kind, path, want in (
        ("pull_request", "pull/68/files", "68"),
        ("pull_request", "pull/68/commits/abc1234", "68"),
        ("pull_request", "pull/68", "68"),
        ("commit", "commit/613fa12abc/tools/merge-audit.py", "613fa12abc"),
        ("commit", "commit/613fa12abc", "613fa12abc"),
    ):
        check(
            f"a {kind} URL ref stops at the first segment: {path}",
            ma.parse_ref(
                {"type": kind, "url": f"https://github.com/{BRANCH_REPO}/{path}"}, None
            ),
            (BRANCH_REPO, want, "the work product URL"),
        )

    # issue_repo's sibling scan reads metadata too, so a card whose *other*
    # work products name the repository answers for the bare one as well.
    siblings = [
        cross_project,
        {"type": "artifact", "url": None, "externalId": "78335b7f-5e5a-4042"},
    ]
    check(
        "a sibling's metadata.repository answers for the card",
        ma.issue_repo({"projectId": "8296dba8"}, siblings),
        (BRANCH_REPO, "a sibling work product"),
    )
    # Two different repositories named is not evidence, it is a conflict: fall
    # through to the project rather than picking one at random.
    conflicting = siblings + [
        {"type": "branch", "url": f"https://github.com/{PROJECT_REPO}/tree/z"}
    ]
    check(
        "conflicting siblings do not resolve to one of them",
        ma.issue_repo({}, conflicting),
        (None, "nothing"),
    )

    # --- the ref, same question one field over (JAN-625) -------------------

    # The six cards from the JAN-625 shape, as the board holds them. Each has a
    # null externalId and no url, so before this fix every one read "no
    # checkable GitHub repo/ref" with the answer sitting in metadata.
    JACOA = "janszafranski/just-a-collection-of-apps"
    for name, wp, want in (
        (
            "JAN-596 branch: metadata.branch is the ref",
            {
                "type": "branch",
                "url": None,
                "externalId": None,
                "metadata": {
                    "branch": "jan591-fixture-git",
                    "commit": "a7d846a",
                    "pushed": False,
                    "repository": JACOA,
                },
            },
            (JACOA, "jan591-fixture-git", "metadata.repository"),
        ),
        (
            "JAN-409 branch: metadata.branch with a headCommit beside it",
            {
                "type": "branch",
                "url": None,
                "externalId": None,
                "metadata": {
                    "branch": "jan409-move-readout",
                    "headCommit": "630ba63",
                    "repository": JACOA,
                },
            },
            (JACOA, "jan409-move-readout", "metadata.repository"),
        ),
        (
            "JAN-461 pull_request: metadata.url names repo and ref together",
            {
                "type": "pull_request",
                "url": None,
                "externalId": None,
                "metadata": {
                    "url": f"https://github.com/{PROJECT_REPO}/pull/37",
                    "branch": "jan456-scale-and-type",
                    "number": 37,
                    "repository": PROJECT_REPO,
                },
            },
            (PROJECT_REPO, "37", "the metadata URL"),
        ),
        (
            "JAN-82 commit: metadata.sha is the ref",
            {
                "type": "commit",
                "url": None,
                "externalId": None,
                "metadata": {
                    "sha": "b69808efb877146b3a77b3a7b480c52309c34ca5",
                    "branch": "master",
                    "shortSha": "b69808e",
                    "repository": "janszafranski/desktop-manager",
                },
            },
            (
                "janszafranski/desktop-manager",
                "b69808efb877146b3a77b3a7b480c52309c34ca5",
                "metadata.repository",
            ),
        ),
        (
            "JAN-399 commit: metadata.commitSha is the ref",
            {
                "type": "commit",
                "url": None,
                "externalId": None,
                "metadata": {
                    "commitSha": "a6366718154931ae41179d735e48eb1f8b9e88aa",
                    "branch": "main",
                    "repository": BRANCH_REPO,
                },
            },
            (
                BRANCH_REPO,
                "a6366718154931ae41179d735e48eb1f8b9e88aa",
                "metadata.repository",
            ),
        ),
    ):
        check(name, ma.parse_ref(wp, PROJECT_REPO), want)

    # The one that must *not* be recovered. A commit product carrying only a
    # branch name has no ref: `commits/master` would answer about the tip of
    # master, so a never-pushed commit would come back `landed`. Staying
    # `unresolved` is the correct answer, and the row has to say why the field
    # that is plainly there was refused.
    branch_only_commit = {
        "type": "commit",
        "url": None,
        "externalId": None,
        "metadata": {"branch": "master", "pushed": False, "repository": PROJECT_REPO},
    }
    check(
        "a commit does not take a branch name for a ref",
        ma.parse_ref(branch_only_commit, PROJECT_REPO),
        (PROJECT_REPO, None, "metadata.repository"),
    )
    refused = ma.audit_work_product(
        {"identifier": "JAN-000", "id": "x", "status": "done"},
        branch_only_commit,
        (PROJECT_REPO, "metadata.repository"),
    )
    check("...and is unresolved, not landed", refused["verdict"], "unresolved")
    check(
        "...and says why the branch name was refused",
        "is a branch name, not this commit's sha" in refused["detail"],
        True,
    )
    # A branch, by contrast, is exactly what a branch product's ref should be.
    check(
        "a branch does take metadata.branch",
        ma.parse_ref(
            {"type": "branch", "externalId": None, "metadata": {"branch": "master"}},
            PROJECT_REPO,
        ),
        (PROJECT_REPO, "master", "issue project"),
    )

    # A metadata url is only this product's ref when its path is this
    # product's kind. Two branch products record a `metadata.pullRequestUrl`
    # and one a `/compare/` url; `.../pull/68` taken as a branch ref asks
    # `branches/68`, which is a question about nothing.
    check(
        "a branch ignores a pull url in metadata and falls back to the branch",
        ma.parse_ref(
            {
                "type": "branch",
                "url": None,
                "externalId": None,
                "metadata": {
                    "branch": "jan618-audit-repository",
                    "pullRequestUrl": f"https://github.com/{PROJECT_REPO}/pull/68",
                    "url": f"https://github.com/{PROJECT_REPO}/pull/68",
                    "repository": PROJECT_REPO,
                },
            },
            None,
        ),
        (PROJECT_REPO, "jan618-audit-repository", "metadata.repository"),
    )
    check(
        "a commit ignores a tree url in metadata",
        ma.metadata_ref(
            {
                "type": "commit",
                "metadata": {"url": f"https://github.com/{PROJECT_REPO}/tree/main"},
            }
        ),
        (None, None),
    )

    # Ranked below url and externalId, both of which keep winning.
    recorded_everywhere = {
        "type": "branch",
        "url": f"https://github.com/{PROJECT_REPO}/tree/from-url",
        "externalId": f"{BRANCH_REPO}#from-external",
        "metadata": {"branch": "from-metadata", "repository": BRANCH_REPO},
    }
    check(
        "a ref URL still outranks metadata.branch",
        ma.parse_ref(recorded_everywhere, None),
        (PROJECT_REPO, "from-url", "the work product URL"),
    )
    check(
        "an externalId still outranks metadata.branch",
        ma.parse_ref(dict(recorded_everywhere, url=None), None),
        (BRANCH_REPO, "from-external", "the work product externalId"),
    )
    check(
        "a bare externalId ref still outranks metadata.branch",
        ma.parse_ref(
            dict(recorded_everywhere, url=None, externalId="refs/heads/from-external"),
            None,
        ),
        (BRANCH_REPO, "from-external", "metadata.repository"),
    )

    # `owner/repo@ref` is the same idea as `owner/repo#ref`, spelled with the
    # other separator by 17 products. Honouring only `#` left the two with no
    # resolvable url taking the whole string as the ref: JAN-232's branch
    # product asked `branches/janszafranski/webcreator-deploy@main`.
    check(
        "owner/repo@ref is honoured like owner/repo#ref",
        ma.parse_ref(
            {
                "type": "branch",
                "url": f"https://github.com/{BRANCH_REPO}",  # bare repo, no ref
                "externalId": f"{BRANCH_REPO}@main",
            },
            PROJECT_REPO,
        ),
        (BRANCH_REPO, "main", "the work product externalId"),
    )
    check(
        "...and names the repository for a sibling scan too",
        ma.issue_repo({}, [{"type": "branch", "externalId": f"{BRANCH_REPO}@main"}]),
        (BRANCH_REPO, "a sibling work product"),
    )
    # But `branch@sha` is not `owner/repo@ref`, and two products use it. The
    # owner half has no `/`, which is what tells them apart; read as a
    # repository it would send the audit to a remote that does not exist.
    check(
        "branch@sha is not owner/repo@ref",
        ma.parse_ref(
            {"type": "branch", "url": None, "externalId": "jan205-flat-design@fdd7e95"},
            PROJECT_REPO,
        ),
        (PROJECT_REPO, "jan205-flat-design@fdd7e95", "issue project"),
    )

    # metadata_head reads the head commit under every spelling the board uses,
    # so a deleted branch stays checkable; a branch name in the same field does
    # not become one.
    for field in ("headCommit", "headSha", "commit", "sha"):
        check(
            f"metadata.{field} is a head commit",
            ma.metadata_head({"metadata": {field: "630ba63"}}),
            "630ba63",
        )
    check(
        "a branch name is not a head commit",
        ma.metadata_head({"metadata": {"commit": "jan409-move-readout"}}),
        None,
    )
    check("no metadata, no head commit", ma.metadata_head({"type": "branch"}), None)

    # --- the sweep, which decides whether a card is asked about at all -------
    #
    # Resolution is worthless on a card the sweep never fetched. The issue list
    # route pages at 500 with nothing in the response to say so, the board went
    # past 500, and `fetch_issues` was one unpaginated request — so 97 git work
    # products on 57 cards were never audited, and produced no rows rather than
    # a gap (JAN-664). These cases drive `fetch_issues` against stub pagers in
    # place of `api_get`, so they touch no network either.

    def paged(stub, monkey=ma):
        """Run fetch_issues against a stub `api_get`, returning (ids, queries)."""
        queries: list[str] = []

        def fake_api_get(path: str):
            queries.append(path)
            return stub(path)

        real = monkey.api_get
        monkey.api_get = fake_api_get
        os.environ.setdefault("PAPERCLIP_COMPANY_ID", "test-company")
        try:
            return [i["id"] for i in monkey.fetch_issues()], queries
        finally:
            monkey.api_get = real

    # The two defaults are the live route's own, and they are the bug: asking
    # for no page gets 500 cards starting at 0 and no hint that there are more.
    # So a request with no `limit` is the shipped tool's request, and these
    # stubs answer it the way the board does.
    ROUTE_DEFAULT_LIMIT = 500

    def _query(path: str, name: str, default: int) -> int:
        match = re.search(rf"[?&]{name}=(\d+)", path)
        return int(match.group(1)) if match else default

    def board(total: int, cap: int | None = None):
        """A board of `total` cards whose route truncates any page to `cap`."""

        def stub(path: str):
            size = _query(path, "limit", ROUTE_DEFAULT_LIMIT)
            if cap:
                size = min(size, cap)
            start = _query(path, "offset", 0)
            return [
                {"id": f"i{n}", "identifier": f"JAN-{n}"}
                for n in range(start, min(start + size, total))
            ]

        return stub

    # The bug itself: the shipped tool sent one request and the route answered
    # 500 of 665. A pager asking for pages must come back with all of them.
    ids, queries = paged(board(665))
    check("a 665-card board pages out whole", len(ids), 665)
    check("...with no duplicates", len(set(ids)), 665)
    check("...including the card past 500 that found this", "i510" in ids, True)
    check("...and asks with limit and offset", "limit=200&offset=0" in queries[0], True)
    check(
        "...advancing the offset",
        [_query(q, "offset", 0) for q in queries],
        [0, 200, 400, 600, 665],
    )

    # The short-page terminator. 665 is 3 full pages, a 65-card page, and then
    # the empty page that proves it: the short page is the signal, not the
    # proof, because a server-side cap below the page size is indistinguishable
    # from a short final page — this same bug one layer down.
    check("the sweep stops on an empty page, not on the short one", len(queries), 5)
    exact, exact_queries = paged(board(600))
    check("a board that ends exactly on a page boundary still pages out whole", len(exact), 600)
    check(
        "...and takes the empty page to know it",
        [_query(q, "offset", 0) for q in exact_queries],
        [0, 200, 400, 600],
    )

    # A route that caps every page below what was asked for would, on a
    # short-page terminator, answer 100 cards of 665 and read as a whole board.
    capped, capped_queries = paged(board(665, cap=100))
    check("a route capping pages below the page size still pages out whole", len(capped), 665)
    check("...which takes more pages, not fewer cards", len(capped_queries), 8)

    # And the stub that would truncate the way the live route does: `limit` and
    # `offset` ignored, every request answering the same first 500. Paging
    # cannot fix that, so it must not quietly report 500 cards as a board.
    def ignores_paging(path: str):
        return [{"id": f"i{n}"} for n in range(500)]

    try:
        paged(ignores_paging)
        check("a route that ignores limit raises", "no error", "an AuditError")
    except ma.AuditError as exc:
        check("a route that ignores limit raises", "ignored `limit`" in str(exc), True)

    # `offset` ignored but `limit` honoured: every page is page one, so the
    # sweep would spin on 200 cards and call them the board.
    def ignores_offset(path: str):
        return [{"id": f"i{n}"} for n in range(_query(path, "limit", ROUTE_DEFAULT_LIMIT))]

    try:
        paged(ignores_offset)
        check("a route that ignores offset raises", "no error", "an AuditError")
    except ma.AuditError as exc:
        check("a route that ignores offset raises", "ignored `offset`" in str(exc), True)

    # A route that never empties: stop at the page cap and say so rather than
    # report on whatever was read.
    try:
        paged(
            lambda path: [
                {"id": f"i{_query(path, 'offset', 0) + n}"}
                for n in range(_query(path, "limit", ROUTE_DEFAULT_LIMIT))
            ]
        )
        check("a board that never ends raises", "no error", "an AuditError")
    except ma.AuditError as exc:
        check(
            "a board that never ends raises",
            f"after {getattr(ma, 'MAX_ISSUE_PAGES', 0)} pages" in str(exc),
            True,
        )

    # An empty board is a legitimate answer, in one request.
    empty, empty_queries = paged(board(0))
    check("an empty board is not an error", (empty, len(empty_queries)), ([], 1))

    # The page size has to stay under the route's undocumented 500 default, or
    # a full default-sized page reads as `limit` being honoured.
    check(
        "the page size is below the route's own default",
        0 < getattr(ma, "ISSUE_PAGE_SIZE", 10**6) < ROUTE_DEFAULT_LIMIT,
        True,
    )

    # --- which question the record says to ask (JAN-602) -------------------
    #
    # `_resolve` asks a different question per kind, and it read the kind off
    # `type` while reading the *ref* off `url`. A `branch` product whose url is
    # `.../pull/68` therefore arrived with ref `68` and asked `branches/68` —
    # nothing is named that, so the row came back `unresolved` over work whose
    # verdict was readable all along. The url is the better of the two records,
    # so it outranks `type`, and the disagreement goes in the row because
    # nothing else in the report would show it.

    def resolve_with_stubs(wp, pr=None, branch_heads=None, ancestors=()):
        """audit_work_product with every GitHub transport replaced.

        Returns (row, REST paths asked, branch names asked for). No network and
        no credentials: what is under test is which question goes out.
        """
        asked: list[str] = []
        branches_asked: list[str] = []

        def fake_gh(path: str):
            asked.append(path)
            return pr if "/pulls/" in path else None

        def fake_branch_head(repo: str, ref: str):
            branches_asked.append(ref)
            return (branch_heads or {}).get(ref)

        stubs = {
            "gh": fake_gh,
            "branch_head": fake_branch_head,
            "commit_on_remote": lambda repo, sha: (branch_heads or {}).get(sha),
            "merged_pr_for_branch": lambda repo, ref: None,
            "is_ancestor": lambda repo, sha: sha in ancestors,
            "default_branch": lambda repo: "main",
        }
        saved = {name: getattr(ma, name) for name in stubs}
        for name, stub in stubs.items():
            setattr(ma, name, stub)
        try:
            row = ma.audit_work_product(
                {"identifier": "JAN-602", "id": "x", "status": "done"},
                wp,
                (PROJECT_REPO, "issue project"),
            )
        finally:
            for name, value in saved.items():
                setattr(ma, name, value)
        return row, asked, branches_asked

    MERGED = {
        "number": 68,
        "merged": True,
        "merged_at": "2026-12-11T10:00:00Z",
        "state": "closed",
        "head": {"sha": "284478dabc", "ref": "jan590-merge-audit-unreadable"},
    }

    # The shape itself: typed `branch`, url says pull request. Before this it
    # asked about a branch called `68`.
    mistyped_branch = {
        "type": "branch",
        "url": f"https://github.com/{PROJECT_REPO}/pull/68",
        "externalId": None,
        "metadata": {"branch": "jan590-merge-audit-unreadable"},
    }
    row, asked, branches_asked = resolve_with_stubs(mistyped_branch, pr=MERGED)
    check("a branch whose url is a PR is asked of pulls/", asked, [f"repos/{PROJECT_REPO}/pulls/68"])
    check("...and never of branches/68", branches_asked, [])
    check("...so it resolves instead of going unresolved", row["verdict"], "landed")
    check("...and the row says the record disagrees", row["type"], "branch (url says pull_request)")

    # And the reverse: typed `pull_request`, url says branch. `branches/<ref>`
    # is the right question here and `pulls/jan602-x` is a question about
    # nothing, so the same rule has to run in the other direction.
    mistyped_pr = {
        "type": "pull_request",
        "url": f"https://github.com/{PROJECT_REPO}/tree/jan602-url-kind",
        "externalId": None,
        "metadata": {},
    }
    row, asked, branches_asked = resolve_with_stubs(
        mistyped_pr,
        branch_heads={"jan602-url-kind": "613fa12abc"},
        ancestors=("613fa12abc",),
    )
    check("a PR whose url is a branch is asked of the branch", branches_asked, ["jan602-url-kind"])
    check("...and not of the REST pulls/ route", asked, [])
    check("...so it resolves too", row["verdict"], "landed")
    check("...and the row says so", row["type"], "pull_request (url says branch)")

    # JAN-567's own shape, the one url_kind was written for: typed `commit`,
    # url `.../pull/18`. The pre-existing guard would have called the ref "not a
    # commit sha", which is true and useless — the ref is a PR number because
    # the url is a PR.
    row, asked, _ = resolve_with_stubs(
        {
            "type": "commit",
            "url": f"https://github.com/{PROJECT_REPO}/pull/18",
            "externalId": None,
            "metadata": {},
        },
        pr=dict(MERGED, number=18),
    )
    check("a commit whose url is a PR is asked of pulls/", asked, [f"repos/{PROJECT_REPO}/pulls/18"])
    check("...not refused for having a non-sha ref", row["verdict"], "landed")
    check("...and the row says so", row["type"], "commit (url says pull_request)")

    # A record that agrees with itself is not annotated — the column is for the
    # disagreement, so it has to stay empty when there is none.
    for kind, path in (("pull_request", "pull/68"), ("branch", "tree/jan602-x"), ("commit", "commit/613fa12abc")):
        row, _, _ = resolve_with_stubs(
            {"type": kind, "url": f"https://github.com/{PROJECT_REPO}/{path}", "externalId": None},
            pr=MERGED,
            branch_heads={"jan602-x": "613fa12abc", "613fa12abc": "613fa12abc"},
            ancestors=("613fa12abc",),
        )
        check(f"a {kind} url agreeing with type is not annotated", row["type"], kind)

    # A url that names no ref at all cannot outrank anything, so `type` still
    # decides — this is the ordinary case and most of the board.
    row, asked, branches_asked = resolve_with_stubs(
        {
            "type": "branch",
            "url": f"https://github.com/{PROJECT_REPO}",
            "externalId": "jan602-url-kind",
        },
        branch_heads={"jan602-url-kind": "613fa12abc"},
        ancestors=("613fa12abc",),
    )
    check("a bare repo url leaves the typed kind alone", row["type"], "branch")
    check("...and still asks about the branch", branches_asked, ["jan602-url-kind"])

    # url_kind itself, over the url shapes the board actually holds. `/compare/`
    # and `/releases/` name a kind this audit does not check, and reading one as
    # a ref would be the same mistake with a different path.
    for url, want in (
        (f"https://github.com/{PROJECT_REPO}/pull/68", "pull_request"),
        (f"https://github.com/{PROJECT_REPO}/pull/68/files", "pull_request"),
        (f"https://github.com/{PROJECT_REPO}/tree/fix/flyout-session-switch", "branch"),
        (f"https://github.com/{PROJECT_REPO}/commit/613fa12abc", "commit"),
        (f"https://github.com/{PROJECT_REPO}.git/pull/68", "pull_request"),
        (f"https://github.com/{PROJECT_REPO}", None),           # no ref named
        (f"https://github.com/{PROJECT_REPO}/compare/a...b", None),
        ("https://git.example.com/x/y/pull/68", None),          # not GitHub
        ("", None),
        (None, None),
    ):
        check(f"url_kind({url!r})", ma.url_kind({"type": "branch", "url": url}), want)

    # The disagreement has to reach the page a person reads, not just the dict.
    # An unresolved row is where it matters most: that verdict is the one a
    # mislabelled record produces, and it is reported without being acted on.
    unreadable = dict(mistyped_branch, url=f"https://github.com/{PROJECT_REPO}/pull/999")
    row, _, _ = resolve_with_stubs(unreadable)  # fake_gh answers None: no such PR
    check("a PR the remote does not have stays unresolved", row["verdict"], "unresolved")
    check(
        "...and the printed report shows the disagreement",
        "branch (url says pull_request)" in ma.report([row], "JAN-602"),
        True,
    )

    # The whole point: the row a person reads says the repository was guessed.
    guessed = ma.audit_work_product(
        {"identifier": "JAN-000", "id": "x", "status": "done"},
        {"type": "branch", "externalId": None, "url": None},
        (PROJECT_REPO, "issue project"),
    )
    check("an unresolvable row names what it checked", guessed["repo"], PROJECT_REPO)
    check("...and where that came from", guessed["repoSource"], "issue project")
    check(
        "...and says so in the detail",
        "checkout of the project the card is filed in" in guessed["detail"],
        True,
    )

    if failures:
        print(f"merge-audit-repo: {passed} passed, {len(failures)} FAILED", file=sys.stderr)
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nmerge-audit.py resolves a work product's repository or ref in the "
            "wrong order, or not from metadata at all. A card filed in one "
            "project with a branch in another repository will be audited against "
            "the wrong remote and read as stranded (JAN-618); one whose ref is "
            "recorded only in metadata will read as having no ref at all "
            "(JAN-625). If a `commit` case failed by resolving to a branch name, "
            "that is worse than either: the audit would report the tip of that "
            "branch as the card's own work and call it landed. If a `url_kind` "
            "case failed, the ref is being put to the wrong question — a pull "
            "number asked about as a branch resolves to nothing, so a card "
            "whose verdict was readable reads as unanswerable instead "
            "(JAN-567, JAN-602). If a sweep "
            "case failed, worse still: the audit is reading a prefix of the "
            "board and the cards past it produce no rows, so an under-covered "
            "sweep is indistinguishable in the report from a clean one "
            "(JAN-664).",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-repo: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

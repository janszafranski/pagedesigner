#!/usr/bin/env python3
"""merge-audit-ladder-test.py — all three transports in one run, in order.

    ctest -R merge-audit-ladder

The other two suites each drive one rung with the rung above it stubbed out:
`merge-audit-anon` raises from `_gh_cli` and scripts `urlopen`,
`merge-audit-transport` raises from `gh()` — the whole REST ladder — and scripts
`git`. Neither one measures the state this family of cards is actually about,
which is all three transports present at once with the top two dead:

    $ curl -s https://api.github.com/rate_limit
      "core": { "limit": 60, "remaining": 0, "used": 60 }
    $ python3 tools/merge-audit.py --issue JAN-552
      0 landed, 0 stranded, 1 unreadable
    $ echo $?
    2

Measured on 2026-12-14 with no managed GitHub identity (JAN-589) and the
anonymous hourly quota spent. Both REST rungs were gone, the gate could only
answer "I don't know", and `git ls-remote` had been working the whole time
(JAN-604). So what is pinned here is the ladder itself: `gh` → anonymous
`api.github.com` → the git protocol, and specifically

  * that a run with both REST rungs dead still returns real landed/stranded
    verdicts rather than recording a failed read — the whole point of the third
    transport;
  * that the REST rung is still *tried* first, because it is the only
    credential-less transport that can see a pull request, and a branch merged
    and then deleted has nothing else left to read (JAN-590);
  * that a REST failure of any kind hands over rather than ending the row — a
    5xx from api.github.com says nothing about whether a ref exists, and the
    next rung is on no quota at all;
  * that the spent quota is learned once per run and not once per row, so the
    fallback does not cost a round trip it cannot afford;
  * and that provenance survives the whole descent: a row answered over git says
    `*(git)*`, and a *failed* anonymous read is never reported as an anonymous
    one, because an attempt is not a reading.

The remote models are imported from the two sibling suites rather than
re-written, so there is one model of what GitHub does per transport and this
suite fails loudly if either drifts.

Fully stubbed: no network, no `gh`, no board, no build.

Run as:  python3 tests/merge-audit-ladder-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

REPO = "janszafranski/graphicartist"

failures: list[str] = []
passed = 0


def check(name: str, got, want) -> None:
    global passed
    if got == want:
        passed += 1
        return
    failures.append(f"{name}\n      expected: {want!r}\n           got: {got!r}")


def contains(name: str, haystack: str, needle: str) -> None:
    global passed
    if needle in (haystack or ""):
        passed += 1
        return
    failures.append(
        f"{name}\n      expected to contain: {needle!r}\n                     in: {haystack!r}"
    )


def absent(name: str, haystack: str, needle: str) -> None:
    global passed
    if needle not in (haystack or ""):
        passed += 1
        return
    failures.append(
        f"{name}\n      expected NOT to contain: {needle!r}\n                         in: {haystack!r}"
    )


def load(path: Path, name: str):
    """Import a hyphenated .py by path. Neither file is importable by name."""
    if not path.is_file():
        print(f"merge-audit-ladder: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def done(number: int) -> dict:
    return {
        "identifier": f"JAN-{number}",
        "id": f"uuid-{number}",
        "status": "done",
        "title": f"card {number}",
        "completedAt": "2026-12-13T14:43:52Z",
        "projectId": None,
    }


def ladder(ma, remote, routes: dict[str, object], FakeAnonAPI):
    """All three rungs present: `gh` with no identity, a scripted anonymous
    api.github.com, and a modelled remote behind them both.

    `gh()` itself is left alone — it is the ladder, and it is what is under
    test. Only its bottom rung, `_gh_cli`, is replaced, with the exception a
    credential-less `gh` really raises.
    """
    ma._remotes.clear()
    ma._remote_locks.clear()
    ma._mirrors.clear()
    ma._default_branches.clear()
    ma._ancestor_cache.clear()
    ma._fetched_bases.clear()
    ma.TRANSPORTS_USED.clear()
    ma.take_row_reads()
    ma._gh_usable = True
    ma._anon_usable = True

    gh_calls: list[str] = []

    def no_identity(path: str):
        gh_calls.append(path)
        raise ma.NoRestAPI("gh has no GitHub identity in this run")

    ma._gh_cli = no_identity
    api = FakeAnonAPI(routes)
    api.install(ma)
    ma.git = remote
    return gh_calls, api


def audit(ma, wp: dict, issue_number: int = 609) -> dict:
    return ma.audit_work_product(done(issue_number), wp, (REPO, "metadata.repository"))


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load(root / "tools" / "merge-audit.py", "merge_audit")
    FakeRemote = load(
        root / "tests" / "merge-audit-transport-test.py", "ma_transport_test"
    ).FakeRemote
    FakeAnonAPI = load(root / "tests" / "merge-audit-anon-test.py", "ma_anon_test").FakeAnonAPI

    landed_sha = "613fa12b03ebe44d9d17990f33c4b599691f4cd2"
    unmerged_sha = "baf778170a0a006b375e8d15c77486618ac5c44b"
    main_sha = "1217590" + "0" * 33
    quota_spent = {
        f"repos/{REPO}": 403,
        f"repos/{REPO}/branches/jan609-guard-lockstep": 403,
        f"repos/{REPO}/branches/jan618-audit-repository": 403,
        f"repos/{REPO}/commits/{unmerged_sha}": 403,
        f"repos/{REPO}/compare/main...{landed_sha}": 403,
        f"repos/{REPO}/compare/main...{unmerged_sha}": 403,
    }

    # -- the card's own scenario: no identity, quota spent, git answering ----
    # This is the run measured at 13:42Z. Every REST read 403s and the audit
    # must still come back with a verdict, because `git ls-remote` and
    # `merge-base` were answering throughout.
    remote = FakeRemote(
        heads={"jan609-guard-lockstep": landed_sha, "main": main_sha},
        ancestors={landed_sha},
    )
    gh_calls, api = ladder(ma, remote, quota_spent, FakeAnonAPI)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan609-guard-lockstep",
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
    )
    check("both REST rungs dead and the row is still answered", row["verdict"], "landed")
    check("...with the head git read off the remote", row["head"], landed_sha)
    contains("...and the ancestry git computed", row["detail"], "ancestor of main")
    check("...and the exit status is a pass, not a 2 or a 3", ma.exit_code([row]), 0)

    # The order, which is the design. `gh` first because it answers everything;
    # anonymous REST next because it is the only credential-less transport that
    # can see a pull request; git last because it cannot.
    check("`gh` was asked first", bool(gh_calls), True)
    check("...then the anonymous REST API", bool(api.paths), True)
    check("...and git answered", row["reads"], ["git"])

    # -- provenance: an attempt is not a reading ----------------------------
    # The anonymous transport was tried and failed. Marking the row *(anon)*
    # would credit a read that never happened, which is the same class of fault
    # as reporting a failed read as "nothing there".
    check("a git-answered row is marked *(git)*", ma.evidence(row), " *(git)*")
    absent("...and not *(anon)* for a read that 403'd", ma.evidence(row), "*(anon)*")
    report = ma.report([row], "JAN-609")
    contains("the banner names the git protocol", report, "the **git protocol**")
    absent("...and claims no anonymous REST read", report, "anonymous `api.github.com`")
    contains("...and says nothing was read with a credential", report,
             "Read without an identity throughout")

    # -- the quota is learned once a run, not once a row --------------------
    # 60 requests an hour is a board-wide sweep not once over. A fallback that
    # re-probes per row spends the next hour's budget finding out it has none.
    paid = len(api.paths)
    second = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan609-guard-lockstep",
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
        issue_number=610,
    )
    check("a later row is answered too", second["verdict"], "landed")
    check("...without paying another anonymous request for it", len(api.paths), paid)
    check("...and is still marked as a git read", ma.evidence(second), " *(git)*")

    # -- a stranded verdict survives the descent too -------------------------
    # The useful half of the answer. A gate that can only ever say "landed" when
    # it is working is no better than one that can only say "I don't know":
    # `merge-base --is-ancestor` returning false is a real verdict and must come
    # out as `stranded`, exit 1, with both REST rungs dead.
    remote = FakeRemote(
        heads={"main": main_sha}, on_remote={unmerged_sha}, ancestors=set()
    )
    ladder(ma, remote, quota_spent, FakeAnonAPI)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/commit/{unmerged_sha}",
            "externalId": unmerged_sha,
            "metadata": {},
        },
    )
    check("a pushed, unmerged commit is stranded with no REST at all", row["verdict"], "stranded")
    contains("...and says why", row["detail"], "not an ancestor of main")
    check("...and exits 1, which is the instruction to reopen", ma.exit_code([row]), 1)

    # -- a 5xx hands over rather than ending the row ------------------------
    # api.github.com being down is not an answer about a ref. It used to raise a
    # plain AuditError, which ended the row at `unknown` while the git protocol
    # — a different service, on no quota — was answering (JAN-604).
    remote = FakeRemote(
        heads={"jan609-guard-lockstep": landed_sha, "main": main_sha},
        ancestors={landed_sha},
    )
    _, api = ladder(ma, remote, {path: 503 for path in quota_spent}, FakeAnonAPI)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan609-guard-lockstep",
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
    )
    check("a 503 from the REST API falls through to git", row["verdict"], "landed")
    check("...rather than being recorded as a failed read", row["reads"], ["git"])
    check(
        "...and the transport is not latched off, since a 5xx is not a spent quota",
        len(api.paths) > 1,
        True,
    )

    # -- anonymous REST stays ahead of git, because only it sees a PR -------
    # The JAN-552 shape: merged, then the branch was deleted. There is no ref
    # and no recorded head, so git has nothing to read and would answer
    # `unresolved`. With quota left, the anonymous read settles it — and git is
    # never asked, which is what "in this order" has to mean.
    merge_sha = "f35d87c0ab3800000000000000000000000000aa"
    remote = FakeRemote(heads={"main": main_sha})
    gh_calls, api = ladder(
        ma,
        remote,
        {
            f"repos/{REPO}": {"default_branch": "main"},
            f"repos/{REPO}/branches/jan567-app-name-wrap": 404,
            f"repos/{REPO}/pulls?state=all&head=janszafranski:jan567-app-name-wrap"
            "&per_page=100": [
                {
                    "number": 20,
                    "state": "closed",
                    "merged_at": "2026-12-13T14:45:25Z",
                    "merge_commit_sha": merge_sha,
                    "head": {"sha": landed_sha},
                }
            ],
        },
        FakeAnonAPI,
    )
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan567-app-name-wrap",
            "externalId": None,
            "metadata": {"repository": REPO},
        },
        issue_number=552,
    )
    check("a merged-and-deleted branch is landed on the anonymous rung", row["verdict"], "landed")
    contains("...naming the pull request git cannot see", row["detail"], "PR #20")
    check("...marked as an anonymous read", row["reads"], ["anon"])
    check("...and git was never asked, because REST answered", remote.calls, [])

    # -- all three rungs gone is still a safe answer ------------------------
    # A private repository with no identity to read it with. There is no fourth
    # transport, so this is genuinely unanswerable — and it must say that rather
    # than claim the ref is gone, which reads as stranded work.
    remote = FakeRemote(readable=False)
    ladder(ma, remote, quota_spent, FakeAnonAPI)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan618-audit-repository",
            "externalId": "jan618-audit-repository",
            "metadata": {},
        },
        issue_number=618,
    )
    check("with no transport left the row is undetermined", row["verdict"], "unknown")
    contains("...and says it could not be read anonymously", row["detail"],
             "could not be read anonymously")
    absent("...and does not say the ref is missing", row["detail"], "never pushed")
    absent("...and does not call it stranded", row["detail"], "is not an ancestor")
    check("...and exits 3: not a pass, and not a reopen", ma.exit_code([row]), 3)

    # -- with a credential, nothing below `gh` is touched -------------------
    # The rung order costs nothing when the top rung works. A sweep that probed
    # the fallbacks anyway would spend the anonymous quota it is holding in
    # reserve for the run that needs it.
    fresh = load(root / "tools" / "merge-audit.py", "merge_audit_live")
    remote = FakeRemote(heads={"main": main_sha})
    _, api = ladder(fresh, remote, {}, FakeAnonAPI)

    def live_gh(path: str):
        return {"default_branch": "main"}

    fresh._gh_cli = live_gh
    check("with a credential `gh` answers", fresh.gh(f"repos/{REPO}"), {"default_branch": "main"})
    check("...the anonymous API is not asked", api.paths, [])
    check("...git is not asked", remote.calls, [])
    # `note_read("gh")` lives inside the real `_gh_cli`, which is stubbed out
    # here, so what this can say is that neither fallback marked itself — which
    # is the claim that matters: a credentialed run must carry no *(anon)* or
    # *(git)* provenance and no banner.
    check(
        "...and neither fallback is credited",
        fresh.TRANSPORTS_USED & {"anon", "git"},
        set(),
    )
    check("...so the report carries no no-identity banner", fresh.transport_banner(), "")

    # -- a quota that runs out mid-sweep names both rungs -------------------
    # The likeliest shape of all: the first few dozen cards answer anonymously
    # and the rest fall through to git. A reader of that report has to be told
    # that the rows are not equally capable.
    ma.TRANSPORTS_USED.clear()
    ma.TRANSPORTS_USED.update({"anon", "git"})
    banner = ma.transport_banner()
    contains("a mixed run names the anonymous REST rung", banner, "anonymous `api.github.com`")
    contains("...and the git rung", banner, "the **git protocol**")
    contains("...and warns that git cannot see a pull request", banner,
             "What it cannot see is pull requests")

    if failures:
        print(
            f"merge-audit-ladder: {passed} passed, {len(failures)} FAILED",
            file=sys.stderr,
        )
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nThe three transports are not behaving as one ordered ladder. With "
            "`gh` credential-less and the anonymous 60/hour quota spent, the audit "
            "must still return real landed/stranded verdicts over the git "
            "protocol, must try the REST rung first because it is the only "
            "credential-less transport that can see a pull request, must hand a "
            "failed REST read over rather than ending the row on it, and must "
            "never credit a row to a transport that did not answer it (JAN-604).",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-ladder: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

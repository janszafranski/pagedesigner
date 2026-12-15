#!/usr/bin/env python3
"""merge-audit-anon-test.py — the transport between `gh` and plain git.

    ctest -R merge-audit-anon

JAN-635 gave the audit a git-protocol fallback, which needs no token and sits
on no quota. What it cannot see is a **pull request** — and that is the normal
end state of merged work. A branch merged and then deleted leaves no ref and no
ancestry to read, so over git alone it is `undetermined`, which reads as
stranded work and is the fault this whole family of cards was opened about.

Measured on 2026-12-15 against PR #76's tool, with `gh` credential-less:

    $ merge-audit.py --issue JAN-552
    0 landed, **0 stranded**, 1 undetermined.
    | JAN-552 | branch jan567-app-name-wrap *(git)* |
      branch jan567-app-name-wrap is not on the remote and no head commit is
      recorded |
    exit 3

JAN-552's branch had merged two days earlier as PR #20. The repositories are
public, so anonymous `api.github.com` could have said so throughout — it is the
authenticated read without the credential, pull requests included. So it goes
between the two: `gh` first, anonymous REST next, git protocol last (JAN-590).

The ordering is the whole design, and each step earns its place for a different
reason, so these cases pin the seams rather than the happy path:

  * a read that fails must never be returned as "nothing there" — that is how
    an outage becomes a green audit, and it is this card's original bug;
  * a 404 *is* an answer: GitHub was asked and replied, so it stays a verdict;
  * an exhausted anonymous quota is not a verdict either, and must hand over to
    the git protocol rather than fail the row (JAN-604);
  * and the provenance has to survive, because a reader checking one row needs
    to know which transport answered it.

Fully stubbed: no network, no `gh`, no board, no build.

Run as:  python3 tests/merge-audit-anon-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import json
import sys
import urllib.error
from pathlib import Path
from types import SimpleNamespace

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


def load_audit(root: Path):
    """Import merge-audit.py by path — the hyphen makes it unimportable by name."""
    path = root / "tools" / "merge-audit.py"
    if not path.is_file():
        print(f"merge-audit-anon: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location("merge_audit", path)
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


class FakeAnonAPI:
    """A model of what an unauthenticated GET of api.github.com returns.

    `urlopen` is the one seam the anonymous transport goes through, so scripting
    it covers the whole transport and keeps the cases about the audit's
    conclusions rather than about header construction.

    `routes` maps an API path to either a JSON-able body or an int status to
    raise. A path with no route is a 404 — which is an *answer*, not a failure.
    """

    def __init__(self, routes: dict[str, object]) -> None:
        self.routes = routes
        self.paths: list[str] = []

    def install(self, ma) -> None:
        # error.HTTPError stays the real class: the module catches it by
        # identity, and a stand-in would simply not be caught.
        ma.urllib = SimpleNamespace(
            request=SimpleNamespace(urlopen=self, Request=_Request),
            error=urllib.error,
        )

    def __call__(self, req, timeout: int = 60):
        path = req.path
        self.paths.append(path)
        body = self.routes.get(path, 404)
        if isinstance(body, int):
            raise urllib.error.HTTPError(path, body, "scripted", {}, None)
        return _Body(json.dumps(body).encode())


class _Request:
    def __init__(self, url: str, headers: dict | None = None) -> None:
        self.path = url.removeprefix("https://api.github.com/")
        self.headers = headers or {}


class _Body:
    def __init__(self, raw: bytes) -> None:
        self.raw = raw

    def read(self) -> bytes:
        return self.raw

    def __enter__(self):
        return self

    def __exit__(self, *exc) -> bool:
        return False


def anon_only(ma, routes: dict[str, object]) -> FakeAnonAPI:
    """Point the audit at a scripted anonymous API, with `gh` credential-less."""
    ma._default_branches.clear()
    ma._ancestor_cache.clear()
    ma.TRANSPORTS_USED.clear()
    ma.take_row_reads()
    ma._anon_usable = True

    def no_identity(path: str):
        raise ma.NoRestAPI("gh has no GitHub identity in this run")

    ma._gh_cli = no_identity
    api = FakeAnonAPI(routes)
    api.install(ma)
    return api


def audit(ma, wp: dict, issue_number: int = 552) -> dict:
    return ma.audit_work_product(done(issue_number), wp, (REPO, "metadata.repository"))


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load_audit(root)

    head_sha = "df3a9b173faa7be61c904b69061e941b6f536847"
    merge_sha = "f35d87c0ab3800000000000000000000000000aa"

    # -- the JAN-552 shape: merged, then the branch was deleted -------------
    # No ref on the remote and no recorded head, so there is nothing for the
    # git protocol to read. The PR is the only thing that says it landed, and
    # an anonymous read can see it.
    api = anon_only(
        ma,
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
                    "head": {"sha": head_sha},
                }
            ],
        },
    )
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan567-app-name-wrap",
            "externalId": None,
            "metadata": {"repository": REPO},
        },
    )
    check("a merged-and-deleted branch is landed, not undetermined", row["verdict"], "landed")
    contains("...and the row names the pull request", row["detail"], "PR #20")
    contains("...and the merge commit, so the verdict is checkable", row["detail"], merge_sha[:12])
    check("...and records the branch head the work product claimed", row["head"], head_sha)
    check("...read anonymously", row["reads"], ["anon"])

    # The two shas are different commits and the row must not conflate them:
    # the head is what was pushed, the merge commit is what is on main. Citing
    # the merge commit as the head cost one wrong sha on this very card.
    absent("the head is not reported as the merge commit", row["head"], merge_sha)

    # -- provenance ---------------------------------------------------------
    check("an anonymous row is marked in the table", ma.evidence(row), " *(anon)*")
    contains(
        "the banner says the run had no credential",
        ma.transport_banner(),
        "Read without an identity throughout",
    )
    contains(
        "...and names the anonymous REST transport",
        ma.transport_banner(),
        "anonymous `api.github.com`",
    )
    absent(
        "...and does not claim a git-protocol read it never made",
        ma.transport_banner(),
        "the **git protocol**",
    )
    contains("the report carries it", ma.report([row], "JAN-552"), "*(anon)*")

    # -- a 404 is an answer, a failed read is not ---------------------------
    # The distinction this card exists for. Both come back from the same call;
    # only one of them is a verdict.
    anon_only(ma, {f"repos/{REPO}/branches/gone": 404})
    check("a 404 is returned as 'GitHub says it is not there'", ma.gh(f"repos/{REPO}/branches/gone"), None)
    check("...and still counts as a read", ma.take_row_reads(), ["anon"])

    anon_only(ma, {})
    raised: Exception | None = None
    try:
        ma._anon_api(f"repos/{REPO}/branches/x")
    except Exception as exc:  # noqa: BLE001 - the raise is the measurement
        raised = exc
    check("a 404 does not raise", raised, None)

    # -- an exhausted quota hands over, and is never a verdict --------------
    fresh = load_audit(root)
    api = anon_only(fresh, {f"repos/{REPO}/branches/x": 403})
    raised = None
    try:
        fresh._anon_api(f"repos/{REPO}/branches/x")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check(
        "a rate-limited read raises rather than answering",
        isinstance(raised, fresh.NoRestAPI),
        True,
    )
    contains("...and says the quota is why", str(raised), "60 requests an hour")
    check(
        "...and latches, so the sweep pays one round trip to learn it",
        fresh._anon_usable,
        False,
    )
    before = len(api.paths)
    raised = None
    try:
        fresh._anon_api(f"repos/{REPO}/branches/y")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check("...without another request per row", len(api.paths), before)
    check("...still raising for every later read", isinstance(raised, fresh.NoRestAPI), True)

    # 429 is the same answer in different wording, and an unexpected status is
    # a failed read too — never a missing ref.
    fresh = load_audit(root)
    anon_only(fresh, {f"repos/{REPO}/branches/x": 429})
    raised = None
    try:
        fresh._anon_api(f"repos/{REPO}/branches/x")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check("a 429 is a failed read", isinstance(raised, fresh.NoRestAPI), True)

    # A 5xx is api.github.com being down, which says nothing about the ref — so
    # it is a failed read that hands over to the git protocol, exactly as the
    # quota does. It used to raise a plain AuditError, which ended the row:
    # `unknown` recorded for a question the next rung could have settled
    # (JAN-604). It must not latch, though — a 5xx is not sticky the way a spent
    # quota is.
    fresh = load_audit(root)
    anon_only(fresh, {f"repos/{REPO}/branches/x": 500})
    raised = None
    try:
        fresh._anon_api(f"repos/{REPO}/branches/x")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check("a 500 is a failed read", isinstance(raised, fresh.AuditError), True)
    check("...and hands over to the git protocol", isinstance(raised, fresh.NoRestAPI), True)
    check("...naming the status, so the row can say what failed", "HTTP 500" in str(raised), True)
    check("...and does not latch the transport off", fresh._anon_usable, True)

    # -- the ladder: gh first, anon next, git last --------------------------
    fresh = load_audit(root)
    asked: list[str] = []

    def live_gh(path: str):
        asked.append(path)
        return {"default_branch": "main"}

    fresh._gh_cli = live_gh
    FakeAnonAPI({}).install(fresh)
    fresh.TRANSPORTS_USED.clear()
    fresh.take_row_reads()
    check("with a credential, `gh` answers", fresh.gh(f"repos/{REPO}"), {"default_branch": "main"})
    check("...and the anonymous transport is not used at all", fresh.TRANSPORTS_USED, set())

    # And when the anonymous transport is spent too, the git protocol gets its
    # turn — `gh()` raising NoRestAPI is what every call site falls back on.
    fresh = load_audit(root)
    anon_only(fresh, {f"repos/{REPO}/branches/x": 403})
    raised = None
    try:
        fresh.gh(f"repos/{REPO}/branches/x")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check(
        "both credential-less reads spent still signals the git fallback",
        isinstance(raised, fresh.NoRestAPI),
        True,
    )

    # -- no `gh` on PATH at all is a supported configuration ----------------
    # It was an uncaught FileNotFoundError that killed the whole sweep on the
    # first read. With a transport behind it, it is a hand-over.
    fresh = load_audit(root)

    def missing_binary(*args, **kwargs):
        raise FileNotFoundError(2, "No such file or directory: 'gh'")

    fresh.subprocess = SimpleNamespace(
        run=missing_binary,
        SubprocessError=Exception,
        TimeoutExpired=Exception,
    )
    fresh._gh_usable = True
    raised = None
    try:
        fresh._gh_cli(f"repos/{REPO}")
    except Exception as exc:  # noqa: BLE001
        raised = exc
    check("a missing `gh` binary hands over", isinstance(raised, fresh.NoRestAPI), True)
    check("...and latches rather than re-exec'ing per row", fresh._gh_usable, False)

    # -- the old name still resolves ----------------------------------------
    # Eight call sites catch `NoGitHubIdentity`. Renaming the class without the
    # alias would make every one of them stop catching, which is silent.
    check("NoGitHubIdentity still names the exception", ma.NoGitHubIdentity, ma.NoRestAPI)

    if failures:
        print(f"merge-audit-anon: {passed} passed, {len(failures)} FAILED", file=sys.stderr)
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(__doc__.strip().splitlines()[0], file=sys.stderr)
        return 1
    print(f"merge-audit-anon: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))

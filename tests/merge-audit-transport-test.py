#!/usr/bin/env python3
"""merge-audit-transport-test.py — can the audit answer without credentials?

    ctest -R merge-audit-transport

`tools/merge-audit.py` reached GitHub only through `gh api`. In a run with no
managed GitHub identity every `gh` call fails, so every row came back
`undetermined` — and undetermined reads as stranded work. On 2026-12-14 it read
that way to an agent, which told Jan that JAN-609 was `done` with a branch that
had never been pushed and asked him to reopen it. He said yes. JAN-609's branch
had been pushed and merged two weeks earlier. The measurement the question was
built on was one the tool could not make (JAN-635).

Plain git can make it. `ls-remote` and a blobless fetch over
`https://github.com/<owner>/<repo>.git` need no token and are not on the REST
API's 60-request anonymous hourly quota (JAN-604), so they keep answering when
`gh` cannot.

These cases drive that fallback with both transports stubbed: `gh` raises
`NoGitHubIdentity` exactly as it does with no credentials, and `git` answers out
of a model of a remote instead of talking to one. No network, no credentials,
no board — so this runs anywhere, which matters for a gate that has to work
during the outage it was written for.

What is pinned here is not only that verdicts come back, but *which* verdicts.
The audit must distinguish:

  * landed, stranded and missing, which the git protocol settles exactly;
  * a branch on the remote whose head is not an ancestor, which it does **not**
    settle — a squash or rebase merge leaves that shape, and only the API can
    tell the two apart, so this stays undetermined rather than becoming a second
    wrong `stranded`;
  * a repository that could not be read anonymously, which says so and never
    says the ref is gone.

And the exit status, which is the half a caller actually acts on. The same
no-identity run that reported `unknown` for every row *exited 0*, because
`unknown` was in neither the stranded set nor the landed one — so a gate reading
0 as "safe to close" closed every card it checked without checking any of them.
Anything unanswered now exits 3: non-zero, and distinct from 1, because
"nobody knows yet" and "reopen this card" are different instructions. Pinned
here verdict by verdict, including an invariant read out of the source so a
verdict added later cannot fall through into 0 the same way.

Run as:  python3 tests/merge-audit-transport-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import re
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

REPO = "janszafranski/graphicartist"
URL = f"https://github.com/{REPO}.git"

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
    failures.append(f"{name}\n      expected to contain: {needle!r}\n                     in: {haystack!r}")


def absent(name: str, haystack: str, needle: str) -> None:
    global passed
    if needle not in (haystack or ""):
        passed += 1
        return
    failures.append(f"{name}\n      expected NOT to contain: {needle!r}\n                         in: {haystack!r}")


def load_audit(root: Path):
    """Import merge-audit.py by path — the hyphen makes it unimportable by name."""
    path = root / "tools" / "merge-audit.py"
    if not path.is_file():
        print(f"merge-audit-transport: {path} is missing", file=sys.stderr)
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
        "completedAt": "2026-12-01T00:00:00Z",
        "projectId": None,
    }


class FakeRemote:
    """A model of what an anonymous `git` would find on github.com.

    `git()` is the one seam every git read goes through, so answering it from a
    model covers `ls-remote`, the blobless fetch, the presence check and
    `merge-base` at once — and keeps the cases about the audit's conclusions
    rather than about argv.
    """

    def __init__(
        self,
        default: str = "main",
        heads: dict[str, str] | None = None,
        on_remote: set[str] | None = None,
        ancestors: set[str] | None = None,
        pulls: dict[str, str] | None = None,
        readable: bool = True,
    ) -> None:
        self.default = default
        self.heads = heads or {}
        # Every commit the remote holds, branch tips included.
        self.on_remote = set(on_remote or set()) | set(self.heads.values())
        self.ancestors = set(ancestors or set())
        self.pulls = pulls or {}
        self.readable = readable
        self.calls: list[list[str]] = []
        self.local: set[str] = set()

    # -- the seam ----------------------------------------------------------
    def __call__(self, args: list[str], timeout: int = 180):
        self.calls.append(list(args))
        verb = args[2] if args[:1] == ["-C"] else args[0]

        if verb in ("init", "remote"):
            return self._ok()

        if verb == "ls-remote":
            if not self.readable:
                return self._fail(
                    "fatal: could not read Username for 'https://github.com': "
                    "terminal prompts disabled"
                )
            if "--symref" in args:
                lines = [f"ref: refs/heads/{self.default}\tHEAD"]
                lines += [f"{sha}\trefs/heads/{name}" for name, sha in self.heads.items()]
                return self._ok("\n".join(lines) + "\n")
            wanted = args[-1]
            number = wanted.removeprefix("refs/pull/").removesuffix("/head")
            sha = self.pulls.get(number)
            return self._ok(f"{sha}\t{wanted}\n" if sha else "")

        if verb == "fetch":
            if not self.readable:
                return self._fail("fatal: could not read Username for 'https://github.com'")
            target = args[-1]
            if target.startswith("+refs/heads/"):
                self.local |= self.ancestors
                return self._ok()
            if target in self.on_remote:
                self.local.add(target)
                return self._ok()
            return self._fail(f"fatal: remote error: upload-pack: not our ref {target}")

        if verb == "rev-parse":
            full = self._resolve(args[-1].removesuffix("^{commit}"))
            return self._ok(full + "\n") if full else self._fail("", code=128)

        if verb == "cat-file":
            full = self._resolve(args[-1].removesuffix("^{commit}"))
            return self._ok() if full else self._fail("", code=1)

        if verb == "merge-base":
            full = self._resolve(args[-2])
            if not full:
                return self._fail(f"fatal: Not a valid commit name {args[-2]}", code=128)
            return self._ok() if full in self.ancestors else self._fail("", code=1)

        raise AssertionError(f"the audit ran an unexpected git command: {args!r}")

    def _resolve(self, sha: str) -> str | None:
        """What a local object lookup would find — abbreviations included.

        Real git resolves a prefix against the objects it holds, and the audit
        leans on that for the abbreviated shas the board records.
        """
        if sha in self.local:
            return sha
        matches = [full for full in self.local if full.startswith(sha)]
        return matches[0] if len(matches) == 1 else None

    def _ok(self, stdout: str = ""):
        return subprocess.CompletedProcess(["git"], 0, stdout, "")

    def _fail(self, stderr: str, code: int = 128):
        return subprocess.CompletedProcess(["git"], code, "", stderr)


def harness(ma, remote: FakeRemote):
    """Point the audit at `remote`, with `gh` as credential-less as it really is."""
    ma._remotes.clear()
    ma._remote_locks.clear()
    ma._mirrors.clear()
    ma._default_branches.clear()
    ma._ancestor_cache.clear()
    ma._fetched_bases.clear()
    ma.TRANSPORTS_USED.clear()
    ma.take_row_reads()
    ma._gh_usable = True

    gh_calls: list[str] = []

    def no_identity(path: str):
        gh_calls.append(path)
        raise ma.NoGitHubIdentity("gh has no GitHub identity in this run")

    ma.gh = no_identity
    ma.git = remote
    return gh_calls


def audit(ma, wp: dict, issue_number: int = 609) -> dict:
    return ma.audit_work_product(done(issue_number), wp, (REPO, "metadata.repository"))


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load_audit(root)

    landed_sha = "613fa12b03ebe44d9d17990f33c4b599691f4cd2"
    unmerged_sha = "baf778170a0a006b375e8d15c77486618ac5c44b"
    never_pushed = "df8180dcafe0000000000000000000000000000a"

    # -- the JAN-609 shape: a branch that really did land ------------------
    # The ref exists, its tip is the recorded head, and the head is an ancestor
    # of the default branch. That is `landed` proved without a token, and it is
    # the row the tool got wrong.
    remote = FakeRemote(
        heads={"jan609-guard-lockstep": landed_sha, "main": "1217590" + "0" * 33},
        ancestors={landed_sha},
    )
    gh_calls = harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": None,
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
    )
    check("a landed branch is landed with no credentials", row["verdict"], "landed")
    check("...and names the head it checked", row["head"], landed_sha)
    contains("...and says it is an ancestor", row["detail"], "ancestor of main")
    check("...and records that git answered", row["reads"], ["git"])
    check("...having asked gh first", bool(gh_calls), True)

    # -- a commit that is on the remote but not on the default branch ------
    remote = FakeRemote(
        heads={"main": "1217590" + "0" * 33},
        on_remote={unmerged_sha},
        ancestors=set(),
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/commit/{unmerged_sha}",
            "externalId": unmerged_sha,
            "metadata": {},
        },
    )
    check("a pushed, unmerged commit is stranded", row["verdict"], "stranded")
    contains("...and says why", row["detail"], "not an ancestor of main")

    # -- a commit the remote has never seen --------------------------------
    # `ls-remote` tells "never pushed" apart from "pushed but not merged",
    # which `undetermined` used to collapse together.
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33})
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/commit/{never_pushed}",
            "externalId": never_pushed,
            "metadata": {},
        },
    )
    check("a commit the remote never saw is missing", row["verdict"], "missing")
    contains("...and says never pushed", row["detail"], "never pushed")

    # -- a branch that is gone, with a recorded head that did land ---------
    remote = FakeRemote(
        heads={"main": "1217590" + "0" * 33},
        on_remote={landed_sha},
        ancestors={landed_sha},
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": None,
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
    )
    check("a deleted branch whose head landed is landed", row["verdict"], "landed")
    contains("...and says the branch is gone", row["detail"], "branch gone")

    # -- a branch that is gone, with a recorded head nobody ever pushed ----
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33})
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": None,
            "externalId": "jan630-text-rows",
            "metadata": {"repository": REPO, "headCommit": never_pushed},
        },
    )
    check(
        "a branch absent from the remote with an unpushed head is unresolved",
        row["verdict"],
        "unresolved",
    )
    absent("...and does not claim it is stranded", row["detail"], "stranded")

    # -- THE honesty case: on the remote, not an ancestor, no API ----------
    # Over the API a merged PR would have been looked for here, and finding
    # none makes it `stranded`. The git protocol cannot see pull requests, and
    # a squash or rebase merge leaves exactly this shape — so asserting
    # `stranded` would be inventing the half of the answer this transport
    # cannot read. That is the overreach JAN-635 was opened about.
    remote = FakeRemote(
        heads={"jan618-audit-repository": unmerged_sha, "main": "1217590" + "0" * 33},
        ancestors=set(),
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan618-audit-repository",
            "externalId": "jan618-audit-repository",
            "metadata": {},
        },
    )
    check(
        "a live branch that is not an ancestor is NOT called stranded without the API",
        row["verdict"],
        "unknown",
    )
    contains(
        "...and says a squash or rebase merge cannot be ruled out",
        row["detail"],
        "squash or rebase merge cannot be ruled out",
    )
    contains("...and still reports the head it read", row["detail"], unmerged_sha[:9])

    # -- the same shape, rescued by a verified landedAs --------------------
    remote = FakeRemote(
        heads={"jan618-audit-repository": unmerged_sha, "main": "1217590" + "0" * 33},
        on_remote={landed_sha},
        ancestors={landed_sha},
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan618-audit-repository",
            "externalId": "jan618-audit-repository",
            "metadata": {"landedAs": landed_sha},
        },
    )
    check("a verified landedAs still lands it", row["verdict"], "landed")
    contains("...and says it was verified", row["detail"], "verified")

    # -- a pull request, read over refs/pull/<N>/head ----------------------
    # GitHub publishes PR head refs anonymously, so the real question can still
    # be asked of a `pull_request` work product.
    remote = FakeRemote(
        heads={"main": "1217590" + "0" * 33},
        on_remote={landed_sha},
        ancestors={landed_sha},
        pulls={"64": landed_sha},
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "pull_request",
            "url": f"https://github.com/{REPO}/pull/64",
            "externalId": "64",
            "metadata": {},
        },
    )
    check("a merged PR's head is readable without the API", row["verdict"], "landed")
    check("...and the row carries it", row["head"], landed_sha)

    # -- a pull request whose head is not an ancestor ----------------------
    remote = FakeRemote(
        heads={"main": "1217590" + "0" * 33},
        on_remote={unmerged_sha},
        pulls={"68": unmerged_sha},
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "pull_request",
            "url": f"https://github.com/{REPO}/pull/68",
            "externalId": "68",
            "metadata": {},
        },
    )
    check("an unmerged PR head is undetermined, not stranded", row["verdict"], "unknown")
    contains(
        "...because merged state is invisible to git",
        row["detail"],
        "invisible to the git protocol",
    )

    # -- a pull request the remote does not have ---------------------------
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33}, pulls={})
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "pull_request",
            "url": f"https://github.com/{REPO}/pull/99999",
            "externalId": "99999",
            "metadata": {},
        },
    )
    check("a PR the remote has no ref for is unresolved", row["verdict"], "unresolved")

    # -- a repository that cannot be read anonymously ----------------------
    # GitHub answers an anonymous probe of a private repository and of a
    # nonexistent one the same way, so the row must say only what is known —
    # and must not imply the ref is gone.
    remote = FakeRemote(readable=False)
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": f"https://github.com/{REPO}/tree/jan609-guard-lockstep",
            "externalId": "jan609-guard-lockstep",
            "metadata": {},
        },
    )
    check("a repository that will not answer stays undetermined", row["verdict"], "unknown")
    contains(
        "...and says it could not be read anonymously",
        row["detail"],
        "could not be read anonymously",
    )
    contains(
        "...and that there is no identity to try instead",
        row["detail"],
        "no GitHub identity",
    )
    absent("...and does not say the ref is missing", row["detail"], "never pushed")
    absent("...and does not call it stranded", row["detail"], "is not an ancestor")

    # -- an abbreviated sha that is on the default branch -------------------
    # Six of the board's `commit` work products record a 7-character sha.
    # GitHub serves a commit by its full 40 characters only, so these cannot be
    # asked for over the wire — but git will resolve an abbreviation against
    # history already fetched, which answers the landed case outright.
    abbrev = landed_sha[:7]
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33}, ancestors={landed_sha})
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/commit/{abbrev}",
            "externalId": abbrev,
            "metadata": {},
        },
    )
    check("an abbreviated sha on the default branch is landed", row["verdict"], "landed")

    # -- an abbreviated sha that is not on the default branch ---------------
    # Not resolvable, and not askable either. Whether the remote has it on some
    # other branch is genuinely unknown, so it must not be called missing.
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33}, ancestors=set())
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/commit/{abbrev}",
            "externalId": abbrev,
            "metadata": {},
        },
    )
    check(
        "an unresolvable abbreviated sha is undetermined, not missing",
        row["verdict"],
        "unknown",
    )
    contains("...and says why", row["detail"], "full 40-character sha")
    absent("...and does not claim it was never pushed", row["detail"], "never pushed")

    # -- a `commit` product whose ref is not a sha --------------------------
    # A pull-request URL recorded under the wrong type (JAN-567). Asking the
    # remote would answer "never pushed" — a statement about the record dressed
    # up as one about the work.
    remote = FakeRemote(heads={"main": "1217590" + "0" * 33})
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "commit",
            "url": f"https://github.com/{REPO}/pull/18",
            "externalId": "18",
            "metadata": {},
        },
    )
    check("a commit product holding a PR number is unresolved", row["verdict"], "unresolved")
    absent("...and is not reported as never pushed", row["detail"], "never pushed")

    # -- a local path in the repository slot --------------------------------
    # JAN-592 records `/home/jan/src/graphicartist#<branch>` as its externalId,
    # and `parse_ref` accepts it because it contains a slash. It must not be
    # pasted into a github.com URL and asked about as though it were a
    # repository.
    def rejected(value: str) -> bool:
        try:
            ma.clone_url(value)
            return False
        except ma.AuditError:
            return True

    for bad in ("/home/jan/src/graphicartist", "not a repo", "owner/repo/extra", ""):
        check(f"{bad!r} is rejected as a repository", rejected(bad), True)
    check("a real owner/repo is accepted", ma.clone_url(REPO), URL)

    # -- the report says which transport answered --------------------------
    remote = FakeRemote(
        heads={"jan609-guard-lockstep": landed_sha, "main": "1217590" + "0" * 33},
        ancestors={landed_sha},
    )
    harness(ma, remote)
    row = audit(
        ma,
        {
            "type": "branch",
            "url": None,
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
    )
    contains(
        "the banner says the git protocol answered",
        ma.transport_banner(),
        "the **git protocol**",
    )
    contains(
        "...and that nothing was read with a credential",
        ma.transport_banner(),
        "Read without an identity throughout",
    )
    contains(
        "...and warns that private repositories cannot be read",
        ma.transport_banner(),
        "Private repositories cannot be read this way",
    )
    check("a git-read row is marked in the table", ma.evidence(row), " *(git)*")

    # A second card on the same head is answered from the ancestry cache. The
    # verdict is still a git-protocol verdict and must still say so, or the one
    # row a reader checks is the one that lost its evidence source.
    second = audit(
        ma,
        {
            "type": "branch",
            "url": None,
            "externalId": "jan609-guard-lockstep",
            "metadata": {"repository": REPO, "headCommit": landed_sha},
        },
        issue_number=610,
    )
    check("the cached repeat is still landed", second["verdict"], "landed")
    check("...and is still marked as read over git", ma.evidence(second), " *(git)*")
    contains(
        "the report carries the banner",
        ma.report([row], "JAN-609"),
        "Read without an identity throughout",
    )
    absent(
        "...and does not claim an anonymous REST read it never made",
        ma.report([row], "JAN-609"),
        "*(anon)*",
    )

    # -- the exit status, where not knowing is never a pass ----------------
    # The inverse of this card's own bug, measured on main while closing
    # JAN-618: a credential-less run reported `unknown` for every row and still
    # exited 0, because `unknown` was in neither the stranded set nor the landed
    # one. A gate that reads 0 as "safe to close" then closed every card it
    # checked without having checked any of them. An audit that passes
    # vacuously is not an audit.
    def rows(*verdicts: str) -> list[dict]:
        """Verdict rows with just enough shape for the report to render."""
        return [
            {
                "issue": f"JAN-{600 + n}",
                "issueId": f"uuid-{n}",
                "verdict": verdict,
                "repo": REPO,
                "repoSource": "metadata.repository",
                "type": "branch",
                "ref": "some-branch",
                "head": None,
                "completedAt": None,
                "claimedStatus": None,
                "detail": "",
                "reads": ["git"],
            }
            for n, verdict in enumerate(verdicts)
        ]

    check("every row landed exits 0", ma.exit_code(rows("landed", "landed")), 0)
    check("one stranded row exits 1", ma.exit_code(rows("landed", "stranded")), 1)
    check("a missing ref exits 1", ma.exit_code(rows("missing")), 1)
    check(
        "a run that answered nothing does NOT exit 0",
        ma.exit_code(rows("unknown", "unknown")) != 0,
        True,
    )
    check("...it exits 3", ma.exit_code(rows("unknown", "unknown")), 3)
    check("an unresolved record exits 3", ma.exit_code(rows("landed", "unresolved")), 3)
    # Stranded outranks undetermined. The card wants reopening either way, and
    # 1 is the louder of the two.
    check(
        "stranded outranks undetermined",
        ma.exit_code(rows("unknown", "stranded")),
        1,
    )
    check("2 still means the audit could not run at all", ma.EXIT_CANNOT_RUN, 2)

    # Empty scope is a pass: a documentation-only card has no git work product
    # to contradict. But the report must not describe that as a check.
    check("no git work product in scope exits 0", ma.exit_code([]), 0)
    contains(
        "...and the report says there was nothing to check",
        ma.report([], "JAN-1"),
        "nothing to check",
    )
    absent(
        "...rather than claiming every card is an ancestor",
        ma.report([], "JAN-1"),
        "Every card checked is an ancestor",
    )

    # The status is in the report too: a 3 that reads like a 1 sends someone to
    # reopen a card nobody has looked at, which is this card's original bug.
    contains(
        "the report states the status it is about to exit with",
        ma.report(rows("unknown"), "JAN-600"),
        "Exit 3",
    )
    contains(
        "...and says a 3 is not a pass",
        ma.report(rows("unknown"), "JAN-600"),
        "this is not a pass",
    )
    contains("a clean report says Exit 0", ma.report(rows("landed"), "JAN-600"), "Exit 0")
    contains(
        "a stranded report says Exit 1", ma.report(rows("stranded"), "JAN-600"), "Exit 1"
    )

    # Every verdict the audit can assign is classified as landed, bad or odd.
    # The original bug was a verdict that fell through all of them into 0, so
    # read the verdicts out of the source: a new one must not repeat it
    # silently (JAN-590's `unreadable` is the next one due).
    source = (root / "tools" / "merge-audit.py").read_text()
    assigned = set(re.findall(r'row\["verdict"\] = "(\w+)"', source)) | {"unknown"}
    assigned |= {ma.RETIRED}  # assigned via the constant, not a literal
    check(
        "the source assigns the verdicts this test knows about",
        sorted(assigned),
        ["landed", "missing", "retired", "stranded", "unknown", "unresolved"],
    )
    unclassified = assigned - set(ma.BAD) - set(ma.ODD) - {"landed", ma.RETIRED}
    check("no verdict is left unclassified", sorted(unclassified), [])
    for verdict in sorted(assigned - {"landed"}):
        check(
            f"a row that is only {verdict!r} does not exit 0",
            ma.exit_code(rows(verdict)) != 0,
            True,
        )

    # -- a record the card retired stops outvoting its replacement ---------
    # Measured on the live board 2026-12-15: JAN-630 was merged — `df8180d` an
    # ancestor of `origin/main`, PR #72 merged — and the audit still called it
    # undetermined. The card carries three git work products, and the third is
    # a phantom branch the card itself marked `doNotLand` with `supersededBy`
    # naming the branch that landed. It has no `url` and no `externalId`, so it
    # reads `unresolved` — and because a card takes the worst of its rows, one
    # dead record outvoted a pull request that verifiably landed.
    #
    # The fix must not become "trust `status`": a work product claiming
    # `status: "merged"` while its head is nowhere on main is the fault this
    # tool exists to catch, and setting the phantom's own status to `archived`
    # correctly did not move the verdict. What retires a row is the *measured*
    # verdict of the replacement it names, never a claim about itself.
    def retire_case(
        *,
        superseder_verdict: str = "landed",
        do_not_land: bool = True,
        superseded_by: str | None = "wp-live",
        same_card: bool = True,
    ) -> list[dict]:
        dead = {
            "issue": "JAN-630",
            "issueId": "uuid-630",
            "workProductId": "wp-dead",
            "type": "branch",
            "ref": None,
            "verdict": "unresolved",
            "detail": "no checkable GitHub repo/ref",
            "repo": REPO,
            "repoSource": "a sibling work product",
            "head": None,
            "completedAt": None,
            "claimedStatus": "archived",
            "reads": [],
        }
        live = dict(
            dead,
            workProductId="wp-live",
            ref="jan630-text-rows",
            verdict=superseder_verdict,
            detail="ancestor of main",
            claimedStatus="merged",
            issueId="uuid-630" if same_card else "uuid-999",
            issue="JAN-630" if same_card else "JAN-999",
        )
        meta = {"verified": False, "phantomCommits": ["fc87c66", "e7ff000"]}
        if do_not_land:
            meta["doNotLand"] = True
        if superseded_by:
            meta["supersededBy"] = superseded_by
        rows_ = [dead, live]
        ma.retire_superseded(
            rows_, {"wp-dead": {"id": "wp-dead", "metadata": meta}, "wp-live": {}}
        )
        return rows_

    retired_rows = retire_case()
    check(
        "a doNotLand record whose replacement landed is retired",
        retired_rows[0]["verdict"],
        "retired",
    )
    check(
        "...and the card it was dragging down now reads landed",
        ma.issue_verdict(retired_rows),
        "landed",
    )
    check("...and the card exits 0", ma.exit_code(retired_rows), 0)
    contains(
        "...and the row still says what it read before retirement",
        retired_rows[0]["detail"],
        "no checkable GitHub repo/ref",
    )

    # The replacement is checked, not taken on trust. Each of these is the same
    # dead record with one condition removed, and each must keep voting.
    check(
        "a replacement that is itself stranded does not retire anything",
        [r["verdict"] for r in retire_case(superseder_verdict="stranded")],
        ["unresolved", "stranded"],
    )
    check(
        "an unresolved replacement does not retire anything",
        retire_case(superseder_verdict="unresolved")[0]["verdict"],
        "unresolved",
    )
    check(
        "supersededBy without doNotLand does not retire",
        retire_case(do_not_land=False)[0]["verdict"],
        "unresolved",
    )
    check(
        "doNotLand without a named replacement does not retire",
        retire_case(superseded_by=None)[0]["verdict"],
        "unresolved",
    )
    check(
        "a replacement that landed on a *different* card does not retire",
        retire_case(same_card=False)[0]["verdict"],
        "unresolved",
    )
    check(
        "...so that card is still undetermined",
        ma.exit_code(retire_case(same_card=False)),
        3,
    )
    check(
        "a replacement named by a work product that is not a row does not retire",
        retire_case(superseded_by="wp-absent")[0]["verdict"],
        "unresolved",
    )

    # Retirement is only legitimate because a landing sibling vouched for it,
    # so a set with nothing but retired rows left has no such sibling and is a
    # record contradicting itself. It must not inherit the empty-scope pass.
    check("a retired row does not vote", ma.exit_code(rows("landed", "retired")), 0)
    check("...but retired rows alone are not a pass", ma.exit_code(rows("retired")), 3)
    check("...while genuinely empty scope still passes", ma.exit_code([]), 0)
    check(
        "a retired row never outranks a stranded sibling",
        ma.exit_code(rows("retired", "stranded")),
        1,
    )

    # The narrow rule above was chosen over the broader "a landed sibling
    # outranks an incomplete record". That shape would have fixed JAN-630 too,
    # and it is the one to refuse: a card with a landed pull request for one
    # half and an unreadable record for the other would read `landed`, which is
    # the vacuous pass this card was opened about. Only a record the card
    # itself retired, naming a replacement that was measured, stops voting.
    check(
        "an incomplete record is NOT outranked by a landed sibling",
        ma.issue_verdict(rows("landed", "unresolved")),
        "unresolved",
    )
    check(
        "...nor is an unreadable one",
        ma.issue_verdict(rows("landed", "unknown")),
        "unknown",
    )
    check(
        "...and the report and the exit status agree about that",
        (
            ma.issue_verdict(rows("landed", "unresolved")) in ma.ODD,
            ma.exit_code(rows("landed", "unresolved")),
        ),
        (True, 3),
    )

    # A retired row is visible, not silently dropped: a reader has to be able
    # to see that the audit stopped asking about it, and why.
    contains(
        "the report shows retired rows in their own section",
        ma.report(retire_case(), "JAN-630"),
        "## Retired — replaced by a sibling that landed",
    )
    contains(
        "...and says they are not counted either way",
        ma.report(retire_case(), "JAN-630"),
        "not counted for or against their card",
    )
    absent(
        "...and does not list them as undetermined",
        ma.report(retire_case(), "JAN-630"),
        "## Undetermined",
    )

    # -- gh's absent-ref wording wins over the launcher's banner -----------
    # The Paperclip launcher prints "GitHub access unavailable" on every
    # invocation, including a plain 404, so a 404 must not be mistaken for a
    # lost identity and send a readable repository down the fallback.
    stderr_404 = (
        "Paperclip: GitHub access unavailable: No managed GitHub identity is "
        "available for this run. Continuing without GitHub credentials.\n"
        "gh: Not Found (HTTP 404)"
    )
    check(
        "a 404 is recognised as an absent ref",
        bool(ma._GH_ABSENT.search(stderr_404)),
        True,
    )
    check(
        "...even though the no-identity banner also matches",
        bool(ma._GH_NO_IDENTITY.search(stderr_404)),
        True,
    )

    # -- a transient 401 is not a lost identity ----------------------------
    # Measured 2026-12-15, in the first run on this card that actually had a
    # credential: two board-wide sweeps minutes apart, same live token,
    # reported 2 stranded cards and then 10. One `gh` call had failed with
    # stderr matching the pattern above while `gh` was demonstrably still
    # logged in — the launcher losing a race for the token on one of several
    # concurrent invocations looks exactly like a dead identity. Latching
    # `_gh_usable` on that single reading sent the remaining 21 rows down the
    # git protocol, which cannot see pull requests, so eight genuinely stranded
    # cards came back `undetermined`. The gate quietly under-reported the one
    # thing it exists to find, which is this card's own bug wearing the other
    # transport's clothes. So the latch has to be confirmed before it is
    # believed.
    flaky_401 = (
        "Paperclip: GitHub access unavailable. Continuing without credentials.\n"
        "gh: Bad credentials (HTTP 401)"
    )

    class FakeSubprocess:
        """`subprocess` for the module under test, with `run` scripted.

        Replaces the module global rather than the real module, so nothing
        outside the audit under test is affected.
        """

        SubprocessError = subprocess.SubprocessError
        TimeoutExpired = subprocess.TimeoutExpired

        def __init__(self, identity_alive: bool, recover_on: int = 0) -> None:
            self.identity_alive = identity_alive
            self.recover_on = recover_on
            self.calls: list[list[str]] = []
            self.reads = 0

        def run(self, args, **kwargs):
            self.calls.append(list(args))
            if list(args[:3]) == ["gh", "api", "user"]:
                if self.identity_alive:
                    return SimpleNamespace(
                        returncode=0, stdout='{"login":"jan"}', stderr=""
                    )
                return SimpleNamespace(returncode=1, stdout="", stderr=flaky_401)
            self.reads += 1
            if self.reads == self.recover_on:
                return SimpleNamespace(returncode=0, stdout='{"ok":true}', stderr="")
            return SimpleNamespace(returncode=1, stdout="", stderr=flaky_401)

    def gh_under(identity_alive: bool, recover_on: int = 0):
        """Call the real `_gh_cli()` against a scripted subprocess.

        `_gh_cli` and not `gh`: since JAN-590 `gh()` is the two-transport
        ladder, and catches this layer's NoRestAPI to ask anonymous
        api.github.com. What is under test here is the `gh` CLI layer — its
        latch, its retry and its confirmation probe — so it is called directly.
        The composition is measured separately below.
        """
        fresh_gh = load_audit(root)
        fake = FakeSubprocess(identity_alive, recover_on)
        fresh_gh.subprocess = fake
        fresh_gh._GH_RETRY_PAUSE = 0
        fresh_gh._gh_usable = True
        try:
            value = fresh_gh._gh_cli("repos/x/y")
            raised: Exception | None = None
        except Exception as exc:  # noqa: BLE001 - the raise is the measurement
            value, raised = None, exc
        return fresh_gh, fake, raised, value

    mod, fake, raised, _ = gh_under(identity_alive=True)
    check(
        "a 401 with a live identity is not reported as a lost identity",
        isinstance(raised, mod.NoGitHubIdentity),
        False,
    )
    check("...it is reported as a failed read", isinstance(raised, mod.AuditError), True)
    check(
        "...the identity was confirmed against gh itself",
        ["gh", "api", "user"] in fake.calls,
        True,
    )
    check(
        "...so the gh transport stays usable for the rest of the sweep",
        mod._gh_usable,
        True,
    )

    # One retry, so a single tokenless invocation does not cost the row. The
    # launcher's own wording for it is `broker_transport_unavailable`.
    mod, fake, raised, value = gh_under(identity_alive=True, recover_on=2)
    check("a transient tokenless read is retried", fake.reads, 2)
    check("...and the second attempt answers", value, {"ok": True})
    check("...so the row is not lost", raised, None)
    check(
        "the launcher's broker fault is recognised as transient",
        bool(mod._GH_TRANSIENT.search("Paperclip: GitHub broker_transport_unavailable")),
        True,
    )
    check(
        "...as is a 503 from GitHub itself",
        bool(mod._GH_TRANSIENT.search("gh: HTTP 503")),
        True,
    )
    check(
        "...but a 404 is not retried as though it were",
        bool(mod._GH_TRANSIENT.search("gh: Not Found (HTTP 404)")),
        False,
    )

    mod, fake, raised, _ = gh_under(identity_alive=False)
    check(
        "a 401 with a dead identity does raise NoGitHubIdentity",
        isinstance(raised, mod.NoGitHubIdentity),
        True,
    )
    check(
        "...and latches, so the sweep stops paying for the subprocess",
        mod._gh_usable,
        False,
    )
    # Second call must not re-probe: the latch is the point.
    before = len(fake.calls)
    try:
        mod._gh_cli("repos/x/z")
    except mod.NoGitHubIdentity:
        pass
    check("...without re-probing on every later read", len(fake.calls), before)

    # -- the launcher's banner is not mistaken for this command's error -----
    # Paperclip's git wrapper prints "Paperclip: GitHub access unavailable..."
    # on every invocation, including successful ones. Left in, it becomes the
    # whole of a reported detail and a row reads as an error when nothing went
    # wrong. Checked against the real `git()` on a local command — no network.
    fresh = load_audit(root)
    local = fresh.git(["--version"])
    check("a local git command succeeds", local.returncode, 0)
    absent("...and its stderr carries no launcher banner", local.stderr, "Paperclip:")

    # -- the audit never waits on a terminal prompt ------------------------
    # A private repository makes git ask for a username. Unset, that hangs the
    # sweep for ever on the first one it meets.
    check(
        "terminal prompts are disabled for every git read",
        ma.GIT_ENV.get("GIT_TERMINAL_PROMPT"),
        "0",
    )
    check(
        "a blobless mirror never lazily refetches during a presence check",
        ma.GIT_ENV.get("GIT_NO_LAZY_FETCH"),
        "1",
    )

    if failures:
        print(
            f"merge-audit-transport: {passed} passed, {len(failures)} FAILED",
            file=sys.stderr,
        )
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nmerge-audit.py cannot answer without a GitHub identity, answers "
            "with more confidence than the git protocol supports, or reports not "
            "knowing as a pass. A run with no credentials must still return real "
            "landed/stranded/missing verdicts for public repositories, must say "
            "'could not be read anonymously' rather than implying a ref is gone, "
            "and must never exit 0 on a row it did not read (JAN-635).",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-transport: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

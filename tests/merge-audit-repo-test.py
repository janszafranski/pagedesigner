#!/usr/bin/env python3
"""merge-audit-repo-test.py — which remote does the audit ask?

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

So these are resolution cases only. They call `parse_ref` and `issue_repo`
directly with work products shaped like the board's own, and touch neither
GitHub nor Paperclip: the thing under test is which remote would be asked, and
that is decided before any network call. The end-to-end check against the live
board is `tools/merge-audit.py --issue JAN-609`, which needs credentials this
suite does not have.

Run as:  python3 tests/merge-audit-repo-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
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
            "\nmerge-audit.py resolves a work product's repository in the wrong "
            "order, or not from metadata.repository at all. A card filed in one "
            "project with a branch in another repository will be audited against "
            "the wrong remote and read as stranded (JAN-618).",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-repo: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

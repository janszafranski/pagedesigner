#!/usr/bin/env python3
"""record-git-work-product-test.py — the writer's record is one the audit can read.

    ctest -R record-git-work-product

Two tools, one contract, and until now nothing holding them to it.
`tools/record-git-work-product.py` writes a `branch` or `commit` work product;
`tools/merge-audit.py` reads one back and asks GitHub about it. On 2026-12-15 a
sweep of the 449 git work products on `done` cards found 48 rows on 39 cards
where the writer's end had failed: a sha or a branch recorded with no repository
anywhere on the record, so `parse_ref` returned `repo=None` by all five of its
routes and the audit could only report `unresolved` — which is not a pass, so
those 39 cards could never gate clean (JAN-682).

So the cases here are round trips. Each one builds a body with `record_body` and
feeds it straight to the audit's `parse_ref`, asserting it comes back as the same
(repository, ref) it went in as. A writer change that drops the repository, or
spells it somewhere `parse_ref` does not look, fails here rather than eight days
later on somebody else's card.

The rest is the four specific record shapes that each cost a card, asserted
against the writer so they cannot come back:

  * no GitHub remote is a refusal (exit 64), not a record with a path in it —
    two of JAN-682's rows wrote `/home/jan/src/graphicartist#jan592-...` into
    `externalId`, whose repo half outranks `metadata.repository`, and sent the
    audit to a remote that does not exist;
  * a `commit` records a resolved sha and never a branch name, because a commit
    resolved against a branch tip is an ancestor of the default branch by
    construction and would report unpushed work as landed (JAN-625);
  * a `branch` records `metadata.headCommit` as well as the name, which is the
    only thing left to ask about once the branch is deleted — it is what
    rescued three of JAN-682's rows;
  * the url is a github.com url. `file:///home/jan/src/scorescan` is not a
    weaker url: `parse_ref` returns `(None, None)` on a non-github url before it
    reads any metadata, so it defeats a correct `metadata.repository` too.

Real git, in a temporary directory, and no network: everything asserted here is
decided before any request goes out.

Run as:  python3 tests/record-git-work-product-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

failures: list[str] = []
passed = 0


def check(name: str, got, want) -> None:
    global passed
    if got == want:
        passed += 1
        return
    failures.append(f"{name}\n      expected: {want!r}\n           got: {got!r}")


def load(root: Path, name: str, module: str):
    """Import a tools/*.py by path — the hyphens make them unimportable by name."""
    path = root / "tools" / name
    if not path.is_file():
        print(f"record-git-work-product: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location(module, path)
    loaded = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(loaded)
    return loaded


def git(repo: Path, *args: str) -> str:
    result = subprocess.run(
        ["git", "-C", str(repo), *args],
        capture_output=True,
        text=True,
        env={
            "HOME": str(repo),
            "PATH": "/usr/bin:/bin",
            "GIT_AUTHOR_NAME": "t",
            "GIT_AUTHOR_EMAIL": "t@t",
            "GIT_COMMITTER_NAME": "t",
            "GIT_COMMITTER_EMAIL": "t@t",
            "GIT_CONFIG_GLOBAL": "/dev/null",
            "GIT_CONFIG_SYSTEM": "/dev/null",
        },
    )
    return result.stdout.strip()


def make_checkout(where: Path, remote: str | None) -> str:
    """A one-commit checkout on branch `work`, with `remote` as origin if given."""
    where.mkdir(parents=True, exist_ok=True)
    git(where, "init", "-q", "-b", "main")
    (where / "a.txt").write_text("a\n")
    git(where, "add", "a.txt")
    git(where, "commit", "-q", "-m", "the subject line")
    git(where, "checkout", "-q", "-b", "work")
    if remote:
        git(where, "remote", "add", "origin", remote)
    return git(where, "rev-parse", "HEAD")


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    writer = load(root, "record-git-work-product.py", "record_git_work_product")
    audit = load(root, "merge-audit.py", "merge_audit")

    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)

        # --- 1. The repository comes off the checkout, in every spelling ----
        for remote, expected in (
            ("https://github.com/janszafranski/pagedesigner.git", "janszafranski/pagedesigner"),
            ("https://github.com/janszafranski/pagedesigner", "janszafranski/pagedesigner"),
            ("git@github.com:janszafranski/pagedesigner.git", "janszafranski/pagedesigner"),
        ):
            where = tmp / f"ok-{abs(hash(remote))}"
            make_checkout(where, remote)
            check(f"repository_of reads {remote}", writer.repository_of(str(where)), expected)

        # A checkout with no remote, and one whose only remote is local, are the
        # two states that produced JAN-682's 48 rows. Neither may yield a
        # repository — `file:///home/jan/src/scorescan` recorded as one is how
        # the scorescan pair came to carry a path where a remote belongs.
        bare = tmp / "no-remote"
        make_checkout(bare, None)
        check("a checkout with no remote has no repository", writer.repository_of(str(bare)), None)
        local = tmp / "local-remote"
        make_checkout(local, "file:///home/jan/src/scorescan")
        check("a file:// remote is not a repository", writer.repository_of(str(local)), None)

        # --- 2. And that refusal is the exit status, not a fallback ---------
        # The failure mode this whole tool exists against is a record written
        # anyway, with something path-shaped in the repository field.
        code = writer.main(["--issue", "JAN-682", "--type", "commit", "--repo", str(bare), "--ref", "HEAD"])
        check("no GitHub remote exits 64", code, writer.NO_REPOSITORY)
        code = writer.main(["--issue", "JAN-682", "--type", "branch", "--repo", str(local), "--ref", "work"])
        check("a local-only remote exits 64 too", code, writer.NO_REPOSITORY)

        # --- 3. A ref that is not in the checkout is a different refusal -----
        good = tmp / "good"
        head = make_checkout(good, "https://github.com/janszafranski/pagedesigner.git")
        code = writer.main(
            ["--issue", "JAN-682", "--type", "commit", "--repo", str(good), "--ref", "deadbee", "--dry-run"]
        )
        check("a ref not in the checkout exits 65", code, writer.NO_REF)

        # --- 4. A commit records a sha, never a branch name -----------------
        # 52 work products record `metadata.branch` beside a commit. Resolving
        # a commit that way asks about the tip of that branch, which is an
        # ancestor of the default branch by construction, so unpushed work
        # would report as landed — the one way this tooling can be worse than
        # not running it (JAN-625).
        check("a commit ref resolves to a full sha", writer.resolve(str(good), "commit", "work"), (head, head))
        check("a branch keeps its name and carries the sha", writer.resolve(str(good), "branch", "work"), ("work", head))
        check("refs/heads/ is stripped", writer.resolve(str(good), "branch", "refs/heads/work"), ("work", head))

        commit_body = writer.record_body("JAN-682", "commit", "janszafranski/pagedesigner", head, head, "t", None)
        check("a commit's metadata records the sha", commit_body["metadata"]["sha"], head)
        check("...and no branch name anywhere in it", "branch" in commit_body["metadata"], False)

        branch_body = writer.record_body("JAN-682", "branch", "janszafranski/pagedesigner", "work", head, "t", None)
        check("a branch records its head commit", branch_body["metadata"]["headCommit"], head)
        check("...under the name the audit reads it by", audit.metadata_head(branch_body), head)

        # --- 5. The url is a github.com url ---------------------------------
        # `parse_ref` returns (None, None) on a non-github url before reading
        # any metadata, so a `file://` url defeats a correct record (JAN-682).
        for body in (commit_body, branch_body):
            check(f"the {body['type']} url is on github.com", "https://github.com/" in body["url"], True)

        # --- 6. The round trip: what the writer writes, the audit resolves ---
        # This is the case the other five exist to protect. Each body goes
        # straight into the reader with no project fallback available, which is
        # the state JAN-682's rows were in: if the record does not carry the
        # repository itself, `parse_ref` has nothing.
        check(
            "a commit round-trips to its own repository and sha",
            audit.parse_ref(commit_body, None),
            ("janszafranski/pagedesigner", head, "the work product URL"),
        )
        check(
            "a branch round-trips to its own repository and name",
            audit.parse_ref(branch_body, None),
            ("janszafranski/pagedesigner", "work", "the work product URL"),
        )
        # Not from the project fallback — from the record. A row resolved by
        # the fallback is a guess and the audit says so out loud (JAN-618), so
        # a writer that relied on it would be writing records that can only ever
        # report as guesses.
        check(
            "...and not because a fallback was offered",
            audit.parse_ref(branch_body, "janszafranski/graphicartist")[0],
            "janszafranski/pagedesigner",
        )
        # The externalId is the second route, and the one two of JAN-682's rows
        # wrote a filesystem path into. Strip the url and it must still resolve.
        no_url = dict(branch_body, url=None)
        check(
            "the externalId alone still names the repository",
            audit.parse_ref(no_url, None),
            ("janszafranski/pagedesigner", "work", "the work product externalId"),
        )
        # And metadata alone is the third.
        bare_record = {"type": "branch", "externalId": None, "url": None, "metadata": branch_body["metadata"]}
        check(
            "metadata alone still names the repository",
            audit.parse_ref(bare_record, None),
            ("janszafranski/pagedesigner", "work", "metadata.repository"),
        )

    if failures:
        print(
            f"record-git-work-product: {passed} passed, {len(failures)} FAILED",
            file=sys.stderr,
        )
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nThe writer and the merge audit have come apart. If section 6 "
            "failed, this tool is producing records the audit cannot resolve, "
            "which is the exact state JAN-682 found 48 of on 39 done cards: not "
            "lost work, a record nobody can ask a question about, reported "
            "`unresolved` so the card can never pass its own gate. If section 2 "
            "failed, it is worse — a checkout with no GitHub remote is now "
            "getting a record written for it anyway, with something path-shaped "
            "where the repository belongs, and `externalId`'s repo half outranks "
            "`metadata.repository`, so that path is what the audit will go and "
            "ask. If section 4 failed, a commit can again be resolved against a "
            "branch tip, which reports unpushed work as landed (JAN-625).",
            file=sys.stderr,
        )
        return 1

    print(f"record-git-work-product: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

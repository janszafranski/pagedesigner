#!/usr/bin/env python3
"""record-git-work-product.py — write a `branch` or `commit` record the audit can read.

    tools/record-git-work-product.py --issue JAN-682 --type branch \
        --repo /home/jan/src/graphicartist --ref jan682-widget-row
    tools/record-git-work-product.py --issue JAN-682 --type commit \
        --repo . --ref 1a2b3c4 --dry-run

`tools/merge-audit.py` can only ask GitHub about a work product that says which
repository it belongs to. On 2026-12-15 a board-wide sweep of the 449 git work
products on `done` cards found **48 rows across 39 cards** that recorded a sha
or a branch and no repository at all: `url` null on 45 of them,
`metadata.repository` absent on 47. Every one was written by an agent that had
the repository in hand at the time and did not write it down, and the cost is
not a lost commit — it is a record nobody can ask a question about, which the
audit reports as `unresolved` and which makes those 39 cards unable to pass
their own gate (JAN-682).

Backfilling those 48 by hand fixed the records that exist. This closes the hole
they came through, and it is the writer's end rather than the reader's because
the reader has already been pushed as far as it goes: `parse_ref` reads the url,
an `owner/repo#ref` externalId, `metadata.repository`, a sibling work product,
and finally the checkout of the project the card is filed in — five routes, and
all five came back empty on 47 of the 48 (JAN-609, JAN-618, JAN-625).

`POST /api/issues/{id}/work-products` is Paperclip's and cannot be made to
refuse a repository-less record — JAN-429, JAN-587 and JAN-659 are three cards'
worth of evidence that we do not get to change that endpoint. So the enforcement
sits on this side of the call, and it is built on the one fact that makes the
field unforgettable: **the repository is not something to remember, it is
something the checkout already knows.** This tool reads it off the remote of the
checkout the work is in, and refuses to write at all when that checkout has no
GitHub remote — because a `branch` or `commit` record with no repository is not
a weaker record, it is not a record.

Three further shapes this writes correctly, each of which cost a card:

  * A `commit` ref is always a resolved full sha, never a branch name. 52 work
    products record `metadata.branch` beside a commit, and resolving one that
    way asks about the tip of that branch — an ancestor of the default branch by
    construction — so an unpushed commit would report as landed (JAN-625).
  * `externalId` is `owner/repo#ref`, the first form `parse_ref` reads. Two
    records wrote a *local filesystem path* in the repo half
    (`/home/jan/src/graphicartist#jan592-...`), which outranks `metadata.
    repository` and sent the audit to a remote that does not exist (JAN-682).
  * `url` is the canonical github.com url for the ref. `file:///home/jan/src/...`
    is not a weaker url: `parse_ref` stops dead on a non-github url, so it
    defeats the metadata as well (JAN-682, the scorescan pair).

Nothing here believes the record it writes. `metadata.headCommit` is read out of
the checkout, not copied from an argument, so a branch that is later deleted can
still be resolved by the commit it pointed at — which is what rescued three of
JAN-682's rows.

Exit status: 0 written (or printed, under --dry-run), 64 the checkout names no
GitHub repository, 65 the ref is not in that checkout, 2 the POST failed.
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

NO_REPOSITORY = 64
NO_REF = 65
POST_FAILED = 2

# The same shape `merge-audit.py` accepts, kept deliberately narrow: an owner
# and a repo and nothing else, so a filesystem path cannot pass for one.
_REPO_NAME = re.compile(r"[\w.-]+/[\w.-]+")
_GITHUB_REMOTE = re.compile(r"github\.com[:/]+(?P<repo>[^/]+/[^/\s]+?)(?:\.git)?/?$")


def git(repo: str, *args: str) -> str:
    """git in `repo`, stdout stripped, '' on any failure."""
    result = subprocess.run(
        ["git", "-C", repo, *args], capture_output=True, text=True
    )
    return result.stdout.strip() if result.returncode == 0 else ""


def repository_of(repo: str) -> str | None:
    """`owner/repo` for the checkout at `repo`, or None if it has no GitHub remote.

    `origin` first and then any other remote, because a worktree cloned from a
    sibling checkout can carry the real remote under another name — but a
    `file://` or ssh-to-nowhere remote is not one, which is the whole point: a
    checkout with nothing but a local remote cannot have a repository recorded
    for it, and the caller has to be told that rather than given a path.
    """
    remotes = {}
    for line in git(repo, "remote", "-v").splitlines():
        fields = line.split()
        if len(fields) >= 2:
            remotes.setdefault(fields[0], fields[1])
    ordered = [remotes[name] for name in ("origin", "upstream") if name in remotes]
    ordered += [url for name, url in remotes.items() if name not in ("origin", "upstream")]
    for url in ordered:
        match = _GITHUB_REMOTE.search(url)
        if match:
            return match.group("repo")
    return None


def resolve(repo: str, kind: str, ref: str) -> tuple[str, str] | None:
    """(ref as it should be recorded, full head sha) — or None if `ref` is not here.

    For a `commit` the recorded ref *is* the sha: a commit resolved against a
    branch name asks about that branch's tip, which is an ancestor of the
    default branch by construction, so an unpushed commit would read as landed
    (JAN-625). For a `branch` the recorded ref is the branch name and the sha
    goes to `metadata.headCommit`, which is the only thing left to ask about
    once the branch is deleted.
    """
    head = git(repo, "rev-parse", "--verify", "-q", f"{ref}^{{commit}}")
    if not head:
        return None
    if kind == "commit":
        return head, head
    return ref.removeprefix("refs/heads/"), head


def record_body(
    issue: str,
    kind: str,
    repository: str,
    ref: str,
    head: str,
    title: str,
    summary: str | None,
) -> dict:
    """The POST body, in the shapes `merge-audit.py parse_ref` reads first."""
    if kind == "commit":
        url = f"https://github.com/{repository}/commit/{head}"
        metadata = {"repository": repository, "sha": head}
    else:
        url = f"https://github.com/{repository}/tree/{ref}"
        metadata = {"repository": repository, "branch": ref, "headCommit": head}
    return {
        "type": kind,
        "provider": "git",
        "externalId": f"{repository}#{ref}",
        "title": title,
        "url": url,
        "summary": summary,
        "metadata": metadata,
    }


def post(issue: str, body: dict) -> int:
    base = os.environ.get("PAPERCLIP_API_URL", "").rstrip("/")
    base = base[:-4] if base.endswith("/api") else base
    key = os.environ.get("PAPERCLIP_API_KEY")
    if not base or not key:
        print(
            "record-git-work-product: PAPERCLIP_API_URL/PAPERCLIP_API_KEY are not "
            "set, so there is nowhere to write this. The body is below; --dry-run "
            "prints it without trying.",
            file=sys.stderr,
        )
        print(json.dumps(body, indent=2))
        return POST_FAILED
    request = urllib.request.Request(
        f"{base}/api/issues/{issue}/work-products",
        data=json.dumps(body).encode(),
        headers={
            "Authorization": f"Bearer {key}",
            "Content-Type": "application/json",
            **(
                {"X-Paperclip-Run-Id": os.environ["PAPERCLIP_RUN_ID"]}
                if os.environ.get("PAPERCLIP_RUN_ID")
                else {}
            ),
        },
        method="POST",
    )
    try:
        with urllib.request.urlopen(request, timeout=60) as response:
            created = json.load(response)
    except urllib.error.HTTPError as exc:
        print(
            f"record-git-work-product: POST returned {exc.code}: "
            f"{exc.read().decode(errors='replace')[:400]}",
            file=sys.stderr,
        )
        return POST_FAILED
    except OSError as exc:
        print(f"record-git-work-product: POST failed: {exc}", file=sys.stderr)
        return POST_FAILED
    print(f"{created.get('id')}  {body['type']}  {body['externalId']}")
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(
        description="Record a branch or commit work product the merge audit can resolve.",
        epilog="exit 0 written, 64 the checkout names no GitHub repository, "
        "65 the ref is not in that checkout, 2 the POST failed",
    )
    parser.add_argument("--issue", required=True, help="issue identifier or id, e.g. JAN-682")
    parser.add_argument("--type", required=True, choices=("branch", "commit"), dest="kind")
    parser.add_argument("--repo", default=".", help="the checkout the work is in")
    parser.add_argument("--ref", required=True, help="branch name, or a commit-ish")
    parser.add_argument("--title", help="defaults to the ref and the commit subject")
    parser.add_argument("--summary")
    parser.add_argument("--dry-run", action="store_true", help="print the body, write nothing")
    args = parser.parse_args(argv)

    repository = repository_of(args.repo)
    if repository is None or not _REPO_NAME.fullmatch(repository):
        print(
            f"record-git-work-product: {args.repo} has no GitHub remote, so there "
            f"is no owner/repo to record for a `{args.kind}` in it. A branch or "
            "commit record with no repository is not a weaker record — the audit "
            "cannot ask anybody about it, and 48 rows on 39 done cards are in "
            "exactly that state (JAN-682). Push the checkout to a remote and "
            "re-run, or record this as an `artifact` with the local path in its "
            "summary, which claims no repository and is not audited as if it did.",
            file=sys.stderr,
        )
        return NO_REPOSITORY

    resolved = resolve(args.repo, args.kind, args.ref)
    if resolved is None:
        print(
            f"record-git-work-product: {args.ref!r} is not a commit in {args.repo}",
            file=sys.stderr,
        )
        return NO_REF
    ref, head = resolved

    title = args.title or f"{head[:7]} — {git(args.repo, 'log', '-1', '--format=%s', head)}"
    body = record_body(args.issue, args.kind, repository, ref, head, title, args.summary)
    if args.dry_run:
        print(json.dumps(body, indent=2))
        return 0
    return post(args.issue, body)


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(130)

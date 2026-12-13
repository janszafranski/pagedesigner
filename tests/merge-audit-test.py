#!/usr/bin/env python3
"""The gate's own gate: what `merge-audit.py` does when it cannot see.

The audit is what the working process runs before a card is closed, and the
exit status is all the process reads. So the case worth a test is not a verdict
but the absence of one: on 2026-12-13 the managed GitHub identity went away,
every read failed, and the audit exited `0` on a card it had never managed to
look at (JAN-590). A gate that goes green when blindfolded is worse than no
gate, because the process trusts it.

Everything here is stubbed — no network, no `gh`, no board — so it runs in a
second from a clean checkout and fails for one reason only.
"""

import importlib.util
import io
import pathlib
import re
import unittest
import urllib.error
from unittest import mock

TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools" / "merge-audit.py"

_spec = importlib.util.spec_from_file_location("merge_audit", TOOL)
audit = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(audit)


ISSUE = {
    "id": "00000000-0000-0000-0000-000000000001",
    "identifier": "JAN-552",
    "status": "done",
    "title": "a card",
    "completedAt": "2026-12-13T14:43:52Z",
}

BRANCH_WP = {
    "id": "wp-1",
    "type": "branch",
    "externalId": "jan567-app-name-wrap",
    "url": "https://github.com/janszafranski/graphicartist/tree/jan567-app-name-wrap",
    "status": "ready_for_review",
    "metadata": None,
}

MERGED_PR = {
    "number": 20,
    "state": "closed",
    "merged": True,
    "merged_at": "2026-12-13T14:45:25Z",
    "merge_commit_sha": "f35d87c0ab38c44d5b0c809e4c05fd9a6c650f05",
    "head": {"ref": "jan567-app-name-wrap", "sha": "df3a9b173faa7be61c904b69061e941b6f536847"},
}

# What `gh` prints when Paperclip has no identity to give it. Verbatim, because
# recognising it is the whole of the anonymous fallback.
NO_IDENTITY_STDERR = (
    "Paperclip: GitHub access unavailable: No managed GitHub identity is "
    "available for this run. Continuing without GitHub credentials.\n"
    "To get started with GitHub CLI, please run:  gh auth login\n"
    "Alternatively, populate the GH_TOKEN environment variable with a GitHub "
    "API authentication token."
)


def reset_state():
    """The module caches reads and transports; each test starts from nothing."""
    audit._default_branches.clear()
    audit._ancestor_cache.clear()
    audit.TRANSPORTS_USED.clear()
    audit._row_transports.used = set()
    audit._gh_usable = True


def run_rows(replies, wp=None, issue=None):
    """Audit one work product against a canned GitHub, returning (row, report).

    `replies` maps a regex for the API path to the reply, tried in order, with
    `None` — GitHub says it is not there — for anything unmatched.
    """
    reset_state()

    def fake_gh(path):
        for pattern, reply in replies.items():
            if re.search(pattern, path):
                if isinstance(reply, Exception):
                    raise reply
                return reply
        return None

    with mock.patch.object(audit, "gh", side_effect=fake_gh):
        row = audit.audit_work_product(issue or ISSUE, wp or BRANCH_WP, None)
    return row, audit.report([row], "test", show_landed=True)


class UnreadableIsNeverGreen(unittest.TestCase):
    """JAN-590: a read that failed must not leave the process with a `0`."""

    def test_failed_read_exits_2(self):
        row, text = run_rows(
            {r"branches/": audit.AuditError("gh api ... -> no managed GitHub identity")}
        )
        self.assertEqual(row["verdict"], "unreadable")
        self.assertEqual(audit.exit_code([row]), 2)
        self.assertIn("Unreadable", text)
        self.assertIn("could not be checked", text)

    def test_unreadable_outranks_stranded(self):
        """An incomplete sweep says so, even next to a definite finding."""
        rows = [
            {"verdict": "stranded", "issue": "JAN-1", "issueId": "1"},
            {"verdict": "unreadable", "issue": "JAN-2", "issueId": "2"},
        ]
        self.assertEqual(audit.exit_code(rows), 2)

    def test_a_failed_read_is_printed_even_beside_a_definite_finding(self):
        """One card, two work products, two tables — and neither row hidden."""
        reset_state()
        shared = {"issue": "JAN-1", "issueId": "1", "completedAt": None, "reads": []}
        rows = [
            dict(shared, verdict="stranded", type="branch", ref="a",
                 head="a" * 40, detail="not an ancestor of main", claimedStatus=None),
            dict(shared, verdict="unreadable", type="commit", ref="b",
                 detail="anonymous GET ... -> HTTP 403", head=None,
                 claimedStatus=None),
        ]
        text = audit.report(rows, "JAN-1")
        self.assertIn("## Stranded", text)
        self.assertIn("## Unreadable", text)
        self.assertIn("HTTP 403", text)
        self.assertEqual(audit.exit_code(rows), 2)
        # The headline counts stay card-level, so they still add up to one card.
        self.assertIn("1 card(s) with a git work product", text)

    def test_unresolved_is_a_different_bucket(self):
        """No ref was ever recorded. A gap in the record, not a failed read.

        This one keeps its old exit status: re-running will not answer it, and
        there is nothing for GitHub to have hidden.
        """
        row, text = run_rows({}, wp=dict(BRANCH_WP, url=None, externalId=""))
        self.assertEqual(row["verdict"], "unresolved")
        self.assertEqual(audit.exit_code([row]), 0)
        self.assertIn("no checkable ref recorded", text)
        self.assertNotIn("Unreadable", text)

    def test_stranded_still_exits_1(self):
        row, _ = run_rows(
            {
                r"branches/jan567": {"commit": {"sha": "a" * 40}},
                r"compare/": {"status": "diverged"},
                r"pulls\?": [],
                r"repos/[^/]+/[^/]+$": {"default_branch": "main"},
            }
        )
        self.assertEqual(row["verdict"], "stranded")
        self.assertEqual(audit.exit_code([row]), 1)


class DeletedBranchIsResolved(unittest.TestCase):
    """A branch deleted on merge is the normal end state, not a gap."""

    def test_merged_pr_resolves_a_gone_branch(self):
        row, text = run_rows({r"branches/": None, r"pulls\?": [MERGED_PR]})
        self.assertEqual(row["verdict"], "landed")
        self.assertEqual(audit.exit_code([row]), 0)
        self.assertIn("PR #20", row["detail"])
        self.assertIn("f35d87c0ab38", row["detail"])
        self.assertIn("PR #20", text)

    def test_gone_branch_with_no_pr_and_no_head_is_unresolved(self):
        row, _ = run_rows({r"branches/": None, r"pulls\?": []})
        self.assertEqual(row["verdict"], "unresolved")
        self.assertEqual(audit.exit_code([row]), 0)

    def test_a_recorded_head_the_remote_never_saw_is_missing(self):
        """Unpushed work is the one thing this audit exists to catch.

        Measured on JAN-590's own branch: a head commit recorded in the work
        product and absent from the remote read as `unresolved` and exited 0,
        which is JAN-559's fault wearing the gate's badge.
        """
        wp = dict(BRANCH_WP, metadata={"headCommit": "b" * 40})
        row, text = run_rows({r"branches/": None, r"pulls\?": []}, wp=wp)
        self.assertEqual(row["verdict"], "missing")
        self.assertEqual(audit.exit_code([row]), 1)
        self.assertEqual(row["head"], "b" * 40)
        self.assertIn("never pushed", row["detail"])
        self.assertIn("Stranded", text)

    def test_an_unpushed_head_still_honours_a_verified_landed_as(self):
        """Committed where there was no remote, re-landed by hand, verified."""
        wp = dict(BRANCH_WP, metadata={"headCommit": "b" * 40, "landedAs": "c" * 40})
        row, _ = run_rows(
            {
                r"branches/": None,
                r"pulls\?": [],
                r"compare/": {"status": "behind"},
                r"repos/[^/]+/[^/]+$": {"default_branch": "main"},
            },
            wp=wp,
        )
        self.assertEqual(row["verdict"], "landed")
        self.assertEqual(audit.exit_code([row]), 0)
        self.assertIn("never pushed, re-landed as", row["detail"])

    def test_gone_branch_falls_back_to_recorded_head_commit(self):
        wp = dict(BRANCH_WP, metadata={"headCommit": "df3a9b1"})
        row, _ = run_rows(
            {
                r"branches/": None,
                r"pulls\?": [],
                r"commits/": {"sha": "df3a9b1"},
                r"compare/": {"status": "behind"},
                r"repos/[^/]+/[^/]+$": {"default_branch": "main"},
            },
            wp=wp,
        )
        self.assertEqual(row["verdict"], "landed")


class AnonymousFallback(unittest.TestCase):
    """Public repositories need no identity, so losing one is not losing sight."""

    def _gh_without_identity(self, anon_reply):
        reset_state()
        proc = mock.Mock(returncode=4, stdout="", stderr=NO_IDENTITY_STDERR)
        with mock.patch.object(audit.subprocess, "run", return_value=proc) as run:
            with mock.patch.object(
                audit, "_anon_api", side_effect=anon_reply
            ) as anon:
                result = audit.gh("repos/janszafranski/graphicartist/pulls/20")
        return result, run, anon

    def test_no_identity_falls_through_to_anonymous(self):
        result, _, anon = self._gh_without_identity(lambda path: MERGED_PR)
        self.assertEqual(result, MERGED_PR)
        anon.assert_called_once_with("repos/janszafranski/graphicartist/pulls/20")

    def test_gh_is_not_asked_twice_once_it_has_no_identity(self):
        reset_state()
        proc = mock.Mock(returncode=4, stdout="", stderr=NO_IDENTITY_STDERR)
        with mock.patch.object(audit.subprocess, "run", return_value=proc) as run:
            with mock.patch.object(audit, "_anon_api", return_value=None):
                audit.gh("repos/a/b")
                audit.gh("repos/a/c")
        self.assertEqual(run.call_count, 1)

    def test_missing_gh_binary_falls_through_too(self):
        reset_state()
        with mock.patch.object(audit.subprocess, "run", side_effect=FileNotFoundError):
            with mock.patch.object(audit, "_anon_api", return_value=MERGED_PR) as anon:
                self.assertEqual(audit.gh("repos/a/b"), MERGED_PR)
        anon.assert_called_once()

    def test_real_gh_errors_still_raise(self):
        """Only a missing identity is a reason to go anonymous."""
        reset_state()
        proc = mock.Mock(returncode=1, stdout="", stderr="gh: connection reset")
        with mock.patch.object(audit.subprocess, "run", return_value=proc):
            with self.assertRaises(audit.AuditError):
                audit.gh("repos/a/b")

    def test_a_sha_containing_404_is_not_a_missing_ref(self):
        """The old test was `"404" in stderr`, and a sha can contain 404.

        An auth failure whose message echoes the path would have been read as
        "GitHub says it is not there" — a missing-ref verdict out of an outage.
        """
        reset_state()
        proc = mock.Mock(
            returncode=1,
            stdout="",
            stderr="gh: server error for repos/a/b/commits/404abcdef0123456",
        )
        with mock.patch.object(audit.subprocess, "run", return_value=proc):
            with self.assertRaises(audit.AuditError):
                audit.gh("repos/a/b/commits/404abcdef0123456")

    def test_gh_404_is_still_a_missing_ref(self):
        reset_state()
        proc = mock.Mock(returncode=1, stdout="", stderr="gh: Not Found (HTTP 404)")
        with mock.patch.object(audit.subprocess, "run", return_value=proc):
            self.assertIsNone(audit.gh("repos/a/b/branches/gone"))

    def test_anonymous_rate_limit_is_a_failed_read(self):
        """60 requests an hour, and running out is `unreadable`, not `landed`."""
        reset_state()
        err = urllib.error.HTTPError("url", 403, "rate limited", {}, io.BytesIO(b""))
        with mock.patch.object(audit.urllib.request, "urlopen", side_effect=err):
            with self.assertRaises(audit.AuditError) as caught:
                audit._anon_api("repos/a/b")
        self.assertIn("rate limited", str(caught.exception))

    def test_anonymous_404_is_a_missing_ref(self):
        reset_state()
        err = urllib.error.HTTPError("url", 404, "Not Found", {}, io.BytesIO(b""))
        with mock.patch.object(audit.urllib.request, "urlopen", side_effect=err):
            self.assertIsNone(audit._anon_api("repos/a/b/branches/gone"))


class Provenance(unittest.TestCase):
    """An anonymous verdict is a real verdict, and says which it is."""

    def test_report_marks_an_anonymous_run(self):
        reset_state()
        row = {
            "verdict": "landed",
            "issue": "JAN-552",
            "issueId": "1",
            "type": "branch",
            "ref": "jan567-app-name-wrap",
            "head": "df3a9b173faa",
            "detail": "branch deleted on merge, PR #20",
            "reads": ["anonymous"],
            "completedAt": None,
            "claimedStatus": None,
        }
        audit.TRANSPORTS_USED.add("anonymous")
        text = audit.report([row], "JAN-552", show_landed=True)
        self.assertIn("Read anonymously throughout", text)
        self.assertIn("*(anon)*", text)

    def test_an_authenticated_run_says_nothing_about_transports(self):
        reset_state()
        audit.TRANSPORTS_USED.add("gh")
        self.assertEqual(audit._provenance(), "")

    def test_a_cached_read_keeps_its_provenance(self):
        """Caches are shared between cards; the second card is told how the
        first one's answer was obtained, rather than silently losing it."""
        reset_state()
        calls = []

        def fake_gh(path):
            calls.append(path)
            audit.note_transports(["anonymous"])
            if "/compare/" in path:
                return {"status": "behind"}
            return {"default_branch": "main"}

        with mock.patch.object(audit, "gh", side_effect=fake_gh):
            self.assertTrue(audit.is_ancestor("a/b", "c" * 40))
            audit.take_row_transports()  # a fresh row, with its own tally
            self.assertTrue(audit.is_ancestor("a/b", "c" * 40))
            self.assertEqual(audit.take_row_transports(), ["anonymous"])
        self.assertEqual(len(calls), 2)  # cached: no third read


if __name__ == "__main__":
    unittest.main(verbosity=2)

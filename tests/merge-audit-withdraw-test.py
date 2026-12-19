#!/usr/bin/env python3
"""merge-audit-withdraw-test.py — the one clearance that is a decision, and its fence.

    ctest -R merge-audit-withdraw

Every other way a row stops counting in `tools/merge-audit.py` is a measurement.
`landed` is an ancestor check; `retired` is an ancestor check on a *replacement*
the audit found on the same card. Withdrawal is neither, and does not pretend to
be: it is the board saying a branch will never land.

It exists because JAN-675 ended with three rows nothing could legitimately
clear. `jan65-rust-spike` and `jan-51/audiveris-step-timeout` were measured,
re-measured, and correctly red — live, unlanded, on no remote's default branch,
with no replacement anywhere to retire them against, in two repositories Jan
parked on 2026-12-03. The gate stayed at exit 1 on work nobody intends to do,
and the three dishonest ways out were all available: retire them against
something that never replaced them, re-type the records so the audit stops
seeing them, or archive and re-run. So the decision got a verdict of its own,
quarantined from everything the tool measures.

Which makes this suite's job the fence rather than the feature. A clearance that
needs no evidence is the archive hole of JAN-673 by another name, and the cases
below are mostly about what it must refuse:

  * `status: "archived"`, a bare `withdrawn: true`, a reason with no decider, a
    decider with no reason, an empty string in either — **all keep counting**;
  * a withdrawn row cannot carry a pass on its own, so withdrawing a card's only
    branch leaves it undetermined and never green;
  * a row that never asked to be withdrawn is not told how to withdraw itself;
  * a measurement always wins: `landed` and `retired` are not overwritten, and
    the measurement a withdrawal displaces is kept in the row and printed.

What it must do is narrower: stop a decided row from holding its card red, in
its own section of the report, naming the reason and the decider, with the
branch still described as the unmerged branch it is.

The rows are built by hand with verdicts already measured, so this touches
neither GitHub nor Paperclip. Sibling suite: `merge-audit-retire-test.py`, the
clearance that *is* checkable.

Run as:  python3 tests/merge-audit-withdraw-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

CARD = "issue-65"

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
        print(f"merge-audit-withdraw: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location("merge_audit", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def row(wp_id: str, verdict: str = "stranded", *, issue_id: str = CARD, kind: str = "branch") -> dict:
    """A verdict row as `audit_work_product` leaves it, measurement included."""
    return {
        "issue": issue_id.upper(),
        "issueId": issue_id,
        "issueStatus": "done",
        "title": "a card",
        "completedAt": "2026-12-04T12:00:00Z",
        "type": kind,
        "workProductId": wp_id,
        "claimedStatus": "ready_for_review",
        "url": None,
        "repo": "janszafranski/shakefree-mouse",
        "repoSource": "the work product metadata",
        "ref": wp_id,
        "head": "6baefcd4b9d5a0e0b2a0a64dbb3e3b0c3f5f1a22",
        "verdict": verdict,
        "detail": "branch head is not an ancestor of main",
        "reads": [],
    }


def wp(wp_id: str, *, status: str = "ready_for_review", **metadata) -> dict:
    return {"id": wp_id, "type": "branch", "status": status, "metadata": dict(metadata)}


# The decision as the board actually made it on JAN-675.
PARKED = {
    "reason": "shakefree-mouse is on Jan's out-of-scope list and has been since 2026-12-03",
    "decidedBy": "Jan",
}


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load_audit(root)

    # --- 1. The decision the board is supposed to record ------------------
    spike = row("spike")
    landed_sibling = row("fix", "landed", kind="commit")
    rows = [spike, landed_sibling]
    ma.withdraw_not_landing(
        rows,
        {"spike": wp("spike", withdrawn=dict(PARKED, decidedOn="2026-12-19")), "fix": wp("fix")},
    )
    check("a recorded decision withdraws the row", spike["verdict"], ma.WITHDRAWN)
    check(
        "...and the row says what was decided",
        "will not land: shakefree-mouse is on Jan's out-of-scope list" in spike["detail"],
        True,
    )
    check("...and who decided it", "decided by Jan" in spike["detail"], True)
    check("...and when, where the record says so", "on 2026-12-19" in spike["detail"], True)
    check(
        "...without losing the measurement it withdrew",
        "the row it withdrew read: branch head is not an ancestor of main" in spike["detail"],
        True,
    )
    check("...leaving the sibling's verdict alone", landed_sibling["verdict"], "landed")
    check("...and the card passes on the measured row", ma.exit_code(rows), ma.EXIT_LANDED)
    check("...reading as landed and not as withdrawn", ma.issue_verdict(rows), "landed")

    # The row is still in the report, in its own section, described as the
    # unmerged branch it still is. Folding it into `landed` was never on the
    # table: a reader has to be able to see which cards were cleared by a
    # decision rather than by a check.
    printed = ma.report(rows, "one card")
    check("the withdrawn row has its own section", "## Withdrawn" in printed, True)
    check("...naming the record", "branch spike" in printed, True)
    check("...and the decider", "decided by Jan" in printed, True)
    check(
        "...and saying plainly that it is not a measurement",
        "a decision and not a measurement" in printed,
        True,
    )
    check("...and it is not reported as retired", "## Retired" in printed, False)

    # --- 2. A withdrawn row cannot carry a pass on its own ----------------
    # The fence that matters most. JAN-65's spike branch is the card's *only*
    # git work product, so if a lone withdrawal exited 0, withdrawing a card's
    # last row would buy a green gate with nothing having been read at all.
    only = row("only")
    ma.withdraw_not_landing([only], {"only": wp("only", withdrawn=PARKED)})
    check("a lone withdrawal still withdraws", only["verdict"], ma.WITHDRAWN)
    check(
        "...but a card of nothing but withdrawn rows does not pass",
        ma.exit_code([only]),
        ma.EXIT_UNDETERMINED,
    )
    check(
        "...and the report counts it undetermined, not landed",
        "0 landed" in ma.report([only], "one card"),
        True,
    )

    # --- 3. A bare flag buys nothing --------------------------------------
    # `withdrawn: true` is a record clearing itself, which is the shape of claim
    # this tool disbelieves everywhere else.
    flagged = row("flagged")
    ma.withdraw_not_landing([flagged], {"flagged": wp("flagged", withdrawn=True)})
    check("a bare `withdrawn: true` withdraws nothing", flagged["verdict"], "stranded")
    check("...so the card stays stranded", ma.exit_code([flagged]), ma.EXIT_STRANDED)
    check(
        "...and the row says a flag is not a decision",
        "a bare flag is a record clearing itself" in flagged["detail"],
        True,
    )
    check(
        "...keeping the measurement in front of the note",
        flagged["detail"].startswith("branch head is not an ancestor of main"),
        True,
    )

    # --- 4. Half a decision is not a decision -----------------------------
    no_decider = row("no-decider")
    ma.withdraw_not_landing(
        [no_decider], {"no-decider": wp("no-decider", withdrawn={"reason": "parked repo"})}
    )
    check("a reason with no decider withdraws nothing", no_decider["verdict"], "stranded")
    check(
        "...and names the field that is missing",
        "missing decidedBy" in no_decider["detail"],
        True,
    )

    no_reason = row("no-reason")
    ma.withdraw_not_landing(
        [no_reason], {"no-reason": wp("no-reason", withdrawn={"decidedBy": "Jan"})}
    )
    check("a decider with no reason withdraws nothing", no_reason["verdict"], "stranded")
    check("...and names that field", "missing reason" in no_reason["detail"], True)

    neither = row("neither")
    ma.withdraw_not_landing([neither], {"neither": wp("neither", withdrawn={"decidedOn": "today"})})
    check("a withdrawal with neither field withdraws nothing", neither["verdict"], "stranded")
    check(
        "...and names both",
        "missing reason and decidedBy" in neither["detail"],
        True,
    )

    # Whitespace is not a decision either — otherwise the fence above is one
    # space wide.
    blank = row("blank")
    ma.withdraw_not_landing(
        [blank], {"blank": wp("blank", withdrawn={"reason": "  ", "decidedBy": "Jan"})}
    )
    check("an empty reason withdraws nothing", blank["verdict"], "stranded")

    # --- 5. Archiving is still not a clearance ----------------------------
    # The JAN-673 fault, re-asserted against the new route: a card that files a
    # branch away has said nothing the audit accepts, and must not be handed a
    # withdrawal it did not ask for.
    archived = row("archived")
    archived["claimedStatus"] = "archived"
    ma.withdraw_not_landing([archived], {"archived": wp("archived", status="archived")})
    check("an archived record is not withdrawn", archived["verdict"], "stranded")
    check(
        "...and is not told how to withdraw itself",
        archived["detail"],
        "branch head is not an ancestor of main",
    )

    # An ordinary red row gets no advice either. Telling every stranded row how
    # to stop being red is the invitation this verdict is fenced against.
    ordinary = row("ordinary")
    ma.withdraw_not_landing([ordinary], {"ordinary": wp("ordinary")})
    check(
        "an ordinary stranded row gains no note",
        ordinary["detail"],
        "branch head is not an ancestor of main",
    )
    check("...and keeps its verdict", ordinary["verdict"], "stranded")

    # --- 6. A measurement always wins -------------------------------------
    # Withdrawal is the weakest clearance in the tool, so it never overwrites
    # one that was checked. On a landed row it would be a downgrade that hides
    # merged work from the report; on a retired row it would swap a checkable
    # account for an unanswerable one.
    landed = row("landed-anyway", "landed")
    ma.withdraw_not_landing([landed], {"landed-anyway": wp("landed-anyway", withdrawn=PARKED)})
    check("a landed row is never withdrawn", landed["verdict"], "landed")
    check("...and gains no note", landed["detail"], "branch head is not an ancestor of main")

    retired = row("retired-already", ma.RETIRED)
    retired["detail"] = "the card retired this record"
    ma.withdraw_not_landing([retired], {"retired-already": wp("retired-already", withdrawn=PARKED)})
    check("a retired row stays retired", retired["verdict"], ma.RETIRED)
    check("...keeping the account that was checkable", retired["detail"], "the card retired this record")

    # --- 7. Every verdict a decision can reach ----------------------------
    # The three rows JAN-675 ended with were `stranded`, but the same decision
    # has to reach the other reds — JAN-20's `missing` was a real row on this
    # sweep — or a parked repository would still hold a card red through a
    # different column.
    for verdict in ("missing", "unresolved", "unknown"):
        reached = row(f"r-{verdict}", verdict)
        ma.withdraw_not_landing([reached], {f"r-{verdict}": wp(f"r-{verdict}", withdrawn=PARKED)})
        check(f"a `{verdict}` row can be withdrawn", reached["verdict"], ma.WITHDRAWN)

    # --- 8. Withdrawal and retirement coexist on one card -----------------
    # JAN-223's real shape: a snapshot retired against the split that landed, a
    # parked branch withdrawn, and a landed branch holding the card up.
    snapshot, split = row("snapshot"), row("split", "landed")
    parked, master = row("parked"), row("master", "landed")
    rows = [snapshot, split, parked, master]
    wps = {
        "snapshot": wp("snapshot", doNotLand=True, supersededBy="split"),
        "split": wp("split"),
        "parked": wp("parked", withdrawn=PARKED),
        "master": wp("master"),
    }
    ma.retire_superseded(rows, wps)
    ma.withdraw_not_landing(rows, wps)
    check("retirement still fires beside a withdrawal", snapshot["verdict"], ma.RETIRED)
    check("...and the withdrawal beside it", parked["verdict"], ma.WITHDRAWN)
    check("...and the card passes on what landed", ma.exit_code(rows), ma.EXIT_LANDED)
    both = ma.report(rows, "one card")
    check("...with both sections printed", "## Retired" in both and "## Withdrawn" in both, True)
    check("...and the two kept apart", both.index("## Retired") < both.index("## Withdrawn"), True)

    # --- 9. The verdict is ranked, not special-cased ----------------------
    check("`withdrawn` does not vote", ma.WITHDRAWN in ma.NON_VOTING, True)
    check("...and is not read as stranded", ma.WITHDRAWN in ma.BAD, False)
    check("...nor as undetermined", ma.WITHDRAWN in ma.ODD, False)
    check("...and is ranked below `landed`", ma.PRECEDENCE.index(ma.WITHDRAWN) > ma.PRECEDENCE.index("landed"), True)

    if failures:
        print(f"merge-audit-withdraw: {passed} passed, {len(failures)} FAILED", file=sys.stderr)
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nWithdrawal is the only clearance in merge-audit.py that rests on a "
            "decision rather than on a measurement, so a fault here is a fault in "
            "the fence around it. If a case from sections 3-6 failed, a record can "
            "now clear itself — archive, flag, or half-fill a decision, re-run the "
            "gate, close the card — which is the JAN-673 hole reopened on the one "
            "route that was built knowing about it, and makes running this tool "
            "worse than not running it. Section 2 is the same fault by another "
            "route: a card whose only row is withdrawn has been read by nobody and "
            "must not exit 0. If section 1 or 8 failed, the opposite: a decision "
            "the board did record cannot reach the audit, and the three rows "
            "JAN-675 ended with hold their cards red for ever on work nobody "
            "intends to do.",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-withdraw: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

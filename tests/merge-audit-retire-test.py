#!/usr/bin/env python3
"""merge-audit-retire-test.py — what retires a row, and what must never retire one.

    ctest -R merge-audit-retire

`tools/merge-audit.py` disbelieves a work product's own `status` on principle:
`status: "merged"` on a head that is not an ancestor is the exact lie the audit
was written to catch. `status: "archived"` is the same kind of claim, so a card
that archives a superseded branch gets no verdict change from it — the branch is
still read, still found not to be an ancestor, and still reported stranded. On
2026-12-15 that made JAN-590 permanently red on its own gate, and the report
said nothing about which half of the chain was missing (JAN-673).

What does retire a row is a *checked* replacement: `metadata.doNotLand` naming a
`metadata.supersededBy` that is a work product on the same card whose own
measured verdict is `landed` (JAN-630). That mechanism is what these cases pin,
from both sides:

  * it fires, and the retired row stops voting — but cannot carry a pass alone;
  * it does not fire when the named replacement has not landed, when nothing is
    named, when the named replacement belongs to another card, or when the
    record is merely archived. **These are the cases that matter most.**
    Skipping a row because it is archived is also precisely how a genuinely
    stranded card could be made to report clean — archive the record, re-run the
    gate, close the card — on the population most likely to be tidied that way:
    JAN-559 found 22 `done` cards whose work had never reached the default
    branch. A fix that made the audit skip archived rows would be worse than not
    running the audit at all, so every such case here asserts the row *keeps*
    counting.

The rows are built by hand with verdicts already measured, so this touches
neither GitHub nor Paperclip: whether a record retires another is decided from
the two records and nothing else. The live end-to-end check is
`tools/merge-audit.py --issue JAN-590`, whose archived `jan590-merge-audit-
unreadable` branch is the shape case 1 is modelled on, and which needs
credentials this suite does not have.

Run as:  python3 tests/merge-audit-retire-test.py <repository root>
"""

from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

CARD = "issue-590"
OTHER_CARD = "issue-630"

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
        print(f"merge-audit-retire: {path} is missing", file=sys.stderr)
        raise SystemExit(1)
    spec = importlib.util.spec_from_file_location("merge_audit", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def row(wp_id: str, verdict: str, *, issue_id: str = CARD, kind: str = "branch") -> dict:
    """A verdict row as `audit_work_product` leaves it, measurement included."""
    return {
        "issue": issue_id.upper(),
        "issueId": issue_id,
        "issueStatus": "done",
        "title": "a card",
        "completedAt": "2026-12-15T17:00:00Z",
        "type": kind,
        "workProductId": wp_id,
        "claimedStatus": "archived",
        "url": None,
        "repo": "janszafranski/pagedesigner",
        "repoSource": "the work product URL",
        "ref": wp_id,
        "head": "284478dbd33f186590f2c7f22aad6d139afee7ee",
        "verdict": verdict,
        "detail": "branch head is not an ancestor of main",
        "reads": [],
    }


def wp(wp_id: str, *, status: str = "archived", **metadata) -> dict:
    return {"id": wp_id, "type": "branch", "status": status, "metadata": dict(metadata)}


def main(argv: list[str]) -> int:
    root = Path(argv[0] if argv else ".").resolve()
    ma = load_audit(root)

    # --- 1. The chain the card is supposed to record ----------------------
    # JAN-590's own shape: an archived branch marked `doNotLand`, naming the
    # pull request that replaced it, and that pull request measured `landed`.
    dead, replacement = row("dead", "stranded"), row("pr", "landed", kind="pull_request")
    rows = [dead, replacement]
    ma.retire_superseded(
        rows,
        {
            "dead": wp("dead", doNotLand=True, supersededBy="pr"),
            "pr": wp("pr", status="merged"),
        },
    )
    check("a checked replacement retires the record it replaced", dead["verdict"], ma.RETIRED)
    check("...and the replacement keeps its own verdict", replacement["verdict"], "landed")
    check(
        "...and the row says what retired it",
        "named work product pr as its replacement, which is landed" in dead["detail"],
        True,
    )
    check(
        "...without losing the measurement it had before",
        "before retirement this row read: branch head is not an ancestor" in dead["detail"],
        True,
    )
    check("...and the card passes on the replacement", ma.exit_code(rows), ma.EXIT_LANDED)
    check("...reading as landed, not as retired", ma.issue_verdict(rows), "landed")

    # The retired row is still in the report. Suppressing it was never on the
    # table: a reader has to be able to see which cards lean on a retirement.
    printed = ma.report(rows, "one card")
    check("the retired row stays in the report", "## Retired" in printed, True)
    check("...naming the record itself", "branch dead" in printed, True)

    # --- 2. Archiving alone retires nothing -------------------------------
    # The gaming case, and the one that must keep failing. `status: "archived"`
    # is a claim a record makes about itself, and this tool does not take those.
    lone = row("lone", "stranded")
    ma.retire_superseded([lone], {"lone": wp("lone")})
    check("an archived record with no chain keeps counting", lone["verdict"], "stranded")
    check("...and the card is still stranded", ma.exit_code([lone]), ma.EXIT_STRANDED)
    check(
        "...and the row says which half of the chain is missing",
        "no `metadata.doNotLand`" in lone["detail"],
        True,
    )

    # --- 3. `doNotLand` with nothing to point at --------------------------
    unnamed = row("unnamed", "stranded")
    ma.retire_superseded([unnamed], {"unnamed": wp("unnamed", doNotLand=True)})
    check("`doNotLand` naming no replacement retires nothing", unnamed["verdict"], "stranded")
    check(
        "...and says a retirement needs something to point at",
        "no `metadata.supersededBy`" in unnamed["detail"],
        True,
    )

    # --- 4. A replacement that has not landed -----------------------------
    # The common honest case — the successor is still in review — and the one
    # an archived-rows filter would have turned into a false pass.
    waiting, in_review = row("waiting", "stranded"), row("open-pr", "stranded", kind="pull_request")
    rows = [waiting, in_review]
    ma.retire_superseded(
        rows,
        {
            "waiting": wp("waiting", doNotLand=True, supersededBy="open-pr"),
            "open-pr": wp("open-pr", status="open"),
        },
    )
    check("an unlanded replacement retires nothing", waiting["verdict"], "stranded")
    check("...so the card stays stranded", ma.exit_code(rows), ma.EXIT_STRANDED)
    check(
        "...and the row says the retirement is not earned",
        "is not earned yet" in waiting["detail"],
        True,
    )
    check(
        "...naming the replacement's measured verdict",
        "whose own measured verdict is `stranded`" in waiting["detail"],
        True,
    )

    # --- 5. A replacement on another card ---------------------------------
    # Cross-card retirement would let any landed work anywhere on the board
    # vouch for any abandoned branch, so `supersededBy` is only honoured when
    # the replacement is a row on the same card.
    borrowed = row("borrowed", "stranded")
    elsewhere = row("far", "landed", issue_id=OTHER_CARD, kind="pull_request")
    ma.retire_superseded(
        [borrowed, elsewhere],
        {
            "borrowed": wp("borrowed", doNotLand=True, supersededBy="far"),
            "far": wp("far", status="merged"),
        },
    )
    check("a replacement on another card retires nothing", borrowed["verdict"], "stranded")
    check(
        "...and says the replacement must be on this card",
        "not a git work product on this card" in borrowed["detail"],
        True,
    )

    # --- 6. A replacement that is not a work product at all ---------------
    dangling = row("dangling", "stranded")
    ma.retire_superseded(
        [dangling], {"dangling": wp("dangling", doNotLand=True, supersededBy="nothing-here")}
    )
    check("a `supersededBy` pointing at nothing retires nothing", dangling["verdict"], "stranded")

    # --- 7. Retired rows cannot carry a pass on their own -----------------
    # Retirement is legitimate only because a landing sibling vouched for it.
    # A set with nothing left but retired rows is a record contradicting
    # itself, and `0` would be the one answer it must not give — because that
    # is what archiving a card's only branch would otherwise buy.
    only = row("only", "stranded")
    only["verdict"] = ma.RETIRED
    check("a card of nothing but retired rows does not pass", ma.exit_code([only]), ma.EXIT_UNDETERMINED)
    check(
        "...and the report counts it undetermined, not landed",
        "1 landed" not in ma.report([only], "one card"),
        True,
    )

    # --- 8. No advice where none applies ----------------------------------
    # A row the card never set aside is an ordinary stranded row, and telling
    # its reader about `doNotLand` would be inviting exactly the tidy-up this
    # suite exists to refuse.
    ordinary = row("ordinary", "stranded")
    ordinary["claimedStatus"] = "merged"
    ma.retire_superseded([ordinary], {"ordinary": wp("ordinary", status="merged")})
    check("an ordinary stranded row is not told how to retire itself", ordinary["detail"],
          "branch head is not an ancestor of main")

    # A landed row is never annotated either, however the card has it filed.
    landed_but_archived = row("tidy", "landed")
    ma.retire_superseded([landed_but_archived], {"tidy": wp("tidy", doNotLand=True)})
    check("a landed row keeps its verdict", landed_but_archived["verdict"], "landed")
    check("...and gains no note", "note:" in landed_but_archived["detail"], False)

    # --- 9. The spellings a card actually uses ----------------------------
    # The board writes `notForMerge` beside `doNotLand` on the same records, so
    # a row carrying only that is still a set-aside one and still gets told
    # what is missing — it must not read as an ordinary stranded row with no
    # remedy, which is the JAN-673 complaint.
    other_spelling = row("spelt", "stranded")
    other_spelling["claimedStatus"] = "open"
    ma.retire_superseded([other_spelling], {"spelt": wp("spelt", status="open", notForMerge=True)})
    check("`notForMerge` also marks a record as set aside", "note:" in other_spelling["detail"], True)
    check("...and it still counts against the card", other_spelling["verdict"], "stranded")
    check("set_aside reads the status", ma.set_aside(wp("x")), True)
    check("...and does not invent one", ma.set_aside(wp("x", status="merged")), False)

    if failures:
        print(f"merge-audit-retire: {passed} passed, {len(failures)} FAILED", file=sys.stderr)
        for failure in failures:
            print(f"  FAIL: {failure}", file=sys.stderr)
        print(
            "\nmerge-audit.py retires a work product on the wrong grounds. If a "
            "case from section 1 failed, a card that correctly recorded its "
            "replacement chain is still reported stranded and can never pass its "
            "own gate (JAN-673). If any case from sections 2-6 failed, the fault "
            "is the far worse one: the audit is setting a row aside on a record's "
            "own say-so, so a genuinely stranded card can be made to report clean "
            "by archiving the record — which is how the 22 unlanded `done` cards "
            "of JAN-559 would be tidied away rather than landed, and would make "
            "running this tool worse than not running it. Section 7 is the same "
            "fault by another route: a card whose only row is retired has nothing "
            "vouching for it and must not exit 0.",
            file=sys.stderr,
        )
        return 1

    print(f"merge-audit-retire: {passed} passed, 0 failed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

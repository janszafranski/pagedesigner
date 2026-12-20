#!/usr/bin/env python3
"""Who walked past the required check on `main`, and when — mechanised.

    GET /repos/{owner}/{repo}/rulesets/rule-suites
        ?ref=refs/heads/main&rule_suite_result=bypass

Twelve pull requests were merged over a red required check and nobody noticed
for days (JAN-841). The reason nobody could notice is that the gate was classic
branch protection, where a bypass is printed to the pusher's stderr and kept
nowhere: measured on 20 December 2026, after those twelve merges, there was no
server-side record of a single one. On that evidence Jan swapped all three
repositories onto rulesets (JAN-863), because a ruleset bypass *is* recorded.

This reads that record. It is the half of JAN-876 that makes the swap worth
having: a record nobody queries is the same silence in a different place.

    bypass-sweep.py                     all three repos, everything on record
    bypass-sweep.py --since 2026-12-20  only pushes at or after that instant
    bypass-sweep.py --markdown          a table to paste into the board sweep
    bypass-sweep.py --result pass       the evaluations that did *not* bypass

Exit status is the answer, so this works as a sweep step:

    0   every repository was read and none has a bypass on record
    1   a check that had actually run was overridden — the serious one
    2   the sweep could not run, so nothing was read and nothing is proven
    3   bypass rows exist, but every one is a check that had not run yet

`1` is not a failure and not an accusation. Jan bypassing his own gate
deliberately is allowed, and the agents push as him; the point of the row is
that it exists at all, where before there was nothing to find. What `1` asks
for is that the row reaches the board, not that somebody is in trouble.

`3` is the distinction that keeps this worth reading, and it was not obvious
until the sweep produced its first real rows. **A required status check cannot
have run on a commit that does not exist yet, so every direct push to `main`
is a bypass row by construction** — and one such push is mandated, since
JAN-715 requires the committed guide refresh to be a single-parent commit on
`main` rather than a pull request. Grading that identically to a merge over a
red run would put a benign row in front of the reader every day, and a report
that cries wolf daily is skimmed. Being skimmed is precisely how JAN-841's
twelve merges went unnoticed. So `3` still reports every row, in full, and
says what it is. Report `3`, but do not chase it.

`2` matters more than it looks. The rule-suites endpoint needs admin on the
repository, so an unauthenticated run gets 404 — indistinguishable, to a
careless reader, from "no bypasses". A sweep that passes vacuously is not a
sweep (the lesson JAN-635 cost `merge-audit.py`), so a repository that could
not be read is never counted as clean: it is named, and the exit is `2`.

`--result` exists so that the row-printing half of this tool can be exercised
against real data. A bypass cannot be manufactured to test with — doing so is
the act the sweep is here to catch — so with nothing yet on record the default
run only ever proves the empty path. `--result pass` reads the same rows for
the same three repositories through the same code and prints them, which is
the nearest honest substitute. It is a diagnostic read, not a sweep: the exit
status still means what it says above, so a `pass` run exits `1`.

Baseline, measured 20 December 2026 immediately after the swap: `[]` on all
three repositories. Any row this prints was recorded after that.
"""

import argparse
import json
import re
import subprocess
import sys

# The three repositories JAN-863 swapped, with the ruleset that now holds
# `main` and the context it requires. The ruleset id is printed for the
# operator's benefit; the sweep queries by repository, because rule-suites is
# a repository-scoped endpoint and reading it per-ruleset would miss a bypass
# of a *second* ruleset somebody adds later.
REPOS = (
    ("janszafranski/just-a-collection-of-apps", 30041142, "tools/check-all.py"),
    ("janszafranski/graphicartist", 30041155, "app/tests/tst_shell"),
    ("janszafranski/pagedesigner", 30041157, "app/tests/tst_window"),
)

# `gh: Not Found (HTTP 404)` here means "you are not an admin of this
# repository", not "this repository has no bypasses" — the endpoint is
# admin-only. Treated as unreadable rather than empty, which is the whole of
# the difference between exit 2 and a false exit 0.
_GH_ABSENT = re.compile(r"\bHTTP (?:401|403|404)\b|gh: Not Found")


class Unreadable(Exception):
    """A repository could not be read. Never a verdict about its contents."""


def gh(path):
    """One authenticated REST read, or Unreadable. Never None-for-absent.

    Deliberately simpler than merge-audit.py's transport: there is no
    anonymous fallback, because anonymous cannot see rule suites at all and a
    fallback that returns 404 for every row would manufacture a clean sweep.
    """
    try:
        proc = subprocess.run(
            ["gh", "api", "-H", "Accept: application/vnd.github+json", path],
            capture_output=True, text=True, timeout=120,
        )
    except FileNotFoundError:
        raise Unreadable("no `gh` on PATH") from None
    except (OSError, subprocess.SubprocessError) as exc:
        raise Unreadable(f"gh api {path} -> {exc}") from exc
    if proc.returncode == 0:
        return json.loads(proc.stdout) if proc.stdout.strip() else None
    stderr = " ".join(proc.stderr.split())
    if _GH_ABSENT.search(stderr):
        raise Unreadable(
            f"gh api {path} -> {stderr[:200]} "
            "(rule-suites needs admin on the repository)"
        )
    raise Unreadable(f"gh api {path} -> {stderr[:200]}")


def landed_on(repo, sha):
    """Where `sha` ended up: the pull request if there is one, else the branch.

    A bypass row carries `ref` and `after_sha` and nothing about the pull
    request, so the thing an operator actually wants — "which PR went in over
    a red check" — has to be resolved separately. A direct push to `main` has
    no pull request, and that is a legitimate answer, not a gap.
    """
    try:
        pulls = gh(f"/repos/{repo}/commits/{sha}/pulls") or []
    except Unreadable:
        pulls = []
    where = ", ".join(
        f"#{p['number']} {p.get('head', {}).get('ref', '?')}" for p in pulls
    ) or "direct push"
    on_main = reachable_from_default(repo, sha)
    if on_main is None:
        return f"{where} (could not check whether it is on the branch)"
    if not on_main:
        return f"{where}, NOT on the branch -- the push did not land"
    return where


def rules_matching(repo, suite_id, result):
    """Which rules did not pass, from the suite's per-rule detail, with reasons.

    The list row says only `result: bypass` for the suite as a whole. Which
    rule was walked past is the difference between "merged over a red check"
    and "force-pushed over history", and only the detail read knows.

    **The per-rule result of a bypassed rule is `fail`, not `bypass`.** Only
    the suite says `bypass`. Selecting evaluations whose result equalled the
    suite's reported every bypass as `?` -- measured against suite 5967583106
    on 20 December 2026, the first real row this sweep ever produced. So the
    selection is "did not pass", which is what is actually being asked.

    `details` comes back too, because it carries the distinction the whole
    report turns on -- see `is_merely_unrun`.
    """
    try:
        suite = gh(f"/repos/{repo}/rulesets/rule-suites/{suite_id}") or {}
    except Unreadable:
        return []
    out = []
    for ev in suite.get("rule_evaluations") or []:
        if ev.get("result") == "pass":
            continue
        out.append({
            "rule_type": ev.get("rule_type", "?"),
            "result": ev.get("result", "?"),
            "details": ev.get("details", ""),
        })
    return sorted(out, key=lambda e: e["rule_type"])


# "Required status check "x" is expected." -- the check never ran, because the
# commit did not exist until this push. Distinct from a check that ran and was
# red, which is the thing JAN-841 was about.
_EXPECTED = re.compile(r"Required status check .* is expected", re.IGNORECASE)


def is_merely_unrun(rules):
    """True when the only thing bypassed was a check that had not run yet.

    This is the difference between a daily false alarm and a usable sweep. A
    required status check cannot have run on a commit that does not exist yet,
    so **every direct push to `main` is a bypass row by construction** -- and
    one of those is mandated: JAN-715 requires the committed guide refresh to
    be a single-parent commit on `main` rather than a pull request, so it can
    never be anything else. Reporting that identically to a merge over a red
    run would train the reader to skim the report, which is how JAN-841's
    twelve merges went unnoticed in the first place. Measured on the two rows
    of 20 December 2026: both read `Required status check "tools/check-all.py"
    is expected`, i.e. nothing was overridden, only unrun.

    A red check that was then bypassed says something else in `details`, so it
    does not match here and is reported at full weight.
    """
    return bool(rules) and all(
        r["rule_type"] == "required_status_checks" and _EXPECTED.search(r["details"])
        for r in rules
    )


def reachable_from_default(repo, sha):
    """Is `sha` actually on the default branch now?

    A rule-suite row is an *evaluated push*, not necessarily a push that
    landed. Measured 20 December 2026: suite 5967583106 recorded
    `76c6173ba -> 438128934` as a bypass, and `438128934` is on no ref at all
    -- the ref update lost a race with pull request #129's merge and was
    refused after the ruleset had already been evaluated and logged. A report
    that called that "a direct push to main" would send its reader looking for
    a commit that was never there.
    """
    try:
        cmp = gh(f"/repos/{repo}/compare/{sha}...HEAD")
    except Unreadable:
        return None
    # base=sha, head=default: "ahead" or "identical" means sha is an ancestor.
    return (cmp or {}).get("status") in ("ahead", "identical")


def sweep(since, result="bypass"):
    """(rows, unreadable) across all three repositories."""
    rows, unreadable = [], []
    for repo, ruleset_id, context in REPOS:
        path = (
            f"/repos/{repo}/rulesets/rule-suites"
            f"?ref=refs/heads/main&rule_suite_result={result}&per_page=100"
        )
        try:
            suites = gh(path) or []
        except Unreadable as exc:
            unreadable.append((repo, str(exc)))
            continue
        for s in suites:
            pushed_at = s.get("pushed_at") or ""
            if since and pushed_at < since:
                continue
            rules = rules_matching(repo, s.get("id"), result)
            rows.append({
                "repo": repo,
                "ruleset": ruleset_id,
                "required_context": context,
                "suite_id": s.get("id"),
                "actor": s.get("actor_name") or "?",
                "pushed_at": pushed_at,
                "ref": s.get("ref") or "",
                "after_sha": s.get("after_sha") or "",
                "result": s.get("result") or result,
                "rules_bypassed": rules,
                "merely_unrun": is_merely_unrun(rules),
                "landed_on": landed_on(repo, s.get("after_sha") or ""),
            })
    rows.sort(key=lambda r: (r["pushed_at"], r["repo"]))
    return rows, unreadable


def rules_summary(row):
    """The rules not passed, and whether that amounts to anything."""
    if not row["rules_bypassed"]:
        return "?"
    names = ", ".join(sorted({r["rule_type"] for r in row["rules_bypassed"]}))
    return f"{names} (not run yet)" if row["merely_unrun"] else names


def as_markdown(rows, unreadable, since, result):
    out = [f"### Required-check `{result}` rows on `main`", ""]
    out.append(
        f"`rulesets/rule-suites?rule_suite_result={result}`, "
        f"{'everything on record' if not since else 'since ' + since}."
    )
    out.append("")
    if rows:
        out.append(f"| repo | actor | pushed_at | sha | landed on | rules not passed |")
        out.append("| --- | --- | --- | --- | --- | --- |")
        for r in rows:
            out.append(
                f"| {r['repo'].split('/')[-1]} | {r['actor']} | {r['pushed_at']} "
                f"| `{r['after_sha'][:9]}` | {r['landed_on']} "
                f"| {rules_summary(r)} |"
            )
        graded = [r for r in rows if not r["merely_unrun"]]
        out.append("")
        if graded:
            out.append(
                f"**{len(graded)} of {len(rows)} overrode a check that had "
                "actually run.** Those are the ones worth a second look."
            )
        else:
            out.append(
                "Every row above is a check that had *not run yet*, not one "
                "that was overridden: a required status check cannot run on a "
                "commit that does not exist, so every direct push to the "
                "branch is a bypass row by construction. Nothing here was "
                "merged over a red run."
            )
    elif len(unreadable) == len(REPOS):
        out.append(
            "**Nothing was read**, so nothing is known either way — see below."
        )
    else:
        out.append(
            f"No `{result}` row is on record for the "
            f"{len(REPOS) - len(unreadable)} of {len(REPOS)} repositories read."
            if unreadable else
            f"No `{result}` row is on record for any of the three repositories."
        )
    if unreadable:
        out.append("")
        out.append("**Not read, so not proven clean:**")
        out.extend(f"- {repo} — {why}" for repo, why in unreadable)
    return "\n".join(out)


def as_text(rows, unreadable, since, result):
    out = [
        f"Required-check `{result}` rows on `main` -- "
        f"{'all on record' if not since else 'since ' + since}",
        "",
    ]
    for r in rows:
        out.append(f"  {r['pushed_at']}  {r['repo']}")
        out.append(f"      actor      {r['actor']}")
        out.append(f"      ref        {r['ref']}  {r['after_sha'][:9]}")
        out.append(f"      landed on  {r['landed_on']}")
        out.append(
            f"      not passed {rules_summary(r)}"
            f"   (ruleset {r['ruleset']}, requires {r['required_context']})"
        )
        for rule in r["rules_bypassed"]:
            if rule["details"]:
                out.append(f"                 {rule['details']}")
        out.append(f"      detail     /repos/{r['repo']}/rulesets/"
                   f"rule-suites/{r['suite_id']}")
        out.append("")
    if not rows:
        out.append("  nothing was read -- see below"
                   if len(unreadable) == len(REPOS) else
                   f"  none on record in the {len(REPOS) - len(unreadable)} "
                   f"of {len(REPOS)} repositories read"
                   if unreadable else "  none on record")
        out.append("")
    if unreadable:
        out.append("NOT READ, so not proven clean:")
        out.extend(f"  {repo}\n      {why}" for repo, why in unreadable)
        out.append("")
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--since", default="",
                    help="ISO instant; drop rows pushed before it "
                         "(e.g. 2026-12-20, or 2026-12-20T10:24:00Z)")
    ap.add_argument("--markdown", action="store_true",
                    help="emit a table for a board comment")
    ap.add_argument("--json", action="store_true",
                    help="emit the rows verbatim, for another tool")
    ap.add_argument("--result", default="bypass",
                    choices=("bypass", "pass", "fail", "all"),
                    help="diagnostic: read a different rule-suite result "
                         "through the same code (default: bypass)")
    args = ap.parse_args()

    rows, unreadable = sweep(args.since, args.result)

    if args.json:
        json.dump({"since": args.since, "result": args.result, "rows": rows,
                   "unreadable": [{"repo": r, "why": w} for r, w in unreadable]},
                  sys.stdout, indent=2)
        print()
    elif args.markdown:
        print(as_markdown(rows, unreadable, args.since, args.result))
    else:
        print(as_text(rows, unreadable, args.since, args.result))

    if unreadable:
        # Even with rows found: a partial read cannot say how many there are.
        return 2
    if not rows:
        return 0
    return 3 if all(r["merely_unrun"] for r in rows) else 1


if __name__ == "__main__":
    sys.exit(main())

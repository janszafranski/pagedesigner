#pragma once

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QtGlobal>

/** The guard over the Serif corpus that `tst_ppp` and `tst_ppack` resolve at
 *  run time (JAN-838).
 *
 *  Neither the `serif-linux` reader nor Jan's archive is in this repository,
 *  so both suites look for them when they start and used to `QSKIP` every
 *  case they could not reach. `ctest` then reported `Passed` and exited 0 —
 *  measured on `3e91ee1`, the same two binaries on the same commit are
 *  `11 passed, 0 skipped` and `15 passed, 0 skipped` with the corpus in
 *  reach, and `5 passed, 6 skipped` and `3 passed, 12 skipped` under a
 *  harness that rewrites `HOME`. **Eighteen of twenty-six cases did not run
 *  and the suite called it a pass**, one of them `everyEmbeddedPictureOf-
 *  TheFixtureDraws`, which is JAN-483's own regression test. The 0.19s
 *  against 0.90s was the only hint, and nobody reads test durations.
 *
 *  That is the failure mode `CLAUDE.md` exists for: the run does not refuse,
 *  it *fabricates evidence*. There an unfit machine turns a 2.7s case into a
 *  312s timeout that reads as a theme regression; here an unreachable corpus
 *  turns eighteen untested cases into a green tick. `tst_ppp.cpp` already said
 *  so in a comment, and a comment cannot fail a build.
 *
 *  So an unreachable corpus **fails `initTestCase()`**, which fails the whole
 *  binary and so `ctest`. Whoever genuinely does not have the corpus says so
 *  once with `PAGEDESIGNER_ALLOW_SKIPPED_CORPUS=1`, and then gets the old
 *  skipping behaviour with a banner naming what is missing — an opt-out that
 *  has to be typed, rather than a default that nobody sees.
 *
 *  docs/FORMATS.md §4.5 is the record of how to point a run at the corpus.
 */
namespace SerifCorpus {

/** Where the `serif-linux` reader is looked for, in the order the helpers
 *  themselves search (docs/FORMATS.md §4.1), with one addition:
 *  `PAGEDESIGNER_SERIF_LINUX_DIR` is where `cmake` found it when this build
 *  tree was configured, which is the real `$HOME` rather than the one the run
 *  happens to have. Without it every agent run lands in the trap above and
 *  has to be rescued by hand; with it a guarded build of Jan's tree reaches
 *  the corpus whatever the harness does to the environment.
 *
 *  It is a *candidate* and not an answer: a stale or wrong path simply fails
 *  the `QFileInfo::exists()` the caller makes of it, and then the guard below
 *  fires exactly as it would have. The environment variable still comes
 *  first, so a run can always be pointed somewhere else. */
inline QStringList readerRoots()
{
    return {qEnvironmentVariable("PAGEDESIGNER_SERIF_LINUX"),
            QStringLiteral(PAGEDESIGNER_SERIF_LINUX_DIR),
            QDir::homePath() + QStringLiteral("/Documents/Development/serif-linux"),
            QStringLiteral("/usr/share/pagedesigner/serif-linux")};
}

/** Names @a root as *the* `serif-linux` for the rest of this run.
 *
 *  Both suites read through helper processes, and a helper makes the search in
 *  `readerRoots()` for itself — but out of the environment it is given, which
 *  is the one with the rewritten `$HOME` and without the configure-time path.
 *  So a test that found the reader somewhere the helper will not look has to
 *  say where, exactly as `tst_ppp` already does for `SERIF_THEME_ASSETS`:
 *  naming the root that was found is what keeps the pair from depending on
 *  *which* of the places it came from. */
inline void useReader(const QString &root)
{
    if (!root.isEmpty())
        qputenv("PAGEDESIGNER_SERIF_LINUX", root.toUtf8());
}

/** Jan's own archive of Serif discs and documents. Under `$HOME` and nowhere
 *  else, deliberately: `Packs::packRoots()` expands `~/serif-archive` from
 *  `QDir::homePath()` and there is no environment variable that moves it, so a
 *  configure-time path here would let the guard below pass on an archive the
 *  code under test still cannot see — a false *failure* in place of a false
 *  pass. A run under a rewritten `$HOME` has to be given the real one. */
inline QStringList archiveRoots()
{
    return {QDir::homePath() + QStringLiteral("/serif-archive")};
}

/** The first of @a roots that holds every one of @a relativePaths, or an empty
 *  string. All of them, because a root can be a checkout too old for what a
 *  test needs rather than no checkout at all, and the next root may be the
 *  one that has it. */
inline QString rootHolding(const QStringList &roots, const QStringList &relativePaths)
{
    for (const QString &root : roots) {
        if (root.isEmpty())
            continue;
        bool complete = true;
        for (const QString &relative : relativePaths)
            complete = complete && QFileInfo::exists(root + QLatin1Char('/') + relative);
        if (complete)
            return root;
    }
    return {};
}

/** @a relativePath under the first of @a roots that holds it, or an empty
 *  string. */
inline QString filePath(const QStringList &roots, const QString &relativePath)
{
    const QString root = rootHolding(roots, {relativePath});
    return root.isEmpty() ? QString() : root + QLatin1Char('/') + relativePath;
}

/** Whether this run has been told that it may report a pass with corpus-
 *  dependent cases skipped. Any value but `0` and the empty string, because
 *  the point is that somebody typed it. */
inline bool skippedCorpusIsAllowed()
{
    const QString value = qEnvironmentVariable("PAGEDESIGNER_ALLOW_SKIPPED_CORPUS");
    return !value.isEmpty() && value != QStringLiteral("0");
}

/** The verdict on a run of @a suite, from the parts of the corpus it could not
 *  reach: @a required, which it must have, and @a announced, which it may
 *  legitimately not have. Each entry is one part, phrased as what it is and how
 *  many cases go without it.
 *
 *  The split is between the two things these suites need, and it is the whole
 *  judgement in this file:
 *
 *  * The **reader** is required. It is a checkout of Jan's `serif-linux`
 *    rather than private media, it is what sixteen of the eighteen skipped
 *    cases needed — including `everyEmbeddedPictureOfTheFixtureDraws`, which
 *    guards JAN-483 — and `PAGEDESIGNER_SERIF_LINUX_DIR` now reaches it
 *    without anyone typing anything, so requiring it costs a correctly
 *    configured tree nothing.
 *
 *  * **Jan's archive** is announced. `Packs::packRoots()` expands
 *    `~/serif-archive` from `QDir::homePath()`, so a run under a rewritten
 *    `$HOME` cannot reach it however this file is written, and the repository
 *    says throughout that it is on "every machine but Jan's". Making it fatal
 *    would mean the opt-out below is required on every agent run — and an
 *    opt-out that is always required is a default that nobody reads, which is
 *    the fault this guard exists to fix rather than a cure for it. So those
 *    two cases still skip, and the run says so in as many words.
 *
 *  Returns empty when the run may proceed: nothing was required and missing,
 *  or the opt-out is set — in which case the same text is printed as a warning,
 *  so a skipping run still says out loud what it did not test. Otherwise the
 *  message `initTestCase()` has to fail with.
 *
 *  Call it from `initTestCase()` and nowhere else: a failure there fails every
 *  case in the binary, which is the whole point — an unreachable corpus must
 *  not be a thing a reader of the output has to notice. */
inline QByteArray verdict(const char *suite, const QStringList &required,
                          const QStringList &announced = {})
{
    if (required.isEmpty() && announced.isEmpty())
        return {};

    QString text = QStringLiteral("%1 could not reach all of the Serif corpus it reads "
                                  "(JAN-838):")
                       .arg(QLatin1String(suite));
    for (const QString &one : required + announced)
        text += QStringLiteral("\n  - ") + one;
    if (!required.isEmpty())
        text += QStringLiteral(
            "\nPoint the run at the reader with PAGEDESIGNER_SERIF_LINUX=/path/to/serif-linux, "
            "or re-run `cmake -S . -B build` on a machine where it is in reach so that the "
            "path is built in. If this machine genuinely does not have the corpus, say so "
            "with PAGEDESIGNER_ALLOW_SKIPPED_CORPUS=1 and these cases will skip as they used "
            "to.");
    text += QStringLiteral("\ndocs/FORMATS.md §4.5 is the record of all of this.");

    if (required.isEmpty() || skippedCorpusIsAllowed()) {
        // Printed as one block rather than left to the skip messages: those
        // arrive one per case, in the middle of a log with twenty other suites
        // in it, and the measurement on this is that nobody reads them.
        const QString lead =
            required.isEmpty()
                ? QStringLiteral("\n*** The cases below will skip. This run still reports a "
                                 "pass; everything it does not name was tested.\n")
                : QStringLiteral("\n*** PAGEDESIGNER_ALLOW_SKIPPED_CORPUS is set, so the cases "
                                 "below will skip and this run will report a pass.\n");
        qWarning("%s", qPrintable(lead + text));
        return {};
    }
    return text.toUtf8();
}

} // namespace SerifCorpus

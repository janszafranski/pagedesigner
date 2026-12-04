#pragma once

#include <QString>
#include <QStringList>

// Check for Updates — docs/CARRY-OVER.md §1's "Self-update from GitHub".
//
// The Python PAGEdesigner is one `.py` file, so updating it is downloading that
// file: `check_updates()` fetches `apps/pagecreator/pagecreator.py` from
// `janszafranski/just-a-collection-of-apps` and writes it over itself. This
// application is a compiled binary and cannot do that, and pretending to would
// be worse than not offering it.
//
// So the **mechanism carries over and the source changes**, exactly as
// docs/CARRY-OVER.md says: the version is read from the repository, compared,
// and the user is told — with the command that actually performs the update on
// the machine they are on. That command is `install.sh`, which is the
// supported way to install this application and therefore the supported way to
// update it.
namespace App {
namespace Update {

/** This application's own repository. The Python app updated from the
 *  collection's; the rebuild lives in its own. */
QString defaultRepository();
QString defaultBranch();

/** The repository and branch in force: the preferences' if they are set,
 *  otherwise the defaults. Settable so a fork or a test can point it
 *  somewhere else, which is also how the test drives this without a
 *  network. */
QString repository();
QString branch();

/** The URL the version is read from — `raw.githubusercontent.com/<repo>/
 *  <branch>/VERSION`. Public so the dialog can say where it looked, which is
 *  the difference between "no updates" and "could not tell". */
QString versionUrl();
/** Where to send a person who wants the update: the repository's own page. */
QString repositoryUrl();

/** Compare two versions in the collection's `D.YMM-NN` scheme — `2.612-03`.
 *
 *  Returns <0 when @a a is older, 0 when they are the same, >0 when @a a is
 *  newer. A string that is not in the scheme compares as older than one that
 *  is, and two of them compare as equal: a version we cannot read is not a
 *  reason to announce an update.
 *
 *  Not a string comparison, because the scheme's third component is an
 *  increment and `2.612-10` is newer than `2.612-09` but sorts before it the
 *  moment a component loses its leading zero. */
int compareVersions(const QString &a, const QString &b);
/** True when @a version is in the `D.YMM-NN` scheme. */
bool isVersion(const QString &version);

/** What this build is — the `VERSION` file, compiled in. */
QString installedVersion();

struct Result
{
    /** True when the repository answered, whatever it said. False means the
     *  check could not be made, and `error` says why. */
    bool checked = false;
    QString error;
    /** What the repository has, when it answered. */
    QString latest;
    QString installed;
    /** True when `latest` is newer than `installed`. */
    bool available = false;

    /** One line for the dialog and for the Help menu's Update Available
     *  item. */
    QString summary() const;
};

/** Ask the repository, and wait up to @a timeoutMs for an answer.
 *
 *  Synchronous on purpose: this is only ever called from a menu item the user
 *  has just clicked, or once at launch, and a background check whose result
 *  arrives after the window has moved on is a harder thing to get right than
 *  it is worth. The timeout is what keeps it honest — a machine with no
 *  network gets an answer in eight seconds, not a hung window.
 */
Result check(int timeoutMs = 8000);

/** The command that updates this machine's copy, and where it would run.
 *
 *  When the application is running out of a git checkout — which is how Jan
 *  runs it — that is `git pull && ./install.sh`, and the directory is the
 *  checkout. Otherwise there is no in-place update and this is empty, which is
 *  what the dialog reads to decide between offering a command and offering a
 *  link. */
QString updateCommand();
QString checkoutDirectory();

} // namespace Update
} // namespace App

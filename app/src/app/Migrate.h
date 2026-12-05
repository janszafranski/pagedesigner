#pragma once

#include <QString>
#include <QStringList>

// The one thing the swap from the Python app owes that nobody clicks.
//
// Both applications are `QSettings("justapagecreator", "PAGEdesigner")`, so
// they share one file — Jan's is `~/.config-ii/justapagecreator/
// PAGEdesigner.conf`, because his session sets `XDG_CONFIG_HOME` (the JAN-78
// fix). The question was never where the file is but whether the new reader
// asks for the key the old writer wrote, and five times it does not:
// docs/PYTHON-GAP-AUDIT.md §3.1 measured `showStartup`, `units`,
// `smartguides`, `autoUpdate` and `recent` against the names
// `App::loadPreferences()` and `MainWindow` read.
//
// Two of those five change what Jan sees on the first run. `autoUpdate=false`
// is the sharpest: he turned update checking off deliberately, and this build
// defaults `checkForUpdatesOnLaunch` to true, so without this the install
// would quietly switch it back on. `units=px` is the other — the new window
// would come up in millimetres.
//
// This lives in the application and not in `install.sh` for the reason
// `install.sh --where` already states: the script writes no settings at all,
// because where they go is QStandardPaths' decision and only the binary can
// answer it. It also settles the decoy on its own. There is a nearly empty
// `~/.config/justapagecreator/PAGEdesigner.conf` left by a run that did not
// have Jan's environment; nothing here names a path, so the only file this
// can ever touch is the one the same run would read and write anyway.
namespace App {
namespace Migrate {

/** What one run did, for the terminal and for the test. */
struct Report
{
    /** False when the marker was already there, which is every run after the
     *  first. */
    bool ran = false;
    /** `"autoUpdate → checkForUpdatesOnLaunch"`, one per key taken. */
    QStringList carried;
    /** The JAN-83 leftovers that were dropped rather than carried. */
    QStringList cleared;
    /** The copy taken before the first write. Empty when there was no file to
     *  copy, which is a machine the Python app never ran on. */
    QString backup;
    /** Why nothing was done, when the reason was not simply that it had been
     *  done already. The one case is a backup that could not be made, and it
     *  must be said out loud: the run did nothing, the marker was not
     *  written, and the next run will try again — but silence here would look
     *  exactly like success. */
    QString problem;

    /** One line naming what happened, or empty when nothing did. Suitable for
     *  the installer's own stream: it is `main()` that prints it, because on a
     *  Qt built against journald `qInfo` does not reach stderr at all. */
    QString summary() const;
};

/** Carry the Python app's five renamed keys into this build's names, once.
 *
 *  Three rules, and they are the whole design:
 *
 *   1. **This build's own key wins.** A Python value is taken only where our
 *      key is absent, so an edit made in the new window is never reverted by
 *      a stale Python one. A migration that overwrites is worse than none.
 *   2. **The Python keys are left where they are.** The Python app may still
 *      be run from a terminal after the swap, and it needs them. That is also
 *      why this is one-shot: a `migratedFrom=python` marker, so a value
 *      Python rewrites afterwards cannot come back and overrule a newer one
 *      of ours.
 *   3. **A recent file that is not on disk is dropped, not carried.** This is
 *      the JAN-83 clean-up of §3.2: a run with Jan's `XDG_CONFIG_HOME` but an
 *      agent's `$HOME` saved two throwaway publications into his real
 *      settings file under *this build's* key names, and they are now the
 *      whole of his Open Recent. The folder they are in was deleted, so the
 *      rule that removes them is simply that the file has to exist.
 *
 *  The file is copied beside itself before anything is written, because it
 *  holds a preference Jan set by hand and there is no second copy. If the
 *  copy cannot be made, nothing is written and the next run tries again.
 *
 *  Call it before anything reads a preference — `main()` does, right after
 *  the installer's own options and before the window exists. */
Report fromPython();

} // namespace Migrate
} // namespace App

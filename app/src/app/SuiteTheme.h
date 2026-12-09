#pragma once

#include "DesktopTheme.h"

#include <QObject>
#include <QString>

#include <optional>

class QFileSystemWatcher;
class QTimer;

// The colour-scheme **mode**, shared with the rest of the "just a..."
// collection — `~/.local/share/justapps/theme.json`, `{"mode": "auto"|
// "light"|"dark"}`. JAN-256 decided it and JAN-309 brought this build into it:
// Jan sets the scheme once and expects every window in the suite to follow, and
// a build that keeps its own copy of the setting is the one window that does
// not.
//
// `DesktopTheme` owns the *mode* — what it means, how it is resolved, and what
// a window does about it. This owns the one file the whole collection keeps it
// in. Four things are worth knowing before changing anything here.
//
//  · **It is their file, so it is resolved their way.** The seven Python
//    applications expand `~/.local/share/justapps/theme.json` literally
//    (`THEME_SETTINGS` in `apps/draw/draw.py`) and do not consult
//    `XDG_DATA_HOME`. Going through `XDG_DATA_HOME` — which is what this build
//    did before JAN-309 — is more correct in the abstract and silently stops
//    sharing the file on a machine that moves its data root, which is the whole
//    point of the change. Jan's session is such a machine: JAN-78 is the same
//    mistake made with `XDG_CONFIG_HOME`. So this expands the same path they do.
//  · **A spelling mistake here does not fail; it goes quiet.** Their reader
//    falls back to `auto` for a `mode` it does not recognise, so writing
//    anything but `auto`, `light` or `dark` would set the whole collection back
//    to following the desktop and nothing would say so. `DesktopTheme::modeKey`
//    is the only thing that spells a mode for this file, and
//    `tst_theme.cpp` ▸ `theColourSchemeModeIsReadAndWrittenInTheSuitesOwnSpelling`
//    checks the bytes rather than the round trip, because a round trip through
//    our own reader would accept a spelling theirs does not.
//  · **The file is the home of the setting; the `theme` preference is its
//    shadow.** `PAGEdesigner.conf` still carries `theme` — "system", "light" or
//    "dark", §14.26's Appearance page — so `load(save(p)) == p` is still a test
//    and a machine with no suite installed still remembers a scheme. Where the
//    shared file exists it wins, and every change that passes through the window
//    updates both. "system" ⇄ `auto` is that mapping's one trap, and it is the
//    half that can go wrong without anything failing.
//  · **The mode is shared; what `auto` resolves to is `DesktopTheme`'s
//    business.** Sharing this file does not make two applications agree about
//    what the desktop is wearing — see `DesktopTheme.h`, and JAN-256's closing
//    comment for the measurements.
namespace SuiteTheme {

/** `~/.local/share/justapps/theme.json`, or `$JUSTA_THEME_FILE` when that is
 *  set — which is what lets a test drive this without writing the suite-wide
 *  Appearance choice of whoever is running it. The file beside
 *  `$JUSTA_SCHEME_FILE`'s, and named to pair with it: this one is the mode,
 *  that one is the colours. */
QString path();

/** The mode in the file.
 *
 *  `std::nullopt` means the suite has no opinion — no file, an unreadable one,
 *  or a `mode` that is none of the three — and that is a different answer from
 *  `Mode::Auto`. The callers rely on the difference: "nothing on this machine
 *  said" falls back to our own `theme` preference, where "follow the desktop"
 *  is a choice somebody made. (GRAPHICartist's port of this carries the same
 *  distinction in a null-versus-empty QString, which `==` cannot see.) */
std::optional<DesktopTheme::Mode> read();

/** Write @a mode to the file, creating the directory. A no-op returning true
 *  when the file already says that, so a window repainting itself in the scheme
 *  it is already in does not touch a file seven other applications read. */
bool write(DesktopTheme::Mode mode);

/** Stop following the file for the rest of this run. `PAGEDESIGNER_THEME` and
 *  `JUSTA_THEME` both call this: a per-launch override that the next write from
 *  another application could overturn is not an override. */
void pinForThisRun();
bool isPinned();

/** Watches the shared file and says when the mode in it has moved.
 *
 *  The window needs this because neither live signal it already had says
 *  anything about it: `QStyleHints::colorSchemeChanged` and the scheme file's
 *  own watcher are both the *desktop* changing, and a fixed Light or Dark
 *  chosen in GRAPHICartist is not that.
 *
 *  Watched as both a file and a directory, and re-watched on every wake, for
 *  the same reason `DesktopTheme`'s own follower does the same with
 *  `scheme.json`: the file is replaced by a write-to-temp-and-rename —
 *  `QSaveFile` here, `json.dump` to a temporary there — so the inode being
 *  watched is gone after the first change and a path watch alone would follow
 *  exactly one and then go deaf. */
class Follower : public QObject
{
    Q_OBJECT

public:
    explicit Follower(QObject *parent = nullptr);

    /** Pick @a mode: write it to the shared file and remember it, so the change
     *  coming back through the watcher is not reported as somebody else's. The
     *  suite's `_ThemeFollower.set_mode` is the same call. */
    void setMode(DesktopTheme::Mode mode);

    /** Re-read now rather than waiting out the settle timer. The test uses it; a
     *  QFileSystemWatcher is not synchronous and a test that waited on one would
     *  be a test that sometimes waits forever. */
    void check();

Q_SIGNALS:
    /** The file now says @a mode, and it did not before. Not emitted for a
     *  change this follower made itself, nor while the run is pinned. */
    void modeChanged(DesktopTheme::Mode mode);

private:
    void rewatch();

    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_settle = nullptr;
    std::optional<DesktopTheme::Mode> m_seen;
};

} // namespace SuiteTheme

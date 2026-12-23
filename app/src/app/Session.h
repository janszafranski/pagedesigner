#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Doc {
class Publication;
}

// What survives closing the application: the files that were open, the
// recovery copies of unsaved work, and the arrangement of the window.
//
// Three parity lines, one module, because all three are "the state of the
// session" and all three are written to the same two places — the settings
// file for what is small, and the session data directory for what is not:
//
//   - **Autosave and crash recovery** (parity C)
//   - **Saved workspace layouts** (parity A)
//   - **Restore last session on launch** (parity A)
namespace App {
namespace Session {

// ------------------------------------------------------ restore last session

/** A publication that was open, and where the user was in it. */
struct OpenFile
{
    QString path;
    int page = 0;
};

/** Remember what is open. Called when the last window closes, so that a
 *  crash — which is the case this is least able to help with — at least does
 *  not rewrite the list with half of it. */
void remember(const QVector<OpenFile> &files);
/** What was open last time, in window order. Paths that have since gone are
 *  left out: offering to reopen a file that is not there is worse than not
 *  offering. */
QVector<OpenFile> lastSession();
void forgetSession();

// ----------------------------------------------------- autosave and recovery

/** Where recovery copies live, under the same data root as My Designs and the
 *  user's templates: one place to look, and one thing an uninstall removes. */
QString recoveryDirectory();

/** Write a recovery copy of @a publication.
 *
 *  @a path is where the publication normally lives, empty for one that has
 *  never been saved — which is exactly the case a recovery copy exists for.
 *  @a key identifies the window across runs so that two unsaved publications
 *  do not overwrite one another's copy.
 *
 *  Returns the recovery file's path, or empty with the reason in @a error.
 *  The copy is a `.pagc` and nothing else, so recovering is opening. */
QString writeAutosave(const Doc::Publication *publication, const QString &path,
                      const QString &key, QString *error = nullptr);

/** One recovery copy waiting to be offered. */
struct Recovery
{
    /** The `.pagc` to open. */
    QString path;
    /** Where the publication lived, or empty when it was never saved. */
    QString original;
    /** What to call it in the dialog. */
    QString title;
    QDateTime saved;
    /** True when the original is still there and is **older** than the
     *  recovery copy — which is what makes the copy worth offering rather
     *  than stale. */
    bool newerThanOriginal = true;
};

/** Every recovery copy left behind by a run that did not close cleanly, newest
 *  first. A copy whose original has since been saved over by a later version
 *  of itself is reported with `newerThanOriginal` false rather than hidden:
 *  the user decides, and hiding it would be deciding for them. */
QVector<Recovery> pendingRecoveries();

/** Take the recovery copy for @a key away — what a clean save or a clean
 *  close does. Nothing to recover is the normal state. */
void clearAutosave(const QString &key);
/** Take one away by its own path, which is what Discard in the recovery
 *  dialog does. */
bool discardRecovery(const QString &recoveryPath);
/** True when there is at least one copy waiting. Cheap: it does not read the
 *  publications, only the directory. */
bool hasPendingRecoveries();

// ------------------------------------------------------- workspace layouts

/** A window arrangement.
 *
 *  A saved layout is a `QMainWindow::saveState()` blob, because the thing
 *  being remembered is Qt's dock arrangement and anything else would be a
 *  worse description of it. A **built-in** layout is a `preset` name instead:
 *  "Default", "Typography" and "Layout" are arrangements the window knows how
 *  to build, and storing them as blobs would freeze them against a later
 *  version that adds a panel. */
struct Layout
{
    QString name;
    /** Empty for a user layout; the preset's own name for a built-in. */
    QString preset;
    QByteArray state;
    QByteArray geometry;

    bool isBuiltIn() const { return !preset.isEmpty(); }
    bool isNull() const { return name.isEmpty(); }
};

/** The three the View ▸ Workspace menu names, in its order. */
QStringList builtInLayouts();
/** Every layout: the built-ins, then the user's own in the order they were
 *  saved. */
QStringList layoutNames();
Layout layout(const QString &name);
/** Save @a layout, replacing one of the same name. A built-in's name is
 *  refused — overwriting "Default" would leave no way back to it. Returns
 *  false and says why in @a error. */
bool saveLayout(const Layout &layout, QString *error = nullptr);
bool removeLayout(const QString &name);
/** Which layout is in force, so the next run comes up the way this one was
 *  left. */
QString currentLayout();
void setCurrentLayout(const QString &name);

// ------------------------------------------------ the window as it was left

/** The main window's own size, place and dock arrangement at the last close
 *  (JAN-981). Not a workspace layout: a named layout changes only when the
 *  user saves one, and this is whatever the window looked like when it was
 *  closed, written every time. */
struct WindowState
{
    /** `QWidget::saveGeometry()`. */
    QByteArray geometry;
    /** `QMainWindow::saveState(MainWindow::kWindowStateVersion)`. */
    QByteArray state;

    bool isNull() const { return geometry.isEmpty() && state.isEmpty(); }
};

void rememberWindow(const WindowState &window);
WindowState lastWindow();
/** What a blob Qt could not read is answered with, so it is not tried again
 *  on every launch. */
void forgetWindow();

// ------------------------------------------- where the welcome surface sits

/** Where the Startup Assistant was left, in the canvas area's own
 *  coordinates — §14.1, amended by JAN-452 and again by JAN-509.
 *
 *  Null until somebody has moved or resized it, which is the signal to put it
 *  in the middle of the canvas area instead
 *  (`StartupAssistant::placeCentred()`). It is remembered here rather
 *  than in `Preferences` because it is the state of the window, like a
 *  workspace layout, and not a thing the Options dialog offers to change. */
QRect assistantPlace();
void setAssistantPlace(const QRect &place);

} // namespace Session
} // namespace App

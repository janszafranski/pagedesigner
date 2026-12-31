#pragma once

#include "../app/Glass.h"
#include "../app/Options.h"
#include "../app/Session.h"

#include <QString>
#include <QStringList>

#include <functional>

class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The windows parity section K puts in front of the user, and the small ones
// sections A, C and E were still owing.
//
// Every one is a form over `app/src/app/` or over the publication, and none of
// them works anything out: the Options dialog edits a copy of
// `App::Preferences` and hands it back, the Resource Manager reads
// `Publication::pictureReport()` and `Out::fontsUsed()`, the recovery dialog
// reads `App::Session::pendingRecoveries()`. What a dialog says and what the
// application does therefore cannot disagree.
namespace AppDialogs {

/** §14.26 **Options** — units, autosave interval, colour management,
 *  appearance, accessibility and the snapping tolerance, in the pages the
 *  specification names, plus §14.12's User Details and the update source.
 *
 *  Edits a copy and returns it, so Cancel is Cancel. Returns false when the
 *  user cancelled; @a preferences is untouched in that case.
 *
 *  @a glass is what the Appearance page's Glass switch shows (JAN-1132),
 *  `MainWindow::glassSwitch()`. Greyed out, it leaves `glass` as it was. */
bool options(QWidget *parent, App::Preferences *preferences,
             const QString &openOnPage = QString(),
             const App::Glass::Switch &glass = App::Glass::Switch());

/** §14.20 **Resource Manager** — every picture and every font the publication
 *  uses, with where each is and what state it is in.
 *
 *  A second view of what the Images panel shows, plus the fonts, which is why
 *  it reads the same model rather than walking the publication itself. */
void resourceManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** §14.25 **BookPlus** — separate publications as chapters: shared styles and
 *  palettes, book-wide numbering, a book-wide contents list, and output to
 *  print or PDF.
 *
 *  Returns the path of the book file it saved, or empty. */
QString bookPlus(QWidget *parent, Doc::Publication *publication);

/** Help ▸ **About** — the build's facts, this application's page on the
 *  collection's site, and Buy Me a Coffee. Both links are handed to
 *  @a openUrl (MainWindow::openUrl) rather than to QMessageBox's own link
 *  handling, which is QDesktopServices and opens nothing on Jan's desktop. */
void about(QWidget *parent, const std::function<bool(const QString &)> &openUrl);

/** Help ▸ **Check for Updates**. Asks the repository and says what it found,
 *  with the command that updates this machine when there is one. @a quiet
 *  shows nothing when there is no update — which is what the check on launch
 *  wants. Open hands the repository to @a openUrl (MainWindow::openUrl), not
 *  to QDesktopServices (JAN-984). Returns true when an update is available. */
bool checkForUpdates(QWidget *parent, const std::function<bool(const QString &)> &openUrl,
                     bool quiet = false);

/** Help ▸ **Settings** — the update source, and the one preference the Python
 *  app's own Settings dialog carried. Opens §14.26 on its Updates page, so
 *  there is one dialog and not two. */
void updateSettings(QWidget *parent);

/** Crash recovery (parity C). Offers every copy a run that did not close
 *  cleanly left behind. Returns the paths the user chose to open, in order;
 *  the ones they discarded are gone by the time it returns. */
QStringList recoverPublications(QWidget *parent);

/** File ▸ **Version History…** (JAN-1096). Lists every version kept of the
 *  history @a historyId, newest first, each with its date, time and page 1;
 *  @a title is what the dialog calls the publication. Returns the version
 *  file the user chose to restore, or empty. Restoring is the caller's: it
 *  opens a copy and never writes over the publication. */
QString versionHistory(QWidget *parent, const QString &historyId, const QString &title);

/** File ▸ **Save as Template**. Asks for a name and a category, asks again
 *  before replacing one of the same name, writes the publication into the
 *  user template directory, and returns its path. */
QString saveAsTemplate(QWidget *parent, const Doc::Publication *publication);

/** Insert ▸ Credits… (JAN-1097): every online picture's and icon's credit,
 *  with Copy, which puts them on the clipboard, and Place as Text. Returns
 *  true when Place as Text was pressed. */
bool credits(QWidget *parent, const Doc::Publication *publication);

/** File ▸ **Import Templates…**. Picks `.pagc` and `.ppp` files — from
 *  Downloads by default, because that is where a template off the web lands —
 *  and adds them to the user's templates under "Imported" (JAN-993). Returns
 *  the paths written. */
QStringList importTemplates(QWidget *parent);

/** File ▸ **Properties** — the publication's own facts: its page setup, its
 *  counts, its fonts, its colours, where it lives and how big it is. */
void publicationProperties(QWidget *parent, const Doc::Publication *publication);

/** View ▸ Workspace ▸ **Save Layout** and **Manage Layouts**. The save form
 *  returns the name, or empty; the manager returns the layout to apply, or
 *  empty when nothing changed. */
QString saveLayout(QWidget *parent, const QByteArray &state, const QByteArray &geometry);
QString manageLayouts(QWidget *parent);

/** Insert ▸ **Date and Time**: which format, and whether it updates. Returns
 *  the text to insert, or empty when cancelled. @a updating says whether the
 *  caller should make it a field that re-reads the clock. */
QString dateAndTime(QWidget *parent, bool *updating = nullptr);

/** Insert ▸ **Symbol**: a character map over the publication's own font.
 *  Returns the character, or empty. */
QString symbol(QWidget *parent, const QString &family);

/** Insert ▸ **Variable** ▸ New: the name and the value of a publication
 *  variable. Returns the name, or empty. */
QString newVariable(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** §14.12 **User Details** on its own, for the Insert ▸ User Detail submenu's
 *  "Edit Details…". Opens §14.26 on its Details page. */
void userDetails(QWidget *parent);

/** Insert ▸ **Cross-reference**: which page, paragraph or contents entry to
 *  point at, and what the reference says. Returns the text to insert and sets
 *  @a link to the `#page` the reference goes to. */
QString crossReference(QWidget *parent, const Doc::Publication *publication, QString *link);

/** Tools ▸ **Launch Another just a… App**: offered as a menu by the window, so
 *  this is only the "it is not installed" explanation. */
void siblingNotInstalled(QWidget *parent, const QString &name);

/** Something went wrong and the user has to be told — from a run that may have
 *  nobody to tell. Shows a modal warning when there is someone who can dismiss
 *  it, and writes the same words to stderr when there is not. Returns true when
 *  a person was shown it.
 *
 *  The second half is the whole point. `QMessageBox::warning` is a *blocking*
 *  call: it runs its own event loop and returns when the button is pressed. On
 *  a machine with no display there is no button and no press, so it never
 *  returns — and the caller is not a dialog, it is `openFile`, which was
 *  reached from the command line.
 *
 *  Measured 11 December 2026: `pagedesigner --screenshot window:… poster.ppp`,
 *  on a `.ppp` whose import failed, sat in `ppoll` for sixteen minutes on 1.3
 *  seconds of CPU. It wrote no PNG, printed not one character, and held the
 *  machine-wide build lock for the whole time, so every build on the box
 *  queued behind a one-line error message nobody could read. It was killed,
 *  not finished. Reproduced here in 40 seconds flat (JAN-474).
 *
 *  So the words go somewhere a caller without a display can actually read
 *  them, and the process gets to exit. */
bool problem(QWidget *parent, const QString &text);

} // namespace AppDialogs

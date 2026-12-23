#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// The collection this application is part of: its documentation, and its
// siblings.
//
// Two parity lines, and both are about `just a...` being a *collection* rather
// than nine unrelated programs:
//
//   - **User Guide and Quick Start guide, opened from the Help menu** (K).
//     Real documentation already exists for the Python PAGEdesigner —
//     `manual.html` and `manual.pdf`, built by `tools/build-pagemanual.py` —
//     and docs/CARRY-OVER.md §1 is explicit: regenerate it against the new
//     app, do not start a new manual from nothing. `tools/guidegen` does that;
//     this is how the application finds what it produced.
//   - **Launch a sibling `just a...` app, or explain how to install it** (L).
namespace App {
namespace Collection {

/** Which guide. */
enum class Guide {
    UserGuide,
    QuickStart,
};

QString guideTitle(Guide guide);

/** The guide's file: the PDF where there is one, otherwise the HTML.
 *
 *  Looked for beside the binary, in this application's data directory, and in
 *  the source tree's `docs/guide/` — in that order, so an installed copy finds
 *  its own and a build out of the tree finds the one just generated. Empty
 *  when neither form is anywhere, which is what makes the Help menu item able
 *  to say so instead of opening nothing. */
QString guidePath(Guide guide);
/** Every candidate, expanded — so the Help menu can say where it looked. */
QStringList guideSearchPath();
bool hasGuide(Guide guide);
/** The guide's HTML form, which is the one Help ▸ shows in a window of its own
 *  (ui/GuideWindow.h). Same search order as guidePath(); empty when there is
 *  no HTML copy anywhere. */
QString guideHtmlPath(Guide guide);

/** The collection's page for this application, for the Help menu's fallback
 *  when no guide is installed. */
QString onlineGuideUrl();

/** Where Buy Me a Coffee goes. Carried over from the Python app's Help menu
 *  (docs/CARRY-OVER.md §1). The *button* on the tool rail does not come
 *  across; the menu item does. */
QString coffeeUrl();

/** Hand @a url — a web address or a local file — to the desktop. True when
 *  something took it.
 *
 *  `xdg-open` first and QDesktopServices only as the fallback. That is the
 *  wrong way round until you have seen it fail: on Jan's desktop
 *  QDesktopServices::openUrl() returns true and opens nothing (JAN-196,
 *  JAN-197), which is how the Help menu's guides and links became dead
 *  buttons. `xdg-open` honours the user's own default applications and works
 *  there. The same helper GRAPHICartist has (`Help::openExternal`). */
bool openExternal(const QString &url);

/** One of the other applications in the collection. */
struct Sibling
{
    /** The command it installs as — `graphicartist`, `paint`. */
    QString command;
    /** What to call it, without the "just a… ". */
    QString name;
    /** One line for the menu item's tooltip. */
    QString description;
    /** Where the command is, or empty when it is not installed. */
    QString executable;

    bool isInstalled() const { return !executable.isEmpty(); }
};

/** The siblings, in the collection's own order. Every one is listed whether it
 *  is installed or not: a menu that hid what is missing could not explain how
 *  to get it, which is the whole of what parity L asks for here. */
QVector<Sibling> siblings();

/** Where one of the collection's commands is, or empty when it is not
 *  installed: the session's own `~/.local/bin` first and `$PATH` second.
 *
 *  Public because a sibling is not only something to launch from a menu. A
 *  `.jai` placed as a picture is rendered by running `graphicartist`
 *  (`pic/JaiRender.h`), and a second opinion in this codebase about where that
 *  command is would be a second place to fix when the installer moves. */
QString commandPath(const QString &command);
/** Start @a sibling detached, so closing this application does not close it.
 *  False when it is not installed — the caller then says how to install it. */
bool launch(const Sibling &sibling);
/** What to tell someone whose sibling is not installed. */
QString installHint(const Sibling &sibling);
/** The sibling that installs as @a command, installed or not. */
Sibling siblingFor(const QString &command);

/** The editor **Edit in PAINTcanvas** hands a picture to (JAN-356). The
 *  collection's own PAINTcanvas unless the `imagePainterCmd` preference names
 *  something else — the Python app's key, read here under the same name, so a
 *  person who had set it keeps it with nothing to migrate
 *  (docs/PYTHON-GAP-AUDIT.md §3.1). */
struct PictureEditor
{
    /** Where it is, or empty when nothing of that name is installed. */
    QString executable;
    /** What to call it in a hint: "PAINTcanvas" for the sibling, the
     *  command's own file name for anything else. */
    QString name;
    /** True when this is the collection's own PAINTcanvas, which is what
     *  makes "here is how to install it" the right answer to its absence
     *  rather than "that command is not there". */
    bool isSibling = true;

    bool isInstalled() const { return !executable.isEmpty(); }
};
/** Resolve @a configured — the `imagePainterCmd` preference — to an editor.
 *  A command that is set but not installed falls back to PAINTcanvas rather
 *  than failing, which is what the Python app does (`pagecreator.py:12410`);
 *  the `name` is then PAINTcanvas's, so a hint names what actually ran. */
PictureEditor pictureEditor(const QString &configured);
/** Start @a executable detached with @a path as its argument — the editor
 *  opened *with the picture in it*, which is the whole of the round trip the
 *  Launch Another just a… App menu does not do. */
bool openInEditor(const QString &executable, const QString &path);

} // namespace Collection
} // namespace App

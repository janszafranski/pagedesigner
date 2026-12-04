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

/** The collection's page for this application, for the Help menu's fallback
 *  when no guide is installed. */
QString onlineGuideUrl();

/** Where Buy Me a Coffee goes. Carried over from the Python app's Help menu
 *  (docs/CARRY-OVER.md §1). The *button* on the tool rail does not come
 *  across; the menu item does. */
QString coffeeUrl();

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

} // namespace Collection
} // namespace App

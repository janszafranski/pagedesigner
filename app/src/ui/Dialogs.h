#pragma once

#include <QSizeF>
#include <QString>
#include <QStringList>

class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The modal windows §14 lists that belong to the page: publication setup,
// layout guides, the page manager, page-number format, headers and footers,
// and the promotion of repeated objects to a master.
//
// They live together because each is a form over the publication and nothing
// else, and because a dialog written inside MainWindow is a dialog nobody can
// find. Each returns true when it changed the publication — as one undo entry,
// which it pushes itself.
//
// `pictureFilter()` is the one thing here that is not a dialog: it is the file
// filter every dialog that asks the user for a picture puts in its Open box,
// and it lives in this header because a dialog in some other file needs it too.
namespace Dialogs {

/** The file filter for any dialog that asks the user to choose a picture —
 *  Insert ▸ Picture, but also the Bitmap Fill picker and Border from a Picture.
 *
 *  It is `Pic::openFilter()` and nothing else, on purpose: `Pic::formats()` is
 *  the one answer to "what can this installation place", so a dialog that
 *  spells its own shorter list out would offer the user less than the reader
 *  behind it can read, and would quietly leave out a format that arrives with
 *  a new plug-in (JAN-259). */
QString pictureFilter();

/** §14.2 Publication Setup: the publication type, the stock size, orientation,
 *  facing and dual master pages, bleed, and the margins. */
bool publicationSetup(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** What §14.44 Resize Publication was asked for. The dialog changes
 *  nothing itself: making a copy means a new window, which is the main
 *  window's to open. */
struct ResizeChoice
{
    bool ok = false;
    QSizeF size;      // points
    /** The paper size it came from, or empty for a custom size. */
    QString stockId;
    /** "A5", "Letter" or "210 × 210 mm" — what the copy is named after. */
    QString sizeName;
    /** Open a resized copy and leave this publication as it is. */
    bool copy = true;
};

/** §14.44 Resize Publication (JAN-1082): the new size, and whether to change
 *  this publication or make a copy. */
ResizeChoice resizePublication(QWidget *parent, const Doc::Publication *publication);

/** §14.45 Picture Grid (JAN-1083): a plain grid of so many rows and columns
 *  or one of the collages, with the gap between the cells and the margin
 *  round them. Puts the grid inside the page's margins as one undo entry and
 *  returns its group's id, or empty when cancelled. */
QString pictureGrid(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** §14.54 Banner (JAN-1154): one of the suite's "just a…" banners, its three
 *  words retyped if wanted, put at the top of the page's margins — as an
 *  editable group, or as one flat picture. One undo entry. Returns the new
 *  object ids, or empty when cancelled. */
QStringList banner(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** §14.3 Layout Guides: the margin, row and column guides, and the two grids
 *  they are measured against. */
bool layoutGuides(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** The Pages panel's Page Manager: insert or delete several pages at once. */
bool pageManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** The Pages panel's Page Properties: the current page's name, and nothing
 *  else. The Python PAGEdesigner's Format ▸ Page Properties… put a per-page
 *  height and a background colour beside it; neither belongs here. A print
 *  publication's pages are all one size, and a background in PagePlus is an
 *  object on the page or on its master rather than a colour field. The master
 *  is assigned from the panel itself. So the name is what is left. */
bool pageProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Page Number Format (`X5` p. 59): the section this page starts, where its
 *  numbering begins and how the numbers are written. */
bool pageNumberFormat(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Insert ▸ Headers and Footers (`X5` p. 58): puts them on the master, not on
 *  the page. */
bool headersAndFooters(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Arrange ▸ Move Repeated Objects to Master Page (docs/CARRY-OVER.md §1):
 *  finds the objects that repeat across pages and offers to promote them. */
bool moveRepeatedObjectsToMaster(QWidget *parent, Doc::Publication *publication,
                                 Doc::UndoStack *undo);

/** §14.31 Replicate: Edit ▸ Replicate's step and repeat — how many across and
 *  down, the step or the gap between the copies, and a staggered row. */
bool replicate(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QStringList &selection);

/** §14.32 Rotate and Shear: the numeric form of what the Rotate tool does on
 *  the page (`X5` p. 76). @a centre is the pivot the canvas is using. */
bool rotateAndShear(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                    const QStringList &selection);

/** §14.41 Hyperlink: §9.32's six target kinds, its Tooltip and its Open In,
 *  applied to @a selection. The same form Insert ▸ Hyperlink…, the Hyperlink
 *  tool and the Hyperlink Manager's Edit all open — one dialog, because three
 *  forms over one property is three chances for them to disagree. */
bool hyperlink(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QStringList &selection);

/** §9.32's Hyperlink Manager: every hyperlink in the publication, with Edit,
 *  Remove and Go To (parity I's "a panel listing every hyperlink"). Returns
 *  the object the user asked to go to, with its page in @a page, or an empty
 *  string — which is how the window turns to it without this dialog needing
 *  to know what a window is. */
QString hyperlinkManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                         int *page);

} // namespace Dialogs

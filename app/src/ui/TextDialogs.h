#pragma once

#include <QString>
#include <QStringList>

class CanvasView;
class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The modal windows that belong to the text: §14.8's Text Frame Properties,
// §14.9's Text Wrap, and the Character, Paragraph, Bullets and Numbering,
// Tabs, Baseline Grid, Hyphenation, Spell Check, Find and Replace, Word Count
// and Edit Story dialogs the Format and Text menus open.
//
// They sit beside Dialogs:: rather than inside it because they are about a
// different subject, and each one needs the canvas — the caret is where the
// formatting is read from and written to, and a dialog that took a
// publication alone could not know which paragraph it was editing.
//
// Each returns true when it changed the publication, as one undo entry it
// pushes itself.
namespace TextDialogs {

/** Format ▸ Character… — the Character panel's controls in a window, which is
 *  the same set of controls because they are the same operations. */
bool character(QWidget *parent, CanvasView *canvas);
/** Format ▸ Paragraph… */
bool paragraph(QWidget *parent, CanvasView *canvas);

/** §14.8 Text Frame Properties: the frame's inset, its columns and gutter,
 *  column balancing, and what happens when the text does not fit. */
bool frameProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QStringList &frameIds);
/** Text ▸ Frame Columns… — the column count and gutter on their own, which is
 *  the dialog the Python PAGEdesigner has (docs/CARRY-OVER.md §2). */
bool frameColumns(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                  const QStringList &frameIds);

/** §14.9 Text Wrap: the wrap mode and the distance on each side, with the
 *  wrap outline kept separate from the object's own shape. */
bool textWrap(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
              const QStringList &objectIds);

/** Format ▸ Bullets and Numbering… */
bool bulletsAndNumbering(QWidget *parent, CanvasView *canvas);
/** Format ▸ Tabs… */
bool tabs(QWidget *parent, CanvasView *canvas);

/** Text ▸ Baseline Grid… — the publication's grid, which is what
 *  lock-to-baseline locks to. */
bool baselineGrid(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Text ▸ Hyphenation… — the paragraph's own limits, and a report of which
 *  dictionaries were actually found. */
bool hyphenation(QWidget *parent, CanvasView *canvas);

/** Text ▸ Spell Check… (`F7`). */
bool spellCheck(QWidget *parent, CanvasView *canvas);

/** Edit ▸ Find and Replace, across every story in the publication. */
bool findAndReplace(QWidget *parent, CanvasView *canvas);

/** Text ▸ Word Count… */
void wordCount(QWidget *parent, CanvasView *canvas);

/** Text ▸ Edit Story… — the whole story as plain text in one box, for the
 *  times when editing it on the page is the slow way round. */
bool editStory(QWidget *parent, CanvasView *canvas);

/** Text ▸ Anchor Properties… */
bool anchorProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                      const QString &objectId);

/** Insert ▸ Text File… — plain text and RTF into the frame being edited, or
 *  into a new frame. Returns true when something was placed. */
bool importTextFile(QWidget *parent, CanvasView *canvas);

/** The file dialog's filter for the word-processor formats we read. */
QString textImportFilter();
/** @a path read as plain text: RTF is unwrapped, everything else is taken as
 *  text in the system's encoding. Empty when the file cannot be read. */
QString readTextFile(const QString &path, QString *error = nullptr);

} // namespace TextDialogs

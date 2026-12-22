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
// dialogs the Format and Text menus open. Edit Story is no longer one of
// them: it was a plain-text box, UI spec §14.5 specifies a window showing
// the story as *flowing* text, and the two cannot be the same widget. It is
// `StoryEditor.h` now, and `MainWindow::editStory()` is the way in.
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

/** The Text Styles panel's Modify Style… — what a named text style *means*,
 *  edited without a selection to redefine it from (§11.3, JAN-823).
 *
 *  Everything a style carries that cannot be taken from a selection at all:
 *  its name, the style it is based on, the style that follows it, and its list
 *  format. Until this existed `StyleSheet::rename()` had no caller anywhere in
 *  the application, `nextStyle` could only be the based-on style
 *  `defineStyleFromSelection()` guessed, and the only way to change what a
 *  style looked like was to find text formatted the way you wanted it and
 *  press Update from Selection.
 *
 *  The *formatting* is deliberately not duplicated here: Update from Selection
 *  and the Character and Paragraph panels already write it, and a second
 *  editor over `CharFormat` would be a third place for them to disagree. What
 *  is here instead is the thing none of those can say — the based-on chain,
 *  which is the one mechanism that makes changing the body face change every
 *  style derived from it. */
bool modifyTextStyle(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &name);

/** §14.19 Text Style Palette — every style in the publication, both kinds, as
 *  the based-on tree they actually form, with New…, Modify… and Delete on the
 *  selection.
 *
 *  Opened from the Text Styles panel's own button and from Format ▸ Text Style
 *  Palette…, which is the pair §14.19 names. The menu item used to merely show
 *  the panel, so the two surfaces the specification names were one surface and
 *  neither of them was this window.
 *
 *  §14.19 also names a "Style for Increase Level", and that is **not** built:
 *  nothing in `Text::Style` or `Text::ListFormat` holds it, so it is a feature
 *  rather than a window. Said here so the gap is a recorded decision rather
 *  than an omission the next reader has to notice. */
bool textStylePalette(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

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

/** §14.43 Footnotes and Endnotes: the note's own text, and the publication's
 *  numbering.
 *
 *  One window for both halves, because they are one question a person asks
 *  once: writing the note and deciding whether the numbering restarts on every
 *  page are the same sitting. @a noteId empty inserts a new note at the caret;
 *  naming one edits it.
 *
 *  `endnote` rather than a `Text::NoteKind` so that this header does not have
 *  to know what a note is — every other entry here takes a publication, a
 *  canvas and plain types, and this one is not the exception. */
bool note(QWidget *parent, CanvasView *canvas, bool endnote, const QString &noteId = {});
/** The numbering and the separator on their own — Insert ▸ Footnote and
 *  Endnote Options…, for a publication whose notes are already written. */
bool noteOptions(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** Text ▸ Anchor Properties… */
bool anchorProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                      const QString &objectId);

/** Insert ▸ Text File… — plain text, RTF, DOCX and ODT into the frame being
 *  edited, or into a new frame. Returns true when something was placed. */
bool importTextFile(QWidget *parent, CanvasView *canvas);

/** The file dialog's filter for the word-processor formats we read. */
QString textImportFilter();
/** @a path read as plain text: RTF is unwrapped, **DOCX** and **ODT** are
 *  unzipped and their paragraph text taken out, and everything else is read
 *  as text in the system's encoding. Empty when the file cannot be read. */
QString readTextFile(const QString &path, QString *error = nullptr);

/** The paragraph text of a Word `.docx`. Both it and `readOdt()` are public
 *  because what they read out of a zipped XML document is worth testing
 *  without a window in the way (parity C). An empty return with @a error set
 *  is a file that could not be read; an empty return with no error is a
 *  document with no words in it. */
QString readDocx(const QString &path, QString *error = nullptr);
/** The paragraph text of an OpenDocument `.odt`. */
QString readOdt(const QString &path, QString *error = nullptr);

} // namespace TextDialogs

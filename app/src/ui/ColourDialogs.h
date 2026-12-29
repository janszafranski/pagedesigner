#pragma once

#include "../colour/Fill.h"
#include "../colour/Pipeline.h"

#include <QString>
#include <QStringList>

class QIcon;
class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The eight modal windows `P6` owns: §14.6 Filter Effects, §14.33 Colour
// Selector, §14.34 Fill, §14.35 Transparency, §14.36 Line and Border, §14.37
// Colour Schemes, §14.38 Replace Colour, §14.39 Object Style and §14.40 Colour
// Management.
//
// Each is a form over one thing, each pushes **exactly one** undo entry when it
// changes something, and each returns true when it did — the same contract the
// picture and text dialogs work to. The Colour Selector is the exception that
// returns a colour rather than touching the document: it is a picker, and what
// is done with the colour is the caller's business.
namespace ColourDialogs {

/** A square of @a colour for a button face, with the red diagonal that says
 *  "no colour" when it has none. */
QIcon swatchIcon(const Ink::Colour &colour, const Ink::Context &ink, int size = 20);

/** §14.33 Colour Selector — the "More Colours…" dialog at the end of every
 *  colour popup (`X9` p. 104).
 *
 *  Every model, the tint, the spot-colour box, the publication palette, the
 *  scheme colours and the out-of-gamut mark. Returns the chosen colour, with
 *  @a accepted set to false when the dialog was cancelled.
 *
 *  @a publication may be null — a dialog with no document behind it still has
 *  to be able to choose an RGB colour. */
Ink::Colour selectColour(QWidget *parent, const Ink::Colour &initial,
                         Doc::Publication *publication, const QString &title,
                         bool *accepted = nullptr);

/** §14.34 Fill: the gradient editor. The fill type, every key colour and its
 *  position along the path, add, delete and reverse, and the bitmap gallery
 *  with its scale, rotation and repeat.
 *
 *  Edits the fill of @a ids — or of their lines, when @a line is true, which is
 *  how a gradient is put on an outline. */
bool fill(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
          const QStringList &ids, bool line = false);

/** §14.35 Transparency: the same editor applied to opacity, plus the blend
 *  mode. */
bool transparency(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                  const QStringList &ids, bool line = false);

/** §14.36 Line and Border: two menu options, Line and Border (`X5` p. 196). */
bool lineAndBorder(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                   const QStringList &ids);

/** §14.6 Filter Effects: the 2D stack down the left, the selected effect's own
 *  controls on the right, and the 3D surface and its lighting. */
bool filterEffects(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                   const QStringList &ids);

/** §14.37 Colour Schemes: the installed schemes, the five colours of the
 *  current one, and applying a scheme to a publication built from scratch. */
bool colourSchemes(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

/** §14.38 Replace Colour: the colour to replace, what to replace it with, and
 *  how many uses will change (`X9` p. 96). */
bool replaceColour(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                   const Ink::Colour &from = Ink::Colour::none());

/** §14.39 Object Style: the style's name, its category, and which attributes
 *  it carries. Saves the appearance of @a objectId as a style. */
bool saveObjectStyle(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &objectId);

/** §14.40 Colour Management: the profiles, the intent and the primary colour
 *  mode. One undo entry, because the settings are part of the publication. */
bool colourManagement(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo);

} // namespace ColourDialogs

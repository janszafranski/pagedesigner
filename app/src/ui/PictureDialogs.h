#pragma once

#include "../pic/QrCode.h"

#include <QImage>
#include <QMargins>
#include <QString>

class QWidget;

namespace Doc {
class Publication;
class UndoStack;
}

// The four modal windows §14 lists that belong to a picture: Picture Frame
// Properties (§14.7), Cutout (§14.15), Photo Filters (§14.16) and QR Code
// Content (§14.17).
//
// They live together for the same reason Dialogs.cpp's six do: each is a form
// over one object, and a dialog written inside MainWindow is a dialog nobody
// can find. Each pushes exactly one undo entry when it changes something, and
// returns true when it did.
//
// All three of the picture ones work on **the object's settings, not on its
// pixels**. Cutout and Photo Filters in the current Python PAGEdesigner write
// a new asset and point the picture at it, which cannot be unwound by moving a
// slider back and which doubles the file's size; here they edit the
// non-destructive model and the renderer does the rest. That is also what lets
// the preview be live: it is the same code path the page uses, at thumbnail
// size.
namespace PictureDialogs {

/** §14.7 Picture Frame Properties: the scaling mode, the horizontal and
 *  vertical alignment within the frame, the pan and the zoom — and the
 *  picture's alt text (JAN-1087). */
bool frameProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &objectId);

/** §14.46 Alt Text (JAN-1087): what a screen reader says for the selected
 *  objects, or that they are decorative. One undo step. Returns true when
 *  anything changed. */
bool altText(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
             const QStringList &objectIds);

/** §14.15 Cutout: the keep and discard brushes, uniform-background removal,
 *  feather, matte and the background colour (`X9` p. 85). */
bool cutout(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
            const QString &objectId);

/** §14.16 Photo Filters: the filter stack, the Adjustments and Effects
 *  categories, brush masking and savable favourites (`X9` p. 86).
 *  @a selection: the marching ants on the picture as a coverage map in its
 *  pixels, or null; a filter added starts with it as its mask (JAN-1068). */
bool photoFilters(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                  const QString &objectId, const QImage &selection = QImage());

/** §14.47 Magic Eraser (JAN-1090): brush over something in @a picture and
 *  Erase fills it in from its surroundings, with the inpainting model run on
 *  this computer — fetched on first use, after saying how big it is. Erase
 *  can be used as many times as wanted before OK.
 *
 *  Unlike the three above this one **is** pixels: a filled hole is new
 *  picture, not a setting. So it edits nothing itself and returns the erased
 *  picture at @a picture's own size, or a null image when the dialog was
 *  cancelled or nothing was erased; MainWindow::applyMagicEraser() puts it in
 *  the publication as one undo step. */
QImage magicEraser(QWidget *parent, const QImage &picture);

/** §14.48 Magic Expand (JAN-1091): make @a picture bigger past its edges,
 *  the new strip filled in by the same model as Magic Eraser's. Grow chosen
 *  sides by a percentage, or grow to a shape — @a frameRatio, the frame's
 *  width over its height, is offered as one. Expand can be pressed again.
 *
 *  Returns the grown picture and, in @a added, how many pixels it gained on
 *  each side; null when cancelled. MainWindow::applyMagicExpand() puts it in
 *  and grows the frame. */
QImage magicExpand(QWidget *parent, const QImage &picture, double frameRatio, QMargins *added);

/** §14.49 Upscale (JAN-1092): make @a picture two or four times bigger and
 *  sharper with Real-ESRGAN, on this computer. @a shownWidth is how wide the
 *  whole picture is on the page, in points (0 when not known), which is what
 *  says whether it is already sharp enough for print and warns if so.
 *
 *  Returns the bigger picture, @a factor saying by how much; null when
 *  cancelled. MainWindow::applyUpscale() puts it in. */
QImage upscale(QWidget *parent, const QImage &picture, double shownWidth, int *factor);

/** What §14.50 Magic Grab hands back. */
struct Grab
{
    enum Kind { None, LiftOut, Cutout, Subject };
    Kind kind = None;
    /** The object, at the picture's own size: Grayscale8, 255 in, 0 out. */
    QImage mask;
    /** For LiftOut: the picture with everything but the object transparent,
     *  the picture's own size, so it lies exactly over it. */
    QImage piece;
    /** For LiftOut: the picture with the object gone and the hole filled. */
    QImage filled;
};

/** §14.50 Magic Grab (JAN-1093): click on something in @a picture, or drag a
 *  box round it, and MobileSAM, on this computer, finds its outline. Lift
 *  Out hands back the object on its own and the picture with the hole
 *  filled by Magic Eraser's model; Use as Cutout hands back the outline for
 *  Cutout to keep. Kind None when cancelled. MainWindow::applyMagicGrab()
 *  and applyGrabCutout() put either in the publication as one undo step. */
Grab magicGrab(QWidget *parent, const QImage &picture);

/** Auto Focus's question (JAN-1094), put as Magic Grab puts its own: which
 *  is the subject of @a picture, to be kept sharp? It opens on a guess and
 *  the clicks correct it. The subject's outline at the picture's size
 *  (Grayscale8, 255 on the subject), or null when cancelled. */
QImage chooseSubject(QWidget *parent, const QImage &picture);

/** §14.17 QR Code Content:the seven code types, each with its own fields.
 *  @a objectId empty means "a code that has not been made yet": the settings
 *  are edited into @a settings and nothing is written to the publication, which
 *  is what Insert ▸ QR Code needs. */
bool qrContent(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QString &objectId, Pic::QrSettings *settings = nullptr);

/** The shared `just a...` picture library picker — Insert ▸ Picture ▸ From
 *  Library (docs/CARRY-OVER.md §1). Returns the chosen path, or empty. */
QString pickFromLibrary(QWidget *parent);

/** Create with AI (docs/CARRY-OVER.md §1): asks for the description and
 *  nothing else. Returns the prompt, or empty when the dialog was cancelled or
 *  left blank.
 *
 *  There is no provider to choose and no key to type, which is the whole of
 *  JAN-284: one free provider, named in the dialog so a person knows where the
 *  picture is coming from, and no field anywhere that holds a credential. */
QString aiPrompt(QWidget *parent);

} // namespace PictureDialogs

#pragma once

#include "Mask.h"

#include <QColor>
#include <QImage>
#include <QJsonObject>

// Cutout — PagePlus's Image Cutout Studio, renamed by docs/CLEAN-ROOM.md.
//
// `X9` p. 85: paint over what to keep and what to discard, or remove a
// uniform background in one go, then feather the edge or lay the result over a
// matte colour.
//
// Like the filter stack this is **non-destructive and stored on the object**:
// the strokes and the tolerance are the document, and the transparent picture
// is computed when it is drawn. The current Python PAGEdesigner's
// `cutout_studio()` stores the cut-out bitmap as a new asset
// (docs/CARRY-OVER.md §2), which cannot be adjusted afterwards and doubles the
// file's size. Keeping the strokes means a cutout can be reopened a week later
// and the brush eased off.
namespace Pic {

/** How the background is decided. */
enum class CutoutMode {
    /** Nothing is cut out. */
    Off,
    /** Pixels near enough to a sampled colour go, wherever they are in the
     *  picture — the "uniform background" case, and the one that does a flat
     *  studio backdrop in one click. */
    UniformColour,
    /** The same colour test, but only over the region connected to the edges
     *  of the picture, so a sky-blue jumper in front of a sky-blue wall keeps
     *  the jumper. */
    ConnectedToEdge,
    /** Seeded: the keep and discard brushes decide, and every other pixel goes
     *  with whichever seed colour it is nearer. */
    Brushed,
    /** An object Magic Grab found (JAN-1093): `keep` starts from its
     *  outline, as a coverage map, and everything else goes. The keep brush
     *  adds to it and the discard brush takes away, as in the other modes. */
    Object,
};

QString cutoutModeToken(CutoutMode mode);
CutoutMode cutoutModeFromToken(const QString &token, bool *ok = nullptr);

/** A cutout, as it is stored on a picture. */
struct Cutout
{
    CutoutMode mode = CutoutMode::Off;
    /** The colour counted as background, for the two colour modes. An invalid
     *  colour means "sample the picture's corners", which is what the dialog
     *  starts from and what makes one click enough. */
    QColor background;
    /** How far from `background` still counts as background, 0…1 over the
     *  diagonal of the RGB cube. */
    double tolerance = 0.15;
    /** Brushed over to keep, and brushed over to discard. Both are additive
     *  stroke lists; `Mask::add` within a stroke still works, so a slip can be
     *  rubbed out of either. */
    Mask keep;
    Mask discard;
    /** Soften the cut edge, as a fraction of the picture's longer side —
     *  §14.15's Feather. */
    double feather = 0.0;
    /** A colour to lay the cut-out picture over instead of transparency —
     *  §14.15's Matte. Invalid for transparent, which is the default. */
    QColor matte;

    bool isOn() const { return mode != CutoutMode::Off; }
    /** @a image with the background made transparent, or laid over the matte.
     *  Returns @a image unchanged when the cutout is off. */
    QImage apply(const QImage &image) const;
    /** The alpha the cutout computes, on its own — what §14.15's preview
     *  shows as a tint and what `apply()` uses. */
    QImage alpha(const QImage &image) const;
    /** A short string that changes whenever the cutout would produce a
     *  different picture, for the image cache. */
    QString fingerprint() const;

    QJsonObject toJson() const;
    static Cutout fromJson(const QJsonObject &o);
};

/** The colour the corners of @a image agree on, or an invalid colour when they
 *  do not. This is what "uniform background" means in practice, and sampling
 *  all four corners rather than one is what stops a photograph with a dark
 *  vignette from deciding its background is black. */
QColor sampleBackground(const QImage &image);

} // namespace Pic

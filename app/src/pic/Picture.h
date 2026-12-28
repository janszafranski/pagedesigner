#pragma once

#include "Cutout.h"
#include "PhotoFilter.h"

#include <QJsonObject>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>

// A placed picture: how it sits in its frame, how it is cropped, and what has
// been done to it.
//
// A picture object has two rectangles and they are not the same thing. The
// **frame** is the object's box — what the handles resize, what text wraps
// around, what a crop outline is relative to. The **content rectangle** is
// where the picture's own pixels land inside that frame, which depends on the
// scaling mode, the alignment, and any pan and zoom the person has applied.
//
// Everything in section G that moves a picture about goes through
// `contentRect()`:
//
//   - Scaling and alignment (§9.16's four modes and six alignments);
//   - Pan and Zoom Within Frame (§9.17's two controls);
//   - Square Crop in both of its modes (§9.18) — Crop Frame moves the frame
//     and keeps the content where it was on the page, Crop Content moves the
//     content inside a frame that stays put;
//   - the effective-resolution readout, which is the picture's pixel count
//     over the content rectangle's size.
//
// One function, so those five cannot disagree about where the picture is.
namespace Pic {

/** How a picture is sized to its frame — §9.16's Scaling dropdown and
 *  `X5` p. 173's four values. */
enum class Fit {
    /** Fit entirely inside the frame: the whole picture shows and there is
     *  space at two edges. PagePlus calls it Scale to Minimum. */
    ScaleToMinimum,
    /** Fill the frame: no space, and the picture is cropped on two edges. The
     *  default, and what a picture frame is usually for. */
    ScaleToMaximum,
    /** Ignore the aspect ratio and fill the frame exactly. */
    StretchToFit,
    /** The picture at its own size, wherever the alignment puts it. */
    NoScale,
};

QString fitToken(Fit fit);
Fit fitFromToken(const QString &token, bool *ok = nullptr);
QString fitName(Fit fit);

/** Whether the bits live in the publication or in a file beside it (`X9`
 *  p. 80, and parity G's "embed or link"). */
enum class Link {
    /** The picture is in the publication: it travels with the file, the file
     *  is big, and nothing can go missing. */
    Embedded,
    /** The publication holds a path: the file stays small, the picture can be
     *  edited in another application and updated here, and it can go
     *  missing. */
    Linked,
};

QString linkToken(Link link);
Link linkFromToken(const QString &token, bool *ok = nullptr);

/** Everything about a placed picture that is not its box. */
struct Settings
{
    Link link = Link::Linked;
    Fit fit = Fit::ScaleToMaximum;
    /** Where the picture sits in the frame when it does not fill it. Only the
     *  horizontal and vertical components are read. */
    Qt::Alignment alignment = Qt::AlignCenter;
    /** Pan within the frame, in points. Added to wherever the fit and the
     *  alignment put the content. */
    QPointF pan;
    /** Zoom within the frame — §9.17's 100…800% slider. Multiplies whatever
     *  size the fit worked out, so zooming a stretched picture and zooming a
     *  letterboxed one both do what they look like they should. */
    double zoom = 1.0;
    /** Straighten, in degrees, −45…45 (§9.17). Turns the picture **inside**
     *  the frame, which is what makes it straightening rather than rotating:
     *  the frame stays square to the page and the horizon comes level. */
    double straighten = 0.0;
    /** Soften the crop's edge, in points — §9.18's and §9.19's Feather, which
     *  `X5` p. 80 describes as applied outside the crop outline.
     *
     *  Not part of `fingerprint()` and not part of `isUntouched()`, because it
     *  is applied when the picture is drawn into its frame rather than to the
     *  picture's own pixels: the same decoded photograph serves a feather of
     *  nought and a feather of twelve. */
    double cropFeather = 0.0;

    /** The filter stack and the cutout, both non-destructive. */
    Stack filters;
    Cutout cutout;

    /** What the linked file looked like when the picture was last read: its
     *  size and its modification time. "Update on change" compares these with
     *  the file on disk, and a linked picture whose file has been edited is
     *  what the Images panel reports as out of date. */
    qint64 fileSize = 0;
    qint64 fileModified = 0;

    /** The picture's own pixel dimensions, remembered so that the effective
     *  resolution and the fit can be worked out without decoding the file —
     *  which matters on a hundred-page publication whose pictures are all
     *  linked and several of them missing. */
    int pixelWidth = 0;
    int pixelHeight = 0;

    bool isEmbedded() const { return link == Link::Embedded; }
    /** True when nothing here changes the picture: no filters, no cutout, no
     *  straightening. */
    bool isUntouched() const;
    /** A short string that changes whenever the processed picture would
     *  differ — the image cache's key. */
    QString fingerprint() const;

    QJsonObject toJson() const;
    static Settings fromJson(const QJsonObject &o);
};

/** One of §9.16's fourteen picture-frame shapes, by the Tools rail's own id —
 *  "rectangle-frame", "arch-frame", and so on.
 *
 *  Twelve of the fourteen are Smart Shapes and so cost nothing: the frame is a
 *  picture with a `shapeId`, and the shape table draws it. The arch and the
 *  bevel are not in that table — the 24 Smart Shapes are Jan's own list and
 *  section B's count, and adding two to it to serve a picture frame would be
 *  the wrong tail wagging the wrong dog — so those two carry a path of their
 *  own, and a frame made from one gets it as a crop outline. Either way the
 *  outline goes through `PageObject::localPath()` and nothing downstream
 *  knows the difference. */
struct FrameShape
{
    /** The rail's id. */
    QString id;
    QString label;
    /** The Smart Shape that draws it, or empty when `path()` does. */
    QString shapeId;
    /** Parameter overrides for that shape — a rounded frame is the rectangle
     *  shape with its corner radius turned up. */
    QVector<double> parameters;
};

const QVector<FrameShape> &frameShapes();
const FrameShape *frameShape(const QString &id);
/** The outline of a frame shape that is not a Smart Shape, in a box of
 *  @a size with its top left at the origin. Empty for the twelve that are. */
QPainterPath frameShapePath(const QString &id, const QSizeF &size);

/** Where the picture's pixels land inside @a frame.
 *
 *  @a natural is the picture's size in points at its own resolution, which is
 *  what `NoScale` means and what nothing else uses. A null or empty natural
 *  size gives back the frame, which is the honest answer for a frame with no
 *  picture in it. */
QRectF contentRect(const QRectF &frame, const QSizeF &natural, const Settings &settings);

/** How much of the content falls outside the frame on each side, in points —
 *  §9.18's four Crop spin boxes. Negative where the content stops short of the
 *  frame edge, which is what a letterboxed picture does. */
void cropAmounts(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                 double *left, double *right, double *top, double *bottom);

/** The pan that puts @a crop points of the picture outside @a frame's left
 *  edge, leaving the other three as they are — what typing into §9.18's Crop
 *  Left box has to do. */
QPointF panForCrop(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                   Qt::Edge edge, double crop);

/** The effective resolution of the placed picture, in dots per inch: its pixel
 *  count over the content rectangle's size. §9.17's Resolution label shows
 *  this, warns below 150 and calls it a problem below 96. Zero when the
 *  picture's pixel size is not known. */
double effectiveDpi(const QRectF &frame, const QSizeF &natural, const Settings &settings);

/** Pan and zoom clamped so that a filling picture cannot be dragged off its
 *  own frame: there is no position where a `ScaleToMaximum` picture should
 *  show frame where picture ought to be. Returns the clamped pan. */
QPointF clampPan(const QRectF &frame, const QSizeF &natural, const Settings &settings);

/** @a settings with the zoom and pan changed so that, in @a frame, the
 *  content lands exactly on @a content (in the same coordinates as @a frame).
 *  Square Crop's Crop Frame mode: the frame closes in and the pixels stay the
 *  size they were and where they were, so what the edge passed is hidden
 *  rather than squeezed in (`X9` p. 80, JAN-1049). */
Settings keepContent(const QRectF &frame, const QSizeF &natural, const Settings &settings,
                     const QRectF &content);

} // namespace Pic

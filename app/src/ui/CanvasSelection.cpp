// The Lasso, the Polygonal Lasso, the Rectangle Select and Ellipse Select
// tools, and the pixel selection they leave on a picture (JAN-1047, JAN-1059,
// JAN-1060). The same class as CanvasView.cpp, split where the
// subject changes, as CanvasTools.cpp and CanvasColour.cpp are.
//
// One gesture, two meanings, decided by what the drag reaches:
//
//   - **On a picture** — started on it, or reaching it from beside it
//     (JAN-1054) — the area dragged out becomes a selection of that
//     picture's pixels: marching ants that stay after the release, until Esc,
//     Deselect All or a click away. Fill, Delete, Cut, Copy and a colour from
//     the Colour or Swatches panel then change only what is inside them. That
//     is Pinta's model (`Pinta.Core/Classes/Document/DocumentSelection.cs`:
//     one selection path per document, combined by mode; `Pinta.Tools/Tools/
//     SelectTool.cs` for the press/drag/release and the modifiers) and Krita's
//     (`libs/ui/tool/kis_selection_tool_helper.cpp`, the four actions
//     Replace / Add / Subtract / Intersect). Read, not copied: this tree has no
//     licence file, so it is reimplemented.
//   - **When it reaches no picture**, it selects the objects it reaches — Inkscape's
//     rubberband (`src/ui/tools/select-tool.cpp`, touch vs. enclose) — so
//     several can be moved or coloured together.
//
// The keys are PhotoCraft's marquee (JAN-1059): the mode is latched when the
// button goes down — Shift adds, Alt subtracts, both intersect — and with no
// ants on show, or once pressed again after the press, Shift squares the box
// and Alt draws it from the centre; Space held moves it. Ported under MIT,
// see docs/THIRD-PARTY.md section 3 and the functions that name their source.
//
// The selection is kept in the picture's own frame, not in page points, so it
// travels with the picture when the picture is moved, and it is clipped to the
// part of the frame the picture is drawn in.

#include "CanvasView.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "../pic/ImageStore.h"
#include "../pic/Picture.h"
#include "../pic/SelectionMask.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

#include <cmath>
#include <utility>

using Doc::PageObject;

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

bool isSelectionTool(const QString &tool)
{
    return tool == QLatin1String("lasso") || tool == QLatin1String("rectangle-select")
        || tool == QLatin1String("ellipse-select");
}

using Mode = CanvasView::SelectionMode;

/** The mode a selection drag pressed with @a mods uses over the bar's @a bar.
 *  Shift adds, Alt (or Ctrl, which this tool has always taken for Alt, because
 *  Alt-drag moves the window on many Linux desktops) subtracts, both
 *  intersect. With nothing selected Alt has nothing to take from, so over
 *  Replace it starts a new selection.
 *  Ported from PhotoCraft, craft-libs `crates/behavior/src/geometry/
 *  selection_op.rs`, `SelectionOperation::resolve` (MIT). */
Mode resolveMode(Mode bar, Qt::KeyboardModifiers mods, bool hasSelection)
{
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & (Qt::AltModifier | Qt::ControlModifier);
    Mode mode = bar;
    if (shift && alt)
        mode = Mode::Intersect;
    else if (shift)
        mode = Mode::Add;
    else if (alt)
        mode = Mode::Subtract;
    if (alt && !hasSelection && bar == Mode::Replace
        && (mode == Mode::Subtract || mode == Mode::Intersect))
        return Mode::Replace;
    return mode;
}

/** The box dragged from @a start to @a end: @a square makes it a square of the
 *  drag's shorter side, @a centre draws it out from @a start.
 *  Ported from PhotoCraft, craft-libs `crates/behavior/src/geometry/
 *  marquee.rs`, `Constraint::marquee_corners` (the Free style) (MIT). Page
 *  points, not pixels, so there is no `square_pixels` rounding to follow. */
QRectF marqueeBox(const QPointF &start, const QPointF &end, bool square, bool centre)
{
    QPointF e = end;
    if (square) {
        const double dx = end.x() - start.x();
        const double dy = end.y() - start.y();
        const double m = qMin(qAbs(dx), qAbs(dy));
        e = QPointF(start.x() + (dx < 0 ? -m : m), start.y() + (dy < 0 ? -m : m));
    }
    if (!centre)
        return QRectF(start, e).normalized();
    const QPointF d = e - start;
    return QRectF(start - d, start + d).normalized();
}

/** How near a click must be to the first or the last corner to close the
 *  Polygonal Lasso's outline, in screen pixels (PhotoCraft: the tool's slop). */
constexpr double kPolygonReach = 3.0;

// Ported from PhotoCraft, craft-libs `crates/behavior/src/geometry/lock.rs`,
// `polygon_step()` (MIT; docs/THIRD-PARTY.md).
/** Shift's corner: @a point moved onto the horizontal, vertical or 45° line
 *  through @a from. With the shorter offset at most half the longer one it
 *  goes onto the axis and keeps its coordinate along it; otherwise onto the
 *  diagonal, at the shorter offset on both axes. */
QPointF polygonStep(const QPointF &from, const QPointF &point)
{
    const QPointF delta = point - from;
    if (!qIsFinite(delta.x()) || !qIsFinite(delta.y()) || delta.isNull())
        return point;
    const double ax = qAbs(delta.x());
    const double ay = qAbs(delta.y());
    if (ay * 2.0 <= ax)
        return QPointF(point.x(), from.y());
    if (ax * 2.0 <= ay)
        return QPointF(from.x(), point.y());
    const double shorter = qMin(ax, ay);
    return from + QPointF(std::copysign(shorter, delta.x()), std::copysign(shorter, delta.y()));
}

/** The part of @a object's frame its picture is drawn in, in frame points. */
QPainterPath visibleInFrame(const Doc::Publication *publication, const PageObject &object)
{
    const QRectF frame(QPointF(0, 0), object.box.normalized().size());
    const QSizeF natural = Doc::pictureNaturalSize(publication, object);
    const QRectF content = natural.isEmpty()
        ? frame
        : Pic::contentRect(frame, natural, object.picture).intersected(frame);
    QPainterPath path;
    if (!content.isEmpty())
        path.addRect(content);
    return path;
}

/** @a mask, a coverage mask, as an alpha mask QPainter composes with. */
QImage alphaOf(const QImage &mask)
{
    QImage alpha = mask.copy();
    alpha.reinterpretAsFormat(QImage::Format_Alpha8);
    return alpha;
}

/** The pixels of @a image inside @a mask, transparent elsewhere. */
QImage maskedPixels(const QImage &image, const QImage &mask)
{
    QImage piece = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&piece);
    p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    p.drawImage(0, 0, mask);
    return piece;
}

/** @a mask moved by @a inPixels, a transform in its own pixels, resampled
 *  unless @a exact. */
QImage movedMask(const QImage &mask, const QTransform &inPixels, bool exact)
{
    QImage out(mask.size(), QImage::Format_Alpha8);
    out.fill(0);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform, !exact);
        p.setTransform(inPixels);
        p.drawImage(0, 0, alphaOf(mask));
    }
    out.reinterpretAsFormat(QImage::Format_Grayscale8);
    return out;
}

/** Whether @a inPixels lands each pixel on one pixel: a whole-pixel move, a
 *  flip, a quarter turn. */
bool onTheGrid(const QTransform &inPixels)
{
    return inPixels.type() <= QTransform::TxRotate
        && qFuzzyCompare(qAbs(inPixels.m11()) + qAbs(inPixels.m12()), 1.0);
}

} // namespace

const char *CanvasView::pixelsMime()
{
    return "application/x-pagedesigner-pixels";
}

QTransform CanvasView::frameToPage(const PageObject &object)
{
    const QRectF box = object.box.normalized();
    return QTransform::fromTranslate(box.left(), box.top()) * object.transform();
}

CanvasView::PicturePixels CanvasView::picturePixels(const PageObject &object) const
{
    PicturePixels out;
    if (!m_publication || object.type != Doc::ObjectType::Picture)
        return out;
    // The picture as placed, before its filters, cutout and straightening:
    // those are settings applied on top, and they apply to the edited picture
    // as they did to the old one.
    const Pic::Bits bits = Doc::pictureBits(m_publication, object);
    if (bits.image.isNull())
        return out;
    if (!pictureToPixel(object, bits.image.size(), &out.pageToPixel))
        return out;
    out.image = bits.image.convertToFormat(QImage::Format_ARGB32);
    out.visible = frameToPage(object).map(visibleInFrame(m_publication, object));
    return out;
}

bool CanvasView::pictureToPixel(const PageObject &object, const QSize &imageSize,
                                QTransform *pageToPixel) const
{
    const QSizeF image = imageSize;

    // Page → frame → where the picture is drawn in the frame → its pixels,
    // the renderer's own chain (Render.cpp, the Picture case) run backwards.
    const QRectF box = object.box.normalized();
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, object);
    const QRectF content =
        Pic::contentRect(QRectF(QPointF(0, 0), box.size()), natural, object.picture);
    if (content.isEmpty())
        return false;
    // Straightening turns the picture inside a bigger, turned image
    // (Pic::Store::processed); the point is turned back the other way.
    QSizeF drawn = image;
    QTransform turn;
    if (!qFuzzyIsNull(object.picture.straighten)) {
        turn.rotate(object.picture.straighten);
        drawn = turn.mapRect(QRectF(QPointF(0, 0), drawn)).size();
    }
    *pageToPixel = frameToPage(object).inverted()
        * QTransform::fromTranslate(-content.left(), -content.top())
        * QTransform::fromScale(drawn.width() / content.width(),
                                drawn.height() / content.height())
        * QTransform::fromTranslate(-drawn.width() / 2.0, -drawn.height() / 2.0)
        * turn.inverted()
        * QTransform::fromTranslate(image.width() / 2.0, image.height() / 2.0);
    return true;
}

bool CanvasView::replacePicture(const PageObject &object, const QImage &image,
                                const QString &undoName)
{
    if (!m_publication || !m_undo)
        return false;
    const QString uri = Pic::toDataUri(image);
    if (uri.isEmpty())
        return false;
    // Embedded, never written back: a linked picture's file is somebody's
    // photograph on disk, and editing part of it on a page must not change
    // it everywhere else it is used.
    PageObject edited = object;
    m_undo->begin();
    edited.source = QStringLiteral("asset:") + m_publication->addAsset(uri);
    edited.picture.link = Pic::Link::Embedded;
    edited.picture.fileSize = 0;
    edited.picture.fileModified = 0;
    edited.picture.pixelWidth = image.width();
    edited.picture.pixelHeight = image.height();
    m_publication->updateObject(edited);
    m_undo->commit(undoName);
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

QImage CanvasView::pixelMask(const PageObject &object, const PicturePixels &pixels) const
{
    if (object.id != m_pixelPicture || pixels.image.isNull())
        return {};
    // A coverage mask is the selection; one made for pixels the picture no
    // longer has falls back to its outline.
    if (m_pixelCoverage.size() == pixels.image.size())
        return m_pixelCoverage;
    return rasterise(pixelSelection(), pixels, m_pixelSmooth);
}

QImage CanvasView::rasterise(const QPainterPath &pageArea, const PicturePixels &pixels,
                             bool smooth)
{
    QImage mask(pixels.image.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter p(&mask);
    p.setRenderHint(QPainter::Antialiasing, smooth);
    p.setTransform(pixels.pageToPixel);
    p.fillPath(pageArea, Qt::white);
    return mask;
}

QImage CanvasView::pixelSelectionMask() const
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    return object ? pixelMask(*object, picturePixels(*object)) : QImage();
}

void CanvasView::eraseByMask(QImage &image, const QImage &mask)
{
    // Each pixel loses as much of its opacity as it is selected.
    QPainter p(&image);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.drawImage(0, 0, alphaOf(mask));
}

void CanvasView::setPixelCoverage(const PageObject &object, const PicturePixels &pixels,
                                  const QImage &mask)
{
    const QTransform pixelToFrame =
        pixels.pageToPixel.inverted() * frameToPage(object).inverted();
    setPixelArea(object.id, pixelToFrame.map(Pic::maskOutline(mask)), false, mask);
    // PhotoCraft's warning (`no_pixels_above_half`): a selection the ants
    // cannot show is still there.
    if (hasPixelSelection() && m_pixelArea.isEmpty())
        Q_EMIT hint(QStringLiteral("No pixels are more than 50% selected, so the marching ants "
                                   "do not show. Fill, Delete and Cut still work partly."));
}

// ----------------------------------------------------------------- state ---

QPainterPath CanvasView::pixelSelection() const
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    return object ? frameToPage(*object).map(m_pixelArea) : QPainterPath();
}

void CanvasView::selectPixels(const QString &pictureId, const QPainterPath &pageArea,
                              SelectionMode mode, bool smooth, double feather)
{
    const PageObject *object = m_publication ? m_publication->object(pictureId) : nullptr;
    if (!object)
        return;
    // A feathered area, or one combined with a soft selection, is combined
    // as coverage (JAN-1063): PhotoCraft feathers the new shape on its own
    // and then combines it (`select.rect`, `combine_band`).
    const bool soft = pictureId == m_pixelPicture && !m_pixelCoverage.isNull();
    if (feather > 0 || (soft && mode != SelectionMode::Replace)) {
        const PicturePixels pixels = picturePixels(*object);
        if (!pixels.image.isNull()) {
            const QImage shape = Pic::combineMasks(
                rasterise(pixels.visible, pixels, false),
                Pic::featherMask(rasterise(pageArea, pixels, smooth), feather),
                Pic::MaskMode::Intersect);
            const QImage had = pictureId == m_pixelPicture ? pixelMask(*object, pixels) : QImage();
            setPixelCoverage(*object, pixels,
                             Pic::combineMasks(had, shape, Pic::MaskMode(int(mode))));
            return;
        }
    }
    const QPainterPath local = frameToPage(*object).inverted().map(pageArea);
    // A different picture starts again whatever the mode: a selection is of
    // one picture's pixels.
    const QPainterPath was = pictureId == m_pixelPicture ? m_pixelArea : QPainterPath();
    QPainterPath area;
    switch (mode) {
    case SelectionMode::Replace:
        area = local;
        break;
    case SelectionMode::Add:
        area = was.united(local);
        break;
    case SelectionMode::Subtract:
        area = was.subtracted(local);
        break;
    case SelectionMode::Intersect:
        area = was.intersected(local);
        break;
    }
    // Curved once an ellipse went in, until a Replace or another picture.
    smooth = smooth
        || (m_pixelSmooth && mode != SelectionMode::Replace && pictureId == m_pixelPicture);
    setPixelArea(pictureId, area.intersected(visibleInFrame(m_publication, *object)).simplified(),
                 smooth);
}

void CanvasView::setPixelArea(const QString &pictureId, const QPainterPath &frameArea,
                              bool smooth, const QImage &coverage)
{
    if (frameArea.isEmpty() && Pic::maskBounds(coverage).isEmpty()) {
        clearPixelSelection();
        return;
    }
    m_pixelSmooth = smooth;
    m_pixelPicture = pictureId;
    m_pixelArea = frameArea;
    m_pixelCoverage = coverage;
    // Only a drag that reached past the picture has any; commitSelectionArea()
    // sets it again after this.
    m_pixelOverhang = QPainterPath();
    if (!m_antsTimer) {
        m_antsTimer = new QTimer(this);
        m_antsTimer->setInterval(150);
        connect(m_antsTimer, &QTimer::timeout, this, [this] {
            m_antsPhase = (m_antsPhase + 1) % 8;
            viewport()->update();
        });
    }
    m_antsTimer->start();
    setSelection({pictureId});
    viewport()->update();
    Q_EMIT pixelSelectionChanged();
}

void CanvasView::clearPixelSelection()
{
    if (!hasPixelSelection())
        return;
    // Kept for Select ▸ Reselect, as PhotoCraft finds the last selection in
    // its history (`select.reselect`).
    m_lastPixels = {m_pixelPicture, m_pixelArea, m_pixelSmooth, m_pixelCoverage};
    m_pixelPicture.clear();
    m_pixelArea = QPainterPath();
    m_pixelCoverage = QImage();
    m_pixelOverhang = QPainterPath();
    m_pixelSmooth = false;
    m_antsPivotSet = false;
    if (m_antsTimer)
        m_antsTimer->stop();
    viewport()->update();
    Q_EMIT pixelSelectionChanged();
}

void CanvasView::selectAllPixels()
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    if (!object)
        return;
    selectPixels(object->id, frameToPage(*object).map(visibleInFrame(m_publication, *object)),
                 SelectionMode::Replace);
}

void CanvasView::invertSelection()
{
    if (!m_publication)
        return;
    if (const PageObject *object =
            hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr) {
        if (!m_pixelCoverage.isNull()) {
            // Each pixel as unselected as it was selected.
            const PicturePixels pixels = picturePixels(*object);
            if (!pixels.image.isNull()) {
                setPixelCoverage(*object, pixels,
                                 Pic::combineMasks(rasterise(pixels.visible, pixels, false),
                                                   pixelMask(*object, pixels),
                                                   Pic::MaskMode::Subtract));
                return;
            }
        }
        const QTransform toPage = frameToPage(*object);
        const QPainterPath rest =
            visibleInFrame(m_publication, *object).subtracted(m_pixelArea);
        selectPixels(object->id, toPage.map(rest), SelectionMode::Replace, m_pixelSmooth);
        return;
    }
    QStringList ids;
    for (const PageObject &o : m_publication->objects()) {
        if (o.hidden || !m_publication->isSelectable(o) || m_selection.contains(o.id))
            continue;
        for (const QString &id : pickFor(o.id)) {
            if (!ids.contains(id) && !m_selection.contains(id))
                ids.append(id);
        }
    }
    setSelection(ids);
}

// --------------------------------------------------------- the pixels ---

bool CanvasView::fillPixelSelection(const Ink::Colour &colour)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    if (!object)
        return false;
    PicturePixels pixels = picturePixels(*object);
    if (pixels.image.isNull())
        return false;
    // Each pixel takes the colour by how much of it is selected — an
    // anti-aliased or feathered edge blends (JAN-1063), as PhotoCraft's Fill
    // does through its selection mask.
    QImage paint(pixels.image.size(), QImage::Format_ARGB32_Premultiplied);
    paint.fill(Ink::display(colour, m_publication->inkContext()));
    {
        QPainter p(&paint);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.drawImage(0, 0, alphaOf(pixelMask(*object, pixels)));
    }
    {
        QPainter p(&pixels.image);
        p.drawImage(0, 0, paint);
    }
    if (m_pixelOverhang.isEmpty() || !m_undo)
        return replacePicture(*object, pixels.image, QStringLiteral("Fill Selection"));

    // Past the picture there are no pixels to paint, so that part becomes a
    // filled shape just above the picture — the bucket's answer for a closed
    // area (fillRegion()) — and both are one undo step (JAN-1102). Copied
    // out first: replacePicture() changes the object the pointer is into.
    const PageObject picture = *object;
    const QPainterPath overhang = frameToPage(picture).map(m_pixelOverhang);
    m_undo->begin();
    replacePicture(picture, pixels.image, QStringLiteral("Fill Selection"));
    fillRegion(picture, overhang, colour);
    m_undo->commit(QStringLiteral("Fill Selection"));
    m_undo->breakMerge();
    return true;
}

bool CanvasView::copyPixels(bool cut)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    if (!object)
        return false;
    PicturePixels pixels = picturePixels(*object);
    if (pixels.image.isNull())
        return false;
    const QImage mask = pixelMask(*object, pixels);
    const QRect crop = Pic::maskBounds(mask);
    if (crop.isEmpty())
        return false;

    // Only what is inside the ants, as much as it is selected; the rest of
    // the box is transparent, so a lasso's loop pastes as the loop and not as
    // its bounding rectangle.
    const QImage out =
        maskedPixels(pixels.image, alphaOf(mask)).copy(crop).convertToFormat(QImage::Format_ARGB32);
    // Where it came from on the page, so Paste puts it back in place, as a
    // paint program pastes onto the spot the pixels were copied from.
    const QRectF where = pixels.pageToPixel.inverted().mapRect(QRectF(crop));
    auto *data = new QMimeData;
    data->setImageData(out);
    data->setData(QLatin1String(pixelsMime()),
                  QJsonDocument(QJsonArray{where.x(), where.y(), where.width(), where.height()})
                      .toJson(QJsonDocument::Compact));
    QGuiApplication::clipboard()->setMimeData(data);

    if (!cut) {
        Q_EMIT hint(QStringLiteral("The selected pixels are copied. Paste puts them on the "
                                   "page as a picture of their own."));
        return true;
    }
    eraseByMask(pixels.image, mask);
    if (!replacePicture(*object, pixels.image, QStringLiteral("Cut Pixels")))
        return false;
    // Cut deselects, as PhotoCraft's does (`edit.cut`: `doc.selection =
    // None`); Reselect brings the ants back.
    clearPixelSelection();
    return true;
}

// ------------------------------------------- moving and turning the ants ---
//
// JAN-1062. Ported from PhotoCraft (MIT; docs/THIRD-PARTY.md): a drag inside
// the ants with a selection tool moves the outline; Ctrl-drag cuts the pixels
// out and moves them, Ctrl+Alt a copy; Flip and Rotate then act on those
// pixels. PhotoCraft floats the pixels as a piece until it is dropped; here
// the piece is put down when the button goes up, so each drag and each turn
// is one undo entry on the picture.

namespace {

/** @a v rounded to -1, 0 or 1 when it is that within rounding error. */
bool unit(double &v)
{
    const double r = std::round(v);
    if (qAbs(v - r) > 1e-6 || qAbs(r) > 1)
        return false;
    v = r;
    return true;
}

} // namespace

QTransform CanvasView::pixelExact(const QTransform &pageToPixel, const QTransform &pageT)
{
    // In the picture's pixels, the same move: page ← pixel, the move, page →
    // pixel. A move by whole pixels and a flip or quarter turn landing on
    // pixel corners copy pixels exactly, where 0.4 of a pixel would blur
    // every one of them.
    QTransform t = pageToPixel.inverted() * pageT * pageToPixel;
    double m11 = t.m11(), m12 = t.m12(), m21 = t.m21(), m22 = t.m22();
    if (unit(m11) && unit(m12) && unit(m21) && unit(m22) && t.type() <= QTransform::TxRotate)
        t = QTransform(m11, m12, m21, m22, std::round(t.dx()), std::round(t.dy()));
    return pageToPixel * t * pageToPixel.inverted();
}

// Ported from PhotoCraft, `crates/engine-core/src/cmd/select_extra_cmds.rs`,
// `transform_selection` (the outline) and `crates/engine-core/src/cmd/
// transform_cmds.rs`, `edit.transform` on a selection (the pixels it
// holds), and `crates/ui-egui/src/canvas/tools/selection.rs`, `begin_drag`
// with `finish_drag` for the cut, the copy and putting the piece down (MIT).
bool CanvasView::transformSelectedPixels(const QTransform &pageT, bool copy,
                                         const QString &undoName)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    if (!object)
        return false;
    PicturePixels pixels = picturePixels(*object);
    if (pixels.image.isNull())
        return false;
    const QTransform exact = pixelExact(pixels.pageToPixel, pageT);
    if (exact.isIdentity())
        return false;
    const QTransform inPixels = pixels.pageToPixel.inverted() * exact * pixels.pageToPixel;
    const QImage mask = alphaOf(pixelMask(*object, pixels));
    const QImage piece = maskedPixels(pixels.image, mask);
    QImage out = pixels.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&out);
        if (!copy) {
            // A cut leaves transparency where the pixels were, as
            // PhotoCraft's does on a layer without a background.
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.drawImage(0, 0, mask);
        }
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.setRenderHint(QPainter::SmoothPixmapTransform, !onTheGrid(inPixels));
        p.setTransform(inPixels);
        p.drawImage(0, 0, piece);
    }
    if (!replacePicture(*object, out.convertToFormat(QImage::Format_ARGB32), undoName))
        return false;
    moveAnts(exact);
    return true;
}

void CanvasView::moveAnts(const QTransform &pageT)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    if (!object)
        return;
    if (!m_pixelCoverage.isNull()) {
        // A soft selection moves as its coverage, so its edge stays as soft.
        const PicturePixels pixels = picturePixels(*object);
        if (pixels.image.size() == m_pixelCoverage.size()) {
            const QTransform inPixels = pixels.pageToPixel.inverted() * pageT * pixels.pageToPixel;
            setPixelCoverage(*object, pixels,
                             Pic::combineMasks(rasterise(pixels.visible, pixels, false),
                                               movedMask(m_pixelCoverage, inPixels,
                                                         onTheGrid(inPixels)),
                                               Pic::MaskMode::Intersect));
            return;
        }
    }
    selectPixels(object->id, pageT.map(pixelSelection()), SelectionMode::Replace, m_pixelSmooth);
}

QPointF CanvasView::pixelSelectionMiddle() const
{
    // The middle of the whole pixels the ants take in, so that a flip lands
    // on the pixel grid even when the ants' edge does not.
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    const PicturePixels pixels = object ? picturePixels(*object) : PicturePixels();
    if (pixels.image.isNull())
        return pixelSelection().boundingRect().center();
    const QRectF whole =
        pixels.pageToPixel.map(pixelSelection()).boundingRect().toAlignedRect();
    return pixels.pageToPixel.inverted().map(whole.center());
}

bool CanvasView::flipPixelSelection(Qt::Orientation orientation)
{
    const QPointF c = pixelSelectionMiddle();
    QTransform t = QTransform::fromTranslate(-c.x(), -c.y());
    t *= orientation == Qt::Horizontal ? QTransform::fromScale(-1, 1)
                                       : QTransform::fromScale(1, -1);
    t *= QTransform::fromTranslate(c.x(), c.y());
    return transformSelectedPixels(t, false,
                                   orientation == Qt::Horizontal
                                       ? QStringLiteral("Flip Horizontal")
                                       : QStringLiteral("Flip Vertical"));
}

bool CanvasView::rotatePixelSelection(double degrees)
{
    const QPointF c = pixelSelectionMiddle();
    QTransform t = QTransform::fromTranslate(-c.x(), -c.y());
    t *= QTransform().rotate(degrees);
    t *= QTransform::fromTranslate(c.x(), c.y());
    const QString name = degrees == 180 ? QStringLiteral("Rotate 180°")
        : degrees < 0                   ? QStringLiteral("Rotate Left")
                                        : QStringLiteral("Rotate Right");
    return transformSelectedPixels(t, false, name);
}

// Ported from PhotoCraft, craft-libs `crates/imaging/src/ui/select/drag.rs`,
// `drag_kind` (MIT): inside the ants, Ctrl without Shift drags the pixels
// (Ctrl+Alt a copy of them), and a press whose mode resolves to a new
// selection drags the outline. Shift or Alt alone still add or take away.
bool CanvasView::antsPress(Qt::KeyboardModifiers mods, const QPointF &page)
{
    if (!hasPixelSelection() || !pixelSelection().contains(page))
        return false;
    const bool cut = (mods & Qt::ControlModifier) && !(mods & Qt::ShiftModifier);
    const bool outline = !(mods & Qt::ControlModifier)
        && resolveMode(m_selectionMode, mods, true) == SelectionMode::Replace;
    if (!cut && !outline)
        return false;
    const PageObject *object = m_publication->object(m_pixelPicture);
    PicturePixels pixels = object ? picturePixels(*object) : PicturePixels();
    if (cut && pixels.image.isNull())
        return false;
    m_drag = cut ? Drag::MovePixels : Drag::MoveAnts;
    m_antsDragStart = m_antsDragEnd = page;
    m_antsDragToPixel =
        pixels.image.isNull() ? QTransform(0, 0, 0, 0, 0, 0) : pixels.pageToPixel;
    m_antsDragCopy = cut && (mods & Qt::AltModifier);
    m_antsDragMods = mods;
    m_antsDragPiece =
        cut ? maskedPixels(pixels.image, alphaOf(pixelMask(*object, pixels))) : QImage();
    m_dragMoved = false;
    setViewportCursor(QStringLiteral("move"));
    return true;
}

QRectF CanvasView::antsTurnBox() const
{
    if (!hasPixelSelection()
        || !(isSelectionTool(m_tool) || m_tool == QLatin1String("magic-wand")
             || m_tool == QLatin1String("polygonal-lasso"))
        || !m_polygon.isEmpty())
        return {};
    return pixelSelection().boundingRect();
}

QPointF CanvasView::antsRotationCentre() const
{
    return m_antsPivotSet ? m_antsPivot : pixelSelectionMiddle();
}

// JAN-1103: the ants' own turn handle and centre marker, the Pointer's pair
// for a picture's pixels. The turn is a cut, turned and put down, through the
// same transformSelectedPixels() the move and Arrange ▸ Rotate use.
bool CanvasView::antsTurnPress(QMouseEvent *event, const QPointF &page)
{
    const QRectF box = antsTurnBox();
    if (box.isNull())
        return false;
    const QPoint vp = event->position().toPoint();
    // Ctrl on the marker moves it, as on the Pointer's; anywhere else in the
    // ants Ctrl is still the drag that moves the pixels.
    if (event->modifiers() & Qt::ControlModifier) {
        if (!onPivotMarker(vp, antsRotationCentre()))
            return false;
        m_drag = Drag::PixelPivot;
        m_dragMoved = false;
        return true;
    }
    if (!onTurnKnob(vp, knobFor(antsRotationCentre(), QPolygonF(box), 0)))
        return false;
    const PageObject *object = m_publication->object(m_pixelPicture);
    if (!object)
        return false;
    if (object->locked) {
        Q_EMIT hint(QStringLiteral("That picture is locked. Unlock it to rotate its pixels."));
        return true;
    }
    PicturePixels pixels = picturePixels(*object);
    if (pixels.image.isNull()) {
        Q_EMIT hint(QStringLiteral("That picture has no pixels to rotate — its file is "
                                   "missing."));
        return true;
    }
    m_drag = Drag::RotatePixels;
    m_antsDragStart = m_antsDragEnd = page;
    m_antsDragToPixel = pixels.pageToPixel;
    m_antsDragCopy = false;
    m_antsDragMods = event->modifiers();
    m_antsDragPiece = maskedPixels(pixels.image, alphaOf(pixelMask(*object, pixels)));
    m_pivot = antsRotationCentre();
    m_dragAngle = qRadiansToDegrees(std::atan2(page.y() - m_pivot.y(), page.x() - m_pivot.x()));
    m_dragMoved = false;
    return true;
}

double CanvasView::antsDragAngle() const
{
    const QPointF at = m_antsDragEnd;
    double by = qRadiansToDegrees(std::atan2(at.y() - m_pivot.y(), at.x() - m_pivot.x()))
        - m_dragAngle;
    by = std::remainder(by, 360.0);
    if ((m_antsDragMods & Qt::ShiftModifier) && m_constrain > 0)
        by = std::round(by / m_constrain) * m_constrain;
    else
        by = softSnapAngle(by); // JAN-1112: pixels have no angle of their own
    return by;
}

QTransform CanvasView::antsDragTransform() const
{
    if (m_drag == Drag::RotatePixels) {
        QTransform turn = QTransform::fromTranslate(-m_pivot.x(), -m_pivot.y());
        turn *= QTransform().rotate(antsDragAngle());
        turn *= QTransform::fromTranslate(m_pivot.x(), m_pivot.y());
        return pixelExact(m_antsDragToPixel, turn);
    }
    const QPointF d = m_antsDragEnd - m_antsDragStart;
    const QTransform move = QTransform::fromTranslate(d.x(), d.y());
    // A picture with no pixels to read (a link that has gone) moves its ants
    // in points.
    return m_antsDragToPixel.isInvertible() ? pixelExact(m_antsDragToPixel, move) : move;
}

bool CanvasView::cancelAntsDrag()
{
    if (m_drag != Drag::MoveAnts && m_drag != Drag::MovePixels && m_drag != Drag::RotatePixels
        && m_drag != Drag::PixelPivot)
        return false;
    setFeedback(QString());
    m_drag = Drag::None;
    m_antsDragPiece = QImage();
    viewport()->update();
    applyCursor();
    return true;
}

// --------------------------------------- Modify, Grow, Similar, Reselect ---
//
// JAN-1063. Edit ▸ Modify Selection and Edit ▸ Select ▸ Grow, Similar and
// Reselect, PhotoCraft's Select menu (MIT; docs/THIRD-PARTY.md). The work is
// Pic::SelectionMask's; here it is applied to the picture's own pixels and
// kept to what of the picture its frame shows.

// Ported from PhotoCraft, `crates/engine-core/src/cmd/selection_cmds.rs`,
// `modify` (MIT).
bool CanvasView::modifyPixelSelection(SelectionModify op, double radius)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    const PicturePixels pixels = object ? picturePixels(*object) : PicturePixels();
    if (pixels.image.isNull())
        return false;
    const QImage mask = pixelMask(*object, pixels);
    const int whole = qMax(1, qRound(radius));
    QImage out;
    switch (op) {
    case SelectionModify::Expand:
        out = Pic::expandMask(mask, whole);
        break;
    case SelectionModify::Contract:
        out = Pic::contractMask(mask, whole);
        break;
    case SelectionModify::Feather:
        out = Pic::featherMask(mask, radius);
        break;
    case SelectionModify::Border:
        out = Pic::borderMask(mask, whole);
        break;
    case SelectionModify::Smooth:
        out = Pic::smoothMask(mask, whole);
        break;
    }
    setPixelCoverage(*object, pixels,
                     Pic::combineMasks(rasterise(pixels.visible, pixels, false), out,
                                       Pic::MaskMode::Intersect));
    if (!hasPixelSelection())
        Q_EMIT hint(QStringLiteral("No pixels are selected."));
    return true;
}

// Ported from PhotoCraft, `crates/engine-core/src/cmd/selection_cmds.rs`,
// `grow_similar` (MIT). The tolerance is the Magic Wand's, 32 unless changed.
bool CanvasView::growPixelSelection(bool contiguous)
{
    const PageObject *object =
        m_publication && hasPixelSelection() ? m_publication->object(m_pixelPicture) : nullptr;
    const PicturePixels pixels = object ? picturePixels(*object) : PicturePixels();
    if (pixels.image.isNull())
        return false;
    const QImage grown =
        Pic::growMask(pixels.image, pixelMask(*object, pixels), m_wandTolerance, contiguous);
    if (grown.isNull()) {
        Q_EMIT hint(QStringLiteral("No pixel is at least half selected, so there is no colour "
                                   "to grow from."));
        return false;
    }
    setPixelCoverage(*object, pixels,
                     Pic::combineMasks(rasterise(pixels.visible, pixels, false), grown,
                                       Pic::MaskMode::Intersect));
    return true;
}

bool CanvasView::canReselectPixels() const
{
    return !hasPixelSelection() && m_publication && !m_lastPixels.picture.isEmpty()
        && m_publication->object(m_lastPixels.picture);
}

// Ported from PhotoCraft, `crates/engine-core/src/cmd/extra_cmds.rs`,
// `select.reselect` and `reselect_target` (MIT): only with nothing selected,
// and only while the picture is there.
bool CanvasView::reselectPixels()
{
    if (!canReselectPixels())
        return false;
    const LastPixels last = m_lastPixels;
    setPixelArea(last.picture, last.area, last.smooth, last.coverage);
    return hasPixelSelection();
}

// ---------------------------------------------------------- the gestures ---

QString CanvasView::pictureAt(const QPointF &page) const
{
    if (!m_publication)
        return {};
    // The topmost *picture* there, looking through anything on top of it: on
    // a cover a headline's box can be bigger than the page, and a drag over
    // the photograph under it still means the photograph.
    const QVector<PageObject> &objs = m_publication->objects();
    for (int i = objs.size() - 1; i >= 0; --i) {
        const PageObject &o = objs.at(i);
        if (o.hidden || o.locked || !m_publication->isSelectable(o)
            || o.type != Doc::ObjectType::Picture || o.isEmptyPictureFrame())
            continue;
        if (frameToPage(o).map(visibleInFrame(m_publication, o)).contains(page))
            return o.id;
    }
    return {};
}

QString CanvasView::pictureReached(const QPainterPath &area, SelectionMode mode) const
{
    if (!m_publication)
        return {};
    const auto reaches = [&](const PageObject &o) {
        return !o.hidden && !o.locked && m_publication->isSelectable(o)
            && o.type == Doc::ObjectType::Picture && !o.isEmptyPictureFrame()
            && frameToPage(o).map(visibleInFrame(m_publication, o)).intersects(area);
    };
    // Shift, Alt and both together carry on with the picture that already
    // has ants, so a second loop that starts off it still adds to them.
    if (mode != SelectionMode::Replace && hasPixelSelection()) {
        if (const PageObject *o = m_publication->object(m_pixelPicture); o && reaches(*o))
            return o->id;
    }
    const QVector<PageObject> &objs = m_publication->objects();
    for (int i = objs.size() - 1; i >= 0; --i) {
        if (reaches(objs.at(i)))
            return objs.at(i).id;
    }
    return {};
}

// Ported from PhotoCraft, craft-libs `crates/imaging/src/ui/select/
// marquee.rs`, `MarqueeTool::press` (MIT): the mode is latched here, and the
// keys held count as the mode, not as square or centre, only while there is a
// selection to combine with.
bool CanvasView::selectionPress(QMouseEvent *event, const QPointF &page)
{
    if (antsTurnPress(event, page))
        return true;
    // Inside the ants, a drag moves them or their pixels (JAN-1062) — for the
    // Polygonal Lasso only before its outline has a corner. The Magic Wand
    // drags them too, and a press of it that never moves is its click.
    if ((isSelectionTool(m_tool) || m_tool == QLatin1String("magic-wand")
         || (m_tool == QLatin1String("polygonal-lasso") && m_polygon.isEmpty()))
        && antsPress(event->modifiers(), page))
        return true;
    if (m_tool == QLatin1String("polygonal-lasso"))
        return polygonPress(event, page);
    if (!isSelectionTool(m_tool))
        return false;
    m_drag = m_tool == QLatin1String("lasso") ? Drag::Lasso : Drag::RectSelect;
    m_lasso.clear();
    m_lasso << page;
    m_marquee = QRectF(page, page);
    m_dragPicture = pictureAt(page);
    const Qt::KeyboardModifiers mods = event->modifiers();
    m_dragMode = resolveMode(m_selectionMode, mods, hasPixelSelection() || !m_selection.isEmpty());
    m_marqueeStart = page;
    m_marqueeEnd = page;
    // "Ants on show", and not an object selected: a picture's own frame is
    // selected whenever it was clicked, and Shift must still square then.
    m_marqueeHeld = hasPixelSelection() ? mods : Qt::NoModifier;
    m_marqueeShiftUp = false;
    m_marqueeAltUp = false;
    return true;
}

// Ported from PhotoCraft, craft-libs `crates/behavior/src/geometry/
// marquee.rs`, `MarqueeGesture::follow`, `square_and_centre` and `size_to`
// (MIT).
void CanvasView::followMarquee(const QPointF &page, Qt::KeyboardModifiers mods)
{
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & (Qt::AltModifier | Qt::ControlModifier);
    m_marqueeShiftUp |= !shift;
    m_marqueeAltUp |= !alt;
    // Space held moves the whole box by the pointer's step.
    if (m_spacePanning)
        m_marqueeStart += page - m_marqueeEnd;
    m_marqueeEnd = page;
    const bool square = shift && (!(m_marqueeHeld & Qt::ShiftModifier) || m_marqueeShiftUp);
    const bool centre = alt
        && (!(m_marqueeHeld & (Qt::AltModifier | Qt::ControlModifier)) || m_marqueeAltUp);
    m_marquee = marqueeBox(m_marqueeStart, m_marqueeEnd, square, centre);
}

bool CanvasView::selectionKey(QKeyEvent *event, bool down)
{
    if (m_drag != Drag::RectSelect)
        return false;
    Qt::KeyboardModifier key;
    switch (event->key()) {
    case Qt::Key_Shift:
        key = Qt::ShiftModifier;
        break;
    case Qt::Key_Alt:
        key = Qt::AltModifier;
        break;
    case Qt::Key_Control:
        key = Qt::ControlModifier;
        break;
    default:
        return false;
    }
    // From the event, with the key itself set by hand: on X11 a modifier's
    // own press does not carry the modifier yet.
    Qt::KeyboardModifiers mods = event->modifiers();
    mods.setFlag(key, down);
    followMarquee(m_marqueeEnd, mods);
    viewport()->update();
    return true;
}

bool CanvasView::selectionMove(QMouseEvent *event, const QPointF &page)
{
    if (!m_polygon.isEmpty()) {
        const Qt::KeyboardModifiers mods = polygonMods(event->modifiers());
        if (m_drag == Drag::PolygonCorner) {
            // The corner just clicked follows the button until it goes up,
            // as PhotoCraft's does (`OutlineDraft::follow`).
            const QPointF from = m_polygon.size() > 1 ? m_polygon.at(m_polygon.size() - 2)
                                                      : QPointF();
            m_polygon.last() = m_polygon.size() > 1 ? polygonCorner(from, page, mods) : page;
            m_polygonCursor = m_polygon.last();
            viewport()->update();
            return true;
        }
        // Button up: the rubber band follows the pointer to where a click
        // would put the corner, and the hover cursor is worked out as usual.
        if (m_drag == Drag::None && m_tool == QLatin1String("polygonal-lasso")) {
            m_polygonCursor = polygonCorner(m_polygon.last(), page, mods);
            viewport()->update();
        }
        return false;
    }
    if (m_drag == Drag::RotatePixels) {
        m_antsDragEnd = page;
        // Shift is read as the drag goes, so it can be pressed part way.
        m_antsDragMods = event->modifiers();
        setFeedback(QStringLiteral("%1°").arg(qRound(antsDragAngle())));
    } else if (m_drag == Drag::PixelPivot) {
        m_antsPivot = page;
        m_antsPivotSet = true;
    } else if (m_drag == Drag::MoveAnts || m_drag == Drag::MovePixels) {
        m_antsDragEnd = page;
    } else if (m_drag == Drag::Lasso) {
        m_lasso << page;
    } else if (m_drag == Drag::RectSelect) {
        followMarquee(page, event->modifiers());
    } else {
        return false;
    }
    m_dragMoved = true;
    viewport()->update();
    return true;
}

bool CanvasView::selectionRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    Q_UNUSED(page);
    // The Polygonal Lasso's corner is set where the button went up; the
    // outline waits for the next click.
    if (m_drag == Drag::PolygonCorner) {
        polygonMods(event->modifiers());
        m_drag = Drag::None;
        viewport()->update();
        return true;
    }
    if (m_drag == Drag::PixelPivot) {
        m_drag = Drag::None;
        viewport()->update();
        return true;
    }
    if (m_drag == Drag::RotatePixels) {
        const QTransform turn = antsDragTransform();
        m_drag = Drag::None;
        m_antsDragPiece = QImage();
        setFeedback(QString());
        viewport()->update();
        applyCursor();
        if (m_dragMoved && !turn.isIdentity())
            transformSelectedPixels(turn, false, QStringLiteral("Rotate Pixels"));
        return true;
    }
    if (m_drag == Drag::MoveAnts || m_drag == Drag::MovePixels) {
        // Ported from PhotoCraft, `crates/ui-egui/src/canvas/tools/
        // selection.rs`, `finish_drag` (MIT): the outline moves, or the
        // pixels do. A click on the outline deselects; one with Ctrl on the
        // pixels changes nothing.
        const bool pixels = m_drag == Drag::MovePixels;
        const QTransform move = antsDragTransform();
        m_drag = Drag::None;
        m_antsDragPiece = QImage();
        viewport()->update();
        applyCursor();
        if (!m_dragMoved || move.isIdentity()) {
            if (m_tool == QLatin1String("magic-wand")) {
                QMouseEvent click(QEvent::MouseButtonPress, toViewport(m_antsDragStart),
                                  viewport()->mapToGlobal(toViewport(m_antsDragStart)),
                                  Qt::LeftButton, Qt::LeftButton, m_antsDragMods);
                wandPress(&click, m_antsDragStart);
            } else if (!pixels) {
                clearPixelSelection();
                clearSelection();
            }
            return true;
        }
        if (pixels) {
            transformSelectedPixels(move, m_antsDragCopy,
                                    m_antsDragCopy ? QStringLiteral("Duplicate Pixels")
                                                   : QStringLiteral("Move Pixels"));
        } else {
            moveAnts(move);
        }
        return true;
    }
    if (m_drag != Drag::Lasso && m_drag != Drag::RectSelect)
        return false;
    const bool lasso = m_drag == Drag::Lasso;
    const bool ellipse = m_tool == QLatin1String("ellipse-select");
    m_drag = Drag::None;

    QPainterPath area;
    if (lasso && m_lasso.size() > 2) {
        area.addPolygon(m_lasso);
        area.closeSubpath();
    } else if (!lasso && m_marquee.width() > 0 && m_marquee.height() > 0) {
        if (ellipse)
            area.addEllipse(m_marquee);
        else
            area.addRect(m_marquee);
    }
    m_lasso.clear();
    m_marquee = QRectF();
    QString picture = m_dragPicture;
    m_dragPicture.clear();
    viewport()->update();
    if (!m_publication)
        return true;

    // A click with either tool is a click away: it drops the selection, as
    // it does in every paint program.
    if (!m_dragMoved || area.isEmpty()) {
        clearPixelSelection();
        clearSelection();
        return true;
    }

    // The mode the press latched (resolveMode): Shift adds, Alt or Ctrl
    // subtracts, both intersect.
    // A new outline turns about its own middle until its marker is moved.
    m_antsPivotSet = false;
    commitSelectionArea(area, picture, m_dragMode, !lasso, ellipse);
    return true;
}

void CanvasView::commitSelectionArea(const QPainterPath &area, QString picture,
                                     SelectionMode mode, bool box, bool ellipse)
{
    if (!m_publication)
        return;
    // JAN-1054: a loop that *starts* beside the picture — on the page, or on
    // the "6" — and goes round part of it still means the picture's pixels.
    // PhotoCraft's Lasso selects the outline wherever the drag began and keeps
    // only the part on the canvas (`engine-core/src/cmd/selection_cmds.rs`,
    // `lasso()` → `polygon_selection()` with `clipToCanvas`); here the canvas
    // is the picture the area reaches, and selectPixels() clips to it.
    if (picture.isEmpty())
        picture = pictureReached(area, mode);
    if (!picture.isEmpty()) {
        // A box with Alt and no ants on this picture is Alt's centre, not a
        // subtraction from nothing: it starts a new selection. PhotoCraft,
        // `crates/ui-egui/src/canvas/tools/selection.rs`, `run_commit` (MIT).
        if (box && mode == SelectionMode::Subtract && picture != m_pixelPicture)
            mode = SelectionMode::Replace;
        // Anti-alias smooths a loop's and an ellipse's edge; a box's edges
        // are straight (PhotoCraft's `select.rect` anti-aliases only the
        // ellipse). Feather softens the new area before it combines.
        const QPainterPath hadOverhang =
            picture == m_pixelPicture ? m_pixelOverhang : QPainterPath();
        selectPixels(picture, area, mode, m_selectAntiAlias && (ellipse || !box),
                     m_selectFeather);
        if (!hasPixelSelection())
            return;
        // What of the drag is beyond the picture is kept as well, so a box
        // drawn over the edge of a logo and the page beside it fills both,
        // not just the half that has pixels (JAN-1102). Clipping it away
        // silently was a Fill that did nothing where the person was looking.
        if (const PageObject *o = m_publication->object(picture)) {
            const QPainterPath local = frameToPage(*o).inverted().map(area);
            const QPainterPath outside = local.subtracted(visibleInFrame(m_publication, *o));
            QPainterPath overhang;
            switch (mode) {
            case SelectionMode::Replace:
                overhang = outside;
                break;
            case SelectionMode::Add:
                overhang = hadOverhang.united(outside);
                break;
            case SelectionMode::Subtract:
                overhang = hadOverhang.subtracted(local);
                break;
            case SelectionMode::Intersect:
                overhang = hadOverhang.intersected(local);
                break;
            }
            m_pixelOverhang = overhang.simplified();
        }
        Q_EMIT hint(m_pixelOverhang.isEmpty()
                        ? QStringLiteral("Selected. Fill, Delete, Cut, Copy and the colour panels "
                                         "now work inside the marching ants. Esc deselects.")
                        : QStringLiteral("Selected, past the picture's edge too. A colour from "
                                         "the Colour or Swatches panel fills all of it: the "
                                         "picture's pixels, and the rest as a new shape. Esc "
                                         "deselects."));
        return;
    }

    // Objects. Enclose Entirely is §9.4's default, and Inkscape's rubberband
    // rule: a box drawn across a page takes the objects inside it and not the
    // page-sized background it started on. One that encloses nothing takes
    // what it touches instead, because a drag selecting nothing at all reads
    // as a broken tool — which is what JAN-1047 was.
    clearPixelSelection();
    const auto collect = [&](bool enclose) {
        QStringList hit;
        for (const PageObject &o : m_publication->objects()) {
            if (o.hidden || !m_publication->isSelectable(o))
                continue;
            if (o.locked && !m_includeLocked)
                continue;
            QPainterPath outline;
            outline.addRect(o.bounds());
            const bool in = enclose ? area.contains(outline) : area.intersects(outline);
            if (!in)
                continue;
            for (const QString &id : pickFor(o.id)) {
                if (!hit.contains(id))
                    hit.append(id);
            }
        }
        return hit;
    };
    QStringList hit = collect(m_encloseEntirely);
    if (hit.isEmpty() && m_encloseEntirely)
        hit = collect(false);
    switch (mode) {
    case SelectionMode::Replace:
        break;
    case SelectionMode::Add:
        hit = m_selection + hit;
        break;
    case SelectionMode::Subtract: {
        QStringList left = m_selection;
        for (const QString &id : hit)
            left.removeAll(id);
        hit = left;
        break;
    }
    case SelectionMode::Intersect: {
        QStringList both;
        for (const QString &id : hit)
            if (m_selection.contains(id))
                both.append(id);
        hit = both;
        break;
    }
    }
    setSelection(hit);
}

// ------------------------------------------------- the Polygonal Lasso ---
//
// JAN-1060. Ported from PhotoCraft (MIT; docs/THIRD-PARTY.md): craft-libs
// `crates/imaging/src/ui/select/polygon.rs`, `PolygonLassoTool`, and the
// state machine under it, `crates/behavior/src/geometry/draft.rs`,
// `OutlineDraft` with `DraftKind::Polygonal`. Each click adds a corner. A
// click near the first corner or on the last one, Enter, a double-click or a
// Ctrl-click closes the outline; Backspace or Delete takes back the last
// corner and Esc drops the outline. Shift puts the next corner on the 45°
// line nearest the pointer. The mode is the first click's, by the Lasso's
// keys, and the closed outline goes where a Lasso loop goes
// (commitSelectionArea()). PhotoCraft's Alt-drag freehand part and its
// right-click retract are not here: Alt subtracts in this tool, and the right
// button pans.

Qt::KeyboardModifiers CanvasView::polygonMods(Qt::KeyboardModifiers mods)
{
    // Ported from `OutlineDraft::held()`: Shift or Ctrl held since the first
    // click chose the mode, so it neither snaps nor closes until let go.
    m_polygonHeldFromPress &= mods;
    return mods & ~m_polygonHeldFromPress;
}

QPointF CanvasView::polygonCorner(const QPointF &from, const QPointF &page,
                                  Qt::KeyboardModifiers mods) const
{
    // `OutlineDraft::shift_step()`.
    return (mods & Qt::ShiftModifier) ? polygonStep(from, page) : page;
}

bool CanvasView::polygonNearStart(const QPointF &page) const
{
    // Ported from `OutlineDraft::near_start()` and `close_reach()`: a square
    // round the first corner, kPolygonReach screen pixels each way, shrunk to
    // a quarter of the outline's narrower side on screen so that a small
    // outline's corners stay corners.
    if (m_polygon.size() < 3)
        return false;
    const double zoom = qMax(0.01, scale());
    const QRectF bounds = m_polygon.boundingRect();
    const double narrow = qMin(bounds.width(), bounds.height()) * zoom;
    const double reach = (qMin(qMax(narrow / 4.0, 1.0), kPolygonReach) + 1e-3) / zoom;
    const QPointF off = page - m_polygon.first();
    return qAbs(off.x()) <= reach && qAbs(off.y()) <= reach;
}

bool CanvasView::polygonPress(QMouseEvent *event, const QPointF &page)
{
    // Ported from `PolygonLassoTool::press()` and `OutlineDraft::press()`.
    if (m_polygon.isEmpty()) {
        m_polygonMode = resolveMode(m_selectionMode, event->modifiers(),
                                    hasPixelSelection() || !m_selection.isEmpty());
        m_polygonHeldFromPress = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
        m_polygon << page;
        m_polygonCursor = page;
        m_drag = Drag::PolygonCorner;
        viewport()->update();
        return true;
    }
    const Qt::KeyboardModifiers mods = polygonMods(event->modifiers());
    const double zoom = qMax(0.01, scale());
    const bool onLast = QLineF(m_polygon.last(), page).length() * zoom < kPolygonReach;
    const bool hitsStart = m_polygon.size() >= 3 && (polygonNearStart(page) || onLast);
    if (mods & Qt::ControlModifier) {
        if (m_polygon.size() < 2) {
            // One corner and the click's point enclose nothing: the outline
            // ends, and a Replace one deselects, as a click that draws nothing
            // does (photocraft#21652).
            const bool replace = m_polygonMode == SelectionMode::Replace;
            cancelPolygon();
            if (replace) {
                clearPixelSelection();
                clearSelection();
            }
            return true;
        }
        // `OutlineDraft::close_at()`: the click's corner is the last one.
        if (!hitsStart) {
            const QPointF corner = polygonCorner(m_polygon.last(), page, mods);
            if (corner != m_polygon.last())
                m_polygon << corner;
        }
        closePolygon();
        return true;
    }
    if (hitsStart) {
        closePolygon();
        return true;
    }
    const QPointF corner = polygonCorner(m_polygon.last(), page, mods);
    if (corner != m_polygon.last())
        m_polygon << corner;
    m_polygonCursor = corner;
    m_drag = Drag::PolygonCorner;
    viewport()->update();
    return true;
}

void CanvasView::closePolygonAt(const QPointF &page, Qt::KeyboardModifiers mods)
{
    const double zoom = qMax(0.01, scale());
    if (QLineF(m_polygon.last(), page).length() * zoom >= kPolygonReach)
        m_polygon << polygonCorner(m_polygon.last(), page, polygonMods(mods));
    closePolygon();
}

void CanvasView::closePolygon()
{
    // `OutlineDraft::close()`, and PhotoCraft's `run_commit()` for what the
    // outline selects (ui-egui `canvas/tools/selection.rs`).
    const QPolygonF corners = std::exchange(m_polygon, QPolygonF());
    if (m_drag == Drag::PolygonCorner)
        m_drag = Drag::None;
    m_polygonHeldFromPress = Qt::NoModifier;
    viewport()->update();
    applyCursor();
    if (corners.size() < 2)
        return;
    if (corners.size() == 2) {
        // Two corners are a line, which encloses nothing (photocraft#18113):
        // a Replace one leaves nothing selected and says so, the other modes
        // leave the selection alone.
        if (m_polygonMode == SelectionMode::Replace) {
            clearPixelSelection();
            clearSelection();
            Q_EMIT hint(QStringLiteral("No pixels are selected: two corners make a line, which "
                                       "encloses nothing."));
        }
        return;
    }
    QPainterPath area;
    area.addPolygon(corners);
    area.closeSubpath();
    commitSelectionArea(area, pictureAt(corners.first()), m_polygonMode);
}

void CanvasView::cancelPolygon()
{
    // `OutlineDraft::cancel()`: nothing in the document changes, so there is
    // nothing to undo.
    if (m_polygon.isEmpty())
        return;
    m_polygon.clear();
    if (m_drag == Drag::PolygonCorner)
        m_drag = Drag::None;
    m_polygonHeldFromPress = Qt::NoModifier;
    viewport()->update();
    applyCursor();
}

void CanvasView::retractPolygonCorner()
{
    // `OutlineDraft::retract()`: between clicks only; the last corner cancels.
    if (m_polygon.isEmpty() || m_drag == Drag::PolygonCorner)
        return;
    if (m_polygon.size() == 1) {
        cancelPolygon();
        return;
    }
    m_polygon.removeLast();
    viewport()->update();
    applyCursor();
}

void CanvasView::paintPixelSelection(QPainter &p)
{
    // The box, or the ellipse, being dragged out.
    if (m_drag == Drag::RectSelect && !m_marquee.isNull()) {
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setStyle(Qt::DashLine);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(QColor(47, 111, 208, 28));
        const QRectF onScreen(toViewport(m_marquee.topLeft()), toViewport(m_marquee.bottomRight()));
        if (m_tool == QLatin1String("ellipse-select"))
            p.drawEllipse(onScreen);
        else
            p.drawRect(onScreen);
    }

    // The Polygonal Lasso's open outline, with the rubber band from the last
    // corner to where the next click would put one.
    if (!m_polygon.isEmpty()) {
        QPolygonF screen;
        for (const QPointF &at : m_polygon)
            screen << toViewport(at);
        if (m_drag != Drag::PolygonCorner)
            screen << toViewport(m_polygonCursor);
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(Qt::white, 1));
        p.drawPolyline(screen);
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setStyle(Qt::DashLine);
        pen.setWidth(1);
        p.setPen(pen);
        p.drawPolyline(screen);
        p.restore();
    }

    QPainterPath area = pixelSelection();
    if (area.isEmpty())
        return;
    const double s = scale();
    const QPointF origin = toViewport(QPointF(0, 0));
    const QTransform pageToView =
        QTransform::fromScale(s, s) * QTransform::fromTranslate(origin.x(), origin.y());
    if (m_drag == Drag::MoveAnts || m_drag == Drag::MovePixels || m_drag == Drag::RotatePixels) {
        const QTransform move = antsDragTransform();
        if (m_drag != Drag::MoveAnts && !m_antsDragPiece.isNull()) {
            // The pixels as they will be put down: for a cut, where they were
            // shows what the transparency will — the frame's own fill when it
            // has a solid one, else the paper — and they ride on top at the
            // pointer.
            p.save();
            if (!m_antsDragCopy) {
                const PageObject *object = m_publication->object(m_pixelPicture);
                const bool solid = object && object->fill.type == Ink::FillType::Solid;
                p.fillPath(pageToView.map(area),
                           solid ? Ink::display(object->fill.colour(), m_publication->inkContext())
                                 : QColor(Qt::white));
            }
            p.setTransform(m_antsDragToPixel.inverted() * move * pageToView, true);
            p.drawImage(0, 0, m_antsDragPiece);
            p.restore();
        }
        area = move.map(area);
    } else if (!m_pixelOverhang.isEmpty()) {
        // The part past the picture is selected too, and a Fill colours it.
        if (const PageObject *object = m_publication->object(m_pixelPicture))
            area = area.united(frameToPage(*object).map(m_pixelOverhang)).simplified();
    }
    // Marching ants: black dashes over white, the dashes walking round the
    // outline so the edge reads against any picture, light or dark.
    const QPainterPath onScreen = pageToView.map(area);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 1));
    p.drawPath(onScreen);
    QPen ants(Qt::black, 1, Qt::CustomDashLine);
    ants.setDashPattern({4, 4});
    ants.setDashOffset(m_antsPhase);
    p.setPen(ants);
    p.drawPath(onScreen);
    p.restore();
}

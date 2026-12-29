// The Brush (JAN-1064): paint a picture's pixels in the current colour. The
// same class as CanvasView.cpp, split where the subject changes.
//
// The paint itself is Pic::BrushStroke's (pic/Brush.cpp), PhotoCraft's tip,
// spacing and stroke buffer. The gesture follows PhotoCraft's too
// (`storytold/photocraft` @ `0214f0e`, MIT; docs/THIRD-PARTY.md, *Ported
// code*):
//
//   - a press starts a stroke on the picture under the pointer and the drag
//     paints it; the release puts it on the picture as one undo step
//     (`crates/ui-egui/src/canvas/paint_tool.rs`, `begin`, and
//     `crates/engine-paint/src/cmd/brush_cmds.rs`, `stroke_with`, which
//     journals a stroke as one edit);
//   - the stroke is clipped to the marching ants when the picture has them;
//   - Shift-click draws a straight line from where the last stroke on that
//     picture ended, and Shift-drag holds the stroke level or upright once the
//     pointer has gone 3 screen pixels (`stroke_constraint.rs`, `constrain`,
//     `Snap::Axis`);
//   - the pointer carries a ring the size of the tip
//     (`crates/ui-egui/src/tools/brush_cursor.rs`, `build`), and Pixel's is
//     the square of pixels a dab there would paint (`grid_square`);
//   - [ and ] step the size, and with Shift the hardness
//     (`crates/engine-paint/src/cmd/brush_key_cmds.rs`, `size_step`,
//     `hardness_step`).
//
// On bare page the Brush paints nothing and says to pick a picture: PAGE's
// lines and shapes are the Pencil's and the Pen's.
//
// The Eraser (JAN-1065) is the same gesture on its own tip, with the stroke
// erasing instead of painting (Pic::BrushStroke's `erase`; PhotoCraft
// `crates/ui-egui/src/tools/eraser_ui.rs`, `pencil_mode`, `block_mode`). Its
// Block mode is a square of 16 screen points whatever the zoom, so [ and ]
// leave it alone (`block_mode_ignores_key`).

#include "CanvasView.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

using Doc::PageObject;

namespace {

/** Screen points the pointer goes before a Shift-drag locks its axis
 *  (PhotoCraft `stroke_constraint.rs`, `LOCK_DISTANCE`). */
constexpr double kLockDistance = 3.0;
/** View points of slack for an exact 45° tie (`AXIS_TIE_TOLERANCE`). */
constexpr double kAxisTieTolerance = 0.001;

// Ported from PhotoCraft `crates/ui-egui/src/tools/stroke_constraint.rs`,
// `axis_dir`: the axis that dominates the movement. An exact tie decides
// neither, and the stroke stays on its start until the pointer breaks it.
std::optional<QPointF> axisDir(const QPointF &origin, const QPointF &p, double tolerance)
{
    const double dx = std::abs(p.x() - origin.x());
    const double dy = std::abs(p.y() - origin.y());
    if (!std::isfinite(dx) || !std::isfinite(dy) || std::hypot(dx, dy) < 1e-9)
        return std::nullopt;
    if (std::abs(dx - dy) <= tolerance)
        return std::nullopt;
    return dx > dy ? QPointF(1, 0) : QPointF(0, 1);
}

/** `project`: @a p on the line through @a origin along the unit @a dir. */
QPointF project(const QPointF &origin, const QPointF &dir, const QPointF &p)
{
    const double t = (p.x() - origin.x()) * dir.x() + (p.y() - origin.y()) * dir.y();
    return origin + dir * t;
}

// Ported from PhotoCraft `crates/ui-egui/src/tools/brush_cursor.rs`, `build`:
// the reference application's ring for a plain round tip of @a size pixels,
// a little inside the nominal edge for a soft tip and on it for a hard one.
double ringRadius(double size, double hardness)
{
    const double radius = size / 2.0;
    const double h = std::clamp(hardness, 0.0, 1.0);
    const double large = std::clamp(std::log(std::max(size, 40.0) / 40.0) / std::log(50.0), 0.0, 1.0);
    const double soft = std::max(0.68 * radius, 0.7825 * radius - 1.5);
    const double hard = radius * (0.98 + 0.018 * large);
    return soft + (hard - soft) * h;
}

/** Screen points per pixel of a picture drawn through @a pageToPixel at a
 *  view @a scale (screen points per page unit). */
double screenPerPixel(const QTransform &pageToPixel, double scale)
{
    const double pixelsPerUnit = std::sqrt(std::abs(pageToPixel.determinant()));
    return pixelsPerUnit > 0 ? scale / pixelsPerUnit : 1.0;
}

} // namespace

bool CanvasView::pixelBrushTool() const
{
    return m_tool == QLatin1String("brush") || m_tool == QLatin1String("eraser");
}

const Pic::BrushTip &CanvasView::activeTip() const
{
    return m_tool == QLatin1String("eraser") ? m_eraserTip : m_brushTip;
}

Pic::BrushTip &CanvasView::activeTip()
{
    return m_tool == QLatin1String("eraser") ? m_eraserTip : m_brushTip;
}

void CanvasView::setBrushSize(double px)
{
    activeTip().size = std::clamp(px, 1.0, 5000.0);
    viewport()->update();
}

void CanvasView::setBrushHardness(double hardness)
{
    activeTip().hardness = std::clamp(hardness, 0.0, 1.0);
    viewport()->update();
}

void CanvasView::setBrushOpacity(double opacity)
{
    activeTip().opacity = std::clamp(opacity, 0.0, 1.0);
}

void CanvasView::setBrushPixel(bool on)
{
    activeTip().pixel = on;
    viewport()->update();
}

QString CanvasView::eraserMode() const
{
    if (m_eraserTip.block)
        return QStringLiteral("block");
    return m_eraserTip.pixel ? QStringLiteral("pencil") : QStringLiteral("brush");
}

// PhotoCraft `crates/ui-egui/src/tools/eraser_ui.rs`, `pencil_mode` and
// `block_mode`; anything else is the default, Brush (`default_eraser_mode`).
void CanvasView::setEraserMode(const QString &mode)
{
    m_eraserTip.pixel = mode == QLatin1String("pencil");
    m_eraserTip.block = mode == QLatin1String("block");
    viewport()->update();
}

bool CanvasView::brushPress(QMouseEvent *event, const QPointF &page)
{
    if (!pixelBrushTool())
        return false;
    if (!m_publication || event->button() != Qt::LeftButton)
        return true;
    const bool erase = m_tool == QLatin1String("eraser");

    const QString picture = pictureAt(page);
    const PageObject *object = picture.isEmpty() ? nullptr : m_publication->object(picture);
    if (!object) {
        // Said beside the pointer as well as on the Hintline: a stroke that
        // leaves nothing behind and a line at the foot of the window was
        // "the paintbrush does nothing" (JAN-1102).
        const QString why = erase
            ? QStringLiteral("Pick a picture to erase: the Eraser rubs out a picture's pixels. "
                             "To remove an object, select it and press Delete.")
            : QStringLiteral("No picture here to paint on: the Brush paints a picture's "
                             "pixels. To colour this part of the page, click it with the Fill "
                             "tool. The Pencil draws lines on the page.");
        Q_EMIT hint(why);
        setFeedback(erase ? QStringLiteral("No picture here")
                          : QStringLiteral("No picture here: use the Fill tool"));
        return true;
    }
    setFeedback(QString());
    if (object->locked) {
        setFeedback(QStringLiteral("That picture is locked"));
        return true;
    }
    const PicturePixels pixels = picturePixels(*object);
    if (pixels.image.isNull())
        return true;

    // Through the marching ants when this picture has them, and otherwise
    // through what of the picture its frame shows.
    QImage clip = pixelMask(*object, pixels);
    if (clip.isNull()) {
        clip = QImage(pixels.image.size(), QImage::Format_Grayscale8);
        clip.fill(0);
        QPainter p(&clip);
        p.setTransform(pixels.pageToPixel);
        p.fillPath(pixels.visible, Qt::white);
    }
    const QColor colour = Ink::display(m_fillForeground, m_publication->inkContext());
    Pic::BrushTip tip = activeTip();
    // The Block is 16 screen points at the zoom the stroke starts at
    // (`block_brush`'s `zoom`).
    if (tip.block)
        tip.size = Pic::blockEdge(screenPerPixel(pixels.pageToPixel, scale()));
    m_brushStroke = std::make_unique<Pic::BrushStroke>(pixels.image.size(), tip, colour, &clip,
                                                       erase);
    // Where the Eraser has been, the stroke shows what transparency will
    // there: the frame's own fill when it has a solid one, else the paper —
    // as a cut with the ants does (CanvasSelection.cpp).
    m_brushBackdrop = object->fill.type == Ink::FillType::Solid
        ? Ink::display(object->fill.colour(), m_publication->inkContext())
        : QColor(Qt::white);
    m_brushPicture = picture;
    m_brushBefore = pixels.image;
    m_brushPageToPixel = pixels.pageToPixel;
    m_brushVisible = pixels.visible;
    m_brushLeftPicture = false;
    m_brushAxisOn = false;

    // Shift-click: a straight line on from where the last stroke here ended
    // (`begin`'s `previous`).
    const QPointF at = pixels.pageToPixel.map(page);
    if ((event->modifiers() & Qt::ShiftModifier) && m_brushLastPicture == picture)
        m_brushStroke->lineTo(m_brushLastEnd);
    m_brushStroke->lineTo(at);
    m_drag = Drag::Brush;
    m_brushHover = page;
    viewport()->update();
    return true;
}

bool CanvasView::brushMove(QMouseEvent *event, const QPointF &page)
{
    if (!pixelBrushTool())
        return false;
    m_brushHover = page;
    if (m_drag != Drag::Brush || !m_brushStroke) {
        // Only the ring moves; the rest of the move handling still runs.
        viewport()->update();
        return false;
    }

    // Ported from PhotoCraft `crates/ui-egui/src/tools/stroke_constraint.rs`,
    // `constrain`, for the Brush's `Snap::Axis`: Shift holds the stroke level
    // or upright from where the stroke had got to when Shift went down.
    QPointF to = page;
    if (event->modifiers() & Qt::ShiftModifier) {
        const double zoom = std::max(scale(), 1e-3);
        if (!m_brushAxisOn) {
            m_brushAxisOn = true;
            m_brushAxisOrigin = m_brushPageToPixel.inverted().map(m_brushStroke->last());
            m_brushAxisDir = QPointF();
        }
        if (m_brushAxisDir.isNull()) {
            if (QLineF(m_brushAxisOrigin, page).length() < kLockDistance / zoom) {
                to = m_brushAxisOrigin;
            } else if (const auto dir = axisDir(m_brushAxisOrigin, page, kAxisTieTolerance / zoom)) {
                m_brushAxisDir = *dir;
            } else {
                to = m_brushAxisOrigin;
            }
        }
        if (!m_brushAxisDir.isNull())
            to = project(m_brushAxisOrigin, m_brushAxisDir, page);
    } else {
        m_brushAxisOn = false;
    }
    m_brushStroke->lineTo(m_brushPageToPixel.map(to));
    m_brushLeftPicture = m_brushLeftPicture || !m_brushVisible.contains(to);
    viewport()->update();
    return true;
}

bool CanvasView::brushRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    Q_UNUSED(page);
    if (m_drag != Drag::Brush)
        return false;
    m_drag = Drag::None;
    std::unique_ptr<Pic::BrushStroke> stroke = std::move(m_brushStroke);
    const QImage before = std::exchange(m_brushBefore, QImage());
    viewport()->update();
    const PageObject *object = m_publication ? m_publication->object(m_brushPicture) : nullptr;
    if (!stroke || !object)
        return true;
    m_brushLastPicture = m_brushPicture;
    m_brushLastEnd = stroke->last();
    if (!stroke->paintsAnything()) {
        if (hasPixelSelection() && m_pixelPicture == m_brushPicture)
            Q_EMIT hint(stroke->erases()
                            ? QStringLiteral("That is outside the selection. Erase inside the "
                                             "marching ants, or press Esc to deselect.")
                            : QStringLiteral("That is outside the selection. Paint inside the "
                                             "marching ants, or press Esc to deselect."));
        return true;
    }
    replacePicture(*object, stroke->applyTo(before),
                   stroke->erases() ? QStringLiteral("Eraser Stroke") : QStringLiteral("Brush Stroke"));
    // The stroke is clipped to what the frame shows, so the part that went
    // past the edge left nothing — say so, rather than let it look like the
    // Brush missed (JAN-1102).
    if (m_brushLeftPicture && !stroke->erases())
        Q_EMIT hint(QStringLiteral("The Brush paints only inside the picture, so the part of "
                                   "the stroke past its edge left nothing. To colour the page "
                                   "there, click it with the Fill tool."));
    return true;
}

bool CanvasView::brushKey(QKeyEvent *event)
{
    if (!pixelBrushTool())
        return false;
    const int key = event->key();
    // Shift-[ arrives as { on most keyboards.
    const bool brace = key == Qt::Key_BraceLeft || key == Qt::Key_BraceRight;
    if (key != Qt::Key_BracketLeft && key != Qt::Key_BracketRight && !brace)
        return false;
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;
    // Ported from PhotoCraft `eraser_ui.rs`, `block_mode_ignores_key`: the
    // Block is 16 screen points whatever the tip, so the keys change nothing
    // and the tip stays as Brush and Pencil mode left it.
    if (activeTip().block) {
        Q_EMIT hint(QStringLiteral("The Block is always 16 screen pixels. Zoom in or out to "
                                   "erase less or more."));
        return true;
    }
    const bool up = key == Qt::Key_BracketRight || key == Qt::Key_BraceRight;
    if (brace || (event->modifiers() & Qt::ShiftModifier)) {
        setBrushHardness(Pic::brushHardnessStep(activeTip().hardness, up));
        Q_EMIT hint(QStringLiteral("Hardness %1%").arg(qRound(activeTip().hardness * 100)));
    } else {
        setBrushSize(Pic::brushSizeStep(activeTip().size, up));
        Q_EMIT hint(QStringLiteral("%1 size %2 px")
                        .arg(m_tool == QLatin1String("eraser") ? QStringLiteral("Eraser")
                                                               : QStringLiteral("Brush"))
                        .arg(activeTip().size));
    }
    Q_EMIT brushTipChanged();
    return true;
}

void CanvasView::paintBrush(QPainter &p)
{
    if (!pixelBrushTool() || !m_publication)
        return;
    const double s = scale();
    const QPointF origin = toViewport(QPointF(0, 0));
    const QTransform view = QTransform::fromScale(s, s) * QTransform::fromTranslate(origin.x(), origin.y());

    // The stroke being painted, over the picture as it is drawn.
    if (m_drag == Drag::Brush && m_brushStroke && !m_brushStroke->bounds().isEmpty()) {
        const QRect bounds = m_brushStroke->bounds();
        const QImage &layer = m_brushStroke->erases()
            ? m_brushStroke->erasePreview(m_brushBefore, m_brushBackdrop)
            : m_brushStroke->layer();
        p.save();
        p.setClipPath(view.map(m_brushVisible));
        // Smoothed when a screen pixel holds several of the picture's, and
        // left square when zoomed in, as the picture's own pixels are.
        const QTransform toScreen = m_brushPageToPixel.inverted() * view;
        p.setTransform(toScreen);
        p.setRenderHint(QPainter::SmoothPixmapTransform, std::sqrt(std::abs(toScreen.determinant())) < 1.0);
        p.drawImage(bounds.topLeft(), layer, bounds);
        p.restore();
    }

    // The ring, on the picture the tip is over.
    if (!m_brushHover || m_drag == Drag::Pan)
        return;
    const QPointF page = *m_brushHover;
    QTransform pageToPixel;
    if (m_drag == Drag::Brush) {
        pageToPixel = m_brushPageToPixel;
    } else {
        const PageObject *object = m_publication->object(pictureAt(page));
        if (!object)
            return;
        const Pic::Bits bits = Doc::pictureBits(m_publication, *object);
        if (bits.image.isNull() || !pictureToPixel(*object, bits.image.size(), &pageToPixel))
            return;
    }
    const QPointF at = pageToPixel.map(page);
    const Pic::BrushTip &tip = activeTip();
    QPainterPath ring;
    if (tip.block) {
        // The Block's square (`eraser_ui.rs`, `block_size`: what it erases,
        // but never drawn under a pixel).
        const double edge = std::max(1.0, Pic::blockEdge(screenPerPixel(pageToPixel, scale())));
        const QRect square = Pic::blockSquare(at, edge);
        ring.addRect(QRectF(square.x(), square.y(), square.width(), square.height()));
    } else if (tip.pixel) {
        // Ported from PhotoCraft `crates/paint/src/render.rs`, `grid_square`:
        // the whole pixels a dab of this size there paints.
        const double n = std::max(1.0, std::round(tip.size));
        const QPointF c = Pic::pixelGridCentre(at, n);
        ring.addRect(QRectF(c.x() - n / 2.0, c.y() - n / 2.0, n, n));
    } else {
        const double r = ringRadius(tip.size, tip.hardness);
        ring.addEllipse(at, r, r);
    }
    const QPainterPath onScreen = (pageToPixel.inverted() * view).map(ring);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 3));
    p.drawPath(onScreen);
    p.setPen(QPen(Qt::black, 1));
    p.drawPath(onScreen);
    p.restore();
}

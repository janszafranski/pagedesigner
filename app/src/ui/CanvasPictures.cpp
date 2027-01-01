#include "CanvasView.h"
#include "AssetDrag.h"

#include "../Tokens.h"
#include "Render.h"
#include "../pic/ImageStore.h"
#include "../pic/SelectionMask.h"

#include <QDropEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QMouseEvent>
#include <QUrl>
#include <QPainter>
#include <QtMath>

// The canvas's picture tools: placing a picture, the two crop tools, panning a
// picture inside its frame, and the overlay all three draw.
//
// These are members of CanvasView, defined here rather than in CanvasView.cpp
// for the same reason CanvasTools.cpp exists.
//
// One idea runs through the whole file. **A picture's frame and its content
// are two rectangles, and a crop is a statement about the relationship between
// them.** Crop Frame moves the frame and leaves the content where it is on the
// page; Crop Content leaves the frame and moves the content inside it; Pan
// Within Frame is Crop Content without the handles. All three change nothing
// but `Pic::Settings::pan`, `zoom` and the box, and all three read back out
// through `Pic::cropAmounts()` — so §9.18's four Crop spin boxes are a view of
// the same three numbers the handles drag, and cannot disagree with them.
using Doc::ObjectType;
using Doc::PageObject;

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The crop tools, by their rail id. */
bool isCropTool(const QString &tool)
{
    return tool == QLatin1String("square-crop") || tool == QLatin1String("irregular-crop");
}

} // namespace

void CanvasView::setPendingPicture(const QString &path)
{
    m_pendingPicture = path;
}

QSizeF CanvasView::placedPictureSize(const QSize &pixels) const
{
    QSizeF box(pixels.width() * 72.0 / 300.0, pixels.height() * 72.0 / 300.0);
    if (!m_publication || box.isEmpty())
        return box;
    const QRectF margins = m_publication->setup().marginRect();
    if (box.width() > margins.width() || box.height() > margins.height())
        box *= qMin(margins.width() / box.width(), margins.height() / box.height());
    return box;
}

void CanvasView::setFrameShape(const QString &shapeId)
{
    // Either of the two vocabularies: the rail's frame id ("diamond-frame")
    // or a bare Smart Shape id ("diamond"), because §9.16's gallery speaks
    // the first and the shape table speaks the second.
    if (Pic::frameShape(shapeId) || Doc::Shapes::find(shapeId)
        || shapeId == QLatin1String("rectangle") || shapeId.isEmpty())
        m_frameShape = shapeId;
}

void CanvasView::applyFrameShape(Doc::PageObject *object, const QString &frameId)
{
    if (!object)
        return;
    object->shapeId.clear();
    object->shapeParameters.clear();
    object->clip = Doc::Curve();
    if (frameId.isEmpty() || frameId == QLatin1String("rectangle")
        || frameId == QLatin1String("rectangle-frame"))
        return;

    if (const Pic::FrameShape *frame = Pic::frameShape(frameId)) {
        if (!frame->shapeId.isEmpty()) {
            object->shapeId = frame->shapeId;
            object->shapeParameters = Doc::Shapes::defaults(frame->shapeId);
            for (int i = 0; i < frame->parameters.size() && i < object->shapeParameters.size();
                 ++i)
                object->shapeParameters[i] = frame->parameters.at(i);
            return;
        }
        // The arch and the bevel: their own path, carried as a crop outline so
        // that everything downstream — the renderer, the hit test, the
        // handles — sees one outline and not a special case.
        const QPainterPath path =
            Pic::frameShapePath(frameId, object->box.normalized().size());
        if (!path.isEmpty())
            object->clip = Doc::Curve::fromPath(path);
        return;
    }
    if (Doc::Shapes::find(frameId)) {
        object->shapeId = frameId;
        object->shapeParameters = Doc::Shapes::defaults(frameId);
    }
}

void CanvasView::setPanWithinFrame(bool on)
{
    m_panWithinFrame = on;
    applyCursor();
}

void CanvasView::setCropMode(CropMode mode)
{
    m_cropMode = mode;
    viewport()->update();
}

QString CanvasView::pictureTarget() const
{
    if (!m_publication || m_selection.size() != 1)
        return QString();
    const PageObject *object = m_publication->object(m_selection.first());
    if (!object || object->locked)
        return QString();
    if (object->type != ObjectType::Picture && object->type != ObjectType::Pdf)
        return QString();
    return object->id;
}

bool CanvasView::editPicture(const std::function<void(Pic::Settings &)> &change,
                             const QString &name)
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return false;

    PageObject edited = *object;
    change(edited.picture);
    // The pan is clamped here and nowhere else, so no caller can produce a
    // filling picture dragged off its own frame.
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, edited);
    edited.picture.pan =
        Pic::clampPan(QRectF(QPointF(0, 0), edited.box.normalized().size()), natural,
                      edited.picture);
    if (edited.picture.toJson() == object->picture.toJson())
        return false;

    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(name, QStringLiteral("picture:%1:%2").arg(name, id));
    viewport()->update();
    return true;
}

double CanvasView::pictureDpi() const
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication)
        return 0.0;
    const PageObject *object = m_publication->object(id);
    if (!object || object->source.isEmpty())
        return 0.0;
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, *object);
    return Pic::effectiveDpi(QRectF(QPointF(0, 0), object->box.normalized().size()), natural,
                             object->picture);
}

// ------------------------------------------------------------------- cropping

double CanvasView::cropAmount(Qt::Edge edge) const
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication)
        return 0.0;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return 0.0;
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, *object);
    double left = 0, right = 0, top = 0, bottom = 0;
    Pic::cropAmounts(QRectF(QPointF(0, 0), object->box.normalized().size()), natural,
                     object->picture, &left, &right, &top, &bottom);
    switch (edge) {
    case Qt::LeftEdge:
        return left;
    case Qt::RightEdge:
        return right;
    case Qt::TopEdge:
        return top;
    case Qt::BottomEdge:
        return bottom;
    }
    return 0.0;
}

bool CanvasView::setCropAmount(Qt::Edge edge, double points)
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication)
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return false;
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, *object);
    const QRectF frame(QPointF(0, 0), object->box.normalized().size());
    if (m_cropMode == CropMode::Frame && !natural.isEmpty() && !frame.isEmpty()) {
        // Cropping the frame, as the handles do: that edge of the frame moves
        // and the pixels stay where they are. Panning instead does nothing to
        // a picture that exactly fills its frame — the pan is clamped to it —
        // which is the usual case and was "the crop does nothing" (JAN-1076).
        const QRectF content = Pic::contentRect(frame, natural, object->picture);
        const double current = cropAmount(edge);
        // Not out past the picture into nothing, unless it is already there.
        const double delta = qMax(points, qMin(0.0, current)) - current;
        QRectF to = frame;
        switch (edge) {
        case Qt::LeftEdge:
            to.setLeft(qMin(frame.left() + delta, frame.right() - 1));
            break;
        case Qt::RightEdge:
            to.setRight(qMax(frame.right() - delta, frame.left() + 1));
            break;
        case Qt::TopEdge:
            to.setTop(qMin(frame.top() + delta, frame.bottom() - 1));
            break;
        case Qt::BottomEdge:
            to.setBottom(qMax(frame.bottom() - delta, frame.top() + 1));
            break;
        }
        if (to == frame || !m_undo)
            return false;
        PageObject edited = *object;
        // Placed by its middle, as cropToPixelSelection does, so a turned or
        // flipped picture stays put on the page.
        const QPointF middle = frameToPage(*object).map(to.center());
        edited.box = QRectF(QPointF(0, 0), to.size());
        edited.box.moveCenter(middle);
        edited.picture = Pic::keepContent(QRectF(QPointF(0, 0), to.size()), natural,
                                          object->picture, content.translated(-to.topLeft()));
        if (!edited.clip.isEmpty())
            edited.clip.translate(-to.topLeft());
        m_undo->begin();
        m_publication->updateObject(edited);
        m_undo->commit(QStringLiteral("Crop Picture"),
                       QStringLiteral("picture:Crop Picture:%1").arg(id));
        m_cropNodes = edited.clip;
        viewport()->update();
        return true;
    }
    return editPicture(
        [&frame, &natural, edge, points](Pic::Settings &settings) {
            settings.pan = Pic::panForCrop(frame, natural, settings, edge, points);
        },
        QStringLiteral("Crop Picture"));
}

Doc::Curve CanvasView::cropOutlineOf(const PageObject &object)
{
    if (!object.clip.isEmpty())
        return object.clip;
    // No outline yet: the frame itself, as four nodes, so that the Irregular
    // Crop tool always has something to drag rather than needing a preset
    // chosen first.
    const QSizeF size = object.box.normalized().size();
    QPolygonF polygon;
    polygon << QPointF(0, 0) << QPointF(size.width(), 0)
            << QPointF(size.width(), size.height()) << QPointF(0, size.height());
    return Doc::Curve::polygon(polygon);
}

bool CanvasView::removeCrop()
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return false;
    if (object->clip.isEmpty() && qFuzzyIsNull(object->picture.cropFeather)
        && object->picture.pan.isNull() && qFuzzyCompare(object->picture.zoom, 1.0))
        return false;

    PageObject edited = *object;
    edited.clip = Doc::Curve();
    edited.picture.cropFeather = 0;
    edited.picture.pan = QPointF();
    edited.picture.zoom = 1.0;
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Remove Crop"));
    m_undo->breakMerge();
    m_cropNodes = Doc::Curve();
    m_cropNode = -1;
    viewport()->update();
    return true;
}

bool CanvasView::setCropOutline(const QString &shapeId)
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return false;
    const QSizeF size = object->box.normalized().size();
    if (size.isEmpty())
        return false;

    QPainterPath path;
    if (shapeId == QLatin1String("trace")) {
        // Trace Picture: the outline the cutout already knows, turned into a
        // crop. The two are different things — a cutout changes the picture's
        // alpha and a crop changes its shape — so this traces rather than
        // shares, and the result is a curve a person can then edit.
        const QImage image = Doc::pictureImage(m_publication, *object, QSize(512, 512));
        if (image.isNull())
            return false;
        Pic::Cutout trace = object->picture.cutout;
        if (!trace.isOn())
            trace.mode = Pic::CutoutMode::ConnectedToEdge;
        const QImage alpha = trace.alpha(image);
        if (alpha.isNull())
            return false;
        // The alpha's own outline, at a coarse step: a crop outline a person
        // is going to drag wants tens of nodes, not thousands.
        QPainterPath region;
        const int step = qMax(2, qMin(alpha.width(), alpha.height()) / 48);
        for (int y = 0; y < alpha.height(); y += step) {
            for (int x = 0; x < alpha.width(); x += step) {
                if (alpha.constScanLine(y)[x] > 128)
                    region.addRect(x, y, step, step);
            }
        }
        region = region.simplified();
        if (region.isEmpty())
            return false;
        QTransform t;
        t.scale(size.width() / alpha.width(), size.height() / alpha.height());
        path = t.map(region);
    } else if (shapeId.isEmpty() || shapeId == QLatin1String("rectangle")) {
        path.addRect(QRectF(QPointF(0, 0), size));
    } else {
        if (!Doc::Shapes::find(shapeId))
            return false;
        path = Doc::Shapes::path(shapeId, size, Doc::Shapes::defaults(shapeId));
    }

    PageObject edited = *object;
    edited.clip = Doc::Curve::fromPath(path);
    if (edited.clip.isEmpty())
        return false;
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Crop Outline"));
    m_undo->breakMerge();
    m_cropNodes = edited.clip;
    m_cropNode = -1;
    viewport()->update();
    return true;
}

bool CanvasView::resetCropOutline()
{
    const QString id = pictureTarget();
    if (id.isEmpty())
        return false;
    return setCropOutline(QStringLiteral("rectangle"));
}

// JAN-1066, after PhotoCraft: with a selection the Crop tool's frame starts at
// the selection's bounds (craft-libs `crates/draw/src/ui/crop/tool.rs`,
// `CropTool`), and Image ▸ Crop crops to them (`crates/engine-core/src/cmd/
// image_cmds.rs`, `crop_with`, which takes `selection.content_bounds()`). Here
// the frame closes in on the ants and the pan keeps the pixels where they are,
// as a Crop Frame drag does, so nothing is deleted and the handles can still
// move every edge.
bool CanvasView::cropToPixelSelection(bool outline)
{
    if (!m_publication || !m_undo || !hasPixelSelection())
        return false;
    const PageObject *object = m_publication->object(m_pixelPicture);
    if (!object || object->locked)
        return false;
    const QRectF frame(QPointF(0, 0), object->box.normalized().size());

    // The ants' area in the frame's coordinates. A soft selection counts every
    // pixel it touches at all, as PhotoCraft's `content_bounds` does, not only
    // the ones the ants go round.
    QRectF bounds = m_pixelArea.boundingRect();
    if (const QRect soft = Pic::maskBounds(m_pixelCoverage); !soft.isEmpty()) {
        const PicturePixels pixels = picturePixels(*object);
        if (!pixels.image.isNull())
            bounds = bounds.united(
                (pixels.pageToPixel.inverted() * frameToPage(*object).inverted())
                    .mapRect(QRectF(soft)));
    }
    bounds = bounds.intersected(frame);
    if (bounds.width() < 1 || bounds.height() < 1)
        return false;

    PageObject edited = *object;
    // Placed by its middle, so a turned, sheared or flipped picture — whose
    // transform is about the box's centre — stays put on the page too.
    const QPointF middle = frameToPage(*object).map(bounds.center());
    edited.box = QRectF(QPointF(0, 0), bounds.size());
    edited.box.moveCenter(middle);
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, *object);
    const QRectF content =
        Pic::contentRect(frame, natural, object->picture).translated(-bounds.topLeft());
    edited.picture = Pic::keepContent(QRectF(QPointF(0, 0), bounds.size()), natural,
                                      object->picture, content);
    if (outline) {
        // A lasso's shape becomes the Irregular Crop outline; a box's is the
        // frame itself and needs none.
        QPainterPath box;
        box.addRect(bounds);
        const QPainterPath area = m_pixelArea.isEmpty() ? box : m_pixelArea.intersected(box);
        const bool rectangular = box.subtracted(area).boundingRect().isEmpty();
        edited.clip = rectangular ? Doc::Curve()
                                  : Doc::Curve::fromPath(area.translated(-bounds.topLeft()));
    } else if (!edited.clip.isEmpty()) {
        edited.clip.translate(-bounds.topLeft());
    }

    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Crop to Selection"));
    m_undo->breakMerge();
    // The ants go, as they do after PhotoCraft's Crop tool; moved into the new
    // frame first, so Reselect brings back the same pixels.
    m_pixelArea.translate(-bounds.topLeft());
    clearPixelSelection();
    m_cropNodes = edited.clip;
    m_cropNode = -1;
    viewport()->update();
    Q_EMIT hint(QStringLiteral("Cropped to the selection. Drag the handles to adjust the crop."));
    return true;
}

bool CanvasView::copyCropToWrapOutline()
{
    const QString id = pictureTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return false;
    const Doc::Curve outline = cropOutlineOf(*object);
    if (outline.isEmpty())
        return false;

    PageObject edited = *object;
    edited.wrap.outline = outline.path();
    if (!edited.wrap.isOn())
        edited.wrap.mode = Text::WrapMode::Tight;
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Copy Crop to Wrap Outline"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

// -------------------------------------------------------------- the gestures

QString CanvasView::finishPictureCreate(const QString &id)
{
    if (!m_publication)
        return QString();
    const PageObject *object = m_publication->object(id);
    if (!object)
        return QString();

    if (object->type == ObjectType::QrCode) {
        // Square, whatever was dragged: §9.20's Lock Square is on by default
        // and a stretched code is one a scanner has to work at.
        PageObject edited = *object;
        const double side = qMax(24.0, qMin(edited.box.width(), edited.box.height()));
        edited.box.setSize(QSizeF(side, side));
        m_publication->updateObject(edited);
        return QStringLiteral("Insert QR Code");
    }

    if (object->type != ObjectType::Picture)
        return QString();

    if (object->type == ObjectType::Picture && m_tool == QLatin1String("picture-frame")
        && !m_frameShape.isEmpty()) {
        // The frame shape is applied here rather than in newObjectFor()
        // because the arch and the bevel need the box's final size to build
        // their outline, and a click-rather-than-drag only settles that size
        // once the object exists.
        PageObject edited = *object;
        applyFrameShape(&edited, m_frameShape);
        m_publication->updateObject(edited);
        object = m_publication->object(id);
        if (!object)
            return QStringLiteral("Draw Picture Frame");
    }

    if (m_pendingPicture.isEmpty()) {
        // The Picture Frame tool, or the Picture tool with nothing armed: an
        // empty frame, which is a real thing to draw (`X9` p. 82).
        return QStringLiteral("Draw Picture Frame");
    }

    QString error;
    if (!m_publication->setPictureSource(id, m_pendingPicture, m_pendingEmbed, &error)) {
        Q_EMIT hint(error);
        return QStringLiteral("Draw Picture Frame");
    }
    // Armed once, used once: the tool does not keep placing the same
    // photograph every time it is dragged.
    m_pendingPicture.clear();
    return QStringLiteral("Place Picture");
}

bool CanvasView::picturePress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;

    const QString id = pictureTarget();

    if (isCropTool(m_tool)) {
        if (id.isEmpty()) {
            // The crop tools act on a selected picture. Clicking one selects
            // it, which is what makes "choose Crop, click the photograph" work
            // without a trip back to the Pointer.
            const QString hit = objectAt(page);
            const PageObject *over = hit.isEmpty() ? nullptr : m_publication->object(hit);
            if (over && (over->type == ObjectType::Picture || over->type == ObjectType::Pdf)) {
                setSelection({hit});
                m_cropNodes = cropOutlineOf(*over);
                viewport()->update();
                return true;
            }
            Q_EMIT hint(QStringLiteral("Select a picture, then drag its handles to crop it."));
            return true;
        }

        const PageObject *object = m_publication->object(id);
        if (!object)
            return true;

        if (m_tool == QLatin1String("irregular-crop")) {
            if (m_cropNodes.isEmpty())
                m_cropNodes = cropOutlineOf(*object);
            const double tolerance =
                Tokens::px(QStringLiteral("handle-hit"), 11) / qMax(0.01, scale());
            const QPointF local = page - object->box.normalized().topLeft();
            const int node = m_cropNodes.nodeAt(local, tolerance);
            if (node >= 0) {
                m_drag = Drag::CropNode;
                m_cropNode = node;
                m_dragMoved = false;
                return true;
            }
            // A click on the outline adds a node there, which is the only way
            // a four-node rectangle becomes a shape round a figure.
            const int added = m_cropNodes.addNodeNear(local, tolerance);
            if (added >= 0) {
                m_drag = Drag::CropNode;
                m_cropNode = added;
                m_dragMoved = false;
                return true;
            }
        }

        const Handle handle = handleAt(event->position().toPoint());
        if (handle != NoHandle) {
            m_drag = Drag::CropHandle;
            m_shiftCrop = false;
            m_handle = handle;
            m_cropStart = object->picture;
            m_cropStartBox = object->box.normalized();
            m_cropStartClip = object->clip;
            m_dragMoved = false;
            return true;
        }
        if (object->contains(page)) {
            // Dragging inside the frame with a crop tool moves the picture in
            // it. The natural gesture, and the one X9 uses.
            m_drag = Drag::PanPicture;
            m_cropStart = object->picture;
            m_cropStartBox = object->box.normalized();
            m_dragStartPage = page;
            m_dragMoved = false;
            return true;
        }
        return true;
    }

    // §9.17's Pan Within Frame, under the Pointer: armed rather than guessed,
    // because dragging a picture is already how a picture is moved.
    if (m_panWithinFrame && m_tool == QLatin1String("pointer") && !id.isEmpty()) {
        const PageObject *object = m_publication->object(id);
        if (object && object->contains(page) && handleAt(event->position().toPoint()) == NoHandle) {
            m_drag = Drag::PanPicture;
            m_cropStart = object->picture;
            m_cropStartBox = object->box.normalized();
            m_dragStartPage = page;
            m_dragMoved = false;
            return true;
        }
    }

    // JAN-1105: Shift on a selected picture's handle crops it, under the
    // Pointer, without a trip to the Crop tool. Before overlayPress() and the
    // Pointer's own resize, which would otherwise take the same press.
    if (shiftCropArmed(event->modifiers())) {
        const Handle handle = handleAt(event->position().toPoint());
        const PageObject *object = m_publication->object(id);
        if (handle != NoHandle && object) {
            m_drag = Drag::CropHandle;
            m_shiftCrop = true;
            m_handle = handle;
            m_cropStart = object->picture;
            m_cropStartBox = object->box.normalized();
            m_cropStartClip = object->clip;
            m_dragStartPage = page;
            m_dragMoved = false;
            setViewportCursor(QStringLiteral("square-crop"));
            Q_EMIT hint(QStringLiteral("Cropping: this edge of the picture moves and the picture "
                                       "stays put. Undo puts it back. Without Shift the handles "
                                       "resize."));
            viewport()->update();
            return true;
        }
    }

    return false;
}

bool CanvasView::shiftCropArmed(Qt::KeyboardModifiers mods) const
{
    if (m_tool != QLatin1String("pointer") || !(mods & Qt::ShiftModifier) || !m_publication)
        return false;
    // A picture whose text is being edited is not one; a rotated or flipped
    // frame's edges are not the page's, and the crop below moves the page's.
    if (m_text && m_text->isActive())
        return false;
    const QString id = pictureTarget();
    const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    return object && object->transform().isIdentity();
}

bool CanvasView::pictureMove(QMouseEvent *event, const QPointF &page)
{
    if (m_drag != Drag::CropHandle && m_drag != Drag::CropNode && m_drag != Drag::PanPicture)
        return false;
    if (!m_publication || !m_undo)
        return false;
    const QString id = pictureTarget();
    if (id.isEmpty())
        return true;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return true;
    m_dragMoved = true;

    PageObject edited = *object;
    const QSizeF natural = Doc::pictureNaturalSize(m_publication, edited);

    switch (m_drag) {
    case Drag::PanPicture: {
        const QPointF delta = page - m_dragStartPage;
        edited.picture = m_cropStart;
        edited.picture.pan = m_cropStart.pan + delta;
        edited.picture.pan = Pic::clampPan(QRectF(QPointF(0, 0), edited.box.normalized().size()),
                                           natural, edited.picture);
        setFeedback(QStringLiteral("%1, %2")
                        .arg(Units::format(edited.picture.pan.x(), m_publication->unit(), false),
                             Units::format(edited.picture.pan.y(), m_publication->unit())));
        break;
    }

    case Drag::CropHandle: {
        if (m_cropMode == CropMode::Content && !m_shiftCrop) {
            // Crop Content: the frame stays and the content is scaled about
            // the frame's centre, so dragging a corner outwards shows more of
            // the photograph.
            const QPointF centre = m_cropStartBox.center();
            const double was = QLineF(centre, m_dragStartPage).length();
            const double now = QLineF(centre, page).length();
            if (was > 1) {
                edited.picture = m_cropStart;
                edited.picture.zoom = qBound(0.1, m_cropStart.zoom * now / was, 8.0);
                edited.picture.pan =
                    Pic::clampPan(QRectF(QPointF(0, 0), edited.box.normalized().size()), natural,
                                  edited.picture);
                setFeedback(QStringLiteral("%1%").arg(qRound(edited.picture.zoom * 100)));
            }
            break;
        }

        // Crop Frame: the frame's edge moves to the pointer and the pan
        // compensates, so the picture does not move on the page while the
        // frame closes in on it. That compensation is the whole difference
        // between cropping and resizing.
        QRectF box = m_cropStartBox;
        const QPointF at = snapPoint(page);
        switch (m_handle) {
        case TopLeft:
            box.setTopLeft(at);
            break;
        case Top:
            box.setTop(at.y());
            break;
        case TopRight:
            box.setTopRight(at);
            break;
        case Right:
            box.setRight(at.x());
            break;
        case BottomRight:
            box.setBottomRight(at);
            break;
        case Bottom:
            box.setBottom(at.y());
            break;
        case BottomLeft:
            box.setBottomLeft(at);
            break;
        case Left:
            box.setLeft(at.x());
            break;
        default:
            break;
        }
        // A crop may grow back over the picture it hid (JAN-1066: a crop to
        // the ants stays adjustable), but not past the picture and the frame
        // it started from: that would be a resize, and the Pointer already
        // does resizes.
        const QRectF picture =
            Pic::contentRect(QRectF(QPointF(0, 0), m_cropStartBox.size()), natural, m_cropStart)
                .translated(m_cropStartBox.topLeft());
        box = box.intersected(m_cropStartBox.united(picture)).normalized();
        if (m_cropAspect > 0 && !m_shiftCrop) {
            const double height = box.width() / m_cropAspect;
            if (height <= m_cropStartBox.height())
                box.setHeight(height);
            else
                box.setWidth(box.height() * m_cropAspect);
        }
        if (box.width() < 4 || box.height() < 4)
            break;
        edited.box = box;
        // The content stays where it was on the page and the size it was. The
        // fit and the alignment both follow the frame, so moving the pan by
        // however far the top left went is not enough: a narrower frame would
        // re-fit and re-centre the picture (JAN-1049).
        {
            const QRectF startFrame(QPointF(0, 0), m_cropStartBox.size());
            const QRectF content = Pic::contentRect(startFrame, natural, m_cropStart)
                                       .translated(m_cropStartBox.topLeft() - box.topLeft());
            edited.picture = Pic::keepContent(QRectF(QPointF(0, 0), box.size()), natural,
                                              m_cropStart, content);
        }
        // A crop outline is drawn on the picture, so it stays with the pixels:
        // it is in the frame's coordinates, and the frame's top left moved.
        edited.clip = m_cropStartClip;
        if (!edited.clip.isEmpty())
            edited.clip.translate(m_cropStartBox.topLeft() - box.topLeft());
        setFeedback(QStringLiteral("%1 × %2")
                        .arg(Units::format(box.width(), m_publication->unit(), false),
                             Units::format(box.height(), m_publication->unit())));
        break;
    }

    case Drag::CropNode: {
        if (m_cropNode < 0 || !m_cropNodes.node(m_cropNode))
            break;
        const QPointF local = snapPoint(page) - edited.box.normalized().topLeft();
        m_cropNodes.moveNode(m_cropNode, local);
        edited.clip = m_cropNodes;
        break;
    }

    default:
        break;
    }

    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(m_drag == Drag::CropNode ? QStringLiteral("Crop Outline")
                                            : (m_drag == Drag::PanPicture
                                                   ? QStringLiteral("Pan Picture")
                                                   : QStringLiteral("Crop Picture")),
                   QStringLiteral("crop:%1").arg(id));
    viewport()->update();
    Q_UNUSED(event);
    return true;
}

bool CanvasView::pictureRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    Q_UNUSED(page);
    if (m_drag != Drag::CropHandle && m_drag != Drag::CropNode && m_drag != Drag::PanPicture)
        return false;
    m_drag = Drag::None;
    m_shiftCrop = false;
    m_handle = NoHandle;
    m_cropNode = -1;
    setFeedback(QString());
    m_snappedX = m_snappedY = false;
    if (m_undo)
        m_undo->breakMerge();
    applyCursor();
    viewport()->update();
    return true;
}

// --------------------------------------------------------------- the overlay

void CanvasView::paintPictureTools(QPainter &p)
{
    if (!m_publication)
        return;
    const QString id = pictureTarget();
    if (id.isEmpty())
        return;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return;

    const QColor accent = token("accent", QColor("#2f6fd0"));

    if (m_tool == QLatin1String("square-crop")) {
        // The content's edges, so that what is being cropped away can be seen
        // rather than guessed at. Without this a Crop Frame drag looks exactly
        // like a resize.
        const QSizeF natural = Doc::pictureNaturalSize(m_publication, *object);
        const QRectF content =
            Pic::contentRect(QRectF(QPointF(0, 0), object->box.normalized().size()), natural,
                             object->picture)
                .translated(object->box.normalized().topLeft());
        QPen pen(accent);
        pen.setStyle(Qt::DashLine);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(toViewport(content));
    }

    if (m_tool == QLatin1String("irregular-crop")) {
        const Doc::Curve outline = m_cropNodes.isEmpty() ? cropOutlineOf(*object) : m_cropNodes;
        const QPointF origin = object->box.normalized().topLeft();
        // The outline is in the object's own coordinates, so it is placed and
        // zoomed in one transform rather than translated twice.
        QTransform t;
        const QPointF viewOrigin = toViewport(origin);
        t.translate(viewOrigin.x(), viewOrigin.y());
        t.scale(scale(), scale());
        QPen pen(accent);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(t.map(outline.path()));
        const double handle = Tokens::px(QStringLiteral("handle"), 7);
        p.setBrush(token("surface", QColor("#ffffff")));
        for (int i = 0; i < outline.nodeCount(); ++i) {
            const Doc::CurveNode *node = outline.node(i);
            if (!node)
                continue;
            const QPointF at = toViewport(origin + node->point);
            p.drawRect(QRectF(at.x() - handle / 2, at.y() - handle / 2, handle, handle));
        }
    }
}

// ----------------------------------------------------- dropped picture files

namespace {

/** The picture files in a drag, in the order they were dragged. */
QStringList picturesIn(const QMimeData *data)
{
    QStringList paths;
    if (!data || !data->hasUrls())
        return paths;
    for (const QUrl &url : data->urls()) {
        const QString path = url.toLocalFile();
        if (!path.isEmpty() && QFileInfo(path).isFile() && Pic::canRead(path))
            paths.append(path);
    }
    return paths;
}

/** The Assets or Gallery MIME type @a data carries, or empty (JAN-1159). */
QString assetDragIn(const QMimeData *data)
{
    if (!data)
        return {};
    for (const char *mime : {AssetDrag::kGalleryMime, AssetDrag::kAssetMime}) {
        if (data->hasFormat(QLatin1String(mime)))
            return QString::fromLatin1(mime);
    }
    return {};
}

} // namespace

void CanvasView::dragEnterEvent(QDragEnterEvent *event)
{
    dragMoveEvent(event);
}

void CanvasView::dragMoveEvent(QDragMoveEvent *event)
{
    if (!m_publication || !m_undo) {
        event->ignore();
    } else if (!assetDragIn(event->mimeData()).isEmpty()) {
        // A copy: the grid keeps its cell.
        event->setDropAction(Qt::CopyAction);
        event->accept();
    } else if (!picturesIn(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void CanvasView::dropEvent(QDropEvent *event)
{
    if (!m_publication || !m_undo) {
        event->ignore();
        return;
    }
    const QString mime = assetDragIn(event->mimeData());
    if (!mime.isEmpty()) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
        // The panel the cell came from knows what its key means; the canvas
        // only knows where it landed.
        Q_EMIT assetDropped(mime, QString::fromUtf8(event->mimeData()->data(mime)),
                            toPage(event->position()));
        return;
    }
    const QStringList paths = picturesIn(event->mimeData());
    if (paths.isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    dropPictures(paths, toPage(event->position()));
}

int CanvasView::dropPictures(const QStringList &paths, const QPointF &pagePoint)
{
    if (!m_publication || !m_undo || paths.isEmpty())
        return 0;

    const QString hit = objectAt(pagePoint);
    const PageObject *over = hit.isEmpty() ? nullptr : m_publication->object(hit);
    const bool intoFrame = over && !over->locked
        && (over->type == ObjectType::Picture || over->type == ObjectType::Pdf);

    m_undo->begin();
    int placed = 0;
    QStringList unplaced;
    QStringList select;
    QString error;
    if (intoFrame && m_publication->pictureGrid(over->groupId)) {
        // A grid's cell: the first picture into it, the rest into the empty
        // cells after it, so dragging four photographs onto a 2 × 2 grid
        // fills it.
        placed = m_publication->fillPictureGrid(over->groupId, paths, hit, &unplaced);
        select = {hit};
    } else if (intoFrame) {
        if (m_publication->setPictureSource(hit, paths.first(), false, &error)) {
            placed = 1;
            unplaced = paths.mid(1);
            select = {hit};
        }
    } else {
        // Nowhere to go but the page: each picture at its own size, from the
        // point it was dropped, a little apart so none hides another.
        QPointF at = pagePoint;
        for (const QString &path : paths) {
            QSize pixels;
            if (!Pic::probe(path, &pixels, nullptr))
                continue;
            const QString id = m_publication->placePicture(
                QRectF(at, placedPictureSize(pixels)), path, false, &error);
            if (id.isEmpty())
                continue;
            select.append(id);
            ++placed;
            at += QPointF(18, 18);
        }
    }

    if (placed == 0) {
        m_undo->abandon();
        Q_EMIT hint(error.isEmpty() ? QStringLiteral("That picture could not be placed.")
                                    : error);
        return 0;
    }
    m_undo->commit(placed == 1 ? QStringLiteral("Drop Picture")
                               : QStringLiteral("Drop Pictures"));
    m_undo->breakMerge();
    setSelection(select);
    if (!unplaced.isEmpty())
        Q_EMIT hint(QStringLiteral("Placed %1; %2 picture%3 had no empty frame to go in.")
                        .arg(placed)
                        .arg(unplaced.size())
                        .arg(unplaced.size() == 1 ? QString() : QStringLiteral("s")));
    return placed;
}

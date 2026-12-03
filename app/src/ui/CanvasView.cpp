#include "CanvasView.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"

#include <QApplication>
#include <QByteArray>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfDocument>
#include <QScrollBar>
#include <QTextEdit>
#include <QTextOption>
#include <QWheelEvent>
#include <QtMath>

using Doc::ObjectType;
using Doc::PageObject;

namespace {

/** The zoom stops Ctrl+plus and the status bar's slider step through. */
const double kZoomStops[] = {0.05,  0.1,  0.125, 0.25, 0.333, 0.5,  0.667,
                             0.75,  1.0,  1.25,  1.5,  2.0,   3.0,  4.0,
                             6.0,   8.0,  12.0,  16.0, 24.0,  32.0};
constexpr double kZoomMin = 0.05;
constexpr double kZoomMax = 32.0;

/** The picture an `asset:` source names, decoded from its data URI. */
QImage decodeAsset(const QString &dataUri)
{
    const int comma = dataUri.indexOf(QLatin1Char(','));
    if (comma < 0 || !dataUri.left(comma).contains(QLatin1String("base64")))
        return {};
    const QByteArray payload =
        QByteArray::fromBase64(dataUri.mid(comma + 1).toLatin1());
    QImage img;
    img.loadFromData(payload);
    return img;
}

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

} // namespace

CanvasView::CanvasView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    setMinimumSize(Tokens::px(QStringLiteral("region-canvas-min-w"), 320),
                   Tokens::px(QStringLiteral("region-canvas-min-h"), 240));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
}

void CanvasView::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);

    m_publication = publication;
    m_undo = undo;
    m_selection.clear();
    endTextEdit();

    if (m_publication) {
        connect(m_publication, &Doc::Publication::changed, this, [this] {
            // An object the selection names may have gone — undo can remove one.
            QStringList live;
            for (const QString &id : m_selection) {
                if (m_publication->object(id))
                    live.append(id);
            }
            if (live != m_selection) {
                m_selection = live;
                Q_EMIT selectionChanged();
            }
            viewport()->update();
        });
        connect(m_publication, &Doc::Publication::structureChanged, this, [this] {
            updateScrollBars();
            viewport()->update();
            Q_EMIT viewChanged();
        });
    }

    updateScrollBars();
    viewport()->update();
    Q_EMIT selectionChanged();
    Q_EMIT viewChanged();
}

// ---------------------------------------------------------------- geometry

double CanvasView::scale() const
{
    // 100% means the page at its physical size. A point is 1/72 inch, so the
    // conversion is the screen's own resolution — which is also what makes the
    // rulers agree with a real ruler held against the glass.
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    return m_zoom * dpi / 72.0;
}

QRectF CanvasView::pageRect() const
{
    if (!m_publication)
        return {};
    const Doc::PageSetup s = m_publication->setup();
    return QRectF(0, 0, s.width, s.height);
}

QRectF CanvasView::sceneRect() const
{
    const QRectF page = pageRect();
    if (page.isEmpty())
        return QRectF(0, 0, 1, 1);
    // The pasteboard margin is a token in logical pixels; on the scene it is a
    // measurement, so it is converted once at the current zoom.
    const double margin = Tokens::px(QStringLiteral("pasteboard-margin"), 48) / (scale() > 0 ? scale() : 1.0);
    return page.adjusted(-margin, -margin, margin, margin);
}

QPointF CanvasView::toViewport(const QPointF &pagePoint) const
{
    const double s = scale();
    const QRectF scene = sceneRect();
    const QSizeF content(scene.width() * s, scene.height() * s);
    // When the scene is smaller than the viewport it is centred, which is what
    // makes a page at Fit Page sit in the middle rather than in the corner.
    const double cx = content.width() < viewport()->width()
        ? (viewport()->width() - content.width()) / 2.0
        : -horizontalScrollBar()->value();
    const double cy = content.height() < viewport()->height()
        ? (viewport()->height() - content.height()) / 2.0
        : -verticalScrollBar()->value();
    return QPointF((pagePoint.x() - scene.left()) * s + cx,
                   (pagePoint.y() - scene.top()) * s + cy);
}

QPointF CanvasView::toPage(const QPointF &viewportPoint) const
{
    const double s = scale();
    if (qFuzzyIsNull(s))
        return {};
    const QPointF zero = toViewport(QPointF(0, 0));
    return QPointF((viewportPoint.x() - zero.x()) / s, (viewportPoint.y() - zero.y()) / s);
}

QRectF CanvasView::toViewport(const QRectF &pageRectIn) const
{
    const QPointF tl = toViewport(pageRectIn.topLeft());
    const QPointF br = toViewport(pageRectIn.bottomRight());
    return QRectF(tl, br).normalized();
}

void CanvasView::updateScrollBars()
{
    const double s = scale();
    const QRectF scene = sceneRect();
    const int w = int(qCeil(scene.width() * s));
    const int h = int(qCeil(scene.height() * s));

    horizontalScrollBar()->setRange(0, qMax(0, w - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setSingleStep(qMax(1, viewport()->width() / 20));
    verticalScrollBar()->setRange(0, qMax(0, h - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(qMax(1, viewport()->height() / 20));
}

void CanvasView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBars();
    Q_EMIT viewChanged();
}

void CanvasView::scrollContentsBy(int dx, int dy)
{
    QAbstractScrollArea::scrollContentsBy(dx, dy);
    Q_EMIT viewChanged();
}

// -------------------------------------------------------------------- zoom

void CanvasView::setZoom(double zoom, const QPoint &anchor)
{
    const double next = qBound(kZoomMin, zoom, kZoomMax);
    if (qFuzzyCompare(next, m_zoom))
        return;

    const QPoint at = anchor.x() >= 0
        ? anchor
        : QPoint(viewport()->width() / 2, viewport()->height() / 2);
    const QPointF pageUnderAnchor = toPage(QPointF(at));

    m_zoom = next;
    updateScrollBars();

    // Put the same page point back under the anchor, so zooming does not walk
    // the page out of the window.
    const QPointF now = toViewport(pageUnderAnchor);
    const QPointF delta = now - QPointF(at);
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(qRound(delta.x())));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(qRound(delta.y())));

    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomToFitPage()
{
    const QRectF page = pageRect();
    if (page.isEmpty())
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double pad = 24.0;
    const double zx = (viewport()->width() - pad) / (page.width() * dpi / 72.0);
    const double zy = (viewport()->height() - pad) / (page.height() * dpi / 72.0);
    m_zoom = qBound(kZoomMin, qMin(zx, zy), kZoomMax);
    updateScrollBars();
    // Centre the *page*, not the scene. The scene is the page plus the
    // pasteboard all round it and is always bigger, so scrolling to the top of
    // the scene would leave the page hanging off the bottom of a window it
    // was just made to fit.
    centreOn(page.center());
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::centreOn(const QPointF &pagePoint)
{
    const QPointF at = toViewport(pagePoint);
    const QPointF want(viewport()->width() / 2.0, viewport()->height() / 2.0);
    horizontalScrollBar()->setValue(horizontalScrollBar()->value()
                                    + int(qRound(at.x() - want.x())));
    verticalScrollBar()->setValue(verticalScrollBar()->value()
                                  + int(qRound(at.y() - want.y())));
}

void CanvasView::zoomToFitWidth()
{
    const QRectF page = pageRect();
    if (page.isEmpty())
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double pad = 24.0;
    m_zoom = qBound(kZoomMin, (viewport()->width() - pad) / (page.width() * dpi / 72.0), kZoomMax);
    updateScrollBars();
    const QPointF topLeft = toViewport(page.topLeft());
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(qRound(topLeft.y())));
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomActualSize()
{
    setZoom(1.0);
}

void CanvasView::zoomToRect(const QRectF &pageRectIn)
{
    const QRectF r = pageRectIn.normalized();
    if (r.width() < 0.5 || r.height() < 0.5)
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double zx = viewport()->width() / (r.width() * dpi / 72.0);
    const double zy = viewport()->height() / (r.height() * dpi / 72.0);
    m_zoom = qBound(kZoomMin, qMin(zx, zy), kZoomMax);
    updateScrollBars();
    centreOn(r.center());
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomIn(const QPoint &anchor)
{
    for (double stop : kZoomStops) {
        if (stop > m_zoom * 1.001) {
            setZoom(stop, anchor);
            return;
        }
    }
    setZoom(kZoomMax, anchor);
}

void CanvasView::zoomOut(const QPoint &anchor)
{
    double best = kZoomMin;
    for (double stop : kZoomStops) {
        if (stop < m_zoom * 0.999)
            best = stop;
    }
    setZoom(best, anchor);
}

void CanvasView::setRulerOrigin(const QPointF &pagePoint)
{
    if (m_rulerOrigin == pagePoint)
        return;
    m_rulerOrigin = pagePoint;
    viewport()->update();
    Q_EMIT viewChanged();
}

// -------------------------------------------------------------------- tools

void CanvasView::setTool(const QString &id)
{
    if (m_tool == id)
        return;
    endTextEdit();
    m_tool = id;
    m_drag = Drag::None;
    applyCursor();
    viewport()->update();
}

void CanvasView::setShapeKind(ObjectType type)
{
    m_shapeKind = type;
}

void CanvasView::applyCursor()
{
    if (m_tool == QLatin1String("pan") || m_spacePanning) {
        viewport()->setCursor(m_drag == Drag::Pan ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
        return;
    }
    if (m_tool == QLatin1String("zoom")) {
        viewport()->setCursor(Qt::CrossCursor);
        return;
    }
    if (m_tool == QLatin1String("pointer")) {
        viewport()->setCursor(Qt::ArrowCursor);
        return;
    }
    viewport()->setCursor(Qt::CrossCursor);
}

// ---------------------------------------------------------------- selection

void CanvasView::setSelection(const QStringList &ids)
{
    QStringList live;
    for (const QString &id : ids) {
        if (m_publication && m_publication->object(id) && !live.contains(id))
            live.append(id);
    }
    if (live == m_selection)
        return;
    m_selection = live;
    viewport()->update();
    Q_EMIT selectionChanged();
}

void CanvasView::selectAll()
{
    if (!m_publication)
        return;
    QStringList ids;
    for (const PageObject &o : m_publication->objects()) {
        if (!o.hidden)
            ids.append(o.id);
    }
    setSelection(ids);
}

void CanvasView::clearSelection()
{
    setSelection({});
}

QRectF CanvasView::selectionBounds() const
{
    if (!m_publication)
        return {};
    QRectF out;
    for (const QString &id : m_selection) {
        if (const PageObject *o = m_publication->object(id))
            out = out.isNull() ? o->bounds() : out.united(o->bounds());
    }
    return out;
}

void CanvasView::deleteSelection()
{
    if (!m_publication || !m_undo || m_selection.isEmpty())
        return;
    QStringList removable;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && !o->locked)
            removable.append(id);
    }
    if (removable.isEmpty()) {
        Q_EMIT hint(QStringLiteral("That object is locked. Unlock it before deleting it."));
        return;
    }

    m_undo->begin();
    for (const QString &id : removable)
        m_publication->removeObject(id);
    m_undo->commit(removable.size() == 1 ? QStringLiteral("Delete Object")
                                         : QStringLiteral("Delete Objects"));
    m_undo->breakMerge();
    clearSelection();
}

QString CanvasView::objectAt(const QPointF &pagePoint) const
{
    if (!m_publication)
        return {};
    const QVector<PageObject> &objs = m_publication->objects();
    // Topmost first: the last in the list is drawn last and so is on top.
    for (int i = objs.size() - 1; i >= 0; --i) {
        const PageObject &o = objs.at(i);
        if (!o.hidden && o.contains(pagePoint))
            return o.id;
    }
    return {};
}

void CanvasView::handleRects(const QRectF &pageBounds, QRectF *out) const
{
    const QRectF v = toViewport(pageBounds);
    const double h = Tokens::px(QStringLiteral("handle"), 7);
    const QPointF points[HandleCount] = {
        v.topLeft(),                           // TopLeft
        QPointF(v.center().x(), v.top()),      // Top
        v.topRight(),                          // TopRight
        QPointF(v.right(), v.center().y()),    // Right
        v.bottomRight(),                       // BottomRight
        QPointF(v.center().x(), v.bottom()),   // Bottom
        v.bottomLeft(),                        // BottomLeft
        QPointF(v.left(), v.center().y()),     // Left
    };
    for (int i = 0; i < HandleCount; ++i)
        out[i] = QRectF(points[i].x() - h / 2.0, points[i].y() - h / 2.0, h, h);
}

CanvasView::Handle CanvasView::handleAt(const QPoint &viewportPoint) const
{
    if (m_selection.isEmpty() || m_tool != QLatin1String("pointer"))
        return NoHandle;
    const QRectF bounds = selectionBounds();
    if (bounds.isNull())
        return NoHandle;

    QRectF rects[HandleCount];
    handleRects(bounds, rects);
    // The hit area is larger than the drawn handle, so a 7px square is still
    // easy to grab — `--handle-hit` is the token for exactly this.
    const double grow = (Tokens::px(QStringLiteral("handle-hit"), 11)
                         - Tokens::px(QStringLiteral("handle"), 7))
        / 2.0;
    for (int i = 0; i < HandleCount; ++i) {
        if (rects[i].adjusted(-grow, -grow, grow, grow).contains(QPointF(viewportPoint)))
            return Handle(i);
    }
    return NoHandle;
}

Qt::CursorShape CanvasView::cursorForHandle(Handle handle) const
{
    switch (handle) {
    case TopLeft:
    case BottomRight:
        return Qt::SizeFDiagCursor;
    case TopRight:
    case BottomLeft:
        return Qt::SizeBDiagCursor;
    case Top:
    case Bottom:
        return Qt::SizeVerCursor;
    case Left:
    case Right:
        return Qt::SizeHorCursor;
    default:
        return Qt::ArrowCursor;
    }
}

// ------------------------------------------------------------------- input

void CanvasView::mousePressEvent(QMouseEvent *event)
{
    if (!m_publication) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);

    const QPoint vp = event->position().toPoint();
    const QPointF page = toPage(QPointF(vp));
    m_dragStartViewport = vp;
    m_dragStartPage = page;
    m_dragMoved = false;

    // Middle-drag pans whatever the tool is, as every drawing application does.
    if (event->button() == Qt::MiddleButton || m_spacePanning
        || m_tool == QLatin1String("pan")) {
        m_drag = Drag::Pan;
        applyCursor();
        return;
    }

    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }

    if (m_tool == QLatin1String("zoom")) {
        m_drag = Drag::ZoomMarquee;
        m_marquee = QRectF(page, page);
        return;
    }

    if (m_tool != QLatin1String("pointer")) {
        m_drag = Drag::Create;
        m_marquee = QRectF(page, page);
        return;
    }

    // --- the Pointer tool ---
    endTextEdit();

    const Handle handle = handleAt(vp);
    if (handle != NoHandle) {
        m_drag = Drag::Resize;
        m_handle = handle;
        m_dragOriginals.clear();
        for (const QString &id : m_selection) {
            if (const PageObject *o = m_publication->object(id))
                m_dragOriginals.append(*o);
        }
        m_dragOriginalBounds = selectionBounds();
        return;
    }

    const QString hit = objectAt(page);
    const bool additive = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
    if (hit.isEmpty()) {
        if (!additive)
            clearSelection();
        m_drag = Drag::Marquee;
        m_marquee = QRectF(page, page);
        return;
    }

    if (additive) {
        QStringList next = m_selection;
        if (next.contains(hit))
            next.removeAll(hit);
        else
            next.append(hit);
        setSelection(next);
    } else if (!m_selection.contains(hit)) {
        setSelection({hit});
    }

    m_drag = Drag::Move;
    m_dragOriginals.clear();
    for (const QString &id : m_selection) {
        if (const PageObject *o = m_publication->object(id))
            m_dragOriginals.append(*o);
    }
    m_dragOriginalBounds = selectionBounds();
}

void CanvasView::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint vp = event->position().toPoint();
    const QPointF page = toPage(QPointF(vp));
    Q_EMIT pointerMoved(page);

    if (m_drag == Drag::None) {
        if (m_tool == QLatin1String("pointer")) {
            const Handle h = handleAt(vp);
            viewport()->setCursor(h == NoHandle
                                      ? (objectAt(page).isEmpty() ? Qt::ArrowCursor
                                                                  : Qt::SizeAllCursor)
                                      : cursorForHandle(h));
        }
        return;
    }

    if ((vp - m_dragStartViewport).manhattanLength() > 2)
        m_dragMoved = true;

    switch (m_drag) {
    case Drag::Pan: {
        const QPoint delta = vp - m_dragStartViewport;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
        m_dragStartViewport = vp;
        break;
    }
    case Drag::Marquee:
    case Drag::ZoomMarquee:
    case Drag::Create:
        m_marquee = QRectF(m_dragStartPage, page).normalized();
        if (m_drag == Drag::Create && (event->modifiers() & Qt::ShiftModifier)) {
            // Shift draws a square or a circle.
            const double side = qMax(m_marquee.width(), m_marquee.height());
            m_marquee.setSize(QSizeF(side, side));
            if (page.x() < m_dragStartPage.x())
                m_marquee.moveRight(m_dragStartPage.x());
            if (page.y() < m_dragStartPage.y())
                m_marquee.moveBottom(m_dragStartPage.y());
        }
        viewport()->update();
        break;
    case Drag::Move:
        applyMove(page, event->modifiers() & Qt::ShiftModifier);
        break;
    case Drag::Resize:
        applyResize(page, event->modifiers() & Qt::ShiftModifier);
        break;
    case Drag::None:
        break;
    }
}

void CanvasView::applyMove(const QPointF &pagePoint, bool constrainAxis)
{
    if (!m_publication || !m_undo || m_dragOriginals.isEmpty())
        return;
    QPointF delta = pagePoint - m_dragStartPage;
    if (constrainAxis) {
        if (qAbs(delta.x()) > qAbs(delta.y()))
            delta.setY(0);
        else
            delta.setX(0);
    }

    // One undo entry for the whole drag: every move during it carries the same
    // merge key, so it coalesces (UndoStack's own doc comment explains why).
    m_undo->begin();
    for (const PageObject &original : m_dragOriginals) {
        if (original.locked)
            continue;
        PageObject moved = original;
        moved.box.translate(delta);
        m_publication->updateObject(moved);
    }
    m_undo->commit(QStringLiteral("Move Object"),
                   QStringLiteral("move:") + m_selection.join(QLatin1Char(',')));
    viewport()->update();
}

void CanvasView::applyResize(const QPointF &pagePoint, bool keepProportions)
{
    if (!m_publication || !m_undo || m_dragOriginals.isEmpty()
        || m_dragOriginalBounds.isEmpty())
        return;

    QRectF want = m_dragOriginalBounds;
    switch (m_handle) {
    case TopLeft:
        want.setTopLeft(pagePoint);
        break;
    case Top:
        want.setTop(pagePoint.y());
        break;
    case TopRight:
        want.setTopRight(pagePoint);
        break;
    case Right:
        want.setRight(pagePoint.x());
        break;
    case BottomRight:
        want.setBottomRight(pagePoint);
        break;
    case Bottom:
        want.setBottom(pagePoint.y());
        break;
    case BottomLeft:
        want.setBottomLeft(pagePoint);
        break;
    case Left:
        want.setLeft(pagePoint.x());
        break;
    default:
        return;
    }
    want = want.normalized();

    if (keepProportions && m_dragOriginalBounds.height() > 0) {
        const double aspect = m_dragOriginalBounds.width() / m_dragOriginalBounds.height();
        // Let the larger change win, so the drag feels like it follows the
        // pointer rather than fighting it.
        if (qAbs(want.width() - m_dragOriginalBounds.width())
            >= qAbs(want.height() - m_dragOriginalBounds.height()))
            want.setHeight(want.width() / aspect);
        else
            want.setWidth(want.height() * aspect);
    }

    // A zero-sized box would make the next resize meaningless, so the smallest
    // a drag can make something is a quarter of a point.
    const double minimum = 0.25;
    if (want.width() < minimum)
        want.setWidth(minimum);
    if (want.height() < minimum)
        want.setHeight(minimum);

    const double sx = want.width() / m_dragOriginalBounds.width();
    const double sy = want.height() / m_dragOriginalBounds.height();

    m_undo->begin();
    for (const PageObject &original : m_dragOriginals) {
        if (original.locked)
            continue;
        PageObject sized = original;
        // Each object keeps its place within the selection as the whole
        // selection is scaled, which is what makes resizing several at once
        // behave like resizing a group.
        sized.box = QRectF(
            want.left() + (original.box.left() - m_dragOriginalBounds.left()) * sx,
            want.top() + (original.box.top() - m_dragOriginalBounds.top()) * sy,
            original.box.width() * sx, original.box.height() * sy);
        if (sized.type == ObjectType::ArtisticText) {
            // Artistic text scales as artwork does — the point size goes with
            // the box (parity B, "scales as artwork when resized").
            sized.style.size = original.style.size * qMin(sx, sy);
        }
        m_publication->updateObject(sized);
    }
    m_undo->commit(QStringLiteral("Resize Object"),
                   QStringLiteral("resize:") + m_selection.join(QLatin1Char(',')));
    viewport()->update();
}

PageObject CanvasView::newObjectFor(const QRectF &pageRectIn) const
{
    PageObject o;
    o.box = pageRectIn.normalized();

    if (m_tool == QLatin1String("frame-text")) {
        o.type = ObjectType::TextFrame;
        o.style.inset = 4.0;
        o.line = token("frame-edge", QColor("#9aa4af"));
        o.lineWidth = 0.0; // the frame edge is drawn as guide, not as a line
    } else if (m_tool == QLatin1String("artistic-text")) {
        o.type = ObjectType::ArtisticText;
        o.style.size = qMax(8.0, o.box.height() * 0.7);
        o.style.inset = 0.0;
    } else if (m_tool == QLatin1String("straight-line")) {
        o.type = ObjectType::Line;
        o.line = token("fill-path", QColor("#1b2026"));
        o.lineWidth = 1.0;
    } else if (m_tool == QLatin1String("picture-frame")
               || m_tool == QLatin1String("picture")) {
        o.type = ObjectType::Picture;
        o.line = token("frame-edge", QColor("#9aa4af"));
        o.lineWidth = 0.5;
    } else {
        o.type = m_shapeKind;
        o.fill = token("accent-wash", QColor("#e4edfb"));
        o.line = token("fill-path", QColor("#1b2026"));
        o.lineWidth = 0.5;
    }
    return o;
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event)
{
    const Drag was = m_drag;
    m_drag = Drag::None;
    m_handle = NoHandle;
    applyCursor();

    switch (was) {
    case Drag::ZoomMarquee:
        if (m_dragMoved && m_marquee.width() > 1 && m_marquee.height() > 1) {
            zoomToRect(m_marquee);
        } else if (event->modifiers() & Qt::ShiftModifier) {
            zoomOut(event->position().toPoint());
        } else {
            zoomIn(event->position().toPoint());
        }
        m_marquee = QRectF();
        viewport()->update();
        break;

    case Drag::Marquee: {
        if (m_publication && m_dragMoved) {
            QStringList hit;
            for (const PageObject &o : m_publication->objects()) {
                if (!o.hidden && m_marquee.intersects(o.bounds()))
                    hit.append(o.id);
            }
            if (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
                hit = m_selection + hit;
            setSelection(hit);
        }
        m_marquee = QRectF();
        viewport()->update();
        break;
    }

    case Drag::Create: {
        if (!m_publication || !m_undo)
            break;
        QRectF box = m_marquee;
        if (!m_dragMoved || box.width() < 2 || box.height() < 2) {
            // A click rather than a drag gets a default-sized object there,
            // which is how PagePlus's text and shape tools behave.
            const QSizeF fallback = m_tool == QLatin1String("artistic-text")
                ? QSizeF(180, 40)
                : QSizeF(200, 120);
            box = QRectF(m_dragStartPage, fallback);
        }
        PageObject o = newObjectFor(box);
        m_undo->begin();
        const QString id = m_publication->addObject(o);
        m_undo->commit(QStringLiteral("Draw %1").arg(Doc::typeName(o.type)));
        m_undo->breakMerge();
        m_marquee = QRectF();
        setSelection({id});
        // The tool goes back to Pointer *before* the editor opens: setTool()
        // closes any open editor, so opening it first would close it again and
        // "draw a frame and type" would need two gestures instead of one.
        Q_EMIT toolFinished();
        if (Doc::isTextual(o.type))
            beginTextEdit(id);
        break;
    }

    case Drag::Move:
    case Drag::Resize:
        // The drag is over, so the next one is its own undo entry even though
        // it carries the same merge key.
        if (m_undo)
            m_undo->breakMerge();
        break;

    case Drag::Pan:
    case Drag::None:
        break;
    }
    m_dragOriginals.clear();
}

void CanvasView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!m_publication || m_tool != QLatin1String("pointer")) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    const QString hit = objectAt(toPage(event->position()));
    if (hit.isEmpty())
        return;
    const PageObject *o = m_publication->object(hit);
    if (o && Doc::isTextual(o->type)) {
        setSelection({hit});
        beginTextEdit(hit);
    }
}

void CanvasView::wheelEvent(QWheelEvent *event)
{
    // Ctrl+wheel zooms about the pointer; a plain wheel scrolls, which is the
    // behaviour every application on the desktop has.
    if (event->modifiers() & Qt::ControlModifier) {
        const int steps = event->angleDelta().y();
        if (steps > 0)
            zoomIn(event->position().toPoint());
        else if (steps < 0)
            zoomOut(event->position().toPoint());
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

void CanvasView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        deleteSelection();
        event->accept();
        return;
    case Qt::Key_Escape:
        if (isEditingText())
            endTextEdit();
        else
            clearSelection();
        event->accept();
        return;
    case Qt::Key_Space:
        if (!event->isAutoRepeat() && !isEditingText()) {
            m_spacePanning = true;
            applyCursor();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down: {
        if (m_selection.isEmpty() || !m_publication || !m_undo)
            break;
        // One point a press, ten with Shift — a nudge and a bigger nudge.
        const double step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
        QPointF delta;
        if (event->key() == Qt::Key_Left)
            delta.setX(-step);
        else if (event->key() == Qt::Key_Right)
            delta.setX(step);
        else if (event->key() == Qt::Key_Up)
            delta.setY(-step);
        else
            delta.setY(step);

        m_undo->begin();
        for (const QString &id : m_selection) {
            const PageObject *o = m_publication->object(id);
            if (!o || o->locked)
                continue;
            PageObject moved = *o;
            moved.box.translate(delta);
            m_publication->updateObject(moved);
        }
        m_undo->commit(QStringLiteral("Nudge Object"),
                       QStringLiteral("nudge:") + m_selection.join(QLatin1Char(',')));
        viewport()->update();
        event->accept();
        return;
    }
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void CanvasView::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && m_spacePanning) {
        m_spacePanning = false;
        applyCursor();
        event->accept();
        return;
    }
    QAbstractScrollArea::keyReleaseEvent(event);
}

void CanvasView::leaveEvent(QEvent *event)
{
    Q_EMIT pointerLeft();
    QAbstractScrollArea::leaveEvent(event);
}

// ------------------------------------------------------------ text editing

bool CanvasView::isEditingText() const
{
    return m_editor != nullptr;
}

void CanvasView::beginTextEdit(const QString &id)
{
    if (!m_publication)
        return;
    const PageObject *o = m_publication->object(id);
    if (!o || !Doc::isTextual(o->type) || o->locked)
        return;
    if (m_editingId == id && m_editor)
        return;
    endTextEdit();

    m_editingId = id;
    m_editor = new QTextEdit(viewport());
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->setAcceptRichText(false);
    m_editor->setPlainText(o->text);
    m_editor->setFont(fontFor(*o));
    m_editor->setAlignment(o->style.align);
    m_editor->setWordWrapMode(o->type == ObjectType::TextFrame ? QTextOption::WordWrap
                                                               : QTextOption::NoWrap);
    QPalette pal = m_editor->palette();
    pal.setColor(QPalette::Text, o->style.colour);
    pal.setColor(QPalette::Base, Qt::transparent);
    m_editor->setPalette(pal);

    const QRectF r = toViewport(textRect(*o));
    m_editor->setGeometry(r.toRect());
    m_editor->show();
    m_editor->setFocus(Qt::OtherFocusReason);
    m_editor->moveCursor(QTextCursor::End);

    // Every keystroke goes into the document straight away, coalesced into one
    // undo entry per frame, so closing the window never loses what was typed.
    connect(m_editor, &QTextEdit::textChanged, this, [this] {
        if (!m_publication || !m_undo || !m_editor)
            return;
        const PageObject *current = m_publication->object(m_editingId);
        if (!current || current->text == m_editor->toPlainText())
            return;
        PageObject edited = *current;
        edited.text = m_editor->toPlainText();
        m_undo->begin();
        m_publication->updateObject(edited);
        m_undo->commit(QStringLiteral("Type Text"), QStringLiteral("text:") + m_editingId);
    });

    Q_EMIT hint(QStringLiteral("Type into the frame. Escape, or a click outside it, finishes."));
    viewport()->update();
}

void CanvasView::endTextEdit()
{
    if (!m_editor)
        return;
    // The text is already in the document — the editor writes through on every
    // change — so this only has to close the editor and seal the undo entry.
    QTextEdit *editor = m_editor;
    m_editor = nullptr;
    m_editingId.clear();
    editor->deleteLater();
    if (m_undo)
        m_undo->breakMerge();
    setFocus(Qt::OtherFocusReason);
    viewport()->update();
}

// ---------------------------------------------------------------- painting

QFont CanvasView::fontFor(const PageObject &o) const
{
    QFont f(o.style.family);
    // Qt sizes fonts in points and scales them by the painter, so the font is
    // asked for at its real point size and the painter's transform does the
    // zoom. setPointSizeF would re-apply the screen DPI on top of our own.
    f.setPixelSize(qMax(1, int(qRound(o.style.size * scale()))));
    f.setBold(o.style.bold);
    f.setItalic(o.style.italic);
    f.setUnderline(o.style.underline);
    return f;
}

QRectF CanvasView::textRect(const PageObject &o) const
{
    const double inset = qMax(0.0, o.style.inset);
    return o.box.normalized().adjusted(inset, inset, -inset, -inset);
}

void CanvasView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    p.fillRect(viewport()->rect(), token("pasteboard", QColor("#8e959d")));

    if (!m_publication)
        return;

    const QRectF page = pageRect();
    paintPage(p, page);

    // The master's objects first, then the page's own on top of them.
    if (const Doc::Master *m = m_publication->masterForPage(m_publication->currentPageIndex())) {
        for (const PageObject &o : m->objects) {
            if (!o.hidden)
                paintObject(p, o);
        }
    }
    for (const PageObject &o : m_publication->objects()) {
        if (o.hidden)
            continue;
        if (o.id == m_editingId)
            continue; // the editor is drawing it
        paintObject(p, o);
    }

    paintSelection(p);

    if (!m_marquee.isNull() && (m_drag == Drag::Marquee || m_drag == Drag::ZoomMarquee
                                || m_drag == Drag::Create)) {
        const QRectF v = toViewport(m_marquee);
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setStyle(m_drag == Drag::Create ? Qt::SolidLine : Qt::DashLine);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(QColor(47, 111, 208, 28));
        p.drawRect(v);
    }
}

void CanvasView::paintPage(QPainter &p, const QRectF &page)
{
    const QRectF v = toViewport(page);
    const Doc::PageSetup setup = m_publication->setup();

    // The bleed, outside the trim, then the sheet, then the margins.
    if (setup.bleed > 0) {
        const QRectF bleed = toViewport(page.adjusted(-setup.bleed, -setup.bleed,
                                                      setup.bleed, setup.bleed));
        QPen pen(token("guide-bleed", QColor("#c0773a")));
        pen.setWidth(1);
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(bleed);
    }

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 40));
    p.drawRect(v.translated(3, 3));
    p.setBrush(token("page", QColor("#ffffff")));
    p.drawRect(v);

    const QRectF margins = toViewport(setup.marginRect());
    if (margins.isValid() && margins.width() > 2 && margins.height() > 2) {
        QPen pen(token("guide-margin", QColor("#9fd0e8")));
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(margins);
    }

    QPen edge(token("border-strong", QColor("#b4bcc5")));
    edge.setWidth(1);
    p.setPen(edge);
    p.setBrush(Qt::NoBrush);
    p.drawRect(v);
}

void CanvasView::paintObject(QPainter &p, const PageObject &o)
{
    const QRectF v = toViewport(o.box.normalized());
    if (!v.intersects(QRectF(viewport()->rect()).adjusted(-64, -64, 64, 64)))
        return;

    p.save();
    if (o.opacity < 1.0)
        p.setOpacity(qBound(0.0, o.opacity, 1.0));
    if (!qFuzzyIsNull(o.rotation)) {
        p.translate(v.center());
        p.rotate(o.rotation);
        p.translate(-v.center());
    }

    QPen pen = Qt::NoPen;
    if (o.line.isValid() && o.lineWidth > 0) {
        pen = QPen(o.line);
        // A line width is a measurement, so it zooms with everything else —
        // but it never disappears, or a hairline rule vanishes at Fit Page.
        pen.setWidthF(qMax(1.0, o.lineWidth * scale()));
        pen.setJoinStyle(Qt::MiterJoin);
    }
    p.setPen(pen);
    p.setBrush(o.fill.isValid() ? QBrush(o.fill) : Qt::NoBrush);

    switch (o.type) {
    case ObjectType::Rectangle:
        if (o.cornerRadius > 0) {
            const double r = o.cornerRadius * scale();
            p.drawRoundedRect(v, r, r);
        } else {
            p.drawRect(v);
        }
        break;
    case ObjectType::Ellipse:
        p.drawEllipse(v);
        break;
    case ObjectType::Line:
        if (pen.style() == Qt::NoPen) {
            QPen fallback(o.line.isValid() ? o.line : token("fill-path", QColor("#1b2026")));
            fallback.setWidthF(qMax(1.0, o.lineWidth * scale()));
            p.setPen(fallback);
        }
        p.drawLine(v.topLeft(), v.bottomRight());
        break;

    case ObjectType::Picture:
    case ObjectType::Pdf: {
        QImage img;
        if (o.source.startsWith(QLatin1String("asset:"))) {
            img = decodeAsset(m_publication->asset(o.source.mid(6)));
        } else if (!o.source.isEmpty() && o.type == ObjectType::Picture) {
            img.load(o.source);
        } else if (!o.source.isEmpty() && o.type == ObjectType::Pdf) {
            QPdfDocument pdf;
            if (pdf.load(o.source) == QPdfDocument::Error::None) {
                const int index = qBound(0, o.sourcePage - 1, qMax(0, pdf.pageCount() - 1));
                img = pdf.render(index, v.size().toSize());
            }
        }

        if (img.isNull()) {
            // An empty frame says so, rather than being a blank rectangle with
            // nothing to explain it. Preflight (section J) will flag it too.
            p.setBrush(token("surface-sunken", QColor("#eef1f4")));
            p.drawRect(v);
            p.setPen(token("text-muted", QColor("#5a646f")));
            p.drawLine(v.topLeft(), v.bottomRight());
            p.drawLine(v.topRight(), v.bottomLeft());
        } else {
            // Fill the frame and crop, which is what "cover" means and what a
            // picture frame does in every DTP application.
            const QSizeF target = v.size();
            QSizeF scaled = QSizeF(img.size());
            scaled.scale(target, Qt::KeepAspectRatioByExpanding);
            QRectF source(0, 0, img.width(), img.height());
            source.setWidth(img.width() * target.width() / scaled.width());
            source.setHeight(img.height() * target.height() / scaled.height());
            source.moveCenter(QPointF(img.width() / 2.0, img.height() / 2.0));
            p.save();
            p.setClipRect(v);
            p.drawImage(v, img, source);
            p.restore();
            if (pen.style() != Qt::NoPen) {
                p.setBrush(Qt::NoBrush);
                p.drawRect(v);
            }
        }
        break;
    }

    case ObjectType::TextFrame:
    case ObjectType::ArtisticText: {
        if (o.fill.isValid()) {
            p.setPen(Qt::NoPen);
            p.drawRect(v);
        }
        if (o.type == ObjectType::TextFrame) {
            // The frame itself is a guide, not ink: visible on screen, never
            // on the press. The same convention as a margin.
            QPen frame(token("frame-edge", QColor("#9aa4af")));
            frame.setWidth(1);
            frame.setStyle(Qt::DotLine);
            p.setPen(frame);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
        }
        if (pen.style() != Qt::NoPen) {
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(v);
        }

        if (!o.text.isEmpty()) {
            p.setPen(o.style.colour);
            p.setFont(fontFor(o));
            QTextOption option(o.style.align | Qt::AlignTop);
            option.setWrapMode(o.type == ObjectType::TextFrame
                                   ? QTextOption::WordWrap
                                   : QTextOption::NoWrap);
            const QRectF r = toViewport(textRect(o));
            p.save();
            p.setClipRect(v);
            p.drawText(r, o.text, option);
            p.restore();
        }
        break;
    }
    }
    p.restore();
}

void CanvasView::paintSelection(QPainter &p)
{
    if (m_selection.isEmpty())
        return;
    const QRectF bounds = selectionBounds();
    if (bounds.isNull())
        return;

    // Every selected object gets a thin outline, and the selection as a whole
    // gets the handles — so a multiple selection shows both what is in it and
    // what resizing it will do.
    QPen each(token("selection", QColor("#2f6fd0")));
    each.setWidth(1);
    p.setPen(each);
    p.setBrush(Qt::NoBrush);
    bool anyLocked = false;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (!o)
            continue;
        anyLocked = anyLocked || o->locked;
        p.drawRect(toViewport(o->bounds()));
    }

    QRectF rects[HandleCount];
    handleRects(bounds, rects);
    const QColor fill = anyLocked ? token("locked-handle", QColor("#9aa4af"))
                                  : token("handle-fill", QColor("#ffffff"));
    p.setPen(QPen(token("handle-stroke", QColor("#2f6fd0")), 1));
    p.setBrush(fill);
    for (int i = 0; i < HandleCount; ++i)
        p.drawRect(rects[i]);
}

#pragma once

#include "../doc/Units.h"

#include <QToolButton>
#include <QWidget>

class CanvasView;

/** A ruler along one edge of the canvas.
 *
 *  It reads its scale and its scroll position from the canvas rather than
 *  keeping its own, so there is no way for the two to disagree. The origin is
 *  movable (parity A, "Rulers (movable origin)"): dragging the ruler moves the
 *  zero mark, and double-clicking it puts the zero back on the page corner.
 */
class Ruler : public QWidget
{
    Q_OBJECT

public:
    Ruler(Qt::Orientation orientation, CanvasView *canvas, QWidget *parent = nullptr);

    QSize sizeHint() const override;

    /** Where the pointer is, in page points, so the ruler can mark it. */
    void setPointerPosition(double pagePoints);
    void clearPointerPosition();

    /** Where @a pagePoints falls along this ruler, in its own coordinates.
     *  Public because a ruler that disagrees with the canvas beside it is
     *  worse than no ruler, and that is a thing to assert rather than hope. */
    double pixelAt(double pagePoints) const;
    /** The page coordinate at @a pixel of this ruler. */
    double pageAt(int pixel) const;

Q_SIGNALS:
    /** The user dragged the zero mark to @a pagePoints on this axis. */
    void originMoved(Qt::Orientation orientation, double pagePoints);
    /** The user double-clicked, asking for the origin back at the page corner. */
    void originReset();

    /** A drag off the ruler began: make a guide parallel to it. A horizontal
     *  ruler makes a horizontal guide, whose position is a `y` (`X5` p. 55). */
    void guideStarted(Qt::Orientation guideOrientation, double pagePoints);
    /** The drag moved: the guide is now here. */
    void guideDragged(double pagePoints);
    /** The drag finished. @a onRuler is true when it was dropped back on the
     *  ruler, which is how a guide is thrown away. */
    void guideDropped(bool onRuler);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    /** The spacing between labelled ticks, in points, chosen so labels never
     *  collide at the current zoom. */
    double majorStep() const;
    /** The publication's own scale, or full size when there is none. */
    double publicationScale() const;
    int minorDivisions() const;
    /** The distance between this widget's origin and the canvas viewport's. */
    double viewportOffset() const;
    /** Where a guide dragged from this ruler would sit, given a mouse event on
     *  it: the page coordinate on the axis *across* the ruler, read through the
     *  canvas so the two cannot disagree. */
    double guidePositionFor(const QPointF &localPosition) const;

    Qt::Orientation m_orientation;
    CanvasView *m_canvas;
    double m_pointer = 0;
    bool m_hasPointer = false;
    /** True between press and release while a guide is being dragged off. */
    bool m_draggingGuide = false;
};

/** The square where the two rulers meet.
 *
 *  Clicking it switches the canvas cursor between the mouse pointer and the
 *  crosshair, and its icon says which one is on (JAN-992). Dragging it sets a
 *  new zero point and double-clicking it puts the zero back on the page's top
 *  left corner — the two gestures §13.1 describes. A double-click is two
 *  clicks as well, so the cursor switches twice and ends where it began.
 */
class RulerCorner : public QToolButton
{
    Q_OBJECT

public:
    RulerCorner(CanvasView *canvas, QWidget *parent = nullptr);

Q_SIGNALS:
    /** The zero point was dragged to @a pagePoint. */
    void originDragged(const QPointF &pagePoint);
    /** The corner was double-clicked: the zero point goes back to the page. */
    void originReset();

protected:
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    CanvasView *m_canvas;
    bool m_dragging = false;
    QPoint m_pressed;
};

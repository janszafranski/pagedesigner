#pragma once

#include "../doc/Units.h"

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
    int minorDivisions() const;
    /** The distance between this widget's origin and the canvas viewport's. */
    double viewportOffset() const;

    Qt::Orientation m_orientation;
    CanvasView *m_canvas;
    double m_pointer = 0;
    bool m_hasPointer = false;
    bool m_dragging = false;
};

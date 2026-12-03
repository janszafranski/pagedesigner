#pragma once

#include "../doc/Publication.h"

#include <QAbstractScrollArea>
#include <QPointer>
#include <QRectF>
#include <QStringList>

class QTextEdit;

namespace Doc {
class UndoStack;
}

/** The canvas: the page, the pasteboard around it, and everything on them.
 *
 *  Geometry is kept in points and converted at the moment of painting, so zoom
 *  is one number and nothing in the document is ever stored in pixels. The
 *  conversion is `scale()` viewport pixels per point; `toViewport()` and
 *  `toPage()` are the only two places that know about it.
 */
class CanvasView : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit CanvasView(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    Doc::Publication *publication() const { return m_publication; }

    // --- tools -----------------------------------------------------------
    /** The active tool, by its id in the Tools rail: "pointer", "pan",
     *  "zoom", "frame-text", "artistic-text", "smart-shapes". */
    QString tool() const { return m_tool; }
    void setTool(const QString &id);
    /** For the shape tools: which shape the next drag draws. */
    void setShapeKind(Doc::ObjectType type);
    Doc::ObjectType shapeKind() const { return m_shapeKind; }

    // --- zoom and view ---------------------------------------------------
    /** Viewport pixels per point. */
    double scale() const;
    /** 1.0 is 100% — the page at its physical size, as near as the screen's
     *  reported resolution allows. */
    double zoom() const { return m_zoom; }
    /** Set the zoom, keeping @a anchor (in viewport coordinates) still. A null
     *  anchor keeps the centre of the view still. */
    void setZoom(double zoom, const QPoint &anchor = QPoint(-1, -1));
    void zoomToFitPage();
    void zoomToFitWidth();
    void zoomActualSize();
    /** Zoom so that @a pageRect fills the viewport — the Zoom tool's marquee. */
    void zoomToRect(const QRectF &pageRect);
    void zoomIn(const QPoint &anchor = QPoint(-1, -1));
    /** Scroll so that @a pagePoint is in the middle of the viewport. */
    void centreOn(const QPointF &pagePoint);
    void zoomOut(const QPoint &anchor = QPoint(-1, -1));

    QPointF toViewport(const QPointF &pagePoint) const;
    QPointF toPage(const QPointF &viewportPoint) const;
    QRectF toViewport(const QRectF &pageRect) const;

    /** The ruler origin — the page point the rulers call zero. */
    QPointF rulerOrigin() const { return m_rulerOrigin; }
    void setRulerOrigin(const QPointF &pagePoint);

    /** The whole scrollable area in page points: the page, plus the pasteboard
     *  margin all round it. */
    QRectF sceneRect() const;
    /** The page rectangle in page points — always at the origin. */
    QRectF pageRect() const;

    // --- selection -------------------------------------------------------
    QStringList selection() const { return m_selection; }
    void setSelection(const QStringList &ids);
    void selectAll();
    void clearSelection();
    /** The bounding box of the selection, in page points. */
    QRectF selectionBounds() const;

    /** Delete the selected objects, as one undo entry. */
    void deleteSelection();

    /** Begin editing the text of @a id, as the Text tool and a double-click
     *  both do. Does nothing for an object that holds no text. */
    void beginTextEdit(const QString &id);
    /** Write the editor's text back into the object and close the editor. */
    void endTextEdit();
    bool isEditingText() const;

Q_SIGNALS:
    void selectionChanged();
    /** The pointer moved to @a pagePoint — the status bar's cursor readout. */
    void pointerMoved(const QPointF &pagePoint);
    void pointerLeft();
    /** Zoom or scroll changed: the rulers and the status bar redraw. */
    void viewChanged();
    /** One line for the hint bar. */
    void hint(const QString &text);
    /** A tool finished its one action and the rail should go back to Pointer,
     *  which is what every creation tool in PagePlus does. */
    void toolFinished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    enum class Drag {
        None,
        Marquee,
        Move,
        Resize,
        Pan,
        ZoomMarquee,
        Create,
    };

    /** The eight resize handles, in the order they are drawn. */
    enum Handle {
        NoHandle = -1,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left,
        HandleCount,
    };

    void updateScrollBars();
    void paintPage(QPainter &p, const QRectF &page);
    void paintObject(QPainter &p, const Doc::PageObject &o);
    void paintSelection(QPainter &p);
    QFont fontFor(const Doc::PageObject &o) const;
    /** The text rectangle inside a text object, after its inset. */
    QRectF textRect(const Doc::PageObject &o) const;

    /** The topmost object at @a pagePoint, or an empty string. */
    QString objectAt(const QPointF &pagePoint) const;
    /** Which handle of the selection @a viewportPoint is on. */
    Handle handleAt(const QPoint &viewportPoint) const;
    /** The handle rectangles for @a pageBounds, in viewport coordinates. */
    void handleRects(const QRectF &pageBounds, QRectF *out) const;
    Qt::CursorShape cursorForHandle(Handle handle) const;
    void applyCursor();

    void applyResize(const QPointF &pagePoint, bool keepProportions);
    void applyMove(const QPointF &pagePoint, bool constrainAxis);
    Doc::PageObject newObjectFor(const QRectF &pageRect) const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    QString m_tool = QStringLiteral("pointer");
    Doc::ObjectType m_shapeKind = Doc::ObjectType::Rectangle;
    double m_zoom = 1.0;
    QPointF m_rulerOrigin;

    QStringList m_selection;

    Drag m_drag = Drag::None;
    Handle m_handle = NoHandle;
    QPoint m_dragStartViewport;
    QPointF m_dragStartPage;
    QRectF m_marquee;           // page points, while dragging
    QVector<Doc::PageObject> m_dragOriginals;
    QRectF m_dragOriginalBounds;
    bool m_dragMoved = false;

    QTextEdit *m_editor = nullptr;
    QString m_editingId;

    bool m_spacePanning = false;
};

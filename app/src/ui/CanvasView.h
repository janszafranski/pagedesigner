#pragma once

#include "../doc/Publication.h"
#include "../doc/Snapping.h"
// QPointer<Doc::UndoStack> needs the whole type, not a forward declaration.
#include "../doc/UndoStack.h"
#include "../text/SpellChecker.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QPointer>
#include <QRectF>
#include <QStringList>

#include <memory>

class TextEditor;

/** The canvas: the page, the pasteboard around it, and everything on them.
 *
 *  Geometry is kept in points and converted at the moment of painting, so zoom
 *  is one number and nothing in the document is ever stored in pixels.
 *
 *  There are two coordinate systems and one conversion between them. **Page**
 *  coordinates are a single page's own, from its top left corner. **Scene**
 *  coordinates are the canvas's, and in page view the two are the same thing —
 *  but a spread puts two pages side by side and booklet view puts several on a
 *  printed sheet, so in general a page sits at an offset in the scene. A
 *  Placement is a page and that offset; `toViewport()` and `toScene()` are the
 *  only two places that know about the zoom.
 */
class CanvasView : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit CanvasView(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    Doc::Publication *publication() const { return m_publication; }
    Doc::UndoStack *undoStack() const { return m_undo; }

    // --- tools -----------------------------------------------------------
    /** The active tool, by its id in the Tools rail: "pointer", "pan",
     *  "zoom", "guide", "frame-text", "artistic-text", "smart-shapes". */
    QString tool() const { return m_tool; }
    void setTool(const QString &id);
    /** For the shape tools: which shape the next drag draws. */
    void setShapeKind(Doc::ObjectType type);
    Doc::ObjectType shapeKind() const { return m_shapeKind; }

    // --- what is on screen -----------------------------------------------
    /** How the canvas lays the pages out: one page, a spread of facing pages,
     *  or the imposed sheets a booklet prints as. */
    enum class ViewMode {
        Page,
        Spread,
        Booklet,
    };
    ViewMode viewMode() const { return m_viewMode; }
    void setViewMode(ViewMode mode);
    static QString viewModeName(ViewMode mode);

    /** One page on screen: which page, where its top left corner is in scene
     *  coordinates, and how it is turned. */
    struct Placement
    {
        int page = -1;
        QPointF origin;
        double rotation = 0;
        QSizeF size;

        /** The page's rectangle in scene coordinates. */
        QRectF rect() const { return QRectF(origin, size); }
    };
    /** The pages on screen, in paint order. Page view has one; a spread has
     *  two; booklet view has every page of every sheet.
     *
     *  Cached: `toViewport()` needs the current page's offset and is called
     *  once per point painted, so working the layout out each time would
     *  impose a 32-page booklet thousands of times per frame. */
    const QVector<Placement> &placements() const;
    /** The sheets of paper on screen, in scene coordinates. Page and spread
     *  view have none — the page *is* the sheet. */
    const QVector<QRectF> &sheetRects() const;
    /** The placement @a scenePoint falls in, or one with page == -1. */
    Placement placementAt(const QPointF &scenePoint) const;
    /** Where a sheet's top left corner sits in the booklet-view layout. */
    QPointF sheetOrigin(const Doc::Impose::Sheet &sheet) const;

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
    /** Fit the whole layout — the spread, or the sheet in booklet view. */
    void zoomToFitSpread();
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

    /** The whole scrollable area in scene points: everything on screen, plus
     *  the pasteboard margin all round it. */
    QRectF sceneRect() const;
    /** The current page's rectangle in scene points. */
    QRectF pageRect() const;
    /** Everything on screen: the page, the spread, or the sheets. */
    QRectF layoutRect() const;

    // --- what is drawn, and what things snap to --------------------------
    /** The view toggles, by the name View menu uses: "ruler-guides",
     *  "margin-guides", "row-and-column-guides", "bleed-guides", "dot-grid",
     *  "baseline-grid", "crosshair", "frame-edges", "master-page-objects",
     *  "snapping", "snap-grid", "snap-guides", "snap-margins", "snap-objects",
     *  "snap-dynamic-guides". §13.3's defaults are the defaults here. */
    bool viewOption(const QString &name) const;
    void setViewOption(const QString &name, bool on);
    /** Every option name, for the window that wires them to the menu. */
    static QStringList viewOptionNames();

    /** How near, in screen pixels, a snap takes effect. Pixels and not points
     *  so the feel does not change with zoom (§13.3). */
    int snapTolerance() const { return m_snapTolerance; }
    void setSnapTolerance(int pixels);

    // --- selection -------------------------------------------------------
    QStringList selection() const { return m_selection; }
    void setSelection(const QStringList &ids);
    void selectAll();
    void clearSelection();
    /** The bounding box of the selection, in page points. */
    QRectF selectionBounds() const;

    /** Delete the selected objects, as one undo entry. */
    void deleteSelection();

    // --- guides ----------------------------------------------------------
    /** The guides the Guide tool has selected. */
    QStringList guideSelection() const { return m_guideSelection; }
    void setGuideSelection(const QStringList &ids);
    /** Make a guide across the middle of the page, as §9.8's two buttons do,
     *  and select it. */
    QString newGuide(Qt::Orientation orientation);
    /** Copy the selected guides, offset a little so the copy can be seen. */
    void duplicateSelectedGuides();
    void deleteSelectedGuides();

    /** A guide being dragged off a ruler: create it, follow the drag, and
     *  either keep it or throw it away. The Ruler drives these. */
    void beginRulerGuide(Qt::Orientation orientation, double position);
    void updateRulerGuide(double position);
    void finishRulerGuide(bool discard);

    /** Text ▸ Spell as You Type. Not one of the View menu's options: it lives
     *  on the Text menu (UI spec §3) and it changes what is checked rather
     *  than what is drawn. */
    bool spellAsYouType() const { return m_spellAsYouType; }
    void setSpellAsYouType(bool on);

    /** Re-run the spell check over the story being edited, if spell-as-you-type
     *  is on. Called after every edit; drawing never checks anything itself. */
    void refreshMisspellings();

    /** Begin editing the story @a id shows, as the Text tool and a
     *  double-click both do. Does nothing for an object that holds no story a
     *  person may type in. */
    void beginTextEdit(const QString &id);
    /** Finish editing: the text is already in the publication, because every
     *  keystroke writes through. */
    void endTextEdit();
    bool isEditingText() const;
    /** The caret and the selection, and every operation on the story under
     *  them. The window's panels, menus and context toolbar drive the text
     *  through this. Never null. */
    TextEditor *textEditor() const { return m_text; }

    /** Text ▸ Edit Wrap Outline: put handles on @a id's wrap outline so its
     *  nodes can be dragged. The wrap outline is not the object's shape and
     *  not its crop — that separation is what makes this a mode of its own
     *  (parity E, "the crop outline and the wrap outline kept separate, and
     *  the wrap outline editable"). */
    void beginWrapOutlineEdit(const QString &id);
    void endWrapOutlineEdit();
    QString editingWrapOutline() const { return m_wrapOutlineId; }

Q_SIGNALS:
    void selectionChanged();
    /** A text frame was entered or left: the window swaps the context
     *  toolbar to the Text bar (UI spec §9.12) on this. */
    void textEditingChanged();
    /** An object was clicked with the Pointer tool, at @a pagePoint. The
     *  Format Painter listens for this: it is armed in the window and applied
     *  by a click on the canvas, and a click is the only thing that tells the
     *  two apart from an ordinary selection. */
    void objectClicked(const QString &id, const QPointF &pagePoint);
    /** The Guide tool's selection changed. */
    void guideSelectionChanged();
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
    /** Only to claim the keystrokes the text editor needs. A single-letter
     *  tool shortcut and a letter being typed into a frame are the same key
     *  press, and Qt gives a shortcut first refusal — so with a caret in a
     *  story the canvas has to say "that one is mine". */
    bool event(QEvent *event) override;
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
        MoveGuide,
        /** A node of a wrap outline. */
        WrapNode,
        /** The selected text, being dragged to somewhere else in the story. */
        DragText,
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

    /** The layout — the placements, the sheets and the rectangle round them —
     *  has to be worked out again. */
    void invalidateLayout();
    void rebuildLayout() const;

    void updateScrollBars();
    void paintSheets(QPainter &p);
    void paintPageFurniture(QPainter &p, const Placement &placement);
    void paintGrid(QPainter &p, const Placement &placement);
    void paintGuides(QPainter &p, const Placement &placement);
    void paintSelection(QPainter &p);
    void paintSnapFeedback(QPainter &p);
    /** The offset of the current page in the scene — zero in page view. */
    QPointF currentPageOrigin() const;

    /** The topmost object at @a pagePoint on the current page, or an empty
     *  string. Honours the layers' visible, locked and current state. */
    QString objectAt(const QPointF &pagePoint) const;
    /** The guide within a few pixels of @a pagePoint, or an empty string. */
    QString guideAt(const QPointF &pagePoint) const;
    /** Which handle of the selection @a viewportPoint is on. */
    Handle handleAt(const QPoint &viewportPoint) const;
    /** The handle rectangles for @a pageBounds, in viewport coordinates. */
    void handleRects(const QRectF &pageBounds, QRectF *out) const;
    Qt::CursorShape cursorForHandle(Handle handle) const;
    void applyCursor();

    void applyResize(const QPointF &pagePoint, bool keepProportions);
    void applyMove(const QPointF &pagePoint, bool constrainAxis);
    Doc::PageObject newObjectFor(const QRectF &pageRect) const;

    /** Snap @a rect, which is where the drag would put the selection. @a ignore
     *  names objects not to snap to — the ones being dragged. Fills in the
     *  feedback the canvas draws. */
    QPointF snapDelta(const QRectF &rect, const QStringList &ignore);
    /** Snap one coordinate on one axis — a guide being dragged. */
    double snapGuide(Qt::Orientation orientation, double position);
    /** Record which objects are stuck to which guides after a move, so a
     *  sticky guide can take them with it later. */
    void updateStickiness(const QStringList &ids);

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    QString m_tool = QStringLiteral("pointer");
    Doc::ObjectType m_shapeKind = Doc::ObjectType::Rectangle;
    double m_zoom = 1.0;
    QPointF m_rulerOrigin;
    ViewMode m_viewMode = ViewMode::Page;
    mutable bool m_layoutDirty = true;
    mutable QVector<Placement> m_placements;
    mutable QVector<QRectF> m_sheets;
    mutable QRectF m_layoutRect;
    mutable QPointF m_currentOrigin;
    QHash<QString, bool> m_viewOptions;
    int m_snapTolerance = 6;

    QStringList m_selection;
    QStringList m_guideSelection;

    Drag m_drag = Drag::None;
    Handle m_handle = NoHandle;
    QPoint m_dragStartViewport;
    QPointF m_dragStartPage;
    QRectF m_marquee;           // page points, while dragging
    QVector<Doc::PageObject> m_dragOriginals;
    /** The stories of the objects being resized, as they were when the drag
     *  started. Artistic text scales its type with its box, and the scale is
     *  computed from the start of the drag — so the text it is applied to has
     *  to be the text from the start of the drag too, or every mouse-move
     *  would scale the scaling. */
    QHash<QString, Text::Story> m_dragStories;
    QRectF m_dragOriginalBounds;
    bool m_dragMoved = false;
    /** The guides being dragged, and where each started. */
    QHash<QString, double> m_guideOriginals;
    /** The guide a ruler drag made, so the drag can move it and the release
     *  can keep or discard it. */
    QString m_rulerGuide;

    /** What the last snap landed on, for the lines drawn while dragging. */
    bool m_snappedX = false;
    bool m_snappedY = false;
    Doc::Snap::Line m_snapLineX;
    Doc::Snap::Line m_snapLineY;

    TextEditor *m_text = nullptr;
    /** The misspellings of the story being edited, by story id, for the
     *  renderer to underline. Worked out in refreshMisspellings(). */
    QHash<QString, QVector<QPair<int, int>>> m_misspellings;
    /** Opened the first time spell-as-you-type is used, and kept: loading a
     *  Hunspell dictionary is not something to do per keystroke. */
    std::unique_ptr<Text::SpellChecker> m_speller;
    bool m_spellAsYouType = false;

    bool m_spacePanning = false;

    /** The object whose wrap outline is being edited, and which of its nodes
     *  is under the pointer. */
    QString m_wrapOutlineId;
    int m_wrapNode = -1;
    /** The wrap outline's nodes while it is being edited, in the object's own
     *  coordinates. Written back to the object on release. */
    QPolygonF m_wrapNodes;
    void paintWrapOutline(QPainter &p);
    /** Which node of the outline being edited @a viewportPoint is on. */
    int wrapNodeAt(const QPoint &viewportPoint) const;

    /** A press landed inside the text selection: the release either drops the
     *  text somewhere else or puts the caret where it was pressed. */
    bool m_textDragPending = false;
};

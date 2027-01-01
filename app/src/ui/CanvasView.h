#pragma once

#include "../doc/Publication.h"
#include "../doc/Snapping.h"
// QPointer<Doc::UndoStack> needs the whole type, not a forward declaration.
#include "../doc/UndoStack.h"
#include "../text/SpellChecker.h"
#include "TextEditor.h"
#include "../pic/Brush.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QPainterPath>
#include <QPointer>
#include <QRectF>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

class TextFloatBar;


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
class CanvasView : public QAbstractScrollArea, public TextEditorHost
{
    Q_OBJECT

public:
    explicit CanvasView(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    // The first two answers `TextEditorHost` wants; see the block beside
    // `textEditor()` for the other five.
    Doc::Publication *publication() const override { return m_publication; }
    Doc::UndoStack *undoStack() const override { return m_undo; }

    // --- tools -----------------------------------------------------------
    /** The active tool, by its id in the Tools rail: "pointer", "pan",
     *  "zoom", "guide", "frame-text", "artistic-text", "smart-shapes",
     *  "pencil", "pen", "straight-line", "rotate", "mesh-warp", "lasso". */
    QString tool() const { return m_tool; }
    /** A mouse button is down on the canvas — a gesture is under way. */
    bool isPointerDown() const { return m_pointerDown; }
    /** Which cursor the canvas is wearing, by the name setViewportCursor()
     *  was given — the drawn ones are all Qt::BitmapCursor, so the shape
     *  alone cannot tell the Fill tool's from the Pen's. */
    QString cursorName() const { return m_cursorName; }
    void setTool(const QString &id);
    /** For the shape tools: which shape the next drag draws. */
    void setShapeKind(Doc::ObjectType type);
    Doc::ObjectType shapeKind() const { return m_shapeKind; }
    /** Which Smart Shape the Smart Shapes tool draws, by its id in the rail's
     *  flyout — "rectangle", "star-5", "speech-bubble" (`P4`). */
    void setShapeId(const QString &id);
    QString shapeId() const { return m_shapeId; }
    /** Change the selected Smart Shape into another one without redrawing it —
     *  the gallery in §9.24's zone A, and the reason PagePlus calls these
     *  always at hand. */
    bool swapShape(const QString &id);
    /** Set parameter @a index of the selected Smart Shapes. */
    bool setShapeParameter(int index, double value);

    /** The Pencil's curve fit, 0…1: how hard it pulls (§9.21). */
    void setPencilSmoothness(double smoothness);
    double pencilSmoothness() const { return m_pencilSmoothness; }
    /** The Pen's segment mode: "straight", "bezier" or "smooth" (§9.22). */
    void setPenSegment(const QString &mode);
    QString penSegment() const { return m_penSegment; }
    /** The angle a Shift-drag constrains to, in degrees; zero is free. Shared
     *  by the Straight Line tool and the Rotate tool (§9.23, §9.5). */
    void setConstrainAngle(double degrees);
    double constrainAngle() const { return m_constrain; }

    /** The Rotate tool's centre of rotation, in page points — the crosshair
     *  §13.4 draws and the drag moves. Until something moves it this is the
     *  selection's own centre, which is what the rotate drag falls back to,
     *  so it is a real point whenever there is a selection. §9.5's Centre,
     *  Centre X and Centre Y are the same pivot typed instead of dragged. */
    QPointF rotationCentre() const;
    /** Whether the centre has been moved off the selection's own. §9.5's
     *  Centre drop-down reads this as "Custom". */
    bool isRotationCentreMoved() const;
    /** Put the centre at @a pagePoint. @a moved false lets it go back to
     *  following the selection, which is what the drop-down's "Centre" means
     *  and is not the same as setting it to the centre once.
     *
     *  With one object selected the centre is the object's own, saved with it
     *  as `PageObject::pivot` and undone like any other edit (JAN-1103); for
     *  several it is the canvas's, and goes when the selection does. */
    void setRotationCentre(const QPointF &pagePoint, bool moved = true);
    /** JAN-1103, JAN-1112: the Pointer's selection has a turn handle on a
     *  stalk — a line straight up from the centre marker, past the top edge,
     *  to a round knob — that turns it about the marker; Ctrl-drag on the
     *  marker moves it. The eight handles all resize.
     *  True when the selection shows the stalk, the knob and the marker. */
    bool showsTurnHandle() const;
    /** True when the selection is drawn: its outline and handles. Not while
     *  text started with a click is typed (JAN-1106). */
    bool selectionBoxShown() const;
    /** The knob on the end of the stalk, in page points: the Pointer's, or
     *  the marching ants' under a selection tool — or a null point when
     *  neither shows one. It turns with the object, so it is "above" it in
     *  the object's own frame, a fixed distance on screen past its top edge;
     *  below the bottom edge instead when above would be off the canvas. */
    QPointF turnKnob() const;
    /** JAN-1112's soft snap: @a degrees caught on 0°, 90°, 180° or 270° (or
     *  any multiple of 90°) when it is within a degree of one, else as it is.
     *  A turn drag without Shift goes through it; a typed angle does not. */
    static double softSnapAngle(double degrees);
    /** The marching ants' box under a selection tool that turns them, in page
     *  points — or a null rectangle when there are none. */
    QRectF antsTurnBox() const;
    /** The point the ants turn about: their middle, until the marker that
     *  shows it is dragged somewhere else. */
    QPointF antsRotationCentre() const;

    /** The line and the fill the drawing tools give the next thing they draw —
     *  the stroke and fill group on §9.21–§9.24's and §9.30's bars.
     *
     *  Setting one is what makes "pick the Pen, set the line colour, draw"
     *  work: the bar writes the pending attribute here and the creation gesture
     *  reads it back. The line is kept **field by field** (JAN-654), so a
     *  colour picked on one drawing bar is the colour every drawing tool then
     *  uses, while a field nobody has touched is still the tool's own — §9.30's
     *  connector keeps its arrowhead and §9.24's Smart Shape its half-point
     *  outline however many times the other rows are used. */
    Ink::Stroke toolLine() const;
    Ink::Fill toolFill() const;
    /** One field of the pending line: the controls of the stroke group, one
     *  each. Width covers `hairline` as well, because one combo sets both, and
     *  Colour covers the whole of the line's fill, because a line takes a
     *  gradient and not only a colour. */
    enum class LineField { Colour, Width, Style, StartEnding, EndEnding, EndingScale };
    /** Record @a line as the pending line, marking @a field — the control's own
     *  — as one the person has set. */
    void setToolLine(const Ink::Stroke &line, LineField field);
    void setToolFill(const Ink::Fill &fill);
    /** What a shape is filled and outlined with until a colour is picked.
     *  Fixed colours, because they are written into the document: they used to
     *  be read off the desktop theme, and on a dark theme a new box came out
     *  near-black and printed that way (JAN-1107). */
    static QColor defaultShapeFill() { return QColor(0xe4, 0xed, 0xfb); }
    static QColor defaultShapeLine() { return QColor(0x1b, 0x20, 0x26); }

    /** True while the Pen is part way through a curve. Enter keeps it, Escape
     *  throws it away, and so does changing tool. */
    bool isDrawingCurve() const { return m_penActive; }
    void finishCurve(bool keep);

    // --- node editing (the Curve bar, §9.25; there is no Node tool) -------
    /** The curve whose nodes are on show, or empty. One selected curve puts
     *  its nodes on the canvas: UI spec §7.1's decision is that the Pointer
     *  does node editing, so there is nothing to switch into. */
    QString nodeEditTarget() const;
    QVector<int> nodeSelection() const { return m_nodeSelection; }
    void setNodeSelection(const QVector<int> &nodes);
    void selectAllNodes();
    /** The operations on §9.25's zone C. Each is one undo entry, and each
     *  returns false when the selection is not the right shape for it — two
     *  end nodes for a join, an interior node for a break. */
    bool setSelectedNodeType(Doc::NodeType type);
    bool addNodeToSelectedSegment();
    bool deleteSelectedNodes();
    bool joinSelectedNodes();
    bool breakSelectedCurve();
    bool closeSelectedCurve();
    bool reverseSelectedCurve();
    bool smoothSelectedNodes();
    /** The selected node's position in page points, and moving it there —
     *  §9.25's Node X and Node Y. */
    QPointF selectedNodePosition() const;
    bool moveSelectedNode(const QPointF &pagePoint);
    /** Make the selected segment straight or curved (§9.25's Segment Type). */
    bool setSelectedSegmentStraight(bool straight);

    // --- mesh warp (§9.29) -----------------------------------------------
    /** The object being warped — the selection, while the Mesh Warp tool is
     *  active. */
    QString warpTarget() const;
    /** Put @a preset's envelope on the warp target, making a mesh if it has
     *  none. An empty preset keeps the mesh it has. */
    bool applyWarpPreset(const QString &preset, int columns = 0, int rows = 0);
    bool setWarpEnabled(bool on);
    bool setWarpFills(bool on);
    bool setWarpNodesSmooth(bool smooth);
    /** Put the mesh back to a regular grid, keeping its size. */
    bool resetWarpMesh();
    bool removeWarp();
    /** Which control point of the mesh §9.29's Node Type, Node X and Node Y
     *  are about. The drag sets it on the press and it stays set once the
     *  button comes up, so the readout beside the page follows the gesture
     *  and the typed route goes to the node the hand last touched. -1 before
     *  anything is touched, which reads as the first node. */
    int warpNode() const { return m_warpNode; }
    void setWarpNode(int node);
    /** That node's position in page points, and moving it there — the drag's
     *  own operation, typed. Both work before there is a mesh: the position
     *  is where a regular 2 × 2 grid would put the node, and moving it makes
     *  that grid first, which is exactly what pressing on the object does. */
    QPointF warpNodePosition() const;
    bool moveWarpNode(const QPointF &pagePoint);

    // --- pictures (§9.16–§9.19, parity G) --------------------------------
    /** The picture the Picture tool puts into the next frame it draws, or
     *  empty. The window arms it: the file dialog belongs to the window and
     *  the gesture belongs to the canvas, so this is where they meet. */
    QString pendingPicture() const { return m_pendingPicture; }
    void setPendingPicture(const QString &path);
    /** The size a picture @a pixels big is placed at when nobody drags one:
     *  300 dpi, the resolution a press wants, shrunk to the margins if that
     *  is bigger than the page. Insert ▸ Picture ▸ From File and a click with
     *  the Picture tool both use it, so "full size" means one thing. */
    QSizeF placedPictureSize(const QSize &pixels) const;
    /** Whether the picture the tool places is embedded or linked. */
    void setPendingPictureEmbedded(bool embed) { m_pendingEmbed = embed; }
    /** Which of §9.16's fourteen frame shapes the Picture Frame tool draws.
     *  A Smart Shape id, because the fourteen are the shape table's. */
    void setFrameShape(const QString &shapeId);
    QString frameShape() const { return m_frameShape; }
    /** Give @a object the outline frame shape @a frameId names, by either
     *  vocabulary. Static and public because §9.16's gallery reshapes a frame
     *  that already exists and the tool shapes one as it is drawn, and both
     *  have to mean exactly the same thing. */
    static void applyFrameShape(Doc::PageObject *object, const QString &frameId);

    /** §9.17's Pan Within Frame. While it is on, dragging inside a picture
     *  moves the picture in its frame rather than moving the object — the one
     *  gesture that has to be armed rather than guessed, because dragging a
     *  picture is already how a picture is moved. */
    bool panWithinFrame() const { return m_panWithinFrame; }
    void setPanWithinFrame(bool on);

    /** The selected picture, or empty when the selection is not one picture.
     *  What every control on §9.16–§9.19 acts on. */
    QString pictureTarget() const;
    /** Drop the picture files @a paths at @a pagePoint, as dropping them on
     *  the canvas does, as one undo entry. Returns how many were put on the
     *  page. Public so the drop and its test are one code path. */
    int dropPictures(const QStringList &paths, const QPointF &pagePoint);
    /** Apply @a change to the selected picture as one undo entry named
     *  @a name. The one way §9.16's and §9.17's controls reach the document,
     *  so none of them can forget to push an entry or to clamp the pan. */
    bool editPicture(const std::function<void(Pic::Settings &)> &change, const QString &name);
    /** The effective resolution of the selected picture, for §9.17's
     *  Resolution label. Zero when there is nothing to say. */
    double pictureDpi() const;

    /** §9.18's two crop modes: drag the frame, or drag the content. */
    enum class CropMode {
        Frame,
        Content,
    };
    CropMode cropMode() const { return m_cropMode; }
    void setCropMode(CropMode mode);
    /** The aspect a Crop Frame drag is held to — width over height, or zero
     *  for free. */
    double cropAspect() const { return m_cropAspect; }
    void setCropAspect(double aspect) { m_cropAspect = aspect; }
    /** How much is cropped off one edge of the selected picture, in points,
     *  and setting it — §9.18's four spin boxes. */
    double cropAmount(Qt::Edge edge) const;
    bool setCropAmount(Qt::Edge edge, double points);
    /** Take the crop off: the outline, the insets and the feather together. */
    bool removeCrop();
    /** §9.19's Outline Preset: give the selected picture a crop outline in the
     *  shape of Smart Shape @a shapeId, or trace the picture's own cutout when
     *  @a shapeId is "trace". */
    bool setCropOutline(const QString &shapeId);
    /** Put the crop outline back to the whole frame, keeping the mode. */
    bool resetCropOutline();
    /** §9.19's Copy to Wrap Outline — the one operation that deliberately
     *  links the crop outline and the wrap outline. */
    bool copyCropToWrapOutline();
    /** Crop the picture under the marching ants to their bounds, as one undo
     *  step, and drop the ants (JAN-1066, PhotoCraft's Crop with a selection).
     *  Non-destructive: the frame closes in and the pixels stay where they
     *  are. With @a outline a lasso-shaped selection also becomes the
     *  Irregular Crop outline. False without ants. */
    bool cropToPixelSelection(bool outline);

    // --- structured content (§9.13–§9.15, §9.30, §9.31; parity F) --------
    /** The selected table or calendar, or empty. What every control on
     *  §9.13's and §9.15's bars acts on. */
    QString tableTarget() const;
    QString chartTarget() const;
    QString calendarTarget() const;
    QString connectorTarget() const;

    /** The cell selection inside the selected table — §8's "a selected table
     *  cell" sub-selection, which is what brings §9.13's `sub` controls to
     *  life. A rectangle, because a merge, a sort key and a border apply to
     *  one. */
    bool hasCellSelection() const { return m_cellRow >= 0 && m_cellColumn >= 0; }
    int cellRow() const { return m_cellRow; }
    int cellColumn() const { return m_cellColumn; }
    int cellRowTo() const { return m_cellRowTo < 0 ? m_cellRow : m_cellRowTo; }
    int cellColumnTo() const { return m_cellColumnTo < 0 ? m_cellColumn : m_cellColumnTo; }
    void setCellSelection(int row, int column, int toRow = -1, int toColumn = -1);
    void clearCellSelection();
    /** Every selected cell, as (row, column) pairs with the covered ones left
     *  out. */
    QVector<QPair<int, int>> selectedCells() const;

    /** Change the selected table as one undo entry named @a name. The one way
     *  §9.13's controls reach the document, so none of them can forget to
     *  push an entry or to put the object's box back round the table. */
    bool editTable(const std::function<void(Content::Table &)> &change, const QString &name);
    /** The same, applied to every selected cell. */
    bool editCells(const std::function<void(Content::Cell &)> &change, const QString &name);

    /** The in-cell caret. Typing goes into the selected cell, Tab and Return
     *  move on, and Escape puts the cell back as it was. */
    bool isEditingCell() const { return m_cellEditing; }
    void beginCellEdit();
    void endCellEdit(bool keep = true);

    /** §9.31's Show Connection Points: draw every object's points, so a
     *  connector can be dragged onto one. */
    bool showConnectionPoints() const { return m_showPoints; }
    void setShowConnectionPoints(bool on);
    /** The connection-point sub-selection: which object, and which of its
     *  points. */
    QString pointObject() const { return m_pointObject; }
    int pointIndex() const { return m_pointIndex; }
    void setPointSelection(const QString &objectId, int index);
    /** §9.31's four commands. Each is one undo entry. */
    bool addConnectionPointAt(const QPointF &page);
    bool setSelectedConnectionPoint(double x, double y, Content::PointDirection direction);
    /** The same, on a point named outright rather than on the sub-selection.
     *  §9.31's bar edits the first of the shape's points when none has been
     *  clicked, and it may not reach that by *making* it the sub-selection:
     *  that reports a selection change, which rebuilds the bar, and the bar
     *  would be rebuilt from inside its own control's signal. */
    bool setConnectionPointAt(const QString &objectId, int index, double x, double y,
                              Content::PointDirection direction);
    bool deleteSelectedConnectionPoint();
    bool resetConnectionPoints();

    /** Which kind of connector the Connector tool draws next (§9.30's three
     *  radio buttons, and the rail's own Connector and Elbow Connector). */
    void setConnectorKind(Content::ConnectorKind kind);
    Content::ConnectorKind connectorKind() const { return m_connectorKind; }
    /** Change the selected connector as one undo entry. */
    bool editConnector(const std::function<void(Content::Connector &)> &change,
                       const QString &name);
    /** §9.30's Reroute: work the route out again from the two shapes. */
    bool rerouteConnector();
    bool detachConnector();

    /** Which chart the Chart Data panel is editing — the selection, or the
     *  panel's own choice when nothing is selected. */
    void setChartDataTarget(const QString &id);
    QString chartDataTarget() const;

    // --- groups ----------------------------------------------------------
    /** Step inside the selected group, so a click picks one member rather
     *  than the whole thing (parity I, "enter a group to edit one member"). */
    bool enterGroup();
    bool leaveGroup();
    /** The group the canvas is inside, or empty. */
    QString groupContext() const { return m_groupContext; }
    /** Select the next object in the page's z-order, or the previous one —
     *  Edit ▸ Select ▸ Next Object, which is Tab. */
    void selectNextObject(bool backwards);
    /** The live readout a drag shows on the object (parity A's tool feedback,
     *  an X9 feature): the size while resizing, the angle while rotating, the
     *  parameter while a shape slider moves. Empty when nothing is dragging. */
    QString toolFeedback() const { return m_feedback; }
    /** Show @a text as the live readout. Public for the one kind of feedback
     *  X9 asks for that is *not* a drag: table row and column insertion
     *  (parity A's tool-feedback line), which is a command and reports what
     *  the grid has become the moment it becomes it. */
    void showFeedback(const QString &text) { setFeedback(text); }

    /** What the last repaint handed the sizing readout (JAN-369, JAN-415).
     *
     *  The readout is two labels drawn on a live box's own right and bottom
     *  edges, and the one thing a static check cannot see is a canvas that
     *  carries the drawing and never calls it — so this is what the gesture
     *  test reads back. `painted` is the number of readouts drawn in the last
     *  frame: zero on an idle canvas, zero again once the button comes up, and
     *  one while a box is being sized or moved. Nothing in the window reads
     *  it. */
    struct Readout {
        /** Which of the widget's two readouts was drawn. A gesture is one or
         *  the other and never both. */
        enum class Kind {
            None,
            Size,
            Position,
        };
        int painted = 0;
        Kind kind = Kind::None;
        /** The box, in the viewport's own pixels, as it was handed over. */
        QRectF box;
        /** The two numbers reported, in `unit`: the box's width and height for
         *  a `Size` readout, the X and Y of its top-left corner — off the ruler
         *  origin — for a `Position` one. `along` is the label drawn along the
         *  bottom edge and `beside` the one down the right, so each of them
         *  keeps its axis across both kinds. */
        double across = 0;
        double down = 0;
        Units::Unit unit = Units::Unit::Millimetres;
        QString along;
        QString beside;
    };
    Readout sizingReadout() const { return m_readout; }

    /** What a marquee or a lasso does to the selection it finds (§9.4). */
    enum class SelectionMode {
        Replace,
        Add,
        Subtract,
        /** Keep only what the new area and the old selection share (JAN-1047). */
        Intersect,
    };
    SelectionMode selectionMode() const { return m_selectionMode; }
    void setSelectionMode(SelectionMode mode) { m_selectionMode = mode; }
    /** Whether a lasso takes only what it encloses completely, or everything
     *  its loop touches. */
    bool enclosesEntirely() const { return m_encloseEntirely; }
    void setEnclosesEntirely(bool on) { m_encloseEntirely = on; }
    /** Whether a lasso picks up locked objects. */
    bool includesLocked() const { return m_includeLocked; }
    void setIncludesLocked(bool on) { m_includeLocked = on; }
    /** The Magic Wand's settings (§9.36, JAN-1061): how far a click spreads,
     *  in levels 0 … 255; whether it takes only the connected region or every
     *  similar pixel of the picture; whether the pixels just round the region
     *  that are at least half its colour join it; and the side of the square
     *  whose average the click compares against (1, 3, 5, 11, 31, 51 or 101). */
    int wandTolerance() const { return m_wandTolerance; }
    void setWandTolerance(int levels) { m_wandTolerance = qBound(0, levels, 255); }
    bool wandContiguous() const { return m_wandContiguous; }
    void setWandContiguous(bool on) { m_wandContiguous = on; }
    bool wandAntiAlias() const { return m_wandAntiAlias; }
    void setWandAntiAlias(bool on) { m_wandAntiAlias = on; }
    int wandSampleSize() const { return m_wandSampleSize; }
    void setWandSampleSize(int side) { m_wandSampleSize = qBound(1, side, 101); }
    /** The Brush's tip (§9.37, JAN-1064): its diameter in the picture's
     *  pixels, 1 … 5000; its hardness and opacity, 0 … 1; and Pixel, the
     *  Pencil's hard, pixel-snapped tip. It paints in fillForeground().
     *  With the Eraser the tool (§9.38, JAN-1065) these are the Eraser's own
     *  tip, which is kept apart from the Brush's. */
    double brushSize() const { return activeTip().size; }
    void setBrushSize(double px);
    double brushHardness() const { return activeTip().hardness; }
    void setBrushHardness(double hardness);
    double brushOpacity() const { return activeTip().opacity; }
    void setBrushOpacity(double opacity);
    bool brushPixel() const { return activeTip().pixel; }
    void setBrushPixel(bool on);
    /** The selection tools' edge (§9.4, JAN-1063): whether a lasso's or an
     *  ellipse's edge pixels are selected by how much of them is inside, and
     *  how many of the picture's pixels a new area is feathered by. */
    bool selectAntiAlias() const { return m_selectAntiAlias; }
    void setSelectAntiAlias(bool on) { m_selectAntiAlias = on; }
    double selectFeather() const { return m_selectFeather; }
    void setSelectFeather(double pixels) { m_selectFeather = qBound(0.0, pixels, 250.0); }
    /** The Eraser's Mode (§9.38, PhotoCraft `eraser_mode`): "brush", soft
     *  and anti-aliased, the default; "pencil", hard whole pixels; or
     *  "block", a hard square of 16 screen points. */
    QString eraserMode() const;
    void setEraserMode(const QString &mode);
    /** The Eyedropper's Sample Size (§9.39, JAN-1067): 1 is Point Sample,
     *  3 … 101 the side of the square of the picture's own pixels averaged. */
    int eyedropperSampleSize() const { return m_eyedropperSampleSize; }
    void setEyedropperSampleSize(int side) { m_eyedropperSampleSize = qBound(1, side, 101); }
    /** What the Eyedropper would pick at @a page (JAN-1067): over a picture
     *  its own pixels, at its own resolution whatever the zoom, averaged over
     *  the Sample Size; over a shape, a line or letters the colour they are
     *  painted in; on bare page the paper. Never the screen, so no handle,
     *  marching ant or guide is ever picked. Nothing when the pixels there are
     *  fully transparent and nothing shows through them. */
    std::optional<Ink::Colour> sampleColourAt(const QPointF &page) const;

    // --- what is on screen -----------------------------------------------
    /** How the canvas lays the pages out: one page, a spread of facing pages,
     *  or the imposed sheets a booklet prints as. */
    enum class ViewMode {
        Page,
        Spread,
        Booklet,
        /** X9's multi-page view: a grid of pages on screen at once
         *  (§3's View menu, §9.7's control 10, `X5` p. 47). The grid is
         *  `multiPageColumns()` × `multiPageRows()` and it shows the **block**
         *  the current page falls in, so turning past the last page of the
         *  block moves the whole grid on — which is what makes "four pages at
         *  a time" mean something rather than being a long strip. */
        Multi,
    };
    ViewMode viewMode() const { return m_viewMode; }
    void setViewMode(ViewMode mode);
    static QString viewModeName(ViewMode mode);

    /** The multi-page grid. Setting it switches to `ViewMode::Multi` and fits
     *  the block, which is the only useful thing to do with a grid of pages.
     *  Both are clamped to at least one; 1 × 1 is page view with extra steps
     *  and is allowed rather than special-cased. */
    void setMultiPageGrid(int columns, int rows);
    int multiPageColumns() const { return m_multiColumns; }
    int multiPageRows() const { return m_multiRows; }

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
    /** The view a publication opens at, and the view it returns to when the
     *  paper it is on changes under it.
     *
     *  Fit **page**, not fit width. It was fit width for one day, on JAN-461's
     *  reading of the annotation "screen width (default)" on Jan's marked-up
     *  screen, and he rejected the result the first time he saw it working:
     *  *"Too big now — I have to zoom out to see the whole page"* (JAN-361,
     *  11 December). Fit width on a portrait page in a landscape window spends
     *  the whole viewport on the page's short side, so its foot hangs off the
     *  bottom and the first thing a publication asks of you is a scroll. The
     *  earlier fault the annotation was about was never fit-page — it was this
     *  function being answered before the window had a size at all, which is
     *  resizeEvent()'s note and is fixed either way.
     *
     *  Named rather than spelled out at each of its four call sites, because
     *  "the default view" is one decision and four copies of it is three
     *  chances to change it in three places. View ▸ Fit Page and the Fit button
     *  deliberately do not come through here: those are a person asking for
     *  that view by name, and they should keep giving it. */
    void zoomToDefault();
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

    /** The four names Clean Design covers — the four kinds of layout guide
     *  (§13.3). A subset of `viewOptionNames()`, named here so the window and
     *  the test ask the canvas rather than repeating the list. */
    static QStringList cleanDesignOptionNames();
    /** §4 control 19, View ▸ Clean Design: the page margins and all the guides
     *  hidden together, and put back as they were.
     *
     *  Not a view option of its own, because it draws nothing — it *is* the
     *  four above, all at once, and a twelfth flag nothing paints from would
     *  be a second place for the answer to live. Switching it on remembers
     *  which of the four were on; switching it off restores exactly those, so
     *  a publication with no bleed does not come back with bleed guides it
     *  never had.
     *
     *  Turning one of the four back on by hand switches this off: a lit button
     *  over a page that is showing guides again is the kind of control this
     *  codebase calls a lie. */
    bool cleanDesign() const { return m_cleanDesign; }
    void setCleanDesign(bool on);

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

    /** Delete the selected objects, as one undo entry — or, with a pixel
     *  selection, the pixels inside it. */
    void deleteSelection();
    /** Edit ▸ Invert Selection: the rest of the picture when there is a pixel
     *  selection, the page's other objects when there is not. */
    void invertSelection();

    // --- the pixel selection (JAN-1047, CanvasSelection.cpp) --------------
    // The marching ants the Lasso and the Rectangle Select tool leave on a
    // picture. It belongs to one picture, is kept in that picture's own frame
    // so it moves with it, and limits what Fill, Delete, Cut, Copy and a
    // colour from the Colour or Swatches panel do to the pixels inside it.
    bool hasPixelSelection() const { return !m_pixelPicture.isEmpty(); }
    /** The corners of the Polygonal Lasso's open outline, in page points;
     *  empty when none is open (JAN-1060). */
    QPolygonF polygonCorners() const { return m_polygon; }
    /** The picture the ants are on, or empty. */
    QString pixelSelectionPicture() const { return m_pixelPicture; }
    /** The selected area in page points, clipped to the picture; empty when
     *  there is none. */
    QPainterPath pixelSelection() const;
    /** Combine @a pageArea with the pixel selection on @a pictureId by
     *  @a mode, as a drag with the selection tools does. Selects the picture.
     *  @a smooth: the area has curved edges (an ellipse) that Fill, Delete,
     *  Cut and Copy then anti-alias (JAN-1059). @a feather: the area is
     *  feathered by that many of the picture's pixels first (JAN-1063). */
    void selectPixels(const QString &pictureId, const QPainterPath &pageArea,
                      SelectionMode mode, bool smooth = false, double feather = 0);
    /** Whether the pixel selection's edge is anti-aliased: an Ellipse Select
     *  went into it. */
    bool pixelSelectionIsSmooth() const { return m_pixelSmooth; }
    void clearPixelSelection();
    /** The whole visible picture, for Select All with ants on show. */
    void selectAllPixels();
    /** Paint the selected pixels with @a colour, one undo entry. */
    bool fillPixelSelection(const Ink::Colour &colour);
    /** Say on the Hintline when a fill given to @a ids cannot be seen: a
     *  picture that covers the whole of its frame hides the frame's fill
     *  (JAN-1102). Asked whether the fill changed or not — Fill on a frame
     *  that was already that colour changes nothing and must still say why
     *  nothing shows. True when it said so. */
    bool explainHiddenFill(const QStringList &ids);
    /** Arrange ▸ Flip and Rotate with ants on show: turn the pixels inside
     *  them, about the middle of the ants, as one undo entry (JAN-1062). */
    bool flipPixelSelection(Qt::Orientation orientation);
    bool rotatePixelSelection(double degrees);
    /** Put the selected pixels on the clipboard, and with @a cut make them
     *  transparent and deselect. */
    bool copyPixels(bool cut);
    /** How much of each of the picture's pixels is selected, 0 … 255, the
     *  size of the picture's pixels (JAN-1063). Null without ants. */
    QImage pixelSelectionMask() const;
    /** Edit ▸ Modify Selection (JAN-1063), by @a radius of the picture's
     *  pixels. False when there is no pixel selection. */
    enum class SelectionModify { Expand, Contract, Feather, Border, Smooth };
    bool modifyPixelSelection(SelectionModify op, double radius);
    /** Edit ▸ Select ▸ Grow (@a contiguous) and Similar: the pixels within
     *  the Magic Wand's Tolerance of a selected colour. */
    bool growPixelSelection(bool contiguous);
    /** Edit ▸ Select ▸ Reselect: the ants last cleared, back. */
    bool canReselectPixels() const;
    bool reselectPixels();
    /** The clipboard format that says where copied pixels came from, so
     *  Paste puts them back on the page where they were. */
    static const char *pixelsMime();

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
    /** The bar that floats over highlighted text (JAN-1143). Never null. */
    TextFloatBar *textBar() const { return m_textBar; }
    /** The selected letters' rectangles in viewport coordinates, on the pages
     *  that are on screen — what the text bar keeps clear of. */
    QVector<QRectF> textSelectionOnScreen() const;

    // --- TextEditorHost: the page, as the caret sees it --------------------
    // `publication()` and `undoStack()` above answer two of the seven; these
    // are the five that are about the page specifically, and the Story
    // Editor's galley answers the same five about one tall column.
    const Text::Result *storyFlow(const QString &storyId) const override;
    QString storyFrameAt(const QString &storyId, const QPointF &pagePoint) const override;
    void revealStoryCaret(const QString &storyId, const Text::Caret &caret) override;
    void repaintStory() override;
    int storyPageStep() const override;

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
    /** A cell from the Assets or Gallery grid was dropped at @a pagePoint
     *  (JAN-1159). @a mime is `AssetDrag::kAssetMime` or `kGalleryMime` and
     *  @a key the cell's key; the window hands both to the panel it came from. */
    void assetDropped(const QString &mime, const QString &key, const QPointF &pagePoint);
    /** A text frame was entered or left: the window swaps the context
     *  toolbar to the Text bar (UI spec §9.12) on this. */
    void textEditingChanged();
    /** An object was clicked with the Pointer tool, at @a pagePoint. The
     *  Format Painter listens for this: it is armed in the window and applied
     *  by a click on the canvas, and a click is the only thing that tells the
     *  two apart from an ordinary selection. */
    void objectClicked(const QString &id, const QPointF &pagePoint);
    /** The Hyperlink tool was clicked on @a id (§9.32). The window opens the
     *  dialog: the canvas knows what was clicked and the window knows what a
     *  dialog is, and this is the line between them. */
    void hyperlinkRequested(const QString &id);
    /** A right-click that was not a pan, or the Menu key (JAN-1028). @a id
     *  is the object under the pointer, already selected, or empty for bare
     *  page; @a global is where the menu goes. The window builds the menu: it
     *  owns the commands, and the canvas only knows what was clicked. */
    void contextMenuRequested(const QString &id, const QPoint &global);
    /** The Guide tool's selection changed. */
    void guideSelectionChanged();
    /** The pointer moved to @a pagePoint — the status bar's cursor readout. */
    void pointerMoved(const QPointF &pagePoint);
    void pointerLeft();
    /** Zoom or scroll changed: the rulers and the status bar redraw. */
    void viewChanged();
    /** One line for the hint bar. */
    void hint(const QString &text);
    /** The marching ants appeared, changed or went (JAN-1047). */
    void pixelSelectionChanged();
    /** The Brush's size or hardness changed from the keyboard ([ and ]), so
     *  the bar that shows them is out of date. */
    void brushTipChanged();
    /** The Eyedropper picked @a colour (JAN-1067). The canvas has already
     *  made it the Fill tool's foreground, or with @a background its
     *  background. @a done is false while the drag is still sampling and true
     *  on the release; @a apply says whether the window should also give it
     *  to the selection, as the Colour panel's target says — a plain click
     *  with the Eyedropper does, Alt and the Fill tool's and the Brush's
     *  Alt-click do not. */
    void colourSampled(const Ink::Colour &colour, bool background, bool done, bool apply);
    /** The live readout changed to @a text, or to empty when the gesture that
     *  was reporting it ended. The window puts it on the Hintline for the
     *  length of the drag, which is where Serif puts tool feedback — see
     *  `toolFeedback()`. Emitted on every change, so the line keeps up with
     *  the pointer. */
    void feedbackChanged(const QString &text);
    /** A tool finished its one action and the rail should go back to Pointer,
     *  which is what every creation tool in PagePlus does. */
    void toolFinished();
    /** The canvas wants @a tool in hand — the Pointer clicked text, and the
     *  Text tool takes over (JAN-1150). The window sets it on the rail. */
    void toolRequested(const QString &tool);
    /** A mouse button that went down on the canvas has come up again: the
     *  gesture is over, and anything that was held back so as not to move the
     *  page under the pointer can happen now (JAN-1055). */
    void pointerReleased();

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
    void contextMenuEvent(QContextMenuEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    // Picture files dragged in from a file manager (JAN-1083): onto a picture
    // frame they fill it — onto a picture grid's cell, the grid's empty cells
    // after it — and anywhere else they are placed where they were dropped.
    // In CanvasPictures.cpp.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    /** Fit the whole page in the viewport and centre it, without saying
     *  anything about whose view it is. `zoomToFitPage()` is a person asking
     *  for it and `zoomToDefault()` is the window opening, and the only
     *  difference between them is what they leave `m_defaultZoomPending` on —
     *  so the arithmetic lives here and neither of them owns it. */
    void fitPageToViewport();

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
        // --- the `P4` drags ---
        /** A freehand stroke, being drawn with the Pencil. */
        Freehand,
        /** The handle of the node the Pen has just put down. */
        PenHandle,
        /** A node of the curve being edited, or one of its two handles. */
        CurveNode,
        CurveHandle,
        /** A Smart Shape's on-canvas slider handle. */
        ShapeSlider,
        /** A control point of a mesh warp. */
        MeshNode,
        /** The Rotate tool: turning the selection, shearing it, or moving the
         *  centre it turns about. */
        Rotate,
        Shear,
        Pivot,
        /** The marching ants' turn handle, and their centre marker
         *  (JAN-1103). */
        RotatePixels,
        PixelPivot,
        /** The Lasso's freehand marquee. */
        Lasso,
        /** The Rectangle Select tool's box (JAN-1047), and the Ellipse
         *  Select tool's, which selects the ellipse inside it (JAN-1059). */
        RectSelect,
        /** The Polygonal Lasso's corner, carried while the button is down
         *  (JAN-1060). */
        PolygonCorner,
        /** A selection tool's drag inside the marching ants: the outline on
         *  its own, or with Ctrl the pixels inside it (JAN-1062). */
        MoveAnts,
        MovePixels,
        /** A stroke of the Brush, or of the Eraser, on a picture's pixels
         *  (JAN-1064, JAN-1065). */
        Brush,
        /** The Eyedropper's press, still sampling as it is dragged
         *  (JAN-1067). */
        Eyedropper,
        // --- the `P5` drags ---
        /** A handle of the Square Crop tool. */
        CropHandle,
        /** A node of an irregular crop outline. */
        CropNode,
        /** The picture being moved inside its frame — the Crop tool's drag,
         *  and §9.17's Pan Within Frame. */
        PanPicture,
        // --- the `P6` drags (parity H) ---
        /** A handle of the fill path, or of the transparency's (§9.26's "Use
         *  the Fill Tool to drag the start and end path handles"). */
        FillHandle,
        /** Dragging out a new fill path across an object, which is what gives
         *  it a gradient in the first place. */
        FillPath,
        /** One of the Shadow tool's five on-canvas handles (§9.28). */
        ShadowHandle,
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
    /** The badge by the top-right handle: a padlock for Lock Object, or a pin
     *  for Lock Position. */
    void paintLockBadge(QPainter &p, const QRectF &corner, bool full) const;
    void paintSnapFeedback(QPainter &p);
    /** The box a live gesture is sizing, in page points, or a null rectangle
     *  when nothing is being dragged. */
    QRectF readoutBox() const;
    /** The box a live gesture is only *moving*, in page points, or a null
     *  rectangle (JAN-415). */
    QRectF readoutMoveBox() const;
    /** JAN-369: the box's own two lengths on its right and bottom edges while
     *  it is being sized, in the publication's own measurement unit. JAN-415:
     *  its position on those same two edges while it is being moved. */
    void paintSizingReadout(QPainter &p);
    /** The offset of the current page in the scene — zero in page view. */
    QPointF currentPageOrigin() const;

    /** The topmost object at @a pagePoint on the current page, or an empty
     *  string. Honours the layers' visible, locked and current state. */
    QString objectAt(const QPointF &pagePoint) const;
    /** True when a click at @a pagePoint lands on @a object at this zoom:
     *  `Publication::hits()`, with a line of artistic text under an inch tall
     *  on screen hit on its box rather than only on its letters (JAN-1072). */
    bool hitsAtThisZoom(const Doc::PageObject &object, const QPointF &pagePoint) const;
    /** The guide within a few pixels of @a pagePoint, or an empty string. */
    QString guideAt(const QPointF &pagePoint) const;
    /** Which handle of the selection @a viewportPoint is on. */
    Handle handleAt(const QPoint &viewportPoint) const;
    /** The handle rectangles for @a pageBounds, in viewport coordinates. */
    void handleRects(const QRectF &pageBounds, QRectF *out) const;
    QString cursorForHandle(Handle handle) const;
    /** The cursor the tool wears over bare page, by name: "arrow", "cross",
     *  "open-hand", "zoom-in", "zoom-out", or the tool's own id for the drawn
     *  ones in ToolCursors (JAN-1035). Shift turns the Zoom tool's + into −. */
    QString toolCursorName(Qt::KeyboardModifiers modifiers) const;
    /** Show cursor @a name on the viewport and remember it for cursorName(). */
    void setViewportCursor(const QString &name);
    /** The cursor for the pointer resting at @a vp, with nothing dragging. */
    QString hoverCursorName(const QPoint &vp, const QPointF &page,
                            Qt::KeyboardModifiers modifiers) const;
    void applyCursor();
    void applyCursor(Qt::KeyboardModifiers modifiers);

    void applyResize(const QPointF &pagePoint, bool keepProportions);
    void applyMove(const QPointF &pagePoint, bool constrainAxis);
    Doc::PageObject newObjectFor(const QRectF &pageRect) const;
    /** The Artistic Text tool's drawn box (JAN-1106): the @a size @a format has
     *  to be set in for its capitals to be @a drawn's height, and the frame
     *  that puts their tops on its top edge and their baseline on its bottom. */
    static QRectF artisticBoxToFill(const Text::ResolvedChar &format, const QRectF &drawn,
                                    double *size);

    /** Snap @a rect, which is where the drag would put the selection. @a ignore
     *  names objects not to snap to — the ones being dragged. Fills in the
     *  feedback the canvas draws. */
    QPointF snapDelta(const QRectF &rect, const QStringList &ignore);
    /** Snap one coordinate on one axis — a guide being dragged. */
    double snapGuide(Qt::Orientation orientation, double position);
    /** Record which objects are stuck to which guides after a move, so a
     *  sticky guide can take them with it later. */
    void updateStickiness(const QStringList &ids);
    /** The edit of @a frame has just ended: if it is the artistic text the
     *  tool has just drawn and nothing was typed, take it away (JAN-1071). */
    void dropNewArtisticIfEmpty(const QString &frame);
    /** Escape or a click away finishing the text being typed: the edit ends
     *  and a text tool goes back to the Pointer (JAN-1142). */
    void finishTextToolEdit();
    /** A text tool is in hand and the box round one text object is on show —
     *  the box whose handles, knob and edge that tool answers to (JAN-1150). */
    bool textToolBoxShown() const;
    /** Is @a vp on the edge of the text box a text tool is showing — where a
     *  drag moves the box rather than selecting letters (JAN-1150)? */
    bool onTextBoxEdge(const QPoint &vp) const;
    /** A Pointer click on @a id's text that did not drag: choose the Text tool
     *  and put the caret where @a event was (JAN-1150). */
    void handPointerClickToText(const QString &id, QMouseEvent *event);
    /** A press on @a handle of the selection: the resize starts. */
    void beginResize(Handle handle);

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    QString m_tool = QStringLiteral("pointer");
    /** The multi-page grid, §3's View menu's default of 1 × 2. */
    int m_multiColumns = 2;
    int m_multiRows = 1;
    Doc::ObjectType m_shapeKind = Doc::ObjectType::Rectangle;
    double m_zoom = 1.0;
    /** The view has been asked for its default but has not had a viewport worth
     *  measuring yet, so resizeEvent() re-fits until a person picks a zoom. */
    bool m_defaultZoomPending = false;
    /** Wheel notches banked but not yet spent on a zoom stop. A mouse sends
     *  120 at a time and a touchpad a handful, and without this the touchpad
     *  would cross the whole stop table in one flick. */
    int m_wheelBank = 0;
    QPointF m_rulerOrigin;
    ViewMode m_viewMode = ViewMode::Page;
    mutable bool m_layoutDirty = true;
    mutable QVector<Placement> m_placements;
    mutable QVector<QRectF> m_sheets;
    mutable QRectF m_layoutRect;
    mutable QPointF m_currentOrigin;
    QHash<QString, bool> m_viewOptions;
    bool m_cleanDesign = false;
    /** Which of the four guide options were on when Clean Design was switched
     *  on, so switching it off puts back what was there rather than all four. */
    QStringList m_cleanDesignWere;
    int m_snapTolerance = 6;

    QStringList m_selection;
    QStringList m_guideSelection;
    /** The two selections as they were when undo/redo started reloading the
     *  publication, so they can be put back once it has. */
    QStringList m_snapshotSelection;
    /** The text being edited across an undo's reload, and where its caret
     *  was, so that Ctrl+Z while typing leaves the caret in the text rather
     *  than throwing it out (JAN-1055). Empty when nothing was being edited.
     *  And the other end of the highlight, so Ctrl+Z of a colour leaves the
     *  same letters highlighted for the next try (JAN-1151). */
    QString m_snapshotTextFrame;
    Text::Caret m_snapshotCaret;
    Text::Caret m_snapshotAnchor;
    QStringList m_snapshotGuideSelection;
    /** The artistic text the tool has just drawn and is still being typed
     *  into, and the undo index its Draw entry left. If its edit ends with
     *  nothing typed it is taken back off the stack (JAN-1071). */
    QString m_newArtisticId;
    int m_newArtisticIndex = -1;
    /** That text was started with a click rather than a drawn box, so it is
     *  typed with no box round it (JAN-1106). */
    bool m_newArtisticByClick = false;

    Drag m_drag = Drag::None;
    bool m_pointerDown = false;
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

    /** What the last frame handed the sizing readout. Rebuilt by every
     *  paintEvent, which is what makes "nothing is drawn now" a thing a test
     *  can ask. */
    Readout m_readout;

    /** What the last snap landed on, for the lines drawn while dragging. */
    bool m_snappedX = false;
    bool m_snappedY = false;
    Doc::Snap::Line m_snapLineX;
    Doc::Snap::Line m_snapLineY;

    TextEditor *m_text = nullptr;
    TextFloatBar *m_textBar = nullptr;
    /** Which step of Serif's four-step click ladder @a event is: 1 = the caret,
     *  2 = the word, 3 = the paragraph, 4 = the whole story (JAN-931). Counts
     *  the click and remembers it, so it is called exactly once per click —
     *  from `mousePressEvent()` for the odd steps and `mouseDoubleClickEvent()`
     *  for the even ones, because that is how Qt delivers a burst.
     *
     *  A burst continues while the clicks are inside the platform's
     *  double-click interval of each other and within the drag distance, the
     *  two things Qt's own double-click detection asks; anything else starts
     *  the ladder again at 1. Measured on Qt 6.12: `QMouseEvent::timestamp()`
     *  is a millisecond clock that QTest drives synthetically, so a test
     *  measures the rule rather than how fast the machine it runs on is. */
    int textClickStep(const QMouseEvent *event);
    /** A press on the text being edited: the click ladder, a drag of the
     *  selected text, or a caret. With @a pointer, a press on artistic text
     *  also arms a move, so the Pointer's drag moves it while its click still
     *  edits (JAN-1055). False when the press is not in the story's text. */
    bool textPress(QMouseEvent *event, const QPointF &page, bool pointer);
    /** Where a burst of clicks in text has got to on that ladder, and the
     *  timestamp and position of the click that took it there. */
    int m_textClickStep = 0;
    quint64 m_textClickAt = 0;
    QPoint m_textClickViewport;
    /** The misspellings of the story being edited, by story id, for the
     *  renderer to underline. Worked out in refreshMisspellings(). */
    QHash<QString, QVector<QPair<int, int>>> m_misspellings;
    /** Opened the first time spell-as-you-type is used, and kept: loading a
     *  Hunspell dictionary is not something to do per keystroke. */
    std::unique_ptr<Text::SpellChecker> m_speller;
    bool m_spellAsYouType = false;

    bool m_spacePanning = false;
    QString m_cursorName;

    /** JAN-417: right-drag pans, without the right button losing what it
     *  already means. A right-press cannot act and cannot pan either, so it
     *  arms a candidate and the pointer decides: past
     *  `QApplication::startDragDistance()` it is a pan and the right-click for
     *  that press is cancelled for good; released under it, it is the
     *  right-click it turned out to be: `contextClick()`, at the place the
     *  button went down (JAN-1028). */
    enum class RightPan { None, Armed, Panning };
    RightPan m_rightPan = RightPan::None;
    QPoint m_rightPressViewport;   // where it went down, in viewport pixels
    QPoint m_rightPanBars;         // the scroll bars when it went down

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
    /** The text object a Pointer press landed on, plainly — handed to the
     *  Text tool if the release comes without a drag (JAN-1150). */
    QString m_pointerTextClick;

    // --- `P4`: drawing and editing geometry -------------------------------
    // The implementation of this section is in CanvasTools.cpp rather than in
    // CanvasView.cpp, which is long enough already. It is the same class.

    /** The P4 tools' share of a press, a drag and a release: the Pencil, the
     *  Pen, the Straight Line, the Smart Shapes' sliders, node editing, the
     *  mesh warp, the Rotate tool and the Lasso. Each returns true when it
     *  took the event, and false to let the ordinary pointer behaviour have
     *  it. */
    bool toolPress(QMouseEvent *event, const QPointF &page);
    bool toolMove(QMouseEvent *event, const QPointF &page);
    bool toolRelease(QMouseEvent *event, const QPointF &page);
    /** The press on a node, a handle, a shape slider or a mesh point, under
     *  the Pointer. Separate from toolPress() because it has to come after
     *  the wrap outline and the text caret have had their refusal. */
    bool overlayPress(QMouseEvent *event, const QPointF &page);
    /** The nodes, the sliders, the mesh, the pen's pending curve, the lasso,
     *  the rotation centre and the live readout. */
    void paintTools(QPainter &p);
    /** The object whose on-canvas overlay is live: one selected curve, Smart
     *  Shape or warped object. */
    QString overlayObject() const;
    /** What a click on @a id selects: the object alone when the canvas is
     *  inside its group, and every member of the group from outside it. */
    QStringList pickFor(const QString &id);
    /** JAN-1028: the right-click at @a vp, settled as a click and not a pan —
     *  select what is under it, then ask for the menu at @a global. */
    void contextClick(const QPoint &vp, const QPoint &global);
    /** Put the selected curve into @a edit, as one undo entry named @a name.
     *  Every node operation goes through here, so none of them can forget to
     *  keep the box on the curve or to push an undo entry. */
    bool commitCurve(const Doc::Curve &edit, const QString &name);
    /** @a page snapped, and the readout set, for a node being dragged. */
    QPointF snapPoint(const QPointF &page);
    void setFeedback(const QString &text);
    /** JAN-1103. The one object whose centre of rotation is saved with it:
     *  the selection when it is a single object, else none. */
    const Doc::PageObject *pivotObject() const;
    /** Start turning the selection — @a kind Rotate — or moving its centre —
     *  @a kind Pivot — from @a page. Shared by the Rotate tool and the
     *  Pointer's turn handle. Refuses, saying why, when anything selected is
     *  locked. */
    bool beginTurn(Drag kind, const QPointF &page);
    /** The Pointer's press on its turn handle or its centre marker. */
    bool turnPress(QMouseEvent *event, const QPointF &page);
    /** The same for the ants under a selection tool. */
    bool antsTurnPress(QMouseEvent *event, const QPointF &page);
    /** Whether the selection, or the ants, are big enough on screen to have
     *  a centre marker in them. */
    bool pivotMarkerFits() const;
    /** Is @a vp on the centre marker at @a centre? */
    bool onPivotMarker(const QPoint &vp, const QPointF &centre) const;
    /** The knob of a stalk from @a centre, for something whose corners are
     *  @a outline (page points) and whose own up is @a angle degrees
     *  clockwise of the page's — in viewport pixels. */
    QPointF knobFor(const QPointF &centre, const QPolygonF &outline, double angle) const;
    /** The Pointer selection's knob in viewport pixels, locked or not; a null
     *  point when nothing is selected. */
    QPointF selectionKnob() const;
    /** Is @a vp on the knob at @a knob (viewport pixels)? */
    bool onTurnKnob(const QPoint &vp, const QPointF &knob) const;
    /** Draw the centre marker at @a centre (page) and the stalk from it to
     *  @a knob (viewport) — or, without @a marker, only the stalk's length
     *  outside the box, for a text tool's box (JAN-1150). */
    void paintTurnMarks(QPainter &p, const QPointF &centre, const QPointF &knob,
                        bool marker = true) const;

    QString m_shapeId = QStringLiteral("rectangle");
    QString m_penSegment = QStringLiteral("bezier");
    double m_pencilSmoothness = 0.5;
    double m_constrain = 15.0;

    /** Which fields of the pending line a drawing bar has set. A field that is
     *  false is one `toolLine()` takes from `defaultToolLine()` instead, so the
     *  value `m_toolLine` happens to carry for it is never read. */
    struct PendingLineFields
    {
        bool colour = false;
        bool width = false;
        bool style = false;
        bool startEnding = false;
        bool endEnding = false;
        bool endingScale = false;
    };
    /** What the stroke and fill group on the drawing bars has been set to, and
     *  which of it. The fill is one control and so all or nothing — an unset
     *  optional is the whole of its mask — where the line has six. */
    Ink::Stroke m_toolLine;
    PendingLineFields m_toolLineSet;
    std::optional<Ink::Fill> m_toolFill;
    Ink::Stroke defaultToolLine() const;
    Ink::Fill defaultToolFill() const;

    /** The freehand stroke being drawn, in page points. */
    QVector<QPointF> m_stroke;
    /** The curve the Pen is building, and where the pointer is — so the
     *  segment that is not finished yet can be drawn. */
    Doc::Curve m_penCurve;
    bool m_penActive = false;
    QPointF m_penCursor;

    /** Which of the edited curve's nodes are selected, and which one — and
     *  which of its handles — is being dragged. */
    QVector<int> m_nodeSelection;
    int m_dragNode = -1;
    bool m_dragHandleOut = false;
    /** Which shape slider, and which mesh point, is being dragged. */
    int m_dragSlider = -1;
    int m_dragMeshNode = -1;
    /** Which mesh point the warp bar is about. Outlives the drag, which
     *  `m_dragMeshNode` does not. */
    int m_warpNode = -1;

    /** The Rotate tool's centre, in page points, and whether it has been
     *  moved off the selection's own centre. */
    QPointF m_pivot;
    bool m_pivotSet = false;
    /** The angle from the pivot to the pointer when the drag started, and the
     *  rotations the objects had then. */
    double m_dragAngle = 0;
    /** The ants' centre of rotation, when its marker has been dragged off
     *  their middle (JAN-1103). Not saved: the ants are not. */
    QPointF m_antsPivot;
    bool m_antsPivotSet = false;
    QPolygonF m_lasso;

    // --- `P5`: the picture tools ------------------------------------------
    // The implementation of this section is in CanvasPictures.cpp. It is the
    // same class, split where the subject changes, as CanvasTools.cpp is.

    /** The picture tools' share of a press, a drag and a release: placing a
     *  picture, the two crop tools, and panning a picture inside its frame.
     *  Each returns true when it took the event. */
    // --- structured content (CanvasContent.cpp) ---------------------------
    /** The Connection Point tool's click, a press inside a table — which
     *  selects a cell — and the start of a connector drag. */
    bool contentPress(QMouseEvent *event, const QPointF &page);
    bool contentMove(QMouseEvent *event, const QPointF &page);
    bool contentRelease(QMouseEvent *event, const QPointF &page);
    /** Typing into a cell, and Tab and Return moving between them. True when
     *  the key was ours. */
    bool contentKey(QKeyEvent *event);
    /** A double-click inside a selected table puts the caret in the cell. */
    bool contentDoubleClick(const QPointF &page);
    /** The Table, Chart, Calendar, Connector and Connection Point tools'
     *  share of Drag::Create. Returns the new object's id, or empty when the
     *  tool is not one of them. */
    QString createContentObject(const QRectF &box);
    /** The cell selection's wash, the in-cell caret, and the connection
     *  points when they are on. */
    void paintContentTools(QPainter &p);

    bool picturePress(QMouseEvent *event, const QPointF &page);
    bool pictureMove(QMouseEvent *event, const QPointF &page);
    bool pictureRelease(QMouseEvent *event, const QPointF &page);
    /** The crop handles and the crop outline's nodes, drawn over the picture
     *  while a crop tool is active. */
    void paintPictureTools(QPainter &p);
    /** Fill in a picture or a QR code the Create drag has just made. Returns
     *  the name the undo entry should take. */
    QString finishPictureCreate(const QString &id);
    /** The crop outline of @a object as a curve, making one from the frame
     *  when it has none — so the Irregular Crop tool always has nodes to
     *  show. */
    static Doc::Curve cropOutlineOf(const Doc::PageObject &object);

    QString m_pendingPicture;
    bool m_pendingEmbed = false;
    QString m_frameShape;
    bool m_panWithinFrame = false;
    CropMode m_cropMode = CropMode::Frame;
    double m_cropAspect = 0.0;
    /** The crop node under the pointer, and the outline being dragged. */
    int m_cropNode = -1;
    Doc::Curve m_cropNodes;
    /** The picture's settings, box and crop outline when a crop or pan drag
     *  started. */
    Pic::Settings m_cropStart;
    QRectF m_cropStartBox;
    Doc::Curve m_cropStartClip;
    /** JAN-1105: crop is part of selecting a picture. With the Pointer, Shift
     *  held at the press on one of a selected picture's eight handles makes
     *  that drag a crop and not a resize: the edge of what shows moves and
     *  the picture stays where it is on the page. Decided at the press and
     *  kept to the release, so letting Shift go mid-drag does not turn a
     *  crop into a resize (and Shift pressed only once a resize has started
     *  still keeps its proportions, as it always has). Always a Crop Frame
     *  drag, free in aspect, whatever the Square Crop tool's bar says. */
    bool m_shiftCrop = false;
    /** Whether a press with @a mods on a handle now would crop: the Pointer,
     *  Shift, and one unlocked, unrotated picture or PDF selected. The
     *  handles and the cursor say so while it is true. */
    bool shiftCropArmed(Qt::KeyboardModifiers mods) const;
    /** Whether the selection's handles are drawn as crop marks now; kept by
     *  followCropMarkers() from the keys the canvas last saw. */
    bool m_cropMarkers = false;
    void followCropMarkers(Qt::KeyboardModifiers mods);
    /** Whether the selection's handles are drawn as crop marks now. */
    bool showsCropMarks() const;
    /** The eight crop marks round @a box, in viewport coordinates. */
    void paintCropMarkers(QPainter &p, const QRectF &box) const;

    // --- `P6`: the Fill, Transparency and Shadow tools (parity H) --------
    // The implementation of this section is in CanvasColour.cpp. It is the
    // same class, split where the subject changes.

    /** The colour tools' share of a press, a drag and a release: dragging out
     *  a fill path, moving a gradient's handles, and the Shadow tool's five.
     *  Each returns true when it took the event. */
    bool colourPress(QMouseEvent *event, const QPointF &page);
    bool colourMove(QMouseEvent *event, const QPointF &page);
    bool colourRelease(QMouseEvent *event, const QPointF &page);
    /** The fill path's handles and the shadow's, drawn over the selection
     *  while one of the three tools is active. */
    void paintColourTools(QPainter &p);
public:
    /** Which key colour the Fill tool has in hand: the index of the handle
     *  that was last grabbed, or -1. §9.26's Key Colour control applies to
     *  this one, which is what makes it "the selected gradient stop" rather
     *  than a second name for the start colour. */
    int selectedFillStop() const { return m_colourHandle; }

    /** The Fill tool's two colours (JAN-1029): a click fills an object solid
     *  with the foreground, a right-click with the background. They are the
     *  tool's own, like the pending line and fill above, and are shown and
     *  chosen on §9.26's bar. */
    Ink::Colour fillForeground() const { return m_fillForeground; }
    Ink::Colour fillBackground() const { return m_fillBackground; }
    void setFillForeground(const Ink::Colour &colour) { m_fillForeground = colour; }
    void setFillBackground(const Ink::Colour &colour) { m_fillBackground = colour; }
    void swapFillColours() { std::swap(m_fillForeground, m_fillBackground); }
    /** How far a click with the Fill tool spreads into neighbouring colours,
     *  0 … 100%, and whether it stays inside the connected region or takes
     *  every matching colour in what was clicked (§9.26, JAN-1046). */
    double fillTolerance() const { return m_fillTolerance; }
    void setFillTolerance(double percent) { m_fillTolerance = qBound(0.0, percent, 100.0); }
    bool fillContiguous() const { return m_fillContiguous; }
    void setFillContiguous(bool on) { m_fillContiguous = on; }
    /** Whether a fill of a picture's pixels blends the pixels just outside
     *  the region partly, so its edge is smooth, not stair-stepped (§9.26,
     *  JAN-1058). */
    bool fillAntiAlias() const { return m_fillAntiAlias; }
    void setFillAntiAlias(bool on) { m_fillAntiAlias = on; }

    /** What a click with the Fill tool at @a page would recolour (JAN-1046):
     *  the topmost object that puts ink under the pointer, and which part of
     *  it — its fill, its line, its letters or its picture's pixels — or the
     *  bare page when nothing does. */
    struct FillTarget
    {
        /** Enclosed: inside a letter but not on its ink — the hollow of an
         *  outline face's "6", the counter of an "O". */
        enum class Part { Page, Fill, Line, Text, Picture, Enclosed };
        Part part = Part::Page;
        QString objectId;
        /** For Enclosed, the region, in page coordinates. */
        QPainterPath region;
    };
    FillTarget fillTargetAt(const QPointF &page) const;

private:
    /** Recolour what is under @a page with @a colour, as one undo entry
     *  (JAN-1046): the part of the object the pointer is on, a flood fill of a
     *  picture's pixels, or the page's background. */
    bool clickFill(const QPointF &page, const Ink::Colour &colour);
    bool fillLetters(const Doc::PageObject &object, const QPointF &page,
                     const Ink::Colour &colour);
    bool fillPicture(const Doc::PageObject &object, const QPointF &page,
                     const Ink::Colour &colour);
    bool fillPage(const Ink::Colour &colour);
    /** The picture's own pixels and the map from page points onto them —
     *  the renderer's chain (Render.cpp, the Picture case) run backwards. */
    struct PicturePixels {
        QImage image;
        QTransform pageToPixel;
        /** The part of the frame the picture is drawn in, in page points. */
        QPainterPath visible;
    };
    PicturePixels picturePixels(const Doc::PageObject &object) const;
    /** PicturePixels::pageToPixel alone, for a picture of @a imageSize
     *  pixels, without the copy of its pixels; false if it is not drawn. */
    bool pictureToPixel(const Doc::PageObject &object, const QSize &imageSize,
                        QTransform *pageToPixel) const;
    /** Store @a image as @a object's picture, embedded, as one undo entry. */
    bool replacePicture(const Doc::PageObject &object, const QImage &image,
                        const QString &undoName);
    /** The pixel selection as a mask the size of @a pixels.image: how much
     *  of each pixel is selected, 0 … 255. Null without a selection on
     *  @a object. */
    QImage pixelMask(const Doc::PageObject &object, const PicturePixels &pixels) const;
    /** @a pageArea drawn into a mask the size of @a pixels.image, its edge
     *  anti-aliased when @a smooth. */
    static QImage rasterise(const QPainterPath &pageArea, const PicturePixels &pixels,
                            bool smooth);
    /** Take from each pixel of @a image as much opacity as @a mask selects. */
    static void eraseByMask(QImage &image, const QImage &mask);
    /** Move the ants by @a pageT, a soft selection's coverage with them. */
    void moveAnts(const QTransform &pageT);
    /** Make @a mask, already kept to what of the picture is drawn, the
     *  selection on @a object: the ants go round its pixels that are at
     *  least half selected. Says so when none is (JAN-1063). */
    void setPixelCoverage(const Doc::PageObject &object, const PicturePixels &pixels,
                          const QImage &mask);
    /** Map from the picture's frame (its box from its top left, unturned)
     *  to the page. */
    static QTransform frameToPage(const Doc::PageObject &object);
    /** The two selection tools' gestures. */
    bool selectionPress(QMouseEvent *event, const QPointF &page);
    bool selectionMove(QMouseEvent *event, const QPointF &page);
    bool selectionRelease(QMouseEvent *event, const QPointF &page);
    /** The Magic Wand's click (CanvasWand.cpp). */
    bool wandPress(QMouseEvent *event, const QPointF &page);
    /** The Brush's stroke (CanvasBrush.cpp): a press starts it on the
     *  picture under the pointer, a drag paints, the release puts it on the
     *  picture as one undo step. The move also carries the ring that shows
     *  the tip while no button is down. */
    bool brushPress(QMouseEvent *event, const QPointF &page);
    bool brushMove(QMouseEvent *event, const QPointF &page);
    bool brushRelease(QMouseEvent *event, const QPointF &page);
    /** [ and ] for the size, Shift for the hardness, with the Brush. */
    bool brushKey(QKeyEvent *event);
    /** Whether the tool is the Brush or the Eraser, which share a gesture. */
    bool pixelBrushTool() const;
    /** The Brush's tip, or with the Eraser the Eraser's. */
    const Pic::BrushTip &activeTip() const;
    Pic::BrushTip &activeTip();
    /** The stroke being painted, and the ring round the pointer. */
    void paintBrush(QPainter &p);
    /** The Eyedropper's press, drag and release (CanvasEyedropper.cpp): the
     *  tool itself, and Alt with the Fill tool or the Brush, which samples
     *  into the foreground as PhotoCraft's painting tools do. */
    bool eyedropperPress(QMouseEvent *event, const QPointF &page);
    bool eyedropperMove(QMouseEvent *event, const QPointF &page);
    bool eyedropperRelease(QMouseEvent *event, const QPointF &page);
    /** Sample at @a page and hand the colour on; false if nothing is there. */
    bool eyedropperSample(const QPointF &page);
    /** Make @a frameArea, in the picture's frame and already clipped to what
     *  of it is drawn, the pixel selection on @a pictureId as it stands —
     *  selectPixels() without the path arithmetic, which on a wand area of
     *  thousands of pieces takes seconds (JAN-1061). Empty clears it.
     *  @a smooth: its edge is anti-aliased for Fill, Delete, Cut and Copy. */
    void setPixelArea(const QString &pictureId, const QPainterPath &frameArea,
                      bool smooth = false, const QImage &coverage = QImage());
    void paintPixelSelection(QPainter &p);
    /** @a pageT, made exact on the picture's pixel grid: a move by whole
     *  pixels, a flip or quarter turn that lands on pixel corners. */
    static QTransform pixelExact(const QTransform &pageToPixel, const QTransform &pageT);
    /** Apply @a pageT to the selected pixels and their ants — cut out, or
     *  with @a copy copied, and put down over the picture, leaving
     *  transparency behind — as one undo entry named @a undoName. */
    bool transformSelectedPixels(const QTransform &pageT, bool copy, const QString &undoName);
    /** The middle of the whole pixels inside the ants, in page points. */
    QPointF pixelSelectionMiddle() const;
    /** Whether a press with @a mods at @a page, inside the ants, drags the
     *  ants or their pixels rather than starting a selection; starts it. */
    bool antsPress(Qt::KeyboardModifiers mods, const QPointF &page);
    /** Esc during an ants drag: drop it, nothing changes. */
    bool cancelAntsDrag();
    /** The move of the ants drag so far, exact in the picture's pixels. */
    QTransform antsDragTransform() const;
    /** How far the ants' turn handle has turned them, in degrees, Shift
     *  snapping it to the constrain angle (JAN-1103). */
    double antsDragAngle() const;
    QPointF m_antsDragStart;
    QPointF m_antsDragEnd;
    QTransform m_antsDragToPixel;
    bool m_antsDragCopy = false;
    /** The keys held at the press, for a Magic Wand press that ends as a click. */
    Qt::KeyboardModifiers m_antsDragMods;
    /** Drag::MovePixels: the pixels that move, in the picture's pixels. */
    QImage m_antsDragPiece;
    /** The picture a selection drag starting at @a page is on, or empty: the
     *  topmost picture there. */
    QString pictureAt(const QPointF &page) const;
    /** The picture a selection drag that started off every picture reaches
     *  with @a area: the one with ants when @a mode combines, else the
     *  topmost. Empty when it reaches none (JAN-1054). */
    QString pictureReached(const QPainterPath &area, SelectionMode mode) const;
    /** Sizes the box of a Rectangle or Ellipse Select drag to @a page with the
     *  keys held now (@a mods, Space from m_spacePanning). */
    void followMarquee(const QPointF &page, Qt::KeyboardModifiers mods);
    /** A Shift, Alt or Ctrl press or release during a box drag: the box
     *  follows it without waiting for the pointer to move. */
    bool selectionKey(QKeyEvent *event, bool down);
    /** Select with a finished area (@a box for Rectangle and Ellipse Select,
     *  @a ellipse for an anti-aliased ellipse edge): the pixels of @a picture, or of the
     *  picture the area reaches, or else the objects (JAN-1047, JAN-1054). */
    void commitSelectionArea(const QPainterPath &area, QString picture, SelectionMode mode,
                             bool box = false, bool ellipse = false);
    // --- the Polygonal Lasso (JAN-1060) ---
    bool polygonPress(QMouseEvent *event, const QPointF &page);
    /** The modifiers that still count: those held since the first click
     *  only chose the mode. */
    Qt::KeyboardModifiers polygonMods(Qt::KeyboardModifiers mods);
    /** Where a click at @a page puts the corner after @a from: Shift snaps
     *  it to 45°. */
    QPointF polygonCorner(const QPointF &from, const QPointF &page,
                          Qt::KeyboardModifiers mods) const;
    /** Whether a click at @a page would close the outline on its first corner. */
    bool polygonNearStart(const QPointF &page) const;
    void closePolygon();
    /** A double-click at @a page: its corner, unless it is on the last one,
     *  then the outline closes. */
    void closePolygonAt(const QPointF &page, Qt::KeyboardModifiers mods);
    void cancelPolygon();
    /** Backspace or Delete: take back the last corner; the last one cancels. */
    void retractPolygonCorner();
    QPolygonF m_polygon;
    /** The rubber band's free end, in page points. */
    QPointF m_polygonCursor;
    /** The mode the first click latched. */
    SelectionMode m_polygonMode = SelectionMode::Replace;
    /** Shift or Ctrl held since the first click: it chose the mode, and
     *  neither snaps nor closes until it is let go (PhotoCraft's
     *  `shift_from_press`). */
    Qt::KeyboardModifiers m_polygonHeldFromPress;
    QString m_pixelPicture;
    /** The ants' edge is anti-aliased (an ellipse went into it). */
    bool m_pixelSmooth = false;
    /** PhotoCraft's MarqueeGesture (JAN-1059), for the box drag in progress:
     *  where it started and where the pointer is, in page points; the
     *  Shift and Alt that count only once pressed again; the mode latched at
     *  the press. */
    QPointF m_marqueeStart;
    QPointF m_marqueeEnd;
    Qt::KeyboardModifiers m_marqueeHeld;
    bool m_marqueeShiftUp = false;
    bool m_marqueeAltUp = false;
    SelectionMode m_dragMode = SelectionMode::Replace;
    /** The picture under the press of the selection drag in progress. */
    QString m_dragPicture;
    /** In the picture's frame (frameToPage()), so it moves with the picture. */
    QPainterPath m_pixelArea;
    /** When not null, how much of each of the picture's pixels is selected
     *  (JAN-1063): a feather, a soft wand edge, a Modify. m_pixelArea is then
     *  the outline of its pixels at least half selected, for the ants. */
    QImage m_pixelCoverage;
    /** The part of the area a selection tool dragged out that is beyond the
     *  picture, in the same frame coordinates as m_pixelArea. There are no
     *  pixels there, so a colour picked with the ants on show fills it as a
     *  shape of its own (JAN-1102); Delete, Cut, Copy and the moves are the
     *  pixels' and leave it alone. */
    QPainterPath m_pixelOverhang;
    /** What Reselect brings back: the ants as they were last cleared. */
    struct LastPixels {
        QString picture;
        QPainterPath area;
        bool smooth = false;
        QImage coverage;
    } m_lastPixels;
    bool m_selectAntiAlias = true;
    double m_selectFeather = 0;
    QTimer *m_antsTimer = nullptr;
    int m_antsPhase = 0;
    bool fillRegion(const Doc::PageObject &object, const QPainterPath &region,
                    const Ink::Colour &colour);
    /** The region inside a letter of @a object round @a page that is not the
     *  letter's ink, in page coordinates, or an empty path. */
    QPainterPath letterInterior(const Doc::PageObject &object, const QPointF &page) const;
    Ink::Colour m_fillForeground = Ink::Colour::cmykPercent(0, 0, 0, 100);
    Ink::Colour m_fillBackground = Ink::Colour::cmykPercent(0, 0, 0, 0);
    double m_fillTolerance = 25.0;
    bool m_fillContiguous = true;
    bool m_fillAntiAlias = true;

    /** True while the Fill or the Transparency tool is the active one — both
     *  edit the same kind of path, which is why they are one code path. */
    bool isFillTool() const;
    bool isTransparencyTool() const;
    /** The object the colour tools act on: the selection's first unlocked
     *  object, or empty. */
    QString colourTarget() const;
    /** Where the fill path's handles are, in page points, for @a object. */
    QVector<QPointF> fillHandles(const Doc::PageObject &object) const;
    /** Where the Shadow tool's five handles are, in page points, in the order
     *  §9.28 lists them: blur, origin, opacity, colour, scaling. */
    QVector<QPointF> shadowHandles(const Doc::PageObject &object) const;

    /** Which handle is being dragged, and the object's appearance when the
     *  drag started — so a drag is one undo entry and a cancelled one leaves
     *  nothing behind. */
    int m_colourHandle = -1;
    QString m_colourObject;
    Doc::PageObject m_colourStart;

    /** The group the canvas has stepped inside, or empty. */
    QString m_groupContext;
    SelectionMode m_selectionMode = SelectionMode::Replace;
    bool m_encloseEntirely = true;
    bool m_includeLocked = false;
    int m_wandTolerance = 32;
    bool m_wandContiguous = true;
    bool m_wandAntiAlias = true;
    int m_wandSampleSize = 1;
    /** PhotoCraft's default Sample Size is Point Sample
     *  (`EyedropperOptions::default`). */
    int m_eyedropperSampleSize = 1;
    /** The Eyedropper gesture in progress: whether it sets the background,
     *  and whether its colour goes to the selection too. */
    bool m_eyedropperBackground = false;
    bool m_eyedropperApply = false;
    std::optional<Ink::Colour> m_eyedropperLast;
    Pic::BrushTip m_brushTip;
    /** The Eraser's tip: its Brush mode is a plain tip, Pencil sets `pixel`
     *  and Block sets `block` (JAN-1065). */
    Pic::BrushTip m_eraserTip;
    /** What an Eraser stroke shows where it has taken pixels away: the
     *  frame's solid fill, or the paper. */
    QColor m_brushBackdrop;
    /** The stroke in progress, on m_brushPicture, from m_brushBefore. */
    std::unique_ptr<Pic::BrushStroke> m_brushStroke;
    QString m_brushPicture;
    QImage m_brushBefore;
    QTransform m_brushPageToPixel;
    QPainterPath m_brushVisible;
    /** The stroke in progress went past m_brushVisible, where it paints
     *  nothing (JAN-1102). */
    bool m_brushLeftPicture = false;
    /** Where the last stroke ended, on which picture, in its pixels: a
     *  Shift-click draws a straight line from there. */
    QString m_brushLastPicture;
    QPointF m_brushLastEnd;
    /** The Shift-drag's lock (PhotoCraft `stroke_constraint.rs`, `Axis`):
     *  where it started on the page and, once decided, along which axis. */
    QPointF m_brushAxisOrigin;
    QPointF m_brushAxisDir;
    bool m_brushAxisOn = false;
    /** The pointer, for the ring, while it is over the canvas. */
    std::optional<QPointF> m_brushHover;

    // --- structured content (parity F) -----------------------------------
    /** The cell selection: the anchor and the far corner, or -1 for none. */
    int m_cellRow = -1;
    int m_cellColumn = -1;
    int m_cellRowTo = -1;
    int m_cellColumnTo = -1;
    /** The in-cell caret: whether it is on, where it is in the cell's plain
     *  text, and what the cell held when editing started — so Escape can put
     *  it back. */
    bool m_cellEditing = false;
    int m_cellCaret = 0;
    QString m_cellBefore;
    bool m_showPoints = false;
    QString m_pointObject;
    int m_pointIndex = -1;
    Content::ConnectorKind m_connectorKind = Content::ConnectorKind::Elbow;
    /** While a connector is being dragged out: where it started, and what it
     *  started on. */
    QString m_connectorFromObject;
    int m_connectorFromPoint = -1;
    QPointF m_connectorFrom;
    bool m_connectorDragging = false;
    QPointF m_connectorTo;
    /** The chart the Chart Data panel edits when nothing is selected. */
    QString m_chartData;

    /** The live readout the current drag is showing, or empty. */
    QString m_feedback;
};

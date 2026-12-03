#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QWidget>

#include <functional>

class CanvasView;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QToolButton;

namespace Doc {
class UndoStack;
}

/** The Transform panel — UI spec §11.3, "Transform — group 2, 232px".
 *
 *  Numeric position, size, rotation and shear, plus the scale pair, the
 *  nine-point reference the position is measured to, what it is measured
 *  *from*, and X9's guide position (`X9` p. 10).
 *
 *  Every field reads the selection and writes it back: typing 40mm into X and
 *  pressing Return moves the object, and so does Apply. Reset puts the fields
 *  back to what the selection actually is, which is also what happens when the
 *  selection changes — a panel showing numbers that are not the object's is
 *  worse than a panel showing none.
 */
class TransformPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TransformPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas);

    /** Which of the nine points X and Y describe. */
    enum Reference {
        TopLeft,
        TopCentre,
        TopRight,
        MiddleLeft,
        Centre,
        MiddleRight,
        BottomLeft,
        BottomCentre,
        BottomRight,
    };

public Q_SLOTS:
    /** Put the fields back in step with the selection. */
    void refresh();
    /** Apply every field to the selection as one undo entry. */
    void apply();

private:
    void build();
    /** The rectangle positions are measured inside — the page, the spread, the
     *  margins, the frame the selection is in, or where it was. */
    QRectF reference() const;
    /** The rectangle the fields describe: one object's own box, or the
     *  bounding box of several. */
    QRectF selectionBox() const;
    /** Where @a box's reference point is. */
    QPointF referencePoint(const QRectF &box) const;
    QStringList selection() const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

    QDoubleSpinBox *m_x = nullptr;
    QDoubleSpinBox *m_y = nullptr;
    QDoubleSpinBox *m_width = nullptr;
    QDoubleSpinBox *m_height = nullptr;
    QToolButton *m_lockAspect = nullptr;
    QDoubleSpinBox *m_rotation = nullptr;
    QDoubleSpinBox *m_shearX = nullptr;
    QDoubleSpinBox *m_shearY = nullptr;
    QDoubleSpinBox *m_scaleX = nullptr;
    QDoubleSpinBox *m_scaleY = nullptr;
    QComboBox *m_relativeTo = nullptr;
    QDoubleSpinBox *m_guide = nullptr;
    QToolButton *m_reference[9] = {nullptr};
    int m_referencePoint = TopLeft;
    /** The box the selection had when the panel last refreshed, so Relative To
     *  ▸ Previous Position has somewhere to be relative to. */
    QRectF m_previous;
    bool m_refreshing = false;
};

/** The Align panel — UI spec §11.3, "Align — group 2, 232px".
 *
 *  The six alignments, the two distributions, an explicit spacing, and the six
 *  things an alignment can be measured against. The radio runs choose what
 *  Apply does; Space Evenly Across and Down act at once, because they are the
 *  two operations the Arrange menu also has as commands.
 */
class AlignPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AlignPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas) { m_canvas = canvas; }

    /** Align the selection as the panel is set, as one undo entry. Returns how
     *  many objects moved. */
    int apply();
    /** One alignment, from the Arrange menu or the context toolbar. Uses the
     *  panel's own Relative To, so the menu and the panel cannot disagree. */
    int alignTo(Doc::Publication::AlignEdge edge);
    int spaceEvenly(Qt::Orientation axis);
    /** Centre the selection on the page — Arrange ▸ Align ▸ Centre on Page. */
    int centreOnPage();
    Doc::Publication::AlignTo relativeTo() const;

public Q_SLOTS:
    void refresh();

private:
    void build();
    QStringList selection() const;
    /** Wrap @a body in one undo entry named @a name, and say how many objects
     *  it moved. */
    int run(const QString &name, const std::function<int()> &body);

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

    QToolButton *m_horizontal[3] = {nullptr};
    QToolButton *m_vertical[3] = {nullptr};
    QToolButton *m_distributeH[3] = {nullptr};
    QToolButton *m_distributeV[3] = {nullptr};
    QDoubleSpinBox *m_spacing = nullptr;
    QComboBox *m_relativeTo = nullptr;
    QCheckBox *m_includePage = nullptr;
};

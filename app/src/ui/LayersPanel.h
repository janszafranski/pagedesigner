#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QWidget>

#include <functional>

class CanvasView;
class QComboBox;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace Doc {
class UndoStack;
}

/** The Layers panel — UI spec §11.3, "Layers — group 1, 212px".
 *
 *  One row per layer with three toggle columns — visible, locked, printable —
 *  and the buttons that act on the current one. Per page and not per
 *  publication (`X5` p. 55), so the panel follows the current page.
 *
 *  The tree is listed front to back, which is the way every layers panel is
 *  read; the model keeps them back to front, which is the order they paint in.
 *  That inversion lives here and nowhere else.
 */
class LayersPanel : public QWidget
{
    Q_OBJECT

public:
    explicit LayersPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    /** The canvas, for "move the selected objects to this layer". */
    void setCanvas(CanvasView *canvas) { m_canvas = canvas; }

private:
    void build();
    void refresh();
    /** Run @a body with the panel's own signals suppressed, then rebuild once
     *  the event loop is back in charge.
     *
     *  Rebuilding the tree from inside a row's own signal deletes the row that
     *  Qt is still working on, which crashes — so a slot that changes the
     *  publication applies the change, suppresses the refresh the change
     *  provokes, and asks for one afterwards instead. */
    void applyThenRefresh(const std::function<void()> &body);
    /** The layer id of the current row, or an empty string. */
    QString currentLayerId() const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

    QTreeWidget *m_tree = nullptr;
    QComboBox *m_moveTo = nullptr;
    QToolButton *m_editAll = nullptr;
    bool m_refreshing = false;
};

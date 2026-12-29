#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QSet>
#include <QWidget>

#include <functional>

class CanvasView;
class QComboBox;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class LayerTree;

namespace Doc {
class UndoStack;
}

/** The Layers panel — UI spec §11.3, "Layers — group 1, 212px".
 *
 *  One row per layer with three toggle columns — visible, locked, printable —
 *  and the buttons that act on the current one. Per page and not per
 *  publication (`X5` p. 55), so the panel follows the current page.
 *
 *  Under each layer, its objects and groups, front to back, one row each: "you
 *  can see objects (and grouped objects) under the layer on which they were
 *  created … with a click, they can be selected on the page" (`X5` p. 48).
 *  Without them a page of four objects on one layer showed as one row, which
 *  is how Jan's cover read as "one merged object on one layer" (JAN-1045).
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
    void setCanvas(CanvasView *canvas);

private:
    void build();
    void refresh();
    /** refresh() once the event loop is back, however many changes asked. */
    void queueRefresh();
    /** Make the row of the canvas's selection current, without acting on it. */
    void followSelection();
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
    /** The ids of the selected layer rows, bottom of the stack first. */
    QStringList selectedLayerIds() const;
    /** Merge layers @a ids into @a into as one undo entry named @a text —
     *  Merge Down, Flatten Layers and Flatten All (JAN-1108). If any of them
     *  is hidden, locked or kept off the press, or another layer sits between
     *  them, it says what the merge will do about it first and lets the
     *  person leave the hidden ones out or cancel: never a silent change to
     *  what is on the page. */
    void mergeLayers(QStringList ids, QString into, const QString &text);
    /** Flatten Layers is live for two selected layers, Flatten All for two
     *  layers on the page. */
    void updateFlattenButtons();

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

    /** Move layer @a id so it is row @a row of the tree, front to back, as a
     *  drag of its row put it (JAN-1104). One undo entry, "Move Layer". */
    void moveLayerToRow(const QString &id, int row);

    LayerTree *m_tree = nullptr;
    QComboBox *m_moveTo = nullptr;
    QToolButton *m_editAll = nullptr;
    QToolButton *m_flatten = nullptr;
    QToolButton *m_flattenAll = nullptr;
    /** The layer rows selected together, by id, so a selection of several
     *  survives the rebuild that making one of them current provokes. */
    QStringList m_selectedLayers;
    bool m_refreshing = false;
    bool m_refreshQueued = false;
    /** Layers the person has folded shut, kept across rebuilds of the tree. */
    QSet<QString> m_collapsed;
};

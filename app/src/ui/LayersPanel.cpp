#include "LayersPanel.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "PanelCensus.h"

#include <QComboBox>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QAction>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QMetaObject>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

namespace {

enum Column {
    NameColumn,
    VisibleColumn,
    LockedColumn,
    PrintableColumn,
    ColumnCount,
};

/** §11.3's name for this panel, which is also the key its controls are
 *  censused under (JAN-632). */
const QLatin1String kPanel("layers");

/** What a row stands for. A layer row carries the layer id, an object row the
 *  object id, a group row the group id — all in Qt::UserRole. */
constexpr int KindRole = Qt::UserRole + 1;
enum RowKind { LayerRow, ObjectRow, GroupRow };

RowKind kindOf(const QTreeWidgetItem *item)
{
    return RowKind(item->data(NameColumn, KindRole).toInt());
}

/** The name an object row shows: its kind, and what tells two of a kind apart
 *  — the start of its text, or its picture's file name. */
QString objectLabel(const Doc::Publication &p, const Doc::PageObject &o)
{
    QString detail;
    if (!o.storyId.isEmpty()) {
        if (const Text::Story *story = p.story(o.storyId))
            detail = story->plainText().simplified();
    } else if (!o.text.isEmpty()) {
        detail = o.text.simplified();
    } else if (!o.source.isEmpty() && !o.source.startsWith(QLatin1String("asset:"))) {
        detail = QFileInfo(o.source).fileName();
    }
    if (detail.size() > 24)
        detail = detail.left(23) + QChar(0x2026);
    const QString kind = Doc::typeName(o.type);
    return detail.isEmpty() ? kind : QStringLiteral("%1 \u2014 %2").arg(kind, detail);
}

} // namespace

/** The Layers tree, with a layer's row dragged to a new place in the stack
 *  (JAN-1104: Jan's "let alone other functionality"; Move Up and Move Down
 *  were the only way to reorder).
 *
 *  Qt's own InternalMove would move the *row* and leave the publication as it
 *  was, and the next rebuild would put it back. So the drop moves nothing in
 *  the tree: it works out the row the layer was let go at, hands that to
 *  `onLayerDropped`, and the tree is rebuilt from the publication like after
 *  any other change. Only layer rows drag — objects change layer with Move
 *  Objects to Layer — and the drop lands between layers, never inside one. */
class LayerTree : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;

    std::function<void(const QString &id, int row)> onLayerDropped;

protected:
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (draggedLayer() && e->mimeData()->hasFormat(kRowMime))
            e->acceptProposedAction();
        else
            e->ignore();
    }
    void dragMoveEvent(QDragMoveEvent *e) override
    {
        if (!draggedLayer() || !e->mimeData()->hasFormat(kRowMime)) {
            e->ignore();
            return;
        }
        QTreeWidget::dragMoveEvent(e);   // the drop indicator
        e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override
    {
        QTreeWidgetItem *dragged = draggedLayer();
        if (!dragged || !e->mimeData()->hasFormat(kRowMime)) {
            e->ignore();
            return;
        }
        const QString id = dragged->data(NameColumn, Qt::UserRole).toString();
        const int from = indexOfTopLevelItem(dragged);
        // The gap the layer was let go in, as the row it will be in once it
        // has been taken out of its old place.
        int row = topLevelItemCount();
        if (QTreeWidgetItem *at = itemAt(e->position().toPoint())) {
            while (at->parent())
                at = at->parent();
            row = indexOfTopLevelItem(at);
            const QRect r = visualItemRect(at);
            if (e->position().y() > r.center().y())
                ++row;
        }
        if (row > from)
            --row;
        // Nothing of Qt's own move: the tree is the publication's picture.
        e->setDropAction(Qt::IgnoreAction);
        e->accept();
        if (row != from && onLayerDropped)
            onLayerDropped(id, row);
    }

private:
    /** What QAbstractItemView's own drag carries, and the only drag this
     *  tree takes. */
    static constexpr const char *kRowMime = "application/x-qabstractitemmodeldatalist";

    QTreeWidgetItem *draggedLayer() const
    {
        QTreeWidgetItem *item = currentItem();
        return item && !item->parent() && kindOf(item) == LayerRow ? item : nullptr;
    }
};

LayersPanel::LayersPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:layers"));
    build();
}

void LayersPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    // Named by the census at the foot of this function, with the two
    // connections that drive it — there is one name for a control and
    // `PanelCensus::wire` is where it is set (JAN-632).
    m_tree = new LayerTree(this);
    Hints::seat(m_tree, QStringLiteral("Layers"), Hints::tipFor(QStringLiteral("Layers")));
    m_tree->setColumnCount(ColumnCount);
    // The three toggle columns are headed by an icon, not a word. "Show",
    // "Lock" and "Print" made each column wider than its tick — the header's
    // minimum section is its text — and in the Studio's column the names had
    // what was left: "Lay…" for a layer and "…" for every object under it
    // (JAN-1104, Jan: "aren't showing layer titles").
    m_tree->setHeaderLabels({QStringLiteral("Layer"), QString(), QString(), QString()});
    QTreeWidgetItem *header = m_tree->headerItem();
    const struct {
        Column column;
        const char *icon;
        const char *name;
        const char *tip;
    } toggles[] = {
        {VisibleColumn, "pic-red-eye", "Show", "Show — whether the layer is drawn"},
        {LockedColumn, "arr-lock", "Lock", "Lock — whether the layer's objects can be changed"},
        {PrintableColumn, "std-print", "Print", "Print — whether the layer prints and exports"},
    };
    for (const auto &t : toggles) {
        const QIcon icon = Icons::icon(QLatin1String(t.icon));
        if (icon.isNull())
            header->setText(t.column, QLatin1String(t.name).left(1));
        else
            header->setIcon(t.column, icon);
        header->setToolTip(t.column, QLatin1String(t.tip));
    }
    const int toggle = Tokens::px(QStringLiteral("btn"), 26);
    m_tree->header()->setMinimumSectionSize(toggle);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    for (int column = VisibleColumn; column < ColumnCount; ++column) {
        m_tree->header()->setSectionResizeMode(column, QHeaderView::Fixed);
        m_tree->header()->resizeSection(column, toggle);
    }
    m_tree->setRootIsDecorated(true);
    m_tree->setIndentation(Tokens::px(QStringLiteral("space-5"), 12));
    m_tree->setMinimumHeight(80);
    // A layer's row drags to a new place in the stack; LayerTree says how.
    m_tree->setDragEnabled(true);
    m_tree->setAcceptDrops(true);
    m_tree->setDropIndicatorShown(true);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    // Ctrl-click and Shift-click pick several layers, for Flatten Layers
    // (JAN-1108). A plain click is still one row, and still makes it current.
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->onLayerDropped = [this](const QString &id, int row) {
        // Later, not now: the drop is still inside the tree's own event, and
        // the rebuild the move provokes deletes the row it is handling.
        QMetaObject::invokeMethod(this, [this, id, row] { moveLayerToRow(id, row); },
                                  Qt::QueuedConnection);
    };
    layout->addWidget(m_tree, 1);

    // Two rows of buttons, not one. Seven buttons and Edit All Layers in one
    // row were wider than the Studio's column, so the panel scrolled sideways
    // and the last of them, and the tree's Print column, were cut off at its
    // edge (JAN-1104).
    auto *buttons = new QWidget(this);
    auto *buttonsLayout = new QVBoxLayout(buttons);
    buttonsLayout->setContentsMargins(0, 0, 0, 0);
    buttonsLayout->setSpacing(2);
    QWidget *row = nullptr;
    QHBoxLayout *rowLayout = nullptr;
    const auto newRow = [&] {
        if (rowLayout)
            rowLayout->addStretch(1);
        row = new QWidget(buttons);
        rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(2);
        buttonsLayout->addWidget(row);
    };
    newRow();

    // @a label is §11.3's own label for the control, which is what names the
    // button and what the census counts it under. There is no second id: the
    // one the buttons used to carry was the reason the panels could not be
    // matched against the specification at all (JAN-632).
    const auto button = [&](const QString &label, const QString &icon, auto &&handler) {
        auto *b = new QToolButton(row);
        Hints::seat(b, label, Hints::tipFor(label));
        const QIcon loaded = Icons::icon(icon);
        if (loaded.isNull())
            b->setText(label.left(1));
        else
            b->setIcon(loaded);
        const int size = Tokens::px(QStringLiteral("btn"), 26);
        b->setFixedSize(size, size);
        b->setAutoRaise(true);
        PanelCensus::wire(b, kPanel, label, &QToolButton::clicked, this,
                          std::forward<decltype(handler)>(handler));
        rowLayout->addWidget(b);
        return b;
    };

    // One undo entry per operation, named as Edit ▸ Undo will say it.
    const auto act = [this](const QString &text, auto &&body) {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        body();
        m_undo->commit(text);
        m_undo->breakMerge();
    };

    button(QStringLiteral("New Layer"), QStringLiteral("act-new"), [this, act] {
        act(QStringLiteral("New Layer"), [this] { m_publication->addLayer(); });
    });
    button(QStringLiteral("Duplicate Layer"), QStringLiteral("act-duplicate"), [this, act] {
        const QString id = currentLayerId();
        act(QStringLiteral("Duplicate Layer"),
            [this, id] { m_publication->duplicateLayer(id); });
    });
    button(QStringLiteral("Delete Layer"), QStringLiteral("act-delete"), [this, act] {
        const QString id = currentLayerId();
        act(QStringLiteral("Delete Layer"), [this, id] { m_publication->removeLayer(id); });
    });
    button(QStringLiteral("Merge Down"), QStringLiteral("act-merge-down"), [this] {
        if (!m_publication)
            return;
        const QString id = currentLayerId();
        const QVector<Doc::Layer> &layers = m_publication->layers();
        for (int i = 1; i < layers.size(); ++i) {
            if (layers.at(i).id == id) {
                const QString below = layers.at(i - 1).id;
                mergeLayers({below, id}, below, QStringLiteral("Merge Layer Down"));
                return;
            }
        }
    });
    // Jan, 29 Dec: "There should be a 'flatten' option in the layers box... to
    // merge selected layers into one layer" (JAN-1108). Into the topmost of
    // them, which keeps its name.
    const auto flattenSelected = [this] {
        const QStringList ids = selectedLayerIds();
        if (ids.size() >= 2)
            mergeLayers(ids, ids.last(), QStringLiteral("Flatten Layers"));
    };
    const auto flattenAll = [this] {
        if (!m_publication || m_publication->layers().size() < 2)
            return;
        QStringList ids;
        for (const Doc::Layer &l : m_publication->layers())
            ids.append(l.id);
        mergeLayers(ids, ids.last(), QStringLiteral("Flatten All"));
    };
    m_flatten = button(QStringLiteral("Flatten Layers"), QStringLiteral("act-flatten-layers"),
                       flattenSelected);
    m_flattenAll = button(QStringLiteral("Flatten All"), QStringLiteral("act-flatten-all"),
                          flattenAll);
    newRow();
    button(QStringLiteral("Move Up"), QStringLiteral("act-move-up"), [this, act] {
        const QString id = currentLayerId();
        if (!m_publication)
            return;
        const int at = m_publication->layers().size();
        for (int i = 0; i < at; ++i) {
            if (m_publication->layers().at(i).id != id)
                continue;
            if (i + 1 >= at)
                return;
            act(QStringLiteral("Move Layer"),
                [this, id, i] { m_publication->moveLayer(id, i + 1); });
            return;
        }
    });
    button(QStringLiteral("Move Down"), QStringLiteral("act-move-down"), [this, act] {
        const QString id = currentLayerId();
        if (!m_publication)
            return;
        for (int i = 0; i < m_publication->layers().size(); ++i) {
            if (m_publication->layers().at(i).id != id)
                continue;
            if (i == 0)
                return;
            act(QStringLiteral("Move Layer"),
                [this, id, i] { m_publication->moveLayer(id, i - 1); });
            return;
        }
    });
    button(QStringLiteral("Layer Properties"), QStringLiteral("act-properties"), [this] {
        if (!m_publication || !m_undo)
            return;
        const Doc::Layer *layer = m_publication->layer(currentLayerId());
        if (!layer)
            return;
        // Copied before the dialog opens: the pointer is into the page's own
        // vector and nothing may be read back out of it across a nested event
        // loop.
        const QString id = layer->id;
        const QString was = layer->name;
        const double wasOpacity = layer->opacity;

        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("Layer Properties"));
        auto *form = new QFormLayout(&dialog);
        auto *name = new QLineEdit(was, &dialog);
        auto *opacity = new QDoubleSpinBox(&dialog);
        opacity->setRange(0, 100);
        opacity->setSuffix(QStringLiteral(" %"));
        opacity->setValue(wasOpacity * 100.0);
        form->addRow(QStringLiteral("Name"), name);
        form->addRow(QStringLiteral("Opacity"), opacity);
        auto *buttons =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        form->addRow(buttons);
        if (dialog.exec() != QDialog::Accepted)
            return;
        m_undo->begin();
        m_publication->setLayerName(id, name->text());
        m_publication->setLayerOpacity(id, opacity->value() / 100.0);
        m_undo->commit(QStringLiteral("Layer Properties"));
        m_undo->breakMerge();
    });

    m_editAll = new QToolButton(row);
    const QIcon editAllIcon = Icons::icon(QStringLiteral("act-edit-all-layers"));
    if (editAllIcon.isNull())
        m_editAll->setText(QStringLiteral("All"));
    else
        m_editAll->setIcon(editAllIcon);
    m_editAll->setToolTip(QStringLiteral("Edit All Layers — whether a selection may cross "
                                         "layers"));
    m_editAll->setCheckable(true);
    m_editAll->setChecked(true);
    m_editAll->setAutoRaise(true);
    m_editAll->setFixedHeight(Tokens::px(QStringLiteral("btn"), 26));
    PanelCensus::wire(m_editAll, kPanel, QStringLiteral("Edit All Layers"),
                      &QToolButton::toggled, this, [this](bool on) {
                          if (!m_refreshing && m_publication)
                              m_publication->setEditAllLayers(on);
                      });
    rowLayout->addWidget(m_editAll);
    rowLayout->addStretch(1);
    layout->addWidget(buttons);

    auto *moveRow = new QWidget(this);
    auto *moveLayout = new QHBoxLayout(moveRow);
    moveLayout->setContentsMargins(0, 0, 0, 0);
    moveLayout->setSpacing(4);
    // "Move to" on the panel and the control's full name in its tooltip and
    // the census: "Move Objects to Layer" and a drop-down beside it were wider
    // than the Studio's column, and the panel scrolled sideways (JAN-1104).
    auto *moveLabel = new QLabel(QStringLiteral("Move to"), moveRow);
    moveLabel->setToolTip(QStringLiteral("Move Objects to Layer — the selected objects go "
                                         "onto the layer chosen here"));
    moveLayout->addWidget(moveLabel);
    m_moveTo = new QComboBox(moveRow);
    // A long layer name widens the list it drops, not the panel.
    m_moveTo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_moveTo->setMinimumContentsLength(6);
    moveLayout->addWidget(m_moveTo, 1);
    layout->addWidget(moveRow);

    PanelCensus::wire(m_moveTo, kPanel, QStringLiteral("Move Objects to Layer"),
                      &QComboBox::activated, this, [this](int index) {
                          if (m_refreshing || !m_publication || !m_undo || !m_canvas)
                              return;
                          const QStringList selection = m_canvas->selection();
                          if (selection.isEmpty())
                              return;
                          const QString id = m_moveTo->itemData(index).toString();
                          m_undo->begin();
                          m_publication->moveObjectsToLayer(selection, id);
                          m_undo->commit(QStringLiteral("Move Objects to Layer"));
                          m_undo->breakMerge();
                      });

    // The tree is two connections and one control: picking a layer row makes
    // that layer current, picking an object or group row selects it on the
    // page (`X5` p. 48), and editing a layer row in place writes the name and
    // the three toggle columns back. The census counts it once either way.
    PanelCensus::wire(
        m_tree, kPanel, QStringLiteral("Layers"), &QTreeWidget::currentItemChanged, this,
        [this](QTreeWidgetItem *item) {
            if (m_refreshing || !m_publication || !item)
                return;
            const QString id = item->data(NameColumn, Qt::UserRole).toString();
            if (kindOf(item) == LayerRow) {
                applyThenRefresh([&] { m_publication->setCurrentLayer(id); });
                return;
            }
            if (!m_canvas)
                return;
            const QStringList ids = kindOf(item) == GroupRow
                ? m_publication->objectsInGroup(id)
                : QStringList{id};
            m_refreshing = true;
            m_canvas->setSelection(ids);
            m_refreshing = false;
        });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (m_refreshing)
            return;
        m_selectedLayers = selectedLayerIds();
        updateFlattenButtons();
    });
    // The right-click menu has the two Flattens on it as well as the buttons
    // (JAN-1108). A right-click on a row outside the selection selects that
    // row first, which is Qt's own behaviour and every layers panel's. Built
    // once and opened with `popup`, as the Pages panel's is: `exec` is a nested
    // event loop nobody can dismiss under the suite's offscreen platform, and
    // a menu made per click has no hover hints to show (JAN-770).
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *menu = new QMenu(m_tree);
    menu->setObjectName(QStringLiteral("panel:layers:contextMenu"));
    Hints::showOnHover(menu);
    const auto menuItem = [&](const QString &text, const QString &name, auto &&handler) {
        QAction *a = menu->addAction(text);
        a->setObjectName(name);
        a->setToolTip(Hints::forMenu(name, text));
        connect(a, &QAction::triggered, this, std::forward<decltype(handler)>(handler));
        return a;
    };
    QAction *flattenItem = menuItem(QStringLiteral("Flatten Layers"),
                                    QStringLiteral("panel:layers:flattenLayers"), flattenSelected);
    QAction *flattenAllItem = menuItem(QStringLiteral("Flatten All"),
                                       QStringLiteral("panel:layers:flattenAll"), flattenAll);
    connect(menu, &QMenu::aboutToShow, this, [this, flattenItem, flattenAllItem] {
        flattenItem->setEnabled(m_flatten->isEnabled());
        flattenAllItem->setEnabled(m_flattenAll->isEnabled());
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this,
            [this, menu](const QPoint &at) { menu->popup(m_tree->viewport()->mapToGlobal(at)); });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *item) {
        if (!m_refreshing && kindOf(item) == LayerRow)
            m_collapsed.insert(item->data(NameColumn, Qt::UserRole).toString());
    });
    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
        if (!m_refreshing && kindOf(item) == LayerRow)
            m_collapsed.remove(item->data(NameColumn, Qt::UserRole).toString());
    });
    PanelCensus::wire(
        m_tree, kPanel, QStringLiteral("Layers"), &QTreeWidget::itemChanged, this,
        [this](QTreeWidgetItem *item, int) {
            if (m_refreshing || !m_publication || !m_undo || !item || kindOf(item) != LayerRow)
                return;
            // Everything is read off the row *before* anything is applied: the
            // first setter emits layersChanged, refresh() rebuilds the tree,
            // and `item` is deleted out from under this slot.
            const QString id = item->data(NameColumn, Qt::UserRole).toString();
            const QString name = item->text(NameColumn);
            const bool visible = item->checkState(VisibleColumn) == Qt::Checked;
            const bool locked = item->checkState(LockedColumn) == Qt::Checked;
            const bool printable = item->checkState(PrintableColumn) == Qt::Checked;

            applyThenRefresh([&] {
                m_undo->begin();
                m_publication->setLayerName(id, name);
                m_publication->setLayerVisible(id, visible);
                m_publication->setLayerLocked(id, locked);
                m_publication->setLayerPrintable(id, printable);
                m_undo->commit(QStringLiteral("Layer Properties"));
                m_undo->breakMerge();
            });
        });
}

void LayersPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        connect(m_publication, &Doc::Publication::layersChanged, this, &LayersPanel::refresh);
        connect(m_publication, &Doc::Publication::currentPageChanged, this,
                &LayersPanel::refresh);
        connect(m_publication, &Doc::Publication::editingMasterChanged, this,
                &LayersPanel::refresh);
        // Objects come, go, move between layers and change order with any
        // edit at all; one rebuild per turn of the event loop keeps a drag
        // from rebuilding the tree on every mouse move.
        connect(m_publication, &Doc::Publication::changed, this, &LayersPanel::queueRefresh);
    }
    refresh();
}

void LayersPanel::setCanvas(CanvasView *canvas)
{
    if (m_canvas)
        m_canvas->disconnect(this);
    m_canvas = canvas;
    if (m_canvas) {
        connect(m_canvas, &CanvasView::selectionChanged, this, [this] {
            // Picking on the page is the end of a selection of layers.
            if (!m_refreshing && !m_canvas->selection().isEmpty())
                m_selectedLayers.clear();
            followSelection();
        });
    }
}

void LayersPanel::queueRefresh()
{
    if (m_refreshQueued)
        return;
    m_refreshQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_refreshQueued = false;
        refresh();
    }, Qt::QueuedConnection);
}

void LayersPanel::followSelection()
{
    if (m_refreshing || !m_canvas || !m_publication)
        return;
    const QStringList selection = m_canvas->selection();
    if (selection.isEmpty())
        return;
    // One object is its own row; a whole group is the group's row.
    QString wanted = selection.size() == 1 ? selection.first() : QString();
    RowKind kind = ObjectRow;
    const QString group = m_publication->outermostGroup(selection.first());
    if (!group.isEmpty() && m_publication->objectsInGroup(group).size() == selection.size()) {
        wanted = group;
        kind = GroupRow;
    }
    if (wanted.isEmpty())
        return;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
        if (kindOf(*it) == kind && (*it)->data(NameColumn, Qt::UserRole).toString() == wanted) {
            m_refreshing = true;
            m_tree->setCurrentItem(*it);
            m_refreshing = false;
            return;
        }
    }
}

void LayersPanel::moveLayerToRow(const QString &id, int row)
{
    if (!m_publication || !m_undo)
        return;
    // The tree is front to back and the publication back to front.
    const int to = m_publication->layers().size() - 1 - row;
    m_undo->begin();
    m_publication->moveLayer(id, to);
    m_undo->commit(QStringLiteral("Move Layer"));
    m_undo->breakMerge();
}

QStringList LayersPanel::selectedLayerIds() const
{
    QStringList ids;
    // The tree is front to back, so the bottom of the stack is the last row.
    for (int row = m_tree->topLevelItemCount() - 1; row >= 0; --row) {
        QTreeWidgetItem *item = m_tree->topLevelItem(row);
        if (item->isSelected() && kindOf(item) == LayerRow)
            ids.append(item->data(NameColumn, Qt::UserRole).toString());
    }
    return ids;
}

void LayersPanel::updateFlattenButtons()
{
    const bool live = m_publication && !m_publication->isEditingMaster();
    m_flatten->setEnabled(live && selectedLayerIds().size() >= 2);
    m_flattenAll->setEnabled(live && m_publication->layers().size() >= 2);
}

void LayersPanel::mergeLayers(QStringList ids, QString into, const QString &text)
{
    if (!m_publication || !m_undo)
        return;
    const QVector<Doc::Layer> &layers = m_publication->layers();
    QStringList hidden, locked, unprinted, between;
    int first = -1, last = -1;
    bool anyPrints = false;
    for (int i = 0; i < layers.size(); ++i) {
        const Doc::Layer &l = layers.at(i);
        if (!ids.contains(l.id))
            continue;
        if (first < 0)
            first = i;
        last = i;
        if (!l.visible)
            hidden.append(l.name);
        if (l.locked)
            locked.append(l.name);
        if (!l.printable)
            unprinted.append(l.name);
        anyPrints = anyPrints || l.printable;
    }
    for (int i = first + 1; i < last; ++i) {
        if (!ids.contains(layers.at(i).id))
            between.append(layers.at(i).name);
    }
    if (!anyPrints)
        unprinted.clear();   // the merged layer does not print either

    if (!hidden.isEmpty() || !locked.isEmpty() || !unprinted.isEmpty() || !between.isEmpty()) {
        const auto names = [](const QStringList &l) {
            QStringList bold;
            for (const QString &name : l)
                bold.append(QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped()));
            return bold.join(QStringLiteral(", "));
        };
        QStringList lines;
        if (!hidden.isEmpty())
            lines << QStringLiteral("Hidden: %1. Merged, their objects will show on the page.")
                         .arg(names(hidden));
        if (!locked.isEmpty())
            lines << QStringLiteral("Locked: %1. Each of their objects stays locked; "
                                    "Arrange ▸ Unlock All releases them.")
                         .arg(names(locked));
        if (!unprinted.isEmpty())
            lines << QStringLiteral("Not printed: %1. The merged layer prints, so their "
                                    "objects will print too.")
                         .arg(names(unprinted));
        if (!between.isEmpty())
            lines << QStringLiteral("Between them: %1. It will be behind every merged object.")
                         .arg(names(between));

        QMessageBox box(this);
        box.setObjectName(QStringLiteral("flattenLayersDialog"));
        box.setWindowTitle(text);
        box.setIcon(QMessageBox::Question);
        box.setTextFormat(Qt::RichText);
        box.setText(QStringLiteral("Every object is kept. Before you merge:<ul><li>%1</li></ul>")
                        .arg(lines.join(QStringLiteral("</li><li>"))));
        QPushButton *merge = box.addButton(QStringLiteral("Merge"), QMessageBox::AcceptRole);
        // Leaving the hidden ones out is only an answer when two are left.
        QPushButton *skipHidden = nullptr;
        if (!hidden.isEmpty() && ids.size() - hidden.size() >= 2)
            skipHidden = box.addButton(QStringLiteral("Leave Hidden Layers Out"),
                                       QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(merge);
        box.exec();
        if (box.clickedButton() == skipHidden && skipHidden) {
            QStringList visible;
            for (const Doc::Layer &l : m_publication->layers()) {
                if (ids.contains(l.id) && l.visible)
                    visible.append(l.id);
            }
            ids = visible;
            if (!ids.contains(into))
                into = ids.last();
        } else if (box.clickedButton() != merge) {
            return;
        }
    }

    m_selectedLayers.clear();
    m_undo->begin();
    m_publication->mergeLayers(ids, into);
    m_undo->commit(text);
    m_undo->breakMerge();
}

QString LayersPanel::currentLayerId() const
{
    if (QTreeWidgetItem *item = m_tree->currentItem()) {
        // An object or group row stands under its layer's row.
        while (kindOf(item) != LayerRow && item->parent())
            item = item->parent();
        return item->data(NameColumn, Qt::UserRole).toString();
    }
    return m_publication ? m_publication->currentLayer() : QString();
}

void LayersPanel::applyThenRefresh(const std::function<void()> &body)
{
    m_refreshing = true;
    body();
    m_refreshing = false;
    QMetaObject::invokeMethod(this, [this] { refresh(); }, Qt::QueuedConnection);
}

void LayersPanel::refresh()
{
    if (!m_publication || m_refreshing)
        return;
    m_refreshing = true;

    m_tree->clear();
    const QVector<Doc::Layer> layers = m_publication->layers();
    const QString current = m_publication->currentLayer();
    // Front to back: the top row is the layer on top, which is the only way a
    // layers panel reads correctly.
    for (int i = layers.size() - 1; i >= 0; --i) {
        const Doc::Layer &l = layers.at(i);
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(NameColumn, l.name);
        item->setData(NameColumn, Qt::UserRole, l.id);
        item->setFlags((item->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled)
                       & ~Qt::ItemIsDropEnabled);
        item->setCheckState(VisibleColumn, l.visible ? Qt::Checked : Qt::Unchecked);
        item->setCheckState(LockedColumn, l.locked ? Qt::Checked : Qt::Unchecked);
        item->setCheckState(PrintableColumn, l.printable ? Qt::Checked : Qt::Unchecked);
        item->setData(NameColumn, KindRole, LayerRow);
        if (l.id == current) {
            m_tree->setCurrentItem(item);
            // In bold, so the layer new objects go onto still reads as the
            // current one while an object row under another is selected.
            QFont bold = item->font(NameColumn);
            bold.setBold(true);
            item->setFont(NameColumn, bold);
        }

        // The layer's objects, front to back like the layers, a group as one
        // row with its members under it.
        const QVector<Doc::PageObject> &objects = m_publication->objects();
        QHash<QString, QTreeWidgetItem *> groupRows;
        for (int j = objects.size() - 1; j >= 0; --j) {
            const Doc::PageObject &o = objects.at(j);
            if (o.layerId != l.id && !(o.layerId.isEmpty() && i == 0))
                continue;
            QTreeWidgetItem *parent = item;
            const QString group = m_publication->outermostGroup(o.id);
            if (!group.isEmpty()) {
                QTreeWidgetItem *&row = groupRows[group];
                if (!row) {
                    row = new QTreeWidgetItem(item);
                    const Doc::Group *g = m_publication->group(group);
                    row->setText(NameColumn, g && !g->name.isEmpty() ? g->name
                                                                       : QStringLiteral("Group"));
                    row->setData(NameColumn, Qt::UserRole, group);
                    row->setData(NameColumn, KindRole, GroupRow);
                    row->setFlags(row->flags()
                                  & ~(Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled));
                }
                parent = row;
            }
            auto *child = new QTreeWidgetItem(parent);
            child->setFlags(child->flags() & ~(Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled));
            child->setText(NameColumn, objectLabel(*m_publication, o));
            child->setData(NameColumn, Qt::UserRole, o.id);
            child->setData(NameColumn, KindRole, ObjectRow);
            if (o.hidden)
                child->setDisabled(true);
        }
        item->setExpanded(!m_collapsed.contains(l.id));
    }
    // An object or group row has no toggles, so its label takes the whole
    // width rather than stopping short of three empty columns (JAN-1104).
    // After the loop: a row has to be in the tree before it can span.
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
        if (kindOf(*it) != LayerRow)
            (*it)->setFirstColumnSpanned(true);
    }
    // A master is edited as a page but has no layers of its own, so the panel
    // says so rather than showing an empty tree with live buttons.
    m_tree->setEnabled(!m_publication->isEditingMaster());
    // The authored sentence when there are layers, and why there are none when
    // there are not. It read the second or *nothing at all* — the panel's own
    // tree, the thing a person hovers first, had no hint in the ordinary case
    // (JAN-726).
    m_tree->setToolTip(
            m_publication->isEditingMaster()
                    ? Hints::tipFor(QStringLiteral("Layers"),
                                    {QStringLiteral("a master page has none of its own")})
                    : Hints::tipFor(QStringLiteral("Layers")));

    const QSignalBlocker blockMove(m_moveTo);
    m_moveTo->clear();
    for (int i = layers.size() - 1; i >= 0; --i)
        m_moveTo->addItem(layers.at(i).name, layers.at(i).id);
    m_moveTo->setCurrentIndex(m_moveTo->findData(current));

    m_editAll->setChecked(m_publication->editAllLayers());

    m_refreshing = false;
    followSelection();
    m_refreshing = true;
    // Back to the layers that were selected together, if there were several:
    // making one current rebuilt the tree, and the rebuild selected only it.
    m_selectedLayers.removeIf([&](const QString &id) { return !m_publication->layer(id); });
    if (m_selectedLayers.size() >= 2) {
        QItemSelectionModel *model = m_tree->selectionModel();
        model->clearSelection();
        for (int row = 0; row < m_tree->topLevelItemCount(); ++row) {
            QTreeWidgetItem *item = m_tree->topLevelItem(row);
            if (m_selectedLayers.contains(item->data(NameColumn, Qt::UserRole).toString()))
                item->setSelected(true);
        }
    }
    m_refreshing = false;
    updateFlattenButtons();
}

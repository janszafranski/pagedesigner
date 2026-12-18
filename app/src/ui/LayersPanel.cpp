#include "LayersPanel.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "PanelCensus.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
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

} // namespace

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
    m_tree = new QTreeWidget(this);
    Hints::seat(m_tree, QStringLiteral("Layers"), Hints::tipFor(QStringLiteral("Layers")));
    m_tree->setColumnCount(ColumnCount);
    m_tree->setHeaderLabels({QStringLiteral("Layer"), QStringLiteral("Show"),
                             QStringLiteral("Lock"), QStringLiteral("Print")});
    m_tree->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
    for (int column = VisibleColumn; column < ColumnCount; ++column) {
        m_tree->header()->setSectionResizeMode(column, QHeaderView::Fixed);
        m_tree->header()->resizeSection(column, 34);
    }
    m_tree->setRootIsDecorated(false);
    m_tree->setMinimumHeight(80);
    layout->addWidget(m_tree, 1);

    auto *row = new QWidget(this);
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(2);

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
    button(QStringLiteral("Merge Down"), QStringLiteral("act-merge-down"), [this, act] {
        const QString id = currentLayerId();
        act(QStringLiteral("Merge Layer Down"),
            [this, id] { m_publication->mergeLayerDown(id); });
    });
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
    layout->addWidget(row);

    auto *moveRow = new QWidget(this);
    auto *moveLayout = new QHBoxLayout(moveRow);
    moveLayout->setContentsMargins(0, 0, 0, 0);
    moveLayout->setSpacing(4);
    moveLayout->addWidget(new QLabel(QStringLiteral("Move Objects to Layer"), moveRow));
    m_moveTo = new QComboBox(moveRow);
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

    // The tree is two connections and one control: picking a row makes that
    // layer current, and editing a row in place writes the name and the three
    // toggle columns back. The census counts it once either way.
    PanelCensus::wire(m_tree, kPanel, QStringLiteral("Layers"),
                      &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
                          if (m_refreshing || !m_publication || !item)
                              return;
                          const QString id = item->data(NameColumn, Qt::UserRole).toString();
                          applyThenRefresh([&] { m_publication->setCurrentLayer(id); });
                      });
    PanelCensus::wire(
        m_tree, kPanel, QStringLiteral("Layers"), &QTreeWidget::itemChanged, this,
        [this](QTreeWidgetItem *item, int) {
            if (m_refreshing || !m_publication || !m_undo || !item)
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
    }
    refresh();
}

QString LayersPanel::currentLayerId() const
{
    if (QTreeWidgetItem *item = m_tree->currentItem())
        return item->data(NameColumn, Qt::UserRole).toString();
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
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        item->setCheckState(VisibleColumn, l.visible ? Qt::Checked : Qt::Unchecked);
        item->setCheckState(LockedColumn, l.locked ? Qt::Checked : Qt::Unchecked);
        item->setCheckState(PrintableColumn, l.printable ? Qt::Checked : Qt::Unchecked);
        if (l.id == current)
            m_tree->setCurrentItem(item);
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
}

#include "PagesPanel.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "PanelCensus.h"
#include "Render.h"

#include <QAction>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMetaObject>
#include <QPainter>
#include <QSignalBlocker>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

/** The three sizes the Thumbnail Size drop-down offers (§11.3). */
struct SizeRow
{
    const char *label;
    int width;
};

const SizeRow kSizes[] = {{"Small", 44}, {"Medium", 64}, {"Large", 96}};

/** §11.3's name for this panel, which is also the key its controls are
 *  censused under (JAN-632). */
const QLatin1String kPanel("pages");

} // namespace

PagesPanel::PagesPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:pages"));
    build();
}

void PagesPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    // Named by the census where each strip is connected, below.
    const auto strip = [this](int height) {
        auto *list = new QListWidget(this);
        list->setViewMode(QListView::IconMode);
        list->setFlow(QListView::LeftToRight);
        list->setWrapping(true);
        list->setResizeMode(QListView::Adjust);
        list->setMovement(QListView::Static);
        list->setSpacing(4);
        list->setMinimumHeight(height);
        list->setUniformItemSizes(true);
        return list;
    };

    auto *mastersLabel = new QLabel(QStringLiteral("Masters"), this);
    mastersLabel->setObjectName(QStringLiteral("panel:pages:mastersLabel"));
    m_masters = strip(60);
    m_masters->setSelectionMode(QAbstractItemView::SingleSelection);

    auto *pagesLabel = new QLabel(QStringLiteral("Pages"), this);
    pagesLabel->setObjectName(QStringLiteral("panel:pages:pagesLabel"));
    m_pages = strip(140);
    // Shift-click a range so Assign Master applies to all of them at once —
    // X9's bulk assignment, and the reason this is an extended selection.
    m_pages->setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Dragging reorders (§11.3). The move is applied to the publication rather
    // than to the list: the list is a view of the pages, not the pages.
    m_pages->setMovement(QListView::Snap);
    m_pages->setDragDropMode(QAbstractItemView::InternalMove);
    m_pages->setDefaultDropAction(Qt::MoveAction);
    // Right-click a page for Page Properties — the Python PAGEdesigner's
    // Format ▸ Page Properties…, which is where a page is renamed. The strip is
    // where the name is shown, so it is where the name is edited.
    //
    // `CustomContextMenu` and a menu built here, where this was
    // `ActionsContextMenu` and Qt built one from the widget's own actions
    // (JAN-770). The policy reads as the tidier of the two and cannot carry a
    // hover hint: Qt makes that menu inside `QWidget::event()` and throws it
    // away again, so there is no `QMenu` for anyone to call
    // `setToolTipsVisible(true)` on — and with that flag unset the item's
    // sentence is discarded unread, however carefully it is written. The one
    // right-click menu in this window was therefore the one surface JAN-724's
    // work could not reach even in principle. The action is still the widget's,
    // so the keyboard Menu key and anything else that reads `actions()` behave
    // as they did.
    m_pages->setContextMenuPolicy(Qt::CustomContextMenu);
    auto *properties = new QAction(QStringLiteral("Page Properties…"), m_pages);
    properties->setObjectName(QStringLiteral("panel:pages:pageProperties"));
    properties->setToolTip(Hints::forMenu(QStringLiteral("panel:pages:pageProperties"),
                                          properties->text()));
    connect(properties, &QAction::triggered, this,
            [this] { Q_EMIT pagePropertiesRequested(); });
    m_pages->addAction(properties);
    m_pagesMenu = new QMenu(m_pages);
    m_pagesMenu->setObjectName(QStringLiteral("panel:pages:contextMenu"));
    Hints::showOnHover(m_pagesMenu);
    m_pagesMenu->addAction(properties);
    connect(m_pages, &QListWidget::customContextMenuRequested, this, [this](const QPoint &at) {
        // `popup`, not `exec`: an `exec` is a nested event loop, and under the
        // offscreen platform the suite runs there is nobody to dismiss one.
        m_pagesMenu->popup(m_pages->mapToGlobal(at));
    });

    // The specification's divider between the two strips.
    auto *split = new QSplitter(Qt::Vertical, this);
    auto *mastersHost = new QWidget(split);
    auto *mastersLayout = new QVBoxLayout(mastersHost);
    mastersLayout->setContentsMargins(0, 0, 0, 0);
    mastersLayout->setSpacing(2);
    mastersLayout->addWidget(mastersLabel);
    mastersLayout->addWidget(m_masters, 1);
    auto *pagesHost = new QWidget(split);
    auto *pagesLayout = new QVBoxLayout(pagesHost);
    pagesLayout->setContentsMargins(0, 0, 0, 0);
    pagesLayout->setSpacing(2);
    pagesLayout->addWidget(pagesLabel);
    pagesLayout->addWidget(m_pages, 1);
    split->addWidget(mastersHost);
    split->addWidget(pagesHost);
    split->setSizes({60, 140});
    layout->addWidget(split, 1);

    // --- the buttons, in the order §11.3 lists them ---
    auto *row = new QWidget(this);
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(2);

    // @a label is §11.3's own label, which names the button and is what the
    // census counts it under — see LayersPanel for why there is no second id
    // (JAN-632).
    const auto button = [&](const QString &label, const QString &icon, auto &&handler) {
        auto *b = new QToolButton(row);
        // What it does, from data/control-hints.json. This seated the label
        // itself, so an icon-only button in a 212px panel said nothing on hover
        // but the word already printed nowhere (JAN-726).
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

    button(QStringLiteral("New Page"), QStringLiteral("act-new"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const int at = m_publication->addPage(m_publication->currentPageIndex());
        m_undo->commit(QStringLiteral("Insert Page"));
        m_undo->breakMerge();
        m_publication->setCurrentPageIndex(at);
    });
    button(QStringLiteral("New Master Page"), QStringLiteral("act-new-master"), [this] {
        if (!m_publication || !m_undo)
            return;
        m_undo->begin();
        const QString id = m_publication->addMaster();
        m_undo->commit(QStringLiteral("New Master Page"));
        m_undo->breakMerge();
        Q_EMIT masterEditRequested(id);
    });
    button(QStringLiteral("Duplicate"), QStringLiteral("act-duplicate"), [this] {
        if (!m_publication || !m_undo)
            return;
        if (m_publication->isEditingMaster()) {
            m_undo->begin();
            const QString id =
                m_publication->duplicateMaster(m_publication->editingMaster());
            m_undo->commit(QStringLiteral("Duplicate Master Page"));
            m_undo->breakMerge();
            Q_EMIT masterEditRequested(id);
            return;
        }
        m_undo->begin();
        const int at = m_publication->duplicatePage(m_publication->currentPageIndex());
        m_undo->commit(QStringLiteral("Duplicate Page"));
        m_undo->breakMerge();
        if (at >= 0)
            m_publication->setCurrentPageIndex(at);
    });
    button(QStringLiteral("Delete"), QStringLiteral("act-delete"), [this] {
        if (!m_publication || !m_undo)
            return;
        if (m_publication->isEditingMaster()) {
            const QString id = m_publication->editingMaster();
            m_undo->begin();
            m_publication->removeMaster(id);
            m_undo->commit(QStringLiteral("Delete Master Page"));
            m_undo->breakMerge();
            return;
        }
        const QVector<int> pages = selectedPages();
        m_undo->begin();
        m_publication->removePages(pages);
        m_undo->commit(pages.size() > 1 ? QStringLiteral("Delete Pages")
                                        : QStringLiteral("Delete Page"));
        m_undo->breakMerge();
    });
    button(QStringLiteral("Move Up"), QStringLiteral("act-move-up"), [this] {
        if (!m_publication || !m_undo)
            return;
        const int at = m_publication->currentPageIndex();
        if (at <= 0)
            return;
        m_undo->begin();
        m_publication->movePage(at, at - 1);
        m_undo->commit(QStringLiteral("Move Page"));
        m_undo->breakMerge();
    });
    button(QStringLiteral("Move Down"), QStringLiteral("act-move-down"), [this] {
        if (!m_publication || !m_undo)
            return;
        const int at = m_publication->currentPageIndex();
        if (at >= m_publication->pageCount() - 1)
            return;
        m_undo->begin();
        m_publication->movePage(at, at + 1);
        m_undo->commit(QStringLiteral("Move Page"));
        m_undo->breakMerge();
    });
    button(QStringLiteral("Page Manager"), QStringLiteral("act-page-manager"),
           [this] { Q_EMIT pageManagerRequested(); });
    button(QStringLiteral("Publication Setup"), QStringLiteral("std-publication-setup"),
           [this] { Q_EMIT publicationSetupRequested(); });
    rowLayout->addStretch(1);
    layout->addWidget(row);

    // --- Assign Master, and the thumbnail size ---
    auto *assignRow = new QWidget(this);
    auto *assignLayout = new QHBoxLayout(assignRow);
    assignLayout->setContentsMargins(0, 0, 0, 0);
    assignLayout->setSpacing(4);
    assignLayout->addWidget(new QLabel(QStringLiteral("Assign Master"), assignRow));
    m_assign = new QComboBox(assignRow);
    assignLayout->addWidget(m_assign, 1);
    layout->addWidget(assignRow);

    auto *sizeRow = new QWidget(this);
    auto *sizeLayout = new QHBoxLayout(sizeRow);
    sizeLayout->setContentsMargins(0, 0, 0, 0);
    sizeLayout->setSpacing(4);
    sizeLayout->addWidget(new QLabel(QStringLiteral("Thumbnail Size"), sizeRow));
    m_thumbnailSize = new QComboBox(sizeRow);
    for (const SizeRow &s : kSizes)
        m_thumbnailSize->addItem(QLatin1String(s.label), s.width);
    m_thumbnailSize->setCurrentIndex(1);
    sizeLayout->addWidget(m_thumbnailSize, 1);
    layout->addWidget(sizeRow);

    PanelCensus::wire(m_thumbnailSize, kPanel, QStringLiteral("Thumbnail Size"),
                      &QComboBox::currentIndexChanged, this,
                      [this] { refreshThumbnails(); });

    PanelCensus::wire(m_assign, kPanel, QStringLiteral("Assign Master"), &QComboBox::activated,
                      this, [this](int index) {
                          if (m_refreshing || !m_publication || !m_undo)
                              return;
                          const QString id = m_assign->itemData(index).toString();
                          const QVector<int> pages = selectedPages();
                          m_undo->begin();
                          m_publication->assignMaster(pages, id);
                          m_undo->commit(pages.size() > 1
                                             ? QStringLiteral("Assign Master to Pages")
                                             : QStringLiteral("Assign Master"));
                          m_undo->breakMerge();
                      });

    PanelCensus::wire(m_pages, kPanel, QStringLiteral("Pages"),
                      &QListWidget::currentRowChanged, this, [this](int row) {
                          if (m_refreshing || !m_publication || row < 0)
                              return;
                          applyThenRefresh([this, row] {
                              m_publication->setEditingMaster(QString());
                              m_publication->setCurrentPageIndex(row);
                          });
                      });
    PanelCensus::wire(m_masters, kPanel, QStringLiteral("Masters"),
                      &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
                          if (item)
                              Q_EMIT masterEditRequested(item->data(Qt::UserRole).toString());
                      });
    // Double-clicking a master edits it, so double-clicking a page opens the
    // one window a page has. currentRowChanged has already made it current.
    PanelCensus::wire(m_pages, kPanel, QStringLiteral("Pages"),
                      &QListWidget::itemDoubleClicked, this,
                      [this] { Q_EMIT pagePropertiesRequested(); });

    // The drag put the row somewhere else; move the *page* to match, then let
    // refresh() rebuild the strip from the publication. Both happen *after*
    // the view has finished its own move: rewriting the model from inside
    // rowsMoved is rewriting it while it is still moving rows. The sender is
    // the strip's model rather than the strip, so this one is a plain
    // `connect` — the census has the strip from the two above.
    connect(m_pages->model(), &QAbstractItemModel::rowsMoved, this,
            [this](const QModelIndex &, int from, int, const QModelIndex &, int to) {
                if (m_refreshing || !m_publication || !m_undo)
                    return;
                // Qt's `to` is the row the item is inserted *before*.
                const int target = to > from ? to - 1 : to;
                QMetaObject::invokeMethod(
                    this,
                    [this, from, target] {
                        if (!m_publication || !m_undo)
                            return;
                        m_undo->begin();
                        m_publication->movePage(from, target);
                        m_undo->commit(QStringLiteral("Move Page"));
                        m_undo->breakMerge();
                        refresh();
                    },
                    Qt::QueuedConnection);
            });
}

void PagesPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        connect(m_publication, &Doc::Publication::structureChanged, this,
                &PagesPanel::refresh);
        connect(m_publication, &Doc::Publication::changed, this, [this] {
            // One page changed — the one being edited. A structural change
            // redraws the lot, and that goes through refresh().
            if (m_publication)
                refreshThumbnails(m_publication->currentPageIndex());
        });
        connect(m_publication, &Doc::Publication::editingMasterChanged, this,
                &PagesPanel::refresh);
    }
    refresh();
}

QString PagesPanel::pageLabel(int index) const
{
    if (!m_publication)
        return {};
    // The number, and the master's letter badged after it — the strip has to
    // say which master a page is on without being asked.
    QString badge;
    if (const Doc::Master *m = m_publication->master(m_publication->page(index).masterId()))
        badge = m->name.right(1);
    const QString number = m_publication->pageNumberText(index);
    return badge.isEmpty() ? number
                           : QStringLiteral("%1 \u00B7 %2").arg(number, badge);
}

QString PagesPanel::pageTooltip(int index) const
{
    if (!m_publication || index < 0 || index >= m_publication->pageCount())
        return {};
    const Doc::Page &page = m_publication->page(index);
    return page.masterIds.size() > 1
               ? QStringLiteral("%1 — %2 masters")
                     .arg(page.title)
                     .arg(page.masterIds.size())
               : page.title;
}

QSize PagesPanel::thumbnailSize() const
{
    const int width = m_thumbnailSize ? m_thumbnailSize->currentData().toInt() : 64;
    if (!m_publication)
        return QSize(width, width * 4 / 3);
    const Doc::PageSetup s = m_publication->setup();
    if (s.width <= 0 || s.height <= 0)
        return QSize(width, width * 4 / 3);
    return QSize(width, qMax(16, int(qRound(width * s.height / s.width))));
}

QVector<int> PagesPanel::selectedPages() const
{
    QVector<int> out;
    if (!m_pages || !m_publication)
        return out;
    for (QListWidgetItem *item : m_pages->selectedItems())
        out.append(m_pages->row(item));
    if (out.isEmpty())
        out.append(m_publication->currentPageIndex());
    std::sort(out.begin(), out.end());
    return out;
}

QString PagesPanel::selectedMaster() const
{
    if (m_masters) {
        if (QListWidgetItem *item = m_masters->currentItem())
            return item->data(Qt::UserRole).toString();
    }
    if (!m_publication)
        return {};
    const Doc::Master *m = m_publication->masterForPage(m_publication->currentPageIndex());
    return m ? m->id : QString();
}

void PagesPanel::applyThenRefresh(const std::function<void()> &body)
{
    m_refreshing = true;
    body();
    m_refreshing = false;
    QMetaObject::invokeMethod(this, [this] { refresh(); }, Qt::QueuedConnection);
}

void PagesPanel::refresh()
{
    if (!m_publication || m_refreshing)
        return;
    m_refreshing = true;

    const QSize size = thumbnailSize();
    m_masters->setIconSize(size);
    m_pages->setIconSize(size);
    m_masters->setGridSize(size + QSize(12, 22));
    m_pages->setGridSize(size + QSize(12, 22));

    const QString editing = m_publication->editingMaster();

    m_masters->clear();
    for (const Doc::Master &m : m_publication->masters()) {
        auto *item = new QListWidgetItem(m.name, m_masters);
        item->setData(Qt::UserRole, m.id);
        item->setIcon(QIcon(QPixmap::fromImage(
            Render::masterThumbnail(m_publication, m.id, size))));
        item->setToolTip(QStringLiteral("%1 — double-click to edit it").arg(m.name));
        if (m.id == editing)
            m_masters->setCurrentItem(item);
    }

    const QVector<int> wasSelected = selectedPages();

    // Rebuild the strip only when the pages themselves changed. Flipping to
    // the next page of a hundred-page publication must not redraw a hundred
    // thumbnails; it changes which row is current and nothing else.
    QStringList ids;
    for (int i = 0; i < m_publication->pageCount(); ++i)
        ids.append(m_publication->page(i).id);
    const bool samePages = ids == m_pageIds && m_pages->count() == ids.size();
    m_pageIds = ids;

    if (samePages) {
        for (int i = 0; i < m_pages->count(); ++i) {
            m_pages->item(i)->setText(pageLabel(i));
            // Renaming a page changes no page id, so this is the branch a
            // rename comes down: the name lives in the tooltip and it has to
            // follow here too, not only in the rebuild below.
            m_pages->item(i)->setToolTip(pageTooltip(i));
        }
        if (editing.isEmpty())
            m_pages->setCurrentRow(m_publication->currentPageIndex());
        const QSignalBlocker blockAssign(m_assign);
        m_assign->clear();
        m_assign->addItem(QStringLiteral("None"), QString());
        for (const Doc::Master &m : m_publication->masters())
            m_assign->addItem(m.name, m.id);
        const Doc::Master *onPage =
            m_publication->masterForPage(m_publication->currentPageIndex());
        m_assign->setCurrentIndex(m_assign->findData(onPage ? onPage->id : QString()));
        m_refreshing = false;
        return;
    }

    m_pages->clear();
    for (int i = 0; i < m_publication->pageCount(); ++i) {
        const Doc::Page &page = m_publication->page(i);
        auto *item = new QListWidgetItem(pageLabel(i), m_pages);
        item->setData(Qt::UserRole, page.id);
        item->setIcon(QIcon(QPixmap::fromImage(Render::thumbnail(m_publication, i, size))));
        item->setToolTip(pageTooltip(i));
    }
    if (editing.isEmpty()) {
        m_pages->setCurrentRow(m_publication->currentPageIndex());
        for (int index : wasSelected) {
            if (index >= 0 && index < m_pages->count())
                m_pages->item(index)->setSelected(true);
        }
    }

    const QSignalBlocker block(m_assign);
    m_assign->clear();
    m_assign->addItem(QStringLiteral("None"), QString());
    for (const Doc::Master &m : m_publication->masters())
        m_assign->addItem(m.name, m.id);
    const Doc::Master *current =
        m_publication->masterForPage(m_publication->currentPageIndex());
    m_assign->setCurrentIndex(m_assign->findData(current ? current->id : QString()));

    m_refreshing = false;
}

void PagesPanel::refreshThumbnails(int only)
{
    if (!m_publication || m_refreshing)
        return;
    m_refreshing = true;
    const QSize size = thumbnailSize();
    m_masters->setIconSize(size);
    m_pages->setIconSize(size);
    m_masters->setGridSize(size + QSize(12, 22));
    m_pages->setGridSize(size + QSize(12, 22));

    if (only >= 0) {
        // Editing a master changes every page that uses it, so there is no
        // one page to redraw and the lot goes.
        if (m_publication->isEditingMaster()) {
            only = -1;
        } else if (only < m_pages->count() && only < m_publication->pageCount()) {
            m_pages->item(only)->setIcon(
                QIcon(QPixmap::fromImage(Render::thumbnail(m_publication, only, size))));
            m_refreshing = false;
            return;
        }
    }

    for (int i = 0; i < m_pages->count() && i < m_publication->pageCount(); ++i) {
        m_pages->item(i)->setIcon(
            QIcon(QPixmap::fromImage(Render::thumbnail(m_publication, i, size))));
    }
    for (int i = 0; i < m_masters->count(); ++i) {
        const QString id = m_masters->item(i)->data(Qt::UserRole).toString();
        m_masters->item(i)->setIcon(
            QIcon(QPixmap::fromImage(Render::masterThumbnail(m_publication, id, size))));
    }
    m_refreshing = false;
}

#include "AssetPanels.h"

#include "../IconLoader.h"
#include "../Tokens.h"
#include "../UiSpec.h"
#include "../asset/Templates.h"
#include "../doc/UndoStack.h"

#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QResizeEvent>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

/** The specified width of a rail panel, or a sensible one if the
 *  specification has lost it. */
int railWidth(const QString &name)
{
    if (const UiSpec::RailPanel *panel = UiSpec::railPanel(name))
        if (panel->defaultWidth > 0)
            return panel->defaultWidth;
    return 420;
}

QToolButton *iconButton(QWidget *parent, const QString &icon, const QString &tip)
{
    auto *b = new QToolButton(parent);
    b->setToolTip(tip);
    b->setIcon(Icons::icon(icon));
    const int side = Tokens::px(QStringLiteral("btn"), 26);
    b->setFixedSize(side, side);
    return b;
}

/** A button with words on it, for the ones whose label is the point — "Add to
 *  This Publication" is not an icon anybody would recognise. */
QToolButton *wordButton(QWidget *parent, const QString &icon, const QString &label)
{
    auto *b = new QToolButton(parent);
    b->setText(label);
    b->setToolTip(label);
    b->setIcon(Icons::icon(icon));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return b;
}

constexpr int kSmallCell = 48;
constexpr int kMediumCell = 72; // §11.3's "72px cells"
constexpr int kLargeCell = 112;

} // namespace

// ============================================================== RailOverlay

RailOverlay::RailOverlay(QWidget *over, const QString &name, QWidget *content)
    : QFrame(over)
    , m_name(name)
    , m_over(over)
    , m_content(content)
{
    setObjectName(QStringLiteral("railOverlay:%1").arg(name));
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *header = new QWidget(this);
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(6, 4, 4, 4);
    headerLayout->setSpacing(4);
    auto *title = new QLabel(name, header);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);

    m_pin = iconButton(header, QStringLiteral("act-pin"),
                       QStringLiteral("Pin — keep this open after inserting"));
    m_pin->setCheckable(true);
    m_pin->setObjectName(QStringLiteral("railPin:%1").arg(name));
    headerLayout->addWidget(m_pin);

    auto *close = iconButton(header, QStringLiteral("act-close"), QStringLiteral("Close"));
    close->setObjectName(QStringLiteral("railClose:%1").arg(name));
    connect(close, &QToolButton::clicked, this, &QWidget::hide);
    headerLayout->addWidget(close);

    layout->addWidget(header);
    content->setParent(this);
    layout->addWidget(content, 1);

    // The overlay follows whatever it covers: a resize of the window must not
    // leave a browser hanging off the edge of the canvas.
    m_over->installEventFilter(this);
    hide();
}

bool RailOverlay::isPinned() const
{
    return m_pin->isChecked();
}

void RailOverlay::setPinned(bool pinned)
{
    m_pin->setChecked(pinned);
}

void RailOverlay::reveal()
{
    layOut();
    show();
    raise();
}

void RailOverlay::usedOnce()
{
    // Unpinned, a browser closes once it has been used: you asked for one logo
    // and now want the page back. Pinned, it stays, which is what you want
    // when you are placing twenty.
    if (!isPinned())
        hide();
}

bool RailOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_over && event->type() == QEvent::Resize && isVisible())
        layOut();
    return QFrame::eventFilter(watched, event);
}

void RailOverlay::layOut()
{
    if (!m_over)
        return;
    const int width = qMin(railWidth(m_name), qMax(220, m_over->width() - 120));
    setGeometry(m_over->width() - width, 0, width, m_over->height());
}

// ============================================================== AssetsPanel

AssetsPanel::AssetsPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:assets"));

    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(4);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("assetSearch"));
    m_search->setPlaceholderText(QStringLiteral("Search assets"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("assetCategories"));
    m_tree->setHeaderHidden(true);
    m_tree->setMaximumHeight(150);
    for (Asset::Category category : Asset::categories()) {
        auto *item = new QTreeWidgetItem(m_tree, {Asset::categoryName(category)});
        item->setData(0, Qt::UserRole, Asset::categoryToken(category));
    }
    layout->addWidget(m_tree);

    auto *filters = new QHBoxLayout;
    m_pack = new QComboBox(this);
    m_pack->setObjectName(QStringLiteral("assetPack"));
    m_pack->setToolTip(QStringLiteral("Pack"));
    filters->addWidget(m_pack, 1);
    m_cellSize = new QComboBox(this);
    m_cellSize->setObjectName(QStringLiteral("assetCellSize"));
    m_cellSize->setToolTip(QStringLiteral("Cell Size"));
    m_cellSize->addItems({QStringLiteral("Small"), QStringLiteral("Medium"),
                          QStringLiteral("Large")});
    m_cellSize->setCurrentIndex(1);
    filters->addWidget(m_cellSize);
    layout->addLayout(filters);

    m_grid = new QListWidget(this);
    m_grid->setObjectName(QStringLiteral("assetGrid"));
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    // Dragging onto the page is what parity K asks for; the canvas reads the
    // key off the MIME data the list provides.
    m_grid->setDragEnabled(true);
    layout->addWidget(m_grid, 1);

    m_caption = new QLabel(this);
    m_caption->setObjectName(QStringLiteral("assetCaption"));
    m_caption->setWordWrap(true);
    m_caption->setMinimumHeight(32);
    layout->addWidget(m_caption);

    m_insert = wordButton(this, QStringLiteral("act-insert"), QStringLiteral("Insert"));
    m_insert->setObjectName(QStringLiteral("assetInsert"));
    layout->addWidget(m_insert);

    auto *mine = wordButton(this, QStringLiteral("act-add-to-my-designs"),
                            QStringLiteral("Add to My Designs"));
    mine->setObjectName(QStringLiteral("assetAddToMyDesigns"));
    layout->addWidget(mine);

    auto *theirs = wordButton(this, QStringLiteral("act-add-to-publication"),
                              QStringLiteral("Add to This Publication"));
    theirs->setObjectName(QStringLiteral("assetAddToPublication"));
    layout->addWidget(theirs);

    // AI Image — the Python app puts this button on its Assets panel
    // (docs/CARRY-OVER.md §1), and it is the second way into the one
    // generator Insert ▸ Picture ▸ Create with AI… also reaches. It wears the
    // picture tool's icon rather than one of its own: this is a `wordButton`,
    // where the words are the point, and the icon set is a closed table
    // (docs/ICONS.md) that a feature port is not the occasion to grow.
    auto *ai = wordButton(this, QStringLiteral("tool-picture"),
                          QStringLiteral("AI image…"));
    ai->setObjectName(QStringLiteral("assetAiImage"));
    ai->setToolTip(QStringLiteral("Describe a picture and have one made. Free, no "
                                 "account — it needs the internet."));
    layout->addWidget(ai);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        const QTreeWidgetItem *item = m_tree->currentItem();
        if (!item)
            return;
        bool ok = false;
        const Asset::Category chosen =
            Asset::categoryFromToken(item->data(0, Qt::UserRole).toString(), &ok);
        if (ok) {
            m_category = chosen;
            // A category change clears the search: the tree and the search box
            // are two ways of narrowing the same grid, and leaving both on
            // would show an empty grid and look broken.
            if (!m_search->text().isEmpty()) {
                const QSignalBlocker block(m_search);
                m_search->clear();
            }
            fillPacks();
            fillGrid();
        }
    });
    connect(m_search, &QLineEdit::textChanged, this, [this] { fillGrid(); });
    connect(m_pack, &QComboBox::currentIndexChanged, this, [this] { fillGrid(); });
    connect(m_cellSize, &QComboBox::currentIndexChanged, this, [this] { fillGrid(); });
    connect(m_grid, &QListWidget::currentItemChanged, this, [this] {
        const Asset::Item item = currentItem();
        if (item.isNull()) {
            m_caption->clear();
            m_insert->setEnabled(false);
            return;
        }
        const bool style = item.category == Asset::Category::Styles;
        m_caption->setText(style && m_selection.isEmpty()
                               ? QStringLiteral("%1 — select an object to apply it to")
                                     .arg(item.name)
                               : QStringLiteral("%1 · %2").arg(item.name, item.pack));
        m_insert->setEnabled(!style || !m_selection.isEmpty());
        m_insert->setText(style ? QStringLiteral("Apply") : QStringLiteral("Insert"));
    });
    connect(m_grid, &QListWidget::itemDoubleClicked, this, [this] { insertCurrent(); });
    connect(m_insert, &QToolButton::clicked, this, [this] { insertCurrent(); });
    connect(mine, &QToolButton::clicked, this, &AssetsPanel::addToMyDesignsRequested);
    connect(theirs, &QToolButton::clicked, this, &AssetsPanel::addToPublicationRequested);
    connect(ai, &QToolButton::clicked, this, &AssetsPanel::aiImageRequested);

    showCategory(Asset::Category::Graphics);
}

void AssetsPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    m_publication = publication;
    m_undo = undo;
    refresh();
}

void AssetsPanel::setSelection(const QStringList &ids)
{
    m_selection = ids;
    // Only the caption and the Insert button depend on it, and only for a
    // Styles asset — so this does not rebuild the grid, which would make
    // clicking on the page flicker a hundred thumbnails.
    if (m_grid->currentItem())
        Q_EMIT m_grid->currentItemChanged(m_grid->currentItem(), m_grid->currentItem());
}

void AssetsPanel::showCategory(Asset::Category category)
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_tree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toString() == Asset::categoryToken(category)) {
            m_tree->setCurrentItem(item);
            return;
        }
    }
}

int AssetsPanel::shownCount() const
{
    return m_grid->count();
}

Asset::Item AssetsPanel::currentItem() const
{
    const QListWidgetItem *item = m_grid->currentItem();
    if (!item)
        return {};
    const QString key = item->data(Qt::UserRole).toString();
    if (Asset::isPublicationDesign(key)) {
        for (const Asset::Item &one : Asset::publicationDesigns(m_publication)) {
            if (one.key == key)
                return one;
        }
        return {};
    }
    return Asset::item(key);
}

QStringList AssetsPanel::insertCurrent()
{
    const Asset::Item item = currentItem();
    if (item.isNull() || !m_publication || !m_undo)
        return {};
    if (item.category == Asset::Category::Styles && m_selection.isEmpty())
        return {};

    // The middle of the margins, because a browser cannot know where the
    // pointer was and the middle of the page is where a dropped thing goes
    // when nobody said otherwise.
    const QRectF margins = m_publication->setup().marginRect();
    const Asset::Design design = Asset::design(item, m_publication);
    const QPointF at = margins.center() - QPointF(design.box.width(), design.box.height()) / 2.0;

    m_undo->begin();
    const QStringList ids = Asset::insert(m_publication, item, at, m_selection);
    if (ids.isEmpty()) {
        m_undo->abandon();
        return {};
    }
    m_undo->commit(item.category == Asset::Category::Styles
                       ? QStringLiteral("Apply Style")
                       : QStringLiteral("Insert Asset"));
    m_undo->breakMerge();
    Q_EMIT inserted(ids);
    return ids;
}

void AssetsPanel::refresh()
{
    fillPacks();
    fillGrid();
}

void AssetsPanel::fillPacks()
{
    const QString was = m_pack->currentText();
    const QSignalBlocker block(m_pack);
    m_pack->clear();
    m_pack->addItem(QStringLiteral("All Packs"));
    QStringList packs;
    for (const Asset::Item &item : Asset::items(m_category)) {
        if (!item.pack.isEmpty() && !packs.contains(item.pack))
            packs.append(item.pack);
    }
    m_pack->addItems(packs);
    const int index = m_pack->findText(was);
    m_pack->setCurrentIndex(index >= 0 ? index : 0);
}

void AssetsPanel::fillGrid()
{
    const int cell = m_cellSize->currentIndex() == 0
        ? kSmallCell
        : (m_cellSize->currentIndex() == 2 ? kLargeCell : kMediumCell);
    m_grid->setIconSize(QSize(cell, cell));
    m_grid->setGridSize(QSize(cell + 18, cell + 30));

    const QString search = m_search->text().trimmed();
    QVector<Asset::Item> items = search.isEmpty() ? Asset::items(m_category)
                                                  : Asset::search(search);
    if (m_category == Asset::Category::MyDesigns && search.isEmpty())
        items += Asset::publicationDesigns(m_publication);

    const QString pack = m_pack->currentIndex() > 0 ? m_pack->currentText() : QString();

    const QString was = m_grid->currentItem()
        ? m_grid->currentItem()->data(Qt::UserRole).toString()
        : QString();
    m_grid->clear();
    for (const Asset::Item &item : items) {
        if (!pack.isEmpty() && item.pack != pack)
            continue;
        auto *cellItem = new QListWidgetItem(item.name, m_grid);
        cellItem->setData(Qt::UserRole, item.key);
        cellItem->setToolTip(QStringLiteral("%1 · %2 · %3")
                                 .arg(item.name, item.pack,
                                      Asset::categoryName(item.category)));
        const QImage thumbnail = Asset::isPublicationDesign(item.key)
            ? Asset::preview(Asset::design(item, m_publication), QSize(cell, cell), false)
            : Asset::thumbnail(item, QSize(cell, cell));
        if (!thumbnail.isNull())
            cellItem->setIcon(QIcon(QPixmap::fromImage(thumbnail)));
        if (item.key == was)
            m_grid->setCurrentItem(cellItem);
    }
    if (!m_grid->currentItem() && m_grid->count() > 0)
        m_grid->setCurrentRow(0);
    if (m_grid->count() == 0) {
        m_caption->setText(search.isEmpty()
                               ? QStringLiteral("Nothing in %1 yet.")
                                     .arg(Asset::categoryName(m_category))
                               : QStringLiteral("Nothing matches “%1”.").arg(search));
        m_insert->setEnabled(false);
    }
}

// ============================================================= GalleryPanel

GalleryPanel::GalleryPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:gallery"));

    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(4);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("gallerySearch"));
    m_search->setPlaceholderText(QStringLiteral("Search the gallery"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("galleryCategories"));
    m_tree->setHeaderHidden(true);
    m_tree->setMaximumHeight(110);
    for (Asset::GalleryCategory category : Asset::galleryCategories()) {
        auto *item = new QTreeWidgetItem(m_tree, {Asset::galleryCategoryName(category)});
        item->setData(0, Qt::UserRole, Asset::galleryCategoryToken(category));
    }
    layout->addWidget(m_tree);

    m_grid = new QListWidget(this);
    m_grid->setObjectName(QStringLiteral("galleryGrid"));
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setUniformItemSizes(true);
    m_grid->setIconSize(QSize(kMediumCell, kMediumCell));
    m_grid->setGridSize(QSize(kMediumCell + 28, kMediumCell + 30));
    m_grid->setDragEnabled(true);
    layout->addWidget(m_grid, 1);

    m_insert = wordButton(this, QStringLiteral("act-insert"), QStringLiteral("Insert"));
    m_insert->setObjectName(QStringLiteral("galleryInsert"));
    layout->addWidget(m_insert);

    auto *own = wordButton(this, QStringLiteral("act-add-your-own"),
                           QStringLiteral("Add Your Own"));
    own->setObjectName(QStringLiteral("galleryAddYourOwn"));
    layout->addWidget(own);

    m_delete = wordButton(this, QStringLiteral("act-delete"), QStringLiteral("Delete"));
    m_delete->setObjectName(QStringLiteral("galleryDelete"));
    layout->addWidget(m_delete);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] {
        const QTreeWidgetItem *item = m_tree->currentItem();
        if (!item)
            return;
        const QString token = item->data(0, Qt::UserRole).toString();
        for (Asset::GalleryCategory category : Asset::galleryCategories()) {
            if (Asset::galleryCategoryToken(category) == token)
                m_category = category;
        }
        if (!m_search->text().isEmpty()) {
            const QSignalBlocker block(m_search);
            m_search->clear();
        }
        fillGrid();
    });
    connect(m_search, &QLineEdit::textChanged, this, [this] { fillGrid(); });
    connect(m_grid, &QListWidget::currentItemChanged, this, [this] {
        const Asset::GalleryItem item = currentItem();
        m_insert->setEnabled(!item.isNull());
        // Only the user's own can be deleted: a generated design is not the
        // user's to remove and would be back next time anyway.
        m_delete->setEnabled(!item.isNull()
                             && item.category == Asset::GalleryCategory::MyDesigns);
    });
    connect(m_grid, &QListWidget::itemDoubleClicked, this, [this] { insertCurrent(); });
    connect(m_insert, &QToolButton::clicked, this, [this] { insertCurrent(); });
    connect(own, &QToolButton::clicked, this, &GalleryPanel::addYourOwnRequested);
    connect(m_delete, &QToolButton::clicked, this, [this] {
        const Asset::GalleryItem item = currentItem();
        if (item.isNull() || item.category != Asset::GalleryCategory::MyDesigns)
            return;
        Asset::removeFromGallery(item.key);
        fillGrid();
    });

    showCategory(Asset::GalleryCategory::Logos);
}

void GalleryPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    m_publication = publication;
    m_undo = undo;
}

void GalleryPanel::showCategory(Asset::GalleryCategory category)
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_tree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toString()
            == Asset::galleryCategoryToken(category)) {
            m_tree->setCurrentItem(item);
            return;
        }
    }
}

int GalleryPanel::shownCount() const
{
    return m_grid->count();
}

Asset::GalleryItem GalleryPanel::currentItem() const
{
    const QListWidgetItem *item = m_grid->currentItem();
    return item ? Asset::galleryItem(item->data(Qt::UserRole).toString())
                : Asset::GalleryItem();
}

QStringList GalleryPanel::insertCurrent()
{
    const Asset::GalleryItem item = currentItem();
    if (item.isNull() || !m_publication || !m_undo)
        return {};
    const Asset::Design design = Asset::galleryDesign(item);
    const QRectF margins = m_publication->setup().marginRect();
    const QPointF at = margins.center() - QPointF(design.box.width(), design.box.height()) / 2.0;

    m_undo->begin();
    const QStringList ids = Asset::insertGalleryItem(m_publication, item, at);
    if (ids.isEmpty()) {
        m_undo->abandon();
        return {};
    }
    m_undo->commit(QStringLiteral("Insert Gallery Item"));
    m_undo->breakMerge();
    Q_EMIT inserted(ids);
    return ids;
}

void GalleryPanel::refresh()
{
    fillGrid();
}

void GalleryPanel::fillGrid()
{
    const QString search = m_search->text().trimmed();
    const QVector<Asset::GalleryItem> items =
        search.isEmpty() ? Asset::galleryItems(m_category) : Asset::searchGallery(search);

    m_grid->clear();
    for (const Asset::GalleryItem &item : items) {
        auto *cellItem = new QListWidgetItem(item.name, m_grid);
        cellItem->setData(Qt::UserRole, item.key);
        cellItem->setToolTip(item.name);
        const QImage thumbnail =
            Asset::galleryThumbnail(item, QSize(kMediumCell, kMediumCell));
        if (!thumbnail.isNull())
            cellItem->setIcon(QIcon(QPixmap::fromImage(thumbnail)));
    }
    if (m_grid->count() > 0)
        m_grid->setCurrentRow(0);
    else
        m_insert->setEnabled(false);
}

// ============================================================== HowToPanel

HowToPanel::HowToPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:how-to"));

    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(4);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("howToSearch"));
    m_search->setPlaceholderText(QStringLiteral("What are you trying to do?"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("howToTopics"));
    m_tree->setHeaderHidden(true);
    layout->addWidget(m_tree, 1);

    m_steps = new QLabel(this);
    m_steps->setObjectName(QStringLiteral("howToSteps"));
    m_steps->setWordWrap(true);
    m_steps->setTextFormat(Qt::RichText);
    m_steps->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_steps->setMinimumHeight(140);
    layout->addWidget(m_steps, 1);

    m_doIt = wordButton(this, QStringLiteral("act-do-it"), QStringLiteral("Do It"));
    m_doIt->setObjectName(QStringLiteral("howToDoIt"));
    layout->addWidget(m_doIt);

    auto *guide = wordButton(this, QStringLiteral("act-open-user-guide"),
                             QStringLiteral("Open User Guide"));
    guide->setObjectName(QStringLiteral("howToOpenUserGuide"));
    layout->addWidget(guide);

    connect(m_search, &QLineEdit::textChanged, this, [this] { fillTree(); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { showCurrent(); });
    connect(m_doIt, &QToolButton::clicked, this, [this] {
        const Asset::HowToTopic topic = currentTopic();
        if (!topic.action.isEmpty())
            Q_EMIT runRequested(topic.action);
    });
    connect(guide, &QToolButton::clicked, this, &HowToPanel::openUserGuideRequested);

    fillTree();
}

void HowToPanel::setLiveActions(const QStringList &ids)
{
    m_live = ids;
    showCurrent();
}

void HowToPanel::showTopic(const QString &id)
{
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        QTreeWidgetItem *group = m_tree->topLevelItem(g);
        for (int t = 0; t < group->childCount(); ++t) {
            if (group->child(t)->data(0, Qt::UserRole).toString() == id) {
                group->setExpanded(true);
                m_tree->setCurrentItem(group->child(t));
                return;
            }
        }
    }
}

Asset::HowToTopic HowToPanel::currentTopic() const
{
    return Asset::howToTopic(m_current);
}

QString HowToPanel::shownSteps() const
{
    return m_steps->text();
}

int HowToPanel::shownCount() const
{
    int topics = 0;
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g)
        topics += m_tree->topLevelItem(g)->childCount();
    return topics;
}

void HowToPanel::fillTree()
{
    const QString search = m_search->text().trimmed();
    m_tree->clear();

    const auto add = [this](QTreeWidgetItem *under, const Asset::HowToTopic &topic) {
        auto *item = new QTreeWidgetItem(under, {topic.title});
        item->setData(0, Qt::UserRole, topic.id);
    };

    if (search.isEmpty()) {
        for (const QString &group : Asset::howToGroups()) {
            auto *node = new QTreeWidgetItem(m_tree, {group});
            for (const Asset::HowToTopic &topic : Asset::howToTopicsIn(group))
                add(node, topic);
            node->setExpanded(true);
        }
    } else {
        // Searching flattens the tree: a person who typed "lorem" wants the
        // one topic, not the group it happens to live in.
        auto *node = new QTreeWidgetItem(m_tree, {QStringLiteral("Matches")});
        for (const Asset::HowToTopic &topic : Asset::searchHowTo(search))
            add(node, topic);
        node->setExpanded(true);
    }

    // The first topic, so the panel is never showing nothing.
    for (int g = 0; g < m_tree->topLevelItemCount(); ++g) {
        if (m_tree->topLevelItem(g)->childCount() > 0) {
            m_tree->setCurrentItem(m_tree->topLevelItem(g)->child(0));
            return;
        }
    }
    m_current.clear();
    m_steps->setText(search.isEmpty()
                         ? QString()
                         : QStringLiteral("<i>Nothing matches “%1”.</i>").arg(search));
    m_doIt->setEnabled(false);
}

void HowToPanel::showCurrent()
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    m_current = item ? item->data(0, Qt::UserRole).toString() : QString();
    const Asset::HowToTopic topic = currentTopic();
    if (topic.isNull()) {
        m_doIt->setEnabled(false);
        return;
    }

    QString html = QStringLiteral("<b>%1</b><ol>").arg(topic.title.toHtmlEscaped());
    for (const QString &step : topic.steps)
        html += QStringLiteral("<li>%1</li>").arg(step.toHtmlEscaped());
    html += QStringLiteral("</ol>");
    m_steps->setText(html);

    // Do It runs the command the topic is about. A topic whose command this
    // build has not wired says which phase owns it rather than doing nothing,
    // which is the same rule the menus follow.
    const bool live = !topic.action.isEmpty() && m_live.contains(topic.action);
    m_doIt->setEnabled(live);
    m_doIt->setToolTip(topic.action.isEmpty()
                           ? QStringLiteral("This one is something to read rather than a "
                                            "command.")
                           : (live ? QStringLiteral("Do it: %1").arg(topic.action)
                                   : QStringLiteral("%1 is not available in this build.")
                                         .arg(topic.action)));
}

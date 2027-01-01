#include "AssetPanels.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../UiSpec.h"
#include "../asset/Packs.h"
#include "../asset/Templates.h"
#include "../doc/UndoStack.h"
#include "ElidingLabel.h"
#include "PanelCensus.h"
#include "TemplateList.h"
#include "../app/DesktopTheme.h"
#include "AssetDrag.h"

#include <QApplication>
#include <QCheckBox>
#include <QSvgRenderer>
#include <QPainter>
#include <QSettings>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QIcon>
#include <QListWidget>
#include <QMimeData>
#include <QPixmap>
#include <QResizeEvent>
#include <QScreen>
#include <QStyle>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

namespace {

/** A button with words on it, for the ones whose label is the point — "Add to
 *  This Publication" is not an icon anybody would recognise. */
QToolButton *wordButton(QWidget *parent, const QString &icon, const QString &label)
{
    auto *b = new QToolButton(parent);
    b->setText(label);
    Hints::seat(b, label, Hints::tipFor(label));
    b->setIcon(Icons::icon(icon));
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    return b;
}

/** A grid whose dragged cell carries its key under @a mime (JAN-1159).
 *
 *  `QListWidget` on its own drags `application/x-qabstractitemmodeldatalist`,
 *  which is the list's private business: the canvas could never tell a logo
 *  from anything else, so a drag onto the page did nothing at all. It is a
 *  copy, never a move — a cell dragged out must still be in the grid after.
 *
 *  Static movement is set here, before drag is switched on, and must not be
 *  set again after: `QListView::setMovement(Static)` quietly calls
 *  `setDragEnabled(false)`, which is how a drag onto the page did nothing on
 *  the real desktop while every test that built its own drag data passed.
 */
class KeyGrid final : public QListWidget
{
public:
    KeyGrid(const char *mime, QWidget *parent)
        : QListWidget(parent), m_mime(QString::fromLatin1(mime))
    {
        setViewMode(QListView::IconMode);
        setMovement(QListView::Static);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
    }

protected:
    QStringList mimeTypes() const override { return {m_mime}; }
    QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override
    {
        if (items.isEmpty())
            return nullptr;
        auto *data = new QMimeData;
        data->setData(m_mime, items.first()->data(Qt::UserRole).toString().toUtf8());
        return data;
    }
    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction; }

private:
    QString m_mime;
};

/** What an Insert with nothing to insert into says (JAN-1159). */
const QString kNoDocument =
    QStringLiteral("Open or start a publication first, then insert it.");

const QLatin1String kAssets("assets");
const QLatin1String kGallery("gallery");
const QLatin1String kHowTo("how-to");
const QLatin1String kTemplates("templates");

constexpr int kSmallCell = 48;
constexpr int kMediumCell = 72; // §11.3's "72px cells"
constexpr int kLargeCell = 112;

/** How long the Assets search box waits before rebuilding the grid.
 *
 *  Long enough that a word typed at speed is one rebuild rather than one per
 *  character, short enough that a pause reads as an answer and not as a wait.
 *  JAN-541: with Jan's packs attached a match of a few hundred assets is
 *  hundreds of thumbnails redrawn on the GUI thread, and it stuttered under
 *  his fingers. */
constexpr int kSearchDelayMs = 150;

/** Set on a grid cell once its thumbnail has been asked for, so that coming
 *  back past it costs a rect test and nothing else. */
constexpr int kDrawnRole = Qt::UserRole + 1;

/** The tree's row for Assets ▸ Online (JAN-1097). Not an `Asset::Category`:
 *  nothing in it is on this computer until it is placed. */
const QLatin1String kOnlineToken("online");
const QLatin1String kOnlineKey("online:");

/** A thumbnail's bytes as a picture — a JPEG from Openverse, an SVG from
 *  Iconify — fitted into @a box. */
QImage thumbnailFrom(const QByteArray &bytes, const QSize &box)
{
    QImage image;
    if (bytes.trimmed().startsWith("<svg") || bytes.contains("<svg ")) {
        QSvgRenderer renderer(bytes);
        if (!renderer.isValid())
            return {};
        QSize size = renderer.defaultSize();
        size.scale(box, Qt::KeepAspectRatio);
        image = QImage(size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        renderer.render(&painter);
        return image;
    }
    if (!image.loadFromData(bytes))
        return {};
    return image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace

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
    m_search->setPlaceholderText(QStringLiteral("Search assets"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    Hints::seat(m_tree, QStringLiteral("Category"),
                Hints::tipFor(QStringLiteral("Category")));
    m_tree->setHeaderHidden(true);
    m_tree->setMaximumHeight(172);
    for (Asset::Category category : Asset::categories()) {
        auto *item = new QTreeWidgetItem(m_tree, {Asset::categoryName(category)});
        item->setData(0, Qt::UserRole, Asset::categoryToken(category));
    }
    {
        auto *online = new QTreeWidgetItem(m_tree, {QStringLiteral("Online")});
        online->setData(0, Qt::UserRole, QString(kOnlineToken));
        online->setToolTip(0, QStringLiteral("Free photos from Openverse and icons from "
                                             "Iconify, each placed with its licence"));
    }
    layout->addWidget(m_tree);

    // Online's own row: where to search, and the licence filter. Shown only
    // while the tree is on Online, where Pack and Browse mean nothing.
    m_onlineBar = new QWidget(this);
    auto *onlineRow = new QHBoxLayout(m_onlineBar);
    onlineRow->setContentsMargins(0, 0, 0, 0);
    m_onlineSource = new QComboBox(m_onlineBar);
    Hints::seat(m_onlineSource, QStringLiteral("Source"), Hints::tipFor(QStringLiteral("Source")));
    Hints::reseat(m_onlineSource, QStringLiteral("Where to search: free photos from Openverse, "
                                                 "or free icons from Iconify"));
    m_onlineSource->addItem(Asset::Online::sourceName(Asset::Online::Source::Photos));
    m_onlineSource->addItem(Asset::Online::sourceName(Asset::Online::Source::Icons));
    onlineRow->addWidget(m_onlineSource, 1);
    m_commercial = new QCheckBox(QStringLiteral("Commercial use only"), m_onlineBar);
    m_commercial->setChecked(true);
    Hints::seat(m_commercial, QStringLiteral("Commercial Use Only"),
                Hints::tipFor(QStringLiteral("Commercial Use Only")));
    onlineRow->addWidget(m_commercial);
    m_onlineBar->setVisible(false);
    layout->addWidget(m_onlineBar);

    auto *filters = new QHBoxLayout;
    m_pack = new QComboBox(this);
    m_pack->setToolTip(QStringLiteral("Pack"));
    filters->addWidget(m_pack, 1);
    m_cellSize = new QComboBox(this);
    m_cellSize->setToolTip(QStringLiteral("Cell Size"));
    m_cellSize->addItems({QStringLiteral("Small"), QStringLiteral("Medium"),
                          QStringLiteral("Large")});
    m_cellSize->setCurrentIndex(1);
    filters->addWidget(m_cellSize);
    // Browse sits with Pack because it is the way to put another one in it.
    auto *browseButton = m_browse = new QToolButton(this);
    Hints::seat(browseButton, QStringLiteral("Browse"), Hints::tipFor(QStringLiteral("Browse")));
    browseButton->setIcon(Icons::icon(QStringLiteral("act-browse")));
    filters->addWidget(browseButton);
    layout->addLayout(filters);

    // Dragging onto the page is what parity K asks for; the canvas reads the
    // key off the MIME data the grid provides (JAN-1159).
    m_grid = new KeyGrid(AssetDrag::kAssetMime, this);   // icon mode, static
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setUniformItemSizes(true);
    m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    // Cells draw as they come into view, so the two things that change what is
    // in view say so. `rangeChanged` is the one that covers the grid being
    // given its width — a dock's panel is laid out after it is built.
    connect(m_grid->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this] { drawCells(); });
    connect(m_grid->verticalScrollBar(), &QScrollBar::rangeChanged, this,
            [this] { drawCells(); });
    layout->addWidget(m_grid, 1);

    m_caption = new QLabel(this);
    m_caption->setObjectName(QStringLiteral("assetCaption"));
    m_caption->setWordWrap(true);
    m_caption->setMinimumHeight(32);
    layout->addWidget(m_caption);

    m_insert = wordButton(this, QStringLiteral("act-insert"), QStringLiteral("Insert"));
    layout->addWidget(m_insert);

    auto *mine = wordButton(this, QStringLiteral("act-add-to-my-designs"),
                            QStringLiteral("Add to My Designs"));
    layout->addWidget(mine);

    auto *theirs = wordButton(this, QStringLiteral("act-add-to-publication"),
                              QStringLiteral("Add to This Publication"));
    layout->addWidget(theirs);

    // AI Image — the Python app puts this button on its Assets panel
    // (docs/CARRY-OVER.md §1), and it is the second way into the one
    // generator Insert ▸ Picture ▸ Create with AI… also reaches. It wears the
    // picture tool's icon rather than one of its own: this is a `wordButton`,
    // where the words are the point, and the icon set is a closed table
    // (docs/ICONS.md) that a feature port is not the occasion to grow.
    //
    // Its words are "AI image…" where §11.3's label is "AI Image…". The census
    // names it from the specification, so the two differ by a capital; the text
    // is left alone because `pictures.cpp` asserts it and a census is not the
    // place to change what a button says. Noted on JAN-632 rather than fixed.
    auto *ai = wordButton(this, QStringLiteral("tool-picture"),
                          QStringLiteral("AI image…"));
    Hints::reseat(ai, QStringLiteral("Describe a picture and have one made. Free, no "
                                     "account — it needs the internet."));
    layout->addWidget(ai);

    PanelCensus::wire(m_tree, kAssets, QStringLiteral("Category"),
                      &QTreeWidget::currentItemChanged, this, [this] {
        const QTreeWidgetItem *item = m_tree->currentItem();
        if (!item)
            return;
        if (item->data(0, Qt::UserRole).toString() == kOnlineToken) {
            setOnline(true);
            return;
        }
        bool ok = false;
        const Asset::Category chosen =
            Asset::categoryFromToken(item->data(0, Qt::UserRole).toString(), &ok);
        if (ok) {
            setOnline(false);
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

    // Typing is a stream of edits and not one question: `textChanged` fires
    // per character and `fillGrid()` rebuilds every thumbnail in the matched
    // set, so the grid follows the pause rather than the keystroke (JAN-541).
    m_searchDelay = new QTimer(this);
    m_searchDelay->setSingleShot(true);
    m_searchDelay->setInterval(kSearchDelayMs);
    connect(m_searchDelay, &QTimer::timeout, this, [this] { fillGrid(); });
    PanelCensus::wire(m_search, kAssets, QStringLiteral("Search"), &QLineEdit::textChanged,
                      this, [this] {
                          if (!m_online)
                              m_searchDelay->start();
                      });
    // Online searches on Enter and never per keystroke: Openverse allows an
    // anonymous caller ten searches a day.
    PanelCensus::wire(m_search, kAssets, QStringLiteral("Search"), &QLineEdit::returnPressed,
                      this, [this] {
                          if (m_online)
                              searchOnline();
                      });
    PanelCensus::wire(m_onlineSource, kAssets, QStringLiteral("Source"),
                      &QComboBox::currentIndexChanged, this, [this] {
        m_results.clear();
        m_search->setPlaceholderText(QStringLiteral("Search %1 — press Enter")
                                         .arg(Asset::Online::serviceName(
                                             m_onlineSource->currentIndex() == 1
                                                 ? Asset::Online::Source::Icons
                                                 : Asset::Online::Source::Photos)));
        // Icons cost nothing to ask for again; a photo search is one of ten,
        // so it waits to be asked.
        if (m_onlineSource->currentIndex() == 1 && !m_search->text().trimmed().isEmpty())
            searchOnline();
        else
            fillGrid();
    });
    PanelCensus::wire(m_commercial, kAssets, QStringLiteral("Commercial Use Only"),
                      &QCheckBox::toggled, this, [this] {
        m_results.clear();
        if (m_onlineSource->currentIndex() == 1 && !m_search->text().trimmed().isEmpty())
            searchOnline();
        else
            fillGrid();
    });
    PanelCensus::wire(m_pack, kAssets, QStringLiteral("Pack"),
                      &QComboBox::currentIndexChanged, this, [this] { fillGrid(); });
    PanelCensus::wire(browseButton, kAssets, QStringLiteral("Browse"), &QToolButton::clicked, this,
                      &AssetsPanel::browse);
    PanelCensus::wire(m_cellSize, kAssets, QStringLiteral("Cell Size"),
                      &QComboBox::currentIndexChanged, this, [this] { fillGrid(); });
    PanelCensus::wire(m_grid, kAssets, QStringLiteral("Assets"),
                      &QListWidget::currentItemChanged, this, [this] {
        if (m_online) {
            showResultCaption();
            return;
        }
        const Asset::Item item = currentItem();
        if (item.isNull()) {
            m_caption->clear();
            m_insert->setEnabled(false);
            return;
        }
        const bool style = item.category == Asset::Category::Styles;
        if (isBrandFont(item)) {
            // A brand font goes onto the selected text, or makes new text in
            // that face when nothing is selected — so it is never disabled.
            m_caption->setText(m_selection.isEmpty()
                                   ? QStringLiteral("%1 · %2 — click to add text in it")
                                         .arg(item.name, item.pack)
                                   : QStringLiteral("%1 · %2 — click to set the selected "
                                                    "text in it")
                                         .arg(item.name, item.pack));
            m_insert->setEnabled(true);
            m_insert->setText(m_selection.isEmpty() ? QStringLiteral("Insert")
                                                    : QStringLiteral("Apply"));
            return;
        }
        m_caption->setText(style && m_selection.isEmpty()
                               ? QStringLiteral("%1 — select an object to apply it to")
                                     .arg(item.name)
                               : QStringLiteral("%1 · %2").arg(item.name, item.pack));
        m_insert->setEnabled(!style || !m_selection.isEmpty());
        m_insert->setText(style ? QStringLiteral("Apply") : QStringLiteral("Insert"));
    });
    // One click on a brand font applies it (JAN-1086): the kit's fonts are
    // meant to be one click away, as the swatches are.
    PanelCensus::wire(m_grid, kAssets, QStringLiteral("Assets"), &QListWidget::itemClicked, this,
                      [this] {
                          if (isBrandFont(currentItem()))
                              insertCurrent();
                      });
    // The grid answers to two signals — picking a cell and opening one — so it
    // is wired twice; the name and the claim settle on the same values again.
    PanelCensus::wire(m_grid, kAssets, QStringLiteral("Assets"),
                      &QListWidget::itemDoubleClicked, this, [this] { insertCurrent(); });
    PanelCensus::wire(m_insert, kAssets, QStringLiteral("Insert"), &QToolButton::clicked,
                      this, [this] { insertCurrent(); });
    PanelCensus::wire(mine, kAssets, QStringLiteral("Add to My Designs"),
                      &QToolButton::clicked, this, &AssetsPanel::addToMyDesignsRequested);
    PanelCensus::wire(theirs, kAssets, QStringLiteral("Add to This Publication"),
                      &QToolButton::clicked, this, &AssetsPanel::addToPublicationRequested);
    PanelCensus::wire(ai, kAssets, QStringLiteral("AI Image…"), &QToolButton::clicked, this,
                      &AssetsPanel::aiImageRequested);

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

int AssetsPanel::searchDelayMs()
{
    return kSearchDelayMs;
}

bool AssetsPanel::isBrandFont(const Asset::Item &item)
{
    return item.category == Asset::Category::BrandKit
        && item.key.section(QLatin1Char('/'), 2).startsWith(QLatin1String("font-"));
}

Asset::Item AssetsPanel::itemFor(const QString &key) const
{
    if (!Asset::isPublicationDesign(key))
        return Asset::item(key);
    // This publication's own designs are not in the library: they are made
    // from what is on its pages and are only this publication's.
    for (const Asset::Item &one : Asset::publicationDesigns(m_publication)) {
        if (one.key == key)
            return one;
    }
    return {};
}

Asset::Item AssetsPanel::currentItem() const
{
    if (m_online)
        return {};
    const QListWidgetItem *item = m_grid->currentItem();
    return item ? itemFor(item->data(Qt::UserRole).toString()) : Asset::Item();
}

QStringList AssetsPanel::insertCurrent()
{
    if (m_online)
        return insertOnline();
    const QListWidgetItem *cell = m_grid->currentItem();
    if (!cell)
        return {};
    if (!m_publication || !m_undo) {
        Q_EMIT hint(kNoDocument);
        return {};
    }
    // The middle of the margins, because a button cannot know where the
    // pointer was and the middle of the page is where a dropped thing goes
    // when nobody said otherwise.
    return insertAt(cell->data(Qt::UserRole).toString(),
                    m_publication->setup().marginRect().center());
}

QStringList AssetsPanel::insertAt(const QString &key, const QPointF &centre)
{
    if (!m_publication || !m_undo) {
        Q_EMIT hint(kNoDocument);
        return {};
    }
    const Asset::Item item = itemFor(key);
    if (item.isNull())
        return {};
    if (item.category == Asset::Category::Styles && m_selection.isEmpty()) {
        Q_EMIT hint(QStringLiteral("Select an object first, then apply %1 to it.")
                        .arg(item.name));
        return {};
    }

    const Asset::Design design = Asset::design(item, m_publication);
    const QPointF at = centre - QPointF(design.box.width(), design.box.height()) / 2.0;

    m_undo->begin();
    const QStringList ids = Asset::insert(m_publication, item, at, m_selection);
    if (ids.isEmpty()) {
        m_undo->abandon();
        return {};
    }
    const bool applied = isBrandFont(item) && ids != QStringList() && ids == m_selection;
    m_undo->commit(item.category == Asset::Category::Styles ? QStringLiteral("Apply Style")
                   : applied                                ? QStringLiteral("Brand Font")
                                                            : QStringLiteral("Insert Asset"));
    m_undo->breakMerge();
    Q_EMIT inserted(ids);
    return ids;
}

void AssetsPanel::showOnline()
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = m_tree->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toString() == kOnlineToken) {
            m_tree->setCurrentItem(item);
            return;
        }
    }
}

void AssetsPanel::setOnlineSource(Asset::Online::Source source)
{
    m_onlineSource->setCurrentIndex(source == Asset::Online::Source::Icons ? 1 : 0);
}

QString AssetsPanel::caption() const
{
    return m_caption->text();
}

void AssetsPanel::setOnline(bool online)
{
    if (!m_search->text().isEmpty() && online != m_online) {
        const QSignalBlocker block(m_search);
        m_search->clear();
    }
    m_online = online;
    m_onlineBar->setVisible(online);
    m_pack->setVisible(!online);
    m_browse->setVisible(!online);
    // An online cell is not in the library yet, so there is nothing for the
    // canvas to read off a drag: it is placed with Insert or a double-click.
    m_grid->setDragEnabled(!online);
    m_search->setPlaceholderText(
        online ? QStringLiteral("Search %1 — press Enter")
                     .arg(Asset::Online::serviceName(m_onlineSource->currentIndex() == 1
                                                         ? Asset::Online::Source::Icons
                                                         : Asset::Online::Source::Photos))
               : QStringLiteral("Search assets"));
    if (online)
        fillGrid();
}

Asset::Online::Result AssetsPanel::currentResult() const
{
    if (!m_online || !m_grid->currentItem())
        return {};
    const QString key = m_grid->currentItem()->data(Qt::UserRole).toString();
    if (!key.startsWith(kOnlineKey))
        return {};
    return m_results.value(key.mid(QString(kOnlineKey).size()).toInt());
}

void AssetsPanel::showResultCaption()
{
    const Asset::Online::Result r = currentResult();
    if (r.isNull()) {
        m_insert->setEnabled(false);
        return;
    }
    QString who = r.credit.creator.isEmpty() ? QString() : QStringLiteral(" by %1").arg(r.credit.creator);
    m_caption->setText(QStringLiteral("%1%2 · %3%4")
                           .arg(r.title, who, r.credit.licence,
                                r.credit.requiresAttribution()
                                    ? QStringLiteral(" — credit it on the page")
                                    : QString()));
    m_insert->setText(QStringLiteral("Insert"));
    m_insert->setEnabled(true);
}

void AssetsPanel::searchOnline()
{
    if (!m_online)
        return;
    const Asset::Online::Source source = m_onlineSource->currentIndex() == 1
        ? Asset::Online::Source::Icons
        : Asset::Online::Source::Photos;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const Asset::Online::Answer answer =
        Asset::Online::search(source, m_search->text(), m_commercial->isChecked());
    QApplication::restoreOverrideCursor();

    if (!answer.error.isEmpty()) {
        // A failed search leaves what the last one found, rather than
        // emptying the grid for a reason the person cannot do anything about.
        m_caption->setText(answer.error);
        return;
    }
    m_results = answer.results;
    fillGrid();
    const QString query = m_search->text().simplified();
    QString said = m_results.isEmpty()
        ? QStringLiteral("Nothing on %1 matches “%2”.")
              .arg(Asset::Online::serviceName(source), query)
        : QStringLiteral("%1 %2 from %3.")
              .arg(m_results.size())
              .arg(source == Asset::Online::Source::Icons
                       ? (m_results.size() == 1 ? QStringLiteral("icon") : QStringLiteral("icons"))
                       : (m_results.size() == 1 ? QStringLiteral("photo") : QStringLiteral("photos")),
                   Asset::Online::serviceName(source));
    if (source == Asset::Online::Source::Photos && answer.searchesLeft >= 0)
        said += QStringLiteral(" %1 of today's ten searches left%2.")
                    .arg(answer.searchesLeft)
                    .arg(answer.fromCache ? QStringLiteral(" (this one was kept from earlier, "
                                                           "so it cost nothing)")
                                          : QString());
    m_caption->setText(said);
}

QStringList AssetsPanel::insertOnline()
{
    const Asset::Online::Result r = currentResult();
    if (r.isNull() || !m_publication || !m_undo)
        return {};
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_undo->begin();
    QString why;
    const QString id = Asset::Online::insert(m_publication, r, &why);
    QApplication::restoreOverrideCursor();
    if (id.isEmpty()) {
        m_undo->abandon();
        m_caption->setText(why);
        return {};
    }
    m_undo->commit(QStringLiteral("Insert Online Asset"));
    m_undo->breakMerge();
    m_caption->setText(
        r.credit.requiresAttribution()
            ? QStringLiteral("Placed. Its licence, %1, asks for a credit: Insert ▸ Credits… "
                             "puts the line on the page, and Preflight checks for it.")
                  .arg(r.credit.licence)
            : QStringLiteral("Placed, with its licence (%1) kept in the publication. "
                             "Insert ▸ Credits… lists it.")
                  .arg(r.credit.licence));
    Q_EMIT inserted({id});
    return {id};
}

void AssetsPanel::refresh()
{
    fillPacks();
    fillGrid();
}

QStringList AssetsPanel::browse()
{
    // Packs rather than a folder chooser, because a pack is what somebody has
    // in their hand — one downloaded, one off a disc. Several may be chosen,
    // so every pack in a folder is the folder. `Packs::add()` takes a folder
    // as well, for the day a chooser offers both.
    const QStringList chosen = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Browse for Asset Packs"), QString(),
        QStringLiteral("Serif asset packs (*.ppack *.wpack)"));
    if (chosen.isEmpty())
        return {};

    QStringList before;
    for (const Asset::Packs::Entry &entry : Asset::Packs::entries())
        before.append(entry.key);
    QStringList refused;
    for (const QString &path : chosen) {
        QString why;
        if (!Asset::Packs::add(path, &why))
            refused.append(why);
    }

    QStringList keys;
    QString pack;
    Asset::Category category = m_category;
    for (const Asset::Packs::Entry &entry : Asset::Packs::entries()) {
        if (before.contains(entry.key))
            continue;
        if (keys.isEmpty()) {
            pack = entry.pack;
            category = entry.category;
        }
        keys.append(entry.key);
    }

    // Show what arrived, where it arrived: its category and its pack, so the
    // grid is the new artwork and nothing else. Refreshed first, because the
    // category may be the one already showing, and choosing it again is not a
    // change the tree reports.
    refresh();
    if (!keys.isEmpty()) {
        showCategory(category);
        const int index = m_pack->findText(pack);
        if (index >= 0)
            m_pack->setCurrentIndex(index);
    }
    QString said;
    if (!keys.isEmpty())
        said = QStringLiteral("Added %1 asset%2 from %3.")
                   .arg(keys.size())
                   .arg(keys.size() == 1 ? QString() : QStringLiteral("s"), pack);
    else if (refused.isEmpty())
        said = QStringLiteral("Nothing new to add: those packs are already in the "
                              "browser, or hold nothing this application can place.");
    if (!refused.isEmpty())
        said += (said.isEmpty() ? QString() : QStringLiteral(" ")) + refused.join(QLatin1Char(' '));
    m_caption->setText(said);
    return keys;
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
    // Whatever asked for this fill has just answered the pending keystroke
    // too, so the delayed one is dropped rather than refilling behind it.
    m_searchDelay->stop();
    ++m_generation;

    const int cell = m_cellSize->currentIndex() == 0
        ? kSmallCell
        : (m_cellSize->currentIndex() == 2 ? kLargeCell : kMediumCell);
    m_grid->setIconSize(QSize(cell, cell));
    m_grid->setGridSize(QSize(cell + 18, cell + 30));

    if (m_online) {
        m_filling = true;
        m_grid->clear();
        QPixmap blank(cell, cell);
        blank.fill(Qt::transparent);
        const QIcon placeholder(blank);
        for (int i = 0; i < m_results.size(); ++i) {
            const Asset::Online::Result &r = m_results.at(i);
            auto *cellItem = new QListWidgetItem(placeholder, r.title, m_grid);
            cellItem->setData(Qt::UserRole, QString(kOnlineKey) + QString::number(i));
            cellItem->setToolTip(QStringLiteral("%1 · %2 · %3")
                                     .arg(r.title,
                                          r.credit.creator.isEmpty() ? r.credit.source
                                                                     : r.credit.creator,
                                          r.credit.licence));
        }
        if (m_grid->count() > 0)
            m_grid->setCurrentRow(0);
        m_filling = false;
        drawCells();
        if (m_grid->count() == 0) {
            const bool photos = m_onlineSource->currentIndex() == 0;
            const int left = Asset::Online::openverseSearchesLeft();
            m_caption->setText(
                photos ? QStringLiteral("Free photos from Openverse, each placed with its "
                                        "licence. Type what you want and press Enter — "
                                        "Openverse allows ten searches a day without an "
                                        "account%1.")
                             .arg(left >= 0 ? QStringLiteral(", and %1 are left today").arg(left)
                                            : QString())
                       : QStringLiteral("Free icons from Iconify, each placed with its "
                                        "licence. Type what you want and press Enter."));
            m_insert->setEnabled(false);
        }
        return;
    }

    const QString search = m_search->text().trimmed();
    QVector<Asset::Item> items = search.isEmpty() ? Asset::items(m_category)
                                                  : Asset::search(search);
    if (m_category == Asset::Category::MyDesigns && search.isEmpty())
        items += Asset::publicationDesigns(m_publication);

    const QString pack = m_pack->currentIndex() > 0 ? m_pack->currentText() : QString();

    const QString was = m_grid->currentItem()
        ? m_grid->currentItem()->data(Qt::UserRole).toString()
        : QString();
    // Adding a cell moves the scroll range, which is one of the things that
    // asks for the visible cells to be drawn — so the fill does its own asking
    // once, at the end, instead of being interrupted 646 times.
    m_filling = true;
    m_grid->clear();
    // Every cell is listed with a blank picture the size of the real one
    // (JAN-1003 d, Jan: "only half the image, bottom half missing"). The grid
    // has uniform item sizes, so Qt measures the *first* cell once and lays
    // every cell out at that size — and since JAN-541 a cell's thumbnail is
    // drawn when it scrolls into view, after that measurement. A cell with no
    // icon measures as one line of text, so each 72px thumbnail was later
    // painted into a cell about 24px tall and lost everything below that. One
    // shared transparent pixmap; the real thumbnail replaces it in place.
    QPixmap blank(cell, cell);
    blank.fill(Qt::transparent);
    const QIcon placeholder(blank);
    for (const Asset::Item &item : items) {
        if (!pack.isEmpty() && item.pack != pack)
            continue;
        auto *cellItem = new QListWidgetItem(placeholder, item.name, m_grid);
        cellItem->setData(Qt::UserRole, item.key);
        cellItem->setToolTip(QStringLiteral("%1 · %2 · %3")
                                 .arg(item.name, item.pack,
                                      Asset::categoryName(item.category)));
        if (item.key == was)
            m_grid->setCurrentItem(cellItem);
    }
    if (!m_grid->currentItem() && m_grid->count() > 0)
        m_grid->setCurrentRow(0);
    m_filling = false;
    drawCells();
    if (m_grid->count() == 0) {
        m_caption->setText(
            !search.isEmpty() ? QStringLiteral("Nothing matches “%1”.").arg(search)
            : m_category == Asset::Category::BrandKit
                ? QStringLiteral("No brand kit yet. Format ▸ Brand Kit… sets one up with "
                                 "your colours, fonts and logos.")
                : QStringLiteral("Nothing in %1 yet.").arg(Asset::categoryName(m_category)));
        m_insert->setEnabled(false);
    }
}

void AssetsPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    drawCells();
}

void AssetsPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    drawCells();
}

void AssetsPanel::drawCells()
{
    if (m_filling)
        return;

    // Graphics is 646 cells with Jan's packs attached and the grid shows about
    // twenty of them. Drawing all 646 was 0.85 s of JPEG XR decoding before
    // the window could map — for 626 pictures nobody was looking at — so a
    // cell's thumbnail is drawn when the cell comes into view and not when it
    // is listed (JAN-541). A pack cell scrolled away and back does not pay
    // twice either: `Packs::preview()` keeps what it decodes.
    //
    // A page of cells either side as well: scrolling by a row should not be
    // the first time the row below is thought about.
    const QSize cell = m_grid->gridSize();
    const QRect view =
        m_grid->viewport()->rect().adjusted(0, -cell.height(), 0, cell.height());
    for (int row = 0; row < m_grid->count(); ++row) {
        QListWidgetItem *cellItem = m_grid->item(row);
        if (cellItem->data(kDrawnRole).toBool())
            continue;
        if (!m_grid->visualItemRect(cellItem).intersects(view))
            continue;

        // Asked for once, whatever comes back: a cell with no thumbnail to be
        // had is not a cell to try again on every scroll.
        cellItem->setData(kDrawnRole, true);
        if (m_online) {
            const QSize box = m_grid->iconSize();
            const int generation = m_generation;
            const QUrl url = m_results.value(row).thumbnail;
            if (url.isEmpty())
                continue;
            Asset::Online::fetchLater(url, this, [this, row, generation, box](QByteArray bytes) {
                if (generation != m_generation || row >= m_grid->count())
                    return;
                const QImage image = thumbnailFrom(bytes, box);
                if (!image.isNull())
                    m_grid->item(row)->setIcon(QIcon(QPixmap::fromImage(image)));
            });
            continue;
        }
        const Asset::Item item = itemFor(cellItem->data(Qt::UserRole).toString());
        if (item.isNull())
            continue;
        const QSize box = m_grid->iconSize();
        const QImage thumbnail = Asset::isPublicationDesign(item.key)
            ? Asset::preview(Asset::design(item, m_publication), box, false)
            : Asset::thumbnail(item, box);
        if (!thumbnail.isNull())
            cellItem->setIcon(QIcon(QPixmap::fromImage(thumbnail)));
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
    m_search->setPlaceholderText(QStringLiteral("Search the gallery"));
    m_search->setClearButtonEnabled(true);
    layout->addWidget(m_search);

    m_tree = new QTreeWidget(this);
    Hints::seat(m_tree, QStringLiteral("Category"),
                Hints::tipFor(QStringLiteral("Category")));
    m_tree->setHeaderHidden(true);
    m_tree->setMaximumHeight(110);
    for (Asset::GalleryCategory category : Asset::galleryCategories()) {
        auto *item = new QTreeWidgetItem(m_tree, {Asset::galleryCategoryName(category)});
        item->setData(0, Qt::UserRole, Asset::galleryCategoryToken(category));
    }
    layout->addWidget(m_tree);

    // Double-click, Insert, or drag a cell onto the page (JAN-1159).
    m_grid = new KeyGrid(AssetDrag::kGalleryMime, this);   // icon mode, static
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setUniformItemSizes(true);
    m_grid->setIconSize(QSize(kMediumCell, kMediumCell));
    m_grid->setGridSize(QSize(kMediumCell + 28, kMediumCell + 30));
    layout->addWidget(m_grid, 1);

    m_insert = wordButton(this, QStringLiteral("act-insert"), QStringLiteral("Insert"));
    layout->addWidget(m_insert);

    auto *own = wordButton(this, QStringLiteral("act-add-your-own"),
                           QStringLiteral("Add Your Own"));
    layout->addWidget(own);

    m_delete = wordButton(this, QStringLiteral("act-delete"), QStringLiteral("Delete"));
    layout->addWidget(m_delete);

    PanelCensus::wire(m_tree, kGallery, QStringLiteral("Category"),
                      &QTreeWidget::currentItemChanged, this, [this] {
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
    PanelCensus::wire(m_search, kGallery, QStringLiteral("Search"), &QLineEdit::textChanged,
                      this, [this] { fillGrid(); });
    PanelCensus::wire(m_grid, kGallery, QStringLiteral("Designs"),
                      &QListWidget::currentItemChanged, this, [this] {
        const Asset::GalleryItem item = currentItem();
        m_insert->setEnabled(!item.isNull());
        // Only the user's own can be deleted: a generated design is not the
        // user's to remove and would be back next time anyway.
        m_delete->setEnabled(!item.isNull()
                             && item.category == Asset::GalleryCategory::MyDesigns);
    });
    PanelCensus::wire(m_grid, kGallery, QStringLiteral("Designs"),
                      &QListWidget::itemDoubleClicked, this, [this] { insertCurrent(); });
    PanelCensus::wire(m_insert, kGallery, QStringLiteral("Insert"), &QToolButton::clicked,
                      this, [this] { insertCurrent(); });
    PanelCensus::wire(own, kGallery, QStringLiteral("Add Your Own"), &QToolButton::clicked,
                      this, &GalleryPanel::addYourOwnRequested);
    PanelCensus::wire(m_delete, kGallery, QStringLiteral("Delete"), &QToolButton::clicked,
                      this, [this] {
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
    const QListWidgetItem *cell = m_grid->currentItem();
    if (!cell)
        return {};
    // JAN-1159: this used to return here without a word whenever the tab had
    // been opened by clicking it, because only Insert ▸ Gallery Item handed
    // the panel the publication. The window now does on every document
    // change; this is for a window with no document at all.
    if (!m_publication || !m_undo) {
        Q_EMIT hint(kNoDocument);
        return {};
    }
    return insertAt(cell->data(Qt::UserRole).toString(),
                    m_publication->setup().marginRect().center());
}

QStringList GalleryPanel::insertAt(const QString &key, const QPointF &centre)
{
    if (!m_publication || !m_undo) {
        Q_EMIT hint(kNoDocument);
        return {};
    }
    const Asset::GalleryItem item = Asset::galleryItem(key);
    if (item.isNull())
        return {};
    const Asset::Design design = Asset::galleryDesign(item);
    const QPointF at = centre - QPointF(design.box.width(), design.box.height()) / 2.0;

    m_undo->begin();
    const QStringList ids = Asset::insertGalleryItem(m_publication, item, at);
    if (ids.isEmpty()) {
        m_undo->abandon();
        Q_EMIT hint(QStringLiteral("%1 could not be placed.").arg(item.name));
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
    m_search->setPlaceholderText(QStringLiteral("What are you trying to do?"));
    m_search->setClearButtonEnabled(true);
    // Follow (JAN-1003 e): on, the panel turns to the topic about whatever
    // tool, panel or menu was last clicked. Off, it keeps the topic in view.
    // Beside the search because both decide what the panel shows.
    m_follow = new QToolButton(this);
    m_follow->setObjectName(QStringLiteral("howToFollow"));
    m_follow->setText(QStringLiteral("Follow"));
    m_follow->setCheckable(true);
    m_follow->setAutoRaise(true);
    m_follow->setToolTip(QStringLiteral("Show the topic about what you click — a tool, a panel "
                                        "or a menu. Untick to keep this topic in view."));
    m_follow->setChecked(QSettings().value(QLatin1String(kFollowKey), true).toBool());
    connect(m_follow, &QToolButton::toggled, this,
            [](bool on) { QSettings().setValue(QLatin1String(kFollowKey), on); });
    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 0, 0);
    searchRow->setSpacing(4);
    searchRow->addWidget(m_search, 1);
    searchRow->addWidget(m_follow);
    layout->addLayout(searchRow);

    m_tree = new QTreeWidget(this);
    Hints::seat(m_tree, QStringLiteral("Topics"), Hints::tipFor(QStringLiteral("Topics")));
    m_tree->setHeaderHidden(true);
    layout->addWidget(m_tree, 1);

    // §11.3 types this one `label`, and it is the first display the census has
    // walked: the panel writes it, so there is no signal to connect and no
    // value anyone reads back. `claimShows` is the weakest of the three claims
    // and is counted apart from the others, but it is the true answer here —
    // `showCurrent()` does rewrite it whenever the chosen topic changes.
    m_steps = new QTextBrowser(this);
    PanelCensus::claimShows(m_steps, kHowTo, QStringLiteral("Topic"),
                            QStringLiteral("showCurrent() writes the chosen topic's "
                                           "title, steps and pictures into it"));
    m_steps->setOpenLinks(false);
    // No Copy / Select All on a right-click: the label this replaced had
    // none, and a menu the window did not build is a menu with no hints.
    m_steps->setContextMenuPolicy(Qt::NoContextMenu);
    m_steps->setFrameShape(QFrame::NoFrame);
    // The panel's own background, as the label before it had: the pictures
    // are cut from the window on its window colour, and on a browser's base
    // colour each would sit in a box of the wrong grey.
    m_steps->setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; }"));
    m_steps->viewport()->setAutoFillBackground(false);
    // A picture is never wider than the panel, so there is nothing to scroll
    // sideways to; a topic with three pictures is taller than the panel, so
    // there is downwards.
    m_steps->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_steps->setMinimumHeight(140);
    m_steps->installEventFilter(this);
    layout->addWidget(m_steps, 2);

    m_doIt = wordButton(this, QStringLiteral("act-do-it"), QStringLiteral("Do It"));
    layout->addWidget(m_doIt);

    auto *guide = wordButton(this, QStringLiteral("act-open-user-guide"),
                             QStringLiteral("Open User Guide"));
    layout->addWidget(guide);

    PanelCensus::wire(m_search, kHowTo, QStringLiteral("Search"), &QLineEdit::textChanged,
                      this, [this] { fillTree(); });
    PanelCensus::wire(m_tree, kHowTo, QStringLiteral("Topics"),
                      &QTreeWidget::currentItemChanged, this, [this] { showCurrent(); });
    PanelCensus::wire(m_doIt, kHowTo, QStringLiteral("Do It"), &QToolButton::clicked, this,
                      [this] {
        const Asset::HowToTopic topic = currentTopic();
        if (!topic.action.isEmpty())
            Q_EMIT runRequested(topic.action, topic.prompt);
    });
    PanelCensus::wire(guide, kHowTo, QStringLiteral("Open User Guide"),
                      &QToolButton::clicked, this, &HowToPanel::openUserGuideRequested);
    connect(m_steps, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == QLatin1String("shot"))
            enlargeShot(url.path());
    });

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

bool HowToPanel::follows() const
{
    return m_follow->isChecked();
}

bool HowToPanel::follow(const Asset::HowToPlace &place)
{
    if (!follows() || place.isNull() || Asset::howToTopic(place.topic).isNull())
        return false;
    // Not while the person is using the panel itself: a click in the tree or
    // the steps is them choosing, and the search field may have their typing.
    if (QWidget *focus = QApplication::focusWidget(); focus && isAncestorOf(focus))
        return false;
    if (underMouse())
        return false;
    if (place.topic != m_current)
        showTopic(place.topic);
    if (place.step >= 0)
        m_steps->scrollToAnchor(QStringLiteral("step-%1").arg(place.step + 1));
    return true;
}

Asset::HowToTopic HowToPanel::currentTopic() const
{
    return Asset::howToTopic(m_current);
}

QString HowToPanel::shownSteps() const
{
    return m_html;
}

QStringList HowToPanel::shownShots() const
{
    return m_shots;
}

namespace {

/** The picture for @a key in the theme the panel is wearing — the dark one on
 *  a dark window, by the window colour's lightness, which is the same rule
 *  the theme itself is chosen by. */
QImage howToPicture(const QString &key, const QPalette &palette)
{
    QImage picture(Asset::howToShotPath(key, DesktopTheme::isDark(palette.color(QPalette::Window))));
    picture.setDevicePixelRatio(Asset::kHowToShotRatio);
    return picture;
}

} // namespace

QDialog *HowToPanel::enlargeShot(const QString &key)
{
    const QImage picture = howToPicture(key, palette());
    if (picture.isNull())
        return nullptr;
    auto *dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(QStringLiteral("how-to-picture"));
    dialog->setWindowTitle(currentTopic().title);
    auto *layout = new QVBoxLayout(dialog);
    auto *scroll = new QScrollArea(dialog);
    auto *image = new QLabel(scroll);
    image->setPixmap(QPixmap::fromImage(picture));
    scroll->setWidget(image);
    scroll->setAlignment(Qt::AlignCenter);
    layout->addWidget(scroll);
    // As big as the picture, unless that is bigger than the screen.
    const QSize size = picture.deviceIndependentSize().toSize();
    const QSize room = screen() ? screen()->availableSize() * 0.9 : size;
    dialog->resize(size.boundedTo(room) + QSize(40, 40));
    dialog->show();
    return dialog;
}

void HowToPanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    // A theme change swaps every picture for the other theme's.
    if (event->type() == QEvent::PaletteChange && m_steps)
        showCurrent();
}

bool HowToPanel::eventFilter(QObject *watched, QEvent *event)
{
    // The pictures are scaled to the panel, so a wider or narrower panel
    // scales them again.
    if (m_steps && watched == m_steps && event->type() == QEvent::Resize
        && m_steps->width() != m_shownWidth)
        showCurrent();
    return QWidget::eventFilter(watched, event);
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
    m_shots.clear();
    m_html = search.isEmpty() ? QString()
                              : QStringLiteral("<i>Nothing matches “%1”.</i>")
                                        .arg(search.toHtmlEscaped());
    m_steps->setHtml(m_html);
    m_doIt->setEnabled(false);
}

void HowToPanel::showCurrent()
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    const QString was = m_current;
    m_current = item ? item->data(0, Qt::UserRole).toString() : QString();
    // The same topic drawn again — a theme change, a wider panel — stays where
    // the reader had scrolled it to rather than jumping back to the top.
    const int scrolled = was == m_current ? m_steps->verticalScrollBar()->value() : 0;
    const Asset::HowToTopic topic = currentTopic();
    if (topic.isNull()) {
        m_doIt->setEnabled(false);
        return;
    }

    // Each picture under the step it belongs to (JAN-998), the way Serif's
    // own help put a cut-out of the UI beside the sentence about it. Scaled
    // here, smoothly, to the width the list leaves — never wider, so there is
    // no sideways scroll, and never enlarged past its own size — and a link,
    // so a click shows it full size.
    // Measured from the browser and not its viewport, with room for the
    // scroll bar whether it is showing or not: otherwise a topic whose
    // pictures just fit would gain the bar, narrow, shrink, lose it, widen…
    m_shownWidth = m_steps->width();
    const int indent = 40; // the list's own number column
    const int room = qMax(80, m_shownWidth - indent
                                  - style()->pixelMetric(QStyle::PM_ScrollBarExtent)
                                  - 2 * int(m_steps->document()->documentMargin()) - 4);
    const qreal dpr = devicePixelRatioF();
    m_shots.clear();
    QString html = QStringLiteral("<b>%1</b><ol>").arg(topic.title.toHtmlEscaped());
    for (int i = 0; i < topic.steps.size(); ++i) {
        html += QStringLiteral("<li><a name=\"step-%1\"></a>%2")
                    .arg(i + 1)
                    .arg(topic.steps.at(i).toHtmlEscaped());
        for (const Asset::HowToShot &shot : topic.shots) {
            if (shot.step != i)
                continue;
            QImage picture = howToPicture(shot.key, palette());
            if (picture.isNull())
                continue;
            // And no taller than a screenful of panel: a long dialog at full
            // width would push the next step out of sight. The click is the
            // way to see all of it.
            const QSize fits =
                picture.deviceIndependentSize().toSize().boundedTo(QSize(room, 360));
            picture = picture.scaled(fits * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            picture.setDevicePixelRatio(dpr);
            const QUrl name(QStringLiteral("howto:%1").arg(shot.key));
            m_steps->document()->addResource(QTextDocument::ImageResource, name, picture);
            html += QStringLiteral("<br><a href=\"shot:%1\"><img src=\"%2\"></a>")
                        .arg(shot.key, name.toString());
            m_shots.append(shot.key);
        }
        html += QStringLiteral("</li>");
    }
    html += QStringLiteral("</ol>");
    m_html = html;
    m_steps->setHtml(html);
    m_steps->verticalScrollBar()->setValue(scrolled);

    // Do It runs the command the topic is about. A topic whose command this
    // build has not wired says which phase owns it rather than doing nothing,
    // which is the same rule the menus follow.
    // A `panel:<id>:<label>` topic is live when the window has that panel;
    // the window lists its panels as `panel:<id>`.
    const bool panel = topic.action.startsWith(QLatin1String("panel:"));
    const QString wired = panel ? topic.action.section(QLatin1Char(':'), 0, 1) : topic.action;
    const bool live = !topic.action.isEmpty() && m_live.contains(wired);
    m_doIt->setEnabled(live);
    Hints::reseat(m_doIt,
                  topic.action.isEmpty()
                          ? QStringLiteral("This one is something to read rather than a "
                                           "command.")
                          : !live ? QStringLiteral("%1 is not available in this build.")
                                            .arg(topic.action)
                          : panel ? QStringLiteral("Do it: opens the panel at %1")
                                            .arg(topic.action.section(QLatin1Char(':'), 2))
                                  : QStringLiteral("Do it: %1").arg(topic.action));
}

// ---------------------------------------------------------------- Templates

TemplatesPanel::TemplatesPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("templatesPanel"));
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(Tokens::px(QStringLiteral("space-3"), 6));

    // The tree and the picture share the height the group has, three to two,
    // rather than either asking for a fixed slab of it: the panel is in the
    // left column, which is tall, but `>` can take the group to the right.
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setMinimumHeight(80);
    layout->addWidget(m_tree, 3);

    m_preview = new QLabel(this);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(60);
    // Ignored both ways, so the picture fits the pane rather than the pane
    // growing to fit a 400px JPEG.
    m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    PanelCensus::claimShows(m_preview, kTemplates, QStringLiteral("Preview"),
                            QStringLiteral("showCurrent() draws the chosen template into it, "
                                           "in the chosen Theme"));
    layout->addWidget(m_preview, 2);

    // One line, the whole of it on hover: a wrapped caption in a 300px group
    // is the height the picture needed.
    m_caption = new ElidingLabel(QString(), this);
    m_caption->setObjectName(QStringLiteral("templatesPanelCaption"));
    layout->addWidget(m_caption);

    auto *themeRow = new QHBoxLayout;
    themeRow->addWidget(new QLabel(QStringLiteral("Theme"), this));
    m_theme = new QComboBox(this);
    m_theme->setToolTip(Hints::tipFor(QStringLiteral("Theme")));
    m_theme->setMinimumContentsLength(8);
    m_theme->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    themeRow->addWidget(m_theme, 1);
    layout->addLayout(themeRow);
    // A row of its own: beside the Theme list it was clipped at the Studio
    // column's width.
    auto *colours = wordButton(this, QStringLiteral("act-theme-colours"),
                               QStringLiteral("Theme Colours…"));
    layout->addWidget(colours);

    m_start = wordButton(this, QStringLiteral("act-start-from-this-template"),
                         QStringLiteral("Start from This Template"));
    layout->addWidget(m_start);

    PanelCensus::wire(m_tree, kTemplates, QStringLiteral("Templates"),
                      &QTreeWidget::currentItemChanged, this, [this] { showCurrent(); });
    // Opening a row starts it, as in the Assistant. The tree answers to two
    // signals, so it is wired twice; the name and the claim settle on the same
    // values again.
    PanelCensus::wire(m_tree, kTemplates, QStringLiteral("Templates"),
                      &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
                          if (item && !item->data(0, Qt::UserRole).toString().isEmpty())
                              startCurrent();
                      });
    PanelCensus::wire(m_theme, kTemplates, QStringLiteral("Theme"),
                      &QComboBox::currentIndexChanged, this, [this] { showCurrent(); });
    PanelCensus::wire(colours, kTemplates, QStringLiteral("Theme Colours"),
                      &QToolButton::clicked, this, &TemplatesPanel::themeColoursRequested);
    PanelCensus::wire(m_start, kTemplates, QStringLiteral("Start from This Template"),
                      &QToolButton::clicked, this, &TemplatesPanel::startCurrent);

    TemplateList::fillThemes(m_theme);
    m_start->setEnabled(false);
}

void TemplatesPanel::fill()
{
    m_filled = true;
    const QString was = currentId();
    TemplateList::fill(m_tree);
    // Keep the row he was on across a refresh, when it is still there.
    if (!was.isEmpty()) {
        for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
            if ((*it)->data(0, Qt::UserRole).toString() == was) {
                for (QTreeWidgetItem *up = (*it)->parent(); up; up = up->parent())
                    up->setExpanded(true);
                m_tree->setCurrentItem(*it);
                break;
            }
        }
    }
    showCurrent();
}

void TemplatesPanel::refresh()
{
    const QSignalBlocker quiet(m_theme);
    TemplateList::fillThemes(m_theme);
    if (m_filled)
        fill();
}

int TemplatesPanel::templateCount()
{
    if (!m_filled)
        fill();
    return TemplateList::leafCount(m_tree);
}

QString TemplatesPanel::currentId() const
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

QString TemplatesPanel::themeId() const
{
    return m_theme->currentData().toString();
}

void TemplatesPanel::startCurrent()
{
    const QString id = currentId();
    if (!id.isEmpty())
        Q_EMIT startRequested(id, TemplateList::takesTheme(id) ? themeId() : QString());
}

void TemplatesPanel::showCurrent()
{
    const QString id = currentId();
    m_start->setEnabled(!id.isEmpty());
    m_theme->setEnabled(TemplateList::takesTheme(id));
    const QSize box(qMax(60, m_preview->width()), qMax(60, m_preview->height()));
    QString caption;
    m_preview->setPixmap(QPixmap::fromImage(TemplateList::preview(id, themeId(), box, &caption)));
    m_caption->setText(id.isEmpty() ? QStringLiteral("Open a kind and pick a template.")
                                    : caption);
}

void TemplatesPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!m_filled)
        fill();
}

void TemplatesPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_filled)
        showCurrent();
}

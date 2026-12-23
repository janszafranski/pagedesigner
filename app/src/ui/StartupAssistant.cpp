#include "StartupAssistant.h"

#include "../IconLoader.h"
#include "../app/Build.h"
#include "../app/Collection.h"
#include "../app/Options.h"
#include "../asset/HowTo.h"
#include "../asset/PagePlusPack.h"
#include "../doc/Imposition.h"
#include "../doc/Units.h"
#include "Render.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPixmap>
#include <QResizeEvent>
#include <QScopedPointer>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QVector>

namespace {

const QLatin1String kOpen("Open");
const QLatin1String kNew("New Publication");
const QLatin1String kTemplates("Templates");
const QLatin1String kMine("My Templates");
const QLatin1String kLearn("Learn");
const QLatin1String kNews("News");

/** The wordmark's artwork, or a null pixmap when the brand resource is
 *  missing — which is the caller's signal to fall back to the plain text
 *  heading: the Assistant should still say what application it belongs to in
 *  a build with no picture in it. */
QPixmap bannerArt()
{
    return QPixmap(QStringLiteral(":/assets/brand/banner.png"));
}

/** The wordmark at the top of the Assistant.
 *
 *  The artwork is 1200 × 320, wider than the dialog, so it is scaled rather
 *  than shown at size — and the height follows from the artwork's own aspect
 *  ratio rather than from a token, so re-cropping the PNG cannot leave a
 *  letterboxed or clipped header behind. The scaling itself is
 *  `layOutBanner()`, every time the width changes. */
QLabel *banner(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setObjectName(QStringLiteral("startupBanner"));
    // **A banner that will not narrow is a dialog that will not narrow**, and
    // `setMinimumWidth(0)` alone does not make it narrow: a QLabel carrying a
    // pixmap answers `minimumSizeHint()` with the *pixmap's* size, and a
    // layout takes the larger of that and `minimumSize`. Measured on JAN-452
    // with only the minimum width cleared, the Assistant's layout minimum came
    // out 958 × 763 — its whole width, held open by the wordmark — so no strip
    // beside the page was ever wide enough and every cold start fell back to
    // the top-left corner, still over the page. Ignored is what actually makes
    // the hint stop counting.
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    // The picture carries the name, so the name has to reach a screen reader
    // some other way — and it is Jan's own banner from the app this one
    // replaces, the same image in both, so the marker is the only thing that
    // tells a screen-reader user which of the two opened (JAN-474).
    label->setAccessibleName(App::Build::displayName());
    return label;
}

/** A wrapped caption that answers `sizeHint()` for the width it actually has,
 *  instead of for the one `QLabel` guesses it will be given.
 *
 *  `QLabel::sizeHint()` on a word-wrapped label calls `sizeForWidth(-1)`, which
 *  picks a width out of a heuristic — roughly "a square-ish block of this much
 *  text, bounded by the screen" — and reports the height the text needs *there*.
 *  Inside a `QSplitter`'s right-hand pane that number is a work of fiction:
 *  measured on JAN-918 at 14.4pt, this caption is handed **452px** and needs
 *  **176–182px** of height in it, while its hint says **110–130**, computed at a
 *  heuristic **792–852px** it never gets. The column is told 130 and lays out
 *  for 130, so the path is **clipped**.
 *
 *  `QSizePolicy::setHeightForWidth(true)` is the documented lever for exactly
 *  this and it **does nothing here** — measured twice on JAN-918, identical
 *  geometry to the byte with the flag and without it. Height-for-width has to
 *  propagate from the item to the window through every container in between, and
 *  this label reaches the dialog through a `QSplitter` and a `QStackedWidget`:
 *  the splitter is not a layout at all and lays its children out itself, and
 *  `QStackedLayout` does not reimplement `heightForWidth()`. The chain is broken
 *  two links above the one the flag sets.
 *
 *  What those two containers *do* carry is `sizeHint()` — a splitter sums its
 *  children's, a stack takes the maximum over its pages, and the dialog's own
 *  layout minimum follows from theirs. So the hint is the lever that still
 *  reaches, and this class is that one lever pulled: the height reported is the
 *  height the text needs at the width the label has, and `resizeEvent()` asks
 *  for a fresh layout pass whenever that width changes, since the first pass is
 *  necessarily computed from a width the label did not have yet. Two passes, and
 *  the second is the right one.
 *
 *  The vertical policy is the caller's business and deliberately so: with
 *  `QSizePolicy::Minimum`, `qSmartMinSize()` takes `sizeHint().height()` as the
 *  column's floor for this item, which is what makes a true hint bind rather
 *  than merely be preferred. It is a floor on *text*, which is the one thing in
 *  that column where being made smaller means being made unreadable — the
 *  picture above it carries `Ignored` and no height floor of its own (JAN-918)
 *  precisely so that it is the thing that yields. */
class WrappedCaption : public QLabel
{
public:
    explicit WrappedCaption(QWidget *parent)
        : QLabel(parent)
    {
    }

    QSize sizeHint() const override
    {
        const QSize guessed = QLabel::sizeHint();
        // **Until a layout has actually given this label a width, `width()` is
        // not a width — it is `QWidget`'s default 100**, and a wrapped path
        // measured at 100px is twenty lines. Answering with that would inflate
        // the minimum height of the pane, of the `QStackedWidget` (which takes
        // the maximum over *every* route, including the five not on screen) and
        // so of the dialog, and the Assistant would open hundreds of pixels
        // taller than it should on every route — a worse fault than the clipped
        // caption, and in the other direction. The first pass therefore answers
        // exactly what it answered before this class existed; it is the second
        // pass, the one `resizeEvent()` asks for, that knows anything.
        if (!m_everLaidOut)
            return guessed;
        return QSize(guessed.width(), heightForWidth(width()));
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        const bool firstWidth = !m_everLaidOut;
        m_everLaidOut = true;
        // Width only, plus the first pass whatever it carried. A height change
        // is the layout having already acted on the hint, and invalidating on it
        // would be this widget answering its own answer — the width is the
        // input, and nothing above needs to re-read the hint unless it changes.
        if (firstWidth || event->oldSize().width() != event->size().width())
            updateGeometry();
    }

private:
    bool m_everLaidOut = false;
};

/** The air left round a welcome surface placed beside the page, so it reads as
 *  laid over the canvas rather than wedged against its edge. */
constexpr int kPlaceMargin = 12;

/** A page size said the way a person reads it: "210 × 297 mm". */
QString sizeLabel(const QSizeF &points)
{
    return QStringLiteral("%1 × %2 mm")
        .arg(points.width() * 25.4 / 72.0, 0, 'f', 0)
        .arg(points.height() * 25.4 / 72.0, 0, 'f', 0);
}

/** The five publication types §14.2's Paper page offers, which is also how
 *  the stock table is divided. */
struct TypeEntry
{
    const char *label;
    Doc::Impose::Kind kind;
};

const TypeEntry kTypes[] = {
    {"Regular — pages, one per sheet", Doc::Impose::Kind::Regular},
    {"Booklet — folded and stitched", Doc::Impose::Kind::Booklet},
    {"Small — cards, labels, tags", Doc::Impose::Kind::Small},
    {"Large — banners and posters", Doc::Impose::Kind::Large},
    {"Folded — cards and leaflets", Doc::Impose::Kind::Folded},
};

const QVector<Doc::Impose::Stock> &stockFor(Doc::Impose::Kind kind)
{
    switch (kind) {
    case Doc::Impose::Kind::Small:
        return Doc::Impose::smallPublications();
    case Doc::Impose::Kind::Large:
        return Doc::Impose::largePublications();
    case Doc::Impose::Kind::Folded:
        return Doc::Impose::foldedPublications();
    case Doc::Impose::Kind::Regular:
    case Doc::Impose::Kind::Booklet:
        break;
    }
    return Doc::Impose::paperSizes();
}

} // namespace

QStringList StartupAssistant::routes()
{
    return {kOpen, kNew, kTemplates, kMine, kLearn, kNews};
}

StartupAssistant::StartupAssistant(QWidget *parent, const QStringList &recentFiles)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("startupAssistant"));
    // The Assistant is the first thing a person meets on launch, and both
    // apps open one, so this window says which (JAN-474). The wordmark below
    // is left alone: it is a picture, and what it should say is a design
    // question rather than this one.
    setWindowTitle(App::Build::displayName());
    // §14.1 calls it full-window. A dialog that opens at the size of the
    // window behind it is the same thing without taking the window away.
    //
    // **The height is 763 and not the 620 this line carried until JAN-948, and
    // that is not a cancelling-out of JAN-948's own fix.** 620 was never the
    // height this surface opened at. The Templates preview had a hard
    // `setMinimumHeight(300)` (see `buildTemplates()`), which held the dialog's
    // layout minimum at 763; `MainWindowApp.cpp` sizes the welcome surface with
    // `placeCentred(desk, want, m_panel->minimumSizeHint())`, so the minimum
    // won and 620 was dead. Measured: the Assistant opened `960x763` with the
    // preview 300px tall.
    //
    // Removing that floor is the whole of JAN-948, and on its own it would have
    // let this open at 620 — where the preview gets 157px, because the 143 the
    // dialog loses all come out of the one item in that column with stretch on
    // it. That halves the template picture on the route the Assistant opens on,
    // which is a visible change to what Jan sees and the opposite direction
    // from JAN-745 ("no templates on welcome screen"). It is not what JAN-948
    // asked for, so it is not taken.
    //
    // The two numbers are different mechanisms and only one of them was the
    // fault. A `setMinimumHeight` on the preview is a floor `setGeometry()`
    // clamps back up to, so the picture was *drawn through* the caption under
    // it rather than giving the pixels up. A `resize()` here is a preference:
    // the layout honours it when there is room and yields from the preview when
    // there is not — measured at 14.4pt, the preview shrinks and nothing
    // overlaps, which is exactly what the floor refused to do. So the height
    // the dialog has in fact been opening at is now *asked for* rather than
    // inherited from a clamp, and shrinking it is a one-line decision somebody
    // can take on its own evidence instead of a side effect of this one.
    resize(960, 763);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    // The wordmark, the width of the dialog's content. Jan's own banner from
    // the app this one replaces: the Assistant is the first thing a person
    // meets, and a bold string of text is not a title page.
    m_bannerArt = bannerArt();
    m_bannerMargin = 2 * layout->contentsMargins().left();
    QLabel *art = m_bannerArt.isNull() ? nullptr : banner(this);
    if (art) {
        m_banner = art;
        layout->addWidget(art);
        layOutBanner();
    }

    auto *header = new QHBoxLayout;
    if (!art) {
        auto *title = new QLabel(QStringLiteral("just a… PAGEdesigner"), this);
        QFont big = title->font();
        big.setPointSizeF(big.pointSizeF() * 1.6);
        big.setBold(true);
        title->setFont(big);
        header->addWidget(title);
    }
    header->addStretch(1);
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("startupSearch"));
    m_search->setPlaceholderText(
        QStringLiteral("Search publications, page sizes and templates"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(320);
    header->addWidget(m_search);
    layout->addLayout(header);

    auto *body = new QHBoxLayout;
    body->setSpacing(10);

    m_routes = new QListWidget(this);
    m_routes->setObjectName(QStringLiteral("startupRoutes"));
    m_routes->setFixedWidth(180);
    for (const QString &route : routes())
        new QListWidgetItem(route, m_routes);
    body->addWidget(m_routes);

    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("startupStack"));
    m_stack->addWidget(buildOpen(recentFiles));
    m_stack->addWidget(buildNew());
    m_stack->addWidget(buildTemplates());
    m_stack->addWidget(buildMyTemplates());
    m_stack->addWidget(buildLearn());
    m_stack->addWidget(buildNews());

    // The search results are a sixth page the route list does not show: typing
    // is a route of its own, and leaving the Templates tree on screen while
    // showing results somewhere else would be two answers to one question.
    m_resultsPage = new QWidget(this);
    auto *resultsLayout = new QVBoxLayout(m_resultsPage);
    resultsLayout->setContentsMargins(0, 0, 0, 0);
    auto *resultsLabel = new QLabel(QStringLiteral("Matches"), m_resultsPage);
    resultsLayout->addWidget(resultsLabel);
    m_results = new QListWidget(m_resultsPage);
    m_results->setObjectName(QStringLiteral("startupResults"));
    resultsLayout->addWidget(m_results, 1);
    m_stack->addWidget(m_resultsPage);

    body->addWidget(m_stack, 1);
    layout->addLayout(body, 1);

    auto *footer = new QHBoxLayout;
    m_showOnLaunch = new QCheckBox(
        QStringLiteral("Show this when PAGEdesigner opens"), this);
    m_showOnLaunch->setObjectName(QStringLiteral("startupShowOnLaunch"));
    m_showOnLaunch->setChecked(App::preferences().showStartupAssistant);
    footer->addWidget(m_showOnLaunch);
    footer->addStretch(1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Not now"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    footer->addWidget(buttons);
    layout->addLayout(footer);

    connect(m_routes, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_stack->count() - 1)
            m_stack->setCurrentIndex(row);
    });
    connect(m_search, &QLineEdit::textChanged, this, [this] { runSearch(); });
    connect(m_results, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (!item)
            return;
        const QString kind = item->data(Qt::UserRole).toString();
        const QString value = item->data(Qt::UserRole + 1).toString();
        Choice chosen;
        if (kind == QLatin1String("file")) {
            chosen.kind = Choice::Kind::OpenFile;
            chosen.path = value;
        } else if (kind == QLatin1String("template")) {
            chosen.kind = Choice::Kind::Template;
            chosen.templateId = value;
        } else if (kind == QLatin1String("pageplus")) {
            chosen.kind = Choice::Kind::PagePlusTemplate;
            chosen.pagePlusKey = value;
        } else if (kind == QLatin1String("templatefile")) {
            chosen.kind = Choice::Kind::TemplateFile;
            chosen.path = value;
        } else if (kind == QLatin1String("stock")) {
            chosen.kind = Choice::Kind::NewPublication;
            if (const Doc::Impose::Stock *stock = Doc::Impose::stock(value)) {
                chosen.setup = App::preferences().newPublication;
                chosen.setup.applyStock(*stock);
            }
        } else {
            return;
        }
        accept(chosen);
    });

    // Templates, and not the first route in the list. Jan's review of 18
    // December reads "no templates on welcome screen (like it should as in
    // WEB's welcome)" — and WEBcreator's welcome opens on its template
    // gallery, so its templates are the first thing there (JAN-745). The
    // routes keep §14.1's order, which the user guide is written from; what
    // changes is which of them the Assistant opens on, because a route three
    // rows down that nobody clicks is a route nobody has.
    m_routes->setCurrentRow(routes().indexOf(kTemplates));
}

void StartupAssistant::layOutBanner()
{
    if (!m_banner || m_bannerArt.isNull())
        return;
    const int content = qMax(1, width() - m_bannerMargin);
    if (m_banner->pixmap().width() == content)
        return;
    m_banner->setPixmap(m_bannerArt.scaledToWidth(content, Qt::SmoothTransformation));
    m_banner->setFixedHeight(
        int(qreal(m_bannerArt.height()) * content / m_bannerArt.width()));
}

void StartupAssistant::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    layOutBanner();
}

QRect StartupAssistant::placeCentred(const QSize &host, const QSize &want,
                                     const QSize &least)
{
    const QRect inside(kPlaceMargin, kPlaceMargin,
                       qMax(0, host.width() - 2 * kPlaceMargin),
                       qMax(0, host.height() - 2 * kPlaceMargin));
    // What it will actually be, which is not always what it asked for: a
    // surface cannot be laid out below its own minimum, so a @a want smaller
    // than @a least in either direction is arithmetic about a size that can
    // never exist. Measured on JAN-452 the Assistant asks for 960 × 620 and
    // has a minimum *height* of 789. That mattered then because a surface
    // reserved 620 of a strip and then handed 789 hung out of it; it still
    // matters now, because a rectangle centred on a height it will not have is
    // a rectangle centred on nothing.
    const QSize asked = want.expandedTo(least);
    // The size it may have at most: what it asked for, or the room there is.
    const QSize fits(qMin(asked.width(), inside.width()),
                     qMin(asked.height(), inside.height()));

    // Centre it in the host, then clamp back inside the margin. The clamp is
    // not belt and braces: `fits` is capped at `inside`, so the centred origin
    // can only fall short of `inside.topLeft()` when the host is smaller than
    // twice the margin — a window too small for a welcome screen at all, where
    // the honest answer is the top left rather than a negative coordinate.
    const int x = qMax(inside.left(), inside.left() + (inside.width() - fits.width()) / 2);
    const int y = qMax(inside.top(), inside.top() + (inside.height() - fits.height()) / 2);
    return QRect(QPoint(x, y), fits);
}

bool StartupAssistant::showOnLaunch() const
{
    return m_showOnLaunch->isChecked();
}

void StartupAssistant::showRoute(const QString &route)
{
    const int index = routes().indexOf(route);
    if (index >= 0)
        m_routes->setCurrentRow(index);
}

QString StartupAssistant::route() const
{
    if (m_stack->currentWidget() == m_resultsPage)
        return QStringLiteral("Search");
    const int index = m_stack->currentIndex();
    return index >= 0 && index < routes().size() ? routes().at(index) : QString();
}

void StartupAssistant::search(const QString &query)
{
    m_search->setText(query);
}

int StartupAssistant::searchResultCount() const
{
    return m_results->count();
}

int StartupAssistant::templateCount() const
{
    int rows = 0;
    const auto walk = [&rows](QTreeWidgetItem *node, auto &&self) -> void {
        for (int i = 0; i < node->childCount(); ++i) {
            if (!node->child(i)->data(0, Qt::UserRole).toString().isEmpty())
                ++rows;
            self(node->child(i), self);
        }
    };
    for (int i = 0; i < m_templates->topLevelItemCount(); ++i)
        walk(m_templates->topLevelItem(i), walk);
    return rows;
}

int StartupAssistant::pagePlusCount() const
{
    return m_pagePlusCount;
}

// --------------------------------------------------------------------- Open

QWidget *StartupAssistant::buildOpen(const QStringList &recentFiles)
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addWidget(new QLabel(QStringLiteral("Recent publications"), page));
    m_recent = new QListWidget(page);
    m_recent->setObjectName(QStringLiteral("startupRecent"));
    for (const QString &path : recentFiles) {
        auto *item = new QListWidgetItem(QFileInfo(path).fileName(), m_recent);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
        // A file that has gone is shown and disabled rather than hidden: the
        // history is a record of what you worked on, and silently dropping a
        // row makes an unplugged drive look like lost work.
        if (!QFileInfo(path).isFile()) {
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
            item->setText(QStringLiteral("%1 — not found")
                              .arg(QFileInfo(path).fileName()));
        }
    }
    if (m_recent->count() == 0)
        layout->addWidget(new QLabel(QStringLiteral("Nothing yet."), page));
    layout->addWidget(m_recent, 1);

    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(Icons::icon(QStringLiteral("std-open")),
                                 QStringLiteral("Open"), page);
    open->setObjectName(QStringLiteral("startupOpenRecent"));
    auto *browse = new QPushButton(Icons::icon(QStringLiteral("act-browse")),
                                   QStringLiteral("Browse…"), page);
    browse->setObjectName(QStringLiteral("startupBrowse"));
    // `File ▸ Import ▸ From Canva…` has been there since the bridge landed, and
    // Jan asked for it again on JAN-895 — he had not found it, which is a
    // discoverability fault and not a missing feature. So it is offered on the
    // way in as well, where somebody arriving with a Canva export is actually
    // looking. No icon: the menu item it mirrors carries none either, and there
    // is no Canva mark in `assets/icons/` to carry (JAN-896).
    auto *canva = new QPushButton(QStringLiteral("From Canva…"), page);
    canva->setObjectName(QStringLiteral("startupImportCanva"));
    canva->setToolTip(QStringLiteral("Import a Canva export — a .pptx, a picture "
                                     "or a PDF."));
    buttons->addWidget(open);
    buttons->addWidget(browse);
    buttons->addWidget(canva);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    const auto openCurrent = [this] {
        const QListWidgetItem *item = m_recent->currentItem();
        if (!item || !(item->flags() & Qt::ItemIsEnabled))
            return;
        Choice chosen;
        chosen.kind = Choice::Kind::OpenFile;
        chosen.path = item->data(Qt::UserRole).toString();
        accept(chosen);
    };
    connect(open, &QPushButton::clicked, this, openCurrent);
    connect(m_recent, &QListWidget::itemActivated, this, openCurrent);
    connect(browse, &QPushButton::clicked, this, [this] {
        // An empty path means "the window's own Open dialog", which already
        // knows every format it can read.
        Choice chosen;
        chosen.kind = Choice::Kind::OpenFile;
        accept(chosen);
    });
    connect(canva, &QPushButton::clicked, this, [this] {
        // No file dialog here. The window's own importer asks which file, and
        // asking twice would mean two Canva filters to keep in step.
        Choice chosen;
        chosen.kind = Choice::Kind::ImportFromCanva;
        accept(chosen);
    });
    return page;
}

// ---------------------------------------------------------- New Publication

QWidget *StartupAssistant::buildNew()
{
    auto *page = new QWidget(this);
    auto *layout = new QGridLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    int row = 0;
    layout->addWidget(new QLabel(QStringLiteral("Publication type"), page), row, 0);
    m_type = new QComboBox(page);
    m_type->setObjectName(QStringLiteral("startupType"));
    for (const TypeEntry &entry : kTypes)
        m_type->addItem(QString::fromLatin1(entry.label));
    layout->addWidget(m_type, row++, 1);

    layout->addWidget(new QLabel(QStringLiteral("Size"), page), row, 0);
    m_stock = new QComboBox(page);
    m_stock->setObjectName(QStringLiteral("startupStock"));
    layout->addWidget(m_stock, row++, 1);

    layout->addWidget(new QLabel(QStringLiteral("Orientation"), page), row, 0);
    m_orientation = new QComboBox(page);
    m_orientation->setObjectName(QStringLiteral("startupOrientation"));
    m_orientation->addItems({QStringLiteral("Portrait"), QStringLiteral("Landscape")});
    layout->addWidget(m_orientation, row++, 1);

    m_newSummary = new QLabel(page);
    m_newSummary->setObjectName(QStringLiteral("startupNewSummary"));
    m_newSummary->setWordWrap(true);
    layout->addWidget(m_newSummary, row++, 0, 1, 2);

    auto *create = new QPushButton(Icons::icon(QStringLiteral("std-new")),
                                   QStringLiteral("Create"), page);
    create->setObjectName(QStringLiteral("startupCreate"));
    layout->addWidget(create, row++, 0, 1, 2);
    layout->setRowStretch(row, 1);

    const auto fillStock = [this] {
        const Doc::Impose::Kind kind = kTypes[m_type->currentIndex()].kind;
        const QSignalBlocker block(m_stock);
        m_stock->clear();
        for (const Doc::Impose::Stock &stock : stockFor(kind)) {
            m_stock->addItem(QStringLiteral("%1 — %2").arg(
                                 stock.name, sizeLabel(QSizeF(stock.width, stock.height))),
                             stock.id);
        }
    };
    const auto describe = [this] {
        const Doc::Impose::Stock *stock = Doc::Impose::stock(m_stock->currentData().toString());
        if (!stock) {
            m_newSummary->clear();
            return;
        }
        QSizeF size(stock->width, stock->height);
        if (m_orientation->currentIndex() == 1)
            size.transpose();
        m_newSummary->setText(
            QStringLiteral("%1, %2. Margins and bleed come from your preferences and can be "
                           "changed at any time in File ▸ Publication Setup.")
                .arg(stock->name, sizeLabel(size)));
    };
    connect(m_type, &QComboBox::currentIndexChanged, this, [fillStock, describe] {
        fillStock();
        describe();
    });
    connect(m_stock, &QComboBox::currentIndexChanged, this, describe);
    connect(m_orientation, &QComboBox::currentIndexChanged, this, describe);
    connect(create, &QPushButton::clicked, this, [this] {
        Choice chosen;
        chosen.kind = Choice::Kind::NewPublication;
        chosen.setup = App::preferences().newPublication;
        if (const Doc::Impose::Stock *stock = Doc::Impose::stock(m_stock->currentData().toString()))
            chosen.setup.applyStock(*stock, m_orientation->currentIndex() == 1);
        accept(chosen);
    });

    fillStock();
    describe();
    return page;
}

// ---------------------------------------------------------------- Templates

QWidget *StartupAssistant::buildTemplates()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *split = new QSplitter(Qt::Horizontal, page);
    m_templates = new QTreeWidget(split);
    m_templates->setObjectName(QStringLiteral("startupTemplates"));
    m_templates->setHeaderHidden(true);
    split->addWidget(m_templates);

    auto *right = new QWidget(split);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(10, 0, 0, 0);

    m_preview = new QLabel(right);
    m_preview->setObjectName(QStringLiteral("startupPreview"));
    m_preview->setAlignment(Qt::AlignCenter);
    // A width floor and **no height floor**, which is JAN-948 finishing what
    // JAN-918 did for My Templates next door. This was `setMinimumSize(240,
    // 300)`, directly above the comment saying the preview "fits the pane it is
    // given" — and a minimum height is not a preference a layout can trade
    // away, it is a floor `QWidget::setGeometry()` clamps back up to. The
    // preview is the stretch item of this column (`addWidget(…, 1)`), so what
    // it should get is whatever the caption, the Theme row and the button
    // leave; what it actually got was 300 regardless, drawn straight through
    // the caption below it.
    //
    // Measured on this route rather than carried over by analogy, in a dialog
    // held at its own minimum height with nowhere else to go: at the 9pt chrome
    // font there were 6px of clearance (preview bottom 602, caption top 608),
    // and at 14.4pt the preview was still drawn `536,322 452x300` against a
    // caption at `536,598 452x78` — **24px of the wrapped caption under the
    // picture**. This route is the more exposed of the two, not the less: its
    // column carries a Theme row that My Templates has not, so there is one
    // more fixed-height item competing for the same height.
    //
    // Dropping the floor is what lets the picture give those pixels up. It does
    // not shrink the preview anywhere it was not already being overrun —
    // wherever the column has room for 300, the stretch item still fills it.
    m_preview->setMinimumWidth(240);
    // **And a height floor again, at 120 — which is JAN-957, and is not the 300
    // this file spent two cards taking out.** The paragraph above is still true
    // about 300; what it got wrong is *why* that floor overlapped, and the
    // difference is what makes 120 safe.
    //
    // A `setMinimumHeight` is two things at once. It is a clamp
    // `QWidget::setGeometry()` applies to this widget, and it is also a term in
    // the column's layout minimum — `qSmartMinSize()` applies an explicit
    // minimum *after* its `Ignored` test, so a floor counts towards the dialog's
    // own minimum even under the policy below. Those two only disagree when the
    // dialog can be laid out shorter than the floor's own column needs, and
    // before JAN-949 it could: the caption contributed a *lying* 130 where its
    // text needed 182, so the layout minimum came out 52px short of the truth,
    // the clamp held the picture at 300 anyway, and the shortfall was paid by
    // drawing the picture through the caption. **The floor was never the fault.
    // The false caption hint was**, and the 300 only made it visible.
    //
    // With `WrappedCaption` on both routes the caption contributes the height it
    // actually needs, so the layout minimum now covers caption + preview floor +
    // Theme row + button honestly, and a clamp at 120 never fires in anger.
    // What it does instead is stop the other end: once the caption's floor is
    // true and the picture is the only item with stretch, the picture absorbs
    // the whole of every shortfall and at 14.4pt the My Templates preview was
    // measured at **452x0** — a thumbnail that renders as nothing. That is the
    // intended priority applied to its limit, and it is still a visible fault to
    // anyone running an accessibility font scale.
    //
    // 120 and not 240: 240 is this column's *comfortable* height, asserted at
    // the size the dialog opens at, and a floor there would be a floor at the
    // preferred size, which is the JAN-918 mistake with a smaller number. 120 is
    // half of it, within 5px of the 125 this preview actually had before
    // JAN-948 — the last state measured with a readable thumbnail in it. It also
    // leaves the two floors in the order JAN-918 chose, in the only sense that
    // survives both being terms in the same layout minimum: the caption's floor
    // is whatever its text needs and is therefore never traded away, while the
    // picture's is a small fixed number it may sit well above whenever the
    // column has room.
    //
    // The cost, measured rather than estimated, at 14.4pt with each dialog
    // pinned at its own minimum:
    //
    //              preview   dialog minimum
    //   Templates    452x120     583x660
    //   My Templates 452x131     583x807   (was 452x0 in 583x676)
    //
    // So on My Templates this buys back a 131px thumbnail for 131px of dialog
    // minimum, and that lands **6px above the 801** the route had before JAN-948
    // rather than below it — the one number here that is worse than the state
    // this file started from, and it is 6px. A dialog 131px taller is usable; a
    // thumbnail of zero height is not.
    m_preview->setMinimumHeight(120);
    // Ignored both ways: the preview fits the pane it is given rather than the
    // pane growing to fit a 400px JPEG and shoving the tree out of the dialog.
    m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    rightLayout->addWidget(m_preview, 1);

    // `WrappedCaption` and `Minimum`, the same pair My Templates next door got
    // on JAN-949, and this is **JAN-952**: that card fixed one of the two routes
    // and said so, leaving this one as a plain `QLabel` whose `sizeHint()` is
    // computed at a heuristic width it never gets. Measured here at 14.4pt, the
    // caption is handed 452px and needs 176-182px of height in it while its hint
    // says 110-130 — and the hint is the only number the column is ever told, so
    // the caption came out *short* and the template's name and size were
    // **clipped**. The class comment at the top of this file has the numbers and
    // says why `setHeightForWidth` cannot reach through the `QSplitter` and
    // `QStackedWidget` in between.
    //
    // This route is the more exposed of the two and not the less: its column
    // carries a Theme row My Templates has not, so there is one more fixed item
    // competing for the same height — and it is the route the Assistant opens
    // on.
    m_templateCaption = new WrappedCaption(right);
    m_templateCaption->setObjectName(QStringLiteral("startupTemplateCaption"));
    m_templateCaption->setWordWrap(true);
    m_templateCaption->setAlignment(Qt::AlignTop);
    // The `setMinimumHeight(48)` this replaces was the symptom's own workaround
    // and had to go with it: a fixed 48 is both too much at the chrome font,
    // where one line of a template name needs less, and far too little at 14.4pt,
    // where the path needs 182 — a floor that is wrong in both directions is a
    // floor that is carrying no information. `Minimum` is the floor now, and
    // `qSmartMinSize()` reads it off `sizeHint().height()`, so the floor is
    // whatever the text actually needs at the width it actually has.
    m_templateCaption->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    rightLayout->addWidget(m_templateCaption);

    auto *themeRow = new QHBoxLayout;
    themeRow->addWidget(new QLabel(QStringLiteral("Theme"), right));
    m_theme = new QComboBox(right);
    m_theme->setObjectName(QStringLiteral("startupTheme"));
    m_theme->addItem(QStringLiteral("As designed"), QString());
    for (const Asset::Theme &theme : Asset::themes())
        m_theme->addItem(theme.name, theme.id);
    m_theme->setToolTip(QStringLiteral(
        "The colours the template is built in. Format ▸ Colour Schemes can swap it for "
        "any of the others afterwards."));
    themeRow->addWidget(m_theme, 1);
    rightLayout->addLayout(themeRow);

    m_useTemplate = new QPushButton(Icons::icon(QStringLiteral("std-new")),
                                    QStringLiteral("Start from this template"), right);
    m_useTemplate->setObjectName(QStringLiteral("startupUseTemplate"));
    rightLayout->addWidget(m_useTemplate);

    split->addWidget(right);
    split->setSizes({360, 520});
    layout->addWidget(split, 1);

    connect(m_templates, &QTreeWidget::currentItemChanged, this,
            [this] { showTemplatePreview(); });
    connect(m_theme, &QComboBox::currentIndexChanged, this,
            [this] { showTemplatePreview(); });
    connect(m_templates, &QTreeWidget::itemActivated, this,
            [this] { m_useTemplate->click(); });
    connect(m_useTemplate, &QPushButton::clicked, this, [this] {
        const QTreeWidgetItem *item = m_templates->currentItem();
        if (!item)
            return;
        const QString id = item->data(0, Qt::UserRole).toString();
        if (id.isEmpty())
            return;
        Choice chosen;
        if (id.startsWith(QLatin1String("ppp:"))) {
            chosen.kind = Choice::Kind::PagePlusTemplate;
            chosen.pagePlusKey = id.mid(4);
        } else if (id.startsWith(QLatin1String("theme:"))) {
            // A theme row makes a publication of several layouts, which is
            // parity K's "use several layouts as new pages".
            chosen.kind = Choice::Kind::Theme;
            chosen.themeId = id.mid(6);
            for (const Asset::Template &one : Asset::templates())
                chosen.templateIds.append(one.id);
        } else {
            chosen.kind = Choice::Kind::Template;
            chosen.templateId = id;
            chosen.themeId = m_theme->currentData().toString();
        }
        accept(chosen);
    });

    fillTemplateTree();
    return page;
}

void StartupAssistant::fillTemplateTree()
{
    m_templates->clear();
    m_pagePlusCount = 0;

    const auto leaf = [](QTreeWidgetItem *under, const QString &label, const QString &id,
                         const QString &tip) {
        auto *item = new QTreeWidgetItem(under, {label});
        item->setData(0, Qt::UserRole, id);
        item->setToolTip(0, tip);
        return item;
    };

    // The design templates, by family and kind.
    auto *designs = new QTreeWidgetItem(m_templates, {QStringLiteral("Design Templates")});
    for (const QString &family : Asset::templateFamilies()) {
        auto *familyNode = new QTreeWidgetItem(designs, {family});
        for (const Asset::Template &one : Asset::templates()) {
            if (one.family != family)
                continue;
            leaf(familyNode, QStringLiteral("%1 — %2").arg(one.kind, one.name), one.id,
                 QStringLiteral("%1 · %2").arg(one.name, sizeLabel(one.page)));
        }
        familyNode->setExpanded(true);
    }
    designs->setExpanded(true);

    // Theme layouts: a theme, and every layout in it as a page.
    auto *themes = new QTreeWidgetItem(m_templates, {QStringLiteral("Theme Layouts")});
    for (const Asset::Theme &theme : Asset::themes()) {
        leaf(themes, theme.name, QStringLiteral("theme:%1").arg(theme.id),
             QStringLiteral("Every layout as a page, in %1 — %2 headings, %3 text")
                 .arg(theme.name, theme.headingFamily, theme.bodyFamily));
    }

    // The user's own, from File ▸ Save as Template. Named for where they came
    // from rather than "My Templates", which since JAN-285 is the route next
    // door: two things under one name is how a person looks in the wrong one.
    const QVector<Asset::Template> mine = Asset::userTemplates();
    if (!mine.isEmpty()) {
        auto *node =
            new QTreeWidgetItem(m_templates, {QStringLiteral("Saved from a Publication")});
        // One branch per category, in the order userTemplates() sorts them —
        // General first — so a category is the folder he filed it in.
        QTreeWidgetItem *category = nullptr;
        for (const Asset::Template &one : mine) {
            if (!category || category->text(0) != one.kind) {
                category = new QTreeWidgetItem(node, {one.kind});
                category->setExpanded(true);
            }
            leaf(category, one.name, one.id, sizeLabel(one.page));
        }
        node->setExpanded(true);
    }

    // And Jan's 698, when the archive is on this machine. The section is
    // absent otherwise — not empty, and not a list of templates that cannot be
    // opened (docs/CLEAN-ROOM.md).
    if (Asset::PagePlus::available()) {
        auto *pack = new QTreeWidgetItem(
            m_templates,
            {QStringLiteral("PagePlus Templates  ·  %1")
                 .arg(Asset::PagePlus::entries().size())});
        for (const QString &family : Asset::PagePlus::families()) {
            auto *familyNode = new QTreeWidgetItem(pack, {family});
            for (const QString &packName : Asset::PagePlus::packs(family)) {
                auto *packNode = new QTreeWidgetItem(familyNode, {packName});
                for (const QString &group : Asset::PagePlus::groups(family, packName)) {
                    // A group of "" means the templates hang off the pack
                    // itself, which is the common case.
                    QTreeWidgetItem *under = packNode;
                    if (!group.isEmpty())
                        under = new QTreeWidgetItem(packNode, {group});
                    for (const Asset::PagePlus::Entry &entry :
                         Asset::PagePlus::entriesIn(family, packName, group)) {
                        leaf(under, entry.labelInPack(),
                             QStringLiteral("ppp:%1").arg(entry.key),
                             QStringLiteral("%1 — %2, %3 page(s)")
                                 .arg(entry.name, sizeLabel(entry.millimetres * 72.0 / 25.4))
                                 .arg(entry.spreads));
                        ++m_pagePlusCount;
                    }
                }
            }
        }
    }

    // Open on the first real template, so the preview pane is never empty.
    if (designs->childCount() > 0 && designs->child(0)->childCount() > 0)
        m_templates->setCurrentItem(designs->child(0)->child(0));
}

void StartupAssistant::showTemplatePreview()
{
    const QTreeWidgetItem *item = m_templates->currentItem();
    const QString id = item ? item->data(0, Qt::UserRole).toString() : QString();
    m_useTemplate->setEnabled(!id.isEmpty());
    m_theme->setEnabled(!id.isEmpty() && !id.startsWith(QLatin1String("ppp:"))
                        && !id.startsWith(QLatin1String("theme:")));
    if (id.isEmpty()) {
        m_preview->clear();
        m_templateCaption->clear();
        return;
    }

    const QSize box = m_preview->size().isEmpty() ? QSize(240, 300) : m_preview->size();

    if (id.startsWith(QLatin1String("ppp:"))) {
        // Serif's own preview JPEG, from the archive. We do not re-render a
        // `.ppp` to make a thumbnail: the preview is already generated for
        // every one of the 698, which is what parity K says.
        const Asset::PagePlus::Entry entry = Asset::PagePlus::entry(id.mid(4));
        const QString preview = Asset::PagePlus::previewPath(entry);
        QPixmap pixmap(preview);
        m_preview->setPixmap(pixmap.isNull()
                                 ? QPixmap()
                                 : pixmap.scaled(box, Qt::KeepAspectRatio,
                                                 Qt::SmoothTransformation));
        m_templateCaption->setText(
            QStringLiteral("%1\n%2, %3 page(s). Opening it imports the PagePlus "
                           "publication onto a new, unsaved publication — the original is "
                           "never written to.")
                .arg(entry.name, sizeLabel(entry.millimetres * 72.0 / 25.4))
                .arg(entry.spreads));
        if (pixmap.isNull() && preview.isEmpty())
            m_templateCaption->setText(m_templateCaption->text()
                                       + QStringLiteral("\n(no preview in the archive)"));
        return;
    }

    if (id.startsWith(QLatin1String("theme:"))) {
        const Asset::Theme theme = Asset::themeFor(id.mid(6));
        const QVector<Asset::Template> layouts = Asset::layoutsFor(theme);
        m_preview->setPixmap(QPixmap::fromImage(
            Asset::preview(Asset::templateDesign(layouts.isEmpty() ? QString()
                                                                   : layouts.first().id),
                           box, true)));
        m_templateCaption->setText(
            QStringLiteral("%1 — %2 layouts, one per page, in %3 headings and %4 text. "
                           "Delete the pages you do not want.")
                .arg(theme.name)
                .arg(layouts.size())
                .arg(theme.headingFamily, theme.bodyFamily));
        return;
    }

    const Asset::Template one = Asset::templateFor(id);
    Asset::Design design = Asset::templateDesign(id);
    // The preview is drawn in the chosen theme's colours, because that is what
    // the user will get — a swatch of the template as designed beside a
    // document in another scheme would be a lie.
    const QString themeId = m_theme->currentData().toString();
    QImage image;
    if (themeId.isEmpty()) {
        image = Asset::preview(design, box, true);
    } else {
        // Rendered through a publication so the scheme resolves: a scheme
        // colour is a *number*, and nothing but a publication knows what the
        // numbers mean.
        QScopedPointer<Doc::Publication> publication(
            Asset::createFromTemplate(id, themeId));
        if (!publication.isNull())
            image = Render::thumbnail(publication.data(), 0, box);
    }
    m_preview->setPixmap(QPixmap::fromImage(image));
    m_templateCaption->setText(QStringLiteral("%1 · %2 · %3")
                                   .arg(one.name, one.kind, sizeLabel(one.page)));
}

// ------------------------------------------------------------- My Templates

QWidget *StartupAssistant::buildMyTemplates()
{
    m_myFolder = App::preferences().myTemplatesFolder;

    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *header = new QHBoxLayout;
    auto *blurb = new QLabel(
        QStringLiteral("Templates of your own, from a folder you choose."), page);
    blurb->setWordWrap(true);
    header->addWidget(blurb, 1);
    auto *choose = new QPushButton(Icons::icon(QStringLiteral("act-browse")),
                                   QStringLiteral("Choose folder…"), page);
    choose->setObjectName(QStringLiteral("startupMyFolderChoose"));
    header->addWidget(choose);
    // Look Again rather than a watcher on the folder: the folder may be on a
    // drive that is not plugged in, and a file-system watcher cannot watch a
    // path that does not exist. A button a person presses after plugging the
    // drive in is the honest mechanism.
    m_myRefresh = new QPushButton(QStringLiteral("Look again"), page);
    m_myRefresh->setObjectName(QStringLiteral("startupMyFolderRefresh"));
    header->addWidget(m_myRefresh);
    layout->addLayout(header);

    m_myFolderPath = new QLabel(page);
    m_myFolderPath->setObjectName(QStringLiteral("startupMyFolderPath"));
    m_myFolderPath->setWordWrap(true);
    m_myFolderPath->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_myFolderPath);

    // Two faces, one route: the sentence, or the list. Not a list that happens
    // to be empty — an empty list is not an explanation.
    m_myStack = new QStackedWidget(page);
    m_myStack->setObjectName(QStringLiteral("startupMyStack"));

    m_myMessage = new QLabel(m_myStack);
    m_myMessage->setObjectName(QStringLiteral("startupMyMessage"));
    m_myMessage->setWordWrap(true);
    m_myMessage->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_myMessage->setTextFormat(Qt::PlainText);
    m_myStack->addWidget(m_myMessage);

    // The same splitter, tree, preview, caption and button as the Templates
    // route: this is a route beside that one and not a panel bolted on
    // somewhere else in the dialog.
    auto *split = new QSplitter(Qt::Horizontal, m_myStack);
    m_myTemplates = new QTreeWidget(split);
    m_myTemplates->setObjectName(QStringLiteral("startupMyTemplates"));
    m_myTemplates->setHeaderHidden(true);
    split->addWidget(m_myTemplates);

    auto *right = new QWidget(split);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(10, 0, 0, 0);

    m_myPreview = new QLabel(right);
    m_myPreview->setObjectName(QStringLiteral("startupMyPreview"));
    m_myPreview->setAlignment(Qt::AlignCenter);
    // A width floor but **no height floor**, which is the difference from the
    // Templates route next door and is JAN-918. The preview is the stretch item
    // of this column, so what it gets is whatever the caption and the button
    // leave — and a `setMinimumHeight(300)` is not a preference a layout can
    // trade away, it is a floor `QWidget::setGeometry()` clamps back up to.
    // Given a 292px slot the preview was still *drawn* 300 tall and the path
    // was painted through the bottom of the picture: measured on a runner with
    // only DejaVu, `preview 536,360 452x300 overlaps caption 536,652 452x84`,
    // in a dialog already at its own minimum height with nowhere else to go.
    // Dropping the floor is what lets the picture give up those 8px instead,
    // and it does not shrink the preview anywhere it was not already being
    // overrun: `addWidget(…, 1)` makes this the item the spare height goes to,
    // so wherever the column had room for 300 the preview still fills it.
    m_myPreview->setMinimumWidth(240);
    // The same 120px floor as the Templates route, for the same reason and with
    // the reasoning written out there (JAN-957). This is the route the 452x0 was
    // actually measured on: this column has no Theme row, so its dialog minimum
    // fell furthest when JAN-948 landed, and it was the picture here that
    // absorbed the whole 125px of it.
    m_myPreview->setMinimumHeight(120);
    m_myPreview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    rightLayout->addWidget(m_myPreview, 1);

    // `WrappedCaption` and not a plain `QLabel`, which is JAN-949: a wrapped
    // label's own `sizeHint()` is computed at a heuristic width, and in this
    // pane that width is roughly twice the 452px the label is actually given,
    // so the column is told to lay out for 130px where the path needs 176–182
    // and the text is **clipped**. The class comment at the top of this file has
    // the numbers and says why `setHeightForWidth` cannot reach through the
    // `QSplitter` and `QStackedWidget` in between.
    m_myCaption = new WrappedCaption(right);
    m_myCaption->setObjectName(QStringLiteral("startupMyCaption"));
    m_myCaption->setWordWrap(true);
    m_myCaption->setAlignment(Qt::AlignTop);
    // `Minimum` rather than the fixed 48 the Templates route next door uses,
    // and the difference is this caption's second line: it carries the
    // template's whole path, which wraps to three lines where a template name
    // is one. Given 48 and needing 85, the label did not grow and the
    // preview's own 300 did not shrink — the two *overlapped*, and the path
    // was drawn straight through the picture. A wrapped label knows its own
    // height for the width it is given, and it has to be believed. `Minimum` is
    // how it gets believed: `qSmartMinSize()` reads `sizeHint().height()` as
    // this item's floor, so a hint that is true for the real width is a floor
    // that is true for the real width — which is the other half of JAN-949 and
    // the reason the policy stays exactly as it was.
    m_myCaption->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    rightLayout->addWidget(m_myCaption);

    m_useMyTemplate = new QPushButton(Icons::icon(QStringLiteral("std-new")),
                                      QStringLiteral("Start from this template"), right);
    m_useMyTemplate->setObjectName(QStringLiteral("startupUseMyTemplate"));
    rightLayout->addWidget(m_useMyTemplate);

    split->addWidget(right);
    split->setSizes({360, 520});
    m_myStack->addWidget(split);

    layout->addWidget(m_myStack, 1);

    connect(choose, &QPushButton::clicked, this,
            [this] { chooseMyTemplatesFolder(); });
    connect(m_myRefresh, &QPushButton::clicked, this, [this] { fillMyTemplates(); });
    connect(m_myTemplates, &QTreeWidget::currentItemChanged, this,
            [this] { showMyTemplatePreview(); });
    connect(m_myTemplates, &QTreeWidget::itemActivated, this,
            [this] { m_useMyTemplate->click(); });
    connect(m_useMyTemplate, &QPushButton::clicked, this, [this] {
        const QTreeWidgetItem *item = m_myTemplates->currentItem();
        if (!item)
            return;
        const QString path = item->data(0, Qt::UserRole).toString();
        if (path.isEmpty())
            return;
        Choice chosen;
        chosen.kind = Choice::Kind::TemplateFile;
        chosen.path = path;
        accept(chosen);
    });

    fillMyTemplates();
    return page;
}

int StartupAssistant::myTemplateCount() const
{
    return m_mine.size();
}

Asset::FolderState StartupAssistant::myTemplatesState() const
{
    // The same four cases `Asset::folderState()` decides, off what the last
    // walk found rather than by walking again: the folder may be on a 5.5 TB
    // drive, and this is asked every time the route is redrawn.
    if (m_myFolder.trimmed().isEmpty())
        return Asset::FolderState::Unset;
    if (!QFileInfo(m_myFolder).isDir())
        return Asset::FolderState::Missing;
    return m_mine.isEmpty() ? Asset::FolderState::Empty : Asset::FolderState::Ready;
}

void StartupAssistant::setMyTemplatesFolder(const QString &folder)
{
    if (folder == m_myFolder)
        return;
    m_myFolder = folder;
    App::Preferences p = App::preferences();
    p.myTemplatesFolder = folder;
    App::setPreferences(p);
    fillMyTemplates();
}

void StartupAssistant::chooseMyTemplatesFolder()
{
    // Opening on the remembered folder when it is reachable, and on the home
    // directory when it is not: a file dialog that opens on an unmounted path
    // opens on nothing.
    const QString start = QFileInfo(m_myFolder).isDir()
        ? m_myFolder
        : QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    const QString chosen = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Choose your templates folder"), start);
    if (!chosen.isEmpty())
        setMyTemplatesFolder(chosen);
}

void StartupAssistant::fillMyTemplates()
{
    bool capped = false;
    m_mine = Asset::folderTemplates(m_myFolder, &capped);
    m_myTemplates->clear();

    // The path line belongs to the list. Each of the other three states names
    // the folder inside its own sentence — a path printed twice, once above
    // the sentence that is about it, reads as two folders at a glance.
    m_myFolderPath->setVisible(myTemplatesState() == Asset::FolderState::Ready);
    // Nothing to look at again until a folder has been chosen, and a button
    // that does nothing is worse than no button.
    m_myRefresh->setVisible(myTemplatesState() != Asset::FolderState::Unset);

    switch (myTemplatesState()) {
    case Asset::FolderState::Unset:
        m_myMessage->setText(QStringLiteral(
            "You have not chosen a folder yet.\n\n"
            "Choose folder… above points PAGEdesigner at a folder of your own. It lists "
            "every PagePlus publication (.ppp) and every PAGEdesigner template (.pagc) in "
            "that folder and the folders inside it, and starting from one of them makes a "
            "new publication — the file you started from is never written to.\n\n"
            "A bought template library is the usual thing to point it at."));
        m_myStack->setCurrentIndex(0);
        return;

    case Asset::FolderState::Missing:
        // Said, and the path kept. An external drive that is not plugged in is
        // the commonest reason, and forgetting the folder because the drive is
        // out would be the wrong answer to it.
        m_myMessage->setText(
            QStringLiteral("That folder is not there at the moment:\n\n%1\n\n"
                           "If it is on a drive that is not plugged in, plug it in and "
                           "press Look again. The folder is remembered either way, so "
                           "nothing is lost — or use Choose folder… to point somewhere "
                           "else.")
                .arg(m_myFolder));
        m_myStack->setCurrentIndex(0);
        return;

    case Asset::FolderState::Empty:
        m_myMessage->setText(
            QStringLiteral("No templates in:\n\n%1\n\nPAGEdesigner looked in that folder "
                           "and the folders inside it for PagePlus publications (.ppp) and "
                           "PAGEdesigner templates (.pagc), and found %2. Put some there "
                           "and press Look again, or use Choose folder… to point "
                           "somewhere else.")
                .arg(m_myFolder,
                     // "gave up looking" and "there are none" are different
                     // things, and a folder with half a drive in it gets the
                     // first rather than the second.
                     capped ? QStringLiteral("none before there were too many other files "
                                             "in the way — point it at the templates "
                                             "themselves rather than at the whole drive")
                            : QStringLiteral("none")));
        m_myStack->setCurrentIndex(0);
        return;

    case Asset::FolderState::Ready:
        break;
    }

    QString found = m_mine.size() == 1
        ? QStringLiteral("%1 — 1 template").arg(m_myFolder)
        : QStringLiteral("%1 — %2 templates").arg(m_myFolder).arg(m_mine.size());
    if (capped) {
        found += QStringLiteral(" (as many as this screen will list — put the rest in a "
                                "folder of their own)");
    }
    m_myFolderPath->setText(found);

    // His own folders, as folders. `Asset::folderTemplates()` has already
    // sorted by the chain, so the open nodes are the tail of the last chain
    // and nothing has to be looked up: one pass, 713 templates, no map.
    QStringList open;
    QVector<QTreeWidgetItem *> nodes;
    for (const Asset::FolderTemplate &one : m_mine) {
        int same = 0;
        while (same < open.size() && same < one.groups.size()
               && open.at(same) == one.groups.at(same))
            ++same;
        open.resize(same);
        nodes.resize(same);
        for (int level = same; level < one.groups.size(); ++level) {
            auto *node = level == 0
                ? new QTreeWidgetItem(m_myTemplates, {one.groups.at(level)})
                : new QTreeWidgetItem(nodes.at(level - 1), {one.groups.at(level)});
            // Only the top level starts open. A library four folders deep
            // opened all the way is a wall of 713 rows, and the point of
            // showing his folders is that they are the way through it.
            node->setExpanded(level == 0 && m_mine.size() <= 60);
            open.append(one.groups.at(level));
            nodes.append(node);
        }
        auto *item = new QTreeWidgetItem(nodes.last(), {one.name});
        item->setData(0, Qt::UserRole, one.path);
        item->setToolTip(0, one.path);
    }

    // Select the first actual template rather than the first node, so the
    // preview and the Start button have something from the off.
    for (QTreeWidgetItemIterator it(m_myTemplates); *it; ++it) {
        if (!(*it)->data(0, Qt::UserRole).toString().isEmpty()) {
            QTreeWidgetItem *first = *it;
            for (QTreeWidgetItem *up = first->parent(); up; up = up->parent())
                up->setExpanded(true);
            m_myTemplates->setCurrentItem(first);
            break;
        }
    }
    m_myStack->setCurrentIndex(1);
    showMyTemplatePreview();
}

void StartupAssistant::showMyTemplatePreview()
{
    const QTreeWidgetItem *item = m_myTemplates->currentItem();
    const QString path = item ? item->data(0, Qt::UserRole).toString() : QString();
    m_useMyTemplate->setEnabled(!path.isEmpty());
    if (path.isEmpty()) {
        m_myPreview->clear();
        m_myCaption->clear();
        return;
    }

    Asset::FolderTemplate one;
    for (const Asset::FolderTemplate &candidate : m_mine) {
        if (candidate.path == path) {
            one = candidate;
            break;
        }
    }

    const QSize box = m_myPreview->size().isEmpty() ? QSize(240, 300) : m_myPreview->size();
    const QImage image = Asset::folderTemplatePreview(one, box);
    m_myPreview->setPixmap(image.isNull() ? QPixmap() : QPixmap::fromImage(image));

    QString caption = QStringLiteral("%1\n%2").arg(one.name, one.path);
    if (one.isPagePlus()) {
        caption += QStringLiteral("\nOpening it imports the PagePlus publication onto a "
                                  "new, unsaved publication — the original is never "
                                  "written to.");
        if (image.isNull())
            caption += QStringLiteral(" (No preview beside it in the folder.)");
    } else {
        caption += QStringLiteral("\nOpening it starts a new, unsaved publication from the "
                                  "template — the template itself is never written to.");
    }
    m_myCaption->setText(caption);
}

// -------------------------------------------------------------------- Learn

QWidget *StartupAssistant::buildLearn()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *split = new QSplitter(Qt::Horizontal, page);
    m_topics = new QTreeWidget(split);
    m_topics->setObjectName(QStringLiteral("startupTopics"));
    m_topics->setHeaderHidden(true);
    for (const QString &group : Asset::howToGroups()) {
        auto *node = new QTreeWidgetItem(m_topics, {group});
        for (const Asset::HowToTopic &topic : Asset::howToTopicsIn(group)) {
            auto *item = new QTreeWidgetItem(node, {topic.title});
            item->setData(0, Qt::UserRole, topic.id);
        }
        node->setExpanded(true);
    }
    split->addWidget(m_topics);

    m_topicSteps = new QLabel(split);
    m_topicSteps->setObjectName(QStringLiteral("startupTopicSteps"));
    m_topicSteps->setWordWrap(true);
    m_topicSteps->setTextFormat(Qt::RichText);
    m_topicSteps->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_topicSteps->setMargin(10);
    split->addWidget(m_topicSteps);
    split->setSizes({320, 560});
    layout->addWidget(split, 1);

    auto *buttons = new QHBoxLayout;
    for (const auto guide : {App::Collection::Guide::UserGuide,
                             App::Collection::Guide::QuickStart}) {
        auto *button =
            new QPushButton(Icons::icon(QStringLiteral("act-open-user-guide")),
                            App::Collection::guideTitle(guide), page);
        // Disabled rather than absent when the guide is not installed, with
        // the reason in its tooltip: the same rule the menus follow.
        button->setEnabled(App::Collection::hasGuide(guide));
        button->setToolTip(button->isEnabled()
                               ? App::Collection::guidePath(guide)
                               : QStringLiteral("Not installed. Run install.sh, or read it "
                                                "online at %1")
                                     .arg(App::Collection::onlineGuideUrl()));
        connect(button, &QPushButton::clicked, this, [this, guide] {
            Choice chosen;
            chosen.kind = Choice::Kind::OpenFile;
            chosen.path = App::Collection::guidePath(guide);
            // Not an accept(): a guide is something to read beside the
            // application, not a publication to open in it.
            if (!chosen.path.isEmpty())
                Q_EMIT guideRequested(chosen.path);
        });
        buttons->addWidget(button);
    }
    buttons->addStretch(1);
    layout->addLayout(buttons);

    connect(m_topics, &QTreeWidget::currentItemChanged, this, [this] {
        const QTreeWidgetItem *item = m_topics->currentItem();
        const Asset::HowToTopic topic =
            Asset::howToTopic(item ? item->data(0, Qt::UserRole).toString() : QString());
        if (topic.isNull()) {
            m_topicSteps->clear();
            return;
        }
        QString html = QStringLiteral("<h3>%1</h3><ol>").arg(topic.title.toHtmlEscaped());
        for (const QString &step : topic.steps)
            html += QStringLiteral("<li>%1</li>").arg(step.toHtmlEscaped());
        m_topicSteps->setText(html + QStringLiteral("</ol>"));
    });
    if (m_topics->topLevelItemCount() > 0 && m_topics->topLevelItem(0)->childCount() > 0)
        m_topics->setCurrentItem(m_topics->topLevelItem(0)->child(0));
    return page;
}

// --------------------------------------------------------------------- News

QWidget *StartupAssistant::buildNews()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *text = new QLabel(page);
    text->setObjectName(QStringLiteral("startupNews"));
    text->setWordWrap(true);
    text->setTextFormat(Qt::RichText);
    text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text->setOpenExternalLinks(true);
    text->setText(
        QStringLiteral(
            "<h3>This is version %1</h3>"
            "<p>A clean-room rebuild of Serif PagePlus X9, carrying over everything the "
            "Python PAGEdesigner added on top of it. The whole feature list and what is "
            "built is in <code>docs/FEATURE-PARITY.md</code>.</p>"
            "<ul>"
            "<li><b>Text</b> flows through linked frames, with a baseline grid, styles, "
            "GPOS kerning, hyphenation and spelling.</li>"
            "<li><b>Pictures</b> in frames of fourteen shapes, two crop tools, a cutout "
            "and a non-destructive filter stack.</li>"
            "<li><b>Colour</b> that carries CMYK and spot values losslessly from entry to "
            "separation, with schemes, gradients and sixteen filter effects.</li>"
            "<li><b>Tables, charts, calendars</b> and a mail and photo merge.</li>"
            "<li><b>Output</b>: a preflight check with 43 checks, our own PDF writer with "
            "five PDF/X profiles, printing with separations and marks, EPUB, EPS and the "
            "Canva bridge both ways.</li>"
            "<li><b>Assets, templates and themes</b> — this screen.</li>"
            "</ul>"
            "<p><a href=\"%2\">The collection's page for this application</a></p>")
            .arg(QStringLiteral(PAGEDESIGNER_VERSION), App::Collection::onlineGuideUrl()));
    layout->addWidget(text, 1);
    return page;
}

// ------------------------------------------------------------------- search

void StartupAssistant::runSearch()
{
    const QString query = m_search->text().trimmed();
    if (query.isEmpty()) {
        m_results->clear();
        // Back to whichever route the list is on, so clearing the box puts
        // you where you were rather than nowhere.
        if (m_routes->currentRow() >= 0)
            m_stack->setCurrentIndex(m_routes->currentRow());
        return;
    }

    m_results->clear();
    const auto add = [this](const QString &label, const QString &kind, const QString &value,
                            const QString &tip) {
        auto *item = new QListWidgetItem(label, m_results);
        item->setData(Qt::UserRole, kind);
        item->setData(Qt::UserRole + 1, value);
        item->setToolTip(tip);
    };

    // Publication names — the recent history, which is what "publication
    // names" means before anything is open.
    for (int i = 0; i < m_recent->count(); ++i) {
        const QListWidgetItem *item = m_recent->item(i);
        const QString path = item->data(Qt::UserRole).toString();
        if (!QFileInfo(path).fileName().contains(query, Qt::CaseInsensitive))
            continue;
        add(QStringLiteral("Open %1").arg(QFileInfo(path).fileName()),
            QStringLiteral("file"), path, path);
    }

    // Page sizes — the stock table, by name and by its measurements.
    for (const Doc::Impose::Stock &stock : Doc::Impose::allStock()) {
        const QString size = sizeLabel(QSizeF(stock.width, stock.height));
        if (!stock.name.contains(query, Qt::CaseInsensitive)
            && !size.contains(query, Qt::CaseInsensitive))
            continue;
        add(QStringLiteral("New %1 publication — %2").arg(stock.name, size),
            QStringLiteral("stock"), stock.id, Doc::Impose::kindName(stock.kind));
    }

    // Template names, which `Asset::searchTemplates()` already matches across
    // names, families, kinds, keywords and page sizes.
    for (const Asset::Template &one : Asset::searchTemplates(query)) {
        add(QStringLiteral("Template: %1 — %2").arg(one.name, one.kind),
            QStringLiteral("template"), one.id, sizeLabel(one.page));
    }

    // The user's own folder, when he has pointed at one — searched by name and
    // by the folders it sits under, which are the two things he named it by.
    for (const Asset::FolderTemplate &one : m_mine) {
        const QString where = one.groupLabel();
        if (!one.name.contains(query, Qt::CaseInsensitive)
            && !where.contains(query, Qt::CaseInsensitive))
            continue;
        add(QStringLiteral("My Templates: %1 — %2").arg(one.name, where),
            QStringLiteral("templatefile"), one.path, one.path);
    }

    // And the 698, when they are there.
    int shown = 0;
    for (const Asset::PagePlus::Entry &entry : Asset::PagePlus::search(query)) {
        // Capped: a one-letter query matches most of 698, and a results list
        // that long is not a result.
        if (++shown > 60) {
            add(QStringLiteral("… and %1 more PagePlus templates — narrow the search")
                    .arg(Asset::PagePlus::search(query).size() - 60),
                QString(), QString(), QString());
            break;
        }
        add(QStringLiteral("PagePlus: %1").arg(entry.name), QStringLiteral("pageplus"),
            entry.key,
            QStringLiteral("%1 · %2").arg(entry.pack,
                                          sizeLabel(entry.millimetres * 72.0 / 25.4)));
    }

    m_stack->setCurrentWidget(m_resultsPage);
}

void StartupAssistant::accept(const Choice &chosen)
{
    m_choice = chosen;
    QDialog::accept();
}

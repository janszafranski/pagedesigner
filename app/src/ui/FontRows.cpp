#include "FontRows.h"

#include "../Hints.h"
#include "../Tokens.h"
#include "../text/FontCatalogue.h"

#include <QAction>
#include <QFont>
#include <QFontMetrics>
#include <QListWidget>
#include <QMenu>
#include <QPalette>
#include <QSettings>

namespace FontRows {

namespace {

const QLatin1String kOpenKey("fonts/favouritesOpen");

QListWidgetItem *heading(QListWidget *list, const QString &key, const QString &text)
{
    auto *item = new QListWidgetItem(text, list);
    item->setData(kHeadingRole, key);
    // Enabled, so the click that folds it arrives, but never the selection:
    // a heading is not a font, and Apply must not be able to pick one.
    item->setFlags(Qt::ItemIsEnabled);
    QFont font = list->font();
    font.setBold(true);
    item->setFont(font);
    const int pad = Tokens::px(QStringLiteral("space-2"), 4);
    item->setSizeHint(QSize(QFontMetrics(font).horizontalAdvance(text) + pad * 2,
                            QFontMetrics(font).height() + pad));
    return item;
}

} // namespace

QString familyOf(const QListWidgetItem *item)
{
    return item ? item->data(kFamilyRole).toString() : QString();
}

QString headingOf(const QListWidgetItem *item)
{
    return item ? item->data(kHeadingRole).toString() : QString();
}

QSize fontRowHint(const QFontMetrics &base, const QFont &face, const QString &text)
{
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);
    return QSize(base.horizontalAdvance(text) + pad * 2, QFontMetrics(face).height() + 2);
}

bool favouritesOpen()
{
    return QSettings().value(kOpenKey, true).toBool();
}

void setFavouritesOpen(bool open)
{
    QSettings().setValue(kOpenKey, open);
}

void fill(QListWidget *list, const QStringList &families, const QString &filter, const Fill &how)
{
    list->clear();
    const QFontMetrics base(list->font());
    const auto holds = [&](const QString &family) {
        return filter.isEmpty() || family.contains(filter, Qt::CaseInsensitive);
    };
    const auto row = [&](const QString &family) {
        const QString text = how.label ? how.label(family) : family;
        auto *item = new QListWidgetItem(text, list);
        item->setData(kFamilyRole, family);
        QFont face(family);
        face.setPointSize(how.pointSize);
        item->setFont(face);
        item->setSizeHint(fontRowHint(base, face, text));
        return item;
    };

    QStringList favourites;
    if (how.favourites) {
        const QStringList all = Text::FontCatalogue::favourites();
        for (const QString &family : all)
            if (holds(family))
                favourites << family;
    }
    if (!favourites.isEmpty()) {
        const bool open = favouritesOpen();
        // U+25BE and U+25B8, the small down and right triangles: the arrow a
        // folding heading has everywhere else on the desktop.
        heading(list, QStringLiteral("favourites"),
                QStringLiteral("%1 Favourites (%2)")
                        .arg(open ? QStringLiteral("\u25be") : QStringLiteral("\u25b8"))
                        .arg(favourites.size()))
                ->setToolTip(open ? QStringLiteral("Click to fold the favourites away")
                                  : QStringLiteral("Click to show the favourites"));
        if (open) {
            for (const QString &family : std::as_const(favourites)) {
                QListWidgetItem *item = row(family);
                if (Text::FontCatalogue::isInstalled(family))
                    continue;
                // Kept, greyed, so it can still be taken off; not choosable,
                // because there is no such face here to set anything in.
                item->setFlags(Qt::NoItemFlags);
                item->setForeground(list->palette().color(QPalette::Disabled, QPalette::Text));
                item->setToolTip(QStringLiteral("%1 — not installed on this machine").arg(family));
            }
        }
        heading(list, QStringLiteral("all"), QStringLiteral("All fonts"));
    }
    for (const QString &family : families)
        if (holds(family))
            row(family);
}

bool toggleHeading(const QListWidgetItem *item)
{
    if (headingOf(item) != QLatin1String("favourites"))
        return false;
    setFavouritesOpen(!favouritesOpen());
    return true;
}

QMenu *favouriteMenu(QWidget *parent, const QString &family)
{
    auto *menu = new QMenu(parent);
    menu->setObjectName(QStringLiteral("fonts:favouriteMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    Hints::showOnHover(menu);
    const bool is = Text::FontCatalogue::isFavourite(family);
    const QString label = is ? QStringLiteral("Remove from Favourites")
                             : QStringLiteral("Add to Favourites");
    QAction *a = menu->addAction(label);
    a->setObjectName(is ? QStringLiteral("fonts:removeFavourite")
                        : QStringLiteral("fonts:addFavourite"));
    a->setToolTip(Hints::tipFor(label));
    QObject::connect(a, &QAction::triggered, menu,
                     [family, is] { Text::FontCatalogue::setFavourite(family, !is); });
    return menu;
}

void offerFavouriteMenu(QListWidget *list)
{
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(list, &QListWidget::customContextMenuRequested, list,
                     [list](const QPoint &at) {
                         const QString family = familyOf(list->itemAt(at));
                         if (family.isEmpty())
                             return;
                         favouriteMenu(list, family)->popup(list->viewport()->mapToGlobal(at));
                     });
}

} // namespace FontRows

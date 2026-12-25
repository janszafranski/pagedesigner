#include "TemplateList.h"

#include "../app/Options.h"
#include "../asset/Design.h"
#include "../asset/PagePlusPack.h"
#include "Render.h"

#include <QComboBox>
#include <QMap>
#include <QScopedPointer>
#include <QTreeWidget>

namespace TemplateList {
namespace {

const QLatin1String kPagePlus("ppp:");
const QLatin1String kTheme("theme:");

QString sizeLabel(const QSizeF &points)
{
    return QStringLiteral("%1 × %2 mm")
        .arg(points.width() * 25.4 / 72.0, 0, 'f', 0)
        .arg(points.height() * 25.4 / 72.0, 0, 'f', 0);
}

/** One name per kind across both sources. Ours says "Greetings Card" where
 *  the archive says "Greeting Card", and two pulldowns a letter apart would
 *  be the separation Jan asked to be rid of. */
QString kindName(const QString &kind)
{
    if (kind == QLatin1String("Greetings Card"))
        return QStringLiteral("Greeting Card");
    return kind.isEmpty() ? QStringLiteral("Other") : kind;
}

QTreeWidgetItem *leaf(QTreeWidgetItem *under, const QString &label, const QString &id,
                      const QString &tip)
{
    auto *item = new QTreeWidgetItem(under, {label});
    item->setData(0, Qt::UserRole, id);
    item->setToolTip(0, tip);
    return item;
}

int leavesUnder(const QTreeWidgetItem *item)
{
    int n = item->data(0, Qt::UserRole).toString().isEmpty() ? 0 : 1;
    for (int i = 0; i < item->childCount(); ++i)
        n += leavesUnder(item->child(i));
    return n;
}

} // namespace

QString companyId()
{
    return QStringLiteral("company");
}

int fill(QTreeWidget *tree)
{
    tree->clear();
    int pagePlus = 0;

    // The user's own, from File ▸ Save as Template, first: they are the ones
    // he made. Named for where they came from rather than "My Templates",
    // which since JAN-285 is the Assistant route next door.
    const QVector<Asset::Template> mine = Asset::userTemplates();
    if (!mine.isEmpty()) {
        auto *node = new QTreeWidgetItem(tree, {QStringLiteral("Saved from a Publication")});
        // One branch per category, in the order userTemplates() sorts them —
        // General first — so a category is the folder he filed it in.
        QTreeWidgetItem *category = nullptr;
        for (const Asset::Template &one : mine) {
            if (!category || category->text(0) != one.kind)
                category = new QTreeWidgetItem(node, {one.kind});
            leaf(category, one.name, one.id, sizeLabel(one.page));
        }
    }

    // Every other template, filed by kind. A QMap so the pulldowns come out
    // in alphabetical order whichever source names a kind first.
    QMap<QString, QTreeWidgetItem *> kinds;
    const auto kindNode = [&kinds](const QString &kind) {
        const QString name = kindName(kind);
        QTreeWidgetItem *&node = kinds[name];
        if (!node)
            node = new QTreeWidgetItem(QStringList{name});
        return node;
    };

    QTreeWidgetItem *first = nullptr;
    for (const Asset::Template &one : Asset::templates()) {
        QTreeWidgetItem *item =
            leaf(kindNode(one.kind), one.name, one.id,
                 QStringLiteral("%1 · %2 · %3").arg(one.name, one.family, sizeLabel(one.page)));
        if (!first)
            first = item;
    }

    // And Jan's 698, when the archive is on this machine — in the same
    // pulldowns as ours, never a section of their own (JAN-1018). Absent
    // otherwise, and not a list of templates that cannot be opened
    // (docs/CLEAN-ROOM.md).
    if (Asset::PagePlus::available()) {
        for (const Asset::PagePlus::Entry &entry : Asset::PagePlus::entries()) {
            QTreeWidgetItem *under = kindNode(entry.kind);
            // A business pack's template is "Alpine — Brochure", and under
            // Brochure the pack is all there is to tell it from the other 31.
            // A greeting card's name is its own ("Stork Visit"), filed by
            // occasion, so the occasion is a pulldown inside Greeting Card.
            QString label = entry.labelInPack();
            if (label != entry.name) {
                label = entry.pack;
            } else {
                for (const QString &level : {entry.pack, entry.group}) {
                    if (level.isEmpty())
                        continue;
                    QTreeWidgetItem *found = nullptr;
                    for (int i = 0; i < under->childCount() && !found; ++i) {
                        QTreeWidgetItem *c = under->child(i);
                        if (c->data(0, Qt::UserRole).toString().isEmpty()
                            && c->text(0) == level)
                            found = c;
                    }
                    under = found ? found : new QTreeWidgetItem(under, {level});
                }
            }
            leaf(under, label, kPagePlus + entry.key,
                 QStringLiteral("%1 — %2, %3 page(s)")
                     .arg(entry.name, sizeLabel(entry.millimetres * 72.0 / 25.4))
                     .arg(entry.spreads));
            ++pagePlus;
        }
    }
    for (QTreeWidgetItem *node : std::as_const(kinds))
        tree->addTopLevelItem(node);

    // Theme layouts: a theme, and every layout in it as a page. The company
    // colours first, when there are some, because they are his.
    auto *themes = new QTreeWidgetItem(tree, {QStringLiteral("Theme Layouts")});
    const Ink::Scheme company = App::preferences().companyScheme;
    QVector<Asset::Theme> rows;
    if (!company.isEmpty())
        rows.append(themeFor(companyId()));
    rows += Asset::themes();
    for (const Asset::Theme &theme : rows) {
        leaf(themes, theme.name, kTheme + theme.id,
             QStringLiteral("Every layout as a page, in %1 — %2 headings, %3 text")
                 .arg(theme.name, theme.headingFamily, theme.bodyFamily));
    }

    // A pulldown says how many templates are in it, so a closed list still
    // says where the choice is.
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = tree->topLevelItem(i);
        top->setText(0, QStringLiteral("%1  ·  %2").arg(top->text(0)).arg(leavesUnder(top)));
    }

    // Every pulldown starts closed, so the list is the kinds on offer and
    // nothing else — except the one holding the template it opens on, so the
    // preview is never of something the list does not show.
    if (first) {
        for (QTreeWidgetItem *up = first->parent(); up; up = up->parent())
            up->setExpanded(true);
        tree->setCurrentItem(first);
    }
    return pagePlus;
}

int leafCount(const QTreeWidget *tree)
{
    int n = 0;
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        n += leavesUnder(tree->topLevelItem(i));
    return n;
}

void fillThemes(QComboBox *combo)
{
    combo->clear();
    combo->addItem(QStringLiteral("As designed"), QString());
    const Ink::Scheme company = App::preferences().companyScheme;
    if (!company.isEmpty())
        combo->addItem(themeFor(companyId()).name, companyId());
    for (const Asset::Theme &theme : Asset::themes())
        combo->addItem(theme.name, theme.id);
    combo->setCurrentIndex(company.isEmpty() ? 0 : 1);
}

Ink::Scheme schemeFor(const QString &themeId)
{
    if (themeId.isEmpty())
        return {};
    if (themeId == companyId())
        return App::preferences().companyScheme;
    return Ink::presetScheme(themeId);
}

Asset::Theme themeFor(const QString &id)
{
    if (id != companyId())
        return Asset::themeFor(id);
    Asset::Theme theme;
    theme.id = companyId();
    theme.scheme = App::preferences().companyScheme;
    theme.name = theme.scheme.name.isEmpty() ? QStringLiteral("Company colours")
                                             : theme.scheme.name;
    // The first pairing `Asset::themes()` gives, which is the plainest: a
    // company's own colours are the point, not a typeface it did not choose.
    if (!Asset::themes().isEmpty()) {
        theme.headingFamily = Asset::themes().first().headingFamily;
        theme.bodyFamily = Asset::themes().first().bodyFamily;
    }
    return theme;
}

bool takesTheme(const QString &id)
{
    return !id.isEmpty() && !id.startsWith(kPagePlus) && !id.startsWith(kTheme);
}

StartupAssistant::Choice choiceFor(const QString &id, const QString &themeId)
{
    using Choice = StartupAssistant::Choice;
    Choice chosen;
    if (id.isEmpty())
        return chosen;
    if (id.startsWith(kPagePlus)) {
        chosen.kind = Choice::Kind::PagePlusTemplate;
        chosen.pagePlusKey = id.mid(kPagePlus.size());
    } else if (id.startsWith(kTheme)) {
        // A theme row makes a publication of several layouts, which is
        // parity K's "use several layouts as new pages".
        chosen.kind = Choice::Kind::Theme;
        chosen.themeId = id.mid(kTheme.size());
        for (const Asset::Template &one : Asset::templates())
            chosen.templateIds.append(one.id);
    } else {
        chosen.kind = Choice::Kind::Template;
        chosen.templateId = id;
        chosen.themeId = themeId;
    }
    return chosen;
}

QImage preview(const QString &id, const QString &themeId, const QSize &box, QString *caption)
{
    caption->clear();
    if (id.isEmpty())
        return {};

    if (id.startsWith(kPagePlus)) {
        // Serif's own preview JPEG, from the archive. We do not re-render a
        // `.ppp` to make a thumbnail: the preview is already generated for
        // every one of the 698, which is what parity K says.
        const Asset::PagePlus::Entry entry = Asset::PagePlus::entry(id.mid(kPagePlus.size()));
        const QString path = Asset::PagePlus::previewPath(entry);
        const QImage image(path);
        *caption = QStringLiteral("%1\n%2, %3 page(s). Opening it imports the PagePlus "
                                  "publication onto a new, unsaved publication — the original "
                                  "is never written to.")
                       .arg(entry.name, sizeLabel(entry.millimetres * 72.0 / 25.4))
                       .arg(entry.spreads);
        if (image.isNull() && path.isEmpty())
            *caption += QStringLiteral("\n(no preview in the archive)");
        return image.isNull() ? QImage()
                              : image.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    if (id.startsWith(kTheme)) {
        const Asset::Theme theme = themeFor(id.mid(kTheme.size()));
        const QVector<Asset::Template> layouts = Asset::layoutsFor(theme);
        *caption = QStringLiteral("%1 — %2 layouts, one per page, in %3 headings and %4 text. "
                                  "Delete the pages you do not want.")
                       .arg(theme.name)
                       .arg(layouts.size())
                       .arg(theme.headingFamily, theme.bodyFamily);
        if (layouts.isEmpty())
            return {};
        QScopedPointer<Doc::Publication> publication(
            Asset::createFromTemplateIn(layouts.first().id, theme.scheme));
        return publication.isNull() ? QImage() : Render::thumbnail(publication.data(), 0, box);
    }

    const Asset::Template one = Asset::templateFor(id);
    *caption = QStringLiteral("%1 · %2 · %3").arg(one.name, one.kind, sizeLabel(one.page));
    // The preview is drawn in the chosen theme's colours, because that is what
    // the user will get — a swatch of the template as designed beside a
    // document in another scheme would be a lie.
    const Ink::Scheme scheme = schemeFor(themeId);
    if (scheme.isEmpty())
        return Asset::preview(Asset::templateDesign(id), box, true);
    // Rendered through a publication so the scheme resolves: a scheme colour
    // is a *number*, and nothing but a publication knows what the numbers mean.
    QScopedPointer<Doc::Publication> publication(Asset::createFromTemplateIn(id, scheme));
    return publication.isNull() ? QImage() : Render::thumbnail(publication.data(), 0, box);
}

} // namespace TemplateList

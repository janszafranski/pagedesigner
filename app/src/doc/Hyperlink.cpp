#include "Hyperlink.h"

#include "Publication.h"

namespace Doc {
namespace {

struct ActionEntry
{
    const char *token;
    const char *label;
};

// §9.32's PDF Action targets. These five are the named actions every viewer
// implements; the rest of PDF's named-action table is viewer-specific and a
// link that does nothing in the reader the publication is read in is worse
// than no link.
const ActionEntry kActions[] = {
    {"first-page", "First page"},
    {"previous-page", "Previous page"},
    {"next-page", "Next page"},
    {"last-page", "Last page"},
    {"close", "Close the document"},
};

} // namespace

LinkKind linkKind(const QString &link)
{
    if (link.isEmpty())
        return LinkKind::None;
    if (link.startsWith(QLatin1Char('#')))
        return LinkKind::Page;
    if (link.startsWith(QLatin1Char('@')))
        return LinkKind::Anchor;
    if (link.startsWith(QLatin1String("mailto:")))
        return LinkKind::Email;
    if (link.startsWith(QLatin1String("file:")))
        return LinkKind::File;
    if (link.startsWith(QLatin1String("pdf:")))
        return LinkKind::PdfAction;
    return LinkKind::Internet;
}

QString linkTarget(const QString &link)
{
    switch (linkKind(link)) {
    case LinkKind::None:
        return {};
    case LinkKind::Page:
    case LinkKind::Anchor:
        return link.mid(1);
    case LinkKind::Email:
        return link.mid(7);
    case LinkKind::File:
        return link.mid(5);
    case LinkKind::PdfAction:
        return link.mid(4);
    case LinkKind::Internet:
        return link;
    }
    return {};
}

QString makeLink(LinkKind kind, const QString &target)
{
    const QString trimmed = target.trimmed();
    if (trimmed.isEmpty())
        return {};
    switch (kind) {
    case LinkKind::None:
        return {};
    case LinkKind::Page:
        return QLatin1Char('#') + trimmed;
    case LinkKind::Anchor:
        return QLatin1Char('@') + trimmed;
    case LinkKind::Email:
        // An address typed without the scheme is still an address, and a
        // mailto: typed with one must not become mailto:mailto:.
        return trimmed.startsWith(QLatin1String("mailto:")) ? trimmed
                                                            : QLatin1String("mailto:") + trimmed;
    case LinkKind::File:
        return trimmed.startsWith(QLatin1String("file:")) ? trimmed
                                                          : QLatin1String("file:") + trimmed;
    case LinkKind::PdfAction:
        return trimmed.startsWith(QLatin1String("pdf:")) ? trimmed
                                                         : QLatin1String("pdf:") + trimmed;
    case LinkKind::Internet:
        // A bare host is not a URL, and a viewer handed one does nothing.
        if (trimmed.contains(QLatin1String("://")) || trimmed.startsWith(QLatin1String("mailto:")))
            return trimmed;
        return QLatin1String("https://") + trimmed;
    }
    return {};
}

QString linkKindLabel(LinkKind kind)
{
    switch (kind) {
    case LinkKind::None:
        return QStringLiteral("No link");
    case LinkKind::Page:
        return QStringLiteral("Page");
    case LinkKind::Anchor:
        return QStringLiteral("Anchor");
    case LinkKind::Internet:
        return QStringLiteral("Internet Page");
    case LinkKind::Email:
        return QStringLiteral("Email");
    case LinkKind::File:
        return QStringLiteral("File");
    case LinkKind::PdfAction:
        return QStringLiteral("PDF Action");
    }
    return {};
}

QString linkKindToken(LinkKind kind)
{
    switch (kind) {
    case LinkKind::None:
        return QStringLiteral("none");
    case LinkKind::Page:
        return QStringLiteral("page");
    case LinkKind::Anchor:
        return QStringLiteral("anchor");
    case LinkKind::Internet:
        return QStringLiteral("internet");
    case LinkKind::Email:
        return QStringLiteral("email");
    case LinkKind::File:
        return QStringLiteral("file");
    case LinkKind::PdfAction:
        return QStringLiteral("pdf-action");
    }
    return {};
}

QStringList pdfActionTokens()
{
    QStringList tokens;
    for (const ActionEntry &entry : kActions)
        tokens.append(QString::fromLatin1(entry.token));
    return tokens;
}

QString pdfActionLabel(const QString &token)
{
    for (const ActionEntry &entry : kActions)
        if (QLatin1String(entry.token) == token)
            return QString::fromLatin1(entry.label);
    return {};
}

QString linkDescription(const QString &link, const QString &anchorName)
{
    const QString target = linkTarget(link);
    switch (linkKind(link)) {
    case LinkKind::None:
        return {};
    case LinkKind::Page:
        return QStringLiteral("Page %1").arg(target);
    case LinkKind::Anchor:
        return anchorName.isEmpty() ? QStringLiteral("Anchor (a deleted object)")
                                    : QStringLiteral("Anchor “%1”").arg(anchorName);
    case LinkKind::Email:
        return target;
    case LinkKind::File:
        return target;
    case LinkKind::PdfAction: {
        const QString label = pdfActionLabel(target);
        return label.isEmpty() ? target : label;
    }
    case LinkKind::Internet:
        return target;
    }
    return {};
}

// ------------------------------------------- the publication's own hyperlinks

namespace {

/** Where a master's object is, in words. A master is not a page, so the
 *  Hyperlink Manager names the master rather than inventing a page for it. */
QString masterWhere(const Master &master, bool right)
{
    const QString name = master.name.isEmpty() ? master.id : master.name;
    return right ? QStringLiteral("Master %1 (right)").arg(name)
                 : QStringLiteral("Master %1").arg(name);
}

} // namespace

QVector<Publication::LinkSite> Publication::hyperlinks() const
{
    QVector<LinkSite> out;
    const auto take = [&out](const PageObject &object, int page, const QString &masterId,
                             bool right, const QString &where) {
        if (object.link.isEmpty())
            return;
        LinkSite site;
        site.objectId = object.id;
        site.name = object.name;
        site.page = page;
        site.masterId = masterId;
        site.masterRight = right;
        site.where = where;
        site.link = object.link;
        site.tooltip = object.linkTooltip;
        site.newWindow = object.linkNewWindow;
        out.append(site);
    };

    for (int page = 0; page < m_pages.size(); ++page) {
        const QString where = QStringLiteral("Page %1").arg(pageNumberText(page));
        for (const PageObject &object : m_pages.at(page).objects)
            take(object, page, QString(), false, where);
    }
    for (const Master &master : m_masters) {
        for (const PageObject &object : master.objects)
            take(object, -1, master.id, false, masterWhere(master, false));
        for (const PageObject &object : master.rightObjects)
            take(object, -1, master.id, true, masterWhere(master, true));
    }
    return out;
}

QVector<Publication::ObjectSite> Publication::anchorTargets() const
{
    QVector<ObjectSite> out;
    const auto take = [&out](const PageObject &object, int page, const QString &masterId,
                             bool right, const QString &where) {
        if (object.name.trimmed().isEmpty())
            return;
        ObjectSite site;
        site.objectId = object.id;
        site.name = object.name;
        site.page = page;
        site.masterId = masterId;
        site.masterRight = right;
        site.where = where;
        out.append(site);
    };

    for (int page = 0; page < m_pages.size(); ++page) {
        const QString where = QStringLiteral("Page %1").arg(pageNumberText(page));
        for (const PageObject &object : m_pages.at(page).objects)
            take(object, page, QString(), false, where);
    }
    for (const Master &master : m_masters) {
        for (const PageObject &object : master.objects)
            take(object, -1, master.id, false, masterWhere(master, false));
        for (const PageObject &object : master.rightObjects)
            take(object, -1, master.id, true, masterWhere(master, true));
    }
    return out;
}

bool Publication::setHyperlink(const QString &id, const QString &link, const QString &tooltip,
                               bool newWindow)
{
    if (id.isEmpty())
        return false;
    const auto apply = [&](PageObject &object) {
        // An object with no link has no tooltip and no window preference
        // either: leaving them behind is how a removed link comes back
        // half-set the next time one is added.
        const QString wantTooltip = link.isEmpty() ? QString() : tooltip;
        const bool wantWindow = link.isEmpty() ? false : newWindow;
        if (object.link == link && object.linkTooltip == wantTooltip
            && object.linkNewWindow == wantWindow)
            return false;
        object.link = link;
        object.linkTooltip = wantTooltip;
        object.linkNewWindow = wantWindow;
        return true;
    };

    const auto sweep = [&](QVector<PageObject> &objects) {
        for (PageObject &object : objects)
            if (object.id == id)
                return apply(object) ? 1 : -1;
        return 0;
    };

    for (Page &page : m_pages) {
        const int result = sweep(page.objects);
        if (result != 0) {
            if (result > 0)
                touch();
            return result > 0;
        }
    }
    for (Master &master : m_masters) {
        for (QVector<PageObject> *objects : {&master.objects, &master.rightObjects}) {
            const int result = sweep(*objects);
            if (result != 0) {
                if (result > 0)
                    touch();
                return result > 0;
            }
        }
    }
    return false;
}

int Publication::pageForAnchor(const QString &objectId) const
{
    if (objectId.isEmpty())
        return 0;
    for (int page = 0; page < m_pages.size(); ++page)
        for (const PageObject &object : m_pages.at(page).objects)
            if (object.id == objectId)
                return page + 1;
    for (const Master &master : m_masters) {
        bool onThisMaster = false;
        for (const QVector<PageObject> *objects : {&master.objects, &master.rightObjects})
            for (const PageObject &object : *objects)
                if (object.id == objectId)
                    onThisMaster = true;
        if (!onThisMaster)
            continue;
        for (int page = 0; page < m_pages.size(); ++page)
            if (m_pages.at(page).masterIds.contains(master.id))
                return page + 1;
        return 0;
    }
    return 0;
}

} // namespace Doc

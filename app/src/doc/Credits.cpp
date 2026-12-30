#include "Credits.h"

#include "../text/Story.h"

#include <QSet>

namespace Doc {

namespace {

QString folded(const QString &text)
{
    return text.simplified().toCaseFolded();
}

/** The text a reader can see, a string per story or field, folded so a
 *  credit matches however its case and spacing were changed on the page. */
QStringList visibleTexts(const Publication &publication)
{
    QStringList out;
    for (const QString &id : publication.storyIds()) {
        if (const Text::Story *story = publication.story(id))
            out.append(folded(story->plainText()));
    }
    const auto take = [&out](const QVector<PageObject> &objects) {
        for (const PageObject &o : objects) {
            if (!o.text.isEmpty())
                out.append(folded(o.text));
        }
    };
    for (const Page &page : publication.pages())
        take(page.objects);
    for (const Master &master : publication.masters()) {
        take(master.objects);
        take(master.rightObjects);
    }
    return out;
}

} // namespace

QString creditLine(const Credit &credit)
{
    if (!credit.attribution.trimmed().isEmpty())
        return credit.attribution.simplified();
    QString line = credit.title.isEmpty() ? QStringLiteral("Untitled")
                                          : QStringLiteral("“%1”").arg(credit.title);
    if (!credit.creator.isEmpty())
        line += QStringLiteral(" by %1").arg(credit.creator);
    if (!credit.licence.isEmpty())
        line += QStringLiteral(", %1").arg(credit.licence);
    if (!credit.source.isEmpty())
        line += QStringLiteral(", via %1").arg(credit.source);
    return line;
}

QVector<Credit> credits(const Publication &publication)
{
    QVector<Credit> out;
    QSet<QString> seen;
    const auto take = [&](const QVector<PageObject> &objects) {
        for (const PageObject &o : objects) {
            if (o.credit.isEmpty())
                continue;
            const QString key = o.credit.url.isEmpty() ? creditLine(o.credit) : o.credit.url;
            if (seen.contains(key))
                continue;
            seen.insert(key);
            out.append(o.credit);
        }
    };
    for (const Page &page : publication.pages())
        take(page.objects);
    for (const Master &master : publication.masters()) {
        take(master.objects);
        take(master.rightObjects);
    }
    return out;
}

QString creditsText(const Publication &publication)
{
    const QVector<Credit> all = credits(publication);
    if (all.isEmpty())
        return {};
    QStringList lines{QStringLiteral("Credits")};
    for (const Credit &credit : all)
        lines.append(creditLine(credit));
    return lines.join(QLatin1Char('\n'));
}

bool isCredited(const Publication &publication, const Credit &credit)
{
    const QString line = folded(creditLine(credit));
    const QString creator = folded(credit.creator);
    const QString licence = folded(credit.licence);
    for (const QString &text : visibleTexts(publication)) {
        if (text.contains(line))
            return true;
        if (!creator.isEmpty() && !licence.isEmpty() && text.contains(creator)
            && text.contains(licence))
            return true;
    }
    return false;
}

} // namespace Doc

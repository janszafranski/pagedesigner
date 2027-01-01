#include "FontCatalogue.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QSettings>

namespace Text {

namespace {

constexpr int kRecentLimit = 12;

/** A family name read for what kind of face it probably is, for the case
 *  where there is no installed family of that name and Qt's own substitution
 *  table has nothing to say either. A publication set in Garamond should open
 *  in *a serif*, not in whatever the system's default sans happens to be. */
QFont::StyleHint hintFor(const QString &family)
{
    const QString name = family.toLower();
    static const char *monospace[] = {"mono", "courier", "consol", "code", "typewriter"};
    for (const char *needle : monospace)
        if (name.contains(QLatin1String(needle)))
            return QFont::TypeWriter;
    static const char *serif[] = {"serif", "times", "garamond", "georgia", "minion", "caslon",
                                  "baskerville", "bodoni", "book", "palatino", "roman", "slab"};
    for (const char *needle : serif)
        if (name.contains(QLatin1String(needle)))
            return QFont::Serif;
    static const char *script[] = {"script", "hand", "brush", "comic", "casual"};
    for (const char *needle : script)
        if (name.contains(QLatin1String(needle)))
            return QFont::Cursive;
    return QFont::SansSerif;
}

} // namespace

FontCatalogue::FontCatalogue()
{
    load();
}

QStringList FontCatalogue::installed()
{
    static QStringList cached;
    if (cached.isEmpty()) {
        cached = QFontDatabase::families();
        // Qt reports the fontconfig aliases too, which are not families a
        // person chooses: a list with both "Noto Sans" and "sans-serif" in it
        // reads as a bug.
        cached.removeAll(QStringLiteral("sans-serif"));
        cached.removeAll(QStringLiteral("serif"));
        cached.removeAll(QStringLiteral("monospace"));
        cached.removeAll(QStringLiteral("cursive"));
        cached.removeAll(QStringLiteral("fantasy"));
        cached.sort(Qt::CaseInsensitive);
    }
    return cached;
}

bool FontCatalogue::isInstalled(const QString &family)
{
    if (family.isEmpty())
        return false;
    const QStringList families = installed();
    for (const QString &candidate : families)
        if (candidate.compare(family, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

QString FontCatalogue::technology(const QString &family)
{
    if (!isInstalled(family))
        return {};
    // Qt does not report the format of a family, and the honest distinction a
    // person cares about is whether the face has OpenType features to offer —
    // which is what the OpenType control on the Text toolbar is enabled by.
    const QFont font(family);
    if (QFontDatabase::isSmoothlyScalable(family))
        return QFontInfo(font).fixedPitch() ? QStringLiteral("OpenType, fixed pitch")
                                            : QStringLiteral("OpenType");
    return QStringLiteral("Bitmap");
}

QStringList FontCatalogue::matching(const QString &filter)
{
    if (filter.isEmpty())
        return installed();
    QStringList out;
    const QStringList families = installed();
    for (const QString &family : families)
        if (family.contains(filter, Qt::CaseInsensitive))
            out << family;
    return out;
}

QString FontCatalogue::substituteFor(const QString &family)
{
    if (isInstalled(family))
        return family;

    // Qt's own substitution table first: it is where a user's or a
    // distribution's explicit "set Helvetica in Nimbus Sans" lives.
    const QStringList substitutes = QFont::substitutes(family);
    for (const QString &candidate : substitutes)
        if (isInstalled(candidate))
            return candidate;

    QFont font(family);
    font.setStyleHint(hintFor(family), QFont::PreferMatch);
    const QString resolved = QFontInfo(font).family();
    if (isInstalled(resolved))
        return resolved;

    const QStringList families = installed();
    return families.isEmpty() ? QStringLiteral("Noto Sans") : families.first();
}

QHash<QString, QString> FontCatalogue::substitutions(const QStringList &families)
{
    QHash<QString, QString> out;
    for (const QString &family : families) {
        if (family.isEmpty() || isInstalled(family))
            continue;
        out.insert(family, substituteFor(family));
    }
    return out;
}

void FontCatalogue::noteUsed(const QString &family)
{
    if (family.isEmpty())
        return;
    m_recent.removeAll(family);
    m_recent.prepend(family);
    while (m_recent.size() > kRecentLimit)
        m_recent.removeLast();
    save();
}

QStringList FontCatalogue::favourites()
{
    return QSettings().value(QStringLiteral("fonts/favourites")).toStringList();
}

bool FontCatalogue::isFavourite(const QString &family)
{
    return !family.isEmpty() && favourites().contains(family);
}

void FontCatalogue::setFavourite(const QString &family, bool favourite)
{
    if (family.isEmpty() || isFavourite(family) == favourite)
        return;
    QStringList list = favourites();
    list.removeAll(family);
    if (favourite) {
        list.append(family);
        list.sort(Qt::CaseInsensitive);
    }
    QSettings().setValue(QStringLiteral("fonts/favourites"), list);
    Q_EMIT FontFavourites::instance().changed();
}

void FontCatalogue::load()
{
    m_recent = QSettings().value(QStringLiteral("fonts/recent")).toStringList();
}

void FontCatalogue::save() const
{
    QSettings().setValue(QStringLiteral("fonts/recent"), m_recent);
}

FontFavourites &FontFavourites::instance()
{
    static FontFavourites one;
    return one;
}

} // namespace Text

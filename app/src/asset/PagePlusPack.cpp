#include "PagePlusPack.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace Asset {
namespace PagePlus {

namespace {

/** The catalogue's file name, inside the archive. `tools/pageplus-catalogue.py`
 *  in `just-a-collection-of-apps` writes it (JAN-159) and leaves a copy in the
 *  archive beside the templates, which is the copy this reads. */
const QLatin1String kCatalogueFile("pageplus-templates.json");

QString expand(const QString &path)
{
    if (path.startsWith(QLatin1Char('~')))
        return QDir::homePath() + path.mid(1);
    return path;
}

/** The archive, read once per call of archive() and cached only for as long as
 *  the entries are: the entries are keyed to a root, so forgetting one without
 *  the other would give paths under the wrong archive. */
QString &cachedRoot()
{
    static QString root;
    return root;
}

QVector<Entry> &cachedEntries()
{
    static QVector<Entry> entries;
    return entries;
}

bool looksLikeArchive(const QString &root)
{
    if (root.isEmpty())
        return false;
    return QFileInfo(root + QStringLiteral("/Templates")).isDir()
        && QFileInfo(root + QStringLiteral("/gallery")).isDir();
}

Entry entryFromJson(const QJsonObject &o)
{
    Entry e;
    e.key = o.value(QStringLiteral("key")).toString();
    e.name = o.value(QStringLiteral("name")).toString();
    e.family = o.value(QStringLiteral("family")).toString();
    e.pack = o.value(QStringLiteral("pack")).toString();
    e.group = o.value(QStringLiteral("group")).toString();
    e.kind = o.value(QStringLiteral("kind")).toString().replace(QLatin1Char('_'),
                                                                 QLatin1Char(' '));
    e.ppp = o.value(QStringLiteral("ppp")).toString();
    e.preview = o.value(QStringLiteral("preview")).toString();
    e.paper = o.value(QStringLiteral("paper")).toString();
    e.millimetres = QSizeF(o.value(QStringLiteral("w_mm")).toDouble(),
                           o.value(QStringLiteral("h_mm")).toDouble());
    e.spreads = o.value(QStringLiteral("spreads")).toInt();
    e.masters = o.value(QStringLiteral("masters")).toInt();
    e.stories = o.value(QStringLiteral("stories")).toInt();
    for (const QJsonValue &v : o.value(QStringLiteral("schemes")).toArray())
        e.schemes.append(v.toString());
    return e;
}

} // namespace

QString Entry::labelInPack() const
{
    // QStringLiteral and not QLatin1String: the em dash is three bytes of
    // UTF-8 and Latin-1 would read them as three characters, so the prefix
    // would never match and every card would keep its pack's name.
    for (const QString &dash : {QStringLiteral(" — "), QStringLiteral(" - ")}) {
        if (!pack.isEmpty() && name.startsWith(pack + dash))
            return name.mid(pack.size() + dash.size());
    }
    return name;
}

QStringList searchPath()
{
    QStringList out;
    const QString named =
        QProcessEnvironment::systemEnvironment().value(
            QStringLiteral("PAGEDESIGNER_PAGEPLUS_TEMPLATES"));
    if (!named.isEmpty())
        out.append(expand(named));
    // Where an installer puts a copy, under this application's own data
    // directory — the session one, so `XDG_DATA_HOME` is honoured (JAN-78).
    for (const QString &data : QStandardPaths::standardLocations(QStandardPaths::AppDataLocation))
        out.append(data + QStringLiteral("/pageplus-templates"));
    out.append(expand(QStringLiteral("~/serif-archive/pageplus-templates")));
    out.append(
        expand(QStringLiteral("~/Documents/Development/serif-archive/pageplus-templates")));
    return out;
}

QString archive()
{
    for (const QString &root : searchPath()) {
        if (looksLikeArchive(root))
            return QFileInfo(root).canonicalFilePath();
    }
    return {};
}

const QVector<Entry> &entries()
{
    const QString root = archive();
    if (root != cachedRoot()) {
        cachedRoot() = root;
        cachedEntries().clear();
        QFile f(root + QLatin1Char('/') + kCatalogueFile);
        if (!root.isEmpty() && f.open(QIODevice::ReadOnly)) {
            const QJsonObject catalogue = QJsonDocument::fromJson(f.readAll()).object();
            for (const QJsonValue &v :
                 catalogue.value(QStringLiteral("templates")).toArray()) {
                const Entry e = entryFromJson(v.toObject());
                if (!e.isNull())
                    cachedEntries().append(e);
            }
        }
    }
    return cachedEntries();
}

bool available()
{
    return !entries().isEmpty();
}

Entry entry(const QString &key)
{
    for (const Entry &e : entries()) {
        if (e.key == key)
            return e;
    }
    return {};
}

QStringList families()
{
    QStringList out;
    for (const Entry &e : entries()) {
        if (!out.contains(e.family))
            out.append(e.family);
    }
    return out;
}

QStringList packs(const QString &family)
{
    QStringList out;
    for (const Entry &e : entries()) {
        if (e.family != family)
            continue;
        if (!out.contains(e.pack))
            out.append(e.pack);
    }
    return out;
}

QStringList groups(const QString &family, const QString &pack)
{
    QStringList out;
    for (const Entry &e : entries()) {
        if (e.family != family || e.pack != pack)
            continue;
        if (!out.contains(e.group))
            out.append(e.group);
    }
    return out;
}

QVector<Entry> entriesIn(const QString &family, const QString &pack, const QString &group)
{
    QVector<Entry> out;
    for (const Entry &e : entries()) {
        if (e.family == family && e.pack == pack && e.group == group)
            out.append(e);
    }
    return out;
}

QVector<Entry> search(const QString &query)
{
    QVector<Entry> out;
    const QStringList terms = query.simplified().toLower().split(QLatin1Char(' '),
                                                                 Qt::SkipEmptyParts);
    if (terms.isEmpty())
        return out;
    for (const Entry &e : entries()) {
        const QString haystack = (e.name + QLatin1Char(' ') + e.family + QLatin1Char(' ')
                                  + e.pack + QLatin1Char(' ') + e.group + QLatin1Char(' ')
                                  + e.paper + QLatin1Char(' ')
                                  + QStringLiteral("%1 x %2 mm")
                                        .arg(qRound(e.millimetres.width()))
                                        .arg(qRound(e.millimetres.height()))
                                  + QLatin1Char(' ') + e.schemes.join(QLatin1Char(' ')))
                                     .toLower();
        bool all = true;
        for (const QString &term : terms) {
            if (!haystack.contains(term)) {
                all = false;
                break;
            }
        }
        if (all)
            out.append(e);
    }
    return out;
}

QString pppPath(const Entry &entry)
{
    const QString root = archive();
    if (root.isEmpty() || entry.ppp.isEmpty())
        return {};
    const QString path = root + QStringLiteral("/Templates/") + entry.ppp;
    return QFileInfo(path).isFile() ? path : QString();
}

QString previewPath(const Entry &entry)
{
    const QString root = archive();
    if (root.isEmpty() || entry.preview.isEmpty())
        return {};
    const QString path = root + QStringLiteral("/gallery/") + entry.preview;
    return QFileInfo(path).isFile() ? path : QString();
}

} // namespace PagePlus
} // namespace Asset

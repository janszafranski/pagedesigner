#include "Fonts.h"

#include <QDir>
#include <QFontDatabase>
#include <QSet>
#include <QStandardPaths>

namespace App {
namespace Fonts {

namespace {

QStringList g_families;

} // namespace

int loadBundled()
{
    g_families.clear();

    const QDir dir(QStringLiteral(":/assets/fonts"));
    const QStringList files = dir.entryList(
        {QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files, QDir::Name);
    if (files.isEmpty()) {
        // Not fatal, and not silent either. The only way this happens is a
        // build without the fonts resource, and a font picker that is suddenly
        // sixty families shorter deserves a line in the log rather than a bug
        // report about missing fonts.
        qWarning("fonts: :/assets/fonts is empty — no bundled faces registered");
        return 0;
    }

    QSet<QString> families;
    int loaded = 0;
    for (const QString &file : files) {
        const int id = QFontDatabase::addApplicationFont(dir.filePath(file));
        if (id < 0) {
            qWarning("fonts: Qt refused %s", qPrintable(file));
            continue;
        }
        ++loaded;
        for (const QString &family : QFontDatabase::applicationFontFamilies(id))
            families.insert(family);
    }

    g_families = QStringList(families.cbegin(), families.cend());
    g_families.sort(Qt::CaseInsensitive);
    return loaded;
}

QStringList bundledFamilies()
{
    return g_families;
}

bool isBundled(const QString &family)
{
    for (const QString &one : g_families) {
        if (one.compare(family, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

QString sessionFontDirectory()
{
    // `$XDG_DATA_HOME/fonts/just-a-pagedesigner`, which is where the Python
    // app's install.sh puts them and therefore where an already-installed copy
    // is. `GenericDataLocation` is XDG_DATA_HOME itself rather than this
    // application's subdirectory of it, which is the distinction that makes
    // the fonts visible to every program instead of only to this one.
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/fonts/just-a-pagedesigner");
}

} // namespace Fonts
} // namespace App

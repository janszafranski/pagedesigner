#include "Collection.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace App {
namespace Collection {

namespace {

struct SiblingRecipe
{
    const char *command;
    const char *name;
    const char *description;
};

/** The collection, in the order its launcher lists it. The commands are the
 *  ones each application's own installer creates — `graphicartist` for the
 *  rebuilt GRAPHICartist and `draw` for the Python one it replaces, which is
 *  why both are here: a machine part-way through the changeover has one or the
 *  other, and the menu should offer whichever is installed. */
const SiblingRecipe kSiblings[] = {
    {"graphicartist", "GRAPHICartist", "Vector drawing and illustration"},
    {"draw", "GRAPHICartist", "Vector drawing and illustration"},
    {"paint", "PAINTcanvas", "Photo editing and painting"},
    {"digitalartist", "DIGITALartist", "Digital painting"},
    {"webcreator", "WEBcreator", "Websites"},
    {"movie", "MOVIEeditor", "Video editing"},
    {"collectionofapps", "CREATORsuite", "The launcher for the whole collection"},
};

/** Where `$BIN` is for this collection — what `tools/install-common.sh`
 *  resolves and what every application's launcher command is written into. */
QString binDirectory()
{
    return QDir::homePath() + QStringLiteral("/.local/bin");
}

QString findCommand(const QString &command)
{
    // The session's own bin directory first and `PATH` second, because a
    // desktop launcher often has a shorter `PATH` than a shell — which is the
    // same trap the Python app's installer writes absolute paths to avoid.
    const QString direct = binDirectory() + QLatin1Char('/') + command;
    if (QFileInfo(direct).isExecutable())
        return direct;
    return QStandardPaths::findExecutable(command);
}

QStringList guideCandidates(const QString &stem)
{
    QStringList out;
    const QString binary = QCoreApplication::applicationDirPath();
    // Beside the binary, which is where an installed copy's are.
    for (const QString &suffix : {QStringLiteral(".pdf"), QStringLiteral(".html")})
        out.append(binary + QLatin1Char('/') + stem + suffix);
    // This application's data directory, which is where `install.sh` puts
    // them.
    for (const QString &data :
         QStandardPaths::standardLocations(QStandardPaths::AppDataLocation)) {
        for (const QString &suffix : {QStringLiteral(".pdf"), QStringLiteral(".html")})
            out.append(data + QLatin1Char('/') + stem + suffix);
    }
    // And the source tree's generated guides, so a build run out of the tree
    // opens the one `tools/guidegen` has just written.
    const QString source = QStringLiteral(PAGEDESIGNER_SOURCE_DIR);
    if (!source.isEmpty()) {
        for (const QString &suffix : {QStringLiteral(".pdf"), QStringLiteral(".html")})
            out.append(source + QStringLiteral("/docs/guide/") + stem + suffix);
    }
    return out;
}

QString stemFor(Guide guide)
{
    return guide == Guide::UserGuide ? QStringLiteral("manual")
                                     : QStringLiteral("quickstart");
}

} // namespace

QString guideTitle(Guide guide)
{
    return guide == Guide::UserGuide ? QStringLiteral("User Guide")
                                     : QStringLiteral("Quick Start Guide");
}

QString guidePath(Guide guide)
{
    for (const QString &candidate : guideCandidates(stemFor(guide))) {
        if (QFileInfo(candidate).isFile())
            return candidate;
    }
    return {};
}

QStringList guideSearchPath()
{
    QStringList out;
    for (Guide guide : {Guide::UserGuide, Guide::QuickStart}) {
        for (const QString &candidate : guideCandidates(stemFor(guide))) {
            const QString directory = QFileInfo(candidate).absolutePath();
            if (!out.contains(directory))
                out.append(directory);
        }
    }
    return out;
}

bool hasGuide(Guide guide)
{
    return !guidePath(guide).isEmpty();
}

QString onlineGuideUrl()
{
    return QStringLiteral(
        "https://janszafranski.github.io/just-a-collection-of-apps/pagedesigner.html");
}

QString coffeeUrl()
{
    return QStringLiteral("https://buymeacoffee.com/IryQXWM5Id");
}

QVector<Sibling> siblings()
{
    QVector<Sibling> out;
    QStringList seenNames;
    for (const SiblingRecipe &recipe : kSiblings) {
        Sibling sibling;
        sibling.command = QString::fromLatin1(recipe.command);
        sibling.name = QString::fromLatin1(recipe.name);
        sibling.description = QString::fromLatin1(recipe.description);
        sibling.executable = findCommand(sibling.command);
        // Two commands for one application — `graphicartist` and `draw` — are
        // one menu item. The installed one wins; with neither installed the
        // first is listed, so the menu can still say how to get it.
        const int already = seenNames.indexOf(sibling.name);
        if (already >= 0) {
            if (!out.at(already).isInstalled() && sibling.isInstalled())
                out[already] = sibling;
            continue;
        }
        seenNames.append(sibling.name);
        out.append(sibling);
    }
    return out;
}

bool launch(const Sibling &sibling)
{
    if (!sibling.isInstalled())
        return false;
    // Detached, so closing this application does not take the sibling with
    // it — which is what `start_new_session=True` does in the Python app.
    return QProcess::startDetached(sibling.executable, {});
}

QString installHint(const Sibling &sibling)
{
    return QStringLiteral(
               "“just a… %1” is not installed yet.\n\n"
               "Install it from the “just a… CREATORsuite” launcher, or run its own "
               "install.sh from the collection.")
        .arg(sibling.name);
}

} // namespace Collection
} // namespace App

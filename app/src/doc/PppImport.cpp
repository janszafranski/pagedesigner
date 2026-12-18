#include "PppImport.h"

#include "Publication.h"

#include "../pic/ImageStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace Doc {
namespace PppImport {

namespace {

/** Where `ppp-read.py` can be, in the order it is looked for: beside the
 *  installed binary, in the installed data directory, and — so a developer
 *  build works with no install step — in the source tree the binary was built
 *  from. */
QStringList helperCandidates()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList out{
        appDir + QStringLiteral("/ppp-read.py"),
        appDir + QStringLiteral("/../share/pagedesigner/ppp-read.py"),
        QStringLiteral("/usr/share/pagedesigner/ppp-read.py"),
        QStringLiteral("/usr/local/share/pagedesigner/ppp-read.py"),
    };
#ifdef PAGEDESIGNER_SOURCE_DIR
    out.append(QStringLiteral(PAGEDESIGNER_SOURCE_DIR) + QStringLiteral("/tools/ppp-read.py"));
#endif
    const QString env = qEnvironmentVariable("PAGEDESIGNER_PPP_HELPER");
    if (!env.isEmpty())
        out.prepend(env);
    return out;
}

QString python()
{
    const QString found = QStandardPaths::findExecutable(QStringLiteral("python3"));
    return found.isEmpty() ? QStringLiteral("python3") : found;
}

/** The pictures that arrived as bytes and will not decode, named by where they
 *  are — for `Result::skipped`, so that the import says so.
 *
 *  Nothing upstream of here can know this. The helper's job finishes when it
 *  has the bytes out of the container, so a picture it carried over faithfully
 *  is not in *its* skipped list; and a `PictureUse` whose asset is present
 *  reports as a healthy embedded picture, because `missing` means a *linked*
 *  file that has gone. Between the two sits the one case this looks for: an
 *  embedded picture in a format this build cannot read, which placed an empty
 *  frame and said nothing anywhere. That is how `valposter.ppp` came in with
 *  one photograph of its two and no mention of the other (JAN-483).
 *
 *  Decoded to a thumbnail, once per distinct asset, for the reason
 *  `out/Preflight.cpp` gives at the same call: whether bytes decode at all is
 *  not a question that needs them at full size, and importing a publication of
 *  forty photographs must not decode forty of them to be told they are fine. */
QStringList undecodablePictures(const Publication *publication)
{
    QStringList out;
    QHash<QString, bool> decodes;
    for (const Publication::PictureUse &use : publication->pictureReport()) {
        if (!use.source.startsWith(QLatin1String("asset:")))
            continue;
        const QString key = use.source.mid(6);
        auto known = decodes.constFind(key);
        if (known == decodes.constEnd())
            known = decodes.insert(
                key, !Pic::readDataUri(publication->asset(key), QSize(64, 64)).isNull());
        if (known.value())
            continue;
        out.append(use.masterId.isEmpty()
                       ? QStringLiteral("a picture on page %1").arg(use.page + 1)
                       : QStringLiteral("a picture on a master page"));
    }
    return out;
}

} // namespace

QString nameFilter()
{
    return QStringLiteral("Serif PagePlus publications (*.ppp *.PPP)");
}

QString helperPath()
{
    for (const QString &c : helperCandidates()) {
        const QFileInfo fi(c);
        if (fi.isFile())
            return fi.canonicalFilePath();
    }
    return {};
}

bool available(QString *whyNot)
{
    if (helperPath().isEmpty()) {
        if (whyNot)
            *whyNot = QStringLiteral(
                "The PagePlus reader helper (ppp-read.py) is not installed beside the "
                "application.");
        return false;
    }
    if (QStandardPaths::findExecutable(QStringLiteral("python3")).isEmpty()) {
        if (whyNot)
            *whyNot = QStringLiteral("Reading PagePlus publications needs python3, which is "
                                     "not on the path.");
        return false;
    }
    return true;
}

Result read(const QString &path, Publication *publication)
{
    Result r;

    const QString helper = helperPath();
    if (helper.isEmpty()) {
        available(&r.error);
        return r;
    }

    QProcess proc;
    proc.setProgram(python());
    proc.setArguments({helper, path});
    proc.start();
    if (!proc.waitForStarted(10000)) {
        r.error = QStringLiteral("The PagePlus reader could not be started: %1")
                      .arg(proc.errorString());
        return r;
    }
    // A big publication with embedded photographs takes a few seconds; a
    // minute is generous and still bounded, so a hung helper cannot hang the
    // application.
    if (!proc.waitForFinished(60000)) {
        proc.kill();
        proc.waitForFinished(2000);
        r.error = QStringLiteral("The PagePlus reader did not finish within a minute.");
        return r;
    }

    const QByteArray out = proc.readAllStandardOutput();
    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(out, &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        const QString stderrText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        r.error = stderrText.isEmpty()
            ? QStringLiteral("The PagePlus reader produced nothing this application could read.")
            : QStringLiteral("The PagePlus reader failed:\n%1").arg(stderrText);
        return r;
    }

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("error"))) {
        r.error = root.value(QStringLiteral("error")).toString();
        return r;
    }

    const QJsonObject publicationJson = root.value(QStringLiteral("publication")).toObject();
    if (publicationJson.isEmpty()) {
        r.error = QStringLiteral("%1 holds no pages this application can place.")
                      .arg(QFileInfo(path).fileName());
        return r;
    }

    QString error;
    if (!publication->loadJson(publicationJson, &error)) {
        r.error = QStringLiteral("%1 could not be imported: %2")
                      .arg(QFileInfo(path).fileName(), error);
        return r;
    }

    // A new, unsaved publication. No path, so Save cannot write back to the
    // `.ppp`; modified, so quitting asks rather than discarding the import.
    publication->setFilePath(QString());
    publication->setModified(true);

    const QJsonObject source = root.value(QStringLiteral("source")).toObject();
    r.sourceApp = source.value(QStringLiteral("app")).toString();
    const QString version = source.value(QStringLiteral("appVersion")).toString();
    if (!version.isEmpty())
        r.sourceApp += QLatin1Char(' ') + version;

    for (const QJsonValue &v : root.value(QStringLiteral("warnings")).toArray())
        r.warnings.append(v.toString());
    for (const QJsonValue &v : root.value(QStringLiteral("skipped")).toArray())
        r.skipped.append(v.toString());
    r.themed = root.value(QStringLiteral("themed")).toInt();
    // The reader's own list says what it could not carry over. This adds what
    // it carried over and this application cannot draw, which is the same
    // thing to the person looking at the page.
    r.skipped.append(undecodablePictures(publication));

    r.ok = true;
    return r;
}

} // namespace PppImport
} // namespace Doc

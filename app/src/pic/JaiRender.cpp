#include "JaiRender.h"

#include "app/Collection.h"

#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>

namespace Pic {
namespace JaiRender {

namespace {

/** The command GRAPHICartist's own installer creates. */
const char *kCommand = "graphicartist";

} // namespace

bool isJai(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("jai"), Qt::CaseInsensitive) == 0;
}

QString helperPath()
{
    const QString env = qEnvironmentVariable("PAGEDESIGNER_GRAPHICARTIST");
    if (!env.isEmpty() && QFileInfo(env).isExecutable())
        return env;
    return App::Collection::commandPath(QString::fromLatin1(kCommand));
}

bool available(QString *whyNot)
{
    if (!helperPath().isEmpty())
        return true;
    if (whyNot)
        *whyNot = QStringLiteral(
            "Placing a GRAPHICartist drawing needs “just a… GRAPHICartist” to render it, and "
            "its “graphicartist” command is not installed.");
    return false;
}

Render toSvg(const QString &jai, const QString &svgPath)
{
    Render render;

    const QString name = QFileInfo(jai).fileName();
    const QString helper = helperPath();
    if (helper.isEmpty()) {
        available(&render.error);
        return render;
    }

    QProcess proc;
    proc.setProgram(helper);
    proc.setArguments({QStringLiteral("--export"), svgPath, QFileInfo(jai).absoluteFilePath()});
    // `--export` opens no window, but it is still a Qt application and still
    // needs a platform plugin. Offscreen so that this works with no display at
    // all — which is the suite, and is also a publication rendered on a server.
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    proc.setProcessEnvironment(environment);
    proc.start();
    if (!proc.waitForStarted(10000)) {
        render.error = QStringLiteral("GRAPHICartist could not be started to render %1: %2")
                           .arg(name, proc.errorString());
        return render;
    }
    // A drawing of a few thousand objects takes a moment; a minute is generous
    // and still bounded, so a hung helper cannot hang the application.
    if (!proc.waitForFinished(60000)) {
        proc.kill();
        proc.waitForFinished(2000);
        render.error = QStringLiteral("GRAPHICartist did not finish rendering %1 within a "
                                      "minute.")
                           .arg(name);
        return render;
    }

    const QString said = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    const int code = proc.exitStatus() == QProcess::NormalExit ? proc.exitCode() : -1;

    // `--export`'s codes, from GRAPHICartist's FORMATS §23.8: 2 is the request
    // or the input and 3 is the output. The distinction is the whole reason it
    // has two, so it is kept: one of them is the user's file and one of them is
    // ours.
    if (code == 2) {
        render.error = said.isEmpty()
            ? QStringLiteral("%1 is not a drawing GRAPHICartist can read.").arg(name)
            : said;
        return render;
    }
    if (code == 3) {
        render.error = QStringLiteral("GRAPHICartist could not write a rendering of %1: %2")
                           .arg(name, said);
        return render;
    }
    if (code != 0) {
        // Anything else is the command line itself being refused, and the one
        // way that happens on a working installation is an older GRAPHICartist
        // that has `--screenshot` and not `--export`. Saying so is the
        // difference between a fixable message and a mystery.
        render.error = said.contains(QStringLiteral("Unknown option"))
            ? QStringLiteral("The installed “just a… GRAPHICartist” has no “--export” command, "
                             "so it cannot render %1. It needs a newer build.")
                  .arg(name)
            : QStringLiteral("GRAPHICartist failed to render %1: %2")
                  .arg(name, said.isEmpty() ? proc.errorString() : said);
        return render;
    }

    if (!QFileInfo(svgPath).size()) {
        render.error = QStringLiteral("GRAPHICartist rendered %1 to nothing.").arg(name);
        return render;
    }

    // It warns on stderr whether or not it worked — a format that cannot carry
    // everything in the drawing has still written a file.
    for (const QString &line : said.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        render.warnings.append(line.trimmed());
    render.ok = true;
    return render;
}

} // namespace JaiRender
} // namespace Pic

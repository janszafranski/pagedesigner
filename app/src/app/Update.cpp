#include "Update.h"

#include "Options.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>

namespace App {
namespace Update {

namespace {

/** `D.YMM-NN`: decade, year, month, increment. The whole collection's scheme,
 *  written down in `~/src/graphicartist/docs/VERSIONING.md` and checked by the
 *  top-level CMakeLists. */
const QRegularExpression &pattern()
{
    static const QRegularExpression re(QStringLiteral("^([0-9])\\.([0-9])([0-9]{2})-([0-9]{2})$"));
    return re;
}

/** The four components, or an empty vector when @a version is not in the
 *  scheme. */
QVector<int> components(const QString &version)
{
    const QRegularExpressionMatch match = pattern().match(version.trimmed());
    if (!match.hasMatch())
        return {};
    return {match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt(),
            match.captured(4).toInt()};
}

} // namespace

QString defaultRepository()
{
    return QStringLiteral("janszafranski/pagedesigner");
}

QString defaultBranch()
{
    return QStringLiteral("main");
}

QString repository()
{
    const QString configured = preferences().updateRepository.trimmed();
    QString repo = configured.isEmpty() ? defaultRepository() : configured;
    while (repo.endsWith(QLatin1Char('/')))
        repo.chop(1);
    while (repo.startsWith(QLatin1Char('/')))
        repo = repo.mid(1);
    return repo;
}

QString branch()
{
    const QString configured = preferences().updateBranch.trimmed();
    return configured.isEmpty() ? defaultBranch() : configured;
}

QString versionUrl()
{
    return QStringLiteral("https://raw.githubusercontent.com/%1/%2/VERSION")
        .arg(repository(), branch());
}

QString repositoryUrl()
{
    return QStringLiteral("https://github.com/%1").arg(repository());
}

bool isVersion(const QString &version)
{
    return !components(version).isEmpty();
}

int compareVersions(const QString &a, const QString &b)
{
    const QVector<int> left = components(a);
    const QVector<int> right = components(b);
    // A version we cannot read is older than one we can, and two unreadable
    // ones are the same: an unparseable string must never be the reason an
    // update is announced.
    if (left.isEmpty() || right.isEmpty())
        return left.isEmpty() ? (right.isEmpty() ? 0 : -1) : 1;
    for (int i = 0; i < left.size(); ++i) {
        if (left.at(i) != right.at(i))
            return left.at(i) < right.at(i) ? -1 : 1;
    }
    return 0;
}

QString installedVersion()
{
    return QStringLiteral(PAGEDESIGNER_VERSION);
}

QString Result::summary() const
{
    if (!checked)
        return QStringLiteral("Could not check for updates. %1").arg(error);
    if (available) {
        return QStringLiteral("Version %1 is available. This is %2.").arg(latest, installed);
    }
    if (latest.isEmpty())
        return QStringLiteral("The repository did not say which version it has.");
    return QStringLiteral("This is the current version (%1).").arg(installed);
}

Result check(int timeoutMs)
{
    Result result;
    result.installed = installedVersion();

    QNetworkAccessManager manager;
    const QUrl url(versionUrl());
    QNetworkRequest request(url);
    // A plain text file, and no caching: a check that answered out of the
    // cache would say "no updates" for as long as the cache lasted.
    request.setRawHeader("Accept", "text/plain");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("just-a-pagedesigner/%1").arg(result.installed));

    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&loop, reply] {
        reply->abort();
        loop.quit();
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(qMax(1000, timeoutMs));
    loop.exec();

    if (reply->error() != QNetworkReply::NoError) {
        result.error = timer.isActive() ? reply->errorString()
                                        : QStringLiteral("%1 did not answer in time.")
                                              .arg(url.host());
        reply->deleteLater();
        return result;
    }

    const QString body = QString::fromUtf8(reply->readAll()).trimmed();
    reply->deleteLater();

    result.checked = true;
    // The first line only: a VERSION file is one line, and a repository that
    // answered with a login page should not be mistaken for a version.
    result.latest = body.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (!isVersion(result.latest)) {
        result.checked = false;
        result.error = QStringLiteral("%1 answered with something that is not a version.")
                           .arg(url.host());
        result.latest.clear();
        return result;
    }
    result.available = compareVersions(result.latest, result.installed) > 0;
    return result;
}

QString checkoutDirectory()
{
    // The build-tree path is compiled in, which is what lets a checkout update
    // itself; an installed copy's is somebody else's build directory and is
    // not there, so the `.git` test is what tells the two apart.
    const QString source = QStringLiteral(PAGEDESIGNER_SOURCE_DIR);
    if (!source.isEmpty() && QFileInfo(source + QStringLiteral("/.git")).exists()
        && QFileInfo(source + QStringLiteral("/install.sh")).isFile())
        return source;

    // Or the directory the binary is in, when the binary is inside a checkout
    // — which is how it runs straight out of `build/app`.
    QDir dir(QCoreApplication::applicationDirPath());
    for (int up = 0; up < 4; ++up) {
        if (QFileInfo(dir.filePath(QStringLiteral(".git"))).exists()
            && QFileInfo(dir.filePath(QStringLiteral("install.sh"))).isFile())
            return dir.absolutePath();
        if (!dir.cdUp())
            break;
    }
    return {};
}

QString updateCommand()
{
    const QString checkout = checkoutDirectory();
    if (checkout.isEmpty())
        return {};
    return QStringLiteral("cd %1 && git pull && ./install.sh").arg(checkout);
}

} // namespace Update
} // namespace App

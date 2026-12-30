#include "Online.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>

namespace Asset::Online {

namespace {

std::function<Reply(const QUrl &)> g_fetcher;

const QLatin1String kOpenverse("https://api.openverse.org/v1/images/");
const QLatin1String kIconify("https://api.iconify.design/");

/** Openverse gives an anonymous caller twenty results a page at most. */
constexpr int kOpenversePage = 20;
constexpr int kIconifyPage = 64;
/** How long a search's answer is reused — Pixabay's figure, and a fair one
 *  for a library that changes slowly and a quota of ten a day. */
constexpr qint64 kCacheSeconds = 24 * 60 * 60;

const QLatin1String kLeftKey("onlineAssets/openverseSearchesLeft");
const QLatin1String kLeftDayKey("onlineAssets/openverseSearchesDay");

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::NoLessSafeRedirectPolicy);
    r.setHeader(QNetworkRequest::UserAgentHeader,
                QStringLiteral("just-a-pagedesigner/%1").arg(QStringLiteral(PAGEDESIGNER_VERSION)));
    return r;
}

QString cachePath(const QUrl &url)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/online");
    return dir + QLatin1Char('/')
        + QString::fromLatin1(
               QCryptographicHash::hash(url.toEncoded(), QCryptographicHash::Sha1).toHex())
        + QStringLiteral(".json");
}

QByteArray cached(const QUrl &url)
{
    if (g_fetcher)
        return {};
    QFile file(cachePath(url));
    const QFileInfo info(file);
    if (!info.exists()
        || info.lastModified().secsTo(QDateTime::currentDateTime()) > kCacheSeconds
        || !file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

void keep(const QUrl &url, const QByteArray &body)
{
    if (g_fetcher)
        return;
    const QString path = cachePath(url);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(body);
}

QString today()
{
    return QDateTime::currentDateTimeUtc().date().toString(Qt::ISODate);
}

/** What is left of Openverse's ten, as last read off a reply today. */
int rememberedLeft()
{
    QSettings settings;
    if (settings.value(kLeftDayKey).toString() != today())
        return -1;
    return settings.value(kLeftKey, -1).toInt();
}

void rememberLeft(int left)
{
    QSettings settings;
    settings.setValue(kLeftDayKey, today());
    settings.setValue(kLeftKey, left);
}

QString unreachableMessage(Source source)
{
    return QStringLiteral("Searching %1 needs the internet, and it could not be reached. "
                          "Check your connection and try again.")
        .arg(serviceName(source));
}

QString suffixFor(const Result &result, const Reply &reply)
{
    if (result.source == Source::Icons)
        return QStringLiteral("svg");
    const QByteArray type = reply.headers.value("content-type").toLower();
    if (type.contains("png"))
        return QStringLiteral("png");
    if (type.contains("webp"))
        return QStringLiteral("webp");
    if (type.contains("gif"))
        return QStringLiteral("gif");
    if (type.contains("svg"))
        return QStringLiteral("svg");
    if (type.contains("jpeg") || type.contains("jpg"))
        return QStringLiteral("jpg");
    const QString fromUrl = QFileInfo(result.download.path()).suffix().toLower();
    return fromUrl.isEmpty() ? QStringLiteral("jpg") : fromUrl;
}

} // namespace

int openverseSearchesLeft()
{
    return rememberedLeft();
}

QString sourceName(Source source)
{
    return source == Source::Icons ? QStringLiteral("Icons — Iconify")
                                   : QStringLiteral("Photos — Openverse");
}

QString serviceName(Source source)
{
    return source == Source::Icons ? QStringLiteral("Iconify") : QStringLiteral("Openverse");
}

QUrl searchUrl(Source source, const QString &query, bool commercialOnly)
{
    QUrlQuery q;
    if (source == Source::Icons) {
        QUrl url(kIconify + QStringLiteral("search"));
        q.addQueryItem(QStringLiteral("query"), query.simplified());
        q.addQueryItem(QStringLiteral("limit"), QString::number(kIconifyPage));
        url.setQuery(q);
        return url;
    }
    QUrl url(kOpenverse);
    q.addQueryItem(QStringLiteral("q"), query.simplified());
    if (commercialOnly)
        q.addQueryItem(QStringLiteral("license_type"), QStringLiteral("commercial"));
    q.addQueryItem(QStringLiteral("page_size"), QString::number(kOpenversePage));
    url.setQuery(q);
    return url;
}

QString licenceName(const QString &code, const QString &version)
{
    const QString c = code.trimmed().toLower();
    QString name;
    if (c == QLatin1String("cc0"))
        name = QStringLiteral("CC0");
    else if (c == QLatin1String("pdm"))
        name = QStringLiteral("Public Domain Mark");
    else if (c.isEmpty())
        return {};
    else
        name = QStringLiteral("CC ") + c.toUpper();
    return version.isEmpty() ? name : name + QLatin1Char(' ') + version;
}

QVector<Result> parseOpenverse(const QByteArray &json)
{
    QVector<Result> out;
    const QJsonArray results =
        QJsonDocument::fromJson(json).object().value(QStringLiteral("results")).toArray();
    for (const QJsonValue &value : results) {
        const QJsonObject o = value.toObject();
        Result r;
        r.source = Source::Photos;
        r.id = o.value(QStringLiteral("id")).toString();
        r.title = o.value(QStringLiteral("title")).toString().simplified();
        r.thumbnail = QUrl(o.value(QStringLiteral("thumbnail")).toString());
        r.download = QUrl(o.value(QStringLiteral("url")).toString());
        if (r.id.isEmpty() || !r.download.isValid() || r.download.isEmpty())
            continue;
        Doc::Credit &c = r.credit;
        c.source = serviceName(Source::Photos);
        c.url = o.value(QStringLiteral("foreign_landing_url")).toString();
        if (c.url.isEmpty())
            c.url = r.download.toString();
        c.title = r.title;
        c.creator = o.value(QStringLiteral("creator")).toString().simplified();
        c.creatorUrl = o.value(QStringLiteral("creator_url")).toString();
        c.licence = licenceName(o.value(QStringLiteral("license")).toString(),
                                o.value(QStringLiteral("license_version")).toString());
        c.licenceUrl = o.value(QStringLiteral("license_url")).toString();
        // Openverse writes the whole TASL line itself — title, author, source
        // and licence — which is the line Creative Commons asks for.
        c.attribution = o.value(QStringLiteral("attribution")).toString().simplified();
        out.append(r);
    }
    return out;
}

QVector<Result> parseIconify(const QByteArray &json, bool commercialOnly)
{
    QVector<Result> out;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject sets = root.value(QStringLiteral("collections")).toObject();
    for (const QJsonValue &value : root.value(QStringLiteral("icons")).toArray()) {
        const QString id = value.toString();
        const QString prefix = id.section(QLatin1Char(':'), 0, 0);
        const QString name = id.section(QLatin1Char(':'), 1);
        if (prefix.isEmpty() || name.isEmpty())
            continue;
        const QJsonObject set = sets.value(prefix).toObject();
        const QJsonObject licence = set.value(QStringLiteral("license")).toObject();
        const QString licenceTitle = licence.value(QStringLiteral("title")).toString();
        const QString spdx = licence.value(QStringLiteral("spdx")).toString();
        // An icon whose set does not say what its licence is cannot be
        // credited, so it is not offered.
        if (licenceTitle.isEmpty() && spdx.isEmpty())
            continue;
        if (commercialOnly
            && (spdx.contains(QLatin1String("NC"), Qt::CaseInsensitive)
                || licenceTitle.contains(QLatin1String("NC"))))
            continue;

        Result r;
        r.source = Source::Icons;
        r.id = id;
        r.title = name;
        const QString path = kIconify + prefix + QLatin1Char('/') + name + QStringLiteral(".svg");
        r.thumbnail = QUrl(path + QStringLiteral("?height=96&color=%23000000"));
        r.download = QUrl(path + QStringLiteral("?height=256&color=%23000000"));

        Doc::Credit &c = r.credit;
        const QString setName = set.value(QStringLiteral("name")).toString();
        const QJsonObject author = set.value(QStringLiteral("author")).toObject();
        c.source = serviceName(Source::Icons);
        c.url = QStringLiteral("https://icon-sets.iconify.design/%1/%2/").arg(prefix, name);
        c.title = setName.isEmpty() ? id : QStringLiteral("%1 (%2)").arg(name, setName);
        c.creator = author.value(QStringLiteral("name")).toString();
        c.creatorUrl = author.value(QStringLiteral("url")).toString();
        c.licence = licenceTitle.isEmpty() ? spdx : licenceTitle;
        c.licenceUrl = licence.value(QStringLiteral("url")).toString();
        c.attribution = QStringLiteral("“%1” icon from %2%3, %4, via Iconify")
                            .arg(name, setName.isEmpty() ? prefix : setName,
                                 c.creator.isEmpty() ? QString()
                                                     : QStringLiteral(" by ") + c.creator,
                                 c.licence);
        out.append(r);
    }
    return out;
}

Reply fetch(const QUrl &url, int timeoutMs)
{
    if (g_fetcher)
        return g_fetcher(url);

    Reply out;
    QNetworkAccessManager manager;
    QNetworkReply *reply = manager.get(request(url));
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

    out.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    out.body = reply->readAll();
    for (const QNetworkReply::RawHeaderPair &pair : reply->rawHeaderPairs())
        out.headers.insert(pair.first.toLower(), pair.second);
    out.unreachable = !timer.isActive() || out.status == 0;
    reply->deleteLater();
    return out;
}

void fetchLater(const QUrl &url, QObject *context, std::function<void(QByteArray)> done)
{
    if (g_fetcher) {
        const Reply reply = g_fetcher(url);
        done(reply.status == 200 ? reply.body : QByteArray());
        return;
    }
    static QNetworkAccessManager *manager = new QNetworkAccessManager(qApp);
    QNetworkReply *reply = manager->get(request(url));
    QObject::connect(reply, &QNetworkReply::finished, context,
                     [reply, done = std::move(done)] {
                         const bool ok = reply->error() == QNetworkReply::NoError;
                         done(ok ? reply->readAll() : QByteArray());
                         reply->deleteLater();
                     });
    // A thumbnail whose cell has gone does not keep its request alive.
    QObject::connect(context, &QObject::destroyed, reply, &QNetworkReply::abort);
}

void setFetcher(std::function<Reply(const QUrl &)> fetcher)
{
    g_fetcher = std::move(fetcher);
}

Answer search(Source source, const QString &query, bool commercialOnly)
{
    Answer answer;
    if (query.simplified().isEmpty()) {
        answer.error = QStringLiteral("Type what you are looking for, then press Enter.");
        return answer;
    }
    const QUrl url = searchUrl(source, query, commercialOnly);
    const auto read = [&](const QByteArray &body) {
        answer.results = source == Source::Icons ? parseIconify(body, commercialOnly)
                                                 : parseOpenverse(body);
    };

    const QByteArray kept = cached(url);
    if (!kept.isEmpty()) {
        read(kept);
        answer.fromCache = true;
        if (source == Source::Photos)
            answer.searchesLeft = rememberedLeft();
        return answer;
    }

    const Reply reply = fetch(url);
    if (source == Source::Photos) {
        bool ok = false;
        const int left = reply.headers.value("x-ratelimit-available-anon_search").toInt(&ok);
        if (ok) {
            answer.searchesLeft = left;
            rememberLeft(left);
        }
    }
    if (reply.unreachable) {
        answer.error = unreachableMessage(source);
        return answer;
    }
    if (reply.status == 429) {
        if (source == Source::Photos)
            rememberLeft(0);
        answer.searchesLeft = source == Source::Photos ? 0 : -1;
        answer.error = source == Source::Photos
            ? QStringLiteral("Openverse allows ten photo searches a day without an account, "
                             "and today's are used up. Searches made earlier today still "
                             "show, and Icons can still be searched.")
            : QStringLiteral("Iconify is busy just now. Try again in a minute.");
        return answer;
    }
    if (reply.status != 200) {
        answer.error = QStringLiteral("%1 did not answer that search (HTTP %2). Try again in "
                                      "a moment.")
                           .arg(serviceName(source))
                           .arg(reply.status);
        return answer;
    }
    read(reply.body);
    keep(url, reply.body);
    return answer;
}

QString insert(Doc::Publication *publication, const Result &result, QString *error)
{
    const auto fail = [error](const QString &sentence) {
        if (error)
            *error = sentence;
        return QString();
    };
    if (!publication || result.isNull())
        return fail(QStringLiteral("There is nothing to insert."));

    const Reply reply = fetch(result.download, 60000);
    if (reply.unreachable)
        return fail(QStringLiteral("The %1 could not be downloaded: %2 did not answer. Check "
                                   "your connection and try again.")
                        .arg(result.source == Source::Icons ? QStringLiteral("icon")
                                                            : QStringLiteral("photo"),
                             result.download.host()));
    if (reply.status != 200 || reply.body.isEmpty())
        return fail(QStringLiteral("The %1 could not be downloaded (HTTP %2 from %3).")
                        .arg(result.source == Source::Icons ? QStringLiteral("icon")
                                                            : QStringLiteral("photo"))
                        .arg(reply.status)
                        .arg(result.download.host()));

    // Through a file and embedded, as Create with AI does: the download has
    // no file to call home, so it travels in the publication — and is
    // downloaded once, never linked to the library's server.
    QTemporaryDir directory;
    if (!directory.isValid())
        return fail(QStringLiteral("Could not make a temporary file for the download."));
    const QString path =
        directory.filePath(QStringLiteral("online.") + suffixFor(result, reply));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(reply.body) != reply.body.size())
        return fail(QStringLiteral("Could not write the download to %1.").arg(path));
    file.close();

    QString why;
    const QString id = publication->placePicture(QRectF(), path, true, &why);
    if (id.isEmpty())
        return fail(why.isEmpty() ? QStringLiteral("That download is not a picture.") : why);

    // Placed at its own size, then brought down to something a page can hold
    // and put in the middle of the margins: a 1024-pixel photo is fourteen
    // inches at its own size, and an icon is a mark, not a poster.
    Doc::PageObject o = *publication->object(id);
    const QRectF margins = publication->setup().marginRect();
    const bool icon = result.source == Source::Icons;
    const double maxW = icon ? qMin(144.0, margins.width() / 3) : margins.width() / 2;
    const double maxH = icon ? qMin(144.0, margins.height() / 3) : margins.height() / 2;
    QSizeF size = o.box.size();
    if (size.width() > 0 && size.height() > 0) {
        const double scale = qMin(1.0, qMin(maxW / size.width(), maxH / size.height()));
        size *= scale;
    }
    o.box = QRectF(margins.center() - QPointF(size.width(), size.height()) / 2.0, size);
    o.name = result.title.left(60);
    o.credit = result.credit;
    publication->updateObject(o);
    if (error)
        error->clear();
    return id;
}

} // namespace Asset::Online

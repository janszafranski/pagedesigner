#include "AiImage.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>
#include <QUrlQuery>

namespace Pic {
namespace Ai {

namespace {

QString g_endpoint;

/** True for the errors that mean "nothing on the other end answered at all" —
 *  no DNS, nothing listening, no route, a proxy in the way, or a TLS handshake
 *  that never completed. They are one case to a person: the machine cannot
 *  get to the provider, and the thing to do is look at the connection.
 *
 *  A failed handshake is in here rather than in a message of its own because
 *  "could not be reached" is true of it and "check your connection" is still
 *  the right next move. What it is **not** is a reason to stop verifying the
 *  certificate: the Python app passes `ssl.CERT_NONE`, and carrying that
 *  across would be carrying a hole, so this does not. */
bool isUnreachable(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::UnknownNetworkError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::SslHandshakeFailedError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyConnectionClosedError:
    case QNetworkReply::ProxyNotFoundError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::ProxyAuthenticationRequiredError:
    case QNetworkReply::UnknownProxyError:
        return true;
    default:
        return false;
    }
}

} // namespace

QString providerName()
{
    return QStringLiteral("Pollinations");
}

QString defaultEndpoint()
{
    return QStringLiteral("https://image.pollinations.ai/prompt/");
}

QString endpoint()
{
    if (g_endpoint.isEmpty())
        return defaultEndpoint();
    // A base the prompt is appended to, so it ends in a separator whether or
    // not whoever set it remembered one.
    return g_endpoint.endsWith(QLatin1Char('/')) ? g_endpoint
                                                 : g_endpoint + QLatin1Char('/');
}

void setEndpoint(const QString &base)
{
    g_endpoint = base;
}

QSize defaultSize()
{
    return QSize(1024, 1024);
}

QUrl imageUrl(const QString &prompt, const QSize &size)
{
    // The prompt is a path segment, so every character of it is encoded —
    // including the slashes, which is what stops a description climbing out of
    // the segment it was put in.
    QUrl url(endpoint()
             + QString::fromLatin1(QUrl::toPercentEncoding(prompt.simplified())));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("width"), QString::number(qMax(1, size.width())));
    query.addQueryItem(QStringLiteral("height"), QString::number(qMax(1, size.height())));
    // The Python app's two: no watermark, and the model it settled on.
    query.addQueryItem(QStringLiteral("nologo"), QStringLiteral("true"));
    query.addQueryItem(QStringLiteral("model"), QStringLiteral("flux"));
    url.setQuery(query);
    return url;
}

QString noPromptMessage()
{
    return QStringLiteral("Describe the picture you want, then press Generate.");
}

QString unreachableMessage()
{
    return QStringLiteral("Creating a picture needs the internet, and %1 could not be "
                          "reached. Check your connection and try again.")
        .arg(providerName());
}

QString timedOutMessage(int timeoutMs)
{
    return QStringLiteral("%1 did not answer within %2 seconds. It may be busy — try "
                          "again in a moment.")
        .arg(providerName())
        .arg(qMax(1, timeoutMs / 1000));
}

QString busyMessage(int retryAfterSeconds)
{
    if (retryAfterSeconds > 0)
        return QStringLiteral("%1 makes one free picture at a time, and asks for another "
                              "%2 seconds before the next one. Try again then.")
            .arg(providerName())
            .arg(retryAfterSeconds);
    return QStringLiteral("%1 makes one free picture at a time and is busy just now. "
                          "Give it a minute and try again.")
        .arg(providerName());
}

QString refusedMessage(int httpStatus)
{
    return QStringLiteral("%1 would not make that picture (HTTP %2). Try again in a "
                          "moment, or describe the picture differently.")
        .arg(providerName())
        .arg(httpStatus);
}

QString notAPictureMessage()
{
    return QStringLiteral("%1 answered with something that is not a picture. Try again "
                          "in a moment.")
        .arg(providerName());
}

int retryAfterSeconds(const QByteArray &retryAfterHeader, const QByteArray &body)
{
    bool ok = false;
    const int header = retryAfterHeader.trimmed().toInt(&ok);
    if (ok && header > 0)
        return header;

    // The refusal is JSON, and the wait is in the sentence rather than in a
    // field of its own:
    //
    //   {"status":402,"error":{"code":"FREE_LIMIT","message":"Free limit
    //    reached: 1 image every 45 seconds per IP. Retry after 32s, or …"}}
    //
    // The endpoint sends no `Retry-After` header with it, so reading the
    // sentence is the only way to tell a person how long to wait.
    const QString message = QJsonDocument::fromJson(body)
                                .object()
                                .value(QStringLiteral("error"))
                                .toObject()
                                .value(QStringLiteral("message"))
                                .toString();
    static const QRegularExpression after(QStringLiteral("retry after\\s+(\\d+)\\s*s"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = after.match(message);
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

Result generate(const QString &prompt, const QSize &size, int timeoutMs)
{
    Result result;
    if (prompt.simplified().isEmpty()) {
        result.error = noPromptMessage();
        return result;
    }

    QNetworkAccessManager manager;
    QNetworkRequest request(imageUrl(prompt, size));
    request.setRawHeader("Accept", "image/*");
    // No caching: the same description asked for twice is meant to produce a
    // second picture, not the first one again.
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("just-a-pagedesigner/%1")
                          .arg(QStringLiteral(PAGEDESIGNER_VERSION)));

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

    const QNetworkReply::NetworkError error = reply->error();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    const QByteArray retryAfter = reply->rawHeader("Retry-After");
    reply->deleteLater();

    if (error != QNetworkReply::NoError) {
        if (!timer.isActive())
            result.error = timedOutMessage(timeoutMs);
        else if (isUnreachable(error))
            result.error = unreachableMessage();
        else if (status == 402 || status == 429 || status == 503)
            // Not the description's fault and not the machine's: the free
            // service's own limit, which is one picture at a time. Saying
            // "wait" is the only use a person can make of this.
            result.error = busyMessage(retryAfterSeconds(retryAfter, body));
        else if (status > 0)
            result.error = refusedMessage(status);
        else
            // Something answered, badly, and said nothing about what: a closed
            // connection mid-body, a protocol fault. Not reachable as far as a
            // person is concerned, and the action is the same.
            result.error = unreachableMessage();
        return result;
    }

    if (body.isEmpty() || !result.image.loadFromData(body)) {
        // The format is sniffed from the bytes rather than trusted from the
        // request, for the reason the Python app's `_sniff_mime()` exists:
        // what comes back is not always the format that was asked for.
        result.image = QImage();
        result.error = notAPictureMessage();
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace Ai
} // namespace Pic

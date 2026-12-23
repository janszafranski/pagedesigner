#include "AiProvider.h"

#include "AiKeys.h"
#include "Options.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

namespace App::Ai {

namespace {

const QString kAnthropic = QStringLiteral("anthropic");
const QString kOpenAi = QStringLiteral("openai");
const QString kOllama = QStringLiteral("ollama");

QUrl g_anthropicUrl;

QUrl anthropicUrl()
{
    return g_anthropicUrl.isEmpty() ? QUrl(QStringLiteral("https://api.anthropic.com/v1/messages"))
                                    : g_anthropicUrl;
}

QString joined(const QString &base, const QString &path)
{
    QString b = base.trimmed();
    while (b.endsWith(QLatin1Char('/')))
        b.chop(1);
    return b + path;
}

bool isLocal(const QString &endpoint)
{
    const QString host = QUrl(endpoint.trimmed()).host();
    if (host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
        return true;
    const QHostAddress address(host);
    return !address.isNull() && address.isLoopback();
}

/** The model accepts the current API's effort and fallbacks: the Claude 5
 *  generation. A person who picks an older model in Options gets a request
 *  without them rather than a 400. */
bool currentGeneration(const QString &model)
{
    static const QRegularExpression re(
        QStringLiteral("^claude-(opus|sonnet|fable|mythos)-5"));
    return re.match(model).hasMatch();
}

QString serviceName(const Settings &s)
{
    return provider(s.provider).label;
}

QString errorDetail(const QByteArray &body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    const QJsonValue e = o.value(QLatin1String("error"));
    if (e.isObject())
        return e.toObject().value(QLatin1String("message")).toString();
    return e.toString();
}

} // namespace

QVector<Provider> providers()
{
    return {
        {kAnthropic, QStringLiteral("Anthropic Claude"), QStringLiteral("claude-sonnet-5-6"),
         QString(), false},
        {kOpenAi, QStringLiteral("OpenAI-compatible service"), QString(),
         QStringLiteral("https://api.openai.com/v1"), true},
        {kOllama, QStringLiteral("Ollama, on this computer"), QString(),
         QStringLiteral("http://localhost:11434"), true},
    };
}

Provider provider(const QString &id)
{
    const QVector<Provider> all = providers();
    for (const Provider &p : all) {
        if (p.id == id)
            return p;
    }
    return all.first();
}

Settings Settings::fromPreferences()
{
    const App::Preferences &p = App::preferences();
    const Provider pr = App::Ai::provider(p.aiProvider);
    Settings s;
    s.provider = pr.id;
    s.model = p.aiModel.trimmed().isEmpty() ? pr.defaultModel : p.aiModel.trimmed();
    s.endpoint = !pr.usesEndpoint ? QString()
        : p.aiEndpoint.trimmed().isEmpty() ? pr.defaultEndpoint
                                           : p.aiEndpoint.trimmed();
    return s;
}

bool needsKey(const Settings &s)
{
    if (s.provider == kOllama)
        return false;
    if (s.provider == kOpenAi)
        return !isLocal(s.endpoint);
    return true;
}

QString notReady(const Settings &s, const QString &key)
{
    if (needsKey(s) && key.trimmed().isEmpty()) {
        return QStringLiteral(
                   "There is no key for %1 yet, so nothing has been sent.\n\n"
                   "Add your own key in Tools ▸ Options ▸ AI. It is kept in %2, "
                   "never in a settings file.")
            .arg(serviceName(s), App::AiKeys::storeName());
    }
    if (s.model.trimmed().isEmpty()) {
        return QStringLiteral("Name the model %1 should use in Tools ▸ Options ▸ AI.")
            .arg(serviceName(s));
    }
    if (provider(s.provider).usesEndpoint && !QUrl(s.endpoint).isValid())
        return QStringLiteral("The address in Tools ▸ Options ▸ AI is not a web address.");
    return {};
}

Request makeRequest(const Settings &s, const QString &key, const QString &system,
                    const QString &user)
{
    Request r;
    QJsonObject body;
    r.request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // Generous: a whole multi-page layout at medium effort is a minute or two.
    r.request.setTransferTimeout(5 * 60 * 1000);

    if (s.provider == kAnthropic) {
        r.request.setUrl(anthropicUrl());
        r.request.setRawHeader("x-api-key", key.toUtf8());
        r.request.setRawHeader("anthropic-version", "2026-10-21");
        body.insert(QStringLiteral("model"), s.model);
        body.insert(QStringLiteral("max_tokens"), 16000);
        body.insert(QStringLiteral("system"), system);
        body.insert(QStringLiteral("messages"),
                    QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                           {QStringLiteral("content"), user}}});
        if (currentGeneration(s.model)) {
            body.insert(QStringLiteral("output_config"),
                        QJsonObject{{QStringLiteral("effort"), QStringLiteral("medium")}});
            // A classifier that declines is re-run on a model that may not,
            // inside the same request, rather than shown as a failure.
            r.request.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
            body.insert(QStringLiteral("fallbacks"), QStringLiteral("default"));
        }
    } else {
        const QJsonArray messages{
            QJsonObject{{QStringLiteral("role"), QStringLiteral("system")},
                        {QStringLiteral("content"), system}},
            QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                        {QStringLiteral("content"), user}}};
        body.insert(QStringLiteral("model"), s.model);
        body.insert(QStringLiteral("messages"), messages);
        if (s.provider == kOllama) {
            r.request.setUrl(QUrl(joined(s.endpoint, QStringLiteral("/api/chat"))));
            body.insert(QStringLiteral("stream"), false);
            body.insert(QStringLiteral("format"), QStringLiteral("json"));
        } else {
            r.request.setUrl(QUrl(joined(s.endpoint, QStringLiteral("/chat/completions"))));
        }
        if (!key.trimmed().isEmpty())
            r.request.setRawHeader("Authorization", "Bearer " + key.trimmed().toUtf8());
    }
    r.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return r;
}

bool readAnswer(const Settings &s, int status, const QByteArray &body, QString *text,
                QString *error)
{
    const QString name = serviceName(s);
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    if (status == 401 || status == 403) {
        return fail(QStringLiteral("%1 did not accept the key. Check it in Tools ▸ Options ▸ AI.")
                        .arg(name));
    }
    if (status == 429)
        return fail(QStringLiteral("%1 is limiting how often it can be asked. Wait a minute and "
                                   "try again.")
                        .arg(name));
    if (status == 404 && s.provider != kAnthropic)
        return fail(QStringLiteral("%1 has no model called \"%2\", or the address is wrong. "
                                   "Check both in Tools ▸ Options ▸ AI.")
                        .arg(name, s.model));
    if (status >= 500)
        return fail(QStringLiteral("%1 is having trouble right now (error %2). Try again in a "
                                   "few minutes.")
                        .arg(name)
                        .arg(status));
    if (status >= 400) {
        const QString detail = errorDetail(body);
        return fail(QStringLiteral("%1 refused the request (error %2)%3")
                        .arg(name)
                        .arg(status)
                        .arg(detail.isEmpty() ? QStringLiteral(".") : QStringLiteral(": ") + detail));
    }

    const QJsonObject o = QJsonDocument::fromJson(body).object();
    QString answer;
    QString stop;
    if (s.provider == kAnthropic) {
        stop = o.value(QLatin1String("stop_reason")).toString();
        if (stop == QLatin1String("refusal"))
            return fail(QStringLiteral("The AI declined this request. Try wording it differently."));
        // The last text block: thinking and fallback blocks can come first.
        const QJsonArray content = o.value(QLatin1String("content")).toArray();
        for (const QJsonValue &block : content) {
            if (block.toObject().value(QLatin1String("type")).toString() == QLatin1String("text"))
                answer = block.toObject().value(QLatin1String("text")).toString();
        }
        if (stop == QLatin1String("max_tokens"))
            stop = QStringLiteral("length");
        else if (stop == QLatin1String("schema_enforcement_failed"))
            return fail(QStringLiteral("The AI's layout did not come out right. Try again."));
    } else if (s.provider == kOllama) {
        answer = o.value(QLatin1String("message")).toObject().value(QLatin1String("content")).toString();
        stop = o.value(QLatin1String("done_reason")).toString();
    } else {
        const QJsonObject choice = o.value(QLatin1String("choices")).toArray().at(0).toObject();
        answer = choice.value(QLatin1String("message")).toObject().value(QLatin1String("content")).toString();
        stop = choice.value(QLatin1String("finish_reason")).toString();
    }
    if (stop == QLatin1String("length"))
        return fail(QStringLiteral("The layout was too long and was cut off. Ask for fewer pages "
                                   "or less text."));
    if (answer.trimmed().isEmpty())
        return fail(QStringLiteral("%1 answered with nothing. Try again.").arg(name));
    *text = answer;
    return true;
}

void setAnthropicUrlForTesting(const QUrl &url)
{
    g_anthropicUrl = url;
}

// ------------------------------------------------------------ Generation

Generation::Generation(const Settings &settings, const QString &key, QObject *parent)
    : QObject(parent), m_settings(settings), m_key(key),
      m_network(new QNetworkAccessManager(this))
{
}

Generation::~Generation()
{
    cancel();
}

void Generation::start(const QString &system, const QString &user)
{
    cancel();
    const Request r = makeRequest(m_settings, m_key, system, user);
    m_reply = m_network->post(r.request, r.body);
    connect(m_reply, &QNetworkReply::finished, this, &Generation::done);
}

void Generation::cancel()
{
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void Generation::done()
{
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    if (!reply)
        return;
    reply->deleteLater();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString name = serviceName(m_settings);

    if (status == 0) {
        // Nothing answered at all.
        QString why;
        switch (reply->error()) {
        case QNetworkReply::ConnectionRefusedError:
            why = m_settings.provider == kOllama
                ? QStringLiteral("Ollama is not running on this computer. Start it (\"ollama "
                                 "serve\") and try again.")
                : QStringLiteral("Nothing is answering at the address in Tools ▸ Options ▸ AI.");
            break;
        case QNetworkReply::HostNotFoundError:
            why = QStringLiteral("Could not reach %1. Check the internet connection.").arg(name);
            break;
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError:
            why = QStringLiteral("%1 took too long to answer. Try again, perhaps with a shorter "
                                 "request.")
                      .arg(name);
            break;
        default:
            why = QStringLiteral("Could not reach %1: %2").arg(name, reply->errorString());
            break;
        }
        Q_EMIT failed(why);
        return;
    }

    QString text, error;
    if (readAnswer(m_settings, status, reply->readAll(), &text, &error))
        Q_EMIT finished(text);
    else
        Q_EMIT failed(error);
}

} // namespace App::Ai

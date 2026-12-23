#pragma once

#include <QByteArray>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVector>

class QNetworkAccessManager;
class QNetworkReply;

// The services Create with AI can ask (JAN-994), and the one request it makes
// of each. Plain QNetworkAccessManager and JSON: one POST, one answer, so
// there is nothing an SDK would add that is worth a dependency in a C++ build.
namespace App::Ai {

struct Provider
{
    QString id;             // "anthropic", "openai", "ollama" — the keyring account too
    QString label;          // what Options shows
    QString defaultModel;   // empty: the person has to name one
    QString defaultEndpoint;
    bool usesEndpoint = false;
};

QVector<Provider> providers();
/** @a id's provider, or Anthropic's for an id this build does not know. */
Provider provider(const QString &id);

/** What one request is sent with, resolved from the preferences. */
struct Settings
{
    QString provider = QStringLiteral("anthropic");
    QString model;
    QString endpoint;

    /** From App::preferences(), with the defaults filled in. */
    static Settings fromPreferences();
};

/** Whether @a settings needs a key before anything may be sent. Every paid
 *  service does. A local server — Ollama, or an OpenAI-compatible endpoint on
 *  this machine — does not, and asking for one there would be asking for a
 *  thing that does not exist. */
bool needsKey(const Settings &settings);

/** Why nothing can be sent yet, in words for a person — no key, no model —
 *  or empty when a request can go. Never names the key itself. */
QString notReady(const Settings &settings, const QString &key);

/** The request for @a settings, and its body. Public so a test can read
 *  exactly what would be sent. */
struct Request
{
    QNetworkRequest request;
    QByteArray body;
};
Request makeRequest(const Settings &settings, const QString &key, const QString &system,
                    const QString &user);

/** Read a reply body. True with the model's text in @a text, or false with a
 *  sentence for a person in @a error. */
bool readAnswer(const Settings &settings, int httpStatus, const QByteArray &body,
                QString *text, QString *error);

/** Tests only: send the Anthropic request to @a url instead of
 *  api.anthropic.com, so a mock server can answer it. Empty restores it. */
void setAnthropicUrlForTesting(const QUrl &url);

/** One request in flight. Emits exactly one of finished() or failed(),
 *  unless cancelled, which emits neither. */
class Generation : public QObject
{
    Q_OBJECT
public:
    Generation(const Settings &settings, const QString &key, QObject *parent = nullptr);
    ~Generation() override;

    void start(const QString &system, const QString &user);
    void cancel();
    bool isRunning() const { return m_reply != nullptr; }

Q_SIGNALS:
    void finished(const QString &text);
    void failed(const QString &message);

private:
    void done();

    Settings m_settings;
    QString m_key;
    QNetworkAccessManager *m_network;
    QPointer<QNetworkReply> m_reply;
};

} // namespace App::Ai

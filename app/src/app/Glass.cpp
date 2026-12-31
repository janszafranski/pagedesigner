#include "app/Glass.h"

#include "app/Options.h"
#include "../Tokens.h"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QLocalSocket>
#include <QTimer>
#include <QWidget>

#include <cstdio>
#include <memory>

namespace App::Glass {

namespace {

bool g_photographing = false;
bool g_assumeDesktop = false;
bool g_painting = false;

/** How long one question to the desktop may take. Hyprland answers in well
 *  under a millisecond; a desktop that takes a second is not answering. */
constexpr int kAnswerMs = 1000;
/** How often, and how many times, to look for the window in the desktop's
 *  list after it is shown: a freshly mapped window can take a frame or two to
 *  be listed. Five seconds in all, then it is solid for good (until the next
 *  `check()`). */
constexpr int kLookupMs = 250;
constexpr int kLookups = 20;

QJsonObject object(const QByteArray &json)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    return error.error == QJsonParseError::NoError ? doc.object() : QJsonObject();
}

/** `{"no_blur": true}` → true in @a value; false when the key is missing or
 *  not a boolean, which is "no answer" rather than "no". */
bool boolean(const QByteArray &json, const QString &key, bool *value)
{
    const QJsonValue v = object(json).value(key);
    if (!v.isBool())
        return false;
    *value = v.toBool();
    return true;
}

} // namespace

bool wanted()
{
    const QByteArray forced = qgetenv("PAGEDESIGNER_GLASS").trimmed().toLower();
    if (forced == "1" || forced == "on" || forced == "true")
        return true;
    if (forced == "0" || forced == "off" || forced == "false")
        return false;
    return App::preferences().glass;
}

void setPhotographing(bool photographing) { g_photographing = photographing; }
void assumeDesktopForTests(bool assume) { g_assumeDesktop = assume; }
bool photographing() { return g_photographing; }

QString whyNotSeeThrough()
{
    if (!wanted())
        return QStringLiteral("glass is off");
    if (g_photographing)
        return QStringLiteral("the window is being photographed");
    const QString platform = QGuiApplication::platformName();
    if (platform != QLatin1String("wayland") && !g_assumeDesktop)
        return QStringLiteral("the %1 platform has no desktop to frost the window").arg(platform);
    return {};
}

bool paints(const QWidget *widget)
{
    return g_painting && widget && widget->window()->testAttribute(Qt::WA_TranslucentBackground);
}

void setPainting(bool painting) { g_painting = painting; }

void paintSheet(QWidget *window)
{
    QPainter p(window);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(window->rect(), Tokens::glassColour(QStringLiteral("glass-sheet")));
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    const QColor edge = Tokens::glassColour(QStringLiteral("glass-edge"));
    if (!edge.isValid() || edge.alpha() == 0)
        return;
    QColor quarter = edge, bottom = edge;
    quarter.setAlphaF(edge.alphaF() * kRimFadeQuarter);
    bottom.setAlphaF(edge.alphaF() * kRimFadeBottom);
    QLinearGradient fade(0, 0, 0, window->height());
    fade.setColorAt(0.0, edge);
    fade.setColorAt(0.25, quarter);
    fade.setColorAt(1.0, bottom);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QBrush(fade), kRimWidth));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(window->rect()).adjusted(1.0, 1.0, -1.0, -1.0), kRimRadius,
                      kRimRadius);
}

QString hyprlandSocketDir()
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString signature = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (runtime.isEmpty() || signature.isEmpty() || signature.contains(QLatin1Char('/')))
        return {};
    return QDir(runtime).filePath(QStringLiteral("hypr/") + signature);
}

QString findWindow(const QByteArray &clientsJson, qint64 pid, const QString &title)
{
    const QJsonDocument doc = QJsonDocument::fromJson(clientsJson);
    QString largest;
    qint64 largestArea = -1;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject c = v.toObject();
        if (c.value(QStringLiteral("pid")).toInteger(-1) != pid)
            continue;
        const QString address = c.value(QStringLiteral("address")).toString();
        if (address.isEmpty())
            continue;
        if (!title.isEmpty() && c.value(QStringLiteral("title")).toString() == title)
            return address;
        const QJsonArray size = c.value(QStringLiteral("size")).toArray();
        const qint64 area = qint64(size.at(0).toInt()) * size.at(1).toInt();
        if (area > largestArea) {
            largestArea = area;
            largest = address;
        }
    }
    return largest;
}

bool judge(const QByteArray &blurEnabled, const QByteArray &noBlur, const QByteArray &opaque,
           QString *why)
{
    const auto say = [why](const QString &text) {
        if (why)
            *why = text;
    };
    // `getoption` answers a bool option as {"option": …, "bool": true}; older
    // releases gave {"int": 1}. Either is a clear answer.
    const QJsonObject option = object(blurEnabled);
    bool blur = false;
    if (option.value(QStringLiteral("bool")).isBool())
        blur = option.value(QStringLiteral("bool")).toBool();
    else if (option.value(QStringLiteral("int")).isDouble())
        blur = option.value(QStringLiteral("int")).toInt() != 0;
    else {
        say(QStringLiteral("the desktop did not say whether frost is on"));
        return false;
    }
    if (!blur) {
        say(QStringLiteral("the desktop has frost switched off"));
        return false;
    }
    bool off = true;
    if (!boolean(noBlur, QStringLiteral("no_blur"), &off)) {
        say(QStringLiteral("the desktop did not say whether it frosts this window"));
        return false;
    }
    if (off) {
        say(QStringLiteral("the desktop does not frost this window"));
        return false;
    }
    bool forcedOpaque = true;
    if (!boolean(opaque, QStringLiteral("opaque"), &forcedOpaque)) {
        say(QStringLiteral("the desktop did not say whether this window is forced opaque"));
        return false;
    }
    if (forcedOpaque) {
        say(QStringLiteral("the desktop forces this window opaque"));
        return false;
    }
    say(QStringLiteral("the desktop frosts this window"));
    return true;
}

// ------------------------------------------------------------- FrostWatch

FrostWatch::FrostWatch(QWidget *window)
    : QObject(window), m_window(window), m_dir(hyprlandSocketDir()), m_coalesce(new QTimer(this))
{
    m_why = m_dir.isEmpty() ? QStringLiteral("the desktop is not Hyprland")
                            : QStringLiteral("not asked yet");
    m_coalesce->setSingleShot(true);
    m_coalesce->setInterval(0);
    connect(m_coalesce, &QTimer::timeout, this, [this] {
        m_lookups = 0;
        begin();
    });
    if (window)
        window->installEventFilter(this);
    listen();
}

void FrostWatch::check() { m_coalesce->start(); }

bool FrostWatch::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window
        && (event->type() == QEvent::Show || event->type() == QEvent::WindowActivate))
        check();
    return QObject::eventFilter(watched, event);
}

void FrostWatch::settle(bool frosted, const QString &why)
{
    m_why = why;
    const bool first = !m_answered;
    m_answered = true;
    if (frosted == m_frosted && !first)
        return;
    if (qEnvironmentVariableIsSet("PAGEDESIGNER_GLASS"))
        fprintf(stderr, "glass: %s — %s\n", frosted ? "frosted" : "solid", qPrintable(why));
    if (frosted != m_frosted) {
        m_frosted = frosted;
        Q_EMIT frostedChanged(frosted);
    }
}

void FrostWatch::begin()
{
    if (m_dir.isEmpty() || !m_window) {
        settle(false, m_why);
        return;
    }
    const int round = ++m_round;
    ask("j/clients", [this, round](bool ok, const QByteArray &clients) {
        if (round != m_round)
            return;
        const QString address =
            ok ? findWindow(clients, QCoreApplication::applicationPid(),
                            m_window ? m_window->windowTitle() : QString())
               : QString();
        if (address.isEmpty()) {
            if (ok && ++m_lookups < kLookups) {
                QTimer::singleShot(kLookupMs, this, [this, round] {
                    if (round == m_round)
                        begin();
                });
                return;
            }
            settle(false, ok ? QStringLiteral("the desktop does not list this window")
                             : QStringLiteral("the desktop did not answer"));
            return;
        }
        ask("j/getoption decoration:blur:enabled", [this, round, address](bool ok,
                                                                          const QByteArray &blur) {
            if (round != m_round)
                return;
            if (!ok) {
                settle(false, QStringLiteral("the desktop did not answer"));
                return;
            }
            const QByteArray at = "j/getprop address:" + address.toLatin1();
            ask(at + " no_blur", [this, round, at, blur](bool ok, const QByteArray &noBlur) {
                if (round != m_round)
                    return;
                if (!ok) {
                    settle(false, QStringLiteral("the desktop did not answer"));
                    return;
                }
                ask(at + " opaque", [this, round, blur, noBlur](bool ok, const QByteArray &opaque) {
                    if (round != m_round)
                        return;
                    QString why;
                    const bool frosted = ok && judge(blur, noBlur, opaque, &why);
                    settle(frosted, ok ? why : QStringLiteral("the desktop did not answer"));
                });
            });
        });
    });
}

void FrostWatch::ask(const QByteArray &request,
                     std::function<void(bool ok, const QByteArray &)> answer)
{
    // One connection per question: that is Hyprland's request socket — it
    // answers and hangs up.
    auto *socket = new QLocalSocket(this);
    auto *deadline = new QTimer(socket);
    auto buffer = std::make_shared<QByteArray>();
    auto done = std::make_shared<bool>(false);
    const auto finish = [socket, answer, buffer, done](bool ok) {
        if (*done)
            return;
        *done = true;
        socket->deleteLater();
        answer(ok, *buffer);
    };
    deadline->setSingleShot(true);
    connect(deadline, &QTimer::timeout, socket, [finish, socket] {
        socket->abort();
        finish(false);
    });
    connect(socket, &QLocalSocket::connected, socket, [socket, request] { socket->write(request); });
    connect(socket, &QLocalSocket::readyRead, socket,
            [socket, buffer] { buffer->append(socket->readAll()); });
    connect(socket, &QLocalSocket::disconnected, socket, [socket, buffer, finish] {
        buffer->append(socket->readAll());
        finish(!buffer->isEmpty());
    });
    // Hyprland hangs up once it has answered, which Qt also reports as
    // PeerClosedError; `disconnected` above is what reads that answer.
    connect(socket, &QLocalSocket::errorOccurred, socket,
            [finish](QLocalSocket::LocalSocketError error) {
                if (error != QLocalSocket::PeerClosedError)
                    finish(false);
            });
    deadline->start(kAnswerMs);
    socket->connectToServer(QDir(m_dir).filePath(QStringLiteral(".socket.sock")));
}

void FrostWatch::listen()
{
    // Hyprland's event socket: one line per event, `name>>data`. A settings
    // re-read is the one that can take PAGEdesigner's frost exception away (or
    // give it back) while the window is open.
    if (m_dir.isEmpty())
        return;
    m_events = new QLocalSocket(this);
    connect(m_events, &QLocalSocket::readyRead, this, [this] {
        m_eventBuffer.append(m_events->readAll());
        int nl;
        bool reload = false;
        while ((nl = m_eventBuffer.indexOf('\n')) >= 0) {
            if (m_eventBuffer.startsWith("configreloaded>>"))
                reload = true;
            m_eventBuffer.remove(0, nl + 1);
        }
        if (reload)
            check();
    });
    m_events->connectToServer(QDir(m_dir).filePath(QStringLiteral(".socket2.sock")));
}

} // namespace App::Glass

#include "ScreenColour.h"
#include "ToolCursors.h"

#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QRandomGenerator>
#include <QScreen>
#include <QTimer>
#include <QVector>
#include <QWidget>

#ifdef PAGEDESIGNER_HAVE_QTDBUS
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#endif

namespace {

/** The portal replies with a signal on a request object rather than with a
 *  return value, so something has to be able to receive one. It carries no
 *  D-Bus type in its declaration on purpose — the class is compiled whether or
 *  not this build has Qt's D-Bus module, which keeps moc's view of this file
 *  the same as the compiler's. */
class PortalRequest : public QObject
{
    Q_OBJECT

public:
    bool answered = false;
    uint code = 0;
    QVariantMap results;

public Q_SLOTS:
    void response(uint response, const QVariantMap &values)
    {
        answered = true;
        code = response;
        results = values;
        Q_EMIT done();
    }

Q_SIGNALS:
    void done();
};

bool onWayland()
{
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"),
                                                      Qt::CaseInsensitive);
}

// ----------------------------------------------------------------- the portal

#ifdef PAGEDESIGNER_HAVE_QTDBUS

const char *const kPortalService = "org.freedesktop.portal.Desktop";
const char *const kPortalPath = "/org/freedesktop/portal/desktop";
const char *const kScreenshotInterface = "org.freedesktop.portal.Screenshot";
const char *const kRequestInterface = "org.freedesktop.portal.Request";

/** The version of the session's Screenshot portal, or 0 where there is none.
 *  `PickColor` arrived in version 2: a version 1 portal can take a screenshot
 *  and cannot pick a colour, which is a difference worth knowing before a
 *  button is offered. */
uint portalVersion()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return 0;
    QDBusMessage ask = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
        QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    ask << QString::fromLatin1(kScreenshotInterface) << QStringLiteral("version");
    const QDBusReply<QVariant> reply(bus.call(ask, QDBus::Block, 2000));
    return reply.isValid() ? reply.value().toUInt() : 0;
}

/** The portal's own picker: ask, then wait for the Response signal.
 *
 *  The request's object path is derived from our unique bus name and the token
 *  we send, so it can be listened to *before* the call is made — which is the
 *  only ordering with no race in it. The returned handle is subscribed to as
 *  well in case a portal ever derives it differently. */
QColor portalPick()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return QColor();

    const QString token =
        QStringLiteral("pagedesigner%1").arg(QRandomGenerator::global()->generate(), 0, 16);
    QString sender = bus.baseService(); // ":1.42"
    sender.remove(QLatin1Char(':'));
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    const QString expected =
        QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    PortalRequest request;
    QEventLoop loop;
    QObject::connect(&request, &PortalRequest::done, &loop, &QEventLoop::quit);
    bus.connect(QString::fromLatin1(kPortalService), expected,
                QString::fromLatin1(kRequestInterface), QStringLiteral("Response"), &request,
                SLOT(response(uint, QVariantMap)));

    QDBusMessage ask = QDBusMessage::createMethodCall(
        QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
        QString::fromLatin1(kScreenshotInterface), QStringLiteral("PickColor"));
    // No parent window: the picker is the compositor's and covers everything.
    ask << QString() << QVariantMap{{QStringLiteral("handle_token"), token}};
    const QDBusMessage reply = bus.call(ask, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage)
        return QColor();

    const QString handle = reply.arguments().isEmpty()
        ? QString()
        : reply.arguments().constFirst().value<QDBusObjectPath>().path();
    if (!handle.isEmpty() && handle != expected)
        bus.connect(QString::fromLatin1(kPortalService), handle,
                    QString::fromLatin1(kRequestInterface), QStringLiteral("Response"),
                    &request, SLOT(response(uint, QVariantMap)));

    // A portal that has died between the call and the reply would otherwise
    // leave the application in this loop for good, so the wait has an end to
    // it. Generous, because the user is choosing a colour on the other side of
    // it and being cut off mid-pick is its own fault.
    QTimer::singleShot(120'000, &loop, &QEventLoop::quit);
    loop.exec();

    if (!request.answered) {
        QDBusMessage close = QDBusMessage::createMethodCall(
            QString::fromLatin1(kPortalService), handle.isEmpty() ? expected : handle,
            QString::fromLatin1(kRequestInterface), QStringLiteral("Close"));
        bus.asyncCall(close);
        return QColor();
    }
    if (request.code != 0) // 1 cancelled by the user, 2 ended some other way
        return QColor();

    const QVariant colour = request.results.value(QStringLiteral("color"));
    if (!colour.canConvert<QDBusArgument>())
        return QColor();
    QDBusArgument triple = colour.value<QDBusArgument>();
    if (triple.currentType() != QDBusArgument::StructureType)
        return QColor();
    double red = 0;
    double green = 0;
    double blue = 0;
    triple.beginStructure();
    triple >> red >> green >> blue;
    triple.endStructure();
    return QColor::fromRgbF(qBound(0.0, red, 1.0), qBound(0.0, green, 1.0),
                            qBound(0.0, blue, 1.0));
}

#endif // PAGEDESIGNER_HAVE_QTDBUS

// ------------------------------------------------------- the grab and crosshair

/** One screen, frozen. The colour is read back out of this image rather than
 *  off the live screen, so the pixel sampled is the pixel the user was looking
 *  at when they clicked. */
struct Shot
{
    QRect area;      // where it is, in global logical coordinates
    QImage image;    // its pixels, which may be denser than its area
    qreal ratio = 1; // image pixels per logical pixel
};

QVector<Shot> grabScreens()
{
    QVector<Shot> shots;
    for (QScreen *screen : QGuiApplication::screens()) {
        const QPixmap grabbed = screen->grabWindow(0);
        if (grabbed.isNull())
            continue;
        Shot shot;
        shot.area = screen->geometry();
        shot.image = grabbed.toImage();
        shot.ratio = grabbed.devicePixelRatio();
        shots.append(shot);
    }
    return shots;
}

QColor colourAt(const QVector<Shot> &shots, const QPoint &global)
{
    for (const Shot &shot : shots) {
        if (shot.image.isNull() || !shot.area.contains(global))
            continue;
        const QPoint local = global - shot.area.topLeft();
        const int x = qBound(0, int(local.x() * shot.ratio), shot.image.width() - 1);
        const int y = qBound(0, int(local.y() * shot.ratio), shot.image.height() - 1);
        return shot.image.pixelColor(x, y);
    }
    return QColor();
}

/** The frozen screen under a crosshair. Click samples, Escape and the right
 *  button cancel, and the loupe shows which pixel is under the cursor —
 *  without it a 1px sample is a guess at this size. */
class Dropper : public QWidget
{
public:
    explicit Dropper(QVector<Shot> shots)
        : QWidget(nullptr,
                  Qt::Window | Qt::FramelessWindowHint | Qt::BypassWindowManagerHint
                      | Qt::WindowStaysOnTopHint)
        , m_shots(std::move(shots))
    {
        setObjectName(QStringLiteral("screenColourDropper"));
        QRect whole;
        for (const Shot &shot : m_shots)
            whole |= shot.area;
        m_whole = whole;
        setGeometry(whole);
        // The eyedropper's own cursor, the same one the canvas draws (JAN-1035).
        setCursor(ToolCursors::cursor(QStringLiteral("eyedropper")));
        setMouseTracking(true);
    }

    /** The colour picked, or an invalid one for a cancel. */
    QColor run()
    {
        show();
        raise();
        activateWindow();
        grabMouse();
        grabKeyboard();
        m_loop.exec();
        releaseKeyboard();
        releaseMouse();
        hide();
        return m_picked;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        for (const Shot &shot : m_shots)
            p.drawImage(shot.area.translated(-m_whole.topLeft()), shot.image);
        if (!m_moved)
            return;

        // The loupe: the Span x Span screen pixels around the cursor at Cell
        // times their size, with the one that would be sampled ringed. A 1px
        // sample without one is a guess.
        const QRect box = loupeRect();
        const QPoint source = m_at - QPoint(Span / 2, Span / 2);
        for (int dy = 0; dy < Span; ++dy) {
            for (int dx = 0; dx < Span; ++dx) {
                const QColor one = colourAt(m_shots, source + QPoint(dx, dy));
                p.fillRect(QRect(box.left() + dx * Cell, box.top() + dy * Cell, Cell, Cell),
                           one.isValid() ? one : QColor(Qt::darkGray));
            }
        }
        p.setPen(QPen(Qt::black, 1));
        p.drawRect(box.adjusted(0, 0, -1, -1));
        p.setPen(QPen(Qt::white, 1));
        p.drawRect(QRect(box.left() + (Span / 2) * Cell, box.top() + (Span / 2) * Cell, Cell,
                         Cell));
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        // Only the loupe moves, and the overlay is the size of every screen
        // put together: repainting all of it for each mouse move would make
        // the crosshair lag behind the cursor on a large desktop.
        const QRect was = loupeRect();
        m_at = event->globalPosition().toPoint();
        m_moved = true;
        update(was);
        update(loupeRect());
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_picked = colourAt(m_shots, event->globalPosition().toPoint());
        m_loop.quit();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape)
            m_loop.quit();
    }

private:
    static constexpr int Cell = 8; // screen pixels per loupe cell
    static constexpr int Span = 9; // loupe cells across, odd so one is middle

    /** Where the loupe sits for the cursor's current position, in this
     *  widget's coordinates: below and right of the cursor, and on the other
     *  side of it at the far edges of the desktop. */
    QRect loupeRect() const
    {
        QRect box(QPoint(0, 0), QSize(Span * Cell, Span * Cell));
        const QPoint local = m_at - m_whole.topLeft();
        box.moveTopLeft(local + QPoint(18, 18));
        if (box.right() > width())
            box.moveLeft(local.x() - 18 - box.width());
        if (box.bottom() > height())
            box.moveTop(local.y() - 18 - box.height());
        return box;
    }

    QVector<Shot> m_shots;
    QRect m_whole;
    QPoint m_at;
    bool m_moved = false;
    QColor m_picked;
    QEventLoop m_loop;
};

// ------------------------------------------------------------------- the route

enum class Route { None, Portal, Grab };

Route route()
{
    static const Route found = [] {
        if (onWayland()) {
            // Not the grab route as a fallback: on Wayland it can only ever
            // reach this application's own windows, and an eyedropper that
            // works on everything except the logo the user is sampling is a
            // worse answer than a disabled button that says why.
#ifdef PAGEDESIGNER_HAVE_QTDBUS
            if (portalVersion() >= 2)
                return Route::Portal;
#endif
            return Route::None;
        }
        // The test platforms are named rather than probed. `offscreen`
        // answers grabWindow with a *valid* pixmap of a screen nobody is
        // looking at, so the probe below succeeds there and a pick would hand
        // back black — which is the one failure this feature is not allowed
        // to have, and is what tst_window caught.
        const QString platform = QGuiApplication::platformName();
        if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal"))
            return Route::None;

        // One pixel, to find out whether this platform lets the screen be read
        // at all.
        QScreen *screen = QGuiApplication::primaryScreen();
        if (!screen)
            return Route::None;
        const QPoint origin = screen->geometry().topLeft();
        return screen->grabWindow(0, origin.x(), origin.y(), 1, 1).isNull() ? Route::None
                                                                            : Route::Grab;
    }();
    return found;
}

} // namespace

namespace ScreenColour {

bool isSupported()
{
    return route() != Route::None;
}

QString unavailable()
{
    if (isSupported())
        return QString();
    if (onWayland()) {
#ifdef PAGEDESIGNER_HAVE_QTDBUS
        return QStringLiteral(
            "This Wayland session has no colour picker: a Wayland application cannot read "
            "another one's pixels, and the desktop portal that would do it for us is "
            "missing or too old (xdg-desktop-portal with Screenshot version 2 or newer).");
#else
        return QStringLiteral(
            "This build has no Qt D-Bus module, which is how a Wayland session's colour "
            "picker is reached. Install Qt's D-Bus module and rebuild.");
#endif
    }
    return QStringLiteral("This platform does not let the application read the screen.");
}

QColor pick()
{
    switch (route()) {
    case Route::Portal:
#ifdef PAGEDESIGNER_HAVE_QTDBUS
        return portalPick();
#else
        return QColor();
#endif
    case Route::Grab: {
        QVector<Shot> shots = grabScreens();
        if (shots.isEmpty())
            return QColor();
        // No parent: the overlay covers every screen and takes the mouse and
        // the keyboard for itself, so there is no window for it to be modal
        // to. The dialog that asked for it is behind it, frozen into the
        // snapshot like everything else — which is how a colour can be
        // sampled off the page the dialog is editing.
        Dropper dropper(std::move(shots));
        return dropper.run();
    }
    case Route::None:
        break;
    }
    return QColor();
}

} // namespace ScreenColour

#include "ScreenColour.moc"

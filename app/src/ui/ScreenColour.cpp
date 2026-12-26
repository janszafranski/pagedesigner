#include "ScreenColour.h"
#include "ToolCursors.h"

#include <QApplication>
#include <QEventLoop>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QMainWindow>
#include <QPixmap>
#include <QProcess>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>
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

// ------------------------------------------------------------------ hyprpicker

/** `hyprpicker`, run directly, where the session has no portal that picks.
 *
 *  It is the program `xdg-desktop-portal-hyprland` runs for PickColor in the
 *  first place, so this is the same picker by a shorter road — and the road
 *  that still works when the portal is missing its Screenshot interface, which
 *  is what JAN-1036 found on Jan's Hyprland session: the portal had started
 *  before the session named its desktop, fallen back to the GTK backend for
 *  everything, and offered no Screenshot at all. */
QString hyprpicker()
{
    static const QString found = QStandardPaths::findExecutable(QStringLiteral("hyprpicker"));
    return found;
}

QColor hyprpickerPick()
{
    QProcess picker;
    QEventLoop loop;
    QObject::connect(&picker, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&picker, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
    // Event loop rather than waitForFinished(): the window is painted, and a
    // modal dialog behind the picker is redrawn when it is uncovered.
    picker.start(hyprpicker(), {QStringLiteral("--format=hex"), QStringLiteral("--no-fancy")});
    QTimer::singleShot(120'000, &loop, &QEventLoop::quit); // the same bound as the portal's
    if (picker.state() != QProcess::NotRunning)
        loop.exec();
    if (picker.state() != QProcess::NotRunning) {
        picker.kill();
        picker.waitForFinished(1000);
        return QColor();
    }
    // Escape in hyprpicker prints nothing. Otherwise the colour is its last
    // line of output, `#RRGGBB`, after whatever it chose to log.
    const QStringList lines = QString::fromUtf8(picker.readAllStandardOutput())
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (auto line = lines.crbegin(); line != lines.crend(); ++line) {
        const QString text = line->trimmed();
        if (text.startsWith(QLatin1Char('#')) && QColor::isValidColorName(text))
            return QColor(text);
    }
    return QColor();
}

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

/** What the user did with the crosshair. */
enum class Outcome { Picked, Cancelled, Elsewhere };

/** A frozen picture under a crosshair: every screen on the grab route, or
 *  PAGEdesigner's own window on the page route. Click samples, Escape and the
 *  right button cancel, and the loupe shows which pixel is under the cursor —
 *  without it a 1px sample is a guess at this size.
 *
 *  On the page route it is a `Qt::Popup` over the window it pictures, for two
 *  reasons that are both Wayland's: a popup is the one kind of window a
 *  Wayland client may place over another of its own, and while a popup is up
 *  Qt delivers the clicks a modal dialog would otherwise swallow — the Colour
 *  Selector is modal and the page it samples is behind it. */
class Dropper : public QWidget
{
public:
    /** The whole desktop, frozen: the grab route. */
    explicit Dropper(QVector<Shot> shots)
        : QWidget(nullptr,
                  Qt::Window | Qt::FramelessWindowHint | Qt::BypassWindowManagerHint
                      | Qt::WindowStaysOnTopHint)
        , m_shots(std::move(shots))
    {
        setUp();
    }

    /** @a window, frozen, as a popup over it: the page route. @a banner is the
     *  sentence along its top; @a elsewhere is whether Space hands over to a
     *  picker that reaches other windows. */
    Dropper(QWidget *window, const QString &banner, bool elsewhere)
        : QWidget(window, Qt::Popup | Qt::FramelessWindowHint)
        , m_banner(banner)
        , m_canGoElsewhere(elsewhere)
        , m_popup(true)
    {
        const QPixmap grabbed = window->grab();
        Shot shot;
        shot.area = QRect(window->mapToGlobal(QPoint(0, 0)), window->size());
        shot.image = grabbed.toImage();
        shot.ratio = grabbed.devicePixelRatio();
        m_shots.append(shot);
        setUp();
    }

    /** What the user did, and the colour for a pick (invalid otherwise). */
    Outcome run(QColor *picked)
    {
        show();
        raise();
        activateWindow();
        // A popup has the mouse and the keyboard already, and asking for them
        // again on Wayland is asking the compositor for a grab it gave.
        if (!m_popup) {
            grabMouse();
            grabKeyboard();
        }
        if (isVisible())
            m_loop.exec();
        if (!m_popup) {
            releaseKeyboard();
            releaseMouse();
        }
        hide();
        *picked = m_picked;
        return m_outcome;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        for (const Shot &shot : m_shots)
            p.drawImage(shot.area.translated(-m_whole.topLeft()), shot.image);
        if (!m_banner.isEmpty()) {
            const QRect strip = bannerRect();
            p.fillRect(strip, QColor(29, 35, 41, 230));
            p.setPen(Qt::white);
            p.drawText(strip.adjusted(12, 0, -12, 0), Qt::AlignCenter | Qt::TextWordWrap,
                       m_banner);
        }
        if (!m_moved)
            return;

        // The loupe: the Span x Span pixels around the cursor at Cell times
        // their size, with the one that would be sampled ringed.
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
        // Only the loupe moves, and the overlay can be the size of every
        // screen put together: repainting all of it for each mouse move would
        // make the crosshair lag behind the cursor on a large desktop.
        const QRect was = loupeRect();
        m_at = at(event);
        m_moved = true;
        update(was);
        update(loupeRect());
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        // The banner is read, not sampled through.
        if (!m_banner.isEmpty() && bannerRect().contains(event->position().toPoint()))
            return;
        // A press outside a popup is a press on some other window, which is
        // a cancel and not a pick: colourAt() finds nothing there.
        if (event->button() == Qt::LeftButton)
            m_picked = colourAt(m_shots, at(event));
        m_outcome = m_picked.isValid() ? Outcome::Picked : Outcome::Cancelled;
        m_loop.quit();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape) {
            m_loop.quit();
        } else if (event->key() == Qt::Key_Space && m_canGoElsewhere) {
            m_outcome = Outcome::Elsewhere;
            m_loop.quit();
        }
    }

    void hideEvent(QHideEvent *event) override
    {
        // A popup is closed by Qt, or by the compositor, when the user clicks
        // outside it — which leaves nobody to end the wait but this.
        m_loop.quit();
        QWidget::hideEvent(event);
    }

private:
    static constexpr int Cell = 8; // pixels per loupe cell
    static constexpr int Span = 9; // loupe cells across, odd so one is middle

    void setUp()
    {
        setObjectName(QStringLiteral("screenColourDropper"));
        setAttribute(Qt::WA_NoSystemBackground);
        QRect whole;
        for (const Shot &shot : m_shots)
            whole |= shot.area;
        m_whole = whole;
        setGeometry(whole);
        // The eyedropper's own cursor, the same one the canvas draws (JAN-1035).
        setCursor(ToolCursors::cursor(QStringLiteral("eyedropper")));
        setMouseTracking(true);
    }

    /** Where @a event happened in global logical coordinates, worked out from
     *  this widget's own position rather than taken from the event: Wayland
     *  does not tell a client where its windows are, so a global position is
     *  only ever as good as Qt's guess, and the shots were laid out by the
     *  same guess. */
    QPoint at(const QMouseEvent *event) const
    {
        return event->position().toPoint() + m_whole.topLeft();
    }

    QRect bannerRect() const
    {
        return QRect(0, 0, width(), 40);
    }

    /** Where the loupe sits for the cursor's current position, in this
     *  widget's coordinates: below and right of the cursor, and on the other
     *  side of it at the far edges. */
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
    QString m_banner;
    bool m_canGoElsewhere = false;
    bool m_popup = false;
    bool m_moved = false;
    QColor m_picked;
    Outcome m_outcome = Outcome::Cancelled;
    QEventLoop m_loop;
};

// ------------------------------------------------------------------- the route

/** How a colour is reached outside PAGEdesigner's own windows. */
enum class Route { None, Portal, Hyprpicker, Grab };

Route route()
{
    static const Route found = [] {
        if (onWayland()) {
            // The grab is no route here: on Wayland it can only ever reach
            // this application's own windows, and the page route below does
            // that better — from the window itself, with no screen involved.
#ifdef PAGEDESIGNER_HAVE_QTDBUS
            if (portalVersion() >= 2)
                return Route::Portal;
#endif
            if (!hyprpicker().isEmpty())
                return Route::Hyprpicker;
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

QColor outsidePick()
{
    switch (route()) {
    case Route::Portal:
#ifdef PAGEDESIGNER_HAVE_QTDBUS
        return portalPick();
#else
        return QColor();
#endif
    case Route::Hyprpicker:
        return hyprpickerPick();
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
        QColor picked;
        dropper.run(&picked);
        return picked;
    }
    case Route::None:
        break;
    }
    return QColor();
}

/** The window holding the page: the main window the active window belongs
 *  to, so that the Colour Selector, which is a dialog over it, samples the
 *  page and not itself. */
QWidget *pageWindow()
{
    for (QWidget *w = QApplication::activeWindow(); w;
         w = w->parentWidget() ? w->parentWidget()->window() : nullptr) {
        if (qobject_cast<QMainWindow *>(w))
            return w;
    }
    for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && qobject_cast<QMainWindow *>(w))
            return w;
    return QApplication::activeWindow();
}

} // namespace

namespace ScreenColour {

QString otherWindows()
{
    if (route() != Route::None)
        return QString();
    if (onWayland())
        return QStringLiteral(
            "Other windows cannot be picked from in this session: Wayland only lets the "
            "desktop's own colour picker read them, and this session has none (it needs "
            "xdg-desktop-portal with a Screenshot portal, or hyprpicker).");
    return QStringLiteral("Other windows cannot be picked from: this platform does not let "
                          "an application read the screen.");
}

QString tooltip()
{
    const QString note = otherWindows();
    return note.isEmpty()
        ? QStringLiteral("Sample a colour from the page, or from anywhere on the screen.")
        : QStringLiteral("Sample a colour from the page. ") + note;
}

QColor pick()
{
    // Off Wayland the grab is the whole desktop frozen, the page included, so
    // there is nothing for the page route to add.
    if (route() == Route::Grab)
        return outsidePick();

    QWidget *window = pageWindow();
    if (!window)
        return outsidePick();
    const bool elsewhere = route() != Route::None;
    const QString banner = elsewhere
        ? QStringLiteral("Click a colour on the page.   Space: pick from another window.   "
                         "Esc: cancel.")
        : QStringLiteral("Click a colour on the page.   Esc: cancel.   (Other windows "
                         "cannot be picked from in this session.)");
    QColor picked;
    Outcome outcome;
    {
        Dropper dropper(window, banner, elsewhere);
        outcome = dropper.run(&picked);
    }
    if (outcome == Outcome::Elsewhere)
        return outsidePick();
    return picked;
}

} // namespace ScreenColour

#include "ScreenColour.moc"

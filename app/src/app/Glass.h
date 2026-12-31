#pragma once

// Glass, Stage 2 of JAN-1123 (JAN-1129): whether the main window may be
// see-through, and whether the desktop is actually frosting it.
//
// Route A (Jan, 30 December 2026, JAN-1124): the window is see-through and the
// *desktop* frosts what is behind it. The app never paints frost of its own.
// So a see-through window is only readable while the desktop is frosting it,
// and the app has to know that rather than assume it. On Jan's desktop a rule
// switches frost off for every window and one line lets PAGEdesigner's
// windows through (JAN-1127); if that line is ever lost, a glass window would
// be clear glass over whatever is behind it.
//
// The answer comes from the desktop itself. Hyprland answers, over its own
// socket, `getprop <window> no_blur` for one window and
// `getoption decoration:blur:enabled` for all of them — the same two facts
// its renderer reads when it decides whether to frost a window. Anything other
// than a clear "frost is on for this window" is solid: not Hyprland, no
// socket, a socket that does not answer, a window it does not list, an answer
// that does not parse. So the failure direction is always today's look, never
// clear glass.
//
// What it cannot see: a compositor other than Hyprland. KWin and GNOME have no
// equivalent question an app can ask, so on those the window stays solid. That
// is the plan's "Other desktops: the apps keep the solid look" (JAN-1123).

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QLocalSocket;
class QTimer;
class QWidget;

namespace App::Glass {

/** What the stored setting asks for, unless the environment overrides it:
 *  `PAGEDESIGNER_GLASS=1` forces glass on for this run and `=0` forces it off,
 *  without touching the saved preferences. Off by default. */
bool wanted();

/** Set by `main()` when the run exists to photograph the window —
 *  `--screenshot` and `--howto-shots` — so its pictures are solid whatever the
 *  setting is. They have no desktop behind them. */
void setPhotographing(bool photographing);
bool photographing();

/** Why the main window will not be made see-through on this run, or empty when
 *  it may be. Decided once, before the window exists: a window can only be
 *  made see-through before its native window is created. Glass is off, the run
 *  is photographing, or the platform is not a Wayland desktop (`offscreen`,
 *  which the tests, `tools/guidegen`, `tools/bookgen` and
 *  `tools/howto-shots.sh` all use, has no desktop behind it at all). */
QString whyNotSeeThrough();

/** Tests only: treat the offscreen platform as a desktop that could frost
 *  the window, so a test can build a real see-through `MainWindow` against a
 *  fake Hyprland and measure what glass paints. Never set by the app. */
void assumeDesktopForTests(bool assume);
inline bool windowMaySeeThrough() { return whyNotSeeThrough().isEmpty(); }

/** Whether @a widget should paint glass now: the main window it sits in was
 *  made see-through *and* is currently wearing glass (`setPainting`). The
 *  canvas and the rulers ask this before every paint; anything not inside the
 *  see-through main window — a dialog, a print preview, a test's bare widget —
 *  always answers no. */
bool paints(const QWidget *widget);
void setPainting(bool painting);

/** The shapes of the glass Jan chose (JAN-1134; docs/DESIGN-TOKENS.md §3.11).
 *  Fixed numbers, not metric tokens: the gap and the window rim are odd, and
 *  §1 rule 6 keeps metric tokens even. A Studio panel is a card with corner
 *  radius kCardRadius and kCardGap px of sheet round it; the window's rim is
 *  kRimWidth px, corner radius kRimRadius, and fades from full strength at the
 *  top to kRimFadeQuarter of it a quarter of the way down and kRimFadeBottom
 *  at the bottom. */
constexpr int kCardRadius = 10;
constexpr int kCardGap = 5;
constexpr double kRimWidth = 1.5;
constexpr double kRimRadius = 18;
constexpr double kRimFadeQuarter = 0.55;
constexpr double kRimFadeBottom = 0.35;

/** Paints the glass window's own surface on @a window: the one sheet
 *  (`--glass-sheet`) over the whole of it, *replacing* what was there, and the
 *  window's rim (`--glass-edge`) on top. Everything the chrome paints sits on
 *  this. Only called while the window wears glass. */
void paintSheet(QWidget *window);

/** Hyprland's socket directory for this session, from `XDG_RUNTIME_DIR` and
 *  `HYPRLAND_INSTANCE_SIGNATURE`; empty when either is missing, which is any
 *  desktop that is not Hyprland. */
QString hyprlandSocketDir();

/** The address of this window in Hyprland's `j/clients` answer: the entry with
 *  this process id whose title is @a title, or failing that the largest window
 *  of this process. Empty when the process has no window in the list. */
QString findWindow(const QByteArray &clientsJson, qint64 pid, const QString &title);

/** The verdict from the three answers: `j/getoption decoration:blur:enabled`,
 *  `j/getprop <address> no_blur` and `j/getprop <address> opaque`. Frosted
 *  only when blur is on, this window's `no_blur` is false and it is not
 *  forced opaque. @a why says which answer decided it, for the log. */
bool judge(const QByteArray &blurEnabled, const QByteArray &noBlur, const QByteArray &opaque,
           QString *why = nullptr);

/** Asks the desktop whether it is frosting @a window, now and again whenever
 *  the desktop re-reads its settings (Hyprland's `configreloaded` event) or the
 *  window is activated. Starts solid; `frosted()` turns true only on a clear
 *  answer. Every question is asynchronous, so a desktop that does not answer
 *  never holds up the window. */
class FrostWatch : public QObject
{
    Q_OBJECT
public:
    explicit FrostWatch(QWidget *window);

    bool frosted() const { return m_frosted; }
    /** Why the last answer was what it was, in a few words. */
    QString why() const { return m_why; }

    /** Ask again. Coalesced: several calls in one turn of the event loop make
     *  one round of questions. */
    void check();

Q_SIGNALS:
    void frostedChanged(bool frosted);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void begin();
    void ask(const QByteArray &request, std::function<void(bool ok, const QByteArray &)> answer);
    void settle(bool frosted, const QString &why);
    void listen();

    QPointer<QWidget> m_window;
    QString m_dir;
    QTimer *m_coalesce;
    QLocalSocket *m_events = nullptr;
    QByteArray m_eventBuffer;
    int m_round = 0;
    int m_lookups = 0;
    bool m_frosted = false;
    bool m_answered = false;
    QString m_why;
};

} // namespace App::Glass

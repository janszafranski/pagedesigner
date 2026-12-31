#include "DesktopTheme.h"

#include "Flat.h"
#include "Options.h"
#include "SuiteTheme.h"
#include "../IconLoader.h"
#include "../Tokens.h"

#include <QActionGroup>
#include <QApplication>
#include <QFont>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QRegularExpression>
#include <QSet>
#include <QStyleHints>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace DesktopTheme {

namespace {

/** Where Window comes from, in order of preference. Named separately because
 *  `paletteFromScheme` also asks it "is there a window colour at all?", and the
 *  two must not be able to disagree about the answer. */
const QStringList &windowRoles()
{
    static const QStringList roles{
        QStringLiteral("surfaceContainer"), QStringLiteral("surfaceContainerLow"),
        QStringLiteral("surfaceContainerHigh"), QStringLiteral("surface"),
        QStringLiteral("background")};
    return roles;
}

struct RoleMap {
    QPalette::ColorRole role;
    QStringList from;
};

/** QPalette role ← the first scheme role the file actually carries.
 *
 *  `surfaceContainer` is Window, not `background` — JAN-208. Qt's Window is a
 *  panel/window background; Material You's `background` is the backdrop
 *  *behind* everything and is where the desk rung comes from. Mapping
 *  `background` onto Window left no headroom under it on Jan's own scheme,
 *  whose `background` is pure `#000000`: a step down clamped and handed the
 *  base back, so the canvas stage and the dock beside it were one unbroken
 *  black field (dL* 0.00) exactly where the screenshot Jan pointed at has a
 *  clear edge. Off `surfaceContainer` the desk rung lands on `#000000` —
 *  mocha's own `background`, the relationship the screenshot has — and all four
 *  rungs separate.
 *
 *  The chain never falls through to `background` while any container role
 *  exists, because landing there is the collapse this mapping exists to avoid.
 *
 *  Base is `surfaceContainerHigh`, the role `surfaceContainer` vacated. JAN-208
 *  measured `surface` and `surfaceContainerLow` and both go the wrong way —
 *  against the new Window they sit *away* from the text colour in both
 *  polarities, so a text field would recede behind its own panel.
 *  `surfaceContainerHigh` is the only candidate that steps *toward* the text in
 *  both (+2.68 on mocha, -2.10 on the light fixture), which is the direction
 *  the whole tone ladder is defined in.
 *
 *  It now equals AlternateBase, and that is wanted rather than tolerated: spec
 *  R4 says a list is one unbroken fill, so a zebra stripe that cannot be seen
 *  is the correct amount of zebra stripe.
 *
 *  Mid and Dark are the one place this reads the spec rather than quoting it:
 *  JAN-206 says outline → Mid/Dark, but giving both roles one colour makes
 *  every `palette(mid)` → `palette(dark)` hover invisible. So Mid is the
 *  quieter outlineVariant and Dark the stronger outline — also the right way
 *  round in Qt's own terms in both polarities. Ratified on JAN-208. */
const QVector<RoleMap> &roleMap()
{
    static const QVector<RoleMap> map{
        {QPalette::Window, windowRoles()},
        {QPalette::WindowText, {QStringLiteral("onSurface"), QStringLiteral("onBackground")}},
        {QPalette::Base,
         {QStringLiteral("surfaceContainerHigh"), QStringLiteral("surfaceContainerHighest"),
          QStringLiteral("surfaceBright"), QStringLiteral("surface")}},
        {QPalette::AlternateBase,
         {QStringLiteral("surfaceContainerHigh"), QStringLiteral("surfaceContainer")}},
        {QPalette::Text, {QStringLiteral("onSurface"), QStringLiteral("onBackground")}},
        {QPalette::Button,
         {QStringLiteral("surfaceContainerHigh"), QStringLiteral("surfaceContainer"),
          QStringLiteral("surface")}},
        {QPalette::ButtonText, {QStringLiteral("onSurface"), QStringLiteral("onBackground")}},
        {QPalette::Light,
         {QStringLiteral("surfaceBright"), QStringLiteral("surfaceContainerHighest")}},
        {QPalette::Midlight,
         {QStringLiteral("surfaceContainerHighest"), QStringLiteral("surfaceContainerHigh")}},
        {QPalette::Mid, {QStringLiteral("outlineVariant"), QStringLiteral("outline")}},
        {QPalette::Dark, {QStringLiteral("outline"), QStringLiteral("outlineVariant")}},
        {QPalette::Shadow, {QStringLiteral("shadow")}},
        {QPalette::Highlight, {QStringLiteral("primary")}},
        {QPalette::HighlightedText, {QStringLiteral("onPrimary")}},
        {QPalette::ToolTipBase,
         {QStringLiteral("surfaceContainerHighest"), QStringLiteral("surfaceContainer")}},
        {QPalette::ToolTipText, {QStringLiteral("onSurface"), QStringLiteral("onBackground")}},
        {QPalette::PlaceholderText,
         {QStringLiteral("onSurfaceVariant"), QStringLiteral("outline")}},
        {QPalette::Link, {QStringLiteral("primary")}},
        {QPalette::LinkVisited, {QStringLiteral("tertiary"), QStringLiteral("secondary")}},
        {QPalette::BrightText, {QStringLiteral("error")}},
    };
    return map;
}

/** Greyed-out text and surfaces, so a disabled control is quiet rather than
 *  invisible on a near-black window. */
const QVector<RoleMap> &disabledMap()
{
    static const QVector<RoleMap> map{
        {QPalette::WindowText, {QStringLiteral("outline"), QStringLiteral("outlineVariant")}},
        {QPalette::Text, {QStringLiteral("outline"), QStringLiteral("outlineVariant")}},
        {QPalette::ButtonText, {QStringLiteral("outline"), QStringLiteral("outlineVariant")}},
        {QPalette::Base,
         {QStringLiteral("surfaceContainerLow"), QStringLiteral("surfaceContainer")}},
        {QPalette::Button, {QStringLiteral("surfaceContainer"), QStringLiteral("surface")}},
        {QPalette::Highlight,
         {QStringLiteral("surfaceContainerHigh"), QStringLiteral("surfaceContainer")}},
        {QPalette::HighlightedText,
         {QStringLiteral("onSurfaceVariant"), QStringLiteral("outline")}},
    };
    return map;
}

/** The roles the menu-bar guard watches. The accent is in the list because it
 *  is the one `darkly` reverts intermittently (JAN-218). */
constexpr QPalette::ColorRole barRoles[] = {QPalette::Window, QPalette::WindowText,
                                            QPalette::Highlight, QPalette::HighlightedText};

QString envOr(const char *name, const QString &fallback)
{
    const QString value = qEnvironmentVariable(name);
    return value.isEmpty() ? fallback : value;
}

/** Jan's real home, not the one an agent run happens to be started in.
 *
 *  The same reasoning as `tools/session-paths.sh`, in one line: an agent run
 *  rewrites `$HOME` into a `/tmp` sandbox, so `QDir::homePath()` here would
 *  resolve the scheme file to a path that does not exist and the guard would
 *  pass by reading nothing. There is no fix for that inside the process — the
 *  caller points `JUSTA_SCHEME_FILE` at the real file — but resolving
 *  `XDG_STATE_HOME` first at least honours a session that sets it. */
QString stateHome()
{
    return envOr("XDG_STATE_HOME", QDir::homePath() + QStringLiteral("/.local/state"));
}

QColor pick(const QHash<QString, QColor> &roles, const QStringList &names)
{
    for (const QString &n : names) {
        const auto found = roles.constFind(n);
        if (found != roles.cend())
            return *found;
    }
    return {};
}

/** The config root the desktop's colour files are read from. */
QString configHomeOr(const QString &configHome)
{
    if (!configHome.isEmpty())
        return configHome;
    return envOr("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
}

/** `#1d2027`, or `rgb(29,32,39)`, as a colour. Invalid for anything else.
 *
 *  Both spellings because GTK writes either and both appear in the wild in the
 *  same file; the hex branch is Qt's own parser, which takes `#rgb` through
 *  `#rrrrggggbbbb`. */
QColor cssColour(const QString &text)
{
    if (text.startsWith(QLatin1Char('#')))
        return QColor(text);
    static const QRegularExpression number(QStringLiteral("[0-9.]+"));
    QVector<int> parts;
    auto it = number.globalMatch(text);
    while (it.hasNext() && parts.size() < 3)
        parts.append(int(it.next().captured(0).toDouble()));
    return parts.size() == 3 ? QColor(parts[0], parts[1], parts[2]) : QColor();
}

/** Every `@define-color` in @a path, and in whatever it `@import`s, merged.
 *
 *  **Following `@import` is the whole point** (JAN-469). Jan's own
 *  `gtk-4.0/gtk.css` is twenty-one bytes — `@import 'colors.css';` — and
 *  nothing else, which is how `dots-hyprland` and matugen write GTK colours on
 *  this machine. A reader that only regex-matches the file it was handed finds
 *  no colour at all there and reports "this desktop has no opinion", which is
 *  not the same thing and resolves to dark by default.
 *
 *  An earlier define wins over a later one, because an `@import` at the top of
 *  a file is a set of defaults the body then overrides — so the importing file
 *  is parsed into the map first and the import only fills gaps.
 *
 *  @a seen holds canonical paths already parsed, so an import cycle terminates;
 *  @a depth bounds a chain of them. Both are belt and braces on a file nobody
 *  malicious writes, and cost one `QFileInfo` per import. */
void collectDefines(const QString &path, QHash<QString, QString> *into,
                    QSet<QString> *seen, int depth = 0)
{
    static constexpr int kMaxImportDepth = 8;
    if (depth > kMaxImportDepth)
        return;
    const QString canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty() || seen->contains(canonical))
        return;
    seen->insert(canonical);

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QString text = QString::fromUtf8(f.readAll());

    static const QRegularExpression define(
        QStringLiteral("@define-color\\s+([A-Za-z0-9_-]+)\\s+"
                       "(#[0-9a-fA-F]{3,12}|rgba?\\([^)]*\\))\\s*;"));
    auto defines = define.globalMatch(text);
    while (defines.hasNext()) {
        const QRegularExpressionMatch m = defines.next();
        // First writer wins: see the note above on import order.
        if (!into->contains(m.captured(1)))
            into->insert(m.captured(1), m.captured(2));
    }

    // `@import 'colors.css';` and `@import url("colors.css");`, resolved
    // relative to the importing file — which is what CSS says and, more to the
    // point, the only thing that works: `colors.css` sits beside `gtk.css` in
    // `gtk-4.0/`, and resolving it against the process's working directory
    // would find nothing.
    static const QRegularExpression import(
        QStringLiteral("@import\\s+(?:url\\()?\\s*['\"]([^'\"]+)['\"]\\s*\\)?\\s*;"));
    const QDir dir = QFileInfo(path).absoluteDir();
    auto imports = import.globalMatch(text);
    while (imports.hasNext())
        collectDefines(dir.filePath(imports.next().captured(1)), into, seen, depth + 1);
}

/** `@define-color window_bg_color #131317` out of matugen's gtk.css.
 *
 *  Second in the chain because it is a colour rather than a preference: it says
 *  what the rest of the desktop is wearing even when nothing publishes a
 *  light/dark setting.
 *
 *  **Suffixed names are accepted, after the plain ones** (JAN-469). Following
 *  the `@import` above gets Jan's `colors.css` read, and on its own that is
 *  still not enough: all eighty-four of its defines are `*_breeze`-suffixed —
 *  the Breeze GTK theme namespaces them — so `theme_bg_color` is absent and
 *  `theme_bg_color_breeze` is the one that carries `#1d2027`. The exact
 *  spellings are tried across every file first, so a desktop that writes both
 *  is read as it meant to be; a suffixed name is the fallback, not a peer.
 *
 *  The suffix match is anchored on the whole identifier rather than being a
 *  substring test, which matters here: `theme_unfocused_bg_color_breeze` is in
 *  the same file and is an *inactive* window's colour, so a looser pattern
 *  would read the polarity off the wrong window about as often as the right
 *  one. */
QColor windowBackgroundFrom(const QHash<QString, QString> &defines)
{
    static const QStringList bases{QStringLiteral("window_bg_color"),
                                   QStringLiteral("theme_bg_color")};
    for (const QString &base : bases) {
        const QColor c = cssColour(defines.value(base));
        if (c.isValid())
            return c;
    }
    // Sorted, so a file carrying two suffixed variants of one base resolves the
    // same way on every run rather than following QHash's iteration order.
    QStringList names = defines.keys();
    names.sort();
    for (const QString &base : bases) {
        const QRegularExpression suffixed(
            QStringLiteral("^") + QRegularExpression::escape(base)
            + QStringLiteral("(?:_[A-Za-z0-9]+)+$"));
        for (const QString &name : names) {
            if (!suffixed.match(name).hasMatch())
                continue;
            const QColor c = cssColour(defines.value(name));
            if (c.isValid())
                return c;
        }
    }
    return {};
}

QColor readGtkWindowBackground(const QString &configHome)
{
    const QString config = configHomeOr(configHome);
    // One directory at a time, and `gtk-4.0` answers alone if it can — the
    // precedence this had before JAN-469, kept. Merging both into one map would
    // have let a `window_bg_color` in `gtk-3.0` outrank a `theme_bg_color` in
    // `gtk-4.0`, because name priority would then outrank directory priority.
    for (const QString &name : {QStringLiteral("gtk-4.0"), QStringLiteral("gtk-3.0")}) {
        QHash<QString, QString> defines;
        QSet<QString> seen;
        collectDefines(config + QLatin1Char('/') + name + QStringLiteral("/gtk.css"),
                       &defines, &seen);
        const QColor c = windowBackgroundFrom(defines);
        if (c.isValid())
            return c;
    }
    return {};
}

/** `[Colors:Window] BackgroundNormal=32,35,38` out of kdeglobals — or
 *  `=#1d2027`, which is what Jan's actually holds (JAN-469).
 *
 *  KDE writes the decimal triple itself, but a scheme installed from a `.colors`
 *  file or written by hand may carry hex, and his does. Rejecting it left the
 *  second half of the chain blind on the same machine as the first. */
QColor readKdeWindowBackground(const QString &configHome)
{
    QFile f(configHomeOr(configHome) + QStringLiteral("/kdeglobals"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QString text = QString::fromUtf8(f.readAll());
    const int start = text.indexOf(QStringLiteral("[Colors:Window]"));
    if (start < 0)
        return {};
    // Only this section: the next `\n[` ends it, and a BackgroundNormal under
    // [Colors:View] is a different colour with the same key.
    const int next = text.indexOf(QStringLiteral("\n["), start + 1);
    const QString section = next < 0 ? text.mid(start) : text.mid(start, next - start);
    static const QRegularExpression pattern(
        QStringLiteral("^BackgroundNormal\\s*=\\s*"
                       "(#[0-9a-fA-F]{3,12}|\\d+\\s*,\\s*\\d+\\s*,\\s*\\d+)"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch m = pattern.match(section);
    if (!m.hasMatch())
        return {};
    const QColor c = cssColour(m.captured(1));
    return c.isValid() ? c : QColor();
}

/** What the desktop says, from the first source that answers.
 *
 *  The order is JAN-206's: the portal first, because when it speaks it is both
 *  authoritative and live, then the colours the rest of the session is actually
 *  wearing. */
bool desktopPolarity(bool *known)
{
    *known = true;
    if (qApp) {
        switch (qApp->styleHints()->colorScheme()) {
        case Qt::ColorScheme::Dark:
            return true;
        case Qt::ColorScheme::Light:
            return false;
        case Qt::ColorScheme::Unknown:
            break;
        }
    }
    for (const QColor &c : {readGtkWindowBackground({}), readKdeWindowBackground({})}) {
        if (c.isValid())
            return isDark(c);
    }
    *known = false;
    return true;
}

Mode g_mode = Mode::Auto;
bool g_modeLoaded = false;
SuiteTheme::Follower *g_shared = nullptr;
Notifier *g_notifier = nullptr;

void stateBar(QMenuBar *bar);

/** Marks a menu bar `applyToMenuBar` has taken charge of, so `restyle` can find
 *  the bars whose tones it has to re-state. A property rather than a type test:
 *  `BarPalette` lives in this file's anonymous namespace and has no Q_OBJECT to
 *  be found by. */
const char *const kGuardedBar = "pagedesigner_barPalette";

/** Keep the `theme` preference in step with @a mode.
 *
 *  The shared file is the home of the setting and this is its shadow, so it
 *  follows every change that passes through the window rather than being the
 *  thing that was set: `theme` is what a machine with no suite installed reads
 *  on its next launch, and §14.26's Appearance page shows it. Written only when
 *  it moved — `savePreferences` rewrites the whole file. */
void shadow(Mode mode)
{
    const QString key = preferenceKey(mode);
    if (App::preferences().theme == key)
        return;
    App::Preferences p = App::preferences();
    p.theme = key;
    App::setPreferences(p);
}

// --------------------------------------------------------------- the follower

/** Keeps the application's palette equal to the desktop's, for as long as it
 *  runs.
 *
 *  Two signals matter and they arrive differently. The portal's is a signal, so
 *  it is simply connected. The scheme is a *file*, and matugen rewrites it by
 *  writing a temp file and renaming it over the top — which breaks a watch on
 *  the path, since the inode being watched is gone after the first change.
 *  Hence the directory watch as well, and the re-watch on every wake: without
 *  them this follows exactly one wallpaper regeneration and then goes deaf. */
class Follower : public QObject
{
public:
    explicit Follower(QApplication *app)
        : QObject(app)
        , m_app(app)
        , m_watcher(new QFileSystemWatcher(this))
        , m_settle(new QTimer(this))
    {
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &Follower::bump);
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &Follower::bump);
        // matugen's rename shows up as several events in a row; one re-read per
        // burst is enough, and coalescing also means the file has finished
        // being written by the time it is read.
        m_settle->setSingleShot(true);
        m_settle->setInterval(120);
        connect(m_settle, &QTimer::timeout, this, [this] { apply(); });
        connect(app->styleHints(), &QStyleHints::colorSchemeChanged, this, &Follower::bump);
        rewatch();
        apply();
    }

    void apply()
    {
        rewatch();
        const Resolved r = resolve(mode());

        // A hint, and a no-op on some platforms — but it is what any Qt widget
        // asking `colorScheme()` downstream of us will read.
        m_app->styleHints()->setColorScheme(r.dark ? Qt::ColorScheme::Dark
                                                   : Qt::ColorScheme::Light);

        // The token layer follows even when there is no palette to set: the
        // polarity alone decides which of the spec's two tables is in force.
        Tokens::setTheme(r.dark ? Tokens::Theme::Dark : Tokens::Theme::Light);

        if (!r.havePalette) {
            Tokens::clearOverrides();
            restyle();
            return;
        }

        // Setting the same palette again would repaint every widget and re-state
        // every computed tone for nothing.
        QVector<QRgb> mark;
        mark.reserve(roleMap().size());
        for (const RoleMap &entry : roleMap())
            mark.append(r.palette.color(QPalette::Active, entry.role).rgba());
        if (mark == m_wearing)
            return;
        m_wearing = mark;

        // The tokens first, because the sheet is substituted from them; the
        // palette inside `restyle`, because it has to go on *before* the sheet.
        Tokens::setOverrides(overridesFor(r.palette));
        restyle(&r.palette);
    }

    /** `restyle()` from outside, for a change to the sheet that is not a
     *  scheme change — glass going on or off (JAN-1129). */
    void reapply() { restyle(); }

private:
    void bump() { m_settle->start(); }

    void rewatch()
    {
        const QString path = schemePath();
        QStringList want;
        for (const QString &p : {path, QFileInfo(path).absolutePath()}) {
            if (QFileInfo::exists(p))
                want.append(p);
        }
        const QStringList have = m_watcher->files() + m_watcher->directories();
        for (const QString &gone : have) {
            if (!want.contains(gone))
                m_watcher->removePath(gone);
        }
        for (const QString &fresh : want) {
            if (!have.contains(fresh))
                m_watcher->addPath(fresh);
        }
    }

    /** Re-resolve the application stylesheet, set @a palette if there is one,
     *  and re-apply every widget sheet that *names* a palette role.
     *
     *  The first is this repository's own mechanism: `app.qss` is substituted
     *  from the tokens, so re-running it is how a scheme change reaches every
     *  surface at once.
     *
     *  The last is JAN-206's other half, and it is the part nobody had seen:
     *  Qt resolves `palette(mid)` inside a stylesheet when the *sheet* is
     *  parsed and then keeps the colour. Changing the application palette
     *  afterwards does not reach it, so a widget sheet naming a role stays on
     *  the old scheme's value while everything Qt draws itself has already
     *  repainted. Setting the same string again is enough to make Qt
     *  re-resolve it.
     *
     *  The third is the menu bar, and it is the same fault one step further on.
     *  Its sheet carries *computed* tones — `Flat::tone`, which a stylesheet
     *  cannot express, because Qt does no arithmetic on `palette()` — so there
     *  is no `palette()` reference for the pass above to find and re-resolve.
     *  Re-stating it had been left to `QEvent::ApplicationPaletteChange`
     *  reaching `BarPalette`, and **that event never arrives at a widget**: on
     *  Qt 6.12, `QApplication::setPalette` sends it to the application object
     *  alone, and all a widget sees is `PaletteChange` (39) and `StyleChange`
     *  (100). Measured on the bar's own filter, which logged 39 and 100 on
     *  every scheme change and 38 never. So the bar was stated once when the
     *  window built its menus and then never again: picking Light left the
     *  whole window light with the menu bar still dark, which is JAN-309's
     *  `theSchemeIsSharedWithTheRestOfTheCollectionInBothDirections` on its
     *  pixel check. Done here instead, where the scheme moving is actually
     *  known rather than inferred from an event.
     *
     *  **The palette goes on first, then the sheet** (JAN-1003 b). JAN-364 had
     *  it the other way round, for speed — `QApplication::setPalette` marks
     *  every widget dirty and a sheet behind it repolishes them all again — on
     *  the argument that `app.qss` names no palette role, so a stale palette
     *  had nothing to be resolved against. That argument holds for the sheet's
     *  *colours* and not for the widgets it styles: `QStyleSheetStyle` polishes
     *  a widget a rule matches (`#dockGroup`, `#canvasArea`, `CanvasView`) by
     *  setting it a palette built on the application palette *in force at the
     *  time*, and that palette then wins over the application's own for the
     *  widget and every child. Sheet first, it was the old scheme's. Measured on
     *  Jan's Light-then-Dark: every Studio panel and list kept the previous
     *  scheme's roles — near-black list fields, the disabled ink on live
     *  actions, a vanished search placeholder — while a window opened in Dark
     *  had none of it.
     *  `aSwitchedWindowLooksLikeOneOpenedInThatMode` holds it down.
     *
     *  The sheet carries no palette role, so setting it after the palette
     *  costs nothing in correctness; the loop at the end still has to run last. */
    void restyle(const QPalette *palette = nullptr)
    {
        // The icon cache is keyed by theme and holds recoloured pixmaps, so it
        // has to be dropped before anything repaints off it — otherwise the
        // toolbar is the one strip in the window still wearing the old scheme.
        Icons::themeChanged();

        if (palette)
            m_app->setPalette(*palette);

        QString error;
        const QString qss = Tokens::stylesheet(&error);
        if (!error.isEmpty())
            qWarning("%s", qPrintable(error));
        m_app->setStyleSheet(qss);

        // Immediately after the sheet and before anything measures a font:
        // `setStyleSheet` rebuilds Qt's per-class font table from the platform
        // theme, which throws away the chrome size every time (JAN-456, and
        // `applyChromeFont`'s own comment for why that table exists at all).
        // Before the loop below, because `stateBar` centres the menu-bar items
        // off `fontMetrics()` and would otherwise do its arithmetic on a face
        // the bar is about to stop wearing.
        applyChromeFont();

        const QList<QWidget *> widgets = m_app->allWidgets();
        for (QWidget *w : widgets) {
            const QString sheet = w->styleSheet();
            if (!sheet.isEmpty() && sheet.contains(QStringLiteral("palette(")))
                w->setStyleSheet(sheet);
            auto *bar = qobject_cast<QMenuBar *>(w);
            if (bar && bar->property(kGuardedBar).toBool())
                stateBar(bar);
        }
    }

    QApplication *m_app;
    QFileSystemWatcher *m_watcher;
    QTimer *m_settle;
    QVector<QRgb> m_wearing;
};

Follower *g_follower = nullptr;

/** The bar's sheet and palette, in that order. See `applyToMenuBar` for why
 *  both and why that way round. */
void stateBar(QMenuBar *bar)
{
    const QPalette pal = qApp->palette();
    // One grey with its pulldowns and the ruler's page extent on a light
    // palette; the window's own field on a dark one (`Flat::barRung`).
    const int rung = Flat::barRung(pal);
    const QColor body = Flat::tone(pal, rung);
    const QColor hover = Flat::tone(pal, rung + 1);
    QString ink = pal.color(QPalette::WindowText).name();
    // Glass (JAN-1130): the main window's bar sits on the window's one sheet
    // with nothing of its own, in §3.11's glass text. Its seam stays solid.
    QString fill = body.name();
    if (Tokens::glass() && bar->window()->objectName() == QLatin1String("MainWindow")) {
        fill = QStringLiteral("transparent");
        ink = Tokens::glassColour(QStringLiteral("glass-text")).name();
    }

    // This sheet is on the widget, so it beats `app/app.qss` for every property
    // it names — which means it has to name all of them. JAN-461: `border:none`
    // here was quietly cancelling the seam under the menu bar that app.qss
    // draws, and `padding:2px 8px` was leaving the items at the top of a bar
    // twice their height with 22px of nothing under them. Both are stated here
    // now, from the same tokens app.qss substitutes.
    //
    // The vertical padding is computed rather than written down because the one
    // thing it has to do is centre the items in `--region-menubar`, and what
    // that costs depends on the platform face the chrome font resolves to. Half
    // the slack, less the seam, which is drawn inside the bar's own rect.
    const int seam = Tokens::px(QStringLiteral("seam"), 2);
    const int slack = Tokens::px(QStringLiteral("region-menubar"), 48)
                    - bar->fontMetrics().height() - seam;
    const int padV = qMax(0, slack / 2);
    const int padH = Tokens::px(QStringLiteral("space-4"), 8);

    // The sheet first, because `darkly` does not read the palette for this
    // bar's background and would go on painting `#1d2027` with the palette
    // corrected under it. Qt writes a sheet's own `background` and `color` back
    // into the widget's palette, which is the other half of why those two roles
    // then read correctly.
    bar->setStyleSheet(
        QStringLiteral("QMenuBar{background:%1;color:%2;border:none;"
                       "border-bottom:%3px solid %4;border-radius:%5px;}"
                       "QMenuBar::item{background:transparent;color:%2;border:none;"
                       "border-radius:%6px;padding:%7px %8px;}"
                       "QMenuBar::item:selected,QMenuBar::item:pressed{background:%9;}"
                       // The appearance toggle is a corner widget, and a corner
                       // widget is a child of the bar rather than one of its
                       // items — `QMenuBar::item` does not reach it, so without
                       // this it is the one thing on the bar still wearing the
                       // platform style's button. Same ink, same hover, same
                       // radius as an item, so it reads as part of the bar.
                       "QMenuBar QToolButton{background:transparent;color:%2;"
                       "border:none;border-radius:%6px;padding:%7px %8px;}"
                       "QMenuBar QToolButton:hover,"
                       "QMenuBar QToolButton:pressed{background:%9;}")
            .arg(fill, ink)
            .arg(seam)
            .arg(Flat::seamColour(pal).name())
            .arg(Flat::RadiusFlush)
            .arg(Flat::RadiusCard)
            .arg(padV)
            .arg(padH)
            .arg(hover.name()));
    bar->setPalette(pal);
}

/** Keeps a menu bar's palette the application's, however often the style takes
 *  it. See `applyToMenuBar`.
 *
 *  Only the palette. Re-stating the bar's *computed tones* when the scheme moves
 *  used to be here too, on `QEvent::ApplicationPaletteChange` — and that event
 *  never arrives at a widget: on Qt 6.12 `QApplication::setPalette` sends it to
 *  the application object alone, so a filter on the bar sees `PaletteChange`
 *  (39) and `StyleChange` (100) and nothing else. Measured, not read: this
 *  filter logged 39 and 100 on every scheme change in
 *  `theSchemeIsSharedWithTheRestOfTheCollectionInBothDirections` and 38 not
 *  once. So that job now belongs to `Follower::restyle`, which knows the scheme
 *  moved rather than waiting to be told. */
class BarPalette : public QObject
{
public:
    explicit BarPalette(QMenuBar *bar)
        : QObject(bar)
    {
    }

    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (m_busy || ev->type() != QEvent::PaletteChange)
            return false;
        auto *bar = qobject_cast<QMenuBar *>(obj);
        if (!bar)
            return false;

        // The busy flag makes this bounded rather than merely convergent: the
        // PaletteChange our own setPalette provokes is ignored, so even a style
        // that never agrees costs one setPalette per event and not a recursion.
        m_busy = true;
        if (drifted(bar))
            bar->setPalette(qApp->palette());
        m_busy = false;
        return false;
    }

private:
    static bool drifted(const QMenuBar *bar)
    {
        const QPalette want = qApp->palette();
        for (const QPalette::ColorGroup group :
             {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            for (const QPalette::ColorRole role : barRoles) {
                if (bar->palette().color(group, role) != want.color(group, role))
                    return true;
            }
        }
        return false;
    }

    bool m_busy = false;
};

} // namespace

// ------------------------------------------------------------------ the modes

QString modeKey(Mode m)
{
    switch (m) {
    case Mode::Light:
        return QStringLiteral("light");
    case Mode::Dark:
        return QStringLiteral("dark");
    case Mode::Auto:
        break;
    }
    return QStringLiteral("auto");
}

Mode modeFromKey(const QString &key, Mode fallback)
{
    const QString k = key.trimmed().toLower();
    if (k == QLatin1String("light"))
        return Mode::Light;
    if (k == QLatin1String("dark"))
        return Mode::Dark;
    if (k == QLatin1String("auto"))
        return Mode::Auto;
    return fallback;
}

QString modeLabel(Mode m)
{
    switch (m) {
    case Mode::Light:
        return QStringLiteral("Light");
    case Mode::Dark:
        return QStringLiteral("Dark");
    case Mode::Auto:
        break;
    }
    return QStringLiteral("Follow desktop");
}

QString preferenceKey(Mode m)
{
    // "system" where the suite says `auto`, and the same two words otherwise.
    // `Options.cpp` reads anything that is not light or dark as "system", so
    // this is the spelling that survives a save and a load.
    return m == Mode::Auto ? QStringLiteral("system") : modeKey(m);
}

Mode modeFromPreference(const QString &key)
{
    // Auto for "system" and for anything else, which is the same answer
    // `Options.cpp` gives a key it does not recognise: following the desktop is
    // the default, including the default for nonsense.
    return modeFromKey(key, Mode::Auto);
}

// ----------------------------------------------------------------- the scheme

QString schemePath()
{
    const QString override = qEnvironmentVariable("JUSTA_SCHEME_FILE");
    if (!override.isEmpty())
        return override;
    return stateHome() + QStringLiteral("/caelestia/scheme.json");
}

Scheme readScheme(const QString &path)
{
    Scheme out;
    QFile f(path.isEmpty() ? schemePath() : path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return out;
    const QJsonObject root = doc.object();
    QJsonObject raw = root.value(QStringLiteral("colours")).toObject();
    if (raw.isEmpty())
        raw = root.value(QStringLiteral("colors")).toObject();

    // caelestia writes the colours without a leading '#', so they are
    // normalised here rather than at each of the twenty-odd use sites.
    for (auto it = raw.constBegin(); it != raw.constEnd(); ++it) {
        if (!it.value().isString())
            continue;
        const QString text = it.value().toString().trimmed();
        const QColor c(text.startsWith(QLatin1Char('#')) ? text : QLatin1Char('#') + text);
        if (c.isValid())
            out.roles.insert(it.key(), c);
    }
    if (out.roles.isEmpty())
        return {};

    const QString stated = root.value(QStringLiteral("mode")).toString();
    if (stated == QLatin1String("light") || stated == QLatin1String("dark"))
        out.statedMode = stated;
    return out;
}

bool isDark(const QColor &window)
{
    return window.lightnessF() < 0.5;
}

QColor gtkWindowBackground(const QString &configHome)
{
    return readGtkWindowBackground(configHome);
}

QColor kdeWindowBackground(const QString &configHome)
{
    return readKdeWindowBackground(configHome);
}

QPalette paletteFromScheme(const Scheme &scheme, bool *ok)
{
    QPalette pal;
    if (pick(scheme.roles, windowRoles()).isValid()) {
        for (const RoleMap &entry : roleMap()) {
            const QColor c = pick(scheme.roles, entry.from);
            if (c.isValid())
                pal.setColor(entry.role, c);
        }
        for (const RoleMap &entry : disabledMap()) {
            const QColor c = pick(scheme.roles, entry.from);
            if (c.isValid())
                pal.setColor(QPalette::Disabled, entry.role, c);
        }
        if (ok)
            *ok = true;
        return pal;
    }
    if (ok)
        *ok = false;   // the one role the rest is hung off
    return pal;
}

QColor mirror(const QColor &col)
{
    // L*a*b* and not HSL — the header carries the argument, and `#00003e` is
    // the evidence. Done here rather than in `Flat` because this is the only
    // caller: `Flat::lstar` is the forward half of the same transform and is
    // all the rest of the look needs, so the inverse lives with the one thing
    // that has to travel backwards through it.
    const auto toLinear = [](int channel) {
        const double v = channel / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    const auto toChannel = [](double linear) {
        const double v = std::clamp(linear, 0.0, 1.0);
        const double encoded =
            v <= 0.0031308 ? 12.92 * v : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
        return int(std::lround(encoded * 255.0));
    };
    // CIE's own epsilon and kappa, as the two directions of one curve.
    const auto curve = [](double t) {
        return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0;
    };
    const auto uncurve = [](double t) {
        const double cubed = t * t * t;
        return cubed > 216.0 / 24389.0 ? cubed : (116.0 * t - 16.0) / (24389.0 / 27.0);
    };

    // D65, the white point sRGB is defined against.
    constexpr double Xn = 0.95047;
    constexpr double Yn = 1.0;
    constexpr double Zn = 1.08883;

    const QColor rgb = col.toRgb();
    const double r = toLinear(rgb.red());
    const double g = toLinear(rgb.green());
    const double b = toLinear(rgb.blue());

    const double X = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    const double Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double Z = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;

    const double fx = curve(X / Xn);
    const double fy = curve(Y / Yn);
    const double fz = curve(Z / Zn);

    // The turn itself. a* and b* are carried across untouched, which is what
    // "the same colour, seen from the other side" means.
    const double lightness = 100.0 - (116.0 * fy - 16.0);
    const double aStar = 500.0 * (fx - fy);
    const double bStar = 200.0 * (fy - fz);

    const double gy = (lightness + 16.0) / 116.0;
    const double gx = gy + aStar / 500.0;
    const double gz = gy - bStar / 200.0;

    const double X2 = uncurve(gx) * Xn;
    const double Y2 = uncurve(gy) * Yn;
    const double Z2 = uncurve(gz) * Zn;

    // Out of gamut is possible and is handled by the clamp in `toChannel`: a
    // chroma that fits at one lightness need not fit at its mirror, and the
    // nearest colour that does fit is the honest answer. It is a clamp per
    // channel rather than a chroma search because the alternative is a colour
    // science library for a case that arises on saturated extremes only.
    const int red = toChannel(3.2404542 * X2 - 1.5371385 * Y2 - 0.4985314 * Z2);
    const int green = toChannel(-0.9692660 * X2 + 1.8760108 * Y2 + 0.0415560 * Z2);
    const int blue = toChannel(0.0556434 * X2 - 0.2040259 * Y2 + 1.0572252 * Z2);

    // RGB spec, and not merely tidiness. QColor's `operator==` compares the
    // *spec* as well as the channels, so a colour built in another space and an
    // RGB one holding the same #rrggbb are not equal. Every mirrored palette
    // would then compare unequal to the identical palette read off a widget,
    // which is a false negative in exactly the comparison the menu-bar guard is
    // built on — found by that guard's own negative control, where two mirrored
    // rows failed while printing two colours that read the same.
    return QColor::fromRgb(red, green, blue, rgb.alpha());
}

QPalette mirrorPalette(const QPalette &pal)
{
    QPalette out(pal);
    for (const QPalette::ColorGroup group :
         {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        for (const RoleMap &entry : roleMap())
            out.setColor(group, entry.role, mirror(pal.color(group, entry.role)));
    }
    return out;
}

/** A mirrored palette's accent, put back on the scheme's own (JAN-982, Sites-1).
 *
 *  `mirror` is right for every surface and wrong for the accent: Material You's
 *  `primary` is tone 80 on a dark scheme and tone 40 on a light one, so the
 *  light one is not the dark one turned over. On Jan's mocha the turn gives
 *  `#252c5d`, L* 20 — the "dark blue" highlight. The scheme already names the
 *  colour it should be: `inversePrimary` *is* primary for the other polarity
 *  (`#595992`, L* 40, on the dark fixture). The ink on it is whichever of the
 *  scheme's two surface extremes reads on it, by contrast ratio. A scheme with
 *  no `inversePrimary` keeps the mirror. Active and Inactive only: Disabled's
 *  Highlight is a surface role (`disabledMap`). Python's `theme_mirror_accent`
 *  (JAN-743, 1c46095) is the twin. */
namespace {
void mirrorAccent(QPalette &pal, const Scheme &scheme)
{
    const QColor fill = pick(scheme.roles, {QStringLiteral("inversePrimary")});
    if (!fill.isValid())
        return;
    const QColor onSurface =
        pick(scheme.roles, {QStringLiteral("onSurface"), QStringLiteral("onBackground")});
    const QColor surface =
        pick(scheme.roles, {QStringLiteral("surface"), QStringLiteral("background")});
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
        pal.setColor(group, QPalette::Highlight, fill);
        pal.setColor(group, QPalette::Link, fill);
        if (onSurface.isValid() && surface.isValid())
            pal.setColor(group, QPalette::HighlightedText,
                         Flat::inkOn(fill, onSurface, surface));
    }
}
} // namespace

Resolved resolve(Mode m)
{
    Resolved out;
    const Scheme scheme = readScheme();
    if (!scheme.isEmpty()) {
        bool ok = false;
        const QPalette pal = paletteFromScheme(scheme, &ok);
        if (ok) {
            out.palette = pal;
            out.havePalette = true;
            out.source = QStringLiteral("scheme.json");
        }
    }

    if (out.havePalette) {
        out.dark = isDark(out.palette.color(QPalette::Window));
    } else {
        bool known = false;
        const bool dark = desktopPolarity(&known);
        if (known) {
            out.dark = dark;
            out.source = QStringLiteral("desktop");
            // Qt's own palette, and only its polarity decided elsewhere: if the
            // portal says dark then Qt has already produced a dark palette, and
            // if gtk.css is the one that answered then mirroring Qt's is still
            // better than a palette this file made up.
            QPalette pal = qApp ? qApp->palette() : QPalette();
            if (isDark(pal.color(QPalette::Window)) != dark)
                pal = mirrorPalette(pal);
            out.palette = pal;
            out.havePalette = true;
        } else {
            out.source = QStringLiteral("qt");
            out.dark = qApp && isDark(qApp->palette().color(QPalette::Window));
        }
    }

    const bool wants = m == Mode::Dark;
    if (m != Mode::Auto && wants != out.dark) {
        out.palette = mirrorPalette(out.havePalette ? out.palette
                                                    : (qApp ? qApp->palette() : QPalette()));
        out.havePalette = true;
        if (out.source == QLatin1String("scheme.json"))
            mirrorAccent(out.palette, scheme);
        out.dark = wants;
        out.source += QStringLiteral(" (mirrored)");
    }
    return out;
}

// ------------------------------------------------------------- the token feed

QHash<QString, QColor> overridesFor(const QPalette &pal)
{
    const QColor ink = pal.color(QPalette::WindowText);
    // Off the ladder's floored base rather than off the raw window colour
    // (JAN-511, porting JAN-471). This is the same ladder `Flat::tone` counts,
    // stated again here because this table is what `app.qss` substitutes, and a
    // table counting from somewhere the rest of the look does not start is the
    // mistake the desk rung made on JAN-217. On every scheme clear of
    // `Flat::LadderMinLStar` — which is every light one — the base *is* the
    // window and nothing in this table moves by a byte.
    const QColor base = Flat::ladderBase(pal);
    const auto L = [&](int n) { return Flat::step(base, n, ink); };

    QHash<QString, QColor> out;

    // The four flat rungs. No gradient, no shadow, and the ladder is the only
    // thing telling one surface from the next (JAN-205/208).
    //
    //  L0  the window's own field — the menu bar and the toolbars, which are
    //      part of the window rather than a lid on it (JAN-218);
    //  L1  panels and docks, and the trough a scroll bar runs in;
    //  L2  headers, and a hover;
    //  L3  what sits on top of something — cards, menus, popups.
    out.insert(QStringLiteral("surface-chrome"), L(0));
    out.insert(QStringLiteral("surface-panel"), L(1));
    // The icon bars, and the band round a Studio group, which Jan asked to be
    // the same grey as each other and not the menu bar's black (JAN-361). On a
    // dark scheme — his, and the only polarity his wallpaper produces — away
    // from the window is lighter, which was that ask.
    //
    // JAN-509 takes it back a rung, to L2. Jan has now looked at the L3 result
    // and asked for the opposite of the thing JAN-361 corrected: *"make the
    // icon bars darker grey... make the borders in the tab darker grey"*. Those
    // are one edit and not two, because they are one token — `#dockGroup`'s
    // `--region-seam` band and `QMainWindow::separator` are both drawn in
    // `--surface-toolbar` precisely so the dock's borders and the bars cannot
    // drift apart (app.qss, Flat.h). L2 is the last rung that still clears
    // `Flat::ToneMinDL` off `--surface-panel` one step below it, which is what
    // `theIconBarsAreTheirOwnSurface` measures and what stops the three Studio
    // groups reading as one scrolling field.
    //
    // `--surface-raised` stays at L3 and no longer shares this rung, which is
    // the one thing the JAN-361 note had to argue away: a menu opened over a
    // bar is now a rung off the bar rather than the same colour as it.
    out.insert(QStringLiteral("surface-toolbar"), L(2));
    // The trough a scroll bar runs in is the window's rung, not the panel's, so
    // it reads as recessed under the panel it sits in; the handle is `--border-
    // strong`, two rungs up since JAN-509, which is still a separation a scroll
    // bar reads at — the handle is 24px at its shortest, not a hairline.
    out.insert(QStringLiteral("surface-sunken"), L(0));
    out.insert(QStringLiteral("surface-hover"), L(2));
    out.insert(QStringLiteral("surface-raised"), L(3));
    // A field's fill is now the *whole* of what tells a text box from the panel
    // it sits in, because no control is outlined at rest any more (JAN-461).
    // That makes `QPalette::Base` on its own unsafe to take: a scheme is free
    // to hand back a Base equal to its Window, and Jan's does — every combo,
    // spin box and line edit in his window was painting the exact colour of the
    // surface behind it, and until the outlines came off, the outline was what
    // hid it.
    //
    // So Base is used when it separates and a rung is computed when it does
    // not. One step **away from the ink**, which is the direction both static
    // themes already take — `--surface-field` is `--grey-000` on the light one
    // and `--grey-900` on the dark, lighter and darker than their panels
    // respectively — and the other way when the palette has no room that way,
    // which is the same two-pass shape `Flat::deskColour` uses.
    const auto fieldFill = [&]() {
        const auto separates = [&](const QColor &c) {
            return Flat::dl(c, L(0)) >= Flat::ToneMinDL
                && Flat::dl(c, L(1)) >= Flat::ToneMinDL;
        };
        const QColor base = pal.color(QPalette::Base);
        if (separates(base))
            return base;
        for (const int sign : {-1, 1})
            for (int n = 1; n <= Flat::DeskMaxSteps; ++n)
                if (const QColor rung = L(sign * n); separates(rung))
                    return rung;
        // A scheme with no room in either direction is a scheme whose ink is
        // the colour of its window; the ladder guard names it.
        return base;
    };
    out.insert(QStringLiteral("surface-field"), fieldFill());
    // The one surface here that is **not** a rung of the ladder: what a checked
    // control is filled with. Everything drawn on it therefore has to be
    // measured against it rather than against the window — see `activeInk`
    // below, which is JAN-775.
    //
    // JAN-775 took the scheme's `Highlight` straight through and measured only
    // the *ink* against it. **JAN-886 is the half that was left: the fill
    // itself has to be measured against the bar it is cut into.** Jan, twice on
    // 20 December, *"the black boxes in the white tabs is still a problem"* —
    // and in light mode, which on his machine is `mirrorPalette`'s turn of
    // catppuccin-mocha, `Highlight` comes back `#252c5d` at L* 20 under a
    // toolbar at L* 87. `inkOn` then does exactly its job and knocks a pale
    // `#c8beff` glyph out of that, which at a 16px icon is a few percent of the
    // control: measured off the installed binary, the plate is 71% of a checked
    // toolbar toggle and the glyph 6% of it, with three more controls in the
    // same window reading the same. The ink was *readable* — 7.68:1, well past
    // JAN-775's floor — and the control was still a block, because what a person
    // sees first is the plate.
    //
    // It is not a light-theme bug and has no light-theme fix. The same scheme
    // unmirrored hands back `#c2c1ff` at L* 80 over a bar at L* 21, which reads:
    // a pale chip carrying a full-ink glyph is what JAN-883 measured and what
    // Jan accepted. A dark block in a light field is a hole; a light chip in a
    // dark field is lit. So the rule is one-sided on purpose and says nothing
    // about polarity — `Flat::PlateMaxDrop` carries the argument.
    //
    // Where the scheme's own `Highlight` clears it, it is used byte for byte and
    // nothing here moves, which is every dark scheme including Jan's. Where it
    // does not, the fill becomes a **tint** of the accent instead — the same
    // construction `--accent-wash` below uses, walked out from the ladder's base
    // until it clears `DeskMinDL` off both surfaces a checked control actually
    // sits on (a toolbar at L2, a Studio panel at L1), and no further than
    // leaves the window's own ink readable on it. `activeInk` then picks that
    // ink by itself, with no second branch and no polarity test: the plate is
    // now near the window, so the window's ink is what reads on it. That is dark
    // mode's shape — pale plate, full-ink glyph — arrived at from the other side.
    const QColor highlight = pal.color(QPalette::Highlight);
    const auto plateFill = [&]() -> QColor {
        // L2 is the deepest chrome a checked control is cut into — the main
        // toolbar, the status bar, the panel mini-toolbars and the tool rail are
        // all `--surface-toolbar`. Clearing the bar clears the panel too, since
        // L1 sits between it and the window.
        const QColor bar = L(2);
        if (Flat::lstar(bar) - Flat::lstar(highlight) <= Flat::PlateMaxDrop)
            return highlight;
        // At least one rung, unconditionally: a checked control the exact colour
        // of the bar is not checked. Beyond that, as far as it takes to read as
        // a plate and no further than the ink can follow.
        QColor tint = Flat::step(base, 1, highlight);
        for (int n = 2; n <= Flat::PlateMaxSteps; ++n) {
            if (Flat::dl(tint, L(1)) >= Flat::DeskMinDL
                && Flat::dl(tint, bar) >= Flat::DeskMinDL)
                break;
            const QColor rung = Flat::step(base, n, highlight);
            if (Flat::contrast(rung, ink) < Flat::InkMinContrast)
                break;
            tint = rung;
        }
        return tint;
    };
    const QColor activeFill = plateFill();
    out.insert(QStringLiteral("surface-active"), activeFill);

    // Borders are a *tone* in this look, not a drawn line: spec R1 says
    // surfaces are told apart by tone alone, and the suite spells that
    // `border:none`. Those sheets are hand-written; `app/app.qss` is
    // substituted, so putting the ladder's own rungs into the border tokens
    // reaches all 31 references at once and keeps every hairline's geometry —
    // a `border: 1px` swapped for `border: 0` changes the content rect and
    // moves the widget inside it, which is a layout change dressed up as a
    // colour one. `tests/check-flat` measures the result rather than trusting
    // it: a chrome edge has to sit inside the ladder.
    //
    // JAN-509 drops the upper two a rung with `--surface-toolbar` above, so the
    // edge tokens stay ordered under the surface they are drawn against rather
    // than climbing past it. `--border-subtle` stays at L1: L0 is the window
    // colour exactly, and an edge drawn in the field behind it is not a darker
    // hairline, it is no hairline — which is not what was asked for.
    //
    // Nothing in `app/app.qss` draws `--border` or `--border-strong` as a line
    // at rest (JAN-461's third pass, and `noControlIsOutlinedAtRest` lints it),
    // so what actually moves here is the scroll bar handle, a check box's
    // outline, and `CanvasView`'s page edge. All three gain contrast rather
    // than lose it: each is seen against the paper or against a field lighter
    // than the chrome, so a rung back toward the window is a rung away from
    // what it has to be seen on.
    out.insert(QStringLiteral("border-subtle"), L(1));
    out.insert(QStringLiteral("border"), L(1));
    out.insert(QStringLiteral("border-strong"), L(2));
    out.insert(QStringLiteral("border-focus"), pal.color(QPalette::Highlight));

    // The one edge that is not a rung: the seam between two regions, off the
    // end of the ladder rather than on it (Flat.h). It was the one chrome
    // colour missing from this table, which is how a light window ended up
    // wearing the token file's `#000000` while every surface round it had
    // followed the scheme — JAN-461's "black bits carried over from dark mode".
    out.insert(QStringLiteral("border-hard"), Flat::seamColour(pal));

    out.insert(QStringLiteral("text"), ink);
    out.insert(QStringLiteral("text-muted"), pal.color(QPalette::PlaceholderText));
    out.insert(QStringLiteral("text-faint"), pal.color(QPalette::Mid));
    out.insert(QStringLiteral("text-on-accent"), pal.color(QPalette::HighlightedText));

    // JAN-775, and the whole of it: **what is drawn on the selected fill is
    // measured against the selected fill.**
    //
    // The static token tables make `--surface-active` a *wash* — `#cfdef5` on
    // the light theme, `#24374f` on the dark — so §6's state matrix can say
    // "checked: background `--surface-active`, text `--text`" and be right on
    // both polarities. This table replaced that wash with the scheme's
    // saturated `Highlight` and left the inks where they were, so the premise
    // the matrix rests on stopped holding and nothing noticed: on the light
    // fixture a checked control is `#88511d` carrying `#221a14`, which is 2.6:1
    // and dL* 29 — separation the ladder reads as ample and a person reads as
    // one dark block. That is Jan's "3 icons everywhere are blocks ✗ ie selected
    // highlight dark over dark icon", and his "highlighted icons text should be
    // light" is this line.
    //
    // Which way it goes is not a property of the theme. A wallpaper can hand
    // back a dark saturated `Highlight` on a light scheme and a pale one on a
    // dark scheme — `scheme-light.json`'s `primary` is L* 40 under a window at
    // 94, below every one of its own four chrome rungs, and `scheme-dark.json`'s
    // is L* 80 under a window at 4 — so "light theme, therefore dark ink" is the
    // bug and not the fix. The scheme already carries the pair it intends:
    // `HighlightedText` is what it wants read on `Highlight`. Both are offered
    // to `Flat::inkOn` and the fill decides, so a scheme that gets its own pair
    // wrong is still readable.
    //
    // JAN-886 narrows what this line is *for* without changing a character of
    // it. `plateFill` above now keeps the fill off the far side of the bar, so
    // on a light window the fill is a tint near the window and this picks the
    // window's own ink — the same answer "light theme, therefore dark ink" would
    // have given, reached by measuring instead of by guessing, which is why it
    // is still right on the dark scheme where that guess is wrong. The figures
    // in the paragraph above are the *old* fill on the light fixture, kept
    // because they are what the branch this line replaced was doing: the fill a
    // light scheme gets now is `#d2b49a`, and the window's ink reads on it at
    // 8.8:1.
    const QColor activeInk = Flat::inkOn(activeFill, ink,
                                         pal.color(QPalette::HighlightedText));
    out.insert(QStringLiteral("text-on-active"), activeInk);

    // The accent is the scheme's own `primary`, and its three states are tone
    // steps off it rather than three more literals — so an accent follows a
    // wallpaper change together with the surface it sits on.
    //
    // Deliberately the *raw* `Highlight` and not `activeFill`: JAN-886 tints the
    // checked **fill** and nothing else, and the checked control keeps
    // `border-color: @accent` (app.qss), so what a light window now shows is a
    // pale plate inside a crisp saturated edge with a full-ink glyph on it —
    // which is the static light theme's own design, and three statements of the
    // accent rather than one block of it.
    const QColor accent = highlight;
    out.insert(QStringLiteral("accent"), accent);
    out.insert(QStringLiteral("accent-hover"), Flat::step(accent, 1, ink));
    out.insert(QStringLiteral("accent-press"), Flat::step(accent, 2, ink));
    out.insert(QStringLiteral("accent-strong"), Flat::step(accent, 2, ink));
    // The wash is one rung off the ladder's base like any other surface — the
    // same distance `--surface-panel` travels, taken toward the accent instead
    // of toward the ink, so what tells a selected row from the row above it is
    // hue rather than another tone step (§2.3). That is why it counts off `base`
    // and not off the window: a wash measured from a field nothing paints any
    // more would come out *darker* than the row it is highlighting on a
    // near-black scheme, which is JAN-511 introducing the fault it is fixing.
    out.insert(QStringLiteral("accent-wash"), Flat::step(base, 1, accent));

    // Icons ride the same ladder, so a toolbar icon is not the one thing in the
    // window still wearing the spec's blue on Jan's lavender scheme.
    out.insert(QStringLiteral("icon-base"), pal.color(QPalette::PlaceholderText));
    out.insert(QStringLiteral("icon-base-active"), ink);
    out.insert(QStringLiteral("icon-accent"), accent);
    out.insert(QStringLiteral("icon-accent-active"), Flat::step(accent, 1, ink));
    out.insert(QStringLiteral("icon-disabled"), pal.color(QPalette::Mid));

    // The same ink again for the two-tone icon knocked out of that fill, and
    // the accent tone taken *off the ink* rather than off the accent. On a
    // checked control the fill already is the accent, so an accent-derived
    // detail tone is the one thing in the icon guaranteed to be invisible —
    // which is the other half of reading as a block: a glyph whose outline
    // survives and whose detail does not is a filled shape.
    //
    // One tone step and not two: the two tones have to stay told apart, and
    // they have to stay on the same side of the fill (`docs/ICONS.md` §2 rule
    // 6 — no two icons differ only by where the accent sits, so the detail
    // tone is never load-bearing on its own).
    out.insert(QStringLiteral("icon-base-on-active"), activeInk);
    out.insert(QStringLiteral("icon-accent-on-active"),
               Flat::step(activeInk, 1, activeFill));

    // The desk, measured against the page rather than against the rung above it
    // — JAN-217. This is the only token here that is not simply a rung.
    out.insert(QStringLiteral("pasteboard"), Flat::deskColour(pal));
    out.insert(QStringLiteral("pasteboard-grid"),
               Flat::step(Flat::deskColour(pal), 1, ink));

    // `--page` and every document-content token — guides, handles, nodes,
    // marks, the gradient tool's ramps, the master-page tint — are deliberately
    // absent. Paper is white because paper is white, and a publication must
    // look the same on Jan's machine as it does on the printer's. Flatten the
    // window, never the work (spec R10).
    return out;
}

// ------------------------------------------------------------------ the mode

Mode mode()
{
    if (g_modeLoaded)
        return g_mode;
    g_modeLoaded = true;

    // PAGEdesigner's own name first, then the suite's — a session that exports
    // JUSTA_THEME for the collection should carry this app with it. Either of
    // them pins the mode for the run: an override that the next write from
    // another application could overturn is not an override.
    for (const char *name : {"PAGEDESIGNER_THEME", "JUSTA_THEME"}) {
        const QString env = qEnvironmentVariable(name);
        if (!env.isEmpty()) {
            const Mode m = modeFromKey(env, Mode::Auto);
            if (modeKey(m) == env.trimmed().toLower()) {
                g_mode = m;
                SuiteTheme::pinForThisRun();
                return g_mode;
            }
        }
    }

    // The collection's one copy of the mode is where it lives (JAN-256,
    // SuiteTheme.h), so it wins; our own `theme` preference is its shadow, and
    // is all a machine with no suite installed has.
    if (const std::optional<Mode> shared = SuiteTheme::read()) {
        g_mode = *shared;
        return g_mode;
    }
    g_mode = modeFromPreference(App::preferences().theme);
    return g_mode;
}

void setMode(Mode m)
{
    // Before the write, because the write is what the comparison would
    // otherwise be reading back.
    const bool moved = mode() != m;
    g_mode = m;

    // Through the follower where there is one, so the change coming back
    // through the watcher is recognised as ours and not reported as somebody
    // else's. A read-only home is not worth a dialog: the choice still holds
    // for this launch.
    if (SuiteTheme::Follower *watcher = shared())
        watcher->setMode(m);
    else
        SuiteTheme::write(m);
    shadow(m);

    if (moved && g_follower)
        g_follower->apply();

    // Last, and only when it moved: everything showing the mode now has to be
    // told, because the watcher will not tell them — it recognised that write
    // as ours and stayed quiet on purpose.
    if (moved) {
        if (Notifier *n = notifier())
            Q_EMIT n->modeChanged(m);
    }
}

Notifier *notifier()
{
    if (g_notifier || !qApp)
        return g_notifier;
    g_notifier = new Notifier;
    g_notifier->setParent(qApp);
    return g_notifier;
}

void applyChromeFont()
{
    if (!qApp)
        return;
    const int size = Tokens::px(QStringLiteral("type-base"), 14);

    QFont chrome = QApplication::font();
    if (chrome.pixelSize() != size) {
        chrome.setPixelSize(size);
        QApplication::setFont(chrome);
    }

    // Every class Qt lets a platform theme put a font against. Written out
    // rather than discovered, because Qt offers no way to ask which entries a
    // theme filled in: the table is private, and `QApplication::font(cls)`
    // answers with the default font for a class that has no entry, which is
    // indistinguishable from a theme having set one that matches. An entry for
    // a class no theme claimed costs nothing — it is the same font those
    // widgets were inheriting anyway.
    static const char *const claimed[] = {
        "QMenu",       "QMenuBar",   "QMessageBox",         "QLabel",
        "QTipLabel",   "QStatusBar", "QTitleBar",           "QPushButton",
        "QToolButton", "QHeaderView", "QGroupBox",          "QListView",
        "QAbstractItemView",          "QComboBox",          "QLineEdit",
        "QDockWidget", "QMdiSubWindowTitleBar",
    };
    for (const char *cls : claimed) {
        QFont f = QApplication::font(cls);
        if (f.pixelSize() == size)
            continue;
        f.setPixelSize(size);
        QApplication::setFont(f, cls);
    }
}

void restyle()
{
    if (g_follower) {
        g_follower->reapply();
        return;
    }
    // No follower (a test, or before install): the sheet alone, the same way
    // `main()` sets the first one.
    if (!qApp)
        return;
    QString error;
    const QString qss = Tokens::stylesheet(&error);
    if (!error.isEmpty())
        qWarning("%s", qPrintable(error));
    qApp->setStyleSheet(qss);
    applyChromeFont();
    for (QWidget *w : QApplication::allWidgets()) {
        auto *bar = qobject_cast<QMenuBar *>(w);
        if (bar && bar->property(kGuardedBar).toBool())
            stateBar(bar);
    }
}

void install()
{
    if (!qApp)
        return;
    shared();
    if (!g_follower)
        g_follower = new Follower(qApp);
}

SuiteTheme::Follower *shared()
{
    if (g_shared || !qApp)
        return g_shared;
    g_shared = new SuiteTheme::Follower(qApp);
    // The other direction, and the one nothing in this build could see before:
    // a Light or Dark picked in GRAPHICartist or in one of the seven Python
    // windows while this one is open. Neither `colorSchemeChanged` nor the
    // scheme file's own watcher says anything about it — both of those are the
    // *desktop* changing, and a fixed scheme chosen elsewhere is not that.
    QObject::connect(g_shared, &SuiteTheme::Follower::modeChanged, g_shared, [](Mode m) {
        if (g_modeLoaded && g_mode == m)
            return;
        g_mode = m;
        g_modeLoaded = true;
        shadow(m);
        if (g_follower)
            g_follower->apply();
    });
    return g_shared;
}

QString describe()
{
    const Mode m = mode();
    const Resolved r = resolve(m);
    const QString polarity = r.dark ? QStringLiteral("dark") : QStringLiteral("light");
    if (m == Mode::Auto)
        return QStringLiteral("Following the desktop: %1, from %2").arg(polarity, r.source);
    return QStringLiteral("%1, overriding the desktop — from %2")
        .arg(modeLabel(m), r.source);
}

QMenu *appearanceMenu(QWidget *parent)
{
    auto *menu = new QMenu(QStringLiteral("Appearance"), parent);
    auto *group = new QActionGroup(menu);
    group->setExclusive(true);
    for (const Mode m : {Mode::Auto, Mode::Light, Mode::Dark}) {
        QAction *act = menu->addAction(modeLabel(m));
        act->setCheckable(true);
        act->setChecked(mode() == m);
        group->addAction(act);
        QObject::connect(act, &QAction::triggered, menu, [m] { setMode(m); });
    }

    // Say what following the desktop has actually resolved to, so "it is still
    // grey" can be read off the menu instead of out of a debugger.
    const auto refresh = [menu] {
        menu->actions().first()->setToolTip(describe());
        const Mode m = mode();
        const QList<QAction *> acts = menu->actions();
        const QVector<Mode> order{Mode::Auto, Mode::Light, Mode::Dark};
        for (int i = 0; i < acts.size() && i < order.size(); ++i)
            acts.at(i)->setChecked(order.at(i) == m);
    };
    refresh();
    QObject::connect(menu, &QMenu::aboutToShow, menu, refresh);
    // And when the mode is set in another "just a..." window, rather than only
    // the next time this menu is opened: a tick that is only correct once
    // somebody looks at it cannot be asserted, and a window that followed a
    // scheme set elsewhere while its menu disagreed would look like a window
    // that changed itself.
    if (SuiteTheme::Follower *watcher = shared())
        QObject::connect(watcher, &SuiteTheme::Follower::modeChanged, menu, refresh);
    // And when it is set from the menu-bar toggle, which is this window and so
    // is the half the watcher stays quiet about.
    if (Notifier *n = notifier())
        QObject::connect(n, &Notifier::modeChanged, menu, refresh);
    menu->setToolTipsVisible(true);
    return menu;
}

QWidget *appearanceToggle(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("appearanceToggle"));
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    button->setCursor(Qt::PointingHandCursor);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);

    // A glyph and the word, not a glyph alone. The three states are a sun, a
    // moon and a half-disc, and nobody reads a half-disc as "following the
    // desktop" — the icon is the thing you find again, the word is the thing
    // you can act on the first time.
    const auto glyph = [](Mode m) {
        switch (m) {
        case Mode::Light:
            return QStringLiteral("☀");
        case Mode::Dark:
            return QStringLiteral("☾");
        case Mode::Auto:
            break;
        }
        return QStringLiteral("◐");
    };
    // Auto → Light → Dark → Auto. Auto is in the cycle rather than being a
    // thing you can only get back to from the menu: a toggle you can fall out
    // of and not climb back into is a trap.
    const auto next = [](Mode m) {
        switch (m) {
        case Mode::Auto:
            return Mode::Light;
        case Mode::Light:
            return Mode::Dark;
        case Mode::Dark:
            break;
        }
        return Mode::Auto;
    };

    const auto refresh = [button, glyph, next] {
        const Mode m = mode();
        button->setText(QStringLiteral("%1  %2").arg(glyph(m), modeLabel(m)));
        button->setToolTip(QStringLiteral("%1\nClick for %2.")
                               .arg(describe(), modeLabel(next(m))));
        // The name is what the picture cannot say, and a bare glyph says
        // nothing at all to a screen reader.
        button->setAccessibleName(
            QStringLiteral("Appearance: %1").arg(modeLabel(m)));
        // A longer word needs a wider corner. QMenuBar sizes its corner
        // widget when it is set, shown or hidden — not when something inside
        // it asks for more room — so "Dark" → "Follow desktop" was squeezed
        // into the old width and read "…top" (JAN-1003 b). Hand the corner
        // back to the bar, which measures it afresh.
        for (QWidget *w = button; w && w->parentWidget(); w = w->parentWidget()) {
            if (auto *bar = qobject_cast<QMenuBar *>(w->parentWidget())) {
                for (const Qt::Corner c : {Qt::TopRightCorner, Qt::TopLeftCorner}) {
                    if (bar->cornerWidget(c) == w) {
                        w->updateGeometry();
                        bar->setCornerWidget(w, c);
                        w->show();
                    }
                }
                break;
            }
        }
    };
    refresh();

    QObject::connect(button, &QToolButton::clicked, button,
                     [next] { setMode(next(mode())); });
    // The button does not relabel itself on click: `setMode` says the mode
    // moved and *that* is what relabels it, by the same path as a change made
    // from View ▸ Appearance or from another "just a..." window. One way in, so
    // the two routes cannot drift apart.
    if (Notifier *n = notifier())
        QObject::connect(n, &Notifier::modeChanged, button, refresh);
    if (SuiteTheme::Follower *watcher = shared())
        QObject::connect(watcher, &SuiteTheme::Follower::modeChanged, button, refresh);

    return button;
}

void applyToMenuBar(QMenuBar *bar)
{
    if (!bar)
        return;
    stateBar(bar);

    // Idempotent: the window re-states its bar whenever it rebuilds its menus,
    // and a second filter would do the same work twice. The property is also
    // what `Follower::restyle` finds the bar by when the scheme moves.
    if (!bar->property(kGuardedBar).toBool()) {
        bar->installEventFilter(new BarPalette(bar));
        bar->setProperty(kGuardedBar, true);
    }
}

} // namespace DesktopTheme

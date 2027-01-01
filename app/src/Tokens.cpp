#include "Tokens.h"

#include "app/Flat.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <cmath>

namespace Tokens {

namespace {

QHash<QString, QColor> g_light;
QHash<QString, QColor> g_dark;
/** Jan's live desktop scheme, over the top of both. See `setOverrides`. */
QHash<QString, QColor> g_override;
QHash<QString, int> g_metrics;
/** §3.11's glass table, per theme: the tint as written (a token name or a
 *  `#rrggbb` literal) and its solidity. Never in g_light / g_dark: glass is a
 *  layer only the see-through main window wears. */
struct GlassEntry {
    QString tint;
    double solidity = 1;
};
QHash<QString, GlassEntry> g_glassLight;
QHash<QString, GlassEntry> g_glassDark;
Theme g_theme = Theme::Light;
double g_scale = 1.0;
bool g_loaded = false;

/** Token names are `--accent` in the document. Callers say `accent`. */
QString strip(const QString &name)
{
    return name.startsWith(QLatin1String("--")) ? name.mid(2) : name;
}

/** `rgba(47,111,208,.07)`, which QColor does not understand but the design
 *  tokens use for the washes — a master-page tint, a page shadow. Returns an
 *  invalid colour for anything else, so the caller can fall through to
 *  QColor's own parsing. */
QColor parseRgba(const QString &text)
{
    static const QRegularExpression pattern(
        QStringLiteral("^rgba?\\(\\s*([0-9]+)\\s*,\\s*([0-9]+)\\s*,\\s*([0-9]+)"
                       "(?:\\s*,\\s*([0-9]*\\.?[0-9]+))?\\s*\\)$"));
    const QRegularExpressionMatch m = pattern.match(text.trimmed());
    if (!m.hasMatch())
        return {};
    const int r = m.captured(1).toInt();
    const int g = m.captured(2).toInt();
    const int b = m.captured(3).toInt();
    const double a = m.captured(4).isEmpty() ? 1.0 : m.captured(4).toDouble();
    if (r > 255 || g > 255 || b > 255 || a < 0 || a > 1)
        return {};
    return QColor(r, g, b, int(qRound(a * 255.0)));
}

/** The metrics the interface scale must leave alone.
 *
 *  Not an exception to §2 but the rest of it. §2's last rule is that page
 *  rendering is independent of chrome scaling, and `--pasteboard-margin` is
 *  the one token stated in a document unit — 24 mm of paper, cached as 92px —
 *  so scaling it would move the desk air with the chrome and make 24 mm mean
 *  something different at 150%.
 *
 *  The four minimums are a different argument and a more practical one: they
 *  are measured against **the screen**, not against the chrome. Jan works on
 *  1440 logical pixels, and a `--window-min-w` that followed the scale would
 *  be 1536px at 150% — a window with a minimum size wider than the display it
 *  has to open on. Asking for larger text would have left him unable to put
 *  the window down. */
bool isChrome(const QString &name)
{
    static const QSet<QString> notChrome = {
        QStringLiteral("pasteboard-margin"), QStringLiteral("window-min-w"),
        QStringLiteral("window-min-h"),      QStringLiteral("region-canvas-min-w"),
        QStringLiteral("region-canvas-min-h"),
    };
    return !notChrome.contains(name);
}

/** @a base px at the interface scale, following §2 of docs/DESIGN-TOKENS.md.
 *
 *  Two rules, because §2's table has two rows and they do not agree:
 *
 *  - **A hairline is a rule**, and a rule is one device line until there is
 *    room for two. It rounds normally and never disappears: 1px up to 125%,
 *    2px from 150%, which is the `hairline-border` row verbatim.
 *  - **Everything else rounds to the nearest even pixel**, which is the
 *    `metrics rounded to nearest even px` note on that same table. Even
 *    matters because almost every one of these is a box with something
 *    centred in it, and an odd box centres a glyph on a half pixel — the exact
 *    fault that left the menu-bar labels looking a line high.
 *
 *  The even rounding breaks a tie **towards even**, and that is not a detail:
 *  it is what reproduces §2's own `icon-raster` column at 125% (20 → 24, not
 *  26) and at 175% (20 → 36). Written out rather than left to `std::nearbyint`,
 *  which gives the same answer only while the floating-point rounding mode is
 *  the default one — not something a spec table should depend on.
 *
 *  At exactly 1.0 the base is returned untouched, so a scale nobody has
 *  changed cannot move a single pixel — `--handle` is 7px because an on-canvas
 *  handle wants a centre pixel, and rounding it to 8 at 100% would be this
 *  function inventing a change nobody asked for. */
int scaled(int base, const QString &name)
{
    if (g_scale == 1.0 || base <= 0 || !isChrome(name))
        return base;
    const double at = base * g_scale;
    if (name == QLatin1String("hairline"))
        return qMax(1, int(qRound(at)));

    const double halves = at / 2.0;
    const double lower = std::floor(halves);
    const double over = halves - lower;
    qint64 k = qint64(lower);
    if (over > 0.5)
        k += 1;
    else if (over == 0.5 && k % 2 != 0)
        k += 1;
    return qMax(2, int(2 * k));
}

void readColours(const QJsonObject &o, QHash<QString, QColor> *into)
{
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        // Each entry is {value, resolved}; `resolved` has already followed any
        // `--other-token` indirection, so it is the one to read.
        const QString text = it.value().toObject().value(QStringLiteral("resolved")).toString();
        QColor c = parseRgba(text);
        if (!c.isValid())
            c = QColor(text);
        if (c.isValid())
            into->insert(strip(it.key()), c);
    }
}

} // namespace

bool load(QString *error)
{
    QFile f(QStringLiteral(":/spec/tokens.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("spec/tokens.json is not compiled into the binary.");
        return false;
    }

    QJsonParseError parse{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("spec/tokens.json is malformed: %1").arg(parse.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonObject colours = root.value(QStringLiteral("colour")).toObject();
    g_light.clear();
    g_dark.clear();
    readColours(colours.value(QStringLiteral("light")).toObject(), &g_light);
    readColours(colours.value(QStringLiteral("dark")).toObject(), &g_dark);

    const QJsonObject glassTable = root.value(QStringLiteral("glass")).toObject();
    for (int t = 0; t < 2; ++t) {
        QHash<QString, GlassEntry> &into = t == 0 ? g_glassLight : g_glassDark;
        into.clear();
        const QJsonObject rows =
            glassTable.value(t == 0 ? QStringLiteral("light") : QStringLiteral("dark")).toObject();
        for (auto it = rows.constBegin(); it != rows.constEnd(); ++it) {
            const QJsonObject row = it.value().toObject();
            into.insert(strip(it.key()),
                        {row.value(QStringLiteral("tint")).toString(),
                         row.value(QStringLiteral("solidity")).toDouble(1)});
        }
    }

    g_metrics.clear();
    const QJsonObject metrics = root.value(QStringLiteral("metrics")).toObject();
    for (auto it = metrics.constBegin(); it != metrics.constEnd(); ++it)
        g_metrics.insert(strip(it.key()), it.value().toObject().value(QStringLiteral("px")).toInt());

    if (g_light.isEmpty() || g_metrics.isEmpty()) {
        if (error)
            *error = QStringLiteral("spec/tokens.json has no colours or no metrics in it.");
        return false;
    }

    g_loaded = true;
    return true;
}

Theme theme()
{
    return g_theme;
}

void setTheme(Theme t)
{
    g_theme = t;
}

void followPalette()
{
    if (!qGuiApp)
        return;
    const QColor window = qGuiApp->palette().color(QPalette::Window);
    g_theme = window.lightness() < 128 ? Theme::Dark : Theme::Light;
}

void setOverrides(const QHash<QString, QColor> &overrides)
{
    g_override.clear();
    for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
        // A name the spec does not have is dropped rather than introduced: the
        // override layer re-colours the window, it does not extend the
        // vocabulary. Dropping it silently would hide a typo, so it is said.
        const QString key = strip(it.key());
        if (!g_light.contains(key) && !g_dark.contains(key)) {
            qWarning("Tokens: the scheme override names --%s, which is not in the spec.",
                     qPrintable(key));
            continue;
        }
        if (it.value().isValid())
            g_override.insert(key, it.value());
    }
}

void clearOverrides()
{
    g_override.clear();
}

QHash<QString, QColor> overrides()
{
    return g_override;
}

QColor colour(const QString &name)
{
    const QString key = strip(name);
    const auto over = g_override.constFind(key);
    if (over != g_override.cend())
        return *over;
    const QHash<QString, QColor> &table = g_theme == Theme::Dark ? g_dark : g_light;
    const auto found = table.constFind(key);
    if (found != table.cend())
        return *found;
    // The dark theme only states what differs from light in some documents; a
    // name missing there is not missing, it is unchanged.
    if (g_theme == Theme::Dark) {
        const auto fallback = g_light.constFind(key);
        if (fallback != g_light.cend())
            return *fallback;
    }
    return {};
}

QColor glassColour(const QString &name)
{
    const QHash<QString, GlassEntry> &table = g_theme == Theme::Dark ? g_glassDark : g_glassLight;
    const auto found = table.constFind(strip(name));
    if (found == table.cend())
        return {};
    // A token tint goes through colour(), so it follows the live desktop scheme
    // the way the solid surface does; a literal is Jan's chosen colour as is.
    QColor c = found->tint.startsWith(QLatin1String("--")) ? colour(found->tint)
                                                           : QColor(found->tint);
    if (c.isValid())
        c.setAlphaF(qBound(0.0, found->solidity, 1.0) * c.alphaF());
    return c;
}

QStringList glassNames()
{
    QStringList out = g_glassLight.keys();
    out.sort();
    return out;
}

int px(const QString &name, int fallback)
{
    const QString key = strip(name);
    const auto found = g_metrics.constFind(key);
    return scaled(found != g_metrics.cend() ? *found : fallback, key);
}

void setScale(double scale)
{
    // The same bounds the preference is clamped to when it is read, restated
    // here because this is callable without going through Options at all.
    g_scale = qBound(1.0, scale, 2.0);
}

double scale()
{
    return g_scale;
}

void setMetric(const QString &name, int px)
{
    const QString key = strip(name);
    if (!g_metrics.contains(key)) {
        qWarning("Tokens: --%s is not a metric in the spec, so it cannot be set.",
                 qPrintable(key));
        return;
    }
    if (px > 0)
        g_metrics.insert(key, px);
}

QStringList colourNames()
{
    QStringList out = g_light.keys();
    out.sort();
    return out;
}

QStringList metricNames()
{
    QStringList out = g_metrics.keys();
    out.sort();
    return out;
}

namespace {

/** `@@pill-<metric>`: `--radius-pill` clamped to half the box `<metric>` names.
 *
 *  Not a metric of its own, which is why it is resolved here rather than put in
 *  the spec as a number. A pill is a *function of the box* — `@@pill-slider-thumb`
 *  and `@@pill-scroll-rest` are different lengths off the one token — and the
 *  token itself must never reach Qt, which drops a radius above half the box
 *  instead of clamping it and so draws a literal 999 as a rectangle (JAN-216).
 *
 *  Through `Flat::pill` and not a second copy of the arithmetic: that function
 *  is the clamp this build already had, it is `flat_pill()` in the Python suite
 *  and `Tokens::pill()` in GRAPHICartist, and one pill in three builds is what
 *  `spec/shared-metrics.json` means (JAN-871).
 *
 *  `scroll-rest` is the one box that is not a token. The thumb at rest is the
 *  bar's room less the inset either side of it, which the shared table states
 *  and checks as a derivation; computing it from the two tokens here is what
 *  keeps it following `--scrollbar` rather than being a third number to move.
 */
bool pillRef(const QString &name, int *out)
{
    if (!name.startsWith(QLatin1String("pill-")))
        return false;
    const QString box = name.mid(5);
    int boxPx = 0;
    if (box == QLatin1String("scroll-rest")) {
        boxPx = qMax(0, px(QStringLiteral("scrollbar"))
                            - 2 * px(QStringLiteral("scrollbar-inset")));
    } else if (g_metrics.contains(box)) {
        boxPx = px(box);
    } else {
        return false;   // reported as an unresolved @@ reference, like any typo
    }
    // `Flat::pill` takes the box in the pixels it is laid out in, which is what
    // `px()` returns — already scaled. Half a scaled box is the scaled half, so
    // scaling the answer again would square the factor.
    *out = Flat::pill(boxPx);
    return true;
}

} // namespace

namespace {

bool g_glass = false;
bool g_glassPopups = false;

/** `app.qss`'s two substitutions, on @a qss. In the glass layer a colour
 *  reference may carry a solidity, `@surface-toolbar/62`, which becomes
 *  `rgba(r, g, b, 62%)`; @a solidities says whether that form is read. */
QString resolve(QString qss, QStringList *unresolved, bool solidities)
{
    // Comments go first, so the file is free to talk about `@name` in prose
    // without the substitution below trying to resolve the example.
    static const QRegularExpression comments(QStringLiteral("/\\*.*?\\*/"),
                                             QRegularExpression::DotMatchesEverythingOption);
    qss.remove(comments);

    // `@colour-name` becomes a hex literal and `@@metric-name` a `px` length.
    // An unresolved reference is left in place and reported: Qt would silently
    // ignore the whole rule, which is how a stylesheet rots unnoticed.
    static const QRegularExpression metricRef(QStringLiteral("@@([a-z0-9-]+)"));
    static const QRegularExpression colourRef(QStringLiteral("@([a-z0-9-]+)"));
    static const QRegularExpression glassRef(QStringLiteral("@([a-z0-9-]+)(?:/([0-9]{1,3}))?"));

    const auto substitute = [&](const QRegularExpression &re, bool isMetric) {
        QString out;
        int last = 0;
        auto it = re.globalMatch(qss);
        while (it.hasNext()) {
            const auto m = it.next();
            out += qss.mid(last, m.capturedStart() - last);
            const QString name = m.captured(1);
            if (isMetric) {
                if (int r = 0; pillRef(name, &r))
                    out += QStringLiteral("%1px").arg(r);
                else if (g_metrics.contains(name))
                    out += QStringLiteral("%1px").arg(px(name));
                else {
                    unresolved->append(QStringLiteral("@@") + name);
                    out += m.captured(0);
                }
            } else {
                // In the glass layer `@glass-…` is §3.11's own colour, alpha and
                // all; nowhere else does it resolve (app.qss is solid mode).
                const QColor g = solidities ? glassColour(name) : QColor();
                const QColor c = g.isValid() ? g : colour(name);
                const QString solidity = m.captured(2);
                if (g.isValid())
                    out += QStringLiteral("rgba(%1, %2, %3, %4)")
                               .arg(g.red())
                               .arg(g.green())
                               .arg(g.blue())
                               .arg(g.alpha());
                else if (c.isValid() && !solidity.isEmpty())
                    out += QStringLiteral("rgba(%1, %2, %3, %4%)")
                               .arg(c.red())
                               .arg(c.green())
                               .arg(c.blue())
                               .arg(qBound(0, solidity.toInt(), 100));
                else if (c.isValid())
                    out += c.name(QColor::HexRgb);
                else {
                    unresolved->append(QStringLiteral("@") + name);
                    out += m.captured(0);
                }
            }
            last = m.capturedEnd();
        }
        out += qss.mid(last);
        qss = out;
    };

    substitute(metricRef, true);
    substitute(solidities ? glassRef : colourRef, false);
    return qss;
}

QString readResource(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace

void setGlass(bool glass) { g_glass = glass; }
bool glass() { return g_glass; }
void setGlassPopups(bool glass) { g_glassPopups = glass; }
bool glassPopups() { return g_glassPopups; }

QString popupGlassSheet(QString *error)
{
    const QString source = readResource(QStringLiteral(":/glass-popups.qss"));
    if (source.isEmpty()) {
        if (error)
            *error = QStringLiteral("glass-popups.qss is not compiled into the binary.");
        return {};
    }
    QStringList unresolved;
    const QString qss = resolve(source, &unresolved, true);
    if (!unresolved.isEmpty() && error) {
        unresolved.removeDuplicates();
        *error = QStringLiteral("glass-popups.qss names tokens that do not exist: %1")
                     .arg(unresolved.join(QStringLiteral(", ")));
    }
    return qss;
}

QString glassSheet(QString *error)
{
    const QString source = readResource(QStringLiteral(":/glass.qss"));
    if (source.isEmpty()) {
        if (error)
            *error = QStringLiteral("glass.qss is not compiled into the binary.");
        return {};
    }
    QStringList unresolved;
    const QString qss = resolve(source, &unresolved, true);
    if (!unresolved.isEmpty() && error) {
        unresolved.removeDuplicates();
        *error = QStringLiteral("glass.qss names tokens that do not exist: %1")
                     .arg(unresolved.join(QStringLiteral(", ")));
    }
    return qss;
}

QString stylesheet(QString *error)
{
    const QString source = readResource(QStringLiteral(":/app.qss"));
    if (source.isEmpty()) {
        if (error)
            *error = QStringLiteral("app.qss is not compiled into the binary.");
        return {};
    }

    QStringList unresolved;
    QString qss = resolve(source, &unresolved, false);

    if (!unresolved.isEmpty() && error) {
        unresolved.removeDuplicates();
        *error = QStringLiteral("app.qss names tokens that do not exist: %1")
                     .arg(unresolved.join(QStringLiteral(", ")));
    }
    // The glass layer last, so that where its selectors are as specific as
    // app.qss's the later rule wins. Only while the main window wears glass:
    // with glass off the sheet is exactly app.qss.
    if (g_glass)
        qss += QLatin1Char('\n') + glassSheet(error && error->isEmpty() ? error : nullptr);
    // And the pop-ups' layer after it, only while they wear glass too (JAN-1152).
    if (g_glass && g_glassPopups)
        qss += QLatin1Char('\n') + popupGlassSheet(error && error->isEmpty() ? error : nullptr);
    return qss;
}

} // namespace Tokens

#include "Tokens.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QRegularExpression>
#include <QStringList>

namespace Tokens {

namespace {

QHash<QString, QColor> g_light;
QHash<QString, QColor> g_dark;
/** Jan's live desktop scheme, over the top of both. See `setOverrides`. */
QHash<QString, QColor> g_override;
QHash<QString, int> g_metrics;
Theme g_theme = Theme::Light;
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

int px(const QString &name, int fallback)
{
    const auto found = g_metrics.constFind(strip(name));
    return found != g_metrics.cend() ? *found : fallback;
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

QString stylesheet(QString *error)
{
    QFile f(QStringLiteral(":/app.qss"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("app.qss is not compiled into the binary.");
        return {};
    }

    QString qss = QString::fromUtf8(f.readAll());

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
    QStringList unresolved;

    const auto substitute = [&](const QRegularExpression &re, bool isMetric) {
        QString out;
        int last = 0;
        auto it = re.globalMatch(qss);
        while (it.hasNext()) {
            const auto m = it.next();
            out += qss.mid(last, m.capturedStart() - last);
            const QString name = m.captured(1);
            if (isMetric) {
                if (g_metrics.contains(name))
                    out += QStringLiteral("%1px").arg(px(name));
                else {
                    unresolved.append(QStringLiteral("@@") + name);
                    out += m.captured(0);
                }
            } else {
                const QColor c = colour(name);
                if (c.isValid())
                    out += c.name(QColor::HexRgb);
                else {
                    unresolved.append(QStringLiteral("@") + name);
                    out += m.captured(0);
                }
            }
            last = m.capturedEnd();
        }
        out += qss.mid(last);
        qss = out;
    };

    substitute(metricRef, true);
    substitute(colourRef, false);

    if (!unresolved.isEmpty() && error) {
        unresolved.removeDuplicates();
        *error = QStringLiteral("app.qss names tokens that do not exist: %1")
                     .arg(unresolved.join(QStringLiteral(", ")));
    }
    return qss;
}

} // namespace Tokens

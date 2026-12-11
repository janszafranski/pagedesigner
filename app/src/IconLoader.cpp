#include "IconLoader.h"

#include "Tokens.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QSvgRenderer>

#include <utility>

namespace {

QHash<QString, QPixmap> g_cache;
QSet<QString> g_missing;

QString iconPath(const QString &id)
{
    return QStringLiteral(":/assets/icons/%1.svg").arg(id);
}

struct Tones
{
    QColor base;
    QColor accent;
};

Tones tonesFor(Icons::Tone tone)
{
    switch (tone) {
    case Icons::Tone::Active:
        return {Tokens::colour(QStringLiteral("icon-base-active")),
                Tokens::colour(QStringLiteral("icon-accent-active"))};
    case Icons::Tone::Disabled: {
        const QColor off = Tokens::colour(QStringLiteral("icon-disabled"));
        return {off, off};
    }
    case Icons::Tone::Normal:
        break;
    }
    return {Tokens::colour(QStringLiteral("icon-base")),
            Tokens::colour(QStringLiteral("icon-accent"))};
}

/** Replace `var(--icon-base, #xxx)` and `var(--icon-accent, #xxx)` with
 *  literals. QSvgRenderer implements no CSS custom properties, so the fallback
 *  in the generated file is what it would otherwise draw — which is right, but
 *  only for the light theme. */
QByteArray resolveTones(const QByteArray &svg, Icons::Tone tone)
{
    static const QRegularExpression baseRef(QStringLiteral("var\\(\\s*--icon-base\\s*[^)]*\\)"));
    static const QRegularExpression accentRef(
        QStringLiteral("var\\(\\s*--icon-accent\\s*[^)]*\\)"));

    const Tones t = tonesFor(tone);
    QString text = QString::fromUtf8(svg);
    // Accent first: "--icon-accent" contains no "--icon-base", but doing it the
    // other way round would have the base pattern match the accent reference.
    if (t.accent.isValid())
        text.replace(accentRef, t.accent.name());
    if (t.base.isValid())
        text.replace(baseRef, t.base.name());
    return text.toUtf8();
}

qreal dprHint()
{
    const qreal dpr = qGuiApp ? qGuiApp->devicePixelRatio() : 1.0;
    return dpr > 0 ? dpr : 1.0;
}

/** Which tone Qt's mode and state mean. The same four answers the baked icon
 *  used to carry as four pixmaps. */
Icons::Tone toneFor(QIcon::Mode mode, QIcon::State state)
{
    if (mode == QIcon::Disabled)
        return Icons::Tone::Disabled;
    if (state == QIcon::On || mode == QIcon::Active || mode == QIcon::Selected)
        return Icons::Tone::Active;
    return Icons::Tone::Normal;
}

/** An icon that renders from the tokens **in force when it is painted**.
 *
 *  `Icons::icon` used to hand back a QIcon with four recoloured pixmaps baked
 *  into it, and that is the whole of JAN-450's toggle fault (Jan, 11
 *  December: *"I tried the toggle… and it messed up the right tab bar… the
 *  blocks went white in dark mode, and dark in light mode"*). Thirty-one call
 *  sites install those icons on actions, tool buttons and tab bars at build
 *  time, and `Icons::themeChanged()` can only empty this file's own cache — it
 *  has no way to reach a QIcon somebody else is already holding. So after a
 *  scheme change every installed icon went on drawing the pixmaps baked for
 *  the scheme before it: light ink on a dark window, dark ink on a light one,
 *  exactly the inversion Jan saw and exactly the tab strips he saw it on.
 *
 *  Deferring the render fixes it everywhere at once and without a registry of
 *  widgets to re-visit: dropping the cache is now sufficient, because the next
 *  paint asks again. The cache still does the work — it is keyed on the tone
 *  and the theme, so a repaint that changed nothing costs a hash lookup.
 *
 *  The size is capped at `--icon` deliberately. Qt asks an engine for the
 *  widget's own icon size and used to be handed a `--icon` pixmap to scale
 *  down into it; rendering at the asked-for size instead would quietly make
 *  every icon on a widget with a larger icon size bigger than it is today.
 *  This is a theming fix, not a resize. */
class Engine : public QIconEngine
{
public:
    explicit Engine(QString id) : m_id(std::move(id)) {}

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return Icons::pixmap(m_id, edge(size), toneFor(mode, state));
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State state) override
    {
        const QPixmap pm = pixmap(rect.size(), mode, state);
        if (pm.isNull())
            return;
        const QSize drawn = pm.deviceIndependentSize().toSize();
        painter->drawPixmap(QRect(rect.topLeft() + QPoint((rect.width() - drawn.width()) / 2,
                                                          (rect.height() - drawn.height()) / 2),
                                  drawn),
                            pm);
    }

    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override
    {
        const int px = edge(size);
        return QSize(px, px);
    }

    QList<QSize> availableSizes(QIcon::Mode, QIcon::State) override
    {
        const int px = Tokens::px(QStringLiteral("icon"), 16);
        return {QSize(px, px)};
    }

    QString key() const override { return QStringLiteral("just-a-icons"); }

    QIconEngine *clone() const override { return new Engine(m_id); }

private:
    static int edge(const QSize &size)
    {
        const int want = qMin(size.width(), size.height());
        const int token = Tokens::px(QStringLiteral("icon"), 16);
        return want > 0 ? qMin(want, token) : token;
    }

    QString m_id;
};

} // namespace

namespace Icons {

bool exists(const QString &id)
{
    return !id.isEmpty() && QFile::exists(iconPath(id));
}

QString firstExisting(const QStringList &candidates)
{
    for (const QString &id : candidates) {
        if (exists(id))
            return id;
    }
    return {};
}

QPixmap pixmap(const QString &id, int size, Tone tone)
{
    if (id.isEmpty() || size <= 0)
        return {};

    const qreal dpr = dprHint();
    const QString key = QStringLiteral("%1|%2|%3|%4|%5")
                            .arg(id)
                            .arg(size)
                            .arg(int(tone))
                            .arg(int(Tokens::theme()))
                            .arg(dpr);
    const auto cached = g_cache.constFind(key);
    if (cached != g_cache.cend())
        return *cached;

    QFile f(iconPath(id));
    if (!f.open(QIODevice::ReadOnly)) {
        g_missing.insert(id);
        return {};
    }

    QSvgRenderer renderer(resolveTones(f.readAll(), tone));
    if (!renderer.isValid()) {
        g_missing.insert(id);
        return {};
    }

    // Render at device resolution, so a 16px icon is still crisp at 150% and
    // 200% — parity line A, "High-DPI crispness at 100/125/150/200%".
    QImage img(QSize(size, size) * dpr, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&p, QRectF(0, 0, size * dpr, size * dpr));
    p.end();

    QPixmap pm = QPixmap::fromImage(img);
    pm.setDevicePixelRatio(dpr);
    g_cache.insert(key, pm);
    return pm;
}

QIcon icon(const QString &id)
{
    // A missing icon is still a null QIcon, which is the contract in the
    // header and what a dozen call sites fall back to a text label on. Asked
    // once, here, rather than from inside the engine: `QIcon::isNull` is false
    // for *any* engine, so an engine that renders nothing would silently
    // become a blank icon everywhere instead of a label.
    if (pixmap(id, Tokens::px(QStringLiteral("icon"), 16), Tone::Normal).isNull())
        return {};
    return QIcon(new Engine(id));
}

void themeChanged()
{
    g_cache.clear();
}

QStringList missing()
{
    QStringList out(g_missing.cbegin(), g_missing.cend());
    out.sort();
    return out;
}

} // namespace Icons

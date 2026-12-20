#include "IconLoader.h"

#include "Tokens.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QSvgRenderer>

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
    case Icons::Tone::OnActive:
        return {Tokens::colour(QStringLiteral("icon-base-on-active")),
                Tokens::colour(QStringLiteral("icon-accent-on-active"))};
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

namespace {

/** The four states every icon in this window carries, with the one that differs
 *  — what `QIcon::On` is drawn on — handed in. */
QIcon assemble(const QString &id, Tone on)
{
    const int size = Tokens::px(QStringLiteral("icon"), 16);
    QIcon out;
    const QPixmap normal = pixmap(id, size, Tone::Normal);
    if (normal.isNull())
        return out;

    const QPixmap active = pixmap(id, size, Tone::Active);
    out.addPixmap(normal, QIcon::Normal, QIcon::Off);
    out.addPixmap(pixmap(id, size, on), QIcon::Normal, QIcon::On);
    // Hover and a selected row are both drawn on a rung of the ladder —
    // `--surface-hover` and `--accent-wash` — so both keep the full-ink tones.
    out.addPixmap(active, QIcon::Active, QIcon::Off);
    out.addPixmap(active, QIcon::Selected, QIcon::Off);
    out.addPixmap(pixmap(id, size, Tone::Disabled), QIcon::Disabled, QIcon::Off);
    return out;
}

} // namespace

QIcon icon(const QString &id)
{
    return assemble(id, Tone::OnActive);
}

QIcon tabIcon(const QString &id)
{
    return assemble(id, Tone::Active);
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

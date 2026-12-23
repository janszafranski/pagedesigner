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

/** The side of the grid every icon in the set is drawn on (`icongen`). */
constexpr int kIconGrid = 16;

QHash<QString, QPixmap> g_cache;
QSet<QString> g_missing;
/** Bumped by every `themeChanged`, so an icon can tell its pixmaps are stale. */
quint64 g_generation = 0;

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
    //
    // And draw the art at a whole multiple of its 16px grid, centred in the
    // box. Every stroke is 1 unit on a half-unit (docs/ICONS.md §2), which
    // covers exactly one device pixel at 16 and two at 32. The default
    // `--icon` is 20, and at 20/16 = 1.25 each line landed across two pixel
    // columns as a 1.25px grey smear — the whole set read as bold, the left
    // tool rail most of all (JAN-991). A box smaller than one grid keeps the
    // old scaling: that is `--icon-sm`, which the doc accepts as is.
    const int device = qRound(size * dpr);
    const int art = device >= kIconGrid ? device / kIconGrid * kIconGrid : device;
    const int inset = (device - art) / 2;
    QImage img(device, device, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&p, QRectF(inset, inset, art, art));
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

/** An icon that is the current theme's, however long ago it was handed out.
 *
 *  A plain QIcon is a set of rendered pixmaps with the tones already in them,
 *  so one set on a tab, a button or an action before a light/dark switch went
 *  on showing the old tones until something happened to rebuild it — the
 *  Studio tabs and most of the toolbar never were (JAN-982, All-6). This
 *  holds the id instead and re-assembles on the first paint after a theme
 *  change; everything else is the assembled QIcon's own, so mode and state
 *  matching (and the style's generated Disabled/Selected) are exactly what
 *  they were. */
class ThemedEngine final : public QIconEngine
{
public:
    ThemedEngine(QString id, Tone on, QIcon first)
        : m_id(std::move(id)), m_on(on), m_icon(std::move(first)), m_generation(g_generation)
    {
    }

    QIconEngine *clone() const override { return new ThemedEngine(*this); }
    QString key() const override { return QStringLiteral("pagedesigner-themed"); }
    bool isNull() override { return current().isNull(); }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        current().paint(painter, rect, Qt::AlignCenter, mode, state);
    }
    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return current().actualSize(size, mode, state);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return current().pixmap(size, mode, state);
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state,
                         qreal scale) override
    {
        return current().pixmap(size, scale, mode, state);
    }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override
    {
        return current().availableSizes(mode, state);
    }

private:
    const QIcon &current()
    {
        if (m_generation != g_generation) {
            m_icon = assemble(m_id, m_on);
            m_generation = g_generation;
        }
        return m_icon;
    }

    QString m_id;
    Tone m_on;
    QIcon m_icon;
    quint64 m_generation;
};

QIcon themed(const QString &id, Tone on)
{
    QIcon first = assemble(id, on);
    if (first.isNull())
        return first;
    return QIcon(new ThemedEngine(id, on, std::move(first)));
}

} // namespace

QIcon icon(const QString &id)
{
    return themed(id, Tone::OnActive);
}

QIcon tabIcon(const QString &id)
{
    return themed(id, Tone::Active);
}

void themeChanged()
{
    g_cache.clear();
    ++g_generation;
}

QStringList missing()
{
    QStringList out(g_missing.cbegin(), g_missing.cend());
    out.sort();
    return out;
}

} // namespace Icons

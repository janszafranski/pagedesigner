#include "SocialExport.h"

#include "PictureExport.h"

#include "../text/Story.h"

#include <QJsonArray>
#include <QPainter>
#include <QSet>

namespace Out {

const QVector<SocialSize> &socialSizes()
{
    // The sizes the networks themselves document as what they show: 1080 wide
    // for Instagram's square and 4:5 portrait, 1200 × 675 (16:9) for a
    // landscape picture in a Mastodon, Bluesky or X timeline, 1200 × 627 for
    // a LinkedIn or Facebook link-sized picture, and Pinterest's 2:3 pin.
    static const QVector<SocialSize> sizes = {
        {QStringLiteral("Portrait 4:5 — Instagram, Facebook, Threads"), {1080, 1350}},
        {QStringLiteral("Square 1:1 — every network"), {1080, 1080}},
        {QStringLiteral("Landscape 16:9 — Mastodon, Bluesky, X"), {1200, 675}},
        {QStringLiteral("Landscape 1.91:1 — LinkedIn, Facebook"), {1200, 627}},
        {QStringLiteral("Pin 2:3 — Pinterest"), {1000, 1500}},
    };
    return sizes;
}

QImage renderForSocial(const Doc::Publication *publication, int page, const QSize &size,
                       SocialFit fit)
{
    QImage out(size, QImage::Format_RGB32);
    out.fill(Qt::white);
    if (!publication || page < 0 || page >= publication->pageCount() || size.isEmpty())
        return out;

    const QSizeF pagePts = publication->setup().size();
    const double sx = size.width() / pagePts.width();
    const double sy = size.height() / pagePts.height();
    const double k = fit == SocialFit::Pad ? qMin(sx, sy) : qMax(sx, sy);

    // Out::renderPicture does the work so the supersampling and the "no
    // screen furniture" rules are the export's and not a second copy of them.
    PictureRequest request;
    request.format = QStringLiteral("png");
    request.area = PictureArea::Page;
    request.page = page;
    request.sizeBy = SizeBy::Width;
    request.pixelWidth = qMax(1, int(qRound(pagePts.width() * k)));
    request.transparent = false;
    const QImage rendered = renderPicture(publication, request);

    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QSizeF drawn = QSizeF(pagePts) * k;
    const QRectF target(QPointF((size.width() - drawn.width()) / 2.0,
                                (size.height() - drawn.height()) / 2.0),
                        drawn);
    p.drawImage(target, rendered);
    p.end();
    return out;
}

QString socialPageText(const Doc::Publication *publication, int page)
{
    if (!publication || page < 0 || page >= publication->pageCount())
        return {};
    QStringList parts;
    QSet<QString> stories;
    for (const Doc::PageObject &object : publication->objectsInPaintOrder(page)) {
        const QString storyId = publication->storyIdForFrame(object.id);
        if (!storyId.isEmpty()) {
            if (stories.contains(storyId))
                continue;
            stories.insert(storyId);
            if (const Text::Story *story = publication->story(storyId))
                parts << story->plainText();
            continue;
        }
        if (!object.text.isEmpty())
            parts << object.text;
    }
    // One line of words, the way a screen reader will say them.
    return parts.join(QLatin1Char(' ')).simplified();
}

QJsonObject SocialJob::toJson() const
{
    QJsonArray mediaArray;
    for (const auto &m : media)
        mediaArray.append(QJsonObject{{QStringLiteral("path"), m.first},
                                      {QStringLiteral("alt"), m.second}});
    return QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("source"), QStringLiteral("PAGEdesigner")},
        {QStringLiteral("title"), title},
        {QStringLiteral("text"), text},
        {QStringLiteral("hashtags"), QJsonArray::fromStringList(hashtags)},
        {QStringLiteral("accounts"), QJsonArray::fromStringList(accounts)},
        {QStringLiteral("media"), mediaArray},
        {QStringLiteral("when"), when},
    };
}

} // namespace Out

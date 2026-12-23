#pragma once

#include "../doc/Publication.h"

#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

// Publish ▸ Publish to Social Media… (JAN-995), the half of it that is not a
// dialog: a page rendered to the exact pixel size a network wants, the page's
// own words as a starting point for alt text, and the job handed to the
// collection's SOCIALscheduler.
//
// Accounts, logins and the posting itself are the scheduler's and not this
// application's — `socialscheduler --submit` takes the job written here — so
// there is one place that holds a token and one place that knows how a
// platform wants its request, and both of them are outside a page-layout
// program.
namespace Out {

/** A size a network shows a picture at. */
struct SocialSize
{
    QString label;
    QSize pixels;
};

/** The presets the dialog offers, most useful first. */
const QVector<SocialSize> &socialSizes();

/** How a page meets a canvas of a different shape. */
enum class SocialFit {
    /** The whole page, centred, with white either side. Nothing is lost. */
    Pad,
    /** The canvas filled, the page's edges trimmed off. */
    Crop,
};

/** Page @a page rendered to exactly @a size pixels. */
QImage renderForSocial(const Doc::Publication *publication, int page, const QSize &size,
                       SocialFit fit);

/** Every word on page @a page, frame text and artistic text, in paint order
 *  and with a story told once however many frames it flows through — what
 *  the alt text starts from, so a picture of a poster is described by what
 *  the poster says. */
QString socialPageText(const Doc::Publication *publication, int page);

/** The job `socialscheduler --submit` and `--compose` read.
 *  @a when is "now", "queue", "draft" or an ISO 8601 time. */
struct SocialJob
{
    QString text;
    QStringList hashtags;
    QStringList accounts;
    /** One per picture: its file and its alt text. */
    QVector<QPair<QString, QString>> media;
    QString when = QStringLiteral("queue");
    QString title;

    QJsonObject toJson() const;
};

} // namespace Out

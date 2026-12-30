#pragma once

#include "../doc/Publication.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>

/** Assets ▸ Online (JAN-1097): free photos from Openverse and free icons from
 *  Iconify, searched from the Assets panel and placed with their licence.
 *
 *  **No key, no account, no paid source.** Both are public APIs that answer
 *  an anonymous request. Openverse caps an anonymous caller at **ten searches
 *  a day** (`x-ratelimit-limit-anon_search: 10/day`, measured on JAN-1078 and
 *  again on JAN-1097), so a search is only sent when Enter is pressed, never
 *  per keystroke, and every answer is kept on disk for 24 hours so asking
 *  again costs nothing. What is left of the ten is read off the reply and
 *  shown. Iconify has no such cap.
 *
 *  **Licences.** Openverse holds NC and ND works too, so "commercial use
 *  only" is on unless it is switched off; Iconify reports the licence of each
 *  icon set, and with the same switch on a set whose licence is NC is left
 *  out. Whatever is placed carries a `Doc::Credit`, which is what the
 *  Credits list and Preflight read. */
namespace Asset::Online {

enum class Source {
    /** Openverse: openly licensed photographs. */
    Photos,
    /** Iconify: open source icon sets, as SVG. */
    Icons,
};

/** "Photos — Openverse", "Icons — Iconify", for the Source drop-down. */
QString sourceName(Source source);
/** "Openverse" or "Iconify". */
QString serviceName(Source source);

struct Result
{
    Source source = Source::Photos;
    /** Openverse's id, or Iconify's `prefix:name`. */
    QString id;
    QString title;
    QUrl thumbnail;
    /** The file that is placed — the full photo, or a 256px SVG of the icon. */
    QUrl download;
    Doc::Credit credit;

    bool isNull() const { return id.isEmpty(); }
};

/** What a search came back with. */
struct Answer
{
    QVector<Result> results;
    /** Empty on success; otherwise a sentence for the caption. */
    QString error;
    /** Openverse's anonymous searches left today, or −1 when not known. */
    int searchesLeft = -1;
    /** True when the answer was the one kept from an earlier search. */
    bool fromCache = false;
};

/** The request a search sends. Exposed for the test. */
QUrl searchUrl(Source source, const QString &query, bool commercialOnly);

/** "CC BY 2.0", "CC0 1.0", "Public Domain Mark 1.0" for Openverse's licence
 *  code and version. */
QString licenceName(const QString &code, const QString &version);

/** Openverse's `/v1/images/` reply, read. Results with no picture to fetch
 *  are left out. */
QVector<Result> parseOpenverse(const QByteArray &json);
/** Iconify's `/search` reply, read, each icon credited from its set's
 *  `author` and `license`. With @a commercialOnly a set whose licence has NC
 *  in it is left out. */
QVector<Result> parseIconify(const QByteArray &json, bool commercialOnly);

/** Search @a source. Synchronous, with a time limit, as Create with AI is —
 *  it is one request, and the panel shows a busy cursor over it. */
Answer search(Source source, const QString &query, bool commercialOnly);

/** Openverse's anonymous searches left today, as last read off one of its
 *  replies, or −1 when none has been read today. */
int openverseSearchesLeft();

/** One HTTP reply, as much of it as the callers here read. */
struct Reply
{
    QByteArray body;
    int status = 0;
    /** True when nothing answered at all, or nothing answered in time. */
    bool unreachable = false;
    QHash<QByteArray, QByteArray> headers;
};
/** GET @a url, following safe redirects, with a time limit. */
Reply fetch(const QUrl &url, int timeoutMs = 20000);
/** Fetch @a url without waiting, and call @a done with the body (empty on
 *  failure) on @a context's thread — for the grid's thumbnails. */
void fetchLater(const QUrl &url, QObject *context, std::function<void(QByteArray)> done);

/** For the test: answer every fetch from @a fetcher instead of the network,
 *  synchronously, including fetchLater(). An empty function restores the
 *  network. Also turns off the disk cache, which a test must not share with
 *  the person's own searches. */
void setFetcher(std::function<Reply(const QUrl &)> fetcher);

/** Fetch @a result's file and place it on the current page, in the middle of
 *  the margins, embedded, with its credit. Returns the new object's id, or
 *  empty with a sentence in @a error. The caller owns the undo entry. */
QString insert(Doc::Publication *publication, const Result &result, QString *error = nullptr);

} // namespace Asset::Online

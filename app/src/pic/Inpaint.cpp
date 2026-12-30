#include "Inpaint.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <vector>

#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>
#undef ORT_API_MANUAL_INIT
#endif

namespace Pic::Inpaint {

namespace {

constexpr int kSide = 512;

/** Brushwork closer than this many pixels to another patch is filled in the
 *  same square, so the two see each other rather than each seeing the other's
 *  hole as something to copy. */
constexpr int kJoin = 48;

#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
/** ONNX Runtime's one entry point, found once. Null when the library is not
 *  on this machine or is older than the headers this was built with. */
const OrtApi *runtime(QString *why)
{
    static QString reason;
    static const OrtApi *api = [] () -> const OrtApi * {
        // The soname, so a machine with only the versioned file is found.
        static QLibrary library(QStringLiteral("onnxruntime"), 1);
        if (!library.load()) {
            library.setFileName(QStringLiteral("onnxruntime"));
            if (!library.load()) {
                reason = QStringLiteral("ONNX Runtime is not installed.\n\n"
                                        "Arch/CachyOS: sudo pacman -S onnxruntime-cpu");
                return nullptr;
            }
        }
        using GetApiBase = const OrtApiBase *(*)();
        const auto base = reinterpret_cast<GetApiBase>(library.resolve("OrtGetApiBase"));
        const OrtApi *found = base ? base()->GetApi(ORT_API_VERSION) : nullptr;
        if (!found) {
            reason = QStringLiteral("The ONNX Runtime on this computer (%1) is older than "
                                    "this build needs.")
                         .arg(base ? QString::fromUtf8(base()->GetVersionString())
                                   : QStringLiteral("unknown"));
            return nullptr;
        }
        Ort::InitApi(found);
        return found;
    }();
    if (!api && why)
        *why = reason;
    return api;
}
#endif

QString sha256Of(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return QString::fromLatin1(hash.result().toHex());
}

/** GET @a url into @a sink, following redirects. */
bool fetch(const QString &url, QIODevice *sink,
           const std::function<bool(qint64, qint64)> &progress, QString *error)
{
    QNetworkAccessManager manager;
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("just-a-pagedesigner"));
    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    bool cancelled = false;
    QObject::connect(reply, &QNetworkReply::readyRead, &loop,
                     [reply, sink] { sink->write(reply->readAll()); });
    QObject::connect(reply, &QNetworkReply::downloadProgress, &loop,
                     [&](qint64 got, qint64 total) {
                         if (progress && !progress(got, total)) {
                             cancelled = true;
                             reply->abort();
                         }
                     });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    sink->write(reply->readAll());
    const bool ok = !cancelled && reply->error() == QNetworkReply::NoError;
    if (!ok && error)
        *error = cancelled ? QStringLiteral("Cancelled.")
                           : QStringLiteral("Could not fetch %1: %2")
                                 .arg(QUrl(url).host(), reply->errorString());
    reply->deleteLater();
    return ok;
}

/** @a mask as 0/255 Grayscale8, anything the brush touched counting. */
QImage binary(const QImage &mask)
{
    QImage m = mask.format() == QImage::Format_Alpha8
        ? QImage(mask.constBits(), mask.width(), mask.height(), mask.bytesPerLine(),
                 QImage::Format_Grayscale8)
              .copy()
        : mask.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < m.height(); ++y) {
        uchar *p = m.scanLine(y);
        for (int x = 0; x < m.width(); ++x)
            p[x] = p[x] ? 255 : 0;
    }
    return m;
}

/** Grow a 0/255 mask by @a r pixels: a square max filter, separable. */
void dilate(QImage &m, int r)
{
    if (r <= 0)
        return;
    const int w = m.width(), h = m.height();
    std::vector<uchar> row(std::max(w, h));
    for (int y = 0; y < h; ++y) {
        uchar *p = m.scanLine(y);
        std::copy(p, p + w, row.begin());
        for (int x = 0; x < w; ++x) {
            uchar v = 0;
            for (int k = std::max(0, x - r); k <= std::min(w - 1, x + r) && !v; ++k)
                v = row[k];
            p[x] = v;
        }
    }
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y)
            row[y] = m.constScanLine(y)[x];
        for (int y = 0; y < h; ++y) {
            uchar v = 0;
            for (int k = std::max(0, y - r); k <= std::min(h - 1, y + r) && !v; ++k)
                v = row[k];
            m.scanLine(y)[x] = v;
        }
    }
}

/** A square of @a side round @a box, moved to lie inside @a bounds and cut
 *  to it where the picture is smaller than the square. */
QRect squareRound(const QRect &box, int side, const QRect &bounds)
{
    const int w = std::min(side, bounds.width());
    const int h = std::min(side, bounds.height());
    QRect r(0, 0, w, h);
    r.moveCenter(box.center());
    if (r.left() < bounds.left())
        r.moveLeft(bounds.left());
    if (r.top() < bounds.top())
        r.moveTop(bounds.top());
    if (r.right() > bounds.right())
        r.moveRight(bounds.right());
    if (r.bottom() > bounds.bottom())
        r.moveBottom(bounds.bottom());
    return r;
}

} // namespace

const Model &model()
{
    static const Model m{
        QStringLiteral("LaMa"),
        QStringLiteral("lama_fp32.onnx"),
        QStringLiteral("https://huggingface.co/Carve/LaMa-ONNX/resolve/"
                       "c3c0c9e468934d62e79c329e35d82dd09ff8c444/lama_fp32.onnx"),
        QStringLiteral("1faef5301d78db7dda502fe59966957ec4b79dd64e16f03ed96913c7a4eb68d6"),
        208044816,
        QStringLiteral("Apache-2.0"),
        QStringLiteral("https://raw.githubusercontent.com/advimman/lama/"
                       "552cd55c94c9a143080aa855e7a8bdb2998d55bb/LICENSE"),
        QStringLiteral("https://huggingface.co/Carve/LaMa-ONNX"),
    };
    return m;
}

bool isSupported(QString *why)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    return runtime(why) != nullptr;
#else
    if (why)
        *why = QStringLiteral("This build of PAGEdesigner was made without ONNX Runtime, "
                              "so it cannot run the Magic Eraser's model.");
    return false;
#endif
}

QString modelDirectory()
{
    const QString named = qEnvironmentVariable("PAGEDESIGNER_INPAINT_MODEL");
    if (!named.isEmpty())
        return QFileInfo(named).absolutePath();
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/models/lama");
}

QString modelPath()
{
    const QString named = qEnvironmentVariable("PAGEDESIGNER_INPAINT_MODEL");
    if (!named.isEmpty())
        return named;
    return modelDirectory() + QLatin1Char('/') + model().fileName;
}

bool isInstalled()
{
    const QFileInfo file(modelPath());
    return file.isFile() && file.size() == model().bytes;
}

bool download(const std::function<bool(qint64, qint64)> &progress, QString *error)
{
    return fetchModel(model(), modelDirectory(), modelPath(),
                      QStringLiteral("inpainting model, used by PAGEdesigner's Magic Eraser and "
                                     "Magic Expand"),
                      QStringLiteral("LaMa, Suvorov et al., github.com/advimman/lama"), progress,
                      error);
}

bool fetchModel(const Model &m, const QString &folder, const QString &path, const QString &used,
                const QString &original, const std::function<bool(qint64, qint64)> &progress,
                QString *error)
{
    if (!QDir().mkpath(folder)) {
        if (error)
            *error = QStringLiteral("Could not make %1.").arg(QDir::toNativeSeparators(folder));
        return false;
    }

    // The licence first: it is small, and a model without its licence beside
    // it is not one this application keeps.
    QByteArray licence;
    {
        QBuffer buffer(&licence);
        buffer.open(QIODevice::WriteOnly);
        if (!fetch(m.licenceUrl, &buffer, {}, error))
            return false;
    }

    const QString part = path + QStringLiteral(".part");
    {
        QFile file(part);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QStringLiteral("Could not write %1.").arg(QDir::toNativeSeparators(part));
            return false;
        }
        const bool ok = fetch(m.url, &file, progress, error);
        file.close();
        if (!ok) {
            QFile::remove(part);
            return false;
        }
    }
    if (sha256Of(part) != m.sha256) {
        QFile::remove(part);
        if (error)
            *error = QStringLiteral("The downloaded model is not the file it should be (its "
                                    "checksum is wrong), so it was not kept.");
        return false;
    }
    QFile::remove(path);
    if (!QFile::rename(part, path)) {
        QFile::remove(part);
        if (error)
            *error = QStringLiteral("Could not put the model in %1.")
                         .arg(QDir::toNativeSeparators(folder));
        return false;
    }

    QSaveFile licenceFile(folder + QStringLiteral("/LICENSE.txt"));
    if (licenceFile.open(QIODevice::WriteOnly)) {
        licenceFile.write(licence);
        licenceFile.commit();
    }
    QSaveFile about(folder + QStringLiteral("/SOURCE.txt"));
    if (about.open(QIODevice::WriteOnly)) {
        about.write(QStringLiteral(
                        "%1 %2.\n\n"
                        "File:     %3\n"
                        "From:     %4\n"
                        "About:    %5\n"
                        "SHA-256:  %6\n"
                        "Licence:  %7 (LICENSE.txt, from %8)\n"
                        "Original: %9\n"
                        "Fetched:  %10\n\n"
                        "Delete this folder to remove it; PAGEdesigner offers to fetch it "
                        "again the next time it is needed.\n")
                        .arg(m.name, used, m.fileName, m.url, m.homepage, m.sha256, m.licence,
                             m.licenceUrl, original)
                        .arg(QDateTime::currentDateTimeUtc().toString(Qt::ISODate))
                        .toUtf8());
        about.commit();
    }
    return true;
}

QVector<QRect> tiles(const QImage &mask, int side)
{
    if (mask.isNull())
        return {};
    const QImage m = binary(mask);
    const QRect bounds = m.rect();

    // Patches, by flood fill over a coarse grid of cells: one cell is on when
    // any pixel in it is. Coarse because a 24-megapixel photograph has 24
    // million pixels and the answer wanted is a handful of rectangles.
    constexpr int cell = 8;
    const int gw = (m.width() + cell - 1) / cell, gh = (m.height() + cell - 1) / cell;
    std::vector<uchar> on(size_t(gw) * gh, 0);
    for (int y = 0; y < m.height(); ++y) {
        const uchar *p = m.constScanLine(y);
        for (int x = 0; x < m.width(); ++x)
            if (p[x])
                on[size_t(y / cell) * gw + x / cell] = 1;
    }
    QVector<QRect> boxes;
    std::vector<int> stack;
    for (int start = 0; start < gw * gh; ++start) {
        if (on[start] != 1)
            continue;
        int x0 = gw, y0 = gh, x1 = -1, y1 = -1;
        stack.push_back(start);
        on[start] = 2;
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int cx = i % gw, cy = i / gw;
            x0 = std::min(x0, cx), y0 = std::min(y0, cy);
            x1 = std::max(x1, cx), y1 = std::max(y1, cy);
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = cx + dx, ny = cy + dy;
                    if (nx < 0 || ny < 0 || nx >= gw || ny >= gh)
                        continue;
                    const size_t n = size_t(ny) * gw + nx;
                    if (on[n] == 1) {
                        on[n] = 2;
                        stack.push_back(int(n));
                    }
                }
        }
        boxes << (QRect(QPoint(x0 * cell, y0 * cell), QPoint(x1 * cell + cell - 1,
                                                              y1 * cell + cell - 1))
                      & bounds);
    }

    // Patches that nearly touch go together, until none do.
    for (bool merged = true; merged;) {
        merged = false;
        for (int i = 0; i < boxes.size() && !merged; ++i)
            for (int j = i + 1; j < boxes.size() && !merged; ++j)
                if (boxes[i].adjusted(-kJoin, -kJoin, kJoin, kJoin).intersects(boxes[j])) {
                    boxes[i] = boxes[i].united(boxes[j]);
                    boxes.removeAt(j);
                    merged = true;
                }
    }

    // Each patch gets a square of surroundings: at least the model's own size,
    // so a small blemish is filled at full resolution, and otherwise half as
    // big again as the patch, so a large one still has something to copy.
    QVector<QRect> out;
    for (const QRect &box : std::as_const(boxes)) {
        const int need = std::max(side, int(std::ceil(std::max(box.width(), box.height()) * 1.5)));
        out << squareRound(box, need, bounds);
    }
    return out;
}

namespace {

/** Fill the holes of @a result inside @a r: the square cut out, scaled to fit
 *  512 keeping its shape, through the model, and the answer scaled back and
 *  laid over @a result where @a holes says. @a grow widens the model's hole
 *  by that many model pixels and softens the rim into what was there, which
 *  is right for an erased object's shadow; 0 lays the fill over the holes
 *  and nowhere else, which is right for a picture being added to. */
bool fillSquare(QImage &result, const QImage &holes, const QRect &r, const Filler &fill,
                int grow, QString *error)
{
    // Down (or up) to fit 512 keeping its shape; what is left of the square
    // is the picture's own edge pixels carried on, which the model sees as
    // known and leaves alone.
    const double scale = double(kSide) / std::max(r.width(), r.height());
    const int w = std::clamp(int(std::lround(r.width() * scale)), 1, kSide);
    const int h = std::clamp(int(std::lround(r.height() * scale)), 1, kSide);
    const QImage crop = result.copy(r).convertToFormat(QImage::Format_RGB888);
    const QImage small = crop.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage in(kSide, kSide, QImage::Format_RGB888);
    for (int y = 0; y < kSide; ++y) {
        const uchar *src = small.constScanLine(std::min(y, h - 1));
        uchar *dst = in.scanLine(y);
        std::copy(src, src + 3 * w, dst);
        for (int x = w; x < kSide; ++x)
            std::copy(src + 3 * (w - 1), src + 3 * w, dst + 3 * x);
    }
    QImage modelHoles(kSide, kSide, QImage::Format_Grayscale8);
    modelHoles.fill(0);
    {
        const QImage cut = holes.copy(r).scaled(w, h, Qt::IgnoreAspectRatio,
                                                Qt::SmoothTransformation);
        for (int y = 0; y < h; ++y) {
            const uchar *src = cut.constScanLine(y);
            uchar *dst = modelHoles.scanLine(y);
            for (int x = 0; x < w; ++x)
                dst[x] = src[x] ? 255 : 0;
        }
    }
    dilate(modelHoles, grow);

    QString why;
    const QImage filled = fill(in, modelHoles, &why);
    if (filled.isNull() || filled.size() != QSize(kSide, kSide)) {
        if (error)
            *error = why.isEmpty() ? QStringLiteral("The model gave nothing back.") : why;
        return false;
    }

    // Back to the square's own size, and laid over the picture where the
    // model was told to fill, softened at the rim so no seam shows.
    const QImage back = filled.copy(0, 0, w, h)
                            .scaled(r.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_RGB888);
    QImage weight = modelHoles.copy(0, 0, w, h)
                        .scaled(r.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    for (int y = 0; y < weight.height(); ++y) {
        uchar *p = weight.scanLine(y);
        const uchar *b = holes.constScanLine(r.top() + y) + r.left();
        for (int x = 0; x < weight.width(); ++x)
            p[x] = b[x] ? 255 : (grow > 0 ? p[x] : 0);
    }
    for (int y = 0; y < r.height(); ++y) {
        QRgb *dst = reinterpret_cast<QRgb *>(result.scanLine(r.top() + y)) + r.left();
        const uchar *src = back.constScanLine(y);
        const uchar *a = weight.constScanLine(y);
        for (int x = 0; x < r.width(); ++x) {
            const int k = a[x];
            if (!k)
                continue;
            const QRgb was = dst[x];
            const auto mix = [k](int from, int to) { return (from * (255 - k) + to * k) / 255; };
            dst[x] = qRgba(mix(qRed(was), src[3 * x]), mix(qGreen(was), src[3 * x + 1]),
                           mix(qBlue(was), src[3 * x + 2]), qAlpha(was));
        }
    }
    return true;
}

QImage failWith(QString *error, const QString &why)
{
    if (error)
        *error = why;
    return QImage();
}

} // namespace

QImage erase(const QImage &image, const QImage &mask, const Filler &fill,
             const std::function<bool(int, int)> &progress, QString *error)
{
    if (image.isNull() || mask.size() != image.size())
        return failWith(error, QStringLiteral("The brushwork does not match the picture."));

    const QImage holes = binary(mask);
    const QVector<QRect> squares = tiles(holes, kSide);
    if (squares.isEmpty())
        return failWith(error, QStringLiteral("Brush over what you want to remove first."));

    QImage result = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32
                                                                  : QImage::Format_RGB32);
    for (int n = 0; n < squares.size(); ++n) {
        if (progress && !progress(n, squares.size()))
            return failWith(error, QStringLiteral("Cancelled."));
        // A little more than was brushed, so an edge or a shadow the brush
        // only grazed goes too.
        if (!fillSquare(result, holes, squares.at(n), fill, 3, error))
            return QImage();
    }
    if (progress)
        progress(squares.size(), squares.size());
    if (error)
        error->clear();
    return result.convertToFormat(image.format());
}

// ------------------------------------------------------------ Magic Expand

QMargins marginsForShape(const QSize &size, double ratio, Qt::Alignment anchor)
{
    if (size.isEmpty() || ratio <= 0)
        return {};
    const double now = double(size.width()) / size.height();
    QMargins m;
    if (ratio > now * 1.001) {
        const int add = int(std::lround(size.height() * ratio)) - size.width();
        const Qt::Alignment h = anchor & Qt::AlignHorizontal_Mask;
        if (h == Qt::AlignLeft)
            m.setRight(add);
        else if (h == Qt::AlignRight)
            m.setLeft(add);
        else {
            m.setLeft(add / 2);
            m.setRight(add - add / 2);
        }
    } else if (ratio < now / 1.001) {
        const int add = int(std::lround(size.width() / ratio)) - size.height();
        const Qt::Alignment v = anchor & Qt::AlignVertical_Mask;
        if (v == Qt::AlignTop)
            m.setBottom(add);
        else if (v == Qt::AlignBottom)
            m.setTop(add);
        else {
            m.setTop(add / 2);
            m.setBottom(add - add / 2);
        }
    }
    return m;
}

QVector<ExpandTile> expandTiles(const QSize &grown, const QMargins &added, int side)
{
    QVector<ExpandTile> out;
    if (grown.isEmpty())
        return out;
    // Squares along each new strip, its outer edge flush with the picture's,
    // each twice as deep as the strip so the model has as much picture to
    // go on as it has to make up, and overlapping a quarter. Each keeps only
    // up to the middle of its overlap with the next: the model is at its
    // worst where the hole runs into a corner of the square, and the next
    // square does that part again with the first one's fill to go on.
    const auto along = [&](int depth, int length, int across, auto place) {
        if (depth <= 0)
            return;
        const int e = std::min(across, std::max(side, 2 * depth));
        const int len = std::min(length, e);
        const int n = len >= length ? 1 : 1 + int(std::ceil((length - len) / (0.75 * len)));
        const auto at = [&](int i) {
            return n == 1 ? 0 : int(std::lround(double(length - len) * i / (n - 1)));
        };
        const auto middle = [&](int i) {  // of the overlap between i and i + 1
            return i < 0 ? 0 : i + 1 < n ? (at(i + 1) + at(i) + len) / 2 : length;
        };
        for (int i = 0; i < n; ++i)
            out << ExpandTile{place(at(i), len, e),
                              place(middle(i - 1), middle(i) - middle(i - 1), e)};
    };
    const int W = grown.width(), H = grown.height();
    along(added.top(), W, H, [](int at, int len, int e) { return QRect(at, 0, len, e); });
    along(added.bottom(), W, H, [H](int at, int len, int e) { return QRect(at, H - e, len, e); });
    along(added.left(), H, W, [](int at, int len, int e) { return QRect(0, at, e, len); });
    along(added.right(), H, W, [W](int at, int len, int e) { return QRect(W - e, at, e, len); });
    return out;
}

QImage expand(const QImage &image, const QMargins &asked, const Filler &fill,
              const std::function<bool(int, int)> &progress, QString *error)
{
    if (image.isNull())
        return failWith(error, QStringLiteral("There is no picture to expand."));
    if (asked.left() < 0 || asked.top() < 0 || asked.right() < 0 || asked.bottom() < 0
        || asked.isNull())
        return failWith(error, QStringLiteral("Choose a side to grow, or a shape."));

    // Beyond each new strip, a band of pixels the model is told it knows:
    // the picture's own edge, mirrored, so that the strip lies between two
    // edges it can join rather than running out into nothing — far from
    // anything known, the model's colours drift toward grey. The band is cut
    // off at the end; only the strip is kept.
    const auto band = [](int m) { return m > 0 ? std::max(16, m / 4) : 0; };
    const QMargins added(asked.left() + band(asked.left()), asked.top() + band(asked.top()),
                         asked.right() + band(asked.right()),
                         asked.bottom() + band(asked.bottom()));
    const QSize grown(image.width() + added.left() + added.right(),
                      image.height() + added.top() + added.bottom());
    const QRect old(QPoint(added.left(), added.top()), image.size());

    // Where a pixel of the grown picture comes from along one axis: the
    // picture, the band (the picture's edge again, going inward as the band
    // goes outward), or -1 for the strip to be made up.
    const auto source = [](int u, int size, int before, int after) {
        if (u >= 0 && u < size)
            return u;
        if (u < 0)
            return -u <= before ? -1 : std::min(-u - before - 1, size - 1);
        const int t = u - size + 1;
        return t <= after ? -1 : std::max(size - 1 - (t - after - 1), 0);
    };
    const QImage src = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32
                                                                     : QImage::Format_RGB32);
    QImage result(grown, src.format());
    QImage holes(grown, QImage::Format_Grayscale8);
    for (int y = 0; y < grown.height(); ++y) {
        const int sy = source(y - old.top(), src.height(), asked.top(), asked.bottom());
        const QRgb *from = reinterpret_cast<const QRgb *>(
            src.constScanLine(sy < 0 ? std::clamp(y - old.top(), 0, src.height() - 1) : sy));
        QRgb *to = reinterpret_cast<QRgb *>(result.scanLine(y));
        uchar *hole = holes.scanLine(y);
        for (int x = 0; x < grown.width(); ++x) {
            const int sx = source(x - old.left(), src.width(), asked.left(), asked.right());
            to[x] = from[sx < 0 ? std::clamp(x - old.left(), 0, src.width() - 1) : sx];
            hole[x] = sx < 0 || sy < 0 ? 255 : 0;
        }
    }

    const QVector<ExpandTile> squares = expandTiles(grown, added, kSide);
    for (int n = 0; n < squares.size(); ++n) {
        if (progress && !progress(n, squares.size()))
            return failWith(error, QStringLiteral("Cancelled."));
        const ExpandTile &t = squares.at(n);
        // A square along one strip can find its part of another strip
        // already filled, by the square that ran along that one; the model
        // is not asked to fill nothing.
        bool any = false;
        for (int y = t.square.top(); y <= t.square.bottom() && !any; ++y) {
            const uchar *h = holes.constScanLine(y) + t.square.left();
            any = std::any_of(h, h + t.square.width(), [](uchar v) { return v != 0; });
        }
        if (any && !fillSquare(result, holes, t.square, fill, 0, error))
            return QImage();
        // What is kept is picture now: the next square along sees it and
        // carries on from it.
        for (int y = t.keep.top(); y <= t.keep.bottom(); ++y)
            std::fill_n(holes.scanLine(y) + t.keep.left(), t.keep.width(), uchar(0));
    }
    if (progress)
        progress(squares.size(), squares.size());
    if (error)
        error->clear();
    // The same pixels to the inch, so the picture's old part comes out the
    // same size as it was.
    result.setDotsPerMeterX(image.dotsPerMeterX());
    result.setDotsPerMeterY(image.dotsPerMeterY());
    return result
        .copy(added.left() - asked.left(), added.top() - asked.top(),
              image.width() + asked.left() + asked.right(),
              image.height() + asked.top() + asked.bottom())
        .convertToFormat(image.format());
}

// ------------------------------------------------------------------- Engine

struct Engine::Private
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::Session> session;
    // Made in load(), never before: even an empty Ort object releases
    // through the API, which is not there until the library is opened.
    std::unique_ptr<Ort::RunOptions> run;
    std::string input, holes, output;
#endif
};

Engine::Engine()
    : d(std::make_unique<Private>())
{
}

Engine::~Engine() = default;

bool Engine::isLoaded() const
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    return d->session != nullptr;
#else
    return false;
#endif
}

bool Engine::load(const QString &path, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!runtime(error))
        return false;
    try {
        d->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR, "pagedesigner");
        Ort::SessionOptions options;
        // Half the cores, at most four: this is a desktop someone is using,
        // and past four the model gains little (JAN-1090's measurements).
        options.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount() / 2, 1, 4));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const QByteArray file = QFile::encodeName(path);
        d->session = std::make_unique<Ort::Session>(*d->env, file.constData(), options);
        if (d->session->GetInputCount() != 2 || d->session->GetOutputCount() < 1)
            throw Ort::Exception("the file is not the inpainting model", ORT_INVALID_GRAPH);
        Ort::AllocatorWithDefaultOptions allocator;
        d->input = d->session->GetInputNameAllocated(0, allocator).get();
        d->holes = d->session->GetInputNameAllocated(1, allocator).get();
        d->output = d->session->GetOutputNameAllocated(0, allocator).get();
        d->run = std::make_unique<Ort::RunOptions>();
        return true;
    } catch (const Ort::Exception &e) {
        d->session.reset();
        d->run.reset();
        if (error)
            *error = QStringLiteral("Could not load the model: %1").arg(QString::fromUtf8(e.what()));
        return false;
    }
#else
    Q_UNUSED(path);
    return isSupported(error);
#endif
}

void Engine::cancel()
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (d->run)
        d->run->SetTerminate();
#endif
}

QImage Engine::fill(const QImage &image, const QImage &holes, QString *error)
{
#ifdef PAGEDESIGNER_HAVE_ONNXRUNTIME
    if (!d->session) {
        if (error)
            *error = QStringLiteral("The model is not loaded.");
        return {};
    }
    const QImage rgb = image.convertToFormat(QImage::Format_RGB888);
    const QImage gray = holes.convertToFormat(QImage::Format_Grayscale8);
    if (rgb.size() != QSize(kSide, kSide) || gray.size() != rgb.size()) {
        if (error)
            *error = QStringLiteral("The model takes 512-pixel squares.");
        return {};
    }
    // LaMa takes the picture as three planes of 0…1 and the holes as one
    // plane of 0 or 1, and gives back three planes of 0…255.
    constexpr int plane = kSide * kSide;
    std::vector<float> pixels(3 * plane), mask(plane);
    for (int y = 0; y < kSide; ++y) {
        const uchar *p = rgb.constScanLine(y);
        const uchar *q = gray.constScanLine(y);
        for (int x = 0; x < kSide; ++x) {
            const int i = y * kSide + x;
            const bool hole = q[x] > 127;
            mask[i] = hole ? 1.f : 0.f;
            for (int c = 0; c < 3; ++c)
                pixels[c * plane + i] = hole ? 0.f : p[3 * x + c] / 255.f;
        }
    }
    try {
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        const int64_t pictureShape[] = {1, 3, kSide, kSide};
        const int64_t maskShape[] = {1, 1, kSide, kSide};
        Ort::Value inputs[] = {
            Ort::Value::CreateTensor<float>(memory, pixels.data(), pixels.size(), pictureShape, 4),
            Ort::Value::CreateTensor<float>(memory, mask.data(), mask.size(), maskShape, 4)};
        const char *inputNames[] = {d->input.c_str(), d->holes.c_str()};
        const char *outputNames[] = {d->output.c_str()};
        d->run->UnsetTerminate();
        auto outputs = d->session->Run(*d->run, inputNames, inputs, 2, outputNames, 1);
        const float *out = outputs.front().GetTensorData<float>();
        // The port's output is 0…255; a model that answers 0…1 is scaled up.
        float top = 0;
        for (int i = 0; i < 3 * plane; i += 97)
            top = std::max(top, out[i]);
        const float k = top <= 1.5f ? 255.f : 1.f;
        QImage result(kSide, kSide, QImage::Format_RGB888);
        for (int y = 0; y < kSide; ++y) {
            uchar *p = result.scanLine(y);
            for (int x = 0; x < kSide; ++x)
                for (int c = 0; c < 3; ++c)
                    p[3 * x + c] = uchar(std::clamp(out[c * plane + y * kSide + x] * k + 0.5f,
                                                    0.f, 255.f));
        }
        return result;
    } catch (const Ort::Exception &e) {
        if (error)
            *error = e.GetOrtErrorCode() == ORT_FAIL
                    && QString::fromUtf8(e.what()).contains(QLatin1String("terminate"),
                                                            Qt::CaseInsensitive)
                ? QStringLiteral("Cancelled.")
                : QStringLiteral("The model failed: %1").arg(QString::fromUtf8(e.what()));
        return {};
    }
#else
    Q_UNUSED(image);
    Q_UNUSED(holes);
    isSupported(error);
    return {};
#endif
}

} // namespace Pic::Inpaint

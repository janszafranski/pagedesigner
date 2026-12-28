#include "FloodFill.h"

#include <QVector>

#include <utility>

namespace Pic {

namespace {

/** The largest sum of squared channel differences that still matches at
 *  @a tolerancePercent — Pinta's curve, see the header. */
/** Pinta's tolerance in levels: t²·256, t being the tolerance as a fraction. */
int toleranceLevels(double tolerancePercent)
{
    const double t = qBound(0.0, tolerancePercent, 100.0) / 100.0;
    return int(t * t * 256.0);
}

qint64 threshold(double tolerancePercent)
{
    const qint64 tol = toleranceLevels(tolerancePercent);
    return tol * tol * 4;
}

qint64 distance(QRgb a, QRgb b)
{
    // Ported from PhotoCraft, `crates/algo/src/selection.rs`,
    // `region_levels_by_rule` (`MatchRule::Bucket`): "hidden colour does not
    // split a transparent region". Two alpha-0 pixels are the same nothing.
    if (qAlpha(a) == 0 && qAlpha(b) == 0)
        return 0;
    const qint64 r = qRed(a) - qRed(b);
    const qint64 g = qGreen(a) - qGreen(b);
    const qint64 bl = qBlue(a) - qBlue(b);
    const qint64 al = qAlpha(a) - qAlpha(b);
    return r * r + g * g + bl * bl + al * al;
}

/** How many levels past the tolerance the anti-aliased fringe fades over,
 *  from full to nothing — PhotoCraft's `FRINGE_LEVELS`, which it measured in
 *  the reference application. */
constexpr double kFringeLevels = 216.0;

/** The coverage (0 … 1) of a fringe pixel @a p, one just outside the region
 *  filled from @a target with tolerance @a tol levels.
 *
 *  Ported from PhotoCraft, `crates/algo/src/selection.rs`, `fringe_coverage`
 *  (and the fringe step of `region_levels_by_rule`): `1 − over/216` for a
 *  pixel whose largest channel difference is `over` levels past the
 *  tolerance, scaled by the lower of the two opacities, so a transparent
 *  neighbour of a visible region gets none. When @a target is itself
 *  transparent, `bucket_find` and `rim_ring` in `crates/algo/src/paint.rs`
 *  instead fill each such pixel at `1 − α`, its own transparency: a soft rim
 *  round a hole rises partly and opaque art beside it stays as it is. */
double fringeCoverage(QRgb p, QRgb target, int tol)
{
    if (qAlpha(target) == 0)
        return 1.0 - qAlpha(p) / 255.0;
    const int over = qMax(qMax(qAbs(qRed(p) - qRed(target)), qAbs(qGreen(p) - qGreen(target))),
                          qAbs(qBlue(p) - qBlue(target)))
        - tol;
    const double k = qBound(0.0, 1.0 - qMax(0, over) / kFringeLevels, 1.0);
    return k * qMin(qAlpha(p), qAlpha(target)) / 255.0;
}

/** @a paint laid over @a under at @a coverage (0 … 1), straight alpha,
 *  source-over. Ported from PhotoCraft, `crates/algo/src/paint.rs`,
 *  `fill_region`: a Normal fill at strength `opacity × coverage`. */
QRgb blendOver(QRgb under, QRgb paint, double coverage)
{
    const double sa = qAlpha(paint) / 255.0 * coverage;
    const double da = qAlpha(under) / 255.0;
    const double oa = sa + da * (1.0 - sa);
    if (oa <= 0.0)
        return under;
    const auto mix = [&](int s, int d) {
        return qBound(0, qRound((s * sa + d * da * (1.0 - sa)) / oa), 255);
    };
    return qRgba(mix(qRed(paint), qRed(under)), mix(qGreen(paint), qGreen(under)),
                 mix(qBlue(paint), qBlue(under)), qBound(0, qRound(oa * 255.0), 255));
}

/** Mark in @a done (w × h, all 0) the pixels of the region round @a seed
 *  that pass @a similar(x, y): the 4-connected region when @a contiguous,
 *  every such pixel in the picture when not. Returns the box round them,
 *  empty when there are none. The one walk floodFill() and wandMask() share.
 *
 *  A scanline fill (Krita's `KisScanlineFill` is one; so is PhotoCraft's
 *  span fill in `region_levels_by_rule`): a run of matching pixels along a
 *  row is taken at once, and the rows either side of it are searched for
 *  runs to continue into. */
template <typename Similar>
QRect findRegion(int w, int h, const QPoint &seed, bool contiguous, QVector<uchar> &done,
                 Similar similar)
{
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    const auto take = [&](int y, int left, int right) {
        bx0 = qMin(bx0, left);
        bx1 = qMax(bx1, right);
        by0 = qMin(by0, y);
        by1 = qMax(by1, y);
    };
    if (!contiguous) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (!similar(x, y))
                    continue;
                done[qsizetype(y) * w + x] = 1;
                take(y, x, x);
            }
        }
        return bx1 < 0 ? QRect() : QRect(QPoint(bx0, by0), QPoint(bx1, by1));
    }
    const auto matches = [&](int x, int y) {
        return !done[qsizetype(y) * w + x] && similar(x, y);
    };
    QVector<QPoint> stack{seed};
    while (!stack.isEmpty()) {
        const QPoint p = stack.takeLast();
        if (!matches(p.x(), p.y()))
            continue;
        // The run through p, as far as it goes either way along the row.
        int left = p.x();
        int right = p.x();
        while (left > 0 && matches(left - 1, p.y()))
            --left;
        while (right < w - 1 && matches(right + 1, p.y()))
            ++right;
        take(p.y(), left, right);
        for (int x = left; x <= right; ++x)
            done[qsizetype(p.y()) * w + x] = 1;
        // One seed per run of matching pixels in the rows either side, not
        // one per pixel: that is what keeps the stack to the region's
        // outline rather than its area.
        for (const int y : {p.y() - 1, p.y() + 1}) {
            if (y < 0 || y >= h)
                continue;
            bool inRun = false;
            for (int x = left; x <= right; ++x) {
                const bool m = matches(x, y);
                if (m && !inRun)
                    stack.append(QPoint(x, y));
                inRun = m;
            }
        }
    }
    return bx1 < 0 ? QRect() : QRect(QPoint(bx0, by0), QPoint(bx1, by1));
}

/** True when one of the eight neighbours of (@a x, @a y) is marked in
 *  @a done. Ported from PhotoCraft, `crates/algo/src/selection.rs`,
 *  `touches_region`. */
bool touchesRegion(int x, int y, int w, int h, const QVector<uchar> &done)
{
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = x + dx, ny = y + dy;
            if ((dx || dy) && nx >= 0 && ny >= 0 && nx < w && ny < h
                && done[qsizetype(ny) * w + nx])
                return true;
        }
    return false;
}

/** How far apart two colours are for the Magic Wand, in levels (0 … 255).
 *
 *  Ported from PhotoCraft, `crates/algo/src/selection.rs`,
 *  `ColorDistance::rgb_levels` (`HalvedPairsVisible`, the one
 *  `crates/engine-core/src/cmd/selection_cmds.rs` `wand_distance` picks for
 *  an 8-bit RGB picture): the largest channel difference, or twice the
 *  largest change in a halved channel pair ⌊(R − G) / 2⌋, ⌊(G − B) / 2⌋,
 *  ⌊(B − R) / 2⌋, whichever is larger — so a change of hue counts more
 *  than the same change of brightness. Between a visible colour and a fully
 *  transparent one it is the largest channel difference alone. */
int wandDistance(QRgb p, QRgb seed)
{
    const int pc[3] = {qRed(p), qGreen(p), qBlue(p)};
    const int sc[3] = {qRed(seed), qGreen(seed), qBlue(seed)};
    int largest = 0;
    for (int c = 0; c < 3; ++c)
        largest = qMax(largest, qAbs(pc[c] - sc[c]));
    if (qAlpha(p) == 0 || qAlpha(seed) == 0)
        return largest;
    // Halves round towards minus infinity, as in the reference.
    const auto half = [](const int *c, int i, int j) {
        const int d = c[i] - c[j];
        return d >= 0 ? d / 2 : -((-d + 1) / 2);
    };
    int pair = 0;
    for (const auto &[i, j] : {std::pair{0, 1}, std::pair{1, 2}, std::pair{2, 0}})
        pair = qMax(pair, qAbs(half(pc, i, j) - half(sc, i, j)));
    return qMax(largest, 2 * pair);
}

/** The Magic Wand's Sample Size reference colour: the average of the @a size
 *  by @a size square round @a at, clipped to @a image, weighted by alpha so
 *  that transparent pixels do not pull it, with the clicked pixel's own
 *  alpha. Ported from PhotoCraft,
 *  `crates/engine-core/src/cmd/selection_cmds.rs`, `wand_average` (and
 *  `sample_cmds.rs`, `sample_rect`, for the square). The clicked pixel itself
 *  for a Point Sample or a square with nothing visible in it. */
QRgb wandReference(const QImage &image, const QPoint &at, int size)
{
    const QRgb seed = image.pixel(at);
    if (size <= 1)
        return seed;
    const int r = size / 2;
    const QRect square = QRect(at.x() - r, at.y() - r, 2 * r + 1, 2 * r + 1) & image.rect();
    quint64 sum[3] = {0, 0, 0};
    quint64 weight = 0;
    for (int y = square.top(); y <= square.bottom(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = square.left(); x <= square.right(); ++x) {
            const quint64 a = qAlpha(line[x]);
            sum[0] += quint64(qRed(line[x])) * a;
            sum[1] += quint64(qGreen(line[x])) * a;
            sum[2] += quint64(qBlue(line[x])) * a;
            weight += a;
        }
    }
    if (weight == 0)
        return seed;
    const auto mean = [&](int c) { return int(qMin<quint64>((sum[c] + weight / 2) / weight, 255)); };
    return qRgba(mean(0), mean(1), mean(2), qAlpha(seed));
}

} // namespace

bool coloursMatch(const QColor &a, const QColor &b, double tolerancePercent)
{
    return distance(a.rgba(), b.rgba()) <= threshold(tolerancePercent);
}

int floodFill(QImage &image, const QPoint &seed, const QColor &colour, double tolerancePercent,
              bool contiguous, const QImage *mask, bool antiAlias)
{
    if (image.isNull() || !image.rect().contains(seed))
        return 0;
    if (mask && mask->size() != image.size())
        return 0;
    const QImage inside = mask ? mask->convertToFormat(QImage::Format_Grayscale8) : QImage();
    const auto selected = [&inside](int x, int y) {
        return inside.isNull() || inside.constScanLine(y)[x] >= 128;
    };
    if (!selected(seed.x(), seed.y()))
        return 0;
    // Straight, not premultiplied, so that a half-transparent pixel is
    // compared by its colour and not by its colour darkened by its alpha.
    if (image.format() != QImage::Format_ARGB32)
        image = image.convertToFormat(QImage::Format_ARGB32);

    const int w = image.width();
    const int h = image.height();
    const QRgb target = image.pixel(seed);
    const QRgb paint = colour.rgba();
    const qint64 limit = threshold(tolerancePercent);
    const auto row = [&image](int y) { return reinterpret_cast<QRgb *>(image.scanLine(y)); };

    // Which pixels have been taken, rather than "is it the paint colour yet":
    // the paint colour may itself be within the tolerance of the target, and
    // a fill that tested the image would then walk back over its own work for
    // ever. The anti-aliased fringe below is found from it too.
    QVector<uchar> done(qsizetype(w) * h, 0);
    const QRect box = findRegion(w, h, seed, contiguous, done, [&](int x, int y) {
        return selected(x, y) && distance(row(y)[x], target) <= limit;
    });
    const int bx0 = box.left(), by0 = box.top(), bx1 = box.right(), by1 = box.bottom();

    int changed = 0;
    for (int y = by0; y <= by1; ++y) {
        QRgb *line = row(y);
        for (int x = bx0; x <= bx1; ++x) {
            if (done[qsizetype(y) * w + x] && line[x] != paint) {
                line[x] = paint;
                ++changed;
            }
        }
    }

    if (!antiAlias || box.isEmpty())
        return changed;
    // The fringe, ported from PhotoCraft (MIT): the one-pixel pad and
    // `touches_region` test at the end of `region_levels_by_rule` in
    // `crates/algo/src/selection.rs`, and `rim_ring` in
    // `crates/algo/src/paint.rs` for a transparent seed. Every pixel not taken
    // that touches a taken one, diagonals included. Each reads only its own
    // colour and the marks, so it can be painted where it stands.
    const int tol = toleranceLevels(tolerancePercent);
    for (int y = qMax(0, by0 - 1); y <= qMin(h - 1, by1 + 1); ++y) {
        QRgb *line = row(y);
        for (int x = qMax(0, bx0 - 1); x <= qMin(w - 1, bx1 + 1); ++x) {
            if (done[qsizetype(y) * w + x])
                continue;
            // A soft selection edge softens the fringe with it, as
            // `fill_region`'s strength is opacity × selection coverage.
            const double inMask = inside.isNull() ? 1.0 : inside.constScanLine(y)[x] / 255.0;
            if (inMask <= 0.0)
                continue;
            if (!touchesRegion(x, y, w, h, done))
                continue;
            const double k = fringeCoverage(line[x], target, tol) * inMask;
            if (k <= 0.0)
                continue;
            const QRgb blended = blendOver(line[x], paint, k);
            if (blended != line[x]) {
                line[x] = blended;
                ++changed;
            }
        }
    }
    return changed;
}

QImage wandMask(const QImage &picture, const QPoint &seed, int tolerance, bool contiguous,
                bool antiAlias, int sampleSize, const QImage *within)
{
    if (picture.isNull() || !picture.rect().contains(seed))
        return {};
    if (within && within->size() != picture.size())
        return {};
    // Straight alpha, as floodFill() compares it.
    const QImage image = picture.convertToFormat(QImage::Format_ARGB32);
    const int w = image.width();
    const int h = image.height();
    const auto pixel = [&image](int x, int y) {
        return reinterpret_cast<const QRgb *>(image.constScanLine(y))[x];
    };
    // Subtract and Intersect grow the region only through the selection
    // there is (PhotoCraft `magic_wand`, #11779); Contiguous off ignores it.
    const QImage inside = within && contiguous
        ? within->convertToFormat(QImage::Format_Grayscale8) : QImage();
    const auto in = [&inside](int x, int y) {
        return inside.isNull() || inside.constScanLine(y)[x] >= 128;
    };
    if (!in(seed.x(), seed.y()))
        return {};

    // Ported from PhotoCraft, `crates/algo/src/selection.rs`,
    // `region_levels_by_rule` with `MatchRule::WandAnyOpacity` and
    // `wand_max_diff` (`WandBound::AtMost`): a picture is a layer's own
    // pixels, so opacity plays no part beyond visible or not. A visible seed
    // takes every visible pixel within Tolerance of its colour; a transparent
    // one takes only transparent pixels, whatever colour they hide.
    const QRgb target = wandReference(image, seed, sampleSize);
    const int tol = qMax(0, tolerance);
    const auto similar = [&](QRgb p) {
        const bool clear = qAlpha(target) == 0;
        return clear == (qAlpha(p) == 0) && (clear || wandDistance(p, target) <= tol);
    };
    // The clicked pixel must itself be within Tolerance of a sampled average,
    // or the click starts no region.
    if (!similar(pixel(seed.x(), seed.y())))
        return {};
    QVector<uchar> done(qsizetype(w) * h, 0);
    const QRect box = findRegion(w, h, seed, contiguous, done, [&](int x, int y) {
        return in(x, y) && similar(pixel(x, y));
    });
    if (box.isEmpty())
        return {};

    QImage mask(image.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    const QRect padded = antiAlias ? box.adjusted(-1, -1, 1, 1) & image.rect() : box;
    for (int y = padded.top(); y <= padded.bottom(); ++y) {
        uchar *out = mask.scanLine(y);
        for (int x = padded.left(); x <= padded.right(); ++x) {
            if (done[qsizetype(y) * w + x]) {
                out[x] = 255;
                continue;
            }
            // The fringe, as `region_levels_by_rule` pads it: a pixel just
            // outside the region is selected partly, by how far its colour is
            // past the tolerance (`fringe_coverage`), and not at all when it
            // or the seed is transparent (`fringe_alpha` with any_opacity).
            if (!antiAlias || !touchesRegion(x, y, w, h, done))
                continue;
            const QRgb p = pixel(x, y);
            if (qAlpha(p) == 0 || qAlpha(target) == 0)
                continue;
            const double over = qMax(0, wandDistance(p, target) - tol);
            out[x] = uchar(qRound(qBound(0.0, 1.0 - over / kFringeLevels, 1.0) * 255.0));
        }
    }
    return mask;
}

} // namespace Pic

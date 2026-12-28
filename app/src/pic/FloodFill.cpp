#include "FloodFill.h"

#include <QVector>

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
    // The box round what was taken, so the fringe pass looks only there.
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    const auto take = [&](int y, int left, int right) {
        bx0 = qMin(bx0, left);
        bx1 = qMax(bx1, right);
        by0 = qMin(by0, y);
        by1 = qMax(by1, y);
    };

    int changed = 0;
    if (!contiguous) {
        for (int y = 0; y < h; ++y) {
            QRgb *line = row(y);
            for (int x = 0; x < w; ++x) {
                if (!selected(x, y) || distance(line[x], target) > limit)
                    continue;
                done[qsizetype(y) * w + x] = 1;
                take(y, x, x);
                if (line[x] != paint) {
                    line[x] = paint;
                    ++changed;
                }
            }
        }
    }
    const auto matches = [&](int x, int y) {
        return !done[qsizetype(y) * w + x] && selected(x, y)
            && distance(row(y)[x], target) <= limit;
    };

    QVector<QPoint> stack;
    if (contiguous)
        stack.append(seed);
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
        QRgb *line = row(p.y());
        for (int x = left; x <= right; ++x) {
            done[qsizetype(p.y()) * w + x] = 1;
            if (line[x] != paint) {
                line[x] = paint;
                ++changed;
            }
        }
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

    if (!antiAlias || bx1 < 0)
        return changed;
    // The fringe, ported from PhotoCraft (MIT): the one-pixel pad and
    // `touches_region` test at the end of `region_levels_by_rule` in
    // `crates/algo/src/selection.rs`, and `rim_ring` in
    // `crates/algo/src/paint.rs` for a transparent seed. Every pixel not taken
    // that touches a taken one, diagonals included. Each reads only its own
    // colour and the marks, so it can be painted where it stands.
    const int tol = toleranceLevels(tolerancePercent);
    const auto taken = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h && done[qsizetype(y) * w + x];
    };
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
            bool touches = false;
            for (int dy = -1; dy <= 1 && !touches; ++dy)
                for (int dx = -1; dx <= 1 && !touches; ++dx)
                    touches = (dx || dy) && taken(x + dx, y + dy);
            if (!touches)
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

} // namespace Pic

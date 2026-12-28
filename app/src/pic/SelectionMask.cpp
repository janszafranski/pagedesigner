#include "SelectionMask.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// Ported from PhotoCraft (`storytold/photocraft` @ `0214f0e`, MIT; see
// docs/THIRD-PARTY.md, *Ported code*). PhotoCraft runs these over tiles in
// parallel; here each runs once over the selection's bounds and the margin it
// can reach, which is the same answer, because outside that window the mask
// is 0 before and after.

namespace Pic {

namespace {

QImage blankLike(const QImage &mask)
{
    QImage out(mask.size(), QImage::Format_Grayscale8);
    out.fill(0);
    return out;
}

/** A window of a mask as its own row-major buffer. */
template <typename T>
struct Plane {
    QRect at;  // where it sits in the mask; may reach past it
    std::vector<T> v;
    int w() const { return at.width(); }
    int h() const { return at.height(); }
};

/** @a mask over @a window, 0 where the window is beyond the mask. */
template <typename T>
Plane<T> readPlane(const QImage &mask, const QRect &window, double scale)
{
    Plane<T> p{window, std::vector<T>(size_t(window.width()) * window.height(), T(0))};
    const QRect inside = window.intersected(mask.rect());
    for (int y = inside.top(); y <= inside.bottom(); ++y) {
        const uchar *src = mask.constScanLine(y);
        T *dst = p.v.data() + size_t(y - window.top()) * window.width() - window.left();
        for (int x = inside.left(); x <= inside.right(); ++x)
            dst[x] = T(src[x] * scale);
    }
    return p;
}

uchar level(float v)
{
    // PhotoCraft's `coverage8`: clamped and rounded as GRAY8 stores it.
    return uchar(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

/** @a p written into a blank mask the size of @a like. */
QImage writePlane(const QImage &like, const Plane<uchar> &p)
{
    QImage out = blankLike(like);
    const QRect inside = p.at.intersected(out.rect());
    for (int y = inside.top(); y <= inside.bottom(); ++y) {
        const uchar *src = p.v.data() + size_t(y - p.at.top()) * p.w() - p.at.left();
        std::copy(src + inside.left(), src + inside.right() + 1, out.scanLine(y) + inside.left());
    }
    return out;
}

QImage writePlane(const QImage &like, const Plane<float> &p)
{
    Plane<uchar> q{p.at, std::vector<uchar>(p.v.size())};
    std::transform(p.v.begin(), p.v.end(), q.v.begin(), level);
    return writePlane(like, q);
}

QRect grownIn(const QRect &r, int by, const QSize &size)
{
    return r.adjusted(-by, -by, by, by).intersected(QRect(QPoint(0, 0), size));
}

// ---------------------------------------------------------- morphology ---

/** Running max (@a grow) or min over a window of @a r each side, along
 *  @a n samples @a stride apart; samples beyond the ends do not count.
 *  PhotoCraft `crates/algo/src/matting.rs`, `running_extreme` (there van
 *  Herk / Gil–Werman, here a monotonic queue: the same answer). */
void runExtreme(const uchar *src, uchar *dst, int n, int stride, int r, bool grow,
                std::vector<int> &queue)
{
    queue.resize(size_t(n));
    int head = 0, tail = 0, next = 0;
    const auto worse = [grow](uchar kept, uchar incoming) {
        return grow ? kept <= incoming : kept >= incoming;
    };
    for (int i = 0; i < n; ++i) {
        for (; next < n && next <= i + r; ++next) {
            while (tail > head && worse(src[queue[tail - 1] * stride], src[next * stride]))
                --tail;
            queue[tail++] = next;
        }
        while (queue[head] < i - r)
            ++head;
        dst[i * stride] = src[queue[head] * stride];
    }
}

/** The square of radius @a r, rows then columns. PhotoCraft `max_square`. */
void squareExtreme(Plane<uchar> &p, int r, bool grow)
{
    if (r <= 0)
        return;
    const int w = p.w(), h = p.h();
    std::vector<uchar> tmp(p.v.size());
    std::vector<int> queue;
    for (int y = 0; y < h; ++y)
        runExtreme(p.v.data() + size_t(y) * w, tmp.data() + size_t(y) * w, w, 1, r, grow, queue);
    for (int x = 0; x < w; ++x)
        runExtreme(tmp.data() + x, p.v.data() + x, h, w, r, grow, queue);
}

/** Each pixel against the four @a k away along the axes, edge-clipped.
 *  PhotoCraft `crates/algo/src/matting/morphology.rs`, `cross`. */
void cross(Plane<uchar> &p, int k, bool grow)
{
    const int w = p.w(), h = p.h();
    const std::vector<uchar> src = p.v;
    const auto pick = [grow](uchar a, uchar b) { return grow ? std::max(a, b) : std::min(a, b); };
    for (int y = 0; y < h; ++y) {
        const uchar *row = src.data() + size_t(y) * w;
        uchar *out = p.v.data() + size_t(y) * w;
        for (int x = 0; x < w; ++x) {
            uchar v = row[x];
            if (x >= k)
                v = pick(v, row[x - k]);
            if (x + k < w)
                v = pick(v, row[x + k]);
            if (y >= k)
                v = pick(v, src[size_t(y - k) * w + x]);
            if (y + k < h)
                v = pick(v, src[size_t(y + k) * w + x]);
            out[x] = v;
        }
    }
}

/** The octagon |dx| ≤ r, |dy| ≤ r, |dx| + |dy| ≤ r + ⌊r/2⌋: a square of
 *  ⌈r/2⌉ and then a diamond of ⌊r/2⌋, the diamond built by doubling.
 *  Ported from PhotoCraft `crates/algo/src/matting/morphology.rs`, `dense`. */
void morph(Plane<uchar> &p, int r, bool grow)
{
    if (r <= 0)
        return;
    const int square = std::min(r / 2 + r % 2, std::max(p.w(), p.h()) - 1);
    const int diamond = std::min(r / 2, p.w() + p.h() - 2);
    squareExtreme(p, square, grow);
    int built = 0;
    for (int bit = 30; bit >= 0; --bit) {
        if (built > 0) {
            cross(p, built, grow);
            built *= 2;
        }
        if ((diamond >> bit) & 1) {
            cross(p, 1, grow);
            built += 1;
        }
    }
}

// -------------------------------------------------- distance transform ---

/** Felzenszwalb and Huttenlocher's squared distance along one line,
 *  @a f in, @a d out, @a n samples @a stride apart. */
void edt1(const float *f, float *d, int n, int stride, std::vector<int> &v, std::vector<float> &z)
{
    const float inf = std::numeric_limits<float>::infinity();
    v.resize(size_t(n));
    z.resize(size_t(n) + 1);
    int k = -1;
    for (int q = 0; q < n; ++q) {
        const float fq = f[q * stride];
        if (fq == inf)
            continue;
        float s = 0;
        while (k >= 0) {
            const int p = v[k];
            s = ((fq + float(q) * q) - (f[p * stride] + float(p) * p)) / (2.0f * (q - p));
            if (s > z[k])
                break;
            --k;
        }
        ++k;
        v[k] = q;
        z[k] = k == 0 ? -inf : s;
        z[k + 1] = inf;
    }
    if (k < 0) {
        for (int q = 0; q < n; ++q)
            d[q * stride] = inf;
        return;
    }
    int j = 0;
    for (int q = 0; q < n; ++q) {
        while (z[j + 1] < q)
            ++j;
        const float dq = float(q - v[j]);
        d[q * stride] = dq * dq + f[v[j] * stride];
    }
}

/** The distance, pixel centre to pixel centre, from each pixel to the
 *  nearest seed. PhotoCraft `crates/algo/src/selection/distance.rs`, `edt`. */
std::vector<float> distanceTo(const std::vector<bool> &seeds, int w, int h)
{
    const float inf = std::numeric_limits<float>::infinity();
    std::vector<float> f(seeds.size()), g(seeds.size());
    for (size_t i = 0; i < seeds.size(); ++i)
        f[i] = seeds[i] ? 0.0f : inf;
    std::vector<int> v;
    std::vector<float> z;
    for (int x = 0; x < w; ++x)
        edt1(f.data() + x, g.data() + x, h, w, v, z);
    for (int y = 0; y < h; ++y)
        edt1(g.data() + size_t(y) * w, f.data() + size_t(y) * w, w, 1, v, z);
    for (float &d : f)
        d = std::sqrt(d);
    return f;
}

// ------------------------------------------------------------- blurring ---

/** Along a line of @a n samples @a stride apart, @a kernel's taps over the
 *  line with zeros beyond its ends. */
void convolve(const float *src, float *dst, int n, int stride, const std::vector<float> &kernel)
{
    const int r = int(kernel.size() / 2);
    for (int i = 0; i < n; ++i) {
        const int from = std::max(0, i - r), to = std::min(n - 1, i + r);
        float sum = 0;
        for (int j = from; j <= to; ++j)
            sum += src[j * stride] * kernel[size_t(j - i + r)];
        dst[i * stride] = sum;
    }
}

/** A box of @a r each side, zeros beyond the ends, by a running sum. */
void boxLine(const float *src, float *dst, int n, int stride, int r)
{
    const float norm = 1.0f / float(2 * r + 1);
    double sum = 0;
    for (int j = 0; j <= std::min(n - 1, r); ++j)
        sum += src[j * stride];
    for (int i = 0; i < n; ++i) {
        dst[i * stride] = float(sum) * norm;
        if (i + r + 1 < n)
            sum += src[(i + r + 1) * stride];
        if (i - r >= 0)
            sum -= src[(i - r) * stride];
    }
}

/** The radii of three boxes whose run approximates a Gaussian of @a sigma
 *  (Kovesi, "Fast almost-Gaussian filtering", 2010). */
std::vector<int> gaussBoxes(double sigma)
{
    const int n = 3;
    int wl = int(std::floor(std::sqrt(12.0 * sigma * sigma / n + 1.0)));
    if (wl % 2 == 0)
        --wl;
    const int wu = wl + 2;
    const int m = int(std::round((12.0 * sigma * sigma - n * wl * wl - 4.0 * n * wl - 3.0 * n)
                                 / (-4.0 * wl - 4.0)));
    std::vector<int> radii;
    for (int i = 0; i < n; ++i)
        radii.push_back(((i < m ? wl : wu) - 1) / 2);
    return radii;
}

/** Past this σ the feather is three box blurs, not the sampled Gaussian:
 *  the same curve within a level or two, at a cost that does not grow. */
constexpr double kDirectSigma = 12.0;

} // namespace

/** The outline of the pixels of @a mask that are at least half selected, in
 *  pixel coordinates: closed loops along the pixel edges, each running with
 *  the selected pixels on its right, so a hole runs the other way round and
 *  the winding fill leaves it out. One point per corner, not per pixel.
 *
 *  An outline and not one rectangle per run: QPainterPath::simplified(),
 *  which the Lasso's areas go through, took 12 s to merge the rectangles of
 *  a noisy six-megapixel photograph with Contiguous off, and the ants drawn
 *  round unmerged rectangles would cut the area into rows. */
// Moved from CanvasWand.cpp (JAN-1061).
QPainterPath maskOutline(const QImage &mask)
{
    const int w = mask.width();
    const int h = mask.height();
    const auto in = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h && mask.constScanLine(y)[x] >= 128;
    };
    // At each pixel corner, which of the four steps — right, down, left, up —
    // an edge of the area leaves by (bits 0–3), and which are walked (4–7).
    const int vw = w + 1;
    QVector<uchar> edges(qsizetype(vw) * (h + 1), 0);
    const auto corner = [vw](int x, int y) { return qsizetype(y) * vw + x; };
    for (int y = 0; y < h; ++y) {
        const uchar *line = mask.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (line[x] < 128)
                continue;
            // Round the pixel clockwise (y down), the area on the right.
            if (!in(x, y - 1))
                edges[corner(x, y)] |= 1;          // top, rightwards
            if (!in(x + 1, y))
                edges[corner(x + 1, y)] |= 2;      // right side, downwards
            if (!in(x, y + 1))
                edges[corner(x + 1, y + 1)] |= 4;  // bottom, leftwards
            if (!in(x - 1, y))
                edges[corner(x, y + 1)] |= 8;      // left side, upwards
        }
    }
    static const int dx[4] = {1, 0, -1, 0};
    static const int dy[4] = {0, 1, 0, -1};
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (int y = 0; y <= h; ++y) {
        for (int x = 0; x <= w; ++x) {
            for (int d0 = 0; d0 < 4; ++d0) {
                if (!(edges[corner(x, y)] & (1 << d0)) || (edges[corner(x, y)] & (16 << d0)))
                    continue;
                // Walk the loop this edge is on. Every corner has as many
                // edges in as out, so the walk ends where it began. Where
                // two loops touch at a corner either way on is a loop; the
                // winding fill is the same whichever is taken.
                QPolygonF loop{QPointF(x, y)};
                int cx = x, cy = y, d = d0;
                for (;;) {
                    edges[corner(cx, cy)] |= uchar(16 << d);
                    cx += dx[d];
                    cy += dy[d];
                    const uchar here = edges[corner(cx, cy)];
                    int next = -1;
                    for (const int turn : {0, 1, 3}) { // straight on, right, left
                        const int t = (d + turn) % 4;
                        if ((here & (1 << t)) && !(here & (16 << t))) {
                            next = t;
                            break;
                        }
                    }
                    if (next < 0)
                        break;
                    if (next != d)
                        loop << QPointF(cx, cy);
                    d = next;
                }
                path.addPolygon(loop);
                path.closeSubpath();
            }
        }
    }
    return path;
}

QRect maskBounds(const QImage &mask)
{
    int x0 = mask.width(), x1 = -1, y0 = mask.height(), y1 = -1;
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *row = mask.constScanLine(y);
        int first = -1, last = -1;
        for (int x = 0; x < mask.width(); ++x) {
            if (row[x]) {
                if (first < 0)
                    first = x;
                last = x;
            }
        }
        if (first < 0)
            continue;
        x0 = std::min(x0, first);
        x1 = std::max(x1, last);
        y0 = std::min(y0, y);
        y1 = y;
    }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}

bool maskHasHalf(const QImage &mask)
{
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *row = mask.constScanLine(y);
        for (int x = 0; x < mask.width(); ++x)
            if (row[x] >= 128)
                return true;
    }
    return false;
}

// Ported from PhotoCraft, `crates/engine-core/src/cmd/table/core/
// select_menu.rs`, `select.rect` (Add `max`, Subtract `a * (1 - b)`,
// Intersect `min`), and `crates/algo/src/selection.rs`, `combine` (MIT).
QImage combineMasks(const QImage &old, const QImage &shape, MaskMode mode)
{
    if (mode == MaskMode::Replace || (old.isNull() && mode == MaskMode::Add))
        return shape;
    // With nothing selected, neither Subtract nor Intersect selects anything.
    if (old.isNull())
        return blankLike(shape);
    QImage out = old.copy();
    for (int y = 0; y < out.height(); ++y) {
        uchar *a = out.scanLine(y);
        const uchar *b = shape.constScanLine(y);
        for (int x = 0; x < out.width(); ++x) {
            switch (mode) {
            case MaskMode::Add:
                a[x] = std::max(a[x], b[x]);
                break;
            case MaskMode::Subtract:
                a[x] = uchar((a[x] * (255 - b[x]) + 127) / 255);
                break;
            case MaskMode::Intersect:
                a[x] = std::min(a[x], b[x]);
                break;
            case MaskMode::Replace:
                break;
            }
        }
    }
    return out;
}

// Ported from PhotoCraft, `crates/algo/src/selection.rs`, `expand_octagon`,
// and `crates/algo/src/matting/morphology.rs`, `morph` (MIT).
QImage expandMask(const QImage &mask, int radius)
{
    const QRect b = maskBounds(mask);
    if (radius <= 0 || b.isEmpty())
        return mask.copy();
    radius = std::min(radius, mask.width() + mask.height());
    Plane<uchar> p = readPlane<uchar>(mask, grownIn(b, radius + 1, mask.size()), 1.0);
    morph(p, radius, true);
    return writePlane(mask, p);
}

// Ported from PhotoCraft, `crates/algo/src/selection.rs`,
// `contract_octagon`, and `crates/algo/src/selection/morphology.rs`,
// `contract_octagon` (MIT): an odd radius is the even octagon below it and
// then the four direct neighbours.
QImage contractMask(const QImage &mask, int radius)
{
    const QRect b = maskBounds(mask);
    if (radius <= 0 || b.isEmpty())
        return mask.copy();
    radius = std::min(radius, mask.width() + mask.height());
    // One unselected pixel round the bounds is all an erosion has to see:
    // every octagon that leaves the window passes through it.
    Plane<uchar> p = readPlane<uchar>(mask, grownIn(b, 1, mask.size()), 1.0);
    morph(p, radius - radius % 2, false);
    if (radius % 2)
        cross(p, 1, false);
    return writePlane(mask, p);
}

// Ported from PhotoCraft, `crates/algo/src/selection_blur.rs`, `feather`,
// `feather_sigma` and `gaussian_feather` (MIT).
QImage featherMask(const QImage &mask, double radius)
{
    if (!std::isfinite(radius) || radius <= 0)
        return mask.copy();
    // Below 1 px σ is fitted to the reference's measured edges (#18108).
    const double sigma = radius >= 0.1 && radius < 1.0 ? std::pow(radius, 0.57) : radius;
    const QRect b = maskBounds(mask);
    if (sigma < 0.1 || b.isEmpty())
        return mask.copy();
    const int reach = int(std::ceil(sigma * 3.0));
    Plane<float> p = readPlane<float>(mask, grownIn(b, reach, mask.size()), 1.0 / 255.0);
    const std::vector<float> before = p.v;
    const int w = p.w(), h = p.h();
    std::vector<float> tmp(p.v.size());
    if (sigma <= kDirectSigma) {
        std::vector<float> kernel(size_t(2 * reach + 1));
        double sum = 0;
        for (int i = -reach; i <= reach; ++i)
            sum += kernel[size_t(i + reach)] = float(std::exp(-0.5 * i * i / (sigma * sigma)));
        for (float &k : kernel)
            k = float(k / sum);
        for (int y = 0; y < h; ++y)
            convolve(p.v.data() + size_t(y) * w, tmp.data() + size_t(y) * w, w, 1, kernel);
        for (int x = 0; x < w; ++x)
            convolve(tmp.data() + x, p.v.data() + x, h, w, kernel);
    } else {
        for (const int r : gaussBoxes(sigma)) {
            for (int y = 0; y < h; ++y)
                boxLine(p.v.data() + size_t(y) * w, tmp.data() + size_t(y) * w, w, 1, r);
            for (int x = 0; x < w; ++x)
                boxLine(tmp.data() + x, p.v.data() + x, h, w, r);
        }
    }
    // Up to 20 px, the newly spread fringe below about one stored level is
    // trimmed; coverage that was there stays.
    if (radius <= 20.0) {
        constexpr float fringe = 0.96f / 255.0f;
        for (size_t i = 0; i < p.v.size(); ++i)
            if (before[i] == 0.0f && p.v[i] < fringe)
                p.v[i] = 0.0f;
    }
    return writePlane(mask, p);
}

// Ported from PhotoCraft, `crates/algo/src/selection/morphology.rs`,
// `modify` with `Kind::Border` (MIT): the linear ramp. PhotoCraft also
// steps a lone rectangle's band to the reference's measured levels
// (`measured_border`); that calibration is not ported.
QImage borderMask(const QImage &mask, int radius)
{
    const QRect b = maskBounds(mask);
    if (radius <= 0 || b.isEmpty())
        return blankLike(mask);
    // Not clipped to the picture: past its edge is unselected, so the band
    // follows the picture's edge too (PhotoCraft's Border always applies at
    // the canvas bounds).
    const QRect window = b.adjusted(-(radius + 2), -(radius + 2), radius + 2, radius + 2);
    const Plane<uchar> p = readPlane<uchar>(mask, window, 1.0);
    const int w = p.w(), h = p.h();
    std::vector<bool> seeds(p.v.size());
    for (size_t i = 0; i < seeds.size(); ++i)
        seeds[i] = p.v[i] >= 128;
    if (std::all_of(seeds.begin(), seeds.end(), [&](bool s) { return s == seeds.front(); }))
        return blankLike(mask);
    Plane<float> out{window, std::vector<float>(p.v.size(), 0.0f)};
    const float r = float(radius);
    for (int pass = 0; pass < 2; ++pass) {
        // Pass 0 measures the outside from the selected pixels, pass 1 the
        // inside from the unselected ones.
        const std::vector<float> d = distanceTo(seeds, w, h);
        for (size_t i = 0; i < seeds.size(); ++i)
            if ((p.v[i] >= 128) == (pass == 1))
                out.v[i] = std::clamp(1.0f - (d[i] - 1.0f) / r, 0.0f, 1.0f);
        seeds.flip();
    }
    return writePlane(mask, out);
}

// Ported from PhotoCraft, `crates/algo/src/selection_blur.rs`, `smooth` and
// `box_median` (MIT). A mask of only 0 and 255 is the box average cut at ½,
// which is its median.
QImage smoothMask(const QImage &mask, int radius)
{
    const QRect b = maskBounds(mask);
    if (b.isEmpty())
        return mask.copy();
    radius = std::clamp(radius, 0, 500);
    if (radius == 0)
        return mask.copy();
    // Grown one past the radius, so a window edge inside the picture sits on
    // zeros and repeating it repeats the zeros beyond.
    Plane<uchar> p = readPlane<uchar>(mask, grownIn(b, radius + 1, mask.size()), 1.0);
    const int w = p.w(), h = p.h();
    const auto at = [&](int x, int y) {
        return p.v[size_t(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)];
    };
    const int n = (2 * radius + 1) * (2 * radius + 1);
    Plane<uchar> out{p.at, std::vector<uchar>(p.v.size())};
    const bool hard = std::all_of(p.v.begin(), p.v.end(), [](uchar v) { return v == 0 || v == 255; });
    if (hard) {
        // Sums of the selected pixels, rows then columns, edges repeated.
        std::vector<int> rows(p.v.size());
        for (int y = 0; y < h; ++y) {
            int sum = 0;
            for (int x = -radius; x <= radius; ++x)
                sum += at(x, y) ? 1 : 0;
            for (int x = 0; x < w; ++x) {
                rows[size_t(y) * w + x] = sum;
                sum += (at(x + radius + 1, y) ? 1 : 0) - (at(x - radius, y) ? 1 : 0);
            }
        }
        for (int x = 0; x < w; ++x) {
            const auto row = [&](int y) { return rows[size_t(std::clamp(y, 0, h - 1)) * w + x]; };
            int sum = 0;
            for (int y = -radius; y <= radius; ++y)
                sum += row(y);
            for (int y = 0; y < h; ++y) {
                out.v[size_t(y) * w + x] = 2 * sum >= n ? 255 : 0;
                sum += row(y + radius + 1) - row(y - radius);
            }
        }
        return writePlane(mask, out);
    }
    // Soft: a running histogram along each row (Huang's median).
    std::vector<int> hist(256);
    for (int y = 0; y < h; ++y) {
        std::fill(hist.begin(), hist.end(), 0);
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dx = -radius; dx <= radius; ++dx)
                ++hist[at(dx, y + dy)];
        for (int x = 0; x < w; ++x) {
            int seen = 0, v = 0;
            while ((seen += hist[size_t(v)]) <= n / 2)
                ++v;
            out.v[size_t(y) * w + x] = uchar(v);
            for (int dy = -radius; dy <= radius; ++dy) {
                --hist[at(x - radius, y + dy)];
                ++hist[at(x + radius + 1, y + dy)];
            }
        }
    }
    return writePlane(mask, out);
}

// Ported from PhotoCraft, `crates/engine-core/src/cmd/selection_cmds.rs`,
// `grow_similar`, and `crates/algo/src/selection.rs`, `ColorMatcher` (MIT).
// PhotoCraft indexes the colours in a bounding-volume tree; here they sit in
// a coarse grid of the RGBA cube, which answers the same question.
QImage growMask(const QImage &picture, const QImage &mask, int tolerance, bool contiguous)
{
    const QImage px = picture.convertToFormat(QImage::Format_ARGB32);
    const int w = px.width(), h = px.height();
    if (mask.size() != px.size())
        return {};
    tolerance = std::clamp(tolerance, 0, 255);
    const int cell = std::max(tolerance + 1, 32);
    const int cells = 255 / cell + 1;
    const auto cellOf = [&](int r, int g, int b, int a) {
        return ((size_t(a / cell) * cells + r / cell) * cells + g / cell) * cells + b / cell;
    };
    std::vector<std::vector<QRgb>> grid(size_t(cells) * cells * cells * cells);
    QSet<QRgb> seen;
    bool transparent = false;
    QImage out(px.size(), QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(px.constScanLine(y));
        const uchar *m = mask.constScanLine(y);
        uchar *o = out.scanLine(y);
        for (int x = 0; x < w; ++x) {
            o[x] = m[x] >= 128 ? 255 : 0;
            if (!o[x])
                continue;
            const QRgb c = row[x];
            transparent |= qAlpha(c) == 0;
            if (!seen.contains(c)) {
                seen.insert(c);
                grid[cellOf(qRed(c), qGreen(c), qBlue(c), qAlpha(c))].push_back(c);
            }
        }
    }
    if (seen.isEmpty())
        return {};
    QHash<QRgb, bool> known;
    const auto near = [&](QRgb q) {
        if (qAlpha(q) == 0 && transparent)
            return true;
        if (const auto it = known.constFind(q); it != known.constEnd())
            return *it;
        const int ch[4] = {qAlpha(q), qRed(q), qGreen(q), qBlue(q)};
        int lo[4], hi[4];
        for (int i = 0; i < 4; ++i) {
            lo[i] = std::max(0, ch[i] - tolerance) / cell;
            hi[i] = std::min(255, ch[i] + tolerance) / cell;
        }
        bool hit = false;
        for (int a = lo[0]; a <= hi[0] && !hit; ++a)
            for (int r = lo[1]; r <= hi[1] && !hit; ++r)
                for (int g = lo[2]; g <= hi[2] && !hit; ++g)
                    for (int b = lo[3]; b <= hi[3] && !hit; ++b)
                        for (const QRgb c : grid[((size_t(a) * cells + r) * cells + g) * cells + b])
                            if (std::abs(qAlpha(c) - ch[0]) <= tolerance
                                && std::abs(qRed(c) - ch[1]) <= tolerance
                                && std::abs(qGreen(c) - ch[2]) <= tolerance
                                && std::abs(qBlue(c) - ch[3]) <= tolerance) {
                                hit = true;
                                break;
                            }
        known.insert(q, hit);
        return hit;
    };
    const auto colour = [&](int x, int y) {
        return reinterpret_cast<const QRgb *>(px.constScanLine(y))[x];
    };
    if (!contiguous) {
        for (int y = 0; y < h; ++y) {
            uchar *o = out.scanLine(y);
            for (int x = 0; x < w; ++x)
                if (!o[x] && near(colour(x, y)))
                    o[x] = 255;
        }
        return out;
    }
    // From the selected pixels on the selection's edge, out through the
    // four neighbours that match.
    const auto selected = [&](int x, int y) { return out.constScanLine(y)[x] != 0; };
    std::vector<QPoint> stack;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (selected(x, y)
                && ((x > 0 && !selected(x - 1, y)) || (x + 1 < w && !selected(x + 1, y))
                    || (y > 0 && !selected(x, y - 1)) || (y + 1 < h && !selected(x, y + 1))))
                stack.push_back(QPoint(x, y));
    while (!stack.empty()) {
        const QPoint at = stack.back();
        stack.pop_back();
        for (const QPoint step : {QPoint(-1, 0), QPoint(1, 0), QPoint(0, -1), QPoint(0, 1)}) {
            const QPoint n = at + step;
            if (n.x() < 0 || n.y() < 0 || n.x() >= w || n.y() >= h || selected(n.x(), n.y()))
                continue;
            if (near(colour(n.x(), n.y()))) {
                out.scanLine(n.y())[n.x()] = 255;
                stack.push_back(n);
            }
        }
    }
    return out;
}

} // namespace Pic

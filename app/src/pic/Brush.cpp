#include "pic/Brush.h"

#include <QtMath>

#include <algorithm>
#include <cmath>

namespace Pic {

namespace {

/** PhotoCraft's largest brush, `MAX_SIZE` (`brush_key_cmds.rs`). */
constexpr double kMaxSize = 5000.0;
/** The default Spacing, 10% of the diameter (`brush.rs`, `BrushSettings::default`). */
constexpr double kSpacing = 0.1;
/** The shortest step the walk takes (`PathWalker::new`, `min_distance_step`). */
constexpr double kMinStep = 0.25;
/** At most this many dabs from one pointer event, so a stray jump across a huge
 *  picture with a 1 px tip cannot stall the window (`MAX_DISTANCE_STEPS_PER_SEGMENT`'s reason). */
constexpr int kMaxDabsPerSegment = 100000;

// Ported from PhotoCraft `crates/paint/src/lib.rs`: `TIP_SHAPE`, measured from
// the reference application's round tip at hardness 0, 0.1 … 1 — the solid
// core and the Gaussian shoulder, each as a share of the radius.
constexpr double kTipShape[11][2] = {
    {0.00, 0.664}, {0.14, 0.58}, {0.28, 0.50}, {0.40, 0.44}, {0.52, 0.36}, {0.63, 0.29},
    {0.70, 0.24},  {0.78, 0.19}, {0.84, 0.15}, {0.89, 0.11}, {1.00, 0.0}};
/** `MIN_BLOCK_EDGE` (`render.rs`): the smallest Block edge, 16 screen points at 25,600%. */
constexpr double kMinBlockEdge = 1.0 / 16.0;

/** `TIP_EDGE_PX`: the anti-aliased edge never narrows below this many pixels. */
constexpr double kTipEdge = 1.2;
/** `SMALL_TIP_RADIUS` (`render.rs`): smaller tips are taken by area. */
constexpr double kSmallTipRadius = 3.0;
/** `SUBPIXEL` (`render.rs`): the 4×4 grid inside a pixel a small tip is sampled on. */
constexpr double kSubpixel[4] = {-0.375, -0.125, 0.125, 0.375};

// Ported from PhotoCraft `crates/paint/src/lib.rs`, `soft_exp`: exp(−u) as
// (1 − u/64)^64, which reaches 0 instead of trailing off for ever.
double softExp(double u)
{
    double g = std::clamp(1.0 - u / 64.0, 0.0, 1.0);
    for (int i = 0; i < 6; ++i)
        g *= g;
    return g;
}

/** A round tip's coverage at a distance from its centre (PhotoCraft
 *  `crates/paint/src/lib.rs`, `TipProfile::new` and `TipProfile::falloff`). */
struct Profile {
    double core = 0;
    double shoulder = 1;
    double reach = 1;

    Profile(double radius, double hardness)
    {
        tipShape(radius, hardness, &core, &shoulder);
        reach = core + 2.6 * shoulder;
    }
    double falloff(double d) const
    {
        if (d <= core)
            return 1.0;
        const double x = (d - core) / shoulder;
        return softExp(x * x);
    }
};

// Ported from PhotoCraft `crates/paint/src/dynamics.rs`, `grid_cell`: the
// dab centre of the grid cell holding @a v, a pixel's centre for an offset of
// 0.5 and its corner for 0. A value within rounding of a cell edge is on it.
double gridCell(double v, double offset)
{
    double w = v - offset + 0.5;
    if (std::abs(w - std::round(w)) < 1e-7)
        w = std::round(w);
    return std::floor(w) + offset;
}

/** How much of the pixel [x, x+1) × [y, y+1) a 1 × 1 square centred on
 *  @a c covers: PhotoCraft's one-pixel tip (`render.rs`, `one_pixel_tip`),
 *  "a 1 x 1 px square, shared out by area over the pixels it overlaps". */
double unitSquareOverlap(const QPointF &c, int x, int y)
{
    const double ox = std::max(0.0, std::min(c.x() + 0.5, x + 1.0) - std::max(c.x() - 0.5, double(x)));
    const double oy = std::max(0.0, std::min(c.y() + 0.5, y + 1.0) - std::max(c.y() - 0.5, double(y)));
    return ox * oy;
}

} // namespace

// Ported from PhotoCraft `crates/engine-paint/src/cmd/brush_key_cmds.rs`, `size_step`.
double brushSizeStep(double size, bool up)
{
    static const double table[] = {1,  2,  3,  4,  5,  6,  7,   8,   9,   10,  15,  20,  25,  30, 35,
                                   40, 45, 50, 60, 70, 80, 90, 100, 125, 150, 175, 200, 250, 300};
    std::vector<double> steps(std::begin(table), std::end(table));
    for (int n = 4; n <= int(kMaxSize / 100); ++n)
        steps.push_back(n * 100.0);
    const double s = std::round(size);
    if (up) {
        for (const double next : steps)
            if (next > s)
                return next;
        return kMaxSize;
    }
    for (auto it = steps.rbegin(); it != steps.rend(); ++it)
        if (*it < s)
            return *it;
    return 1.0;
}

// Ported from PhotoCraft `crates/engine-paint/src/cmd/brush_key_cmds.rs`, `hardness_step`.
double brushHardnessStep(double hardness, bool up)
{
    double quarters = hardness * 4.0;
    if (std::abs(quarters - std::round(quarters)) < 1e-3)
        quarters = std::round(quarters);
    const double next = up ? std::floor(quarters) + 1.0 : std::ceil(quarters) - 1.0;
    return std::clamp(next, 0.0, 4.0) / 4.0;
}

// Ported from PhotoCraft `crates/paint/src/render.rs`, `grid_center`, with
// `aliased_point`'s half pixel for an even size (the top-left corner of the
// pixel under the pointer, `crates/ui-egui/src/canvas/paint_tool.rs`).
QPointF pixelGridCentre(const QPointF &p, double diameter)
{
    const long n = std::isfinite(diameter) ? std::max(1L, std::lround(diameter)) : 1L;
    if (n % 2 == 1)
        return {gridCell(p.x(), 0.5), gridCell(p.y(), 0.5)};
    // Half a pixel less, so the nearest corner is the top-left one of the
    // pixel under the point, wherever in it the point is.
    return {gridCell(p.x() - 0.5, 0.0), gridCell(p.y() - 0.5, 0.0)};
}

// Ported from PhotoCraft `crates/engine-paint/src/cmd/brush_cmds.rs`,
// `block_size`: 16 screen points in the picture's pixels, not rounded, with
// rounding noise at 1 px taken as 1. PhotoCraft's two measured edges at
// 33.33% and 66.67% are left out: they are that application's zoom steps on
// a document's own pixels, and a picture on a PAGE page is scaled by its frame
// as well, so its pixels are not at those zooms.
double blockEdge(double screenPerPixel)
{
    const double zoom = std::isfinite(screenPerPixel) && screenPerPixel > 0 ? screenPerPixel : 1.0;
    const double edge = std::clamp(kBlockScreenPx / zoom, kMinBlockEdge, kMaxSize);
    return std::abs(edge - 1.0) < 1e-5 ? 1.0 : edge;
}

// Ported from PhotoCraft `crates/paint/src/render.rs`, `block_square`, less
// the measured 33.33% case (see blockEdge()).
QRect blockSquare(const QPointF &p, double edge)
{
    const double e = std::isfinite(edge) ? std::clamp(edge, 0.0, 100000.0) : 1.0;
    const double least = e < 1.0 ? 0.0 : 1.0;
    const double before = e * 7.0 / 16.0;
    const double after = e * 9.0 / 16.0;
    const auto span = [&](double v, int *lo, int *hi) {
        const double a = gridCell(v - before, 0.0);
        *lo = int(a);
        *hi = int(std::max(gridCell(v + after, 0.0), a + least));
    };
    int x0, x1, y0, y1;
    span(p.x(), &x0, &x1);
    span(p.y(), &y0, &y1);
    // [x0, x1) as a QRect; empty when the two edges rounded together.
    return QRect(QPoint(x0, y0), QPoint(x1 - 1, y1 - 1));
}

// Ported from PhotoCraft `crates/paint/src/lib.rs`, `tip_shape`.
void tipShape(double radius, double hardness, double *core, double *shoulder)
{
    const double h = (std::isnan(hardness) ? 0.0 : std::clamp(hardness, 0.0, 1.0)) * 10.0;
    const int i = std::min(int(std::floor(h)), 9);
    const double t = h - i;
    const double r0 = kTipShape[i][0] + (kTipShape[i + 1][0] - kTipShape[i][0]) * t;
    const double s = kTipShape[i][1] + (kTipShape[i + 1][1] - kTipShape[i][1]) * t;
    radius = std::isfinite(radius) ? std::max(radius, 0.0) : 0.0;
    // A tip of a few pixels keeps a narrower edge, so a small hard dab stays
    // solid in the middle; never sharper than a quarter pixel.
    const double edge = std::max(std::min(kTipEdge, 0.3 * radius), 0.25);
    *core = std::max(std::min(r0 * radius, radius - edge), 0.0);
    *shoulder = std::max(std::max(s * radius, edge), 1e-3);
}

BrushStroke::BrushStroke(const QSize &size, const BrushTip &tip, const QColor &colour,
                         const QImage *clip, bool erase)
    : m_size(size), m_tip(tip), m_erase(erase)
{
    // The Eraser takes nothing from a colour (`composite`'s erase branch
    // reads only the coverage), so it is opaque whatever was passed.
    m_colour = erase ? QColor(Qt::black) : colour;
    m_tip.hardness = std::clamp(m_tip.hardness, 0.0, 1.0);
    m_tip.opacity = std::clamp(m_tip.opacity, 0.0, 1.0);
    if (m_tip.block) {
        // `block_brush`: a hard square; size, opacity and hardness do not
        // apply, and the edge is not rounded.
        m_tip.size = std::clamp(std::isfinite(m_tip.size) ? m_tip.size : 1.0, kMinBlockEdge, kMaxSize);
        m_tip.pixel = false;
        m_tip.opacity = 1.0;
        m_tip.hardness = 1.0;
    } else {
        m_tip.size = std::clamp(m_tip.size, 1.0, kMaxSize);
    }
    if (m_tip.pixel) {
        // The Pencil paints whole pixels at whole sizes, and its Opacity acts
        // in steps of 1/255 (`pencil_brush`) — the Brush's Pencil, that is:
        // "The Eraser's Pencil mode was not measured" and keeps its own.
        m_tip.size = std::max(1.0, std::round(m_tip.size));
        if (!erase)
            m_tip.opacity = std::round(m_tip.opacity * 255.0) / 255.0;
    }
    if (clip && clip->size() == size)
        m_clip = clip->convertToFormat(QImage::Format_Grayscale8);
    m_coverage.assign(size_t(std::max(0, size.width())) * size_t(std::max(0, size.height())), 0.0f);
    // `nominal_step_len`: the diameter (at least a pixel) times the spacing.
    m_step = std::max(std::max(m_tip.size, 1.0) * kSpacing, kMinStep);
    if (m_tip.block) {
        // `block_brush`'s spacing: a screen pixel, a sixteenth of the edge,
        // but at least a picture pixel and at most a quarter of the edge
        // while the edge is a pixel or more.
        const double e = m_tip.size;
        m_step = e < 1.0 ? e / kBlockScreenPx : e * std::clamp(1.0 / e, 1.0 / kBlockScreenPx, 0.25);
    }
}

// Ported from PhotoCraft `crates/paint/src/dynamics.rs`,
// `PathWalker::push_indexed`: the first point is a dab, and from there a dab
// every step along the path, the distance still to go carried over from one
// segment to the next.
void BrushStroke::lineTo(const QPointF &p)
{
    if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
        return;
    if (!m_started) {
        m_started = true;
        m_last = p;
        m_nextAt = m_step;
        dab(p);
        return;
    }
    const QPointF a = m_last;
    const double dx = p.x() - a.x();
    const double dy = p.y() - a.y();
    const double len = std::hypot(dx, dy);
    m_last = p;
    if (len <= 1e-9)
        return;
    int emitted = 0;
    while (m_nextAt <= len + 1e-9 && emitted < kMaxDabsPerSegment) {
        const double f = std::min(m_nextAt / len, 1.0);
        dab(QPointF(a.x() + dx * f, a.y() + dy * f));
        m_nextAt += m_step;
        ++emitted;
    }
    // Cut short: the rest of the segment is skipped and spacing starts again
    // at its end, as the walk does at its cap.
    m_nextAt = emitted == kMaxDabsPerSegment && m_nextAt <= len + 1e-9 ? m_step : m_nextAt - len;
    // The Block's walker has `end_step` (`block_brush`, #17667): the last dab
    // goes on the segment's end, so the whole square is under the pointer.
    if (m_tip.block && m_nextAt < m_step - 1e-9)
        dab(p);
}

// Ported from PhotoCraft `crates/paint/src/render.rs`: `RoundTip::row` (the
// aliased branch for Pixel, the profile's falloff otherwise), the small-tip
// area samples of the general rasteriser, and `StrokeCoverage::accumulate`'s
// `c ← c + v·(ceil − c)` with the ceiling at 1 and the flow at 100%.
void BrushStroke::dab(const QPointF &at)
{
    if (m_tip.block) {
        // `block_square`: every pixel of the square in full.
        const QRect box = blockSquare(at, m_tip.size).intersected(QRect(QPoint(0, 0), m_size));
        ++m_dabs;
        if (box.isEmpty())
            return;
        const int w = m_size.width();
        for (int y = box.top(); y <= box.bottom(); ++y)
            std::fill_n(m_coverage.data() + size_t(y) * size_t(w) + size_t(box.left()), box.width(), 1.0f);
        m_bounds = m_bounds.united(box);
        m_stale = m_stale.united(box);
        return;
    }
    const double radius = m_tip.size / 2.0;
    const QPointF c = m_tip.pixel ? pixelGridCentre(at, m_tip.size) : at;
    // `dab_axes`: never less than half a pixel.
    const double rm = std::max(radius, 0.5);
    const Profile profile(rm, m_tip.hardness);
    const bool onePixel = !m_tip.pixel && std::lround(m_tip.size) == 1;
    const bool small = !m_tip.pixel && !onePixel && rm < kSmallTipRadius;
    const double reach = m_tip.pixel ? rm : std::max(profile.reach, rm);
    const double reach2 = (reach + 0.5) * (reach + 0.5);
    const double smallReach2 = (reach + 0.75) * (reach + 0.75);

    const QRect box = QRect(QPoint(int(std::floor(c.x() - reach - 1)), int(std::floor(c.y() - reach - 1))),
                            QPoint(int(std::ceil(c.x() + reach + 1)), int(std::ceil(c.y() + reach + 1))))
                          .intersected(QRect(QPoint(0, 0), m_size));
    ++m_dabs;
    if (box.isEmpty())
        return;
    const int w = m_size.width();
    for (int y = box.top(); y <= box.bottom(); ++y) {
        const double py = y + 0.5 - c.y();
        float *row = m_coverage.data() + size_t(y) * size_t(w);
        for (int x = box.left(); x <= box.right(); ++x) {
            const double px = x + 0.5 - c.x();
            const double d2 = px * px + py * py;
            double v = 0.0;
            if (m_tip.pixel) {
                v = d2 < reach2 && std::sqrt(d2) <= rm ? 1.0 : 0.0;
            } else if (onePixel) {
                v = unitSquareOverlap(c, x, y);
            } else if (small) {
                if (d2 >= smallReach2)
                    continue;
                double sum = 0.0;
                for (const double sy : kSubpixel)
                    for (const double sx : kSubpixel)
                        sum += profile.falloff(std::hypot(px + sx, py + sy));
                v = sum / 16.0;
            } else if (d2 < reach2) {
                v = profile.falloff(std::sqrt(d2));
            }
            if (v <= 0.0)
                continue;
            float &cov = row[x];
            cov = float(cov + v * (1.0 - cov));
        }
    }
    m_bounds = m_bounds.united(box);
    m_stale = m_stale.united(box);
}

double BrushStroke::coverage(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_size.width() || y >= m_size.height())
        return 0.0;
    return m_coverage[size_t(y) * size_t(m_size.width()) + size_t(x)];
}

double BrushStroke::alphaAt(int x, int y) const
{
    double a = coverage(x, y) * m_tip.opacity * m_colour.alphaF();
    if (!m_clip.isNull())
        a *= m_clip.constScanLine(y)[x] / 255.0;
    return a;
}

bool BrushStroke::paintsAnything() const
{
    for (int y = m_bounds.top(); y <= m_bounds.bottom(); ++y)
        for (int x = m_bounds.left(); x <= m_bounds.right(); ++x)
            if (alphaAt(x, y) * 255.0 >= 0.5)
                return true;
    return false;
}

const QImage &BrushStroke::layer()
{
    if (m_layer.isNull()) {
        m_layer = QImage(m_size, QImage::Format_ARGB32_Premultiplied);
        m_layer.fill(Qt::transparent);
    }
    const QRect todo = m_stale.intersected(m_layer.rect());
    m_stale = QRect();
    const int r = m_colour.red(), g = m_colour.green(), b = m_colour.blue();
    for (int y = todo.top(); y <= todo.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(m_layer.scanLine(y));
        for (int x = todo.left(); x <= todo.right(); ++x) {
            const int a = int(std::lround(alphaAt(x, y) * 255.0));
            line[x] = qRgba(r * a / 255, g * a / 255, b * a / 255, a);
        }
    }
    return m_layer;
}

const QImage &BrushStroke::erasePreview(const QImage &picture, const QColor &backdrop)
{
    if (m_layer.isNull()) {
        m_layer = QImage(m_size, QImage::Format_ARGB32_Premultiplied);
        m_layer.fill(Qt::transparent);
    }
    const QImage from = picture.convertToFormat(QImage::Format_ARGB32);
    const QRect todo = m_stale.intersected(m_layer.rect()).intersected(from.rect());
    m_stale = QRect();
    const double br = backdrop.red(), bg = backdrop.green(), bb = backdrop.blue();
    for (int y = todo.top(); y <= todo.bottom(); ++y) {
        const auto *src = reinterpret_cast<const QRgb *>(from.constScanLine(y));
        auto *line = reinterpret_cast<QRgb *>(m_layer.scanLine(y));
        for (int x = todo.left(); x <= todo.right(); ++x) {
            const double k = alphaAt(x, y);
            if (k <= 0.0) {
                line[x] = 0;
                continue;
            }
            // What is left of the pixel, over the backdrop.
            const double a = qAlpha(src[x]) / 255.0 * (1.0 - k);
            const auto over = [&](int s, double d) { return int(std::lround(s * a + d * (1.0 - a))); };
            line[x] = qRgba(over(qRed(src[x]), br), over(qGreen(src[x]), bg), over(qBlue(src[x]), bb), 255);
        }
    }
    return m_layer;
}

// Ported from PhotoCraft `crates/paint/src/render.rs`, `StrokeRenderer::composite`
// in Normal mode: the colour over the pixels the stroke started from, at its
// coverage times the opacity, through the selection. For the Eraser, its
// `b.erase` branch: the pixel's alpha times 1 − k, its colour left as it is.
QImage BrushStroke::applyTo(const QImage &picture) const
{
    QImage out = picture.convertToFormat(QImage::Format_ARGB32);
    const QRect area = m_bounds.intersected(out.rect());
    if (m_erase) {
        for (int y = area.top(); y <= area.bottom(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = area.left(); x <= area.right(); ++x) {
                const double k = alphaAt(x, y);
                if (k <= 0.0)
                    continue;
                const QRgb was = line[x];
                line[x] = qRgba(qRed(was), qGreen(was), qBlue(was),
                                int(std::lround(qAlpha(was) * (1.0 - std::min(k, 1.0)))));
            }
        }
        return out;
    }
    const double sr = m_colour.red(), sg = m_colour.green(), sb = m_colour.blue();
    for (int y = area.top(); y <= area.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y));
        for (int x = area.left(); x <= area.right(); ++x) {
            const double a = alphaAt(x, y);
            if (a <= 0.0)
                continue;
            const QRgb was = line[x];
            const double da = qAlpha(was) / 255.0;
            const double oa = a + da * (1.0 - a);
            if (oa <= 0.0)
                continue;
            const auto mix = [&](double s, double d) {
                return int(std::lround(std::clamp((s * a + d * da * (1.0 - a)) / oa, 0.0, 255.0)));
            };
            line[x] = qRgba(mix(sr, qRed(was)), mix(sg, qGreen(was)), mix(sb, qBlue(was)),
                            int(std::lround(oa * 255.0)));
        }
    }
    return out;
}

} // namespace Pic

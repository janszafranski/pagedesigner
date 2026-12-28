// The Magic Wand (JAN-1061): a click on a picture selects the pixels of a
// similar colour round it, and leaves the same marching ants as the Lasso and
// Rectangle Select (CanvasSelection.cpp), which Fill, Delete, Cut and Copy
// then keep inside. The same class as CanvasView.cpp, split where the subject
// changes.
//
// The region is Pic::wandMask()'s, which follows PhotoCraft's Magic Wand
// (`storytold/photocraft` @ `0214f0e`, MIT; docs/THIRD-PARTY.md, *Ported
// code*). The click itself follows PhotoCraft's `wand_click` in
// `crates/ui-egui/src/canvas/tools/selection.rs`: the modifiers held at the
// click choose how it combines, Subtract and Intersect with nothing selected
// make a new selection, and a click that leaves nothing selected says
// "No pixels are selected."
//
// One difference, and it is the selection's, not the wand's: a selection in
// PAGE is a path with a hard edge, not a mask, so Anti-alias's fringe cannot
// be kept partly selected. The pixels of it that are at least half selected
// join the area and the rest stay out. And because the wand's area is pixels,
// a wand click that adds to, takes from or meets a Lasso's loop leaves the
// result on the pixel grid too.

#include "CanvasView.h"
#include "../pic/FloodFill.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

using Doc::PageObject;

namespace {

/** The outline of the pixels of @a mask that are at least half selected, in
 *  pixel coordinates: closed loops along the pixel edges, each running with
 *  the selected pixels on its right, so a hole runs the other way round and
 *  the winding fill leaves it out. One point per corner, not per pixel.
 *
 *  An outline and not one rectangle per run: QPainterPath::simplified(),
 *  which the Lasso's areas go through, took 12 s to merge the rectangles of
 *  a noisy six-megapixel photograph with Contiguous off, and the ants drawn
 *  round unmerged rectangles would cut the area into rows. */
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

/** @a area, a path in page points, drawn into a mask of the picture's
 *  @a size: 255 inside, 0 outside. */
QImage pixelsOf(const QPainterPath &area, const QTransform &pageToPixel, const QSize &size)
{
    QImage mask(size, QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter p(&mask);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setTransform(pageToPixel);
    p.fillPath(area, Qt::white);
    return mask;
}

} // namespace

bool CanvasView::wandPress(QMouseEvent *event, const QPointF &page)
{
    if (m_tool != QLatin1String("magic-wand"))
        return false;
    if (!m_publication)
        return true;

    // The keys held at the click, as the marquee's: Shift adds, Alt (or
    // Ctrl, which Linux desktops leave alone) subtracts, both intersect.
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & (Qt::AltModifier | Qt::ControlModifier);
    SelectionMode mode = m_selectionMode;
    if (shift && alt)
        mode = SelectionMode::Intersect;
    else if (shift)
        mode = SelectionMode::Add;
    else if (alt)
        mode = SelectionMode::Subtract;

    QString picture = pictureAt(page);
    // A combining click on the picture that has ants stays with it even where
    // another picture overlaps it.
    if (mode != SelectionMode::Replace && hasPixelSelection()) {
        if (const PageObject *o = m_publication->object(m_pixelPicture);
            o && frameToPage(*o).map(m_pixelArea).contains(page))
            picture = m_pixelPicture;
    }
    // A new selection off every picture is a click away: it deselects.
    if (picture.isEmpty()) {
        if (mode == SelectionMode::Replace) {
            clearPixelSelection();
            clearSelection();
        }
        return true;
    }
    // Subtract or Intersect with nothing selected on this picture makes a new
    // selection, as PhotoCraft's does (`wand_click`).
    const bool hasAnts = hasPixelSelection() && m_pixelPicture == picture;
    if (!hasAnts && (mode == SelectionMode::Subtract || mode == SelectionMode::Intersect))
        mode = SelectionMode::Replace;

    const PageObject *object = m_publication->object(picture);
    const PicturePixels pixels = object ? picturePixels(*object) : PicturePixels();
    if (pixels.image.isNull())
        return true;
    const QPointF at = pixels.pageToPixel.map(page);
    const QPoint seed(int(std::floor(at.x())), int(std::floor(at.y())));
    // Subtract and Intersect grow the region only through the ants there are.
    const QImage within = mode == SelectionMode::Subtract || mode == SelectionMode::Intersect
        ? pixelMask(*object, pixels) : QImage();
    const QImage mask = Pic::wandMask(pixels.image, seed, m_wandTolerance, m_wandContiguous,
                                      m_wandAntiAlias, m_wandSampleSize,
                                      within.isNull() ? nullptr : &within);

    if (mask.isNull()) {
        // Nothing found: Add and Subtract leave the ants as they are.
        if (mode == SelectionMode::Replace || mode == SelectionMode::Intersect)
            clearPixelSelection();
        if (!hasPixelSelection())
            Q_EMIT hint(QStringLiteral("No pixels are selected."));
        return true;
    }
    // Combined pixel by pixel, as PhotoCraft's `combine_region` does, and
    // kept to what of the picture its frame shows.
    QImage area = pixelsOf(pixels.visible, pixels.pageToPixel, pixels.image.size());
    const QImage had = hasAnts ? pixelMask(*object, pixels) : QImage();
    for (int y = 0; y < area.height(); ++y) {
        uchar *out = area.scanLine(y);
        const uchar *wand = mask.constScanLine(y);
        const uchar *old = had.isNull() ? nullptr : had.constScanLine(y);
        for (int x = 0; x < area.width(); ++x) {
            const bool hit = wand[x] >= 128;
            const bool was = old && old[x] >= 128;
            bool keep = false;
            switch (mode) {
            case SelectionMode::Replace:
                keep = hit;
                break;
            case SelectionMode::Add:
                keep = was || hit;
                break;
            case SelectionMode::Subtract:
                keep = was && !hit;
                break;
            case SelectionMode::Intersect:
                keep = was && hit;
                break;
            }
            if (!keep)
                out[x] = 0;
        }
    }
    const QTransform pixelToFrame =
        pixels.pageToPixel.inverted() * frameToPage(*object).inverted();
    setPixelArea(picture, pixelToFrame.map(maskOutline(area)));
    if (!hasPixelSelection()) {
        Q_EMIT hint(QStringLiteral("No pixels are selected."));
        return true;
    }
    Q_EMIT hint(QStringLiteral("Selected. Fill, Delete, Cut, Copy and the colour panels now "
                               "work inside the marching ants. Esc deselects."));
    return true;
}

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
// Since JAN-1063 the selection is a coverage mask, so Anti-alias's fringe
// stays partly selected, as it does in PhotoCraft, and Fill, Delete and Cut
// blend by it. The ants go round the pixels at least half selected.

#include "CanvasView.h"
#include "../pic/FloodFill.h"
#include "../pic/SelectionMask.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

using Doc::PageObject;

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
    const QImage shape = Pic::combineMasks(rasterise(pixels.visible, pixels, false), mask,
                                           Pic::MaskMode::Intersect);
    const QImage had = hasAnts ? pixelMask(*object, pixels) : QImage();
    setPixelCoverage(*object, pixels, Pic::combineMasks(had, shape, Pic::MaskMode(int(mode))));
    if (!hasPixelSelection()) {
        Q_EMIT hint(QStringLiteral("No pixels are selected."));
        return true;
    }
    Q_EMIT hint(QStringLiteral("Selected. Fill, Delete, Cut, Copy and the colour panels now "
                               "work inside the marching ants. Esc deselects."));
    return true;
}

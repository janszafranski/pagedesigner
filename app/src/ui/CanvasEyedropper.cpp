// The Eyedropper (JAN-1067): pick a colour from what is on the page, read
// from the document and not from the screen. Pick from Screen (ScreenColour)
// grabs a screenshot, so at any zoom but 100% a photograph gives the screen's
// resampled blend of its pixels, and a handle or the marching ants under the
// pointer can be picked. This reads the picture's own pixels at its own
// resolution, and a shape's own colour.
//
// Ported from PhotoCraft, `storytold/photocraft` @ `0214f0e`, and its
// gesture from `storytold/craft-libs` @ `a7a019e`, both MIT (see
// docs/THIRD-PARTY.md, *Ported code*).

#include "CanvasView.h"

#include "Render.h"
#include "../doc/UndoStack.h"
#include "../pic/Sample.h"

#include <QMouseEvent>
#include <QPainter>

#include <cmath>

using Doc::PageObject;

namespace {

/** How many pixels a page point is drawn at when what is under the pointer
 *  is not a picture: fixed, so the colour does not depend on the zoom, and
 *  fine enough that an edge a point wide is not a blend. */
constexpr double kSampleScale = 8.0;

/** The two colours are the same on screen, give or take the rounding the
 *  renderer does on the way. */
bool sameShown(const QColor &a, const QColor &b)
{
    return a.isValid() && b.isValid() && std::abs(a.red() - b.red()) <= 2
        && std::abs(a.green() - b.green()) <= 2 && std::abs(a.blue() - b.blue()) <= 2;
}

} // namespace

std::optional<Ink::Colour> CanvasView::sampleColourAt(const QPointF &page) const
{
    if (!m_publication)
        return std::nullopt;
    const FillTarget target = fillTargetAt(page);
    const PageObject *object =
        target.objectId.isEmpty() ? nullptr : m_publication->object(target.objectId);

    // A picture: its own pixels. PhotoCraft `crates/ui-egui/src/canvas/sampling.rs`,
    // `eyedropper_pick` → `pick` → `sample_color`, which reads the
    // document at the pointer's document point; here the page point is
    // taken back through the frame onto the picture (picturePixels()).
    if (object && target.part == FillTarget::Part::Picture) {
        const PicturePixels pixels = picturePixels(*object);
        if (pixels.image.isNull())
            return std::nullopt;
        // The picture as it shows, filters and cutout and all, but not
        // turned: picturePixels()' map is onto the unturned pixels.
        PageObject unturned = *object;
        unturned.picture.straighten = 0;
        QImage shown = Doc::pictureImage(m_publication, unturned, pixels.image.size());
        if (shown.size() != pixels.image.size())
            shown = pixels.image;
        const QPointF at = pixels.pageToPixel.map(page);
        const QColor c = Pic::sampleColour(
            shown, QPoint(int(std::floor(at.x())), int(std::floor(at.y()))),
            m_eyedropperSampleSize);
        // A clear pixel has no colour to give (`sample_at`'s `None`).
        if (!c.isValid() || c.alpha() == 0)
            return std::nullopt;
        return Ink::Colour::fromQColor(QColor(c.red(), c.green(), c.blue()));
    }

    // Anything else: what is painted there, drawn on its own at a fixed
    // scale with no screen furniture, over the paper.
    QImage dot(1, 1, QImage::Format_ARGB32_Premultiplied);
    dot.fill(Qt::white);
    {
        QPainter p(&dot);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        Render::Options options;
        options.scale = kSampleScale;
        options.origin = QPointF(0.5, 0.5) - page * kSampleScale;
        options.frameEdges = false;
        options.flowIndicators = false;
        if (m_publication->isEditingMaster()) {
            options.pageIndex = -1;
            for (const PageObject &o : m_publication->objects())
                if (!o.hidden)
                    Render::paintObject(p, m_publication, o, options);
        } else {
            options.pageIndex = m_publication->currentPageIndex();
            Render::paintPage(p, m_publication, options.pageIndex, options);
        }
    }
    const QColor drawn = QColor::fromRgb(dot.pixel(0, 0));

    // A shape's own colour when that is what shows, so a CMYK, spot or
    // scheme colour is picked as itself and not as the RGB it is drawn in.
    if (object) {
        const Ink::Context context = m_publication->inkContext();
        const auto own = [&](const Ink::Colour &c) -> std::optional<Ink::Colour> {
            if (!c.isNone() && sameShown(Ink::display(c, context), drawn))
                return c;
            return std::nullopt;
        };
        if (target.part == FillTarget::Part::Fill && object->fill.type == Ink::FillType::Solid)
            if (const auto c = own(object->fill.colour()))
                return c;
        if (target.part == FillTarget::Part::Line && !object->line.isNone()
            && object->line.fill.type == Ink::FillType::Solid)
            if (const auto c = own(object->line.colour()))
                return c;
    }
    return Ink::Colour::fromQColor(drawn);
}

// The gesture is craft-libs `crates/color-ui/src/ui/eyedropper.rs`,
// `EyedropperTool`'s `press`, `drag` and `release`, with PhotoCraft
// `crates/ui-egui/src/canvas/eyedropper_tool.rs`' `apply` and `set_color`:
// a press samples, a drag keeps sampling into the colour its press chose,
// Alt sets the other colour (a stand-in always sets the foreground), and a
// place with nothing to sample keeps the colour picked so far.
bool CanvasView::eyedropperPress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || event->button() != Qt::LeftButton)
        return false;
    const bool tool = m_tool == QLatin1String("eyedropper");
    // Alt with the Fill tool or the Brush is the Eyedropper for as long as
    // the button is down, as Alt is with PhotoCraft's painting tools
    // (`stand_in_tool`), and it sets the colour they paint with.
    const bool alt = event->modifiers() & Qt::AltModifier;
    const bool standIn = alt && (isFillTool() || m_tool == QLatin1String("brush"));
    if (!tool && !standIn)
        return false;
    m_eyedropperBackground = tool && alt;
    m_eyedropperApply = tool && !alt;
    m_eyedropperLast.reset();
    m_drag = Drag::Eyedropper;
    if (!eyedropperSample(page))
        Q_EMIT hint(QStringLiteral("Nothing to pick there: that part of the picture is clear."));
    return true;
}

bool CanvasView::eyedropperMove(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    if (m_drag != Drag::Eyedropper)
        return false;
    // The colour the press chose stays the one the drag samples into,
    // whatever Alt does meanwhile (`with_press_alt`).
    eyedropperSample(page);
    return true;
}

bool CanvasView::eyedropperRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    Q_UNUSED(page);
    if (m_drag != Drag::Eyedropper)
        return false;
    m_drag = Drag::None;
    // The release changes the document once, with the last colour picked,
    // so a drag across the page is one undo entry and not one per pixel.
    if (m_eyedropperLast)
        Q_EMIT colourSampled(*m_eyedropperLast, m_eyedropperBackground, true,
                             m_eyedropperApply);
    m_eyedropperLast.reset();
    return true;
}

bool CanvasView::eyedropperSample(const QPointF &page)
{
    const std::optional<Ink::Colour> colour = sampleColourAt(page);
    if (!colour)
        return false;
    m_eyedropperLast = colour;
    if (m_eyedropperBackground)
        m_fillBackground = *colour;
    else
        m_fillForeground = *colour;
    Q_EMIT colourSampled(*colour, m_eyedropperBackground, false, false);
    return true;
}

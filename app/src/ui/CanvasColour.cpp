#include "CanvasView.h"

#include "Render.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "../pic/FloodFill.h"
#include "../pic/ImageStore.h"
#include "../pic/Picture.h"
#include "../text/TextLayout.h"
#include "../text/TextOutline.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <cmath>
#include <limits>

// The canvas's colour tools: Fill, Transparency and Shadow — UI spec §9.26,
// §9.27 and §9.28, and `X9` pp. 103-107.
//
// These are members of CanvasView, defined here for the same reason
// CanvasTools.cpp and CanvasPictures.cpp exist: one class, split where the
// subject changes.
//
// Two ideas run through the file.
//
// **A gradient's path is dragged, not typed.** "Use the Fill Tool to drag the
// start and end path handles, or click on the object for a new start handle and
// drag out a new fill path. The gradient starts where you place the start
// handle, and ends where you place the end handle" (`X9` p. 105). The handles
// are the fill's own path, held in the object's unit box, so dragging one is a
// one-line edit of the document and the renderer does the rest — there is no
// second copy of where the gradient is.
//
// **The Fill tool and the Transparency tool are one tool twice.** A
// transparency is a fill made of disappearing ink and has the same path, the
// same handle count and the same gestures, so the code below is written once
// and asks which of the two is armed only where it has to.
using Doc::PageObject;

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** How near a handle a press has to be, in viewport pixels. */
constexpr double kGrab = 7.0;

} // namespace

bool CanvasView::isFillTool() const
{
    return m_tool == QLatin1String("fill");
}

bool CanvasView::isTransparencyTool() const
{
    return m_tool == QLatin1String("transparency");
}

QString CanvasView::colourTarget() const
{
    if (!m_publication)
        return QString();
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && !o->locked)
            return id;
    }
    return QString();
}

QVector<QPointF> CanvasView::fillHandles(const PageObject &object) const
{
    const QRectF box = object.box.normalized();
    const bool transparency = isTransparencyTool();
    const QVector<QPointF> unit = transparency ? object.transparency.effectivePath()
                                               : object.fill.effectivePath();
    QVector<QPointF> out;
    out.reserve(unit.size());
    // The path is in the object's unit box, so it is mapped onto the box and
    // then put under the object's own rotation and shear — the handles sit on
    // the gradient wherever the object has been turned to.
    const QTransform t = object.transform();
    for (const QPointF &p : unit) {
        const QPointF local(box.left() + p.x() * box.width(),
                            box.top() + p.y() * box.height());
        out.append(t.map(local));
    }
    return out;
}

QVector<QPointF> CanvasView::shadowHandles(const PageObject &object) const
{
    // §9.28's five, and `X5` p. 207's figure: (A) blur, (B) shadow origin,
    // (C) opacity, (D) colour, (E) scaling.
    //
    // The origin is where the shadow is cast from — the centre of the object
    // for a basic shadow, the foot of it for a skewed one — and the other four
    // are arranged round it at distances that *mean* their values, so that
    // dragging a handle outwards increases what it stands for. The arithmetic
    // is inverted in colourMove(), and the two have to agree: this is the one
    // place the positions are decided.
    const Doc::Effect *shadow = object.effects.effect(Doc::EffectKind::DropShadow);
    const Doc::Effect e = shadow ? *shadow
                                 : Doc::Effect::defaults(Doc::EffectKind::DropShadow);
    const QRectF box = object.box.normalized();
    const QPointF base = e.skewed ? QPointF(box.center().x(), box.bottom())
                                  : box.center();
    const QPointF origin = base + QPointF(e.offsetX, e.offsetY);
    QVector<QPointF> out;
    out.append(origin + QPointF(12.0 + e.blur, 0));                     // blur
    out.append(origin);                                                  // origin
    out.append(origin + QPointF(0, 12.0 + (1.0 - e.opacity) * 48.0));    // opacity
    out.append(origin + QPointF(-(12.0 + 24.0), 0));                     // colour
    out.append(origin
               + QPointF(box.width() / 2.0 * e.scaleX / 100.0,
                         box.height() / 2.0 * e.scaleY / 100.0));        // scaling
    return out;
}

bool CanvasView::colourPress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo || event->button() != Qt::LeftButton)
        return false;
    const bool fill = isFillTool() || isTransparencyTool();
    const bool shadow = m_tool == QLatin1String("shadow");
    if (!fill && !shadow)
        return false;

    // With nothing selected, the press selects what is under it — the tools
    // act on an object and clicking it is how you say which.
    QString id = colourTarget();
    if (id.isEmpty() || !hitsAtThisZoom(*m_publication->object(id), page)) {
        const QString hit = objectAt(page);
        if (!hit.isEmpty()) {
            setSelection({hit});
            id = colourTarget();
        }
    }
    if (id.isEmpty()) {
        // Nothing to drag a gradient across, but a click here still fills:
        // the bare page's background, or a part of an object the selection
        // hit test does not count, like the box behind artistic text
        // (JAN-1046). The release decides, as it does for a click on an
        // object.
        if (isFillTool()) {
            m_colourObject.clear();
            m_dragMoved = false;
            m_dragStartViewport = event->position().toPoint();
            m_drag = Drag::FillPath;
        }
        return true;
    }

    const PageObject *object = m_publication->object(id);
    if (!object)
        return true;
    m_colourObject = id;
    m_colourStart = *object;
    m_dragMoved = false;
    m_dragStartPage = page;
    m_dragStartViewport = event->position().toPoint();

    const double grab = kGrab / qMax(0.01, m_zoom);
    // A flat fill has a path but no handles on show, so it has none to grab
    // either: a click beside where an invisible one would be is a click to
    // fill, not a press on a handle nobody can see (JAN-1029).
    const bool gradient = isTransparencyTool() ? Ink::isGradient(object->transparency.type)
                                               : Ink::isGradient(object->fill.type);
    const QVector<QPointF> handles = shadow ? shadowHandles(*object)
                                            : (gradient ? fillHandles(*object)
                                                        : QVector<QPointF>());
    m_colourHandle = -1;
    for (int i = 0; i < handles.size(); ++i) {
        if (QLineF(handles[i], page).length() <= grab) {
            m_colourHandle = i;
            break;
        }
    }

    if (shadow) {
        m_drag = Drag::ShadowHandle;
        // A press anywhere on an object with no shadow gives it one, which is
        // what makes the Shadow tool a tool rather than a dialog.
        // It is applied without an undo entry of its own: the release commits
        // the press and the drag together, so adding a shadow and dragging it
        // into place is **one** entry, as every other gesture here is.
        if (!object->effects.effect(Doc::EffectKind::DropShadow)) {
            PageObject edited = *object;
            edited.effects.add(Doc::EffectKind::DropShadow);
            m_publication->updateObject(edited);
        }
        if (m_colourHandle < 0)
            m_colourHandle = 1; // the origin: dragging the object moves the shadow
        viewport()->update();
        return true;
    }

    if (m_colourHandle >= 0) {
        m_drag = Drag::FillHandle;
    } else {
        // "Click on the object for a new start handle and drag out a new fill
        // path" (`X9` p. 105). Or just click, which with the Fill tool fills
        // the object solid: the release decides which it was (JAN-1029).
        m_drag = Drag::FillPath;
    }
    viewport()->update();
    return true;
}

bool CanvasView::colourMove(QMouseEvent *event, const QPointF &page)
{
    if (m_drag != Drag::FillHandle && m_drag != Drag::FillPath
        && m_drag != Drag::ShadowHandle)
        return false;
    // The platform's drag distance, the one the right-button pan uses: a click
    // that wobbles a few pixels is still a click and fills (JAN-1029).
    if ((event->buttons() & Qt::LeftButton)
        && (event->position().toPoint() - m_dragStartViewport).manhattanLength()
               >= QApplication::startDragDistance())
        m_dragMoved = true;

    if (!m_publication || m_colourObject.isEmpty())
        return m_drag == Drag::FillPath; // a press on bare page: no gradient to drag
    const PageObject *live = m_publication->object(m_colourObject);
    if (!live)
        return true;

    PageObject edited = *live;
    const QRectF box = edited.box.normalized();
    // The pointer in the object's own unit box, with the object's rotation and
    // shear taken off — so a gradient dragged across a turned object follows
    // the pointer rather than the page.
    const QTransform inverse = edited.transform().inverted();
    const QPointF local = inverse.map(page);
    const QPointF unit(box.width() > 0 ? (local.x() - box.left()) / box.width() : 0,
                       box.height() > 0 ? (local.y() - box.top()) / box.height() : 0);

    if (m_drag == Drag::ShadowHandle) {
        Doc::Effect e = edited.effects.effect(Doc::EffectKind::DropShadow)
            ? *edited.effects.effect(Doc::EffectKind::DropShadow)
            : Doc::Effect::defaults(Doc::EffectKind::DropShadow);
        const QPointF base = e.skewed ? QPointF(box.center().x(), box.bottom())
                                      : box.center();
        const QPointF origin = base + QPointF(e.offsetX, e.offsetY);
        switch (m_colourHandle) {
        case 0: // blur: how far out the handle is dragged
            e.blur = qBound(0.0, QLineF(origin, page).length() - 12.0, 200.0);
            break;
        case 1: // the origin: the shadow's offset
            e.offsetX = page.x() - base.x();
            e.offsetY = page.y() - base.y();
            break;
        case 2: // opacity: down is more transparent
            e.opacity = qBound(0.0, 1.0 - (page.y() - origin.y() - 12.0) / 48.0, 1.0);
            break;
        case 3: // the colour handle is picked up rather than dragged (see
                // colourRelease), so dragging it does nothing
            break;
        case 4: // scaling, from the object's own half-size
            if (box.width() > 0)
                e.scaleX = qBound(10.0, (page.x() - origin.x()) / (box.width() / 2.0) * 100.0,
                                  400.0);
            if (box.height() > 0)
                e.scaleY = qBound(10.0,
                                  (page.y() - origin.y()) / (box.height() / 2.0) * 100.0,
                                  400.0);
            break;
        default:
            break;
        }
        edited.effects.set(e);
        m_publication->updateObject(edited);
        setFeedback(QStringLiteral("Shadow: %1pt blur, %2% opacity")
                                   .arg(qRound(e.blur))
                                   .arg(qRound(e.opacity * 100)));
        viewport()->update();
        return true;
    }

    const bool transparency = isTransparencyTool();
    // Under the drag threshold a press is still a click, and a click leaves
    // no gradient behind — not even one a hand's tremor long.
    if (m_drag == Drag::FillPath && !m_dragMoved)
        return true;
    if (m_drag == Drag::FillPath) {
        // Dragging across an object with no gradient gives it one: a linear
        // fill from its own colour to white, along the drag (`X9` p. 102).
        const QPointF from(box.width() > 0
                               ? (inverse.map(m_dragStartPage).x() - box.left()) / box.width()
                               : 0,
                           box.height() > 0
                               ? (inverse.map(m_dragStartPage).y() - box.top()) / box.height()
                               : 0);
        if (transparency) {
            Ink::Transparency t = edited.transparency;
            if (!Ink::isGradient(t.type))
                t = Ink::Transparency::gradient(Ink::FillType::Linear, 1.0, 0.0);
            t.path = {from, unit};
            edited.transparency = t;
        } else {
            Ink::Fill f = edited.fill;
            if (!Ink::isGradient(f.type)) {
                const Ink::Colour was = f.colour();
                f = Ink::Fill::gradient(Ink::FillType::Linear,
                                        was.isSet() ? was : Ink::Colour::grey(1.0),
                                        Ink::Colour::grey(0.0));
            }
            f.path = {from, unit};
            edited.fill = f;
        }
    } else {
        if (transparency) {
            QVector<QPointF> path = edited.transparency.effectivePath();
            if (m_colourHandle < path.size()) {
                path[m_colourHandle] = unit;
                edited.transparency.path = path;
            }
        } else {
            QVector<QPointF> path = edited.fill.effectivePath();
            if (m_colourHandle < path.size()) {
                path[m_colourHandle] = unit;
                edited.fill.path = path;
            }
        }
    }
    m_publication->updateObject(edited);
    setFeedback(transparency ? QStringLiteral("Transparency path")
                                        : QStringLiteral("Fill path"));
    viewport()->update();
    return true;
}

// ------------------------------------------------- click to fill (JAN-1046)
//
// A click with the Fill tool recolours what is under the pointer and nothing
// else, as a paint program's bucket does. JAN-1029's first version set the
// fill of whatever object the click hit, and an object's fill is its *box*:
// on Jan's cover the "6" is artistic text whose box is bigger than the page,
// so clicking the letter's black outline turned the whole page red behind it.
//
// So the question is asked of the pixels. Each object, topmost first, is
// drawn on its own into a few pixels round the pointer at the canvas's zoom;
// the first that leaves ink there is the one under the pointer. It is then
// drawn again without its fill, and without its line, to say which of its
// parts the ink was — the same "which part did you click" Inkscape's paint
// bucket answers for a vector drawing, answered here by the renderer itself
// rather than by a second copy of every object type's geometry.

namespace {

/** How many pixels across the probe is. Odd, so it has a centre pixel. */
constexpr int kProbe = 5;

struct ProbeInk
{
    int centre = 0; // alpha under the pointer itself
    int near = 0;   // the most alpha anywhere in the probe
};

/** @a o drawn alone into the probe round @a page at @a scale. Its effects,
 *  border and transparency are left off: a shadow is not the object, and a
 *  faint object is still the one under the pointer. */
ProbeInk probe(const Doc::Publication *publication, PageObject o, const QPointF &page,
               double scale)
{
    o.effects.on = false;
    o.border = Ink::Border();
    o.opacity = 1.0;
    o.transparency = Ink::Transparency();

    QImage image(kProbe, kProbe, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::TextAntialiasing, true);
        Render::Options options;
        options.scale = scale;
        options.origin = QPointF(kProbe / 2.0, kProbe / 2.0) - page * scale;
        options.frameEdges = false;
        options.flowIndicators = false;
        Render::paintObject(p, publication, o, options);
    }
    ProbeInk ink;
    ink.centre = qAlpha(image.pixel(kProbe / 2, kProbe / 2));
    for (int y = 0; y < kProbe; ++y)
        for (int x = 0; x < kProbe; ++x)
            ink.near = qMax(ink.near, qAlpha(image.pixel(x, y)));
    return ink;
}

} // namespace

CanvasView::FillTarget CanvasView::fillTargetAt(const QPointF &page) const
{
    FillTarget target;
    if (!m_publication)
        return target;
    const double s = scale();
    const QVector<PageObject> objects = m_publication->isEditingMaster()
        ? m_publication->objects()
        : m_publication->objectsInPaintOrder(m_publication->currentPageIndex());

    // Two passes: ink right under the pointer first, then ink a pixel or two
    // away, so that a hairline does not have to be hit dead on — but a
    // hairline beside a filled shape loses to the shape the pointer is in.
    for (const bool exact : {true, false}) {
        const auto inked = [&](const PageObject &o) {
            const ProbeInk ink = probe(m_publication, o, page, s);
            return exact ? ink.centre >= 128 : ink.near >= 64;
        };
        for (int i = objects.size() - 1; i >= 0; --i) {
            const PageObject &o = objects.at(i);
            if (o.hidden || !m_publication->isSelectable(o))
                continue;
            // The cheap no first: nowhere near the object's box, or its
            // letters for artistic text, which overhang the box at will.
            const double pad = o.line.width + kProbe / qMax(0.01, s);
            if (!o.bounds().adjusted(-pad, -pad, pad, pad).contains(page)
                && !m_publication->hits(o, page))
                continue;
            // Inside a letter and not on its ink is the letter's inside,
            // whatever shows there — the text's box, or what is under it.
            const auto inside = [&] {
                if (exact) {
                    const QPainterPath region = letterInterior(o, page);
                    if (!region.isEmpty()) {
                        target.objectId = o.id;
                        target.part = FillTarget::Part::Enclosed;
                        target.region = region;
                        return true;
                    }
                }
                return false;
            };
            if (!inked(o)) {
                if (inside())
                    return target;
                // A transparent pixel of the picture being worked on is still
                // that picture's, as an empty pixel of PhotoCraft's active
                // layer takes its paint bucket (JAN-1058): selected, or with
                // ants on it. Any other picture's transparency is a window
                // onto what is under it, and the click goes through.
                if (exact && o.type == Doc::ObjectType::Picture && !o.source.isEmpty()
                    && (m_selection.contains(o.id) || m_pixelPicture == o.id)) {
                    const PicturePixels pixels = picturePixels(o);
                    const QPointF at = pixels.pageToPixel.map(page);
                    if (!pixels.image.isNull() && pixels.visible.contains(page)
                        && pixels.image.rect().contains(
                            QPoint(int(std::floor(at.x())), int(std::floor(at.y()))))) {
                        target.objectId = o.id;
                        target.part = FillTarget::Part::Picture;
                        return target;
                    }
                }
                continue;
            }

            target.objectId = o.id;
            PageObject bare = o;
            bare.fill = Ink::Fill::none();
            if (!inked(bare)) {
                if (inside())
                    return target;
                target.part = FillTarget::Part::Fill;
                return target;
            }
            bare.line = Ink::Stroke::none();
            const bool content = inked(bare);
            switch (o.type) {
            case Doc::ObjectType::TextFrame:
            case Doc::ObjectType::ArtisticText:
                target.part = content ? FillTarget::Part::Text : FillTarget::Part::Line;
                break;
            case Doc::ObjectType::Picture:
                // An empty frame draws its grey cross with no fill; that is
                // the frame, and the frame's fill is what a click there sets.
                target.part = !content           ? FillTarget::Part::Line
                    : o.source.isEmpty()         ? FillTarget::Part::Fill
                                                 : FillTarget::Part::Picture;
                break;
            default:
                // A table's cells, a chart's bars, a QR code's modules: their
                // colours are their own, so a click on them sets the object's
                // fill as it did before.
                target.part = content ? FillTarget::Part::Fill : FillTarget::Part::Line;
                break;
            }
            return target;
        }
    }
    return target; // the bare page
}

bool CanvasView::clickFill(const QPointF &page, const Ink::Colour &colour)
{
    if (!m_publication || !m_undo || m_viewMode == ViewMode::Booklet)
        return false;
    const FillTarget target = fillTargetAt(page);
    if (target.part == FillTarget::Part::Page)
        return fillPage(colour);

    const PageObject *object = m_publication->object(target.objectId);
    if (!object)
        return false;
    if (object->locked) {
        setFeedback(QStringLiteral("That object is locked"));
        return true;
    }
    // The object is selected, as JAN-1029's click did: it is how the bar's
    // other controls come to show what was just filled.
    if (!m_selection.contains(object->id))
        setSelection({object->id});

    switch (target.part) {
    case FillTarget::Part::Enclosed:
        return fillRegion(*object, target.region, colour);
    case FillTarget::Part::Text:
        return fillLetters(*object, page, colour);
    case FillTarget::Part::Picture:
        return fillPicture(*object, page, colour);
    default:
        break;
    }

    const bool line = target.part == FillTarget::Part::Line;
    PageObject edited = *object;
    const Ink::Context ink = m_publication->inkContext();
    const QColor was = Ink::display(line ? object->line.colour() : object->fill.colour(), ink);
    if (line)
        edited.line.fill = Ink::Fill::solid(colour);
    else
        edited.fill = Ink::Fill::solid(colour);
    // Contiguous off takes every matching colour in what was clicked: the
    // other of the object's two parts too, when it is the same colour.
    if (!m_fillContiguous) {
        if (line && object->fill.isSet()
            && Pic::coloursMatch(Ink::display(object->fill.colour(), ink), was, m_fillTolerance))
            edited.fill = Ink::Fill::solid(colour);
        if (!line && object->line.isSet()
            && Pic::coloursMatch(Ink::display(object->line.colour(), ink), was, m_fillTolerance))
            edited.line.fill = Ink::Fill::solid(colour);
    }
    if (edited.toJson() == object->toJson())
        return true;
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(line ? QStringLiteral("Line Colour") : QStringLiteral("Fill Colour"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::fillLetters(const PageObject &object, const QPointF &page,
                             const Ink::Colour &colour)
{
    const Text::Story *story =
        object.storyId.isEmpty() ? nullptr : m_publication->story(object.storyId);
    const Text::FrameResult *frame =
        story && !object.path.isOn() ? m_publication->layoutFor(object.storyId).frame(object.id)
                                     : nullptr;
    Text::CharFormat format;
    format.colour = colour;

    if (!story || !frame) {
        // A field object's one string, or text on a path, which has no lines
        // to find a letter on: its text is recoloured as a whole.
        m_undo->begin();
        if (story) {
            m_publication->applyCharFormatToStories({object.storyId}, format);
        } else {
            PageObject edited = object;
            edited.style.colour = colour;
            m_publication->updateObject(edited);
        }
        m_undo->commit(QStringLiteral("Text Colour"));
        m_undo->breakMerge();
        viewport()->update();
        return true;
    }

    // The letter under the pointer, found the way Publication::hits() finds
    // that there is one: each glyph's outline, in the object's own unrotated
    // coordinates, with a couple of points of slack.
    const QPointF local = object.transform().inverted().map(page);
    constexpr double kOver = 16.0; // TextOutline's oversample, for the same reason
    const Text::Item *hitItem = nullptr;
    int hitOffset = -1;
    double nearest = std::numeric_limits<double>::max();
    for (const Text::Line &line : frame->lines) {
        for (const Text::Item &item : line.items) {
            if (item.isSpace || item.isTab || !item.anchoredObject.isEmpty()
                || !item.noteId.isEmpty() || item.text.isEmpty())
                continue;
            const QFont font = item.format.font(kOver);
            const QFontMetricsF metrics(font);
            const double y = line.baseline + item.format.baselineOffset();
            for (int k = 0; k < item.text.size(); ++k) {
                if (item.text.at(k).isLowSurrogate())
                    continue;
                const int units = item.text.at(k).isHighSurrogate() ? 2 : 1;
                const double x = item.x + metrics.horizontalAdvance(item.text.left(k)) / kOver;
                QPainterPath glyph;
                glyph.addText(QPointF(x, y) * kOver, font, item.text.mid(k, units));
                glyph = QTransform::fromScale(1.0 / kOver, 1.0 / kOver).map(glyph);
                const QRectF r = glyph.boundingRect();
                const double d = r.contains(local)
                    ? 0.0
                    : QLineF(local, QPointF(qBound(r.left(), local.x(), r.right()),
                                            qBound(r.top(), local.y(), r.bottom())))
                          .length();
                bool on = false;
                for (const QPointF &nudge : {QPointF(0, 0), QPointF(-2, 0), QPointF(2, 0),
                                             QPointF(0, -2), QPointF(0, 2)})
                    on = on || glyph.contains(local + nudge);
                if (on || d < nearest) {
                    hitItem = &item;
                    hitOffset = qMin(item.start + k, item.start + item.length - 1);
                    nearest = on ? -1.0 : d;
                }
                if (on)
                    break;
            }
            if (nearest < 0)
                break;
        }
        if (nearest < 0)
            break;
    }
    if (!hitItem)
        return false;

    Text::Story copy = *story;
    if (m_fillContiguous) {
        // One letter: in a paint program each letter is an island of its own.
        copy.applyCharFormat(Text::Range(Text::Caret{hitItem->paragraph, hitOffset},
                                         Text::Caret{hitItem->paragraph, hitOffset + 1}),
                             format);
    } else {
        // Every letter in the story drawn in the clicked one's colour.
        const Ink::Context ink = m_publication->inkContext();
        const QColor was = Ink::display(hitItem->format.colour, ink);
        for (const Text::FrameResult &f : m_publication->layoutFor(object.storyId).frames)
            for (const Text::Line &line : f.lines)
                for (const Text::Item &item : line.items) {
                    if (item.isSpace || item.isTab || !item.anchoredObject.isEmpty()
                        || !Pic::coloursMatch(Ink::display(item.format.colour, ink), was,
                                              m_fillTolerance))
                        continue;
                    copy.applyCharFormat(
                        Text::Range(Text::Caret{item.paragraph, item.start},
                                    Text::Caret{item.paragraph, item.start + item.length}),
                        format);
                }
    }
    m_undo->begin();
    m_publication->setStory(copy);
    m_publication->applyAutofit(object.storyId);
    m_publication->placeAnchoredObjects(object.storyId);
    m_undo->commit(QStringLiteral("Text Colour"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::explainHiddenFill(const QStringList &ids)
{
    if (!m_publication)
        return false;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || o->type != Doc::ObjectType::Picture || o->source.isEmpty())
            continue;
        // The frame's fill goes down under the picture (Render.cpp), so it
        // shows wherever the picture does not: beside a letterboxed one, and
        // through a transparent one. Only a picture that covers every point
        // of its frame with solid pixels hides it all.
        const QRectF frame(QPointF(0, 0), o->box.normalized().size());
        const QRectF content =
            Pic::contentRect(frame, Doc::pictureNaturalSize(m_publication, *o), o->picture);
        if (!qFuzzyIsNull(o->picture.straighten) || o->picture.cutout.isOn()
            || !content.adjusted(-0.01, -0.01, 0.01, 0.01).contains(frame))
            continue;
        const QImage image = Doc::pictureBits(m_publication, *o).image;
        if (image.isNull())
            continue;
        if (image.hasAlphaChannel()) {
            const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
            bool opaque = true;
            for (int y = 0; y < argb.height() && opaque; ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
                for (int x = 0; x < argb.width() && opaque; ++x)
                    opaque = qAlpha(line[x]) == 255;
            }
            if (!opaque)
                continue;
        }
        Q_EMIT hint(QStringLiteral(
            "The picture covers the whole of its frame, so the frame's fill is behind it "
            "and cannot show. To colour the page beside the picture, click there with the "
            "Fill tool, or drag the frame's edge over it."));
        return true;
    }
    return false;
}

bool CanvasView::fillPicture(const PageObject &object, const QPointF &page,
                             const Ink::Colour &colour)
{
    PicturePixels pixels = picturePixels(object);
    if (pixels.image.isNull())
        return false;
    const QPointF pixel = pixels.pageToPixel.map(page);
    const QPoint seed(int(std::floor(pixel.x())), int(std::floor(pixel.y())));

    // With marching ants on this picture the fill keeps inside them, as
    // Pinta's does (JAN-1047); a click outside them changes nothing.
    const QImage mask = pixelMask(object, pixels);
    if (!mask.isNull() && (!mask.rect().contains(seed) || mask.constScanLine(seed.y())[seed.x()] < 128)) {
        Q_EMIT hint(QStringLiteral("That is outside the selection. Click inside the marching "
                                   "ants, or press Esc to deselect."));
        return true;
    }

    const QColor paint = Ink::display(colour, m_publication->inkContext());
    if (Pic::floodFill(pixels.image, seed, paint, m_fillTolerance, m_fillContiguous,
                       mask.isNull() ? nullptr : &mask, m_fillAntiAlias)
        == 0)
        return true;
    return replacePicture(object, pixels.image, QStringLiteral("Fill Picture"));
}

QPainterPath CanvasView::letterInterior(const PageObject &object, const QPointF &page) const
{
    if ((object.type != Doc::ObjectType::ArtisticText
         && object.type != Doc::ObjectType::TextFrame)
        || object.storyId.isEmpty() || object.path.isOn())
        return {};
    const Text::FrameResult *frame = m_publication->layoutFor(object.storyId).frame(object.id);
    if (!frame)
        return {};
    bool invertible = false;
    const QTransform toPage = object.transform();
    const QTransform back = toPage.inverted(&invertible);
    if (!invertible)
        return {};
    const QPointF local = back.map(page);

    QPainterPath letters;
    letters.setFillRule(Qt::WindingFill);
    for (const Text::Line &line : frame->lines) {
        // Generous: an artistic letter overhangs its line's box.
        if (line.width > 0
            && line.rect().adjusted(-line.height, -line.height, line.height, line.height)
                   .contains(local))
            letters.addPath(Text::glyphOutline(line));
    }
    if (letters.isEmpty() || letters.contains(local))
        return {};

    // The letters' contours one by one, curves kept: an outline face's "6" is
    // an outer edge and an inner edge round its stroke, and the same again
    // round the loop at its foot.
    QVector<QPainterPath> contours;
    for (int i = 0; i < letters.elementCount(); ++i) {
        const QPainterPath::Element e = letters.elementAt(i);
        if (e.isMoveTo()) {
            contours.append(QPainterPath(QPointF(e.x, e.y)));
        } else if (contours.isEmpty()) {
            continue;
        } else if (e.isLineTo()) {
            contours.last().lineTo(e.x, e.y);
        } else if (e.isCurveTo() && i + 2 < letters.elementCount()) {
            const QPainterPath::Element c2 = letters.elementAt(i + 1);
            const QPainterPath::Element end = letters.elementAt(i + 2);
            contours.last().cubicTo(QPointF(e.x, e.y), QPointF(c2.x, c2.y),
                                    QPointF(end.x, end.y));
            i += 2;
        }
    }
    const auto area = [](const QPainterPath &p) {
        const QRectF r = p.boundingRect();
        return r.width() * r.height();
    };
    // Contours of a letter never cross, so one inside another is told by a
    // point of it and its bounds.
    const auto within = [](const QPainterPath &inner, const QPainterPath &outer) {
        return outer.boundingRect().contains(inner.boundingRect())
            && outer.contains(inner.pointAtPercent(0));
    };

    // The innermost contour round the point is the region's outer edge...
    int edge = -1;
    for (int i = 0; i < contours.size(); ++i) {
        contours[i].closeSubpath();
        if (contours.at(i).contains(local)
            && (edge < 0 || area(contours.at(i)) < area(contours.at(edge))))
            edge = i;
    }
    if (edge < 0)
        return {};
    // ...and the contours directly inside it are holes in it: the loop of the
    // "6" sits in its hollow and is not part of it. Even-odd over the edge
    // and its direct children is exactly that, with the curves intact.
    QPainterPath region = contours.at(edge);
    region.setFillRule(Qt::OddEvenFill);
    for (int i = 0; i < contours.size(); ++i) {
        if (i == edge || !within(contours.at(i), contours.at(edge)))
            continue;
        bool direct = true;
        for (int j = 0; j < contours.size() && direct; ++j)
            direct = j == i || j == edge || !within(contours.at(i), contours.at(j))
                || !within(contours.at(j), contours.at(edge));
        if (direct)
            region.addPath(contours.at(i));
    }
    return toPage.map(region);
}

bool CanvasView::fillRegion(const PageObject &object, const QPainterPath &region,
                            const Ink::Colour &colour)
{
    // What Inkscape's paint bucket does with a closed area: a new filled
    // shape, exactly the area, rather than a property of something that
    // happens to be underneath. It goes just above the text, where the box
    // behind the letters cannot hide it, and holds no ink of the letters, so
    // it covers nothing.
    //
    // The id is copied first: @a object is usually a reference into the
    // page's own list, which addObject() can reallocate. Read after that, it
    // matched nothing, the shape stayed on top of everything and covered the
    // logo over Jan's "6" (JAN-1102).
    const QString above = object.id;
    PageObject inside;
    inside.type = Doc::ObjectType::Curves;
    inside.layerId = object.layerId;
    inside.curve = Doc::Curve::fromPath(region);
    inside.curve.fillRule = Qt::OddEvenFill;
    const QRectF bounds = inside.curve.bounds();
    inside.curve.normalise();
    inside.box = bounds;
    inside.fill = Ink::Fill::solid(colour);
    inside.line = Ink::Stroke::none();

    m_undo->begin();
    const QString id = m_publication->addObject(inside);
    const QVector<PageObject> &objects = m_publication->objects();
    for (int i = 0; i < objects.size(); ++i) {
        if (objects.at(i).id == above) {
            m_publication->reorderObject(id, i + 1);
            break;
        }
    }
    m_undo->commit(QStringLiteral("Fill Region"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::fillPage(const Ink::Colour &colour)
{
    // The page has no colour of its own in this model, and giving it one
    // would be a file-format change every exporter would have to learn. A
    // page's background in a layout program is an object at the back that
    // covers the page and its bleed, and that is what a click on bare page
    // makes — the next click on it recolours it like any other fill.
    const Doc::PageSetup setup = m_publication->setup();
    if (setup.width <= 0 || setup.height <= 0)
        return false;
    // A page's own objects are drawn over its master's, so a background made
    // on the page would hide whatever the master puts there. That page's
    // background belongs on the master, where the same click makes it.
    if (!m_publication->isEditingMaster()) {
        for (const PageObject &o :
             m_publication->masterObjectsForPage(m_publication->currentPageIndex())) {
            if (!o.hidden) {
                setFeedback(QStringLiteral("This page shows its master page's objects: "
                                           "fill the background on the master instead"));
                return true;
            }
        }
    }
    PageObject background;
    background.type = Doc::ObjectType::Rectangle;
    background.box = QRectF(-setup.bleed, -setup.bleed, setup.width + 2 * setup.bleed,
                            setup.height + 2 * setup.bleed);
    background.fill = Ink::Fill::solid(colour);
    background.line = Ink::Stroke::none();
    m_undo->begin();
    const QString id = m_publication->addObject(background);
    m_publication->reorderObject(id, 0);
    m_undo->commit(QStringLiteral("Page Background"));
    m_undo->breakMerge();
    setSelection({id});
    viewport()->update();
    return true;
}

bool CanvasView::colourRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    if (m_drag != Drag::FillHandle && m_drag != Drag::FillPath
        && m_drag != Drag::ShadowHandle)
        return false;

    const Drag was = m_drag;
    m_drag = Drag::None;
    setFeedback(QString());

    // A Fill tool press that never became a drag was a click: fill the object
    // with the foreground colour (JAN-1029). colourMove() changed nothing
    // under the threshold, so there is no half-made gradient to put back.
    if (was == Drag::FillPath && !m_dragMoved && isFillTool()) {
        m_colourObject.clear();
        clickFill(page, m_fillForeground);
        return true;
    }

    if (!m_publication || !m_undo || m_colourObject.isEmpty()) {
        m_colourObject.clear();
        m_colourHandle = -1;
        return true;
    }

    const PageObject *live = m_publication->object(m_colourObject);
    if (live && live->toJson() != m_colourStart.toJson()) {
        // The press and the drag have been changing the object as they went,
        // so the undo entry is made by putting it back as it was and doing it
        // once: one entry for one gesture, which is what the census asserts of
        // every gesture on this canvas — and it covers the press that added a
        // shadow as well as the drag that moved it.
        const PageObject after = *live;
        m_publication->updateObject(m_colourStart);
        m_undo->begin();
        m_publication->updateObject(after);
        m_undo->commit(was == Drag::ShadowHandle
                           ? QStringLiteral("Shadow")
                           : (isTransparencyTool() ? QStringLiteral("Transparency Path")
                                                   : QStringLiteral("Fill Path")));
        m_undo->breakMerge();
    }

    m_colourObject.clear();
    // The handle stays selected after the drag: §9.26's Key Colour acts on
    // "the selected gradient stop", and letting go of a handle is how one is
    // selected.
    viewport()->update();
    return true;
}

void CanvasView::paintColourTools(QPainter &p)
{
    if (!m_publication)
        return;
    const bool fill = isFillTool() || isTransparencyTool();
    const bool shadow = m_tool == QLatin1String("shadow");
    if (!fill && !shadow)
        return;
    const QString id = colourTarget();
    if (id.isEmpty())
        return;
    const PageObject *object = m_publication->object(id);
    if (!object)
        return;

    const QColor accent = token("selection", QColor("#2f6fd0"));
    const QColor path = token("fill-path", QColor("#1b2026"));

    if (fill) {
        const bool transparency = isTransparencyTool();
        const bool have = transparency ? Ink::isGradient(object->transparency.type)
                                       : Ink::isGradient(object->fill.type);
        if (!have) {
            // Nothing to show yet: the hint bar says what to do, and the
            // object is outlined so it is clear which one the drag will
            // affect.
            QPen pen(accent);
            pen.setStyle(Qt::DashLine);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(toViewport(object->bounds()));
            return;
        }
        const QVector<QPointF> handles = fillHandles(*object);
        QPen pen(path);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        // The path as a line through its handles, which is what makes a
        // two-line radial path read as two lines (`X9` p. 105).
        for (int i = 1; i < handles.size(); ++i) {
            if (i == 2 && handles.size() == 3) {
                // The second axis runs from the centre, not from the first
                // handle: the path is a Y and not a Z.
                p.drawLine(toViewport(handles[0]), toViewport(handles[2]));
                continue;
            }
            p.drawLine(toViewport(handles[i - 1]), toViewport(handles[i]));
        }
        for (int i = 0; i < handles.size(); ++i) {
            const QPointF v = toViewport(handles[i]);
            p.setBrush(i == 0 ? QBrush(Qt::white) : QBrush(accent));
            p.setPen(QPen(path, i == m_colourHandle ? 2 : 1));
            p.drawEllipse(v, 4.5, 4.5);
        }
        return;
    }

    // The Shadow tool's five.
    const QVector<QPointF> handles = shadowHandles(*object);
    static const char *const names[] = {"blur", "origin", "opacity", "colour", "scale"};
    QPen pen(path);
    pen.setWidth(1);
    p.setPen(pen);
    p.drawLine(toViewport(handles[1]), toViewport(handles[0]));
    p.drawLine(toViewport(handles[1]), toViewport(handles[2]));
    p.drawLine(toViewport(handles[1]), toViewport(handles[3]));
    p.drawLine(toViewport(handles[1]), toViewport(handles[4]));
    for (int i = 0; i < handles.size(); ++i) {
        const QPointF v = toViewport(handles[i]);
        p.setPen(QPen(path, i == m_colourHandle ? 2 : 1));
        if (i == 3) {
            // The colour handle shows the shadow's colour, which is also how
            // it is changed: pick a colour while the tool is armed (`X5`
            // p. 207).
            const Doc::Effect *e = object->effects.effect(Doc::EffectKind::DropShadow);
            const QColor shown = e ? Ink::display(e->colour, m_publication->inkContext())
                                   : QColor(Qt::gray);
            p.setBrush(shown.isValid() ? shown : QColor(Qt::gray));
        } else {
            p.setBrush(i == 1 ? QBrush(Qt::white) : QBrush(accent));
        }
        p.drawEllipse(v, 4.5, 4.5);
        p.setPen(QPen(token("text-muted", QColor("#5a646f"))));
        p.drawText(v + QPointF(7, -6), QString::fromLatin1(names[i]));
    }
}

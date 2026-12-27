#include "CanvasView.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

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
    if (id.isEmpty() || !m_publication->hits(*m_publication->object(id), page)) {
        const QString hit = objectAt(page);
        if (!hit.isEmpty()) {
            setSelection({hit});
            id = colourTarget();
        }
    }
    if (id.isEmpty())
        return true; // the tool took the click; there is nothing to apply it to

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
    if (!m_publication || m_colourObject.isEmpty())
        return false;
    const PageObject *live = m_publication->object(m_colourObject);
    if (!live)
        return true;

    // The platform's drag distance, the one the right-button pan uses: a click
    // that wobbles a few pixels is still a click and fills (JAN-1029).
    if ((event->buttons() & Qt::LeftButton)
        && (event->position().toPoint() - m_dragStartViewport).manhattanLength()
               >= QApplication::startDragDistance())
        m_dragMoved = true;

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

bool CanvasView::clickFill(const QPointF &page, const Ink::Colour &colour)
{
    if (!m_publication || !m_undo || m_viewMode == ViewMode::Booklet)
        return false;
    // The object under the pointer, selected or not — the same choice the
    // press makes, so a click fills what it was on.
    QString id = colourTarget();
    if (id.isEmpty() || !m_publication->hits(*m_publication->object(id), page)) {
        const QString hit = objectAt(page);
        if (hit.isEmpty())
            return false;
        setSelection({hit});
        id = colourTarget();
        if (id.isEmpty() || !m_publication->hits(*m_publication->object(id), page))
            return false;
    }
    const PageObject *object = m_publication->object(id);
    PageObject edited = *object;
    edited.fill = Ink::Fill::solid(colour);
    if (edited.fill == object->fill)
        return true;
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Fill Colour"));
    m_undo->breakMerge();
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

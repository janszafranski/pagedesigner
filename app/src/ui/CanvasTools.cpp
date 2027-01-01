#include "CanvasView.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "ToolCursors.h"

#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <cmath>

// The `P4` canvas: the Pencil, the Pen, the Straight Line, the Smart Shapes
// and their slider handles, node editing, the mesh warp, the Rotate tool and
// the Lasso.
//
// This is CanvasView's second half, the way TextFlow.cpp is Publication's
// third: the same class, split by subject. Everything here goes through the
// publication's own operations — nothing reaches into a page's object list —
// and everything that changes the document is wrapped in one undo entry, which
// is what the census test in app/tests/window/objects-undo.cpp checks for.
using Doc::Curve;
using Doc::CurveNode;
using Doc::Mesh;
using Doc::NodeType;
using Doc::ObjectType;
using Doc::PageObject;
using Doc::Subpath;

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

QColor colourForNode(NodeType type)
{
    switch (type) {
    case NodeType::Smooth:
        return token("node-smooth", QColor("#2f6fd0"));
    case NodeType::Symmetric:
        return token("node-symmetric", QColor("#2f7d4f"));
    case NodeType::Sharp:
        break;
    }
    return token("node-sharp", QColor("#d8453c"));
}

/** A point as the status bar would read it, for the live feedback label.
 *  @a scale is the publication's, so a 1:50 drawing's feedback is the
 *  drawing's measurement and not the paper's. */
QString readout(const QPointF &at, Units::Unit unit, double scale = 1.0)
{
    return QStringLiteral("%1, %2")
        .arg(Units::format(at.x(), unit, false, scale),
             Units::format(at.y(), unit, true, scale));
}

/** @a degrees rounded to the nearest multiple of @a increment. Zero is free. */
double constrained(double degrees, double increment)
{
    if (increment <= 0)
        return degrees;
    return qRound(degrees / increment) * increment;
}

/** @a to moved onto the nearest ray of @a increment degrees from @a from —
 *  the Straight Line tool's Shift-drag. */
QPointF constrainLine(const QPointF &from, const QPointF &to, double increment)
{
    if (increment <= 0)
        return to;
    const QPointF delta = to - from;
    const double length = std::hypot(delta.x(), delta.y());
    if (qFuzzyIsNull(length))
        return to;
    const double angle = qRadiansToDegrees(std::atan2(delta.y(), delta.x()));
    const double snapped = qDegreesToRadians(constrained(angle, increment));
    return from + QPointF(length * std::cos(snapped), length * std::sin(snapped));
}

} // namespace

double CanvasView::softSnapAngle(double degrees)
{
    const double square = std::round(degrees / 90.0) * 90.0;
    // + 0.0 so a catch on zero from below is 0 and not -0.
    return std::abs(degrees - square) <= 1.0 ? square + 0.0 : degrees;
}

// ------------------------------------------------------------- the settings ---

void CanvasView::setShapeId(const QString &id)
{
    if (id.isEmpty())
        return;
    m_shapeId = id;
}

void CanvasView::setPencilSmoothness(double smoothness)
{
    m_pencilSmoothness = qBound(0.0, smoothness, 1.0);
}

void CanvasView::setPenSegment(const QString &mode)
{
    m_penSegment = mode;
}

void CanvasView::setConstrainAngle(double degrees)
{
    m_constrain = qBound(0.0, degrees, 180.0);
}

void CanvasView::setFeedback(const QString &text)
{
    if (m_feedback == text)
        return;
    m_feedback = text;
    viewport()->update();
    // The canvas draws it beside the pointer; the window puts it on the
    // Hintline as well, which is the surface X9 reports tool feedback on and
    // the one a hand on the mouse is not covering up.
    Q_EMIT feedbackChanged(m_feedback);
}

QPointF CanvasView::snapPoint(const QPointF &page)
{
    return page + snapDelta(QRectF(page, QSizeF(0, 0)), m_selection);
}

// ------------------------------------------------------------- Smart Shapes ---

bool CanvasView::swapShape(const QString &id)
{
    if (!m_publication || !m_undo || id.isEmpty())
        return false;
    QStringList changed;
    for (const QString &objectId : m_selection) {
        const PageObject *o = m_publication->object(objectId);
        if (o && o->type == ObjectType::SmartShape && !o->locked && o->shapeId != id)
            changed.append(objectId);
    }
    if (changed.isEmpty())
        return false;

    m_undo->begin();
    for (const QString &objectId : changed) {
        PageObject next = *m_publication->object(objectId);
        next.shapeId = id;
        // The new shape's own parameters, not the old shape's numbers read as
        // though they meant the same thing. They are all 0…1 and they would
        // all "work", which is exactly why this has to be deliberate.
        next.shapeParameters = Doc::Shapes::defaults(id);
        m_publication->updateObject(next);
    }
    m_undo->commit(QStringLiteral("Change Shape"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::setShapeParameter(int index, double value)
{
    if (!m_publication || !m_undo || index < 0)
        return false;
    QStringList changed;
    for (const QString &objectId : m_selection) {
        const PageObject *o = m_publication->object(objectId);
        if (o && o->type == ObjectType::SmartShape && !o->locked
            && index < Doc::Shapes::parameterCount(o->shapeId))
            changed.append(objectId);
    }
    if (changed.isEmpty())
        return false;

    m_undo->begin();
    for (const QString &objectId : changed) {
        PageObject next = *m_publication->object(objectId);
        while (next.shapeParameters.size() <= index)
            next.shapeParameters.append(0.5);
        next.shapeParameters[index] = qBound(0.0, value, 1.0);
        m_publication->updateObject(next);
    }
    m_undo->commit(QStringLiteral("Modify Shape"),
                   QStringLiteral("shape:%1:%2").arg(index).arg(changed.join(QLatin1Char(','))));
    viewport()->update();
    return true;
}

// ------------------------------------------------------------ node editing ---

QString CanvasView::overlayObject() const
{
    if (!m_publication || m_selection.size() != 1)
        return {};
    const PageObject *o = m_publication->object(m_selection.first());
    if (!o || o->locked)
        return {};
    return o->id;
}

QString CanvasView::nodeEditTarget() const
{
    if (m_tool != QLatin1String("pointer"))
        return {};
    const QString id = overlayObject();
    const PageObject *o = id.isEmpty() ? nullptr : m_publication->object(id);
    return o && o->type == ObjectType::Curves ? id : QString();
}

QString CanvasView::warpTarget() const
{
    if (m_tool != QLatin1String("mesh-warp"))
        return {};
    return overlayObject();
}

void CanvasView::setNodeSelection(const QVector<int> &nodes)
{
    QVector<int> live;
    const QString target = nodeEditTarget();
    const PageObject *o = target.isEmpty() ? nullptr : m_publication->object(target);
    if (o) {
        for (int index : nodes) {
            if (index >= 0 && index < o->curve.nodeCount() && !live.contains(index))
                live.append(index);
        }
    }
    std::sort(live.begin(), live.end());
    if (live == m_nodeSelection)
        return;
    m_nodeSelection = live;
    viewport()->update();
    Q_EMIT selectionChanged();
}

void CanvasView::selectAllNodes()
{
    const QString target = nodeEditTarget();
    const PageObject *o = target.isEmpty() ? nullptr : m_publication->object(target);
    if (!o)
        return;
    QVector<int> all;
    for (int i = 0; i < o->curve.nodeCount(); ++i)
        all.append(i);
    setNodeSelection(all);
}

bool CanvasView::commitCurve(const Curve &edit, const QString &name)
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || !m_undo)
        return false;
    const PageObject *current = m_publication->object(target);
    if (!current)
        return false;

    PageObject next = *current;
    next.curve = edit;
    if (next.curve.isEmpty()) {
        // Every node gone means the object is gone: an empty curve is not an
        // object with nothing in it, it is nothing.
        m_undo->begin();
        m_publication->removeObject(target);
        m_undo->commit(name);
        m_undo->breakMerge();
        setNodeSelection({});
        clearSelection();
        return true;
    }

    // The box is the curve's bounding box, so editing a node moves it. Without
    // this the handles drift away from the curve and a resize scales from the
    // wrong place.
    const QRectF was = next.box.normalized();
    const QPointF shift = next.curve.normalise();
    next.box = QRectF(was.topLeft() - shift, next.curve.bounds().size());

    m_undo->begin();
    m_publication->updateObject(next);
    m_undo->commit(name, QStringLiteral("node:") + target);
    viewport()->update();
    return true;
}

bool CanvasView::setSelectedNodeType(NodeType type)
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    for (int index : m_nodeSelection)
        edit.setNodeType(index, type);
    const bool done = commitCurve(edit, QStringLiteral("Change Node Type"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::addNodeToSelectedSegment()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    // A node is added after the selected one, half way along the segment that
    // leaves it — which is what the button on §9.25 can mean with no pointer
    // to aim with.
    int subpath = 0;
    int within = 0;
    if (!edit.locate(m_nodeSelection.first(), &subpath, &within))
        return false;
    const int added = edit.addNode(subpath, within, 0.5);
    if (added < 0)
        return false;
    if (!commitCurve(edit, QStringLiteral("Add Node")))
        return false;
    m_undo->breakMerge();
    setNodeSelection({added});
    return true;
}

bool CanvasView::deleteSelectedNodes()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    // Highest index first, so removing one does not renumber the next.
    QVector<int> order = m_nodeSelection;
    std::sort(order.begin(), order.end(), std::greater<int>());
    for (int index : order)
        edit.deleteNode(index);
    setNodeSelection({});
    const bool done = commitCurve(edit, QStringLiteral("Delete Node"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::joinSelectedNodes()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.size() != 2)
        return false;
    Curve edit = m_publication->object(target)->curve;
    if (!edit.joinNodes(m_nodeSelection.at(0), m_nodeSelection.at(1)))
        return false;
    setNodeSelection({});
    const bool done = commitCurve(edit, QStringLiteral("Join Nodes"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::breakSelectedCurve()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.size() != 1)
        return false;
    Curve edit = m_publication->object(target)->curve;
    if (!edit.breakAt(m_nodeSelection.first()))
        return false;
    const bool done = commitCurve(edit, QStringLiteral("Break Curve"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::closeSelectedCurve()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    const int at = m_nodeSelection.isEmpty() ? 0 : m_nodeSelection.first();
    if (!edit.closeSubpath(at))
        return false;
    const bool done = commitCurve(edit, QStringLiteral("Close Curve"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::reverseSelectedCurve()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    if (!edit.reverse(m_nodeSelection.isEmpty() ? 0 : m_nodeSelection.first()))
        return false;
    const bool done = commitCurve(edit, QStringLiteral("Reverse Curve"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::smoothSelectedNodes()
{
    const QString target = nodeEditTarget();
    if (target.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    QVector<int> which = m_nodeSelection;
    if (which.isEmpty()) {
        for (int i = 0; i < edit.nodeCount(); ++i)
            which.append(i);
    }
    if (!edit.smooth(which))
        return false;
    const bool done = commitCurve(edit, QStringLiteral("Smooth Nodes"));
    if (done)
        m_undo->breakMerge();
    return done;
}

QPointF CanvasView::selectedNodePosition() const
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.isEmpty())
        return {};
    const PageObject *o = m_publication->object(target);
    const CurveNode *node = o->curve.node(m_nodeSelection.first());
    return node ? node->point + o->box.normalized().topLeft() : QPointF();
}

bool CanvasView::moveSelectedNode(const QPointF &pagePoint)
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.size() != 1)
        return false;
    const PageObject *o = m_publication->object(target);
    Curve edit = o->curve;
    if (!edit.moveNode(m_nodeSelection.first(), pagePoint - o->box.normalized().topLeft()))
        return false;
    const bool done = commitCurve(edit, QStringLiteral("Move Node"));
    if (done)
        m_undo->breakMerge();
    return done;
}

bool CanvasView::setSelectedSegmentStraight(bool straight)
{
    const QString target = nodeEditTarget();
    if (target.isEmpty() || m_nodeSelection.isEmpty())
        return false;
    Curve edit = m_publication->object(target)->curve;
    int subpath = 0;
    int within = 0;
    if (!edit.locate(m_nodeSelection.first(), &subpath, &within))
        return false;
    Subpath &s = edit.subpaths[subpath];
    if (within >= s.segmentCount())
        return false;
    const int next = (within + 1) % s.nodes.size();
    if (straight) {
        s.nodes[within].out = QPointF();
        s.nodes[next].in = QPointF();
        s.nodes[within].type = NodeType::Sharp;
        s.nodes[next].type = NodeType::Sharp;
    } else {
        // Curved: give the segment handles a third of the way along it, which
        // is the fit that looks like the straight line it replaces.
        const QPointF along = (s.nodes.at(next).point - s.nodes.at(within).point) / 3.0;
        s.nodes[within].out = along;
        s.nodes[next].in = -along;
    }
    const bool done = commitCurve(edit, QStringLiteral("Change Segment"));
    if (done)
        m_undo->breakMerge();
    return done;
}

// --------------------------------------------------------------- mesh warp ---

bool CanvasView::applyWarpPreset(const QString &preset, int columns, int rows)
{
    if (!m_publication || !m_undo || m_selection.isEmpty())
        return false;
    // A name Mesh::forPreset does not know would give back a flat grid and
    // look like it worked — the warp would be "on" and the object unchanged.
    // Say no instead. (An empty name means "the preset this object already
    // has", which is how the mesh is first put on an object.)
    if (!preset.isEmpty() && !Mesh::presets().contains(preset))
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && !o->locked)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;

    m_undo->begin();
    for (const QString &id : targets) {
        const PageObject *o = m_publication->object(id);
        const int cols = columns > 0 ? columns : qMax(1, o->mesh.columns ? o->mesh.columns : 2);
        const int down = rows > 0 ? rows : qMax(1, o->mesh.rows ? o->mesh.rows : 2);
        const QString which = preset.isEmpty()
            ? (o->mesh.preset.isEmpty() ? QStringLiteral("custom") : o->mesh.preset)
            : preset;
        Mesh mesh = Mesh::forPreset(which, o->box.normalized().size(), cols, down);
        mesh.warpFills = o->mesh.isSet() ? o->mesh.warpFills : true;
        mesh.smooth = o->mesh.isSet() ? o->mesh.smooth : true;
        mesh.enabled = true;
        m_publication->setMesh(id, mesh);
    }
    m_undo->commit(QStringLiteral("Mesh Warp"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::setWarpEnabled(bool on)
{
    if (!m_publication || !m_undo)
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->mesh.isSet() && o->mesh.enabled != on)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;
    m_undo->begin();
    for (const QString &id : targets) {
        Mesh mesh = m_publication->object(id)->mesh;
        mesh.enabled = on;
        m_publication->setMesh(id, mesh);
    }
    m_undo->commit(on ? QStringLiteral("Enable Warp") : QStringLiteral("Disable Warp"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::setWarpFills(bool on)
{
    if (!m_publication || !m_undo)
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->mesh.isSet() && o->mesh.warpFills != on)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;
    m_undo->begin();
    for (const QString &id : targets) {
        Mesh mesh = m_publication->object(id)->mesh;
        mesh.warpFills = on;
        m_publication->setMesh(id, mesh);
    }
    m_undo->commit(QStringLiteral("Warp Fills"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::setWarpNodesSmooth(bool smooth)
{
    if (!m_publication || !m_undo)
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->mesh.isSet() && o->mesh.smooth != smooth)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;
    m_undo->begin();
    for (const QString &id : targets) {
        Mesh mesh = m_publication->object(id)->mesh;
        mesh.smooth = smooth;
        m_publication->setMesh(id, mesh);
    }
    m_undo->commit(QStringLiteral("Warp Node Type"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::resetWarpMesh()
{
    if (!m_publication || !m_undo)
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->mesh.isSet() && !o->locked)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;
    m_undo->begin();
    for (const QString &id : targets) {
        const PageObject *o = m_publication->object(id);
        Mesh mesh = Mesh::regular(o->box.normalized().size(), o->mesh.columns, o->mesh.rows);
        mesh.warpFills = o->mesh.warpFills;
        mesh.smooth = o->mesh.smooth;
        m_publication->setMesh(id, mesh);
    }
    m_undo->commit(QStringLiteral("Reset Mesh"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::removeWarp()
{
    if (!m_publication || !m_undo)
        return false;
    QStringList targets;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->mesh.isSet() && !o->locked)
            targets.append(id);
    }
    if (targets.isEmpty())
        return false;
    m_undo->begin();
    for (const QString &id : targets)
        m_publication->setMesh(id, Mesh());
    m_undo->commit(QStringLiteral("Remove Warp"));
    m_undo->breakMerge();
    m_dragMeshNode = -1;
    m_warpNode = -1;
    viewport()->update();
    return true;
}

void CanvasView::setWarpNode(int node)
{
    if (m_warpNode == node)
        return;
    m_warpNode = node;
    viewport()->update();
    // A sub-selection, so the bar that is about it is rebuilt — the same
    // report setNodeSelection() and setPointSelection() make.
    Q_EMIT selectionChanged();
}

/** The mesh the bar is reading: the target's own, or the regular grid a press
 *  on it would make. One place, because the readout and the write-back have to
 *  agree about which grid they are talking about. */
static Mesh warpGrid(const PageObject &object)
{
    return object.mesh.isSet() ? object.mesh
                               : Mesh::regular(object.box.normalized().size(), 2, 2);
}

QPointF CanvasView::warpNodePosition() const
{
    const QString target = warpTarget();
    if (target.isEmpty())
        return {};
    const PageObject *o = m_publication->object(target);
    if (!o)
        return {};
    const Mesh grid = warpGrid(*o);
    const int node = qMax(0, m_warpNode);
    if (node >= grid.points.size())
        return {};
    return grid.points.at(node) + o->box.normalized().topLeft();
}

bool CanvasView::moveWarpNode(const QPointF &pagePoint)
{
    const QString target = warpTarget();
    if (target.isEmpty() || !m_publication || !m_undo)
        return false;
    // Locked objects do not get here: overlayObject() already refuses them,
    // which is what makes warpTarget() empty for one.
    const PageObject *o = m_publication->object(target);
    if (!o)
        return false;
    Mesh mesh = warpGrid(*o);
    const int node = qMax(0, m_warpNode);
    if (node >= mesh.points.size())
        return false;
    mesh.points[node] = pagePoint - o->box.normalized().topLeft();
    // The drag's own two lines: a moved node is what makes a mesh custom.
    mesh.preset = QStringLiteral("custom");
    m_undo->begin();
    if (!m_publication->setMesh(target, mesh)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Warp Object"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

// ------------------------------------------------------------------ groups ---

bool CanvasView::enterGroup()
{
    if (!m_publication || m_selection.isEmpty())
        return false;
    const QString inside = m_publication->groupWithin(m_selection.first(), m_groupContext);
    if (inside.isEmpty())
        return false;
    m_groupContext = inside;
    // Inside a group, the selection narrows to the one member that was
    // clicked — which is the whole point of entering it.
    setSelection({m_selection.first()});
    Q_EMIT hint(QStringLiteral("Inside a group. Arrange ▸ Leave Group, or Escape, steps back "
                               "out."));
    return true;
}

bool CanvasView::leaveGroup()
{
    if (m_groupContext.isEmpty())
        return false;
    const QString was = m_groupContext;
    const Doc::Group *group = m_publication ? m_publication->group(was) : nullptr;
    m_groupContext = group ? group->parentId : QString();
    if (m_publication)
        setSelection(m_publication->objectsInGroup(was));
    return true;
}

QStringList CanvasView::pickFor(const QString &id)
{
    if (!m_publication || id.isEmpty())
        return {};
    if (!m_groupContext.isEmpty()
        && !m_publication->objectsInGroup(m_groupContext).contains(id)) {
        // Clicking something outside the group we are inside steps back out:
        // staying in would make the click do nothing, which reads as a bug.
        m_groupContext.clear();
    }
    const QString group = m_publication->groupWithin(id, m_groupContext);
    if (group.isEmpty())
        return {id};
    return m_publication->objectsInGroup(group);
}

void CanvasView::selectNextObject(bool backwards)
{
    if (!m_publication)
        return;
    QStringList pickable;
    for (const PageObject &o : m_publication->objects()) {
        if (!o.hidden && m_publication->isSelectable(o))
            pickable.append(o.id);
    }
    if (pickable.isEmpty())
        return;
    int at = m_selection.isEmpty() ? -1 : pickable.indexOf(m_selection.last());
    at += backwards ? -1 : 1;
    if (at < 0)
        at = pickable.size() - 1;
    if (at >= pickable.size())
        at = 0;
    setSelection({pickable.at(at)});
    // Tabbing to something off screen and not being shown it would be a
    // keyboard trap, so the view follows.
    if (const PageObject *o = m_publication->object(pickable.at(at)))
        centreOn(o->bounds().center());
}

// -------------------------------------------------------------- the pointer ---

bool CanvasView::overlayPress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;
    const double tolerance = Tokens::px(QStringLiteral("handle-hit"), 11) / qMax(0.01, scale());

    // A Smart Shape's slider handles (§13.4's diamond handles).
    const QString shape = overlayObject();
    const PageObject *o = shape.isEmpty() ? nullptr : m_publication->object(shape);
    if (o && o->type == ObjectType::SmartShape) {
        const QSizeF size = o->box.normalized().size();
        const QPointF origin = o->box.normalized().topLeft();
        for (int i = Doc::Shapes::parameterCount(o->shapeId) - 1; i >= 0; --i) {
            QPointF at;
            if (!Doc::Shapes::handle(o->shapeId, size, o->shapeParameters, i, &at))
                continue;
            if (QLineF(origin + at, page).length() > tolerance)
                continue;
            m_drag = Drag::ShapeSlider;
            m_dragSlider = i;
            return true;
        }
    }

    // The nodes of the curve being edited, and the handles of the selected
    // ones. Handles first: they sit outside the curve, so a handle over a node
    // has to win or it could not be grabbed.
    const QString target = nodeEditTarget();
    if (target.isEmpty())
        return false;
    const PageObject *curve = m_publication->object(target);
    const QPointF origin = curve->box.normalized().topLeft();
    for (int index : m_nodeSelection) {
        const CurveNode *node = curve->curve.node(index);
        if (!node)
            continue;
        if (node->hasOut() && QLineF(origin + node->point + node->out, page).length() <= tolerance) {
            m_drag = Drag::CurveHandle;
            m_dragNode = index;
            m_dragHandleOut = true;
            return true;
        }
        if (node->hasIn() && QLineF(origin + node->point + node->in, page).length() <= tolerance) {
            m_drag = Drag::CurveHandle;
            m_dragNode = index;
            m_dragHandleOut = false;
            return true;
        }
    }

    const int hit = curve->curve.nodeAt(page - origin, tolerance);
    if (hit < 0)
        return false;
    if (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) {
        QVector<int> next = m_nodeSelection;
        if (next.contains(hit))
            next.removeAll(hit);
        else
            next.append(hit);
        setNodeSelection(next);
    } else if (!m_nodeSelection.contains(hit)) {
        setNodeSelection({hit});
    }
    m_drag = Drag::CurveNode;
    m_dragNode = hit;
    return true;
}

// ---------------------------------------------------------------- the tools ---

bool CanvasView::toolPress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;

    // The Lasso and Rectangle Select (CanvasSelection.cpp).
    if (selectionPress(event, page))
        return true;
    // The Magic Wand (CanvasWand.cpp).
    if (wandPress(event, page))
        return true;
    // The Brush (CanvasBrush.cpp).
    if (brushPress(event, page))
        return true;

    if (m_tool == QLatin1String("pencil") || m_tool == QLatin1String("straight-line")) {
        m_drag = Drag::Freehand;
        m_stroke.clear();
        m_stroke << snapPoint(page);
        return true;
    }

    if (m_tool == QLatin1String("pen")) {
        const double tolerance = Tokens::px(QStringLiteral("handle-hit"), 11)
            / qMax(0.01, scale());
        if (m_penActive && !m_penCurve.subpaths.isEmpty()) {
            const QVector<CurveNode> &nodes = m_penCurve.subpaths.first().nodes;
            if (nodes.size() > 2 && QLineF(nodes.first().point, page).length() <= tolerance) {
                // Clicking the first node closes the curve, which is the
                // gesture every Bézier tool uses.
                m_penCurve.subpaths[0].closed = true;
                finishCurve(true);
                return true;
            }
        }
        if (!m_penActive) {
            m_penActive = true;
            m_penCurve = Curve();
            m_penCurve.subpaths.append(Subpath());
        }
        CurveNode node;
        node.point = snapPoint(page);
        node.type = m_penSegment == QLatin1String("straight") ? NodeType::Sharp
                                                              : NodeType::Symmetric;
        m_penCurve.subpaths[0].nodes.append(node);
        m_penCursor = node.point;
        // A drag from here pulls the handles out of the node just placed.
        m_drag = m_penSegment == QLatin1String("straight") ? Drag::None : Drag::PenHandle;
        viewport()->update();
        return true;
    }

    if (m_tool == QLatin1String("smart-shapes")) {
        m_drag = Drag::Create;
        m_marquee = QRectF(page, page);
        return false; // the ordinary Create drag finishes it
    }

    if (m_tool == QLatin1String("mesh-warp")) {
        const QString target = warpTarget();
        if (target.isEmpty()) {
            const QString hit = objectAt(page);
            if (hit.isEmpty()) {
                Q_EMIT hint(QStringLiteral("Select an object, then drag a mesh node to warp "
                                           "it."));
                return true;
            }
            setSelection({hit});
            applyWarpPreset(QString(), 2, 2);
            return true;
        }
        const PageObject *o = m_publication->object(target);
        if (!o->mesh.isSet()) {
            applyWarpPreset(QString(), 2, 2);
            return true;
        }
        const double tolerance = Tokens::px(QStringLiteral("handle-hit"), 11)
            / qMax(0.01, scale());
        const QPointF origin = o->box.normalized().topLeft();
        const int node = o->mesh.nodeAt(page - origin, tolerance);
        if (node >= 0) {
            m_drag = Drag::MeshNode;
            m_dragMeshNode = node;
            // The bar's Node X and Node Y are about the node under the hand.
            setWarpNode(node);
            return true;
        }
        const QString hit = objectAt(page);
        if (!hit.isEmpty() && hit != target)
            setSelection({hit});
        return true;
    }

    if (m_tool == QLatin1String("rotate")) {
        // The pivot the bar set with Centre, Centre X or Centre Y is the pivot
        // the drag turns about, so there is one centre and two ways to put it.
        if (m_selection.isEmpty()) {
            const QString hit = objectAt(page);
            if (hit.isEmpty()) {
                Q_EMIT hint(QStringLiteral("Select something to rotate, then drag it round."));
                return true;
            }
            setSelection({hit});
        }
        const double tolerance = Tokens::px(QStringLiteral("handle-hit"), 11)
            / qMax(0.01, scale());
        if (QLineF(rotationCentre(), page).length() <= tolerance)
            return beginTurn(Drag::Pivot, page);
        // A side handle shears and everything else rotates — the two gestures
        // the Rotate tool has (`X5` p. 76).
        const Handle handle = handleAt(event->position().toPoint());
        const bool side = handle == Top || handle == Bottom || handle == Left || handle == Right;
        if (!beginTurn(side ? Drag::Shear : Drag::Rotate, page))
            return true;
        m_handle = side ? handle : NoHandle;
        return true;
    }

    return false;
}

const PageObject *CanvasView::pivotObject() const
{
    return m_publication && m_selection.size() == 1 ? m_publication->object(m_selection.first())
                                                    : nullptr;
}

bool CanvasView::beginTurn(Drag kind, const QPointF &page)
{
    const QRectF bounds = selectionBounds();
    if (bounds.isNull())
        return false;
    // Either lock fixes the angle, and so the centre it turns about (JAN-1085)
    // — said on the hint line rather than a drag that does nothing (JAN-1103).
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->fixedInPlace()) {
            Q_EMIT hint(o->locked
                            ? QStringLiteral("That object is locked. Unlock it to rotate it.")
                            : QStringLiteral("That object's position is locked. Unlock its "
                                             "position to rotate it."));
            m_drag = Drag::None;
            return false;
        }
    }
    m_dragOriginals.clear();
    for (const QString &id : m_selection) {
        if (const PageObject *o = m_publication->object(id))
            m_dragOriginals.append(*o);
    }
    m_dragOriginalBounds = bounds;
    m_pivot = rotationCentre();
    m_drag = kind;
    m_dragAngle = qRadiansToDegrees(std::atan2(page.y() - m_pivot.y(), page.x() - m_pivot.x()));
    return true;
}

bool CanvasView::showsTurnHandle() const
{
    // JAN-1150: and with a text tool, on the box round its text — while the
    // text is typed and after a click away from it, for as long as the tool
    // is in hand — so the text can be turned without going to the Pointer.
    const bool pointer = m_tool == QLatin1String("pointer");
    const bool textBox = textToolBoxShown();
    if ((!pointer && !textBox) || m_selection.isEmpty() || !m_publication
        || (pointer && m_text && m_text->isActive()) || !m_wrapOutlineId.isEmpty())
        return false;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && o->fixedInPlace())
            return false;
    }
    return !selectionBounds().isNull();
}

bool CanvasView::pivotMarkerFits() const
{
    // Inside a selection drawn smaller than four handles across a press is
    // a move (handleAt()), so a marker in its middle would leave nothing to
    // move it by. The ants are measured the same way.
    const QRectF ants = antsTurnBox();
    const QRectF box = !ants.isNull() ? ants : selectionBounds();
    const QRectF onScreen = toViewport(box);
    const double crowded = 4 * Tokens::px(QStringLiteral("handle"), 7);
    return onScreen.width() >= crowded && onScreen.height() >= crowded;
}

bool CanvasView::onPivotMarker(const QPoint &vp, const QPointF &centre) const
{
    if (!pivotMarkerFits())
        return false;
    const double reach = Tokens::px(QStringLiteral("handle-hit"), 11) / 2.0 + 1.0;
    return QLineF(toViewport(centre), QPointF(vp)).length() <= reach;
}

// JAN-1112: how far past the top edge the knob sits, in screen pixels, so it
// is as easy to take hold of on a tiny object as on a big one.
static constexpr double kStalkReach = 24.0;

QPointF CanvasView::knobFor(const QPointF &centre, const QPolygonF &outline, double angle) const
{
    // The object's own up, on screen: (0, -1) turned clockwise by its angle.
    const double a = qDegreesToRadians(angle);
    const QPointF up(std::sin(a), -std::cos(a));
    const QPointF c = toViewport(centre);
    // How far the outline reaches from the centre along up, and along down.
    double above = 0, below = 0;
    for (const QPointF &corner : outline) {
        const QPointF d = toViewport(corner) - c;
        const double along = d.x() * up.x() + d.y() * up.y();
        above = qMax(above, along);
        below = qMax(below, -along);
    }
    const QPointF knob = c + up * (above + kStalkReach);
    // Above the top of the canvas a knob could not be taken hold of, so it
    // goes below the bottom edge instead — when there is room for it there.
    const QRectF view = QRectF(viewport()->rect());
    if (!view.contains(knob)) {
        const QPointF under = c - up * (below + kStalkReach);
        if (view.contains(under))
            return under;
    }
    return knob;
}

QPointF CanvasView::selectionKnob() const
{
    const QRectF bounds = selectionBounds();
    if (bounds.isNull())
        return {};
    // One object's stalk turns with it; several have the page's up.
    if (const PageObject *o = pivotObject())
        return knobFor(rotationCentre(), o->transform().map(QPolygonF(o->box.normalized())),
                       o->rotation);
    return knobFor(rotationCentre(), QPolygonF(bounds), 0);
}

QPointF CanvasView::turnKnob() const
{
    if (showsTurnHandle())
        return toPage(selectionKnob());
    if (const QRectF ants = antsTurnBox(); !ants.isNull())
        return toPage(knobFor(antsRotationCentre(), QPolygonF(ants), 0));
    return {};
}

/** The knob's radius on screen: room for the Rotate tool's arch inside it
 *  (JAN-1150). */
static double knobRadius()
{
    return qMax(7.0, Tokens::px(QStringLiteral("handle"), 7) + 1.0);
}

bool CanvasView::onTurnKnob(const QPoint &vp, const QPointF &knob) const
{
    const double reach =
        qMax(Tokens::px(QStringLiteral("handle-hit"), 11) / 2.0, knobRadius()) + 2.0;
    return QLineF(knob, QPointF(vp)).length() <= reach;
}

void CanvasView::paintTurnMarks(QPainter &p, const QPointF &centre, const QPointF &knob,
                                bool marker) const
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor ink = token("handle-stroke", QColor("#2f6fd0"));
    const QPointF v = toViewport(centre);
    const double side = Tokens::px(QStringLiteral("handle"), 7);
    // Without the centre marker (a text tool's box, JAN-1150) the stalk stops
    // at the box's edge rather than crossing the letters to the middle.
    QPointF from = v;
    if (!marker) {
        const QLineF reach(knob, v);
        if (reach.length() > kStalkReach)
            from = reach.pointAt(kStalkReach / reach.length());
    }
    // The stalk, white under blue so it reads on any colour, and the round
    // knob on its end, so it is not mistaken for a square resize handle.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 3.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(from, knob);
    p.setPen(QPen(ink, 1.0, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(from, knob);
    const double radius = knobRadius();
    p.setBrush(Qt::white);
    p.setPen(QPen(ink, 1.5));
    p.drawEllipse(knob, radius, radius);
    // JAN-1150: the Rotate tool's arch in the knob, so the thing that turns
    // the selection is the same picture as the tool that turns it.
    QPainterPath arc, heads;
    ToolCursors::turnArch(knob + QPointF(0, radius * 0.2), radius * 0.55, &arc, &heads);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink, 1.2, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(arc);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawPath(heads);
    // The centre marker: a small solid block with a ring.
    if (marker && pivotMarkerFits()) {
        p.setPen(QPen(ink, 1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(v, side, side);
        p.setBrush(ink);
        p.setPen(QPen(Qt::white, 1));
        p.drawRect(QRectF(v.x() - side / 2.0, v.y() - side / 2.0, side, side));
    }
    p.restore();
}

bool CanvasView::turnPress(QMouseEvent *event, const QPointF &page)
{
    if (m_selection.isEmpty() || !m_publication)
        return false;
    const QPoint vp = event->position().toPoint();
    // A text tool's knob (JAN-1150). Only the knob: the middle of its box is
    // letters, and Ctrl there is the text's, not the centre marker's.
    if (m_tool != QLatin1String("pointer"))
        return showsTurnHandle() && onTurnKnob(vp, selectionKnob())
            && beginTurn(Drag::Rotate, page);
    // Ctrl on the centre marker moves the marker. A plain drag from the
    // middle still moves the object, which is where people take hold of one.
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    if (!showsTurnHandle()) {
        // A locked selection has no stalk, and a press where its knob would
        // be says why rather than doing nothing.
        if (ctrl || !onTurnKnob(vp, selectionKnob()))
            return false;
        for (const QString &id : m_selection) {
            const PageObject *o = m_publication->object(id);
            if (o && o->fixedInPlace())
                return !beginTurn(Drag::Rotate, page);
        }
        return false;
    }
    if (ctrl)
        return onPivotMarker(vp, rotationCentre()) && beginTurn(Drag::Pivot, page);
    if (onTurnKnob(vp, selectionKnob()))
        return beginTurn(Drag::Rotate, page);
    return false;
}

QPointF CanvasView::rotationCentre() const
{
    if (const PageObject *o = pivotObject())
        return o->pivotOnPage();
    if (m_pivotSet)
        return m_pivot;
    const QRectF bounds = selectionBounds();
    return bounds.isNull() ? QPointF() : bounds.center();
}

bool CanvasView::isRotationCentreMoved() const
{
    if (const PageObject *o = pivotObject())
        return o->pivot.has_value();
    return m_pivotSet;
}

void CanvasView::setRotationCentre(const QPointF &pagePoint, bool moved)
{
    if (const PageObject *o = pivotObject(); o && m_undo) {
        // The offset is kept in the object's own frame, so it is the point
        // under the inverse of the object's turn, shear and flip.
        PageObject next = *o;
        if (moved)
            next.pivot = o->transform().inverted().map(pagePoint) - o->box.normalized().center();
        else
            next.pivot.reset();
        if (next.pivot != o->pivot) {
            // `o` points into the page, which the update replaces.
            m_undo->begin();
            m_publication->updateObject(next);
            m_undo->commit(moved ? QStringLiteral("Move Rotation Centre")
                                 : QStringLiteral("Reset Rotation Centre"),
                           QStringLiteral("pivot:") + next.id);
        }
    } else {
        m_pivot = pagePoint;
        m_pivotSet = moved;
    }
    viewport()->update();
}

bool CanvasView::toolMove(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;
    const bool shift = event->modifiers() & Qt::ShiftModifier;

    if (selectionMove(event, page))
        return true;
    if (brushMove(event, page))
        return true;

    switch (m_drag) {

    case Drag::Freehand: {
        if (m_tool == QLatin1String("straight-line")) {
            QPointF to = snapPoint(page);
            if (shift)
                to = constrainLine(m_stroke.first(), to, m_constrain);
            m_stroke.resize(1);
            m_stroke << to;
            const QLineF line(m_stroke.first(), to);
            // The length and the angle, which is what §9.23's own two fields
            // show. Qt measures angles anticlockwise and the page counts them
            // the other way, so the sign is flipped.
            setFeedback(QStringLiteral("%1 · %2°")
                            .arg(Units::format(line.length(), m_publication->unit(), true,
                                               m_publication->scale()))
                            .arg(qRound(line.angle() > 180 ? 360 - line.angle()
                                                           : -line.angle())));
        } else {
            m_stroke << page;
            setFeedback(QStringLiteral("%1 points").arg(m_stroke.size()));
        }
        m_dragMoved = true;
        viewport()->update();
        return true;
    }

    case Drag::PenHandle: {
        if (m_penCurve.subpaths.isEmpty() || m_penCurve.subpaths.first().nodes.isEmpty())
            return true;
        CurveNode &node = m_penCurve.subpaths[0].nodes.last();
        node.out = page - node.point;
        // Smooth mirrors the handle, straight-with-a-drag does not: §9.22's
        // three segment modes are exactly this choice.
        node.in = m_penSegment == QLatin1String("smooth") ? QPointF() : -node.out;
        m_penCursor = page;
        m_dragMoved = true;
        viewport()->update();
        return true;
    }

    case Drag::CurveNode: {
        const QString target = nodeEditTarget();
        if (target.isEmpty() || m_dragNode < 0)
            return true;
        const PageObject *o = m_publication->object(target);
        const QPointF origin = o->box.normalized().topLeft();
        const QPointF to = snapPoint(page) - origin;
        Curve edit = o->curve;
        // Every selected node travels with the one being dragged, so a run of
        // nodes can be moved together.
        const CurveNode *anchor = edit.node(m_dragNode);
        if (!anchor)
            return true;
        const QPointF delta = to - anchor->point;
        for (int index : m_nodeSelection) {
            if (const CurveNode *node = edit.node(index))
                edit.moveNode(index, node->point + delta);
        }
        if (!m_nodeSelection.contains(m_dragNode))
            edit.moveNode(m_dragNode, to);
        commitCurve(edit, QStringLiteral("Move Node"));
        setFeedback(readout(origin + to, m_publication->unit(), m_publication->scale()));
        m_dragMoved = true;
        return true;
    }

    case Drag::CurveHandle: {
        const QString target = nodeEditTarget();
        if (target.isEmpty() || m_dragNode < 0)
            return true;
        const PageObject *o = m_publication->object(target);
        const QPointF origin = o->box.normalized().topLeft();
        Curve edit = o->curve;
        edit.moveHandle(m_dragNode, m_dragHandleOut, page - origin);
        commitCurve(edit, QStringLiteral("Move Handle"));
        m_dragMoved = true;
        return true;
    }

    case Drag::ShapeSlider: {
        const QString target = overlayObject();
        if (target.isEmpty() || m_dragSlider < 0)
            return true;
        const PageObject *o = m_publication->object(target);
        double value = 0;
        if (!Doc::Shapes::parameterAt(o->shapeId, o->box.normalized().size(), m_dragSlider,
                                      page - o->box.normalized().topLeft(), &value))
            return true;
        setShapeParameter(m_dragSlider, value);
        const Doc::Shapes::Definition *definition = Doc::Shapes::find(o->shapeId);
        if (definition && m_dragSlider < definition->parameters.size())
            setFeedback(QStringLiteral("%1 %2%")
                            .arg(definition->parameters.at(m_dragSlider).label)
                            .arg(qRound(value * 100)));
        m_dragMoved = true;
        return true;
    }

    case Drag::MeshNode: {
        const QString target = warpTarget();
        if (target.isEmpty() || m_dragMeshNode < 0)
            return true;
        const PageObject *o = m_publication->object(target);
        Mesh mesh = o->mesh;
        if (m_dragMeshNode >= mesh.points.size())
            return true;
        mesh.points[m_dragMeshNode] = snapPoint(page) - o->box.normalized().topLeft();
        mesh.preset = QStringLiteral("custom");
        m_undo->begin();
        m_publication->setMesh(target, mesh);
        m_undo->commit(QStringLiteral("Warp Object"), QStringLiteral("mesh:") + target);
        setFeedback(readout(snapPoint(page), m_publication->unit(), m_publication->scale()));
        m_dragMoved = true;
        viewport()->update();
        return true;
    }

    case Drag::Pivot: {
        const QPointF at = snapPoint(page);
        setRotationCentre(at);
        m_dragMoved = true;
        setFeedback(readout(at, m_publication->unit(), m_publication->scale()));
        return true;
    }

    case Drag::Rotate: {
        const double now = qRadiansToDegrees(
            std::atan2(page.y() - m_pivot.y(), page.x() - m_pivot.x()));
        // Into ±180°, so a turn across the left of the pivot, where atan2
        // wraps, does not come out a whole turn short (-270° for 90°).
        double by = std::remainder(now - m_dragAngle, 360.0);
        // Shift steps by the constrain angle; without it the turn catches on
        // 0°, 90°, 180° and 270° within a degree of them (JAN-1112) — the
        // object's own angle for one object, the turn for several.
        const bool one = m_dragOriginals.size() == 1;
        double snappedTo = std::nan("");
        if (shift) {
            by = constrained(by, m_constrain);
        } else if (one) {
            const double at = m_dragOriginals.first().rotation + by;
            if (const double square = softSnapAngle(at); square != at) {
                by += square - at;
                snappedTo = square;
            }
        } else {
            by = softSnapAngle(by);
        }
        QStringList ids;
        for (const PageObject &original : m_dragOriginals)
            ids.append(original.id);

        // Put the objects back where the drag started and turn them from
        // there, so the angle is absolute and a long drag cannot drift.
        m_undo->begin();
        for (const PageObject &original : m_dragOriginals)
            m_publication->updateObject(original);
        m_publication->rotateObjects(ids, by, m_pivot, true);
        // A caught angle is stored as exactly that: the sum the turn took to
        // get there can be a hair off it in floating point.
        if (!std::isnan(snappedTo)) {
            if (const PageObject *o = m_publication->object(ids.first())) {
                PageObject next = *o;
                next.rotation = std::fmod(snappedTo, 360.0) + 0.0;
                m_publication->updateObject(next);
            }
        }
        m_undo->commit(QStringLiteral("Rotate Object"),
                       QStringLiteral("rotate:") + ids.join(QLatin1Char(',')));
        // One object shows the angle it is now at, which is the Transform
        // panel's Rotation; several show how far the drag has turned them.
        double shown = by;
        if (one) {
            if (const PageObject *o = m_publication->object(ids.first()))
                shown = o->rotation;
        }
        setFeedback(QStringLiteral("%1°").arg(qRound(shown)));
        m_dragMoved = true;
        viewport()->update();
        return true;
    }

    case Drag::Shear: {
        const QRectF bounds = m_dragOriginalBounds;
        if (bounds.isEmpty())
            return true;
        const bool horizontal = m_handle == Top || m_handle == Bottom;
        const QPointF from = horizontal
            ? QPointF(bounds.center().x(), m_handle == Top ? bounds.top() : bounds.bottom())
            : QPointF(m_handle == Left ? bounds.left() : bounds.right(), bounds.center().y());
        const double travel = horizontal ? page.x() - from.x() : page.y() - from.y();
        const double span = horizontal ? bounds.height() / 2.0 : bounds.width() / 2.0;
        double degrees = qRadiansToDegrees(std::atan2(travel, qMax(1.0, span)));
        if (m_handle == Top || m_handle == Left)
            degrees = -degrees;
        if (shift)
            degrees = constrained(degrees, m_constrain);
        degrees = qBound(-89.0, degrees, 89.0);

        QStringList ids;
        for (const PageObject &original : m_dragOriginals)
            ids.append(original.id);
        m_undo->begin();
        for (const PageObject &original : m_dragOriginals) {
            PageObject next = original;
            if (horizontal)
                next.shearX = degrees;
            else
                next.shearY = degrees;
            m_publication->updateObject(next);
        }
        m_undo->commit(QStringLiteral("Shear Object"),
                       QStringLiteral("shear:") + ids.join(QLatin1Char(',')));
        setFeedback(QStringLiteral("%1°").arg(qRound(degrees)));
        m_dragMoved = true;
        viewport()->update();
        return true;
    }

    default:
        break;
    }

    // Not dragging: the Pen's pending segment follows the pointer.
    if (m_penActive && m_drag == Drag::None) {
        m_penCursor = page;
        viewport()->update();
    }
    return false;
}

bool CanvasView::toolRelease(QMouseEvent *event, const QPointF &page)
{
    if (selectionRelease(event, page))
        return true;
    if (brushRelease(event, page))
        return true;
    const Drag was = m_drag;

    switch (was) {
    case Drag::Freehand: {
        m_drag = Drag::None;
        setFeedback(QString());
        const bool line = m_tool == QLatin1String("straight-line");
        if (!m_publication || !m_undo || m_stroke.size() < 2
            || (line && QLineF(m_stroke.first(), m_stroke.last()).length() < 2)) {
            m_stroke.clear();
            viewport()->update();
            return true;
        }

        PageObject o;
        o.type = ObjectType::Curves;
        o.line = toolLine();
        o.curve = line ? Curve::line(m_stroke.first(), m_stroke.last())
                       : Curve::fitFreehand(m_stroke, m_pencilSmoothness);
        const QRectF bounds = o.curve.bounds();
        o.curve.normalise();
        o.box = QRectF(bounds.topLeft(), bounds.size());
        // A closed freehand stroke is a shape, so it takes a fill.
        if (!o.curve.subpaths.isEmpty() && o.curve.subpaths.first().closed)
            o.fill = toolFill();

        m_undo->begin();
        const QString id = m_publication->addObject(o);
        m_undo->commit(line ? QStringLiteral("Draw Line") : QStringLiteral("Draw Curve"));
        m_undo->breakMerge();
        m_stroke.clear();
        setSelection({id});
        setNodeSelection({});
        Q_EMIT toolFinished();
        return true;
    }

    case Drag::PenHandle:
        m_drag = Drag::None;
        return true;

    case Drag::CurveNode:
    case Drag::CurveHandle:
        m_drag = Drag::None;
        m_dragNode = -1;
        m_snappedX = m_snappedY = false;
        setFeedback(QString());
        if (m_undo)
            m_undo->breakMerge();
        viewport()->update();
        return true;

    case Drag::ShapeSlider:
        m_drag = Drag::None;
        m_dragSlider = -1;
        setFeedback(QString());
        if (m_undo)
            m_undo->breakMerge();
        return true;

    case Drag::MeshNode:
        m_drag = Drag::None;
        m_dragMeshNode = -1;
        m_snappedX = m_snappedY = false;
        setFeedback(QString());
        if (m_undo)
            m_undo->breakMerge();
        return true;

    case Drag::Rotate:
    case Drag::Shear:
    case Drag::Pivot:
        m_drag = Drag::None;
        m_handle = NoHandle;
        m_dragOriginals.clear();
        setFeedback(QString());
        if (m_undo)
            m_undo->breakMerge();
        viewport()->update();
        return true;

    default:
        break;
    }
    return false;
}

void CanvasView::finishCurve(bool keep)
{
    if (!m_penActive)
        return;
    m_penActive = false;
    Curve curve = m_penCurve;
    m_penCurve = Curve();
    m_drag = Drag::None;

    if (!keep || !m_publication || !m_undo || curve.nodeCount() < 2) {
        viewport()->update();
        return;
    }

    PageObject o;
    o.type = ObjectType::Curves;
    o.line = toolLine();
    if (!curve.subpaths.isEmpty() && curve.subpaths.first().closed)
        o.fill = toolFill();
    const QRectF bounds = curve.bounds();
    curve.normalise();
    o.curve = curve;
    o.box = QRectF(bounds.topLeft(), bounds.size());

    m_undo->begin();
    const QString id = m_publication->addObject(o);
    m_undo->commit(QStringLiteral("Draw Curve"));
    m_undo->breakMerge();
    setSelection({id});
    setNodeSelection({});
    Q_EMIT toolFinished();
}

// ----------------------------------------------------------------- painting ---

void CanvasView::paintTools(QPainter &p)
{
    const double handle = Tokens::px(QStringLiteral("handle"), 7);

    // The freehand stroke and the straight line, while they are being drawn.
    if (!m_stroke.isEmpty()) {
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        QPolygonF screen;
        for (const QPointF &at : m_stroke)
            screen << toViewport(at);
        p.drawPolyline(screen);
    }

    // The lasso's loop.
    if (!m_lasso.isEmpty()) {
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(QColor(47, 111, 208, 20));
        QPolygonF screen;
        for (const QPointF &at : m_lasso)
            screen << toViewport(at);
        p.drawPolygon(screen);
    }

    // The curve the Pen is building, with the segment that is not finished
    // yet drawn to the pointer.
    if (m_penActive && !m_penCurve.subpaths.isEmpty()) {
        Curve preview = m_penCurve;
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const QPainterPath path = preview.path();
        QTransform t;
        const QPointF at = toViewport(QPointF(0, 0));
        t.translate(at.x(), at.y());
        t.scale(scale(), scale());
        p.drawPath(t.map(path));

        const QVector<CurveNode> &nodes = preview.subpaths.first().nodes;
        if (!nodes.isEmpty() && !preview.subpaths.first().closed) {
            QPen pending = pen;
            pending.setStyle(Qt::DashLine);
            p.setPen(pending);
            p.drawLine(toViewport(nodes.last().point), toViewport(m_penCursor));
        }
        p.setPen(QPen(token("handle-stroke", QColor("#2f6fd0")), 1));
        p.setBrush(token("handle-fill", QColor("#ffffff")));
        for (const CurveNode &node : nodes) {
            const QPointF v = toViewport(node.point);
            p.drawRect(QRectF(v.x() - handle / 2, v.y() - handle / 2, handle, handle));
        }
    }

    // The nodes of the curve being edited (§9.25, and §13.4's square nodes).
    const QString target = nodeEditTarget();
    if (!target.isEmpty()) {
        const PageObject *o = m_publication->object(target);
        const QPointF origin = o->box.normalized().topLeft();
        const Curve &curve = o->curve;

        // The handles of the selected nodes, drawn under the nodes.
        QPen stem(token("handle-stroke", QColor("#2f6fd0")));
        stem.setWidth(1);
        for (int index : m_nodeSelection) {
            const CurveNode *node = curve.node(index);
            if (!node)
                continue;
            const QPointF at = toViewport(origin + node->point);
            p.setPen(stem);
            p.setBrush(token("handle-stroke", QColor("#2f6fd0")));
            for (int side = 0; side < 2; ++side) {
                const QPointF offset = side == 0 ? node->in : node->out;
                if (offset.isNull())
                    continue;
                const QPointF end = toViewport(origin + node->point + offset);
                p.drawLine(at, end);
                p.drawEllipse(end, handle / 2.5, handle / 2.5);
            }
        }

        for (int i = 0; i < curve.nodeCount(); ++i) {
            const CurveNode *node = curve.node(i);
            const QPointF v = toViewport(origin + node->point);
            const bool selected = m_nodeSelection.contains(i);
            p.setPen(QPen(colourForNode(node->type), selected ? 2 : 1));
            p.setBrush(selected ? colourForNode(node->type)
                                : token("handle-fill", QColor("#ffffff")));
            const QRectF box(v.x() - handle / 2, v.y() - handle / 2, handle, handle);
            switch (node->type) {
            case NodeType::Smooth:
                p.drawEllipse(box);
                break;
            case NodeType::Symmetric: {
                QPolygonF diamond;
                diamond << QPointF(box.center().x(), box.top())
                        << QPointF(box.right(), box.center().y())
                        << QPointF(box.center().x(), box.bottom())
                        << QPointF(box.left(), box.center().y());
                p.drawPolygon(diamond);
                break;
            }
            case NodeType::Sharp:
                p.drawRect(box);
                break;
            }
        }
    }

    // A Smart Shape's slider handles: diamonds in `--handle-shape` (§13.4).
    const QString shape = overlayObject();
    const PageObject *shapeObject = shape.isEmpty() ? nullptr : m_publication->object(shape);
    if (shapeObject && shapeObject->type == ObjectType::SmartShape) {
        p.setPen(QPen(token("handle-shape", QColor("#d8453c")), 1));
        p.setBrush(token("handle-fill", QColor("#ffffff")));
        const QPointF origin = shapeObject->box.normalized().topLeft();
        const QSizeF size = shapeObject->box.normalized().size();
        for (int i = 0; i < Doc::Shapes::parameterCount(shapeObject->shapeId); ++i) {
            QPointF at;
            if (!Doc::Shapes::handle(shapeObject->shapeId, size, shapeObject->shapeParameters, i,
                                     &at))
                continue;
            const QPointF v = toViewport(origin + at);
            QPolygonF diamond;
            diamond << QPointF(v.x(), v.y() - handle / 1.4)
                    << QPointF(v.x() + handle / 1.4, v.y())
                    << QPointF(v.x(), v.y() + handle / 1.4)
                    << QPointF(v.x() - handle / 1.4, v.y());
            p.drawPolygon(diamond);
        }
    }

    // The warp mesh, while the Mesh Warp tool is active.
    const QString warp = warpTarget();
    const PageObject *warped = warp.isEmpty() ? nullptr : m_publication->object(warp);
    if (warped && warped->mesh.isSet()) {
        const Mesh &mesh = warped->mesh;
        const QPointF origin = warped->box.normalized().topLeft();
        QPen grid(token("guide-dynamic", QColor("#1f9e8a")));
        grid.setWidth(1);
        p.setPen(grid);
        p.setBrush(Qt::NoBrush);
        for (int r = 0; r <= mesh.rows; ++r) {
            QPolygonF across;
            for (int c = 0; c <= mesh.columns; ++c)
                across << toViewport(origin + mesh.point(r, c));
            p.drawPolyline(across);
        }
        for (int c = 0; c <= mesh.columns; ++c) {
            QPolygonF down;
            for (int r = 0; r <= mesh.rows; ++r)
                down << toViewport(origin + mesh.point(r, c));
            p.drawPolyline(down);
        }
        p.setPen(QPen(token("handle-stroke", QColor("#2f6fd0")), 1));
        p.setBrush(token("handle-fill", QColor("#ffffff")));
        for (const QPointF &at : mesh.points) {
            const QPointF v = toViewport(origin + at);
            p.drawEllipse(v, handle / 2.0, handle / 2.0);
        }
    }

    // The Rotate tool's centre of rotation: a 9px crosshair (§13.4).
    if (m_tool == QLatin1String("rotate") && !m_selection.isEmpty()) {
        const QPointF v = toViewport(rotationCentre());
        const double arm = Tokens::px(QStringLiteral("handle"), 7) + 2;
        p.setPen(QPen(token("selection", QColor("#2f6fd0")), 1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(v, arm / 2.0, arm / 2.0);
        p.drawLine(v - QPointF(arm, 0), v + QPointF(arm, 0));
        p.drawLine(v - QPointF(0, arm), v + QPointF(0, arm));
    }

    // JAN-1103, JAN-1112: the marching ants' centre marker and the stalk to
    // their turn knob. The Pointer's are drawn under its handles
    // (paintSelection()); the knob is off the handles, so it stays while Shift
    // has them crop (JAN-1105).
    if (const QRectF ants = antsTurnBox(); !ants.isNull())
        paintTurnMarks(p, antsRotationCentre(), knobFor(antsRotationCentre(), QPolygonF(ants), 0));

    // A group's bounding box, in `--selection-group` (§13.4).
    if (m_publication && !m_selection.isEmpty()) {
        const QString group = m_publication->outermostGroup(m_selection.first());
        if (!group.isEmpty() && group != m_groupContext) {
            const QRectF bounds = m_publication->boundsOf(m_publication->objectsInGroup(group));
            if (!bounds.isNull()) {
                QPen pen(token("selection-group", QColor("#7a52c4")));
                pen.setWidth(1);
                p.setPen(pen);
                p.setBrush(Qt::NoBrush);
                p.drawRect(toViewport(bounds).adjusted(-2, -2, 2, 2));
            }
        }
    }

    // The live readout beside the pointer (§13.4, X9's tool feedback).
    if (!m_feedback.isEmpty()) {
        QFont font = p.font();
        font.setPixelSize(11);
        p.setFont(font);
        const QPoint at = viewport()->mapFromGlobal(QCursor::pos());
        const QRectF text = QFontMetricsF(font).boundingRect(m_feedback);
        QRectF box(at.x() + 6, at.y() + 6, text.width() + 8, text.height() + 8);
        if (box.right() > viewport()->width())
            box.moveLeft(at.x() - box.width() - 6);
        if (box.bottom() > viewport()->height())
            box.moveTop(at.y() - box.height() - 6);
        p.setPen(QPen(token("border", QColor("#ced4da")), 1));
        p.setBrush(token("surface-raised", QColor("#ffffff")));
        p.drawRoundedRect(box, 2, 2);
        p.setPen(token("text", QColor("#1b2026")));
        p.drawText(box, Qt::AlignCenter, m_feedback);
    }
}

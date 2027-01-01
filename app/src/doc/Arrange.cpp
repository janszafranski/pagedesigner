#include "Publication.h"

#include "../text/TextOutline.h"

#include <QJsonArray>
#include <QSet>
#include <QtMath>

#include <algorithm>
#include <limits>

// Everything you can do to a thing on the page (parity I): order, alignment,
// distribution, groups, locking, the transforms, duplicate and replicate, and
// the curve operations — Convert to Curves, Combine Curves, Join Outlines,
// Crop to Shape and Split.
//
// This is Publication's second half, the way TextFlow.cpp is its third: the
// same class, split by subject so that no one file is the whole model. Nothing
// here emits its own undo entry — the caller wraps an operation in
// UndoStack::begin() and commit(), which is what makes a composite operation
// one entry rather than several.
namespace Doc {

namespace {

/** The ids in @a wanted that are on this page, in the page's own z-order.
 *  Every operation here takes a selection and has to act in a defined order:
 *  "bring these to the front" has to keep them in the order they were in, and
 *  "crop to the topmost" has to know which one that is. */
QStringList inPaintOrder(const QVector<PageObject> &objects, const QStringList &wanted)
{
    QStringList out;
    for (const PageObject &o : objects) {
        if (wanted.contains(o.id))
            out.append(o.id);
    }
    return out;
}

/** The colour of the first characters @a lines actually put ink down with, or
 *  @a fallback when they are all spaces. What a curve made out of the words
 *  is filled in: a curve has one fill, so the text's first colour is the one
 *  answer available, and it is the right one for the overwhelmingly common
 *  case of a heading set in a single colour. */
Ink::Colour firstInk(const QVector<Text::Line> &lines, const Ink::Colour &fallback)
{
    for (const Text::Line &line : lines) {
        if (!line.marker.isEmpty())
            return line.markerFormat.colour;
        for (const Text::Item &item : line.items) {
            if (item.isSpace || item.isTab || item.text.isEmpty())
                continue;
            return item.format.colour;
        }
    }
    return fallback;
}

} // namespace

QJsonObject Group::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    if (!parentId.isEmpty())
        o[QStringLiteral("parent")] = parentId;
    if (!scaleLineWidths)
        o[QStringLiteral("scaleLineWidths")] = false;
    if (!scaleText)
        o[QStringLiteral("scaleText")] = false;
    if (keepProportions)
        o[QStringLiteral("keepProportions")] = true;
    if (grid.isOn())
        o[QStringLiteral("grid")] = grid.toJson();
    return o;
}

Group Group::fromJson(const QJsonObject &o)
{
    Group g;
    g.id = o.value(QStringLiteral("id")).toString();
    g.name = o.value(QStringLiteral("name")).toString();
    g.parentId = o.value(QStringLiteral("parent")).toString();
    g.scaleLineWidths = o.value(QStringLiteral("scaleLineWidths")).toBool(true);
    g.scaleText = o.value(QStringLiteral("scaleText")).toBool(true);
    g.keepProportions = o.value(QStringLiteral("keepProportions")).toBool();
    g.grid = PictureGrid::fromJson(o.value(QStringLiteral("grid")).toObject());
    return g;
}

void Publication::pruneGroups(QVector<Group> &groups, QVector<PageObject> &objects)
{
    QSet<QString> known;
    for (const Group &g : groups)
        known.insert(g.id);

    // A parent that is not there, and a parent chain that comes back round to
    // where it started, both make "the outermost group of this object" a
    // question with no answer. Cut the link rather than refuse the file.
    for (Group &g : groups) {
        if (!g.parentId.isEmpty() && !known.contains(g.parentId))
            g.parentId.clear();
    }
    for (Group &g : groups) {
        QSet<QString> seen{g.id};
        QString walk = g.parentId;
        while (!walk.isEmpty()) {
            if (seen.contains(walk)) {
                g.parentId.clear();
                break;
            }
            seen.insert(walk);
            QString next;
            for (const Group &other : groups) {
                if (other.id == walk) {
                    next = other.parentId;
                    break;
                }
            }
            walk = next;
        }
    }

    for (PageObject &o : objects) {
        if (!o.groupId.isEmpty() && !known.contains(o.groupId))
            o.groupId.clear();
    }

    // A group with nothing in it is not a group. Dropping them bottom-up means
    // a group whose only member was an empty group goes too.
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = groups.size() - 1; i >= 0; --i) {
            const QString id = groups.at(i).id;
            bool used = false;
            for (const PageObject &o : objects) {
                if (o.groupId == id) {
                    used = true;
                    break;
                }
            }
            if (!used) {
                for (const Group &g : groups) {
                    if (g.parentId == id) {
                        used = true;
                        break;
                    }
                }
            }
            if (!used) {
                groups.remove(i);
                changed = true;
            }
        }
    }
}

QVector<Group> &Publication::mutableGroups()
{
    if (Master *m = editableMaster())
        return m->groups;
    return m_pages[qBound(0, m_current, m_pages.size() - 1)].groups;
}

const QVector<Group> &Publication::groups() const
{
    static const QVector<Group> empty;
    if (isEditingMaster()) {
        const Master *m = master(m_editingMaster);
        return m ? m->groups : empty;
    }
    if (m_current < 0 || m_current >= m_pages.size())
        return empty;
    return m_pages.at(m_current).groups;
}

const Group *Publication::group(const QString &id) const
{
    if (id.isEmpty())
        return nullptr;
    for (const Group &g : groups()) {
        if (g.id == id)
            return &g;
    }
    return nullptr;
}

// ------------------------------------------------------------------- order ---

bool Publication::reorderObjects(const QStringList &ids, Order order)
{
    QVector<PageObject> &objects = mutableObjects();
    QStringList moving = inPaintOrder(objects, ids);
    if (moving.isEmpty() || moving.size() == objects.size())
        return false;

    // A group moves as one thing, so reordering any member reorders the group.
    for (const QString &id : moving) {
        const QString outer = outermostGroup(id);
        if (outer.isEmpty())
            continue;
        for (const QString &member : objectsInGroup(outer)) {
            if (!moving.contains(member))
                moving.append(member);
        }
    }
    moving = inPaintOrder(objects, moving);
    if (moving.size() == objects.size())
        return false;

    // Pull the selection out, then put it back where the command says. Doing
    // it in one step is what keeps the selection's own order and what makes
    // "bring these three to the front" a single, obvious result.
    QVector<PageObject> taken;
    QVector<PageObject> rest;
    for (const PageObject &o : objects) {
        if (moving.contains(o.id))
            taken.append(o);
        else
            rest.append(o);
    }

    int at = 0;
    switch (order) {
    case Order::Front:
        at = rest.size();
        break;
    case Order::Back:
        at = 0;
        break;
    case Order::Forward: {
        // One place towards the front, counted from the frontmost of the
        // selection: a run of selected objects moves as a run.
        int highest = -1;
        for (int i = 0; i < objects.size(); ++i) {
            if (moving.contains(objects.at(i).id))
                highest = i;
        }
        at = qMin(rest.size(), qMax(0, highest - moving.size() + 2));
        break;
    }
    case Order::Backward: {
        int lowest = objects.size();
        for (int i = objects.size() - 1; i >= 0; --i) {
            if (moving.contains(objects.at(i).id))
                lowest = i;
        }
        at = qMax(0, lowest - 1);
        break;
    }
    }

    at = qBound(0, at, rest.size());
    const QVector<PageObject> next = rest.mid(0, at) + taken + rest.mid(at);

    // Nothing actually moved when the order of the ids is the order it was.
    bool same = true;
    for (int i = 0; i < next.size() && same; ++i)
        same = next.at(i).id == objects.at(i).id;
    if (same)
        return false;
    objects = next;
    touch();
    return true;
}

// --------------------------------------------------------------- alignment ---

QRectF Publication::boundsOf(const QStringList &ids) const
{
    QRectF box;
    for (const QString &id : ids) {
        const PageObject *o = object(id);
        if (!o)
            continue;
        box = box.isNull() ? o->bounds() : box.united(o->bounds());
    }
    return box;
}

int Publication::moveObjects(const QStringList &ids, const QPointF &delta)
{
    if (qFuzzyIsNull(delta.x()) && qFuzzyIsNull(delta.y()))
        return 0;
    int moved = 0;
    for (const QString &id : ids) {
        const PageObject *current = object(id);
        if (!current || current->fixedInPlace())
            continue;
        PageObject next = *current;
        next.box.translate(delta);
        updateObject(next);
        ++moved;
    }
    return moved;
}

QRectF Publication::alignmentRect(const QStringList &ids, AlignTo relativeTo) const
{
    switch (relativeTo) {
    case AlignTo::Selection:
        return boundsOf(ids);
    case AlignTo::Page:
        return QRectF(0, 0, m_setup.width, m_setup.height);
    case AlignTo::Spread: {
        // A spread is two pages side by side, so aligning to it means aligning
        // to the pair — which is the only way to centre something on the fold.
        if (!m_setup.facingPages || isEditingMaster())
            return QRectF(0, 0, m_setup.width, m_setup.height);
        const QVector<int> pages = spreadFor(m_current);
        if (pages.size() < 2)
            return QRectF(0, 0, m_setup.width, m_setup.height);
        const bool right = isRightHandPage(m_current);
        return right ? QRectF(-m_setup.width, 0, m_setup.width * 2, m_setup.height)
                     : QRectF(0, 0, m_setup.width * 2, m_setup.height);
    }
    case AlignTo::Margins:
        return m_setup.marginRect();
    case AlignTo::FirstObject: {
        const QStringList ordered = inPaintOrder(objects(), ids);
        const PageObject *o = ordered.isEmpty() ? nullptr : object(ordered.first());
        return o ? o->bounds() : QRectF();
    }
    case AlignTo::LastObject: {
        const QStringList ordered = inPaintOrder(objects(), ids);
        const PageObject *o = ordered.isEmpty() ? nullptr : object(ordered.last());
        return o ? o->bounds() : QRectF();
    }
    }
    return QRectF();
}

int Publication::alignObjects(const QStringList &ids, AlignEdge edge, AlignTo relativeTo)
{
    const QRectF against = alignmentRect(ids, relativeTo);
    if (against.isNull())
        return 0;

    // Aligning to one of the objects must not move that object, and aligning
    // to the selection must not move the ones already on the line.
    QString pinned;
    if (relativeTo == AlignTo::FirstObject || relativeTo == AlignTo::LastObject) {
        const QStringList ordered = inPaintOrder(objects(), ids);
        if (!ordered.isEmpty())
            pinned = relativeTo == AlignTo::FirstObject ? ordered.first() : ordered.last();
    }

    int moved = 0;
    for (const QString &id : ids) {
        const PageObject *current = object(id);
        if (!current || current->fixedInPlace() || id == pinned)
            continue;
        const QRectF b = current->bounds();
        QPointF delta;
        switch (edge) {
        case AlignEdge::Left:
            delta.setX(against.left() - b.left());
            break;
        case AlignEdge::HorizontalCentre:
            delta.setX(against.center().x() - b.center().x());
            break;
        case AlignEdge::Right:
            delta.setX(against.right() - b.right());
            break;
        case AlignEdge::Top:
            delta.setY(against.top() - b.top());
            break;
        case AlignEdge::VerticalCentre:
            delta.setY(against.center().y() - b.center().y());
            break;
        case AlignEdge::Bottom:
            delta.setY(against.bottom() - b.bottom());
            break;
        }
        if (qFuzzyIsNull(delta.x()) && qFuzzyIsNull(delta.y()))
            continue;
        PageObject next = *current;
        next.box.translate(delta);
        updateObject(next);
        ++moved;
    }
    return moved;
}

int Publication::distributeObjects(const QStringList &ids, Qt::Orientation axis,
                                   AlignTo relativeTo, double spacing, DistributeBy by)
{
    // Three is the fewest that can be spaced: with two there is nothing
    // between them to even out.
    QStringList movable;
    for (const QString &id : ids) {
        const PageObject *o = object(id);
        if (o && !o->fixedInPlace())
            movable.append(id);
    }
    if (movable.size() < 2)
        return 0;

    const bool horizontal = axis == Qt::Horizontal;
    std::sort(movable.begin(), movable.end(), [this, horizontal](const QString &a,
                                                                 const QString &b) {
        const QRectF ra = object(a)->bounds();
        const QRectF rb = object(b)->bounds();
        return horizontal ? ra.center().x() < rb.center().x() : ra.center().y() < rb.center().y();
    });

    const QRectF against = relativeTo == AlignTo::Selection ? boundsOf(movable)
                                                            : alignmentRect(movable, relativeTo);
    double total = 0;
    for (const QString &id : movable) {
        const QRectF b = object(id)->bounds();
        total += horizontal ? b.width() : b.height();
    }

    if (by != DistributeBy::Gaps) {
        // Equal distance between one edge, or between the centres — rather
        // than equal *gaps*, which is what Space Evenly means. With objects of
        // different sizes the two are different answers, and the Align panel
        // offers both on purpose.
        const QRectF first = object(movable.first())->bounds();
        const QRectF last = object(movable.last())->bounds();
        const auto anchorOf = [horizontal, by](const QRectF &b) {
            switch (by) {
            case DistributeBy::LeadingEdges:
                return horizontal ? b.left() : b.top();
            case DistributeBy::TrailingEdges:
                return horizontal ? b.right() : b.bottom();
            case DistributeBy::Centres:
            case DistributeBy::Gaps:
                break;
            }
            return horizontal ? b.center().x() : b.center().y();
        };
        const double from = anchorOf(first);
        const double to = anchorOf(last);
        const double step = (to - from) / (movable.size() - 1);
        int shifted = 0;
        for (int i = 0; i < movable.size(); ++i) {
            const PageObject *current = object(movable.at(i));
            if (!current)
                continue;
            const double want = from + step * i;
            const double have = anchorOf(current->bounds());
            if (qFuzzyCompare(want + 1.0, have + 1.0))
                continue;
            PageObject next = *current;
            next.box.translate(horizontal ? QPointF(want - have, 0) : QPointF(0, want - have));
            updateObject(next);
            ++shifted;
        }
        return shifted;
    }

    double gap = spacing;
    double at = horizontal ? against.left() : against.top();
    if (gap < 0) {
        const double span = horizontal ? against.width() : against.height();
        gap = (span - total) / (movable.size() - 1);
    } else {
        // An explicit gap leaves the first object where it is and moves the
        // rest up to it: "8mm apart" is about the spaces, not about the run's
        // position on the page.
        const QRectF first = object(movable.first())->bounds();
        at = horizontal ? first.left() : first.top();
    }

    int moved = 0;
    for (const QString &id : movable) {
        const PageObject *current = object(id);
        if (!current)
            continue;
        const QRectF b = current->bounds();
        const double want = at;
        const double have = horizontal ? b.left() : b.top();
        at += (horizontal ? b.width() : b.height()) + gap;
        if (qFuzzyCompare(want + 1.0, have + 1.0))
            continue;
        PageObject next = *current;
        next.box.translate(horizontal ? QPointF(want - have, 0) : QPointF(0, want - have));
        updateObject(next);
        ++moved;
    }
    return moved;
}

int Publication::tidyObjects(const QVector<QStringList> &units)
{
    struct Unit
    {
        QStringList ids;
        QRectF box;
    };
    QVector<Unit> all;
    for (const QStringList &ids : units) {
        const bool locked = std::any_of(ids.begin(), ids.end(), [this](const QString &id) {
            const PageObject *o = object(id);
            return o && o->fixedInPlace();
        });
        const QRectF box = boundsOf(ids);
        if (!locked && !box.isNull())
            all.append(Unit{ids, box});
    }
    if (all.size() < 2)
        return 0;

    // Rows first: by centre height, a new row wherever the next centre is
    // further than half the median height from the row it would join.
    std::sort(all.begin(), all.end(), [](const Unit &a, const Unit &b) {
        return a.box.center().y() < b.box.center().y();
    });
    QVector<double> heights;
    for (const Unit &u : all)
        heights.append(u.box.height());
    std::nth_element(heights.begin(), heights.begin() + heights.size() / 2, heights.end());
    const double tolerance = heights.at(heights.size() / 2) / 2;

    QVector<QVector<Unit>> rows;
    double rowCentre = 0;
    for (const Unit &u : all) {
        if (rows.isEmpty() || u.box.center().y() - rowCentre > tolerance) {
            rows.append(QVector<Unit>());
            rowCentre = 0;
        }
        QVector<Unit> &row = rows.last();
        row.append(u);
        rowCentre += (u.box.center().y() - rowCentre) / row.size();
    }

    // Each row left to right; its place in the row is its column.
    int columns = 0;
    double gapsAcross = 0;
    int across = 0;
    for (QVector<Unit> &row : rows) {
        std::sort(row.begin(), row.end(), [](const Unit &a, const Unit &b) {
            return a.box.center().x() < b.box.center().x();
        });
        columns = qMax(columns, int(row.size()));
        for (int i = 1; i < row.size(); ++i) {
            gapsAcross += row.at(i).box.left() - row.at(i - 1).box.right();
            ++across;
        }
    }
    double gapsDown = 0;
    for (int r = 1; r < rows.size(); ++r) {
        double bottom = -std::numeric_limits<double>::infinity();
        double top = std::numeric_limits<double>::infinity();
        for (const Unit &u : rows.at(r - 1))
            bottom = qMax(bottom, u.box.bottom());
        for (const Unit &u : rows.at(r))
            top = qMin(top, u.box.top());
        gapsDown += top - bottom;
    }
    const double gapX = across ? qMax(0.0, gapsAcross / across) : 0.0;
    const double gapY = rows.size() > 1 ? qMax(0.0, gapsDown / (rows.size() - 1)) : 0.0;

    QVector<double> widths(columns, 0.0);
    QVector<double> tall(rows.size(), 0.0);
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < rows.at(r).size(); ++c) {
            widths[c] = qMax(widths.at(c), rows.at(r).at(c).box.width());
            tall[r] = qMax(tall.at(r), rows.at(r).at(c).box.height());
        }
    }
    // A single row is its units side by side, not cells as wide as the
    // widest: that is what "equal gaps" means for a row of different sizes.
    const bool oneRow = rows.size() == 1;

    double width = gapX * (columns - 1);
    for (int c = 0; c < columns; ++c)
        width += oneRow ? rows.first().at(c).box.width() : widths.at(c);
    double height = gapY * (rows.size() - 1);
    for (double h : tall)
        height += h;
    QRectF before;
    for (const Unit &u : all)
        before = before.united(u.box);
    const QPointF origin = before.center() - QPointF(width / 2, height / 2);

    int moved = 0;
    double y = origin.y();
    for (int r = 0; r < rows.size(); ++r) {
        double x = origin.x();
        for (int c = 0; c < rows.at(r).size(); ++c) {
            const Unit &u = rows.at(r).at(c);
            // A column is one cell wide, and its units share a centre line.
            const double cellWidth = oneRow ? u.box.width() : widths.at(c);
            const QPointF want(x + (cellWidth - u.box.width()) / 2,
                               y + (tall.at(r) - u.box.height()) / 2);
            // Already in place to a thousandth of a point is in place, so a
            // tidy selection tidied again leaves no empty undo step.
            const QPointF delta = want - u.box.topLeft();
            if (qAbs(delta.x()) + qAbs(delta.y()) > 0.001 && moveObjects(u.ids, delta) > 0)
                ++moved;
            x += cellWidth + gapX;
        }
        y += tall.at(r) + gapY;
    }
    return moved;
}

// ------------------------------------------------------------------ groups ---

QStringList Publication::objectsInGroup(const QString &groupId) const
{
    if (groupId.isEmpty())
        return {};
    // Every group inside this one, found by walking down from it.
    QSet<QString> family{groupId};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const Group &g : groups()) {
            if (!g.parentId.isEmpty() && family.contains(g.parentId) && !family.contains(g.id)) {
                family.insert(g.id);
                grew = true;
            }
        }
    }
    QStringList out;
    for (const PageObject &o : objects()) {
        if (!o.groupId.isEmpty() && family.contains(o.groupId))
            out.append(o.id);
    }
    return out;
}

QString Publication::outermostGroup(const QString &objectId) const
{
    const PageObject *o = object(objectId);
    if (!o || o->groupId.isEmpty())
        return {};
    QString at = o->groupId;
    QSet<QString> seen;
    while (const Group *g = group(at)) {
        if (g->parentId.isEmpty() || seen.contains(g->parentId))
            break;
        seen.insert(at);
        at = g->parentId;
    }
    return at;
}

QString Publication::groupWithin(const QString &objectId, const QString &within) const
{
    const PageObject *o = object(objectId);
    if (!o || o->groupId.isEmpty())
        return {};
    if (within.isEmpty())
        return outermostGroup(objectId);
    QString at = o->groupId;
    QSet<QString> seen;
    while (const Group *g = group(at)) {
        if (g->parentId == within)
            return at;
        if (g->parentId.isEmpty() || seen.contains(g->parentId))
            return {};
        seen.insert(at);
        at = g->parentId;
    }
    return {};
}

QString Publication::groupObjects(const QStringList &ids)
{
    QVector<PageObject> &objects = mutableObjects();
    QVector<Group> &groupList = mutableGroups();

    // Grouping something that is already in a group takes the whole group in,
    // nested — otherwise "group these two" would quietly tear apart a group
    // one of them was in.
    QSet<QString> members;
    QSet<QString> nested;
    for (const QString &id : ids) {
        const QString outer = outermostGroup(id);
        if (outer.isEmpty())
            members.insert(id);
        else
            nested.insert(outer);
    }
    if (members.size() + nested.size() < 2)
        return {};

    Group fresh;
    fresh.id = newId();
    fresh.name = QStringLiteral("Group");
    groupList.append(fresh);

    for (PageObject &o : objects) {
        if (members.contains(o.id))
            o.groupId = fresh.id;
    }
    for (Group &g : groupList) {
        if (nested.contains(g.id))
            g.parentId = fresh.id;
    }

    // A group is one thing on the page, so its members have to be together in
    // the z-order: otherwise something that is not in the group could sit
    // between two things that are, and bringing the group forward would have
    // to move it too. They gather at the frontmost member's place.
    const QStringList all = objectsInGroup(fresh.id);
    if (all.size() > 1) {
        int front = -1;
        for (int i = 0; i < objects.size(); ++i) {
            if (all.contains(objects.at(i).id))
                front = i;
        }
        QVector<PageObject> taken;
        QVector<PageObject> rest;
        for (const PageObject &o : objects) {
            if (all.contains(o.id))
                taken.append(o);
            else
                rest.append(o);
        }
        const int at = qBound(0, front - taken.size() + 1, rest.size());
        objects = rest.mid(0, at) + taken + rest.mid(at);
    }

    touch();
    return fresh.id;
}

QStringList Publication::ungroup(const QString &groupId)
{
    const Group *g = group(groupId);
    if (!g)
        return {};
    const QString parent = g->parentId;
    const QStringList freed = objectsInGroup(groupId);

    QVector<PageObject> &objects = mutableObjects();
    QVector<Group> &groupList = mutableGroups();
    for (PageObject &o : objects) {
        if (o.groupId == groupId) {
            o.groupId = parent;
            // Ungrouped, a cell is a picture frame like any other.
            o.gridCell = QRect();
        }
    }
    for (Group &other : groupList) {
        if (other.parentId == groupId)
            other.parentId = parent;
    }
    for (int i = groupList.size() - 1; i >= 0; --i) {
        if (groupList.at(i).id == groupId)
            groupList.remove(i);
    }
    pruneGroups(groupList, objects);
    touch();
    return freed;
}

void Publication::addGroup(const Group &group)
{
    if (group.id.isEmpty() || this->group(group.id))
        return;
    mutableGroups().append(group);
    touch();
}

void Publication::setGroupProperties(const QString &groupId, bool scaleLineWidths, bool scaleText)
{
    QVector<Group> &groupList = mutableGroups();
    for (Group &g : groupList) {
        if (g.id != groupId)
            continue;
        if (g.scaleLineWidths == scaleLineWidths && g.scaleText == scaleText)
            return;
        g.scaleLineWidths = scaleLineWidths;
        g.scaleText = scaleText;
        touch();
        return;
    }
}

void Publication::setGroupName(const QString &groupId, const QString &name)
{
    for (Group &g : mutableGroups()) {
        if (g.id != groupId || g.name == name)
            continue;
        g.name = name;
        touch();
        return;
    }
}

void Publication::setGroupKeepsProportions(const QString &groupId, bool keep)
{
    for (Group &g : mutableGroups()) {
        if (g.id != groupId || g.keepProportions == keep)
            continue;
        g.keepProportions = keep;
        touch();
        return;
    }
}

// -------------------------------------------------------------------- lock ---

void Publication::setObjectsLocked(const QStringList &ids, bool locked)
{
    QVector<PageObject> &objects = mutableObjects();
    bool any = false;
    for (PageObject &o : objects) {
        if (!ids.contains(o.id) || o.locked == locked)
            continue;
        o.locked = locked;
        any = true;
    }
    if (any)
        touch();
}

void Publication::setObjectsPositionLocked(const QStringList &ids, bool locked)
{
    QVector<PageObject> &objects = mutableObjects();
    bool any = false;
    for (PageObject &o : objects) {
        if (!ids.contains(o.id) || o.positionLocked == locked)
            continue;
        o.positionLocked = locked;
        any = true;
    }
    if (any)
        touch();
}

int Publication::setAltText(const QStringList &ids, const QString &text, bool decorative)
{
    // Decorative objects carry no words: keeping old ones would put them back
    // the moment the box is unticked, which is not what unticking it means.
    const QString words = decorative ? QString() : text.trimmed();
    QVector<PageObject> &objects = mutableObjects();
    int changed = 0;
    for (PageObject &o : objects) {
        if (!ids.contains(o.id) || (o.altText == words && o.decorative == decorative))
            continue;
        o.altText = words;
        o.decorative = decorative;
        ++changed;
    }
    if (changed)
        touch();
    return changed;
}

int Publication::unlockAll()
{
    QVector<PageObject> &objects = mutableObjects();
    int count = 0;
    for (PageObject &o : objects) {
        if (!o.locked && !o.positionLocked)
            continue;
        o.locked = false;
        o.positionLocked = false;
        ++count;
    }
    if (count > 0)
        touch();
    return count;
}

// -------------------------------------------------------------- transforms ---

int Publication::rotateObjects(const QStringList &ids, double degrees, const QPointF &centre,
                               bool haveCentre)
{
    if (qFuzzyIsNull(degrees))
        return 0;
    const QPointF pivot = haveCentre ? centre : boundsOf(ids).center();

    QTransform about;
    about.translate(pivot.x(), pivot.y());
    about.rotate(degrees);
    about.translate(-pivot.x(), -pivot.y());

    int turned = 0;
    for (const QString &id : ids) {
        const PageObject *current = object(id);
        if (!current || current->fixedInPlace())
            continue;
        PageObject next = *current;
        // Two parts: the object turns on the spot, and its centre travels
        // round the pivot. With one object and its own centre as the pivot the
        // second part is nothing, which is why the simple case stays simple.
        next.rotation = std::fmod(next.rotation + degrees, 360.0);
        const QPointF was = current->box.normalized().center();
        const QPointF now = about.map(was);
        next.box.translate(now - was);
        updateObject(next);
        ++turned;
    }
    return turned;
}

int Publication::shearObjects(const QStringList &ids, double degreesX, double degreesY)
{
    int sheared = 0;
    for (const QString &id : ids) {
        const PageObject *current = object(id);
        if (!current || current->fixedInPlace())
            continue;
        PageObject next = *current;
        next.shearX = qBound(-89.0, degreesX, 89.0);
        next.shearY = qBound(-89.0, degreesY, 89.0);
        if (qFuzzyCompare(next.shearX + 100.0, current->shearX + 100.0)
            && qFuzzyCompare(next.shearY + 100.0, current->shearY + 100.0))
            continue;
        updateObject(next);
        ++sheared;
    }
    return sheared;
}

int Publication::flipObjects(const QStringList &ids, Qt::Orientation axis)
{
    const QRectF whole = boundsOf(ids);
    if (whole.isNull())
        return 0;
    const bool horizontal = axis == Qt::Horizontal;

    int flipped = 0;
    for (const QString &id : ids) {
        const PageObject *current = object(id);
        if (!current || current->fixedInPlace())
            continue;
        PageObject next = *current;
        if (horizontal)
            next.flipH = !next.flipH;
        else
            next.flipV = !next.flipV;
        // Several objects mirror about the selection as a whole, so a flipped
        // arrangement is the mirror image of the arrangement and not each
        // object flipped where it stands.
        const QRectF b = current->bounds();
        if (horizontal)
            next.box.translate(whole.left() + whole.right() - b.right() - b.left(), 0);
        else
            next.box.translate(0, whole.top() + whole.bottom() - b.bottom() - b.top());
        // A rotation mirrors too, or a flipped page would turn the wrong way.
        if (!qFuzzyIsNull(next.rotation))
            next.rotation = std::fmod(-next.rotation + 360.0, 360.0);
        updateObject(next);
        ++flipped;
    }
    return flipped;
}

// ------------------------------------------------- duplicate and replicate ---

QStringList Publication::duplicateObjects(const QStringList &ids, const QPointF &offset)
{
    const QStringList ordered = inPaintOrder(objects(), ids);
    if (ordered.isEmpty())
        return {};

    // Groups are copied as groups: the copy of a group of four is a group of
    // four and not four loose objects. Each original group gets one copy, and
    // the copies' parents are re-pointed at each other once they all exist.
    QHash<QString, QString> groupCopies;
    for (const QString &id : ordered) {
        const PageObject *o = object(id);
        if (!o || o->groupId.isEmpty())
            continue;
        QString walk = o->groupId;
        while (const Group *g = group(walk)) {
            const QString parent = g->parentId;
            if (!groupCopies.contains(walk)) {
                Group copy = *g;
                copy.id = newId();
                groupCopies.insert(walk, copy.id);
                mutableGroups().append(copy);
            }
            if (parent.isEmpty())
                break;
            walk = parent;
        }
    }
    {
        QVector<Group> &groupList = mutableGroups();
        for (Group &g : groupList) {
            if (!groupCopies.values().contains(g.id))
                continue;
            const auto renamed = groupCopies.constFind(g.parentId);
            if (renamed != groupCopies.cend())
                g.parentId = renamed.value();
        }
    }

    QStringList made;
    for (const QString &id : ordered) {
        const PageObject *o = object(id);
        if (!o)
            continue;
        PageObject copy = *o;
        copy.id = newId();
        copy.box.translate(offset);
        const auto inGroup = groupCopies.constFind(copy.groupId);
        copy.groupId = inGroup == groupCopies.cend() ? QString() : inGroup.value();
        // The copy of a text frame would otherwise show the *same* story, and
        // two frames showing one story are a chain. A duplicate is a new piece
        // of writing that happens to have the same words in it.
        if (const Text::Story *original = story(copy.storyId)) {
            Text::Story fresh = *original;
            fresh.id = newId();
            fresh.frames = {copy.id};
            setStory(fresh);
            copy.storyId = fresh.id;
        }
        made.append(addObject(copy));
    }
    pruneGroups(mutableGroups(), mutableObjects());
    return made;
}

QStringList Publication::replicateObjects(const QStringList &ids, const Replication &setup)
{
    const int across = qBound(1, setup.across, 200);
    const int down = qBound(1, setup.down, 200);
    if (across * down <= 1)
        return {};

    const QRectF whole = boundsOf(ids);
    double stepX = setup.offsetX;
    double stepY = setup.offsetY;
    if (setup.useGap) {
        stepX += whole.width();
        stepY += whole.height();
    }

    QStringList made;
    beginBulk();
    for (int row = 0; row < down; ++row) {
        for (int column = 0; column < across; ++column) {
            if (row == 0 && column == 0)
                continue; // the original is the first of the grid
            double x = stepX * column;
            if (setup.stagger && row % 2 == 1)
                x += stepX / 2.0;
            made += duplicateObjects(ids, QPointF(x, stepY * row));
        }
    }
    endBulk();
    return made;
}

// ------------------------------------------------------------------ curves ---

bool Publication::convertToCurves(const QString &id)
{
    const PageObject *current = object(id);
    if (!current)
        return false;
    // Text has a story, not an outline — converting *this* way would throw the
    // words away and leave a rectangle. convertTextToCurves() below is the
    // operation for text, and it outlines the letters instead.
    if (isTextual(current->type) || current->type == ObjectType::Picture
        || current->type == ObjectType::Pdf)
        return false;
    if (current->type == ObjectType::Curves)
        return false;

    PageObject next = *current;
    const QRectF b = next.box.normalized();
    // The warp is baked in, because a curve's nodes *are* its shape: what you
    // saw is what you get, and the envelope has nothing left to warp.
    QPainterPath local = current->localPath();
    next.mesh = Mesh();
    next.clip = Curve();
    next.curve = Curve::fromPath(local);
    next.type = ObjectType::Curves;
    next.shapeId.clear();
    next.shapeParameters.clear();
    next.cornerRadius = 0;
    const QPointF shift = next.curve.normalise();
    next.box = QRectF(b.topLeft() - shift, next.curve.bounds().size());
    updateObject(next);
    return true;
}

bool Publication::convertTextToCurves(const QString &id, QString *reason)
{
    const auto refuse = [reason](const QString &why) {
        if (reason)
            *reason = why;
        return false;
    };

    const PageObject *current = object(id);
    if (!current || !isTextual(current->type))
        return refuse(QStringLiteral("Only text can be converted to curves this way."));

    const QRectF b = current->box.normalized();
    const QString storyId = current->storyId;

    // The glyphs first, and everything that reads the document before anything
    // that writes to it: `layoutFor()` hands back a reference into the layout
    // cache, and the first `touch()` of a mutation empties that cache.
    QPainterPath glyphs;
    Ink::Colour ink = current->style.colour;
    if (current->path.isOn()) {
        // Text on a path is already laid out in the object's own coordinates,
        // which is where a curve's nodes live.
        const Text::PathLayout laid = pathTextLayout(*current);
        if (laid.glyphs.isEmpty())
            return refuse(QStringLiteral("There is no text here to outline."));
        if (laid.overflows)
            return refuse(QStringLiteral(
                "The text is longer than its path. Shorten it, or fit it to the path, "
                "before converting — the part that runs off the end has no outline and "
                "would be lost."));
        glyphs = Text::glyphOutline(laid);
        ink = laid.glyphs.first().format.colour;
    } else {
        const Text::Story *writing = story(storyId);
        // A chain is several windows on to one piece of writing, and this
        // operation has only one object to put the result in. Outlining one
        // frame's share would leave those words on the page twice — as curves
        // here, and as text reflowed into the frames that are left — and
        // taking them out of the story instead would edit writing the other
        // frames are showing. Neither is what the button means, so it says so
        // rather than choosing.
        if (writing && writing->frames.size() > 1)
            return refuse(QStringLiteral(
                "This frame is linked to others, and they share one story. Unlink it "
                "first; converting one frame of a chain would leave its words on the "
                "page twice."));
        const Text::Result &flow = layoutFor(storyId);
        // The overflow indicator exists because text nobody can see is the
        // most expensive mistake in a publication (`X5` p. 170). A conversion
        // that silently threw the overflow away would be that mistake with the
        // indicator switched off, so it is a refusal and not a loss.
        if (flow.overflows)
            return refuse(QStringLiteral(
                "There is more text than this frame shows. The words below the fold "
                "have no outline and would be lost — make the frame bigger, or shrink "
                "the text to fit, and convert then."));
        glyphs = Text::glyphOutline(flow, id).translated(-b.topLeft());
        if (glyphs.isEmpty())
            return refuse(QStringLiteral("There is no text here to outline."));
        if (const Text::FrameResult *mine = flow.frame(id))
            ink = firstInk(mine->lines, ink);
    }

    PageObject next = *current;
    next.type = ObjectType::Curves;
    next.curve = Curve::fromPath(glyphs);
    // The letters are what is kept, so the curve takes the text's colour. The
    // frame's own background fill and border were drawn behind and around the
    // words rather than being part of them, and a curve has one fill.
    next.fill = Ink::Fill::solid(ink);
    next.line = Ink::Stroke();
    next.storyId.clear();
    next.text.clear();
    next.field = Field::None;
    next.path = PathSettings();
    next.balanceColumns = false;
    // A warp never reached the text — the renderer warps pictures and shapes
    // and draws a story straight — so baking it in is not what the person saw.
    // Leaving it set would warp the curve that replaces the words.
    next.mesh = Mesh();
    next.clip = Curve();
    next.shapeId.clear();
    next.shapeParameters.clear();
    next.cornerRadius = 0;
    const QPointF shift = next.curve.normalise();
    next.box = QRectF(b.topLeft() - shift, next.curve.bounds().size());

    beginBulk();
    updateObject(next);
    // The story goes with the words. It showed in this frame and no other —
    // the chain case was refused above — so once the frame is a curve there is
    // nothing left showing it, and a story no frame shows is a piece of
    // writing nobody can reach.
    removeStory(storyId);
    endBulk();
    return true;
}

bool Publication::convertTextObject(const QString &id, ObjectType to, QString *reason,
                                    int *dropped)
{
    const auto refuse = [reason](const QString &why) {
        if (reason)
            *reason = why;
        return false;
    };
    if (dropped)
        *dropped = 0;

    const PageObject *current = object(id);
    if (!current || !isTextual(current->type)
        || (to != ObjectType::TextFrame && to != ObjectType::ArtisticText))
        return refuse(QStringLiteral("Only text can be converted this way."));
    if (current->type == to)
        return refuse(to == ObjectType::TextFrame ? QStringLiteral("That is a text frame already.")
                                                  : QStringLiteral("That is artistic text already."));

    PageObject next = *current;
    next.type = to;
    const double inset = qMax(0.0, current->style.inset);

    if (to == ObjectType::TextFrame) {
        // A frame needs air between its edge and its text; artistic text has
        // none because it is set as artwork. The box takes that air on as well,
        // so the text stays where it was and the longest line still fits.
        if (qFuzzyIsNull(next.style.inset))
            next.style.inset = 2.0;
        const double grow = next.style.inset - inset;
        next.box = current->box.normalized().adjusted(-grow, -grow, grow, grow);
        updateObject(next);
        return true;
    }

    const QString storyId = current->storyId;
    const Text::Story *writing = story(storyId);
    if (writing && writing->frames.size() > 1)
        return refuse(QStringLiteral(
            "This frame is linked to others, and they share one story. Unlink it first; "
            "artistic text holds a story on its own."));

    // Read the lines before anything writes: `layoutFor()` hands back a
    // reference into the cache the first `touch()` empties.
    Text::Story edited;
    int gone = 0;
    if (writing && !current->path.isOn()) {
        edited = *writing;
        const Text::Result &flow = layoutFor(storyId);
        const Text::FrameResult *mine = flow.frame(id);
        const QVector<Text::Line> lines = mine ? mine->lines : QVector<Text::Line>();
        // What the frame could not show goes, as PhotoCraft's `to_point` drops
        // the lines its box hides: artistic text would otherwise show text
        // nobody had seen on the page.
        if (flow.overflows) {
            if (lines.isEmpty())
                return refuse(QStringLiteral(
                    "The frame is too small to show any of its text, so there is nothing "
                    "to keep. Make it bigger and convert then."));
            const Text::Caret end{lines.last().paragraph,
                                  lines.last().start + lines.last().length};
            const Text::Range hidden(end, edited.end());
            gone = edited.toOffset(hidden.to) - edited.toOffset(hidden.from);
            edited.remove(hidden);
        }
        // Every wrap inside a paragraph becomes a soft return, from the last
        // back so the offsets still to come stand. A soft return and not a
        // paragraph break: the paragraph's spacing and first-line indent are
        // not spent again on each line, so the lines stay where they were.
        for (int i = lines.size() - 1; i > 0; --i) {
            const Text::Line &before = lines.at(i - 1);
            const Text::Line &line = lines.at(i);
            if (line.paragraph != before.paragraph || before.softBreak || line.start <= 0)
                continue;
            const QChar previous = edited.paragraphs.at(line.paragraph).text.at(line.start - 1);
            const Text::Caret at{line.paragraph, line.start};
            // A word broken by the hyphenator keeps the hyphen it was drawn with.
            const QString wrap = before.hyphenated ? QStringLiteral("-") + Text::lineBreak()
                                                   : QString(Text::lineBreak());
            if (previous == QLatin1Char(' ') || previous == QChar(0x00AD))
                edited.replace(Text::Range(Text::Caret{line.paragraph, line.start - 1}, at), wrap);
            else
                edited.insert(at, wrap);
        }
        // Autofit is a frame's: artistic text is the size of its text.
        edited.autofit = Text::Autofit::None;
        edited.fitScale = 100.0;
    }

    // Artistic text has no inset, so the box comes in by the frame's to keep
    // the text where it was; hugArtisticText() then makes it the text's size,
    // holding the edge the text is aligned to.
    const QRectF box = current->box.normalized();
    next.box = box.adjusted(qMin(inset, box.width() / 2), qMin(inset, box.height() / 2),
                            -qMin(inset, box.width() / 2), -qMin(inset, box.height() / 2));
    next.style.inset = 0.0;
    next.style.columns = 1;
    next.balanceColumns = false;

    beginBulk();
    if (writing && !current->path.isOn())
        setStory(edited);
    updateObject(next);
    if (!storyId.isEmpty())
        hugArtisticText(storyId);
    endBulk();
    if (dropped)
        *dropped = gone;
    return true;
}

QString Publication::combineCurves(const QStringList &ids)
{
    const QStringList ordered = inPaintOrder(objects(), ids);
    if (ordered.size() < 2)
        return {};

    const PageObject *bottom = object(ordered.first());
    if (!bottom)
        return {};
    PageObject merged = *bottom;
    merged.type = ObjectType::Curves;
    merged.shapeId.clear();
    merged.shapeParameters.clear();
    merged.mesh = Mesh();
    merged.clip = Curve();
    merged.rotation = 0;
    merged.shearX = merged.shearY = 0;
    merged.flipH = merged.flipV = false;

    // Even-odd is the whole point: two overlapping discs combined are a ring,
    // and with a winding rule they would be a disc.
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    for (const QString &id : ordered) {
        const PageObject *o = object(id);
        if (!o)
            continue;
        path.addPath(o->outline());
    }

    merged.curve = Curve::fromPath(path);
    merged.curve.fillRule = Qt::OddEvenFill;
    const QRectF bounds = merged.curve.bounds();
    merged.curve.normalise();
    merged.box = QRectF(bounds.topLeft(), bounds.size());

    beginBulk();
    for (int i = ordered.size() - 1; i >= 1; --i)
        removeObject(ordered.at(i));
    updateObject(merged);
    pruneGroups(mutableGroups(), mutableObjects());
    endBulk();
    return merged.id;
}

QString Publication::joinOutlines(const QStringList &ids, BooleanOp op)
{
    const QStringList ordered = inPaintOrder(objects(), ids);
    if (ordered.size() < 2)
        return {};

    const PageObject *bottom = object(ordered.first());
    if (!bottom)
        return {};
    PageObject result = *bottom;

    QPainterPath path = bottom->outline();
    for (int i = 1; i < ordered.size(); ++i) {
        const PageObject *o = object(ordered.at(i));
        if (!o)
            continue;
        path = booleanPath(path, o->outline(), op);
    }
    if (path.isEmpty()) {
        // Subtracting everything away leaves nothing, and an object of no
        // size is worse than none: take them all off the page.
        beginBulk();
        for (const QString &id : ordered)
            removeObject(id);
        pruneGroups(mutableGroups(), mutableObjects());
        endBulk();
        return {};
    }

    result.type = ObjectType::Curves;
    result.shapeId.clear();
    result.shapeParameters.clear();
    result.mesh = Mesh();
    result.clip = Curve();
    result.rotation = 0;
    result.shearX = result.shearY = 0;
    result.flipH = result.flipV = false;
    result.curve = Curve::fromPath(path);
    const QRectF bounds = result.curve.bounds();
    result.curve.normalise();
    result.box = QRectF(bounds.topLeft(), bounds.size());

    beginBulk();
    for (int i = ordered.size() - 1; i >= 1; --i)
        removeObject(ordered.at(i));
    updateObject(result);
    pruneGroups(mutableGroups(), mutableObjects());
    endBulk();
    return result.id;
}

int Publication::cropToShape(const QStringList &ids)
{
    const QStringList ordered = inPaintOrder(objects(), ids);
    if (ordered.size() < 2)
        return 0;

    const PageObject *cutter = object(ordered.last());
    if (!cutter)
        return 0;
    const QPainterPath shape = cutter->outline();

    int cropped = 0;
    beginBulk();
    for (int i = 0; i < ordered.size() - 1; ++i) {
        const PageObject *current = object(ordered.at(i));
        if (!current)
            continue;
        PageObject next = *current;
        // The crop is stored in the object's own coordinates, which is what
        // makes it travel with the object when it is moved and scale with it
        // when it is resized.
        bool invertible = false;
        const QTransform back = next.transform().inverted(&invertible);
        QPainterPath local = invertible ? back.map(shape) : shape;
        local.translate(-next.box.normalized().topLeft());
        if (!next.clip.isEmpty())
            local = local.intersected(next.clip.path());
        next.clip = Curve::fromPath(local);
        updateObject(next);
        ++cropped;
    }
    removeObject(ordered.last());
    pruneGroups(mutableGroups(), mutableObjects());
    endBulk();
    return cropped;
}

QStringList Publication::splitCurve(const QString &id)
{
    const PageObject *current = object(id);
    if (!current || current->type != ObjectType::Curves)
        return {};
    if (current->curve.subpaths.size() < 2)
        return {};

    const QRectF origin = current->box.normalized();
    const QVector<Subpath> pieces = current->curve.subpaths;
    const PageObject prototype = *current;

    QStringList made;
    beginBulk();
    removeObject(id);
    for (const Subpath &piece : pieces) {
        PageObject part = prototype;
        part.id.clear();
        part.groupId.clear();
        part.curve = Curve();
        part.curve.fillRule = prototype.curve.fillRule;
        part.curve.subpaths = {piece};
        const QRectF bounds = part.curve.bounds();
        part.curve.normalise();
        part.box = QRectF(origin.topLeft() + bounds.topLeft(), bounds.size());
        made.append(addObject(part));
    }
    pruneGroups(mutableGroups(), mutableObjects());
    endBulk();
    return made;
}

bool Publication::setMesh(const QString &id, const Mesh &mesh)
{
    const PageObject *current = object(id);
    if (!current)
        return false;
    PageObject next = *current;
    next.mesh = mesh;
    updateObject(next);
    return true;
}

} // namespace Doc

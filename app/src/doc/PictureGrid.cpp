#include "Publication.h"

#include <QJsonArray>

#include <algorithm>

// Insert ▸ Picture Grid (JAN-1083). A grid is a group of empty picture frames
// with a PictureGrid on the group and each frame's slot on the frame, so a
// cell is a picture frame in every other way: what fills it, crops it, pans
// and zooms in it and exports it is the code every picture frame already
// goes through. Like the rest of Publication's files this emits no undo entry
// of its own; the caller wraps it in UndoStack::begin() and commit().
namespace Doc {

namespace {

QJsonArray toArray(const QVector<double> &values)
{
    QJsonArray out;
    for (double v : values)
        out.append(v);
    return out;
}

QVector<double> weightsFrom(const QJsonValue &value)
{
    QVector<double> out;
    for (const QJsonValue &v : value.toArray()) {
        const double w = v.toDouble();
        // A track of no size, or a negative one, is a file that has been
        // edited by hand; it is not a grid any more.
        if (!(w > 0))
            return {};
        out.append(w);
    }
    return out;
}

/** Where each track starts and how long it is, along one axis. */
QVector<QPair<double, double>> tracks(double start, double length,
                                      const QVector<double> &weights, double gap)
{
    double total = 0;
    for (double w : weights)
        total += w;
    const double room = qMax(0.0, length - gap * (weights.size() - 1));
    QVector<QPair<double, double>> out;
    double at = start;
    for (double w : weights) {
        const double size = total > 0 ? room * w / total : 0;
        out.append({at, size});
        at += size + gap;
    }
    return out;
}

PictureGridLayout collage(const char *id, const char *name, QVector<double> columns,
                          QVector<double> rows, QVector<QRect> cells)
{
    return {QString::fromLatin1(id), QString::fromUtf8(name), std::move(columns),
            std::move(rows), std::move(cells)};
}

} // namespace

QJsonObject PictureGrid::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("columns")] = toArray(columns);
    o[QStringLiteral("rows")] = toArray(rows);
    o[QStringLiteral("gap")] = gap;
    o[QStringLiteral("margin")] = margin;
    return o;
}

PictureGrid PictureGrid::fromJson(const QJsonObject &o)
{
    PictureGrid g;
    g.columns = weightsFrom(o.value(QStringLiteral("columns")));
    g.rows = weightsFrom(o.value(QStringLiteral("rows")));
    if (!g.isOn())
        return {};
    g.gap = qMax(0.0, o.value(QStringLiteral("gap")).toDouble());
    g.margin = qMax(0.0, o.value(QStringLiteral("margin")).toDouble());
    return g;
}

PictureGridLayout uniformPictureGrid(int rows, int columns)
{
    PictureGridLayout layout;
    rows = qMax(1, rows);
    columns = qMax(1, columns);
    layout.id = QStringLiteral("grid");
    layout.name = QStringLiteral("%1 × %2 grid").arg(rows).arg(columns);
    layout.columns = QVector<double>(columns, 1.0);
    layout.rows = QVector<double>(rows, 1.0);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
            layout.cells.append(QRect(c, r, 1, 1));
    return layout;
}

const QVector<PictureGridLayout> &pictureGridCollages()
{
    // QRect(column, row, columns spanned, rows spanned), reading order.
    static const QVector<PictureGridLayout> layouts{
        collage("feature-left-2", "Big picture left, two on the right", {2, 1}, {1, 1},
                {QRect(0, 0, 1, 2), QRect(1, 0, 1, 1), QRect(1, 1, 1, 1)}),
        collage("feature-top-2", "Big picture on top, two below", {1, 1}, {2, 1},
                {QRect(0, 0, 2, 1), QRect(0, 1, 1, 1), QRect(1, 1, 1, 1)}),
        collage("feature-left-3", "Big picture left, three on the right", {2, 1}, {1, 1, 1},
                {QRect(0, 0, 1, 3), QRect(1, 0, 1, 1), QRect(1, 1, 1, 1), QRect(1, 2, 1, 1)}),
        collage("feature-top-3", "Big picture on top, three below", {1, 1, 1}, {2, 1},
                {QRect(0, 0, 3, 1), QRect(0, 1, 1, 1), QRect(1, 1, 1, 1), QRect(2, 1, 1, 1)}),
        collage("centre-4", "Tall picture in the middle, two each side", {1, 2, 1}, {1, 1},
                {QRect(0, 0, 1, 1), QRect(1, 0, 1, 2), QRect(2, 0, 1, 1), QRect(0, 1, 1, 1),
                 QRect(2, 1, 1, 1)}),
        collage("strip-3", "Three tall pictures side by side", {1, 1, 1}, {1},
                {QRect(0, 0, 1, 1), QRect(1, 0, 1, 1), QRect(2, 0, 1, 1)}),
    };
    return layouts;
}

QVector<QRectF> pictureGridRects(const QRectF &box, const PictureGrid &grid,
                                 const QVector<QRect> &cells)
{
    const QRectF inner = box.normalized().adjusted(grid.margin, grid.margin, -grid.margin,
                                                   -grid.margin);
    const auto across = tracks(inner.left(), inner.width(), grid.columns, grid.gap);
    const auto down = tracks(inner.top(), inner.height(), grid.rows, grid.gap);
    QVector<QRectF> out;
    for (const QRect &cell : cells) {
        const int c0 = qBound(0, cell.left(), across.size() - 1);
        const int c1 = qBound(c0, cell.right(), across.size() - 1);
        const int r0 = qBound(0, cell.top(), down.size() - 1);
        const int r1 = qBound(r0, cell.bottom(), down.size() - 1);
        const double left = across.at(c0).first;
        const double right = across.at(c1).first + across.at(c1).second;
        const double top = down.at(r0).first;
        const double bottom = down.at(r1).first + down.at(r1).second;
        out.append(QRectF(QPointF(left, top), QPointF(qMax(left, right), qMax(top, bottom))));
    }
    return out;
}

QString Publication::insertPictureGrid(const QRectF &box, const PictureGridLayout &layout,
                                       double gap, double margin)
{
    if (layout.columns.isEmpty() || layout.rows.isEmpty() || layout.cells.isEmpty()
        || box.isEmpty())
        return {};

    PictureGrid grid;
    grid.columns = layout.columns;
    grid.rows = layout.rows;
    grid.gap = qMax(0.0, gap);
    grid.margin = qMax(0.0, margin);

    const QVector<QRectF> rects = pictureGridRects(box, grid, layout.cells);
    QStringList ids;
    for (int i = 0; i < rects.size(); ++i) {
        PageObject frame;
        frame.type = ObjectType::Picture;
        frame.box = rects.at(i);
        frame.gridCell = layout.cells.at(i);
        frame.name = QStringLiteral("Cell %1").arg(i + 1);
        ids.append(addObject(frame));
    }

    QString groupId;
    if (ids.size() > 1) {
        groupId = groupObjects(ids);
    } else {
        // groupObjects() wants two things; a one-cell grid is still a grid,
        // because its spacing can be changed.
        Group g;
        g.id = newId();
        mutableGroups().append(g);
        for (PageObject &o : mutableObjects())
            if (o.id == ids.first())
                o.groupId = g.id;
        groupId = g.id;
    }
    for (Group &g : mutableGroups()) {
        if (g.id != groupId)
            continue;
        g.name = layout.id == QLatin1String("grid") ? QStringLiteral("Picture Grid")
                                                    : QStringLiteral("Picture Collage");
        g.grid = grid;
    }
    touch();
    return groupId;
}

const PictureGrid *Publication::pictureGrid(const QString &groupId) const
{
    const Group *g = group(groupId);
    return g && g->grid.isOn() ? &g->grid : nullptr;
}

bool Publication::setPictureGridSpacing(const QString &groupId, double gap, double margin)
{
    const PictureGrid *current = pictureGrid(groupId);
    if (!current)
        return false;

    // The grid's edge is read off its cells, not stored: the group may have
    // been moved or resized since it was made, and the cells are where it is.
    QVector<int> at;
    QVector<QRect> cells;
    QRectF edge;
    const QVector<PageObject> &objects = this->objects();
    for (int i = 0; i < objects.size(); ++i) {
        const PageObject &o = objects.at(i);
        if (o.groupId != groupId || o.gridCell.isNull())
            continue;
        at.append(i);
        cells.append(o.gridCell);
        edge = edge.isNull() ? o.box.normalized() : edge.united(o.box.normalized());
    }
    if (cells.isEmpty())
        return false;
    edge.adjust(-current->margin, -current->margin, current->margin, current->margin);

    PictureGrid next = *current;
    next.gap = qMax(0.0, gap);
    next.margin = qMax(0.0, margin);
    for (Group &g : mutableGroups())
        if (g.id == groupId)
            g.grid = next;

    const QVector<QRectF> rects = pictureGridRects(edge, next, cells);
    QVector<PageObject> &edited = mutableObjects();
    for (int i = 0; i < at.size(); ++i) {
        PageObject &o = edited[at.at(i)];
        const QRectF was = o.box.normalized();
        const QRectF to = rects.at(i);
        // The crop outline and anything else drawn in the frame's own
        // coordinates follow the box, as a resize would make them.
        if (was.width() > 0 && was.height() > 0)
            o.scaleGeometry(to.width() / was.width(), to.height() / was.height());
        o.box = to;
    }
    touch();
    return true;
}

int Publication::fillPictureGrid(const QString &groupId, const QStringList &paths,
                                 const QString &firstCell, QStringList *unplaced)
{
    if (!pictureGrid(groupId)) {
        if (unplaced)
            *unplaced = paths;
        return 0;
    }
    struct Cell
    {
        QRect slot;
        QString id;
        bool open;
    };
    QVector<Cell> cells;
    for (const PageObject &o : objects())
        if (o.groupId == groupId && !o.gridCell.isNull() && !o.locked)
            cells.append({o.gridCell, o.id, o.isEmptyPictureFrame()});
    std::stable_sort(cells.begin(), cells.end(), [](const Cell &a, const Cell &b) {
        return a.slot.y() != b.slot.y() ? a.slot.y() < b.slot.y() : a.slot.x() < b.slot.x();
    });

    // Reading order from the cell the pictures were dropped on, round to the
    // start: dropping three on the second cell fills the second, third and
    // fourth rather than the first.
    int start = 0;
    for (int i = 0; i < cells.size(); ++i)
        if (cells.at(i).id == firstCell)
            start = i;
    QStringList targets;
    for (int k = 0; k < cells.size(); ++k) {
        const Cell &c = cells.at((start + k) % cells.size());
        if (c.open || (k == 0 && c.id == firstCell))
            targets.append(c.id);
    }

    int placed = 0;
    for (const QString &path : paths) {
        if (placed >= targets.size() || !setPictureSource(targets.at(placed), path, false))
            break;
        ++placed;
    }
    if (unplaced)
        *unplaced = paths.mid(placed);
    return placed;
}

} // namespace Doc

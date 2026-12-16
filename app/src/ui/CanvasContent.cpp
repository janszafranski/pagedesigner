#include "CanvasView.h"

#include "../Tokens.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

// The canvas's half of section F (`P7`): drawing a table, a chart, a calendar
// and a connector out, selecting a cell, typing into one, and adding and
// moving the connection points a connector attaches to.
//
// A member of CanvasView, defined here rather than in CanvasView.cpp for the
// same reason CanvasPictures.cpp exists: the canvas is two and a half thousand
// lines and these gestures are their own subject.
//
// Two rules, both the same ones CanvasPictures.cpp follows.
//
// **Every control reaches the document through `editTable()`, `editCells()` or
// `editConnector()`**, each of which pushes exactly one named undo entry and
// puts the object's box back round what it changed. A surface that wrote a
// `PageObject` itself would be a surface that could forget one of the two.
//
// **A cell selection is a sub-selection**, in §8's sense: it lives on the
// canvas beside the object selection, it is what brings §9.13's `sub` controls
// to life, and it goes away when the selection changes.
using Doc::ObjectType;
using Doc::PageObject;

namespace {

QColor contentToken(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

} // namespace

// ------------------------------------------------------------- the targets ---

QString CanvasView::tableTarget() const
{
    if (!m_publication || m_selection.size() != 1)
        return QString();
    const PageObject *one = m_publication->object(m_selection.first());
    return one && one->hasTable() ? one->id : QString();
}

QString CanvasView::chartTarget() const
{
    if (!m_publication || m_selection.size() != 1)
        return QString();
    const PageObject *one = m_publication->object(m_selection.first());
    return one && one->type == ObjectType::Chart ? one->id : QString();
}

QString CanvasView::calendarTarget() const
{
    if (!m_publication || m_selection.size() != 1)
        return QString();
    const PageObject *one = m_publication->object(m_selection.first());
    return one && one->type == ObjectType::Calendar ? one->id : QString();
}

QString CanvasView::connectorTarget() const
{
    if (!m_publication || m_selection.size() != 1)
        return QString();
    const PageObject *one = m_publication->object(m_selection.first());
    return one && one->type == ObjectType::Connector ? one->id : QString();
}

void CanvasView::setChartDataTarget(const QString &id)
{
    m_chartData = id;
}

QString CanvasView::chartDataTarget() const
{
    const QString selected = chartTarget();
    return selected.isEmpty() ? m_chartData : selected;
}

// ------------------------------------------------------ the cell selection ---

void CanvasView::setCellSelection(int row, int column, int toRow, int toColumn)
{
    const Content::Table *table = m_publication ? m_publication->tableOf(tableTarget())
                                                : nullptr;
    if (!table || row < 0 || column < 0) {
        clearCellSelection();
        return;
    }
    if (m_cellEditing)
        endCellEdit();
    // The anchor is always a merge's own cell, so that every control acting on
    // "the selected cell" acts on the one that holds the text.
    int anchorRow = row;
    int anchorColumn = column;
    table->anchorOf(qBound(0, row, table->rows() - 1), qBound(0, column, table->columns() - 1),
                    &anchorRow, &anchorColumn);
    m_cellRow = anchorRow;
    m_cellColumn = anchorColumn;
    m_cellRowTo = toRow < 0 ? -1 : qBound(0, toRow, table->rows() - 1);
    m_cellColumnTo = toColumn < 0 ? -1 : qBound(0, toColumn, table->columns() - 1);
    Q_EMIT selectionChanged();
    viewport()->update();
}

void CanvasView::clearCellSelection()
{
    if (m_cellEditing)
        endCellEdit();
    if (m_cellRow < 0 && m_cellColumn < 0)
        return;
    m_cellRow = m_cellColumn = m_cellRowTo = m_cellColumnTo = -1;
    Q_EMIT selectionChanged();
    viewport()->update();
}

QVector<QPair<int, int>> CanvasView::selectedCells() const
{
    QVector<QPair<int, int>> out;
    const Content::Table *table = m_publication ? m_publication->tableOf(tableTarget())
                                                : nullptr;
    if (!table || !hasCellSelection())
        return out;
    const int top = qMin(cellRow(), cellRowTo());
    const int bottom = qMax(cellRow(), cellRowTo());
    const int left = qMin(cellColumn(), cellColumnTo());
    const int right = qMax(cellColumn(), cellColumnTo());
    for (int r = top; r <= bottom && r < table->rows(); ++r)
        for (int c = left; c <= right && c < table->columns(); ++c)
            if (!table->cell(r, c).isCovered())
                out.append({r, c});
    return out;
}

bool CanvasView::editTable(const std::function<void(Content::Table &)> &change,
                           const QString &name)
{
    const QString id = tableTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    Content::Table table = *m_publication->tableOf(id);
    m_undo->begin();
    change(table);
    if (!m_publication->setTable(id, table)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    // A row or a column may have gone, so the cell selection is clamped back
    // into the table rather than left pointing past its edge.
    if (hasCellSelection()) {
        const Content::Table *now = m_publication->tableOf(id);
        if (now && (m_cellRow >= now->rows() || m_cellColumn >= now->columns()))
            setCellSelection(qMin(m_cellRow, now->rows() - 1),
                             qMin(m_cellColumn, now->columns() - 1));
    }
    viewport()->update();
    return true;
}

bool CanvasView::editCells(const std::function<void(Content::Cell &)> &change,
                           const QString &name)
{
    const QVector<QPair<int, int>> cells = selectedCells();
    if (cells.isEmpty())
        return false;
    return editTable(
        [&cells, &change](Content::Table &table) {
            for (const QPair<int, int> &at : cells)
                if (Content::Cell *cell = table.mutableCell(at.first, at.second))
                    change(*cell);
        },
        name);
}

// --------------------------------------------------------- the cell caret ---

void CanvasView::beginCellEdit()
{
    const Content::Table *table = m_publication ? m_publication->tableOf(tableTarget())
                                                : nullptr;
    if (!table || !hasCellSelection())
        return;
    m_cellEditing = true;
    m_cellBefore = table->cell(m_cellRow, m_cellColumn).text();
    // The caret starts at the end of what is there, which is where a person
    // who has just clicked a cell to add to it expects it.
    m_cellCaret = m_cellBefore.size();
    setFocus(Qt::OtherFocusReason);
    viewport()->update();
}

void CanvasView::endCellEdit(bool keep)
{
    if (!m_cellEditing)
        return;
    m_cellEditing = false;
    if (!keep && m_publication && m_undo) {
        // Escape: the cell goes back to what it held, as one more undo entry
        // rather than by unwinding the ones the typing pushed — which would
        // take the entries before them with it.
        const QString id = tableTarget();
        if (!id.isEmpty()) {
            const QString before = m_cellBefore;
            const int row = m_cellRow;
            const int column = m_cellColumn;
            m_undo->begin();
            Content::Table table = *m_publication->tableOf(id);
            if (Content::Cell *cell = table.mutableCell(row, column))
                cell->setText(before);
            m_publication->setTable(id, table);
            m_undo->commit(QStringLiteral("Cancel Cell Edit"));
            m_undo->breakMerge();
        }
    }
    m_cellBefore.clear();
    m_cellCaret = 0;
    viewport()->update();
}

// -------------------------------------------------------- the connectors ---

void CanvasView::setConnectorKind(Content::ConnectorKind kind)
{
    m_connectorKind = kind;
}

bool CanvasView::editConnector(const std::function<void(Content::Connector &)> &change,
                               const QString &name)
{
    const QString id = connectorTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    Content::Connector connector = *m_publication->connectorOf(id);
    m_undo->begin();
    change(connector);
    if (!m_publication->setConnector(id, connector)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::rerouteConnector()
{
    const QString id = connectorTarget();
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    // The route is derived, so rerouting is throwing the stored one away and
    // asking for it again. It is a command because a person may have moved a
    // shape with the connector hidden behind a panel.
    PageObject object = *m_publication->object(id);
    object.connectorRoute.clear();
    m_publication->updateObject(object);
    const bool changed = m_publication->syncConnectors() > 0;
    m_undo->commit(QStringLiteral("Reroute Connector"));
    m_undo->breakMerge();
    viewport()->update();
    return changed;
}

bool CanvasView::detachConnector()
{
    const QString id = connectorTarget();
    if (id.isEmpty() || !m_publication)
        return false;
    const QPainterPath path = m_publication->connectorPath(id);
    if (path.elementCount() < 2)
        return false;
    const QPointF from(path.elementAt(0).x, path.elementAt(0).y);
    const QPointF to = path.currentPosition();
    return editConnector([&from, &to](Content::Connector &connector) {
        connector.detach(from, to);
    }, QStringLiteral("Detach Connector"));
}

void CanvasView::setShowConnectionPoints(bool on)
{
    if (m_showPoints == on)
        return;
    m_showPoints = on;
    if (!on)
        setPointSelection(QString(), -1);
    viewport()->update();
}

void CanvasView::setPointSelection(const QString &objectId, int index)
{
    if (m_pointObject == objectId && m_pointIndex == index)
        return;
    m_pointObject = objectId;
    m_pointIndex = index;
    Q_EMIT selectionChanged();
    viewport()->update();
}

bool CanvasView::addConnectionPointAt(const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;
    const QString id = objectAt(page);
    if (id.isEmpty())
        return false;
    const PageObject *object = m_publication->object(id);
    if (!object || object->type == ObjectType::Connector)
        return false;
    const QRectF box = object->box.normalized();
    if (box.width() <= 0 || box.height() <= 0)
        return false;

    QVector<Content::ConnectionPoint> points = m_publication->connectionPointsOf(id);
    Content::ConnectionPoint added;
    added.x = qBound(0.0, (page.x() - box.left()) / box.width(), 1.0);
    added.y = qBound(0.0, (page.y() - box.top()) / box.height(), 1.0);
    // Which way a connector leaves it: towards the nearest edge, which is what
    // a point on an edge means and a sensible guess for one inside.
    const double toLeft = added.x;
    const double toRight = 1.0 - added.x;
    const double toTop = added.y;
    const double toBottom = 1.0 - added.y;
    const double nearest = qMin(qMin(toLeft, toRight), qMin(toTop, toBottom));
    if (qFuzzyCompare(nearest + 1.0, toLeft + 1.0))
        added.direction = Content::PointDirection::Left;
    else if (qFuzzyCompare(nearest + 1.0, toRight + 1.0))
        added.direction = Content::PointDirection::Right;
    else if (qFuzzyCompare(nearest + 1.0, toTop + 1.0))
        added.direction = Content::PointDirection::Up;
    else
        added.direction = Content::PointDirection::Down;
    points.append(added);

    m_undo->begin();
    if (!m_publication->setConnectionPoints(id, points)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Add Connection Point"));
    m_undo->breakMerge();
    setShowConnectionPoints(true);
    setPointSelection(id, points.size() - 1);
    return true;
}

bool CanvasView::setSelectedConnectionPoint(double x, double y,
                                            Content::PointDirection direction)
{
    return setConnectionPointAt(m_pointObject, m_pointIndex, x, y, direction);
}

bool CanvasView::setConnectionPointAt(const QString &objectId, int index, double x, double y,
                                      Content::PointDirection direction)
{
    if (objectId.isEmpty() || index < 0 || !m_publication || !m_undo)
        return false;
    QVector<Content::ConnectionPoint> points = m_publication->connectionPointsOf(objectId);
    if (index >= points.size())
        return false;
    points[index].x = qBound(0.0, x, 1.0);
    points[index].y = qBound(0.0, y, 1.0);
    points[index].direction = direction;
    m_undo->begin();
    if (!m_publication->setConnectionPoints(objectId, points)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Move Connection Point"));
    m_undo->breakMerge();
    viewport()->update();
    return true;
}

bool CanvasView::deleteSelectedConnectionPoint()
{
    if (m_pointObject.isEmpty() || m_pointIndex < 0 || !m_publication || !m_undo)
        return false;
    QVector<Content::ConnectionPoint> points =
        m_publication->connectionPointsOf(m_pointObject);
    if (m_pointIndex >= points.size())
        return false;
    points.remove(m_pointIndex);
    const QString id = m_pointObject;
    m_undo->begin();
    if (!m_publication->setConnectionPoints(id, points)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Delete Connection Point"));
    m_undo->breakMerge();
    setPointSelection(id, -1);
    return true;
}

bool CanvasView::resetConnectionPoints()
{
    const QString id = m_pointObject.isEmpty() ? m_selection.value(0) : m_pointObject;
    if (id.isEmpty() || !m_publication || !m_undo)
        return false;
    m_undo->begin();
    if (!m_publication->setConnectionPoints(id, Content::defaultPoints())) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(QStringLiteral("Reset Connection Points"));
    m_undo->breakMerge();
    setPointSelection(id, -1);
    return true;
}

// -------------------------------------------------------- the tool gestures ---

QString CanvasView::createContentObject(const QRectF &box)
{
    if (!m_publication)
        return QString();
    if (m_tool == QLatin1String("table"))
        return m_publication->addTable(box, 4, 3);
    if (m_tool == QLatin1String("chart"))
        return m_publication->addChart(box);
    if (m_tool == QLatin1String("calendar"))
        return m_publication->addCalendar(box);
    return QString();
}

bool CanvasView::contentPress(QMouseEvent *event, const QPointF &page)
{
    if (!m_publication || !m_undo)
        return false;

    // The Connection Point tool: a click on a shape adds a point there
    // (§9.31's Add Point), and a click on one of its points selects it.
    if (m_tool == QLatin1String("connection-point")) {
        const QString id = objectAt(page);
        if (!id.isEmpty()) {
            const PageObject *object = m_publication->object(id);
            const QVector<Content::ConnectionPoint> points =
                m_publication->connectionPointsOf(id);
            const int existing = object
                ? Content::nearestPoint(points, object->box.normalized(), page)
                : -1;
            const double tolerance = 6.0 / qMax(0.05, scale());
            if (object && existing >= 0
                && QLineF(points.at(existing).on(object->box.normalized()), page).length()
                    < tolerance) {
                setShowConnectionPoints(true);
                setSelection({id});
                setPointSelection(id, existing);
                m_drag = Drag::None;
                return true;
            }
            addConnectionPointAt(page);
            setSelection({id});
            m_drag = Drag::None;
            return true;
        }
        m_drag = Drag::None;
        return true;
    }

    // The Connector tool: the drag starts on a shape's nearest connection
    // point, or in empty space.
    if (m_tool == QLatin1String("connector") || m_tool == QLatin1String("elbow-connector")) {
        m_connectorFromObject.clear();
        m_connectorFromPoint = -1;
        m_connectorFrom = page;
        if (m_publication->connectionTargetAt(page, &m_connectorFromObject,
                                              &m_connectorFromPoint)) {
            const PageObject *object = m_publication->object(m_connectorFromObject);
            const QVector<Content::ConnectionPoint> points =
                m_publication->connectionPointsOf(m_connectorFromObject);
            if (object && m_connectorFromPoint >= 0 && m_connectorFromPoint < points.size())
                m_connectorFrom = points.at(m_connectorFromPoint).on(object->box.normalized());
        }
        m_connectorDragging = true;
        m_connectorTo = page;
        m_drag = Drag::None;
        return true;
    }

    // The Pointer inside a selected table: a press selects the cell under it,
    // and a drag extends the selection across cells. That is §8's
    // sub-selection, and it is why a press inside a selected table does not
    // start a move.
    if (m_tool == QLatin1String("pointer")) {
        const QString id = tableTarget();
        if (id.isEmpty())
            return false;
        const PageObject *object = m_publication->object(id);
        const Content::Table *table = m_publication->tableOf(id);
        if (!object || !table)
            return false;
        const QPointF local = page - object->box.normalized().topLeft();
        int row = -1;
        int column = -1;
        if (!table->cellAt(local, &row, &column))
            return false;
        if (event->modifiers() & Qt::ShiftModifier)
            setCellSelection(m_cellRow < 0 ? row : m_cellRow,
                             m_cellColumn < 0 ? column : m_cellColumn, row, column);
        else
            setCellSelection(row, column);
        m_drag = Drag::None;
        return true;
    }

    return false;
}

bool CanvasView::contentMove(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    if (m_connectorDragging) {
        m_connectorTo = page;
        viewport()->update();
        return true;
    }
    return false;
}

bool CanvasView::contentRelease(QMouseEvent *event, const QPointF &page)
{
    Q_UNUSED(event);
    if (!m_connectorDragging)
        return false;
    m_connectorDragging = false;
    if (!m_publication || !m_undo) {
        viewport()->update();
        return true;
    }

    Content::Connector connector;
    connector.kind = m_tool == QLatin1String("connector") ? m_connectorKind
                                                          : Content::ConnectorKind::Elbow;
    connector.startObject = m_connectorFromObject;
    connector.startPoint = m_connectorFromPoint;
    connector.startFree = m_connectorFrom;
    QString endObject;
    int endPoint = -1;
    if (m_publication->connectionTargetAt(page, &endObject, &endPoint,
                                          m_connectorFromObject)) {
        connector.endObject = endObject;
        connector.endPoint = endPoint;
    }
    connector.endFree = page;
    // A connector that goes nowhere is not made: a stray click with the tool
    // would otherwise leave a zero-length line on the page.
    if (!connector.isAttachedAtStart() && !connector.isAttachedAtEnd()
        && QLineF(m_connectorFrom, page).length() < 4.0) {
        viewport()->update();
        Q_EMIT toolFinished();
        return true;
    }

    m_undo->begin();
    const QString id = m_publication->addConnector(connector);
    // §9.30's zone B, if the bar has been used: `addConnector` gives the
    // object the section's default line, and the pending one replaces it
    // inside the same undo entry, so drawing a connector is one step whether
    // or not a line colour was picked first.
    if (const PageObject *made = m_publication->object(id)) {
        PageObject edited = *made;
        edited.line = toolLine();
        if (edited.line != made->line)
            m_publication->updateObject(edited);
    }
    m_undo->commit(QStringLiteral("Draw Connector"));
    m_undo->breakMerge();
    setSelection({id});
    Q_EMIT toolFinished();
    viewport()->update();
    return true;
}

bool CanvasView::contentDoubleClick(const QPointF &page)
{
    const QString id = tableTarget();
    if (id.isEmpty() || !m_publication)
        return false;
    const PageObject *object = m_publication->object(id);
    const Content::Table *table = m_publication->tableOf(id);
    if (!object || !table)
        return false;
    int row = -1;
    int column = -1;
    if (!table->cellAt(page - object->box.normalized().topLeft(), &row, &column))
        return false;
    setCellSelection(row, column);
    beginCellEdit();
    return true;
}

bool CanvasView::contentKey(QKeyEvent *event)
{
    if (!m_publication || !m_undo)
        return false;
    const QString id = tableTarget();
    if (id.isEmpty() || !hasCellSelection())
        return false;
    const Content::Table *table = m_publication->tableOf(id);
    if (!table)
        return false;

    const auto moveTo = [this, table](int row, int column) {
        const bool editing = m_cellEditing;
        endCellEdit();
        setCellSelection(qBound(0, row, table->rows() - 1),
                         qBound(0, column, table->columns() - 1));
        if (editing)
            beginCellEdit();
    };

    // Tab and Return move on whether or not the caret is in a cell, which is
    // what makes filling a table in a keyboard operation.
    switch (event->key()) {
    case Qt::Key_Tab:
        if (m_cellColumn + 1 < table->columns())
            moveTo(m_cellRow, m_cellColumn + 1);
        else if (m_cellRow + 1 < table->rows())
            moveTo(m_cellRow + 1, 0);
        return true;
    case Qt::Key_Backtab:
        if (m_cellColumn > 0)
            moveTo(m_cellRow, m_cellColumn - 1);
        else if (m_cellRow > 0)
            moveTo(m_cellRow - 1, table->columns() - 1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        moveTo(m_cellRow + 1, m_cellColumn);
        return true;
    case Qt::Key_Escape:
        if (m_cellEditing) {
            endCellEdit(false);
            return true;
        }
        clearCellSelection();
        return true;
    default:
        break;
    }

    if (!m_cellEditing) {
        // The arrow keys walk the cells while the caret is not in one; with
        // Shift they extend the selection, which is what a sort key or a merge
        // is chosen with.
        const bool extend = event->modifiers() & Qt::ShiftModifier;
        int row = extend ? cellRowTo() : m_cellRow;
        int column = extend ? cellColumnTo() : m_cellColumn;
        switch (event->key()) {
        case Qt::Key_Left: --column; break;
        case Qt::Key_Right: ++column; break;
        case Qt::Key_Up: --row; break;
        case Qt::Key_Down: ++row; break;
        case Qt::Key_F2:
            beginCellEdit();
            return true;
        default:
            // A printable character starts an edit, replacing what was there —
            // the behaviour of every grid there has ever been.
            if (event->text().isEmpty() || !event->text().at(0).isPrint())
                return false;
            beginCellEdit();
            m_cellCaret = 0;
            m_publication->setCellText(id, m_cellRow, m_cellColumn, QString());
            break;
        }
        if (!m_cellEditing) {
            row = qBound(0, row, table->rows() - 1);
            column = qBound(0, column, table->columns() - 1);
            if (extend)
                setCellSelection(m_cellRow, m_cellColumn, row, column);
            else
                setCellSelection(row, column);
            return true;
        }
    }

    // --- the caret is in a cell ---
    QString text = table->cell(m_cellRow, m_cellColumn).text();
    m_cellCaret = qBound(0, m_cellCaret, text.size());
    bool changed = false;
    switch (event->key()) {
    case Qt::Key_Left:
        m_cellCaret = qMax(0, m_cellCaret - 1);
        break;
    case Qt::Key_Right:
        m_cellCaret = qMin(text.size(), m_cellCaret + 1);
        break;
    case Qt::Key_Home:
        m_cellCaret = 0;
        break;
    case Qt::Key_End:
        m_cellCaret = text.size();
        break;
    case Qt::Key_Backspace:
        if (m_cellCaret > 0) {
            text.remove(m_cellCaret - 1, 1);
            --m_cellCaret;
            changed = true;
        }
        break;
    case Qt::Key_Delete:
        if (m_cellCaret < text.size()) {
            text.remove(m_cellCaret, 1);
            changed = true;
        }
        break;
    default:
        if (event->text().isEmpty() || !event->text().at(0).isPrint())
            return false;
        text.insert(m_cellCaret, event->text());
        m_cellCaret += event->text().size();
        changed = true;
        break;
    }

    if (changed) {
        const int row = m_cellRow;
        const int column = m_cellColumn;
        m_undo->begin();
        m_publication->setCellText(id, row, column, text);
        // Coalesced on the cell, so typing a word is one undo entry and
        // typing in the next cell is another — the same key the text editor
        // uses for a run of typing.
        m_undo->commit(QStringLiteral("Type in Cell"),
                       QStringLiteral("cell:%1:%2:%3").arg(id).arg(row).arg(column));
    }
    viewport()->update();
    return true;
}

// ------------------------------------------------------------- the overlay ---

void CanvasView::paintContentTools(QPainter &p)
{
    if (!m_publication)
        return;
    const QColor selectionColour = contentToken("selection", QColor("#2f6fd0"));

    // The cell selection: a wash over every selected cell and a firmer edge
    // round the anchor, so "this is the cell the controls act on" is visible
    // at a glance.
    const QString tableId = tableTarget();
    if (!tableId.isEmpty() && hasCellSelection()) {
        const PageObject *object = m_publication->object(tableId);
        const Content::Table *table = m_publication->tableOf(tableId);
        if (object && table) {
            const QPointF origin = object->box.normalized().topLeft();
            p.save();
            for (const QPair<int, int> &at : selectedCells()) {
                const QRectF rect =
                    toViewport(table->cellRect(at.first, at.second).translated(origin));
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(selectionColour.red(), selectionColour.green(),
                                  selectionColour.blue(), 40));
                p.drawRect(rect);
            }
            const QRectF anchor =
                toViewport(table->cellRect(m_cellRow, m_cellColumn).translated(origin));
            QPen pen(selectionColour);
            pen.setWidth(m_cellEditing ? 2 : 1);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(anchor);

            if (m_cellEditing) {
                // The caret: a thin line after the characters before it. The
                // cell's text is one run as far as this editor is concerned,
                // so the position is measured with the cell's own font.
                const QRectF textRect =
                    toViewport(table->cellTextRect(m_cellRow, m_cellColumn)
                                   .translated(origin));
                const Content::Cell &cell = table->cell(m_cellRow, m_cellColumn);
                const Text::CharFormat format = cell.paragraphs.isEmpty()
                    ? Text::CharFormat()
                    : cell.paragraphs.first().formatAt(0);
                Text::ResolvedChar resolved = m_publication->textStyles().baseChar();
                resolved.apply(format);
                const QFont font = resolved.font(scale());
                const QString before =
                    cell.text().left(qBound(0, m_cellCaret, cell.text().size()));
                const double x = textRect.left() + QFontMetricsF(font).horizontalAdvance(before);
                p.setPen(QPen(selectionColour, 1));
                p.drawLine(QPointF(x, textRect.top()),
                           QPointF(x, qMin(textRect.bottom(),
                                           textRect.top() + QFontMetricsF(font).height())));
            }
            p.restore();
        }
    }

    // §9.31's Show Connection Points, and the point the Connection Point tool
    // has selected.
    if (m_showPoints || m_tool == QLatin1String("connection-point")) {
        p.save();
        for (const PageObject &object : m_publication->objects()) {
            if (object.type == ObjectType::Connector || object.hidden)
                continue;
            const QRectF box = object.box.normalized();
            const QVector<Content::ConnectionPoint> points =
                m_publication->connectionPointsOf(object.id);
            for (int i = 0; i < points.size(); ++i) {
                const QPointF at = toViewport(points.at(i).on(box));
                const bool chosen = object.id == m_pointObject && i == m_pointIndex;
                p.setPen(QPen(selectionColour, chosen ? 2 : 1));
                p.setBrush(chosen ? selectionColour
                                  : contentToken("surface", QColor(Qt::white)));
                p.drawEllipse(at, 3.5, 3.5);
            }
        }
        p.restore();
    }

    // The connector being dragged out: the route it would take, so the gesture
    // shows what it is about to make.
    if (m_connectorDragging) {
        Content::Connector preview;
        preview.kind = m_tool == QLatin1String("connector") ? m_connectorKind
                                                            : Content::ConnectorKind::Elbow;
        Content::ConnectorEnd from;
        from.at = m_connectorFrom;
        if (!m_connectorFromObject.isEmpty()) {
            const QVector<Content::ConnectionPoint> points =
                m_publication->connectionPointsOf(m_connectorFromObject);
            if (m_connectorFromPoint >= 0 && m_connectorFromPoint < points.size())
                from.direction = points.at(m_connectorFromPoint).direction;
        }
        Content::ConnectorEnd to;
        to.at = m_connectorTo;
        QString endObject;
        int endPoint = -1;
        if (m_publication->connectionTargetAt(m_connectorTo, &endObject, &endPoint,
                                              m_connectorFromObject)) {
            const PageObject *object = m_publication->object(endObject);
            const QVector<Content::ConnectionPoint> points =
                m_publication->connectionPointsOf(endObject);
            if (object && endPoint >= 0 && endPoint < points.size()) {
                to.at = points.at(endPoint).on(object->box.normalized());
                to.direction = points.at(endPoint).direction;
            }
        }
        QPainterPath path = Content::route(preview, from, to);
        QTransform t;
        const QPointF o = toViewport(QPointF(0, 0));
        t.translate(o.x(), o.y());
        t.scale(scale(), scale());
        p.save();
        p.setPen(QPen(selectionColour, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(t.map(path));
        p.restore();
    }
}

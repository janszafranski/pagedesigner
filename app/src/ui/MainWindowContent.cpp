#include "MainWindow.h"

#include "CanvasView.h"
#include "ContentDialogs.h"
#include "ContentPanels.h"
#include "MergeDialogs.h"
#include "TextEditor.h"
#include "../Hints.h"
#include "../Tokens.h"
#include "../doc/PagcFile.h"

#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressDialog>
#include <QSpinBox>
#include <QToolButton>

// The window's half of section F: the whole Table menu, the Insert and Tools
// items that make a chart, a calendar, a contents list, an index or a merge,
// the Chart Data and Charts panels, and the five context toolbars §9.13–§9.15,
// §9.30 and §9.31.
//
// A member of MainWindow, defined here rather than in MainWindow.cpp for the
// same reason MainWindowPictures.cpp and MainWindowObjects.cpp are: a menu's
// worth of commands is its own subject.
//
// Every control reaches the document through `CanvasView::editTable()`,
// `editCells()`, `editConnector()` or a `Publication` method, and never writes
// a `PageObject` itself — the same rule the picture bars follow, and what
// keeps one named undo entry per gesture.
using Doc::ObjectType;
using Doc::PageObject;

namespace {

/** The rows and the columns the cell selection covers, for the commands that
 *  act on whole rows or whole columns. */
QVector<int> selectedRows(const CanvasView *canvas)
{
    QVector<int> rows;
    if (!canvas || !canvas->hasCellSelection())
        return rows;
    for (int r = qMin(canvas->cellRow(), canvas->cellRowTo());
         r <= qMax(canvas->cellRow(), canvas->cellRowTo()); ++r)
        rows.append(r);
    return rows;
}

QVector<int> selectedColumns(const CanvasView *canvas)
{
    QVector<int> columns;
    if (!canvas || !canvas->hasCellSelection())
        return columns;
    for (int c = qMin(canvas->cellColumn(), canvas->cellColumnTo());
         c <= qMax(canvas->cellColumn(), canvas->cellColumnTo()); ++c)
        columns.append(c);
    return columns;
}

} // namespace

QString MainWindow::tableTarget() const
{
    return m_canvas ? m_canvas->tableTarget() : QString();
}

// ----------------------------------------------------------- the menu items ---

void MainWindow::connectContentActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        if (QAction *a = m_actions.value(id)) {
            noteWired(id);
            connect(a, &QAction::triggered, this, handler);
            m_implemented.insert(id);
        }
    };

    // --- Insert ---
    wire(QStringLiteral("insert.table"), [this] { insertTable(); });
    wire(QStringLiteral("insert.chart"), [this] { insertChart(); });
    wire(QStringLiteral("insert.calendar"), [this] { insertCalendar(); });
    wire(QStringLiteral("insert.table-of-contents"), [this] { insertContents(); });
    wire(QStringLiteral("insert.index"), [this] { insertIndex(); });

    // --- the Table menu ---
    wire(QStringLiteral("table.insert-table"), [this] { insertTable(); });
    wire(QStringLiteral("table.insert.rows-above"), [this] { insertTableRows(true); });
    wire(QStringLiteral("table.insert.rows-below"), [this] { insertTableRows(false); });
    wire(QStringLiteral("table.insert.columns-left"), [this] { insertTableColumns(true); });
    wire(QStringLiteral("table.insert.columns-right"), [this] { insertTableColumns(false); });
    wire(QStringLiteral("table.delete.rows"), [this] { deleteTableRows(); });
    wire(QStringLiteral("table.delete.columns"), [this] { deleteTableColumns(); });
    wire(QStringLiteral("table.delete.table"), [this] {
        const QString id = tableTarget();
        if (id.isEmpty())
            return;
        m_undo->begin();
        m_publication->removeObject(id);
        m_undo->commit(QStringLiteral("Delete Table"));
    });
    wire(QStringLiteral("table.select.cell"), [this] {
        if (m_canvas && m_canvas->hasCellSelection())
            m_canvas->setCellSelection(m_canvas->cellRow(), m_canvas->cellColumn());
    });
    wire(QStringLiteral("table.select.row"), [this] { selectTableRow(); });
    wire(QStringLiteral("table.select.column"), [this] { selectTableColumn(); });
    wire(QStringLiteral("table.select.table"), [this] { selectWholeTable(); });
    wire(QStringLiteral("table.merge-cells"), [this] { mergeTableCells(); });
    wire(QStringLiteral("table.split-cells"), [this] { splitTableCells(); });
    wire(QStringLiteral("table.row-height"), [this] {
        ContentDialogs::rowHeight(this, m_publication, m_undo, tableTarget(),
                                  selectedRows(m_canvas));
    });
    wire(QStringLiteral("table.column-width"), [this] {
        ContentDialogs::columnWidth(this, m_publication, m_undo, tableTarget(),
                                    selectedColumns(m_canvas));
    });
    wire(QStringLiteral("table.distribute-rows-evenly"), [this] {
        const QVector<int> rows = selectedRows(m_canvas);
        m_canvas->editTable([&rows](Content::Table &table) {
            table.distributeRowsEvenly(rows.size() > 1 ? rows : QVector<int>());
        }, QStringLiteral("Distribute Rows Evenly"));
    });
    wire(QStringLiteral("table.distribute-columns-evenly"), [this] {
        const QVector<int> columns = selectedColumns(m_canvas);
        m_canvas->editTable([&columns](Content::Table &table) {
            table.distributeColumnsEvenly(columns.size() > 1 ? columns : QVector<int>());
        }, QStringLiteral("Distribute Columns Evenly"));
    });
    wire(QStringLiteral("table.autofit-to-contents"), [this] { autoFitTable(); });
    wire(QStringLiteral("table.cell-properties"), [this] {
        ContentDialogs::cellProperties(this, m_publication, m_undo, tableTarget(),
                                       m_canvas->selectedCells());
    });
    wire(QStringLiteral("table.borders-and-fills"), [this] {
        ContentDialogs::bordersAndFills(this, m_publication, m_undo, tableTarget(),
                                        m_canvas->selectedCells());
    });
    wire(QStringLiteral("table.table-format"), [this] { chooseTableFormat(); });
    wire(QStringLiteral("table.save-format"), [this] { saveTableFormat(); });
    wire(QStringLiteral("table.sort"),
         [this] { ContentDialogs::sort(this, m_publication, m_undo, tableTarget()); });
    wire(QStringLiteral("table.insert-function"), [this] { insertFunction(); });
    wire(QStringLiteral("table.recalculate"), [this] { recalculateTables(); });
    wire(QStringLiteral("table.convert-text-to-table"), [this] { convertTextToTable(); });
    wire(QStringLiteral("table.convert-table-to-text"), [this] { convertTableToText(); });

    // --- Tools ---
    wire(QStringLiteral("tools.event-manager"),
         [this] { ContentDialogs::eventManager(this, m_publication, m_undo); });
    wire(QStringLiteral("tools.table-formats"), [this] { chooseTableFormat(); });
    wire(QStringLiteral("tools.convert-to.table"), [this] { convertTextToTable(); });
    wire(QStringLiteral("tools.mail-and-photo-merge.create-merge-list"),
         [this] { MergeDialogs::createMergeList(this, m_publication, m_undo); });
    wire(QStringLiteral("tools.mail-and-photo-merge.merge-to-print"),
         [this] { runMerge(MergeDialogs::Action::ToPrint); });
    wire(QStringLiteral("tools.mail-and-photo-merge.merge-to-publications"),
         [this] { runMerge(MergeDialogs::Action::ToPublications); });
    wire(QStringLiteral("tools.mail-and-photo-merge.merge-to-labels"),
         [this] { runMerge(MergeDialogs::Action::ToLabels); });
    // Appended to the menu in `buildMenus()` rather than specified; see the
    // comment there. Wiring it is also what keeps it out of
    // `markUnimplemented()`'s sweep, and what makes the preflight check's
    // "Run Tools ▸ Update Contents and Index" true.
    wire(QStringLiteral("tools.update-contents-and-index"),
         [this] { updateGeneratedText(); });

    // Insert ▸ Mail and Photo Merge Field is a submenu in the specification
    // and its items are the data's own fields, so it is filled in when it is
    // opened rather than built once.
    if (QAction *fieldMenu = m_actions.value(QStringLiteral("insert.mail-and-photo-merge-field"))) {
        if (QMenu *menu = fieldMenu->menu()) {
            fieldMenu->setEnabled(true);
            menu->setEnabled(true);
            connect(menu, &QMenu::aboutToShow, this, [this, menu] {
                menu->clear();
                const QStringList fields = m_publication->mergeData().includedFields();
                if (fields.isEmpty()) {
                    QAction *none = menu->addAction(
                        QStringLiteral("No merge list — choose a data source first"));
                    none->setEnabled(false);
                    return;
                }
                for (const QString &field : fields) {
                    menu->addAction(field, this,
                                    [this, field] {
                                        insertMergeField(field,
                                                         MergeDialogs::FieldKind::Text);
                                    });
                }
                menu->addSeparator();
                menu->addAction(QStringLiteral("Picture or QR Code Field…"), this,
                                [this] { insertMergeField(QString(), {}); });
            });
            m_implemented.insert(QStringLiteral("insert.mail-and-photo-merge-field"));
        }
    }

    connect(m_canvas, &CanvasView::selectionChanged, this,
            &MainWindow::refreshContentActions);
    refreshContentActions();
}

void MainWindow::refreshContentActions()
{
    const bool table = !tableTarget().isEmpty();
    const bool cell = table && m_canvas->hasCellSelection();
    const bool calendar = m_canvas && !m_canvas->calendarTarget().isEmpty();
    const bool textFrame = m_canvas && !textFrameTargets().isEmpty();
    const bool haveMerge = m_publication && m_publication->mergeData().recordCount() > 0;
    const auto enable = [this](const QString &id, bool on) {
        if (QAction *a = m_actions.value(id))
            if (m_implemented.contains(id))
                a->setEnabled(on);
    };

    for (const QString &id : {QStringLiteral("table.insert.rows-above"),
                              QStringLiteral("table.insert.rows-below"),
                              QStringLiteral("table.insert.columns-left"),
                              QStringLiteral("table.insert.columns-right"),
                              QStringLiteral("table.delete.rows"),
                              QStringLiteral("table.delete.columns"),
                              QStringLiteral("table.merge-cells"),
                              QStringLiteral("table.split-cells"),
                              QStringLiteral("table.row-height"),
                              QStringLiteral("table.column-width"),
                              QStringLiteral("table.select.cell"),
                              QStringLiteral("table.select.row"),
                              QStringLiteral("table.select.column"),
                              QStringLiteral("table.cell-properties"),
                              QStringLiteral("table.borders-and-fills"),
                              QStringLiteral("table.insert-function")})
        enable(id, cell);
    for (const QString &id : {QStringLiteral("table.delete.table"),
                              QStringLiteral("table.select.table"),
                              QStringLiteral("table.distribute-rows-evenly"),
                              QStringLiteral("table.distribute-columns-evenly"),
                              QStringLiteral("table.autofit-to-contents"),
                              QStringLiteral("table.table-format"),
                              QStringLiteral("table.save-format"),
                              QStringLiteral("table.sort"),
                              QStringLiteral("table.recalculate"),
                              QStringLiteral("table.convert-table-to-text")})
        enable(id, table);
    // A calendar is a table, so its cells take §9.13's commands — but
    // converting one to text or sorting its weeks is not a thing to offer.
    enable(QStringLiteral("table.sort"), table && !calendar);
    enable(QStringLiteral("table.convert-table-to-text"), table && !calendar);
    enable(QStringLiteral("table.convert-text-to-table"), textFrame);
    enable(QStringLiteral("tools.convert-to.table"), textFrame);
    for (const QString &id : {QStringLiteral("tools.mail-and-photo-merge.merge-to-print"),
                              QStringLiteral("tools.mail-and-photo-merge.merge-to-publications"),
                              QStringLiteral("tools.mail-and-photo-merge.merge-to-labels")})
        enable(id, haveMerge);
}

// ------------------------------------------------------- the Insert commands ---

void MainWindow::insertTable()
{
    int rows = 4;
    int columns = 3;
    QString format;
    if (!ContentDialogs::insertTable(this, m_publication, &rows, &columns, &format))
        return;
    m_undo->begin();
    const QRectF margins = m_publication->setup().marginRect();
    const QString id = m_publication->addTable(QRectF(margins.topLeft(), QSizeF()), rows,
                                               columns, format);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Table"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    m_canvas->setCellSelection(0, 0);
    showHint(QStringLiteral("Type into a cell, or press Tab to move on."));
}

void MainWindow::insertChart()
{
    // A chart dropped from the menu reads the selected table when there is
    // one, which is what "tables and charts are intrinsically linked"
    // (`X9` p. 70) means in practice.
    const QString table = tableTarget();
    m_undo->begin();
    const QRectF margins = m_publication->setup().marginRect();
    const QString id = m_publication->addChart(QRectF(margins.topLeft(), QSizeF()),
                                               Content::ChartType::Column, table);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Chart"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    if (m_chartDataPanel) {
        showPanel(m_chartDataPanel);
        m_chartDataPanel->refresh();
    }
    showHint(table.isEmpty()
                 ? QStringLiteral("The chart is on sample data. Edit it in the Chart Data "
                                  "panel.")
                 : QStringLiteral("The chart reads the selected table."));
}

void MainWindow::insertCalendar()
{
    Content::CalendarSettings settings;
    m_undo->begin();
    const QRectF margins = m_publication->setup().marginRect();
    const QString id = m_publication->addCalendar(
        QRectF(margins.topLeft(), QSizeF(margins.width(), margins.width() * 0.75)), settings);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Calendar"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    // The wizard, straight away: `X9` p. 74's steps 3 and 4 are one gesture.
    ContentDialogs::calendarProperties(this, m_publication, m_undo, id);
}

void MainWindow::insertContents()
{
    Content::TocSettings settings = Content::TocSettings::forStyles(m_publication->textStyles());
    if (const PageObject *existing = m_canvas->selection().isEmpty()
            ? nullptr
            : m_publication->object(m_canvas->selection().first())) {
        if (existing->generated == PageObject::Generated::Contents)
            settings = existing->toc;
    }
    if (!ContentDialogs::tableOfContents(this, m_publication, &settings))
        return;
    m_undo->begin();
    const QString id = m_publication->insertContents(QRectF(), settings);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Table of Contents"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

void MainWindow::insertIndex()
{
    Content::IndexSettings settings;
    if (!ContentDialogs::indexSettings(this, m_publication, &settings))
        return;
    m_undo->begin();
    const QString id = m_publication->insertIndex(QRectF(), settings);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Index"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

int MainWindow::updateGeneratedText()
{
    m_undo->begin();
    const int rebuilt = m_publication->updateGeneratedText();
    if (rebuilt == 0) {
        m_undo->abandon();
        // Reachable from Tools now, so it has to say something: a menu item
        // that does nothing and says nothing reads as a broken one. Zero means
        // the publication has no generated frame at all, which is the only way
        // `Publication::updateGeneratedText()` rebuilds nothing.
        showHint(QStringLiteral("There is no contents list or index to update."));
        return 0;
    }
    m_undo->commit(QStringLiteral("Update Contents and Index"));
    m_undo->breakMerge();
    showHint(QStringLiteral("%1 generated list%2 brought up to date.")
                 .arg(rebuilt)
                 .arg(rebuilt == 1 ? QString() : QStringLiteral("s")));
    return rebuilt;
}

// -------------------------------------------------------- the Table commands ---

/** Parity A's tool-feedback line, whose last quarter is "table row/column
 *  insertion reports live values". Insertion is a command and not a drag, so
 *  the readout says what the grid has *become* the moment it becomes it —
 *  "+2 rows · 6 × 3" on the table, where every other drag's readout appears. */
void MainWindow::reportTableShape(const QString &what, int added)
{
    const QString id = tableTarget();
    const Doc::PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!object || !m_canvas)
        return;
    m_canvas->showFeedback(QStringLiteral("%1%2 %3 · %4 × %5")
                               .arg(added >= 0 ? QStringLiteral("+") : QStringLiteral("−"))
                               .arg(qAbs(added))
                               .arg(what)
                               .arg(object->table.rows())
                               .arg(object->table.columns()));
}

void MainWindow::insertTableRows(bool above)
{
    if (!m_canvas->hasCellSelection())
        return;
    const int at = above ? qMin(m_canvas->cellRow(), m_canvas->cellRowTo())
                         : qMax(m_canvas->cellRow(), m_canvas->cellRowTo()) + 1;
    const int count = qMax(1, int(selectedRows(m_canvas).size()));
    const int model = qBound(0, above ? at : at - 1, 9999);
    if (m_canvas->editTable([at, count, model](Content::Table &table) {
            table.insertRows(at, count, model);
        }, above ? QStringLiteral("Insert Rows Above")
                 : QStringLiteral("Insert Rows Below")))
        reportTableShape(count == 1 ? QStringLiteral("row") : QStringLiteral("rows"), count);
}

void MainWindow::insertTableColumns(bool left)
{
    if (!m_canvas->hasCellSelection())
        return;
    const int at = left ? qMin(m_canvas->cellColumn(), m_canvas->cellColumnTo())
                        : qMax(m_canvas->cellColumn(), m_canvas->cellColumnTo()) + 1;
    const int count = qMax(1, int(selectedColumns(m_canvas).size()));
    const int model = qBound(0, left ? at : at - 1, 9999);
    if (m_canvas->editTable([at, count, model](Content::Table &table) {
            table.insertColumns(at, count, model);
        }, left ? QStringLiteral("Insert Columns Left")
                : QStringLiteral("Insert Columns Right")))
        reportTableShape(count == 1 ? QStringLiteral("column") : QStringLiteral("columns"),
                         count);
}

void MainWindow::deleteTableRows()
{
    const QVector<int> rows = selectedRows(m_canvas);
    if (rows.isEmpty())
        return;
    const int at = rows.first();
    const int count = rows.size();
    if (m_canvas->editTable([at, count](Content::Table &table) { table.removeRows(at, count); },
                            QStringLiteral("Delete Rows")))
        reportTableShape(count == 1 ? QStringLiteral("row") : QStringLiteral("rows"), -count);
}

void MainWindow::deleteTableColumns()
{
    const QVector<int> columns = selectedColumns(m_canvas);
    if (columns.isEmpty())
        return;
    const int at = columns.first();
    const int count = columns.size();
    if (m_canvas->editTable(
            [at, count](Content::Table &table) { table.removeColumns(at, count); },
            QStringLiteral("Delete Columns")))
        reportTableShape(count == 1 ? QStringLiteral("column") : QStringLiteral("columns"),
                         -count);
}

void MainWindow::selectTableRow()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table || !m_canvas->hasCellSelection())
        return;
    m_canvas->setCellSelection(m_canvas->cellRow(), 0, m_canvas->cellRowTo(),
                               table->columns() - 1);
}

void MainWindow::selectTableColumn()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table || !m_canvas->hasCellSelection())
        return;
    m_canvas->setCellSelection(0, m_canvas->cellColumn(), table->rows() - 1,
                               m_canvas->cellColumnTo());
}

void MainWindow::selectWholeTable()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table)
        return;
    m_canvas->setCellSelection(0, 0, table->rows() - 1, table->columns() - 1);
}

void MainWindow::mergeTableCells()
{
    if (!m_canvas->hasCellSelection())
        return;
    const int top = qMin(m_canvas->cellRow(), m_canvas->cellRowTo());
    const int bottom = qMax(m_canvas->cellRow(), m_canvas->cellRowTo());
    const int left = qMin(m_canvas->cellColumn(), m_canvas->cellColumnTo());
    const int right = qMax(m_canvas->cellColumn(), m_canvas->cellColumnTo());
    if (top == bottom && left == right) {
        showHint(QStringLiteral("Select more than one cell to merge."));
        return;
    }
    m_canvas->editTable([top, left, bottom, right](Content::Table &table) {
        table.mergeCells(top, left, bottom, right);
    }, QStringLiteral("Merge Cells"));
}

void MainWindow::splitTableCells()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table || !m_canvas->hasCellSelection())
        return;
    const int row = m_canvas->cellRow();
    const int column = m_canvas->cellColumn();
    // A merged cell splits back into the cells it swallowed, which needs no
    // question asking. Only a cell that was never merged needs the dialog.
    if (table->cell(row, column).isMerged()) {
        m_canvas->editTable(
            [row, column](Content::Table &t) { t.splitCell(row, column); },
            QStringLiteral("Split Cells"));
        return;
    }
    int rows = 2;
    int columns = 1;
    if (!ContentDialogs::splitCells(this, &rows, &columns))
        return;
    m_canvas->editTable([row, column, rows, columns](Content::Table &t) {
        t.splitCell(row, column, rows, columns);
    }, QStringLiteral("Split Cells"));
}

void MainWindow::autoFitTable()
{
    const Text::StyleSheet *styles = &m_publication->textStyles();
    m_canvas->editTable([styles](Content::Table &table) { table.autoFitToContents(styles); },
                        QStringLiteral("AutoFit to Contents"));
}

void MainWindow::chooseTableFormat()
{
    const QString id = tableTarget();
    const Content::Table *table = m_publication->tableOf(id);
    const QString chosen = ContentDialogs::tableFormats(
        this, m_publication, m_undo, table ? table->formatName : QString());
    if (chosen.isEmpty() || id.isEmpty())
        return;
    m_undo->begin();
    if (!m_publication->applyTableFormat(id, chosen)) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Table Format"));
    m_undo->breakMerge();
}

void MainWindow::saveTableFormat()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table)
        return;
    // `X9` p. 68's "quickly create custom formats based on the selected
    // table": the name is the only thing left to ask for.
    const QString name = QStringLiteral("My Format %1")
                             .arg(m_publication->tableFormats().size());
    Content::TableFormat format = Content::formatFromTable(*table, name);
    m_undo->begin();
    if (!m_publication->saveTableFormat(format)) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Save Table Format"));
    m_undo->breakMerge();
    showHint(QStringLiteral("Saved as \"%1\" — it is in the Table Format gallery now.")
                 .arg(name));
}

void MainWindow::insertFunction()
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table || !m_canvas->hasCellSelection())
        return;
    const int row = m_canvas->cellRow();
    const int column = m_canvas->cellColumn();
    // The range a total at the foot of a column nearly always wants: the cells
    // above it, down to the heading.
    QString suggested;
    if (row > 0) {
        Formula::Area area;
        area.from = Formula::Ref{qMax(0, table->headerRows), column, false, false};
        area.to = Formula::Ref{row - 1, column, false, false};
        if (area.from.row <= area.to.row)
            suggested = Formula::areaToString(area);
    }
    const QString formula = ContentDialogs::insertFunction(this, suggested);
    if (formula.isEmpty())
        return;
    const QString id = tableTarget();
    m_undo->begin();
    if (!m_publication->setCellFormula(id, row, column, formula)) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Function"));
    m_undo->breakMerge();
    const Formula::Value value = m_publication->tableOf(id)->value(row, column);
    if (value.isError())
        showHint(value.detail.isEmpty() ? value.text : value.detail);
}

void MainWindow::recalculateTables()
{
    const int errors = m_publication->recalculateTables();
    m_canvas->viewport()->update();
    showHint(errors == 0
                 ? QStringLiteral("Every formula worked out.")
                 : QStringLiteral("%1 formula%2 could not be worked out.")
                       .arg(errors)
                       .arg(errors == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::convertTextToTable()
{
    const QStringList frames = textFrameTargets();
    if (frames.isEmpty())
        return;
    const QString frameId = frames.first();
    const Text::Story *story = m_publication->storyForFrame(frameId);
    const QString text = story ? story->plainText() : QString();
    if (text.trimmed().isEmpty()) {
        showHint(QStringLiteral("That frame has no text to convert."));
        return;
    }
    Content::Delimiter delimiter = Content::detectDelimiter(text);
    int columns = 2;
    if (!ContentDialogs::convertTextToTable(this, text, &delimiter, &columns))
        return;
    m_undo->begin();
    const QString id = m_publication->convertTextToTable(frameId, delimiter, columns);
    if (id.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Convert Text to Table"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

void MainWindow::convertTableToText()
{
    const QString id = tableTarget();
    if (id.isEmpty())
        return;
    Content::Delimiter delimiter = Content::Delimiter::Tab;
    if (!ContentDialogs::convertTableToText(this, &delimiter))
        return;
    m_undo->begin();
    const QString frameId = m_publication->convertTableToText(id, delimiter);
    if (frameId.isEmpty()) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Convert Table to Text"));
    m_undo->breakMerge();
    m_canvas->setSelection({frameId});
}

// ------------------------------------------------------------- the merge ---

void MainWindow::insertMergeField(const QString &field, MergeDialogs::FieldKind kind)
{
    QString name = field;
    MergeDialogs::FieldKind which = kind;
    if (name.isEmpty()) {
        if (!MergeDialogs::mergeField(this, m_publication, &name, &which))
            return;
    }
    const QRectF margins = m_publication->setup().marginRect();
    m_undo->begin();
    switch (which) {
    case MergeDialogs::FieldKind::Text: {
        // Into the frame being edited when there is one, so inserting a field
        // is like typing — otherwise a frame of its own, where the field is
        // all there is.
        if (TextEditor *editor = m_canvas->textEditor()) {
            if (editor->isActive()) {
                m_undo->abandon();
                editor->insertText(Content::fieldToken(name));
                return;
            }
        }
        const QString id = m_publication->addTextFrame(
            QRectF(margins.topLeft(), QSizeF(margins.width() / 2, 24)));
        if (const Text::Story *story = m_publication->storyForFrame(id)) {
            Text::Story edited = *story;
            edited.paragraphs.clear();
            Text::Paragraph p;
            p.text = Content::fieldToken(name);
            Text::Run run;
            run.length = p.text.size();
            p.runs.append(run);
            p.normalise();
            edited.paragraphs.append(p);
            m_publication->setStory(edited);
        }
        m_undo->commit(QStringLiteral("Insert Merge Field"));
        m_undo->breakMerge();
        m_canvas->setSelection({id});
        break;
    }
    case MergeDialogs::FieldKind::Picture: {
        PageObject picture;
        picture.type = ObjectType::Picture;
        picture.box = QRectF(margins.topLeft(), QSizeF(120, 90));
        // `merge:Name`, the same shape as the `asset:` sources already in the
        // model: the merge replaces it with the path the record names.
        picture.source = Content::mergeSource(name);
        picture.line = Ink::Stroke::solid(Ink::Colour::grey(0.6), 0.5);
        const QString id = m_publication->addObject(picture);
        m_undo->commit(QStringLiteral("Insert Picture Merge Field"));
        m_undo->breakMerge();
        m_canvas->setSelection({id});
        break;
    }
    case MergeDialogs::FieldKind::QrCode: {
        Pic::QrSettings qr;
        qr.content.type = Pic::QrType::PlainText;
        qr.content.fields.insert(
            Pic::QrContent::fieldsFor(Pic::QrType::PlainText).value(0),
            Content::fieldToken(name));
        const QString id =
            m_publication->addQrCode(QRectF(margins.topLeft(), QSizeF(72, 72)), qr);
        m_undo->commit(QStringLiteral("Insert QR Code Merge Field"));
        m_undo->breakMerge();
        m_canvas->setSelection({id});
        break;
    }
    }
}

void MainWindow::runMerge(MergeDialogs::Action action)
{
    MergeDialogs::Result asked = MergeDialogs::mailMerge(this, m_publication, m_undo);
    if (asked.action == MergeDialogs::Action::None) {
        // Opened from one of the three menu items rather than from the dialog:
        // the dialog is where the data is chosen, so it is always shown, and
        // closing it without choosing a merge means "not now".
        Q_UNUSED(action);
        return;
    }

    QString error;
    Doc::Publication *merged = m_publication->merge(asked.options, &error);
    if (!merged) {
        QMessageBox::warning(this, QStringLiteral("Mail and Photo Merge"), error);
        return;
    }

    if (asked.action == MergeDialogs::Action::ToPublications) {
        // A file per record, which is what `X5` p. 172's "merge to separate
        // publications" means. Each is one record's worth of the template, so
        // each is merged on its own rather than cut out of the big one.
        const QVector<int> records = m_publication->mergeData().selectedRecords();
        delete merged;
        QProgressDialog progress(QStringLiteral("Writing one publication per record…"),
                                 QStringLiteral("Stop"), 0, records.size(), this);
        progress.setObjectName(QStringLiteral("merge-progress"));
        progress.setWindowModality(Qt::WindowModal);
        int written = 0;
        for (int i = 0; i < records.size(); ++i) {
            if (progress.wasCanceled())
                break;
            progress.setValue(i);
            Doc::Publication::MergeOptions one = asked.options;
            one.records = {records.at(i)};
            QScopedPointer<Doc::Publication> single(m_publication->merge(one, &error));
            if (!single)
                continue;
            const QString path = QDir(asked.folder)
                                     .filePath(QStringLiteral("%1-%2.pagc")
                                                   .arg(asked.stem)
                                                   .arg(i + 1, 4, 10, QLatin1Char('0')));
            if (Doc::PagcFile::write(path, single.data(), &error))
                ++written;
        }
        progress.setValue(records.size());
        QMessageBox::information(this, QStringLiteral("Mail and Photo Merge"),
                                 QStringLiteral("%1 publication%2 written to %3.")
                                     .arg(written)
                                     .arg(written == 1 ? QString() : QStringLiteral("s"),
                                          asked.folder));
        return;
    }

    // Merge to Print and Merge to Labels both produce one publication, and
    // both open it: a merge nobody can look at before it prints is a merge
    // nobody should trust.
    const int pages = merged->pageCount();
    const int count = asked.options.records.isEmpty()
        ? m_publication->mergeData().selectedCount()
        : asked.options.records.size();
    merged->setName(QStringLiteral("%1 (merged)").arg(m_publication->name()));
    merged->setFilePath(QString());
    adopt(merged);
    showHint(QStringLiteral("%1 record%2 merged onto %3 page%4.")
                 .arg(count)
                 .arg(count == 1 ? QString() : QStringLiteral("s"))
                 .arg(pages)
                 .arg(pages == 1 ? QString() : QStringLiteral("s")));
}

// ---------------------------------------------------- the context toolbars ---


namespace {

/** Hint one item on a toolbar button's dropdown, under the path that names the
 *  button it hangs off. See Hints::forMenuItem() (JAN-770). */
QAction *hintItem(QAction *a, const QString &button)
{
    const QString hint = Hints::forMenuItem(button, a->text());
    if (!hint.isEmpty())
        a->setToolTip(hint);
    return a;
}

/** Hint one item whose label is the control's *value* rather than a command —
 *  a border pattern, a legend position, a calendar layout, a connector kind.
 *
 *  Composed from the button's own authored sentence rather than given a row
 *  each, for the reason `Hints::forMenuItem()` sets out: five rows that differ
 *  only in the word the label already prints are five rows to keep in step
 *  with a `values` cell that already says it. The value first, because the
 *  value is what the reader is pointing at. */
QAction *hintValue(QAction *a, const QString &button)
{
    a->setToolTip(QStringLiteral("%1 — %2").arg(a->text(), Hints::tipFor(button)));
    return a;
}

} // namespace

bool MainWindow::wireContentControl(const QString &rowId, const QString &label,
                                    QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;

    const auto asButton = [widget] { return qobject_cast<QToolButton *>(widget); };
    const auto asCombo = [widget] { return qobject_cast<QComboBox *>(widget); };
    const auto asSpin = [widget] { return qobject_cast<QDoubleSpinBox *>(widget); };

    /** A plain button that runs one command. */
    const auto button = [&](auto &&handler) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        connect(b, &QToolButton::clicked, this, handler);
        return true;
    };
    /** A button that is the same command as a menu item, so the two share one
     *  action rather than two connections. */
    const auto sameAsMenu = [&](const QString &id) {
        QToolButton *b = asButton();
        QAction *a = m_actions.value(id);
        if (!b || !a || !m_implemented.contains(id))
            return false;
        b->setDefaultAction(a);
        return true;
    };

    // --- §9.13 Table ---
    if (rowId == QLatin1String("table")) {
        const QString id = tableTarget();
        const Content::Table *table = m_publication->tableOf(id);
        if (!table)
            return false;
        const bool cell = m_canvas->hasCellSelection();

        // §9.13 control 1. A `gallery` in the specification and a `gallery` in
        // the window, which it was not: this asked for a combo and fell back
        // to a button, and `widgetForControl` builds neither (JAN-628).
        if (label == QLatin1String("Table Format")) {
            QVector<QPair<QString, QString>> entries;
            for (const Content::TableFormat &format : m_publication->tableFormats())
                entries.append({format.name, format.name});
            return wireGallery(widget, entries,
                               [this] {
                                   const Content::Table *one =
                                       m_publication->tableOf(tableTarget());
                                   return one ? one->formatName : QString();
                               },
                               [this](const QString &name) {
                                   const QString target = tableTarget();
                                   if (name.isEmpty() || target.isEmpty())
                                       return;
                                   m_undo->begin();
                                   if (!m_publication->applyTableFormat(target, name))
                                       m_undo->abandon();
                                   else
                                       m_undo->commit(QStringLiteral("Table Format"));
                                   m_undo->breakMerge();
                               });
        }
        if (label == QLatin1String("Save Format"))
            return sameAsMenu(QStringLiteral("table.save-format"))
                || button([this] { saveTableFormat(); });
        // §9.13 controls 3 and 4 are `spin` in the specification and were
        // asked for as combos, so both died on the cast (JAN-628). The spin
        // box is what the specification says and what Row Height and Column
        // Width beside them already take.
        //
        // `editingFinished` and not `valueChanged`: typing "12" into a spin
        // box starting at 3 passes through 1 and then 12, and a table that
        // resized at every keystroke would throw the rows away at the 1.
        const auto countSpin = [&](int most, int now,
                                   void (*resize)(Content::Table &, int),
                                   const QString &name) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setDecimals(0);
            s->setRange(1, most);
            s->setValue(now);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s, resize, name] {
                const int want = int(s->value());
                m_canvas->editTable([want, resize](Content::Table &t) { resize(t, want); },
                                    name);
            });
            return true;
        };
        if (label == QLatin1String("Rows")) {
            return countSpin(
                999, table->rows(),
                [](Content::Table &t, int want) { t.resize(want, t.columns()); },
                QStringLiteral("Rows"));
        }
        if (label == QLatin1String("Columns")) {
            return countSpin(
                99, table->columns(),
                [](Content::Table &t, int want) { t.resize(t.rows(), want); },
                QStringLiteral("Columns"));
        }
        if (label == QLatin1String("Row Height")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !cell)
                return false;
            const int row = m_canvas->cellRow();
            s->setRange(1, 2000);
            s->setValue(Units::fromPoints(table->rowHeights.value(row, 20.0),
                                          m_publication->unit()));
            s->setSuffix(QStringLiteral(" ") + Units::suffix(m_publication->unit()));
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s] {
                const QVector<int> rows = selectedRows(m_canvas);
                const double points = Units::pointsFrom(s->value(), m_publication->unit());
                m_canvas->editTable([&rows, points](Content::Table &t) {
                    for (int row : rows)
                        if (row >= 0 && row < t.rows())
                            t.rowHeights[row] = points;
                }, QStringLiteral("Row Height"));
            });
            return true;
        }
        if (label == QLatin1String("Column Width")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !cell)
                return false;
            const int column = m_canvas->cellColumn();
            s->setRange(1, 2000);
            s->setValue(Units::fromPoints(table->columnWidths.value(column, 96.0),
                                          m_publication->unit()));
            s->setSuffix(QStringLiteral(" ") + Units::suffix(m_publication->unit()));
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s] {
                const QVector<int> columns = selectedColumns(m_canvas);
                const double points = Units::pointsFrom(s->value(), m_publication->unit());
                m_canvas->editTable([&columns, points](Content::Table &t) {
                    for (int column : columns)
                        if (column >= 0 && column < t.columns())
                            t.columnWidths[column] = points;
                }, QStringLiteral("Column Width"));
            });
            return true;
        }
        if (label == QLatin1String("Cell Fill")) {
            QToolButton *b = asButton();
            if (!b || !cell)
                return false;
            connect(b, &QToolButton::clicked, this, [this] {
                ContentDialogs::bordersAndFills(this, m_publication, m_undo, tableTarget(),
                                                m_canvas->selectedCells());
            });
            return true;
        }
        if (label == QLatin1String("Cell Border")) {
            QToolButton *b = asButton();
            if (!b || !cell)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            for (int i = 0; i <= int(Content::BorderEdges::None); ++i) {
                const auto edges = Content::BorderEdges(i);
                hintValue(menu->addAction(Content::borderEdgesName(edges), this, [this, edges] {
                    const Ink::Stroke stroke = edges == Content::BorderEdges::None
                        ? Ink::Stroke::none()
                        : Ink::Stroke::solid(Ink::Colour::defaultInk(), 0.5);
                    m_canvas->editCells(
                        [edges, stroke](Content::Cell &c) { c.setBorder(edges, stroke); },
                        QStringLiteral("Cell Border"));
                }), label);
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        if (label == QLatin1String("Border Width")) {
            QComboBox *c = asCombo();
            if (!c || !cell)
                return false;
            c->setEditable(true);
            for (double width : {0.0, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0})
                c->addItem(QStringLiteral("%1 pt").arg(width), width);
            c->setCurrentIndex(2);
            connect(c, &QComboBox::activated, this, [this, c] {
                const double width = c->currentData().toDouble();
                m_canvas->editCells([width](Content::Cell &cell) {
                    const auto apply = [width](Ink::Stroke &stroke) {
                        if (stroke.isSet())
                            stroke.width = width;
                    };
                    apply(cell.borderTop);
                    apply(cell.borderBottom);
                    apply(cell.borderLeft);
                    apply(cell.borderRight);
                }, QStringLiteral("Border Width"));
            });
            return true;
        }
        if (label == QLatin1String("Border Colour")) {
            QToolButton *b = asButton();
            if (!b || !cell)
                return false;
            connect(b, &QToolButton::clicked, this, [this] {
                ContentDialogs::bordersAndFills(this, m_publication, m_undo, tableTarget(),
                                                m_canvas->selectedCells());
            });
            return true;
        }
        if (label == QLatin1String("Insert Rows Above"))
            return sameAsMenu(QStringLiteral("table.insert.rows-above"));
        if (label == QLatin1String("Insert Rows Below"))
            return sameAsMenu(QStringLiteral("table.insert.rows-below"));
        if (label == QLatin1String("Insert Columns Left"))
            return sameAsMenu(QStringLiteral("table.insert.columns-left"));
        if (label == QLatin1String("Insert Columns Right"))
            return sameAsMenu(QStringLiteral("table.insert.columns-right"));
        if (label == QLatin1String("Delete Rows"))
            return sameAsMenu(QStringLiteral("table.delete.rows"));
        if (label == QLatin1String("Delete Columns"))
            return sameAsMenu(QStringLiteral("table.delete.columns"));
        if (label == QLatin1String("Merge Cells"))
            return sameAsMenu(QStringLiteral("table.merge-cells"));
        if (label == QLatin1String("Split Cells"))
            return sameAsMenu(QStringLiteral("table.split-cells"));
        if (label == QLatin1String("Distribute Rows Evenly"))
            return sameAsMenu(QStringLiteral("table.distribute-rows-evenly"));
        if (label == QLatin1String("Distribute Columns Evenly"))
            return sameAsMenu(QStringLiteral("table.distribute-columns-evenly"));
        if (label == QLatin1String("AutoFit to Contents"))
            return sameAsMenu(QStringLiteral("table.autofit-to-contents"));
        if (label == QLatin1String("Recalculate"))
            return sameAsMenu(QStringLiteral("table.recalculate"));
        if (label == QLatin1String("Sort"))
            return sameAsMenu(QStringLiteral("table.sort"));
        if (label == QLatin1String("Convert Table to Text"))
            return sameAsMenu(QStringLiteral("table.convert-table-to-text"));
        if (label == QLatin1String("Table Formats"))
            return sameAsMenu(QStringLiteral("tools.table-formats"));
        if (label == QLatin1String("Cell Format")) {
            QComboBox *c = asCombo();
            if (!c || !cell)
                return false;
            for (int i = 0; i <= int(Content::CellFormat::Text); ++i)
                c->addItem(Content::cellFormatName(Content::CellFormat(i)), i);
            c->setCurrentIndex(int(table->cell(m_canvas->cellRow(),
                                               m_canvas->cellColumn()).format));
            connect(c, &QComboBox::activated, this, [this, c] {
                const auto format = Content::CellFormat(c->currentData().toInt());
                m_canvas->editCells([format](Content::Cell &cell) { cell.format = format; },
                                    QStringLiteral("Cell Format"));
            });
            return true;
        }
        if (label == QLatin1String("Decimals")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !cell)
                return false;
            s->setDecimals(0);
            s->setRange(0, 9);
            s->setValue(table->cell(m_canvas->cellRow(), m_canvas->cellColumn()).decimals);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s] {
                const int decimals = int(s->value());
                m_canvas->editCells(
                    [decimals](Content::Cell &cell) { cell.decimals = decimals; },
                    QStringLiteral("Decimals"));
            });
            return true;
        }
        if (label == QLatin1String("Insert Function")) {
            QToolButton *b = asButton();
            if (!b || !cell)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            // The dialog the button's face used to open, then the nine §9.13
            // names. The whole button opens this menu (JAN-976).
            hintItem(menu->addAction(QStringLiteral("Insert Function…"), this,
                                     [this] { insertFunction(); }),
                     QStringLiteral("Insert Function"));
            menu->addSeparator();
            const QStringList all = Formula::functionNames();
            for (int i = 0; i < qMin(9, int(all.size())); ++i) {
                const QString name = all.at(i);
                QAction *a =
                    menu->addAction(name, this, [this, name] { insertNamedFunction(name); });
                // Composed from the formula engine's own description rather
                // than authored, because the list of functions is Formula.cpp's
                // and a row each here would be a second copy of it.
                a->setToolTip(QStringLiteral("Put =%1() into the cell — %2")
                                  .arg(name, Formula::functionHelp(name)));
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        return false;
    }

    // --- §9.14 Chart ---
    if (rowId == QLatin1String("chart")) {
        const QString id = m_canvas->chartTarget();
        const Content::Chart *chart = m_publication->chartOf(id);
        if (!chart)
            return false;
        const auto edit = [this, id](const std::function<void(Content::Chart &)> &change,
                                     const QString &name) {
            const Content::Chart *current = m_publication->chartOf(id);
            if (!current)
                return;
            Content::Chart changed = *current;
            change(changed);
            m_undo->begin();
            if (!m_publication->setChart(id, changed))
                m_undo->abandon();
            else
                m_undo->commit(name);
            m_undo->breakMerge();
        };

        // §9.14 control 1: a `gallery` of the twelve types, asked for as a
        // combo and so never reached (JAN-628). Swapping the type keeps the
        // data, which is what `setChart` does and what `X9` p. 72 says.
        if (label == QLatin1String("Chart Type")) {
            QVector<QPair<QString, QString>> entries;
            for (int i = 0; i <= int(Content::ChartType::Mixed); ++i) {
                const auto type = Content::ChartType(i);
                entries.append({Content::chartTypeName(type), Content::chartTypeToken(type)});
            }
            return wireGallery(widget, entries,
                               [this, id] {
                                   const Content::Chart *one = m_publication->chartOf(id);
                                   return one ? Content::chartTypeToken(one->type) : QString();
                               },
                               [edit](const QString &token) {
                                   bool ok = false;
                                   const auto type = Content::chartTypeFromToken(token, &ok);
                                   if (!ok)
                                       return;
                                   edit([type](Content::Chart &chart) { chart.type = type; },
                                        QStringLiteral("Chart Type"));
                               });
        }
        // §9.14 control 2, Chart Style, is deliberately not wired. It is the
        // one of JAN-628's ten that is a missing feature and not a lookup that
        // asked for the wrong widget: `Content::Chart::styleName` is stored
        // and round-trips, but nothing ships a set of chart presets and
        // nothing in Render draws from the field, so a gallery here would set
        // a name and change nothing on the page. Left disabled, which is what
        // this bar does with every control a phase has not brought yet.
        if (label == QLatin1String("Data Range")) {
            auto *line = qobject_cast<QLineEdit *>(widget);
            if (!line)
                return false;
            line->setText(chart->range);
            line->setPlaceholderText(QStringLiteral("all"));
            connect(line, &QLineEdit::editingFinished, this, [edit, line] {
                const QString range = line->text().trimmed();
                edit([&range](Content::Chart &chart) { chart.range = range; },
                     QStringLiteral("Data Range"));
            });
            return true;
        }
        if (label == QLatin1String("Series In")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(chart->seriesInRows);
            connect(b, &QToolButton::toggled, this, [edit](bool rows) {
                edit([rows](Content::Chart &chart) { chart.seriesInRows = rows; },
                     QStringLiteral("Series In"));
            });
            return true;
        }
        const auto chartToggle = [&](bool Content::Chart::*field, bool current,
                                     const QString &name) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(current);
            connect(b, &QToolButton::toggled, this, [edit, field, name](bool on) {
                edit([field, on](Content::Chart &chart) { (chart.*field) = on; }, name);
            });
            return true;
        };
        if (label == QLatin1String("First Row is Header"))
            return chartToggle(&Content::Chart::firstRowIsHeader, chart->firstRowIsHeader,
                               QStringLiteral("First Row is Header"));
        if (label == QLatin1String("First Column is Header"))
            return chartToggle(&Content::Chart::firstColumnIsHeader,
                               chart->firstColumnIsHeader,
                               QStringLiteral("First Column is Header"));
        if (label == QLatin1String("Data Labels"))
            return chartToggle(&Content::Chart::dataLabels, chart->dataLabels,
                               QStringLiteral("Data Labels"));
        if (label == QLatin1String("Gridlines"))
            return chartToggle(&Content::Chart::gridlines, chart->gridlines,
                               QStringLiteral("Gridlines"));
        if (label == QLatin1String("Axis Titles"))
            return chartToggle(&Content::Chart::axisTitles, chart->axisTitles,
                               QStringLiteral("Axis Titles"));
        if (label == QLatin1String("Legend")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            for (int i = 0; i <= int(Content::LegendPosition::Right); ++i) {
                const auto where = Content::LegendPosition(i);
                hintValue(menu->addAction(Content::legendPositionName(where), this,
                                          [edit, where] {
                    edit([where](Content::Chart &chart) { chart.legend = where; },
                         QStringLiteral("Chart Legend"));
                }), label);
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        // Both panels are asked for before the claim rather than inside the
        // handler: a claim says the control can act, not that an arm answered
        // (JAN-662).
        if (label == QLatin1String("Chart Data")) {
            if (!m_chartDataPanel)
                return false;
            return button([this] {
                showPanel(m_chartDataPanel);
                m_chartDataPanel->refresh();
            });
        }
        if (label == QLatin1String("Chart Settings")) {
            if (!m_chartsPanel)
                return false;
            return button([this] {
                showPanel(m_chartsPanel);
                m_chartsPanel->refresh();
            });
        }
        return false;
    }

    // --- §9.15 Calendar ---
    if (rowId == QLatin1String("calendar")) {
        const QString id = m_canvas->calendarTarget();
        const Content::CalendarSettings *settings = m_publication->calendarOf(id);
        if (!settings)
            return false;
        const auto edit =
            [this, id](const std::function<void(Content::CalendarSettings &)> &change,
                       const QString &name) {
                const Content::CalendarSettings *current = m_publication->calendarOf(id);
                if (!current)
                    return;
                Content::CalendarSettings changed = *current;
                change(changed);
                m_undo->begin();
                if (!m_publication->setCalendarSettings(id, changed))
                    m_undo->abandon();
                else
                    m_undo->commit(name);
                m_undo->breakMerge();
            };

        if (label == QLatin1String("Month")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (int m = 1; m <= 12; ++m)
                c->addItem(QLocale().monthName(m, QLocale::LongFormat), m);
            c->setCurrentIndex(settings->resolvedMonth() - 1);
            connect(c, &QComboBox::activated, this, [edit, c] {
                const int month = c->currentData().toInt();
                edit([month](Content::CalendarSettings &s) { s.month = month; },
                     QStringLiteral("Calendar Month"));
            });
            return true;
        }
        if (label == QLatin1String("Year")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setDecimals(0);
            s->setRange(1900, 2999);
            s->setValue(settings->resolvedYear());
            connect(s, &QDoubleSpinBox::editingFinished, this, [edit, s] {
                const int year = int(s->value());
                edit([year](Content::CalendarSettings &one) { one.year = year; },
                     QStringLiteral("Calendar Year"));
            });
            return true;
        }
        // §9.15 control 3: a `gallery` of the calendar AutoFormats, asked for
        // as a combo and so never reached (JAN-628).
        if (label == QLatin1String("Calendar Format")) {
            QVector<QPair<QString, QString>> entries;
            for (const Content::TableFormat &format : Content::presetCalendarFormats())
                entries.append({format.name, format.name});
            return wireGallery(widget, entries,
                               [this, id] {
                                   const Content::CalendarSettings *one =
                                       m_publication->calendarOf(id);
                                   return one ? one->formatName : QString();
                               },
                               [edit](const QString &name) {
                                   edit([&name](Content::CalendarSettings &one) {
                                       one.formatName = name;
                                   }, QStringLiteral("Calendar Format"));
                               });
        }
        if (label == QLatin1String("Week Starts")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (int d = 1; d <= 7; ++d)
                c->addItem(QLocale().dayName(d, QLocale::LongFormat), d);
            c->setCurrentIndex(qBound(1, settings->weekStart, 7) - 1);
            connect(c, &QComboBox::activated, this, [edit, c] {
                const int day = c->currentData().toInt();
                edit([day](Content::CalendarSettings &one) { one.weekStart = day; },
                     QStringLiteral("Week Starts"));
            });
            return true;
        }
        if (label == QLatin1String("Layout")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            for (int i = 0; i <= int(Content::CalendarLayout::YearToView); ++i) {
                const auto which = Content::CalendarLayout(i);
                hintValue(menu->addAction(Content::calendarLayoutName(which), this,
                                          [edit, which] {
                    edit([which](Content::CalendarSettings &one) { one.layout = which; },
                         QStringLiteral("Calendar Layout"));
                }), label);
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        const auto calendarToggle = [&](bool Content::CalendarSettings::*field, bool current,
                                        const QString &name) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(current);
            connect(b, &QToolButton::toggled, this, [edit, field, name](bool on) {
                edit([field, on](Content::CalendarSettings &one) { (one.*field) = on; },
                     name);
            });
            return true;
        };
        if (label == QLatin1String("Show Week Numbers"))
            return calendarToggle(&Content::CalendarSettings::weekNumbers,
                                  settings->weekNumbers,
                                  QStringLiteral("Show Week Numbers"));
        if (label == QLatin1String("Show Adjacent Months"))
            return calendarToggle(&Content::CalendarSettings::adjacentMonths,
                                  settings->adjacentMonths,
                                  QStringLiteral("Show Adjacent Months"));
        if (label == QLatin1String("Show Public Holidays"))
            return calendarToggle(&Content::CalendarSettings::publicHolidays,
                                  settings->publicHolidays,
                                  QStringLiteral("Show Public Holidays"));
        if (label == QLatin1String("Show Personal Events"))
            return calendarToggle(&Content::CalendarSettings::personalEvents,
                                  settings->personalEvents,
                                  QStringLiteral("Show Personal Events"));
        if (label == QLatin1String("Region")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (const QString &code : Content::holidayRegions())
                c->addItem(Content::holidayRegionName(code), code);
            c->setCurrentIndex(qMax(0, c->findData(settings->region)));
            connect(c, &QComboBox::activated, this, [edit, c] {
                const QString code = c->currentData().toString();
                edit([&code](Content::CalendarSettings &one) { one.region = code; },
                     QStringLiteral("Holiday Region"));
            });
            return true;
        }
        if (label == QLatin1String("Edit Calendar")) {
            return button([this, id] {
                ContentDialogs::calendarProperties(this, m_publication, m_undo, id);
            });
        }
        if (label == QLatin1String("Calendar Events")) {
            return button(
                [this] { ContentDialogs::eventManager(this, m_publication, m_undo); });
        }
        if (label == QLatin1String("Event Types")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            // Each type, with a tick for whether this publication shows it —
            // §9.15 row 13's "switchable per publication".
            for (const Content::EventType &type : m_publication->events().types()) {
                QAction *a = menu->addAction(type.name);
                a->setCheckable(true);
                a->setChecked(type.visible);
                // The event types are the *publication's* — a person adds and
                // renames them — so the label is content and the sentence is
                // composed from it rather than looked up.
                a->setToolTip(QStringLiteral("Show or hide this publication's %1 events on the "
                                             "calendar")
                                      .arg(type.name.toLower()));
                const QString name = type.name;
                connect(a, &QAction::toggled, this, [this, name](bool on) {
                    Content::EventStore store = m_publication->events();
                    store.setTypeVisible(name, on);
                    m_undo->begin();
                    m_publication->setEvents(store);
                    m_undo->commit(QStringLiteral("Event Types"));
                    m_undo->breakMerge();
                });
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        return false;
    }

    // --- §9.30 Connector ---
    if (rowId == QLatin1String("connector")) {
        // Before the `if (!connector)` guard below: zone B is about what the
        // tool draws with as much as about the connector in front of the
        // person, so it is live with nothing selected too.
        if (wireStrokeAndFillControl(rowId, label, widget))
            return true;
        const QString id = m_canvas->connectorTarget();
        const Content::Connector *connector = m_publication->connectorOf(id);
        if (label == QLatin1String("Show Connection Points")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->showConnectionPoints());
            connect(b, &QToolButton::toggled, m_canvas, &CanvasView::setShowConnectionPoints);
            return true;
        }
        if (!connector)
            return false;
        if (label == QLatin1String("Connector Type")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            auto *menu = new QMenu(b);
            Hints::showOnHover(menu);
            for (int i = 0; i <= int(Content::ConnectorKind::Curved); ++i) {
                const auto kind = Content::ConnectorKind(i);
                hintValue(menu->addAction(Content::connectorKindName(kind), this, [this, kind] {
                    m_canvas->setConnectorKind(kind);
                    m_canvas->editConnector(
                        [kind](Content::Connector &c) { c.kind = kind; },
                        QStringLiteral("Connector Type"));
                }), label);
            }
            b->setMenu(menu);
            b->setPopupMode(QToolButton::InstantPopup);
            return true;
        }
        if (label == QLatin1String("Routing")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            for (int i = 0; i <= int(Content::Routing::VerticalFirst); ++i)
                c->addItem(Content::routingName(Content::Routing(i)), i);
            c->setCurrentIndex(int(connector->routing));
            c->setEnabled(connector->kind == Content::ConnectorKind::Elbow);
            connect(c, &QComboBox::activated, this, [this, c] {
                const auto routing = Content::Routing(c->currentData().toInt());
                m_canvas->editConnector(
                    [routing](Content::Connector &one) { one.routing = routing; },
                    QStringLiteral("Connector Routing"));
            });
            return true;
        }
        if (label == QLatin1String("Corner Radius")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 40); // §9.30's own range
            s->setSuffix(QStringLiteral(" pt"));
            s->setValue(connector->cornerRadius);
            s->setEnabled(connector->kind == Content::ConnectorKind::Elbow);
            connect(s, &QDoubleSpinBox::editingFinished, this, [this, s] {
                const double radius = s->value();
                m_canvas->editConnector(
                    [radius](Content::Connector &one) { one.cornerRadius = radius; },
                    QStringLiteral("Corner Radius"));
            });
            return true;
        }
        if (label == QLatin1String("Reroute"))
            return button([this] { m_canvas->rerouteConnector(); });
        if (label == QLatin1String("Detach"))
            return button([this] { m_canvas->detachConnector(); });
        return false;
    }

    // --- §9.31 Connection Point ---
    if (rowId == QLatin1String("connection-point")) {
        // Which point the three fields are about: the sub-selection when there
        // is one, and otherwise the first of the shape's.
        //
        // The row's gap was reachability, not wiring. The tool draws every
        // point of the selected shape on the page, and a shape has four from
        // the start — yet the only way to a live field was to click one of
        // them within six pixels, and Reset Points, which clears the
        // sub-selection, took that away again. So three fields sat dead in
        // front of four points the person could see.
        const QString object =
            m_canvas->pointObject().isEmpty() ? m_canvas->selection().value(0)
                                              : m_canvas->pointObject();
        const QVector<Content::ConnectionPoint> points =
            object.isEmpty() ? QVector<Content::ConnectionPoint>()
                             : m_publication->connectionPointsOf(object);
        const int index = m_canvas->pointIndex() >= 0 ? m_canvas->pointIndex()
                                                      : (points.isEmpty() ? -1 : 0);
        const bool chosen = index >= 0 && index < points.size();

        if (label == QLatin1String("Point X") || label == QLatin1String("Point Y")) {
            QDoubleSpinBox *s = asSpin();
            if (!s || !chosen)
                return false;
            const bool isX = label == QLatin1String("Point X");
            s->setRange(0, 100);
            s->setSuffix(QStringLiteral(" %"));
            s->setValue((isX ? points.at(index).x : points.at(index).y) * 100.0);
            connect(s, &QDoubleSpinBox::editingFinished, this,
                    [this, s, isX, object, index] {
                        const QVector<Content::ConnectionPoint> now =
                            m_publication->connectionPointsOf(object);
                        if (index >= now.size())
                            return;
                        const double value = s->value() / 100.0;
                        m_canvas->setConnectionPointAt(object, index,
                                                       isX ? value : now.at(index).x,
                                                       isX ? now.at(index).y : value,
                                                       now.at(index).direction);
                    });
            return true;
        }
        if (label == QLatin1String("Direction")) {
            QComboBox *c = asCombo();
            if (!c || !chosen)
                return false;
            for (int i = 0; i <= int(Content::PointDirection::Down); ++i)
                c->addItem(Content::pointDirectionName(Content::PointDirection(i)), i);
            c->setCurrentIndex(int(points.at(index).direction));
            connect(c, &QComboBox::activated, this, [this, c, object, index] {
                const QVector<Content::ConnectionPoint> now =
                    m_publication->connectionPointsOf(object);
                if (index >= now.size())
                    return;
                m_canvas->setConnectionPointAt(
                    object, index, now.at(index).x, now.at(index).y,
                    Content::PointDirection(c->currentData().toInt()));
            });
            return true;
        }
        if (label == QLatin1String("Add Point")) {
            return button([this] {
                // Added at the middle of the shape, which the Point X and
                // Point Y boxes then move — the keyboard route to what the
                // tool does with a click.
                const QString target = m_canvas->selection().value(0);
                if (const PageObject *object = m_publication->object(target))
                    m_canvas->addConnectionPointAt(object->box.normalized().center());
            });
        }
        if (label == QLatin1String("Delete Point"))
            return button([this] { m_canvas->deleteSelectedConnectionPoint(); });
        if (label == QLatin1String("Reset Points"))
            return button([this] { m_canvas->resetConnectionPoints(); });
        return false;
    }

    return false;
}

void MainWindow::insertNamedFunction(const QString &name)
{
    const Content::Table *table = m_publication->tableOf(tableTarget());
    if (!table || !m_canvas->hasCellSelection())
        return;
    const int row = m_canvas->cellRow();
    const int column = m_canvas->cellColumn();
    QString range;
    if (row > 0) {
        Formula::Area area;
        area.from = Formula::Ref{qMax(0, table->headerRows), column, false, false};
        area.to = Formula::Ref{row - 1, column, false, false};
        if (area.from.row <= area.to.row)
            range = Formula::areaToString(area);
    }
    const QString formula = range.isEmpty() ? QStringLiteral("=%1()").arg(name)
                                            : QStringLiteral("=%1(%2)").arg(name, range);
    const QString id = tableTarget();
    m_undo->begin();
    if (!m_publication->setCellFormula(id, row, column, formula)) {
        m_undo->abandon();
        return;
    }
    m_undo->commit(QStringLiteral("Insert Function"));
    m_undo->breakMerge();
}

#include "ContentDialogs.h"

#include "Render.h"

#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../doc/Units.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

// Section F's modal windows. See ContentDialogs.h for the division of labour
// between a dialog that changes the publication and one that asks a question.
namespace ContentDialogs {

namespace {

using Content::Cell;
using Content::Table;

QDialog *makeDialog(QWidget *parent, const QString &title)
{
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(title);
    dialog->setObjectName(QStringLiteral("dialog:%1").arg(title));
    return dialog;
}

QDialogButtonBox *makeButtons(QDialog *dialog, const QString &acceptText = {})
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         dialog);
    if (!acceptText.isEmpty())
        buttons->button(QDialogButtonBox::Ok)->setText(acceptText);
    buttons->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("accept"));
    buttons->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("reject"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

/** A swatch button that opens a colour dialog, as PictureDialogs.cpp's does.
 *  Duplicated rather than shared because the two files have no other reason to
 *  depend on one another and the widget is eighteen lines. */
QToolButton *colourButton(QWidget *parent, const QColor &initial,
                          const std::function<void(const QColor &)> &set)
{
    auto *button = new QToolButton(parent);
    button->setFixedSize(26, 22);
    const auto paint = [button](const QColor &colour) {
        QPixmap pixmap(20, 16);
        pixmap.fill(colour.isValid() ? colour : QColor(Qt::transparent));
        button->setIcon(QIcon(pixmap));
    };
    paint(initial);
    QObject::connect(button, &QToolButton::clicked, button, [button, paint, set] {
        const QColor chosen =
            QColorDialog::getColor(Qt::white, button, QStringLiteral("Colour"));
        if (chosen.isValid()) {
            paint(chosen);
            set(chosen);
        }
    });
    return button;
}

/** A thumbnail of a table drawn in @a format — what §14.4's and Insert Table's
 *  galleries show, and the reason "step through the list to preview the
 *  layouts" (`X9` p. 69 step 3) is a real preview rather than a name. */
QIcon formatPreview(const Content::TableFormat &format, const QSize &size)
{
    Table table = Table::plain(4, 3, size.width() / 3.0, size.height() / 4.0);
    Content::applyTableFormat(table, format);
    QPixmap pixmap(size);
    pixmap.fill(Qt::white);
    {
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        Doc::PageObject object;
        object.type = Doc::ObjectType::Table;
        object.box = QRectF(QPointF(0, 0), table.size());
        object.table = table;
        Render::Options options;
        options.scale = 1.0;
        options.frameEdges = false;
        Render::paintTable(p, nullptr, object, options);
    }
    return QIcon(pixmap);
}

/** The cells a dialog is about, with the ones a merge has swallowed left
 *  out. */
QVector<QPair<int, int>> liveCells(const Table &table,
                                   const QVector<QPair<int, int>> &cells)
{
    QVector<QPair<int, int>> out;
    for (const QPair<int, int> &at : cells)
        if (at.first >= 0 && at.first < table.rows() && at.second >= 0
            && at.second < table.columns() && !table.cell(at.first, at.second).isCovered())
            out.append(at);
    return out;
}

/** Apply @a change to every cell in @a cells, as one undo entry. */
bool editCells(Doc::Publication *publication, Doc::UndoStack *undo, const QString &tableId,
               const QVector<QPair<int, int>> &cells, const QString &name,
               const std::function<void(Cell &)> &change)
{
    const Table *current = publication->tableOf(tableId);
    if (!current)
        return false;
    Table table = *current;
    const QVector<QPair<int, int>> targets = liveCells(table, cells);
    if (targets.isEmpty())
        return false;
    undo->begin();
    for (const QPair<int, int> &at : targets)
        if (Cell *cell = table.mutableCell(at.first, at.second))
            change(*cell);
    if (!publication->setTable(tableId, table)) {
        undo->abandon();
        return false;
    }
    undo->commit(name);
    undo->breakMerge();
    return true;
}

} // namespace

// ------------------------------------------------------------ Insert Table ---

bool insertTable(QWidget *parent, const Doc::Publication *publication, int *rows,
                 int *columns, QString *formatName)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Insert Table")));
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral("Choose a format and the table's size."),
                                 dialog.data()));

    auto *gallery = new QListWidget(dialog.data());
    gallery->setObjectName(QStringLiteral("table-format-gallery"));
    gallery->setIconSize(QSize(120, 80));
    gallery->setMinimumHeight(140);
    const QVector<Content::TableFormat> formats = publication
        ? publication->tableFormats()
        : Content::presetTableFormats();
    for (const Content::TableFormat &format : formats) {
        auto *item = new QListWidgetItem(formatPreview(format, QSize(120, 80)), format.name,
                                         gallery);
        item->setData(Qt::UserRole, format.name);
    }
    gallery->setCurrentRow(0);
    layout->addWidget(gallery, 1);

    auto *form = new QFormLayout;
    auto *rowsBox = new QSpinBox(dialog.data());
    rowsBox->setObjectName(QStringLiteral("rows"));
    rowsBox->setRange(1, 999); // §9.13's own range
    rowsBox->setValue(rows && *rows > 0 ? *rows : 4);
    auto *columnsBox = new QSpinBox(dialog.data());
    columnsBox->setObjectName(QStringLiteral("columns"));
    columnsBox->setRange(1, 99);
    columnsBox->setValue(columns && *columns > 0 ? *columns : 3);
    form->addRow(QStringLiteral("Rows"), rowsBox);
    form->addRow(QStringLiteral("Columns"), columnsBox);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Insert")));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    if (rows)
        *rows = rowsBox->value();
    if (columns)
        *columns = columnsBox->value();
    if (formatName && gallery->currentItem())
        *formatName = gallery->currentItem()->data(Qt::UserRole).toString();
    return true;
}

// ---------------------------------------------------------- §14.4 Formats ---

QString tableFormats(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &current)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Table Formats")));
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral(
                                     "The formats that ship with the application, and the "
                                     "ones saved with this publication."),
                                 dialog.data()));

    auto *gallery = new QListWidget(dialog.data());
    gallery->setObjectName(QStringLiteral("table-format-gallery"));
    gallery->setIconSize(QSize(140, 92));
    gallery->setMinimumHeight(200);
    const auto fill = [gallery, publication, current] {
        gallery->clear();
        for (const Content::TableFormat &format : publication->tableFormats()) {
            auto *item = new QListWidgetItem(formatPreview(format, QSize(140, 92)),
                                             format.builtIn
                                                 ? format.name
                                                 : format.name + QStringLiteral("  (yours)"),
                                             gallery);
            item->setData(Qt::UserRole, format.name);
            item->setData(Qt::UserRole + 1, format.builtIn);
            if (format.name == current)
                gallery->setCurrentItem(item);
        }
        if (!gallery->currentItem() && gallery->count() > 0)
            gallery->setCurrentRow(0);
    };
    fill();
    layout->addWidget(gallery, 1);

    auto *row = new QHBoxLayout;
    auto *rename = new QPushButton(QStringLiteral("Rename…"), dialog.data());
    rename->setObjectName(QStringLiteral("rename"));
    auto *remove = new QPushButton(QStringLiteral("Delete"), dialog.data());
    remove->setObjectName(QStringLiteral("delete"));
    row->addWidget(rename);
    row->addWidget(remove);
    row->addStretch(1);
    layout->addLayout(row);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Apply")));

    const auto chosen = [gallery] {
        return gallery->currentItem() ? gallery->currentItem()->data(Qt::UserRole).toString()
                                      : QString();
    };
    const auto isBuiltIn = [gallery] {
        return !gallery->currentItem()
            || gallery->currentItem()->data(Qt::UserRole + 1).toBool();
    };
    const auto refreshButtons = [rename, remove, isBuiltIn] {
        // A format that ships with the application cannot be renamed or
        // deleted — it is the one every publication can rely on being there.
        rename->setEnabled(!isBuiltIn());
        remove->setEnabled(!isBuiltIn());
    };
    refreshButtons();
    QObject::connect(gallery, &QListWidget::currentRowChanged, dialog.data(), refreshButtons);
    QObject::connect(remove, &QPushButton::clicked, dialog.data(),
                     [publication, undo, chosen, fill] {
                         const QString name = chosen();
                         if (name.isEmpty())
                             return;
                         undo->begin();
                         if (publication->removeTableFormat(name))
                             undo->commit(QStringLiteral("Delete Table Format"));
                         else
                             undo->abandon();
                         fill();
                     });
    QObject::connect(rename, &QPushButton::clicked, dialog.data(),
                     [dialog = dialog.data(), publication, undo, chosen, fill] {
                         const QString name = chosen();
                         const Content::TableFormat *format = publication->tableFormat(name);
                         if (!format)
                             return;
                         QScopedPointer<QDialog> ask(
                             makeDialog(dialog, QStringLiteral("Rename Format")));
                         auto *box = new QVBoxLayout(ask.data());
                         auto *edit = new QLineEdit(name, ask.data());
                         edit->setObjectName(QStringLiteral("name"));
                         box->addWidget(edit);
                         box->addWidget(makeButtons(ask.data()));
                         if (ask->exec() != QDialog::Accepted
                             || edit->text().trimmed().isEmpty())
                             return;
                         Content::TableFormat renamed = *format;
                         renamed.name = edit->text().trimmed();
                         undo->begin();
                         if (publication->saveTableFormat(renamed)) {
                             publication->removeTableFormat(name);
                             undo->commit(QStringLiteral("Rename Table Format"));
                         } else {
                             undo->abandon();
                         }
                         fill();
                     });

    if (dialog->exec() != QDialog::Accepted)
        return QString();
    return chosen();
}

// -------------------------------------------------------------- §14.10 Sort ---

bool sort(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
          const QString &tableId)
{
    const Table *current = publication ? publication->tableOf(tableId) : nullptr;
    if (!current || current->columns() == 0)
        return false;

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Sort")));
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral("Sort the rows below the headings."),
                                 dialog.data()));

    struct Key
    {
        QComboBox *column;
        QComboBox *order;
        QCheckBox *numeric;
    };
    QVector<Key> keys;
    auto *form = new QFormLayout;
    for (int i = 0; i < 3; ++i) {
        auto *line = new QHBoxLayout;
        auto *column = new QComboBox(dialog.data());
        column->setObjectName(QStringLiteral("sort-column-%1").arg(i + 1));
        column->addItem(QStringLiteral("(none)"), -1);
        for (int c = 0; c < current->columns(); ++c) {
            // Named by the heading when there is one, and by its letter when
            // there is not: a column of a table nobody has titled is still
            // column C.
            const QString heading = current->headerRows > 0
                ? current->displayText(0, c).simplified()
                : QString();
            column->addItem(heading.isEmpty()
                                ? QStringLiteral("Column %1").arg(Formula::columnName(c))
                                : heading,
                            c);
        }
        auto *order = new QComboBox(dialog.data());
        order->setObjectName(QStringLiteral("sort-order-%1").arg(i + 1));
        order->addItem(QStringLiteral("Ascending"), true);
        order->addItem(QStringLiteral("Descending"), false);
        auto *numeric = new QCheckBox(QStringLiteral("As numbers"), dialog.data());
        numeric->setObjectName(QStringLiteral("sort-numeric-%1").arg(i + 1));
        line->addWidget(column, 1);
        line->addWidget(order);
        line->addWidget(numeric);
        form->addRow(i == 0 ? QStringLiteral("Sort by")
                            : QStringLiteral("Then by"),
                     line);
        keys.append({column, order, numeric});
    }
    if (!keys.isEmpty() && current->columns() > 0)
        keys.first().column->setCurrentIndex(1);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Sort")));

    if (dialog->exec() != QDialog::Accepted)
        return false;

    QVector<Content::SortKey> sortKeys;
    for (const Key &key : keys) {
        const int column = key.column->currentData().toInt();
        if (column < 0)
            continue;
        sortKeys.append(Content::SortKey{column, key.order->currentData().toBool(),
                                         key.numeric->isChecked()});
    }
    if (sortKeys.isEmpty())
        return false;

    Table table = *current;
    if (!table.sortRows(sortKeys)) {
        QMessageBox::information(parent, QStringLiteral("Sort"),
                                 QStringLiteral("These rows cannot be sorted: a merged cell "
                                                "spans them, and moving the rows would tear "
                                                "it apart. Split the merge first."));
        return false;
    }
    undo->begin();
    if (!publication->setTable(tableId, table)) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Sort Table"));
    undo->breakMerge();
    return true;
}

// -------------------------------------------------------- Insert Function ---

QString insertFunction(QWidget *parent, const QString &suggestedRange)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Insert Function")));
    auto *layout = new QVBoxLayout(dialog.data());

    auto *list = new QListWidget(dialog.data());
    list->setObjectName(QStringLiteral("function-list"));
    for (const QString &name : Formula::functionNames())
        list->addItem(name);
    list->setCurrentRow(0);
    layout->addWidget(list, 1);

    auto *help = new QLabel(dialog.data());
    help->setObjectName(QStringLiteral("function-help"));
    help->setWordWrap(true);
    layout->addWidget(help);

    auto *form = new QFormLayout;
    auto *range = new QLineEdit(suggestedRange, dialog.data());
    range->setObjectName(QStringLiteral("function-range"));
    range->setPlaceholderText(QStringLiteral("A1:A9"));
    form->addRow(QStringLiteral("Over"), range);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Insert")));

    const auto showHelp = [list, help] {
        help->setText(list->currentItem()
                          ? Formula::functionHelp(list->currentItem()->text())
                          : QString());
    };
    showHelp();
    QObject::connect(list, &QListWidget::currentRowChanged, dialog.data(), showHelp);
    QObject::connect(list, &QListWidget::itemDoubleClicked, dialog.data(), &QDialog::accept);

    if (dialog->exec() != QDialog::Accepted || !list->currentItem())
        return QString();
    const QString name = list->currentItem()->text();
    const QString over = range->text().trimmed();
    return over.isEmpty() ? QStringLiteral("=%1()").arg(name)
                          : QStringLiteral("=%1(%2)").arg(name, over);
}

// --------------------------------------------------------- Cell Properties ---

bool cellProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                    const QString &tableId, const QVector<QPair<int, int>> &cells)
{
    const Table *current = publication ? publication->tableOf(tableId) : nullptr;
    if (!current)
        return false;
    const QVector<QPair<int, int>> targets = liveCells(*current, cells);
    if (targets.isEmpty())
        return false;
    const Cell &first = current->cell(targets.first().first, targets.first().second);

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Cell Properties")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;

    auto *format = new QComboBox(dialog.data());
    format->setObjectName(QStringLiteral("cell-format"));
    for (int i = 0; i <= int(Content::CellFormat::Text); ++i)
        format->addItem(Content::cellFormatName(Content::CellFormat(i)), i);
    format->setCurrentIndex(int(first.format));
    auto *decimals = new QSpinBox(dialog.data());
    decimals->setObjectName(QStringLiteral("cell-decimals"));
    decimals->setRange(0, 9);
    decimals->setValue(first.decimals);
    auto *currency = new QLineEdit(first.currency, dialog.data());
    currency->setObjectName(QStringLiteral("cell-currency"));
    currency->setPlaceholderText(QStringLiteral("the locale's symbol"));
    auto *vertical = new QComboBox(dialog.data());
    vertical->setObjectName(QStringLiteral("cell-vertical-align"));
    vertical->addItem(QStringLiteral("Top"), int(Content::VerticalAlign::Top));
    vertical->addItem(QStringLiteral("Middle"), int(Content::VerticalAlign::Middle));
    vertical->addItem(QStringLiteral("Bottom"), int(Content::VerticalAlign::Bottom));
    vertical->setCurrentIndex(int(first.verticalAlign));

    const Units::Unit unit = publication->unit();
    const auto lengthBox = [&](double points) {
        auto *box = new QDoubleSpinBox(dialog.data());
        box->setRange(0, 200);
        box->setDecimals(2);
        box->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
        box->setValue(Units::fromPoints(points, unit));
        return box;
    };
    auto *left = lengthBox(first.marginLeft);
    left->setObjectName(QStringLiteral("cell-margin-left"));
    auto *right = lengthBox(first.marginRight);
    auto *top = lengthBox(first.marginTop);
    auto *bottom = lengthBox(first.marginBottom);

    form->addRow(QStringLiteral("Format"), format);
    form->addRow(QStringLiteral("Decimals"), decimals);
    form->addRow(QStringLiteral("Currency symbol"), currency);
    form->addRow(QStringLiteral("Vertical alignment"), vertical);
    form->addRow(QStringLiteral("Left margin"), left);
    form->addRow(QStringLiteral("Right margin"), right);
    form->addRow(QStringLiteral("Top margin"), top);
    form->addRow(QStringLiteral("Bottom margin"), bottom);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data()));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    return editCells(publication, undo, tableId, targets, QStringLiteral("Cell Properties"),
                     [&](Cell &cell) {
                         cell.format = Content::CellFormat(format->currentData().toInt());
                         cell.decimals = decimals->value();
                         cell.currency = currency->text();
                         cell.verticalAlign =
                             Content::VerticalAlign(vertical->currentData().toInt());
                         cell.marginLeft = Units::pointsFrom(left->value(), unit);
                         cell.marginRight = Units::pointsFrom(right->value(), unit);
                         cell.marginTop = Units::pointsFrom(top->value(), unit);
                         cell.marginBottom = Units::pointsFrom(bottom->value(), unit);
                     });
}

// ------------------------------------------------------ Borders and Fills ---

bool bordersAndFills(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &tableId, const QVector<QPair<int, int>> &cells)
{
    const Table *current = publication ? publication->tableOf(tableId) : nullptr;
    if (!current)
        return false;
    const QVector<QPair<int, int>> targets = liveCells(*current, cells);
    if (targets.isEmpty())
        return false;

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Borders and Fills")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;

    auto *edges = new QComboBox(dialog.data());
    edges->setObjectName(QStringLiteral("border-edges"));
    for (int i = 0; i <= int(Content::BorderEdges::None); ++i)
        edges->addItem(Content::borderEdgesName(Content::BorderEdges(i)), i);
    auto *width = new QDoubleSpinBox(dialog.data());
    width->setObjectName(QStringLiteral("border-width"));
    width->setRange(0, 12);
    width->setDecimals(2);
    width->setSuffix(QStringLiteral(" pt"));
    width->setValue(0.5);

    QColor borderColour(Qt::black);
    auto *border = colourButton(dialog.data(), borderColour,
                                [&borderColour](const QColor &c) { borderColour = c; });
    border->setObjectName(QStringLiteral("border-colour"));

    auto *fillOn = new QCheckBox(QStringLiteral("Fill the cells"), dialog.data());
    fillOn->setObjectName(QStringLiteral("cell-fill-on"));
    QColor fillColour(Qt::white);
    const Cell &first = current->cell(targets.first().first, targets.first().second);
    if (first.fill.isSet()) {
        fillOn->setChecked(true);
        fillColour = Ink::display(first.fill.colour(), publication->inkContext());
    }
    auto *fill = colourButton(dialog.data(), fillColour,
                              [&fillColour](const QColor &c) { fillColour = c; });
    fill->setObjectName(QStringLiteral("cell-fill-colour"));

    form->addRow(QStringLiteral("Border"), edges);
    form->addRow(QStringLiteral("Width"), width);
    form->addRow(QStringLiteral("Colour"), border);
    form->addRow(fillOn, fill);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data()));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    const Content::BorderEdges which = Content::BorderEdges(edges->currentData().toInt());
    const Ink::Stroke stroke = which == Content::BorderEdges::None
        ? Ink::Stroke::none()
        : Ink::Stroke::solidRgb(borderColour, width->value());
    const bool filled = fillOn->isChecked();
    return editCells(publication, undo, tableId, targets,
                     QStringLiteral("Borders and Fills"), [&](Cell &cell) {
                         cell.setBorder(which, stroke);
                         cell.fill = filled ? Ink::Fill::solidRgb(fillColour)
                                            : Ink::Fill::none();
                     });
}

// ------------------------------------------------ Row Height, Column Width ---

namespace {

bool askLength(QWidget *parent, const QString &title, const QString &label, Units::Unit unit,
               double current, double *result)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, title));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;
    auto *box = new QDoubleSpinBox(dialog.data());
    box->setObjectName(QStringLiteral("length"));
    box->setRange(0.1, 2000);
    box->setDecimals(2);
    box->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
    box->setValue(Units::fromPoints(current, unit));
    form->addRow(label, box);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data()));
    if (dialog->exec() != QDialog::Accepted)
        return false;
    *result = Units::pointsFrom(box->value(), unit);
    return true;
}

} // namespace

bool rowHeight(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QString &tableId, const QVector<int> &rows)
{
    const Table *current = publication ? publication->tableOf(tableId) : nullptr;
    if (!current || rows.isEmpty())
        return false;
    double points = 0;
    if (!askLength(parent, QStringLiteral("Row Height"), QStringLiteral("Height"),
                   publication->unit(), current->rowHeights.value(rows.first(), 20.0),
                   &points))
        return false;
    Table table = *current;
    for (int row : rows)
        if (row >= 0 && row < table.rows())
            table.rowHeights[row] = points;
    undo->begin();
    if (!publication->setTable(tableId, table)) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Row Height"));
    undo->breakMerge();
    return true;
}

bool columnWidth(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                 const QString &tableId, const QVector<int> &columns)
{
    const Table *current = publication ? publication->tableOf(tableId) : nullptr;
    if (!current || columns.isEmpty())
        return false;
    double points = 0;
    if (!askLength(parent, QStringLiteral("Column Width"), QStringLiteral("Width"),
                   publication->unit(), current->columnWidths.value(columns.first(), 96.0),
                   &points))
        return false;
    Table table = *current;
    for (int column : columns)
        if (column >= 0 && column < table.columns())
            table.columnWidths[column] = points;
    undo->begin();
    if (!publication->setTable(tableId, table)) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Column Width"));
    undo->breakMerge();
    return true;
}

bool splitCells(QWidget *parent, int *rows, int *columns)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Split Cells")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;
    auto *rowsBox = new QSpinBox(dialog.data());
    rowsBox->setObjectName(QStringLiteral("rows"));
    rowsBox->setRange(1, 99);
    rowsBox->setValue(rows && *rows > 0 ? *rows : 2);
    auto *columnsBox = new QSpinBox(dialog.data());
    columnsBox->setObjectName(QStringLiteral("columns"));
    columnsBox->setRange(1, 99);
    columnsBox->setValue(columns && *columns > 0 ? *columns : 1);
    form->addRow(QStringLiteral("Into rows"), rowsBox);
    form->addRow(QStringLiteral("Into columns"), columnsBox);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Split")));
    if (dialog->exec() != QDialog::Accepted)
        return false;
    if (rows)
        *rows = rowsBox->value();
    if (columns)
        *columns = columnsBox->value();
    return true;
}

// ------------------------------------------------------ text ⇄ table ------

namespace {

QComboBox *delimiterBox(QWidget *parent, Content::Delimiter current)
{
    auto *box = new QComboBox(parent);
    box->setObjectName(QStringLiteral("delimiter"));
    for (int i = 0; i <= int(Content::Delimiter::Paragraph); ++i)
        box->addItem(Content::delimiterName(Content::Delimiter(i)), i);
    box->setCurrentIndex(int(current));
    return box;
}

} // namespace

bool convertTextToTable(QWidget *parent, const QString &text, Content::Delimiter *delimiter,
                        int *columns)
{
    const Content::Delimiter detected = Content::detectDelimiter(text);
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Convert Text to Table")));
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral("Separate the text into cells at:"),
                                 dialog.data()));
    auto *form = new QFormLayout;
    auto *box = delimiterBox(dialog.data(), detected);
    auto *columnsBox = new QSpinBox(dialog.data());
    columnsBox->setObjectName(QStringLiteral("columns"));
    columnsBox->setRange(1, 99);
    columnsBox->setValue(columns && *columns > 0 ? *columns : 2);
    form->addRow(QStringLiteral("Separator"), box);
    form->addRow(QStringLiteral("Columns"), columnsBox);
    layout->addLayout(form);
    auto *note = new QLabel(dialog.data());
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Convert")));

    const auto refresh = [box, columnsBox, note] {
        // Only a paragraph-separated list needs to be told how many columns:
        // every other separator says where a row ends.
        const bool paragraphs =
            Content::Delimiter(box->currentData().toInt()) == Content::Delimiter::Paragraph;
        columnsBox->setEnabled(paragraphs);
        note->setText(paragraphs
                          ? QStringLiteral("One cell per paragraph, filling each row in turn.")
                          : QStringLiteral("One row per paragraph, cut at each separator."));
    };
    refresh();
    QObject::connect(box, &QComboBox::currentIndexChanged, dialog.data(), refresh);

    if (dialog->exec() != QDialog::Accepted)
        return false;
    if (delimiter)
        *delimiter = Content::Delimiter(box->currentData().toInt());
    if (columns)
        *columns = columnsBox->value();
    return true;
}

bool convertTableToText(QWidget *parent, Content::Delimiter *delimiter)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Convert Table to Text")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;
    auto *box = delimiterBox(dialog.data(),
                             delimiter ? *delimiter : Content::Delimiter::Tab);
    form->addRow(QStringLiteral("Separate cells with"), box);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Convert")));
    if (dialog->exec() != QDialog::Accepted)
        return false;
    if (delimiter)
        *delimiter = Content::Delimiter(box->currentData().toInt());
    return true;
}

// ----------------------------------------------- §14.11 Calendar Properties ---

bool calendarProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                        const QString &calendarId)
{
    const Content::CalendarSettings *current = publication
        ? publication->calendarOf(calendarId)
        : nullptr;
    if (!current)
        return false;
    const Content::CalendarSettings was = *current;

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Calendar Properties")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;

    auto *month = new QComboBox(dialog.data());
    month->setObjectName(QStringLiteral("calendar-month"));
    for (int m = 1; m <= 12; ++m)
        month->addItem(QLocale().monthName(m, QLocale::LongFormat), m);
    month->setCurrentIndex(was.resolvedMonth() - 1);
    auto *year = new QSpinBox(dialog.data());
    year->setObjectName(QStringLiteral("calendar-year"));
    year->setRange(1900, 2999); // §9.15's own range
    year->setValue(was.resolvedYear());

    auto *layoutBox = new QComboBox(dialog.data());
    layoutBox->setObjectName(QStringLiteral("calendar-layout"));
    for (int i = 0; i <= int(Content::CalendarLayout::YearToView); ++i)
        layoutBox->addItem(Content::calendarLayoutName(Content::CalendarLayout(i)), i);
    layoutBox->setCurrentIndex(int(was.layout));

    auto *weekStart = new QComboBox(dialog.data());
    weekStart->setObjectName(QStringLiteral("calendar-week-start"));
    for (int d = 1; d <= 7; ++d)
        weekStart->addItem(QLocale().dayName(d, QLocale::LongFormat), d);
    weekStart->setCurrentIndex(qBound(1, was.weekStart, 7) - 1);

    auto *formatBox = new QComboBox(dialog.data());
    formatBox->setObjectName(QStringLiteral("calendar-format"));
    for (const Content::TableFormat &format : Content::presetCalendarFormats())
        formatBox->addItem(format.name, format.name);
    formatBox->setCurrentIndex(qMax(0, formatBox->findData(was.formatName)));

    auto *weekNumbers = new QCheckBox(QStringLiteral("Week numbers"), dialog.data());
    weekNumbers->setObjectName(QStringLiteral("calendar-week-numbers"));
    weekNumbers->setChecked(was.weekNumbers);
    auto *adjacent = new QCheckBox(QStringLiteral("Dates from the months either side"),
                                   dialog.data());
    adjacent->setObjectName(QStringLiteral("calendar-adjacent-months"));
    adjacent->setChecked(was.adjacentMonths);
    auto *roomToWrite = new QCheckBox(QStringLiteral("Room to write"), dialog.data());
    roomToWrite->setObjectName(QStringLiteral("calendar-room-to-write"));
    roomToWrite->setChecked(was.roomToWrite);
    auto *personal = new QCheckBox(QStringLiteral("Show personal events"), dialog.data());
    personal->setObjectName(QStringLiteral("calendar-personal-events"));
    personal->setChecked(was.personalEvents);
    auto *holidays = new QCheckBox(QStringLiteral("Show public holidays"), dialog.data());
    holidays->setObjectName(QStringLiteral("calendar-public-holidays"));
    holidays->setChecked(was.publicHolidays);
    auto *region = new QComboBox(dialog.data());
    region->setObjectName(QStringLiteral("calendar-region"));
    for (const QString &code : Content::holidayRegions())
        region->addItem(Content::holidayRegionName(code), code);
    region->setCurrentIndex(qMax(0, region->findData(was.region.isEmpty()
                                                         ? Content::defaultHolidayRegion()
                                                         : was.region)));

    form->addRow(QStringLiteral("Month"), month);
    form->addRow(QStringLiteral("Year"), year);
    form->addRow(QStringLiteral("Layout"), layoutBox);
    form->addRow(QStringLiteral("Week starts"), weekStart);
    form->addRow(QStringLiteral("Format"), formatBox);
    form->addRow(QString(), weekNumbers);
    form->addRow(QString(), adjacent);
    form->addRow(QString(), roomToWrite);
    form->addRow(QString(), personal);
    form->addRow(QString(), holidays);
    form->addRow(QStringLiteral("Holidays for"), region);
    layout->addLayout(form);

    auto *events = new QPushButton(QStringLiteral("Calendar Events…"), dialog.data());
    events->setObjectName(QStringLiteral("calendar-events"));
    layout->addWidget(events);
    layout->addWidget(makeButtons(dialog.data()));
    QObject::connect(events, &QPushButton::clicked, dialog.data(),
                     [dialog = dialog.data(), publication, undo] {
                         eventManager(dialog, publication, undo);
                     });

    if (dialog->exec() != QDialog::Accepted)
        return false;
    Content::CalendarSettings settings = was;
    settings.month = month->currentData().toInt();
    settings.year = year->value();
    settings.layout = Content::CalendarLayout(layoutBox->currentData().toInt());
    settings.weekStart = weekStart->currentData().toInt();
    settings.formatName = formatBox->currentData().toString();
    settings.weekNumbers = weekNumbers->isChecked();
    settings.adjacentMonths = adjacent->isChecked();
    settings.roomToWrite = roomToWrite->isChecked();
    settings.personalEvents = personal->isChecked();
    settings.publicHolidays = holidays->isChecked();
    settings.region = region->currentData().toString();

    undo->begin();
    if (!publication->setCalendarSettings(calendarId, settings)) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Calendar Properties"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------------ §14.13 Event Manager ---

bool eventManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return false;
    Content::EventStore store = publication->events();

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Event Manager")));
    dialog->resize(620, 440);
    auto *layout = new QVBoxLayout(dialog.data());
    auto *columns = new QHBoxLayout;

    // The left column: "My Calendars" — the event types, each with a tick for
    // whether this publication shows it and a swatch for its colour.
    auto *typesBox = new QGroupBox(QStringLiteral("Event types"), dialog.data());
    auto *typesLayout = new QVBoxLayout(typesBox);
    auto *types = new QListWidget(typesBox);
    types->setObjectName(QStringLiteral("event-types"));
    typesLayout->addWidget(types, 1);
    auto *typeButtons = new QHBoxLayout;
    auto *newType = new QPushButton(QStringLiteral("New"), typesBox);
    newType->setObjectName(QStringLiteral("new-type"));
    auto *deleteType = new QPushButton(QStringLiteral("Delete"), typesBox);
    deleteType->setObjectName(QStringLiteral("delete-type"));
    typeButtons->addWidget(newType);
    typeButtons->addWidget(deleteType);
    typesLayout->addLayout(typeButtons);
    columns->addWidget(typesBox, 1);

    // The right column: the events themselves.
    auto *eventsBox = new QGroupBox(QStringLiteral("Events"), dialog.data());
    auto *eventsLayout = new QVBoxLayout(eventsBox);
    auto *events = new QTreeWidget(eventsBox);
    events->setObjectName(QStringLiteral("event-list"));
    events->setColumnCount(4);
    events->setHeaderLabels({QStringLiteral("Date"), QStringLiteral("Event"),
                             QStringLiteral("Type"), QStringLiteral("Repeats")});
    events->setRootIsDecorated(false);
    eventsLayout->addWidget(events, 1);
    auto *eventButtons = new QHBoxLayout;
    auto *newEvent = new QPushButton(QStringLiteral("New Event…"), eventsBox);
    newEvent->setObjectName(QStringLiteral("new-event"));
    auto *editEvent = new QPushButton(QStringLiteral("Edit…"), eventsBox);
    editEvent->setObjectName(QStringLiteral("edit-event"));
    auto *deleteEvent = new QPushButton(QStringLiteral("Delete"), eventsBox);
    deleteEvent->setObjectName(QStringLiteral("delete-event"));
    eventButtons->addWidget(newEvent);
    eventButtons->addWidget(editEvent);
    eventButtons->addWidget(deleteEvent);
    eventsLayout->addLayout(eventButtons);
    columns->addWidget(eventsBox, 2);
    layout->addLayout(columns, 1);

    auto *ics = new QHBoxLayout;
    auto *import = new QPushButton(QStringLiteral("Import .ics…"), dialog.data());
    import->setObjectName(QStringLiteral("import-ics"));
    auto *exportIcs = new QPushButton(QStringLiteral("Export .ics…"), dialog.data());
    exportIcs->setObjectName(QStringLiteral("export-ics"));
    ics->addWidget(import);
    ics->addWidget(exportIcs);
    ics->addStretch(1);
    layout->addLayout(ics);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Save")));

    const auto fill = [&store, types, events] {
        types->clear();
        for (const Content::EventType &type : store.types()) {
            auto *item = new QListWidgetItem(type.name, types);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(type.visible ? Qt::Checked : Qt::Unchecked);
            QPixmap swatch(12, 12);
            swatch.fill(Ink::display(type.colour, Ink::Context()));
            item->setIcon(QIcon(swatch));
            item->setData(Qt::UserRole, type.name);
        }
        events->clear();
        for (const Content::Event &event : store.events()) {
            auto *item = new QTreeWidgetItem(events);
            item->setText(0, event.date.toString(Qt::ISODate));
            item->setText(1, event.text);
            item->setText(2, event.type);
            item->setText(3, Content::recurrenceName(event.recurrence));
            item->setData(0, Qt::UserRole, event.uid);
        }
    };
    fill();

    /** The New Event and Edit forms are one dialog, because they ask the same
     *  five questions (`X9` p. 76's steps 1–5). */
    const auto editOne = [&store, dialog = dialog.data(), fill](const QString &uid) {
        Content::Event event;
        if (const Content::Event *existing = store.event(uid))
            event = *existing;
        if (!event.date.isValid())
            event.date = QDate::currentDate();

        QScopedPointer<QDialog> form(makeDialog(dialog, uid.isEmpty()
                                                            ? QStringLiteral("New Event")
                                                            : QStringLiteral("Edit Event")));
        auto *box = new QVBoxLayout(form.data());
        auto *fields = new QFormLayout;
        auto *date = new QDateEdit(event.date, form.data());
        date->setObjectName(QStringLiteral("event-date"));
        date->setCalendarPopup(true);
        auto *text = new QLineEdit(event.text, form.data());
        text->setObjectName(QStringLiteral("event-text"));
        auto *type = new QComboBox(form.data());
        type->setObjectName(QStringLiteral("event-type"));
        for (const Content::EventType &one : store.types())
            if (!one.holidays)
                type->addItem(one.name, one.name);
        type->setCurrentIndex(qMax(0, type->findData(event.type)));
        auto *recurrence = new QComboBox(form.data());
        recurrence->setObjectName(QStringLiteral("event-recurrence"));
        for (int i = 0; i <= int(Content::Recurrence::Annually); ++i)
            recurrence->addItem(Content::recurrenceName(Content::Recurrence(i)), i);
        recurrence->setCurrentIndex(int(event.recurrence));
        auto *until = new QDateEdit(event.until.isValid() ? event.until
                                                          : event.date.addYears(1),
                                    form.data());
        until->setObjectName(QStringLiteral("event-until"));
        until->setCalendarPopup(true);
        auto *forEver = new QCheckBox(QStringLiteral("For ever"), form.data());
        forEver->setObjectName(QStringLiteral("event-for-ever"));
        forEver->setChecked(!event.until.isValid());
        fields->addRow(QStringLiteral("Date"), date);
        fields->addRow(QStringLiteral("Event"), text);
        fields->addRow(QStringLiteral("Type"), type);
        fields->addRow(QStringLiteral("Repeats"), recurrence);
        fields->addRow(QStringLiteral("Until"), until);
        fields->addRow(QString(), forEver);
        box->addLayout(fields);
        box->addWidget(makeButtons(form.data()));
        const auto refresh = [recurrence, until, forEver] {
            const bool repeats =
                Content::Recurrence(recurrence->currentData().toInt())
                != Content::Recurrence::Once;
            forEver->setEnabled(repeats);
            until->setEnabled(repeats && !forEver->isChecked());
        };
        refresh();
        QObject::connect(recurrence, &QComboBox::currentIndexChanged, form.data(), refresh);
        QObject::connect(forEver, &QCheckBox::toggled, form.data(), refresh);

        if (form->exec() != QDialog::Accepted || text->text().trimmed().isEmpty())
            return;
        event.date = date->date();
        event.text = text->text().trimmed();
        event.type = type->currentData().toString();
        event.recurrence = Content::Recurrence(recurrence->currentData().toInt());
        event.until = event.recurrence != Content::Recurrence::Once && !forEver->isChecked()
            ? until->date()
            : QDate();
        store.addEvent(event);
        fill();
    };

    QObject::connect(newEvent, &QPushButton::clicked, dialog.data(),
                     [editOne] { editOne(QString()); });
    QObject::connect(editEvent, &QPushButton::clicked, dialog.data(), [events, editOne] {
        if (QTreeWidgetItem *item = events->currentItem())
            editOne(item->data(0, Qt::UserRole).toString());
    });
    QObject::connect(events, &QTreeWidget::itemDoubleClicked, dialog.data(),
                     [editOne](QTreeWidgetItem *item) {
                         editOne(item->data(0, Qt::UserRole).toString());
                     });
    QObject::connect(deleteEvent, &QPushButton::clicked, dialog.data(),
                     [&store, events, fill] {
                         if (QTreeWidgetItem *item = events->currentItem()) {
                             store.removeEvent(item->data(0, Qt::UserRole).toString());
                             fill();
                         }
                     });
    QObject::connect(newType, &QPushButton::clicked, dialog.data(),
                     [&store, dialog = dialog.data(), fill] {
                         QScopedPointer<QDialog> ask(
                             makeDialog(dialog, QStringLiteral("New Event Type")));
                         auto *box = new QVBoxLayout(ask.data());
                         auto *edit = new QLineEdit(ask.data());
                         edit->setObjectName(QStringLiteral("name"));
                         edit->setPlaceholderText(QStringLiteral("Business"));
                         box->addWidget(edit);
                         box->addWidget(makeButtons(ask.data()));
                         if (ask->exec() != QDialog::Accepted
                             || edit->text().trimmed().isEmpty())
                             return;
                         Content::EventType type;
                         type.name = edit->text().trimmed();
                         // A new type gets a colour nobody else is using —
                         // `X9` p. 75's "unique colours assigned on creation".
                         store.setType(type);
                         fill();
                     });
    QObject::connect(deleteType, &QPushButton::clicked, dialog.data(),
                     [&store, types, fill] {
                         if (QListWidgetItem *item = types->currentItem()) {
                             store.removeType(item->data(Qt::UserRole).toString());
                             fill();
                         }
                     });
    QObject::connect(types, &QListWidget::itemChanged, dialog.data(),
                     [&store](QListWidgetItem *item) {
                         store.setTypeVisible(item->data(Qt::UserRole).toString(),
                                              item->checkState() == Qt::Checked);
                     });
    QObject::connect(import, &QPushButton::clicked, dialog.data(),
                     [&store, dialog = dialog.data(), fill] {
                         const QString path = QFileDialog::getOpenFileName(
                             dialog, QStringLiteral("Import Events"), QString(),
                             QStringLiteral("iCalendar files (*.ics *.ical *.ifb);;"
                                            "All files (*)"));
                         if (path.isEmpty())
                             return;
                         QFile file(path);
                         if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
                             QMessageBox::warning(dialog, QStringLiteral("Import Events"),
                                                  file.errorString());
                             return;
                         }
                         QTextStream stream(&file);
                         QString error;
                         const int read = store.fromIcs(stream.readAll(), QString(), &error);
                         if (read == 0) {
                             QMessageBox::warning(dialog, QStringLiteral("Import Events"),
                                                  error);
                             return;
                         }
                         fill();
                     });
    QObject::connect(exportIcs, &QPushButton::clicked, dialog.data(),
                     [&store, dialog = dialog.data()] {
                         const QString path = QFileDialog::getSaveFileName(
                             dialog, QStringLiteral("Export Events"),
                             QStringLiteral("events.ics"),
                             QStringLiteral("iCalendar files (*.ics)"));
                         if (path.isEmpty())
                             return;
                         QFile file(path);
                         if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
                             QMessageBox::warning(dialog, QStringLiteral("Export Events"),
                                                  file.errorString());
                             return;
                         }
                         QTextStream stream(&file);
                         stream << store.toIcs();
                     });

    if (dialog->exec() != QDialog::Accepted)
        return false;
    undo->begin();
    publication->setEvents(store);
    undo->commit(QStringLiteral("Calendar Events"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------ the contents and the index ---

bool tableOfContents(QWidget *parent, const Doc::Publication *publication,
                     Content::TocSettings *settings)
{
    if (!publication || !settings)
        return false;
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Table of Contents")));
    dialog->resize(460, 420);
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral(
                                     "Choose which text styles are headings, and at which "
                                     "level."),
                                 dialog.data()));

    auto *styles = new QTreeWidget(dialog.data());
    styles->setObjectName(QStringLiteral("toc-styles"));
    styles->setColumnCount(2);
    styles->setHeaderLabels({QStringLiteral("Style"), QStringLiteral("Level")});
    styles->setRootIsDecorated(false);
    QHash<QString, QSpinBox *> levels;
    for (const Text::Style &style : publication->textStyles().styles()) {
        if (style.kind != Text::StyleKind::Paragraph)
            continue;
        // A generated contents style is not a heading: offering it would let a
        // contents list be built out of a contents list.
        if (style.name.startsWith(QStringLiteral("Contents"))
            || style.name.startsWith(QStringLiteral("Index")))
            continue;
        auto *item = new QTreeWidgetItem(styles);
        item->setText(0, style.name);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, settings->levels.contains(style.name) ? Qt::Checked
                                                                     : Qt::Unchecked);
        auto *level = new QSpinBox(styles);
        level->setRange(1, 6); // `X5` p. 164's "up to six levels"
        level->setValue(settings->levels.value(style.name, 1));
        styles->setItemWidget(item, 1, level);
        levels.insert(style.name, level);
    }
    layout->addWidget(styles, 1);

    auto *form = new QFormLayout;
    auto *title = new QLineEdit(settings->title, dialog.data());
    title->setObjectName(QStringLiteral("toc-title"));
    auto *includeTitle = new QCheckBox(QStringLiteral("Head the list with a title"),
                                       dialog.data());
    includeTitle->setObjectName(QStringLiteral("toc-include-title"));
    includeTitle->setChecked(settings->includeTitle);
    auto *numbers = new QCheckBox(QStringLiteral("Page numbers"), dialog.data());
    numbers->setObjectName(QStringLiteral("toc-page-numbers"));
    numbers->setChecked(settings->pageNumbers);
    auto *leaders = new QCheckBox(QStringLiteral("Dot leaders"), dialog.data());
    leaders->setObjectName(QStringLiteral("toc-leaders"));
    leaders->setChecked(settings->leaders);
    auto *links = new QCheckBox(QStringLiteral("Link each number to its page"),
                                dialog.data());
    links->setObjectName(QStringLiteral("toc-hyperlinks"));
    links->setChecked(settings->hyperlinks);
    form->addRow(QStringLiteral("Title"), title);
    form->addRow(QString(), includeTitle);
    form->addRow(QString(), numbers);
    form->addRow(QString(), leaders);
    form->addRow(QString(), links);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Insert")));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    settings->levels.clear();
    for (int i = 0; i < styles->topLevelItemCount(); ++i) {
        QTreeWidgetItem *item = styles->topLevelItem(i);
        if (item->checkState(0) != Qt::Checked)
            continue;
        const QString name = item->text(0);
        settings->levels.insert(name, levels.value(name) ? levels.value(name)->value() : 1);
    }
    settings->title = title->text();
    settings->includeTitle = includeTitle->isChecked();
    settings->pageNumbers = numbers->isChecked();
    settings->leaders = leaders->isChecked();
    settings->hyperlinks = links->isChecked();
    return true;
}

bool indexSettings(QWidget *parent, const Doc::Publication *publication,
                   Content::IndexSettings *settings)
{
    if (!publication || !settings)
        return false;
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Index")));
    auto *layout = new QVBoxLayout(dialog.data());
    const int marks = publication->collectIndex().size();
    layout->addWidget(new QLabel(
        marks == 0 ? QStringLiteral("There are no index entry marks in this publication yet. "
                                    "Mark a word with Insert ▸ Index Entry first.")
                   : QStringLiteral("%1 index entry marks were found.").arg(marks),
        dialog.data()));

    auto *form = new QFormLayout;
    auto *title = new QLineEdit(settings->title, dialog.data());
    title->setObjectName(QStringLiteral("index-title"));
    auto *includeTitle = new QCheckBox(QStringLiteral("Head the index with a title"),
                                       dialog.data());
    includeTitle->setObjectName(QStringLiteral("index-include-title"));
    includeTitle->setChecked(settings->includeTitle);
    auto *lettersBox = new QCheckBox(QStringLiteral("A heading for each letter"),
                                     dialog.data());
    lettersBox->setObjectName(QStringLiteral("index-letter-headings"));
    lettersBox->setChecked(settings->letterHeadings);
    auto *numbers = new QCheckBox(QStringLiteral("Page numbers"), dialog.data());
    numbers->setObjectName(QStringLiteral("index-page-numbers"));
    numbers->setChecked(settings->pageNumbers);
    auto *combine = new QCheckBox(QStringLiteral("Run an entry's pages together"),
                                  dialog.data());
    combine->setObjectName(QStringLiteral("index-combine"));
    combine->setChecked(settings->combinePageNumbers);
    form->addRow(QStringLiteral("Title"), title);
    form->addRow(QString(), includeTitle);
    form->addRow(QString(), lettersBox);
    form->addRow(QString(), numbers);
    form->addRow(QString(), combine);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Insert")));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    settings->title = title->text();
    settings->includeTitle = includeTitle->isChecked();
    settings->letterHeadings = lettersBox->isChecked();
    settings->pageNumbers = numbers->isChecked();
    settings->combinePageNumbers = combine->isChecked();
    return true;
}

bool indexEntry(QWidget *parent, const QString &selectedText, QString *mark)
{
    if (!mark)
        return false;
    const Content::IndexEntry was = Content::IndexEntry::fromMark(*mark);
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Index Entry")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;
    auto *main = new QLineEdit(was.main.isEmpty() ? selectedText.simplified() : was.main,
                               dialog.data());
    main->setObjectName(QStringLiteral("index-main"));
    auto *sub = new QLineEdit(was.sub, dialog.data());
    sub->setObjectName(QStringLiteral("index-sub"));
    form->addRow(QStringLiteral("Main entry"), main);
    form->addRow(QStringLiteral("Sub-entry"), sub);
    layout->addLayout(form);
    layout->addWidget(new QLabel(QStringLiteral(
                                     "Clear the main entry to take the mark off the text."),
                                 dialog.data()));
    layout->addWidget(makeButtons(dialog.data(), QStringLiteral("Mark")));

    if (dialog->exec() != QDialog::Accepted)
        return false;
    Content::IndexEntry entry;
    entry.main = main->text().trimmed();
    entry.sub = sub->text().trimmed();
    // A sub-entry needs a main entry — `X5` p. 166 says so, and an index with
    // a sub-entry under nothing has nowhere to print it.
    *mark = entry.main.isEmpty() ? QString() : entry.mark();
    return true;
}

} // namespace ContentDialogs

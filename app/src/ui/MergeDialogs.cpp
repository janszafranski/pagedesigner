#include "MergeDialogs.h"

#include "../doc/UndoStack.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace MergeDialogs {

namespace {

QDialog *makeDialog(QWidget *parent, const QString &title)
{
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(title);
    dialog->setObjectName(QStringLiteral("dialog:%1").arg(title));
    return dialog;
}

QDialogButtonBox *makeButtons(QDialog *dialog, QDialogButtonBox::StandardButtons which,
                              const QString &acceptText = {})
{
    auto *buttons = new QDialogButtonBox(which, dialog);
    if (QPushButton *ok = buttons->button(QDialogButtonBox::Ok)) {
        if (!acceptText.isEmpty())
            ok->setText(acceptText);
        ok->setObjectName(QStringLiteral("accept"));
    }
    if (QPushButton *close = buttons->button(QDialogButtonBox::Close))
        close->setObjectName(QStringLiteral("reject"));
    if (QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel))
        cancel->setObjectName(QStringLiteral("reject"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

/** The source step: `X5` p. 163's list of formats, minus the ones that need a
 *  proprietary library and plus the ones Qt's SQL drivers reach. Returns the
 *  data, or an empty set with @a error set. */
Content::MergeData chooseSource(QWidget *parent, QString *error)
{
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Merge Data Source")));
    auto *layout = new QVBoxLayout(dialog.data());
    layout->addWidget(new QLabel(QStringLiteral("Where do the records come from?"),
                                 dialog.data()));

    auto *list = new QListWidget(dialog.data());
    list->setObjectName(QStringLiteral("merge-source-kind"));
    list->addItem(QStringLiteral("A delimited text file — CSV, tab or semicolon separated"));
    list->item(0)->setData(Qt::UserRole, int(Content::SourceKind::Delimited));
    list->addItem(QStringLiteral("A table in an HTML file"));
    list->item(1)->setData(Qt::UserRole, int(Content::SourceKind::Html));
    list->addItem(QStringLiteral("A database file"));
    list->item(2)->setData(Qt::UserRole, int(Content::SourceKind::Database));
    list->addItem(QStringLiteral("A live ODBC connection"));
    list->item(3)->setData(Qt::UserRole, int(Content::SourceKind::Odbc));
    if (!Content::databaseSupported()) {
        // Said rather than hidden: a person looking for the database option
        // deserves to know why it is not working.
        for (int i = 2; i <= 3; ++i) {
            list->item(i)->setFlags(Qt::NoItemFlags);
            list->item(i)->setText(list->item(i)->text()
                                   + QStringLiteral("  (this build has no database support)"));
        }
    }
    list->setCurrentRow(0);
    layout->addWidget(list, 1);
    layout->addWidget(makeButtons(dialog.data(),
                                  QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                  QStringLiteral("Choose…")));
    QObject::connect(list, &QListWidget::itemDoubleClicked, dialog.data(), &QDialog::accept);

    if (dialog->exec() != QDialog::Accepted || !list->currentItem())
        return Content::MergeData();
    const auto kind = Content::SourceKind(list->currentItem()->data(Qt::UserRole).toInt());

    switch (kind) {
    case Content::SourceKind::Delimited: {
        const QString path = QFileDialog::getOpenFileName(
            parent, QStringLiteral("Merge Data"), QString(),
            QStringLiteral("Delimited text (*.csv *.tsv *.txt);;All files (*)"));
        if (path.isEmpty())
            return Content::MergeData();
        // The delimiter is detected rather than asked for: the first line of a
        // CSV says what it is, and a question nobody needs to answer is a
        // question not worth asking.
        return Content::readDelimited(path, Content::Delimiter::Paragraph, error);
    }
    case Content::SourceKind::Html: {
        const QString path = QFileDialog::getOpenFileName(
            parent, QStringLiteral("Merge Data"), QString(),
            QStringLiteral("HTML files (*.html *.htm);;All files (*)"));
        if (path.isEmpty())
            return Content::MergeData();
        const QStringList tables = Content::htmlTables(path, error);
        if (tables.isEmpty())
            return Content::MergeData();
        int which = 0;
        if (tables.size() > 1) {
            // `X5` p. 163's Select Table step, for the format that has more
            // than one.
            bool ok = false;
            const QString chosen = QInputDialog::getItem(
                parent, QStringLiteral("Select Table"),
                QStringLiteral("Which table holds the records?"), tables, 0, false, &ok);
            if (!ok)
                return Content::MergeData();
            which = qMax(0, tables.indexOf(chosen));
        }
        return Content::readHtmlTable(path, which, error);
    }
    case Content::SourceKind::Database: {
        const QString path = QFileDialog::getOpenFileName(
            parent, QStringLiteral("Merge Data"), QString(),
            QStringLiteral("Database files (*.db *.sqlite *.sqlite3 *.sdb *.mdb *.accdb "
                           "*.dbf);;All files (*)"));
        if (path.isEmpty())
            return Content::MergeData();
        const QStringList tables = Content::databaseTables(path, error);
        if (tables.isEmpty())
            return Content::MergeData();
        QString table = tables.first();
        if (tables.size() > 1) {
            bool ok = false;
            table = QInputDialog::getItem(parent, QStringLiteral("Select Table"),
                                          QStringLiteral("Which table holds the records?"),
                                          tables, 0, false, &ok);
            if (!ok)
                return Content::MergeData();
        }
        return Content::readDatabase(path, table, error);
    }
    case Content::SourceKind::Odbc: {
        bool ok = false;
        const QString connection = QInputDialog::getText(
            parent, QStringLiteral("ODBC Connection"),
            QStringLiteral("The data source name, or a full connection string:"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || connection.trimmed().isEmpty())
            return Content::MergeData();
        const QStringList tables = Content::odbcTables(connection.trimmed(), error);
        if (tables.isEmpty())
            return Content::MergeData();
        QString table = tables.first();
        if (tables.size() > 1) {
            bool chose = false;
            table = QInputDialog::getItem(parent, QStringLiteral("Select Table"),
                                          QStringLiteral("Which table holds the records?"),
                                          tables, 0, false, &chose);
            if (!chose)
                return Content::MergeData();
        }
        return Content::readOdbc(connection.trimmed(), table, error);
    }
    case Content::SourceKind::None:
        break;
    }
    return Content::MergeData();
}

/** `X5` p. 164's Filter Records and Sort Records, which are one dialog with
 *  two tabs because they are used together. */
bool filterAndSort(QWidget *parent, Content::MergeData *data)
{
    if (!data || data->fieldCount() == 0)
        return false;
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Filter Records")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *tabs = new QTabWidget(dialog.data());

    auto *filterTab = new QWidget(tabs);
    auto *filterLayout = new QFormLayout(filterTab);
    struct Rule
    {
        QComboBox *join;
        QComboBox *field;
        QComboBox *op;
        QLineEdit *value;
    };
    QVector<Rule> rules;
    for (int i = 0; i < 3; ++i) {
        auto *line = new QHBoxLayout;
        auto *join = new QComboBox(filterTab);
        join->setObjectName(QStringLiteral("filter-join-%1").arg(i + 1));
        join->addItem(QStringLiteral("And"), false);
        join->addItem(QStringLiteral("Or"), true);
        join->setVisible(i > 0);
        auto *field = new QComboBox(filterTab);
        field->setObjectName(QStringLiteral("filter-field-%1").arg(i + 1));
        field->addItem(QStringLiteral("(none)"), QString());
        for (const QString &name : data->fields)
            field->addItem(name, name);
        auto *op = new QComboBox(filterTab);
        op->setObjectName(QStringLiteral("filter-op-%1").arg(i + 1));
        for (int o = 0; o <= int(Content::FilterOp::IsNotEmpty); ++o)
            op->addItem(Content::filterOpName(Content::FilterOp(o)), o);
        auto *value = new QLineEdit(filterTab);
        value->setObjectName(QStringLiteral("filter-value-%1").arg(i + 1));
        line->addWidget(join);
        line->addWidget(field, 1);
        line->addWidget(op);
        line->addWidget(value, 1);
        filterLayout->addRow(i == 0 ? QStringLiteral("Where") : QString(), line);
        rules.append(Rule{join, field, op, value});
    }
    tabs->addTab(filterTab, QStringLiteral("Filter Records"));

    auto *sortTab = new QWidget(tabs);
    auto *sortLayout = new QFormLayout(sortTab);
    struct Key
    {
        QComboBox *field;
        QComboBox *order;
    };
    QVector<Key> keys;
    for (int i = 0; i < 3; ++i) {
        auto *line = new QHBoxLayout;
        auto *field = new QComboBox(sortTab);
        field->setObjectName(QStringLiteral("sort-field-%1").arg(i + 1));
        field->addItem(QStringLiteral("(none)"), -1);
        for (int f = 0; f < data->fieldCount(); ++f)
            field->addItem(data->fields.at(f), f);
        auto *order = new QComboBox(sortTab);
        order->setObjectName(QStringLiteral("sort-direction-%1").arg(i + 1));
        order->addItem(QStringLiteral("Ascending"), true);
        order->addItem(QStringLiteral("Descending"), false);
        line->addWidget(field, 1);
        line->addWidget(order);
        sortLayout->addRow(i == 0 ? QStringLiteral("Sort by") : QStringLiteral("Then by"),
                           line);
        keys.append(Key{field, order});
    }
    tabs->addTab(sortTab, QStringLiteral("Sort Records"));

    layout->addWidget(tabs, 1);
    layout->addWidget(makeButtons(dialog.data(),
                                  QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                  QStringLiteral("Apply")));
    if (dialog->exec() != QDialog::Accepted)
        return false;

    QVector<Content::FilterRule> filter;
    for (int i = 0; i < rules.size(); ++i) {
        const QString field = rules.at(i).field->currentData().toString();
        if (field.isEmpty())
            continue;
        Content::FilterRule rule;
        rule.field = field;
        rule.op = Content::FilterOp(rules.at(i).op->currentData().toInt());
        rule.value = rules.at(i).value->text();
        rule.orWithPrevious = i > 0 && rules.at(i).join->currentData().toBool();
        filter.append(rule);
    }
    QVector<Content::SortKey> sortKeys;
    for (const Key &key : keys) {
        const int field = key.field->currentData().toInt();
        if (field < 0)
            continue;
        sortKeys.append(Content::SortKey{field, key.order->currentData().toBool(), false});
    }
    if (!sortKeys.isEmpty())
        Content::sortRecords(*data, sortKeys);
    Content::applyFilter(*data, filter);
    return true;
}

/** `X5` p. 164's Select Fields: which of the source's fields the merge
 *  offers. */
bool selectFields(QWidget *parent, Content::MergeData *data)
{
    if (!data || data->fieldCount() == 0)
        return false;
    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Select Fields")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *list = new QListWidget(dialog.data());
    list->setObjectName(QStringLiteral("merge-fields"));
    for (int i = 0; i < data->fieldCount(); ++i) {
        auto *item = new QListWidgetItem(data->fields.at(i), list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(data->included.value(i, true) ? Qt::Checked : Qt::Unchecked);
    }
    layout->addWidget(list, 1);
    auto *row = new QHBoxLayout;
    auto *all = new QPushButton(QStringLiteral("Select All"), dialog.data());
    all->setObjectName(QStringLiteral("select-all-fields"));
    auto *none = new QPushButton(QStringLiteral("Select None"), dialog.data());
    none->setObjectName(QStringLiteral("select-no-fields"));
    row->addWidget(all);
    row->addWidget(none);
    row->addStretch(1);
    layout->addLayout(row);
    layout->addWidget(makeButtons(dialog.data(),
                                  QDialogButtonBox::Ok | QDialogButtonBox::Cancel));
    const auto setAll = [list](Qt::CheckState state) {
        for (int i = 0; i < list->count(); ++i)
            list->item(i)->setCheckState(state);
    };
    QObject::connect(all, &QPushButton::clicked, dialog.data(),
                     [setAll] { setAll(Qt::Checked); });
    QObject::connect(none, &QPushButton::clicked, dialog.data(),
                     [setAll] { setAll(Qt::Unchecked); });

    if (dialog->exec() != QDialog::Accepted)
        return false;
    for (int i = 0; i < data->fieldCount() && i < list->count(); ++i)
        data->included[i] = list->item(i)->checkState() == Qt::Checked;
    return true;
}

} // namespace

// ------------------------------------------------------------- §14.24 ------

Result mailMerge(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    Result result;
    if (!publication)
        return result;
    Content::MergeData data = publication->mergeData();

    QScopedPointer<QDialog> dialog(makeDialog(parent,
                                              QStringLiteral("Mail and Photo Merge")));
    dialog->resize(720, 500);
    auto *layout = new QVBoxLayout(dialog.data());

    auto *source = new QLabel(dialog.data());
    source->setObjectName(QStringLiteral("merge-source"));
    source->setWordWrap(true);
    layout->addWidget(source);

    auto *sourceRow = new QHBoxLayout;
    auto *choose = new QPushButton(QStringLiteral("Choose Data…"), dialog.data());
    choose->setObjectName(QStringLiteral("choose-data"));
    auto *reread = new QPushButton(QStringLiteral("Read Again"), dialog.data());
    reread->setObjectName(QStringLiteral("reread-data"));
    auto *fields = new QPushButton(QStringLiteral("Select Fields…"), dialog.data());
    fields->setObjectName(QStringLiteral("select-fields"));
    auto *filter = new QPushButton(QStringLiteral("Filter…"), dialog.data());
    filter->setObjectName(QStringLiteral("filter"));
    sourceRow->addWidget(choose);
    sourceRow->addWidget(reread);
    sourceRow->addWidget(fields);
    sourceRow->addWidget(filter);
    sourceRow->addStretch(1);
    layout->addLayout(sourceRow);

    auto *records = new QTableWidget(dialog.data());
    records->setObjectName(QStringLiteral("merge-list"));
    records->horizontalHeader()->setStretchLastSection(true);
    layout->addWidget(records, 1);

    auto *selectRow = new QHBoxLayout;
    auto *all = new QPushButton(QStringLiteral("Select All"), dialog.data());
    all->setObjectName(QStringLiteral("select-all"));
    auto *toggle = new QPushButton(QStringLiteral("Toggle Select"), dialog.data());
    toggle->setObjectName(QStringLiteral("toggle-select"));
    auto *count = new QLabel(dialog.data());
    count->setObjectName(QStringLiteral("merge-count"));
    selectRow->addWidget(all);
    selectRow->addWidget(toggle);
    selectRow->addStretch(1);
    selectRow->addWidget(count);
    layout->addLayout(selectRow);

    // The fields the template actually uses, checked against the data — so a
    // letter that says «Surname» over a list with no Surname in it says so
    // before 500 of them are printed.
    auto *check = new QLabel(dialog.data());
    check->setObjectName(QStringLiteral("merge-field-check"));
    check->setWordWrap(true);
    layout->addWidget(check);

    auto *mergeRow = new QHBoxLayout;
    auto *toPrint = new QPushButton(QStringLiteral("Merge to Print…"), dialog.data());
    toPrint->setObjectName(QStringLiteral("merge-to-print"));
    auto *toPublications =
        new QPushButton(QStringLiteral("Merge to Publications…"), dialog.data());
    toPublications->setObjectName(QStringLiteral("merge-to-publications"));
    auto *toLabels = new QPushButton(QStringLiteral("Merge to Labels…"), dialog.data());
    toLabels->setObjectName(QStringLiteral("merge-to-labels"));
    mergeRow->addWidget(toPrint);
    mergeRow->addWidget(toPublications);
    mergeRow->addWidget(toLabels);
    mergeRow->addStretch(1);
    layout->addLayout(mergeRow);
    layout->addWidget(makeButtons(dialog.data(), QDialogButtonBox::Close));

    const auto fill = [&data, publication, records, source, count, check, toPrint,
                       toPublications, toLabels, fields, filter, reread] {
        source->setText(QStringLiteral("Data: %1").arg(data.source.describe()));
        records->clear();
        records->setRowCount(data.recordCount());
        records->setColumnCount(data.fieldCount());
        records->setHorizontalHeaderLabels(data.fields);
        for (int r = 0; r < data.recordCount(); ++r) {
            for (int c = 0; c < data.fieldCount(); ++c) {
                auto *item = new QTableWidgetItem(data.value(r, c));
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                if (c == 0) {
                    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
                    item->setCheckState(data.selected.value(r, true) ? Qt::Checked
                                                                     : Qt::Unchecked);
                }
                records->setItem(r, c, item);
            }
        }
        count->setText(QStringLiteral("%1 of %2 records selected")
                           .arg(data.selectedCount())
                           .arg(data.recordCount()));

        QStringList missing;
        for (const QString &field : publication->mergeFieldsUsed())
            if (data.fieldIndex(field) < 0)
                missing.append(field);
        if (data.isEmpty())
            check->setText(QStringLiteral("Choose a data source to begin."));
        else if (missing.isEmpty())
            check->setText(QStringLiteral("Every merge field on the page is in the data."));
        else
            check->setText(QStringLiteral("The page uses fields the data has not got: %1. "
                                          "They will merge to nothing.")
                               .arg(missing.join(QStringLiteral(", "))));

        const bool ready = data.selectedCount() > 0;
        toPrint->setEnabled(ready);
        toPublications->setEnabled(ready);
        toLabels->setEnabled(ready);
        fields->setEnabled(!data.isEmpty());
        filter->setEnabled(!data.isEmpty());
        reread->setEnabled(data.source.kind != Content::SourceKind::None);
    };
    fill();

    QObject::connect(records, &QTableWidget::itemChanged, dialog.data(),
                     [&data, count](QTableWidgetItem *item) {
                         if (item->column() != 0 || item->row() >= data.recordCount())
                             return;
                         data.selected[item->row()] = item->checkState() == Qt::Checked;
                         count->setText(QStringLiteral("%1 of %2 records selected")
                                            .arg(data.selectedCount())
                                            .arg(data.recordCount()));
                     });
    QObject::connect(choose, &QPushButton::clicked, dialog.data(),
                     [&data, dialog = dialog.data(), fill] {
                         QString error;
                         const Content::MergeData read = chooseSource(dialog, &error);
                         if (read.isEmpty()) {
                             if (!error.isEmpty())
                                 QMessageBox::warning(dialog,
                                                      QStringLiteral("Merge Data"), error);
                             return;
                         }
                         data = read;
                         fill();
                     });
    QObject::connect(reread, &QPushButton::clicked, dialog.data(),
                     [&data, dialog = dialog.data(), fill] {
                         QString error;
                         const Content::MergeData read = Content::reread(data.source, &error);
                         if (read.isEmpty()) {
                             QMessageBox::warning(dialog, QStringLiteral("Merge Data"), error);
                             return;
                         }
                         data = read;
                         fill();
                     });
    QObject::connect(fields, &QPushButton::clicked, dialog.data(),
                     [&data, dialog = dialog.data(), fill] {
                         if (selectFields(dialog, &data))
                             fill();
                     });
    QObject::connect(filter, &QPushButton::clicked, dialog.data(),
                     [&data, dialog = dialog.data(), fill] {
                         if (filterAndSort(dialog, &data))
                             fill();
                     });
    QObject::connect(all, &QPushButton::clicked, dialog.data(), [&data, fill] {
        data.selectAll(true);
        fill();
    });
    QObject::connect(toggle, &QPushButton::clicked, dialog.data(), [&data, fill] {
        data.toggleSelection();
        fill();
    });

    QObject::connect(toPrint, &QPushButton::clicked, dialog.data(),
                     [dialog = dialog.data(), &result] {
                         result.action = Action::ToPrint;
                         dialog->accept();
                     });
    QObject::connect(toPublications, &QPushButton::clicked, dialog.data(),
                     [dialog = dialog.data(), &result] {
                         const QString folder = QFileDialog::getExistingDirectory(
                             dialog, QStringLiteral("Merge to Publications"));
                         if (folder.isEmpty())
                             return;
                         bool ok = false;
                         const QString stem = QInputDialog::getText(
                             dialog, QStringLiteral("Merge to Publications"),
                             QStringLiteral("Name the files:"), QLineEdit::Normal,
                             QStringLiteral("merged"), &ok);
                         if (!ok || stem.trimmed().isEmpty())
                             return;
                         result.action = Action::ToPublications;
                         result.folder = folder;
                         result.stem = stem.trimmed();
                         dialog->accept();
                     });
    QObject::connect(toLabels, &QPushButton::clicked, dialog.data(),
                     [dialog = dialog.data(), &result] {
                         QScopedPointer<QDialog> ask(
                             makeDialog(dialog, QStringLiteral("Merge to Labels")));
                         auto *box = new QVBoxLayout(ask.data());
                         auto *form = new QFormLayout;
                         auto *across = new QSpinBox(ask.data());
                         across->setObjectName(QStringLiteral("labels-across"));
                         across->setRange(1, 20);
                         across->setValue(3);
                         auto *down = new QSpinBox(ask.data());
                         down->setObjectName(QStringLiteral("labels-down"));
                         down->setRange(1, 40);
                         down->setValue(8);
                         auto *gapX = new QDoubleSpinBox(ask.data());
                         gapX->setObjectName(QStringLiteral("labels-gap-x"));
                         gapX->setRange(0, 72);
                         gapX->setSuffix(QStringLiteral(" pt"));
                         auto *gapY = new QDoubleSpinBox(ask.data());
                         gapY->setObjectName(QStringLiteral("labels-gap-y"));
                         gapY->setRange(0, 72);
                         gapY->setSuffix(QStringLiteral(" pt"));
                         form->addRow(QStringLiteral("Across"), across);
                         form->addRow(QStringLiteral("Down"), down);
                         form->addRow(QStringLiteral("Gap across"), gapX);
                         form->addRow(QStringLiteral("Gap down"), gapY);
                         box->addLayout(form);
                         box->addWidget(makeButtons(ask.data(),
                                                    QDialogButtonBox::Ok
                                                        | QDialogButtonBox::Cancel,
                                                    QStringLiteral("Merge")));
                         if (ask->exec() != QDialog::Accepted)
                             return;
                         result.action = Action::ToLabels;
                         result.options.target = Doc::Publication::MergeTarget::Labels;
                         result.options.across = across->value();
                         result.options.down = down->value();
                         result.options.gapX = gapX->value();
                         result.options.gapY = gapY->value();
                         dialog->accept();
                     });

    const int code = dialog->exec();
    // The merge list is a property of the publication, so it is saved whether
    // the dialog was closed or a merge was asked for — the records a person
    // ticked are not thrown away by pressing Close.
    if (data.toJson() != publication->mergeData().toJson()) {
        undo->begin();
        publication->setMergeData(data);
        undo->commit(QStringLiteral("Merge List"));
        undo->breakMerge();
    }
    if (code != QDialog::Accepted)
        result.action = Action::None;
    return result;
}

bool createMergeList(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return false;
    QString error;
    const Content::MergeData data = chooseSource(parent, &error);
    if (data.isEmpty()) {
        if (!error.isEmpty())
            QMessageBox::warning(parent, QStringLiteral("Create Merge List"), error);
        return false;
    }
    undo->begin();
    publication->setMergeData(data);
    undo->commit(QStringLiteral("Create Merge List"));
    undo->breakMerge();
    QMessageBox::information(
        parent, QStringLiteral("Create Merge List"),
        QStringLiteral("%1 records of %2 fields are ready to merge.")
            .arg(data.recordCount())
            .arg(data.fieldCount()));
    return true;
}

bool mergeField(QWidget *parent, const Doc::Publication *publication, QString *field,
                FieldKind *kind)
{
    if (!publication || !field || !kind)
        return false;
    const QStringList available = publication->mergeData().includedFields();
    if (available.isEmpty()) {
        QMessageBox::information(
            parent, QStringLiteral("Merge Field"),
            QStringLiteral("There is no merge list yet. Choose a data source with "
                           "Tools ▸ Mail and Photo Merge first."));
        return false;
    }

    QScopedPointer<QDialog> dialog(makeDialog(parent, QStringLiteral("Merge Field")));
    auto *layout = new QVBoxLayout(dialog.data());
    auto *form = new QFormLayout;
    auto *which = new QComboBox(dialog.data());
    which->setObjectName(QStringLiteral("merge-field-name"));
    which->addItems(available);
    auto *kindBox = new QComboBox(dialog.data());
    kindBox->setObjectName(QStringLiteral("merge-field-kind"));
    kindBox->addItem(QStringLiteral("Text in the page"), int(FieldKind::Text));
    kindBox->addItem(QStringLiteral("A picture, named by the field"),
                     int(FieldKind::Picture));
    kindBox->addItem(QStringLiteral("A QR code of the field"), int(FieldKind::QrCode));
    form->addRow(QStringLiteral("Field"), which);
    form->addRow(QStringLiteral("Insert as"), kindBox);
    layout->addLayout(form);
    layout->addWidget(makeButtons(dialog.data(),
                                  QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                  QStringLiteral("Insert")));
    if (dialog->exec() != QDialog::Accepted)
        return false;
    *field = which->currentText();
    *kind = FieldKind(kindBox->currentData().toInt());
    return true;
}

} // namespace MergeDialogs

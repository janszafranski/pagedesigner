#include "ContentPanels.h"

#include "CanvasView.h"
#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "PanelCensus.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

const QLatin1String kChartData("chart-data");
const QLatin1String kCharts("charts");

int padding()
{
    return Tokens::px(QStringLiteral("space-4"), 8);
}

/** The id is left off: every caller below hands the button to
 *  `PanelCensus::wire`, which names it from §11.3's own label. */
QToolButton *panelButton(QWidget *parent, const QString &label, const QString &icon)
{
    auto *button = new QToolButton(parent);
    button->setText(label);
    Hints::seat(button, label, Hints::tipFor(label));
    const QIcon loaded = Icons::icon(icon);
    if (!loaded.isNull()) {
        button->setIcon(loaded);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    }
    return button;
}

} // namespace

// ----------------------------------------------------------- Chart Data ---

ChartDataPanel::ChartDataPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:chart-data"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(padding(), padding(), padding(), padding());
    layout->setSpacing(padding() / 2);

    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("Chart"), this));
    m_chart = new QComboBox(this);
    top->addWidget(m_chart, 1);
    top->addWidget(new QLabel(QStringLiteral("Source"), this));
    m_source = new QComboBox(this);
    top->addWidget(m_source, 1);
    layout->addLayout(top);

    m_sheet = new QTableWidget(this);
    // §1.2's `sheet`: 20px rows, a 64px default column, 20px headers.
    m_sheet->verticalHeader()->setDefaultSectionSize(20);
    m_sheet->horizontalHeader()->setDefaultSectionSize(64);
    m_sheet->horizontalHeader()->setFixedHeight(20);
    layout->addWidget(m_sheet, 1);

    auto *bottom = new QHBoxLayout;
    m_insertRow = panelButton(this, QStringLiteral("Insert Row"),
                              QStringLiteral("tbl-row-below"));
    m_insertColumn = panelButton(this, QStringLiteral("Insert Column"),
                                 QStringLiteral("tbl-col-right"));
    m_deleteRow = panelButton(this, QStringLiteral("Delete Row"),
                              QStringLiteral("tbl-delete-rows"));
    m_deleteColumn = panelButton(this, QStringLiteral("Delete Column"),
                                 QStringLiteral("tbl-delete-columns"));
    bottom->addWidget(m_insertRow);
    bottom->addWidget(m_insertColumn);
    bottom->addWidget(m_deleteRow);
    bottom->addWidget(m_deleteColumn);
    bottom->addSpacing(padding());
    bottom->addWidget(new QLabel(QStringLiteral("Series in"), this));
    m_seriesRows = panelButton(this, QStringLiteral("Rows"), QStringLiteral("cht-rows"));
    m_seriesRows->setCheckable(true);
    m_seriesColumns = panelButton(this, QStringLiteral("Columns"),
                                  QStringLiteral("cht-columns"));
    m_seriesColumns->setCheckable(true);
    bottom->addWidget(m_seriesRows);
    bottom->addWidget(m_seriesColumns);
    bottom->addStretch(1);
    m_formula = new QLabel(this);
    m_formula->setObjectName(QStringLiteral("chart-data-formula"));
    bottom->addWidget(m_formula);
    layout->addLayout(bottom);

    PanelCensus::wire(m_sheet, kChartData, QStringLiteral("Data"),
                      &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (m_filling || !item)
            return;
        setCell(item->row(), item->column(), item->text());
    });
    PanelCensus::wire(m_chart, kChartData, QStringLiteral("Chart"),
                      &QComboBox::currentIndexChanged, this, [this] {
        if (m_filling)
            return;
        m_chartId = m_chart->currentData().toString();
        if (m_canvas)
            m_canvas->setChartDataTarget(m_chartId);
        refresh();
    });
    PanelCensus::wire(m_source, kChartData, QStringLiteral("Source"),
                      &QComboBox::currentIndexChanged, this, [this] {
        if (m_filling || m_chartId.isEmpty() || !m_publication)
            return;
        const QString table = m_source->currentData().toString();
        const Content::Chart *chart = m_publication->chartOf(m_chartId);
        if (!chart || chart->sourceTable == table)
            return;
        Content::Chart changed = *chart;
        changed.sourceTable = table;
        if (table.isEmpty() && changed.data.isEmpty())
            changed.data = Content::Chart::placeholder().data;
        m_undo->begin();
        m_publication->setChart(m_chartId, changed);
        m_undo->commit(QStringLiteral("Chart Source"));
        m_undo->breakMerge();
        refresh();
    });

    const auto reshape = [this](int rows, int columns) {
        if (m_chartId.isEmpty() || isReadOnly() || !m_publication)
            return;
        const Content::Chart *chart = m_publication->chartOf(m_chartId);
        if (!chart)
            return;
        QVector<QStringList> grid = chart->data;
        const int width = grid.isEmpty() ? 1 : grid.first().size();
        if (rows > 0) {
            grid.append(QStringList());
            while (grid.last().size() < width)
                grid.last().append(QString());
        } else if (rows < 0 && grid.size() > 1) {
            grid.removeLast();
        }
        if (columns > 0) {
            for (QStringList &row : grid)
                row.append(QString());
        } else if (columns < 0 && width > 1) {
            for (QStringList &row : grid)
                if (!row.isEmpty())
                    row.removeLast();
        }
        commit(grid, QStringLiteral("Chart Data"));
    };
    PanelCensus::wire(m_insertRow, kChartData, QStringLiteral("Insert Row"),
                      &QToolButton::clicked, this, [reshape] { reshape(1, 0); });
    PanelCensus::wire(m_deleteRow, kChartData, QStringLiteral("Delete Row"),
                      &QToolButton::clicked, this, [reshape] { reshape(-1, 0); });
    PanelCensus::wire(m_insertColumn, kChartData, QStringLiteral("Insert Column"),
                      &QToolButton::clicked, this, [reshape] { reshape(0, 1); });
    PanelCensus::wire(m_deleteColumn, kChartData, QStringLiteral("Delete Column"),
                      &QToolButton::clicked, this, [reshape] { reshape(0, -1); });

    const auto seriesIn = [this](bool rows) {
        if (m_chartId.isEmpty() || !m_publication)
            return;
        const Content::Chart *chart = m_publication->chartOf(m_chartId);
        if (!chart || chart->seriesInRows == rows)
            return;
        Content::Chart changed = *chart;
        changed.seriesInRows = rows;
        m_undo->begin();
        m_publication->setChart(m_chartId, changed);
        m_undo->commit(QStringLiteral("Series In"));
        m_undo->breakMerge();
        refresh();
    };
    // §11.3 counts Series In as one segmented control and the panel builds it as
    // two exclusive buttons, so each is a part and both must be claimed.
    PanelCensus::wire(m_seriesRows, kChartData,
                      PanelCensus::part(QStringLiteral("Series In"), QStringLiteral("Rows")),
                      &QToolButton::clicked, this, [seriesIn] { seriesIn(true); });
    PanelCensus::wire(m_seriesColumns, kChartData,
                      PanelCensus::part(QStringLiteral("Series In"),
                                        QStringLiteral("Columns")),
                      &QToolButton::clicked, this, [seriesIn] { seriesIn(false); });
}

void ChartDataPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        disconnect(m_publication, nullptr, this, nullptr);
    m_publication = publication;
    m_undo = undo;
    if (m_publication)
        connect(m_publication, &Doc::Publication::changed, this, &ChartDataPanel::refresh);
    refresh();
}

void ChartDataPanel::setCanvas(CanvasView *canvas)
{
    m_canvas = canvas;
    if (m_canvas)
        connect(m_canvas, &CanvasView::selectionChanged, this, &ChartDataPanel::refresh);
}

bool ChartDataPanel::isReadOnly() const
{
    const Content::Chart *chart = m_publication ? m_publication->chartOf(m_chartId) : nullptr;
    return !chart || !chart->sourceTable.isEmpty();
}

int ChartDataPanel::rowCount() const
{
    return m_sheet->rowCount();
}

int ChartDataPanel::columnCount() const
{
    return m_sheet->columnCount();
}

bool ChartDataPanel::commit(const QVector<QStringList> &grid, const QString &name)
{
    if (m_chartId.isEmpty() || !m_publication || !m_undo)
        return false;
    const Content::Chart *chart = m_publication->chartOf(m_chartId);
    if (!chart)
        return false;
    Content::Chart changed = *chart;
    changed.data = grid;
    m_undo->begin();
    if (!m_publication->setChart(m_chartId, changed)) {
        m_undo->abandon();
        return false;
    }
    // Coalesced on the chart, so typing a row of figures is one undo entry.
    m_undo->commit(name, QStringLiteral("chart-data:") + m_chartId);
    refresh();
    return true;
}

bool ChartDataPanel::setCell(int row, int column, const QString &text)
{
    if (m_chartId.isEmpty() || isReadOnly() || !m_publication)
        return false;
    const Content::Chart *chart = m_publication->chartOf(m_chartId);
    if (!chart)
        return false;
    QVector<QStringList> grid = chart->data;
    while (grid.size() <= row)
        grid.append(QStringList());
    QStringList &line = grid[row];
    while (line.size() <= column)
        line.append(QString());
    line[column] = text;
    // Every row the same width: a ragged grid would make the series' lengths
    // depend on which row they came from.
    int width = 0;
    for (const QStringList &one : grid)
        width = qMax(width, int(one.size()));
    for (QStringList &one : grid)
        while (one.size() < width)
            one.append(QString());
    return commit(grid, QStringLiteral("Chart Data"));
}

void ChartDataPanel::refresh()
{
    m_filling = true;

    // Which chart: the selection wins, and the drop-down remembers the last
    // one when nothing is selected — `X9` p. 72's "off-page" working.
    const QString selected = m_canvas ? m_canvas->chartTarget() : QString();
    if (!selected.isEmpty())
        m_chartId = selected;
    m_chart->clear();
    if (m_publication) {
        for (const Doc::Page &page : m_publication->pages()) {
            for (const Doc::PageObject &object : page.objects) {
                if (object.type != Doc::ObjectType::Chart)
                    continue;
                m_chart->addItem(object.name.isEmpty()
                                     ? QStringLiteral("%1 chart")
                                           .arg(Content::chartTypeName(object.chart.type))
                                     : object.name,
                                 object.id);
            }
        }
    }
    if (m_chart->count() == 0)
        m_chartId.clear();
    else if (m_chart->findData(m_chartId) < 0)
        m_chartId = m_chart->itemData(0).toString();
    m_chart->setCurrentIndex(qMax(0, m_chart->findData(m_chartId)));

    const Content::Chart *chart = m_publication ? m_publication->chartOf(m_chartId) : nullptr;

    m_source->clear();
    m_source->addItem(QStringLiteral("The chart's own data"), QString());
    if (m_publication)
        for (const QPair<QString, QString> &table : m_publication->tableObjects())
            m_source->addItem(table.second, table.first);
    m_source->setCurrentIndex(
        qMax(0, m_source->findData(chart ? chart->sourceTable : QString())));

    const QVector<QStringList> grid = chart
        ? chart->grid(m_publication->tableOf(chart->sourceTable))
        : QVector<QStringList>();
    m_sheet->clear();
    m_sheet->setRowCount(grid.size());
    int width = 0;
    for (const QStringList &row : grid)
        width = qMax(width, int(row.size()));
    m_sheet->setColumnCount(width);
    QStringList headers;
    for (int c = 0; c < width; ++c)
        headers.append(Formula::columnName(c));
    m_sheet->setHorizontalHeaderLabels(headers);
    for (int r = 0; r < grid.size(); ++r) {
        for (int c = 0; c < width; ++c) {
            auto *item = new QTableWidgetItem(grid.at(r).value(c));
            if (isReadOnly())
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            m_sheet->setItem(r, c, item);
        }
    }

    const bool live = chart != nullptr;
    const bool editable = live && !isReadOnly();
    m_sheet->setEnabled(live);
    m_source->setEnabled(live);
    m_insertRow->setEnabled(editable);
    m_insertColumn->setEnabled(editable);
    m_deleteRow->setEnabled(editable);
    m_deleteColumn->setEnabled(editable);
    m_seriesRows->setEnabled(live);
    m_seriesColumns->setEnabled(live);
    m_seriesRows->setChecked(live && chart->seriesInRows);
    m_seriesColumns->setChecked(live && !chart->seriesInRows);
    m_formula->setText(!live
                           ? QStringLiteral("No chart")
                           : (isReadOnly()
                                  ? QStringLiteral("Read from a table on the page")
                                  : QStringLiteral("%1 series")
                                        .arg(m_publication->chartSeries(m_chartId).size())));
    m_filling = false;
}

// --------------------------------------------------------------- Charts ---

ChartsPanel::ChartsPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:charts"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(padding(), padding(), padding(), padding());
    layout->setSpacing(padding() / 2);

    // `X9` p. 73: "The tab offers three buttons called Chart, Axes, and
    // Series." Three buttons that swap the body, and nothing else.
    auto *row = new QHBoxLayout;
    m_sections = new QButtonGroup(this);
    m_sections->setExclusive(true);
    const QStringList names = {QStringLiteral("Chart"), QStringLiteral("Axes"),
                               QStringLiteral("Series")};
    for (int i = 0; i < names.size(); ++i) {
        auto *button = new QToolButton(this);
        button->setText(names.at(i));
        button->setCheckable(true);
        // Each button is wired for itself rather than the group being wired
        // once: a claim is only honest as the by-product of a connection, and a
        // connection on the group is not one the individual button can show.
        // The group still owns exclusivity, and `setSection` still checks
        // through it.
        PanelCensus::wire(button, kCharts,
                          PanelCensus::part(QStringLiteral("Section"), names.at(i)),
                          &QToolButton::clicked, this, [this, i] { setSection(i); });
        m_sections->addButton(button, i);
        row->addWidget(button);
    }
    row->addStretch(1);
    layout->addLayout(row);

    m_body = new QStackedWidget(this);
    layout->addWidget(m_body, 1);

    // --- the Chart body ---
    {
        auto *page = new QWidget(m_body);
        auto *form = new QFormLayout(page);
        m_type = new QComboBox(page);
        for (int i = 0; i <= int(Content::ChartType::Mixed); ++i)
            m_type->addItem(Content::chartTypeName(Content::ChartType(i)), i);
        m_title = new QLineEdit(page);
        m_legend = new QComboBox(page);
        for (int i = 0; i <= int(Content::LegendPosition::Right); ++i)
            m_legend->addItem(Content::legendPositionName(Content::LegendPosition(i)), i);
        m_dataLabels = new QCheckBox(QStringLiteral("Data labels"), page);
        m_gridlines = new QCheckBox(QStringLiteral("Gridlines"), page);
        m_axisTitles = new QCheckBox(QStringLiteral("Axis titles"), page);
        form->addRow(QStringLiteral("Type"), m_type);
        form->addRow(QStringLiteral("Title"), m_title);
        form->addRow(QStringLiteral("Legend"), m_legend);
        form->addRow(QString(), m_dataLabels);
        form->addRow(QString(), m_gridlines);
        form->addRow(QString(), m_axisTitles);
        m_body->addWidget(page);
    }

    // --- the Axes body ---
    {
        auto *page = new QWidget(m_body);
        auto *form = new QFormLayout(page);
        m_axis = new QComboBox(page);
        m_axis->addItem(QStringLiteral("Value axis"), 0);
        m_axis->addItem(QStringLiteral("Category axis"), 1);
        m_axis->addItem(QStringLiteral("Second value axis"), 2);
        m_axisTitle = new QLineEdit(page);
        m_automatic = new QCheckBox(QStringLiteral("Work the range out"), page);
        const auto spin = [page] {
            auto *box = new QDoubleSpinBox(page);
            box->setRange(-1e9, 1e9);
            box->setDecimals(3);
            return box;
        };
        m_minimum = spin();
        m_maximum = spin();
        m_interval = spin();
        m_labels = new QCheckBox(QStringLiteral("Labels"), page);
        m_tickMarks = new QCheckBox(QStringLiteral("Tick marks"), page);
        form->addRow(QStringLiteral("Axis"), m_axis);
        form->addRow(QStringLiteral("Title"), m_axisTitle);
        form->addRow(QString(), m_automatic);
        form->addRow(QStringLiteral("Minimum"), m_minimum);
        form->addRow(QStringLiteral("Maximum"), m_maximum);
        form->addRow(QStringLiteral("Interval"), m_interval);
        form->addRow(QString(), m_labels);
        form->addRow(QString(), m_tickMarks);
        m_body->addWidget(page);
    }

    // --- the Series body ---
    {
        auto *page = new QWidget(m_body);
        auto *box = new QVBoxLayout(page);
        m_series = new QTreeWidget(page);
        Hints::seat(m_series, QStringLiteral("Series Body"),
                    Hints::tipFor(QStringLiteral("Series Body")));
        m_series->setColumnCount(2);
        m_series->setHeaderLabels({QStringLiteral("Series"), QStringLiteral("Type")});
        m_series->setRootIsDecorated(false);
        box->addWidget(m_series, 1);
        auto *form = new QFormLayout;
        m_seriesName = new QLineEdit(page);
        m_seriesType = new QComboBox(page);
        for (int i = 0; i <= int(Content::ChartType::Mixed); ++i)
            m_seriesType->addItem(Content::chartTypeName(Content::ChartType(i)), i);
        m_seriesColour = new QToolButton(page);
        m_seriesColour->setFixedSize(26, 22);
        m_seriesVisible = new QCheckBox(QStringLiteral("Plotted"), page);
        form->addRow(QStringLiteral("Name"), m_seriesName);
        form->addRow(QStringLiteral("Type"), m_seriesType);
        form->addRow(QStringLiteral("Colour"), m_seriesColour);
        form->addRow(QString(), m_seriesVisible);
        box->addLayout(form);
        auto *order = new QHBoxLayout;
        m_seriesUp = panelButton(page, QStringLiteral("Plot Earlier"),
                                 QStringLiteral("arr-forward"));
        m_seriesDown = panelButton(page, QStringLiteral("Plot Later"),
                                   QStringLiteral("arr-backward"));
        order->addWidget(m_seriesUp);
        order->addWidget(m_seriesDown);
        order->addStretch(1);
        box->addLayout(order);
        m_body->addWidget(page);
    }

    m_sections->button(0)->setChecked(true);

    // §11.3 counts the Chart body as one control and the page builds six, so
    // each names itself a part of it and all six have to be claimed.
    const auto chartPart = [](const QString &within) {
        return PanelCensus::part(QStringLiteral("Chart Body"), within);
    };
    PanelCensus::wire(m_type, kCharts, chartPart(QStringLiteral("Type")),
                      &QComboBox::currentIndexChanged, this, [this] {
        if (m_filling)
            return;
        const auto type = Content::ChartType(m_type->currentData().toInt());
        // `X9` p. 72: swapping the type keeps the data, which is true by
        // construction — the type is one field and the data is another.
        edit([type](Content::Chart &chart) { chart.type = type; },
             QStringLiteral("Chart Type"));
    });
    PanelCensus::wire(m_title, kCharts, chartPart(QStringLiteral("Title")),
                      &QLineEdit::editingFinished, this, [this] {
        if (m_filling)
            return;
        const QString title = m_title->text();
        edit([&title](Content::Chart &chart) { chart.title = title; },
             QStringLiteral("Chart Title"));
    });
    PanelCensus::wire(m_legend, kCharts, chartPart(QStringLiteral("Legend")),
                      &QComboBox::currentIndexChanged, this, [this] {
        if (m_filling)
            return;
        const auto where = Content::LegendPosition(m_legend->currentData().toInt());
        edit([where](Content::Chart &chart) { chart.legend = where; },
             QStringLiteral("Chart Legend"));
    });
    // @a name is both the part's name under Chart Body and the undo step's —
    // they are the same words for the same thing, and a part name is ours to
    // choose because §11.3 names only the compound.
    const auto toggle = [this, chartPart](QCheckBox *box, bool Content::Chart::*field,
                                          const QString &name) {
        PanelCensus::wire(box, kCharts, chartPart(name), &QCheckBox::toggled, this,
                          [this, field, name](bool on) {
            if (m_filling)
                return;
            edit([field, on](Content::Chart &chart) { (chart.*field) = on; }, name);
        });
    };
    toggle(m_dataLabels, &Content::Chart::dataLabels, QStringLiteral("Data Labels"));
    toggle(m_gridlines, &Content::Chart::gridlines, QStringLiteral("Gridlines"));
    toggle(m_axisTitles, &Content::Chart::axisTitles, QStringLiteral("Axis Titles"));

    const auto axisPart = [](const QString &within) {
        return PanelCensus::part(QStringLiteral("Axes Body"), within);
    };
    PanelCensus::wire(m_axis, kCharts, axisPart(QStringLiteral("Axis")),
                      &QComboBox::currentIndexChanged, this, &ChartsPanel::refresh);
    const auto axisOf = [](Content::Chart &chart, int which) -> Content::Axis & {
        if (which == 1)
            return chart.categoryAxis;
        if (which == 2)
            return chart.secondaryAxis;
        return chart.valueAxis;
    };
    PanelCensus::wire(m_axisTitle, kCharts, axisPart(QStringLiteral("Title")),
                      &QLineEdit::editingFinished, this, [this, axisOf] {
        if (m_filling)
            return;
        const int which = m_axis->currentData().toInt();
        const QString title = m_axisTitle->text();
        edit([axisOf, which, &title](Content::Chart &chart) {
            axisOf(chart, which).title = title;
        }, QStringLiteral("Axis Title"));
    });
    PanelCensus::wire(m_automatic, kCharts, axisPart(QStringLiteral("Work the Range Out")),
                      &QCheckBox::toggled, this, [this, axisOf](bool on) {
        if (m_filling)
            return;
        const int which = m_axis->currentData().toInt();
        edit([axisOf, which, on](Content::Chart &chart) {
            axisOf(chart, which).automatic = on;
        }, QStringLiteral("Axis Range"));
    });
    const auto axisNumber = [this, axisOf, axisPart](QDoubleSpinBox *box,
                                                     double Content::Axis::*field,
                                                     const QString &name,
                                                     const QString &within) {
        PanelCensus::wire(box, kCharts, axisPart(within), &QDoubleSpinBox::editingFinished,
                          this, [this, axisOf, box, field, name] {
            if (m_filling)
                return;
            const int which = m_axis->currentData().toInt();
            const double value = box->value();
            edit([axisOf, which, field, value](Content::Chart &chart) {
                (axisOf(chart, which).*field) = value;
            }, name);
        });
    };
    axisNumber(m_minimum, &Content::Axis::minimum, QStringLiteral("Axis Minimum"),
               QStringLiteral("Minimum"));
    axisNumber(m_maximum, &Content::Axis::maximum, QStringLiteral("Axis Maximum"),
               QStringLiteral("Maximum"));
    axisNumber(m_interval, &Content::Axis::interval, QStringLiteral("Axis Interval"),
               QStringLiteral("Interval"));
    const auto axisToggle = [this, axisOf, axisPart](QCheckBox *box,
                                                     bool Content::Axis::*field,
                                                     const QString &name,
                                                     const QString &within) {
        PanelCensus::wire(box, kCharts, axisPart(within), &QCheckBox::toggled, this,
                          [this, axisOf, field, name](bool on) {
            if (m_filling)
                return;
            const int which = m_axis->currentData().toInt();
            edit([axisOf, which, field, on](Content::Chart &chart) {
                (axisOf(chart, which).*field) = on;
            }, name);
        });
    };
    axisToggle(m_labels, &Content::Axis::labels, QStringLiteral("Axis Labels"),
               QStringLiteral("Labels"));
    axisToggle(m_tickMarks, &Content::Axis::tickMarks, QStringLiteral("Tick Marks"),
               QStringLiteral("Tick Marks"));

    // Picking a different series shows that series' settings. The guard is not
    // optional: refresh() rebuilds this very list, so without it clear() and
    // setCurrentItem() re-enter refresh() and the recursion runs the stack out.
    const auto seriesPart = [](const QString &within) {
        return PanelCensus::part(QStringLiteral("Series Body"), within);
    };
    PanelCensus::wire(m_series, kCharts, seriesPart(QStringLiteral("Series")),
                      &QTreeWidget::currentItemChanged, this, [this] {
        if (m_filling)
            return;
        refresh();
    });

    /** The per-series overrides, each applied to the override for the series
     *  the list has selected — made when there is not one yet, which is what
     *  makes "the panel has said nothing about this series" a real state. */
    const auto withOverride =
        [this](const std::function<void(Content::SeriesOverride &)> &change,
               const QString &name) {
            if (!m_series->currentItem())
                return;
            const int index = m_series->currentItem()->data(0, Qt::UserRole).toInt();
            edit([index, &change](Content::Chart &chart) {
                for (Content::SeriesOverride &existing : chart.overrides) {
                    if (existing.index == index) {
                        change(existing);
                        return;
                    }
                }
                Content::SeriesOverride added;
                added.index = index;
                change(added);
                chart.overrides.append(added);
            }, name);
        };
    PanelCensus::wire(m_seriesName, kCharts, seriesPart(QStringLiteral("Name")),
                      &QLineEdit::editingFinished, this, [this, withOverride] {
        if (m_filling)
            return;
        const QString name = m_seriesName->text();
        withOverride([&name](Content::SeriesOverride &o) { o.name = name; },
                     QStringLiteral("Series Name"));
    });
    PanelCensus::wire(m_seriesType, kCharts, seriesPart(QStringLiteral("Type")),
                      &QComboBox::currentIndexChanged, this, [this, withOverride] {
        if (m_filling)
            return;
        const auto type = Content::ChartType(m_seriesType->currentData().toInt());
        withOverride([type](Content::SeriesOverride &o) {
            o.hasType = true;
            o.type = type;
        }, QStringLiteral("Series Type"));
    });
    PanelCensus::wire(m_seriesVisible, kCharts, seriesPart(QStringLiteral("Plotted")),
                      &QCheckBox::toggled, this, [this, withOverride](bool on) {
        if (m_filling)
            return;
        withOverride([on](Content::SeriesOverride &o) { o.visible = on; },
                     QStringLiteral("Series Plotted"));
    });
    PanelCensus::wire(m_seriesColour, kCharts, seriesPart(QStringLiteral("Colour")),
                      &QToolButton::clicked, this, [this, withOverride] {
        const QColor chosen = QColorDialog::getColor(Qt::blue, this,
                                                     QStringLiteral("Series Colour"));
        if (!chosen.isValid())
            return;
        const Ink::Colour colour = Ink::Colour::fromQColor(chosen);
        withOverride([&colour](Content::SeriesOverride &o) { o.colour = colour; },
                     QStringLiteral("Series Colour"));
    });
    const auto reorder = [this, withOverride](int delta) {
        if (!m_series->currentItem())
            return;
        const int index = m_series->currentItem()->data(0, Qt::UserRole).toInt();
        const int order = qMax(0, index + delta);
        withOverride([order](Content::SeriesOverride &o) { o.order = order; },
                     QStringLiteral("Plot Order"));
    };
    PanelCensus::wire(m_seriesUp, kCharts, seriesPart(QStringLiteral("Plot Earlier")),
                      &QToolButton::clicked, this, [reorder] { reorder(-1); });
    PanelCensus::wire(m_seriesDown, kCharts, seriesPart(QStringLiteral("Plot Later")),
                      &QToolButton::clicked, this, [reorder] { reorder(1); });
}

void ChartsPanel::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        disconnect(m_publication, nullptr, this, nullptr);
    m_publication = publication;
    m_undo = undo;
    if (m_publication)
        connect(m_publication, &Doc::Publication::changed, this, &ChartsPanel::refresh);
    refresh();
}

void ChartsPanel::setCanvas(CanvasView *canvas)
{
    m_canvas = canvas;
    if (m_canvas)
        connect(m_canvas, &CanvasView::selectionChanged, this, &ChartsPanel::refresh);
}

int ChartsPanel::section() const
{
    return m_body->currentIndex();
}

void ChartsPanel::setSection(int index)
{
    m_body->setCurrentIndex(qBound(0, index, m_body->count() - 1));
    if (QAbstractButton *button = m_sections->button(m_body->currentIndex()))
        button->setChecked(true);
}

bool ChartsPanel::edit(const std::function<void(Content::Chart &)> &change,
                       const QString &name)
{
    if (m_chartId.isEmpty() || !m_publication || !m_undo)
        return false;
    const Content::Chart *current = m_publication->chartOf(m_chartId);
    if (!current)
        return false;
    Content::Chart chart = *current;
    change(chart);
    m_undo->begin();
    if (!m_publication->setChart(m_chartId, chart)) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    refresh();
    return true;
}

void ChartsPanel::refresh()
{
    m_filling = true;
    m_chartId = m_canvas ? m_canvas->chartDataTarget() : QString();
    const Content::Chart *chart = m_publication ? m_publication->chartOf(m_chartId) : nullptr;
    const bool live = chart != nullptr;
    m_body->setEnabled(live);

    if (live) {
        m_type->setCurrentIndex(qMax(0, m_type->findData(int(chart->type))));
        m_title->setText(chart->title);
        m_legend->setCurrentIndex(qMax(0, m_legend->findData(int(chart->legend))));
        m_dataLabels->setChecked(chart->dataLabels);
        m_gridlines->setChecked(chart->gridlines);
        m_axisTitles->setChecked(chart->axisTitles);

        const int which = m_axis->currentData().toInt();
        const Content::Axis &axis = which == 1 ? chart->categoryAxis
                                               : (which == 2 ? chart->secondaryAxis
                                                             : chart->valueAxis);
        m_axisTitle->setText(axis.title);
        m_automatic->setChecked(axis.automatic);
        m_minimum->setValue(axis.minimum);
        m_maximum->setValue(axis.maximum);
        m_interval->setValue(axis.interval);
        m_labels->setChecked(axis.labels);
        m_tickMarks->setChecked(axis.tickMarks);
        m_minimum->setEnabled(!axis.automatic);
        m_maximum->setEnabled(!axis.automatic);

        const int chosen = m_series->currentItem()
            ? m_series->currentItem()->data(0, Qt::UserRole).toInt()
            : 0;
        m_series->clear();
        const QVector<Content::Series> series = m_publication->chartSeries(m_chartId);
        for (int i = 0; i < series.size(); ++i) {
            auto *item = new QTreeWidgetItem(m_series);
            item->setText(0, series.at(i).name);
            item->setText(1, Content::chartTypeName(series.at(i).type));
            item->setData(0, Qt::UserRole, i);
            QPixmap swatch(12, 12);
            swatch.fill(Ink::display(series.at(i).colour, m_publication->inkContext()));
            item->setIcon(0, QIcon(swatch));
            if (i == chosen)
                m_series->setCurrentItem(item);
        }
        if (!m_series->currentItem() && m_series->topLevelItemCount() > 0)
            m_series->setCurrentItem(m_series->topLevelItem(0));
        const int index = m_series->currentItem()
            ? m_series->currentItem()->data(0, Qt::UserRole).toInt()
            : -1;
        const bool haveSeries = index >= 0 && index < series.size();
        m_seriesName->setEnabled(haveSeries);
        m_seriesType->setEnabled(haveSeries);
        m_seriesColour->setEnabled(haveSeries);
        m_seriesVisible->setEnabled(haveSeries);
        m_seriesUp->setEnabled(haveSeries);
        m_seriesDown->setEnabled(haveSeries);
        if (haveSeries) {
            m_seriesName->setText(series.at(index).name);
            m_seriesType->setCurrentIndex(
                qMax(0, m_seriesType->findData(int(series.at(index).type))));
            m_seriesVisible->setChecked(series.at(index).visible);
            QPixmap swatch(20, 16);
            swatch.fill(Ink::display(series.at(index).colour, m_publication->inkContext()));
            m_seriesColour->setIcon(QIcon(swatch));
        }
    }
    m_filling = false;
}

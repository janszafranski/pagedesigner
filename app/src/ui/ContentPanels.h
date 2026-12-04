#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QWidget>

class CanvasView;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QTableWidget;
class QToolButton;
class QTreeWidget;

namespace Doc {
class UndoStack;
}

// The two bottom-dock panels §11.3 specifies for charts.
//
// `X9` p. 72 is the design brief for the first: "The tab lets you store and
// develop your chart data *off-page* without cluttering up your page design."
// So the Chart Data panel is a spreadsheet over the chart's own grid — or over
// the table it reads, when it reads one — and editing a cell changes the chart
// as the keystroke lands.
//
// `X9` p. 73 is the brief for the second: "The tab offers three buttons called
// Chart, Axes, and Series", and that is exactly the shape of the Charts panel.

/** Chart Data — §11.3's bottom-dock panel: the sheet, the source, the four row
 *  and column commands, the Series In segment, and which chart the data drive. */
class ChartDataPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ChartDataPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas);

    /** The chart the panel is showing, or empty. */
    QString chartId() const { return m_chartId; }
    /** How many rows and columns the sheet is showing — what the test reads. */
    int rowCount() const;
    int columnCount() const;
    /** Type into the sheet, as a person would. Public because the test drives
     *  the panel through it and because the panel's own cell editor goes
     *  through the same path. */
    bool setCell(int row, int column, const QString &text);

public Q_SLOTS:
    void refresh();

private:
    /** The grid the sheet is showing: the chart's own data, or the table it
     *  reads. A chart that reads a table is shown read-only, because the
     *  table is where those figures live and two editors onto one grid is one
     *  too many. */
    bool isReadOnly() const;
    /** Write the sheet back to the chart, as one undo entry named @a name. */
    bool commit(const QVector<QStringList> &grid, const QString &name);

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;
    QString m_chartId;

    QTableWidget *m_sheet = nullptr;
    QComboBox *m_source = nullptr;
    QComboBox *m_chart = nullptr;
    QToolButton *m_insertRow = nullptr;
    QToolButton *m_insertColumn = nullptr;
    QToolButton *m_deleteRow = nullptr;
    QToolButton *m_deleteColumn = nullptr;
    QToolButton *m_seriesRows = nullptr;
    QToolButton *m_seriesColumns = nullptr;
    QLabel *m_formula = nullptr;
    bool m_filling = false;
};

/** Charts — §11.3's other bottom-dock panel: three buttons that swap the
 *  body, exactly as `X9` p. 73 describes. */
class ChartsPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ChartsPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas);

    /** Which of the three sections is showing: 0 Chart, 1 Axes, 2 Series. */
    int section() const;
    void setSection(int index);
    QString chartId() const { return m_chartId; }

public Q_SLOTS:
    void refresh();

private:
    /** Change the selected chart as one undo entry. */
    bool edit(const std::function<void(Content::Chart &)> &change, const QString &name);

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;
    QString m_chartId;

    QButtonGroup *m_sections = nullptr;
    QStackedWidget *m_body = nullptr;

    // --- the Chart body ---
    QComboBox *m_type = nullptr;
    QLineEdit *m_title = nullptr;
    QComboBox *m_legend = nullptr;
    QCheckBox *m_dataLabels = nullptr;
    QCheckBox *m_gridlines = nullptr;
    QCheckBox *m_axisTitles = nullptr;

    // --- the Axes body ---
    QComboBox *m_axis = nullptr;
    QLineEdit *m_axisTitle = nullptr;
    QCheckBox *m_automatic = nullptr;
    QDoubleSpinBox *m_minimum = nullptr;
    QDoubleSpinBox *m_maximum = nullptr;
    QDoubleSpinBox *m_interval = nullptr;
    QCheckBox *m_labels = nullptr;
    QCheckBox *m_tickMarks = nullptr;

    // --- the Series body ---
    QTreeWidget *m_series = nullptr;
    QLineEdit *m_seriesName = nullptr;
    QComboBox *m_seriesType = nullptr;
    QToolButton *m_seriesColour = nullptr;
    QCheckBox *m_seriesVisible = nullptr;
    QToolButton *m_seriesUp = nullptr;
    QToolButton *m_seriesDown = nullptr;
    bool m_filling = false;
};

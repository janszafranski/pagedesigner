// tables, charts, calendars and merge (parity F)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// §9.13-§9.15: the content tools and their rows
class ContentToolRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theToolsRailOffersTheContentTools();
    void theContextToolbarSwapsToTheContentBars();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContentToolRow, "content/ContentToolRow", 1510, 2);

void ContentToolRow::theToolsRailOffersTheContentTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // §7.1 puts the six on two flyouts rather than six slots: Table carries
    // Chart and Calendar, Connector carries Elbow Connector and Connection
    // Point. Each is chosen the way a person chooses it.
    for (const QString &tool : {QStringLiteral("table"), QStringLiteral("chart"),
                                QStringLiteral("calendar"), QStringLiteral("connector"),
                                QStringLiteral("elbow-connector"),
                                QStringLiteral("connection-point")}) {
        chooseTool(&w, tool);
        QCOMPARE(w.canvas()->tool(), tool);
    }

    // The two flyouts' own slots are there, and both are live rather than
    // disabled with a phase note.
    QToolButton *table = railButton(&w, QStringLiteral("table"));
    QToolButton *connector = railButton(&w, QStringLiteral("connector"));
    QVERIFY(table && connector);
    QVERIFY(table->isEnabled());
    QVERIFY(connector->isEnabled());
    QVERIFY2(!table->toolTip().contains(QStringLiteral("P7")), qPrintable(table->toolTip()));

    // Which of §9.30's three kinds the Connector tool draws is the bar's Kind
    // control rather than the rail's, so it is settable and it sticks.
    w.canvas()->setConnectorKind(Content::ConnectorKind::Straight);
    QCOMPARE(w.canvas()->connectorKind(), Content::ConnectorKind::Straight);
    w.canvas()->setConnectorKind(Content::ConnectorKind::Elbow);
    QCOMPARE(w.canvas()->connectorKind(), Content::ConnectorKind::Elbow);
}

void ContentToolRow::theContextToolbarSwapsToTheContentBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const auto barTitle = [&w] {
        for (QToolBar *bar : w.findChildren<QToolBar *>())
            if (bar->objectName() == QLatin1String("contextToolbar"))
                return bar->windowTitle();
        return QString();
    };

    Doc::Publication *p = w.publication();
    const QString table = p->addTable(QRectF(40, 40, 300, 160), 4, 3);
    const QString chart = p->addChart(QRectF(40, 240, 240, 160));
    const QString calendar = p->addCalendar(QRectF(320, 240, 240, 200));
    QVERIFY(!table.isEmpty() && !chart.isEmpty() && !calendar.isEmpty());

    w.canvas()->setSelection({table});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Table"));

    w.canvas()->setSelection({chart});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Chart"));

    // A calendar is a table underneath, but §9.15 gives it its own bar — until
    // a cell is the sub-selection, when §8's rule hands the Table bar back.
    w.canvas()->setSelection({calendar});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Calendar"));
    w.canvas()->setCellSelection(2, 2);
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Table"));

    // A connector, and then the Connection Point tool — whose bar is the
    // tool's, because adding a point is a gesture rather than a property.
    Content::Connector joined;
    joined.kind = Content::ConnectorKind::Elbow;
    joined.startObject = table;
    joined.startPoint = 2;
    joined.endObject = chart;
    joined.endPoint = 0;
    const QString link = p->addConnector(joined);
    QVERIFY(!link.isEmpty());
    w.canvas()->setSelection({link});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Connector"));

    chooseTool(&w, QStringLiteral("connection-point"));
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Connection Point"));

    // And the five bars the specification gives this section are all there.
    for (const QString &row : {QStringLiteral("table"), QStringLiteral("chart"),
                               QStringLiteral("calendar"), QStringLiteral("connector"),
                               QStringLiteral("connection-point")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

// §9.13: the table, its cells and its grid
class TableRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aTableIsInsertedAndItsCellsCalculate();
    void theTableBarAndMenuReshapeTheGrid();
    void frameTextConvertsToATableAtTheDetectedDelimiter();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(TableRow, "content/TableRow", 1520, 3);

void TableRow::aTableIsInsertedAndItsCellsCalculate()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("insert.table")));

    // Insert ▸ Table, through its own dialog, as the user would.
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:Insert Table"));
        QVERIFY(dialog);
        auto *rows = dialog->findChild<QSpinBox *>(QStringLiteral("rows"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(rows && columns);
        rows->setValue(4);
        columns->setValue(3);
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("insert.table"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Insert Table never opened its dialog");

    const QString id = w.canvas()->tableTarget();
    QVERIFY2(!id.isEmpty(), "the new table should be the selection");
    const Content::Table *table = w.publication()->tableOf(id);
    QVERIFY(table);
    QCOMPARE(table->rows(), 4);
    QCOMPARE(table->columns(), 3);

    // Type figures into the grid and total them with a formula — §9.13's
    // spreadsheet, driven through the window's own edit path.
    w.canvas()->editTable([](Content::Table &t) {
        t.mutableCell(0, 0)->setText(QStringLiteral("Item"));
        t.mutableCell(0, 1)->setText(QStringLiteral("Qty"));
        t.mutableCell(1, 0)->setText(QStringLiteral("Chairs"));
        t.mutableCell(1, 1)->setText(QStringLiteral("12"));
        t.mutableCell(2, 0)->setText(QStringLiteral("Tables"));
        t.mutableCell(2, 1)->setText(QStringLiteral("30"));
        t.mutableCell(3, 0)->setText(QStringLiteral("Total"));
    }, QStringLiteral("Table Text"));
    QApplication::processEvents();

    // §9.13's Insert Function, over the cell at the foot of the Qty column.
    // The dialog suggests the range the cells above imply, which is what a
    // total nearly always wants, so accepting it as offered is the gesture.
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(3, 1);
    QApplication::processEvents();
    bool asked = false;
    QString suggested;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("dialog:Insert Function"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("function-list"));
        auto *range = dialog->findChild<QLineEdit *>(QStringLiteral("function-range"));
        QVERIFY(list && range);
        for (int row = 0; row < list->count(); ++row) {
            if (list->item(row)->text() == QLatin1String("SUM"))
                list->setCurrentRow(row);
        }
        QCOMPARE(list->currentItem()->text(), QStringLiteral("SUM"));
        suggested = range->text();
        asked = true;
        dialog->accept();
    });
    QVERIFY(w.isImplemented(QStringLiteral("table.insert-function")));
    w.action(QStringLiteral("table.insert-function"))->trigger();
    QApplication::processEvents();
    QVERIFY2(asked, "Insert Function never opened its dialog");
    // The suggestion runs from the first non-heading row down to the cell
    // above. This table carries no AutoFormat, so `headerRows` is 0 and the
    // range starts at B1 — SUM ignores the word in it either way.
    QCOMPARE(suggested, QStringLiteral("B1:B3"));

    // The formula is evaluated, and the cell shows the answer rather than the
    // formula — which is the whole point of a spreadsheet in a table.
    const Content::Table *done = w.publication()->tableOf(id);
    QVERIFY(done);
    QCOMPARE(done->cell(3, 1).formula, QStringLiteral("=SUM(B1:B3)"));
    QCOMPARE(done->displayText(3, 1), QStringLiteral("42"));

    // Table ▸ Recalculate is wired to the same thing.
    QVERIFY(w.isImplemented(QStringLiteral("table.recalculate")));
    w.action(QStringLiteral("table.recalculate"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->tableOf(id)->displayText(3, 1), QStringLiteral("42"));
}

void TableRow::theTableBarAndMenuReshapeTheGrid()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString id = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(1, 1);
    QApplication::processEvents();

    const auto rows = [&] { return p->tableOf(id)->rows(); };
    const auto columns = [&] { return p->tableOf(id)->columns(); };
    QCOMPARE(rows(), 4);
    QCOMPARE(columns(), 3);

    // The Table menu's insert and delete items, each acting on the cell
    // selection, each a named undo entry of its own.
    w.undoStack()->clear();
    w.action(QStringLiteral("table.insert.rows-below"))->trigger();
    QApplication::processEvents();
    QCOMPARE(rows(), 5);
    QCOMPARE(w.undoStack()->count(), 1);

    w.action(QStringLiteral("table.insert.columns-right"))->trigger();
    QApplication::processEvents();
    QCOMPARE(columns(), 4);

    w.action(QStringLiteral("table.delete.rows"))->trigger();
    QApplication::processEvents();
    QCOMPARE(rows(), 4);

    w.action(QStringLiteral("table.delete.columns"))->trigger();
    QApplication::processEvents();
    QCOMPARE(columns(), 3);

    // Undo walks the whole gesture back, which is the bar every operation in
    // this application is held to.
    while (w.undoStack()->canUndo())
        w.undoStack()->undo();
    QCOMPARE(rows(), 4);
    QCOMPARE(columns(), 3);

    // Select ▸ Row and ▸ Column widen the cell selection to the whole line,
    // and merging the selection covers the cells it gathered.
    w.canvas()->setSelection({id});
    w.canvas()->setCellSelection(1, 0);
    QApplication::processEvents();
    QVERIFY(w.canvas()->hasCellSelection());
    w.action(QStringLiteral("table.select.row"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->selectedCells().size(), 3);

    w.action(QStringLiteral("table.merge-cells"))->trigger();
    QApplication::processEvents();
    const Content::Cell &merged = p->tableOf(id)->cell(1, 0);
    QCOMPARE(merged.columnSpan, 3);

    w.action(QStringLiteral("table.autofit-to-contents"))->trigger();
    QApplication::processEvents();
    QVERIFY(p->tableOf(id) != nullptr);
}

void TableRow::frameTextConvertsToATableAtTheDetectedDelimiter()
{
    // Parity E and F's "Convert frame text to table by detected delimiter".
    // `P7` landed the conversion and the detection; what this drives is the
    // route a person takes — a frame of tab-separated lines selected, Table ▸
    // Convert Text to Table, and the dialog arriving with the delimiter the
    // text actually uses already chosen.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.isImplemented(QStringLiteral("table.convert-text-to-table")));
    QVERIFY(w.isImplemented(QStringLiteral("tools.convert-to.table")));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(60, 60, 400, 160));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        for (const QString &line : {QStringLiteral("Item\tQty\tPrice"),
                                    QStringLiteral("Pencil\t12\t1.20"),
                                    QStringLiteral("Pad\t4\t3.50")}) {
            Text::Paragraph paragraph;
            paragraph.text = line;
            paragraph.normalise();
            story.paragraphs.append(paragraph);
        }
        p->setStory(story);
    }
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    w.undoStack()->clear();

    Content::Delimiter offered = Content::Delimiter::Paragraph;
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog =
            w.findChild<QDialog *>(QStringLiteral("dialog:Convert Text to Table"));
        QVERIFY(dialog);
        auto *box = dialog->findChild<QComboBox *>(QStringLiteral("delimiter"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(box && columns);
        offered = Content::Delimiter(box->currentData().toInt());
        // Columns is for a paragraph-separated list only: every other
        // separator already says where a row ends.
        QVERIFY(!columns->isEnabled());
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("table.convert-text-to-table"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Convert Text to Table never opened its dialog");
    // Tab, detected from the text rather than defaulted to.
    QCOMPARE(offered, Content::Delimiter::Tab);

    const QStringList selection = w.canvas()->selection();
    QCOMPARE(selection.size(), 1);
    const Doc::PageObject *table = p->object(selection.first());
    QVERIFY(table);
    QCOMPARE(table->type, Doc::ObjectType::Table);
    QCOMPARE(table->table.rows(), 3);
    QCOMPARE(table->table.columns(), 3);
    QCOMPARE(table->table.cell(0, 1).text(), QStringLiteral("Qty"));
    QCOMPARE(table->table.cell(2, 2).text(), QStringLiteral("3.50"));
    // The frame it came from has gone, and it is one named undo entry.
    QVERIFY(!p->object(frame));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Convert Text to Table"));
    w.undoStack()->undo();
    QVERIFY(p->object(frame));
    QVERIFY(!p->object(selection.first()));

    // A list with no delimiter in it is a paragraph list, and then the column
    // count is the thing that matters — which is the other half of X9's
    // behaviour and the reason the field exists.
    w.undoStack()->redo();
    w.undoStack()->undo();
    const QString list = p->addTextFrame(QRectF(60, 300, 300, 120));
    {
        Text::Story story = *p->story(p->object(list)->storyId);
        story.paragraphs.clear();
        for (const QString &line : {QStringLiteral("North"), QStringLiteral("South"),
                                    QStringLiteral("East"), QStringLiteral("West")}) {
            Text::Paragraph paragraph;
            paragraph.text = line;
            paragraph.normalise();
            story.paragraphs.append(paragraph);
        }
        p->setStory(story);
    }
    w.canvas()->setSelection({list});
    QApplication::processEvents();

    bool second = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog =
            w.findChild<QDialog *>(QStringLiteral("dialog:Convert Text to Table"));
        QVERIFY(dialog);
        auto *box = dialog->findChild<QComboBox *>(QStringLiteral("delimiter"));
        auto *columns = dialog->findChild<QSpinBox *>(QStringLiteral("columns"));
        QVERIFY(box && columns);
        QCOMPARE(Content::Delimiter(box->currentData().toInt()), Content::Delimiter::Paragraph);
        QVERIFY(columns->isEnabled());
        columns->setValue(2);
        second = true;
        dialog->accept();
    });
    w.action(QStringLiteral("tools.convert-to.table"))->trigger();
    QApplication::processEvents();
    QVERIFY(second);
    const Doc::PageObject *grid = p->object(w.canvas()->selection().value(0));
    QVERIFY(grid);
    QCOMPARE(grid->table.rows(), 2);
    QCOMPARE(grid->table.columns(), 2);
    QCOMPARE(grid->table.cell(1, 0).text(), QStringLiteral("East"));
}

// §9.14: the chart panels
class ChartRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theChartPanelsDriveTheSelectedChart();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ChartRow, "content/ChartRow", 1530, 1);

void ChartRow::theChartPanelsDriveTheSelectedChart()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // §11.3's two panels live in the bottom dock, and `P7` builds them for
    // real rather than as disabled placeholders.
    auto *data = w.findChild<ChartDataPanel *>();
    auto *charts = w.findChild<ChartsPanel *>();
    QVERIFY2(data, "the Chart Data panel should be built");
    QVERIFY2(charts, "the Charts panel should be built");

    Doc::Publication *p = w.publication();
    const QString id = p->addChart(QRectF(60, 60, 320, 220));
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    QCOMPARE(data->chartId(), id);
    QCOMPARE(charts->chartId(), id);

    // `X9` p. 72's placeholder: three series of four values, so the sheet has
    // something to show the moment a chart is made.
    QVERIFY2(data->rowCount() > 0 && data->columnCount() > 0,
             "the Chart Data sheet should show the placeholder grid");

    // Typing into the sheet changes the chart as the keystroke lands.
    w.undoStack()->clear();
    QVERIFY(data->setCell(1, 1, QStringLiteral("91")));
    QApplication::processEvents();
    const Content::Chart *chart = p->chartOf(id);
    QVERIFY(chart);
    QVERIFY2(w.undoStack()->count() >= 1, "editing the sheet should be undoable");
    const QVector<QStringList> grid = chart->grid(nullptr);
    QVERIFY(grid.size() > 1 && grid.at(1).size() > 1);
    QCOMPARE(grid.at(1).at(1), QStringLiteral("91"));

    // `X9` p. 73's three buttons swap the body: Chart, Axes, Series.
    for (int section = 0; section < 3; ++section) {
        charts->setSection(section);
        QApplication::processEvents();
        QCOMPARE(charts->section(), section);
    }

    // And the chart's type can be changed from the panel's Chart body without
    // losing the figures, which is what swapping a chart type must mean.
    const QVector<QStringList> before = p->chartOf(id)->grid(nullptr);
    Content::Chart pie = *p->chartOf(id);
    pie.type = Content::ChartType::Pie;
    QVERIFY(p->setChart(id, pie));
    QApplication::processEvents();
    QCOMPARE(p->chartOf(id)->type, Content::ChartType::Pie);
    QCOMPARE(p->chartOf(id)->grid(nullptr), before);
}

// §9.15: the calendar and its events
class CalendarRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aCalendarAndItsEventsReachThePage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CalendarRow, "content/CalendarRow", 1540, 1);

void CalendarRow::aCalendarAndItsEventsReachThePage()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Content::CalendarSettings settings;
    settings.year = 2027;
    settings.month = 3;
    settings.weekNumbers = true;
    const QString id = p->addCalendar(QRectF(40, 40, 480, 360), settings);
    QVERIFY(!id.isEmpty());

    const Content::CalendarSettings *made = p->calendarOf(id);
    QVERIFY(made);
    QCOMPARE(made->resolvedYear(), 2027);
    QCOMPARE(made->resolvedMonth(), 3);

    // A calendar is a table underneath, so the month's days are in its cells.
    const Content::Table *grid = p->tableOf(id);
    QVERIFY(grid);
    QVERIFY2(grid->rows() > 1 && grid->columns() >= 7, "a month needs a week-wide grid");
    QString all;
    for (int r = 0; r < grid->rows(); ++r)
        for (int c = 0; c < grid->columns(); ++c)
            all += grid->displayText(r, c) + QLatin1Char(' ');
    // March 2027 has 31 days, and the 31st is in there.
    QVERIFY2(all.contains(QStringLiteral("31")), qPrintable(all.left(200)));

    // §9.15's event types are colour-coded, and an event on a day reaches that
    // day's cell. The three types a publication starts with are there.
    Content::EventStore events = p->events();
    QVERIFY2(events.types().size() >= 3, "Business, Personal and World");
    Content::Event party;
    party.date = QDate(2027, 3, 17);
    party.text = QStringLiteral("Spring social");
    party.type = events.types().first().name;
    const QString uid = events.addEvent(party);
    QVERIFY(!uid.isEmpty());
    p->setEvents(events);
    QApplication::processEvents();

    // The calendar is rebuilt against the store, so the event's text is on the
    // page rather than only in the store.
    Content::CalendarSettings again = *p->calendarOf(id);
    again.personalEvents = true;
    QVERIFY(p->setCalendarSettings(id, again));
    QApplication::processEvents();
    const Content::Table *withEvent = p->tableOf(id);
    QVERIFY(withEvent);
    QString text;
    for (int r = 0; r < withEvent->rows(); ++r)
        for (int c = 0; c < withEvent->columns(); ++c)
            text += withEvent->cell(r, c).text() + QLatin1Char('\n');
    QVERIFY2(text.contains(QStringLiteral("Spring social")), "the event should be on the page");

    // The occurrences the store reports are what a calendar draws from, and a
    // type that is switched off shows nothing — §9.15's per-publication
    // switchability.
    QVERIFY(!events.occurrences(QDate(2027, 3, 1), QDate(2027, 3, 31)).isEmpty());
    events.setTypeVisible(events.types().first().name, false);
    QVERIFY(events.occurrences(QDate(2027, 3, 1), QDate(2027, 3, 31)).isEmpty());
}

// the contents list and the index
class ContentsListRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aContentsListAndAnIndexGenerateAndUpdate();
    void theToolsMenuRebuildsAStaleContentsList();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContentsListRow, "content/ContentsListRow", 1550, 2);

void ContentsListRow::aContentsListAndAnIndexGenerateAndUpdate()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();

    // Two headings in a story, which is what a contents list is made of.
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 300));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph one;
        one.style = QStringLiteral("Heading 1");
        one.text = QStringLiteral("The Harbour");
        // normalise() gives the text a run to carry character formatting on,
        // which is where an index mark lives.
        one.normalise();
        Text::Paragraph two;
        two.style = QStringLiteral("Heading 1");
        two.text = QStringLiteral("The Lighthouse");
        two.normalise();
        story.paragraphs << one << two;
        p->setStory(story);
    }
    QApplication::processEvents();

    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QVector<Content::TocEntry> entries = p->collectContents(toc);
    QVERIFY2(entries.size() >= 2, qPrintable(QString::number(entries.size())));

    const QString list = p->insertContents(QRectF(40, 380, 400, 160), toc);
    QVERIFY(!list.isEmpty());
    const Doc::PageObject *listObject = p->object(list);
    QVERIFY(listObject);
    QCOMPARE(listObject->generated, Doc::PageObject::Generated::Contents);
    const Text::Story *listStory = p->story(listObject->storyId);
    QVERIFY(listStory);
    QString listText;
    for (const Text::Paragraph &paragraph : listStory->paragraphs)
        listText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(listText.contains(QStringLiteral("The Harbour")), qPrintable(listText));
    QVERIFY2(listText.contains(QStringLiteral("The Lighthouse")), qPrintable(listText));

    // Update-in-place: a heading that changes is a contents list that changes
    // when it is told to, which is `X5` p. 165's Update.
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs[1].text = QStringLiteral("The Pier");
        story.paragraphs[1].runs.clear();
        story.paragraphs[1].normalise();
        p->setStory(story);
    }
    QVERIFY(w.updateGeneratedText() >= 1);
    QApplication::processEvents();
    const Text::Story *rebuilt = p->story(p->object(list)->storyId);
    QVERIFY(rebuilt);
    QString afterText;
    for (const Text::Paragraph &paragraph : rebuilt->paragraphs)
        afterText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(afterText.contains(QStringLiteral("The Pier")), qPrintable(afterText));
    QVERIFY2(!afterText.contains(QStringLiteral("The Lighthouse")), qPrintable(afterText));

    // An index, from a mark in the text.
    QVERIFY(p->setIndexMark(storyId, Text::Range(Text::Caret{0, 0}, Text::Caret{0, 3}),
                            QStringLiteral("Harbour")));
    const QVector<Content::IndexEntry> marks = p->collectIndex();
    QVERIFY2(!marks.isEmpty(), "the mark should be found");
    const QString index = p->insertIndex(QRectF(460, 380, 300, 160), Content::IndexSettings());
    QVERIFY(!index.isEmpty());
    QCOMPARE(p->object(index)->generated, Doc::PageObject::Generated::Index);
    const Text::Story *indexStory = p->story(p->object(index)->storyId);
    QVERIFY(indexStory);
    QString indexText;
    for (const Text::Paragraph &paragraph : indexStory->paragraphs)
        indexText += paragraph.text + QLatin1Char('\n');
    QVERIFY2(indexText.contains(QStringLiteral("Harbour")), qPrintable(indexText));
}

/** JAN-257. Rebuilding a generated list had no route through the window at all
 *  — only the Preflight panel's fix button — while the preflight check itself
 *  told the reader to "Run Tools ▸ Update Contents and Index", an item that did
 *  not exist. Both halves are asserted here: the item is in the Tools menu and
 *  rebuilds a stale list, and the check's own instruction names it. */
void ContentsListRow::theToolsMenuRebuildsAStaleContentsList()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The item is appended in code rather than specified, so the test asks the
    // menu bar for it the way a reader would find it, and not just `action()`.
    QMenu *tools = w.menuBar()->findChild<QMenu *>(QStringLiteral("tools"),
                                                   Qt::FindDirectChildrenOnly);
    QVERIFY(tools);
    QAction *update = w.action(QStringLiteral("tools.update-contents-and-index"));
    QVERIFY(update);
    QCOMPARE(update->text(), QStringLiteral("Update Contents and Index"));
    QVERIFY2(tools->actions().contains(update), "it should be in the Tools menu");
    QVERIFY2(update->isEnabled(), "wired, so not dated by markUnimplemented()");

    // On a publication with nothing generated it says so rather than looking
    // broken, which is the cost of being a menu item and not a fix button.
    update->trigger();
    QApplication::processEvents();
    QVERIFY2(w.hintText().contains(QStringLiteral("no contents list or index")),
             qPrintable(w.hintText()));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 300));
    const QString storyId = p->object(frame)->storyId;
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs.clear();
        Text::Paragraph heading;
        heading.style = QStringLiteral("Heading 1");
        heading.text = QStringLiteral("The Harbour");
        heading.normalise();
        story.paragraphs << heading;
        p->setStory(story);
    }

    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QString list = p->insertContents(QRectF(40, 380, 400, 160), toc);
    QVERIFY(!list.isEmpty());

    // Stale it the way editing a heading does.
    {
        Text::Story story = *p->story(storyId);
        story.paragraphs[0].text = QStringLiteral("The Pier");
        story.paragraphs[0].runs.clear();
        story.paragraphs[0].normalise();
        p->setStory(story);
    }
    const auto listText = [&] {
        QString out;
        for (const Text::Paragraph &paragraph : p->story(p->object(list)->storyId)->paragraphs)
            out += paragraph.text + QLatin1Char('\n');
        return out;
    };
    QVERIFY2(!listText().contains(QStringLiteral("The Pier")), qPrintable(listText()));

    update->trigger();
    QApplication::processEvents();
    QVERIFY2(listText().contains(QStringLiteral("The Pier")), qPrintable(listText()));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Update Contents and Index"));

    // And the preflight check's instruction, which is where a reader is sent
    // from: the menu path it names has to resolve in this window's menu bar.
    {
        // A list that has not been built at all, which is what the check looks
        // for: `buildContents()` never leaves a frame genuinely empty, so this
        // is the state a file arrives in rather than one the dialogs make.
        Text::Story emptied = *p->story(p->object(list)->storyId);
        emptied.paragraphs.clear();
        p->setStory(emptied);
        QVERIFY(p->storyForFrame(list)->isEmpty());
        const Out::Report report =
            Out::run(p, Out::Profile::press(),
                     {QStringLiteral("text.generated-stale")});
        QVERIFY2(!report.issues.isEmpty(), "the stale list should be reported");

        const QString detail = report.issues.first().detail;
        QVERIFY2(detail.contains(QStringLiteral("▸")), qPrintable(detail));
        // "Run Tools ▸ Update Contents and Index." → ("Tools", "Update …")
        const QStringList path = detail.mid(detail.indexOf(QStringLiteral("Run ")) + 4)
                                     .chopped(1)
                                     .split(QStringLiteral(" ▸ "));
        QCOMPARE(path.size(), 2);
        QMenu *named = nullptr;
        for (QAction *a : w.menuBar()->actions())
            if (a->text() == path.first())
                named = a->menu();
        QVERIFY2(named, qPrintable(QStringLiteral("no %1 menu").arg(path.first())));
        bool found = false;
        for (QAction *a : named->actions())
            if (a->text() == path.at(1))
                found = true;
        QVERIFY2(found, qPrintable(QStringLiteral("the preflight check sends the reader to "
                                                  "%1 ▸ %2, which the window has not got")
                                       .arg(path.first(), path.at(1))));
    }
}

// §9.30: a connector that keeps hold
class ConnectorRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aConnectorKeepsHoldWhenItsShapesMove();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ConnectorRow, "content/ConnectorRow", 1560, 1);

void ConnectorRow::aConnectorKeepsHoldWhenItsShapesMove()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString top = scene.shape(QStringLiteral("rectangle"), QRectF(200, 60, 160, 70));
    const QString bottom = scene.shape(QStringLiteral("rectangle"), QRectF(200, 300, 160, 70));

    Content::Connector link;
    link.kind = Content::ConnectorKind::Elbow;
    link.startObject = top;
    link.startPoint = 2;
    link.endObject = bottom;
    link.endPoint = 0;
    const QString id = p->addConnector(link);
    QVERIFY(!id.isEmpty());

    const auto route = [&] { return p->object(id)->connectorRoute; };
    QVERIFY2(route().size() >= 2, "a connector is at least two points");
    const QVector<QPointF> before = route();

    // §9.30's promise: move a shape and the connector still joins it. The
    // move goes through the publication the way a drag does.
    QVERIFY(p->moveObjects({bottom}, QPointF(120, 80)));
    p->syncConnectors();
    QApplication::processEvents();

    const QVector<QPointF> after = route();
    QVERIFY2(after != before, "the route should follow the shape");

    // And it still lands on the shape it is attached to.
    Content::ConnectorEnd from;
    Content::ConnectorEnd to;
    QVERIFY(p->connectorEnds(*p->connectorOf(id), &from, &to));
    QVERIFY2(p->object(bottom)->bounds().adjusted(-2, -2, 2, 2).contains(to.at),
             "the far end should still touch the shape it joins");

    // §9.30's Detach frees both ends where they are, and the connector stops
    // following.
    Content::Connector detached = *p->connectorOf(id);
    detached.detach(from.at, to.at);
    QVERIFY(p->setConnector(id, detached));
    QVERIFY(!p->connectorOf(id)->isAttachedAtStart());
    QVERIFY(!p->connectorOf(id)->isAttachedAtEnd());
}

// the content dialogs, one undo entry each
class ContentDialogRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theContentDialogsAreOneUndoEntryEach();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ContentDialogRow, "content/ContentDialogRow", 1570, 1);

void ContentDialogRow::theContentDialogsAreOneUndoEntryEach()
{
    // The same bar section G and section H are held to, for the windows §14
    // gives section F: one named undo entry, an undo that restores the
    // publication byte for byte, and a redo that reapplies it.
    struct Dialog
    {
        const char *action;
        const char *name;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"table.cell-properties", "dialog:Cell Properties",
         [](QDialog *d) {
             auto *format = d->findChild<QComboBox *>(QStringLiteral("cell-format"));
             auto *decimals = d->findChild<QSpinBox *>(QStringLiteral("cell-decimals"));
             QVERIFY(format && decimals);
             format->setCurrentIndex(format->count() - 1);
             decimals->setValue(3);
         }},
        {"table.borders-and-fills", "dialog:Borders and Fills",
         [](QDialog *d) {
             auto *width = d->findChild<QDoubleSpinBox *>(QStringLiteral("border-width"));
             auto *fillOn = d->findChild<QCheckBox *>(QStringLiteral("cell-fill-on"));
             QVERIFY(width && fillOn);
             width->setValue(2.5);
             fillOn->setChecked(true);
         }},
        {"table.row-height", "dialog:Row Height",
         [](QDialog *d) {
             auto *box = d->findChild<QDoubleSpinBox *>(QStringLiteral("length"));
             QVERIFY(box);
             box->setValue(box->value() + 12);
         }},
        {"table.column-width", "dialog:Column Width",
         [](QDialog *d) {
             auto *box = d->findChild<QDoubleSpinBox *>(QStringLiteral("length"));
             QVERIFY(box);
             box->setValue(box->value() + 18);
         }},
        {"table.sort", "dialog:Sort",
         [](QDialog *d) {
             auto *column = d->findChild<QComboBox *>(QStringLiteral("sort-column-1"));
             auto *order = d->findChild<QComboBox *>(QStringLiteral("sort-order-1"));
             QVERIFY(column && order);
             column->setCurrentIndex(1);
             order->setCurrentIndex(1);
         }},
    };

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        Doc::Publication *p = w.publication();
        const QString id = p->addTable(QRectF(40, 40, 360, 200), 4, 3);
        // Something to sort, so that Sort has work to do.
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        {
            Content::Table t = *p->tableOf(id);
            const char *names[] = {"Zoe", "Adam", "Mary"};
            for (int r = 1; r < 4; ++r) {
                t.mutableCell(r, 0)->setText(QLatin1String(names[r - 1]));
                t.mutableCell(r, 1)->setText(QString::number(40 - r * 10));
            }
            QVERIFY(p->setTable(id, t));
        }
        w.canvas()->setCellSelection(1, 1);
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = p->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QLatin1String(one.name));
            QVERIFY(dialog);
            one.fill(dialog);
            opened = true;
            dialog->accept();
        });
        w.action(action)->trigger();
        QApplication::processEvents();

        QVERIFY2(opened, qPrintable(QStringLiteral("%1 never opened its dialog").arg(action)));
        const QJsonObject after = p->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QVERIFY2(!w.undoStack()->undoText().isEmpty(), one.action);
        w.undoStack()->undo();
        QVERIFY(p->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(p->toJson() == after);
    }
}

// five hundred records, merged
class MergeRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aFiveHundredRecordMergeProducesEveryRecord();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MergeRow, "content/MergeRow", 1580, 1);

void MergeRow::aFiveHundredRecordMergeProducesEveryRecord()
{
    // The issue's own acceptance test: "a merge of 500 records produces 500
    // correct records with pictures and QR codes". Driven through the running
    // window, against a template that uses all three kinds of merge field.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();

    // Two photographs, so that a record's picture can be told from its
    // neighbour's by reading a pixel.
    const QString red = testPicture(QStringLiteral("merge-a.png"), 40, 40);
    const QString blue = testPicture(QStringLiteral("merge-b.png"), 60, 60);
    QVERIFY(!red.isEmpty() && !blue.isEmpty());

    // The template: a text frame with two text fields, a picture frame whose
    // source is a merge field, and a QR code whose content is one — `X9`
    // p. 92's QR code fields in a mail merge.
    const QString frame = p->addTextFrame(QRectF(40, 40, 400, 80));
    {
        Text::Story story = *p->story(p->object(frame)->storyId);
        story.paragraphs.clear();
        Text::Paragraph line;
        line.style = QStringLiteral("Body");
        line.text = QStringLiteral("%1 of %2")
                        .arg(Content::fieldToken(QStringLiteral("Name")),
                             Content::fieldToken(QStringLiteral("Town")));
        line.normalise();
        story.paragraphs << line;
        p->setStory(story);
    }
    const QString photo = p->addPictureFrame(QRectF(40, 140, 120, 120));
    {
        Doc::PageObject picture = *p->object(photo);
        picture.source = Content::mergeSource(QStringLiteral("Photo"));
        p->updateObject(picture);
    }
    Pic::QrSettings qr;
    qr.content.type = Pic::QrType::InternetPage;
    qr.content.fields.insert(QStringLiteral("Address"),
                             QStringLiteral("https://example.com/%1")
                                 .arg(Content::fieldToken(QStringLiteral("Name"))));
    const QString code = p->addQrCode(QRectF(200, 140, 96, 96), qr);
    QVERIFY(!code.isEmpty());

    // The template uses exactly the three fields, which is what the dialog
    // checks the data against before it merges.
    const QStringList used = p->mergeFieldsUsed();
    for (const QString &field : {QStringLiteral("Name"), QStringLiteral("Town"),
                                 QStringLiteral("Photo")})
        QVERIFY2(used.contains(field), qPrintable(field + QStringLiteral(" not seen: ")
                                                  + used.join(QStringLiteral(", "))));

    // 500 records, read the way a merge list is read — from CSV text.
    QString csv = QStringLiteral("Name,Town,Photo\n");
    for (int i = 0; i < 500; ++i) {
        csv += QStringLiteral("Person %1,Town %2,%3\n")
                   .arg(i)
                   .arg(i % 7)
                   .arg(i % 2 == 0 ? red : blue);
    }
    Content::MergeData data = Content::parseDelimited(csv, Content::Delimiter::Comma);
    QCOMPARE(data.recordCount(), 500);
    QCOMPARE(data.fieldCount(), 3);
    p->setMergeData(data);
    QCOMPARE(p->mergeData().selectedCount(), 500);

    // The merge itself, timed — 500 records is a size a person would actually
    // run, so it has to finish in a sane time as well as be correct.
    QElapsedTimer timer;
    timer.start();
    QString error;
    Doc::Publication::MergeOptions options;
    options.target = Doc::Publication::MergeTarget::Pages;
    QScopedPointer<Doc::Publication> merged(p->merge(options, &error));
    QVERIFY2(!merged.isNull(), qPrintable(error));
    const qint64 elapsed = timer.elapsed();

    // 500 records, one template page each: 500 pages.
    QCOMPARE(merged->pageCount(), 500);

    // Every record is correct — all 500 checked, not a sample. Each page
    // carries that record's text, that record's photograph and that record's
    // QR code.
    int texts = 0;
    int photos = 0;
    int codes = 0;
    for (int i = 0; i < merged->pageCount(); ++i) {
        const Doc::Page &page = merged->page(i);
        for (const Doc::PageObject &object : page.objects) {
            if (object.type == Doc::ObjectType::TextFrame) {
                const Text::Story *story = merged->story(object.storyId);
                QVERIFY(story);
                QString text;
                for (const Text::Paragraph &paragraph : story->paragraphs)
                    text += paragraph.text;
                const QString want = QStringLiteral("Person %1 of Town %2").arg(i).arg(i % 7);
                QVERIFY2(text.contains(want),
                         qPrintable(QStringLiteral("page %1: wanted '%2', got '%3'")
                                        .arg(i).arg(want, text)));
                // No token survived the substitution.
                QVERIFY2(!text.contains(QChar(0x00AB)), qPrintable(text));
                ++texts;
            } else if (object.type == Doc::ObjectType::Picture
                       || object.isEmptyPictureFrame()) {
                const QString want = i % 2 == 0 ? red : blue;
                QVERIFY2(object.source == want,
                         qPrintable(QStringLiteral("page %1: picture is '%2'")
                                        .arg(i).arg(object.source)));
                ++photos;
            } else if (object.type == Doc::ObjectType::QrCode) {
                const QString address =
                    object.qr.content.fields.value(QStringLiteral("Address"));
                QCOMPARE(address, QStringLiteral("https://example.com/Person %1").arg(i));
                QVERIFY2(!address.contains(QChar(0x00AB)), qPrintable(address));
                ++codes;
            }
        }
    }
    QCOMPARE(texts, 500);
    QCOMPARE(photos, 500);
    QCOMPARE(codes, 500);

    // The template is untouched: a merge produces a new publication and never
    // writes into the one it was run from.
    QCOMPARE(p->pageCount(), 1);
    QCOMPARE(p->mergeData().recordCount(), 500);

    // A QR code that came out of a merge still generates its modules, so the
    // codes on the page are real codes rather than empty frames.
    const Doc::Page &first = merged->page(0);
    for (const Doc::PageObject &object : first.objects) {
        if (object.type != Doc::ObjectType::QrCode)
            continue;
        const QString encoded = object.qr.content.encoded();
        QVERIFY2(encoded.contains(QStringLiteral("Person 0")), qPrintable(encoded));
        const Pic::QrCode built = Pic::QrCode::encode(encoded, object.qr.ecc);
        QVERIFY2(built.isValid(), qPrintable(encoded));
        QVERIFY(built.size >= 21);
    }

    // Filtering the list filters the merge, which is what the Merge List
    // dialog's rules are for.
    Content::MergeData half = data;
    for (int i = 0; i < 500; ++i)
        half.selected[i] = (i % 2 == 0);
    p->setMergeData(half);
    QCOMPARE(p->mergeData().selectedCount(), 250);
    QScopedPointer<Doc::Publication> fewer(p->merge(options, &error));
    QVERIFY2(!fewer.isNull(), qPrintable(error));
    QCOMPARE(fewer->pageCount(), 250);

    // And Merge to Labels tiles the records across a sheet instead: 250
    // records, three across and eight down, is 11 sheets.
    Doc::Publication::MergeOptions labels;
    labels.target = Doc::Publication::MergeTarget::Labels;
    labels.across = 3;
    labels.down = 8;
    QScopedPointer<Doc::Publication> sheet(p->merge(labels, &error));
    QVERIFY2(!sheet.isNull(), qPrintable(error));
    QCOMPARE(sheet->pageCount(), 11);

    // The other source kinds section F names, proved against real files
    // rather than assumed: an HTML table, and a database through Qt SQL.
    {
        QString html = QStringLiteral("<table><tr><th>Name</th><th>Town</th></tr>");
        for (int i = 0; i < 3; ++i)
            html += QStringLiteral("<tr><td>Person %1</td><td>Town %1</td></tr>").arg(i);
        html += QStringLiteral("</table>");
        QString htmlError;
        const Content::MergeData read = Content::parseHtmlTable(html, 0, &htmlError);
        QVERIFY2(htmlError.isEmpty(), qPrintable(htmlError));
        QCOMPARE(read.recordCount(), 3);
        QCOMPARE(read.fields, QStringList({QStringLiteral("Name"), QStringLiteral("Town")}));
        QCOMPARE(read.value(2, QStringLiteral("Town")), QStringLiteral("Town 2"));
    }
    if (Content::databaseSupported()
        && Content::databaseDrivers().contains(QStringLiteral("QSQLITE"))) {
        const QString path = m_dir.filePath(QStringLiteral("merge.sqlite"));
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                        QStringLiteral("merge-test"));
            db.setDatabaseName(path);
            QVERIFY2(db.open(), qPrintable(db.lastError().text()));
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral("CREATE TABLE people (Name TEXT, Town TEXT)")));
            for (int i = 0; i < 4; ++i) {
                QVERIFY(query.exec(QStringLiteral("INSERT INTO people VALUES ('Person %1',"
                                                  " 'Town %1')").arg(i)));
            }
            db.close();
        }
        QSqlDatabase::removeDatabase(QStringLiteral("merge-test"));

        QString dbError;
        const QStringList tables = Content::databaseTables(path, &dbError);
        QVERIFY2(dbError.isEmpty(), qPrintable(dbError));
        QVERIFY2(tables.contains(QStringLiteral("people")), qPrintable(tables.join(", ")));
        const Content::MergeData read =
            Content::readDatabase(path, QStringLiteral("people"), &dbError);
        QVERIFY2(dbError.isEmpty(), qPrintable(dbError));
        QCOMPARE(read.recordCount(), 4);
        QCOMPARE(read.value(3, QStringLiteral("Name")), QStringLiteral("Person 3"));
    } else {
        QWARN("no QSQLITE driver, so the database source went unproven here");
    }

    qInfo("merged 500 records in %lld ms", elapsed);
    QVERIFY2(elapsed < 120000,
             qPrintable(QStringLiteral("500 records took %1 ms").arg(elapsed)));
}

// section F, rendered
class SectionFPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void sectionFRendersItsOwnPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SectionFPageRow, "content/SectionFPageRow", 1590, 1);

void SectionFPageRow::sectionFRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way sections G, H
    // and I already do, asserting what it drew rather than only that it saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();

    // A formatted table that calculates.
    const QString table = p->addTable(QRectF(40, 40, 300, 150), 4, 3);
    {
        Content::Table t = *p->tableOf(table);
        t.mutableCell(0, 0)->setText(QStringLiteral("Stock"));
        t.mutableCell(0, 1)->setText(QStringLiteral("Qty"));
        t.mutableCell(0, 2)->setText(QStringLiteral("Price"));
        t.mutableCell(1, 0)->setText(QStringLiteral("Chairs"));
        t.mutableCell(1, 1)->setText(QStringLiteral("12"));
        t.mutableCell(1, 2)->setText(QStringLiteral("24.50"));
        t.mutableCell(2, 0)->setText(QStringLiteral("Tables"));
        t.mutableCell(2, 1)->setText(QStringLiteral("30"));
        t.mutableCell(2, 2)->setText(QStringLiteral("99.00"));
        t.mutableCell(3, 0)->setText(QStringLiteral("Total"));
        QVERIFY(p->setTable(table, t));
    }
    QVERIFY(p->setCellFormula(table, 3, 1, QStringLiteral("=SUM(B2:B3)")));
    QVERIFY(p->setCellFormula(table, 3, 2, QStringLiteral("=SUM(C2:C3)")));
    const QVector<Content::TableFormat> formats = p->tableFormats();
    QVERIFY(!formats.isEmpty());
    QVERIFY(p->applyTableFormat(table, formats.first().name));
    p->recalculateTables();

    // A chart that reads that table, so the figures are drawn twice over —
    // once as a grid and once as columns.
    const QString chart = p->addChart(QRectF(380, 40, 220, 150));
    {
        Content::Chart c = *p->chartOf(chart);
        c.sourceTable = table;
        c.title = QStringLiteral("Stock");
        c.type = Content::ChartType::Column;
        QVERIFY(p->setChart(chart, c));
    }

    // A month-to-view calendar.
    Content::CalendarSettings settings;
    settings.year = 2027;
    settings.month = 6;
    settings.weekNumbers = true;
    const QString calendar = p->addCalendar(QRectF(40, 220, 330, 230), settings);

    // Two shapes an elbow connector joins.
    const QString one = scene.shape(QStringLiteral("rectangle"), QRectF(400, 230, 150, 60));
    const QString two = scene.shape(QStringLiteral("rectangle"), QRectF(400, 370, 150, 60));
    Content::Connector link;
    link.kind = Content::ConnectorKind::Elbow;
    link.startObject = one;
    link.startPoint = 2;
    link.endObject = two;
    link.endPoint = 0;
    const QString connector = p->addConnector(link);
    QVERIFY(!connector.isEmpty());

    // And a contents list, generated from a heading.
    const QString body = p->addTextFrame(QRectF(40, 480, 250, 60));
    {
        Text::Story story = *p->story(p->object(body)->storyId);
        story.paragraphs.clear();
        Text::Paragraph heading;
        heading.style = QStringLiteral("Heading 1");
        heading.text = QStringLiteral("Stock Report");
        heading.normalise();
        story.paragraphs << heading;
        p->setStory(story);
    }
    Content::TocSettings toc = Content::TocSettings::forStyles(p->textStyles());
    toc.levels.insert(QStringLiteral("Heading 1"), 1);
    const QString contents = p->insertContents(QRectF(320, 480, 250, 80), toc);
    QVERIFY(!contents.isEmpty());

    QApplication::processEvents();
    const QImage shot = Render::thumbnail(p, 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/tables-charts-and-calendars.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. A page of grids and rules is mostly edges, so
    // the thing to count is ink rather than colour: the page is not blank.
    int inked = 0;
    for (int y = 0; y < shot.height(); y += 3)
        for (int x = 0; x < shot.width(); x += 3)
            if (qGray(shot.pixel(x, y)) < 200)
                ++inked;
    QVERIFY2(inked > 500, qPrintable(QString::number(inked)));

    // The table's totals were calculated, so the page shows 42 rather than a
    // formula.
    QCOMPARE(p->tableOf(table)->displayText(3, 1), QStringLiteral("42"));

    // The chart reads the table rather than carrying its own copy of the
    // figures, which is what "live update from the table" means.
    QCOMPARE(p->chartOf(chart)->sourceTable, table);
    const QVector<Content::Series> series = p->chartOf(chart)->series(p->tableOf(table));
    QVERIFY2(!series.isEmpty(), "the chart should have read the table");

    // The connector has a route, and it joins the two shapes.
    QVERIFY(p->object(connector)->connectorRoute.size() >= 2);
    QVERIFY(p->connectorOf(connector)->isAttachedAtStart());
    QVERIFY(p->connectorOf(connector)->isAttachedAtEnd());
}

#include "content.moc"

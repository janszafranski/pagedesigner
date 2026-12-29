// P2: pages, masters, layers, guides and snapping
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include <QDropEvent>
#include <QFontMetrics>
#include <QHeaderView>
#include <QMenu>
#include <QMimeData>
#include <QRadioButton>
#include <QScrollArea>
#include <QTreeWidgetItemIterator>

namespace {

/** A rectangle on the current page, for the tests that only need something to
 *  drag about. */
QString addRect(Publication *p, const QRectF &box)
{
    PageObject o;
    o.type = ObjectType::Rectangle;
    o.box = box;
    o.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
    return p->addObject(o);
}

} // namespace

// the Pages panel
class PagesPanelRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePagesPanelIsAReadWritePanel();
    void aPageIsRenamedFromThePagesPanel();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PagesPanelRow, "pages/PagesPanelRow", 610, 2);

void PagesPanelRow::thePagesPanelIsAReadWritePanel()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The panel is a real widget rather than the specification's controls
    // built and disabled, and it has the strips and the buttons §11.3 names.
    auto *panel = w.findChild<QWidget *>(QStringLiteral("panel:pages"));
    QVERIFY(panel);
    auto *pages = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Pages"));
    auto *masters = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Masters"));
    QVERIFY(pages);
    QVERIFY(masters);
    QCOMPARE(pages->count(), 1);
    QCOMPARE(masters->count(), 1);
    // The thumbnail is a picture of the page, not an empty icon.
    QVERIFY(!pages->item(0)->icon().isNull());

    // New Page, through the panel's own button.
    auto *newPage = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Page"));
    QVERIFY(newPage);
    newPage->click();
    newPage->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 3);
    QCOMPARE(pages->count(), 3);

    // Duplicate takes the objects with it.
    w.publication()->setCurrentPageIndex(0);
    addRect(w.publication(), QRectF(20, 20, 60, 30));
    auto *duplicate = w.findChild<QToolButton *>(QStringLiteral("panel:pages:Duplicate"));
    QVERIFY(duplicate);
    duplicate->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 4);
    QCOMPARE(w.publication()->currentPageIndex(), 1);
    QCOMPARE(w.publication()->objects().size(), 1);

    // Choosing a page in the strip moves the canvas to it.
    pages->setCurrentRow(2);
    QApplication::processEvents();
    QCOMPARE(w.publication()->currentPageIndex(), 2);

    // Move Down reorders, and the current page follows the page.
    const QString wasCurrent = w.publication()->page(2).id;
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:pages:Move Down"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->page(3).id, wasCurrent);
    QCOMPARE(w.publication()->currentPageIndex(), 3);

    // Assign Master applies to every page the strip has selected — X9's bulk
    // assignment, driven exactly as a person would drive it.
    auto *newMaster = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Master Page"));
    QVERIFY(newMaster);
    newMaster->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masters().size(), 2);
    QVERIFY(w.publication()->isEditingMaster());
    const QString second = w.publication()->editingMaster();
    w.editMaster(QString());

    pages->clearSelection();
    for (int i = 0; i < pages->count(); ++i)
        pages->item(i)->setSelected(true);
    auto *assign = w.findChild<QComboBox *>(QStringLiteral("panel:pages:Assign Master"));
    QVERIFY(assign);
    const int at = assign->findData(second);
    QVERIFY(at >= 0);
    assign->setCurrentIndex(at);
    Q_EMIT assign->activated(at);
    QApplication::processEvents();
    for (int i = 0; i < w.publication()->pageCount(); ++i)
        QCOMPARE(w.publication()->masterForPage(i)->id, second);

    // And it is one undo entry, not one per page.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->masterForPage(0)->id, w.publication()->masters().first().id);
}

void PagesPanelRow::aPageIsRenamedFromThePagesPanel()
{
    // A page keeps the name it was created with unless something can change it,
    // and until now nothing in this build reached `setPageTitle()` — the model
    // has carried the name, saved it and shown it since the pages work landed,
    // and no window wrote to it — the Python-vs-Qt gap audit's finding G2.
    // This drives the rename the way a person does: the Pages panel's context
    // item, the dialog it opens, and then the two places the name shows.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *pages = w.findChild<QListWidget *>(QStringLiteral("panel:pages:Pages"));
    QVERIFY(pages);
    auto *newPage = w.findChild<QToolButton *>(QStringLiteral("panel:pages:New Page"));
    QVERIFY(newPage);
    newPage->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->pageCount(), 2);
    QCOMPARE(w.publication()->currentPageIndex(), 1);

    // The strip offers it on a right-click. `CustomContextMenu` and a menu the
    // panel builds, where this was `ActionsContextMenu` and Qt built one out of
    // the widget's own actions: that policy cannot carry a hover hint, because
    // Qt makes the menu inside QWidget::event() and throws it away again, so
    // there is no QMenu for anyone to call setToolTipsVisible(true) on
    // (JAN-770). The action is still the widget's, which is what the keyboard
    // Menu key and anything else reading actions() goes through, so both halves
    // are asserted rather than one replacing the other.
    QCOMPARE(pages->contextMenuPolicy(), Qt::CustomContextMenu);
    auto *properties = w.findChild<QAction *>(QStringLiteral("panel:pages:pageProperties"));
    QVERIFY(properties);
    QVERIFY(pages->actions().contains(properties));
    auto *menu = w.findChild<QMenu *>(QStringLiteral("panel:pages:contextMenu"));
    QVERIFY2(menu, "the Pages panel builds no context menu");
    QVERIFY(menu->actions().contains(properties));

    const QString was = w.publication()->page(1).title;
    QVERIFY(!was.isEmpty());
    QCOMPARE(pages->item(1)->toolTip(), was);

    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("pagePropertiesName"));
        QVERIFY(name);
        QCOMPARE(name->text(), was);
        name->setText(QStringLiteral("Contents"));
        opened = true;
        dialog->accept();
    });
    properties->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Page Properties never opened");
    QCOMPARE(w.publication()->page(1).title, QStringLiteral("Contents"));

    // The panel's strip is where the name is shown, so it follows. The row
    // label is still the page number and its master's badge — a rename changes
    // no page id, which is the branch of refresh() this exercises.
    QCOMPARE(pages->item(1)->toolTip(), QStringLiteral("Contents"));
    QVERIFY2(pages->item(1)->text().startsWith(w.publication()->pageNumberText(1)),
             qPrintable(pages->item(1)->text()));
    QVERIFY(!pages->item(1)->text().contains(QStringLiteral("Contents")));

    // And §13's bar follows, on the field the page number is typed into: the
    // status bar has no segment of its own for a page's name.
    auto *number = w.findChild<QSpinBox *>(QStringLiteral("statusPageNumber"));
    QVERIFY(number);
    QVERIFY2(number->toolTip().contains(QStringLiteral("Contents")),
             qPrintable(number->toolTip()));

    // One named undo entry, like every other model change.
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Rename Page"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->page(1).title, was);
    QCOMPARE(pages->item(1)->toolTip(), was);
    QVERIFY2(number->toolTip().contains(was), qPrintable(number->toolTip()));

    // Cancelling changes nothing, and neither does emptying the field: every
    // page has a name from the moment it is added.
    opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        auto *name = dialog->findChild<QLineEdit *>(QStringLiteral("pagePropertiesName"));
        QVERIFY(name);
        name->clear();
        opened = true;
        dialog->accept();
    });
    const int entries = w.undoStack()->count();
    properties->trigger();
    QApplication::processEvents();
    QVERIFY(opened);
    QCOMPARE(w.publication()->page(1).title, was);
    QCOMPARE(w.undoStack()->count(), entries);

    // Double-clicking a page row opens the same window, the way
    // double-clicking a master edits the master.
    opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pagePropertiesDialog"));
        QVERIFY(dialog);
        opened = true;
        dialog->reject();
    });
    Q_EMIT pages->itemDoubleClicked(pages->item(1));
    QApplication::processEvents();
    QVERIFY2(opened, "double-clicking a page opened nothing");
}

// the Layers panel
class LayersPanelRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theLayersPanelShowsLocksAndReordersLayers();
    void theLayersPanelListsEachObjectUnderItsLayer();
    void theRightColumnOpensOnColourThenLayers();
    void theLayersPanelShowsItsNamesInTheStudioColumn();
    void aLayerIsRenamedDraggedDuplicatedAndDeleted();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(LayersPanelRow, "pages/LayersPanelRow", 620, 5);

void LayersPanelRow::theLayersPanelListsEachObjectUnderItsLayer()
{
    // JAN-1045: Jan's cover — a "6", a banner, a second picture and a
    // rectangle on one layer — showed in this panel as one row, "Layer 1",
    // and read as "one merged object on one layer". X5 p. 48: objects and
    // groups show under their layer, and a click selects one on the page.
    const QString fixture =
        QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/tests/fixtures/jans-cover-6.pagc");
    const QString copy = m_dir.filePath(QStringLiteral("cover.pagc"));
    QVERIFY(QFile::copy(fixture, copy));

    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY(w.openFile(copy));
    QApplication::processEvents();

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 1);
    QTreeWidgetItem *layer = tree->topLevelItem(0);
    QCOMPARE(layer->text(0), QStringLiteral("Layer 1"));
    QVERIFY(layer->isExpanded());

    // Four rows, front to back: the rectangle Smart Shape on top, then the
    // two pictures, then the 6 at the back — each named so it can be told
    // apart.
    const QVector<Doc::PageObject> objs = w.publication()->objects();
    QCOMPARE(layer->childCount(), 4);
    for (int row = 0; row < 4; ++row)
        QCOMPARE(layer->child(row)->data(0, Qt::UserRole).toString(), objs.at(3 - row).id);
    QCOMPARE(layer->child(0)->text(0), QStringLiteral("Smart shape"));
    QCOMPARE(layer->child(1)->text(0), QStringLiteral("Picture \u2014 banner.png"));
    QCOMPARE(layer->child(3)->text(0), QStringLiteral("Artistic text \u2014 6"));

    // A click on a row selects that object on the page, and only that one.
    for (int row = 0; row < 4; ++row) {
        QTreeWidgetItem *item = tree->topLevelItem(0)->child(row);
        // The panel is open from the start now (JAN-1104), so the tree is as
        // tall as its group gives it and a row may need scrolling to.
        tree->scrollToItem(item);
        const QRect at = tree->visualItemRect(item);
        QVERIFY(!at.isEmpty());
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, at.center());
        QApplication::processEvents();
        QCOMPARE(w.canvas()->selection(), QStringList{objs.at(3 - row).id});
    }
    // ...and the layer is still the one new objects go onto.
    QCOMPARE(w.publication()->currentLayer(), layer->data(0, Qt::UserRole).toString());

    // Selecting on the canvas follows into the panel.
    w.canvas()->setSelection({objs.at(1).id});
    QApplication::processEvents();
    QCOMPARE(tree->currentItem()->data(0, Qt::UserRole).toString(), objs.at(1).id);

    // A group is one row with its members under it, and a click on it
    // selects the whole group.
    QVERIFY(!w.publication()->groupObjects({objs.at(1).id, objs.at(2).id}).isEmpty());
    QApplication::processEvents();
    layer = tree->topLevelItem(0);
    QCOMPARE(layer->childCount(), 3);
    QTreeWidgetItem *group = nullptr;
    for (int row = 0; row < layer->childCount(); ++row) {
        if (layer->child(row)->childCount() == 2)
            group = layer->child(row);
    }
    QVERIFY(group);
    w.canvas()->clearSelection();
    tree->setCurrentItem(group);
    QApplication::processEvents();
    QStringList selected = w.canvas()->selection();
    selected.sort();
    QStringList members{objs.at(1).id, objs.at(2).id};
    members.sort();
    QCOMPARE(selected, members);

    // Layer rows still own the toggles; object rows have none.
    QCOMPARE(layer->checkState(1), Qt::Checked);
    QVERIFY(!layer->child(0)->data(1, Qt::CheckStateRole).isValid());
}

void LayersPanelRow::theLayersPanelShowsLocksAndReordersLayers()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    QCOMPARE(tree->topLevelItemCount(), 1);
    QCOMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Layer 1"));
    // Three toggle columns: visible, locked, printable (§11.3).
    QCOMPARE(tree->columnCount(), 4);

    const QString back = addRect(w.publication(), QRectF(20, 20, 60, 30));

    auto *newLayer = w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"));
    QVERIFY(newLayer);
    newLayer->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->layers().size(), 2);
    QCOMPARE(tree->topLevelItemCount(), 2);
    // The panel lists front to back: the new layer is on top, so it is the
    // first row.
    QCOMPARE(tree->topLevelItem(0)->data(0, Qt::UserRole).toString(),
             w.publication()->layers().last().id);

    // A new object goes onto the current layer, which is the one just made.
    const QString front = addRect(w.publication(), QRectF(30, 30, 60, 30));
    QCOMPARE(w.publication()->object(front)->layerId, w.publication()->currentLayer());
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, back);

    // Unchecking Show hides the layer, and its objects stop being pickable.
    tree->topLevelItem(0)->setCheckState(1, Qt::Unchecked);
    QApplication::processEvents();
    QVERIFY(!w.publication()->layers().last().visible);
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(1, Qt::Checked);
    QApplication::processEvents();

    // Checking Lock leaves it visible and inert.
    tree->topLevelItem(0)->setCheckState(2, Qt::Checked);
    QApplication::processEvents();
    QVERIFY(w.publication()->layers().last().locked);
    w.canvas()->clearSelection();
    w.canvas()->selectAll();
    QCOMPARE(w.canvas()->selection(), QStringList{back});
    tree->topLevelItem(0)->setCheckState(2, Qt::Unchecked);
    QApplication::processEvents();

    // Move Down turns the paint order over.
    tree->setCurrentItem(tree->topLevelItem(0));
    auto *moveDown = w.findChild<QToolButton *>(QStringLiteral("panel:layers:Move Down"));
    QVERIFY(moveDown);
    moveDown->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->objectsInPaintOrder(0).first().id, front);

    // The status bar names the layer new objects go onto.
    QCOMPARE(w.statusText(QStringLiteral("Current layer")),
             w.publication()->layer(w.publication()->currentLayer())->name);
}

void LayersPanelRow::theRightColumnOpensOnColourThenLayers()
{
    // JAN-1104, Jan: "the default box at the top of the right tab open the
    // layers as default … Default view on opening should also have the colour
    // box being the actual first box in the right tab".
    MainWindow w;
    w.resize(1862, 1068);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    StudioDock *appearance = w.studioDock(QStringLiteral("Group 3"));
    StudioDock *document = w.studioDock(QStringLiteral("Group 1"));
    StudioDock *format = w.studioDock(QStringLiteral("Group 2"));
    QVERIFY(appearance && document && format);
    for (StudioDock *g : {appearance, document, format})
        QCOMPARE(w.dockWidgetArea(g->dockWidget()), Qt::RightDockWidgetArea);
    QTRY_VERIFY(appearance->dockWidget()->y() < document->dockWidget()->y());
    QVERIFY(document->dockWidget()->y() < format->dockWidget()->y());

    QCOMPARE(appearance->tabs()->tabText(appearance->tabs()->currentIndex()),
             QStringLiteral("Colour"));
    QCOMPARE(document->tabs()->tabText(document->tabs()->currentIndex()),
             QStringLiteral("Layers"));
    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    QTRY_VERIFY(tree->isVisible());
}

void LayersPanelRow::theLayersPanelShowsItsNamesInTheStudioColumn()
{
    // JAN-1104: in the Studio's own column the Show, Lock and Print headers
    // took the width, a layer read "Lay…" and every object under it "…".
    MainWindow w;
    w.resize(1402, 1068);   // the narrowest window his shots have
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    addRect(p, QRectF(20, 20, 60, 30));
    w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"))->click();
    QApplication::processEvents();
    addRect(p, QRectF(30, 30, 60, 30));
    w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"))->click();
    QApplication::processEvents();
    QCOMPARE(p->layers().size(), 3);

    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    QTRY_VERIFY(tree->isVisible());
    QTRY_COMPARE(tree->topLevelItemCount(), 3);
    QApplication::processEvents();

    // Nothing of the panel is cut off at the column's edge.
    auto *scroll = qobject_cast<QScrollArea *>(tree->parentWidget()->parentWidget()->parentWidget());
    QVERIFY(scroll);
    QVERIFY2(scroll->widget()->width() <= scroll->viewport()->width(),
             qPrintable(QStringLiteral("panel %1px in a %2px column")
                            .arg(scroll->widget()->width())
                            .arg(scroll->viewport()->width())));
    QVERIFY(tree->header()->sectionViewportPosition(3) + tree->header()->sectionSize(3)
            <= tree->viewport()->width());

    // Every layer's name and every object's label is drawn whole.
    for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        const QRect r = tree->visualItemRect(*it);
        const int text = QFontMetrics((*it)->font(0)).horizontalAdvance((*it)->text(0));
        QVERIFY2(text < r.width(), qPrintable(QStringLiteral("\"%1\" is %2px in %3px")
                                                  .arg((*it)->text(0))
                                                  .arg(text)
                                                  .arg(r.width())));
    }
    // And the current layer reads as current.
    QTreeWidgetItem *top = tree->topLevelItem(0);
    QCOMPARE(top->data(0, Qt::UserRole).toString(), p->currentLayer());
    QVERIFY(top->font(0).bold());
    QVERIFY(!tree->topLevelItem(1)->font(0).bold());
}

void LayersPanelRow::aLayerIsRenamedDraggedDuplicatedAndDeleted()
{
    MainWindow w;
    w.resize(1440, 1068);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    QVERIFY(tree);
    const auto button = [&](const char *name) {
        auto *b = w.findChild<QToolButton *>(QStringLiteral("panel:layers:%1").arg(QLatin1String(name)));
        Q_ASSERT(b);
        b->click();
        QApplication::processEvents();
    };
    button("New Layer");
    button("New Layer");
    QCOMPARE(p->layers().size(), 3);
    const QString bottom = p->layers().at(0).id;
    const QString top = p->layers().at(2).id;

    // Rename in place: the name column is editable, and what is typed is the
    // layer's name.
    QTreeWidgetItem *row = tree->topLevelItem(0);
    QVERIFY(row->flags() & Qt::ItemIsEditable);
    row->setText(0, QStringLiteral("Headlines"));
    QApplication::processEvents();
    QCOMPARE(p->layer(top)->name, QStringLiteral("Headlines"));
    QTRY_COMPARE(tree->topLevelItem(0)->text(0), QStringLiteral("Headlines"));

    // Selecting a row makes it the current layer.
    tree->setCurrentItem(tree->topLevelItem(2));
    QApplication::processEvents();
    QCOMPARE(p->currentLayer(), bottom);

    // Drag the bottom layer's row to the top of the list: it is the front
    // layer now. Sent as a drag arrives — enter, move, drop: Qt does not
    // deliver a drop to a widget no drag has entered.
    tree->setCurrentItem(tree->topLevelItem(2));
    QApplication::processEvents();
    auto *mime = new QMimeData;
    mime->setData(QStringLiteral("application/x-qabstractitemmodeldatalist"), QByteArray("row"));
    const QPoint at = tree->visualItemRect(tree->topLevelItem(0)).topLeft() + QPoint(8, 2);
    QDragEnterEvent enter(at, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(tree->viewport(), &enter);
    QDragMoveEvent move(at, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(tree->viewport(), &move);
    QDropEvent drop(at, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(tree->viewport(), &drop);
    QVERIFY(drop.isAccepted());
    QTRY_COMPARE(p->layers().last().id, bottom);
    QTRY_COMPARE(tree->topLevelItem(0)->data(0, Qt::UserRole).toString(), bottom);
    QCOMPARE(tree->topLevelItemCount(), 3);
    delete mime;
    // One undo puts it back.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(p->layers().first().id, bottom);

    // Duplicate and Delete act on the current layer.
    tree->setCurrentItem(tree->topLevelItem(0));
    QApplication::processEvents();
    button("Duplicate Layer");
    QCOMPARE(p->layers().size(), 4);
    QTRY_COMPARE(tree->topLevelItemCount(), 4);
    button("Delete Layer");
    QCOMPARE(p->layers().size(), 3);
    QTRY_COMPARE(tree->topLevelItemCount(), 3);
}

// JAN-1108: Flatten / Merge layers in the Layers panel
class FlattenLayersRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void selectedLayersFlattenIntoTheTopOneAndUndoBack();
    void aHiddenOrLockedLayerIsExplainedBeforeTheMerge();
    void jansCoverFlattensWithEveryObjectWhereItWas();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(FlattenLayersRow, "pages/FlattenLayersRow", 625, 3);

namespace {

/** The document, less the layer new objects go onto: a click on a layer's
 *  row makes it current, and that is not an edit for undo to put back. */
QJsonObject documentOf(Publication *p)
{
    QJsonObject json = p->toJson();
    json.remove(QStringLiteral("currentLayer"));
    return json;
}

QStringList paintOrder(Publication *p)
{
    QStringList out;
    for (const PageObject &o : p->objectsInPaintOrder(p->currentPageIndex()))
        out.append(o.id);
    return out;
}

/** The row of layer @a id in the Layers tree. */
QTreeWidgetItem *layerRow(QTreeWidget *tree, const QString &id)
{
    for (int row = 0; row < tree->topLevelItemCount(); ++row) {
        if (tree->topLevelItem(row)->data(0, Qt::UserRole).toString() == id)
            return tree->topLevelItem(row);
    }
    return nullptr;
}

/** Click layer @a id's row with @a modifiers, as a person would. */
void clickLayer(QTreeWidget *tree, const QString &id, Qt::KeyboardModifiers modifiers)
{
    QTreeWidgetItem *item = layerRow(tree, id);
    QVERIFY(item);
    tree->scrollToItem(item);
    const QRect at = tree->visualItemRect(item);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, modifiers, at.center());
    QApplication::processEvents();
}

/** Answer the merge's question with the button reading @a text, once it is up. */
void answerFlattenDialog(QWidget *w, const QString &text, bool *seen)
{
    QTimer::singleShot(0, w, [=] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box || box->objectName() != QLatin1String("flattenLayersDialog"))
            return;
        *seen = true;
        for (QAbstractButton *b : box->buttons()) {
            if (b->text().remove(QLatin1Char('&')) == text) {
                b->click();
                return;
            }
        }
        box->reject();
    });
}

} // namespace

void FlattenLayersRow::selectedLayersFlattenIntoTheTopOneAndUndoBack()
{
    MainWindow w;
    w.resize(1440, 1068);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
    auto *flatten = w.findChild<QToolButton *>(QStringLiteral("panel:layers:Flatten Layers"));
    auto *flattenAll = w.findChild<QToolButton *>(QStringLiteral("panel:layers:Flatten All"));
    auto *newLayer = w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"));
    QVERIFY(tree && flatten && flattenAll && newLayer);
    QTRY_VERIFY(tree->isVisible());

    // One layer: nothing to flatten.
    QVERIFY(!flatten->isEnabled());
    QVERIFY(!flattenAll->isEnabled());

    const QString back = p->layers().first().id;
    newLayer->click();
    QApplication::processEvents();
    const QString mid = p->currentLayer();
    newLayer->click();
    QApplication::processEvents();
    const QString top = p->currentLayer();
    p->setLayerName(top, QStringLiteral("Headlines"));
    // Drawn out of layer order, so the page's list is not the paint order.
    for (const QString &layer : {top, back, mid, back, top}) {
        p->setCurrentLayer(layer);
        addRect(p, QRectF(20 + p->objects().size() * 10, 20, 60, 30));
    }
    QApplication::processEvents();
    const QStringList before = paintOrder(p);
    const QJsonObject original = documentOf(p);
    QVERIFY(flattenAll->isEnabled());

    // A plain click is one layer; Ctrl-click adds a second.
    clickLayer(tree, back, Qt::NoModifier);
    QVERIFY(!flatten->isEnabled());
    clickLayer(tree, top, Qt::ControlModifier);
    QTRY_COMPARE(tree->selectedItems().size(), 2);
    QVERIFY(flatten->isEnabled());
    // ...and the two stay selected through the rebuild that making the
    // clicked one current provokes.
    QApplication::processEvents();
    QCOMPARE(tree->selectedItems().size(), 2);

    // Shift-click takes the range: all three.
    clickLayer(tree, back, Qt::NoModifier);
    clickLayer(tree, top, Qt::ShiftModifier);
    QTRY_COMPARE(tree->selectedItems().size(), 3);

    // The right-click menu has both, live.
    auto *menu = tree->findChild<QMenu *>(QStringLiteral("panel:layers:contextMenu"));
    QVERIFY(menu);
    const QRect topRect = tree->visualItemRect(layerRow(tree, top));
    Q_EMIT tree->customContextMenuRequested(topRect.center());
    QTRY_VERIFY(menu->isVisible());
    QStringList texts;
    for (QAction *a : menu->actions()) {
        texts << a->text();
        QVERIFY(a->isEnabled());
    }
    QCOMPARE(texts, (QStringList{QStringLiteral("Flatten Layers"), QStringLiteral("Flatten All")}));
    menu->close();
    QCOMPARE(tree->selectedItems().size(), 3);

    // Flatten the bottom and the top (the middle one stays out).
    clickLayer(tree, back, Qt::NoModifier);
    clickLayer(tree, top, Qt::ControlModifier);
    QTRY_COMPARE(tree->selectedItems().size(), 2);
    bool asked = false;
    answerFlattenDialog(&w, QStringLiteral("Merge"), &asked);
    flatten->click();
    QApplication::processEvents();
    // Middle sits between them, so the panel said so first.
    QVERIFY(asked);
    QCOMPARE(p->layers().size(), 2);
    QCOMPARE(p->layers().last().id, top);
    QCOMPARE(p->layers().last().name, QStringLiteral("Headlines"));
    QCOMPARE(p->layers().first().id, mid);
    QCOMPARE(p->objects().size(), 5);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Flatten Layers"));
    QTRY_COMPARE(tree->topLevelItemCount(), 2);

    // One undo is the three layers back, exactly.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(documentOf(p), original);
    QCOMPARE(paintOrder(p), before);
    QTRY_COMPARE(tree->topLevelItemCount(), 3);

    // Flatten All from the menu: no layer in the way, nothing to ask.
    asked = false;
    answerFlattenDialog(&w, QStringLiteral("Cancel"), &asked);
    Q_EMIT tree->customContextMenuRequested(tree->visualItemRect(tree->topLevelItem(0)).center());
    QTRY_VERIFY(menu->isVisible());
    menu->actions().last()->trigger();
    menu->close();
    QApplication::processEvents();
    QVERIFY(!asked);
    QCOMPARE(p->layers().size(), 1);
    QCOMPARE(p->layers().first().id, top);
    QCOMPARE(paintOrder(p), before);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Flatten All"));
    QTRY_VERIFY(!flattenAll->isEnabled());
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(documentOf(p), original);
}

void FlattenLayersRow::aHiddenOrLockedLayerIsExplainedBeforeTheMerge()
{
    MainWindow w;
    w.resize(1440, 1068);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    auto *flattenAll = w.findChild<QToolButton *>(QStringLiteral("panel:layers:Flatten All"));
    auto *newLayer = w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"));
    QVERIFY(flattenAll && newLayer);
    const QString back = p->layers().first().id;
    const QString backObject = addRect(p, QRectF(20, 20, 60, 30));
    newLayer->click();
    QApplication::processEvents();
    const QString notes = p->currentLayer();
    const QString note = addRect(p, QRectF(40, 40, 60, 30));
    newLayer->click();
    QApplication::processEvents();
    const QString top = p->currentLayer();
    const QString topObject = addRect(p, QRectF(60, 60, 60, 30));
    p->setLayerVisible(notes, false);
    p->setLayerLocked(back, true);
    QApplication::processEvents();
    const QJsonObject original = documentOf(p);
    const int entries = w.undoStack()->count();

    // Cancel changes nothing at all.
    bool asked = false;
    answerFlattenDialog(&w, QStringLiteral("Cancel"), &asked);
    flattenAll->click();
    QApplication::processEvents();
    QVERIFY(asked);
    QCOMPARE(documentOf(p), original);
    QCOMPARE(w.undoStack()->count(), entries);

    // Leaving the hidden one out merges the other two; the hidden layer and
    // its object are still there, still hidden.
    asked = false;
    answerFlattenDialog(&w, QStringLiteral("Leave Hidden Layers Out"), &asked);
    flattenAll->click();
    QApplication::processEvents();
    QVERIFY(asked);
    QCOMPARE(p->layers().size(), 2);
    QVERIFY(p->layer(notes) && !p->layer(notes)->visible);
    QCOMPARE(p->object(note)->layerId, notes);
    QCOMPARE(p->object(backObject)->layerId, top);
    // The locked layer's object is locked itself now.
    QVERIFY(p->object(backObject)->locked);
    QVERIFY(!p->object(topObject)->locked);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(documentOf(p), original);

    // Merge takes all three: nothing is dropped, and the hidden object shows.
    asked = false;
    answerFlattenDialog(&w, QStringLiteral("Merge"), &asked);
    flattenAll->click();
    QApplication::processEvents();
    QVERIFY(asked);
    QCOMPARE(p->layers().size(), 1);
    QCOMPARE(p->objects().size(), 3);
    QCOMPARE(paintOrder(p), (QStringList{backObject, note, topObject}));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(documentOf(p), original);
}

void FlattenLayersRow::jansCoverFlattensWithEveryObjectWhereItWas()
{
    // On a copy of Jan's own cover, never the file: give it a second layer,
    // move two of its four objects up onto it, flatten, save and reopen.
    const QString fixture =
        QStringLiteral(PAGEDESIGNER_SOURCE_DIR "/app/tests/fixtures/jans-cover-6.pagc");
    const QString copy = m_dir.filePath(QStringLiteral("cover.pagc"));
    QVERIFY(QFile::copy(fixture, copy));
    QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);

    QStringList before;
    QHash<QString, QRectF> boxes;
    {
        MainWindow w;
        w.resize(1440, 1068);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(w.openFile(copy));
        QApplication::processEvents();
        Publication *p = w.publication();
        QCOMPARE(p->objects().size(), 4);
        const QString bottom = p->layers().first().id;
        w.findChild<QToolButton *>(QStringLiteral("panel:layers:New Layer"))->click();
        QApplication::processEvents();
        const QString upper = p->currentLayer();
        p->setLayerName(upper, QStringLiteral("Cover type"));
        // The back two up: the 6 and the second picture.
        p->moveObjectsToLayer({p->objects().at(0).id, p->objects().at(2).id}, upper);
        QApplication::processEvents();
        before = paintOrder(p);
        for (const PageObject &o : p->objects())
            boxes.insert(o.id, o.box);

        auto *tree = w.findChild<QTreeWidget *>(QStringLiteral("panel:layers:Layers"));
        clickLayer(tree, bottom, Qt::NoModifier);
        clickLayer(tree, upper, Qt::ControlModifier);
        QTRY_COMPARE(tree->selectedItems().size(), 2);
        bool asked = false;
        answerFlattenDialog(&w, QStringLiteral("Cancel"), &asked);
        w.findChild<QToolButton *>(QStringLiteral("panel:layers:Flatten Layers"))->click();
        QApplication::processEvents();
        QVERIFY(!asked);
        QCOMPARE(p->layers().size(), 1);
        QCOMPARE(p->layers().first().name, QStringLiteral("Cover type"));
        QCOMPARE(paintOrder(p), before);
        QVERIFY(w.save());
    }
    QVERIFY(QFile(fixture).exists());

    MainWindow w;
    QVERIFY(w.openFile(copy));
    Publication *p = w.publication();
    QCOMPARE(p->layers().size(), 1);
    QCOMPARE(paintOrder(p), before);
    for (const PageObject &o : p->objects())
        QCOMPARE(o.box, boxes.value(o.id));
}

// §9.8: guides, and what snaps to them
class GuideRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void draggingFromARulerMakesAGuide();
    void theGuideToolSelectsMovesAndDeletesGuides();
    void theGuideBarPlacesAndSpacesGuidesWithoutADialog();
    void objectsSnapToGuidesMarginsAndObjects();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(GuideRow, "pages/GuideRow", 630, 4);

void GuideRow::draggingFromARulerMakesAGuide()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const QList<Ruler *> rulers = w.findChildren<Ruler *>();
    QCOMPARE(rulers.size(), 2);
    Ruler *horizontal = rulers.at(0)->width() > rulers.at(0)->height() ? rulers.at(0)
                                                                      : rulers.at(1);
    QVERIFY(horizontal->width() > horizontal->height());

    QCOMPARE(w.publication()->guides().size(), 0);

    // Press on the ruler and drag onto the page: a guide parallel to the
    // ruler, under the pointer (§13.1).
    const QPointF wanted(300, 240);
    const QPoint onRuler(qRound(horizontal->pixelAt(wanted.x())), horizontal->height() / 2);
    // The ruler and the canvas viewport are siblings, so the point has to go
    // through the screen rather than down a parent chain.
    const QPoint onCanvas = horizontal->mapFromGlobal(
        w.canvas()->viewport()->mapToGlobal(w.canvas()->toViewport(wanted).toPoint()));
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onCanvas);
    QApplication::processEvents();

    QCOMPARE(w.publication()->guides().size(), 1);
    const Guide g = w.publication()->guides().first();
    QCOMPARE(g.orientation, Qt::Horizontal);
    QVERIFY2(qAbs(g.position - wanted.y()) < 6,
             qPrintable(QStringLiteral("the guide landed at %1, not %2")
                            .arg(g.position)
                            .arg(wanted.y())));
    // And it is one undo entry.
    QVERIFY(w.undoStack()->canUndo());
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);

    // Dropped back on the ruler, a guide is thrown away rather than left at
    // the top of the page.
    QTest::mousePress(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QTest::mouseMove(horizontal, onCanvas);
    QApplication::processEvents();
    QTest::mouseMove(horizontal, onRuler);
    QApplication::processEvents();
    QTest::mouseRelease(horizontal, Qt::LeftButton, Qt::NoModifier, onRuler);
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 0);
}

void GuideRow::theGuideToolSelectsMovesAndDeletesGuides()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();

    // The Guide tool is on the rail and it is live.
    QToolButton *rail = railButton(&w, QStringLiteral("guide"));
    QVERIFY(rail);
    QVERIFY(rail->isEnabled());
    rail->click();
    QCOMPARE(w.canvas()->tool(), QStringLiteral("guide"));
    QCOMPARE(w.statusText(QStringLiteral("Active tool")), QStringLiteral("Guide"));

    // §9.8's two buttons make a guide down the middle of the page.
    QWidget *newVertical = w.findChild<QWidget *>(QStringLiteral("context:New Vertical Guide"));
    QVERIFY(newVertical);
    QVERIFY2(newVertical->isEnabled(), "the Guide tool's context toolbar is not wired");
    qobject_cast<QToolButton *>(newVertical)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);
    const QString id = w.publication()->guides().first().id;
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});
    const double middle = w.publication()->setup().width / 2.0;
    QCOMPARE(w.publication()->guide(id)->position, middle);

    // Clicking away deselects it; clicking it selects it again.
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(40, 600)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->guideSelection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(middle, 400)).toPoint());
    QApplication::processEvents();
    QCOMPARE(w.canvas()->guideSelection(), QStringList{id});

    // Dragging it moves it, as one undo entry.
    const int before = w.undoStack()->count();
    dragOnCanvas(w.canvas(), QPointF(middle, 400), QPointF(middle + 120, 400));
    QVERIFY2(qAbs(w.publication()->guide(id)->position - (middle + 120)) < 8,
             qPrintable(QString::number(w.publication()->guide(id)->position)));
    QCOMPARE(w.undoStack()->count(), before + 1);

    // Duplicate makes a second one, offset far enough to be grabbed separately.
    // Space Evenly is the case below, which needs three.
    QWidget *duplicate = w.findChild<QWidget *>(QStringLiteral("context:Duplicate Guide"));
    QVERIFY(duplicate);
    QVERIFY(duplicate->isEnabled());
    qobject_cast<QToolButton *>(duplicate)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 2);

    // Delete removes the selected guides.
    QWidget *remove = w.findChild<QWidget *>(QStringLiteral("context:Delete Guide"));
    QVERIFY(remove);
    QVERIFY(remove->isEnabled());
    qobject_cast<QToolButton *>(remove)->click();
    QApplication::processEvents();
    QCOMPARE(w.publication()->guides().size(), 1);

    // Lock Guides stops them being moved at all.
    QWidget *lock = w.findChild<QWidget *>(QStringLiteral("context:Lock Guides"));
    QVERIFY(lock);
    QVERIFY(lock->isEnabled());
    qobject_cast<QToolButton *>(lock)->setChecked(true);
    QApplication::processEvents();
    QVERIFY(w.publication()->guidesLocked());
    const double was = w.publication()->guides().first().position;
    dragOnCanvas(w.canvas(), QPointF(was, 400), QPointF(was + 100, 400));
    QCOMPARE(w.publication()->guides().first().position, was);
}

void GuideRow::theGuideBarPlacesAndSpacesGuidesWithoutADialog()
{
    // JAN-804 declined X9's Ruler Guides dialog in docs/FEATURE-PARITY.md §D,
    // and this is the evidence the decline rests on — driven, rather than read
    // off the source, because "we already have that" is the one claim a
    // checklist is worst at.
    //
    // `6d1h64D-Uq4`'s last third types five positions a centimetre apart into
    // that dialog, five Adds. The same grid here is five guides **pulled off
    // the ruler roughly**, two typed positions and one button — which is what
    // makes the dialog a workflow gap rather than a missing capability.
    //
    // Roughly is the load-bearing word and the reason this case drops them at
    // 30, 52, 95, 118 and 140 points rather than at the answer.
    // `distributeGuides()` spaces the set *between its own outermost two*, so
    // the two that are typed have to be the ends — which they are when the
    // guides were dragged into the band they are wanted in, and that is how a
    // guide gets onto a page (§9.8, x9. 10).
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    // Snapping off: a guide dropped near a margin would land on the margin, and
    // this case is about the spacing rather than about the snap.
    w.action(QStringLiteral("view.snapping"))->setChecked(false);
    QToolButton *rail = railButton(&w, QStringLiteral("guide"));
    QVERIFY(rail);
    rail->click();
    QCOMPARE(w.canvas()->tool(), QStringLiteral("guide"));

    // Found again each click: the bar is rebuilt whenever the guide selection
    // changes, and these clicks change it every time.
    const auto press = [&w](const char *label) {
        auto *b = w.findChild<QToolButton *>(
            QStringLiteral("context:%1").arg(QLatin1String(label)));
        QVERIFY2(b, label);
        QVERIFY2(b->isEnabled(), label);
        b->click();
        QApplication::processEvents();
    };

    QStringList made;
    for (double at : {30.0, 52.0, 95.0, 118.0, 140.0}) {
        w.canvas()->beginRulerGuide(Qt::Horizontal, at);
        w.canvas()->updateRulerGuide(at);
        w.canvas()->finishRulerGuide(false);
        QApplication::processEvents();
        QCOMPARE(w.canvas()->guideSelection().size(), 1);
        made.append(w.canvas()->guideSelection().first());
    }
    QCOMPARE(w.publication()->guides().size(), 5);

    // Only the two ends are typed, through §9.8 control 3 in ruler units.
    const Units::Unit unit = w.publication()->unit();
    const double scale = w.publication()->scale();
    const auto typePosition = [&](const QString &id, double centimetres) {
        w.canvas()->setGuideSelection({id});
        QApplication::processEvents();
        auto *spin = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Position"));
        QVERIFY2(spin, "§9.8's Position spin is not live with one guide selected");
        QVERIFY(spin->isEnabled());
        const double points = Units::pointsFrom(centimetres, Units::Unit::Centimetres);
        spin->setValue(Units::fromPoints(points, unit, scale));
        Q_EMIT spin->editingFinished();
        QApplication::processEvents();
        QVERIFY2(qAbs(w.publication()->guide(id)->position - points) < 0.5,
                 qPrintable(QStringLiteral("typed %1 cm, the guide is at %2 pt not %3 pt")
                                .arg(centimetres)
                                .arg(w.publication()->guide(id)->position)
                                .arg(points)));
    };
    typePosition(made.first(), 1.0);
    typePosition(made.last(), 5.0);

    // And one button spaces the other three between them. Space Evenly needs
    // three or more, so it is disabled until the whole set is selected — which
    // is also why the inert census in shell-context.cpp lists it: that case
    // reaches this row with one guide.
    w.canvas()->setGuideSelection(made);
    QApplication::processEvents();
    press("Space Evenly");

    const double cm = Units::pointsFrom(1.0, Units::Unit::Centimetres);
    QVector<double> positions;
    for (const QString &id : made) {
        QVERIFY2(w.publication()->guide(id), qPrintable(id));
        positions.append(w.publication()->guide(id)->position);
    }
    std::sort(positions.begin(), positions.end());
    for (int i = 0; i < positions.size(); ++i) {
        QVERIFY2(qAbs(positions.at(i) - (i + 1) * cm) < 0.5,
                 qPrintable(QStringLiteral("guide %1 of 5 is at %2 pt, wanted %3 pt")
                                .arg(i + 1)
                                .arg(positions.at(i))
                                .arg((i + 1) * cm)));
    }

    // One undo entry for the spacing: the middle guide goes back to where it
    // was dropped, and the typed ends stay typed.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY2(qAbs(w.publication()->guide(made.at(2))->position - 95.0) < 0.5,
             qPrintable(QStringLiteral("undo left the middle guide at %1 pt, not 95")
                            .arg(w.publication()->guide(made.at(2))->position)));
    QVERIFY2(qAbs(w.publication()->guide(made.first())->position - cm) < 0.5,
             "undoing Space Evenly also undid the position that was typed before it");
}

void GuideRow::objectsSnapToGuidesMarginsAndObjects()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // At 100% a point is about a pixel, so a six-pixel tolerance is a six
    // point tolerance and the arithmetic in the test is readable.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();

    Publication *p = w.publication();
    const QString guideId = p->addGuide(Qt::Vertical, 300);

    const QString id = addRect(p, QRectF(100, 400, 80, 40));
    w.canvas()->setSelection({id});

    // Dragged so its left edge lands three points short of the guide: it
    // snaps onto it.
    dragOnCanvas(w.canvas(), QPointF(140, 420), QPointF(337, 420));
    QCOMPARE(p->object(id)->box.left(), 300.0);

    // Switch snapping off and the same drag lands where it was dropped.
    w.action(QStringLiteral("view.snapping"))->setChecked(false);
    QApplication::processEvents();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    dragOnCanvas(w.canvas(), QPointF(340, 420), QPointF(537, 420));
    QVERIFY2(qAbs(p->object(id)->box.left() - 497.0) < 3,
             qPrintable(QString::number(p->object(id)->box.left())));
    w.action(QStringLiteral("view.snapping"))->setChecked(true);
    QApplication::processEvents();

    // The margin is a snap target too.
    const double marginLeft = p->setup().marginLeft;
    PageObject moved = *p->object(id);
    moved.box.moveTo(marginLeft + 40, 600);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(marginLeft + 80, 620), QPointF(marginLeft + 44, 620));
    QCOMPARE(p->object(id)->box.left(), marginLeft);

    // And another object's edge.
    const QString other = addRect(p, QRectF(400, 700, 50, 50));
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(200, 700);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(240, 720), QPointF(443, 720));
    QCOMPARE(p->object(id)->box.left(), 400.0);
    QVERIFY(!other.isEmpty());

    // An object snapped to a guide is stuck to it, so a sticky guide takes it
    // along (`X5` p. 55).
    w.canvas()->setSelection({id});
    moved = *p->object(id);
    moved.box.moveTo(260, 300);
    p->updateObject(moved);
    dragOnCanvas(w.canvas(), QPointF(300, 320), QPointF(343, 320));
    QCOMPARE(p->object(id)->box.left(), 300.0);
    QVERIFY2(p->object(id)->stuckTo.contains(guideId),
             "an object dropped on a guide is not stuck to it");
    p->setGuideSticky(guideId, true);
    p->moveGuide(guideId, 380);
    QCOMPARE(p->object(id)->box.left(), 380.0);
}

// the View menu: what is drawn and what is snapped to
class ViewMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theViewMenuDrawsAndSnapsWhatItSays();
    void theDotGridAndGuidesAreDrawn();
    void cleanDesignHidesTheGuidesTogetherAndPutsBackWhatWasShowing();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ViewMenuRow, "pages/ViewMenuRow", 640, 3);

void ViewMenuRow::theViewMenuDrawsAndSnapsWhatItSays()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Every canvas view option is a live View menu item, checked to match the
    // canvas (§13.3's defaults).
    for (const QString &name : CanvasView::viewOptionNames()) {
        QAction *a = w.action(QStringLiteral("view.%1").arg(name));
        if (!a)
            a = w.action(QStringLiteral("view.snap-to.%1").arg(name.mid(5)));
        QVERIFY2(a, qPrintable(name));
        QVERIFY2(a->isEnabled(), qPrintable(name));
        QVERIFY2(a->isCheckable(), qPrintable(name));
        QCOMPARE(a->isChecked(), w.canvas()->viewOption(name));

        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
        a->toggle();
        QCOMPARE(w.canvas()->viewOption(name), a->isChecked());
    }

    // The specified defaults: the four kinds of layout guide on, the grids off.
    QVERIFY(w.canvas()->viewOption(QStringLiteral("ruler-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("margin-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("bleed-guides")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("dot-grid")));
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("baseline-grid")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    // The status bar's three snapping toggles are the same switches.
    auto *snap = w.findChild<QToolButton *>(QStringLiteral("statusSnap:snap"));
    QVERIFY(snap);
    QVERIFY(snap->isChecked());
    snap->click();
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("snapping")));
    QVERIFY(!w.action(QStringLiteral("view.snapping"))->isChecked());
    snap->click();
    QVERIFY(w.canvas()->viewOption(QStringLiteral("snapping")));

    auto *lock = w.findChild<QToolButton *>(QStringLiteral("statusSnap:lock"));
    QVERIFY(lock);
    lock->click();
    QVERIFY(w.publication()->guidesLocked());
    lock->click();
    QVERIFY(!w.publication()->guidesLocked());
}

void ViewMenuRow::theDotGridAndGuidesAreDrawn()
{
    MainWindow w;
    w.resize(1200, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();

    const auto colours = [&] {
        const QImage image = w.canvas()->viewport()->grab().toImage();
        QSet<QRgb> out;
        for (int y = 0; y < image.height(); y += 2) {
            for (int x = 0; x < image.width(); x += 2)
                out.insert(image.pixel(x, y));
        }
        return out;
    };

    const int plain = colours().size();

    // A guide down the page adds ink to the canvas.
    w.publication()->addGuide(Qt::Vertical, w.publication()->setup().width / 2);
    QApplication::processEvents();
    const int withGuide = colours().size();
    QVERIFY2(withGuide > plain,
             qPrintable(QStringLiteral("%1 colours plain, %2 with a guide")
                            .arg(plain)
                            .arg(withGuide)));

    // Switching ruler guides off takes it away again.
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(colours().size(), plain);
    w.action(QStringLiteral("view.ruler-guides"))->setChecked(true);
    QApplication::processEvents();

    // And so does the dot grid.
    w.canvas()->setZoom(1.0);
    QApplication::processEvents();
    const int before = colours().size();
    w.action(QStringLiteral("view.dot-grid"))->setChecked(true);
    QApplication::processEvents();
    QVERIFY2(colours().size() >= before,
             "switching the dot grid on changed nothing on the canvas");
    QVERIFY(w.canvas()->viewOption(QStringLiteral("dot-grid")));

    // The page with all of its furniture on: margins, row and column guides,
    // ruler guides, the dot grid and the baseline grid. Written out for the
    // same reason as the booklet view.
    PageSetup setup = w.publication()->setup();
    setup.rows = 3;
    setup.columns = 3;
    setup.columnGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    setup.rowGutter = Units::pointsFrom(5, Units::Unit::Millimetres);
    w.publication()->setSetup(setup);
    w.publication()->addGuide(Qt::Horizontal, setup.height / 3);
    w.action(QStringLiteral("view.baseline-grid"))->setChecked(true);
    w.setTool(QStringLiteral("guide"));
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/guides-and-grid.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("the page furniture was rendered to %s", qPrintable(out));
}

void ViewMenuRow::cleanDesignHidesTheGuidesTogetherAndPutsBackWhatWasShowing()
{
    // JAN-804. X9 has one standard-toolbar button over the whole set — "at the
    // moment clean design is switched on and we can see this on the standard
    // toolbar where the button is highlighted; this means that the page margins
    // and guides are not currently displayed" (`6d1h64D-Uq4`) — and this window
    // had eleven separate toggles and nothing combining them.
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // What it covers: §13.3's four kinds of layout guide, and nothing else. The
    // two grids and the crosshair are drawing aids rather than the layout's own
    // furniture, and X9 leaves them where they are.
    const QStringList covered = CanvasView::cleanDesignOptionNames();
    QCOMPARE(covered,
             QStringList({QStringLiteral("ruler-guides"), QStringLiteral("margin-guides"),
                          QStringLiteral("row-and-column-guides"),
                          QStringLiteral("bleed-guides")}));
    for (const QString &name : covered)
        QVERIFY2(CanvasView::viewOptionNames().contains(name), qPrintable(name));

    QAction *clean = w.action(QStringLiteral("view.clean-design"));
    QVERIFY2(clean, "no View ▸ Clean Design");
    QVERIFY(clean->isEnabled());
    QVERIFY(clean->isCheckable());
    QVERIFY(!clean->isChecked());

    // It is on the default standard-toolbar row as well as on the menu, because
    // its state is half of what it is for — and the two are *one* action, so a
    // lit button and an unticked menu item cannot happen.
    auto *button =
        w.findChild<QToolButton *>(QStringLiteral("standardToolbar:Clean Design"));
    QVERIFY2(button, "Clean Design is not on the default standard-toolbar row");
    QCOMPARE(button->defaultAction(), clean);

    // One of the four off before it is switched on, so that "put back what was
    // showing" can be told apart from "turn all four on".
    w.action(QStringLiteral("view.row-and-column-guides"))->setChecked(false);
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("row-and-column-guides")));

    button->click();
    QVERIFY(w.canvas()->cleanDesign());
    QVERIFY(clean->isChecked());
    for (const QString &name : covered) {
        QVERIFY2(!w.canvas()->viewOption(name), qPrintable(name));
        QAction *a = w.action(QStringLiteral("view.%1").arg(name));
        QVERIFY2(a && !a->isChecked(),
                 qPrintable(QStringLiteral("%1 still ticked").arg(name)));
    }

    clean->trigger();
    QVERIFY(!w.canvas()->cleanDesign());
    QVERIFY(w.canvas()->viewOption(QStringLiteral("ruler-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("margin-guides")));
    QVERIFY(w.canvas()->viewOption(QStringLiteral("bleed-guides")));
    QVERIFY2(!w.canvas()->viewOption(QStringLiteral("row-and-column-guides")),
             "Clean Design switched on a guide that was off before it");

    // And it does not lie about what the page is showing: turning one of the
    // four back on by hand switches it off, on both surfaces.
    clean->trigger();
    QVERIFY(w.canvas()->cleanDesign());
    w.action(QStringLiteral("view.margin-guides"))->setChecked(true);
    QVERIFY(!w.canvas()->cleanDesign());
    QVERIFY(!clean->isChecked());
    QVERIFY(!button->isChecked());
    QVERIFY(!w.canvas()->viewOption(QStringLiteral("ruler-guides")));

    // The set it would restore is the set that is showing *now* — the stash it
    // was carrying went with it.
    clean->trigger();
    clean->trigger();
    QVERIFY(w.canvas()->viewOption(QStringLiteral("margin-guides")));
    QVERIFY2(!w.canvas()->viewOption(QStringLiteral("ruler-guides")),
             "Clean Design restored a stash it should have dropped");
}

// the multi-page, spread and booklet views
class PageViewRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void multiPageViewLaysAGridOutAndEachPageIsEditable();
    void spreadAndBookletViewShowSeveralPages();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PageViewRow, "pages/PageViewRow", 650, 2);

void PageViewRow::multiPageViewLaysAGridOutAndEachPageIsEditable()
{
    // X9's multi-page view (§3's View menu, §9.7's control 10, `X5` p. 47):
    // several pages on screen at once. A change to how CanvasView lays the
    // page out, which is why it is driven here rather than asserted on a
    // menu item.
    MainWindow w;
    w.resize(1200, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(7) > 0);
    QCOMPARE(p->pageCount(), 8);
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 1);

    struct Grid
    {
        const char *id;
        int columns;
        int rows;
        int pages;
    };
    static const Grid grids[] = {
        {"view.multi-page-view.1-2", 2, 1, 2},
        {"view.multi-page-view.2-2", 2, 2, 4},
        {"view.multi-page-view.2-3", 3, 2, 6},
        {"view.multi-page-view.3-3", 3, 3, 8}, // the publication has eight
    };
    for (const Grid &grid : grids) {
        const QString id = QLatin1String(grid.id);
        QAction *a = w.action(id);
        QVERIFY2(a, grid.id);
        QVERIFY2(a->isEnabled(), grid.id);
        QVERIFY2(w.isImplemented(id), grid.id);
        a->trigger();
        QApplication::processEvents();

        QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Multi);
        QCOMPARE(w.canvas()->multiPageColumns(), grid.columns);
        QCOMPARE(w.canvas()->multiPageRows(), grid.rows);
        const QVector<CanvasView::Placement> places = w.canvas()->placements();
        QCOMPARE(places.size(), grid.pages);
        // Pages in reading order, left to right and then down.
        for (int i = 0; i < places.size(); ++i)
            QCOMPARE(places.at(i).page, i);
        // A grid and not a strip: the second row is below the first.
        if (grid.rows > 1)
            QVERIFY(places.at(grid.columns).origin.y() > places.at(0).origin.y() + 1);
        // The menu's tick follows the grid that is showing.
        QCOMPARE(a->isChecked(), true);
        QVERIFY(w.hintText().contains(QStringLiteral("Multi-page view")));
        // §13's view-mode run is Page / Spread / Booklet, so none of its three
        // is on while the canvas is in a fourth mode — a radio run showing a
        // mode the canvas is not in is worse than one showing none.
        for (const QString &mode : {QStringLiteral("Page"), QStringLiteral("Spread"),
                                    QStringLiteral("Booklet")}) {
            auto *b = w.findChild<QToolButton *>(
                QStringLiteral("statusViewMode:%1").arg(mode));
            QVERIFY2(b && !b->isChecked(), qPrintable(mode));
        }
    }

    // The grid shows the **block** the current page is in, so turning to a
    // page in the next block moves the whole grid on. 2 × 2 is four a time,
    // so page 6 is in the second block.
    w.action(QStringLiteral("view.multi-page-view.2-2"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().first().page, 0);
    p->setCurrentPageIndex(5);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 4);
    QCOMPARE(w.canvas()->placements().first().page, 4);
    QCOMPARE(w.canvas()->placements().last().page, 7);

    // Every page in the grid is editable: clicking one makes it current, the
    // way clicking the other page of a spread does.
    const CanvasView::Placement second = w.canvas()->placements().at(1);
    QCOMPARE(second.page, 5);
    const CanvasView::Placement third = w.canvas()->placements().at(2);
    QCOMPARE(third.page, 6);
    // Page coordinates are the *current* page's, so a point on another page in
    // the grid is that page's origin less the current one's.
    QPointF currentOrigin;
    for (const CanvasView::Placement &place : w.canvas()->placements())
        if (place.page == p->currentPageIndex())
            currentOrigin = place.origin;
    const QPointF intoThird = third.origin - currentOrigin + QPointF(40, 40);
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(intoThird).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 6);
    // And the block did not move, because page 6 was already in it.
    QCOMPARE(w.canvas()->placements().first().page, 4);

    // Something drawn on the page that was clicked lands on *that* page.
    const QString id = p->addTextFrame(QRectF(30, 30, 120, 40));
    QVERIFY(!id.isEmpty());
    QCOMPARE(p->objectsOfPage(6).size(), 1);
    QCOMPARE(p->objectsOfPage(5).size(), 0);

    // Custom… is live and its tick is the one that shows for a grid the menu
    // does not name.
    QVERIFY(w.isImplemented(QStringLiteral("view.multi-page-view.custom")));
    w.canvas()->setMultiPageGrid(4, 2);
    w.action(QStringLiteral("view.fit-spread"))->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 8);
    QCOMPARE(w.canvas()->multiPageColumns(), 4);

    // §9.7's control 10: the Zoom tool's bar carries the same five commands
    // as a split button, so the bar and the menu cannot disagree.
    chooseTool(&w, QStringLiteral("zoom"));
    QApplication::processEvents();
    auto *split = w.findChild<QToolButton *>(QStringLiteral("context:Multi-page View"));
    QVERIFY(split);
    QVERIFY(split->isEnabled());
    QVERIFY(split->menu());
    QCOMPARE(split->menu()->actions().size(), 5);
    // One click on the button opens the menu (JAN-976), and its first item
    // is what the button's face used to do: two pages across.
    QCOMPARE(split->popupMode(), QToolButton::InstantPopup);
    split->menu()->actions().constFirst()->trigger();
    QApplication::processEvents();
    QCOMPARE(w.canvas()->multiPageColumns(), 2);
    QCOMPARE(w.canvas()->multiPageRows(), 1);

    // Back to one page, and the layout is one page again.
    w.canvas()->setViewMode(CanvasView::ViewMode::Page);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->placements().size(), 1);
}

void PageViewRow::spreadAndBookletViewShowSeveralPages()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    setup.facingPages = true;
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.facingPages = true;
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(31); // 32 pages
    QCOMPARE(p->pageCount(), 32);

    // Page view: one page on screen.
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
    QCOMPARE(w.canvas()->placements().size(), 1);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Page"));

    // Spread view: the two facing pages, side by side.
    auto *spread = w.findChild<QToolButton *>(QStringLiteral("statusViewMode:Spread"));
    QVERIFY(spread);
    spread->click();
    QApplication::processEvents();
    p->setCurrentPageIndex(2);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Spread);
    QVector<CanvasView::Placement> places = w.canvas()->placements();
    QCOMPARE(places.size(), 2);
    QCOMPARE(places.at(0).page, 1);
    QCOMPARE(places.at(1).page, 2);
    QCOMPARE(places.at(0).origin.x(), 0.0);
    QVERIFY(qAbs(places.at(1).origin.x() - setup.width) < 0.01);

    // Clicking the other page of the spread makes it current.
    const QPointF onLeftPage = QPointF(40, 200) + places.at(0).origin
        - w.canvas()->placements().at(1).origin;
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(onLeftPage).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->currentPageIndex(), 1);

    // Page 1 stands alone on the right of its spread, the way a book opens.
    p->setCurrentPageIndex(0);
    QApplication::processEvents();
    places = w.canvas()->placements();
    QCOMPARE(places.size(), 1);
    QVERIFY(qAbs(places.first().origin.x() - setup.width) < 0.01);

    // Booklet view: the imposed sheets, in the order they print.
    QAction *booklet = w.action(QStringLiteral("view.booklet-view"));
    QVERIFY(booklet);
    QVERIFY(booklet->isEnabled());
    booklet->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Booklet);
    QCOMPARE(w.statusText(QStringLiteral("View mode")), QStringLiteral("Booklet"));
    // Sixteen printed sides for a 32-page booklet, and the first one carries
    // pages 32 and 1.
    QCOMPARE(w.canvas()->sheetRects().size(), 16);
    QCOMPARE(w.canvas()->placements().size(), 32);
    QCOMPARE(w.canvas()->placements().at(0).page, 31);
    QCOMPARE(w.canvas()->placements().at(1).page, 0);
    QVERIFY(w.hintText().contains(QStringLiteral("8 sheets")));

    // It is a preview, not a place to edit: a click neither selects nor draws.
    const int objects = p->objects().size();
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->viewport()->rect().center());
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), objects);
    QVERIFY(w.canvas()->selection().isEmpty());
    QVERIFY(w.hintText().contains(QStringLiteral("printed page order")));

    // And it renders: a booklet view that paints nothing is not a preview.
    // The render is written out too, which is how a person sees what this
    // phase actually produced.
    w.canvas()->zoomToFitSpread();
    QApplication::processEvents();
    const QPixmap shot = w.grab();
    const QImage image = shot.toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 3) {
        for (int x = 0; x < image.width(); x += 3)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 2);
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/booklet-view.png");
    QVERIFY2(shot.save(out), qPrintable(out));
    qInfo("booklet view was rendered to %s", qPrintable(out));

    booklet->setChecked(false);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->viewMode(), CanvasView::ViewMode::Page);
}

// §9.35: master pages and the page-number field
class MasterPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void editingAMasterPageSwapsTheCanvasAndTheBar();
    void aPageNumberFieldNumbersEveryPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MasterPageRow, "pages/MasterPageRow", 660, 2);

void MasterPageRow::editingAMasterPageSwapsTheCanvasAndTheBar()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(2);
    p->setCurrentPageIndex(0);
    const QString master = p->masters().first().id;

    // §9.1's Edit Master Page drop-down switches the canvas to the master.
    auto *edit = w.findChild<QComboBox *>(QStringLiteral("context:Edit Master Page"));
    QVERIFY(edit);
    QVERIFY2(edit->isEnabled(), "§9.1's master controls are not wired");
    const int at = edit->findData(master);
    QVERIFY(at >= 0);
    Q_EMIT edit->activated(at);
    QApplication::processEvents();
    QVERIFY(p->isEditingMaster());
    QCOMPARE(p->editingMaster(), master);

    // The context toolbar is §9.35's now, and its controls are live.
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Master")) != nullptr);
    auto *newMaster = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:New Master")));
    QVERIFY(newMaster);
    QVERIFY(newMaster->isEnabled());

    // What is drawn on the master belongs to the master, not to the page.
    const QString onMaster = addRect(p, QRectF(40, 40, 120, 40));
    QCOMPARE(p->master(master)->objects.size(), 1);
    QCOMPARE(p->objectsOfPage(0).size(), 0);

    // Return to Page puts the canvas back, and the master object shows
    // through on every page that uses the master.
    auto *back = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Return to Page")));
    QVERIFY(back);
    QVERIFY(back->isEnabled());
    back->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
    for (int i = 0; i < p->pageCount(); ++i)
        QCOMPARE(p->masterObjectsForPage(i).size(), 1);

    // A master object is not selectable from the page — it belongs to the
    // master (UI spec §13.4).
    w.canvas()->setSelection({onMaster});
    QVERIFY(w.canvas()->selection().isEmpty());
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QVERIFY(w.canvas()->selection().isEmpty());

    // Double-clicking it takes an editable copy onto this page, and leaves the
    // master alone.
    QTest::mouseDClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                       w.canvas()->toViewport(QPointF(80, 60)).toPoint());
    QApplication::processEvents();
    QCOMPARE(p->objectsOfPage(0).size(), 1);
    QCOMPARE(p->master(master)->objects.size(), 1);
    QVERIFY(p->isMasterObjectOverridden(0, onMaster));
    QCOMPARE(p->masterObjectsForPage(0).size(), 0);
    QCOMPARE(p->masterObjectsForPage(1).size(), 1);
    QCOMPARE(w.canvas()->selection().size(), 1);

    // The status bar says which master the page is on, and clicking it edits
    // that master (§13.5).
    QCOMPARE(w.statusText(QStringLiteral("Current master")), QStringLiteral("Master A"));
    auto *segment = w.findChild<QToolButton *>(QStringLiteral("status:Current master"));
    QVERIFY(segment);
    segment->click();
    QApplication::processEvents();
    QCOMPARE(p->editingMaster(), master);
    segment->click();
    QApplication::processEvents();
    QVERIFY(!p->isEditingMaster());
}

void MasterPageRow::aPageNumberFieldNumbersEveryPage()
{
    MainWindow w;
    w.resize(1440, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    p->addPages(3);
    const QString master = p->masters().first().id;
    w.editMaster(master);

    // Insert ▸ Page Number, on the master.
    QAction *insert = w.action(QStringLiteral("insert.page-number"));
    QVERIFY(insert);
    QVERIFY(insert->isEnabled());
    insert->trigger();
    QApplication::processEvents();
    QCOMPARE(p->master(master)->objects.size(), 1);
    const PageObject field = p->master(master)->objects.first();
    QCOMPARE(field.field, Field::PageNumber);

    w.editMaster(QString());
    // One object, a different number on every page.
    QCOMPARE(p->fieldText(Field::PageNumber, 0), QStringLiteral("1"));
    QCOMPARE(p->fieldText(Field::PageNumber, 3), QStringLiteral("4"));

    // Restarting the numbering in the middle changes what the field shows
    // without touching the field.
    Section section;
    section.start = true;
    section.continueNumbering = false;
    section.startNumber = 1;
    section.style = NumberStyle::RomanLower;
    p->setPageSection(2, section);
    QCOMPARE(p->pageNumberText(2), QStringLiteral("i"));
    QCOMPARE(p->pageNumberText(3), QStringLiteral("ii"));
    QCOMPARE(p->masterObjectsForPage(2).size(), 1);

    // And the window renders the page with the number on it: the field has to
    // reach the canvas, not just the model.
    p->setCurrentPageIndex(3);
    w.canvas()->zoomToFitPage();
    QApplication::processEvents();
    const QImage image = w.canvas()->viewport()->grab().toImage();
    QSet<QRgb> colours;
    for (int y = 0; y < image.height(); y += 2) {
        for (int x = 0; x < image.width(); x += 2)
            colours.insert(image.pixel(x, y));
    }
    QVERIFY(colours.size() > 3);

    // Insert ▸ Page Count is the other field.
    QAction *count = w.action(QStringLiteral("insert.page-count"));
    QVERIFY(count);
    count->trigger();
    QApplication::processEvents();
    QCOMPARE(p->objects().size(), 1);
    QCOMPARE(p->objects().first().field, Field::PageCount);
    QCOMPARE(p->fieldText(Field::PageCount, 3), QStringLiteral("4"));
}

// the layout, guides and setup dialogs
class PageSetupDialogRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theLayoutGuidesAndSetupDialogsAreReachable();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PageSetupDialogRow, "pages/PageSetupDialogRow", 670, 1);

void PageSetupDialogRow::theLayoutGuidesAndSetupDialogsAreReachable()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Each of §14.2, §14.3, §14.28, §14.29 and the Page Manager is reachable
    // and live. The dialogs themselves are modal, so what is asserted here is
    // that the command exists, is enabled, and is the one the specification
    // names — the behaviour behind each is covered in tst_model.
    for (const QString &id : {QStringLiteral("file.publication-setup"),
                              QStringLiteral("file.layout-guides"),
                              QStringLiteral("insert.headers-and-footers"),
                              QStringLiteral("insert.master-page"),
                              QStringLiteral("insert.page-number"),
                              QStringLiteral("insert.page-count"),
                              QStringLiteral("format.page-number-format"),
                              QStringLiteral("view.fit-spread"),
                              QStringLiteral("view.booklet-view"),
                              QStringLiteral("arrange.move-repeated-objects-to-master-page")}) {
        QAction *a = w.action(id);
        QVERIFY2(a, qPrintable(id));
        QVERIFY2(a->isEnabled(), qPrintable(id));
    }

    // §9.1's own controls, the publication's control surface.
    for (const QString &label : {QStringLiteral("Publication Setup"),
                                 QStringLiteral("Paper Size"),
                                 QStringLiteral("Layout Guides"),
                                 QStringLiteral("Dot Grid"),
                                 QStringLiteral("Baseline Grid"),
                                 QStringLiteral("Snapping"),
                                 QStringLiteral("Measurement Unit"),
                                 QStringLiteral("Edit Master Page"),
                                 QStringLiteral("Assign Master")}) {
        QWidget *control = w.findChild<QWidget *>(QStringLiteral("context:%1").arg(label));
        QVERIFY2(control, qPrintable(label));
        QVERIFY2(control->isEnabled(), qPrintable(label));
    }

    // Paper Size really does change the page.
    auto *paper = w.findChild<QComboBox *>(QStringLiteral("context:Paper Size"));
    QVERIFY(paper);
    const int a3 = paper->findData(QStringLiteral("a3"));
    QVERIFY(a3 >= 0);
    paper->setCurrentIndex(a3);
    Q_EMIT paper->activated(a3);
    QApplication::processEvents();
    QCOMPARE(w.publication()->setup().stockId, QStringLiteral("a3"));
    QVERIFY(qAbs(w.publication()->setup().width
                 - Units::pointsFrom(297, Units::Unit::Millimetres))
            < 0.01);

    // And the orientation control turns it.
    auto *orientation = qobject_cast<QToolButton *>(
        w.findChild<QWidget *>(QStringLiteral("context:Publication Orientation")));
    QVERIFY(orientation);
    QVERIFY(orientation->isEnabled());
    orientation->click();
    QApplication::processEvents();
    QVERIFY(w.publication()->setup().isLandscape());
}

// §14.44 Resize Publication (JAN-1082)
class ResizePublicationRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void resizePublicationMakesACopyOrChangesThisOne();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ResizePublicationRow, "pages/ResizePublicationRow", 675, 1);

void ResizePublicationRow::resizePublicationMakesACopyOrChangesThisOne()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *original = w.publication();
    const QString rect = addRect(original, QRectF(100, 100, 200, 100));
    original->setModified(false);
    const QJsonObject before = original->toJson();
    const QSizeF a4 = original->setup().size();

    QAction *resize = w.action(QStringLiteral("file.resize-publication"));
    QVERIFY(resize);
    QVERIFY(resize->isEnabled());
    QCOMPARE(resize->text(), QStringLiteral("Resize Publication…"));

    // Choose a size and answer the dialog the way a person would.
    const auto answer = [&](const QString &stockId, bool landscape, bool copy) {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("resizePublicationDialog"));
        QVERIFY(dialog);
        auto *stock = dialog->findChild<QComboBox *>(QStringLiteral("resizeStock"));
        QVERIFY(stock);
        if (landscape)
            dialog->findChild<QRadioButton *>(QStringLiteral("resizeLandscape"))->setChecked(true);
        stock->setCurrentIndex(stock->findData(stockId));
        dialog->findChild<QRadioButton *>(QString::fromLatin1(copy ? "resizeCopy" : "resizeThis"))
            ->setChecked(true);
        auto *summary = dialog->findChild<QLabel *>(QStringLiteral("resizeSummary"));
        QVERIFY(summary && summary->text().startsWith(QStringLiteral("Everything is scaled")));
        dialog->accept();
    };

    // The copy is the default, and it leaves this publication exactly as it
    // was: not one byte of it changes and it is not even marked modified.
    const QWidgetList tops = QApplication::topLevelWidgets();
    const QSet<QWidget *> windowsBefore(tops.cbegin(), tops.cend());
    QTimer::singleShot(0, &w, [&] { answer(QStringLiteral("letter"), true, true); });
    resize->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication(), original);
    QCOMPARE(original->toJson(), before);
    QVERIFY(!original->isModified());

    MainWindow *copyWindow = nullptr;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (!windowsBefore.contains(top))
            if (auto *mw = qobject_cast<MainWindow *>(top))
                copyWindow = mw;
    QVERIFY2(copyWindow, "no window opened for the copy");
    QScopedPointer<MainWindow> closeCopy(copyWindow);
    Publication *copy = copyWindow->publication();
    QVERIFY(copy != original);
    QCOMPARE(copy->setup().size(), QSizeF(792, 612));
    QCOMPARE(copy->setup().stockId, QStringLiteral("letter"));
    QVERIFY(copy->filePath().isEmpty());
    QVERIFY(copy->isModified());
    QVERIFY2(copy->name().endsWith(QStringLiteral("(Letter landscape)")),
             qPrintable(copy->name()));
    const PageObject *scaled = copy->object(rect);
    QVERIFY(scaled);
    QVERIFY(qAbs(scaled->box.width() / scaled->box.height() - 2.0) < 1e-9);
    QVERIFY(qAbs(scaled->box.width() - 200 * 612 / a4.height()) < 1e-6);

    // "Resize this publication" changes it in place, as one undo entry.
    QTimer::singleShot(0, &w, [&] { answer(QStringLiteral("a5"), false, false); });
    resize->trigger();
    QApplication::processEvents();
    QCOMPARE(w.publication(), original);
    QCOMPARE(original->setup().stockId, QStringLiteral("a5"));
    QVERIFY(original->object(rect)->box.width() < 150);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Resize Publication"));
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(original->setup().size(), a4);
    QCOMPARE(original->object(rect)->box, QRectF(100, 100, 200, 100));
}

// a long publication, still responsive
class LongPublicationRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aLongPublicationStaysResponsive();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(LongPublicationRow, "pages/LongPublicationRow", 680, 1);

void LongPublicationRow::aLongPublicationStaysResponsive()
{
    // The canvas converts a point from page to viewport coordinates once per
    // point painted, and that conversion needs the current page's offset in
    // the layout. Working the layout out each time would impose a hundred-page
    // booklet thousands of times a frame, so it is cached — and this is what
    // notices when the cache goes away.
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Publication *p = w.publication();
    PageSetup setup = p->setup();
    const Doc::Impose::Stock *a5 = Doc::Impose::stock(QStringLiteral("a5"));
    QVERIFY(a5);
    setup.applyStock(*a5);
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    setup.kind = Doc::Impose::Kind::Booklet;
    p->setSetup(setup);
    p->addPages(99);
    QCOMPARE(p->pageCount(), 100);

    // Something on every page, so the paint has real work to do.
    for (int i = 0; i < p->pageCount(); ++i) {
        p->setCurrentPageIndex(i);
        addRect(p, QRectF(20, 20, 100, 60));
    }
    p->setCurrentPageIndex(0);

    w.action(QStringLiteral("view.booklet-view"))->setChecked(true);
    QApplication::processEvents();
    QCOMPARE(w.canvas()->sheetRects().size(), 50);
    QCOMPARE(w.canvas()->placements().size(), 100);

    QElapsedTimer timer;
    timer.start();
    w.canvas()->zoomToFitSpread();
    for (int frame = 0; frame < 3; ++frame) {
        w.canvas()->viewport()->repaint();
        QApplication::processEvents();
    }
    const qint64 elapsed = timer.elapsed();
    // Generous: this is a cliff detector, not a benchmark. Without the cache
    // the same three frames take minutes.
    QVERIFY2(elapsed < 5000,
             qPrintable(QStringLiteral("three booklet frames of a 100-page "
                                       "publication took %1 ms")
                            .arg(elapsed)));
}

#include "pages.moc"

// the output: preflight, print, preview and publish (parity J)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include "ui/SocialDialogs.h"

#include <QJsonArray>
#include <QLabel>
#include <QRegularExpression>
#include <QTextBrowser>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QToolButton>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScopeGuard>
#include <QTemporaryDir>

// the File menu's output commands
class OutputCommandRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFileMenusOutputCommandsAreAllLive();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(OutputCommandRow, "output/OutputCommandRow", 1910, 1);

void OutputCommandRow::theFileMenusOutputCommandsAreAllLive()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Every command parity section J names is wired, and none of them still
    // says it is waiting for a later phase.
    const QStringList ids{QStringLiteral("file.preflight-check"),
                          QStringLiteral("file.print"),
                          QStringLiteral("file.print-pdf-preview"),
                          QStringLiteral("file.export.pdf"),
                          QStringLiteral("file.export.picture"),
                          QStringLiteral("file.export.ebook"),
                          QStringLiteral("file.export.eps"),
                          QStringLiteral("file.export.for-canva"),
                          QStringLiteral("file.import.from-canva"),
                          QStringLiteral("file.collect-for-output"),
                          QStringLiteral("file.send-by-email")};
    for (const QString &id : ids) {
        QAction *action = w.action(id);
        QVERIFY2(action, qPrintable(id));
        QVERIFY2(w.isImplemented(id), qPrintable(id));
        QVERIFY2(action->isEnabled(), qPrintable(id));
        QVERIFY2(!action->toolTip().contains(QStringLiteral("P8")),
                 qPrintable(id + QStringLiteral(": ") + action->toolTip()));
    }
}

// File ▸ Publish (JAN-995; moved under File by JAN-1012)
class PublishMenuRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void publishIsTheFileItemAfterSendByEmailAndBothItemsAreLive();
    void publishToSocialMediaRendersThePagesAndHandsTheJobOver();
    void withNoAccountsEveryNetworkIsStillOnShow();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PublishMenuRow, "output/PublishMenuRow", 1915, 3);

void PublishMenuRow::publishIsTheFileItemAfterSendByEmailAndBothItemsAreLive()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // JAN-1012: Jan, 24 Dec — "move the publish feature from the top right of
    // the menu bar to inside the 'file' menu, after 'send by email'". So: no
    // Publish title on the bar, no Publish button at its end, and File holds
    // a Publish submenu as the item straight after Send by Email.
    QStringList titles;
    for (QAction *a : w.menuBar()->actions())
        titles << a->text().remove(QLatin1Char('&'));
    QVERIFY2(!titles.contains(QStringLiteral("Publish")), qPrintable(titles.join(QLatin1Char(','))));
    QVERIFY(!w.menuBar()->findChild<QToolButton *>(QStringLiteral("publishButton")));

    QMenu *file = nullptr;
    for (QAction *a : w.menuBar()->actions())
        if (a->text().remove(QLatin1Char('&')) == QLatin1String("File"))
            file = a->menu();
    QVERIFY(file);
    QList<QAction *> items;
    for (QAction *a : file->actions())
        if (!a->isSeparator())
            items << a;
    const int email = items.indexOf(w.action(QStringLiteral("file.send-by-email")));
    QVERIFY(email >= 0);
    QVERIFY(email + 1 < items.size());
    QAction *publish = items.at(email + 1);
    QCOMPARE(publish->text().remove(QLatin1Char('&')), QStringLiteral("Publish"));
    QVERIFY(publish->menu());
    // Nothing between them, not even a separator.
    QCOMPARE(file->actions().indexOf(publish),
             file->actions().indexOf(w.action(QStringLiteral("file.send-by-email"))) + 1);
    QCOMPARE(publish->menu()->actions(),
             (QList<QAction *>{w.action(QStringLiteral("file.publish.publish-to-social-media")),
                               w.action(QStringLiteral("file.publish.open-social-scheduler"))}));

    for (const QString &id : {QStringLiteral("file.publish.publish-to-social-media"),
                              QStringLiteral("file.publish.open-social-scheduler")}) {
        QAction *action = w.action(id);
        QVERIFY2(action, qPrintable(id));
        QVERIFY2(w.isImplemented(id), qPrintable(id));
        QVERIFY2(action->isEnabled(), qPrintable(id));
        // An authored sentence, not the label again.
        QVERIFY2(action->toolTip().size() > action->text().size() + 10,
                 qPrintable(id + QStringLiteral(": ") + action->toolTip()));
    }
}

void PublishMenuRow::withNoAccountsEveryNetworkIsStillOnShow()
{
#ifdef Q_OS_WIN
    QSKIP("the stand-in socialscheduler is a #!/bin/sh script, which Windows cannot run "
          "(JAN-1145)");
#endif
    // JAN-1003 a, Jan: "I don't see the Publish options I asked for". With no
    // account connected the dialog listed nothing under Post to and previewed
    // two networks of the eight. Every network is listed now, greyed, and
    // previewed, and Post Now waits for an account.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fake = dir.filePath(QStringLiteral("socialscheduler"));
    {
        QFile f(fake);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\n"
                "case \"$1\" in\n"
                "--accounts-json) printf '%s' '{\"accounts\":[],\"platforms\":{"
                "\"mastodon\":{\"label\":\"Mastodon\",\"limit\":500,\"maxImages\":4},"
                "\"instagram\":{\"label\":\"Instagram\",\"limit\":2200,\"maxImages\":10},"
                "\"x\":{\"label\":\"X\",\"limit\":280,\"maxImages\":4}},\"background\":\"off\"}' ;;\n"
                "esac\n");
    }
    QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("PAGEDESIGNER_SOCIALSCHEDULER", fake.toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("PAGEDESIGNER_SOCIALSCHEDULER"); });

    MainWindow w;
    SocialDialogs::PublishDialog d(&w, w.publication());
    auto *list = d.findChild<QListWidget *>();
    QVERIFY(list);
    QStringList rows;
    for (int i = 0; i < list->count(); ++i)
        rows << list->item(i)->text();
    QCOMPARE(rows.size(), 3);
    for (const QString &row : rows)
        QVERIFY2(row.endsWith(QStringLiteral("not connected")), qPrintable(row));
    for (const char *network : {"mastodon", "instagram", "x"})
        QVERIFY2(d.findChild<QLabel *>(QStringLiteral("socialCount-%1").arg(QLatin1String(network))),
                 network);
    QVERIFY(d.findChild<QPushButton *>(QStringLiteral("socialConnectAccounts")));
    bool postNow = false;
    for (QPushButton *b : d.findChildren<QPushButton *>())
        if (b->text() == QStringLiteral("Post Now")) {
            postNow = true;
            QVERIFY(!b->isEnabled());
        }
    QVERIFY(postNow);
}

void PublishMenuRow::publishToSocialMediaRendersThePagesAndHandsTheJobOver()
{
#ifdef Q_OS_WIN
    QSKIP("the stand-in socialscheduler is a #!/bin/sh script, which Windows cannot run "
          "(JAN-1145)");
#endif
    // A stand-in `socialscheduler`: it lists two accounts and, on --submit,
    // keeps the job and answers the way the real one does. Never the real
    // one — that would post from whatever accounts this machine has.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString fake = dir.filePath(QStringLiteral("socialscheduler"));
    {
        QFile f(fake);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QStringLiteral(
                    "#!/bin/sh\n"
                    "case \"$1\" in\n"
                    "--accounts-json) printf '%s' '{\"accounts\":[{\"id\":\"m1\",\"platform\":\"mastodon\",\"name\":\"@a@x\"},"
                    "{\"id\":\"b1\",\"platform\":\"bluesky\",\"name\":\"@a.bsky.social\"}],"
                    "\"platforms\":{\"mastodon\":{\"label\":\"Mastodon\",\"limit\":500,\"maxImages\":4},"
                    "\"bluesky\":{\"label\":\"Bluesky\",\"limit\":300,\"maxImages\":4}},\"background\":\"active\"}' ;;\n"
                    "--submit) cp \"$2\" '%1/submitted.json'; printf '%s' '{\"id\":\"p\",\"status\":\"sent\","
                    "\"results\":{\"m1\":{\"ok\":true,\"url\":\"https://x/1\"},\"b1\":{\"ok\":true,\"url\":\"https://bsky.app/p\"}}}' ;;\n"
                    "esac\n")
                    .arg(dir.path())
                    .toUtf8());
    }
    QFile::setPermissions(fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("PAGEDESIGNER_SOCIALSCHEDULER", fake.toUtf8());
    const auto restore = qScopeGuard([] { qunsetenv("PAGEDESIGNER_SOCIALSCHEDULER"); });

    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    p->addPages(1);
    p->setCurrentPageIndex(0);
    Doc::PageObject title;
    title.type = Doc::ObjectType::ArtisticText;
    title.box = QRectF(40, 40, 300, 60);
    title.text = QStringLiteral("Winter Fair");
    p->addObject(title);

    SocialDialogs::PublishDialog d(&w, p);
    QCOMPARE(d.schedulerState().value(QStringLiteral("accounts")).toArray().size(), 2);
    QCOMPARE(d.pages(), QList<int>{0});
    // The preview counts against each chosen platform's own limit.
    QVERIFY(d.findChild<QLabel *>(QStringLiteral("socialCount-mastodon")));
    QVERIFY(d.findChild<QLabel *>(QStringLiteral("socialCount-bluesky")));
    auto *caption = d.findChild<QPlainTextEdit *>(QStringLiteral("socialCaption"));
    QVERIFY(caption);
    caption->setPlainText(QString(301, QLatin1Char('a')));
    QVERIFY(d.findChild<QLabel *>(QStringLiteral("socialCount-bluesky"))->property("over").toBool());
    QVERIFY(!d.findChild<QLabel *>(QStringLiteral("socialCount-mastodon"))->property("over").toBool());
    caption->setPlainText(QStringLiteral("Come to the fair"));
    d.findChild<QLineEdit *>(QStringLiteral("socialHashtags"))->setText(QStringLiteral("#fair crafts"));

    const QString message = d.send(QStringLiteral("now"));
    QVERIFY2(message.startsWith(QStringLiteral("Posted.")), qPrintable(message));
    QVERIFY2(message.contains(QStringLiteral("https://bsky.app/p")), qPrintable(message));

    QFile submitted(dir.filePath(QStringLiteral("submitted.json")));
    QVERIFY(submitted.open(QIODevice::ReadOnly));
    const QJsonObject job = QJsonDocument::fromJson(submitted.readAll()).object();
    QCOMPARE(job.value(QStringLiteral("when")).toString(), QStringLiteral("now"));
    QCOMPARE(job.value(QStringLiteral("text")).toString(), QStringLiteral("Come to the fair"));
    QCOMPARE(job.value(QStringLiteral("hashtags")).toArray().size(), 2);
    QCOMPARE(job.value(QStringLiteral("accounts")).toArray().size(), 2);
    const QJsonArray media = job.value(QStringLiteral("media")).toArray();
    QCOMPARE(media.size(), 1);
    const QJsonObject m = media.first().toObject();
    QVERIFY2(m.value(QStringLiteral("alt")).toString().contains(QStringLiteral("Winter Fair")),
             qPrintable(m.value(QStringLiteral("alt")).toString()));
    const QImage picture(m.value(QStringLiteral("path")).toString());
    QCOMPARE(picture.size(), Out::socialSizes().first().pixels);
}

// the preflight dialog and the preflight panel
class PreflightRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePreflightDialogClicksThroughToTheObject();
    void thePreflightPanelFiltersFixesAndGoesToTheObject();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PreflightRow, "output/PreflightRow", 1920, 2);

void PreflightRow::thePreflightDialogClicksThroughToTheObject()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    p->addPages(2);
    p->setCurrentPageIndex(2);
    // A fault with an object behind it, on a page that is not the one on
    // screen — so that clicking through has somewhere to go.
    Doc::PageObject stray;
    stray.type = Doc::ObjectType::Rectangle;
    stray.name = QStringLiteral("Stray");
    stray.box = QRectF(2000, 2000, 40, 40);
    stray.fill = Ink::Fill::solid(Ink::Colour::cmyk(0, 0, 0, 1));
    const QString strayId = p->addObject(stray);
    p->setCurrentPageIndex(0);

    w.action(QStringLiteral("file.preflight-check"))->trigger();
    auto *dialog = w.findChild<OutputDialogs::PreflightDialog *>();
    QVERIFY(dialog);
    QVERIFY(dialog->isVisible());
    QVERIFY(dialog->report().issues.size() > 0);

    // Find the row for the stray object, the way the dialog shows it.
    QTreeWidgetItem *row = nullptr;
    QTreeWidget *tree = dialog->tree();
    for (int i = 0; i < tree->topLevelItemCount() && !row; ++i) {
        QTreeWidgetItem *group = tree->topLevelItem(i);
        for (int j = 0; j < group->childCount(); ++j)
            if (group->child(j)->data(0, Qt::UserRole).toString() == strayId)
                row = group->child(j);
    }
    QVERIFY2(row, "the preflight report has no row for the object at fault");
    QCOMPARE(row->text(1), QStringLiteral("Page 3"));

    // Activating it is what a double-click does, and it must turn the page
    // and select the object. This is parity J's "clickable through to the
    // object", driven the way a user drives it.
    tree->setCurrentItem(row);
    Q_EMIT tree->itemActivated(row, 0);
    QCOMPARE(p->currentPageIndex(), 2);
    QCOMPARE(w.canvas()->selection(), QStringList{strayId});

    // And the report follows the publication: fixing the fault takes the row
    // away without anyone asking it to look again.
    p->removeObject(strayId); // the click-through left the page it is on current
    QVERIFY(!p->object(strayId));
    const auto stillThere = [dialog, strayId] {
        for (const Out::Issue &issue : dialog->report().issues)
            if (issue.objectId == strayId)
                return true;
        return false;
    };
    // Not a count: taking the object away empties its page, so one issue
    // goes and a "this page is blank" note arrives in its place. What has to
    // be true is that the object's own row is gone.
    QTRY_VERIFY(!stillThere());
    dialog->close();
}

void PreflightRow::thePreflightPanelFiltersFixesAndGoesToTheObject()
{
    MainWindow w;
    w.resize(1366, 900);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<PreflightPanel *>();
    QVERIFY2(panel, "the specification puts a Preflight panel in group 1");

    // A publication with nothing wrong with it has nothing to say — which is
    // the thing that makes a panel worth looking at. The application's own
    // default text colour used to trip the RGB-in-a-CMYK-job check on every
    // frame; `Ink::Colour::defaultInk()` is greyscale so that it does not.
    Doc::Publication *p = w.publication();
    const QString clean = p->addTextFrame(QRectF(60, 60, 200, 40));
    Text::Story story = *p->story(p->storyIdForFrame(clean));
    story.paragraphs.clear();
    Text::Paragraph words;
    words.text = QStringLiteral("Nothing wrong with this.");
    words.normalise();
    story.paragraphs.append(words);
    p->setStory(story);
    panel->refresh();
    for (const Out::Issue &issue : panel->report().issues)
        QVERIFY2(issue.severity == Out::Severity::Info,
                 qPrintable(QStringLiteral("[%1] %2").arg(issue.code, issue.message)));

    // Now a fault with exactly one obvious fix: a quarter-point rule.
    Doc::PageObject thin;
    thin.type = Doc::ObjectType::Line;
    thin.name = QStringLiteral("Rule");
    thin.box = QRectF(60, 200, 300, 0.1);
    thin.line = Ink::Stroke::solid(Ink::Colour::defaultInk(), 0.1);
    const QString ruleId = p->addObject(thin);
    QTRY_VERIFY(panel->report().warnings() > 0);

    QTreeWidget *tree = panel->tree();
    QTreeWidgetItem *row = nullptr;
    for (int i = 0; i < tree->topLevelItemCount() && !row; ++i)
        for (int j = 0; j < tree->topLevelItem(i)->childCount(); ++j)
            if (tree->topLevelItem(i)->child(j)->text(0).contains(QStringLiteral("0.10pt")))
                row = tree->topLevelItem(i)->child(j);
    QVERIFY2(row, "the hairline warning is not in the panel");
    tree->setCurrentItem(row);

    // Go to Object turns the page and selects it.
    auto *goTo =
        panel->findChild<QToolButton *>(QStringLiteral("panel:preflight:Go to Object"));
    QVERIFY(goTo && goTo->isEnabled());
    goTo->click();
    QCOMPARE(w.canvas()->selection(), QStringList{ruleId});

    // Fix is enabled for this one, says what it will do, and does it as one
    // undo entry.
    auto *fix = panel->findChild<QToolButton *>(QStringLiteral("panel:preflight:Fix"));
    QVERIFY(fix);
    QVERIFY2(fix->isEnabled(), qPrintable(fix->toolTip()));
    QCOMPARE(fix->toolTip(), PreflightPanel::fixDescription(QStringLiteral("geometry.hairline")));
    const int depth = w.undoStack()->count();
    fix->click();
    QVERIFY(p->object(ruleId)->line.hairline);
    QCOMPARE(w.undoStack()->count(), depth + 1);
    w.action(QStringLiteral("edit.undo"))->trigger();
    QVERIFY(!p->object(ruleId)->line.hairline);
    w.action(QStringLiteral("edit.redo"))->trigger();

    // And a kind with no single obvious fix leaves the button alone rather
    // than guessing.
    Doc::PageObject stray;
    stray.type = Doc::ObjectType::Rectangle;
    stray.box = QRectF(4000, 4000, 40, 40);
    stray.fill = Ink::Fill::solid(Ink::Colour::defaultInk());
    const QString strayId = p->addObject(stray);
    QTreeWidgetItem *offPage = nullptr;
    QTRY_VERIFY([&] {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            for (int j = 0; j < tree->topLevelItem(i)->childCount(); ++j)
                if (tree->topLevelItem(i)->child(j)->text(0).contains(QStringLiteral("off page"))) {
                    offPage = tree->topLevelItem(i)->child(j);
                    return true;
                }
        return false;
    }());
    tree->setCurrentItem(offPage);
    QVERIFY(!fix->isEnabled());
    QVERIFY(PreflightPanel::fixDescription(QStringLiteral("geometry.off-page")).isEmpty());
    p->removeObject(strayId);

    // The severity filter is the specified Errors / Warnings / All.
    auto *severity =
        panel->findChild<QComboBox *>(QStringLiteral("panel:preflight:Severity Filter"));
    QVERIFY(severity);
    QCOMPARE(severity->count(), 3);
    severity->setCurrentIndex(0); // Errors
    for (int i = 0; i < tree->topLevelItemCount(); ++i)
        QVERIFY(tree->topLevelItem(i)->text(0).startsWith(QStringLiteral("Error")));
}

// the print preview, and the merge records in it
class PrintPreviewRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void thePrintPreviewIsAModeWithItsOwnToolbars();
    void thePreviewStepsThroughTheMergeRecords();
    void openingAPublicationFromThePreviewGoesBackToThePage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PrintPreviewRow, "output/PrintPreviewRow", 1930, 3);

void PrintPreviewRow::thePrintPreviewIsAModeWithItsOwnToolbars()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Doc::PageSetup setup = p->setup();
    setup.kind = Doc::Impose::Kind::Booklet;
    setup.imposition = Doc::Impose::Mode::SideFoldBooklet;
    p->setSetup(setup);
    p->addPages(7); // eight pages: two sheets of paper, four sides
    for (int page = 0; page < p->pageCount(); ++page) {
        p->setCurrentPageIndex(page);
        Doc::PageObject block;
        block.type = Doc::ObjectType::Rectangle;
        block.box = QRectF(40, 40 + page * 4, 160, 90);
        block.fill = Ink::Fill::solid(Ink::Colour::cmyk(0.6, 0.1, 0, 0));
        p->addObject(block);
    }
    p->setCurrentPageIndex(0);

    QVERIFY(!w.findChild<PrintPreview *>());
    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    auto *preview = w.findChild<PrintPreview *>();
    QVERIFY(preview);
    QTRY_VERIFY(preview->isVisible());
    // It replaces the canvas: §14.27 is explicit that it is a mode and not a
    // window on top of one.
    QVERIFY(!w.canvas()->isVisible());

    // The five toolbars §14.27 lists are there, and the merge one is hidden
    // because this publication has no merge to step through.
    for (const QString &id : {QStringLiteral("preview.imposition"),
                              QStringLiteral("preview.page-marks"),
                              QStringLiteral("preview.margins"),
                              QStringLiteral("preview.printer"),
                              QStringLiteral("preview.merge"),
                              QStringLiteral("preview.navigation")})
        QVERIFY2(preview->toolBar(id), qPrintable(id));
    QVERIFY(!preview->toolBar(QStringLiteral("preview.merge"))->isVisible());

    // Eight pages, saddle-stitched: four sides of two sheets of paper, and
    // the first carries pages 8 and 1 — which is the imposition, not the
    // preview's own idea of one.
    QCOMPARE(preview->sheetCount(), 4);
    QVERIFY(preview->caption().contains(QStringLiteral("Sheet 1 of 4")));
    QVERIFY2(preview->caption().contains(QStringLiteral("Pages 8, 1")),
             qPrintable(preview->caption()));

    // The navigation bar steps sheets.
    preview->findChild<QAction *>(QStringLiteral("previewNext"))->trigger();
    QCOMPARE(preview->currentSheet(), 1);
    preview->findChild<QAction *>(QStringLiteral("previewLast"))->trigger();
    QCOMPARE(preview->currentSheet(), 3);
    preview->findChild<QAction *>(QStringLiteral("previewFirst"))->trigger();
    QCOMPARE(preview->currentSheet(), 0);

    // There is ink on the sheet, and it is the page's.
    const QImage sheet = preview->renderSheet(0, 300);
    QVERIFY(!sheet.isNull());
    int inked = 0;
    for (int y = 0; y < sheet.height(); ++y)
        for (int x = 0; x < sheet.width(); ++x)
            if (qGray(sheet.pixel(x, y)) < 250)
                ++inked;
    QVERIFY2(inked > 500, "the preview drew an empty sheet");

    // The marks need room outside the trim, so turning them off shrinks the
    // paper — the preview is reading the job rather than drawing decoration
    // over a fixed sheet. The window opens the preview with press marks on,
    // because this is a bled CMYK publication.
    const QString withMarks = preview->caption();
    QVERIFY(preview->job().marks.any());
    for (const QString &mark : {QStringLiteral("previewMarkCrop"),
                                QStringLiteral("previewMarkRegistration"),
                                QStringLiteral("previewMarkColourBars"),
                                QStringLiteral("previewMarkInformation"),
                                QStringLiteral("previewMarkBleed")})
        preview->findChild<QAction *>(mark)->setChecked(false);
    QCOMPARE(preview->job().marks.room(), 0.0);
    QVERIFY2(preview->caption() != withMarks, qPrintable(preview->caption()));
    QVERIFY(preview->caption().contains(QStringLiteral("Sheet 1 of 4")));
    preview->findChild<QAction *>(QStringLiteral("previewMarkCrop"))->setChecked(true);
    QVERIFY(preview->job().marks.room() > 0);

    // The Imposition toolbar overrides the page setup, which `X5` p. 249 is
    // explicit is allowed: N-up prints the same eight pages on fewer sheets.
    auto *mode = preview->findChild<QComboBox *>(QStringLiteral("previewImposition"));
    QVERIFY(mode);
    // The named setups §14.27 lists, not the modes behind them, and the one
    // showing is the publication's own.
    QCOMPARE(mode->currentData().toString(), QStringLiteral("booklet"));
    for (const QString &name : {QStringLiteral("Standard"), QStringLiteral("Tiled"),
                                QStringLiteral("Business card"), QStringLiteral("Label"),
                                QStringLiteral("Gatefold"), QStringLiteral("Z-fold")})
        QVERIFY2(mode->findText(name) >= 0, qPrintable(name));
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    mode->setCurrentIndex(mode->findData(QStringLiteral("n-up")));
    auto *across = preview->findChild<QSpinBox *>(QStringLiteral("previewAcross"));
    auto *down = preview->findChild<QSpinBox *>(QStringLiteral("previewDown"));
    // The grid controls belong to N-up and step-and-repeat and to nothing
    // else — §14.27's Imposition toolbar changes with the mode, which is
    // what makes it a context toolbar by another name. The *action* carries
    // the visibility; hiding the widget would leave the toolbar's slot
    // behind as a gap.
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    across->setValue(2);
    down->setValue(2);
    QCOMPARE(preview->sheetCount(), 2); // eight pages, four to a sheet
    // The gutters and the part-used label sheet belong to a grid too, and to
    // nothing else; the tile overlap belongs to tiling alone.
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewGapXSlot"))->isVisible());
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewSkipSlot"))->isVisible());
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewOverlapSlot"))->isVisible());

    // Large publications, which is the other half of the parity line: an A4
    // page tiled onto smaller paper. Tiling is the one imposition that cannot
    // work a sheet out for itself, so choosing it takes the default paper
    // rather than leaving the preview with nothing on it, and the Sheet
    // control is where other paper is named.
    auto *sheetBox = preview->findChild<QComboBox *>(QStringLiteral("previewSheet"));
    QVERIFY(sheetBox);
    mode->setCurrentIndex(mode->findData(QStringLiteral("tiled")));
    QVERIFY(preview->findChild<QAction *>(QStringLiteral("previewOverlapSlot"))->isVisible());
    QVERIFY(!preview->findChild<QAction *>(QStringLiteral("previewAcrossSlot"))->isVisible());
    QCOMPARE(sheetBox->currentText(), QStringLiteral("A4"));
    QCOMPARE(preview->sheetCount(), 8); // A4 onto A4 is one tile a page
    sheetBox->setCurrentIndex(sheetBox->findText(QStringLiteral("A5")));
    QCOMPARE(preview->sheetCount(), 32); // four tiles of each of the eight pages
    // Four *different* tiles: a preview that showed the same sheet four times
    // would be a printer that did.
    QVERIFY(!preview->renderSheet(0, 200).isNull());
    QVERIFY(preview->renderSheet(0, 200) != preview->renderSheet(1, 200));

    // An imposition that cannot be done says so where the sheet count goes,
    // rather than leaving "nothing to print" to be read as an empty range.
    mode->setCurrentIndex(mode->findData(QStringLiteral("n-up")));
    sheetBox->setCurrentIndex(sheetBox->findText(QStringLiteral("A4")));
    across->setValue(3);
    down->setValue(3);
    QCOMPARE(preview->sheetCount(), 0);
    QVERIFY2(preview->caption().contains(QStringLiteral("does not fit")),
             qPrintable(preview->caption()));
    mode->setCurrentIndex(mode->findData(QStringLiteral("booklet")));
    sheetBox->setCurrentIndex(0);
    QCOMPARE(preview->sheetCount(), 4);

    // Separations: one sheet per plate, and the plate is in the caption.
    auto *colour = preview->findChild<QComboBox *>(QStringLiteral("previewColour"));
    colour->setCurrentIndex(int(Out::ColourOutput::Separations));
    QVERIFY(preview->sheetCount() > 2);
    QVERIFY2(preview->caption().contains(QStringLiteral("Cyan")),
             qPrintable(preview->caption()));

    // Close Preview puts the canvas back.
    preview->findChild<QAction *>(QStringLiteral("previewClose"))->trigger();
    QTRY_VERIFY(w.canvas()->isVisible());
    QVERIFY(!preview->isVisible());
}

void PrintPreviewRow::thePreviewStepsThroughTheMergeRecords()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    const QString frame = p->addTextFrame(QRectF(40, 60, 300, 40));
    Text::Story story = *p->story(p->storyIdForFrame(frame));
    story.paragraphs.clear();
    Text::Paragraph paragraph;
    paragraph.text = QStringLiteral("Dear «Name»,");
    paragraph.normalise();
    story.paragraphs.append(paragraph);
    p->setStory(story);

    Content::MergeData data;
    data.fields = {QStringLiteral("Name")};
    data.records = {{QStringLiteral("Jan")}, {QStringLiteral("Ada")},
                    {QStringLiteral("Alan")}};
    data.selectAll();
    p->setMergeData(data);

    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    auto *preview = w.findChild<PrintPreview *>();
    QVERIFY(preview);
    // §14.27: the merge toolbar is hidden by default and appears when there
    // is a merge.
    QVERIFY(preview->toolBar(QStringLiteral("preview.merge"))->isVisible());
    // All records by default: one page each.
    QCOMPARE(preview->sheetCount(), 3);

    auto *record = preview->findChild<QSpinBox *>(QStringLiteral("previewRecord"));
    QVERIFY(record);
    QCOMPARE(record->maximum(), 3);
    record->setValue(2);
    QCOMPARE(preview->sheetCount(), 1);
    QVERIFY2(preview->caption().contains(QStringLiteral("record 2")),
             qPrintable(preview->caption()));
    preview->findChild<QAction *>(QStringLiteral("previewClose"))->trigger();
}

void PrintPreviewRow::openingAPublicationFromThePreviewGoesBackToThePage()
{
    // JAN-1037: File ▸ Open with the preview showing deleted the publication
    // the preview was still painting, and the next repaint read freed memory
    // (SIGSEGV in Out::paintSheetBody). The window has to leave the preview
    // and the preview has to let go before the old publication goes.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("other.pagc"));
    {
        MainWindow source;
        Doc::PageObject block;
        block.type = Doc::ObjectType::Rectangle;
        block.box = QRectF(40, 40, 160, 90);
        source.publication()->addObject(block);
        source.publication()->setFilePath(file);
        QVERIFY(source.save());
    }

    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    auto *preview = w.findChild<PrintPreview *>();
    QVERIFY(preview);
    QTRY_VERIFY(preview->isVisible());

    const QPointer<Doc::Publication> old = w.publication();
    w.publication()->setModified(false); // no Save Changes? question
    QVERIFY2(w.openFile(file), qPrintable(w.hintText()));
    // Let the old publication's deleteLater() run, then paint.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(old.isNull());

    // Painted first, before anything that would fail more politely: this is
    // the repaint that crashed, and grab() paints a hidden widget too.
    QVERIFY(!preview->grab().isNull());
    QVERIFY(!w.grab().isNull());
    QCOMPARE(preview->sheetCount(), 0);
    QVERIFY(!preview->isVisible());
    QTRY_VERIFY(w.canvas()->isVisible());
    QVERIFY(!w.action(QStringLiteral("file.print-pdf-preview"))->isChecked());

    // And going back into the preview shows the publication just opened.
    w.action(QStringLiteral("file.print-pdf-preview"))->trigger();
    QTRY_VERIFY(preview->isVisible());
    QCOMPARE(preview->sheetCount(), 1);
    QVERIFY(!preview->grab().isNull());
    preview->findChild<QAction *>(QStringLiteral("previewClose"))->trigger();
}

// a press-ready PDF
class PublishRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theWindowPublishesAPressReadyPdf();
    void thePublishDialogHasAPasswordExceptForPdfX();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PublishRow, "output/PublishRow", 1940, 2);

void PublishRow::theWindowPublishesAPressReadyPdf()
{
    // The whole of section J, end to end through the window's own models:
    // the page is laid out on the canvas, preflighted, previewed and
    // published, and the file that comes out is read back.
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    Doc::PageSetup setup = p->setup();
    setup.bleed = 8.5;
    p->setSetup(setup);
    Ink::Spot gold;
    gold.name = QStringLiteral("House Gold");
    gold.alternate = Ink::Colour::cmyk(0, 0.25, 0.95, 0.05);
    QVERIFY(p->defineInk(gold));

    Doc::PageObject panel;
    panel.type = Doc::ObjectType::Rectangle;
    panel.box = QRectF(-setup.bleed, -setup.bleed, setup.width + 2 * setup.bleed, 120);
    panel.fill = Ink::Fill::solid(Ink::Colour::spotInk(gold.name));
    p->addObject(panel);

    const Out::Report report = Out::run(p, Out::Profile::press());
    QCOMPARE(report.errors(), 0);

    const QString path = m_dir.filePath(QStringLiteral("window.pdf"));
    Out::Job job;
    job.printBleed = true;
    job.marks = Out::Marks::pressDefaults();
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::X4);
    options.title = p->name();
    const Out::PdfResult result = Out::publishPdf(p, job, options, path);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.spotInks, QStringList{QStringLiteral("House Gold")});

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.startsWith("%PDF-1.6"));
    QVERIFY(pdf.contains("/TrimBox"));
    QVERIFY(pdf.contains("OutputIntent"));
}

void PublishRow::thePublishDialogHasAPasswordExceptForPdfX()
{
    // JAN-1088: a Security tab with a password to open and a permissions
    // password; the permissions are only live with the second, and the PDF/X
    // profiles grey the whole tab out and say why.
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();

    bool seen = false;
    QTimer::singleShot(0, &w, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName() != QLatin1String("publishPdfDialog"))
            return;
        const auto done = qScopeGuard([dialog] { dialog->reject(); });
        auto *tabs = dialog->findChild<QTabWidget *>(QStringLiteral("pdfTabs"));
        auto *page = dialog->findChild<QWidget *>(QStringLiteral("pdfSecurity"));
        auto *open = dialog->findChild<QLineEdit *>(QStringLiteral("pdfOpenPassword"));
        auto *owner = dialog->findChild<QLineEdit *>(QStringLiteral("pdfPermissionsPassword"));
        auto *print = dialog->findChild<QCheckBox *>(QStringLiteral("pdfAllowPrinting"));
        auto *copy = dialog->findChild<QCheckBox *>(QStringLiteral("pdfAllowCopying"));
        auto *edit = dialog->findChild<QCheckBox *>(QStringLiteral("pdfAllowEditing"));
        auto *show = dialog->findChild<QCheckBox *>(QStringLiteral("pdfShowPasswords"));
        auto *why = dialog->findChild<QLabel *>(QStringLiteral("pdfSecurityWhy"));
        auto *profile = dialog->findChild<QComboBox *>(QStringLiteral("pdfProfile"));
        if (!tabs || !page || !open || !owner || !print || !copy || !edit || !show || !why
            || !profile)
            return;
        if (tabs->tabText(tabs->indexOf(page)) != QLatin1String("Security"))
            return;
        if (!Out::pdfEncryptionSupported()) {
            seen = !open->isEnabled() && why->text().contains(QStringLiteral("qpdf"));
            return;
        }
        // Standard or Press, which is where the dialog opens.
        if (!open->isEnabled() || !owner->isEnabled() || open->echoMode() != QLineEdit::Password)
            return;
        if (print->isEnabled() || copy->isEnabled() || edit->isEnabled())
            return;
        owner->setText(QStringLiteral("harbour master"));
        if (!print->isEnabled() || !copy->isEnabled() || !edit->isEnabled())
            return;
        show->setChecked(true);
        if (open->echoMode() != QLineEdit::Normal || owner->echoMode() != QLineEdit::Normal)
            return;
        profile->setCurrentIndex(profile->findData(int(Out::PdfProfile::X4)));
        if (open->isEnabled() || owner->isEnabled() || print->isEnabled())
            return;
        if (!why->text().contains(QStringLiteral("PDF/X")))
            return;
        profile->setCurrentIndex(profile->findData(int(Out::PdfProfile::Screen)));
        seen = open->isEnabled() && print->isEnabled();
    });
    const OutputDialogs::PdfChoice choice =
        OutputDialogs::publishPdf(&w, p, Out::Job::composite(), {});
    QVERIFY2(seen, "the Security tab did not behave");
    QVERIFY(!choice.accepted);
}


// speaker notes and View ▸ Present (JAN-1089)
class PresentRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theNotesFieldKeepsEachPagesNotes();
    void aPresentationRunsOnOneScreenAndOnTwo();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PresentRow, "output/PresentRow", 1950, 2);

void PresentRow::theNotesFieldKeepsEachPagesNotes()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    p->addPages(1);
    p->setCurrentPageIndex(0);

    QPlainTextEdit *field = w.findChild<QPlainTextEdit *>(QStringLiteral("pageNotes"));
    QVERIFY(field);
    QCOMPARE(field, w.pageNotes());
    QVERIFY(field->isVisible());
    QVERIFY(field->isEnabled());
    QVERIFY(field->toPlainText().isEmpty());

    // Typed, as a person types: one undo step for the run of typing.
    const int undoBefore = w.undoStack()->stack()->count();
    field->setFocus();
    QTest::keyClicks(field, QStringLiteral("Say hello"));
    QCOMPARE(p->page(0).notes, QStringLiteral("Say hello"));
    QCOMPARE(w.undoStack()->stack()->count(), undoBefore + 1);
    QCOMPARE(w.undoStack()->stack()->undoText(), QStringLiteral("Edit Notes"));

    // Each page has its own.
    p->setCurrentPageIndex(1);
    QVERIFY(field->toPlainText().isEmpty());
    QTest::keyClicks(field, QStringLiteral("Second"));
    QCOMPARE(p->page(1).notes, QStringLiteral("Second"));
    QCOMPARE(p->page(0).notes, QStringLiteral("Say hello"));
    p->setCurrentPageIndex(0);
    QCOMPARE(field->toPlainText(), QStringLiteral("Say hello"));

    // Undo takes the typing back out of the page and out of the field.
    p->setCurrentPageIndex(1);
    w.undoStack()->undo();
    QCOMPARE(p->page(1).notes, QString());
    QVERIFY(field->toPlainText().isEmpty());
    w.undoStack()->redo();
    QCOMPARE(field->toPlainText(), QStringLiteral("Second"));

    // A master has no notes of its own.
    p->setEditingMaster(p->page(0).masterId());
    QVERIFY(!field->isEnabled());
    p->setEditingMaster(QString());
    QVERIFY(field->isEnabled());

    // View ▸ Page Notes hides and shows the field.
    QVERIFY(w.isImplemented(QStringLiteral("view.page-notes")));
    QAction *toggle = w.action(QStringLiteral("view.page-notes"));
    QVERIFY(toggle && toggle->isCheckable() && toggle->isChecked());
    toggle->trigger();
    QVERIFY(!field->isVisible());
    toggle->trigger();
    QVERIFY(field->isVisible());

    // Saved and opened again in the window.
    const QString file = m_dir.filePath(QStringLiteral("notes.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, p, &error), qPrintable(error));
    MainWindow again;
    again.show();
    QVERIFY2(again.openFile(file), qPrintable(again.hintText()));
    QCOMPARE(again.publication()->page(0).notes, QStringLiteral("Say hello"));
    QCOMPARE(again.publication()->page(1).notes, QStringLiteral("Second"));
    // Straight after Open, without turning a page: the field is the notes
    // of the page the file opens on (the one it was saved on, page 2).
    QCOMPARE(again.publication()->currentPageIndex(), 1);
    QCOMPARE(again.pageNotes()->toPlainText(), QStringLiteral("Second"));
    again.publication()->setCurrentPageIndex(0);
    QCOMPARE(again.pageNotes()->toPlainText(), QStringLiteral("Say hello"));
}

void PresentRow::aPresentationRunsOnOneScreenAndOnTwo()
{
    MainWindow w;
    w.resize(1280, 820);
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Doc::Publication *p = w.publication();
    p->addPages(2);
    p->setPageNotes(0, QStringLiteral("Opening words"));
    p->setPageNotes(1, QStringLiteral("The middle"));
    p->setCurrentPageIndex(0);

    // --- One screen, from the menu: the page fills it; N shows the notes.
    QVERIFY(w.isImplemented(QStringLiteral("view.present")));
    QAction *present = w.action(QStringLiteral("view.present"));
    QVERIFY(present);
    QCOMPARE(present->shortcut(), QKeySequence(QStringLiteral("Shift+F5")));
    present->trigger();
    QPointer<Presenter> show = w.presenter();
    QVERIFY(show);
    QWidget *slide = show->slideWindow();
    QVERIFY(slide);
    QVERIFY(QTest::qWaitForWindowExposed(slide));
    QVERIFY(slide->isFullScreen());
    QVERIFY(!show->presenterWindow());
    QCOMPARE(show->page(), 0);

    // The audience sees the page: something inked on black.
    p->setCurrentPageIndex(0);
    const QImage shot = slide->grab().toImage();
    QCOMPARE(shot.pixelColor(2, shot.height() / 2), QColor(Qt::black));
    QCOMPARE(shot.pixelColor(shot.width() / 2, shot.height() / 2), QColor(Qt::white));

    QTest::keyClick(slide, Qt::Key_Right);
    QCOMPARE(show->page(), 1);
    QTest::mouseClick(slide, Qt::LeftButton, {}, slide->rect().center());
    QCOMPARE(show->page(), 2);
    QTest::keyClick(slide, Qt::Key_Left);
    QCOMPARE(show->page(), 1);
    QTest::mouseClick(slide, Qt::RightButton, {}, slide->rect().center());
    QCOMPARE(show->page(), 0);
    QTest::keyClick(slide, Qt::Key_End);
    QCOMPARE(show->page(), 2);
    QTest::keyClick(slide, Qt::Key_Right); // the end slide
    QCOMPARE(show->page(), 3);
    QTest::keyClick(slide, Qt::Key_Right); // and no further
    QCOMPARE(show->page(), 3);
    QTest::keyClick(slide, Qt::Key_Home);
    QCOMPARE(show->page(), 0);
    QTest::keyClick(slide, Qt::Key_Down);

    QVERIFY(!show->notesShown());
    QTest::keyClick(slide, Qt::Key_N);
    QVERIFY(show->notesShown());
    QTest::keyClick(slide, Qt::Key_N);
    QVERIFY(!show->notesShown());

    // Esc ends it, and the window is left on the page it ended on.
    QTest::keyClick(slide, Qt::Key_Escape);
    QTRY_VERIFY(!show);
    QVERIFY(!w.presenter());
    QCOMPARE(p->currentPageIndex(), 1);
    // Presenting changes nothing in the publication.
    QCOMPARE(p->page(0).notes, QStringLiteral("Opening words"));

    // --- Two screens: the presenter window has this page, the next one,
    // the notes, a timer and the clock; N does nothing to the audience's.
    w.present(0, nullptr, Presenter::Layout::TwoScreens);
    show = w.presenter();
    QVERIFY(show);
    QWidget *speaker = show->presenterWindow();
    QVERIFY(speaker);
    QVERIFY(QTest::qWaitForWindowExposed(speaker));
    QVERIFY(show->slideWindow()->isVisible());
    const auto notes = speaker->findChild<QTextBrowser *>(QStringLiteral("presenterNotes"));
    const auto position = speaker->findChild<QLabel *>(QStringLiteral("presenterPosition"));
    const auto elapsed = speaker->findChild<QLabel *>(QStringLiteral("presenterElapsed"));
    const auto clock = speaker->findChild<QLabel *>(QStringLiteral("presenterClock"));
    QVERIFY(notes && position && elapsed && clock);
    QVERIFY(speaker->findChild<QWidget *>(QStringLiteral("presenterCurrent")));
    QVERIFY(speaker->findChild<QWidget *>(QStringLiteral("presenterNext")));
    QCOMPARE(notes->toPlainText(), QStringLiteral("Opening words"));
    QCOMPARE(position->text(), QStringLiteral("Page 1 of 3"));
    QVERIFY(QRegularExpression(QStringLiteral("^\\d\\d:\\d\\d:\\d\\d$")).match(elapsed->text()).hasMatch());
    QVERIFY(QRegularExpression(QStringLiteral("^\\d\\d:\\d\\d$")).match(clock->text()).hasMatch());

    QTest::keyClick(speaker, Qt::Key_Space);
    QCOMPARE(show->page(), 1);
    QCOMPARE(notes->toPlainText(), QStringLiteral("The middle"));
    QCOMPARE(position->text(), QStringLiteral("Page 2 of 3"));
    QTest::keyClick(speaker, Qt::Key_N);
    QVERIFY(!show->notesShown());
    auto *nextButton = speaker->findChild<QPushButton *>(QStringLiteral("presenterNextPage"));
    QVERIFY(nextButton);
    nextButton->click();
    QCOMPARE(show->page(), 2);
    QCOMPARE(notes->toPlainText(), QString());

    auto *end = speaker->findChild<QPushButton *>(QStringLiteral("presenterEnd"));
    QVERIFY(end);
    end->click();
    QTRY_VERIFY(!show);
    QCOMPARE(p->currentPageIndex(), 2);
}

#include "output.moc"

// P4: hyperlinks, the bar and the manager
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

// §9.32: the Hyperlink tool, its bar and the manager
class HyperlinkRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theHyperlinkToolBarAndManagerGiveAndListEveryLink();
    void theHyperlinkDialogBrowsesForAFileRatherThanAskingForItToBeTyped();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(HyperlinkRow, "objects-links/HyperlinkRow", 1110, 2);

void HyperlinkRow::theHyperlinkToolBarAndManagerGiveAndListEveryLink()
{
    // Parity I's last line: "Hyperlink any object; a panel listing every
    // hyperlink in the publication". Three routes to one property, driven
    // here in the order a person meets them: the tool's click, §9.32's bar,
    // and the Hyperlink Manager that lists what both produced.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(2) > 0);
    QCOMPARE(p->pageCount(), 3);
    p->setCurrentPageIndex(0);

    const QString button = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 160, 60));
    // A named object, which is what §9.32's Anchor kind offers as a target.
    Doc::PageObject named = *p->object(button);
    named.name = QStringLiteral("Contact box");
    p->updateObject(named);

    // --- the tool: a click asks for the link ---------------------------
    chooseTool(&w, QStringLiteral("hyperlink"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("hyperlink"));
    // §9.32 is the bar the tool brings, because giving a link is a gesture
    // with the tool rather than a property of what happens to be selected.
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Target Kind")) != nullptr);
    QVERIFY(w.findChild<QComboBox *>(QStringLiteral("context:Target")) != nullptr);
    QVERIFY(w.findChild<QLineEdit *>(QStringLiteral("context:Tooltip")) != nullptr);

    w.undoStack()->clear();
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkDialog"));
        QVERIFY(dialog);
        auto *kind = dialog->findChild<QComboBox *>(QStringLiteral("linkKind"));
        auto *target = dialog->findChild<QComboBox *>(QStringLiteral("linkTarget"));
        auto *tooltip = dialog->findChild<QLineEdit *>(QStringLiteral("linkTooltip"));
        QVERIFY(kind && target && tooltip);
        // Page is the default kind, and the publication's three pages are the
        // targets of that kind.
        QCOMPARE(kind->currentData().toInt(), int(Doc::LinkKind::Page));
        QCOMPARE(target->count(), 3);
        target->setCurrentIndex(2);
        tooltip->setText(QStringLiteral("To the back page"));
        opened = true;
        dialog->accept();
    });
    QTest::mouseClick(w.canvas()->viewport(), Qt::LeftButton, Qt::NoModifier,
                      w.canvas()->toViewport(QPointF(160, 110)).toPoint());
    QApplication::processEvents();
    QVERIFY2(opened, "the Hyperlink tool's click did not ask for a link");
    QCOMPARE(w.canvas()->selection(), QStringList{button});
    QCOMPARE(p->object(button)->link, QStringLiteral("#3"));
    QCOMPARE(p->object(button)->linkTooltip, QStringLiteral("To the back page"));
    // One named undo entry, and an undo that leaves no half-set link behind.
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Hyperlink"));
    w.undoStack()->undo();
    QVERIFY(p->object(button)->link.isEmpty());
    QVERIFY(p->object(button)->linkTooltip.isEmpty());
    w.undoStack()->redo();
    QCOMPARE(p->object(button)->link, QStringLiteral("#3"));

    // --- §9.32's bar: the same operation, read off the row ----------------
    // An undo replaces the publication, so what was selected is reselected
    // the way a person would: by clicking it.
    w.canvas()->setSelection({button});
    QApplication::processEvents();
    auto *kind = w.findChild<QComboBox *>(QStringLiteral("context:Target Kind"));
    auto *target = w.findChild<QComboBox *>(QStringLiteral("context:Target"));
    auto *tooltip = w.findChild<QLineEdit *>(QStringLiteral("context:Tooltip"));
    auto *openIn = w.findChild<QComboBox *>(QStringLiteral("context:Open In"));
    auto *apply = w.findChild<QToolButton *>(QStringLiteral("context:Apply"));
    auto *remove = w.findChild<QToolButton *>(QStringLiteral("context:Remove Hyperlink"));
    QVERIFY(kind && target && tooltip && openIn && apply && remove);

    // Internet Page: the Target is typed rather than chosen, and Open In is
    // the one control the specification marks for this kind.
    QVERIFY(!openIn->isEnabled()); // Page, so far
    kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Internet)));
    QApplication::processEvents();
    QVERIFY(target->isEditable());
    QVERIFY(openIn->isEnabled());
    target->setCurrentText(QStringLiteral("example.com/news"));
    tooltip->setText(QStringLiteral("Our news page"));
    openIn->setCurrentIndex(1);
    apply->click();
    QApplication::processEvents();
    // A bare host is not a URL, so the bar completes it rather than writing a
    // link no reader can follow.
    QCOMPARE(p->object(button)->link, QStringLiteral("https://example.com/news"));
    QVERIFY(p->object(button)->linkNewWindow);

    // Anchor: the targets of that kind are the publication's named objects.
    kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Anchor)));
    QApplication::processEvents();
    QCOMPARE(target->count(), 1);
    QCOMPARE(target->itemText(0), QStringLiteral("Contact box"));

    // --- the Hyperlink Manager lists every link in the publication --------
    // A second link, on another page, so the list is a publication-wide list
    // and not the page's.
    p->setCurrentPageIndex(2);
    const QString back = scene.shape(QStringLiteral("ellipse"), QRectF(60, 60, 90, 90));
    QVERIFY(p->setHyperlink(back, QStringLiteral("mailto:jan@example.com")));
    p->setCurrentPageIndex(0);

    QCOMPARE(p->hyperlinks().size(), 2);
    QCOMPARE(p->hyperlinks().at(0).objectId, button);
    QCOMPARE(p->hyperlinks().at(0).where, QStringLiteral("Page 1"));
    QCOMPARE(p->hyperlinks().at(1).objectId, back);
    QCOMPARE(p->hyperlinks().at(1).where, QStringLiteral("Page 3"));

    auto *manager = w.findChild<QToolButton *>(QStringLiteral("context:Hyperlink Manager"));
    QVERIFY(manager);
    bool listed = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkManagerDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("hyperlinkList"));
        QVERIFY(list);
        QCOMPARE(list->count(), 2);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("Contact box")));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("example.com/news")));
        QVERIFY(list->item(1)->text().contains(QStringLiteral("jan@example.com")));
        // Go To the second one, which is on another page.
        list->setCurrentRow(1);
        listed = true;
        dialog->accept();
    });
    manager->click();
    QApplication::processEvents();
    QVERIFY2(listed, "the Hyperlink Manager did not list the links");
    // Go To turned the window to the page the link is on and selected it.
    QCOMPARE(p->currentPageIndex(), 2);
    QCOMPARE(w.canvas()->selection(), QStringList{back});

    // --- Remove takes it away, as one entry -------------------------------
    w.undoStack()->clear();
    remove->click();
    QApplication::processEvents();
    QVERIFY(p->object(back)->link.isEmpty());
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Remove Hyperlink"));
    QCOMPARE(p->hyperlinks().size(), 1);
}

void HyperlinkRow::theHyperlinkDialogBrowsesForAFileRatherThanAskingForItToBeTyped()
{
    // §4.4's G3. `LinkKind::File` could always hold a path; what it could not
    // do was offer to find one, and a path that has to be typed is a path
    // typed wrong. Python's hyperlink dialog has had its "Add a File…" since
    // it had the kind.
    //
    // What is *not* carried across is what that button does next: Python reads
    // the file and stores its bytes in the publication as a base64 `data:`
    // asset, which is the WEBcreator inheritance JAN-249 excluded. The last
    // two assertions here are that exclusion, held: what is stored is the
    // path, which is what a PDF Launch action carries.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // A document to link to, written here so the test owns every byte of it.
    const QString brief = m_dir.filePath(QStringLiteral("the-brief.pdf"));
    {
        QFile file(brief);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("%PDF-1.7\n% not a readable PDF, and nothing here reads it\n");
    }

    Doc::Publication *p = w.publication();
    const QString button = scene.shape(QStringLiteral("rectangle"), QRectF(80, 80, 160, 60));
    w.canvas()->setSelection({button});
    w.undoStack()->clear();

    bool browsed = false;
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("hyperlinkDialog"));
        QVERIFY(dialog);
        auto *kind = dialog->findChild<QComboBox *>(QStringLiteral("linkKind"));
        auto *target = dialog->findChild<QComboBox *>(QStringLiteral("linkTarget"));
        auto *browse = dialog->findChild<QPushButton *>(QStringLiteral("linkBrowse"));
        QVERIFY(kind && target && browse);
        // The picker belongs to the one kind whose target is a path. Page's
        // target is a list of this publication's pages and Internet's is not
        // on this machine at all, so for those the button is not there.
        QCOMPARE(kind->currentData().toInt(), int(Doc::LinkKind::Page));
        QVERIFY(!browse->isVisibleTo(dialog));
        kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::Internet)));
        QApplication::processEvents();
        QVERIFY(!browse->isVisibleTo(dialog));

        kind->setCurrentIndex(kind->findData(int(Doc::LinkKind::File)));
        QApplication::processEvents();
        QVERIFY(browse->isVisibleTo(dialog));
        // Still typeable: the picker is an offer, not a gate.
        QVERIFY(target->isEditable());

        QTimer::singleShot(0, dialog, [&, dialog] {
            auto *chooser = dialog->findChild<QFileDialog *>();
            QVERIFY(chooser);
            // Python's fifteen suffixes (`pagecreator.py:14419`), so a person
            // arriving from that application is offered the set they know.
            const QString documents = chooser->nameFilters().value(0);
            for (const QString &suffix :
                 {QStringLiteral("*.pdf"), QStringLiteral("*.docx"), QStringLiteral("*.odt"),
                  QStringLiteral("*.xlsx"), QStringLiteral("*.pptx"), QStringLiteral("*.zip"),
                  QStringLiteral("*.mp4"), QStringLiteral("*.png")})
                QVERIFY2(documents.contains(suffix),
                         qPrintable(QStringLiteral("%1 is not offered: %2")
                                        .arg(suffix, documents)));
            // And a way past the filter, for the file the list has no suffix
            // for.
            QVERIFY(chooser->nameFilters().contains(QStringLiteral("All files (*)")));
            chooser->selectFile(brief);
            browsed = true;
            // QFileDialog makes accept() protected so that it can do the
            // selection work; it is still QDialog's slot, so this is the same
            // call pressing Open makes.
            QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
        });
        browse->click();
        QApplication::processEvents();
        QVERIFY2(browsed, "Browse… opened no file chooser");
        // The picker fills the field in. It is the field that is applied, so
        // what was chosen can still be corrected before Apply.
        QCOMPARE(target->currentText(), brief);
        opened = true;
        dialog->accept();
    });
    w.action(QStringLiteral("insert.hyperlink"))->trigger();
    QApplication::processEvents();
    QVERIFY2(opened, "Insert ▸ Hyperlink never opened the dialog");

    // The path, stored as the one string `PageObject::link` has always been —
    // and no asset, of any kind, added to the publication.
    QCOMPARE(p->object(button)->link, QStringLiteral("file:") + brief);
    QCOMPARE(Doc::linkTarget(p->object(button)->link), brief);
    QCOMPARE(Doc::linkKind(p->object(button)->link), Doc::LinkKind::File);
    QVERIFY2(!p->toJson().contains(QStringLiteral("assets")),
             "linking to a file embedded it in the publication");
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Hyperlink"));
}

// every kind of link, in the published PDF
class HyperlinkPdfRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void everyHyperlinkKindReachesThePublishedPdf();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(HyperlinkPdfRow, "objects-links/HyperlinkPdfRow", 1120, 1);

void HyperlinkPdfRow::everyHyperlinkKindReachesThePublishedPdf()
{
    // §9.32's six target kinds, each written into a published PDF as the thing
    // PDF actually has for it. The writer has emitted link annotations since
    // `P8`; what is asserted here is that each *kind* comes out as its own
    // action rather than as a URI with a prefix in it.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    Doc::Publication *p = w.publication();
    QVERIFY(p->addPages(1) > 0);
    p->setCurrentPageIndex(0);

    const QString toPage = scene.shape(QStringLiteral("rectangle"), QRectF(40, 40, 80, 40));
    const QString toWeb = scene.shape(QStringLiteral("rectangle"), QRectF(40, 100, 80, 40));
    const QString toMail = scene.shape(QStringLiteral("rectangle"), QRectF(40, 160, 80, 40));
    const QString toFile = scene.shape(QStringLiteral("rectangle"), QRectF(40, 220, 80, 40));
    const QString toAction = scene.shape(QStringLiteral("rectangle"), QRectF(40, 280, 80, 40));
    const QString toAnchor = scene.shape(QStringLiteral("rectangle"), QRectF(40, 340, 80, 40));
    const QString gone = scene.shape(QStringLiteral("rectangle"), QRectF(40, 400, 80, 40));

    // The anchor's object is on page 2, so resolving it has somewhere to go
    // that is not the page the link is on.
    p->setCurrentPageIndex(1);
    const QString anchored = scene.shape(QStringLiteral("ellipse"), QRectF(60, 60, 60, 60));
    Doc::PageObject named = *p->object(anchored);
    named.name = QStringLiteral("Back matter");
    p->updateObject(named);
    p->setCurrentPageIndex(0);

    QVERIFY(p->setHyperlink(toPage, QStringLiteral("#2")));
    QVERIFY(p->setHyperlink(toWeb, QStringLiteral("https://example.com/"),
                            QStringLiteral("The web page")));
    QVERIFY(p->setHyperlink(toMail, QStringLiteral("mailto:jan@example.com")));
    QVERIFY(p->setHyperlink(toFile, QStringLiteral("file:/home/jan/brief.pdf"), QString(),
                            /*newWindow=*/true));
    QVERIFY(p->setHyperlink(toAction, QStringLiteral("pdf:next-page")));
    QVERIFY(p->setHyperlink(toAnchor, Doc::makeLink(Doc::LinkKind::Anchor, anchored)));
    // An anchor whose object has gone: it must not become a link to nowhere.
    QVERIFY(p->setHyperlink(gone, Doc::makeLink(Doc::LinkKind::Anchor,
                                                QStringLiteral("not-an-object"))));

    QCOMPARE(p->pageForAnchor(anchored), 2);
    QCOMPARE(p->pageForAnchor(QStringLiteral("not-an-object")), 0);

    const QString path = m_dir.filePath(QStringLiteral("hyperlinks.pdf"));
    Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Standard);
    options.links = true;
    const Out::PdfResult result = Out::publishPdf(p, Out::Job(), options, path);
    QVERIFY2(result.ok, qPrintable(result.error));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.contains("/Subtype /Link"));
    QVERIFY(pdf.contains("/URI (https://example.com/)"));
    QVERIFY(pdf.contains("/URI (mailto:jan@example.com)"));
    QVERIFY(pdf.contains("/S /Launch"));
    QVERIFY(pdf.contains("/NewWindow true"));
    QVERIFY(pdf.contains("/S /Named"));
    QVERIFY(pdf.contains("/N /NextPage"));
    // The tooltip, which is the key a reader shows over a link.
    QVERIFY(pdf.contains("/Contents (The web page)"));
    // Six annotations, not seven: the anchor whose object has gone has none.
    QCOMPARE(pdf.count("/Subtype /Link"), 6);
    // And no prefix of ours leaked into the file as a URI.
    QVERIFY(!pdf.contains("/URI (pdf:"));
    QVERIFY(!pdf.contains("/URI (file:"));
    QVERIFY(!pdf.contains("/URI (@"));
}

#include "objects-links.moc"

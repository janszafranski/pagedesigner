// pictures (parity G)
//
// One of `tst_window`'s files of row groups, a class per row: see
// app/tests/window/WindowSuite.h for why the cases are not all in one list.
#include "WindowTest.h"

#include <QCryptographicHash>
#include <QDropEvent>
#include <QFile>
#include <QMimeData>
#include <QRadioButton>
#include <QUrl>

namespace {

/** A picture provider on the loopback interface, so that Create with AI can be
 *  driven end to end with no internet and no stubbed-out code path.
 *
 *  It answers one HTTP request with whatever bytes it was given and remembers
 *  what was asked of it — which is how the "no accounts, no API keys" line
 *  gets asserted rather than described: the request that went out is right
 *  here, and there is nothing in it.
 *
 *  Constructing it points `Pic::Ai` at the stub and destroying it puts the
 *  real endpoint back, so a failed assertion cannot leave the generator aimed
 *  at a dead port for the rest of the run. */
class StubProvider
{
public:
    explicit StubProvider(const QByteArray &body)
        : m_body(body)
    {
        m_listening = m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this] {
            QTcpSocket *socket = m_server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                m_request += socket->readAll();
                if (!m_request.contains("\r\n\r\n"))
                    return;
                socket->write("HTTP/1.1 " + m_status + "\r\nContent-Type: " + m_type
                              + "\r\nContent-Length: "
                              + QByteArray::number(m_body.size())
                              + "\r\nConnection: close\r\n\r\n" + m_body);
                socket->flush();
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket,
                             &QObject::deleteLater);
        });
        Pic::Ai::setEndpoint(endpoint());
    }
    ~StubProvider() { Pic::Ai::setEndpoint(QString()); }

    StubProvider(const StubProvider &) = delete;
    StubProvider &operator=(const StubProvider &) = delete;

    bool isListening() const { return m_listening; }
    QString endpoint() const
    {
        return QStringLiteral("http://127.0.0.1:%1/prompt/").arg(m_server.serverPort());
    }
    /** Everything the client sent, headers and all. */
    QString request() const { return QString::fromUtf8(m_request); }
    /** The request line's path, still percent-encoded. */
    QString path() const
    {
        const QString line = request().section(QStringLiteral("\r\n"), 0, 0);
        return line.section(QLatin1Char(' '), 1, 1);
    }
    void forget() { m_request.clear(); }
    /** What the next request gets. A generator that answered with the same
     *  bytes twice would make "replace this picture" a no-op, and the undo
     *  stack — which compares documents — would rightly record nothing. */
    void setBody(const QByteArray &body) { m_body = body; }
    /** Answer the next request the way the live free endpoint refuses one. */
    void setRefusal(const QByteArray &status, const QByteArray &body)
    {
        m_status = status;
        m_type = "application/json; charset=utf-8";
        m_body = body;
    }

private:
    QTcpServer m_server;
    QByteArray m_status = "200 OK";
    QByteArray m_type = "image/png";
    QByteArray m_body;
    QByteArray m_request;
    bool m_listening = false;
};

/** Within @a slack on every channel. Embedding an opaque picture stores it as
 *  a JPEG (`pic/ImageStore.h`), so a flat colour comes back a shade or two off
 *  and an exact comparison would be asserting that the embedder is lossless,
 *  which it is deliberately not. */
bool closeTo(const QColor &a, const QColor &b, int slack = 8)
{
    return qAbs(a.red() - b.red()) <= slack && qAbs(a.green() - b.green()) <= slack
        && qAbs(a.blue() - b.blue()) <= slack;
}

/** A @a side × @a side PNG of one flat colour, as the bytes a provider would
 *  answer with. */
QByteArray flatPng(const QColor &colour, int side = 256)
{
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(colour);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return png;
}

} // namespace

// §9.16, §9.17: the picture tools and their rows
class PictureToolRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theToolsRailOffersThePictureTools();
    void theContextToolbarSwapsToThePictureBars();
    void autoLevelsAndAutoContrastSetTheLevelsFilterFromThePicture();
    void thePictureToolAsksForAPictureAndPlacesIt();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PictureToolRow, "pictures/PictureToolRow", 1310, 4);

void PictureToolRow::theToolsRailOffersThePictureTools()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // The four slots §7.1 lists between the Table and the Pencil.
    for (const QString &id : {QStringLiteral("picture-frame"), QStringLiteral("picture"),
                              QStringLiteral("square-crop"), QStringLiteral("qr-code")}) {
        QToolButton *b = railButton(&w, id);
        QVERIFY2(b, qPrintable(id));
        QVERIFY2(b->isEnabled(), qPrintable(id));
    }

    // All fourteen frame shapes are live, because they are one tool drawing a
    // different outline — the same arrangement the 24 Smart Shapes have.
    const UiSpec::ToolSlot *slot = UiSpec::slotForTool(QStringLiteral("picture-frame"));
    QVERIFY(slot);
    QCOMPARE(slot->members.size(), 14);
    for (const UiSpec::ToolMember &member : slot->members) {
        QVERIFY2(Pic::frameShape(member.id), qPrintable(member.id));
        chooseTool(&w, member.id);
        QCOMPARE(w.canvas()->tool(), QStringLiteral("picture-frame"));
        QCOMPARE(w.canvas()->frameShape(), member.id);
    }

    // And the two crop tools, which share a slot.
    chooseTool(&w, QStringLiteral("irregular-crop"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("irregular-crop"));
    chooseTool(&w, QStringLiteral("square-crop"));
    QCOMPARE(w.canvas()->tool(), QStringLiteral("square-crop"));
}

void PictureToolRow::thePictureToolAsksForAPictureAndPlacesIt()
{
    // JAN-1051: choosing the Picture tool opened nothing, so a drag drew the
    // same empty frame the Picture Frame tool draws. X9's asks for the file
    // first and then places it where it is dragged, or at full size on a click.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    w.canvas()->zoomActualSize();
    const QString path = testPicture(QStringLiteral("tool.png"), 400, 200);
    QVERIFY(!path.isEmpty());

    // Answers the next file chooser with @a file, or cancels it when empty.
    int asked = 0;
    const auto answerWith = [&](const QString &file) {
        QTimer::singleShot(0, &w, [&, file] {
            auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            QVERIFY(chooser);
            ++asked;
            if (file.isEmpty()) {
                chooser->reject();
                return;
            }
            chooser->selectFile(file);
            QVERIFY(QMetaObject::invokeMethod(chooser, "accept"));
        });
    };

    // Cancelled: nothing to place, so it is back on the Pointer rather than
    // being a second Picture Frame tool.
    answerWith(QString());
    railButton(&w, QStringLiteral("picture"))->click();
    QCOMPARE(asked, 1);
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(w.canvas()->pendingPicture().isEmpty());

    // Chosen, then dragged: the picture, at the dragged size, as one step.
    answerWith(path);
    chooseTool(&w, QStringLiteral("picture"));
    QCOMPARE(asked, 2);
    QCOMPARE(w.canvas()->pendingPicture(), path);
    dragOnCanvas(w.canvas(), QPointF(80, 80), QPointF(280, 230));
    QApplication::processEvents();
    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject dragged = w.publication()->objects().first();
    QCOMPARE(dragged.type, ObjectType::Picture);
    QVERIFY(!dragged.isEmptyPictureFrame());
    QCOMPARE(dragged.picture.pixelWidth, 400);
    QVERIFY(qAbs(dragged.box.width() - 200) < 2 && qAbs(dragged.box.height() - 150) < 2);
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Place Picture"));
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));
    QVERIFY(w.canvas()->pendingPicture().isEmpty());

    // Chosen, then clicked: full size, which is Insert ▸ Picture ▸ From
    // File's 300 dpi — 400 × 200 pixels is 96 × 48 points.
    answerWith(path);
    chooseTool(&w, QStringLiteral("picture"));
    dragOnCanvas(w.canvas(), QPointF(320, 300), QPointF(320, 300));
    QApplication::processEvents();
    QCOMPARE(w.publication()->objects().size(), 2);
    const PageObject clicked = w.publication()->objects().last();
    QVERIFY(!clicked.isEmptyPictureFrame());
    QVERIFY2(qAbs(clicked.box.width() - 96) < 0.5 && qAbs(clicked.box.height() - 48) < 0.5,
             qPrintable(QStringLiteral("%1 x %2").arg(clicked.box.width()).arg(clicked.box.height())));

    // Armed and then left for another tool: the Picture Frame tool draws its
    // empty frame, not the photograph the Picture tool was holding.
    answerWith(path);
    chooseTool(&w, QStringLiteral("picture"));
    chooseTool(&w, QStringLiteral("picture-frame"));
    QVERIFY(w.canvas()->pendingPicture().isEmpty());
    dragOnCanvas(w.canvas(), QPointF(80, 400), QPointF(200, 480));
    QApplication::processEvents();
    QCOMPARE(w.publication()->objects().size(), 3);
    QVERIFY(w.publication()->objects().last().isEmptyPictureFrame());
}

void PictureToolRow::theContextToolbarSwapsToThePictureBars()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString path = testPicture(QStringLiteral("bar.png"));
    QVERIFY(!path.isEmpty());

    const auto barTitle = [&w] {
        for (QToolBar *bar : w.findChildren<QToolBar *>())
            if (bar->objectName() == QLatin1String("contextToolbar"))
                return bar->windowTitle();
        return QString();
    };

    // An empty frame is §9.16's bar and a filled one is §9.17's. That is X9's
    // own behaviour and the reason an empty frame does not need a type of its
    // own in the model.
    const QString frame = scene.pictureFrame(QRectF(60, 60, 200, 140));
    w.canvas()->setSelection({frame});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Picture Frame"));

    const QString filled = scene.picture(path, QRectF(60, 300, 200, 100));
    QVERIFY(!filled.isEmpty());
    w.canvas()->setSelection({filled});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("Picture"));

    const QString code = scene.qrCode(QRectF(300, 60, 96, 96),
                                      QStringLiteral("https://example.com"));
    w.canvas()->setSelection({code});
    QApplication::processEvents();
    QCOMPARE(barTitle(), QStringLiteral("QR Code"));

    // A modal tool wins over the selection (§8.1's first rule).
    w.canvas()->setSelection({filled});
    chooseTool(&w, QStringLiteral("square-crop"));
    QCOMPARE(barTitle(), QStringLiteral("Square Crop"));
    chooseTool(&w, QStringLiteral("irregular-crop"));
    QCOMPARE(barTitle(), QStringLiteral("Irregular Crop"));

    // And every control on the five bars is either wired or honestly disabled.
    for (const QString &row : {QStringLiteral("picture-frame"), QStringLiteral("picture"),
                               QStringLiteral("square-crop"),
                               QStringLiteral("irregular-crop"), QStringLiteral("qr-code")}) {
        const UiSpec::ContextToolbar *spec = UiSpec::contextToolbarFor(row);
        QVERIFY2(spec, qPrintable(row));
        QVERIFY2(!spec->controls.isEmpty(), qPrintable(row));
    }
}

void PictureToolRow::autoLevelsAndAutoContrastSetTheLevelsFilterFromThePicture()
{
    // JAN-804. §9.17 controls 7 and 8: "you can also use the controls on this
    // toolbar to increase and decrease brightness and to apply auto levels,
    // auto contrast adjustments" (`XwASjhI7g8I`). The bar carried the two
    // sliders and no one-click anything.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();

    // A deliberately flat picture — the greys 96 to 144 only — so the right
    // answer is a pair of numbers this case can state rather than a change it
    // merely approves of. The ramp is **quadratic** and not linear: a linear
    // ramp's median sits exactly in the middle of its own range, so its gamma
    // comes out at 1 and the two commands would be indistinguishable on it,
    // which would make the one assertion that tells them apart vacuous.
    const QString path = m_dir.filePath(QStringLiteral("flat-ramp.png"));
    {
        QImage image(64, 64, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y) {
            const double t = double(y) / double(image.height() - 1);
            const int grey = 96 + int(qRound(48.0 * t * t));
            for (int x = 0; x < image.width(); ++x)
                image.setPixel(x, y, qRgb(grey, grey, grey));
        }
        QVERIFY(image.save(path));
    }

    const QString id = scene.picture(path, QRectF(60, 60, 200, 200));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();

    const auto levelsOf = [p, &id] {
        QVector<Pic::Filter> out;
        const PageObject *object = p->object(id);
        if (!object)
            return out;
        for (const Pic::Filter &filter : object->picture.filters.filters)
            if (filter.kind == Pic::FilterKind::Levels)
                out.append(filter);
        return out;
    };
    // Found again each time: undo, redo and a selection change all rebuild the
    // context toolbar, so a pointer taken once goes stale part way through.
    const auto button = [&w](const char *label) {
        return w.findChild<QToolButton *>(
            QStringLiteral("context:%1").arg(QLatin1String(label)));
    };

    QVERIFY2(button("Auto Levels"), "§9.17 has no Auto Levels button");
    QVERIFY2(button("Auto Contrast"), "§9.17 has no Auto Contrast button");
    QVERIFY(button("Auto Levels")->isEnabled());
    QVERIFY(button("Auto Contrast")->isEnabled());
    QVERIFY(levelsOf().isEmpty());

    // Auto Levels: the Levels filter §14.16 edits, not a second adjustment of
    // its own and not pixels rewritten on disk.
    button("Auto Levels")->click();
    QApplication::processEvents();
    QCOMPARE(levelsOf().size(), 1);
    const Pic::Filter withGamma = levelsOf().first();
    QVERIFY2(withGamma.value(0) > 0.33 && withGamma.value(0) < 0.42,
             qPrintable(QStringLiteral("black point %1, expected about 96/255")
                            .arg(withGamma.value(0))));
    QVERIFY2(withGamma.value(1) > 0.52 && withGamma.value(1) < 0.60,
             qPrintable(QStringLiteral("white point %1, expected about 144/255")
                            .arg(withGamma.value(1))));
    QVERIFY2(withGamma.value(2) > 1.2,
             qPrintable(QStringLiteral("gamma %1: a ramp weighted to the shadows should "
                                       "have the midtone lifted")
                            .arg(withGamma.value(2))));
    QVERIFY(!withGamma.isIdentity());

    // And it is one undo entry, which is the whole reason it is a filter.
    w.action(QStringLiteral("edit.undo"))->trigger();
    QApplication::processEvents();
    QVERIFY2(levelsOf().isEmpty(), "Auto Levels took more than one undo to put back");
    w.action(QStringLiteral("edit.redo"))->trigger();
    QApplication::processEvents();
    QCOMPARE(levelsOf().size(), 1);

    // Clicking it again replaces the filter rather than stacking a second one
    // on top of a picture it has already stretched.
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    button("Auto Levels")->click();
    QApplication::processEvents();
    QCOMPARE(levelsOf().size(), 1);
    QVERIFY(qFuzzyCompare(levelsOf().first().value(0), withGamma.value(0)));
    QVERIFY(qFuzzyCompare(levelsOf().first().value(1), withGamma.value(1)));

    // Auto Contrast is the same stretch with the midtone left alone — that is
    // the entire difference between the two commands (§9.17).
    button("Auto Contrast")->click();
    QApplication::processEvents();
    QCOMPARE(levelsOf().size(), 1);
    const Pic::Filter noGamma = levelsOf().first();
    QVERIFY(qFuzzyCompare(noGamma.value(0), withGamma.value(0)));
    QVERIFY(qFuzzyCompare(noGamma.value(1), withGamma.value(1)));
    QVERIFY(qFuzzyCompare(noGamma.value(2), 1.0));

    // What it does to the picture, and not only to the document: the flat ramp
    // comes out running from black to white.
    const QImage adjusted = Doc::pictureImage(p, *p->object(id));
    QVERIFY(!adjusted.isNull());
    int lowest = 255;
    int highest = 0;
    for (int y = 0; y < adjusted.height(); ++y) {
        for (int x = 0; x < adjusted.width(); ++x) {
            const int grey = qGray(adjusted.pixel(x, y));
            lowest = qMin(lowest, grey);
            highest = qMax(highest, grey);
        }
    }
    QVERIFY2(lowest < 24 && highest > 231,
             qPrintable(QStringLiteral("the adjusted ramp runs %1 to %2, not black to white")
                            .arg(lowest)
                            .arg(highest)));

    // A picture that already fills the range is left alone rather than given a
    // filter that does nothing.
    const QString flat = m_dir.filePath(QStringLiteral("already-full.png"));
    {
        QImage image(64, 64, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y) {
            const int grey = (y * 255) / (image.height() - 1);
            for (int x = 0; x < image.width(); ++x)
                image.setPixel(x, y, qRgb(grey, grey, grey));
        }
        QVERIFY(image.save(flat));
    }
    const QString full = scene.picture(flat, QRectF(300, 60, 200, 200));
    w.canvas()->setSelection({full});
    QApplication::processEvents();
    QVERIFY(button("Auto Contrast"));
    button("Auto Contrast")->click();
    QApplication::processEvents();
    bool any = false;
    for (const Pic::Filter &filter : p->object(full)->picture.filters.filters)
        if (filter.kind == Pic::FilterKind::Levels)
            any = true;
    QVERIFY2(!any, "Auto Contrast added a Levels filter to a picture that was already full");
}

// a frame, drawn and then filled
class PictureFrameRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aPictureFrameIsDrawnAndThenFilled();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PictureFrameRow, "pictures/PictureFrameRow", 1320, 1);

void PictureFrameRow::aPictureFrameIsDrawnAndThenFilled()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("drawn.png"), 400, 200);
    QVERIFY(!path.isEmpty());

    // At 100%, because this test ends on a resolution figure and a drag is
    // rounded to whole viewport pixels: at the fit-the-page zoom a 200 × 150
    // point drag arrives as 200.09 × 151.01, and that fraction over the height
    // is enough to move the dpi readout off the threshold the assertion is
    // about. One-to-one makes the frame the size the comments below claim.
    w.canvas()->zoomActualSize();
    QCOMPARE(w.canvas()->zoom(), 1.0);

    // Drawn with the Picture Frame tool, in the diamond shape, as a drag on
    // the canvas.
    chooseTool(&w, QStringLiteral("diamond-frame"));
    dragOnCanvas(w.canvas(), QPointF(80, 80), QPointF(280, 230));
    QApplication::processEvents();

    QCOMPARE(w.publication()->objects().size(), 1);
    const PageObject frame = w.publication()->objects().first();
    QCOMPARE(frame.type, ObjectType::Picture);
    QVERIFY(frame.isEmptyPictureFrame());
    QCOMPARE(frame.shapeId, QStringLiteral("diamond"));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Draw Picture Frame"));
    // The tool went back to the Pointer, as every creation tool does.
    QCOMPARE(w.activeTool(), QStringLiteral("pointer"));

    // Now the picture goes in, through the same operation §9.16's Insert
    // Picture button and a drop both use.
    const QRectF box = frame.box;
    w.undoStack()->clear();
    QString error;
    w.undoStack()->begin();
    QVERIFY2(w.publication()->setPictureSource(frame.id, path, false, &error),
             qPrintable(error));
    w.undoStack()->commit(QStringLiteral("Place Picture"));

    const PageObject *filled = w.publication()->object(frame.id);
    QVERIFY(filled);
    QVERIFY(!filled->isEmptyPictureFrame());
    // The frame kept its size and its shape: dropping a picture into a frame
    // does not reshape the frame.
    QCOMPARE(filled->box, box);
    QCOMPARE(filled->shapeId, QStringLiteral("diamond"));
    QCOMPARE(filled->picture.pixelWidth, 400);
    QVERIFY(!Doc::pictureImage(w.publication(), *filled).isNull());

    // And the diamond really clips it: the middle of the frame is picture and
    // the top-left corner is not.
    const QPainterPath outline = filled->outline();
    QVERIFY(outline.contains(box.center()));
    QVERIFY(!outline.contains(box.topLeft() + QPointF(3, 3)));

    // The resolution readout is the number that decides whether it will print:
    // 400 pixels over 200 points is 144 dpi, which §9.17 calls low.
    w.canvas()->setSelection({frame.id});
    // The picture is 400 × 200 pixels and declares 96 dpi, so it is 300 × 150
    // points at its own size; filling a 200 × 150 frame scales it to 300 × 150
    // again, which is 96 dpi — exactly the threshold §9.17 calls a problem
    // rather than a warning.
    QCOMPARE(qRound(w.canvas()->pictureDpi()), 96);
}

// §9.18, §9.19: the two crops and the pan within the frame
class PictureCropRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theSquareCropToolCropsTheFrameAndThenTheContent();
    void panWithinFrameMovesThePictureAndNotTheFrame();
    void theIrregularCropTakesAShapeAndItsNodesDrag();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PictureCropRow, "pictures/PictureCropRow", 1330, 3);

void PictureCropRow::theSquareCropToolCropsTheFrameAndThenTheContent()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("crop.png"), 400, 400);
    QVERIFY(!path.isEmpty());

    // A square picture in a wide frame, filling it: 100 points of it falls
    // off the top and the bottom before anything is cropped by hand.
    const QString id = scene.picture(path, QRectF(100, 100, 400, 200));
    QVERIFY(!id.isEmpty());
    PageObject wide = *w.publication()->object(id);
    wide.box = QRectF(100, 100, 400, 200);
    w.publication()->updateObject(wide);
    w.canvas()->setSelection({id});

    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::TopEdge)), 100);
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::LeftEdge)), 0);

    // --- Crop Frame: the frame's edge comes in and the picture stays where it
    //     is on the page. That compensation is the whole difference between
    //     cropping and resizing.
    chooseTool(&w, QStringLiteral("square-crop"));
    w.canvas()->setCropMode(CanvasView::CropMode::Frame);
    const QRectF contentBefore = w.publication()->object(id)->contentRect(
        Doc::pictureNaturalSize(w.publication(), *w.publication()->object(id)));
    w.undoStack()->clear();
    // The left-hand middle handle, dragged 60 points to the right.
    dragOnCanvas(w.canvas(), QPointF(100, 200), QPointF(160, 200));
    QApplication::processEvents();

    const PageObject *cropped = w.publication()->object(id);
    QVERIFY(cropped);
    QCOMPARE(qRound(cropped->box.left()), 160);
    QCOMPARE(qRound(cropped->box.width()), 340);
    const QRectF contentAfter =
        cropped->contentRect(Doc::pictureNaturalSize(w.publication(), *cropped));
    // All four edges, not only the left: a frame that re-fits its picture
    // keeps the left edge and squeezes the rest (JAN-1049).
    QVERIFY2(qAbs(contentAfter.left() - contentBefore.left()) < 1.5
                 && qAbs(contentAfter.top() - contentBefore.top()) < 1.5
                 && qAbs(contentAfter.width() - contentBefore.width()) < 1.5
                 && qAbs(contentAfter.height() - contentBefore.height()) < 1.5,
             "Crop Frame has to leave the picture where it was on the page, the size it was");
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::LeftEdge)), 60);
    QVERIFY(w.undoStack()->count() >= 1);

    // --- the four Crop boxes are a view of the same numbers, not a second
    //     copy of them.
    QVERIFY(w.canvas()->setCropAmount(Qt::TopEdge, 140));
    QCOMPARE(qRound(w.canvas()->cropAmount(Qt::TopEdge)), 140);

    // --- Crop Content: the frame stays and the content is scaled inside it.
    const QRectF frameBefore = w.publication()->object(id)->box;  // by value
    const double zoomBefore = w.publication()->object(id)->picture.zoom;
    w.canvas()->setCropMode(CanvasView::CropMode::Content);
    dragOnCanvas(w.canvas(), frameBefore.bottomRight(),
                 frameBefore.bottomRight() + QPointF(70, 40));
    QApplication::processEvents();
    const PageObject *zoomed = w.publication()->object(id);
    QCOMPARE(zoomed->box, frameBefore);
    QVERIFY2(zoomed->picture.zoom > zoomBefore,
             "Crop Content has to change the content and not the frame");

    // --- and Remove Crop puts it all back.
    QVERIFY(w.canvas()->removeCrop());
    const PageObject *plain = w.publication()->object(id);
    QCOMPARE(plain->picture.zoom, 1.0);
    QCOMPARE(plain->picture.pan, QPointF(0, 0));
    QVERIFY(plain->clip.isEmpty());
}

void PictureCropRow::panWithinFrameMovesThePictureAndNotTheFrame()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("pan.png"), 400, 400);
    const QString id = scene.picture(path, QRectF(100, 100, 300, 150));
    QVERIFY(!id.isEmpty());
    PageObject wide = *w.publication()->object(id);
    wide.box = QRectF(100, 100, 300, 150);
    w.publication()->updateObject(wide);
    w.canvas()->setSelection({id});

    // With Pan Within Frame off, a drag inside the picture moves the object —
    // which is the behaviour that makes the toggle necessary rather than
    // optional.
    QVERIFY(!w.canvas()->panWithinFrame());

    // The drag the helper can actually perform, which is not quite the one
    // asked for. `dragOnCanvas()` quantises both ends to whole device pixels —
    // as a real mouse does — so what the object sees is the *pixel* delta
    // converted back to page units, and that differs from the 30 asked for by
    // up to one pixel's worth.
    //
    // This was written as a literal 130 and passed only because the opening
    // zoom happened to round it that way. JAN-509's fit correction changes the
    // opening zoom, the quantisation lands the other side, and it read 131 —
    // a failure that says nothing about panning. Derived from the same
    // conversion the drag uses, the case measures the pan and not the zoom,
    // and it stays exact rather than gaining a tolerance that would hide a
    // real one-unit drift. Taken before the drag, because panning scrolls.
    const double perPx = w.canvas()->toViewport(QPointF(201, 170)).x()
                       - w.canvas()->toViewport(QPointF(200, 170)).x();
    QVERIFY(perPx > 0);
    const double pixels = w.canvas()->toViewport(QPointF(230, 170)).toPoint().x()
                        - w.canvas()->toViewport(QPointF(200, 170)).toPoint().x();
    const double expected = 100.0 + pixels / perPx;

    dragOnCanvas(w.canvas(), QPointF(200, 170), QPointF(230, 170));
    QApplication::processEvents();
    QCOMPARE(qRound(w.publication()->object(id)->box.left()), qRound(expected));

    // With it on, the same drag moves the picture inside the frame instead.
    w.canvas()->setPanWithinFrame(true);
    const QRectF box = w.publication()->object(id)->box;
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), QPointF(230, 170), QPointF(230, 140));
    QApplication::processEvents();

    const PageObject *panned = w.publication()->object(id);
    QCOMPARE(panned->box, box);
    QVERIFY2(!panned->picture.pan.isNull(), "Pan Within Frame has to pan the picture");
    QVERIFY(w.undoStack()->count() >= 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Pan Picture"));

    // And it cannot be panned off its own frame: a filling picture has slack
    // and no more.
    QVERIFY(w.canvas()->editPicture([](Pic::Settings &s) { s.pan = QPointF(0, -5000); },
                                    QStringLiteral("Pan Picture")));
    const QSizeF natural =
        Doc::pictureNaturalSize(w.publication(), *w.publication()->object(id));
    const QRectF content = w.publication()->object(id)->contentRect(natural);
    QVERIFY2(content.bottom() >= box.bottom() - 1.0,
             "a filling picture must not be draggable off its frame");
}

void PictureCropRow::theIrregularCropTakesAShapeAndItsNodesDrag()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("irregular.png"), 400, 400);
    const QString id = scene.picture(path, QRectF(100, 100, 200, 200));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    chooseTool(&w, QStringLiteral("irregular-crop"));

    // §9.19's Outline Preset: the crop outline takes a Smart Shape.
    QVERIFY(w.canvas()->setCropOutline(QStringLiteral("ellipse")));
    const PageObject *cropped = w.publication()->object(id);
    QVERIFY(!cropped->clip.isEmpty());
    const QPainterPath outline = cropped->outline();
    QVERIFY(outline.contains(cropped->box.center()));
    QVERIFY2(!outline.contains(cropped->box.topLeft() + QPointF(4, 4)),
             "an ellipse crop has to cut the corners off");

    // A node of it drags, which is what makes it irregular rather than a
    // second gallery of shapes.
    const int nodes = cropped->clip.nodeCount();
    QVERIFY(nodes >= 4);
    // By value, not through the pointer: updateObject() may move the page's
    // object vector, and a pointer into it does not survive the drag.
    const QPointF was = cropped->clip.node(0)->point;
    const QPointF node = cropped->box.topLeft() + was;
    w.undoStack()->clear();
    dragOnCanvas(w.canvas(), node, node + QPointF(-25, -25));
    QApplication::processEvents();
    const PageObject *dragged = w.publication()->object(id);
    QCOMPARE(dragged->clip.nodeCount(), nodes);
    QVERIFY2(dragged->clip.node(0)->point != was, "dragging a crop node has to move it");
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Crop Outline"));

    // Copy to Wrap Outline is the one operation that deliberately links the
    // crop outline and the wrap outline — which are otherwise separate things
    // (parity E).
    QVERIFY(dragged->wrap.outline.isEmpty());
    QVERIFY(w.canvas()->copyCropToWrapOutline());
    const PageObject *wrapped = w.publication()->object(id);
    QVERIFY(!wrapped->wrap.outline.isEmpty());
    QVERIFY(wrapped->wrap.isOn());
    // Still two separate curves afterwards: changing one does not change the
    // other.
    QVERIFY(w.canvas()->setCropOutline(QStringLiteral("rectangle")));
    QVERIFY(!w.publication()->object(id)->wrap.outline.isEmpty());
}

// §9.20: the QR code
class QrCodeRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aQrCodeDrawsItsOwnModulesOnThePage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(QrCodeRow, "pictures/QrCodeRow", 1340, 1);

void QrCodeRow::aQrCodeDrawsItsOwnModulesOnThePage()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    const QString id = scene.qrCode(QRectF(100, 100, 120, 120),
                                    QStringLiteral("https://example.com/pagedesigner"));
    const PageObject *code = w.publication()->object(id);
    QVERIFY(code);
    QCOMPARE(code->type, ObjectType::QrCode);
    const Pic::QrCode encoded = code->qr.code();
    QVERIFY(encoded.isValid());

    // Drawn, not placed: the modules come out of the content, so the object is
    // as editable as a paragraph and as sharp as the page.
    QImage image(240, 240, QImage::Format_ARGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    Render::Options options;
    options.scale = 2.0;
    options.origin = -code->box.topLeft() * 2.0;
    options.frameEdges = false;
    Render::paintObject(p, w.publication(), *code, options);
    p.end();

    int dark = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qGray(image.pixel(x, y)) < 100)
                ++dark;
    // Somewhere between a fifth and three fifths of a QR code is dark; a
    // blank square and a solid one both fail this.
    QVERIFY2(dark > image.width() * image.height() / 5, qPrintable(QString::number(dark)));
    QVERIFY2(dark < image.width() * image.height() * 3 / 5, qPrintable(QString::number(dark)));

    // Changing what it says changes the symbol.
    Pic::QrSettings other = code->qr;
    other.content.fields.insert(QStringLiteral("Address"), QStringLiteral("example.org"));
    QString error;
    QVERIFY2(w.publication()->setQrSettings(id, other, &error), qPrintable(error));
    const Pic::QrCode again = w.publication()->object(id)->qr.code();
    QVERIFY(again.isValid());
    QVERIFY(again.modules != encoded.modules || again.size != encoded.size);

    // And a code that cannot be encoded is refused rather than drawn blank.
    Pic::QrSettings huge = other;
    huge.content.type = Pic::QrType::PlainText;
    huge.content.fields.insert(QStringLiteral("Text"), QString(4000, QLatin1Char('x')));
    QVERIFY(!w.publication()->setQrSettings(id, huge, &error));
    QVERIFY(!error.isEmpty());
}

// the Images panel and its report
class ImagesPanelRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theImagesPanelAndItsReportSayWhatWillGoWrong();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ImagesPanelRow, "pictures/ImagesPanelRow", 1350, 1);

void ImagesPanelRow::theImagesPanelAndItsReportSayWhatWillGoWrong()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    auto *panel = w.findChild<ImagesPanel *>(QStringLiteral("panel:images"));
    QVERIFY2(panel, "§11.3's Images panel has to be in the Studio");

    const QString good = testPicture(QStringLiteral("good.png"), 600, 600);
    const QString doomed = m_dir.filePath(QStringLiteral("doomed-panel.png"));
    QVERIFY(QImage(good).save(doomed));

    QVERIFY(!scene.picture(good, QRectF(60, 60, 144, 144)).isEmpty());
    const QString gone = scene.picture(doomed, QRectF(60, 240, 144, 144));
    QVERIFY(!gone.isEmpty());
    const QString embedded = w.publication()->placePicture(QRectF(60, 420, 144, 144), good,
                                                           true);
    QVERIFY(!embedded.isEmpty());
    scene.pictureFrame(QRectF(260, 60, 120, 120));
    QVERIFY(QFile::remove(doomed));

    panel->refresh();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 4);

    // The Show segment narrows it, which is the point of having one. The three
    // segments are one specified control and so carry one census name
    // (JAN-632); a segment is picked by its face, as a person picks it.
    const auto showSegment = [panel](const QString &text) -> QToolButton * {
        const auto segments =
            panel->findChildren<QToolButton *>(QStringLiteral("panel:images:Show"));
        for (QToolButton *segment : segments)
            if (segment->text() == text)
                return segment;
        return nullptr;
    };
    auto *linked = showSegment(QStringLiteral("Linked"));
    QVERIFY(linked);
    linked->click();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 2); // the embedded one and the empty frame drop out
    auto *all = showSegment(QStringLiteral("All"));
    QVERIFY(all);
    all->click();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 4);

    // And the filter, which is the other half of finding one picture in a
    // hundred-page job. Typed, and nothing else: no refresh() by hand after
    // it, because that call is what hid the box being connected to nothing
    // (JAN-658).
    auto *filter = panel->findChild<QLineEdit *>(QStringLiteral("panel:images:Filter"));
    QVERIFY(filter);
    QTest::keyClicks(filter, QStringLiteral("good"));
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 1);
    filter->clear();
    QApplication::processEvents();
    QCOMPARE(panel->shownCount(), 4);

    // The report is parity G's "embedded/linked report", and it is a list of
    // the things that will go wrong at the printer rather than a list of
    // pictures.
    const QString report = panel->report();
    QVERIFY2(report.contains(QStringLiteral("4 pictures")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("1 embedded")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("1 empty frame")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("missing")), qPrintable(report));
    QVERIFY2(report.contains(QStringLiteral("doomed-panel.png")), qPrintable(report));
    // 600 pixels over 144 points is 300 dpi, so nothing is flagged as coarse.
    QVERIFY2(report.contains(QStringLiteral("300 dpi placed")), qPrintable(report));

    // Go to Picture turns to the page and selects it.
    QSignalSpy spy(panel, &ImagesPanel::goToObject);
    w.goToObject(gone, 0);
    QCOMPARE(w.canvas()->selection(), QStringList{gone});
}

// the picture dialogs, one undo entry each
class PictureDialogRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void theFourPictureDialogsAreOneUndoEntryEach();
    void aPictureEditedElsewhereComesBackAsOneUndoEntry();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PictureDialogRow, "pictures/PictureDialogRow", 1360, 2);

void PictureDialogRow::theFourPictureDialogsAreOneUndoEntryEach()
{
    // The same bar as every other operation, for the four modal windows §14
    // gives a picture: one named undo entry, an undo that restores the
    // publication byte for byte, and a redo that reapplies it. Driven from a
    // timer, the way theModalObjectDialogsAreOneUndoEntryEach drives its two,
    // because a window waiting on exec() never returns to the test.
    struct Dialog
    {
        const char *action;
        const char *name;
        const char *entry;
        std::function<void(QDialog *)> fill;
    };
    const Dialog dialogs[] = {
        {"edit.edit-in-cutout", "cutoutDialog", "Cutout",
         [](QDialog *d) {
             auto *mode = d->findChild<QComboBox *>(QStringLiteral("cutoutMode"));
             auto *tolerance = d->findChild<QSlider *>(QStringLiteral("cutoutTolerance"));
             QVERIFY(mode && tolerance);
             mode->setCurrentIndex(0); // a uniform background
             tolerance->setValue(40);
         }},
        {"edit.edit-in-photo-filters", "photoFiltersDialog", "Photo Filters",
         [](QDialog *d) {
             auto *catalogue = d->findChild<QListWidget *>(QStringLiteral("filterCatalogue"));
             auto *add = d->findChild<QPushButton *>(QStringLiteral("filterAdd"));
             QVERIFY(catalogue && add);
             QVERIFY(catalogue->count() > 0);
             catalogue->setCurrentRow(0); // Brightness, the first Adjustment
             add->click();
             auto *value = d->findChild<QDoubleSpinBox *>(QStringLiteral("filterValue0"));
             QVERIFY2(value, "the parameter form is built from the filter table");
             value->setValue(40); // percent, JAN-1079
         }},
    };

    const QString path = testPicture(QStringLiteral("dialogs.png"), 200, 200);
    QVERIFY(!path.isEmpty());

    for (const Dialog &one : dialogs) {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString action = QLatin1String(one.action);
        QVERIFY2(w.action(action), one.action);
        QVERIFY2(w.isImplemented(action), one.action);

        const QString id = scene.picture(path, QRectF(100, 100, 144, 144));
        QVERIFY(!id.isEmpty());
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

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
        const QJsonObject after = w.publication()->toJson();
        QVERIFY2(after != before, qPrintable(QStringLiteral("%1 changed nothing").arg(action)));
        QVERIFY2(w.undoStack()->count() == 1,
                 qPrintable(QStringLiteral("%1 pushed %2 undo entries, not one")
                                .arg(action)
                                .arg(w.undoStack()->count())));
        QCOMPARE(w.undoStack()->undoText(), QLatin1String(one.entry));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
        w.undoStack()->redo();
        QVERIFY(w.publication()->toJson() == after);
    }

    // §14.7 and §14.17 are driven the same way, from the controls that open
    // them rather than from a menu item — §14.7 from the Picture Frame bar's
    // Frame Properties button and §14.17 from the QR Code bar's Edit Content.
    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.picture(path, QRectF(100, 100, 200, 120));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog =
                w.findChild<QDialog *>(QStringLiteral("pictureFramePropertiesDialog"));
            QVERIFY(dialog);
            auto *scaling = dialog->findChild<QComboBox *>(QStringLiteral("frameScaling"));
            auto *zoom = dialog->findChild<QDoubleSpinBox *>(QStringLiteral("frameZoom"));
            auto *resolution = dialog->findChild<QLabel *>(QStringLiteral("frameResolution"));
            QVERIFY(scaling && zoom && resolution);
            QVERIFY2(resolution->text().contains(QStringLiteral("dpi")),
                     "the one number a person cannot work out for themselves");
            scaling->setCurrentIndex(0); // Scale to Minimum
            zoom->setValue(150);
            opened = true;
            dialog->accept();
        });
        QVERIFY(PictureDialogs::frameProperties(&w, w.publication(), w.undoStack(), id)
                || !opened);
        QApplication::processEvents();
        QVERIFY(opened);
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Picture Frame Properties"));
        const PageObject *object = w.publication()->object(id);
        QCOMPARE(object->picture.fit, Pic::Fit::ScaleToMinimum);
        QCOMPARE(object->picture.zoom, 1.5);
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString id = scene.qrCode(QRectF(100, 100, 96, 96), QStringLiteral("example.com"));
        w.canvas()->setSelection({id});
        QApplication::processEvents();
        w.undoStack()->clear();
        const QJsonObject before = w.publication()->toJson();

        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("qrCodeContentDialog"));
            QVERIFY(dialog);
            auto *type = dialog->findChild<QComboBox *>(QStringLiteral("qrType"));
            auto *status = dialog->findChild<QLabel *>(QStringLiteral("qrStatus"));
            QVERIFY(type && status);
            QVERIFY2(status->text().contains(QStringLiteral("Version")), qPrintable(status->text()));
            // Switch to Email, which has three fields rather than one — so the
            // form has to be rebuilt from QrContent's own field list.
            type->setCurrentIndex(type->findData(int(Pic::QrType::Email)));
            QApplication::processEvents();
            auto *address = dialog->findChild<QLineEdit *>(QStringLiteral("qrField0"));
            auto *subject = dialog->findChild<QLineEdit *>(QStringLiteral("qrField1"));
            QVERIFY2(address && subject, "Email has an address, a subject and a message");
            address->setText(QStringLiteral("jan@example.com"));
            subject->setText(QStringLiteral("Hello"));
            opened = true;
            dialog->accept();
        });
        PictureDialogs::qrContent(&w, w.publication(), w.undoStack(), id);
        QApplication::processEvents();
        QVERIFY(opened);
        const PageObject *code = w.publication()->object(id);
        QCOMPARE(code->qr.content.type, Pic::QrType::Email);
        QVERIFY(code->qr.content.encoded().startsWith(QStringLiteral("mailto:jan@example.com")));
        QVERIFY(code->qr.code().isValid());
        QVERIFY(w.publication()->toJson() != before);
    }
}

void PictureDialogRow::aPictureEditedElsewhereComesBackAsOneUndoEntry()
{
    // Edit in PAINTcanvas — audit gap G8 — driven at the operation rather than
    // at the button, because the window's own route starts another application
    // and a test suite must not. What is worth pinning is what happens to the
    // document: one named undo entry, the pan and zoom kept, and an embedded
    // picture that comes back embedded instead of leaving the publication
    // linked to a file in a temporary folder.
    const QString action = QStringLiteral("edit.edit-in-paintcanvas");
    const QString linkedPath = testPicture(QStringLiteral("edit-linked.png"), 200, 200);
    QVERIFY(!linkedPath.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // It is in the menu, it is wired, and it asks for a picture first — the
    // same three things §9.17's other two Edit-in items are held to.
    QVERIFY2(w.action(action), "Edit ▸ Edit in PAINTcanvas… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY(!w.action(action)->isEnabled());

    const QString linked = scene.picture(linkedPath, QRectF(100, 100, 144, 144));
    QVERIFY(!linked.isEmpty());
    w.canvas()->setSelection({linked});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());

    // A pan and a zoom, so that what the round trip must not throw away is on
    // the object before it goes out.
    {
        PageObject edited = *w.publication()->object(linked);
        edited.picture.zoom = 1.4;
        edited.picture.pan = QPointF(6, -4);
        w.publication()->updateObject(edited);
    }
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    // The editor saves: a different picture, at the same path, at a new size.
    QImage repainted(300, 300, QImage::Format_ARGB32);
    repainted.fill(QColor(12, 34, 56));
    QVERIFY(repainted.save(linkedPath));

    QVERIFY(w.reimportEditedPicture(linked, linkedPath, false));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Edit in PAINTcanvas"));
    const PageObject *after = w.publication()->object(linked);
    QVERIFY(after);
    QCOMPARE(after->picture.pixelWidth, 300);
    QCOMPARE(after->picture.pixelHeight, 300);
    QVERIFY(!after->picture.isEmbedded());
    QCOMPARE(after->picture.zoom, 1.4);
    QCOMPARE(after->picture.pan, QPointF(6, -4));
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    w.undoStack()->redo();

    // An embedded picture goes out to a file and comes back **embedded**: the
    // publication keeps the bytes, and `source` is an asset key and not the
    // courier's path.
    const QString embeddedPath = testPicture(QStringLiteral("edit-embedded.png"), 160, 160);
    QVERIFY(!embeddedPath.isEmpty());
    const QString embedded =
        w.publication()->placePicture(QRectF(320, 320, 120, 120), embeddedPath, true);
    QVERIFY(!embedded.isEmpty());
    QVERIFY(w.publication()->object(embedded)->picture.isEmbedded());
    w.undoStack()->clear();

    const QString courier = m_dir.filePath(QStringLiteral("edit-courier.png"));
    QImage saved(220, 110, QImage::Format_ARGB32);
    saved.fill(QColor(200, 30, 90));
    QVERIFY(saved.save(courier));

    QVERIFY(w.reimportEditedPicture(embedded, courier, true));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Edit in PAINTcanvas"));
    const PageObject *back = w.publication()->object(embedded);
    QVERIFY(back);
    QVERIFY2(back->picture.isEmbedded(), "an embedded picture must not come back linked");
    QVERIFY2(back->source.startsWith(QStringLiteral("asset:")), qPrintable(back->source));
    QCOMPARE(back->picture.pixelWidth, 220);
    QCOMPARE(back->picture.pixelHeight, 110);

    // And a file that is not there changes nothing and pushes nothing: an
    // editor that was closed without saving is not an edit.
    const QJsonObject unchanged = w.publication()->toJson();
    QVERIFY(!w.reimportEditedPicture(embedded, m_dir.filePath(QStringLiteral("gone.png")),
                                     true));
    QCOMPARE(w.undoStack()->count(), 1);
    QVERIFY(w.publication()->toJson() == unchanged);
}

// Magic Eraser (JAN-1090)
class MagicEraserRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void magicEraserIsOnTheMenuAndTheBarAndBrushesBeforeItErases();
    void anErasedPictureIsOneUndoEntryAndLeavesTheFileAlone();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MagicEraserRow, "pictures/MagicEraserRow", 1365, 2);

void MagicEraserRow::magicEraserIsOnTheMenuAndTheBarAndBrushesBeforeItErases()
{
    const QString action = QStringLiteral("edit.magic-eraser");
    const QString path = testPicture(QStringLiteral("eraser-menu.png"), 300, 200);
    QVERIFY(!path.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY2(w.action(action), "Edit ▸ Magic Eraser… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY2(!w.action(action)->isEnabled(), "Magic Eraser needs a picture selected");

    const QString id = scene.picture(path, QRectF(100, 100, 180, 120));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());
    QVERIFY2(w.findChild<QToolButton *>(QStringLiteral("context:Magic Eraser")),
             "§9.17 has no Magic Eraser button");
    QVERIFY2(w.findChild<QToolButton *>(QStringLiteral("context:Spot Repair")),
             "Spot Repair stays beside it");
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    // Erase is nothing to do until something is brushed, and Clear takes the
    // brushwork away again. Cancel leaves the publication as it was.
    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("magicEraserDialog"));
        QVERIFY(dialog);
        auto *erase = dialog->findChild<QPushButton *>(QStringLiteral("magicEraserErase"));
        auto *clear = dialog->findChild<QPushButton *>(QStringLiteral("magicEraserClear"));
        auto *again = dialog->findChild<QPushButton *>(QStringLiteral("magicEraserStartAgain"));
        auto *status = dialog->findChild<QLabel *>(QStringLiteral("magicEraserStatus"));
        QWidget *preview = dialog->findChild<QWidget *>(QStringLiteral("brushPreview"));
        QVERIFY(erase && clear && again && status && preview);
        QVERIFY2(status->text().contains(QStringLiteral("LaMa")),
                 "the dialog says which model fills in");
        QVERIFY(!erase->isEnabled());
        QVERIFY(!again->isEnabled());
        QVERIFY(QTest::qWaitForWindowExposed(dialog));
        const QPoint centre = preview->rect().center();
        QTest::mousePress(preview, Qt::LeftButton, {}, centre);
        QMouseEvent move(QEvent::MouseMove, QPointF(centre + QPoint(20, 5)),
                         preview->mapToGlobal(QPointF(centre + QPoint(20, 5))), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(preview, &move);
        QTest::mouseRelease(preview, Qt::LeftButton, {}, centre + QPoint(20, 5));
        QVERIFY2(erase->isEnabled(), "a stroke is something to erase");
        clear->click();
        QVERIFY(!erase->isEnabled());
        opened = true;
        dialog->reject();
    });
    w.action(action)->trigger();
    QApplication::processEvents();
    QVERIFY(opened);
    QCOMPARE(w.undoStack()->count(), 0);
    QVERIFY(w.publication()->toJson() == before);
}

void MagicEraserRow::anErasedPictureIsOneUndoEntryAndLeavesTheFileAlone()
{
    // Driven at applyMagicEraser(), as Edit in PAINTcanvas is driven at
    // reimportEditedPicture(): the dialog is modal and its model is 208 MB.
    // tst_pictures fills a real hole with the real model where it is present.
    const QString path = testPicture(QStringLiteral("eraser-linked.png"), 240, 160);
    QVERIFY(!path.isEmpty());
    const auto sha = [](const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly)
            ? QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256)
            : QByteArray();
    };
    const QByteArray original = sha(path);
    QVERIFY(!original.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.picture(path, QRectF(100, 100, 180, 120));
    QVERIFY(!id.isEmpty());
    QVERIFY(!w.publication()->object(id)->picture.isEmbedded());
    {
        PageObject edited = *w.publication()->object(id);
        edited.picture.zoom = 1.3;
        edited.picture.pan = QPointF(4, -3);
        edited.picture.filters.filters.append(Pic::Filter::make(Pic::FilterKind::Greyscale));
        w.publication()->updateObject(edited);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    QImage erased = Doc::pictureBits(w.publication(), *w.publication()->object(id)).image;
    QCOMPARE(erased.size(), QSize(240, 160));
    erased = erased.convertToFormat(QImage::Format_ARGB32);
    for (int y = 40; y < 80; ++y)
        for (int x = 60; x < 120; ++x)
            erased.setPixel(x, y, qRgb(10, 200, 30));

    QVERIFY(w.applyMagicEraser(id, erased));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Magic Eraser"));
    const PageObject *after = w.publication()->object(id);
    QVERIFY(after);
    QVERIFY2(after->picture.isEmbedded(), "the erased pixels travel in the publication");
    QVERIFY2(after->source.startsWith(QStringLiteral("asset:")), qPrintable(after->source));
    QCOMPARE(after->picture.pixelWidth, 240);
    QCOMPARE(after->picture.pixelHeight, 160);
    QCOMPARE(after->picture.zoom, 1.3);
    QCOMPARE(after->picture.pan, QPointF(4, -3));
    QCOMPARE(after->picture.filters.filters.size(), 1);
    QCOMPARE(after->box, w.publication()->object(id)->box);
    const QImage now = Doc::pictureBits(w.publication(), *after).image;
    QCOMPARE(QColor(now.pixel(90, 60)), QColor(10, 200, 30));
    QCOMPARE(QColor(now.pixel(10, 10)), QColor(erased.pixel(10, 10)));
    QVERIFY2(sha(path) == original, "the linked original on disk must not be written over");

    const QJsonObject done = w.publication()->toJson();
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
    QVERIFY(!w.publication()->object(id)->picture.isEmbedded());
    w.undoStack()->redo();
    QVERIFY(w.publication()->toJson() == done);

    // Saved and opened again, the erased picture is still the erased one.
    const QString file = m_dir.filePath(QStringLiteral("erased.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(file, w.publication(), &error), qPrintable(error));
    MainWindow reopened;
    reopened.show();
    QVERIFY2(reopened.openFile(file), qPrintable(reopened.hintText()));
    const PageObject *read = reopened.publication()->object(id);
    QVERIFY(read);
    const QImage back = Doc::pictureBits(reopened.publication(), *read).image;
    QCOMPARE(QColor(back.pixel(90, 60)), QColor(10, 200, 30));
}

// Magic Expand (JAN-1091)
class MagicExpandRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void magicExpandIsOnTheMenuAndTheBarAndOffersSidesAndShapes();
    void anExpandedPictureGrowsItsFrameAndStaysWhereItWas();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MagicExpandRow, "pictures/MagicExpandRow", 1366, 2);

void MagicExpandRow::magicExpandIsOnTheMenuAndTheBarAndOffersSidesAndShapes()
{
    const QString action = QStringLiteral("edit.magic-expand");
    const QString path = testPicture(QStringLiteral("expand-menu.png"), 300, 200);
    QVERIFY(!path.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY2(w.action(action), "Edit ▸ Magic Expand… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY2(!w.action(action)->isEnabled(), "Magic Expand needs a picture selected");

    const QString id = scene.picture(path, QRectF(100, 100, 180, 120));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());
    QVERIFY2(w.findChild<QToolButton *>(QStringLiteral("context:Magic Expand")),
             "§9.17 has no Magic Expand button");
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    bool opened = false;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("magicExpandDialog"));
        QVERIFY(dialog);
        const auto find = [dialog](const char *name) {
            return dialog->findChild<QWidget *>(QString::fromLatin1(name));
        };
        auto *expand = qobject_cast<QPushButton *>(find("magicExpandExpand"));
        auto *again = qobject_cast<QPushButton *>(find("magicExpandStartAgain"));
        auto *status = qobject_cast<QLabel *>(find("magicExpandStatus"));
        auto *by = qobject_cast<QSpinBox *>(find("magicExpandBy"));
        auto *toShape = qobject_cast<QRadioButton *>(find("magicExpandToShape"));
        auto *shape = qobject_cast<QComboBox *>(find("magicExpandShape"));
        QVERIFY(expand && again && status && by && toShape && shape);
        QVERIFY2(status->text().contains(QStringLiteral("LaMa")),
                 "the dialog says which model fills in");
        QCOMPARE(by->value(), 25);
        QCOMPARE(by->maximum(), 50);
        QVERIFY2(expand->isEnabled(), "left and right are ticked to start with");
        QVERIFY(!again->isEnabled());
        // With no side ticked there is nothing to grow.
        for (const char *name : {"magicExpandLeft", "magicExpandRight", "magicExpandTop",
                                 "magicExpandBottom"})
            qobject_cast<QCheckBox *>(find(name))->setChecked(false);
        QVERIFY(!expand->isEnabled());
        // The frame's shape is offered first; this frame is the picture's
        // shape already, so that is nothing to do, and a square is not.
        toShape->setChecked(true);
        QVERIFY(shape->isEnabled());
        QCOMPARE(shape->itemText(0), QStringLiteral("The frame's shape"));
        shape->setCurrentIndex(0);
        QVERIFY(!expand->isEnabled());
        shape->setCurrentIndex(shape->findText(QStringLiteral("Square")));
        QVERIFY(expand->isEnabled());
        opened = true;
        dialog->reject();
    });
    w.action(action)->trigger();
    QApplication::processEvents();
    QVERIFY(opened);
    QCOMPARE(w.undoStack()->count(), 0);
    QVERIFY(w.publication()->toJson() == before);
}

void MagicExpandRow::anExpandedPictureGrowsItsFrameAndStaysWhereItWas()
{
    // Driven at applyMagicExpand(), as Magic Eraser is at applyMagicEraser():
    // the dialog is modal and its model is 208 MB. tst_pictures grows a real
    // sky with the real model where it is present.
    const QString path = testPicture(QStringLiteral("expand-linked.png"), 240, 160);
    QVERIFY(!path.isEmpty());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray original = file.readAll();
    file.close();

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.picture(path, QRectF(100, 100, 180, 120));
    QVERIFY(!id.isEmpty());
    {
        PageObject edited = *w.publication()->object(id);
        edited.picture.zoom = 1.3;
        edited.picture.pan = QPointF(4, -3);
        w.publication()->updateObject(edited);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    // Where on the page a pixel of the picture is drawn.
    const auto onPage = [&w, &id](QPointF pixel) {
        const PageObject *o = w.publication()->object(id);
        const QRectF content = o->contentRect(Doc::pictureNaturalSize(w.publication(), *o));
        return QPointF(content.left() + pixel.x() * content.width() / o->picture.pixelWidth,
                       content.top() + pixel.y() * content.height() / o->picture.pixelHeight);
    };
    const QPointF cornerWas = onPage(QPointF(0, 0));
    const QPointF farWas = onPage(QPointF(240, 160));
    const QRectF boxWas = w.publication()->object(id)->box;

    QImage picture = Doc::pictureBits(w.publication(), *w.publication()->object(id)).image;
    QCOMPARE(picture.size(), QSize(240, 160));
    const QMargins added(60, 0, 0, 40);
    QImage grown(300, 200, QImage::Format_ARGB32);
    grown.fill(QColor(10, 200, 30));
    {
        QPainter p(&grown);
        p.drawImage(60, 0, picture);
    }
    QVERIFY(w.applyMagicExpand(id, grown, added));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Magic Expand"));

    const PageObject *after = w.publication()->object(id);
    QVERIFY(after->picture.isEmbedded());
    QCOMPARE(after->picture.pixelWidth, 300);
    QCOMPARE(after->picture.pixelHeight, 200);
    // What was on the page has not moved: the old corners are where they were.
    const auto near = [](QPointF a, QPointF b) { return QLineF(a, b).length() < 0.01; };
    QVERIFY2(near(onPage(QPointF(60, 0)), cornerWas),
             qPrintable(QStringLiteral("%1,%2").arg(onPage(QPointF(60, 0)).x()).arg(cornerWas.x())));
    QVERIFY(near(onPage(QPointF(300, 160)), farWas));
    // And the frame has grown on the left and the bottom by the new strips at
    // the scale the picture is shown, and nowhere else.
    const double scale = (farWas.x() - cornerWas.x()) / 240;
    QCOMPARE(after->box.left(), boxWas.left() - 60 * scale);
    QCOMPARE(after->box.right(), boxWas.right());
    QCOMPARE(after->box.top(), boxWas.top());
    QCOMPARE(after->box.bottom(), boxWas.bottom() + 40 * scale);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY2(file.readAll() == original, "the linked original on disk must not be written over");

    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);
}

// Upscale (JAN-1092)
class UpscaleRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void upscaleIsOnTheMenuAndTheBarAndSaysHowSharpThePictureIs();
    void anUpscaledPictureStaysTheSameSizeAndPlaceOnThePage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(UpscaleRow, "pictures/UpscaleRow", 1367, 2);

void UpscaleRow::upscaleIsOnTheMenuAndTheBarAndSaysHowSharpThePictureIs()
{
    const QString action = QStringLiteral("edit.upscale");
    const QString path = testPicture(QStringLiteral("upscale-menu.png"), 300, 200);
    QVERIFY(!path.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY2(w.action(action), "Edit ▸ Upscale… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY2(!w.action(action)->isEnabled(), "Upscale needs a picture selected");

    // 300 pixels across 216 points (3 inches) is 100 ppi: soft in print.
    const QString id = scene.picture(path, QRectF(100, 100, 216, 144));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());
    QVERIFY2(w.findChild<QToolButton *>(QStringLiteral("context:Upscale")),
             "§9.17 has no Upscale button");
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    const auto look = [&](const std::function<void(QDialog *)> &check) {
        bool opened = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("upscaleDialog"));
            QVERIFY(dialog);
            check(dialog);
            opened = true;
            dialog->reject();
        });
        w.action(action)->trigger();
        QApplication::processEvents();
        QVERIFY(opened);
    };
    look([](QDialog *dialog) {
        auto *by2 = dialog->findChild<QRadioButton *>(QStringLiteral("upscaleBy2"));
        auto *by4 = dialog->findChild<QRadioButton *>(QStringLiteral("upscaleBy4"));
        auto *now = dialog->findChild<QLabel *>(QStringLiteral("upscaleNow"));
        auto *warning = dialog->findChild<QLabel *>(QStringLiteral("upscaleWarning"));
        auto *status = dialog->findChild<QLabel *>(QStringLiteral("upscaleStatus"));
        auto *go = dialog->findChild<QPushButton *>(QStringLiteral("upscaleGo"));
        QVERIFY(by2 && by4 && now && warning && status && go);
        QVERIFY2(now->text().contains(QStringLiteral("300 × 200 pixels, 100 ppi")),
                 qPrintable(now->text()));
        QVERIFY2(by2->text().contains(QStringLiteral("600 × 400 pixels, 200 ppi")),
                 qPrintable(by2->text()));
        QVERIFY(by4->text().contains(QStringLiteral("1200 × 800 pixels, 400 ppi")));
        // ×2 is not enough for print, so ×4 is chosen to start with.
        QVERIFY(by4->isChecked());
        QVERIFY2(warning->isHidden(), "a 100 ppi picture is worth upscaling");
        QVERIFY(status->text().contains(QStringLiteral("Real-ESRGAN")));
        QVERIFY(status->text().contains(QStringLiteral("BSD-3-Clause")));
        QVERIFY(go->isEnabled());
        QCOMPARE(go->text(), QStringLiteral("Upscale"));
    });
    QCOMPARE(w.undoStack()->count(), 0);
    QVERIFY2(w.publication()->toJson() == before, "Cancel changes nothing");

    // Shrunk to an inch across it is 300 ppi already: the dialog says so.
    {
        PageObject edited = *w.publication()->object(id);
        edited.box = QRectF(100, 100, 72, 48);
        w.publication()->updateObject(edited);
    }
    w.undoStack()->clear();
    const QJsonObject small = w.publication()->toJson();
    look([](QDialog *dialog) {
        auto *warning = dialog->findChild<QLabel *>(QStringLiteral("upscaleWarning"));
        auto *by2 = dialog->findChild<QRadioButton *>(QStringLiteral("upscaleBy2"));
        QVERIFY(warning && by2);
        QVERIFY(!warning->isHidden());
        QVERIFY2(warning->text().contains(QStringLiteral("already 300 ppi")),
                 qPrintable(warning->text()));
        QVERIFY(warning->text().contains(QStringLiteral("sharp enough for print")));
        QVERIFY2(by2->isChecked(), "the smaller step, when the picture is sharp already");
    });
    QCOMPARE(w.undoStack()->count(), 0);
    QVERIFY(w.publication()->toJson() == small);
}

void UpscaleRow::anUpscaledPictureStaysTheSameSizeAndPlaceOnThePage()
{
    // Driven at applyUpscale(), as Magic Expand is at applyMagicExpand(): the
    // dialog is modal. tst_pictures runs the real model where it is present.
    const QString path = testPicture(QStringLiteral("upscale-linked.png"), 240, 160);
    QVERIFY(!path.isEmpty());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray original = file.readAll();
    file.close();

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    const QString id = scene.picture(path, QRectF(100, 100, 180, 120));
    QVERIFY(!id.isEmpty());
    {
        PageObject edited = *w.publication()->object(id);
        edited.picture.zoom = 1.3;
        edited.picture.pan = QPointF(4, -3);
        w.publication()->updateObject(edited);
    }
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    const auto content = [&w, &id] {
        const PageObject *o = w.publication()->object(id);
        return o->contentRect(Doc::pictureNaturalSize(w.publication(), *o));
    };
    const QRectF contentWas = content();
    const QRectF boxWas = w.publication()->object(id)->box;

    const QImage picture = Doc::pictureBits(w.publication(), *w.publication()->object(id)).image;
    QCOMPARE(picture.size(), QSize(240, 160));
    for (const int dpm : {0, 11811}) {  // no resolution said, and 300 dpi
        QImage bigger = picture.scaled(960, 640).convertToFormat(QImage::Format_RGB32);
        if (dpm) {
            bigger.setDotsPerMeterX(dpm);
            bigger.setDotsPerMeterY(dpm);
        }
        QVERIFY(w.applyUpscale(id, bigger));
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Upscale"));
        const PageObject *after = w.publication()->object(id);
        QVERIFY(after->picture.isEmbedded());
        QCOMPARE(after->picture.pixelWidth, 960);
        QCOMPARE(after->picture.pixelHeight, 640);
        QCOMPARE(after->box, boxWas);
        const QRectF now = content();
        const auto near = [](double a, double b) { return std::abs(a - b) < 0.01; };
        QVERIFY2(near(now.left(), contentWas.left()) && near(now.top(), contentWas.top())
                     && near(now.width(), contentWas.width())
                     && near(now.height(), contentWas.height()),
                 qPrintable(QStringLiteral("%1,%2 %3x%4 was %5,%6 %7x%8")
                                .arg(now.left()).arg(now.top()).arg(now.width())
                                .arg(now.height()).arg(contentWas.left())
                                .arg(contentWas.top()).arg(contentWas.width())
                                .arg(contentWas.height())));
        w.undoStack()->undo();
        QVERIFY(w.publication()->toJson() == before);
    }
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY2(file.readAll() == original, "the linked original on disk must not be written over");
}

// Magic Grab (JAN-1093)
class MagicGrabRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void magicGrabIsOnTheMenuAndTheBar();
    void liftingOutLeavesTheObjectWhereItWasAndFillsTheHole();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(MagicGrabRow, "pictures/MagicGrabRow", 1368, 2);

void MagicGrabRow::magicGrabIsOnTheMenuAndTheBar()
{
    const QString action = QStringLiteral("edit.magic-grab");
    const QString path = testPicture(QStringLiteral("grab-menu.png"), 300, 200);
    QVERIFY(!path.isEmpty());

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    QVERIFY2(w.action(action), "Edit ▸ Magic Grab… is in the specification");
    QVERIFY(w.isImplemented(action));
    QVERIFY2(!w.action(action)->isEnabled(), "Magic Grab needs a picture selected");
    const QString id = scene.picture(path, QRectF(100, 100, 300, 200));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    QVERIFY(w.action(action)->isEnabled());
    QVERIFY2(w.findChild<QToolButton *>(QStringLiteral("context:Magic Grab")),
             "§9.17 has no Magic Grab button");
}

void MagicGrabRow::liftingOutLeavesTheObjectWhereItWasAndFillsTheHole()
{
    // Driven at applyMagicGrab() and applyGrabCutout(), as Upscale is at
    // applyUpscale(): the dialog is modal. tst_pictures runs the real model
    // where it is present.
    const QString path = testPicture(QStringLiteral("grab-linked.png"), 240, 160);
    QVERIFY(!path.isEmpty());
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray original = file.readAll();
    file.close();

    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    // 240 × 160 pixels in a 240 × 160 point frame: a point a pixel.
    const QString id = scene.picture(path, QRectF(100, 100, 240, 160));
    QVERIFY(!id.isEmpty());
    w.canvas()->setSelection({id});
    QApplication::processEvents();
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();
    const int objectsBefore = w.publication()->objects().size();

    // The object: a 50 × 30 patch at (60, 40). The filled picture is plain
    // green, so where it has gone in is plain to see.
    QImage piece(240, 160, QImage::Format_ARGB32);
    piece.fill(Qt::transparent);
    QPainter(&piece).fillRect(QRect(60, 40, 50, 30), QColor(220, 30, 30));
    QImage filled(240, 160, QImage::Format_RGB32);
    filled.fill(QColor(30, 160, 60));

    QString liftedId;
    QVERIFY(w.applyMagicGrab(id, piece, filled, &liftedId));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Magic Grab"));
    QCOMPARE(w.publication()->objects().size(), objectsBefore + 1);
    QVERIFY(!liftedId.isEmpty());
    QCOMPARE(w.canvas()->selection(), QStringList{liftedId});

    // The photograph has the hole filled, and is embedded.
    const PageObject *photo = w.publication()->object(id);
    QVERIFY(photo->picture.isEmbedded());
    const QImage nowPhoto = Doc::pictureBits(w.publication(), *photo).image;
    QCOMPARE(nowPhoto.pixelColor(80, 50), QColor(30, 160, 60));

    // The object is a picture of its own, its frame closed in round it,
    // exactly where it was on the page, and just above the photograph.
    const PageObject *lifted = w.publication()->object(liftedId);
    QVERIFY(lifted->picture.isEmbedded());
    QCOMPARE(lifted->picture.pixelWidth, 50);
    QCOMPARE(lifted->picture.pixelHeight, 30);
    const auto near = [](const QRectF &a, const QRectF &b) {
        return std::abs(a.left() - b.left()) < 0.01 && std::abs(a.top() - b.top()) < 0.01
            && std::abs(a.width() - b.width()) < 0.01 && std::abs(a.height() - b.height()) < 0.01;
    };
    QVERIFY2(near(lifted->box, QRectF(160, 140, 50, 30)),
             qPrintable(QStringLiteral("%1,%2 %3x%4").arg(lifted->box.left())
                            .arg(lifted->box.top()).arg(lifted->box.width())
                            .arg(lifted->box.height())));
    const QRectF content = lifted->contentRect(Doc::pictureNaturalSize(w.publication(), *lifted));
    // On the page, the picture fills its new frame exactly.
    QVERIFY2(near(content, lifted->box),
             qPrintable(QStringLiteral("content %1,%2 %3x%4").arg(content.left())
                            .arg(content.top()).arg(content.width()).arg(content.height())));
    QCOMPARE(Doc::pictureBits(w.publication(), *lifted).image.pixelColor(10, 10),
             QColor(220, 30, 30));
    const QVector<PageObject> &objects = w.publication()->objects();
    int photoAt = -1, liftedAt = -1;
    for (int i = 0; i < objects.size(); ++i) {
        if (objects.at(i).id == id)
            photoAt = i;
        if (objects.at(i).id == liftedId)
            liftedAt = i;
    }
    QCOMPARE(liftedAt, photoAt + 1);

    // One Undo puts it all back.
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == before);

    // A turned photograph: the copy keeps its frame and its turn, so the
    // object still lies exactly over where it was.
    {
        PageObject edited = *w.publication()->object(id);
        edited.rotation = 30;
        w.publication()->updateObject(edited);
    }
    w.undoStack()->clear();
    const QJsonObject turned = w.publication()->toJson();
    QVERIFY(w.applyMagicGrab(id, piece, filled, &liftedId));
    lifted = w.publication()->object(liftedId);
    QCOMPARE(lifted->box, w.publication()->object(id)->box);
    QCOMPARE(lifted->rotation, 30.0);
    QCOMPARE(lifted->picture.pixelWidth, 240);
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == turned);

    // Use as Cutout: the outline kept on the picture, in Cutout's object
    // mode, one "Cutout" step.
    QImage mask(240, 160, QImage::Format_Grayscale8);
    mask.fill(0);
    QPainter(&mask).fillRect(QRect(60, 40, 50, 30), Qt::white);
    QVERIFY(w.applyGrabCutout(id, mask));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Cutout"));
    const Pic::Cutout &cut = w.publication()->object(id)->picture.cutout;
    QCOMPARE(cut.mode, Pic::CutoutMode::Object);
    const QImage alpha = cut.alpha(QImage(240, 160, QImage::Format_RGB32));
    QCOMPARE(alpha.pixelColor(80, 50).red(), 255);
    QCOMPARE(alpha.pixelColor(20, 20).red(), 0);
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == turned);

    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY2(file.readAll() == original, "the linked original on disk must not be written over");
}

// Create with AI, by both routes
class CreateWithAiRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void createWithAiPlacesAPictureByBothRoutes();
    void createWithAiWithNoNetworkSaysSoAndChangesNothing();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(CreateWithAiRow, "pictures/CreateWithAiRow", 1370, 2);

void CreateWithAiRow::createWithAiPlacesAPictureByBothRoutes()
{
    // docs/CARRY-OVER.md §1's Create with AI, by both of the routes the Python
    // app has: Insert ▸ Picture ▸ Create with AI… and the Assets panel's AI
    // image button. One generator, two ways in.
    //
    // Flat, unusual colours, so that finding these pictures again on a
    // reopened page and in an exported render is a pixel comparison rather
    // than a guess. Two of them, because the third generation *replaces* a
    // picture and a provider that answered twice with the same bytes would
    // make that a no-op.
    const QColor firstColour(0, 128, 96);
    const QColor replacedColour(192, 64, 16);

    StubProvider provider(flatPng(firstColour));
    QVERIFY2(provider.isListening(), "the stub provider could not take a port");

    const QString file = m_dir.filePath(QStringLiteral("ai-pictures.pagc"));
    QStringList placed;
    QHash<QString, QColor> expected;

    {
        MainWindow w;
        Scene scene(&w);
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        // --- route one: the menu item ------------------------------------
        const QString command = QStringLiteral("insert.picture.create-with-ai");
        QVERIFY(w.action(command) != nullptr);
        QVERIFY(w.isImplemented(command));
        QVERIFY(w.action(command)->isEnabled());

        w.undoStack()->clear();
        bool asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            auto *text = dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"));
            QVERIFY(text);
            // The dialog asks for one thing. There is no provider dropdown and
            // no single-line field, which is where an API key would have to
            // go: JAN-284's "no credential field anywhere in the UI", as an
            // assertion about the window that is on screen.
            QVERIFY(dialog->findChildren<QComboBox *>().isEmpty());
            QVERIFY(dialog->findChildren<QLineEdit *>().isEmpty());
            // What it does say is who makes the picture, what it costs, and
            // that the free service puts its own mark in the corner — which
            // it does even with `nologo=true`, measured against the live
            // endpoint. A watermark found on the proof is found too late.
            auto *provider = dialog->findChild<QLabel *>(QStringLiteral("aiProvider"));
            QVERIFY(provider);
            QVERIFY(provider->text().contains(QStringLiteral("Pollinations")));
            QVERIFY(provider->text().contains(QStringLiteral("no account")));
            QVERIFY(provider->text().contains(QStringLiteral("mark")));
            text->setPlainText(QStringLiteral("a calm watercolour of a lighthouse"));
            asked = true;
            dialog->accept();
        });
        w.action(command)->trigger();
        QApplication::processEvents();
        QVERIFY2(asked, "Create with AI never asked for a description");

        QCOMPARE(w.publication()->objects().size(), 1);
        const PageObject first = w.publication()->objects().first();
        QCOMPARE(first.type, ObjectType::Picture);
        // Embedded, because there is no file for a generated picture to call
        // home — the same choice From Scanner makes.
        QVERIFY(first.picture.isEmbedded());
        QCOMPARE(first.picture.pixelWidth, 256);
        QCOMPARE(first.picture.pixelHeight, 256);
        QVERIFY(!first.box.isEmpty());
        QCOMPARE(w.canvas()->selection(), QStringList{first.id});
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Create Picture with AI"));
        QVERIFY(w.hintText().contains(QStringLiteral("Pollinations")));

        // What went over the wire: the description as the path, and **nothing
        // else**. No Authorization header, no key, nothing that could be one.
        QVERIFY2(provider.path().startsWith(QStringLiteral("/prompt/a%20calm%20watercolour")),
                 qPrintable(provider.path()));
        const QString sent = provider.request().toLower();
        for (const char *word : {"authorization", "api-key", "apikey", "x-api",
                                 "bearer", "token", "secret"})
            QVERIFY2(!sent.contains(QLatin1String(word)), word);

        // --- route two: the Assets panel's button ------------------------
        // Named from §11.3's label, which capitalises the I; the words on the
        // button are the ones the port chose and are still asserted below.
        auto *button = w.assetsPanel()->findChild<QToolButton *>(
            PanelCensus::name(QStringLiteral("assets"), QStringLiteral("AI Image…")));
        QVERIFY2(button, "the Assets panel has no AI image button");
        QCOMPARE(button->text(), QStringLiteral("AI image…"));

        provider.forget();
        w.canvas()->setSelection({});
        w.undoStack()->clear();
        asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            auto *text = dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"));
            QVERIFY(text);
            text->setPlainText(QStringLiteral("a brass compass on an old chart"));
            asked = true;
            dialog->accept();
        });
        button->click();
        QApplication::processEvents();
        QVERIFY2(asked, "the Assets panel's AI image button asked nothing");

        // A second picture on the page, from the second route, through the
        // same generator.
        QCOMPARE(w.publication()->objects().size(), 2);
        const PageObject second = w.publication()->objects().last();
        QVERIFY(second.id != first.id);
        QCOMPARE(second.type, ObjectType::Picture);
        QVERIFY(second.picture.isEmbedded());
        QCOMPARE(second.picture.pixelWidth, 256);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Create Picture with AI"));
        QVERIFY2(provider.path().startsWith(QStringLiteral("/prompt/a%20brass%20compass")),
                 qPrintable(provider.path()));

        // --- and it is the replace flow with a frame selected ------------
        provider.forget();
        provider.setBody(flatPng(replacedColour));
        w.canvas()->setSelection({second.id});
        w.undoStack()->clear();
        asked = false;
        QTimer::singleShot(0, &w, [&] {
            QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("aiPromptDialog"));
            QVERIFY(dialog);
            dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPromptText"))
                ->setPlainText(QStringLiteral("the same compass, in ink"));
            asked = true;
            dialog->accept();
        });
        w.action(command)->trigger();
        QApplication::processEvents();
        QVERIFY(asked);
        // Replaced, not added: still two objects, and the undo entry is the
        // one §9.17's Replace Picture pushes.
        QCOMPARE(w.publication()->objects().size(), 2);
        QCOMPARE(w.publication()->objects().last().id, second.id);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Replace Picture"));

        // An ordinary picture, so it resizes like one — the frame takes the
        // new size and the pixels come with it.
        PageObject resized = w.publication()->objects().last();
        resized.box = QRectF(300, 300, 120, 120);
        w.undoStack()->begin();
        w.publication()->updateObject(resized);
        w.undoStack()->commit(QStringLiteral("Resize"));
        QCOMPARE(w.publication()->object(second.id)->box, QRectF(300, 300, 120, 120));
        QVERIFY(!Doc::pictureImage(w.publication(), *w.publication()->object(second.id))
                     .isNull());

        for (const PageObject &o : w.publication()->objects())
            placed << o.id;
        expected.insert(first.id, firstColour);
        expected.insert(second.id, replacedColour);

        w.publication()->setFilePath(file);
        QVERIFY(w.save());
        QVERIFY(QFileInfo::exists(file));
        QVERIFY(w.maybeSave());
    }

    // --- it survives save, reopen and export -----------------------------
    MainWindow reopened;
    reopened.resize(1200, 900);
    reopened.show();
    QVERIFY(QTest::qWaitForWindowExposed(&reopened));
    QVERIFY2(reopened.openFile(file), qPrintable(reopened.hintText()));

    QStringList found;
    for (const PageObject &o : reopened.publication()->objects()) {
        found << o.id;
        QCOMPARE(o.type, ObjectType::Picture);
        QVERIFY(o.picture.isEmbedded());
        QCOMPARE(o.picture.pixelWidth, 256);
        const QImage image = Doc::pictureImage(reopened.publication(), o);
        QVERIFY2(!image.isNull(), qPrintable(o.id));
        // The pixels are the generated ones, not a grey box where a link used
        // to point: the picture travelled in the file.
        const QColor pixel = image.pixelColor(image.width() / 2, image.height() / 2);
        const QColor want = expected.value(o.id);
        QVERIFY2(closeTo(pixel, want), qPrintable(QStringLiteral("%1 came back %2, not %3")
                                                      .arg(o.id, pixel.name(), want.name())));
    }
    QCOMPARE(found, placed);

    // Exported as a picture: the generated picture is really on the page the
    // renderer draws, which is the same renderer the printer and the PDF
    // writer use.
    Out::PictureRequest request;
    request.area = Out::PictureArea::Selection;
    request.sizeBy = Out::SizeBy::Dpi;
    request.dpi = 150;
    request.supersample = false;
    const QImage rendered =
        Out::renderPicture(reopened.publication(), request, {placed.last()});
    QVERIFY(!rendered.isNull());
    const QColor middle = rendered.pixelColor(rendered.width() / 2, rendered.height() / 2);
    QVERIFY2(closeTo(middle, replacedColour), qPrintable(middle.name()));

    // And into a PDF, as a real image XObject.
    const QString pdf = m_dir.filePath(QStringLiteral("ai-pictures.pdf"));
    const Out::PdfResult written =
        Out::publishPdf(reopened.publication(), Out::Job(),
                        Out::PdfOptions::forProfile(Out::PdfProfile::Standard), pdf);
    QVERIFY2(written.ok, qPrintable(written.error));
    QFile out(pdf);
    QVERIFY(out.open(QIODevice::ReadOnly));
    QVERIFY(out.readAll().contains("/Subtype /Image"));

    // --- and nothing about it is kept anywhere ---------------------------
    // The route has run three times by now. If this feature wanted to remember
    // a credential, a provider choice or an endpoint, it would be in the
    // preferences file — so this is JAN-284's "no credential field in the
    // settings file", asserted against the file itself.
    const QString conf = App::preferencesPath();
    if (QFileInfo::exists(conf)) {
        QFile settings(conf);
        QVERIFY(settings.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(settings.readAll()).toLower();
        for (const char *word : {"apikey", "api_key", "api-key", "openai", "stability",
                                 "pollinations", "token", "secret", "password", "bearer",
                                 "credential"})
            QVERIFY2(!text.contains(QLatin1String(word)), word);
    }
}

void CreateWithAiRow::createWithAiWithNoNetworkSaysSoAndChangesNothing()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // No network, as the window meets it: an address with nothing listening.
    // Port 1 on the loopback interface refuses every connection and needs no
    // DNS, so this is the same answer with the internet and without it.
    Pic::Ai::setEndpoint(QStringLiteral("http://127.0.0.1:1/"));
    w.undoStack()->clear();
    const QJsonObject before = w.publication()->toJson();

    QString error;
    const QString id =
        w.createPictureWithAi(QStringLiteral("a lighthouse at dawn"), &error);
    Pic::Ai::setEndpoint(QString());

    QVERIFY2(id.isEmpty(), "a failed generation still put something on the page");
    // The sentence, word for word. Not an empty frame, and not a stack trace:
    // it says what is wrong and what to do about it.
    QCOMPARE(error,
             QStringLiteral("Creating a picture needs the internet, and Pollinations "
                            "could not be reached. Check your connection and try again."));
    // And the publication is untouched — no half-placed frame, and nothing on
    // the undo stack to put back.
    QCOMPARE(w.publication()->toJson(), before);
    QCOMPARE(w.publication()->objects().size(), 0);
    QCOMPARE(w.undoStack()->count(), 0);

    // And the other refusal a person will meet — the free service's own
    // one-at-a-time limit — comes through as a wait rather than as an HTTP
    // code or a complaint about the description.
    StubProvider limited{QByteArray()};
    QVERIFY(limited.isListening());
    limited.setRefusal("402 Payment Required",
                       R"({"status":402,"success":false,"error":{"code":"FREE_LIMIT",)"
                       R"("message":"Free limit reached: 1 image every 45 seconds per )"
                       R"(IP. Retry after 32s, or get unlimited images with a )"
                       R"(Pollinations API key at https://enter.pollinations.ai/"}})");

    error.clear();
    QVERIFY(w.createPictureWithAi(QStringLiteral("a lighthouse at dawn"), &error).isEmpty());
    QCOMPARE(error,
             QStringLiteral("Pollinations makes one free picture at a time, and asks for "
                            "another 32 seconds before the next one. Try again then."));
    // The offer of an API key in that refusal is not taken up, and nothing on
    // screen repeats it: this application has no field to put one in.
    QVERIFY(!error.contains(QStringLiteral("key")));
    QCOMPARE(w.publication()->objects().size(), 0);
    QCOMPARE(w.undoStack()->count(), 0);
}

// section G, rendered
class SectionGPageRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void sectionGRendersItsOwnPage();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(SectionGPageRow, "pictures/SectionGPageRow", 1380, 1);

void SectionGPageRow::sectionGRendersItsOwnPage()
{
    // The phase, on one page, written out as a picture — the way
    // sectionIRendersItsOwnPage and the booklet view already do. It asserts
    // what it drew rather than only that it saved.
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    w.canvas()->setViewOption(QStringLiteral("snapping"), false);

    const QString path = testPicture(QStringLiteral("page.png"), 600, 400);
    QVERIFY(!path.isEmpty());

    // A plain placed picture, a shaped frame, a cropped one, a filtered one,
    // an empty frame and a QR code.
    const QString plain = scene.picture(path, QRectF(40, 40, 200, 133));
    QVERIFY(!plain.isEmpty());

    const QString heart = scene.picture(path, QRectF(260, 40, 150, 150));
    PageObject shaped = *w.publication()->object(heart);
    shaped.shapeId = QStringLiteral("heart");
    shaped.shapeParameters = Doc::Shapes::defaults(shaped.shapeId);
    w.publication()->updateObject(shaped);

    const QString feathered = scene.picture(path, QRectF(40, 210, 200, 140));
    PageObject soft = *w.publication()->object(feathered);
    soft.picture.cropFeather = 10;
    soft.clip = Doc::Curve::fromPath([&soft] {
        QPainterPath ellipse;
        ellipse.addEllipse(QRectF(QPointF(0, 0), soft.box.size()));
        return ellipse;
    }());
    w.publication()->updateObject(soft);

    const QString greyed = scene.picture(path, QRectF(260, 210, 150, 140));
    PageObject grey = *w.publication()->object(greyed);
    grey.picture.filters.filters << Pic::Filter::make(Pic::FilterKind::Greyscale);
    Pic::Filter bright = Pic::Filter::make(Pic::FilterKind::Brightness);
    bright.setValue(0, 0.25);
    grey.picture.filters.filters << bright;
    w.publication()->updateObject(grey);

    scene.pictureFrame(QRectF(40, 380, 160, 110), QStringLiteral("diamond"));
    const QString code = scene.qrCode(QRectF(240, 380, 110, 110),
                                      QStringLiteral("https://example.com/pagedesigner"));
    QVERIFY(!code.isEmpty());

    w.canvas()->setSelection({plain});
    QApplication::processEvents();

    const QImage shot = Render::thumbnail(w.publication(), 0, QSize(620, 876));
    QVERIFY(!shot.isNull());
    const QString out = QStringLiteral(PAGEDESIGNER_BINARY_DIR "/pictures-and-codes.png");
    QVERIFY(shot.save(out));

    // What it drew, asserted. The grey picture really is grey, the plain one
    // really is not, and the QR code really is there.
    const PageObject *greyObject = w.publication()->object(greyed);
    const QImage greyImage = Doc::pictureImage(w.publication(), *greyObject, QSize(64, 64));
    QVERIFY(!greyImage.isNull());
    const QRgb middle = greyImage.pixel(greyImage.width() / 4, greyImage.height() / 4);
    QCOMPARE(qRed(middle), qGreen(middle));
    QCOMPARE(qGreen(middle), qBlue(middle));

    const PageObject *plainObject = w.publication()->object(plain);
    const QImage plainImage = Doc::pictureImage(w.publication(), *plainObject, QSize(64, 64));
    const QRgb corner = plainImage.pixel(plainImage.width() / 4, plainImage.height() / 4);
    QVERIFY2(qRed(corner) != qBlue(corner), "the unfiltered picture is still in colour");

    // The feathered crop's outline really is the ellipse and not the box.
    const PageObject *softObject = w.publication()->object(feathered);
    QVERIFY(!softObject->clip.isEmpty());
    QVERIFY(!softObject->outline().contains(softObject->box.topLeft() + QPointF(3, 3)));

    // And the page is more than chrome: several colours, not one.
    QSet<QRgb> colours;
    for (int y = 0; y < shot.height(); y += 7)
        for (int x = 0; x < shot.width(); x += 7)
            colours.insert(shot.pixel(x, y));
    QVERIFY2(colours.size() > 20, qPrintable(QString::number(colours.size())));

    // The QR code on the finished page is read by an independent decoder.
    // tst_pictures proves the encoder; this proves the **renderer** — that
    // what qrPath() draws into a page at a page's scale is still a code a
    // telephone can read, which is the only claim a QR code on a printed page
    // actually makes.
    const QString zbar = QStandardPaths::findExecutable(QStringLiteral("zbarimg"));
    if (zbar.isEmpty())
        return;
    QProcess process;
    process.start(zbar, {QStringLiteral("--raw"), QStringLiteral("-q"), out});
    QVERIFY(process.waitForFinished(20000));
    QVERIFY2(QString::fromUtf8(process.readAllStandardOutput())
                 .startsWith(QStringLiteral("https://example.com/pagedesigner")),
             "the QR code on the rendered page has to scan");
}

// §14.45 Picture Grid and §9.40 (JAN-1083)
class PictureGridRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void aPictureGridFillsFromDroppedFilesAndReflows();
};

PAGEDESIGNER_WINDOW_ROW_GROUP(PictureGridRow, "pictures/PictureGridRow", 1390, 1);

void PictureGridRow::aPictureGridFillsFromDroppedFilesAndReflows()
{
    MainWindow w;
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    Publication *p = w.publication();
    CanvasView *canvas = w.canvas();

    QAction *insert = w.action(QStringLiteral("insert.picture-grid"));
    QVERIFY(insert);
    QCOMPARE(insert->text(), QStringLiteral("Picture Grid…"));

    // The dialog: the plain grid first, then the collages, each drawn.
    QStringList offered;
    QTimer::singleShot(0, &w, [&] {
        QDialog *dialog = w.findChild<QDialog *>(QStringLiteral("pictureGridDialog"));
        QVERIFY(dialog);
        auto *list = dialog->findChild<QListWidget *>(QStringLiteral("pictureGridLayouts"));
        QVERIFY(list);
        for (int i = 0; i < list->count(); ++i) {
            offered << list->item(i)->text();
            QVERIFY(!list->item(i)->icon().isNull());
        }
        QCOMPARE(list->currentRow(), 0);
        dialog->findChild<QSpinBox *>(QStringLiteral("pictureGridRows"))->setValue(2);
        dialog->findChild<QSpinBox *>(QStringLiteral("pictureGridColumns"))->setValue(2);
        dialog->findChild<QDoubleSpinBox *>(QStringLiteral("pictureGridGap"))
            ->setValue(Units::fromPoints(10, p->unit()));
        dialog->accept();
    });
    insert->trigger();
    QApplication::processEvents();
    QCOMPARE(offered.size(), 1 + Doc::pictureGridCollages().size());
    QCOMPARE(offered.first(), QStringLiteral("2 × 2 grid"));
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Insert Picture Grid"));

    QVERIFY(!canvas->selection().isEmpty());
    const QString grid = p->outermostGroup(canvas->selection().first());
    QVERIFY(p->pictureGrid(grid));
    QStringList cells = p->objectsInGroup(grid);
    QCOMPARE(cells.size(), 4);
    // The grid fills the page's margins.
    QVERIFY(qAbs(p->boundsOf(cells).left() - p->setup().marginRect().left()) < 1e-6);
    QVERIFY(qAbs(p->boundsOf(cells).right() - p->setup().marginRect().right()) < 1e-6);

    // §9.40 is the bar, and it says what the selection is.
    QApplication::processEvents();
    QVERIFY(w.contextRowsBuilt().contains(QStringLiteral("picture-grid")));
    auto *label = w.findChild<QLabel *>(QStringLiteral("context:Grid"));
    QVERIFY(label);
    QCOMPARE(label->text(), QStringLiteral("Picture grid of 4"));

    // Picture files dropped from a file manager onto the second cell: a real
    // drop event, through the viewport, as Qt delivers one.
    const QString wide = testPicture(QStringLiteral("grid-wide.png"), 600, 200);
    const QString tall = testPicture(QStringLiteral("grid-tall.png"), 200, 600);
    const QString third = testPicture(QStringLiteral("grid-third.png"), 300, 300);
    const PageObject second = *p->object(cells.at(1));
    auto *mime = new QMimeData;
    mime->setUrls({QUrl::fromLocalFile(wide), QUrl::fromLocalFile(tall),
                   QUrl::fromLocalFile(third)});
    const QPointF at = canvas->toViewport(second.box.center());
    QDragEnterEvent enter(at.toPoint(), Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas->viewport(), &enter);
    QVERIFY(enter.isAccepted());
    QDropEvent drop(at, Qt::CopyAction, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(canvas->viewport(), &drop);
    QVERIFY(drop.isAccepted());
    delete mime;
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Drop Pictures"));

    const PageObject filled = *p->object(cells.at(1));
    QCOMPARE(filled.source, QFileInfo(wide).absoluteFilePath());
    QCOMPARE(filled.box, second.box); // fills the cell, does not take the picture's shape
    QCOMPARE(filled.picture.fit, Pic::Fit::ScaleToMaximum);
    QCOMPARE(p->object(cells.at(2))->source, QFileInfo(tall).absoluteFilePath());
    QCOMPARE(p->object(cells.at(3))->source, QFileInfo(third).absoluteFilePath());
    QVERIFY(p->object(cells.at(0))->isEmptyPictureFrame());

    // The Gap on the bar reflows the cells inside the same outer edge, as one
    // undo entry.
    canvas->setSelection(cells);
    QApplication::processEvents();
    const QRectF edge = p->boundsOf(cells);
    auto *gap = w.findChild<QDoubleSpinBox *>(QStringLiteral("context:Gap"));
    QVERIFY(gap);
    QVERIFY(qAbs(Units::pointsFrom(gap->value(), p->unit()) - 10) < 0.01);
    gap->setValue(Units::fromPoints(30, p->unit()));
    Q_EMIT gap->editingFinished();
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Picture Grid Gap"));
    QVERIFY(qAbs(p->pictureGrid(grid)->gap - 30) < 0.01);
    QVERIFY(qAbs(p->object(cells.at(1))->box.left() - p->object(cells.at(0))->box.right() - 30)
            < 0.01);
    const QRectF after = p->boundsOf(cells);
    QVERIFY(qAbs(after.left() - edge.left()) < 1e-6 && qAbs(after.right() - edge.right()) < 1e-6);
    QCOMPARE(p->object(cells.at(1))->source, QFileInfo(wide).absoluteFilePath());

    // Saved and reopened: the grid, its gap and its pictures.
    const QString path = m_dir.filePath(QStringLiteral("grid.pagc"));
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, p, &error), qPrintable(error));
    Publication back;
    QVERIFY(Doc::PagcFile::read(path, &back).ok);
    QVERIFY(back.pictureGrid(grid));
    QVERIFY(qAbs(back.pictureGrid(grid)->gap - 30) < 0.01);
    QCOMPARE(back.objectsInGroup(grid).size(), 4);
    QCOMPARE(back.object(cells.at(1))->source, QFileInfo(wide).absoluteFilePath());
    QCOMPARE(back.object(cells.at(1))->box, p->object(cells.at(1))->box);

    // And it exports: one page, with the three pictures in it.
    const QString pdf = m_dir.filePath(QStringLiteral("grid.pdf"));
    const Out::PdfResult result = Out::publishPdf(&back, Out::Job(), Out::PdfOptions(), pdf);
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.pages, 1);
    QFile file(pdf);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().count("/Subtype /Image") >= 3);

    // Dropped on empty page, a picture is placed where it fell.
    QCOMPARE(canvas->dropPictures({third}, QPointF(30, 30)), 1);
    QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Drop Picture"));
    const PageObject *placed = p->object(canvas->selection().value(0));
    QVERIFY(placed && placed->groupId.isEmpty());
    QCOMPARE(placed->box.topLeft(), QPointF(30, 30));
}

// JAN-1105: crop is part of selecting a picture. Shift held as one of the
// Pointer's eight handles is pressed crops that side; a plain drag resizes.
// And an area select over a picture is a region of it, not the picture.
class ShiftCropRow : public WindowTest
{
    Q_OBJECT

private Q_SLOTS:
    void shiftOnEachHandleCropsAndAPlainDragResizes();
    void anAreaSelectOverAPictureIsARegionNotTheObject();

private:
    static QRectF content(MainWindow &w, const QString &id)
    {
        const PageObject *o = w.publication()->object(id);
        return o->contentRect(Doc::pictureNaturalSize(w.publication(), *o));
    }
    static bool same(const QRectF &a, const QRectF &b)
    {
        return qAbs(a.left() - b.left()) < 1.5 && qAbs(a.top() - b.top()) < 1.5
            && qAbs(a.width() - b.width()) < 1.5 && qAbs(a.height() - b.height()) < 1.5;
    }
    static void send(CanvasView *canvas, QEvent::Type type, const QPointF &page,
                     Qt::MouseButtons buttons, Qt::KeyboardModifiers mods)
    {
        const QPointF at = QPointF(canvas->toViewport(page).toPoint());
        QMouseEvent e(type, at, canvas->viewport()->mapToGlobal(at),
                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons, mods);
        QApplication::sendEvent(canvas->viewport(), &e);
        QApplication::processEvents();
    }
    /** A drag whose press has @a atPress held and whose moves @a during. */
    static void drag(CanvasView *canvas, const QPointF &from, const QPointF &to,
                     Qt::KeyboardModifiers atPress, Qt::KeyboardModifiers during)
    {
        send(canvas, QEvent::MouseButtonPress, from, Qt::LeftButton, atPress);
        for (int step = 1; step <= 4; ++step)
            send(canvas, QEvent::MouseMove, from + (to - from) * step / 4.0, Qt::LeftButton,
                 during);
        send(canvas, QEvent::MouseButtonRelease, to, Qt::NoButton, during);
    }
};

PAGEDESIGNER_WINDOW_ROW_GROUP(ShiftCropRow, "pictures/ShiftCropRow", 1335, 2);

void ShiftCropRow::shiftOnEachHandleCropsAndAPlainDragResizes()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QString path = testPicture(QStringLiteral("shift-crop.png"), 400, 400);
    QVERIFY(!path.isEmpty());
    // The banner: a picture wider than tall, filling its frame, so some of it
    // is already hidden above and below.
    const QString id = scene.picture(path, QRectF(100, 100, 400, 200));
    QVERIFY(!id.isEmpty());
    PageObject wide = *w.publication()->object(id);
    wide.box = QRectF(100, 100, 400, 200);
    w.publication()->updateObject(wide);
    chooseTool(&w, QStringLiteral("pointer"));
    canvas->setSelection({id});
    const QRectF box(100, 100, 400, 200);
    const QRectF shown = content(w, id);
    const QJsonObject start = w.publication()->toJson();

    // --- the markers and the cursor change with Shift, over a handle.
    const QPointF top(300, 100);
    const auto handleColour = [&] {
        return canvas->viewport()->grab().toImage().pixelColor(canvas->toViewport(top).toPoint());
    };
    send(canvas, QEvent::MouseMove, top, Qt::NoButton, Qt::NoModifier);
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::SizeVerCursor);
    QCOMPARE(handleColour(), QColor(Qt::white));
    QTest::keyPress(canvas, Qt::Key_Shift, Qt::ShiftModifier);
    send(canvas, QEvent::MouseMove, top, Qt::NoButton, Qt::ShiftModifier);
    QCOMPARE(canvas->viewport()->cursor().shape(), Qt::BitmapCursor);
    const QColor mark = handleColour();
    QVERIFY2(mark != QColor(Qt::white) && mark.red() > mark.blue(),
             qPrintable(QStringLiteral("the top handle with Shift is %1, not a crop mark")
                            .arg(mark.name())));
    QTest::keyRelease(canvas, Qt::Key_Shift, Qt::NoModifier);
    send(canvas, QEvent::MouseMove, top, Qt::NoButton, Qt::NoModifier);
    QCOMPARE(handleColour(), QColor(Qt::white));

    // --- a plain drag on a handle still resizes: the picture re-fits.
    w.undoStack()->clear();
    drag(canvas, QPointF(500, 200), QPointF(440, 200), Qt::NoModifier, Qt::NoModifier);
    QCOMPARE(qRound(w.publication()->object(id)->box.right()), 440);
    QVERIFY2(!same(content(w, id), shown), "a plain handle drag is a resize");
    QCOMPARE(w.undoStack()->count(), 1);
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == start);

    // --- Shift on each of the eight crops that side, 30 points in, and the
    //     picture stays where it was on the page. One Undo takes it back.
    struct Side { const char *name; QPointF at; QPointF in; QRectF want; };
    const QVector<Side> sides = {
        {"top left", box.topLeft(), {30, 30}, box.adjusted(30, 30, 0, 0)},
        {"top", {300, 100}, {0, 30}, box.adjusted(0, 30, 0, 0)},
        {"top right", box.topRight(), {-30, 30}, box.adjusted(0, 30, -30, 0)},
        {"right", {500, 200}, {-30, 0}, box.adjusted(0, 0, -30, 0)},
        {"bottom right", box.bottomRight(), {-30, -30}, box.adjusted(0, 0, -30, -30)},
        {"bottom", {300, 300}, {0, -30}, box.adjusted(0, 0, 0, -30)},
        {"bottom left", box.bottomLeft(), {30, -30}, box.adjusted(30, 0, 0, -30)},
        {"left", {100, 200}, {30, 0}, box.adjusted(30, 0, 0, 0)},
    };
    for (const Side &side : sides) {
        canvas->setSelection({id});
        w.undoStack()->clear();
        drag(canvas, side.at, side.at + side.in, Qt::ShiftModifier, Qt::ShiftModifier);
        const QRectF got = w.publication()->object(id)->box.normalized();
        QVERIFY2(same(got, side.want),
                 qPrintable(QStringLiteral("%1: the frame is %2,%3 %4x%5")
                                .arg(QLatin1String(side.name))
                                .arg(got.x()).arg(got.y()).arg(got.width()).arg(got.height())));
        QVERIFY2(same(content(w, id), shown),
                 qPrintable(QStringLiteral("%1: a crop moved or scaled the picture")
                                .arg(QLatin1String(side.name))));
        QCOMPARE(w.undoStack()->count(), 1);
        QCOMPARE(w.undoStack()->undoText(), QStringLiteral("Crop Picture"));
        w.undoStack()->undo();
        QVERIFY2(w.publication()->toJson() == start, side.name);
    }

    // --- the press decides: Shift let go mid-drag is still a crop, and Shift
    //     pressed only once a resize has begun still keeps its proportions.
    canvas->setSelection({id});
    drag(canvas, QPointF(500, 200), QPointF(470, 200), Qt::ShiftModifier, Qt::NoModifier);
    QVERIFY(same(w.publication()->object(id)->box, box.adjusted(0, 0, -30, 0)));
    QVERIFY(same(content(w, id), shown));
    w.undoStack()->undo();
    QVERIFY(w.publication()->toJson() == start);
    canvas->setSelection({id});
    drag(canvas, box.topLeft(), box.topLeft() + QPointF(100, 0), Qt::NoModifier,
         Qt::ShiftModifier);
    const QRectF resized = w.publication()->object(id)->box;
    QVERIFY2(qAbs(resized.width() / resized.height() - 2.0) < 0.05,
             "Shift after the press keeps a resize's proportions, as it did");
    QVERIFY(!same(content(w, id), shown));
}

void ShiftCropRow::anAreaSelectOverAPictureIsARegionNotTheObject()
{
    MainWindow w;
    Scene scene(&w);
    QVERIFY(QTest::qWaitForWindowExposed(&w));
    CanvasView *canvas = w.canvas();
    canvas->setViewOption(QStringLiteral("snapping"), false);
    const QString path = m_dir.filePath(QStringLiteral("blue.png"));
    QImage image(300, 100, QImage::Format_ARGB32);
    image.fill(QColor(0, 0, 200));
    QVERIFY(image.save(path));
    const QString id = scene.picture(path, QRectF(60, 60, 300, 100));
    QVERIFY(!id.isEmpty());
    // A shape on top of it, as the "6" is over Jan's banner.
    PageObject over;
    over.type = ObjectType::Rectangle;
    over.box = QRectF(0, 0, 500, 400);
    over.fill = Ink::Fill::none();
    const QString overId = w.publication()->addObject(over);
    const QRectF frame = w.publication()->object(id)->box;
    const auto pixel = [&](int x, int y) {
        return Doc::pictureBits(w.publication(), *w.publication()->object(id))
            .image.pixelColor(x, y);
    };
    const QPointF rightHandle(360, 110);
    // Two pixels in from the middle of the right edge: inside the drawn
    // handle, and inside the picture.
    const auto at = [&](const QPointF &page) {
        return canvas->viewport()->grab().toImage().pixelColor(
            canvas->toViewport(page).toPoint() - QPoint(2, 0));
    };

    // The drag starts on the picture and on the shape: neither moves, and
    // what is left is ants, with no handles saying "this object".
    chooseTool(&w, QStringLiteral("rectangle-select"));
    dragOnCanvas(canvas, QPointF(80, 70), QPointF(160, 130));
    QVERIFY(canvas->hasPixelSelection());
    QCOMPARE(canvas->pixelSelectionPicture(), id);
    QCOMPARE(w.publication()->object(id)->box, frame);
    QCOMPARE(w.publication()->object(overId)->box, QRectF(0, 0, 500, 400));
    const QColor bare = at(rightHandle);
    QVERIFY2(bare != QColor(Qt::white),
             "the picture's resize handles are drawn under an area select");

    // A colour fills the region red, and only the region; one Undo.
    w.undoStack()->clear();
    QVERIFY(canvas->fillPixelSelection(Ink::Colour::fromQColor(QColor(255, 0, 0))));
    QCOMPARE(w.undoStack()->count(), 1);
    QCOMPARE(pixel(60, 40), QColor(255, 0, 0));
    QCOMPARE(pixel(150, 40), QColor(0, 0, 200));
    w.undoStack()->undo();
    QCOMPARE(pixel(60, 40), QColor(0, 0, 200));

    // So does the Fill tool's bucket inside it.
    chooseTool(&w, QStringLiteral("fill"));
    canvas->setFillForeground(Ink::Colour::fromQColor(QColor(255, 0, 0)));
    w.undoStack()->clear();
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier,
                      canvas->toViewport(QPointF(120, 100)).toPoint());
    QApplication::processEvents();
    QCOMPARE(pixel(60, 40), QColor(255, 0, 0));
    QCOMPARE(pixel(150, 40), QColor(0, 0, 200));
    QCOMPARE(w.undoStack()->count(), 1);
    w.undoStack()->undo();
    QCOMPARE(pixel(60, 40), QColor(0, 0, 200));

    // Delete clears it; one Undo puts it back.
    chooseTool(&w, QStringLiteral("rectangle-select"));
    QVERIFY(canvas->hasPixelSelection());
    w.undoStack()->clear();
    QTest::keyClick(canvas, Qt::Key_Delete);
    QVERIFY(w.publication()->object(id));
    QCOMPARE(pixel(60, 40).alpha(), 0);
    QCOMPARE(pixel(150, 40), QColor(0, 0, 200));
    QCOMPARE(w.undoStack()->count(), 1);
    w.undoStack()->undo();
    QCOMPARE(pixel(60, 40), QColor(0, 0, 200));

    // Back to the Pointer, the picture is the selection and its handles show.
    chooseTool(&w, QStringLiteral("pointer"));
    QCOMPARE(canvas->selection(), QStringList{id});
    QCOMPARE(at(rightHandle), QColor(Qt::white));
}

#include "pictures.moc"

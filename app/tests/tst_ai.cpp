// Create with AI (JAN-994): the menu bar's prompt box that makes a page.
//
// Every request here goes to a mock server on the loopback interface, and
// every key lives in an in-memory store, so the suite needs no network, no
// account, and can never read or overwrite a key in the real keyring. What it
// proves is the whole route: the button is on the right of the menu bar, no
// key means nothing is sent, the request each provider gets is the shape that
// provider documents, an answer is checked before anything is built, and what
// is built is ordinary editable frames that one Undo takes away.
#include "TestEnvironment.h"

#include "Hints.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/AiKeys.h"
#include "app/AiProvider.h"
#include "app/Options.h"
#include "doc/AiLayout.h"
#include "doc/Publication.h"
#include "doc/UndoStack.h"
#include "ui/AiDialog.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>

using namespace Doc;

namespace {

/** One HTTP exchange at a time, answered with whatever the test set. */
class MockServer : public QObject
{
public:
    MockServer()
    {
        QVERIFY(m_server.listen(QHostAddress::LocalHost));
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = m_server.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
            }
        });
    }
    QUrl url(const QString &path = QStringLiteral("/v1/messages")) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path));
    }
    void answer(int status, const QByteArray &body)
    {
        m_status = status;
        m_body = body;
    }
    int requests = 0;
    QByteArray lastHead;
    QByteArray lastBody;

private:
    void read(QTcpSocket *s)
    {
        m_pending += s->readAll();
        const int split = m_pending.indexOf("\r\n\r\n");
        if (split < 0)
            return;
        const QByteArray head = m_pending.left(split);
        int length = 0;
        for (const QByteArray &line : head.split('\n')) {
            if (line.toLower().startsWith("content-length:"))
                length = line.mid(15).trimmed().toInt();
        }
        if (m_pending.size() < split + 4 + length)
            return;
        ++requests;
        lastHead = head;
        lastBody = m_pending.mid(split + 4, length);
        m_pending.clear();
        s->write("HTTP/1.1 " + QByteArray::number(m_status) + " X\r\nContent-Type: "
                 "application/json\r\nContent-Length: "
                 + QByteArray::number(m_body.size()) + "\r\nConnection: close\r\n\r\n" + m_body);
        s->disconnectFromHost();
    }
    QTcpServer m_server;
    QByteArray m_pending;
    int m_status = 200;
    QByteArray m_body;
};

/** A layout as a model would send it: two pages, every kind of item. */
QByteArray sampleLayout()
{
    return R"({"pages":[
      {"background":"#fff8e7","items":[
        {"type":"rect","name":"Banner","x":0,"y":0,"w":595,"h":180,"fill":"#e4572e","line":null},
        {"type":"text","name":"Title","x":40,"y":50,"w":515,"h":80,"text":"Summer Fête",
         "font":"Noto Serif","size":48,"bold":true,"colour":"#ffffff","align":"centre"},
        {"type":"text","name":"Details","x":40,"y":220,"w":515,"h":120,
         "text":"Saturday 12 July\n2–5pm on the green","size":20,"colour":"#333333"},
        {"type":"ellipse","name":"Sun","x":420,"y":380,"w":120,"h":120,"fill":"#ffc914"},
        {"type":"line","name":"Rule","x1":40,"y1":360,"x2":555,"y2":360,"line":"#e4572e","lineWidth":2},
        {"type":"image","x":40,"y":400,"w":340,"h":240,"description":"Children at the dog show"},
        {"type":"sparkles","x":1,"y":1,"w":10,"h":10},
        {"type":"rect","x":2000,"y":2000,"w":10,"h":10,"fill":"#000000"}
      ]},
      {"items":[
        {"type":"text","name":"Thanks","x":40,"y":40,"w":515,"h":40,"text":"Thank you","size":24}
      ]}
    ]})";
}

QByteArray anthropicReply(const QByteArray &text, const QByteArray &stop = "end_turn")
{
    QJsonObject o{{QStringLiteral("type"), QStringLiteral("message")},
                  {QStringLiteral("stop_reason"), QString::fromUtf8(stop)},
                  {QStringLiteral("content"),
                   QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("thinking")},
                                          {QStringLiteral("thinking"), QString()}},
                              QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                          {QStringLiteral("text"), QString::fromUtf8(text)}}}}};
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

const QSizeF kA4(595.28, 841.89);

void setProvider(const QString &id, const QString &model = {}, const QString &endpoint = {})
{
    App::Preferences p = App::preferences();
    p.aiProvider = id;
    p.aiModel = model;
    p.aiEndpoint = endpoint;
    App::setPreferences(p);
}

} // namespace

class TestAi : public QObject
{
    Q_OBJECT
    PAGEDESIGNER_TEST_ENVIRONMENT

private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();

    // --- the answer, checked before anything is built ---
    void aLayoutIsReadOutOfProseAndAFence();
    void anAnswerWithNoUsableLayoutIsRefusedInPlainWords();
    void pagesBeyondTheAskAreDropped();

    // --- what is built ---
    void theLayoutIsBuiltAsOrdinaryEditableObjects();
    void theWholeLayoutIsOneUndoStep();
    void addingToAPublicationPutsNewPagesAfterTheCurrentOne();

    // --- the request each provider gets ---
    void anthropicIsAskedTheWayItsApiSays();
    void anOpenAiCompatibleServiceAndOllamaAreAskedTheirWay();
    void aLocalServiceNeedsNoKeyAndAPaidOneDoes();
    void failuresAreSaidInPlainWords();

    // --- the window ---
    void theButtonIsOnTheRightOfTheMenuBar();
    void withNoKeyTheBoxSaysHowToAddOneAndSendsNothing();
    void aPromptMakesAnEditablePublication();
    void theKeyIsNeverInThePreferencesFile();
    void theAiSettingsPageSavesTheChoiceAndPutsTheKeyInTheKeyring();

private:
    QTemporaryDir m_dir;
    QString m_key = QStringLiteral("sk-test-not-a-real-key-994");
};

void TestAi::initTestCase()
{
    QVERIFY(m_dir.isValid());
    qputenv("XDG_CONFIG_HOME", m_dir.filePath(QStringLiteral("cfg")).toUtf8());
    qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_STATE_HOME", m_dir.filePath(QStringLiteral("state")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    QString error;
    QVERIFY2(Tokens::load(&error), qPrintable(error));
    QVERIFY2(UiSpec::load(&error), qPrintable(error));
    QVERIFY2(Hints::load(&error), qPrintable(error));
    // Never the real keyring: a test that wrote there would overwrite Jan's.
    App::AiKeys::useMemoryStoreForTesting(true);
}

void TestAi::init()
{
    App::AiKeys::useMemoryStoreForTesting(true);
    App::Ai::setAnthropicUrlForTesting(QUrl());
    setProvider(QStringLiteral("anthropic"));
}

void TestAi::cleanupTestCase()
{
    App::AiKeys::useMemoryStoreForTesting(false);
}

// ------------------------------------------------------------ the answer

void TestAi::aLayoutIsReadOutOfProseAndAFence()
{
    const QString answer = QStringLiteral("Here is your poster:\n```json\n")
        + QString::fromUtf8(sampleLayout()) + QStringLiteral("\n```\nEnjoy!");
    AiLayout::Layout layout;
    QString error;
    QVERIFY2(AiLayout::parse(answer, kA4, 4, &layout, &error), qPrintable(error));
    QCOMPARE(layout.pages.size(), 2);
    // The unknown type and the shape wholly off the page are left out, and
    // counted, rather than costing the other six.
    QCOMPARE(layout.pages.at(0).items.size(), 6);
    QCOMPARE(layout.skipped, 2);
    QVERIFY(layout.pages.at(0).background.has_value());
    const AiLayout::Item &title = layout.pages.at(0).items.at(1);
    QCOMPARE(title.kind, AiLayout::Item::Kind::Text);
    QCOMPARE(title.size, 48.0);
    QVERIFY(title.bold);
    QCOMPARE(title.align, Text::Align::Centre);
    QCOMPARE(title.colour, QColor(QStringLiteral("#ffffff")));
}

void TestAi::anAnswerWithNoUsableLayoutIsRefusedInPlainWords()
{
    AiLayout::Layout layout;
    QString error;
    QVERIFY(!AiLayout::parse(QStringLiteral("I'm sorry, I can't help with that."), kA4, 1,
                             &layout, &error));
    QVERIFY(error.contains(QStringLiteral("not with a page layout")));
    QVERIFY(!AiLayout::parse(QStringLiteral("{\"pages\": [{\"items\": [{\"type\":"), kA4, 1,
                             &layout, &error));
    QVERIFY(error.contains(QStringLiteral("cut short")));
    QVERIFY(!AiLayout::parse(QStringLiteral("{\"pages\": []}"), kA4, 1, &layout, &error));
    QVERIFY(error.contains(QStringLiteral("no pages")));
    QVERIFY(!AiLayout::parse(QStringLiteral("{\"pages\": [{\"items\": [{\"type\":\"text\"}]}]}"),
                             kA4, 1, &layout, &error));
    QVERIFY(error.contains(QStringLiteral("nothing PAGEdesigner could build")));
}

void TestAi::pagesBeyondTheAskAreDropped()
{
    AiLayout::Layout layout;
    QString error;
    QVERIFY(AiLayout::parse(QString::fromUtf8(sampleLayout()), kA4, 1, &layout, &error));
    QCOMPARE(layout.pages.size(), 1);
}

// --------------------------------------------------------- what is built

void TestAi::theLayoutIsBuiltAsOrdinaryEditableObjects()
{
    std::unique_ptr<Publication> pub(Publication::createDefault());
    AiLayout::Layout layout;
    QString error;
    QVERIFY(AiLayout::parse(QString::fromUtf8(sampleLayout()), kA4, 4, &layout, &error));
    const QStringList ids = AiLayout::build(layout, pub.get(), true);

    QCOMPARE(pub->pageCount(), 2);
    QCOMPARE(pub->currentPageIndex(), 0);
    // A background rectangle plus the six items; one text frame on page 2.
    QCOMPARE(ids.size(), 8);
    const QVector<PageObject> &objects = pub->page(0).objects;
    QCOMPARE(objects.size(), 7);
    QCOMPARE(objects.at(0).name, QStringLiteral("Background"));
    QCOMPARE(objects.at(0).box, QRectF(QPointF(0, 0), pub->setup().size()));

    // Text is a real text frame with a real story, its formatting in the runs
    // the Character panel edits — not a picture of text.
    const PageObject &title = objects.at(2);
    QCOMPARE(title.type, ObjectType::TextFrame);
    QCOMPARE(title.name, QStringLiteral("Title"));
    const Text::Story *story = pub->storyForFrame(title.id);
    QVERIFY(story);
    QCOMPARE(story->plainText(), QStringLiteral("Summer Fête"));
    const Text::CharFormat f = story->paragraphs.at(0).formatAt(0);
    QCOMPARE(f.size.value_or(0), 48.0);
    QVERIFY(f.bold.value_or(false));
    QCOMPARE(story->paragraphs.at(0).format.align.value_or(Text::Align::Left),
             Text::Align::Centre);
    const Text::Story *details = pub->storyForFrame(objects.at(3).id);
    QCOMPARE(details->paragraphs.size(), 2); // "\n" is a new paragraph

    QCOMPARE(objects.at(1).type, ObjectType::Rectangle);
    QVERIFY(!objects.at(1).fill.isNone());
    QVERIFY(objects.at(1).line.isNone());
    QCOMPARE(objects.at(4).type, ObjectType::Ellipse);
    QCOMPARE(objects.at(5).type, ObjectType::Line);
    QCOMPARE(objects.at(5).line.width, 2.0);
    // The picture is an empty frame, named for what goes in it.
    QCOMPARE(objects.at(6).type, ObjectType::Picture);
    QVERIFY(objects.at(6).source.isEmpty());
    QCOMPARE(objects.at(6).name, QStringLiteral("Children at the dog show"));

    // And it edits like anything else: retype the title.
    Text::Story edited = *story;
    edited.paragraphs[0].text = QStringLiteral("Winter Fair");
    edited.paragraphs[0].runs[0].length = edited.paragraphs[0].text.size();
    pub->setStory(edited);
    QCOMPARE(pub->storyForFrame(title.id)->plainText(), QStringLiteral("Winter Fair"));
}

void TestAi::theWholeLayoutIsOneUndoStep()
{
    std::unique_ptr<Publication> pub(Publication::createDefault());
    UndoStack undo(pub.get());
    AiLayout::Layout layout;
    QString error;
    QVERIFY(AiLayout::parse(QString::fromUtf8(sampleLayout()), kA4, 4, &layout, &error));
    undo.begin();
    AiLayout::build(layout, pub.get(), true);
    undo.commit(QStringLiteral("Create with AI"));
    QCOMPARE(undo.count(), 1);
    QCOMPARE(undo.undoText(), QStringLiteral("Create with AI"));
    QCOMPARE(pub->pageCount(), 2);
    undo.undo();
    QCOMPARE(pub->pageCount(), 1);
    QVERIFY(pub->page(0).objects.isEmpty());
}

void TestAi::addingToAPublicationPutsNewPagesAfterTheCurrentOne()
{
    std::unique_ptr<Publication> pub(Publication::createDefault());
    pub->addPage(-1, QStringLiteral("Second"));
    PageObject mine;
    mine.type = ObjectType::Rectangle;
    mine.box = QRectF(10, 10, 50, 50);
    pub->setCurrentPageIndex(0);
    pub->addObject(mine);

    AiLayout::Layout layout;
    QString error;
    QVERIFY(AiLayout::parse(QString::fromUtf8(sampleLayout()), kA4, 4, &layout, &error));
    AiLayout::build(layout, pub.get(), false);
    QCOMPARE(pub->pageCount(), 4);
    // Page 1 is untouched, the two new pages follow it, and "Second" moved on.
    QCOMPARE(pub->page(0).objects.size(), 1);
    QCOMPARE(pub->page(1).objects.size(), 7);
    QCOMPARE(pub->page(2).objects.size(), 1);
    QCOMPARE(pub->page(3).title, QStringLiteral("Second"));
    QCOMPARE(pub->currentPageIndex(), 1);
}

// ------------------------------------------------------------ the request

void TestAi::anthropicIsAskedTheWayItsApiSays()
{
    App::Ai::Settings s = App::Ai::Settings::fromPreferences();
    QCOMPARE(s.provider, QStringLiteral("anthropic"));
    QCOMPARE(s.model, QStringLiteral("claude-sonnet-5-6"));
    const App::Ai::Request r = App::Ai::makeRequest(s, m_key, QStringLiteral("SYS"),
                                                    QStringLiteral("USER"));
    QCOMPARE(r.request.url(), QUrl(QStringLiteral("https://api.anthropic.com/v1/messages")));
    QCOMPARE(r.request.rawHeader("x-api-key"), m_key.toUtf8());
    QCOMPARE(r.request.rawHeader("anthropic-version"), QByteArray("2026-10-21"));
    const QJsonObject body = QJsonDocument::fromJson(r.body).object();
    QCOMPARE(body.value(QLatin1String("model")).toString(), QStringLiteral("claude-sonnet-5-6"));
    QCOMPARE(body.value(QLatin1String("system")).toString(), QStringLiteral("SYS"));
    QCOMPARE(body.value(QLatin1String("messages")).toArray().at(0).toObject().value(
                 QLatin1String("content")).toString(),
             QStringLiteral("USER"));
    QVERIFY(body.value(QLatin1String("max_tokens")).toInt() > 0);
    // Thinking is not configured: on this model it cannot be turned off, and
    // sending "disabled" is a 400.
    QVERIFY(!body.contains(QLatin1String("thinking")));
    QCOMPARE(body.value(QLatin1String("fallbacks")).toString(), QStringLiteral("default"));
    QVERIFY(r.request.rawHeader("anthropic-beta").startsWith("server-side-fallback"));
    // An older model in Options does not get parameters it would reject.
    s.model = QStringLiteral("claude-haiku-4-5");
    const QJsonObject old = QJsonDocument::fromJson(
        App::Ai::makeRequest(s, m_key, {}, {}).body).object();
    QVERIFY(!old.contains(QLatin1String("fallbacks")));
    QVERIFY(!old.contains(QLatin1String("output_config")));

    // And the answer is the last text block, after any thinking block.
    QString text, error;
    QVERIFY(App::Ai::readAnswer(s, 200, anthropicReply("{\"pages\":[]}"), &text, &error));
    QCOMPARE(text, QStringLiteral("{\"pages\":[]}"));
}

void TestAi::anOpenAiCompatibleServiceAndOllamaAreAskedTheirWay()
{
    setProvider(QStringLiteral("openai"), QStringLiteral("some-model"),
                QStringLiteral("https://llm.example.com/v1/"));
    App::Ai::Settings s = App::Ai::Settings::fromPreferences();
    App::Ai::Request r = App::Ai::makeRequest(s, m_key, QStringLiteral("SYS"), QStringLiteral("U"));
    QCOMPARE(r.request.url(), QUrl(QStringLiteral("https://llm.example.com/v1/chat/completions")));
    QCOMPARE(r.request.rawHeader("Authorization"), "Bearer " + m_key.toUtf8());
    QJsonObject body = QJsonDocument::fromJson(r.body).object();
    QCOMPARE(body.value(QLatin1String("messages")).toArray().size(), 2);
    QCOMPARE(body.value(QLatin1String("messages")).toArray().at(0).toObject().value(
                 QLatin1String("role")).toString(),
             QStringLiteral("system"));
    QString text, error;
    const QByteArray reply = R"({"choices":[{"message":{"content":"{\"pages\":1}"},"finish_reason":"stop"}]})";
    QVERIFY(App::Ai::readAnswer(s, 200, reply, &text, &error));
    QCOMPARE(text, QStringLiteral("{\"pages\":1}"));

    setProvider(QStringLiteral("ollama"), QStringLiteral("llama3.2"));
    s = App::Ai::Settings::fromPreferences();
    QCOMPARE(s.endpoint, QStringLiteral("http://localhost:11434"));
    r = App::Ai::makeRequest(s, QString(), QStringLiteral("SYS"), QStringLiteral("U"));
    QCOMPARE(r.request.url(), QUrl(QStringLiteral("http://localhost:11434/api/chat")));
    QVERIFY(r.request.rawHeader("Authorization").isEmpty());
    body = QJsonDocument::fromJson(r.body).object();
    QCOMPARE(body.value(QLatin1String("stream")).toBool(true), false);
    QCOMPARE(body.value(QLatin1String("format")).toString(), QStringLiteral("json"));
    QVERIFY(App::Ai::readAnswer(s, 200, R"({"message":{"content":"{}"},"done_reason":"stop"})",
                                &text, &error));
    QCOMPARE(text, QStringLiteral("{}"));
}

void TestAi::aLocalServiceNeedsNoKeyAndAPaidOneDoes()
{
    App::Ai::Settings s;
    s.provider = QStringLiteral("anthropic");
    s.model = QStringLiteral("claude-sonnet-5-6");
    QVERIFY(App::Ai::needsKey(s));
    QVERIFY(App::Ai::notReady(s, QString()).contains(QStringLiteral("Tools ▸ Options ▸ AI")));
    QVERIFY(App::Ai::notReady(s, QString()).contains(QStringLiteral("nothing has been sent")));
    QVERIFY(App::Ai::notReady(s, m_key).isEmpty());

    s.provider = QStringLiteral("openai");
    s.endpoint = QStringLiteral("https://api.openai.com/v1");
    s.model = QStringLiteral("m");
    QVERIFY(App::Ai::needsKey(s));
    s.endpoint = QStringLiteral("http://127.0.0.1:8080/v1");
    QVERIFY(!App::Ai::needsKey(s));
    s.endpoint = QStringLiteral("http://localhost:1234/v1");
    QVERIFY(!App::Ai::needsKey(s));

    s.provider = QStringLiteral("ollama");
    QVERIFY(!App::Ai::needsKey(s));
    s.model.clear();
    QVERIFY(App::Ai::notReady(s, QString()).contains(QStringLiteral("Name the model")));
}

void TestAi::failuresAreSaidInPlainWords()
{
    const App::Ai::Settings s = App::Ai::Settings::fromPreferences();
    QString text, error;
    QVERIFY(!App::Ai::readAnswer(s, 401, "{}", &text, &error));
    QVERIFY(error.contains(QStringLiteral("did not accept the key")));
    QVERIFY(!error.contains(m_key));
    QVERIFY(!App::Ai::readAnswer(s, 429, "{}", &text, &error));
    QVERIFY(error.contains(QStringLiteral("Wait a minute")));
    QVERIFY(!App::Ai::readAnswer(s, 529, "{}", &text, &error));
    QVERIFY(error.contains(QStringLiteral("having trouble")));
    QVERIFY(!App::Ai::readAnswer(
        s, 400, R"({"type":"error","error":{"type":"invalid_request_error","message":"bad thing"}})",
        &text, &error));
    QVERIFY(error.contains(QStringLiteral("bad thing")));
    QVERIFY(!App::Ai::readAnswer(s, 200, anthropicReply("", "refusal"), &text, &error));
    QVERIFY(error.contains(QStringLiteral("declined")));
    QVERIFY(!App::Ai::readAnswer(s, 200, anthropicReply("{\"pag", "max_tokens"), &text, &error));
    QVERIFY(error.contains(QStringLiteral("cut off")));
}

// -------------------------------------------------------------- the window

void TestAi::theButtonIsOnTheRightOfTheMenuBar()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QWidget *corner = window.menuBar()->cornerWidget(Qt::TopRightCorner);
    QVERIFY(corner);
    auto *ai = corner->findChild<QToolButton *>(QStringLiteral("createWithAi"));
    auto *toggle = corner->findChild<QToolButton *>(QStringLiteral("appearanceToggle"));
    QVERIFY(ai);
    QVERIFY(toggle);
    QVERIFY(ai->toolTip().startsWith(QStringLiteral("Create with AI")));
    QVERIFY(!ai->icon().isNull());
    // On the right of the bar, past every menu, with the toggle still last.
    const QList<QAction *> menus = window.menuBar()->actions();
    const QRect lastMenu = window.menuBar()->actionGeometry(menus.last());
    const QPoint aiAt = ai->mapTo(window.menuBar(), QPoint(0, 0));
    QVERIFY2(aiAt.x() > lastMenu.right(), "the AI button is not to the right of the menus");
    QVERIFY(toggle->mapTo(window.menuBar(), QPoint(0, 0)).x() > aiAt.x());

    QTest::mouseClick(ai, Qt::LeftButton);
    QTRY_VERIFY(window.findChild<AiDialog *>(QStringLiteral("aiDialog")));
    // A second press brings the same box forward rather than a second one.
    QTest::mouseClick(ai, Qt::LeftButton);
    QCOMPARE(window.findChildren<AiDialog *>().size(), 1);
}

void TestAi::withNoKeyTheBoxSaysHowToAddOneAndSendsNothing()
{
    MockServer server;
    App::Ai::setAnthropicUrlForTesting(server.url());
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.createWithAi();
    auto *dialog = window.findChild<AiDialog *>(QStringLiteral("aiDialog"));
    QVERIFY(dialog);
    auto *status = dialog->findChild<QLabel *>(QStringLiteral("aiStatus"));
    auto *generate = dialog->findChild<QPushButton *>(QStringLiteral("aiGenerate"));
    QVERIFY(status->text().contains(QStringLiteral("no key")));
    QVERIFY(status->text().contains(QStringLiteral("Tools ▸ Options ▸ AI")));
    QVERIFY(!generate->isEnabled());
    dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPrompt"))->setPlainText(
        QStringLiteral("a poster"));
    generate->click();
    QTest::qWait(200);
    QCOMPARE(server.requests, 0);
    dialog->reject();
}

void TestAi::aPromptMakesAnEditablePublication()
{
    MockServer server;
    server.answer(200, anthropicReply(sampleLayout()));
    App::Ai::setAnthropicUrlForTesting(server.url());
    QVERIFY(App::AiKeys::write(QStringLiteral("anthropic"), m_key));

    MainWindow window;
    window.resize(1400, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Publication *before = window.publication();
    window.createWithAi();
    auto *dialog = window.findChild<AiDialog *>(QStringLiteral("aiDialog"));
    QVERIFY(dialog);
    QVERIFY(dialog->findChild<QRadioButton *>(QStringLiteral("aiIntoNew"))->isChecked());
    auto *generate = dialog->findChild<QPushButton *>(QStringLiteral("aiGenerate"));
    QVERIFY(generate->isEnabled());
    dialog->findChild<QPlainTextEdit *>(QStringLiteral("aiPrompt"))->setPlainText(
        QStringLiteral("A poster for a village summer fête"));
    // The count defaults to this publication's one page; ask for two.
    auto *pages = dialog->findChild<QSpinBox *>(QStringLiteral("aiPages"));
    QCOMPARE(pages->value(), 1);
    pages->setValue(2);

    const QByteArray shots = qgetenv("PAGEDESIGNER_AI_SHOTS");
    if (!shots.isEmpty())
        dialog->grab().save(QString::fromUtf8(shots) + QStringLiteral("/ai-prompt-box.png"));

    generate->click();
    QPointer<AiDialog> guard(dialog);
    QTRY_VERIFY_WITH_TIMEOUT(guard.isNull() || !guard->isVisible(), 10000);
    QCOMPARE(server.requests, 1);
    QVERIFY(server.lastHead.toLower().contains("x-api-key: " + m_key.toLower().toUtf8()));
    QVERIFY(server.lastBody.contains("A poster for a village summer f"));
    QVERIFY(server.lastBody.contains("Pages: 2"));

    // A new publication, with the pages and frames the answer described.
    Publication *pub = window.publication();
    QVERIFY(pub != before);
    QCOMPARE(pub->pageCount(), 2);
    QCOMPARE(pub->page(0).objects.size(), 7);
    QCOMPARE(window.undoStack()->count(), 1);
    QCOMPARE(window.undoStack()->undoText(), QStringLiteral("Create with AI"));

    // Edit it the way a person would: move the sun and retype the title.
    PageObject sun = pub->page(0).objects.at(4);
    sun.box.translate(-300, 0);
    window.undoStack()->begin();
    pub->updateObject(sun);
    QString titleId = pub->page(0).objects.at(2).id;
    Text::Story story = *pub->storyForFrame(titleId);
    story.paragraphs[0].text = QStringLiteral("Our Summer Fête");
    story.paragraphs[0].runs[0].length = story.paragraphs[0].text.size();
    pub->setStory(story);
    window.undoStack()->commit(QStringLiteral("Edit"));
    QCOMPARE(pub->storyForFrame(titleId)->plainText(), QStringLiteral("Our Summer Fête"));
    qApp->processEvents();
    if (!shots.isEmpty())
        window.grab().save(QString::fromUtf8(shots) + QStringLiteral("/ai-generated-edited.png"));

    // Two undos: the edit, then everything the AI made.
    window.undoStack()->undo();
    window.undoStack()->undo();
    QCOMPARE(window.publication()->pageCount(), 1);
    QVERIFY(window.publication()->page(0).objects.isEmpty());
}

void TestAi::theKeyIsNeverInThePreferencesFile()
{
    QVERIFY(App::AiKeys::write(QStringLiteral("anthropic"), m_key));
    setProvider(QStringLiteral("openai"), QStringLiteral("m"),
                QStringLiteral("https://llm.example.com/v1"));
    QFile conf(App::preferencesPath());
    QVERIFY(conf.open(QIODevice::ReadOnly));
    const QByteArray text = conf.readAll();
    QVERIFY(text.contains("aiProvider"));
    QVERIFY(!text.contains(m_key.toUtf8()));
    QVERIFY(!text.toLower().contains("sk-"));
    setProvider(QStringLiteral("anthropic"));
}

void TestAi::theAiSettingsPageSavesTheChoiceAndPutsTheKeyInTheKeyring()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(App::AiKeys::read(QStringLiteral("anthropic")).isEmpty());

    // Anthropic, with a key typed in: the key goes to the store, not the file.
    bool seen = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        auto *tabs = dialog->findChild<QTabWidget *>(QStringLiteral("optionsTabs"));
        QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("AI"));
        auto *provider = dialog->findChild<QComboBox *>(QStringLiteral("optionsAiProvider"));
        auto *key = dialog->findChild<QLineEdit *>(QStringLiteral("optionsAiKey"));
        QCOMPARE(provider->currentData().toString(), QStringLiteral("anthropic"));
        QCOMPARE(key->echoMode(), QLineEdit::Password);
        QVERIFY(key->isEnabled());
        const QByteArray shots = qgetenv("PAGEDESIGNER_AI_SHOTS");
        if (!shots.isEmpty())
            dialog->grab().save(QString::fromUtf8(shots) + QStringLiteral("/ai-settings.png"));
        key->setText(m_key);
        seen = true;
        dialog->accept();
    });
    window.showOptions(QStringLiteral("AI"));
    QVERIFY(seen);
    QCOMPARE(App::AiKeys::read(QStringLiteral("anthropic")), m_key);
    QCOMPARE(App::preferences().aiProvider, QStringLiteral("anthropic"));

    // Ollama and a model: the choice is a preference; Remove Saved Key on
    // the way past takes Anthropic's key away only when it is pressed for it.
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        auto *provider = dialog->findChild<QComboBox *>(QStringLiteral("optionsAiProvider"));
        provider->setCurrentIndex(provider->findData(QStringLiteral("ollama")));
        dialog->findChild<QLineEdit *>(QStringLiteral("optionsAiModel"))
            ->setText(QStringLiteral("llama3.2"));
        QVERIFY(dialog->findChild<QLineEdit *>(QStringLiteral("optionsAiEndpoint"))->isEnabled());
        dialog->accept();
    });
    window.showOptions(QStringLiteral("AI"));
    QCOMPARE(App::preferences().aiProvider, QStringLiteral("ollama"));
    QCOMPARE(App::preferences().aiModel, QStringLiteral("llama3.2"));
    QCOMPARE(App::AiKeys::read(QStringLiteral("anthropic")), m_key);

    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        auto *provider = dialog->findChild<QComboBox *>(QStringLiteral("optionsAiProvider"));
        provider->setCurrentIndex(provider->findData(QStringLiteral("anthropic")));
        dialog->findChild<QPushButton *>(QStringLiteral("optionsAiForgetKey"))->click();
        dialog->accept();
    });
    window.showOptions(QStringLiteral("AI"));
    QVERIFY(App::AiKeys::read(QStringLiteral("anthropic")).isEmpty());
    setProvider(QStringLiteral("anthropic"));
}

QTEST_MAIN(TestAi)
#include "tst_ai.moc"

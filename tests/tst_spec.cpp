// P0's behavioural test.
//
// There is no window yet, so "it works" means: the generated spec and token
// files load with the same parser the application will use, and everything
// `P1` will reach for is present and consistent. These assertions are written
// against Qt's QJsonDocument rather than our own writer on purpose -- a file
// only our own code can read is not an interface.
//
// When P1 lands, this file keeps its tests and gains the ones that drive the
// running window; see docs/FEATURE-PARITY.md.

#include <functional>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTest>

namespace {

QJsonDocument load(const QString& relative)
{
    QFile f(QStringLiteral(REPO_ROOT) + "/" + relative);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError)
        qWarning("%s: %s", qPrintable(relative), qPrintable(err.errorString()));
    return doc;
}

} // namespace

class TestSpec : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();

    void uiSpecParses();
    void regionsAreComplete();
    void menuBarHasEveryMenu();
    void everyControlTypeIsInTheVocabulary();
    void everyContextControlHasAZone();
    void everyToolsRailSlotHasAKeyAndAnIcon();
    void everyPanelHasATabIconAndControls();
    void everyNamedIconExists();
    void everyIconHasALabelAndAHint();
    void tokensParse();
    void tokenMetricsAreIntegers();
    void bothThemesDefineEverySemanticSurface();
    void contrastAuditIsComputed();

private:
    QJsonObject spec_;
    QJsonObject tokens_;
    QSet<QString> iconNames_;
};

void TestSpec::initTestCase()
{
    const QJsonDocument spec = load("spec/ui-spec.json");
    QVERIFY2(!spec.isNull(), "spec/ui-spec.json is missing; run cmake --build first");
    spec_ = spec.object();

    const QJsonDocument tokens = load("spec/tokens.json");
    QVERIFY2(!tokens.isNull(), "spec/tokens.json is missing; run cmake --build first");
    tokens_ = tokens.object();

    const QJsonDocument index = load("assets/icons/index.json");
    QVERIFY2(!index.isNull(), "assets/icons/index.json is missing");
    for (const QJsonValue& v : index.array()) iconNames_.insert(v.toObject()["name"].toString());
    QCOMPARE(iconNames_.size(), 403);
}

void TestSpec::uiSpecParses()
{
    QCOMPARE(spec_["scale"].toString(), QStringLiteral("100%"));
    for (const char* key : {"controlVocabulary", "regions", "menus", "standardToolbar",
                            "attributesToolbar", "arrangeToolbar", "publicationsToolbar",
                            "toolsRail",
                            "contextToolbars", "selectionOverlays", "dock", "statusBar",
                            "toolHints", "dialogs", "counts"})
        QVERIFY2(spec_.contains(key), key);
}

void TestSpec::regionsAreComplete()
{
    QSet<QString> seen;
    for (const QJsonValue& v : spec_["regions"].toArray())
        seen.insert(v.toObject()["region"].toString());
    // The regions P1 cannot build the window without.
    for (const char* r : {"Menu bar", "Standard toolbar", "Context toolbar", "Tools rail",
                          "Canvas", "Studio dock", "Status bar", "Hint bar"})
        QVERIFY2(seen.contains(QString::fromLatin1(r)), r);
}

void TestSpec::menuBarHasEveryMenu()
{
    QStringList labels;
    for (const QJsonValue& v : spec_["menus"].toArray())
        labels << v.toObject()["label"].toString();
    // docs/FEATURE-PARITY.md section A, first line.
    QCOMPARE(labels, QStringList({"File", "Edit", "View", "Insert", "Format", "Table", "Text",
                                  "Tools", "Arrange", "Window", "Help"}));
    QVERIFY(spec_["counts"].toObject()["menuItems"].toInt() > 250);
}

void TestSpec::everyControlTypeIsInTheVocabulary()
{
    const QJsonObject vocab = spec_["controlVocabulary"].toObject();
    QVERIFY(vocab.size() >= 21);

    int checked = 0;
    const auto checkBar = [&](const QJsonArray& bar, const QString& where) {
        for (const QJsonValue& v : bar) {
            const QJsonObject c = v.toObject();
            if (c["kind"].toString() != "control") continue;
            const QString type = c["type"].toString();
            QVERIFY2(vocab.contains(type),
                     qPrintable(where + ": unknown control type " + type));
            QCOMPARE(vocab[type].toObject()["surface"].toString(), QStringLiteral("toolbar"));
            ++checked;
        }
    };
    checkBar(spec_["standardToolbar"].toArray(), "standard");
    checkBar(spec_["attributesToolbar"].toArray(), "attributes");
    checkBar(spec_["arrangeToolbar"].toArray(), "arrange");
    for (const QJsonValue& b : spec_["contextToolbars"].toArray())
        checkBar(b.toObject()["controls"].toArray(), b.toObject()["section"].toString());
    QVERIFY(checked > 400);
}

void TestSpec::everyContextControlHasAZone()
{
    const QSet<QString> zones{"A", "B", "B2", "C", "D"};
    const QJsonArray bars = spec_["contextToolbars"].toArray();
    QCOMPARE(bars.size(), 35);
    for (const QJsonValue& b : bars) {
        const QJsonObject bar = b.toObject();
        QVERIFY(!bar["iconPrefix"].toString().isEmpty());
        int n = 0;
        for (const QJsonValue& v : bar["controls"].toArray()) {
            const QJsonObject c = v.toObject();
            if (c["kind"].toString() != "control") continue;
            QVERIFY2(zones.contains(c["zone"].toString()),
                     qPrintable(bar["section"].toString() + " " + c["label"].toString()));
            ++n;
        }
        QVERIFY2(n > 0, qPrintable(bar["section"].toString() + " has no controls"));
    }
}

void TestSpec::everyToolsRailSlotHasAKeyAndAnIcon()
{
    int slotCount = 0, memberCount = 0;
    QSet<QString> keys;
    for (const QJsonValue& v : spec_["toolsRail"].toArray()) {
        const QJsonObject s = v.toObject();
        if (s["kind"].toString() != "tool") continue;
        ++slotCount;
        QVERIFY(iconNames_.contains(s["icon"].toString()));
        const QString key = s["key"].toString();
        QVERIFY2(!key.isEmpty(), qPrintable(s["label"].toString() + " has no key"));
        QVERIFY2(!keys.contains(key), qPrintable("duplicate tool key " + key));
        keys.insert(key);
        for (const QJsonValue& m : s["members"].toArray()) {
            QVERIFY(iconNames_.contains(m.toObject()["icon"].toString()));
            ++memberCount;
        }
    }
    QCOMPARE(slotCount, 19);
    QCOMPARE(memberCount, 56);
}

void TestSpec::everyPanelHasATabIconAndControls()
{
    const QJsonArray panels = spec_["dock"].toObject()["panels"].toArray();
    QCOMPARE(panels.size(), 21);
    for (const QJsonValue& v : panels) {
        const QJsonObject p = v.toObject();
        QVERIFY2(iconNames_.contains(p["tabIcon"].toString()),
                 qPrintable(p["name"].toString()));
        QVERIFY2(!p["controls"].toArray().isEmpty(), qPrintable(p["name"].toString()));
    }
}

void TestSpec::everyNamedIconExists()
{
    // Walk the whole document and resolve every "icons" array and "icon" string.
    int resolved = 0;
    std::function<void(const QJsonValue&)> walk = [&](const QJsonValue& v) {
        if (v.isObject()) {
            const QJsonObject o = v.toObject();
            for (auto it = o.begin(); it != o.end(); ++it) {
                if (it.key() == "icon" && it->isString() && !it->toString().isEmpty()) {
                    QVERIFY2(iconNames_.contains(it->toString()),
                             qPrintable("missing icon " + it->toString()));
                    ++resolved;
                } else if (it.key() == "icons" || it.key() == "tabIcon") {
                    for (const QJsonValue& i :
                         it->isArray() ? it->toArray() : QJsonArray{*it}) {
                        QVERIFY2(iconNames_.contains(i.toString()),
                                 qPrintable("missing icon " + i.toString()));
                        ++resolved;
                    }
                } else {
                    walk(*it);
                }
            }
        } else if (v.isArray()) {
            for (const QJsonValue& i : v.toArray()) walk(i);
        }
    };
    walk(spec_);
    QVERIFY(resolved > 400);
}

void TestSpec::everyIconHasALabelAndAHint()
{
    const QJsonDocument index = load("assets/icons/index.json");
    for (const QJsonValue& v : index.array()) {
        const QJsonObject i = v.toObject();
        QVERIFY2(!i["label"].toString().isEmpty(), qPrintable(i["name"].toString()));
        QVERIFY2(!i["hint"].toString().isEmpty(), qPrintable(i["name"].toString()));
        QVERIFY2(i["name"].toString().startsWith(i["category"].toString() + "-"),
                 qPrintable(i["name"].toString()));
    }
}

void TestSpec::tokensParse()
{
    for (const char* key : {"colour", "metrics", "sections", "contrastAudit"})
        QVERIFY2(tokens_.contains(key), key);
}

void TestSpec::tokenMetricsAreIntegers()
{
    const QJsonObject metrics = tokens_["metrics"].toObject();
    QVERIFY(metrics.size() >= 50);
    for (auto it = metrics.begin(); it != metrics.end(); ++it) {
        const QJsonValue px = it->toObject()["px"];
        QVERIFY2(px.isDouble(), qPrintable(it.key() + " is not a number of pixels"));
        QCOMPARE(px.toDouble(), double(px.toInt()));
    }
    // The region metrics UI-SPEC §2.2 is drawn against.
    QCOMPARE(metrics["--region-context"].toObject()["px"].toInt(), 32);
    QCOMPARE(metrics["--region-tools"].toObject()["px"].toInt(), 34);
    QCOMPARE(metrics["--region-studio"].toObject()["px"].toInt(), 272);
}

void TestSpec::bothThemesDefineEverySemanticSurface()
{
    const QJsonObject light = tokens_["colour"].toObject()["light"].toObject();
    const QJsonObject dark = tokens_["colour"].toObject()["dark"].toObject();
    QVERIFY(light.size() >= 60);
    QCOMPARE(light.keys(), dark.keys());
    for (auto it = light.begin(); it != light.end(); ++it) {
        const QString resolved = it->toObject()["resolved"].toString();
        QVERIFY2(!resolved.isEmpty(), qPrintable(it.key() + " does not resolve in the light theme"));
        QVERIFY2(!dark[it.key()].toObject()["resolved"].toString().isEmpty(),
                 qPrintable(it.key() + " does not resolve in the dark theme"));
    }
    // The page is paper in both themes -- docs/DESIGN-TOKENS.md §1 rule 4.
    QCOMPARE(light["--page"].toObject()["resolved"].toString(), QStringLiteral("#ffffff"));
    QCOMPARE(dark["--page"].toObject()["resolved"].toString(), QStringLiteral("#ffffff"));
}

void TestSpec::contrastAuditIsComputed()
{
    const QJsonArray audit = tokens_["contrastAudit"].toArray();
    QCOMPARE(audit.size(), 14);
    int belowFloor = 0;
    for (const QJsonValue& v : audit) {
        const QJsonObject row = v.toObject();
        QVERIFY(row["light"].isDouble());
        QVERIFY(row["dark"].isDouble());
        const QString floor = row["floor"].toString();
        if (floor.isEmpty()) continue; // decorative, exempt
        const double limit = floor.toDouble();
        if (row["light"].toDouble() < limit || row["dark"].toDouble() < limit) ++belowFloor;
    }
    // The three documented exemptions in docs/DESIGN-TOKENS.md §8 and no others.
    QCOMPARE(belowFloor, 3);
}

QTEST_MAIN(TestSpec)
#include "tst_spec.moc"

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

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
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

/** What `mine` has and `theirs` does not, sorted, for a failure message: a
 *  count on its own does not say which icon was missed. */
QString only(const QSet<QString>& mine, const QSet<QString>& theirs)
{
    QStringList out = (mine - theirs).values();
    out.sort();
    return out.join(QStringLiteral(", "));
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
    void theIconIndexIsTheIconsOnDisk();
    void theReadmeCountsTheIconsThereAre();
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
    // How many there are is not written down here. This file used to carry the
    // number, and it went 396, 398, 402, 403 -- raised three times by commits
    // that added icons and left behind by the ones that forgot. That is what
    // JAN-308 was filed for, and while the issue sat waiting it happened
    // *again*: the icon set reached 407 with this line still reading 403, so
    // the number was wrong twice over the span it existed. An assertion that a
    // passing build has to be reminded of only ever tested whether somebody
    // remembered.
    //
    // What is worth asserting is that every name is distinct: `iconNames_` is
    // a set and the rest of this test looks icons up through it, so a
    // duplicate name would quietly shrink the set it checks against. The size
    // the set *should* be is checked against the icons on disk, in
    // theIconIndexIsTheIconsOnDisk below.
    QCOMPARE(iconNames_.size(), index.array().size());
    QVERIFY(!iconNames_.isEmpty());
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

void TestSpec::theIconIndexIsTheIconsOnDisk()
{
    // The size of the icon set, checked against something that moves with it
    // instead of against a number in this file. `icongen` writes the SVGs,
    // `index.json` and `icons.qrc` in one pass, so they agree when it has
    // just run -- but the application does not read `index.json` to decide
    // what to embed: app/CMakeLists.txt globs `assets/icons/*.svg`. So the set
    // that ships is the glob and the set every other icon assertion here
    // reasons about is `index.json`, and where those differ this test is
    // checking a list the window does not have.
    //
    // sprite.svg is the whole set as one <symbol> sheet for the documentation
    // rather than an icon, and that glob excludes it for the same reason.
    QDir dir(QStringLiteral(REPO_ROOT) + "/assets/icons");
    QSet<QString> onDisk;
    for (const QString& file : dir.entryList({QStringLiteral("*.svg")}, QDir::Files)) {
        if (file == QLatin1String("sprite.svg")) continue;
        onDisk.insert(file.chopped(4));
    }
    QVERIFY2(!onDisk.isEmpty(), "assets/icons/ holds no SVGs; run cmake --build first");
    QVERIFY2(only(onDisk, iconNames_).isEmpty(),
             qPrintable("SVGs with no index.json entry: " + only(onDisk, iconNames_)));
    QVERIFY2(only(iconNames_, onDisk).isEmpty(),
             qPrintable("index.json entries with no SVG: " + only(iconNames_, onDisk)));

    // And icons.qrc, which is the list that is actually compiled in. It names
    // the two files that are not icons as well.
    QFile qrc(QStringLiteral(REPO_ROOT) + "/assets/icons/icons.qrc");
    QVERIFY2(qrc.open(QIODevice::ReadOnly | QIODevice::Text), "assets/icons/icons.qrc");
    const QString text = QString::fromUtf8(qrc.readAll());
    static const QRegularExpression entry(QStringLiteral("<file>([^<]+)</file>"));
    QSet<QString> listed;
    QRegularExpressionMatchIterator it = entry.globalMatch(text);
    while (it.hasNext()) listed.insert(it.next().captured(1));

    QSet<QString> expected{QStringLiteral("sprite.svg"), QStringLiteral("index.json")};
    for (const QString& name : iconNames_) expected.insert(name + QStringLiteral(".svg"));
    QVERIFY2(only(expected, listed).isEmpty(),
             qPrintable("not in icons.qrc: " + only(expected, listed)));
    QVERIFY2(only(listed, expected).isEmpty(),
             qPrintable("icons.qrc names what is not there: " + only(listed, expected)));
}

void TestSpec::theReadmeCountsTheIconsThereAre()
{
    // The third place the size of the icon set is written down, and the one
    // that had drifted furthest: the README said 398 in two places while there
    // were 407, because it is prose and nothing read it. It is worth a number
    // rather than "a few hundred" -- a reader sizing up the generator wants
    // the order of it -- so the number stays and this makes it one that cannot
    // rot.
    QFile readme(QStringLiteral(REPO_ROOT) + "/README.md");
    QVERIFY2(readme.open(QIODevice::ReadOnly | QIODevice::Text), "README.md");
    const QString text = QString::fromUtf8(readme.readAll());

    // "407 SVGs" and "407 generated SVGs", wherever they are written.
    static const QRegularExpression claim(QStringLiteral("(\\d+) (?:generated )?SVGs"));
    int found = 0;
    QRegularExpressionMatchIterator it = claim.globalMatch(text);
    while (it.hasNext()) {
        const int said = it.next().captured(1).toInt();
        QCOMPARE(said, iconNames_.size());
        ++found;
    }
    // If the phrasing changes this stops checking anything, so say so loudly
    // rather than passing an empty loop.
    QVERIFY2(found >= 2, qPrintable(QStringLiteral("README.md no longer says \"N SVGs\" "
                                                   "where this test can see it; found %1")
                                        .arg(found)));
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
    // Wide enough to hold what it holds: a `--btn` button with `--space-3`
    // either side of it, plus the `--region-seam` that is drawn inside the
    // rail's own width. At 34 the 28px button ran under the 4px seam and every
    // icon on the rail was clipped on its right (JAN-450, 11 December).
    QCOMPARE(metrics["--region-tools"].toObject()["px"].toInt(), 44);
    QCOMPARE(metrics["--region-tools"].toObject()["px"].toInt(),
             metrics["--btn"].toObject()["px"].toInt()
                 + 2 * metrics["--space-3"].toObject()["px"].toInt()
                 + metrics["--region-seam"].toObject()["px"].toInt());
    QCOMPARE(metrics["--region-studio"].toObject()["px"].toInt(), 320);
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

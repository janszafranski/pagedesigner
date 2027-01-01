#include "TestEnvironment.h"

#include "app/Collection.h"
#include "app/Fonts.h"
#include "app/Migrate.h"
#include "app/Options.h"
#include "app/Session.h"
#include "app/Update.h"
#include "app/Versions.h"
#include "doc/PagcFile.h"
#include "doc/Publication.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QTest>

#include <limits>

using namespace App;

/** The application's own services — the half of parity section K that is not
 *  a browser: the preferences, the bundled typefaces, autosave and crash
 *  recovery, workspace layouts, restore-last-session, Check for Updates, and
 *  the collection's guides and siblings.
 *
 *  Everything here writes to a scratch `XDG_CONFIG_HOME` and
 *  `XDG_DATA_HOME`, which is not only hygiene: Jan's session sets
 *  `XDG_CONFIG_HOME=/home/jan/.config-ii`, and an application that trusted
 *  `$HOME/.config` would come up factory-fresh with his preferences still on
 *  disk. That is the JAN-78 mistake, and the way to be sure it is not made is
 *  to run the tests somewhere else and check they followed.
 */
class TestApp : public QObject
{
    Q_OBJECT

    PAGEDESIGNER_TEST_ENVIRONMENT

private Q_SLOTS:
    void initTestCase();
    void init();

    // --- preferences ---
    void thePreferencesFileIsTheOneJanAlreadyHas();
    void everyPreferenceSurvivesASaveAndALoad();
    void onlyWhatWasChangedIsWritten();
    void abadPreferenceIsClampedRatherThanTrusted();
    void theMyTemplatesFolderIsReadUnderThePythonKeyName();
    void userDetailsHaveThreeGroupsAndSubstitute();
    void aPublicationVariableBeatsAGlobalDetail();
    void theDateFormatsAllFormatSomething();

    // --- the swap from the Python app ---
    void jansOwnFileCarriesAcrossAndHisLeftoversGo();
    void aPreferenceSetInThisBuildBeatsAStalePythonOne();
    void aBackupThatCannotBeMadeStopsEverythingAndSaysSo();

    // --- the bundled typefaces ---
    void theBundledTypefacesAreCompiledInAndRegister();
    void theSessionFontDirectoryFollowsXdg();

    // --- autosave and crash recovery ---
    void anAutosaveIsAPublicationThatOpens();
    void aRecoveryKnowsWhatItIsAndWhenItWasSaved();
    void aCleanSaveTakesTheRecoveryCopyAway();
    void aRecoveryOlderThanItsOriginalSaysSo();

    // --- version history (JAN-1096) ---
    void aFileCarriesItsHistoryIdAndACopyDoesNot();
    void aSaveIsKeptAndRestoresAsACopy();
    void theHistoryFollowsTheFileThroughARename();
    void todayIsKeptThenOneADayThenOneAWeek();
    void theSizeLimitTakesTheOldestButNeverTheLastSave();
    void pruningRemovesTheFilesAndTheirPreviews();

    // --- the last session ---
    void theLastSessionIsRememberedAndFilesThatWentAreDropped();

    // --- workspace layouts ---
    void theThreeBuiltInLayoutsCannotBeOverwritten();
    void aSavedLayoutComesBackAndCanBeDeleted();

    // --- updates ---
    void versionsCompareByComponentNotByString();
    void theUpdateSourceIsThisRepositoryAndIsOverridable();
    void anUpdateIsOnlyOfferedWhenTheAnswerIsAVersion();

    // --- the collection ---
    void theGuidesAreLookedForInEveryPlaceTheyCouldBe();
    void theSiblingsAreListedWhetherInstalledOrNot();
    void thePictureEditorIsPaintCanvasUnlessTheOldKeySaysOtherwise();
    void thePythonsOwnPictureEditorKeyNeedsNoMigration();

private:
    QString m_home;
};

void TestApp::initTestCase()
{
    m_home = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/app-home");
    QDir(m_home).removeRecursively();
    QVERIFY(QDir().mkpath(m_home));
    // Deliberately *not* `$HOME/.config` and `$HOME/.local/share`, so that
    // anything reading `$HOME` directly fails here rather than on Jan's
    // machine.
    qputenv("XDG_CONFIG_HOME", (m_home + QStringLiteral("/cfg-ii")).toUtf8());
    qputenv("XDG_DATA_HOME", (m_home + QStringLiteral("/share-ii")).toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
}

void TestApp::init()
{
    // Each test starts from a clean settings file: a preference left behind by
    // the test before it would make the order of the tests matter.
    QSettings settings;
    settings.clear();
    settings.sync();
    setPreferences(Preferences());
    QDir(Session::recoveryDirectory()).removeRecursively();
    QDir(Versions::directory()).removeRecursively();
}

// ------------------------------------------------------------- preferences

void TestApp::thePreferencesFileIsTheOneJanAlreadyHas()
{
    // `justapagecreator/PAGEdesigner.conf` under the session's config home —
    // the names docs/CARRY-OVER.md §4 says must not change, and the directory
    // XDG says to use rather than the one `$HOME/.config` would be.
    const QString path = preferencesPath();
#ifdef Q_OS_WIN
    // The application keeps them in the registry here; the suite keeps them in
    // a file of its own (TestEnvironment.h). The names are what carry.
    QVERIFY2(path.endsWith(QStringLiteral("/justapagecreator/PAGEdesigner.ini")),
             qPrintable(path));
#else
    QVERIFY2(path.endsWith(QStringLiteral("/justapagecreator/PAGEdesigner.conf")),
             qPrintable(path));
    QVERIFY2(path.startsWith(m_home + QStringLiteral("/cfg-ii")), qPrintable(path));
#endif
}

void TestApp::everyPreferenceSurvivesASaveAndALoad()
{
    Preferences p;
    p.unit = Units::Unit::Picas;
    p.showStartupAssistant = false;
    p.restoreLastSession = true;
    p.recentCount = 24;
    p.showHowTo = false;
    p.myTemplatesFolder = QStringLiteral("/mnt/seagate/PagePlus Templates");
    p.pictureEditorCommand = QStringLiteral("krita");
    p.autosave = false;
    p.autosaveMinutes = 3;
    p.keepBackup = true;
    p.keepVersions = false;
    p.versionsLimitMB = 300;
    p.snapTolerance = 9.5;
    p.dynamicGuides = false;
    p.crosshairCursor = true;
    p.theme = QStringLiteral("dark");
    p.iconSize = 24;
    p.showTooltips = false;
    p.showHintBar = false;
    p.uiScale = 1.5;
    p.largeHandles = true;
    p.highContrastSelection = true;
    p.colour.enabled = true;
    p.colour.cmykProfile = QStringLiteral("/usr/share/color/icc/Fogra39.icc");
    p.updateRepository = QStringLiteral("someone/else");
    p.updateBranch = QStringLiteral("next");
    p.checkForUpdatesOnLaunch = false;
    p.lastSeenVersion = QStringLiteral("9.901-01");
    p.newPublication.width = 1000;
    p.newPublication.height = 500;
    p.newPublication.bleed = 8.5;
    p.details.fields.insert(QStringLiteral("Company"), QStringLiteral("Harbour & Co."));
    // The company colours (JAN-1018): a scheme of the user's own, five slots.
    p.companyScheme = Ink::presetSchemes().at(3);
    p.companyScheme.id = QStringLiteral("company");
    p.companyScheme.name = QStringLiteral("Harbour & Co.");
    p.companyScheme.setColourFor(2, Ink::Colour::cmykPercent(0, 92, 77, 22));

    savePreferences(p);
    const Preferences read = loadPreferences();
    QCOMPARE(read, p);
}

void TestApp::onlyWhatWasChangedIsWritten()
{
    savePreferences(Preferences());
    {
        QSettings settings;
        // Nothing but the group markers: a default that improves in a later
        // version has to reach a user who never touched it, and a settings
        // file that wrote every default would freeze all of them.
        for (const QString &key : settings.allKeys())
            QVERIFY2(!key.startsWith(QStringLiteral("unit")), qPrintable(key));
        QVERIFY(settings.value(QStringLiteral("autosaveMinutes")).isNull());
    }

    Preferences p;
    p.autosaveMinutes = 5;
    savePreferences(p);
    {
        QSettings settings;
        QCOMPARE(settings.value(QStringLiteral("autosaveMinutes")).toInt(), 5);
        QVERIFY(settings.value(QStringLiteral("recentCount")).isNull());
    }

    // And setting it back removes the key again, rather than pinning the old
    // default in place.
    savePreferences(Preferences());
    {
        QSettings settings;
        QVERIFY(settings.value(QStringLiteral("autosaveMinutes")).isNull());
    }
}

void TestApp::abadPreferenceIsClampedRatherThanTrusted()
{
    {
        QSettings settings;
        settings.setValue(QStringLiteral("autosaveMinutes"), 100000);
        settings.setValue(QStringLiteral("recentCount"), -4);
        settings.setValue(QStringLiteral("snapTolerance"), 9999.0);
        settings.setValue(QStringLiteral("uiScale"), 40.0);
        settings.setValue(QStringLiteral("iconSize"), 13);
        settings.setValue(QStringLiteral("versionsLimitMB"), 1);
        settings.setValue(QStringLiteral("theme"), QStringLiteral("puce"));
        settings.sync();
    }
    const Preferences p = loadPreferences();
    QCOMPARE(p.autosaveMinutes, 120);
    QCOMPARE(p.recentCount, 1);
    QCOMPARE(p.snapTolerance, 72.0);
    QCOMPARE(p.uiScale, 2.0);
    QCOMPARE(p.iconSize, Preferences().iconSize);
    QCOMPARE(p.versionsLimitMB, kVersionsLimitMinMB);
    QVERIFY2(!kIconSizes.contains(13), "13px is one of the sizes offered, so it is not a bad one");
    QVERIFY2(!kIconSizes.isEmpty(), "no icon size is offered at all");
    QCOMPARE(p.theme, QStringLiteral("system"));
}

void TestApp::theMyTemplatesFolderIsReadUnderThePythonKeyName()
{
    // JAN-285's migration clause, and the reason it costs nothing: the Python
    // PAGEdesigner writes its My Templates folder as `templatesFolder` into
    // the same `PAGEdesigner.conf` this build reads, so this build asks for
    // that key by that name. There is no fifth-key rename to carry over,
    // because the name was never changed.
    {
        QSettings settings;
        settings.setValue(QStringLiteral("templatesFolder"),
                          QStringLiteral("/mnt/seagate/Templates"));
        settings.sync();
    }
    QCOMPARE(loadPreferences().myTemplatesFolder, QStringLiteral("/mnt/seagate/Templates"));

    // And a value set here goes back under the same name, so the two
    // applications stay in step while both are installed.
    Preferences p = loadPreferences();
    p.myTemplatesFolder = QStringLiteral("/home/jan/Documents/pageplus-templates");
    savePreferences(p);
    {
        QSettings settings;
        QCOMPARE(settings.value(QStringLiteral("templatesFolder")).toString(),
                 QStringLiteral("/home/jan/Documents/pageplus-templates"));
        QVERIFY(settings.value(QStringLiteral("myTemplatesFolder")).isNull());
    }

    // Unset is unset: never-chosen is empty rather than a guessed default, so
    // the route can say "you have not chosen a folder yet" instead of
    // "/home/.../pageplus-templates is not there".
    p.myTemplatesFolder.clear();
    savePreferences(p);
    {
        QSettings settings;
        QVERIFY(settings.value(QStringLiteral("templatesFolder")).isNull());
    }
    QVERIFY(loadPreferences().myTemplatesFolder.isEmpty());
}

void TestApp::userDetailsHaveThreeGroupsAndSubstitute()
{
    QCOMPARE(UserDetails::groups().size(), 3);
    QVERIFY(UserDetails::fieldsIn(QStringLiteral("Business"))
                .contains(QStringLiteral("Company")));
    QVERIFY(UserDetails::fieldsIn(QStringLiteral("Calendars"))
                .contains(QStringLiteral("Birthdays")));
    QVERIFY(UserDetails::fieldsIn(QStringLiteral("Nowhere")).isEmpty());

    int fields = 0;
    for (const QString &group : UserDetails::groups())
        fields += UserDetails::fieldsIn(group).size();
    QCOMPARE(UserDetails::allFields().size(), fields);

    Preferences p;
    QVERIFY(p.details.isEmpty());
    p.details.fields.insert(QStringLiteral("Company"), QStringLiteral("Harbour & Co."));
    QVERIFY(!p.details.isEmpty());
    setPreferences(p);

    QCOMPARE(expandFields(QStringLiteral("«Company» · Quay Street"), nullptr),
             QStringLiteral("Harbour & Co. · Quay Street"));
    // A field nobody filled in is left visible: a stray «Client» is a question
    // and a blank space is a mystery.
    QCOMPARE(expandFields(QStringLiteral("«Client»"), nullptr), QStringLiteral("«Client»"));
    // And text with no field in it is not even looked at.
    QCOMPARE(expandFields(QStringLiteral("plain"), nullptr), QStringLiteral("plain"));
}

void TestApp::aPublicationVariableBeatsAGlobalDetail()
{
    Preferences p;
    p.details.fields.insert(QStringLiteral("Company"), QStringLiteral("Mine"));
    setPreferences(p);

    Doc::Publication publication;
    publication.setVariable(QStringLiteral("Company"), QStringLiteral("Theirs"));
    publication.setVariable(QStringLiteral("Job"), QStringLiteral("2026-114"));

    QCOMPARE(expandFields(QStringLiteral("«Company» «Job»"), &publication),
             QStringLiteral("Theirs 2026-114"));
    QCOMPARE(expandFields(QStringLiteral("«Company»"), nullptr), QStringLiteral("Mine"));

    // And a variable travels with the file, which is the point of its being in
    // the publication rather than in the preferences.
    const QString path =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/variables.pagc");
    QString error;
    QVERIFY2(Doc::PagcFile::write(path, &publication, &error), qPrintable(error));
    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    QCOMPARE(read.variable(QStringLiteral("Job")), QStringLiteral("2026-114"));
    read.removeVariable(QStringLiteral("Job"));
    QVERIFY(read.variable(QStringLiteral("Job")).isEmpty());
}

void TestApp::theDateFormatsAllFormatSomething()
{
    const QStringList formats = dateTimeFormats();
    QVERIFY(formats.size() >= 8);
    const QDateTime when(QDate(2026, 12, 4), QTime(14, 5, 22));
    QStringList rendered;
    for (const QString &format : formats) {
        const QString text = when.toString(format);
        QVERIFY2(!text.isEmpty(), qPrintable(format));
        // Each one is a different rendering, so the drop-down is not three
        // copies of the same date.
        QVERIFY2(!rendered.contains(text), qPrintable(text));
        rendered.append(text);
    }
    QCOMPARE(when.toString(formats.at(4)), QStringLiteral("2026-12-04"));
}

// ------------------------------------------- the swap from the Python app

void TestApp::jansOwnFileCarriesAcrossAndHisLeftoversGo()
{
    // Jan's own file, verbatim — the ten keys docs/PYTHON-GAP-AUDIT.md §3.2
    // measured on 5 December 2026, copied out of
    // `~/.config-ii/justapagecreator/PAGEdesigner.conf`. Starting from a
    // hand-written approximation of it would be a test of the approximation.
    QFile source(QStringLiteral(PAGEDESIGNER_SOURCE_DIR
                                "/app/tests/fixtures/jans-PAGEdesigner.conf"));
    QVERIFY2(source.open(QIODevice::ReadOnly), qPrintable(source.fileName()));
    const QByteArray original = source.readAll();
    source.close();

    const QString path = preferencesPath();
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    {
        QFile file(path);
        QVERIFY2(file.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
        QCOMPARE(file.write(original), qint64(original.size()));
    }
    // sync() reloads a file that changed behind QSettings' back. Without it
    // the migration would run against what `init()` left cached rather than
    // against the file just written.
    QSettings().sync();
    QCOMPARE(QSettings().value(QStringLiteral("autoUpdate")).toString(),
             QStringLiteral("false"));

    const Migrate::Report report = Migrate::fromPython();
    QVERIFY2(report.ran, qPrintable(report.problem));
    QVERIFY(report.problem.isEmpty());

    // The one line `main()` prints to stderr, which is the only account of
    // this a person ever gets. It has to name what moved and where the file
    // as it was is kept, or the backup is a file nobody knows about.
    const QString summary = report.summary();
    QVERIFY2(summary.contains(QStringLiteral("autoUpdate → checkForUpdatesOnLaunch")),
             qPrintable(summary));
    QVERIFY2(summary.contains(report.backup), qPrintable(summary));

    // The file as it was, kept before a byte of it was rewritten.
    QVERIFY(!report.backup.isEmpty());
    QFile backup(report.backup);
    QVERIFY2(backup.open(QIODevice::ReadOnly), qPrintable(report.backup));
    QCOMPARE(backup.readAll(), original);
    backup.close();

    // `autoUpdate=false` and `units=px` are the two that change what Jan sees
    // on the first run; `showStartup` is the one that travels by coincidence
    // today and would not the moment he unticked it.
    const Preferences p = loadPreferences();
    QCOMPARE(p.checkForUpdatesOnLaunch, false);
    QCOMPARE(p.unit, Units::Unit::Pixels);
    QCOMPARE(p.showStartupAssistant, true);
    // Three of the five: his file has no `smartguides` and no `recent`.
    QCOMPARE(report.carried.size(), 3);

    // JAN-83's leftovers — two throwaway publications an agent's run saved
    // into his real file, and the directory they were in, all three under
    // /tmp and all three gone. Cleared, not carried.
    QSettings settings;
    QVERIFY(settings.value(QStringLiteral("recentFiles")).toStringList().isEmpty());
    QVERIFY(!settings.contains(QStringLiteral("lastDirectory")));
    QCOMPARE(report.cleared.size(), 3);

    // The Python keys stay where they are: the Python app may still be run
    // from a terminal after the swap, and it reads its own names.
    QCOMPARE(settings.value(QStringLiteral("autoUpdate")).toString(),
             QStringLiteral("false"));
    QCOMPARE(settings.value(QStringLiteral("units")).toString(), QStringLiteral("px"));

    // Which is why a second run has to be a no-op. Jan ticks update checking
    // back on in the new window; a migration that ran again — because Python
    // had been run once more in between — would take it straight back off.
    settings.setValue(QStringLiteral("checkForUpdatesOnLaunch"), true);
    settings.sync();
    const Migrate::Report again = Migrate::fromPython();
    QVERIFY(!again.ran);
    QVERIFY(again.backup.isEmpty());
    QVERIFY(again.summary().isEmpty()); // and says nothing, having done nothing
    QCOMPARE(loadPreferences().checkForUpdatesOnLaunch, true);

    // The backup this test already took is a second away at most, and the
    // name carries a timestamp to the second. A run that comes round again —
    // which is what the failure path above is for — has to be able to name a
    // copy of its own rather than give up because `QFile::copy` will not
    // write over the first one. Only the marker is taken away, so the file is
    // still there to be copied.
    settings.remove(QStringLiteral("migratedFrom"));
    settings.sync();
    const Migrate::Report third = Migrate::fromPython();
    QVERIFY2(third.ran, qPrintable(third.problem));
    QVERIFY(!third.backup.isEmpty());
    QVERIFY2(third.backup != report.backup, qPrintable(third.backup));
    QVERIFY(QFile::exists(report.backup)); // and the first one is still there
}

void TestApp::aBackupThatCannotBeMadeStopsEverythingAndSaysSo()
{
#ifdef Q_OS_WIN
    QSKIP("a directory cannot be made read-only through its permission bits on Windows, "
          "so the copy cannot be made to fail this way (JAN-1145)");
#endif
    // The backup is not a nicety: the file holds a preference Jan set by hand
    // and there is no second copy of it. So a run that cannot take one must do
    // nothing at all — and must not write the marker, or the one chance would
    // be spent on the run that failed.
    {
        QSettings settings;
        settings.setValue(QStringLiteral("autoUpdate"), false);
        settings.sync();
    }

    const QString directory = QFileInfo(preferencesPath()).absolutePath();
    QVERIFY(QFile::setPermissions(directory,
                                  QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    const Migrate::Report report = Migrate::fromPython();
    QVERIFY(QFile::setPermissions(directory, QFileDevice::ReadOwner
                                                 | QFileDevice::WriteOwner
                                                 | QFileDevice::ExeOwner));

    QVERIFY(!report.ran);
    QVERIFY(report.carried.isEmpty());
    // And it is said out loud, because a migration that did not happen and
    // said nothing looks exactly like one that did.
    QVERIFY2(report.problem.contains(QStringLiteral("could not copy")),
             qPrintable(report.problem));
    QCOMPARE(report.summary(), report.problem);

    QSettings after;
    after.sync();
    QVERIFY(!after.contains(QStringLiteral("migratedFrom")));
    QVERIFY(!after.contains(QStringLiteral("checkForUpdatesOnLaunch")));
}

void TestApp::aPreferenceSetInThisBuildBeatsAStalePythonOne()
{
    // A recent file that is actually on disk, so the clean-up can be shown to
    // take only what is not there: the rule is that the file has to exist,
    // not that Open Recent is emptied.
    const QString kept =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/kept.pagc");
    {
        QFile keeper(kept);
        QVERIFY(keeper.open(QIODevice::WriteOnly | QIODevice::Truncate));
        keeper.write("not a publication, but it is on disk");
    }

    {
        QSettings settings;
        // This build's own answer, set in the new window...
        settings.setValue(QStringLiteral("unit"), QStringLiteral("pt"));
        // ...against the Python app's, which is the older of the two whatever
        // it says.
        settings.setValue(QStringLiteral("units"), QStringLiteral("px"));
        settings.setValue(QStringLiteral("autoUpdate"), false);
        settings.setValue(QStringLiteral("smartguides"), false);
        settings.setValue(QStringLiteral("showStartup"), false);
        settings.setValue(QStringLiteral("recent"),
                          QStringList{kept, QStringLiteral("/nowhere/gone.pagc")});
        settings.sync();
    }

    const Migrate::Report report = Migrate::fromPython();
    QVERIFY(report.ran);

    const Preferences p = loadPreferences();
    QCOMPARE(p.unit, Units::Unit::Points); // ours, not the Python app's px
    QCOMPARE(p.checkForUpdatesOnLaunch, false);
    QCOMPARE(p.dynamicGuides, false);
    QCOMPARE(p.showStartupAssistant, false);
    QCOMPARE(report.carried.size(), 4);

    QCOMPARE(QSettings().value(QStringLiteral("recentFiles")).toStringList(),
             QStringList{kept});
    QCOMPARE(report.cleared.size(), 1);
}

// ------------------------------------------------------------------- fonts

void TestApp::theBundledTypefacesAreCompiledInAndRegister()
{
    // Compiled in, so a build straight out of the tree has them and an
    // installed copy cannot lose them.
    const QDir resource(QStringLiteral(":/assets/fonts"));
    const QStringList files =
        resource.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files);
    QCOMPARE(files.size(), 64);

    const int loaded = Fonts::loadBundled();
    QCOMPARE(loaded, files.size());

    const QStringList families = Fonts::bundledFamilies();
    QVERIFY2(families.size() >= 55, qPrintable(QString::number(families.size())));
    // Families and files are not the same count in either direction: two files
    // of one family (Poppins Regular and Bold) are one entry, and a file whose
    // `name` table declares a sub-family (Amatic SC Light) is two. Sorted and
    // de-duplicated is the property that matters.
    QStringList sorted = families;
    sorted.sort(Qt::CaseInsensitive);
    QCOMPARE(families, sorted);
    QCOMPARE(QSet<QString>(families.cbegin(), families.cend()).size(), families.size());
    // Three of the display faces, by the family name their own `name` table
    // declares — which is not always the file name: Lobster.ttf is "Lobster
    // 1.4" and Montserrat.ttf declares a "Montserrat Thin" beside
    // "Montserrat".
    QVERIFY(Fonts::isBundled(QStringLiteral("Anton")));
    QVERIFY(Fonts::isBundled(QStringLiteral("Oswald")));
    QVERIFY(Fonts::isBundled(QStringLiteral("Pacifico")));
    QVERIFY(Fonts::isBundled(QStringLiteral("pacifico"))); // by name, not by case
    QVERIFY(!Fonts::isBundled(QStringLiteral("Comic Sans MS")));

    // And the licence note travels with them, which is what makes shipping
    // them defensible (docs/THIRD-PARTY.md).
    QVERIFY(QFileInfo(QStringLiteral(PAGEDESIGNER_SOURCE_DIR)
                      + QStringLiteral("/assets/fonts/README.txt"))
                .isFile());
}

void TestApp::theSessionFontDirectoryFollowsXdg()
{
#ifdef Q_OS_WIN
    QSKIP("Windows has no XDG_DATA_HOME to follow; the directory is under %LOCALAPPDATA% "
          "(JAN-1145)");
#endif
    const QString directory = Fonts::sessionFontDirectory();
    QVERIFY2(directory.startsWith(m_home + QStringLiteral("/share-ii")),
             qPrintable(directory));
    // Not under this application's own subdirectory: the point of installing
    // them there is that every program on the machine sees them.
    QVERIFY2(directory.endsWith(QStringLiteral("/fonts/just-a-pagedesigner")),
             qPrintable(directory));
    QVERIFY(!directory.contains(QStringLiteral("PAGEdesigner/")));
}

// ---------------------------------------------------- autosave and recovery

void TestApp::anAutosaveIsAPublicationThatOpens()
{
    Doc::Publication publication;
    publication.setName(QStringLiteral("Unsaved Poster"));
    publication.addObject([] {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(10, 10, 100, 50);
        return o;
    }());

    QString error;
    const QString recovery =
        Session::writeAutosave(&publication, QString(), QStringLiteral("window-1"), &error);
    QVERIFY2(!recovery.isEmpty(), qPrintable(error));
    QVERIFY(recovery.startsWith(Session::recoveryDirectory()));
    QVERIFY(recovery.endsWith(Doc::PagcFile::extension()));

    // Recovering is opening: the copy is a `.pagc` and nothing else.
    Doc::Publication read;
    const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(recovery, &read);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(read.currentPage().objects.size(), 1);
    QCOMPARE(read.name(), QStringLiteral("Unsaved Poster"));
}

void TestApp::aRecoveryKnowsWhatItIsAndWhenItWasSaved()
{
    QVERIFY(!Session::hasPendingRecoveries());
    QVERIFY(Session::pendingRecoveries().isEmpty());

    Doc::Publication unsaved;
    unsaved.setName(QStringLiteral("Untitled Flyer"));
    QVERIFY(!Session::writeAutosave(&unsaved, QString(), QStringLiteral("a")).isEmpty());

    Doc::Publication opened;
    const QString path =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/recovered.pagc");
    QVERIFY(Doc::PagcFile::write(path, &opened, nullptr));
    QVERIFY(!Session::writeAutosave(&opened, path, QStringLiteral("b")).isEmpty());

    QVERIFY(Session::hasPendingRecoveries());
    const QVector<Session::Recovery> pending = Session::pendingRecoveries();
    QCOMPARE(pending.size(), 2);
    for (const Session::Recovery &one : pending) {
        QVERIFY(!one.title.isEmpty());
        QVERIFY(one.saved.isValid());
        QVERIFY(QFileInfo(one.path).isFile());
    }
    // An unsaved publication is named by its own name; a saved one by its
    // file, which is what a person recognises it by.
    QStringList titles;
    for (const Session::Recovery &one : pending)
        titles.append(one.title);
    QVERIFY(titles.contains(QStringLiteral("Untitled Flyer")));
    QVERIFY(titles.contains(QStringLiteral("recovered.pagc")));

    // Discarding takes the sidecar with it, so the copy does not come back
    // nameless.
    QVERIFY(Session::discardRecovery(pending.first().path));
    QVERIFY(!QFileInfo(pending.first().path + QStringLiteral(".json")).exists());
    QCOMPARE(Session::pendingRecoveries().size(), 1);
}

void TestApp::aCleanSaveTakesTheRecoveryCopyAway()
{
    Doc::Publication publication;
    QVERIFY(!Session::writeAutosave(&publication, QString(), QStringLiteral("w")).isEmpty());
    QCOMPARE(Session::pendingRecoveries().size(), 1);

    Session::clearAutosave(QStringLiteral("w"));
    QVERIFY(Session::pendingRecoveries().isEmpty());
    QVERIFY(!Session::hasPendingRecoveries());

    // Two windows do not overwrite one another's copy, which is the whole
    // reason the key exists.
    QVERIFY(!Session::writeAutosave(&publication, QString(), QStringLiteral("w1")).isEmpty());
    QVERIFY(!Session::writeAutosave(&publication, QString(), QStringLiteral("w2")).isEmpty());
    QCOMPARE(Session::pendingRecoveries().size(), 2);
}

void TestApp::aRecoveryOlderThanItsOriginalSaysSo()
{
    Doc::Publication publication;
    const QString path =
        QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/stale.pagc");
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));
    QVERIFY(!Session::writeAutosave(&publication, path, QStringLiteral("s")).isEmpty());
    QCOMPARE(Session::pendingRecoveries().size(), 1);
    QVERIFY(Session::pendingRecoveries().first().newerThanOriginal);

    // A save and the autosave taken straight after it can land in the same
    // millisecond, and on a fast machine they do: this test failed about one
    // run in eight before the comparison allowed the tie. Forcing the two
    // timestamps equal makes that case a test rather than a coin toss.
    {
        const QDateTime saved = Session::pendingRecoveries().first().saved;
        QFile original(path);
        QVERIFY(original.open(QIODevice::ReadWrite));
        QVERIFY(original.setFileTime(saved, QFileDevice::FileModificationTime));
        original.close();
        QCOMPARE(QFileInfo(path).lastModified(), saved);
        QVERIFY(Session::pendingRecoveries().first().newerThanOriginal);
    }

    // Saving the original afterwards makes the copy stale. It is still
    // *offered* — reported with the flag down rather than hidden — because
    // which of the two is wanted is the user's decision and hiding it would be
    // making that decision for them.
    QTest::qWait(1100); // the file system's timestamp granularity is a second
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));
    const QVector<Session::Recovery> pending = Session::pendingRecoveries();
    QCOMPARE(pending.size(), 1);
    QVERIFY(!pending.first().newerThanOriginal);
    QCOMPARE(pending.first().original, path);
}

// --------------------------------------------------------- version history

namespace {

Versions::Version fakeVersion(const QString &history, const QDateTime &saved, qint64 bytes = 1)
{
    Versions::Version v;
    v.historyId = history;
    v.saved = saved.toUTC();
    v.file = history + QLatin1Char('/') + saved.toString(Qt::ISODateWithMs);
    v.bytes = bytes;
    return v;
}

QStringList filesOf(const QVector<Versions::Version> &versions)
{
    QStringList out;
    for (const Versions::Version &v : versions)
        out.append(v.file);
    out.sort();
    return out;
}

} // namespace

void TestApp::aFileCarriesItsHistoryIdAndACopyDoesNot()
{
    const QString path = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/history.pagc");
    Doc::Publication publication;
    const QString id = Versions::newHistoryId();
    publication.setHistoryId(id);
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));

    Doc::Publication read;
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    QCOMPARE(read.historyId(), id);

    // Not part of the document: a copy made through the JSON, which is how
    // Resize's and Translate's copies are made, does not share the history.
    Doc::Publication copy;
    QVERIFY(copy.loadJson(read.toJson()));
    QVERIFY(copy.historyId().isEmpty());

    // And a file from before JAN-1096 reads with none.
    Doc::Publication older;
    QVERIFY(Doc::PagcFile::write(path, &older, nullptr));
    QVERIFY(Doc::PagcFile::read(path, &read).ok);
    QVERIFY(read.historyId().isEmpty());
}

void TestApp::aSaveIsKeptAndRestoresAsACopy()
{
    const QString path = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/kept.pagc");
    Doc::Publication publication;
    publication.setHistoryId(Versions::newHistoryId());
    publication.setName(QStringLiteral("First"));
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));
    QImage preview(40, 60, QImage::Format_ARGB32);
    preview.fill(Qt::red);
    QString error;
    const QDateTime first = QDateTime::currentDateTime().addSecs(-60);
    QVERIFY2(!Versions::record(publication.historyId(), path, preview, &error, first).isEmpty(),
             qPrintable(error));

    publication.setName(QStringLiteral("Second"));
    publication.addObject([] {
        Doc::PageObject o;
        o.type = Doc::ObjectType::Rectangle;
        o.box = QRectF(10, 10, 100, 50);
        return o;
    }());
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));
    QVERIFY(!Versions::record(publication.historyId(), path, preview, &error).isEmpty());

    const QVector<Versions::Version> versions = Versions::list(publication.historyId());
    QCOMPARE(versions.size(), 2);
    QVERIFY(versions.at(0).saved > versions.at(1).saved); // newest first
    QVERIFY(versions.at(1).file.startsWith(Versions::directory()));
    QVERIFY(QFileInfo(versions.at(1).file).size() < QFileInfo(path).size()); // compressed
    QCOMPARE(QImage(versions.at(1).preview).size(), QSize(40, 60));
    QVERIFY(versions.at(1).bytes > QFileInfo(versions.at(1).file).size());

    // The older one comes back as it was, and as a new publication: no file
    // to save over and no history to file its saves under.
    Doc::Publication restored;
    QVERIFY2(Versions::restore(versions.at(1), &restored, &error), qPrintable(error));
    QCOMPARE(restored.name(), QStringLiteral("First"));
    QCOMPARE(restored.currentPage().objects.size(), 0);
    QVERIFY(restored.filePath().isEmpty());
    QVERIFY(restored.historyId().isEmpty());
    QVERIFY(restored.isModified());
    // And the publication it came from is as it was saved last.
    Doc::Publication onDisk;
    QVERIFY(Doc::PagcFile::read(path, &onDisk).ok);
    QCOMPARE(onDisk.name(), QStringLiteral("Second"));

    // A history id is a folder name, so one that is not ours is refused.
    QVERIFY(Versions::record(QStringLiteral("../escape"), path, QImage(), &error).isEmpty());
    QVERIFY(Versions::list(QStringLiteral("..")).isEmpty());
}

void TestApp::theHistoryFollowsTheFileThroughARename()
{
    const QString dir = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/renamed");
    QDir(dir).removeRecursively();
    QVERIFY(QDir().mkpath(dir + QStringLiteral("/moved")));
    const QString before = dir + QStringLiteral("/Menu.pagc");
    const QString after = dir + QStringLiteral("/moved/Lunch Menu.pagc");

    Doc::Publication publication;
    publication.setHistoryId(Versions::newHistoryId());
    QVERIFY(Doc::PagcFile::write(before, &publication, nullptr));
    QVERIFY(!Versions::record(publication.historyId(), before, QImage()).isEmpty());

    QVERIFY(QFile::rename(before, after));
    Doc::Publication reopened;
    QVERIFY(Doc::PagcFile::read(after, &reopened).ok);
    QCOMPARE(Versions::list(reopened.historyId()).size(), 1);
}

void TestApp::todayIsKeptThenOneADayThenOneAWeek()
{
    const QString h = Versions::newHistoryId();
    // A Wednesday at noon, local time, so no case below is a day boundary.
    const QDateTime now(QDate(2026, 12, 30), QTime(12, 0));
    const qint64 unlimited = std::numeric_limits<qint64>::max();

    QVector<Versions::Version> versions;
    // Today: three saves, all kept.
    versions << fakeVersion(h, now.addSecs(-3600)) << fakeVersion(h, now.addSecs(-1800))
             << fakeVersion(h, now.addSecs(-60));
    // Yesterday: two, the later kept.
    const Versions::Version yesterdayLate = fakeVersion(h, now.addDays(-1).addSecs(3600));
    const Versions::Version yesterdayEarly = fakeVersion(h, now.addDays(-1).addSecs(-3600));
    versions << yesterdayLate << yesterdayEarly;
    // Thirty days ago is still one a day.
    const Versions::Version day30 = fakeVersion(h, now.addDays(-30));
    const Versions::Version day30Early = fakeVersion(h, now.addDays(-30).addSecs(-60));
    versions << day30 << day30Early;
    // Before that, one a week: 24, 25 and 26 November 2025 are Monday to
    // Wednesday of one week — the Wednesday is kept. The Thursday before is
    // the week before, on its own, and kept.
    const Versions::Version wed = fakeVersion(h, QDateTime(QDate(2025, 11, 26), QTime(9, 0)));
    const Versions::Version tue = fakeVersion(h, QDateTime(QDate(2025, 11, 25), QTime(9, 0)));
    const Versions::Version mon = fakeVersion(h, QDateTime(QDate(2025, 11, 24), QTime(9, 0)));
    const Versions::Version weekBefore =
        fakeVersion(h, QDateTime(QDate(2025, 11, 20), QTime(9, 0)));
    versions << wed << tue << mon << weekBefore;
    // A second publication's history is thinned on its own, not against this
    // one's: its only version yesterday is kept.
    const Versions::Version other =
        fakeVersion(Versions::newHistoryId(), now.addDays(-1).addSecs(-7200));
    versions << other;

    const QVector<Versions::Version> gone = Versions::toPrune(versions, now, unlimited);
    QCOMPARE(filesOf(gone), filesOf({yesterdayEarly, day30Early, tue, mon}));

    // Pruning again changes nothing: what is left already fits the schedule.
    QVector<Versions::Version> left;
    const QStringList goneFiles = filesOf(gone);
    for (const Versions::Version &v : std::as_const(versions)) {
        if (!goneFiles.contains(v.file))
            left.append(v);
    }
    QVERIFY(Versions::toPrune(left, now, unlimited).isEmpty());

    // And the 31st day back is a week's, so it shares one with the 32nd.
    const Versions::Version day31 = fakeVersion(h, now.addDays(-31));
    const Versions::Version day32 = fakeVersion(h, now.addDays(-32));
    QCOMPARE(day31.saved.toLocalTime().date().weekNumber(),
             day32.saved.toLocalTime().date().weekNumber());
    QCOMPARE(filesOf(Versions::toPrune({day31, day32}, now, unlimited)), filesOf({day32}));
}

void TestApp::theSizeLimitTakesTheOldestButNeverTheLastSave()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QString a = Versions::newHistoryId();
    const QString b = Versions::newHistoryId();
    // All today, so the schedule keeps every one and only the limit prunes.
    const Versions::Version a1 = fakeVersion(a, now.addSecs(-500), 100);
    const Versions::Version b1 = fakeVersion(b, now.addSecs(-400), 100);
    const Versions::Version a2 = fakeVersion(a, now.addSecs(-300), 100);
    const Versions::Version b2 = fakeVersion(b, now.addSecs(-200), 100);
    const Versions::Version a3 = fakeVersion(a, now.addSecs(-100), 100);
    const QVector<Versions::Version> versions{a1, b1, a2, b2, a3};

    QVERIFY(Versions::toPrune(versions, now, 500).isEmpty());
    // Oldest first, across both publications.
    QCOMPARE(filesOf(Versions::toPrune(versions, now, 400)), filesOf({a1}));
    QCOMPARE(filesOf(Versions::toPrune(versions, now, 250)), filesOf({a1, b1, a2}));
    // A limit nothing can meet still leaves each publication its last save.
    QCOMPARE(filesOf(Versions::toPrune(versions, now, 0)), filesOf({a1, b1, a2}));
}

void TestApp::pruningRemovesTheFilesAndTheirPreviews()
{
    const QString path = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/pruned.pagc");
    Doc::Publication publication;
    publication.setHistoryId(Versions::newHistoryId());
    QVERIFY(Doc::PagcFile::write(path, &publication, nullptr));
    QImage preview(8, 8, QImage::Format_ARGB32);
    preview.fill(Qt::blue);
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime lastWeek = now.addDays(-3);
    QVERIFY(!Versions::record(publication.historyId(), path, preview, nullptr, lastWeek).isEmpty());
    QVERIFY(!Versions::record(publication.historyId(), path, preview, nullptr,
                              lastWeek.addSecs(-60))
                 .isEmpty());
    QVERIFY(!Versions::record(publication.historyId(), path, preview, nullptr, now).isEmpty());
    QCOMPARE(Versions::list(publication.historyId()).size(), 3);

    QCOMPARE(Versions::prune(std::numeric_limits<qint64>::max(), now), 1);
    const QVector<Versions::Version> left = Versions::list(publication.historyId());
    QCOMPARE(left.size(), 2);
    QCOMPARE(left.at(1).saved, lastWeek.toUTC());
    const QStringList previews = QDir(QFileInfo(left.at(0).file).absolutePath())
                                     .entryList({QStringLiteral("*.png")}, QDir::Files);
    QCOMPARE(previews.size(), 2);
}

// ------------------------------------------------------------- last session

void TestApp::theLastSessionIsRememberedAndFilesThatWentAreDropped()
{
    QVERIFY(Session::lastSession().isEmpty());

    Doc::Publication publication;
    const QString kept = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/kept.pagc");
    const QString gone = QStringLiteral(PAGEDESIGNER_BINARY_DIR) + QStringLiteral("/gone.pagc");
    QVERIFY(Doc::PagcFile::write(kept, &publication, nullptr));
    QVERIFY(Doc::PagcFile::write(gone, &publication, nullptr));

    Session::remember({{kept, 3}, {gone, 0}, {QString(), 0}});
    QCOMPARE(Session::lastSession().size(), 2);
    QCOMPARE(Session::lastSession().first().path, kept);
    QCOMPARE(Session::lastSession().first().page, 3);

    // A file that has since been deleted is left out: offering to reopen
    // something that is not there is worse than not offering.
    QVERIFY(QFile::remove(gone));
    QCOMPARE(Session::lastSession().size(), 1);
    QCOMPARE(Session::lastSession().first().path, kept);

    Session::forgetSession();
    QVERIFY(Session::lastSession().isEmpty());
}

// --------------------------------------------------------- workspace layouts

void TestApp::theThreeBuiltInLayoutsCannotBeOverwritten()
{
    QCOMPARE(Session::builtInLayouts(),
             QStringList({QStringLiteral("Default"), QStringLiteral("Typography"),
                          QStringLiteral("Layout")}));
    for (const QString &name : Session::builtInLayouts()) {
        const Session::Layout layout = Session::layout(name);
        QVERIFY(!layout.isNull());
        // A built-in is a preset the window knows how to build, not a frozen
        // blob: a blob would stop being right the moment a panel is added.
        QVERIFY(layout.isBuiltIn());
        QCOMPARE(layout.preset, name);
        QVERIFY(layout.state.isEmpty());

        Session::Layout attempt;
        attempt.name = name;
        attempt.state = QByteArrayLiteral("something");
        QString error;
        QVERIFY(!Session::saveLayout(attempt, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!Session::removeLayout(name));
    }
    QCOMPARE(Session::currentLayout(), QStringLiteral("Default"));
}

void TestApp::aSavedLayoutComesBackAndCanBeDeleted()
{
    Session::Layout mine;
    mine.name = QStringLiteral("Mine");
    mine.state = QByteArrayLiteral("state-blob");
    mine.geometry = QByteArrayLiteral("geometry-blob");
    QString error;
    QVERIFY2(Session::saveLayout(mine, &error), qPrintable(error));

    QVERIFY(Session::layoutNames().contains(QStringLiteral("Mine")));
    const Session::Layout read = Session::layout(QStringLiteral("Mine"));
    QVERIFY(!read.isBuiltIn());
    QCOMPARE(read.state, mine.state);
    QCOMPARE(read.geometry, mine.geometry);

    // A layout with no arrangement in it is refused: there would be nothing to
    // come back to.
    Session::Layout empty;
    empty.name = QStringLiteral("Empty");
    QVERIFY(!Session::saveLayout(empty, &error));

    Session::setCurrentLayout(QStringLiteral("Mine"));
    QCOMPARE(Session::currentLayout(), QStringLiteral("Mine"));

    // Deleting the layout in force falls back to Default rather than leaving
    // the window pointing at nothing.
    QVERIFY(Session::removeLayout(QStringLiteral("Mine")));
    QVERIFY(!Session::layoutNames().contains(QStringLiteral("Mine")));
    QCOMPARE(Session::currentLayout(), QStringLiteral("Default"));
    QVERIFY(Session::layout(QStringLiteral("Mine")).isNull());
}

// ----------------------------------------------------------------- updates

void TestApp::versionsCompareByComponentNotByString()
{
    QVERIFY(Update::isVersion(QStringLiteral("2.612-03")));
    QVERIFY(!Update::isVersion(QStringLiteral("2.612-3")));
    QVERIFY(!Update::isVersion(QStringLiteral("v2.612-03")));
    QVERIFY(!Update::isVersion(QString()));

    QCOMPARE(Update::compareVersions(QStringLiteral("2.612-03"), QStringLiteral("2.612-03")), 0);
    QVERIFY(Update::compareVersions(QStringLiteral("2.612-04"), QStringLiteral("2.612-03")) > 0);
    QVERIFY(Update::compareVersions(QStringLiteral("2.701-01"), QStringLiteral("2.612-99")) > 0);
    QVERIFY(Update::compareVersions(QStringLiteral("3.601-01"), QStringLiteral("2.612-99")) > 0);
    // The one a string comparison gets wrong: "2.612-10" sorts before
    // "2.612-9" as text, and is newer as a version.
    QVERIFY(Update::compareVersions(QStringLiteral("2.612-10"), QStringLiteral("2.612-09")) > 0);
    // Something unreadable is never newer, so it can never announce an update.
    QVERIFY(Update::compareVersions(QStringLiteral("rubbish"), QStringLiteral("2.612-03")) < 0);
    QCOMPARE(Update::compareVersions(QStringLiteral("rubbish"), QStringLiteral("nonsense")), 0);

    QVERIFY(Update::isVersion(Update::installedVersion()));
}

void TestApp::theUpdateSourceIsThisRepositoryAndIsOverridable()
{
    // The Python app updated from the collection's repository; the rebuild
    // lives in its own, and docs/CARRY-OVER.md §1 says the mechanism carries
    // over and the source changes.
    QCOMPARE(Update::defaultRepository(), QStringLiteral("janszafranski/pagedesigner"));
    QCOMPARE(Update::repository(), Update::defaultRepository());
    QCOMPARE(Update::branch(), QStringLiteral("main"));
    QCOMPARE(Update::versionUrl(),
             QStringLiteral(
                 "https://raw.githubusercontent.com/janszafranski/pagedesigner/main/VERSION"));
    QCOMPARE(Update::repositoryUrl(),
             QStringLiteral("https://github.com/janszafranski/pagedesigner"));

    Preferences p;
    p.updateRepository = QStringLiteral("/someone/fork/");
    p.updateBranch = QStringLiteral("next");
    setPreferences(p);
    // The slashes a person pastes in are trimmed rather than making a URL
    // with two of them in the middle.
    QCOMPARE(Update::repository(), QStringLiteral("someone/fork"));
    QCOMPARE(Update::versionUrl(),
             QStringLiteral("https://raw.githubusercontent.com/someone/fork/next/VERSION"));
}

void TestApp::anUpdateIsOnlyOfferedWhenTheAnswerIsAVersion()
{
    // Pointed at a file:// URL that is not a version, which is the shape of
    // every wrong answer — a login page, an error page, an empty body. No
    // network, and no update announced.
    Preferences p;
    p.updateRepository = QStringLiteral("nobody/nothing");
    p.updateBranch = QStringLiteral("no-such-branch-for-a-test");
    setPreferences(p);

    const Update::Result result = Update::check(1000);
    QVERIFY(!result.available);
    QCOMPARE(result.installed, Update::installedVersion());
    QVERIFY(!result.summary().isEmpty());
    if (!result.checked)
        QVERIFY(!result.error.isEmpty());

    // And the update command exists only where there is something to update:
    // a git checkout with an installer in it.
    const QString checkout = Update::checkoutDirectory();
    if (checkout.isEmpty()) {
        QVERIFY(Update::updateCommand().isEmpty());
    } else {
        QVERIFY(Update::updateCommand().contains(checkout));
        QVERIFY(Update::updateCommand().contains(QStringLiteral("install.sh")));
    }
}

// -------------------------------------------------------------- collection

void TestApp::theGuidesAreLookedForInEveryPlaceTheyCouldBe()
{
    QCOMPARE(Collection::guideTitle(Collection::Guide::UserGuide),
             QStringLiteral("User Guide"));
    QCOMPARE(Collection::guideTitle(Collection::Guide::QuickStart),
             QStringLiteral("Quick Start Guide"));

    const QStringList path = Collection::guideSearchPath();
    QVERIFY(!path.isEmpty());
    // The source tree's generated guides are on the path, so a build run out
    // of the tree opens the one tools/guidegen has just written.
    bool hasSourceGuide = false;
    for (const QString &candidate : path) {
        if (candidate.endsWith(QStringLiteral("/docs/guide")))
            hasSourceGuide = true;
    }
    QVERIFY(hasSourceGuide);

    // Whether one is installed on this machine or not, `guidePath()` and
    // `hasGuide()` agree — a Help menu item that said one thing and did
    // another would be worse than one that was disabled.
    for (Collection::Guide guide :
         {Collection::Guide::UserGuide, Collection::Guide::QuickStart}) {
        QCOMPARE(Collection::hasGuide(guide), !Collection::guidePath(guide).isEmpty());
        if (Collection::hasGuide(guide))
            QVERIFY(QFileInfo(Collection::guidePath(guide)).isFile());
    }

    QVERIFY(Collection::onlineGuideUrl().startsWith(QStringLiteral("https://")));
    QCOMPARE(Collection::coffeeUrl(), QStringLiteral("https://buymeacoffee.com/IryQXWM5Id"));
}

void TestApp::theSiblingsAreListedWhetherInstalledOrNot()
{
    const QVector<Collection::Sibling> siblings = Collection::siblings();
    QVERIFY(siblings.size() >= 5);
    QStringList names;
    for (const Collection::Sibling &sibling : siblings) {
        QVERIFY(!sibling.command.isEmpty());
        QVERIFY(!sibling.name.isEmpty());
        QVERIFY(!sibling.description.isEmpty());
        // One entry per application: `graphicartist` and `draw` are two
        // commands for one sibling, and the menu shows it once.
        QVERIFY2(!names.contains(sibling.name), qPrintable(sibling.name));
        names.append(sibling.name);
        if (sibling.isInstalled())
            QVERIFY(QFileInfo(sibling.executable).isExecutable());
        else
            QVERIFY(!Collection::launch(sibling));
        // Not installed is a thing to explain, not a thing to hide — which is
        // what parity L asks for by name.
        QVERIFY(Collection::installHint(sibling).contains(sibling.name));
    }
    QVERIFY(names.contains(QStringLiteral("GRAPHICartist")));
    QVERIFY(names.contains(QStringLiteral("PAINTcanvas")));
    QVERIFY(!names.contains(QStringLiteral("PAGEdesigner")));

    // A lookup by command answers with the application, including by the
    // command that `siblings()` folds away.
    QCOMPARE(Collection::siblingFor(QStringLiteral("paint")).name,
             QStringLiteral("PAINTcanvas"));
    QCOMPARE(Collection::siblingFor(QStringLiteral("draw")).name,
             QStringLiteral("GRAPHICartist"));
    QVERIFY(Collection::siblingFor(QStringLiteral("nothing-of-the-sort")).name.isEmpty());
}

void TestApp::thePictureEditorIsPaintCanvasUnlessTheOldKeySaysOtherwise()
{
    // Edit in PAINTcanvas resolves its editor the way the Python app's
    // `_paint_exe()` does (`pagecreator.py:12476`), and this pins the three
    // answers that are not "run what it says".
    const QString paintcanvas = QStringLiteral("PAINTcanvas");

    // Empty means the collection's own, which is what blank means there too.
    Collection::PictureEditor editor = Collection::pictureEditor(QString());
    QCOMPARE(editor.name, paintcanvas);
    QVERIFY(editor.isSibling);

    // And so does `imagepainter`, in any case: it is the Python app's word for
    // the Serif program PAINTcanvas stands in for, not a command to look for.
    for (const QString &sentinel : {QStringLiteral("imagepainter"),
                                    QStringLiteral("ImagePainter"),
                                    QStringLiteral("  imagepainter  ")}) {
        editor = Collection::pictureEditor(sentinel);
        QCOMPARE(editor.name, paintcanvas);
        QVERIFY(editor.isSibling);
    }

    // A command that is set and is not installed falls back rather than
    // failing, and the name reported is the one that would actually run — so
    // a hint cannot name an application the person never opened.
    editor = Collection::pictureEditor(QStringLiteral("no-such-picture-editor-9c1f"));
    QCOMPARE(editor.name, paintcanvas);
    QVERIFY(editor.isSibling);

    // A command that is there wins, and stops being the sibling — which is
    // what turns the install offer off.
    const QString shell = QStandardPaths::findExecutable(QStringLiteral("sh"));
    if (!shell.isEmpty()) {
        editor = Collection::pictureEditor(QStringLiteral("sh"));
        QCOMPARE(editor.executable, shell);
        QCOMPARE(editor.name, QStringLiteral("sh"));
        QVERIFY(!editor.isSibling);
    }
}

void TestApp::thePythonsOwnPictureEditorKeyNeedsNoMigration()
{
    // The one key on this dimension that is read under the Python app's own
    // name rather than renamed. Both applications are
    // QSettings("justapagecreator", "PAGEdesigner"), so they share this file
    // and reading the same name *is* the carry-across — there is nothing for
    // Migrate::fromPython() to copy (docs/PYTHON-GAP-AUDIT.md §3.1, §6.4 G8).
    {
        QSettings python;
        python.setValue(QStringLiteral("imagePainterCmd"), QStringLiteral("gimp"));
        python.sync();
    }

    // No migration call between the write and the read, on purpose.
    QCOMPARE(loadPreferences().pictureEditorCommand, QStringLiteral("gimp"));

    // And a migration does not disturb it: the key is not one of the five it
    // renames, and running it must not take the Python app's value away —
    // `pagecreator` still runs from a terminal after the swap and reads it.
    const Migrate::Report report = Migrate::fromPython();
    QVERIFY(report.ran);
    for (const QString &carried : report.carried)
        QVERIFY2(!carried.contains(QStringLiteral("imagePainterCmd")), qPrintable(carried));
    QCOMPARE(loadPreferences().pictureEditorCommand, QStringLiteral("gimp"));
    {
        QSettings after;
        QCOMPARE(after.value(QStringLiteral("imagePainterCmd")).toString(),
                 QStringLiteral("gimp"));
    }

    // Clearing it in this build's own dialog clears the shared key rather than
    // leaving a value nothing reads.
    Preferences p = loadPreferences();
    p.pictureEditorCommand.clear();
    savePreferences(p);
    {
        QSettings cleared;
        QVERIFY(!cleared.contains(QStringLiteral("imagePainterCmd")));
    }
    QCOMPARE(Collection::pictureEditor(loadPreferences().pictureEditorCommand).name,
             QStringLiteral("PAINTcanvas"));
}

QTEST_MAIN(TestApp)
#include "tst_app.moc"

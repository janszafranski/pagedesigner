#include "AppDialogs.h"

#include "../app/AiKeys.h"
#include "../app/AiProvider.h"

#include "../IconLoader.h"
#include "../app/Build.h"
#include "../app/Collection.h"
#include "../app/Fonts.h"
#include "../app/SuiteTheme.h"
#include "../app/Update.h"
#include "../app/Versions.h"
#include "../asset/Assets.h"
#include "../asset/BrandKit.h"
#include "../asset/Templates.h"
#include "../colour/Cms.h"
#include "../doc/Credits.h"
#include "../doc/PagcFile.h"
#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../out/Collect.h"
#include "../text/Hyphenator.h"
#include "../text/SpellChecker.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QIcon>
#include <QListWidget>
#include <QPixmap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTextStream>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace AppDialogs {

namespace {

/** A dialog with OK and Cancel, laid out the way every other one here is. */
QDialogButtonBox *okCancel(QDialog *dialog, QVBoxLayout *layout)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    return buttons;
}

QString bytesLabel(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 bytes").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 kB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}

QString millimetres(double points)
{
    return QStringLiteral("%1 mm").arg(points * 25.4 / 72.0, 0, 'f', 1);
}

} // namespace

// ============================================================ §14.26 Options

namespace {

/** A page of a tabbed dialog, in a scroll area that still asks for the
 *  page's whole size: the dialog opens as big as its pages want when there is
 *  room, and only scrolls when there is not. It never scrolls sideways, so a
 *  page is never cut off on the right. */
class PageScroll : public QScrollArea
{
public:
    explicit PageScroll(QWidget *page, QWidget *parent) : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setMinimumWidth(page->minimumSizeHint().width() + gutter());
        setWidget(page);
    }

    QSize sizeHint() const override { return widget()->sizeHint() + QSize(gutter(), 0); }

private:
    int gutter() const { return verticalScrollBar()->sizeHint().width(); }
};

/** Open @a dialog at its own size, but never more than 0.8 of the screen it
 *  opens on (JAN-981, the Python app's JAN-758 `fit_to_screen`). A fixed size
 *  is right on one screen and wrong on the next.
 *
 *  Capping the size is only half of it: no dialog can be made smaller than
 *  its tallest page, and Details alone is taller than a laptop screen. So each
 *  of @a tabs' pages scrolls. Their size is read only after that: the layout
 *  keeps what it measured, and a dialog that has not been shown yet is not
 *  told its pages changed. */
void fitToScreen(QDialog *dialog, QWidget *parent, QTabWidget *tabs)
{
    for (int i = 0; i < tabs->count(); ++i) {
        QWidget *page = tabs->widget(i);
        const QString text = tabs->tabText(i);
        tabs->removeTab(i);
        tabs->insertTab(i, new PageScroll(page, tabs), text);
    }
    QScreen *screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    if (!screen)
        return;
    dialog->resize(dialog->sizeHint().boundedTo(screen->availableGeometry().size() * 0.8));
}

/** A sentence of explanation, wrapped. Unwrapped, the "Where" page's note
 *  alone asked for a dialog about 2050 pixels wide, which is the "too large"
 *  JAN-981 was raised for: no resize makes a dialog narrower than its widest
 *  unwrapped line. */
QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    return label;
}

} // namespace


bool options(QWidget *parent, App::Preferences *preferences, const QString &openOnPage,
             const App::Glass::Switch &glassSwitch)
{
    if (!preferences)
        return false;
    // A copy, so Cancel is Cancel. The whole reason App::Preferences is one
    // struct rather than a getter per key.
    App::Preferences p = *preferences;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("optionsDialog"));
    dialog.setWindowTitle(QStringLiteral("Options"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("optionsTabs"));
    layout->addWidget(tabs, 1);

    // --- General ---
    auto *general = new QWidget(tabs);
    auto *generalForm = new QFormLayout(general);
    auto *unit = new QComboBox(general);
    unit->setObjectName(QStringLiteral("optionsUnit"));
    for (Units::Unit u : Units::all())
        unit->addItem(Units::name(u), Units::token(u));
    unit->setCurrentIndex(unit->findData(Units::token(p.unit)));
    generalForm->addRow(QStringLiteral("Measurement units"), unit);

    auto *startup = new QCheckBox(
        QStringLiteral("Show the Startup Assistant when PAGEdesigner opens"), general);
    startup->setObjectName(QStringLiteral("optionsShowStartup"));
    startup->setChecked(p.showStartupAssistant);
    generalForm->addRow(startup);

    auto *restore = new QCheckBox(QStringLiteral("Reopen the publications I had open"),
                                  general);
    restore->setObjectName(QStringLiteral("optionsRestoreSession"));
    restore->setChecked(p.restoreLastSession);
    generalForm->addRow(restore);

    auto *recent = new QSpinBox(general);
    recent->setObjectName(QStringLiteral("optionsRecentCount"));
    recent->setRange(1, 50);
    recent->setValue(p.recentCount);
    generalForm->addRow(QStringLiteral("Files in Open Recent"), recent);

    // Edit ▸ Edit in PAINTcanvas hands a picture to this. One line edit
    // rather than a Browse… button, because what belongs here is a *command*
    // and `$PATH` is where a command is looked for — the same shape the
    // Python app's own Settings gives it (`pagecreator.py:18090`), whose own
    // placeholder reads "paint (just a… PAINTcanvas)".
    auto *painter = new QLineEdit(p.pictureEditorCommand, general);
    painter->setObjectName(QStringLiteral("optionsPictureEditor"));
    painter->setPlaceholderText(QStringLiteral("just a… %1")
                                    .arg(App::Collection::pictureEditor(QString()).name));
    painter->setToolTip(QStringLiteral(
        "The picture editor Edit ▸ Edit in PAINTcanvas opens a picture in.\n"
        "Leave it empty for just a… PAINTcanvas."));
    generalForm->addRow(QStringLiteral("Edit pictures in"), painter);
    tabs->addTab(general, QStringLiteral("General"));

    // --- Saving ---
    auto *saving = new QWidget(tabs);
    auto *savingForm = new QFormLayout(saving);
    auto *autosave = new QCheckBox(QStringLiteral("Keep a recovery copy while I work"),
                                   saving);
    autosave->setObjectName(QStringLiteral("optionsAutosave"));
    autosave->setChecked(p.autosave);
    savingForm->addRow(autosave);
    auto *interval = new QSpinBox(saving);
    interval->setObjectName(QStringLiteral("optionsAutosaveMinutes"));
    interval->setRange(1, 120);
    interval->setSuffix(QStringLiteral(" minutes"));
    interval->setValue(p.autosaveMinutes);
    savingForm->addRow(QStringLiteral("Autosave interval"), interval);
    auto *backup = new QCheckBox(QStringLiteral("Keep the previous version as a .bak"),
                                 saving);
    backup->setObjectName(QStringLiteral("optionsKeepBackup"));
    backup->setChecked(p.keepBackup);
    savingForm->addRow(backup);
    auto *versions = new QCheckBox(
        QStringLiteral("Keep earlier versions for File ▸ Version History"), saving);
    versions->setObjectName(QStringLiteral("optionsKeepVersions"));
    versions->setChecked(p.keepVersions);
    versions->setToolTip(QStringLiteral(
        "Every save also keeps a compressed copy on this computer, so an earlier one can "
        "be opened again"));
    savingForm->addRow(versions);
    auto *versionsLimit = new QSpinBox(saving);
    versionsLimit->setObjectName(QStringLiteral("optionsVersionsLimit"));
    versionsLimit->setRange(App::kVersionsLimitMinMB, App::kVersionsLimitMaxMB);
    versionsLimit->setSingleStep(50);
    versionsLimit->setSuffix(QStringLiteral(" MB"));
    versionsLimit->setValue(p.versionsLimitMB);
    versionsLimit->setToolTip(QStringLiteral(
        "When every publication's versions together are bigger than this, the oldest go; "
        "the last save of each is always kept"));
    QObject::connect(versions, &QCheckBox::toggled, versionsLimit, &QWidget::setEnabled);
    versionsLimit->setEnabled(p.keepVersions);
    savingForm->addRow(QStringLiteral("Versions may use up to"), versionsLimit);
    savingForm->addRow(note(
        QStringLiteral("Recovery copies are kept in\n%1").arg(App::Session::recoveryDirectory()),
        saving));
    tabs->addTab(saving, QStringLiteral("Saving"));

    // --- Layout ---
    auto *layoutPage = new QWidget(tabs);
    auto *layoutForm = new QFormLayout(layoutPage);
    auto *tolerance = new QDoubleSpinBox(layoutPage);
    tolerance->setObjectName(QStringLiteral("optionsSnapTolerance"));
    tolerance->setRange(0, 72);
    tolerance->setDecimals(1);
    tolerance->setSuffix(QStringLiteral(" pt"));
    tolerance->setValue(p.snapTolerance);
    layoutForm->addRow(QStringLiteral("Snapping tolerance"), tolerance);
    auto *dynamic = new QCheckBox(QStringLiteral("Dynamic guides"), layoutPage);
    dynamic->setObjectName(QStringLiteral("optionsDynamicGuides"));
    dynamic->setChecked(p.dynamicGuides);
    layoutForm->addRow(dynamic);
    auto *crosshair = new QCheckBox(QStringLiteral("Crosshair cursor"), layoutPage);
    crosshair->setObjectName(QStringLiteral("optionsCrosshair"));
    crosshair->setChecked(p.crosshairCursor);
    layoutForm->addRow(crosshair);
    tabs->addTab(layoutPage, QStringLiteral("Layout"));

    // --- Appearance ---
    auto *appearance = new QWidget(tabs);
    auto *appearanceForm = new QFormLayout(appearance);
    auto *theme = new QComboBox(appearance);
    theme->setObjectName(QStringLiteral("optionsTheme"));
    theme->addItem(QStringLiteral("Follow the desktop"), QStringLiteral("system"));
    theme->addItem(QStringLiteral("Light"), QStringLiteral("light"));
    theme->addItem(QStringLiteral("Dark"), QStringLiteral("dark"));
    theme->setCurrentIndex(theme->findData(p.theme));
    appearanceForm->addRow(QStringLiteral("Theme"), theme);
    // Glass (JAN-1132): beside the theme, not one of its choices — light and
    // dark glass follow whichever theme is in force. Greyed out and not ticked
    // where glass cannot work, with the one line that says why.
    auto *glass = new QCheckBox(QStringLiteral("Glass"), appearance);
    glass->setObjectName(QStringLiteral("optionsGlass"));
    glass->setToolTip(QStringLiteral(
        "A see-through window the desktop frosts, in the light or dark theme. The page "
        "itself stays solid paper"));
    glass->setEnabled(glassSwitch.available);
    glass->setChecked(glassSwitch.on);
    appearanceForm->addRow(glass);
    if (!glassSwitch.note.isEmpty()) {
        QLabel *why = note(glassSwitch.note, appearance);
        why->setObjectName(QStringLiteral("optionsGlassNote"));
        appearanceForm->addRow(why);
    }
    auto *iconSize = new QComboBox(appearance);
    iconSize->setObjectName(QStringLiteral("optionsIconSize"));
    for (int size : App::kIconSizes)
        iconSize->addItem(QStringLiteral("%1 px").arg(size), size);
    iconSize->setCurrentIndex(iconSize->findData(p.iconSize));
    appearanceForm->addRow(QStringLiteral("Icon size"), iconSize);
    auto *tooltips = new QCheckBox(QStringLiteral("Tooltips"), appearance);
    tooltips->setObjectName(QStringLiteral("optionsTooltips"));
    tooltips->setChecked(p.showTooltips);
    appearanceForm->addRow(tooltips);
    auto *hintBar = new QCheckBox(QStringLiteral("Hint bar"), appearance);
    hintBar->setObjectName(QStringLiteral("optionsHintBar"));
    hintBar->setChecked(p.showHintBar);
    appearanceForm->addRow(hintBar);
    tabs->addTab(appearance, QStringLiteral("Appearance"));

    // --- Accessibility ---
    auto *access = new QWidget(tabs);
    auto *accessForm = new QFormLayout(access);
    auto *scale = new QDoubleSpinBox(access);
    scale->setObjectName(QStringLiteral("optionsUiScale"));
    scale->setRange(1.0, 2.0);
    scale->setSingleStep(0.25);
    scale->setDecimals(2);
    scale->setValue(p.uiScale);
    accessForm->addRow(QStringLiteral("Interface scale"), scale);
    auto *handles = new QCheckBox(QStringLiteral("Large on-canvas handles"), access);
    handles->setObjectName(QStringLiteral("optionsLargeHandles"));
    handles->setChecked(p.largeHandles);
    accessForm->addRow(handles);
    auto *contrast = new QCheckBox(QStringLiteral("High-contrast selection"), access);
    contrast->setObjectName(QStringLiteral("optionsHighContrast"));
    contrast->setChecked(p.highContrastSelection);
    accessForm->addRow(contrast);
    // JAN-456. This said "applies to new windows", which was wrong twice over:
    // neither control reached anything at all, and a *window* is the wrong unit
    // even now that they do. Both are metrics, and a metric is read once, when
    // a widget is built — the application stylesheet and the chrome font are
    // built from them too, and those are one per process. So the honest answer
    // is the next launch, and saying so is the difference between a control
    // that looks broken and one that works.
    auto *takesEffect = new QLabel(
        QStringLiteral("The scale and the icon size are applied when "
                       "PAGEdesigner next starts."),
        access);
    takesEffect->setObjectName(QStringLiteral("optionsScaleNote"));
    takesEffect->setWordWrap(true);
    accessForm->addRow(takesEffect);
    tabs->addTab(access, QStringLiteral("Accessibility"));

    // --- Colour ---
    auto *colour = new QWidget(tabs);
    auto *colourForm = new QFormLayout(colour);
    auto *managed = new QCheckBox(QStringLiteral("Manage colour"), colour);
    managed->setObjectName(QStringLiteral("optionsColourManaged"));
    managed->setChecked(p.colour.enabled);
    colourForm->addRow(managed);
    auto *primary = new QComboBox(colour);
    primary->setObjectName(QStringLiteral("optionsPrimarySpace"));
    primary->addItem(QStringLiteral("CMYK — for print"),
                     Ink::spaceToken(Ink::Space::Cmyk));
    primary->addItem(QStringLiteral("RGB — for screen"), Ink::spaceToken(Ink::Space::Rgb));
    primary->setCurrentIndex(primary->findData(Ink::spaceToken(p.colour.primary)));
    colourForm->addRow(QStringLiteral("New publications are"), primary);
    auto *cmykProfile = new QLineEdit(p.colour.cmykProfile, colour);
    cmykProfile->setObjectName(QStringLiteral("optionsCmykProfile"));
    cmykProfile->setPlaceholderText(QStringLiteral("the textbook conversion"));
    colourForm->addRow(QStringLiteral("CMYK profile"), cmykProfile);
    auto *rgbProfile = new QLineEdit(p.colour.rgbProfile, colour);
    rgbProfile->setObjectName(QStringLiteral("optionsRgbProfile"));
    rgbProfile->setPlaceholderText(QStringLiteral("sRGB"));
    colourForm->addRow(QStringLiteral("RGB profile"), rgbProfile);
    // Said plainly rather than hidden: without LittleCMS the conversions are
    // the textbook ones, and an application that pretended otherwise would be
    // lying about a printed job.
    colourForm->addRow(note(
        Ink::Cms::isSupported()
            ? QStringLiteral("ICC colour management is available in this build.")
            : QStringLiteral("This build has no LittleCMS, so the textbook conversions "
                             "are used and ICC profiles are ignored."),
        colour));
    tabs->addTab(colour, QStringLiteral("Colour"));

    // --- Details (§14.12) ---
    auto *details = new QWidget(tabs);
    auto *detailsLayout = new QVBoxLayout(details);
    QHash<QString, QLineEdit *> detailEdits;
    for (const QString &group : App::UserDetails::groups()) {
        auto *box = new QGroupBox(group, details);
        auto *form = new QFormLayout(box);
        for (const QString &field : App::UserDetails::fieldsIn(group)) {
            auto *edit = new QLineEdit(p.details.value(field), box);
            edit->setObjectName(QStringLiteral("optionsDetail:%1").arg(field));
            form->addRow(field, edit);
            detailEdits.insert(field, edit);
        }
        detailsLayout->addWidget(box);
    }
    detailsLayout->addWidget(note(
        QStringLiteral("Insert ▸ User Detail puts any of these on the page. A publication "
                       "can set a variable of its own that wins over them."),
        details));
    detailsLayout->addStretch(1);
    tabs->addTab(details, QStringLiteral("Details"));

    // --- Updates ---
    auto *updates = new QWidget(tabs);
    auto *updatesForm = new QFormLayout(updates);
    auto *onLaunch = new QCheckBox(QStringLiteral("Check when PAGEdesigner starts"),
                                   updates);
    onLaunch->setObjectName(QStringLiteral("optionsCheckOnLaunch"));
    onLaunch->setChecked(p.checkForUpdatesOnLaunch);
    updatesForm->addRow(onLaunch);
    auto *repo = new QLineEdit(p.updateRepository, updates);
    repo->setObjectName(QStringLiteral("optionsUpdateRepo"));
    repo->setPlaceholderText(App::Update::defaultRepository());
    updatesForm->addRow(QStringLiteral("Repository"), repo);
    auto *branchEdit = new QLineEdit(p.updateBranch, updates);
    branchEdit->setObjectName(QStringLiteral("optionsUpdateBranch"));
    branchEdit->setPlaceholderText(App::Update::defaultBranch());
    updatesForm->addRow(QStringLiteral("Branch"), branchEdit);
    updatesForm->addRow(note(QStringLiteral("This is version %1.\nIt reads %2")
                                 .arg(App::Update::installedVersion(), App::Update::versionUrl()),
                             updates));
    tabs->addTab(updates, QStringLiteral("Updates"));

    // --- AI (JAN-994): what the menu bar's Create with AI asks ---
    auto *ai = new QWidget(tabs);
    auto *aiForm = new QFormLayout(ai);
    auto *aiProvider = new QComboBox(ai);
    aiProvider->setObjectName(QStringLiteral("optionsAiProvider"));
    for (const App::Ai::Provider &pr : App::Ai::providers())
        aiProvider->addItem(pr.label, pr.id);
    aiProvider->setCurrentIndex(qMax(0, aiProvider->findData(App::Ai::provider(p.aiProvider).id)));
    aiForm->addRow(QStringLiteral("AI"), aiProvider);
    auto *aiModel = new QLineEdit(p.aiModel, ai);
    aiModel->setObjectName(QStringLiteral("optionsAiModel"));
    aiForm->addRow(QStringLiteral("Model"), aiModel);
    auto *aiEndpoint = new QLineEdit(p.aiEndpoint, ai);
    aiEndpoint->setObjectName(QStringLiteral("optionsAiEndpoint"));
    aiForm->addRow(QStringLiteral("Address"), aiEndpoint);
    auto *aiKey = new QLineEdit(ai);
    aiKey->setObjectName(QStringLiteral("optionsAiKey"));
    aiKey->setEchoMode(QLineEdit::Password);
    auto *aiForget = new QPushButton(QStringLiteral("Remove Saved Key"), ai);
    aiForget->setObjectName(QStringLiteral("optionsAiForgetKey"));
    auto *keyRow = new QHBoxLayout;
    keyRow->addWidget(aiKey, 1);
    keyRow->addWidget(aiForget);
    aiForm->addRow(QStringLiteral("Your key"), keyRow);
    auto *aiNote = note(QString(), ai);
    aiNote->setObjectName(QStringLiteral("optionsAiNote"));
    aiForm->addRow(aiNote);
    // The key typed here is written to the keyring when OK is pressed, and to
    // nothing else; `forget` is per provider, so switching the combo does not
    // carry a removal across to another service's key.
    QSet<QString> forget;
    const auto refreshAi = [=, &forget] {
        const App::Ai::Provider pr = App::Ai::provider(aiProvider->currentData().toString());
        aiModel->setPlaceholderText(pr.defaultModel.isEmpty()
                                        ? QStringLiteral("the model name, as the service spells it")
                                        : pr.defaultModel);
        aiEndpoint->setEnabled(pr.usesEndpoint);
        aiEndpoint->setPlaceholderText(pr.usesEndpoint ? pr.defaultEndpoint
                                                       : QStringLiteral("not needed"));
        App::Ai::Settings s;
        s.provider = pr.id;
        s.endpoint = aiEndpoint->text().trimmed().isEmpty() ? pr.defaultEndpoint
                                                            : aiEndpoint->text().trimmed();
        const bool needs = App::Ai::needsKey(s);
        const bool store = App::AiKeys::available();
        // Whether a key is saved is deliberately not asked here: asking is a
        // round trip to the keyring, which can mean an unlock prompt, and
        // opening Options is not a reason for one. The keyring is touched
        // when a key is saved or removed, and when Generate needs it.
        const bool removing = forget.contains(pr.id);
        aiKey->clear();
        aiKey->setEnabled(store);
        aiKey->setPlaceholderText(!store    ? QStringLiteral("this build cannot keep a key")
                                  : removing ? QStringLiteral("the saved key goes when you press OK")
                                             : QStringLiteral("paste a key to save it — it replaces "
                                                              "any saved one"));
        aiForget->setEnabled(store && !removing);
        QString text;
        if (!store) {
            text = QStringLiteral("This build of PAGEdesigner has no keyring to keep a key in, "
                                  "so only a service on this computer that needs no key, such "
                                  "as Ollama, can be used.");
        } else if (!needs) {
            text = QStringLiteral("A service on this computer needs no key. Nothing you type "
                                  "leaves this machine.");
        } else {
            text = QStringLiteral("Your key is kept in %1 and nowhere else — not in the "
                                  "preferences file and not in any log. With no key, Create "
                                  "with AI sends nothing.")
                       .arg(App::AiKeys::storeName());
            if (pr.id == QLatin1String("anthropic"))
                text += QStringLiteral("\n\nA key comes from console.anthropic.com ▸ API Keys. "
                                       "Using it is charged to that account.");
        }
        aiNote->setText(text);
    };
    QObject::connect(aiProvider, &QComboBox::currentIndexChanged, ai, refreshAi);
    QObject::connect(aiEndpoint, &QLineEdit::editingFinished, ai, refreshAi);
    QObject::connect(aiForget, &QPushButton::clicked, ai, [=, &forget] {
        forget.insert(aiProvider->currentData().toString());
        refreshAi();
    });
    refreshAi();
    tabs->addTab(ai, QStringLiteral("AI"));

    // --- Where things are, which is the JAN-78 fix made visible ---
    auto *places = new QWidget(tabs);
    auto *placesLayout = new QVBoxLayout(places);
    const struct
    {
        const char *what;
        QString where;
    } rows[] = {
        {"Preferences", App::preferencesPath()},
        {"Recovery copies", App::Session::recoveryDirectory()},
        {"Version History", App::Versions::directory()},
        // Two folders, two names: one the application keeps File ▸ Save as
        // Template's output in, one the user points the My Templates route at
        // himself (JAN-285). Calling both "My templates" is how a person ends
        // up looking in the wrong one.
        {"Templates saved from a publication", Asset::userTemplateDirectory()},
        {"My Templates folder", App::preferences().myTemplatesFolder},
        {"My designs", Asset::myDesignsPath()},
        {"Brand kits", Asset::brandKitsPath()},
        {"Bundled fonts", App::Fonts::sessionFontDirectory()},
        {"Dictionaries", Text::Hyphenator::searchPaths().join(QStringLiteral("\n"))},
        // The one row that is not under an XDG root and not ours alone: the
        // colour-scheme mode, shared with the rest of the collection (JAN-256,
        // app/src/app/SuiteTheme.h). "Which file is my theme actually in" is
        // exactly the kind of question this page exists to answer, and the
        // answer being somewhere else is the whole point of it.
        {"Colour scheme (shared with the collection)", SuiteTheme::path()},
    };
    for (const auto &row : rows) {
        auto *box = new QGroupBox(QString::fromLatin1(row.what), places);
        auto *boxLayout = new QVBoxLayout(box);
        auto *path = new QLabel(row.where.isEmpty() ? QStringLiteral("—") : row.where, box);
        path->setTextInteractionFlags(Qt::TextSelectableByMouse);
        path->setWordWrap(true);
        boxLayout->addWidget(path);
        placesLayout->addWidget(box);
    }
    placesLayout->addWidget(note(
        QStringLiteral("These follow your session's XDG directories rather than $HOME, "
                       "which is why they are listed: an application that guessed would "
                       "come up empty on a session like yours. The colour scheme is the "
                       "one exception, and deliberately: it is under $HOME because that "
                       "is where the rest of the \"just a…\" collection keeps it, and "
                       "sharing one file with them is the point of it."),
        places));
    placesLayout->addStretch(1);
    tabs->addTab(places, QStringLiteral("Where"));

    okCancel(&dialog, layout);
    fitToScreen(&dialog, parent, tabs);

    if (!openOnPage.isEmpty()) {
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->tabText(i) == openOnPage)
                tabs->setCurrentIndex(i);
        }
    }

    if (dialog.exec() != QDialog::Accepted)
        return false;

    p.aiProvider = aiProvider->currentData().toString();
    p.aiModel = aiModel->text().trimmed();
    p.aiEndpoint = aiEndpoint->text().trimmed();
    for (const QString &provider : std::as_const(forget))
        App::AiKeys::write(provider, QString());
    if (!aiKey->text().trimmed().isEmpty()) {
        QString error;
        if (!App::AiKeys::write(p.aiProvider, aiKey->text().trimmed(), &error)) {
            problem(parent, QStringLiteral("The key could not be saved in %1: %2")
                                .arg(App::AiKeys::storeName(), error));
        }
    }

    p.unit = Units::fromToken(unit->currentData().toString());
    p.showStartupAssistant = startup->isChecked();
    p.restoreLastSession = restore->isChecked();
    p.recentCount = recent->value();
    p.pictureEditorCommand = painter->text().trimmed();
    p.autosave = autosave->isChecked();
    p.autosaveMinutes = interval->value();
    p.keepBackup = backup->isChecked();
    p.keepVersions = versions->isChecked();
    p.versionsLimitMB = versionsLimit->value();
    p.snapTolerance = tolerance->value();
    p.dynamicGuides = dynamic->isChecked();
    p.crosshairCursor = crosshair->isChecked();
    p.theme = theme->currentData().toString();
    // Only when it was changed: a switch shown on because PAGEDESIGNER_GLASS
    // forces glass for this run must not store it on when OK is pressed.
    if (glass->isEnabled() && glass->isChecked() != glassSwitch.on)
        p.glass = glass->isChecked();
    p.iconSize = iconSize->currentData().toInt();
    p.showTooltips = tooltips->isChecked();
    p.showHintBar = hintBar->isChecked();
    p.uiScale = scale->value();
    p.largeHandles = handles->isChecked();
    p.highContrastSelection = contrast->isChecked();
    p.colour.enabled = managed->isChecked();
    p.colour.primary = Ink::spaceFromToken(primary->currentData().toString());
    p.colour.cmykProfile = cmykProfile->text().trimmed();
    p.colour.rgbProfile = rgbProfile->text().trimmed();
    p.checkForUpdatesOnLaunch = onLaunch->isChecked();
    p.updateRepository = repo->text().trimmed();
    p.updateBranch = branchEdit->text().trimmed();
    p.details.fields.clear();
    for (auto it = detailEdits.cbegin(); it != detailEdits.cend(); ++it) {
        const QString value = it.value()->text().trimmed();
        if (!value.isEmpty())
            p.details.fields.insert(it.key(), value);
    }

    *preferences = p;
    return true;
}

// =================================================== §14.20 Resource Manager

void resourceManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("resourceManager"));
    dialog.setWindowTitle(QStringLiteral("Resource Manager"));
    dialog.resize(760, 520);
    auto *layout = new QVBoxLayout(&dialog);

    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("resourceTabs"));
    layout->addWidget(tabs, 1);

    // --- Pictures ---
    auto *pictures = new QWidget(tabs);
    auto *picturesLayout = new QVBoxLayout(pictures);
    auto *pictureTree = new QTreeWidget(pictures);
    pictureTree->setObjectName(QStringLiteral("resourcePictures"));
    pictureTree->setHeaderLabels({QStringLiteral("Picture"), QStringLiteral("Where"),
                                  QStringLiteral("State"), QStringLiteral("Resolution")});
    const QVector<Doc::Publication::PictureUse> uses = publication->pictureReport();
    for (const Doc::Publication::PictureUse &use : uses) {
        auto *row = new QTreeWidgetItem(pictureTree);
        row->setText(0, use.name);
        row->setText(1, use.masterId.isEmpty()
                            ? QStringLiteral("page %1").arg(use.page + 1)
                            : QStringLiteral("a master page"));
        row->setText(2, use.empty ? QStringLiteral("empty frame")
                        : use.missing ? QStringLiteral("MISSING")
                        : use.outOfDate ? QStringLiteral("changed on disk")
                        : use.embedded ? QStringLiteral("embedded")
                                       : QStringLiteral("linked"));
        row->setText(3, use.dpi > 0 ? QStringLiteral("%1 dpi").arg(use.dpi, 0, 'f', 0)
                                    : QString());
        row->setToolTip(0, use.source);
        row->setData(0, Qt::UserRole, use.objectId);
    }
    picturesLayout->addWidget(pictureTree, 1);

    auto *pictureButtons = new QHBoxLayout;
    auto *relink = new QPushButton(QStringLiteral("Relink…"), pictures);
    auto *embed = new QPushButton(QStringLiteral("Embed"), pictures);
    auto *extract = new QPushButton(QStringLiteral("Extract…"), pictures);
    auto *update = new QPushButton(QStringLiteral("Update Changed"), pictures);
    pictureButtons->addWidget(relink);
    pictureButtons->addWidget(embed);
    pictureButtons->addWidget(extract);
    pictureButtons->addWidget(update);
    pictureButtons->addStretch(1);
    picturesLayout->addLayout(pictureButtons);
    tabs->addTab(pictures, QStringLiteral("Pictures  ·  %1").arg(uses.size()));

    const auto selectedObject = [pictureTree] {
        const QTreeWidgetItem *row = pictureTree->currentItem();
        return row ? row->data(0, Qt::UserRole).toString() : QString();
    };
    QObject::connect(relink, &QPushButton::clicked, &dialog, [&] {
        const QString id = selectedObject();
        if (id.isEmpty())
            return;
        const QString path = QFileDialog::getOpenFileName(&dialog,
                                                          QStringLiteral("Relink Picture"));
        if (path.isEmpty() || !undo)
            return;
        undo->begin();
        QString error;
        if (publication->relinkPicture(id, path, &error))
            undo->commit(QStringLiteral("Relink Picture"));
        else
            undo->abandon();
        if (!error.isEmpty())
            QMessageBox::warning(&dialog, QStringLiteral("Relink"), error);
        dialog.accept();
    });
    QObject::connect(embed, &QPushButton::clicked, &dialog, [&] {
        const QString id = selectedObject();
        if (id.isEmpty() || !undo)
            return;
        undo->begin();
        if (publication->embedPicture(id))
            undo->commit(QStringLiteral("Embed Picture"));
        else
            undo->abandon();
        dialog.accept();
    });
    QObject::connect(extract, &QPushButton::clicked, &dialog, [&] {
        const QString id = selectedObject();
        if (id.isEmpty())
            return;
        const QString path =
            QFileDialog::getSaveFileName(&dialog, QStringLiteral("Extract Picture"));
        if (path.isEmpty())
            return;
        QString error;
        if (!publication->extractPicture(id, path, &error))
            QMessageBox::warning(&dialog, QStringLiteral("Extract"), error);
    });
    QObject::connect(update, &QPushButton::clicked, &dialog, [&] {
        if (!undo)
            return;
        undo->begin();
        const int changed = publication->updateChangedPictures();
        if (changed > 0)
            undo->commit(QStringLiteral("Update Pictures"));
        else
            undo->abandon();
        QMessageBox::information(
            &dialog, QStringLiteral("Resource Manager"),
            changed > 0 ? QStringLiteral("%1 picture(s) re-read.").arg(changed)
                        : QStringLiteral("Every linked picture is up to date."));
        dialog.accept();
    });

    // --- Fonts ---
    auto *fonts = new QWidget(tabs);
    auto *fontsLayout = new QVBoxLayout(fonts);
    auto *fontTree = new QTreeWidget(fonts);
    fontTree->setObjectName(QStringLiteral("resourceFonts"));
    fontTree->setHeaderLabels({QStringLiteral("Font"), QStringLiteral("State"),
                               QStringLiteral("File")});
    const QStringList used = publication->fontsUsed();
    const QStringList installed = QFontDatabase::families();
    for (const QString &family : used) {
        auto *row = new QTreeWidgetItem(fontTree);
        row->setText(0, family);
        // Three states, and the difference matters at the printer: bundled
        // travels with the application, installed is on this machine only, and
        // missing is a substitution waiting to happen.
        row->setText(1, App::Fonts::isBundled(family)
                            ? QStringLiteral("bundled with the application")
                            : (installed.contains(family) ? QStringLiteral("installed")
                                                          : QStringLiteral("MISSING")));
        row->setText(2, Out::fontFileFor(family));
    }
    fontsLayout->addWidget(fontTree, 1);
    auto *substitute = new QPushButton(QStringLiteral("Replace a Font Everywhere…"), fonts);
    fontsLayout->addWidget(substitute, 0, Qt::AlignLeft);
    tabs->addTab(fonts, QStringLiteral("Fonts  ·  %1").arg(used.size()));

    QObject::connect(substitute, &QPushButton::clicked, &dialog, [&] {
        const QTreeWidgetItem *row = fontTree->currentItem();
        if (!row || !undo)
            return;
        bool ok = false;
        const QString to = QInputDialog::getItem(
            &dialog, QStringLiteral("Replace a Font"),
            QStringLiteral("Use this instead of “%1”:").arg(row->text(0)), installed, 0,
            false, &ok);
        if (!ok || to.isEmpty())
            return;
        undo->begin();
        const int changed = publication->replaceFont(row->text(0), to);
        if (changed > 0)
            undo->commit(QStringLiteral("Replace Font"));
        else
            undo->abandon();
        dialog.accept();
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

// ========================================================== §14.25 BookPlus

QString bookPlus(QWidget *parent, Doc::Publication *publication)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("bookPlus"));
    dialog.setWindowTitle(QStringLiteral("BookPlus"));
    dialog.resize(640, 460);
    auto *layout = new QVBoxLayout(&dialog);

    layout->addWidget(new QLabel(
        QStringLiteral("A book is several publications read as one: the chapters keep "
                       "their own files, and the book gives them shared styles, a shared "
                       "palette and one run of page numbers."),
        &dialog));

    auto *chapters = new QListWidget(&dialog);
    chapters->setObjectName(QStringLiteral("bookChapters"));
    layout->addWidget(chapters, 1);

    auto *row = new QHBoxLayout;
    auto *add = new QPushButton(QStringLiteral("Add Chapter…"), &dialog);
    auto *remove = new QPushButton(QStringLiteral("Remove"), &dialog);
    auto *up = new QPushButton(QStringLiteral("Move Up"), &dialog);
    auto *down = new QPushButton(QStringLiteral("Move Down"), &dialog);
    row->addWidget(add);
    row->addWidget(remove);
    row->addWidget(up);
    row->addWidget(down);
    row->addStretch(1);
    layout->addLayout(row);

    auto *shareStyles = new QCheckBox(
        QStringLiteral("Share the first chapter's text styles and palette"), &dialog);
    shareStyles->setObjectName(QStringLiteral("bookShareStyles"));
    shareStyles->setChecked(true);
    layout->addWidget(shareStyles);
    auto *number = new QCheckBox(QStringLiteral("Number the pages across the whole book"),
                                 &dialog);
    number->setObjectName(QStringLiteral("bookNumberThrough"));
    number->setChecked(true);
    layout->addWidget(number);

    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("bookSummary"));
    summary->setWordWrap(true);
    layout->addWidget(summary);

    const auto describe = [chapters, summary] {
        int pages = 0;
        for (int i = 0; i < chapters->count(); ++i)
            pages += chapters->item(i)->data(Qt::UserRole + 1).toInt();
        summary->setText(QStringLiteral("%1 chapter(s), %2 page(s).")
                             .arg(chapters->count())
                             .arg(pages));
    };

    const auto addChapter = [&](const QString &path) {
        Doc::Publication chapter;
        const Doc::PagcFile::ReadResult r = Doc::PagcFile::read(path, &chapter);
        if (!r.ok) {
            QMessageBox::warning(&dialog, QStringLiteral("BookPlus"), r.error);
            return;
        }
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — %2 page(s)")
                .arg(QFileInfo(path).fileName())
                .arg(chapter.pageCount()),
            chapters);
        item->setData(Qt::UserRole, path);
        item->setData(Qt::UserRole + 1, chapter.pageCount());
        describe();
    };

    // The publication in front of the user is the obvious first chapter.
    if (publication && !publication->filePath().isEmpty())
        addChapter(publication->filePath());

    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        for (const QString &path : QFileDialog::getOpenFileNames(
                 &dialog, QStringLiteral("Add Chapters"), QString(),
                 Doc::PagcFile::nameFilter()))
            addChapter(path);
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [chapters, describe] {
        delete chapters->currentItem();
        describe();
    });
    QObject::connect(up, &QPushButton::clicked, &dialog, [chapters] {
        const int row = chapters->currentRow();
        if (row > 0)
            chapters->insertItem(row - 1, chapters->takeItem(row));
        chapters->setCurrentRow(qMax(0, row - 1));
    });
    QObject::connect(down, &QPushButton::clicked, &dialog, [chapters] {
        const int row = chapters->currentRow();
        if (row >= 0 && row < chapters->count() - 1)
            chapters->insertItem(row + 1, chapters->takeItem(row));
        chapters->setCurrentRow(qMin(chapters->count() - 1, row + 1));
    });

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *save = buttons->addButton(QStringLiteral("Save Book…"),
                                    QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    QString saved;
    QObject::connect(save, &QPushButton::clicked, &dialog, [&] {
        if (chapters->count() == 0) {
            QMessageBox::information(&dialog, QStringLiteral("BookPlus"),
                                     QStringLiteral("Add a chapter first."));
            return;
        }
        const QString path = QFileDialog::getSaveFileName(
            &dialog, QStringLiteral("Save Book"), QString(),
            QStringLiteral("Book (*.pagb)"));
        if (path.isEmpty())
            return;
        // A book is a list of publications and the two decisions about them.
        // Deliberately not a container: a chapter is a file somebody is still
        // editing, and copying it into a book would make two of it.
        QJsonArray list;
        for (int i = 0; i < chapters->count(); ++i)
            list.append(chapters->item(i)->data(Qt::UserRole).toString());
        QJsonObject book;
        book[QStringLiteral("app")] = QStringLiteral("just a... PAGEdesigner");
        book[QStringLiteral("book")] = 1;
        book[QStringLiteral("chapters")] = list;
        book[QStringLiteral("shareStyles")] = shareStyles->isChecked();
        book[QStringLiteral("numberThrough")] = number->isChecked();
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(&dialog, QStringLiteral("BookPlus"), f.errorString());
            return;
        }
        f.write(QJsonDocument(book).toJson(QJsonDocument::Indented));
        saved = path;
        dialog.accept();
    });

    describe();
    dialog.exec();
    return saved;
}

// =============================================================== Help menu

void about(QWidget *parent, const std::function<bool(const QString &)> &openUrl)
{
    // This box is the one place that answers "which of the two PAGEdesigners
    // is this?" in full, so it names the binary as well as the version: the
    // Python app is a `pagecreator` wrapper around a .py, this is a 21 MB
    // executable, and the path separates them beyond argument (JAN-474).
    const QString text =
        QStringLiteral(
            "<h3>%1</h3>"
            "<p>Version %2</p>"
            "<p>Desktop publishing: a clean-room rebuild of the feature set and working "
            "style of Serif PagePlus X9, carrying over everything the Python "
            "PAGEdesigner added on top of it.</p>"
            "<p>%3 Widgets. %4 bundled typefaces, all OFL-1.1 or "
            "Apache-2.0. Spell check %5; ICC colour management %6.</p>"
            "<p>Program: <code>%7</code><br>Preferences: <code>%8</code></p>"
            "<p><a href=\"%9\">The collection's page for this application</a> · "
            "<a href=\"%10\">Buy Me a Coffee ☕</a></p>")
            .arg(App::Build::plainName(), App::Update::installedVersion(),
                 App::Build::variant())
            .arg(App::Fonts::bundledFamilies().size())
            .arg(Text::SpellChecker::isSupported() ? QStringLiteral("available")
                                                   : QStringLiteral("not in this build"))
            .arg(Ink::Cms::isSupported() ? QStringLiteral("available")
                                         : QStringLiteral("not in this build"))
            .arg(QCoreApplication::applicationFilePath(), App::preferencesPath(),
                 App::Collection::onlineGuideUrl(), App::Collection::coffeeUrl());

    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("aboutDialog"));
    box.setWindowTitle(QStringLiteral("About %1").arg(App::Build::plainName()));
    box.setTextFormat(Qt::RichText);
    box.setText(text);
    box.setIconPixmap(QIcon(QStringLiteral(":/assets/brand/icon.svg")).pixmap(64, 64));
    box.setStandardButtons(QMessageBox::Close);
    // QMessageBox opens its own links with QDesktopServices; taken off it.
    if (auto *label = box.findChild<QLabel *>(QStringLiteral("qt_msgbox_label"))) {
        label->setOpenExternalLinks(false);
        QObject::connect(label, &QLabel::linkActivated, &box, openUrl);
    }
    box.exec();
}

bool checkForUpdates(QWidget *parent, const std::function<bool(const QString &)> &openUrl,
                     bool quiet)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const App::Update::Result result = App::Update::check();
    QApplication::restoreOverrideCursor();

    // Remember what the check saw, so Help ▸ Update Available can be shown
    // without going to the network again.
    App::Preferences p = App::preferences();
    if (result.checked && p.lastSeenVersion != result.latest) {
        p.lastSeenVersion = result.latest;
        App::setPreferences(p);
    }

    if (quiet && !result.available)
        return false;

    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("updateDialog"));
    box.setWindowTitle(QStringLiteral("Check for Updates"));
    box.setIcon(result.checked ? QMessageBox::Information : QMessageBox::Warning);
    box.setText(result.summary());

    if (result.available) {
        const QString command = App::Update::updateCommand();
        if (command.isEmpty()) {
            // No checkout to pull: the honest thing is the repository, not a
            // button that pretends to replace a binary it cannot replace.
            box.setInformativeText(
                QStringLiteral("This copy was installed rather than built, so there is "
                               "nothing here to update in place. The new version is at "
                               "%1.")
                    .arg(App::Update::repositoryUrl()));
            box.setStandardButtons(QMessageBox::Open | QMessageBox::Close);
            box.setDefaultButton(QMessageBox::Open);
            if (box.exec() == QMessageBox::Open)
                openUrl(App::Update::repositoryUrl());
            return true;
        }
        box.setInformativeText(
            QStringLiteral("Run this to update, then start PAGEdesigner again:\n\n%1")
                .arg(command));
        box.setStandardButtons(QMessageBox::Close);
        box.setDetailedText(command);
        box.exec();
        return true;
    }

    box.setStandardButtons(QMessageBox::Close);
    if (!result.checked)
        box.setInformativeText(QStringLiteral("It looked at %1.")
                                   .arg(App::Update::versionUrl()));
    box.exec();
    return false;
}

void updateSettings(QWidget *parent)
{
    App::Preferences p = App::preferences();
    if (options(parent, &p, QStringLiteral("Updates")))
        App::setPreferences(p);
}

void userDetails(QWidget *parent)
{
    App::Preferences p = App::preferences();
    if (options(parent, &p, QStringLiteral("Details")))
        App::setPreferences(p);
}

// ============================================================ crash recovery

QStringList recoverPublications(QWidget *parent)
{
    const QVector<App::Session::Recovery> pending = App::Session::pendingRecoveries();
    if (pending.isEmpty())
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("recoveryDialog"));
    dialog.setWindowTitle(QStringLiteral("Recover Unsaved Work"));
    dialog.resize(560, 320);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(
        QStringLiteral("PAGEdesigner did not close cleanly last time. These recovery "
                       "copies are still here:"),
        &dialog));

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("recoveryList"));
    list->setSelectionMode(QAbstractItemView::MultiSelection);
    for (const App::Session::Recovery &one : pending) {
        QString label = QStringLiteral("%1 — saved %2")
                            .arg(one.title,
                                 one.saved.toLocalTime().toString(
                                     QStringLiteral("d MMM yyyy, hh:mm")));
        if (!one.newerThanOriginal)
            label += QStringLiteral("  (older than the file on disk)");
        auto *item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, one.path);
        item->setToolTip(one.original.isEmpty()
                             ? QStringLiteral("Never saved anywhere")
                             : one.original);
        // A copy newer than its original is the one worth having, so it starts
        // ticked; a stale one is offered and not chosen for you.
        item->setSelected(one.newerThanOriginal);
    }
    layout->addWidget(list, 1);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *open = buttons->addButton(QStringLiteral("Open Selected"),
                                    QDialogButtonBox::AcceptRole);
    auto *discard = buttons->addButton(QStringLiteral("Discard All"),
                                       QDialogButtonBox::DestructiveRole);
    buttons->addButton(QStringLiteral("Decide Later"), QDialogButtonBox::RejectRole);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(open, &QPushButton::clicked, &dialog, &QDialog::accept);
    layout->addWidget(buttons);

    bool discarded = false;
    QObject::connect(discard, &QPushButton::clicked, &dialog, [&] {
        if (QMessageBox::question(
                &dialog, QStringLiteral("Discard Recovery Copies"),
                QStringLiteral("Throw away every recovery copy? The work in them cannot "
                               "be got back afterwards."))
            != QMessageBox::Yes)
            return;
        for (const App::Session::Recovery &one : pending)
            App::Session::discardRecovery(one.path);
        discarded = true;
        dialog.reject();
    });

    const int result = dialog.exec();
    if (discarded || result != QDialog::Accepted)
        return {};

    QStringList chosen;
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->isSelected())
            chosen.append(list->item(i)->data(Qt::UserRole).toString());
    }
    // The ones not chosen are thrown away now: leaving them would offer them
    // again at every launch for ever.
    for (int i = 0; i < list->count(); ++i) {
        if (!list->item(i)->isSelected())
            App::Session::discardRecovery(list->item(i)->data(Qt::UserRole).toString());
    }
    return chosen;
}

// ========================================================= version history

QString versionHistory(QWidget *parent, const QString &historyId, const QString &title)
{
    const QVector<App::Versions::Version> versions = App::Versions::list(historyId);

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("versionHistoryDialog"));
    dialog.setWindowTitle(QStringLiteral("Version History"));
    dialog.resize(520, 560);
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(
        versions.isEmpty()
            ? QStringLiteral("No earlier versions of %1 are kept yet. Every time you save, "
                             "a copy is kept here.")
                  .arg(title)
            : QStringLiteral("Every save of %1 is kept on this computer. Choose one and "
                             "press Restore as Copy to open it in a new window; this publication is "
                             "not changed.")
                  .arg(title),
        &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("versionHistoryList"));
    list->setIconSize(QSize(96, 96));
    list->setSpacing(4);
    const QDate today = QDate::currentDate();
    for (int i = 0; i < versions.size(); ++i) {
        const App::Versions::Version &v = versions.at(i);
        const QDateTime local = v.saved.toLocalTime();
        const qint64 ago = local.date().daysTo(today);
        QString day = ago == 0 ? QStringLiteral("Today")
            : ago == 1         ? QStringLiteral("Yesterday")
                               : local.toString(QStringLiteral("dddd d MMMM yyyy"));
        QString label = QStringLiteral("%1, %2").arg(day, local.toString(QStringLiteral("HH:mm:ss")));
        if (i == 0)
            label += QStringLiteral("\nThe last save");
        auto *item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, v.file);
        const QImage preview(v.preview);
        if (!preview.isNull())
            item->setIcon(QIcon(QPixmap::fromImage(preview)));
        item->setToolTip(local.toString(QStringLiteral("dddd d MMMM yyyy, HH:mm:ss")));
    }
    if (list->count() > 0)
        list->setCurrentRow(0);
    layout->addWidget(list, 1);

    layout->addWidget(note(QStringLiteral("Kept in %1\nEvery save from today, then one a day "
                                          "for a month, then one a week. The size limit is "
                                          "in Tools ▸ Options ▸ Saving.")
                               .arg(App::Versions::directory()),
                           &dialog));

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *restore = buttons->addButton(QStringLiteral("Restore as Copy"),
                                       QDialogButtonBox::AcceptRole);
    restore->setObjectName(QStringLiteral("versionHistoryRestore"));
    restore->setToolTip(
        QStringLiteral("Open the chosen version in a new window, with no file until you save it"));
    restore->setEnabled(list->count() > 0);
    buttons->addButton(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted || !list->currentItem())
        return {};
    return list->currentItem()->data(Qt::UserRole).toString();
}

// ============================================================ small dialogs

bool credits(QWidget *parent, const Doc::Publication *publication)
{
    const QString text = publication ? Doc::creditsText(*publication) : QString();
    int needed = 0;
    if (publication) {
        for (const Doc::Credit &credit : Doc::credits(*publication))
            needed += credit.requiresAttribution() ? 1 : 0;
    }

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("creditsDialog"));
    dialog.setWindowTitle(QStringLiteral("Credits"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(&dialog);
    intro->setWordWrap(true);
    intro->setText(
        text.isEmpty()
            ? QStringLiteral("Nothing in this publication came from Assets ▸ Online, so there "
                             "is nobody to credit.")
            : needed > 0
            ? QStringLiteral("Where every online photo and icon in this publication came from, "
                             "and its licence. %1 of them %2 a licence that asks for a credit "
                             "where the work is used — Place as Text puts these lines on the "
                             "page, and Preflight checks they are there.")
                  .arg(needed)
                  .arg(needed == 1 ? QStringLiteral("has") : QStringLiteral("have"))
            : QStringLiteral("Where every online photo and icon in this publication came from, "
                             "and its licence. None of these licences asks for a credit on the "
                             "page, but giving one is good manners."));
    layout->addWidget(intro);
    auto *lines = new QPlainTextEdit(&dialog);
    lines->setObjectName(QStringLiteral("creditsText"));
    lines->setReadOnly(true);
    lines->setPlainText(text);
    lines->setMinimumSize(520, 200);
    layout->addWidget(lines, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    auto *copy = buttons->addButton(QStringLiteral("Copy"), QDialogButtonBox::ActionRole);
    copy->setObjectName(QStringLiteral("creditsCopy"));
    auto *place = buttons->addButton(QStringLiteral("Place as Text"), QDialogButtonBox::AcceptRole);
    place->setObjectName(QStringLiteral("creditsPlace"));
    copy->setEnabled(!text.isEmpty());
    place->setEnabled(!text.isEmpty());
    QObject::connect(copy, &QPushButton::clicked, &dialog, [text, copy] {
        QGuiApplication::clipboard()->setText(text);
        copy->setText(QStringLiteral("Copied"));
    });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    return dialog.exec() == QDialog::Accepted;
}

QString saveAsTemplate(QWidget *parent, const Doc::Publication *publication)
{
    if (!publication)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("saveAsTemplateDialog"));
    dialog.setWindowTitle(QStringLiteral("Save as Template"));
    auto *form = new QFormLayout(&dialog);
    auto *name = new QLineEdit(publication->name(), &dialog);
    name->setObjectName(QStringLiteral("templateName"));
    name->selectAll();
    form->addRow(QStringLiteral("&Name:"), name);
    // Editable: the categories already used are offered, and typing a new
    // one makes it.
    auto *category = new QComboBox(&dialog);
    category->setObjectName(QStringLiteral("templateCategory"));
    category->setEditable(true);
    category->addItems(Asset::userTemplateCategories());
    form->addRow(QStringLiteral("&Category:"), category);
    auto *note = new QLabel(
        QStringLiteral("Page 1 is its picture in the Startup Assistant. Starting from it "
                       "always makes a new publication — the template is never written "
                       "over by Save."),
        &dialog);
    note->setWordWrap(true);
    form->addRow(note);
    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(name, &QLineEdit::textChanged, &dialog, [buttons](const QString &t) {
        buttons->button(QDialogButtonBox::Save)->setEnabled(!t.trimmed().isEmpty());
    });

    QString path;
    for (;;) {
        if (dialog.exec() != QDialog::Accepted || name->text().trimmed().isEmpty())
            return {};
        path = Asset::userTemplateFile(name->text().trimmed(), category->currentText());
        if (!QFileInfo::exists(path))
            break;
        const auto answer = QMessageBox::question(
            parent, QStringLiteral("Save as Template"),
            QStringLiteral("There is already a template called “%1” in %2. Replace it?")
                .arg(QFileInfo(path).completeBaseName(),
                     category->currentText().trimmed().isEmpty()
                         ? Asset::defaultTemplateCategory()
                         : category->currentText().trimmed()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer == QMessageBox::Yes)
            break;
    }

    QString error;
    path = Asset::saveAsTemplate(publication, name->text().trimmed(), &error,
                                 category->currentText());
    if (path.isEmpty()) {
        QMessageBox::warning(parent, QStringLiteral("Save as Template"), error);
        return {};
    }
    QMessageBox::information(
        parent, QStringLiteral("Save as Template"),
        QStringLiteral("Saved as “%1”. File ▸ New from Template… offers it, under "
                       "Saved from a Publication.\n\n%2")
            .arg(QFileInfo(path).completeBaseName(), path));
    return path;
}

QStringList importTemplates(QWidget *parent)
{
    const QStringList chosen = QFileDialog::getOpenFileNames(
        parent, QStringLiteral("Import Templates"),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        QStringLiteral("Templates (*.pagc *.ppp *.PAGC *.PPP);;"
                       "PAGEdesigner publications (*.pagc);;"
                       "PagePlus publications (*.ppp)"));
    if (chosen.isEmpty())
        return {};

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList problems;
    const QStringList written =
        Asset::importTemplates(chosen, QStringLiteral("Imported"), &problems);
    QApplication::restoreOverrideCursor();

    QString message;
    if (!written.isEmpty())
        message = QStringLiteral("%1 added. File ▸ New from Template… offers "
                                 "%2 under Saved from a Publication ▸ Imported.\n\n"
                                 "The files you chose are untouched.")
                      .arg(written.size() == 1 ? QStringLiteral("1 template")
                                               : QStringLiteral("%1 templates")
                                                     .arg(written.size()),
                           written.size() == 1 ? QStringLiteral("it")
                                               : QStringLiteral("them"));
    if (!problems.isEmpty()) {
        if (!message.isEmpty())
            message += QStringLiteral("\n\n");
        message += QStringLiteral("Not imported:\n") + problems.join(QLatin1Char('\n'));
    }
    if (written.isEmpty())
        QMessageBox::warning(parent, QStringLiteral("Import Templates"), message);
    else
        QMessageBox::information(parent, QStringLiteral("Import Templates"), message);
    return written;
}

void publicationProperties(QWidget *parent, const Doc::Publication *publication)
{
    if (!publication)
        return;

    const Doc::PageSetup setup = publication->setup();
    int objects = 0;
    for (const Doc::Page &page : publication->pages())
        objects += page.objects.size();

    QString text;
    const auto row = [&text](const QString &what, const QString &value) {
        text += QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>")
                    .arg(what, value.toHtmlEscaped());
    };
    text = QStringLiteral("<table>");
    row(QStringLiteral("Name"), publication->name());
    row(QStringLiteral("File"), publication->filePath().isEmpty()
                                    ? QStringLiteral("not saved yet")
                                    : publication->filePath());
    if (!publication->filePath().isEmpty())
        row(QStringLiteral("Size on disk"),
            bytesLabel(QFileInfo(publication->filePath()).size()));
    row(QStringLiteral("Page size"),
        QStringLiteral("%1 × %2").arg(millimetres(setup.width), millimetres(setup.height)));
    row(QStringLiteral("Margins"),
        QStringLiteral("%1 / %2 / %3 / %4")
            .arg(millimetres(setup.marginLeft), millimetres(setup.marginTop),
                 millimetres(setup.marginRight), millimetres(setup.marginBottom)));
    row(QStringLiteral("Bleed"), millimetres(setup.bleed));
    row(QStringLiteral("Pages"), QString::number(publication->pageCount()));
    row(QStringLiteral("Spreads"), QString::number(publication->spreadCount()));
    row(QStringLiteral("Master pages"), QString::number(publication->masters().size()));
    row(QStringLiteral("Objects"), QString::number(objects));
    row(QStringLiteral("Stories"), QString::number(publication->storyIds().size()));
    row(QStringLiteral("Pictures"), QString::number(publication->pictureReport().size()));
    row(QStringLiteral("Fonts"), publication->fontsUsed().join(QStringLiteral(", ")));
    row(QStringLiteral("Colour scheme"), publication->scheme().name);
    row(QStringLiteral("Units"), Units::name(publication->unit()));
    text += QStringLiteral("</table>");

    QMessageBox box(parent);
    box.setObjectName(QStringLiteral("propertiesDialog"));
    box.setWindowTitle(QStringLiteral("Publication Properties"));
    box.setTextFormat(Qt::RichText);
    box.setText(text);
    box.setStandardButtons(QMessageBox::Close);
    box.exec();
}

QString saveLayout(QWidget *parent, const QByteArray &state, const QByteArray &geometry)
{
    bool ok = false;
    const QString name = QInputDialog::getText(parent, QStringLiteral("Save Layout"),
                                               QStringLiteral("Call this arrangement:"),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return {};

    App::Session::Layout layout;
    layout.name = name.trimmed();
    layout.state = state;
    layout.geometry = geometry;
    QString error;
    if (!App::Session::saveLayout(layout, &error)) {
        QMessageBox::warning(parent, QStringLiteral("Save Layout"), error);
        return {};
    }
    return layout.name;
}

QString manageLayouts(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("manageLayouts"));
    dialog.setWindowTitle(QStringLiteral("Workspace Layouts"));
    dialog.resize(420, 320);
    auto *layout = new QVBoxLayout(&dialog);

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("layoutList"));
    const auto fill = [list] {
        const QString was = list->currentItem() ? list->currentItem()->text() : QString();
        list->clear();
        for (const QString &name : App::Session::layoutNames()) {
            auto *item = new QListWidgetItem(name, list);
            if (App::Session::builtInLayouts().contains(name))
                item->setToolTip(QStringLiteral("One of the built-in arrangements."));
            if (name == was)
                list->setCurrentItem(item);
        }
        if (!list->currentItem() && list->count() > 0)
            list->setCurrentRow(0);
    };
    fill();
    layout->addWidget(list, 1);

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *apply = buttons->addButton(QStringLiteral("Apply"), QDialogButtonBox::AcceptRole);
    auto *remove = buttons->addButton(QStringLiteral("Delete"),
                                      QDialogButtonBox::DestructiveRole);
    buttons->addButton(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(apply, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        if (!list->currentItem())
            return;
        const QString name = list->currentItem()->text();
        if (!App::Session::removeLayout(name)) {
            QMessageBox::information(
                &dialog, QStringLiteral("Workspace Layouts"),
                QStringLiteral("“%1” is one of the built-in arrangements and stays.")
                    .arg(name));
            return;
        }
        fill();
    });
    layout->addWidget(buttons);

    QObject::connect(list, &QListWidget::itemSelectionChanged, &dialog, [&] {
        remove->setEnabled(list->currentItem()
                           && !App::Session::builtInLayouts().contains(
                               list->currentItem()->text()));
    });
    remove->setEnabled(list->currentItem()
                       && !App::Session::builtInLayouts().contains(
                           list->currentItem()->text()));

    if (dialog.exec() != QDialog::Accepted || !list->currentItem())
        return {};
    return list->currentItem()->text();
}

QString dateAndTime(QWidget *parent, bool *updating)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("dateAndTime"));
    dialog.setWindowTitle(QStringLiteral("Date and Time"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("dateFormats"));
    const QDateTime now = QDateTime::currentDateTime();
    for (const QString &format : App::dateTimeFormats()) {
        auto *item = new QListWidgetItem(now.toString(format), list);
        item->setData(Qt::UserRole, format);
    }
    list->setCurrentRow(0);
    layout->addWidget(list, 1);

    auto *live = new QCheckBox(QStringLiteral("Keep it up to date"), &dialog);
    live->setObjectName(QStringLiteral("dateUpdating"));
    live->setToolTip(QStringLiteral("Re-read the clock every time the publication opens, "
                                    "rather than putting today's date in once."));
    layout->addWidget(live);

    okCancel(&dialog, layout);
    if (dialog.exec() != QDialog::Accepted || !list->currentItem())
        return {};
    if (updating)
        *updating = live->isChecked();
    return list->currentItem()->text();
}

QString symbol(QWidget *parent, const QString &family)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("symbolDialog"));
    dialog.setWindowTitle(QStringLiteral("Symbol"));
    dialog.resize(520, 420);
    auto *layout = new QVBoxLayout(&dialog);

    auto *blocks = new QComboBox(&dialog);
    blocks->setObjectName(QStringLiteral("symbolBlock"));
    // The blocks a page-layout application actually reaches for. Not every
    // Unicode block: a character map of 150,000 glyphs is not a dialog, it is
    // a different application.
    const struct
    {
        const char *name;
        int first;
        int last;
    } kBlocks[] = {
        {"Punctuation", 0x2010, 0x205E},
        {"Currency", 0x20A0, 0x20BF},
        {"Latin-1", 0x00A0, 0x00FF},
        {"Latin Extended-A", 0x0100, 0x017F},
        {"Arrows", 0x2190, 0x21FF},
        {"Mathematics", 0x2200, 0x22FF},
        {"Shapes and dingbats", 0x25A0, 0x27BF},
        {"Greek", 0x0370, 0x03FF},
    };
    for (const auto &block : kBlocks)
        blocks->addItem(QString::fromLatin1(block.name));
    layout->addWidget(blocks);

    auto *grid = new QListWidget(&dialog);
    grid->setObjectName(QStringLiteral("symbolGrid"));
    grid->setViewMode(QListView::IconMode);
    grid->setResizeMode(QListView::Adjust);
    grid->setMovement(QListView::Static);
    grid->setUniformItemSizes(true);
    grid->setGridSize(QSize(38, 38));
    QFont glyphFont(family.isEmpty() ? QStringLiteral("Noto Sans") : family);
    glyphFont.setPointSize(16);
    grid->setFont(glyphFont);
    layout->addWidget(grid, 1);

    auto *caption = new QLabel(&dialog);
    caption->setObjectName(QStringLiteral("symbolCaption"));
    layout->addWidget(caption);

    const auto fill = [&, grid, blocks] {
        const auto &block = kBlocks[blocks->currentIndex()];
        grid->clear();
        for (int code = block.first; code <= block.last; ++code) {
            const QChar c(code);
            if (!c.isPrint())
                continue;
            auto *item = new QListWidgetItem(QString(c), grid);
            item->setData(Qt::UserRole, code);
            item->setTextAlignment(Qt::AlignCenter);
            item->setToolTip(QStringLiteral("U+%1").arg(code, 4, 16, QLatin1Char('0'))
                                 .toUpper());
        }
        if (grid->count() > 0)
            grid->setCurrentRow(0);
    };
    QObject::connect(blocks, &QComboBox::currentIndexChanged, &dialog, fill);
    QObject::connect(grid, &QListWidget::currentItemChanged, &dialog, [grid, caption] {
        const QListWidgetItem *item = grid->currentItem();
        caption->setText(item ? QStringLiteral("%1   U+%2")
                                    .arg(item->text(),
                                         QStringLiteral("%1")
                                             .arg(item->data(Qt::UserRole).toInt(), 4, 16,
                                                  QLatin1Char('0'))
                                             .toUpper())
                              : QString());
    });
    QObject::connect(grid, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    fill();

    okCancel(&dialog, layout);
    if (dialog.exec() != QDialog::Accepted || !grid->currentItem())
        return {};
    return grid->currentItem()->text();
}

QString newVariable(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("newVariable"));
    dialog.setWindowTitle(QStringLiteral("Publication Variable"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("variableName"));
    name->setPlaceholderText(QStringLiteral("Client"));
    form->addRow(QStringLiteral("Name"), name);
    auto *value = new QLineEdit(&dialog);
    value->setObjectName(QStringLiteral("variableValue"));
    form->addRow(QStringLiteral("Value"), value);
    layout->addLayout(form);
    layout->addWidget(new QLabel(
        QStringLiteral("A variable lives in this publication and travels with the file, so "
                       "it wins over a user detail of the same name."),
        &dialog));
    okCancel(&dialog, layout);

    if (dialog.exec() != QDialog::Accepted || name->text().trimmed().isEmpty())
        return {};

    if (undo)
        undo->begin();
    publication->setVariable(name->text().trimmed(), value->text());
    if (undo) {
        undo->commit(QStringLiteral("Set Variable"));
        undo->breakMerge();
    }
    return name->text().trimmed();
}

QString crossReference(QWidget *parent, const Doc::Publication *publication, QString *link)
{
    if (!publication)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("crossReference"));
    dialog.setWindowTitle(QStringLiteral("Cross-reference"));
    dialog.resize(460, 380);
    auto *layout = new QVBoxLayout(&dialog);

    auto *targets = new QListWidget(&dialog);
    targets->setObjectName(QStringLiteral("crossRefTargets"));
    for (int page = 0; page < publication->pageCount(); ++page) {
        const Doc::Page &one = publication->page(page);
        auto *item = new QListWidgetItem(
            one.title.isEmpty() ? QStringLiteral("Page %1").arg(page + 1)
                                : QStringLiteral("Page %1 — %2").arg(page + 1).arg(one.title),
            targets);
        item->setData(Qt::UserRole, page);
    }
    targets->setCurrentRow(0);
    layout->addWidget(targets, 1);

    auto *form = new QFormLayout;
    auto *style = new QComboBox(&dialog);
    style->setObjectName(QStringLiteral("crossRefStyle"));
    style->addItem(QStringLiteral("on page 7"), QStringLiteral("on page %1"));
    style->addItem(QStringLiteral("page 7"), QStringLiteral("page %1"));
    style->addItem(QStringLiteral("see page 7"), QStringLiteral("see page %1"));
    style->addItem(QStringLiteral("7"), QStringLiteral("%1"));
    form->addRow(QStringLiteral("Reads"), style);
    layout->addLayout(form);
    layout->addWidget(new QLabel(
        QStringLiteral("The number follows the page's own numbering, so a reference into a "
                       "section that restarts at 1 says 1."),
        &dialog));

    okCancel(&dialog, layout);
    if (dialog.exec() != QDialog::Accepted || !targets->currentItem())
        return {};

    const int page = targets->currentItem()->data(Qt::UserRole).toInt();
    if (link)
        *link = QStringLiteral("#%1").arg(page + 1);
    return style->currentData().toString().arg(publication->pageNumberText(page));
}

void siblingNotInstalled(QWidget *parent, const QString &name)
{
    QMessageBox::information(parent, QStringLiteral("just a… %1").arg(name),
                             QStringLiteral("“just a… %1” is not installed yet.\n\nInstall "
                                            "it from the “just a… CREATORsuite” launcher, "
                                            "or run its own install.sh from the "
                                            "collection.")
                                 .arg(name));
}

bool problem(QWidget *parent, const QString &text)
{
    // Asked of the platform rather than of the environment, because by this
    // point main() may have selected offscreen itself for a windowless option
    // (app/src/main.cpp). "offscreen" and "minimal" are the two Qt platforms
    // that draw without any input: a dialog on either can be painted but can
    // never be answered.
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal")) {
        QTextStream(stderr) << text << '\n';
        return false;
    }
    // Named with the display name, not the bare one: an error dialog titled
    // "just a... PAGEdesigner" on this machine could have come from either of
    // the two applications of that name, which is the whole of JAN-474.
    QMessageBox::warning(parent, App::Build::plainName(), text);
    return true;
}

} // namespace AppDialogs

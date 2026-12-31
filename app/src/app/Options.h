#pragma once

#include "../colour/Cms.h"
#include "../doc/Publication.h"
#include "../doc/Units.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// The preferences — UI spec §14.26's Options dialog, §14.12's User Details, and
// everything else the application remembers between runs.
//
// One struct and two functions, not a settings class with a getter per key.
// The reason is the dialog: Options has eight pages of controls and a Cancel
// button, which means it has to be able to edit a *copy* of every preference
// and throw it away. A getter-per-key design cannot do that without a second
// copy of every key, and the second copy is where the two drift apart.
//
// Where they live is settled and is not ours to choose (docs/CARRY-OVER.md §4):
// the organisation is `justapagecreator` and the application `PAGEdesigner`,
// so this writes `$XDG_CONFIG_HOME/justapagecreator/PAGEdesigner.conf` — the
// file Jan already has. Renaming either would bring the application up
// factory-fresh with his preferences still on disk and no longer found.
namespace App {

/** The icon sizes §14.26's Appearance page offers, and the only ones the
 *  loader will accept. One list, because when the dialog's choices and the
 *  loader's validation were two separate literals a size added to one and not
 *  the other was silently rewritten back to the default on the next launch.
 *
 *  It stops at 24 and that is a constraint rather than a preference: `--btn` is
 *  28px, sized round a 20px icon with 8px of air, and an icon larger than the
 *  button it sits in is clipped. The control for a bigger *window* is the
 *  Accessibility page's interface scale, which moves the button and the text
 *  with the icon. `tst_theme`'s `theIconSizePreferenceReplacesTheToken` holds
 *  this list against `--btn`. */
inline const QList<int> kIconSizes = {16, 20, 24};

/** The range Options ▸ Saving offers for the Version History limit, and what
 *  a hand-edited value is clamped to. */
inline constexpr int kVersionsLimitMinMB = 50;
inline constexpr int kVersionsLimitMaxMB = 100000;

/** The twelve details §14.12 collects, in its three groups. A global detail
 *  is the machine's — "my own address" — and is substituted into a
 *  publication wherever `«Detail»` appears. The publication's own variables
 *  are in `Doc::Publication::variables()` and win over these. */
struct UserDetails
{
    /** Business: name, job title, company, address, telephone, email, web. */
    /** Home: name, address, telephone, email. */
    /** Calendars: whose birthdays and holidays a calendar shows. */
    QMap<QString, QString> fields;

    /** The field names, in the order the dialog shows them, grouped. */
    static QStringList groups();
    static QStringList fieldsIn(const QString &group);
    /** Every field name, in dialog order. */
    static QStringList allFields();

    QString value(const QString &field) const { return fields.value(field); }
    bool isEmpty() const;
};

/** Where new work starts from, and how it behaves — the whole of what is
 *  remembered. */
struct Preferences
{
    // --- General ---------------------------------------------------------
    /** The unit a new publication counts in. An open publication's own unit
     *  is the publication's and is not changed by this. */
    Units::Unit unit = Units::Unit::Millimetres;
    /** "Show this when PAGEdesigner opens" — the Startup Assistant's own
     *  checkbox, carried over from the Python app (docs/CARRY-OVER.md §1). */
    bool showStartupAssistant = true;
    /** Reopen what was open last time (parity A). */
    bool restoreLastSession = false;
    /** How many files Open Recent remembers. */
    int recentCount = 10;
    /** Offer the How To panel on the first run of a new version. */
    bool showHowTo = true;
    /** The folder the Startup Assistant's **My Templates** route shows: a
     *  folder of the user's own, holding bought PagePlus `.ppp` libraries or
     *  publications saved out of this application. Empty means never chosen,
     *  which the route says rather than showing an empty list.
     *
     *  Its settings key is `templatesFolder` — the name the Python
     *  PAGEdesigner wrote (`pagecreator.py:9923`), deliberately, because both
     *  applications share one `PAGEdesigner.conf` and a key read under the
     *  name it was written under needs no migration at the swap. It is the one
     *  line of the JAN-279 table that answers itself. */
    QString myTemplatesFolder;

    /** The command **Edit in PAINTcanvas** hands a picture to. Empty means
     *  the collection's own PAINTcanvas, which is what empty means in the
     *  Python app too.
     *
     *  Read and written as `imagePainterCmd`, the Python app's own key
     *  (`pagecreator.py:18129`, read `12478`) — *not* renamed, unlike the
     *  five keys `Migrate::fromPython()` carries across. Both applications
     *  are `QSettings("justapagecreator", "PAGEdesigner")` and so share one
     *  file, which means reading the same name **is** the migration: there is
     *  nothing to copy (docs/PYTHON-GAP-AUDIT.md §3.1, JAN-356). */
    QString pictureEditorCommand;

    // --- Saving ----------------------------------------------------------
    bool autosave = true;
    /** Minutes between autosaves. §14.26's "autosave interval". */
    int autosaveMinutes = 10;
    /** Keep a `.bak` of the previous save beside a saved publication. */
    bool keepBackup = false;
    /** File ▸ Version History (JAN-1096): every save also keeps a copy on
     *  this computer, under the data directory's `versions/`. */
    bool keepVersions = true;
    /** How big every publication's versions together may grow, in MB, before
     *  the oldest go. */
    int versionsLimitMB = 1024;

    // --- Layout ----------------------------------------------------------
    /** How close a dragged edge has to come before it snaps, in points. */
    double snapTolerance = 6.0;
    bool dynamicGuides = true;
    bool crosshairCursor = false;

    // --- Appearance ------------------------------------------------------
    /** "system", "light" or "dark". Anything else is read as "system". */
    QString theme = QStringLiteral("system");
    /** 16, 20, 24 or 32 — the Tools rail's and the toolbars' icon size.
     *
     *  This *is* the `--icon` metric: `main.cpp` puts it into `Tokens` before
     *  the first window, so the default has to be the spec's own value or
     *  launching would quietly shrink the window that JAN-461 sized up.
     *  `tst_app`'s `theIconSizeDefaultIsTheSpecsOwnIcon` holds the two
     *  together. */
    int iconSize = 20;
    bool showTooltips = true;
    bool showHintBar = true;
    /** Glass (JAN-1123): a see-through main window the desktop frosts. Off by
     *  default and off in the code until Stage 6 switches it on for Jan's
     *  computer at installation. `PAGEDESIGNER_GLASS=1`/`0` overrides it for
     *  one run without touching this (`app/src/app/Glass.h`). */
    bool glass = false;

    // --- Accessibility ---------------------------------------------------
    /** Multiplies every metric in the spec — §2 of docs/DESIGN-TOKENS.md is
     *  the table of what each scale does. Reaches the window through
     *  `Tokens::setScale`, which `main.cpp` calls before the stylesheet is
     *  built; a widget reads its metric when it is constructed, so a change
     *  here is a launch-time decision. */
    double uiScale = 1.0;
    /** Fatter on-canvas handles, for a shaky hand or a touchscreen. */
    bool largeHandles = false;
    bool highContrastSelection = false;

    // --- Colour management (§14.40) --------------------------------------
    /** What a *new* publication is given. An open one carries its own. */
    Ink::CmsSettings colour;

    // --- Updates ---------------------------------------------------------
    /** The repository Check for Updates asks. Empty takes the built-in
     *  default, which is this application's own repository — the mechanism
     *  carries over from the Python app, the source does not
     *  (docs/CARRY-OVER.md §1). */
    QString updateRepository;
    QString updateBranch;
    bool checkForUpdatesOnLaunch = true;
    /** The version the last check saw, so "Update Available" can be shown
     *  without going to the network again. */
    QString lastSeenVersion;

    // --- AI (JAN-994) ----------------------------------------------------
    /** Which service the menu bar's Create with AI asks: "anthropic",
     *  "openai" (any OpenAI-compatible endpoint) or "ollama". The key is not
     *  here and never is — it lives in the system keyring (App::AiKeys), so
     *  this file can be read, copied and attached to a bug report safely. */
    QString aiProvider = QStringLiteral("anthropic");
    /** The model name. Empty takes the provider's default. */
    QString aiModel;
    /** The endpoint, for the OpenAI-compatible and Ollama providers. Empty
     *  takes the provider's default. Ignored for Anthropic. */
    QString aiEndpoint;

    // --- New publication -------------------------------------------------
    /** The page setup File ▸ New starts from. Defaults to A4 portrait with
     *  15mm margins, which is what `Publication::createDefault()` gives. */
    Doc::PageSetup newPublication = Doc::PageSetup::a4Portrait();
    /** The user's own company colours — File ▸ Theme Colours… and the
     *  Startup Assistant's Theme Colours route (JAN-1018). Empty means none
     *  set. When set, every new publication starts in it: a blank one, and a
     *  design template or theme layout, whose Theme choice defaults to it. */
    Ink::Scheme companyScheme;

    // --- Details and variables -------------------------------------------
    UserDetails details;

    bool operator==(const Preferences &o) const;
    bool operator!=(const Preferences &o) const { return !(*this == o); }
};

/** Read the preferences from disk. Every key that is not there takes the
 *  struct's own default, so a fresh machine and a machine whose settings file
 *  has been hand-edited behave the same. */
Preferences loadPreferences();
/** Write them. Only what differs from the defaults is written, so the
 *  settings file stays readable and a default that changes in a later version
 *  reaches a user who never touched it. */
void savePreferences(const Preferences &preferences);

/** The process's current preferences, loaded on first use. The window reads
 *  this; the Options dialog edits a copy and hands it to `setPreferences()`. */
const Preferences &preferences();
/** Replace them, write them to disk, and tell everything that asked. */
void setPreferences(const Preferences &preferences);

/** Where the settings file is. §14.26 shows it, and so does the installer's
 *  `--where`, which is the JAN-78 fix: Jan's session sets
 *  `XDG_CONFIG_HOME=/home/jan/.config-ii`, so an installer that assumes
 *  `~/.config` installs an application that comes up factory-fresh. */
QString preferencesPath();

/** Substitute `«Field»` for each of @a publication's variables and then each
 *  global detail, in @a text. The publication wins, because a variable set in
 *  the job is set deliberately. Unknown fields are left alone rather than
 *  emptied: a leftover `«Client»` is a question, an empty space is a
 *  mystery. */
QString expandFields(const QString &text, const Doc::Publication *publication);

/** The date and time formats Insert ▸ Date and Time offers, as
 *  `QDateTime::toString()` patterns, in the order the dialog lists them. */
QStringList dateTimeFormats();

} // namespace App

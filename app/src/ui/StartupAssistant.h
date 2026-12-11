#pragma once

#include "../asset/Templates.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

namespace Doc {
class Publication;
}

/** The **Startup Assistant** — UI spec §14.1, `X9` p. 14, parity K's first
 *  line, and docs/CARRY-OVER.md §1's "Welcome / Startup Assistant with
 *  *Show this when PAGEdesigner opens*", which Jan built himself and which is
 *  the first thing he sees.
 *
 *  Six routes, X9's five in X9's order and the Python application's sixth:
 *
 *  - **Open** — the recent history, and a Browse for anything else.
 *  - **New Publication** — a page setup before the publication rather than
 *    after it, which is the half of parity C's first line that was still owed.
 *  - **Templates** — the design templates by family and kind, the theme
 *    layouts, the user's own saved templates, and **Jan's 698 PagePlus X8
 *    Premium templates** with Serif's own preview JPEG for each, when the
 *    archive is on the machine. Everything on this route the application
 *    found for itself.
 *  - **My Templates** — a folder the user points somewhere himself, which is
 *    the one thing the route above cannot be. The Python PAGEdesigner has it
 *    (`pagecreator.py:9830`) and Jan asked for it back on JAN-285: a bought
 *    PagePlus library, or publications saved out of this application, kept
 *    wherever he keeps them.
 *  - **Learn** — the How To topics and the two guides.
 *  - **News** — what this version brought.
 *
 *  And a **keyword search** box that filters across all of it: publication
 *  names, page sizes and template names, which is what parity K asks for by
 *  name.
 *
 *  It is a dialog rather than a mode because that is what it is in X9 and
 *  because the window behind it is a real window with a real publication in
 *  it: cancelling leaves you there rather than nowhere.
 */
class StartupAssistant : public QDialog
{
    Q_OBJECT

public:
    /** What the user chose. */
    struct Choice
    {
        enum class Kind {
            Nothing,
            /** Open `path`. */
            OpenFile,
            /** A new publication from `setup`. */
            NewPublication,
            /** A new publication from design template `templateId`, in
             *  `themeId` when one was picked. */
            Template,
            /** Several layouts of `themeId` as several pages. */
            Theme,
            /** Import PagePlus template `pagePlusKey` — a `.ppp`, so it goes
             *  through the read-only import path and lands on a new unsaved
             *  publication. */
            PagePlusTemplate,
            /** Start from the template file at `path`, out of the user's own
             *  My Templates folder. A `.ppp` is imported and a `.pagc` is read
             *  as a publication, and either way what the window ends up with
             *  is new and unsaved: a template is a starting point, and the
             *  first Ctrl+S must ask where rather than write over it. */
            TemplateFile,
        };
        Kind kind = Kind::Nothing;
        QString path;
        Doc::PageSetup setup = Doc::PageSetup::a4Portrait();
        QString templateId;
        QStringList templateIds;
        QString themeId;
        QString pagePlusKey;
    };

    explicit StartupAssistant(QWidget *parent, const QStringList &recentFiles);

    Choice choice() const { return m_choice; }

    /** "Show this when PAGEdesigner opens" — read after the dialog closes,
     *  whichever way it closed, because unticking it and then pressing Escape
     *  still means "do not show me this again". */
    bool showOnLaunch() const;

    /** Which route is showing. The routes are named rather than numbered so a
     *  test and the Help menu can ask for one. */
    void showRoute(const QString &route);
    QString route() const;
    static QStringList routes();

    /** Type into the search box — for the test, and for Help ▸ Welcome Screen
     *  opening on something. */
    void search(const QString &query);
    /** How many rows the search found. */
    int searchResultCount() const;

    /** The template tree's row count on the Templates route, after whatever
     *  filtering is in force. For the test. */
    int templateCount() const;
    /** How many PagePlus templates the tree is offering. 0 when the archive
     *  is not on this machine, which is the behaviour the clean-room rules
     *  require. */
    int pagePlusCount() const;

    /** How many templates the My Templates route is offering out of the
     *  user's own folder. For the test. */
    int myTemplateCount() const;
    /** What the My Templates route is saying: `Unset`, `Missing`, `Empty` or
     *  `Ready`. Each of the first three is a sentence on screen rather than an
     *  empty list or a hidden route, which is the whole point of the route.
     *  For the test. */
    Asset::FolderState myTemplatesState() const;
    /** Point the route at @a folder, remember it, and rebuild the list — the
     *  "Choose folder…" button's own path, without the file dialog, for the
     *  test. An empty @a folder is how "never chosen" is reached. */
    void setMyTemplatesFolder(const QString &folder);

Q_SIGNALS:
    /** The Learn route's two guide buttons. A guide is something to read
     *  beside the application rather than a publication to open in it, so it
     *  does not close the dialog. */
    void guideRequested(const QString &path);

private:
    QWidget *buildOpen(const QStringList &recentFiles);
    QWidget *buildNew();
    QWidget *buildTemplates();
    QWidget *buildMyTemplates();
    QWidget *buildLearn();
    QWidget *buildNews();

    void fillTemplateTree();
    void showTemplatePreview();
    void fillMyTemplates();
    void showMyTemplatePreview();
    void chooseMyTemplatesFolder();
    void runSearch();
    void accept(const Choice &choice);

    Choice m_choice;

    QLineEdit *m_search = nullptr;
    QListWidget *m_routes = nullptr;
    QStackedWidget *m_stack = nullptr;
    QListWidget *m_results = nullptr;
    QWidget *m_resultsPage = nullptr;

    // Open
    QListWidget *m_recent = nullptr;

    // New
    QComboBox *m_type = nullptr;
    QComboBox *m_stock = nullptr;
    QComboBox *m_orientation = nullptr;
    QLabel *m_newSummary = nullptr;

    // Templates
    QTreeWidget *m_templates = nullptr;
    QComboBox *m_theme = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_templateCaption = nullptr;
    QPushButton *m_useTemplate = nullptr;
    int m_pagePlusCount = 0;

    // My Templates
    QString m_myFolder;
    QLabel *m_myFolderPath = nullptr;
    QPushButton *m_myRefresh = nullptr;
    QStackedWidget *m_myStack = nullptr;
    QLabel *m_myMessage = nullptr;
    QTreeWidget *m_myTemplates = nullptr;
    QLabel *m_myPreview = nullptr;
    QLabel *m_myCaption = nullptr;
    QPushButton *m_useMyTemplate = nullptr;
    QVector<Asset::FolderTemplate> m_mine;

    // Learn
    QTreeWidget *m_topics = nullptr;
    QLabel *m_topicSteps = nullptr;

    QCheckBox *m_showOnLaunch = nullptr;
};

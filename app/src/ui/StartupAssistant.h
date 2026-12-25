#pragma once

#include "../asset/Templates.h"

#include <QDialog>
#include <QPixmap>
#include <QRect>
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
class ThemeColoursEditor;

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
 *
 *  **It is shown inside the window, not as a desktop window** —
 *  `MainWindow::showStartupAssistant()` hands it to the same `FloatingPanel`
 *  host the Studio's tear-off uses. §14.1 called it full-window and that line
 *  is amended for the same reason `StudioDock.h` amends §12.1's: on Wayland a
 *  client cannot position its own toplevels, so a dialog left to the
 *  compositor is parked centred over the parent on every cold start and
 *  `move()` is accepted and dropped. Jan's complaint and JAN-361's tear-off
 *  are one cause (JAN-452). Where it goes instead is
 *  `placeCentred()`, and where he puts it is remembered in
 *  `App::Session::assistantPlace()`.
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
            /** Import a Canva export, through `File ▸ Import ▸ From Canva…`'s
             *  own path. `path` is not set and must not be: the window asks
             *  which file, so there stays one Canva filter and one PDF reroute
             *  rather than a second pair here that would drift (JAN-896). */
            ImportFromCanva,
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

    /** Where a welcome surface goes when nobody has put it anywhere yet: the
     *  **centre** of @a host.
     *
     *  @a host is the size of the widget it sits in — the canvas area. @a want
     *  is the size it would like, @a least the size below which it stops being
     *  usable; the result is @a want expanded to @a least and then trimmed to
     *  the room there is, so the returned rectangle is one the layout can
     *  actually produce rather than one it will overflow.
     *
     *  **This used to place it clear of the page and that was deliberate**
     *  (JAN-452, `placeClearOfPage()`): Jan had said *"the welcome dialog opens
     *  centred over the page on every cold start"*, so the four strips around
     *  the page were measured and the roomiest one won. JAN-509 is him looking
     *  at the result — *"I noticed the welcome popup isnt centred any more.
     *  Don't like it. Put it back in the centre."* — so the later instruction
     *  wins and the strip arithmetic is gone rather than left behind unused.
     *
     *  The half of JAN-452 that was a real bug stays, and it is the half that
     *  makes this promise keepable: the Assistant is a `FloatingPanel` child of
     *  the canvas area and not a toplevel, so this rectangle is Qt's arithmetic
     *  inside a widget. The old dead-centre placement Jan disliked was the
     *  *compositor's*, granted to a transient and not ours to refuse — which is
     *  why asking for centre and being given centre are only now the same
     *  thing. */
    static QRect placeCentred(const QSize &host, const QSize &want, const QSize &least);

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

protected:
    /** The wordmark is re-scaled here rather than fixed at the width the
     *  constructor happened to resize to. A surface in the window is resized
     *  by its own title-bar edges, and a banner that keeps its launch width
     *  holds the whole Assistant open at that width — which would stop him
     *  making it narrow and stop placeCentred() centring what he then has. */
    void resizeEvent(QResizeEvent *event) override;

private:
    /** Scale the wordmark to the content width available now. */
    void layOutBanner();

    QWidget *buildOpen(const QStringList &recentFiles);
    QWidget *buildNew();
    QWidget *buildTemplates();
    QWidget *buildMyTemplates();
    QWidget *buildThemeColours();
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

    QLabel *m_banner = nullptr;
    QPixmap m_bannerArt;
    int m_bannerMargin = 0;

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

    ThemeColoursEditor *m_themeColours = nullptr;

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

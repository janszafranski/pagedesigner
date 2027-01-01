#pragma once

#include "../asset/Assets.h"
#include "../asset/Gallery.h"
#include "../asset/HowTo.h"
#include "../asset/Online.h"

#include <QFrame>
#include <QTextBrowser>
#include <QPointer>

class ElidingLabel;
class QCheckBox;
class QComboBox;
class QDialog;
class QLabel;
class QLineEdit;
class QListWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace Doc {
class Publication;
class UndoStack;
}

/** The **Assets** panel — the Asset Browser (`X9` p. 36, UI spec §11.3).
 *
 *  The seven categories, a grid of 72px cells, a search box across packs and
 *  names, a pack filter with Browse to add a pack, a cell size and the buttons
 *  the specification lists. What is in it comes from `Asset::items()`; this is only a way of
 *  looking at it.
 */
class AssetsPanel : public QWidget
{
    Q_OBJECT

public:
    explicit AssetsPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    /** The objects a Styles asset would be applied to — the canvas's
     *  selection, handed over by the window because a panel should not reach
     *  into it. */
    void setSelection(const QStringList &ids);

    /** Choose a category, as the tree does. For the test and for Insert ▸
     *  Asset, which opens on the category the asset is in. */
    void showCategory(Asset::Category category);
    Asset::Category category() const { return m_category; }
    /** How many cells the grid is showing — the test reads it. */
    int shownCount() const;
    /** How long typing waits before the grid is rebuilt (JAN-541). The test
     *  reads it so it does not have to hard-code the same number. */
    static int searchDelayMs();
    /** The item under the cursor, or a null one. */
    Asset::Item currentItem() const;
    /** Put the current item on the page. Returns the ids it made, or the ids
     *  it styled. Public because Insert ▸ Asset is the same operation from a
     *  menu. */
    QStringList insertCurrent();
    /** Put the asset @a key on the page centred on @a centre, in page
     *  points — what a cell dragged onto the canvas does (JAN-1159). */
    QStringList insertAt(const QString &key, const QPointF &centre);
    /** Browse: choose Serif packs on disk and offer them in the browser from
     *  now on (`Asset::Packs::add()`). Shows the first new asset's category
     *  and pack, and returns the keys of the assets that arrived. */
    QStringList browse();

    /** Whether the tree is on Online (JAN-1097), where the grid is what
     *  Openverse or Iconify sent back rather than the library on disk. */
    bool isOnline() const { return m_online; }
    /** Choose Online, as the tree does. */
    void showOnline();
    /** Photos or Icons, as the Source drop-down does. */
    void setOnlineSource(Asset::Online::Source source);
    /** The online result under the cursor, or a null one. */
    Asset::Online::Result currentResult() const;
    /** What the grid's online cells are, in order — for the test. */
    const QVector<Asset::Online::Result> &onlineResults() const { return m_results; }
    /** The caption under the grid, for the test. */
    QString caption() const;

public Q_SLOTS:
    void refresh();
    /** Send the search box to the online source. Enter does this; typing
     *  does not, because Openverse allows ten a day. */
    void searchOnline();

protected:
    /** Both are the grid being given a different number of cells to show, and
     *  the ones now in view are the ones to draw. A panel in a dock tab is
     *  laid out after it is built and shown after that again, so neither of
     *  these has happened yet when the constructor fills the grid. */
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

Q_SIGNALS:
    /** Something was inserted: the window selects it, and an unpinned overlay
     *  closes. */
    void inserted(const QStringList &objectIds);
    /** Add to My Designs / Add to This Publication, which need the selection
     *  and the publication and so are the window's to perform. */
    void addToMyDesignsRequested();
    void addToPublicationRequested();
    /** Why an Insert did nothing, for the hint bar — never silent (JAN-1159). */
    void hint(const QString &text);
    /** AI Image — the Python app's second way into the picture generator
     *  (docs/CARRY-OVER.md §1), and the window's to perform for the same
     *  reason: it puts a picture in the publication. */
    void aiImageRequested();

private:
    void fillPacks();
    void fillGrid();
    /** Draw the thumbnails of the cells that are in view and have not been
     *  drawn yet. Called when the grid is filled, scrolled or resized —
     *  listing a cell is cheap and decoding its picture is not (JAN-541). */
    void drawCells();
    /** The library item @a key names, or this publication's own design where
     *  it names one of those. */
    Asset::Item itemFor(const QString &key) const;
    /** One of a brand kit's fonts, which a click applies (JAN-1086). */
    static bool isBrandFont(const Asset::Item &item);
    /** Switch the panel between the library and Online. */
    void setOnline(bool online);
    QStringList insertOnline();
    void showResultCaption();

    QTreeWidget *m_tree = nullptr;
    QListWidget *m_grid = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_pack = nullptr;
    QComboBox *m_cellSize = nullptr;
    QToolButton *m_insert = nullptr;
    QLabel *m_caption = nullptr;
    QToolButton *m_browse = nullptr;
    /** Online's two: where to search, and whether to leave out the works a
     *  business could not use. */
    QComboBox *m_onlineSource = nullptr;
    QCheckBox *m_commercial = nullptr;
    QWidget *m_onlineBar = nullptr;
    bool m_online = false;
    QVector<Asset::Online::Result> m_results;
    /** Bumped every time the grid is refilled, so a thumbnail that arrives
     *  after its cell has gone is dropped. */
    int m_generation = 0;
    /** Restarted by every keystroke, so a word typed at speed rebuilds the
     *  grid once instead of once per character. */
    QTimer *m_searchDelay = nullptr;
    /** True while `fillGrid()` is listing cells, when the scroll range is
     *  moving under it and `drawCells()` would run per cell added. */
    bool m_filling = false;

    Asset::Category m_category = Asset::Category::Graphics;
    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QStringList m_selection;
};

/** The **Gallery** panel — ready-made logos, flashes and picture frames, and
 *  the user's own designs (UI spec §11.3). */
class GalleryPanel : public QWidget
{
    Q_OBJECT

public:
    explicit GalleryPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void showCategory(Asset::GalleryCategory category);
    Asset::GalleryCategory category() const { return m_category; }
    int shownCount() const;
    Asset::GalleryItem currentItem() const;
    QStringList insertCurrent();
    /** Put the gallery item @a key on the page centred on @a centre, in page
     *  points — what a cell dragged onto the canvas does (JAN-1159). */
    QStringList insertAt(const QString &key, const QPointF &centre);

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    void inserted(const QStringList &objectIds);
    /** Why an Insert did nothing, for the hint bar — never silent (JAN-1159). */
    void hint(const QString &text);
    /** Add Your Own, which takes the selection and so is the window's. */
    void addYourOwnRequested();

private:
    void fillGrid();

    QTreeWidget *m_tree = nullptr;
    QListWidget *m_grid = nullptr;
    QLineEdit *m_search = nullptr;
    QToolButton *m_insert = nullptr;
    QToolButton *m_delete = nullptr;

    Asset::GalleryCategory m_category = Asset::GalleryCategory::Logos;
    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
};

/** The **Templates** panel — every template, in the Studio (JAN-1018).
 *
 *  Jan, 25 December 2026: *"add 'templates' to the right tab so the user can
 *  still access them without using the welcome popup (for example if the
 *  closed it or disabled it)"*. So it is the Startup Assistant's Templates
 *  route in a panel: the same one list (`TemplateList::fill`), the same Theme
 *  choice with the company colours first, and the same Start button, which
 *  goes through `MainWindow::startFrom()` exactly as the Assistant's does.
 *
 *  It is a tab of group 4, the Library down the left edge, and not of the
 *  right-hand Document group his words point at: measured on his 3440 × 1440
 *  screen, a fourth tab there left all three right-hand groups shorter than
 *  their edge tabs, so every right-hand strip would have scrolled (UI-SPEC
 *  §11.3 has the numbers).
 *
 *  The tree is filled the first time the panel is shown, not when the window
 *  is built: with Jan's archive it is 720 rows, and most windows never open
 *  this tab. */
class TemplatesPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TemplatesPanel(QWidget *parent = nullptr);

    /** The leaves in the list, filling it first if it has not been. */
    int templateCount();
    /** The id of the template the list has selected, or empty. */
    QString currentId() const;
    /** The Theme the panel would start it in. */
    QString themeId() const;

public Q_SLOTS:
    /** Fill the list and the Theme choice again — after Save as Template,
     *  or after the company colours change. */
    void refresh();
    /** Start from the selected template. */
    void startCurrent();

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

Q_SIGNALS:
    void startRequested(const QString &templateId, const QString &themeId);
    void themeColoursRequested();

private:
    void fill();
    void showCurrent();

    QTreeWidget *m_tree = nullptr;
    QLabel *m_preview = nullptr;
    ElidingLabel *m_caption = nullptr;
    QComboBox *m_theme = nullptr;
    QToolButton *m_start = nullptr;
    bool m_filled = false;
};

/** The **How To** panel — the task-oriented help feed (UI spec §11.3).
 *
 *  A topic is a job, its steps, and — where there is one — the command that
 *  does it. "Do It" triggers that command, which is what makes the panel worth
 *  having over a page of the manual. */
class HowToPanel : public QWidget
{
    Q_OBJECT

public:
    explicit HowToPanel(QWidget *parent = nullptr);

    /** Which topics' Do It buttons can actually run: the window hands over the
     *  action ids it has wired, so a topic whose command this phase has not
     *  built says so rather than doing nothing. */
    void setLiveActions(const QStringList &ids);
    void showTopic(const QString &id);
    /** Turn to @a place because the person clicked the part of the window it
     *  is about (JAN-1003 e) — unless Follow is off, the place is unknown, or
     *  they are using this panel right now. Never takes the focus and never
     *  raises the tab. True if it turned. */
    bool follow(const Asset::HowToPlace &place);
    bool follows() const;
    /** QSettings key Follow is kept under; on unless switched off. */
    static constexpr const char *kFollowKey = "howToFollows";
    Asset::HowToTopic currentTopic() const;
    /** The steps as the panel shows them — numbered, pictures and all — for
     *  the test. */
    QString shownSteps() const;
    int shownCount() const;
    /** The keys of the pictures the current topic is showing, in order. */
    QStringList shownShots() const;
    /** What clicking a picture does: the picture at full size, in a window of
     *  its own over this one. Returns it, for the test. */
    QDialog *enlargeShot(const QString &key);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

Q_SIGNALS:
    /** Do It: the window triggers this action, or says @a prompt in the hint
     *  bar when it cannot run yet. */
    void runRequested(const QString &actionId, const QString &prompt);
    void openUserGuideRequested();

private:
    void fillTree();
    void showCurrent();

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_search = nullptr;
    /** A browser rather than a label since the pictures (JAN-998): it
     *  scrolls when a topic is taller than the panel, and a click on a
     *  picture comes back as a link. */
    QTextBrowser *m_steps = nullptr;
    QString m_html;
    QStringList m_shots;
    int m_shownWidth = 0;
    QToolButton *m_doIt = nullptr;
    QToolButton *m_follow = nullptr;
    QStringList m_live;
    QString m_current;
};

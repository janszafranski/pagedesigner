#pragma once

#include "../asset/Assets.h"
#include "../asset/Gallery.h"
#include "../asset/HowTo.h"

#include <QFrame>
#include <QPointer>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace Doc {
class Publication;
class UndoStack;
}

/** The chrome §16.7 specifies: a browser that opens **over** the canvas rather
 *  than in the Studio dock, and can be pinned.
 *
 *  Three browsers each wanting 320–420px cannot live in a 272px dock without
 *  making the dock too wide for the canvas, which is the decision §16.7
 *  records and the one GRAPHICartist made for its Images panel. So this is a
 *  frameless panel laid over the canvas area, anchored to its right edge, with
 *  a title, a pin toggle and a close button.
 *
 *  **Pinned is about what happens after you use it.** Unpinned, the panel
 *  closes when you insert something — which is right, because you asked for
 *  one logo and then want the page back. Pinned, it stays, which is right when
 *  you are placing twenty. That is what the pin means in PagePlus and it is
 *  the only behaviour worth having.
 */
class RailOverlay : public QFrame
{
    Q_OBJECT

public:
    /** @a over is the widget the overlay covers — the canvas area. @a name is
     *  the panel's name in UI spec §11.3, which is also where its width comes
     *  from. */
    RailOverlay(QWidget *over, const QString &name, QWidget *content);

    bool isPinned() const;
    void setPinned(bool pinned);
    QWidget *content() const { return m_content; }
    QString name() const { return m_name; }

    /** Show it, laid over the right-hand edge of what it covers. */
    void reveal();
    /** What an insertion calls: closes unless pinned. */
    void usedOnce();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void layOut();

    QString m_name;
    QWidget *m_over = nullptr;
    QWidget *m_content = nullptr;
    QToolButton *m_pin = nullptr;
};

/** The **Assets** panel — the Asset Browser (`X9` p. 36, UI spec §11.3).
 *
 *  The seven categories, a grid of 72px cells, a search box across packs and
 *  names, a pack filter, a cell size and the five buttons the specification
 *  lists. What is in it comes from `Asset::items()`; this is only a way of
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
    /** The item under the cursor, or a null one. */
    Asset::Item currentItem() const;
    /** Put the current item on the page. Returns the ids it made, or the ids
     *  it styled. Public because Insert ▸ Asset is the same operation from a
     *  menu. */
    QStringList insertCurrent();

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    /** Something was inserted: the window selects it, and an unpinned overlay
     *  closes. */
    void inserted(const QStringList &objectIds);
    /** Add to My Designs / Add to This Publication, which need the selection
     *  and the publication and so are the window's to perform. */
    void addToMyDesignsRequested();
    void addToPublicationRequested();
    /** AI Image — the Python app's second way into the picture generator
     *  (docs/CARRY-OVER.md §1), and the window's to perform for the same
     *  reason: it puts a picture in the publication. */
    void aiImageRequested();

private:
    void fillPacks();
    void fillGrid();

    QTreeWidget *m_tree = nullptr;
    QListWidget *m_grid = nullptr;
    QLineEdit *m_search = nullptr;
    QComboBox *m_pack = nullptr;
    QComboBox *m_cellSize = nullptr;
    QToolButton *m_insert = nullptr;
    QLabel *m_caption = nullptr;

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

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    void inserted(const QStringList &objectIds);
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
    Asset::HowToTopic currentTopic() const;
    /** The steps as the panel shows them — numbered — for the test. */
    QString shownSteps() const;
    int shownCount() const;

Q_SIGNALS:
    /** Do It: the window triggers this action. */
    void runRequested(const QString &actionId);
    void openUserGuideRequested();

private:
    void fillTree();
    void showCurrent();

    QTreeWidget *m_tree = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_steps = nullptr;
    QToolButton *m_doIt = nullptr;
    QStringList m_live;
    QString m_current;
};

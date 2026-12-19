#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <functional>

class QComboBox;
class QListWidget;
class QToolButton;

namespace Doc {
class UndoStack;
}

/** The Pages panel — UI spec §11.3, "Pages — group 1, 212px".
 *
 *  Two strips, masters above and pages below, and the buttons that act on
 *  whichever is current. Dragging a page reorders it; shift-clicking selects a
 *  range so Assign Master applies to all of them in one operation, which is
 *  X9's bulk master assignment (`X9` p. 10).
 */
class PagesPanel : public QWidget
{
    Q_OBJECT

public:
    explicit PagesPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);

    /** The pages the user has selected in the strip, as indices. */
    QVector<int> selectedPages() const;
    /** The master the strip has selected, or the current page's. */
    QString selectedMaster() const;

Q_SIGNALS:
    /** The user asked for a window this panel does not own. */
    void publicationSetupRequested();
    void pageManagerRequested();
    /** Page Properties for the current page — the panel's context item and its
     *  double-click both ask for it. */
    void pagePropertiesRequested();
    /** A master was chosen for editing — the canvas follows. */
    void masterEditRequested(const QString &masterId);

private:
    void build();
    void refresh();
    /** Run @a body with the panel's own signals suppressed, then rebuild once
     *  the event loop is back in charge. Rebuilding a strip from inside one of
     *  its own signals deletes the row Qt is still working on. */
    void applyThenRefresh(const std::function<void()> &body);
    /** Redraw the thumbnails. @a only, when it is not -1, is the one page to
     *  redraw — typing in a frame changes one page, and redrawing a hundred
     *  thumbnails per keystroke is not a panel, it is a stall. */
    void refreshThumbnails(int only = -1);
    QSize thumbnailSize() const;
    /** The page's row label: its number, and its master's letter badged after
     *  it. */
    QString pageLabel(int index) const;
    /** The page's row tooltip, which is where its *name* is shown — the label
     *  has no room for it and the strip is 212px wide. */
    QString pageTooltip(int index) const;

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;

    /** The page ids the strip was last built from, so a refresh that changes
     *  nothing structural does not rebuild it. */
    QStringList m_pageIds;

    QListWidget *m_masters = nullptr;
    QListWidget *m_pages = nullptr;
    // §11.3's right-click menu, built here rather than by Qt so it can be told
    // to show its item's hover hint (JAN-770).
    QMenu *m_pagesMenu = nullptr;
    QComboBox *m_assign = nullptr;
    QComboBox *m_thumbnailSize = nullptr;
    /** True while refresh() is rewriting the strips, so the signals it
     *  provokes are not mistaken for the user clicking. */
    bool m_refreshing = false;
};

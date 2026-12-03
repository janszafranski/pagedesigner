#pragma once

#include "../doc/Publication.h"

#include <QPointer>
#include <QWidget>

class CanvasView;
class QLabel;
class QLineEdit;
class QListWidget;
class QToolButton;

namespace Doc {
class UndoStack;
}

/** The Images panel — UI spec §11.3, "Images — bottom dock".
 *
 *  Every picture in the publication as a grid of thumbnails, with a filter, a
 *  Show segment over All / Linked / Embedded, and the five operations the
 *  specification lists: Go to Picture, Relink, Embed, Extract and Report.
 *
 *  This is where parity G's "embed or link a placed picture; relink, update
 *  and the embedded/linked report" is answered. The Resource Manager dialog
 *  (§14.20) is `P9` and is a *second* view of the same thing — fonts as well
 *  as pictures — so the model behind both is Publication::pictureReport() and
 *  this panel is only a way of looking at it.
 *
 *  A missing linked picture is marked in `--danger` and an out-of-date one in
 *  `--warn`, which is the whole reason a person opens this panel: it is the
 *  list of things that will go wrong at the printer.
 */
class ImagesPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ImagesPanel(QWidget *parent = nullptr);

    void setPublication(Doc::Publication *publication, Doc::UndoStack *undo);
    void setCanvas(CanvasView *canvas) { m_canvas = canvas; }

    /** The report as text — what the Report button shows and what the test
     *  reads. Public because it is the parity line's deliverable and not a
     *  detail of the panel. */
    QString report() const;
    /** How many rows the grid is showing, for the test. */
    int shownCount() const;

public Q_SLOTS:
    void refresh();

Q_SIGNALS:
    /** Go to Picture: the window turns to the page and selects the object. */
    void goToObject(const QString &objectId, int page);
    /** Re-read the linked pictures whose files have changed. Offered from the
     *  report, because that is where a person finds out they have. */
    void updateRequested();

private:
    void build();
    /** The object id of the current cell, or empty. */
    QString currentObjectId() const;
    /** The use the current cell names, or a default-constructed one. */
    Doc::Publication::PictureUse currentUse() const;
    void relinkCurrent();
    void embedCurrent();
    void extractCurrent();

    QPointer<Doc::Publication> m_publication;
    QPointer<Doc::UndoStack> m_undo;
    QPointer<CanvasView> m_canvas;

    QListWidget *m_grid = nullptr;
    QLineEdit *m_filter = nullptr;
    QToolButton *m_showAll = nullptr;
    QToolButton *m_showLinked = nullptr;
    QToolButton *m_showEmbedded = nullptr;
    QLabel *m_summary = nullptr;
    QVector<Doc::Publication::PictureUse> m_uses;
    bool m_refreshing = false;
};

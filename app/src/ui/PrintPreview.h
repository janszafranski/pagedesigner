#pragma once

#include "../out/PrintJob.h"

#include <QHash>
#include <QImage>
#include <QWidget>

#include <memory>

class QAction;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QScrollArea;
class QSpinBox;
class QToolBar;

/** The paper, drawn. Defined in PrintPreview.cpp — nothing outside it needs
 *  the type, and only the preview owns one. */
class SheetView;

namespace Doc {
class Publication;
}

// §14.27 Print/PDF Preview — a mode, not a dialog (`X9` p. 115).
//
// It replaces the canvas, hides the frames, the guides and the rulers, and
// puts its own toolbars above the sheet. The specification is explicit that
// this is a different window layout rather than a window on top of the usual
// one, and that is why it is a widget the window swaps in rather than a
// QDialog.
//
// **The preview is the print job.** It does not simulate printing; it calls
// `Out::sheets()` for the list and `Out::paintSheet()` for the ink, which are
// the same two functions the printer and the PDF writer call. A preview that
// drew the page its own way would be a preview that could be wrong, which is
// the only way a preview can fail.
//
// §14.27's one structural consequence: the Imposition toolbar's contents
// change with the imposition mode, which makes it a context toolbar by
// another name and is the one place in the application where a second one
// exists.
class PrintPreview : public QWidget
{
    Q_OBJECT

public:
    explicit PrintPreview(QWidget *parent = nullptr);

    /** Show @a publication under @a job. The preview keeps a pointer to the
     *  publication and does not own it. */
    void setPublication(Doc::Publication *publication, const Out::Job &job);
    /** The job as the toolbars currently have it. */
    Out::Job job() const { return m_job; }

    int sheetCount() const { return m_sheets.size(); }
    int currentSheet() const { return m_current; }
    void setCurrentSheet(int index);
    /** The caption under the sheet — what the test reads. */
    QString caption() const;

    /** The sheet, rendered, at @a width pixels across. For the thumbnails and
     *  for a test that wants to look at the ink. */
    QImage renderSheet(int index, int width) const;

    /** The toolbars §14.27 lists, by the id the specification gives them, so
     *  a test can find one without knowing the order they were built in. */
    QToolBar *toolBar(const QString &id) const;

Q_SIGNALS:
    /** Close Preview. */
    void closed();
    /** Print, with the job as the toolbars left it. */
    void printRequested(const Out::Job &job);
    /** Publish PDF, likewise. */
    void publishRequested(const Out::Job &job);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void buildToolBars();
    void rebuildSheets();
    void refreshImpositionBar();
    void refreshThumbnails();
    void updateCaption();
    /** The whole Imposition toolbar read into the job: the chosen setup, the
     *  sheet it imposes onto, and whichever options that setup uses. */
    void readImpositionBar();
    /** The chosen setup's own options, written into the option controls — the
     *  grid a card ganged onto this sheet comes out as, the gutter a label
     *  sheet has, a poster's overlap. What a person then types over. */
    void showImpositionDefaults();
    /** The preset the toolbar is showing. */
    Doc::Impose::Preset currentPreset() const;
    /** The sheet the toolbar names, or the publication's own when it names
     *  none. Empty when neither has one. */
    QSizeF impositionSheet() const;

    Doc::Publication *m_publication = nullptr;
    /** The publication actually shown: the one above, or the merge of it.
     *  `Out::printable()` does the merge once and everything downstream sees
     *  an ordinary publication with more pages in it — so the preview shows
     *  what will be printed rather than the template it was made from. */
    std::unique_ptr<Doc::Publication> m_merged;
    const Doc::Publication *m_shown = nullptr;
    Out::Job m_job;
    QVector<Out::Sheet> m_sheets;
    int m_current = 0;
    double m_zoom = 0; //!< 0 is fit

    QHash<QString, QToolBar *> m_bars;
    SheetView *m_view = nullptr;
    QScrollArea *m_scroll = nullptr;
    QListWidget *m_thumbnails = nullptr;
    QLabel *m_caption = nullptr;
    QSpinBox *m_sheetNumber = nullptr;
    QComboBox *m_impositionMode = nullptr;
    QComboBox *m_sheet = nullptr;
    QSpinBox *m_across = nullptr;
    QSpinBox *m_down = nullptr;
    QDoubleSpinBox *m_gapX = nullptr;
    QDoubleSpinBox *m_gapY = nullptr;
    QSpinBox *m_skip = nullptr;
    QDoubleSpinBox *m_overlap = nullptr;
    QAction *m_acrossAction = nullptr;
    QAction *m_downAction = nullptr;
    QAction *m_gapXAction = nullptr;
    QAction *m_gapYAction = nullptr;
    QAction *m_skipAction = nullptr;
    QAction *m_overlapAction = nullptr;
    QComboBox *m_colour = nullptr;
    QComboBox *m_plate = nullptr;
    QSpinBox *m_record = nullptr;
    QComboBox *m_printer = nullptr;
    bool m_updating = false;
};

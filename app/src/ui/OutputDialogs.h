#pragma once

#include "../out/Canva.h"
#include "../out/Collect.h"
#include "../out/Epub.h"
#include "../out/Eps.h"
#include "../out/PdfExport.h"
#include "../out/PictureExport.h"
#include "../out/Preflight.h"
#include "../out/PrintJob.h"

#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>

class QTreeWidget;
class QLabel;
class QComboBox;

namespace Doc {
class Publication;
}

// The windows parity section J puts in front of the user: §14.21 Preflight,
// §14.22 Print, §14.23 Publish PDF, and the five export forms around them.
//
// Every one of them is a form over the models in `app/src/out/` and nothing
// else. None of them works anything out: the page count, the sheet count,
// the paper size, the pixel size and the list of plates are all read from
// `Out::sheets()`, `Out::Job` and `Out::PictureRequest`, so what the dialog
// says and what the file turns out to be cannot disagree.
namespace OutputDialogs {

/** §14.21 Preflight Check.
 *
 *  A class rather than a function because it is the one window here that is
 *  **not** modal: parity J's requirement is that every issue is clickable
 *  through to the object, and a modal dialog cannot let you fix one and look
 *  at the next. So it stays open beside the page, emits `goToObject()` when a
 *  row is activated, and re-runs itself on demand. */
class PreflightDialog : public QDialog
{
    Q_OBJECT

public:
    PreflightDialog(QWidget *parent, Doc::Publication *publication);

    /** Run the checks again and refill the tree — what the Check Again button
     *  does, and what the window calls after the publication changes. */
    void refresh();
    /** The report as it stands, for a test and for the status line. */
    const Out::Report &report() const { return m_report; }
    /** The tree, so a test can activate a row the way a user does. */
    QTreeWidget *tree() const { return m_tree; }

Q_SIGNALS:
    /** Turn to @a page and select @a objectId. `page` is −1 for an issue on a
     *  master or on the publication as a whole, where there is nothing to
     *  turn to. */
    void goToObject(const QString &objectId, int page);

private:
    void fill();

    Doc::Publication *m_publication;
    QTreeWidget *m_tree = nullptr;
    QComboBox *m_profile = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_detail = nullptr;
    Out::Report m_report;
};

/** What the Print dialog was asked to do. */
enum class PrintAction {
    None,
    /** Send it to the printer. */
    Print,
    /** Open §14.27's preview instead, with these settings. */
    Preview,
};

struct PrintChoice
{
    PrintAction action = PrintAction::None;
    Out::Job job;
};

/** §14.22 Print: printer, range, copies, collation, scale, tile, separations,
 *  marks, bleed and the imposition. */
PrintChoice print(QWidget *parent, Doc::Publication *publication, const Out::Job &job,
                  const QStringList &selection);

struct PdfChoice
{
    bool accepted = false;
    Out::Job job;
    Out::PdfOptions options;
    QString path;
};

/** §14.23 Publish PDF: the nine profiles, the output intent, the image
 *  settings, bookmarks, the slideshow, forms, and the prepress page that is
 *  §14.22's without the printer. */
PdfChoice publishPdf(QWidget *parent, Doc::Publication *publication, const Out::Job &job,
                     const QStringList &selection);

struct PictureChoice
{
    bool accepted = false;
    Out::PictureRequest request;
    QString path;
};

/** File ▸ Export ▸ Picture, with a live preview and a live output size. */
PictureChoice exportPicture(QWidget *parent, Doc::Publication *publication,
                            const QStringList &selection);

struct EpubChoice
{
    bool accepted = false;
    Out::EpubOptions options;
    QString path;
};

/** File ▸ Export ▸ eBook. */
EpubChoice exportEbook(QWidget *parent, Doc::Publication *publication);

struct EpsChoice
{
    bool accepted = false;
    Out::EpsOptions options;
    QString path;
};

/** File ▸ Export ▸ EPS. */
EpsChoice exportEps(QWidget *parent, Doc::Publication *publication,
                    const QStringList &selection);

struct CanvaChoice
{
    bool accepted = false;
    Out::CanvaExportOptions options;
    QString path;
};

/** File ▸ Export ▸ For Canva. */
CanvaChoice exportForCanva(QWidget *parent, Doc::Publication *publication);

struct CollectChoice
{
    bool accepted = false;
    Out::CollectOptions options;
    QString folder;
};

/** File ▸ Collect for Output. */
CollectChoice collectForOutput(QWidget *parent, Doc::Publication *publication);

/** Show what an export produced: the files, the warnings, and a way to open
 *  the folder. One place, so every export reports itself the same way.
 *  Show the Folder hands the folder to @a openUrl (MainWindow::openUrl), not
 *  to QDesktopServices, which opens nothing on Jan's desktop (JAN-984). */
void reportResult(QWidget *parent, const std::function<bool(const QString &)> &openUrl,
                  const QString &title, const QStringList &files,
                  const QStringList &warnings, const QString &extra = {});

} // namespace OutputDialogs

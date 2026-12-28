// The output: parity section J, in the window.
//
// The File menu's Preflight, Print, Print/PDF Preview, the five exports,
// Collect for Output and Send by Email, plus the Canva import. Its own file
// for the same reason the text, object, picture, content and colour ones
// are: a menu's worth of commands is its own subject, and MainWindow.cpp is
// long enough.
//
// Nothing here works anything out. Every command reads its settings from a
// dialog in OutputDialogs, hands them to a function in `app/src/out/`, and
// reports what came back. The window's part is the file dialogs, the wait
// cursor and the sentence in the hint bar.

#include "CanvasView.h"
#include "MainWindow.h"
#include "OutputDialogs.h"
#include "PrintPreview.h"
#include "SocialDialogs.h"

#include "../Hints.h"
#include "../out/Canva.h"
#include "../out/Collect.h"
#include "../out/Eps.h"
#include "../out/Epub.h"
#include "../out/PdfExport.h"
#include "../out/PictureExport.h"
#include "../out/PrintJob.h"

#include <QAction>
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QPainter>
#include <QPrinter>
#include <QPrinterInfo>
#include <QStackedWidget>
#include <QUrl>
#include <QUrlQuery>

#include <memory>

namespace {

/** The wait cursor, for the length of an export. Every one of these can take
 *  a second over a long publication and a window that looks frozen is a
 *  window the user clicks again. */
class Busy
{
public:
    Busy() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~Busy() { QApplication::restoreOverrideCursor(); }
};

} // namespace

Out::Job MainWindow::defaultJob() const
{
    Out::Job job;
    if (!m_publication)
        return job;
    // The publication's own imposition, its own bleed, and press marks when
    // it is a four-colour job — which is the setup the author has already
    // described in Publication Setup and should not have to describe again.
    const Doc::PageSetup setup = m_publication->setup();
    job.printBleed = setup.bleed > 0;
    if (m_publication->colourManagement().primary == Ink::Space::Cmyk && setup.bleed > 0)
        job.marks = Out::Marks::pressDefaults();
    return job;
}

void MainWindow::connectOutputActions()
{
    const auto wire = [this](const QString &id, const std::function<void()> &what) {
        QAction *action = m_actions.value(id);
        if (!action)
            return;
        action->setEnabled(true);
        // Clear a phase note, do not clobber a hint. This stamped
        // `action->text()` over whatever the action carried, unconditionally —
        // and `connectActions()` runs *after* `buildToolbars()`, which seats
        // the authored sentence on the action a toolbar button adopts. §4's
        // Publish PDF adopts `file.export.pdf`, whose text is "PDF…", so that
        // is what the button showed on hover (JAN-726).
        //
        // Looking the hint up by the item's own words does not help, because
        // the two vocabularies differ on exactly this item — "Publish PDF" is
        // `file.export.pdf` and `actionForControl()`'s table is where they
        // meet. So: keep any tooltip that already says more than the name, and
        // otherwise seat the name, which is what clears the "— P8"
        // `markUnimplemented()` would have left.
        const QString name = action->text().remove(QLatin1Char('&'));
        const QString existing = action->toolTip();
        if (existing.isEmpty() || existing == name || Hints::restatesLabel(name, existing))
            action->setToolTip(name);
        m_implemented.insert(id);
        noteWired(id);
        connect(action, &QAction::triggered, this, what);
    };

    wire(QStringLiteral("file.preflight-check"), [this] { showPreflight(); });
    wire(QStringLiteral("file.print"), [this] { printDialog(); });
    wire(QStringLiteral("file.print-pdf-preview"), [this] {
        enterPrintPreview(defaultJob());
    });
    wire(QStringLiteral("file.export.pdf"), [this] { publishPdfDialog(); });
    wire(QStringLiteral("file.export.picture"), [this] { exportPictureDialog(); });
    wire(QStringLiteral("file.export.ebook"), [this] { exportEbookDialog(); });
    wire(QStringLiteral("file.export.eps"), [this] { exportEpsDialog(); });
    wire(QStringLiteral("file.export.for-canva"), [this] { exportForCanvaDialog(); });
    wire(QStringLiteral("file.import.from-canva"), [this] { importFromCanvaDialog(); });
    wire(QStringLiteral("file.collect-for-output"), [this] { collectForOutputDialog(); });
    wire(QStringLiteral("file.send-by-email"), [this] { sendByEmail(); });

    // File ▸ Publish (JAN-995; under File since JAN-1012). Both commands lean
    // on the collection's SOCIALscheduler, which holds the accounts and does
    // the posting.
    wire(QStringLiteral("file.publish.publish-to-social-media"), [this] {
        if (!m_publication)
            return;
        SocialDialogs::PublishDialog dialog(this, m_publication);
        dialog.exec();
    });
    wire(QStringLiteral("file.publish.open-social-scheduler"),
         [this] { SocialDialogs::openScheduler(this); });
}

// --------------------------------------------------------------- preflight

void MainWindow::showPreflight()
{
    if (!m_publication)
        return;
    if (m_preflight) {
        m_preflight->refresh();
        m_preflight->show();
        m_preflight->raise();
        m_preflight->activateWindow();
        return;
    }
    auto *dialog = new OutputDialogs::PreflightDialog(this, m_publication);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    m_preflight = dialog;
    // The click-through parity J asks for: the issue carries the object and
    // the page, and this is the whole of what the window has to do with them.
    connect(dialog, &OutputDialogs::PreflightDialog::goToObject, this,
            [this](const QString &objectId, int page) {
                if (page >= 0)
                    goToObject(objectId, page);
            });
    // A fix should show in the report without the user asking twice.
    connect(m_publication, &Doc::Publication::changed, dialog,
            [dialog] { dialog->refresh(); });
    dialog->show();
    showHint(QStringLiteral("%1 Double-click an item to go to it.")
                 .arg(dialog->report().summary()));
}

// ------------------------------------------------------------------- print

void MainWindow::printDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::PrintChoice choice =
        OutputDialogs::print(this, m_publication, defaultJob(), m_canvas->selection());
    switch (choice.action) {
    case OutputDialogs::PrintAction::None:
        return;
    case OutputDialogs::PrintAction::Preview:
        enterPrintPreview(choice.job);
        return;
    case OutputDialogs::PrintAction::Print:
        runPrint(choice.job);
        return;
    }
}

bool MainWindow::runPrint(const Out::Job &job)
{
    if (!m_publication)
        return false;

    QPrinterInfo info = job.printerName.isEmpty()
                            ? QPrinterInfo::defaultPrinter()
                            : QPrinterInfo::printerInfo(job.printerName);
    if (info.isNull()) {
        QMessageBox::warning(this, QStringLiteral("Print"),
                             QStringLiteral("There is no printer set up on this machine. "
                                            "Publish a PDF instead, or add a printer in "
                                            "the system settings."));
        return false;
    }

    Busy busy;
    std::unique_ptr<Doc::Publication> merged;
    QString error;
    const Doc::Publication *source = Out::printable(m_publication, job, &merged, &error);
    const QVector<Out::Sheet> sheets = Out::sheets(source, job, m_canvas->selection());
    if (sheets.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Print"),
                             QStringLiteral("That page range does not select any pages."));
        return false;
    }

    QPrinter printer(info, QPrinter::HighResolution);
    printer.setFullPage(true);
    printer.setCopyCount(qMax(1, job.copies));
    printer.setCollateCopies(job.collate);
    printer.setPageSize(QPageSize(sheets.first().paperSize, QPageSize::Point));
    printer.setPageMargins(QMarginsF(0, 0, 0, 0));

    QPainter painter;
    if (!painter.begin(&printer)) {
        QMessageBox::warning(this, QStringLiteral("Print"),
                             QStringLiteral("The printer “%1” would not start.")
                                 .arg(info.printerName()));
        return false;
    }
    // The printer works in its own dots; the sheet is in points. One scale
    // here and `Out::paintSheet()` is the same call the preview makes.
    const double perPoint = printer.resolution() / 72.0;
    for (int i = 0; i < sheets.size(); ++i) {
        if (i > 0)
            printer.newPage();
        painter.save();
        painter.scale(perPoint, perPoint);
        Out::paintSheet(painter, source, job, sheets.at(i), m_canvas->selection());
        painter.restore();
    }
    painter.end();

    showHint(QStringLiteral("%1 sheet%2 sent to %3.")
                 .arg(sheets.size())
                 .arg(sheets.size() == 1 ? QString() : QStringLiteral("s"))
                 .arg(info.printerName()));
    return true;
}

// ----------------------------------------------------------------- preview

bool MainWindow::isPreviewing() const
{
    return m_centre && m_preview && m_centre->currentWidget() == m_preview;
}

void MainWindow::enterPrintPreview(const Out::Job &job)
{
    if (!m_publication || !m_centre)
        return;
    if (!m_preview) {
        m_preview = new PrintPreview(this);
        m_centre->addWidget(m_preview);
        connect(m_preview, &PrintPreview::closed, this, &MainWindow::leavePrintPreview);
        connect(m_preview, &PrintPreview::printRequested, this,
                [this](const Out::Job &previewJob) { runPrint(previewJob); });
        connect(m_preview, &PrintPreview::publishRequested, this, [this] {
            leavePrintPreview();
            publishPdfDialog();
        });
    }
    m_preview->setPublication(m_publication, job);
    m_centre->setCurrentWidget(m_preview);
    m_preview->setFocus();
    if (QAction *action = m_actions.value(QStringLiteral("file.print-pdf-preview"))) {
        action->setCheckable(true);
        action->setChecked(true);
    }
    showHint(QStringLiteral("Print/PDF Preview. Escape or Close Preview goes back to the "
                            "page."));
}

void MainWindow::leavePrintPreview()
{
    if (!m_centre || !m_canvasArea)
        return;
    m_centre->setCurrentWidget(m_canvasArea);
    m_canvas->setFocus();
    if (QAction *action = m_actions.value(QStringLiteral("file.print-pdf-preview")))
        action->setChecked(false);
    showHint(QString());
}

// ------------------------------------------------------------- publish pdf

void MainWindow::publishPdfDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::PdfChoice choice =
        OutputDialogs::publishPdf(this, m_publication, defaultJob(), m_canvas->selection());
    if (!choice.accepted)
        return;

    Out::PdfResult result;
    {
        Busy busy;
        result = Out::publishPdf(m_publication, choice.job, choice.options, choice.path,
                                 m_canvas->selection());
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Publish PDF"), result.error);
        return;
    }
    QStringList extra;
    if (!result.outputIntent.isEmpty())
        extra << QStringLiteral("Printing condition: %1.").arg(result.outputIntent);
    if (!result.spotInks.isEmpty())
        extra << QStringLiteral("Spot inks kept as separations: %1.")
                     .arg(result.spotInks.join(QStringLiteral(", ")));
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("Publish PDF"), result.files,
        result.warnings, extra.join(QLatin1Char(' ')));
    showHint(QStringLiteral("%1 page%2 published to %3.")
                 .arg(result.pages)
                 .arg(result.pages == 1 ? QString() : QStringLiteral("s"))
                 .arg(QFileInfo(result.files.value(0)).fileName()));
}

// ---------------------------------------------------------------- pictures

void MainWindow::exportPictureDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::PictureChoice choice =
        OutputDialogs::exportPicture(this, m_publication, m_canvas->selection());
    if (!choice.accepted)
        return;
    Out::PictureResult result;
    {
        Busy busy;
        result = Out::exportPicture(m_publication, choice.request, choice.path,
                                    m_canvas->selection());
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Export as Picture"), result.error);
        return;
    }
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("Export as Picture"), result.files, {},
        QStringLiteral("%1 × %2 pixels.")
            .arg(result.size.width())
            .arg(result.size.height()));
}

// ------------------------------------------------------------------- ebook

void MainWindow::exportEbookDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::EpubChoice choice = OutputDialogs::exportEbook(this, m_publication);
    if (!choice.accepted)
        return;
    Out::EpubResult result;
    {
        Busy busy;
        result = Out::exportEpub(m_publication, choice.options, choice.path);
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Publish an eBook"), result.error);
        return;
    }
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("Publish an eBook"), {result.file}, result.warnings,
        QStringLiteral("%1 chapter%2, %3 picture%4, about %5 words.")
            .arg(result.chapters)
            .arg(result.chapters == 1 ? QString() : QStringLiteral("s"))
            .arg(result.pictures)
            .arg(result.pictures == 1 ? QString() : QStringLiteral("s"))
            .arg(result.words));
}

// --------------------------------------------------------------------- eps

void MainWindow::exportEpsDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::EpsChoice choice =
        OutputDialogs::exportEps(this, m_publication, m_canvas->selection());
    if (!choice.accepted)
        return;
    Out::EpsResult result;
    {
        Busy busy;
        result = Out::exportEps(m_publication, choice.options, choice.path,
                                m_canvas->selection());
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Export EPS"), result.error);
        return;
    }
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("Export EPS"), {result.file}, result.warnings,
        result.spotInks.isEmpty()
            ? QString()
            : QStringLiteral("Spot inks kept as separations: %1.")
                  .arg(result.spotInks.join(QStringLiteral(", "))));
}

// ------------------------------------------------------------------- canva

void MainWindow::exportForCanvaDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::CanvaChoice choice =
        OutputDialogs::exportForCanva(this, m_publication);
    if (!choice.accepted)
        return;
    Out::CanvaResult result;
    {
        Busy busy;
        result = Out::exportForCanva(m_publication, choice.options, choice.path);
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("For Canva"), result.error);
        return;
    }
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("For Canva"), result.files,
        result.warnings,
        QStringLiteral("Upload it to Canva from its Uploads "
                       "panel."));
}

void MainWindow::importFromCanvaDialog()
{
    if (!maybeSave())
        return;
    const QString path =
        QFileDialog::getOpenFileName(this, QStringLiteral("From Canva"), QString(),
                                     Out::canvaOpenFilter());
    if (path.isEmpty())
        return;
    if (Out::isPdf(path)) {
        // A PDF has a reader already. Sending it there is better than having
        // a second one in the bridge that would drift from the first.
        placePdf();
        return;
    }
    QString error;
    Doc::Publication *imported = nullptr;
    {
        Busy busy;
        imported = Out::importFromCanva(path, &error);
    }
    if (!imported) {
        QMessageBox::warning(this, QStringLiteral("From Canva"), error);
        return;
    }
    adopt(imported);
    showHint(QStringLiteral("Imported %1 page%2 from %3.")
                 .arg(m_publication->pageCount())
                 .arg(m_publication->pageCount() == 1 ? QString() : QStringLiteral("s"))
                 .arg(QFileInfo(path).fileName()));
}

// ----------------------------------------------------------------- collect

void MainWindow::collectForOutputDialog()
{
    if (!m_publication)
        return;
    const OutputDialogs::CollectChoice choice =
        OutputDialogs::collectForOutput(this, m_publication);
    if (!choice.accepted)
        return;
    Out::CollectResult result;
    {
        Busy busy;
        result = Out::collect(m_publication, choice.folder, choice.options);
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Collect for Output"), result.error);
        return;
    }
    QStringList warnings = result.warnings;
    if (!result.missingPictures.isEmpty())
        warnings.prepend(QStringLiteral("These linked pictures are not where they were "
                                        "linked from, so they could not be collected:\n%1")
                             .arg(result.missingPictures.join(QLatin1Char('\n'))));
    if (!result.untracedFonts.isEmpty())
        warnings.append(QStringLiteral("No file on this machine could be traced for these "
                                       "fonts, so they are named in the report instead of "
                                       "being collected:\n%1")
                            .arg(result.untracedFonts.join(QLatin1Char('\n'))));
    OutputDialogs::reportResult(
        this, [this](const QString &url) { return openUrl(url); },
        QStringLiteral("Collect for Output"), {result.publication}, warnings,
        QStringLiteral("%1 picture%2 and %3 font%4 gathered into %5, %6 MB in all.")
            .arg(result.pictures.size())
            .arg(result.pictures.size() == 1 ? QString() : QStringLiteral("s"))
            .arg(result.fonts.size())
            .arg(result.fonts.size() == 1 ? QString() : QStringLiteral("s"))
            .arg(QFileInfo(result.folder).fileName())
            .arg(result.bytes / 1048576.0, 0, 'f', 1));
}

// ------------------------------------------------------------------- email

void MainWindow::sendByEmail()
{
    if (!m_publication)
        return;
    // A PDF beside the publication and a pre-addressed message. The
    // application does not speak SMTP and should not: the desktop's own mail
    // client knows the account, and `mailto:` is how every other application
    // asks it.
    const QString base = m_publication->filePath().isEmpty()
                             ? m_publication->name()
                             : QFileInfo(m_publication->filePath()).completeBaseName();
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Send by Email — the PDF to attach"),
        QDir(QDir::tempPath()).filePath((base.isEmpty() ? QStringLiteral("Publication")
                                                        : base)
                                        + QStringLiteral(".pdf")),
        QStringLiteral("PDF files (*.pdf)"));
    if (path.isEmpty())
        return;

    Out::PdfResult result;
    {
        Busy busy;
        Out::PdfOptions options = Out::PdfOptions::forProfile(Out::PdfProfile::Screen);
        options.title = m_publication->name();
        result = Out::publishPdf(m_publication, Out::Job::composite(), options, path);
    }
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("Send by Email"), result.error);
        return;
    }
    QUrl mail(QStringLiteral("mailto:"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("subject"), m_publication->name());
    query.addQueryItem(QStringLiteral("body"),
                       QStringLiteral("The PDF is at %1 — attach it before you send "
                                      "this.\n\nMade with just a... PAGEdesigner.")
                           .arg(QDir::toNativeSeparators(path)));
    mail.setQuery(query);
    openUrl(mail.toString(QUrl::FullyEncoded));
    showHint(QStringLiteral("The PDF is at %1. Your mail client cannot be handed an "
                            "attachment from here, so attach it to the message that "
                            "opened.")
                 .arg(QDir::toNativeSeparators(path)));
}

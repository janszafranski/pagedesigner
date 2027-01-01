#include "MainWindow.h"

#include "../Hints.h"
#include "../Tokens.h"
#include "../app/Collection.h"
#include "../asset/Assets.h"
#include "../asset/Design.h"
#include "../pic/AiImage.h"
#include "../pic/ImageStore.h"
#include "../pic/PictureLibrary.h"
#include "../pic/Texture.h"
#include "AssetPanels.h"
#include "CanvasView.h"
#include "Dialogs.h"
#include "ImagesPanel.h"
#include "PictureDialogs.h"
#include "Render.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QUrl>

#include <cmath>

// The window's half of section G: the menu items that place, replace, adjust
// and export a picture, the Images panel, and the five context toolbars
// §9.16–§9.20.
//
// A member of MainWindow, defined here rather than in MainWindow.cpp for the
// same reason MainWindowObjects.cpp exists: a menu's worth of commands is its
// own subject, and MainWindow.cpp is four thousand lines already.
//
// One rule runs through the whole file. **Every control reaches the document
// through CanvasView::editPicture() or through a Publication method, and never
// writes a PageObject itself.** That is what keeps the undo entries honest —
// one named entry per gesture — and what makes §9.16's Scaling dropdown,
// §9.17's sliders, §9.18's four crop boxes and §14.7's form four views of the
// same four numbers rather than four chances to disagree about them.
using Doc::ObjectType;
using Doc::PageObject;

QString MainWindow::pictureTarget() const
{
    return m_canvas ? m_canvas->pictureTarget() : QString();
}

void MainWindow::cropCommand(const std::function<bool()> &done, const QString &whyNot)
{
    if (done())
        return;
    showHint(pictureTarget().isEmpty() ? QStringLiteral("Select a picture first.") : whyNot);
}

void MainWindow::removeCropCommand()
{
    cropCommand([this] { return m_canvas->removeCrop(); },
                QStringLiteral("This picture is not cropped, so there is no crop to remove."));
}

// ----------------------------------------------------------- the menu items

void MainWindow::connectPictureActions()
{
    const auto wire = [this](const QString &id, auto &&handler) {
        if (QAction *a = m_actions.value(id)) {
            noteWired(id);
            connect(a, &QAction::triggered, this, handler);
            m_implemented.insert(id);
        }
    };

    wire(QStringLiteral("insert.picture.from-library"), [this] { insertPictureFromLibrary(); });
    wire(QStringLiteral("insert.picture.empty-picture-frame"),
         [this] { insertEmptyPictureFrame(); });
    wire(QStringLiteral("insert.picture.from-scanner"), [this] { insertPictureFromScanner(); });
    wire(QStringLiteral("insert.picture.create-with-ai"),
         [this] { createPictureWithAiDialog(); });
    wire(QStringLiteral("insert.qr-code"), [this] { insertQrCode(); });
    wire(QStringLiteral("insert.picture-grid"), [this] { insertPictureGrid(); });
    wire(QStringLiteral("insert.banner"), [this] { insertBanner(); });
    wire(QStringLiteral("edit.edit-in-cutout"), [this] { editInCutout(); });
    wire(QStringLiteral("edit.edit-in-photo-filters"), [this] { editInPhotoFilters(); });
    wire(QStringLiteral("edit.magic-eraser"), [this] { magicEraser(); });
    wire(QStringLiteral("edit.magic-expand"), [this] { magicExpand(); });
    wire(QStringLiteral("edit.upscale"), [this] { upscalePicture(); });
    wire(QStringLiteral("edit.magic-grab"), [this] { magicGrab(); });
    wire(QStringLiteral("edit.edit-in-paintcanvas"), [this] { editInPaintCanvas(); });
    wire(QStringLiteral("tools.convert-to.picture"), [this] { convertToPicture(); });

    connect(m_canvas, &CanvasView::selectionChanged, this,
            &MainWindow::refreshPictureActions);
    refreshPictureActions();
}

void MainWindow::refreshPictureActions()
{
    const bool picture = !pictureTarget().isEmpty();
    const bool anything = m_canvas && !m_canvas->selection().isEmpty();
    const auto enable = [this](const QString &id, bool on) {
        if (QAction *a = m_actions.value(id))
            if (m_implemented.contains(id))
                a->setEnabled(on);
    };
    enable(QStringLiteral("edit.edit-in-cutout"), picture);
    enable(QStringLiteral("edit.edit-in-photo-filters"), picture);
    enable(QStringLiteral("edit.magic-eraser"), picture);
    enable(QStringLiteral("edit.magic-expand"), picture);
    enable(QStringLiteral("edit.upscale"), picture);
    enable(QStringLiteral("edit.magic-grab"), picture);
    enable(QStringLiteral("edit.edit-in-paintcanvas"), picture);
    enable(QStringLiteral("tools.convert-to.picture"), anything);
}

void MainWindow::insertPictureFromLibrary()
{
    const QString path = PictureDialogs::pickFromLibrary(this);
    if (path.isEmpty())
        return;
    // begin() takes the "before" snapshot, so it has to come first: the undo
    // stack compares documents rather than recording operations.
    QString error;
    m_undo->begin();
    // Linked, not embedded: a library picture is read where it lives, so a
    // 6 MB original stays one file however many publications place it
    // (docs/CARRY-OVER.md §1).
    const QString id = m_publication->placePicture(QRectF(), path, false, &error);
    if (id.isEmpty()) {
        m_undo->abandon();
        QMessageBox::warning(this, QStringLiteral("Picture from Library"), error);
        return;
    }
    m_undo->commit(QStringLiteral("Insert Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(QStringLiteral("Placed %1 from the library.").arg(QFileInfo(path).fileName()));
}

void MainWindow::insertEmptyPictureFrame()
{
    m_undo->begin();
    const QString id = m_publication->addPictureFrame(QRectF());
    m_undo->commit(QStringLiteral("Insert Picture Frame"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(QStringLiteral("An empty frame. Drop a picture into it, or use AutoFlow "
                            "Pictures to fill several at once."));
}

void MainWindow::insertPictureFromScanner()
{
    // Scanning is `scanimage`, from SANE. Like Hunspell it is a system
    // facility rather than something to vendor: a machine with a scanner set
    // up has it, and a machine without one is told so plainly instead of
    // being shown a dialog that cannot work.
    const QString scanimage = QStandardPaths::findExecutable(QStringLiteral("scanimage"));
    if (scanimage.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("From Scanner"),
            QStringLiteral("Scanning needs SANE's <code>scanimage</code>, which is not "
                           "installed.<br><br>Arch/CachyOS: <code>sudo pacman -S sane</code>"
                           "<br>Debian/Ubuntu: <code>sudo apt install sane-utils</code>"));
        return;
    }

    QTemporaryDir directory;
    if (!directory.isValid())
        return;
    const QString path = directory.filePath(QStringLiteral("scan.png"));
    QProcess process;
    process.start(scanimage, {QStringLiteral("--format=png"), QStringLiteral("--output-file"),
                              path});
    if (!process.waitForFinished(120000) || process.exitCode() != 0
        || !QFileInfo::exists(path)) {
        QMessageBox::warning(this, QStringLiteral("From Scanner"),
                             QStringLiteral("The scanner did not produce a picture.\n\n%1")
                                 .arg(QString::fromUtf8(process.readAllStandardError())
                                          .left(600)));
        return;
    }

    // Embedded, because the file is in a temporary directory that is about to
    // go away. A scan has nowhere else to live until somebody saves it.
    QString error;
    m_undo->begin();
    const QString id = m_publication->placePicture(QRectF(), path, true, &error);
    if (id.isEmpty()) {
        m_undo->abandon();
        QMessageBox::warning(this, QStringLiteral("From Scanner"), error);
        return;
    }
    m_undo->commit(QStringLiteral("Insert Scanned Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

QString MainWindow::createPictureWithAi(const QString &prompt, QString *error)
{
    const auto fail = [error](const QString &sentence) {
        if (error)
            *error = sentence;
        return QString();
    };
    if (!m_publication || !m_undo)
        return fail(QStringLiteral("There is no publication open to put a picture in."));

    const Pic::Ai::Result made = Pic::Ai::generate(prompt);
    if (!made.ok)
        return fail(made.error);

    // Through a file and then embedded, which is the route
    // insertPictureFromScanner() already takes and for the same reason: there
    // is no file for this picture to call home, so it travels in the
    // publication. Everything after this line is the ordinary picture path,
    // which is what makes a generated picture place, replace, resize, save,
    // reopen and export like any other — there is no second kind of picture.
    QTemporaryDir directory;
    if (!directory.isValid())
        return fail(QStringLiteral("Could not make a temporary file for the picture."));
    const QString path = directory.filePath(QStringLiteral("ai-picture.png"));
    if (!made.image.save(path, "PNG"))
        return fail(QStringLiteral("Could not write the picture to %1.").arg(path));

    // The same target rule as insertPicture(): with a picture frame selected
    // this is §9.17's Replace Picture, and with none it places a new one.
    const QString frame = pictureTarget();
    QString why;
    QString id;
    m_undo->begin();
    if (!frame.isEmpty()) {
        if (m_publication->setPictureSource(frame, path, true, &why))
            id = frame;
    } else {
        id = m_publication->placePicture(QRectF(), path, true, &why);
    }
    if (id.isEmpty()) {
        m_undo->abandon();
        return fail(why.isEmpty() ? Pic::Ai::notAPictureMessage() : why);
    }
    m_undo->commit(frame.isEmpty() ? QStringLiteral("Create Picture with AI")
                                   : QStringLiteral("Replace Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    if (error)
        error->clear();
    return id;
}

void MainWindow::createPictureWithAiDialog()
{
    const QString prompt = PictureDialogs::aiPrompt(this);
    if (prompt.isEmpty())
        return;

    // A generated picture takes as long as it takes, so the window says what
    // it is waiting for. Modal and without a Cancel button, as the Python
    // app's progress dialog is: the request is synchronous, so there is
    // nothing a Cancel could honestly stop.
    QProgressDialog waiting(QStringLiteral("Asking %1 for your picture…")
                                .arg(Pic::Ai::providerName()),
                            QString(), 0, 0, this);
    waiting.setWindowTitle(QStringLiteral("Create with AI"));
    waiting.setWindowModality(Qt::ApplicationModal);
    waiting.setMinimumDuration(0);
    waiting.show();
    QApplication::processEvents();

    QString error;
    const QString id = createPictureWithAi(prompt, &error);
    waiting.close();

    if (id.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Create with AI"), error);
        return;
    }
    showHint(QStringLiteral("Made by %1 and embedded in this publication. It is an "
                            "ordinary picture now — crop it, resize it, filter it.")
                 .arg(Pic::Ai::providerName()));
}

void MainWindow::insertQrCode()
{
    Pic::QrSettings settings;
    settings.content.type = Pic::QrType::InternetPage;
    // The content dialog opens on insert, as §9.20 specifies — a QR code with
    // nothing in it is not worth placing.
    if (!PictureDialogs::qrContent(this, m_publication, m_undo, QString(), &settings))
        return;
    if (settings.content.encoded().isEmpty())
        return;
    m_undo->begin();
    const QString id = m_publication->addQrCode(QRectF(), settings);
    m_undo->commit(QStringLiteral("Insert QR Code"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
}

void MainWindow::insertPictureGrid()
{
    const QString id = Dialogs::pictureGrid(this, m_publication, m_undo);
    if (id.isEmpty())
        return;
    m_canvas->setSelection(m_publication->objectsInGroup(id));
    showHint(QStringLiteral("Drop a picture on a cell to fill it, or use Fill Cells for "
                            "several. Double-click a cell to pan or zoom its picture."));
}

void MainWindow::insertBanner()
{
    const QStringList ids = Dialogs::banner(this, m_publication, m_undo);
    if (ids.isEmpty())
        return;
    m_canvas->setSelection(ids);
    showHint(QStringLiteral("Double-click a word to retype it. Drag a corner to resize; "
                            "it keeps its shape unless you hold Shift."));
}

void MainWindow::fillPictureGrid(const QString &groupId)
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Fill the grid's empty cells"),
        Pic::sharedFolder(Pic::SharedFolder::Pictures), Pic::openFilter());
    if (paths.isEmpty())
        return;
    QStringList unplaced;
    m_undo->begin();
    const int placed = m_publication->fillPictureGrid(groupId, paths, QString(), &unplaced);
    if (placed > 0)
        m_undo->commit(QStringLiteral("Fill Picture Grid"));
    else
        m_undo->abandon();
    m_undo->breakMerge();
    if (placed == 0)
        showHint(QStringLiteral("Every cell of this grid already has a picture. Drop one on a "
                                "cell to replace its picture."));
    else if (!unplaced.isEmpty())
        showHint(QStringLiteral("Filled %1 cell%2; %3 picture%4 had no empty cell to go in.")
                     .arg(placed)
                     .arg(placed == 1 ? QString() : QStringLiteral("s"))
                     .arg(unplaced.size())
                     .arg(unplaced.size() == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::autoFlowPictures()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, QStringLiteral("AutoFlow pictures into the empty frames"),
        Pic::sharedFolder(Pic::SharedFolder::Pictures), Pic::openFilter());
    if (paths.isEmpty())
        return;

    QStringList unplaced;
    m_undo->begin();
    const int placed = m_publication->autoFlowPictures(paths, &unplaced);
    if (placed > 0)
        m_undo->commit(QStringLiteral("AutoFlow Pictures"));
    else
        m_undo->abandon();
    m_undo->breakMerge();

    if (placed == 0) {
        showHint(QStringLiteral("There are no empty picture frames to flow into. Draw some "
                                "with the Picture Frame tool first."));
        return;
    }
    // The leftovers are said rather than lost, which is the difference between
    // a command and a surprise.
    showHint(unplaced.isEmpty()
                 ? QStringLiteral("Filled %1 frame%2.")
                       .arg(placed)
                       .arg(placed == 1 ? QString() : QStringLiteral("s"))
                 : QStringLiteral("Filled %1 frame%2; %3 picture%4 had nowhere to go.")
                       .arg(placed)
                       .arg(placed == 1 ? QString() : QStringLiteral("s"))
                       .arg(unplaced.size())
                       .arg(unplaced.size() == 1 ? QString() : QStringLiteral("s")));
}

void MainWindow::updateChangedPictures()
{
    m_undo->begin();
    const int changed = m_publication->updateChangedPictures();
    if (changed > 0)
        m_undo->commit(QStringLiteral("Update Pictures"));
    else
        m_undo->abandon();
    m_undo->breakMerge();
    showHint(changed == 0
                 ? QStringLiteral("Every linked picture is the one that was placed.")
                 : QStringLiteral("Re-read %1 picture%2 that had changed on disk.")
                       .arg(changed)
                       .arg(changed == 1 ? QString() : QStringLiteral("s")));
    if (m_imagesPanel)
        m_imagesPanel->refresh();
}

void MainWindow::editInCutout()
{
    const QString id = pictureTarget();
    if (id.isEmpty())
        return;
    PictureDialogs::cutout(this, m_publication, m_undo, id);
}

void MainWindow::editInPhotoFilters()
{
    const QString id = pictureTarget();
    if (id.isEmpty())
        return;
    // With ants on the picture, a filter added applies inside them
    // (JAN-1068, PhotoCraft's adjustments through the selection).
    const QImage selection =
        m_canvas && m_canvas->pixelSelectionPicture() == id ? m_canvas->pixelSelectionMask()
                                                            : QImage();
    PictureDialogs::photoFilters(this, m_publication, m_undo, id, selection);
}

void MainWindow::magicEraser()
{
    const QString id = pictureTarget();
    const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!object)
        return;
    // A placed PDF page is drawn, not pixels, so there is nothing to fill.
    if (object->type != ObjectType::Picture || object->source.isEmpty()) {
        showHint(object->type == ObjectType::Picture
                     ? QStringLiteral("That frame has no picture in it yet.")
                     : QStringLiteral("Magic Eraser works on a photograph, not a placed PDF."));
        return;
    }
    const QImage picture = Doc::pictureBits(m_publication, *object).image;
    if (picture.isNull()) {
        showHint(QStringLiteral("Could not read that picture."));
        return;
    }
    const QImage erased = PictureDialogs::magicEraser(this, picture);
    if (erased.isNull())
        return;
    if (applyMagicEraser(id, erased))
        showHint(QStringLiteral("Erased. Edit ▸ Undo puts it back."));
}

bool MainWindow::applyMagicEraser(const QString &objectId, const QImage &erased)
{
    return replacePicturePixels(objectId, erased, QStringLiteral("Magic Eraser"), {});
}

void MainWindow::magicExpand()
{
    const QString id = pictureTarget();
    const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!object)
        return;
    if (object->type != ObjectType::Picture || object->source.isEmpty()) {
        showHint(object->type == ObjectType::Picture
                     ? QStringLiteral("That frame has no picture in it yet.")
                     : QStringLiteral("Magic Expand works on a photograph, not a placed PDF."));
        return;
    }
    const QImage picture = Doc::pictureBits(m_publication, *object).image;
    if (picture.isNull()) {
        showHint(QStringLiteral("Could not read that picture."));
        return;
    }
    const QSizeF frame = object->box.normalized().size();
    QMargins added;
    const QImage grown = PictureDialogs::magicExpand(
        this, picture, frame.height() > 0 ? frame.width() / frame.height() : 0.0, &added);
    if (grown.isNull())
        return;
    if (applyMagicExpand(id, grown, added))
        showHint(QStringLiteral("Expanded. Edit ▸ Undo puts it back."));
}

bool MainWindow::applyMagicExpand(const QString &objectId, const QImage &grown,
                                  const QMargins &added)
{
    const PageObject *object = m_publication ? m_publication->object(objectId) : nullptr;
    const QSize was(grown.width() - added.left() - added.right(),
                    grown.height() - added.top() - added.bottom());
    if (!object || grown.isNull() || was.isEmpty())
        return false;
    // Where the picture is on the page now, and how many points one of its
    // pixels is. The frame grows by the new strips at that scale, and the
    // picture is placed so its old pixels land exactly where they were: what
    // was on the page does not move, and the frame shows what was added.
    const QRectF frame(QPointF(0, 0), object->box.normalized().size());
    const QRectF content =
        Pic::contentRect(frame, Doc::pictureNaturalSize(m_publication, *object), object->picture);
    const double sx = content.width() / was.width(), sy = content.height() / was.height();
    const QMarginsF grow(added.left() * sx, added.top() * sy, added.right() * sx,
                         added.bottom() * sy);
    return replacePicturePixels(objectId, grown, QStringLiteral("Magic Expand"), [&] {
        PageObject edited = *m_publication->object(objectId);
        edited.box = edited.box.normalized().marginsAdded(grow);
        edited.picture = Pic::keepContent(
            QRectF(QPointF(0, 0), edited.box.size()), Doc::pictureNaturalSize(m_publication, edited),
            edited.picture, content.marginsAdded(grow).translated(grow.left(), grow.top()));
        m_publication->updateObject(edited);
    });
}

void MainWindow::upscalePicture()
{
    const QString id = pictureTarget();
    const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!object)
        return;
    if (object->type != ObjectType::Picture || object->source.isEmpty()) {
        showHint(object->type == ObjectType::Picture
                     ? QStringLiteral("That frame has no picture in it yet.")
                     : QStringLiteral("Upscale works on a photograph, not a placed PDF."));
        return;
    }
    const QImage picture = Doc::pictureBits(m_publication, *object).image;
    if (picture.isNull()) {
        showHint(QStringLiteral("Could not read that picture."));
        return;
    }
    // How wide the whole picture is on the page, cropped part and all: that
    // and its pixels say how sharp it is there.
    const QRectF content =
        Pic::contentRect(QRectF(QPointF(0, 0), object->box.normalized().size()),
                         Doc::pictureNaturalSize(m_publication, *object), object->picture);
    int factor = 0;
    const QImage bigger = PictureDialogs::upscale(this, picture, content.width(), &factor);
    if (bigger.isNull())
        return;
    if (applyUpscale(id, bigger))
        showHint(QStringLiteral("Upscaled %1 ×, now %2 × %3 pixels. Edit ▸ Undo puts it back.")
                     .arg(factor)
                     .arg(bigger.width())
                     .arg(bigger.height()));
}

bool MainWindow::applyUpscale(const QString &objectId, const QImage &bigger)
{
    const PageObject *object = m_publication ? m_publication->object(objectId) : nullptr;
    if (!object || bigger.isNull())
        return false;
    // Where the whole picture is in its frame now. The new file has more
    // pixels to the inch, but whatever resolution the old one claimed, the
    // picture is put back exactly there: same size, same place, only sharper.
    const QRectF frame(QPointF(0, 0), object->box.normalized().size());
    const QRectF content =
        Pic::contentRect(frame, Doc::pictureNaturalSize(m_publication, *object), object->picture);
    return replacePicturePixels(objectId, bigger, QStringLiteral("Upscale"), [&] {
        PageObject edited = *m_publication->object(objectId);
        edited.picture = Pic::keepContent(frame, Doc::pictureNaturalSize(m_publication, edited),
                                          edited.picture, content);
        m_publication->updateObject(edited);
    });
}

void MainWindow::magicGrab()
{
    const QString id = pictureTarget();
    const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
    if (!object)
        return;
    if (object->type != ObjectType::Picture || object->source.isEmpty()) {
        showHint(object->type == ObjectType::Picture
                     ? QStringLiteral("That frame has no picture in it yet.")
                     : QStringLiteral("Magic Grab works on a photograph, not a placed PDF."));
        return;
    }
    const QImage picture = Doc::pictureBits(m_publication, *object).image;
    if (picture.isNull()) {
        showHint(QStringLiteral("Could not read that picture."));
        return;
    }
    const PictureDialogs::Grab grab = PictureDialogs::magicGrab(this, picture);
    if (grab.kind == PictureDialogs::Grab::LiftOut) {
        if (applyMagicGrab(id, grab.piece, grab.filled))
            showHint(QStringLiteral("Lifted out as a picture of its own, and the hole filled in. "
                                    "Drag it where you want it; Edit ▸ Undo puts it back."));
    } else if (grab.kind == PictureDialogs::Grab::Cutout) {
        if (applyGrabCutout(id, grab.mask))
            showHint(QStringLiteral("Cut out. Cutout's keep and discard brushes adjust it; "
                                    "Edit ▸ Undo puts it back."));
    }
}

namespace {

/** The smallest rectangle holding every pixel of @a image that is not fully
 *  transparent. */
QRect opaqueBounds(const QImage &image)
{
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    int left = argb.width(), top = argb.height(), right = -1, bottom = -1;
    for (int y = 0; y < argb.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x)
            if (qAlpha(line[x])) {
                left = qMin(left, x);
                right = qMax(right, x);
                top = qMin(top, y);
                bottom = qMax(bottom, y);
            }
    }
    return right < 0 ? QRect() : QRect(QPoint(left, top), QPoint(right, bottom));
}

} // namespace

bool MainWindow::applyMagicGrab(const QString &objectId, const QImage &piece,
                                const QImage &filled, QString *liftedId)
{
    const PageObject *object = m_publication ? m_publication->object(objectId) : nullptr;
    if (!object || piece.isNull() || filled.isNull() || piece.size() != filled.size())
        return false;
    const PageObject before = *object;

    // The lifted object is a copy of the picture — same frame, same turn,
    // same filters — holding only the object, so it lies exactly where it
    // was whatever has been done to the frame. When nothing has been done
    // to it but a pan and a zoom, the copy's frame is also closed in round
    // the object, so it is an object to drag about and not a frame the size
    // of the photograph; what the old frame hid stays hidden.
    const bool plain = before.transform().isIdentity() && before.shapeId.isEmpty()
        && before.clip.isEmpty() && !before.mesh.isOn() && before.picture.isUntouched();
    QImage lifted = piece;
    QRectF liftedBox;
    if (plain) {
        const QRectF frame(QPointF(0, 0), before.box.normalized().size());
        const QRectF content =
            Pic::contentRect(frame, Doc::pictureNaturalSize(m_publication, before), before.picture);
        const double sx = content.width() / piece.width(), sy = content.height() / piece.height();
        const QRect shown = QRectF(-content.left() / sx, -content.top() / sy, frame.width() / sx,
                                   frame.height() / sy)
                                .toAlignedRect();
        const QRect keep = opaqueBounds(piece) & shown & piece.rect();
        if (keep.isEmpty()) {
            showHint(QStringLiteral("That object is outside the part of the picture the frame "
                                    "shows."));
            return false;
        }
        lifted = piece.copy(keep);
        liftedBox = QRectF(before.box.normalized().topLeft() + content.topLeft()
                               + QPointF(keep.left() * sx, keep.top() * sy),
                           QSizeF(keep.width() * sx, keep.height() * sy));
    }

    QString error;
    m_undo->begin();
    const QStringList copies = m_publication->duplicateObjects({objectId}, QPointF());
    if (copies.size() != 1 || !putPicturePixels(objectId, filled, QStringLiteral("Magic Grab"), &error)
        || !putPicturePixels(copies.first(), lifted, QStringLiteral("Magic Grab"), &error)) {
        m_undo->abandon();
        showHint(error.isEmpty() ? QStringLiteral("Could not lift it out.") : error);
        return false;
    }
    PageObject grabbed = *m_publication->object(copies.first());
    // Not a cell of the grid the photograph may be in: it is on its way out
    // of it.
    grabbed.gridCell = QRect();
    if (plain) {
        grabbed.box = liftedBox;
        const QRectF frame(QPointF(0, 0), liftedBox.size());
        grabbed.picture = Pic::keepContent(frame, Doc::pictureNaturalSize(m_publication, grabbed),
                                           grabbed.picture, frame);
    }
    m_publication->updateObject(grabbed);
    // Just above the photograph it came out of, not on top of the page.
    const QVector<PageObject> &objects = m_publication->objects();
    for (int i = 0; i < objects.size(); ++i)
        if (objects.at(i).id == objectId) {
            m_publication->reorderObject(grabbed.id, i + 1);
            break;
        }
    m_undo->commit(QStringLiteral("Magic Grab"));
    m_undo->breakMerge();
    if (m_imagesPanel)
        m_imagesPanel->refresh();
    m_canvas->setSelection({grabbed.id});
    refreshContextToolbar();
    if (liftedId)
        *liftedId = grabbed.id;
    return true;
}

bool MainWindow::applyGrabCutout(const QString &objectId, const QImage &mask)
{
    const PageObject *object = m_publication ? m_publication->object(objectId) : nullptr;
    if (!object || mask.isNull())
        return false;
    PageObject edited = *object;
    Pic::Cutout &cut = edited.picture.cutout;
    cut.mode = Pic::CutoutMode::Object;
    cut.keep = Pic::Mask();
    cut.keep.emptyIsEverywhere = false;
    cut.discard = Pic::Mask();
    cut.discard.emptyIsEverywhere = false;
    // Kept as a PNG in the publication, scaled to whatever size the picture
    // is drawn at, as a filter's selection is. 2048 pixels along the longer
    // side keeps the edge crisp at print size without a megabyte of mask.
    cut.keep.setCoverage(mask.width() > 2048 || mask.height() > 2048
                             ? mask.scaled(2048, 2048, Qt::KeepAspectRatio,
                                           Qt::SmoothTransformation)
                             : mask);
    m_undo->begin();
    m_publication->updateObject(edited);
    m_undo->commit(QStringLiteral("Cutout"));
    m_undo->breakMerge();
    refreshContextToolbar();
    return true;
}

bool MainWindow::putPicturePixels(const QString &objectId, const QImage &pixels,
                                  const QString &undoName, QString *error)
{
    if (m_pictureEditDir.isEmpty())
        m_pictureEditDir = QDir::tempPath()
            + QStringLiteral("/pagedesigner-edits-%1").arg(QCoreApplication::applicationPid());
    const QString folder = m_pictureEditDir + QLatin1Char('/') + objectId;
    // A new name every time: the relink below reads the file by its path, and
    // a second edit written over the first would be served from the decoded
    // copy of the first.
    const QString path = folder
        + QStringLiteral("/%1-%2.png")
              .arg(undoName.toLower().replace(QLatin1Char(' '), QLatin1Char('-')))
              .arg(QDateTime::currentMSecsSinceEpoch());
    if (!QDir().mkpath(folder) || !pixels.save(path, "PNG")) {
        *error = QStringLiteral("Could not write the changed picture out.");
        return false;
    }
    // Relink and then embed: the route Edit in PAINTcanvas takes back in
    // (reimportEditedPicture), and for its reasons — relinking keeps the pan,
    // zoom, crop and filters, and embedding as a new asset keeps the
    // content-addressed cache honest. Always embedded, even when the picture
    // was linked, because the original file is Jan's and this must not write
    // over it.
    const bool ok = m_publication->relinkPicture(objectId, path, error)
        && m_publication->embedPicture(objectId);
    QFile::remove(path);
    if (!ok)
        *error = QStringLiteral("Could not put the changed picture in: %1").arg(*error);
    return ok;
}

bool MainWindow::replacePicturePixels(const QString &objectId, const QImage &pixels,
                                      const QString &undoName, const std::function<void()> &also)
{
    const PageObject *object = m_publication ? m_publication->object(objectId) : nullptr;
    if (!object || pixels.isNull())
        return false;
    QString error;
    m_undo->begin();
    if (!putPicturePixels(objectId, pixels, undoName, &error)) {
        m_undo->abandon();
        showHint(error);
        return false;
    }
    if (also)
        also();
    m_undo->commit(undoName);
    m_undo->breakMerge();
    if (m_imagesPanel)
        m_imagesPanel->refresh();
    refreshContextToolbar();
    return true;
}

QString MainWindow::pictureEditPath(const PageObject &object)
{
    if (m_pictureEditDir.isEmpty()) {
        m_pictureEditDir = QDir::tempPath()
            + QStringLiteral("/pagedesigner-edits-%1").arg(QCoreApplication::applicationPid());
    }
    // A directory per object, because the file's *name* is a human one and two
    // pictures on a page may share it — and the watched path is the key the
    // saved file is matched back by, so two objects sharing one path would
    // mean the second edit landing on the first picture.
    const QString folder = m_pictureEditDir + QLatin1Char('/') + object.id;
    if (!QDir().mkpath(folder))
        return {};

    const Pic::Bits bits = Doc::pictureBits(m_publication, object);
    if (bits.image.isNull())
        return {};
    // That name is what the editor's title bar and this window's hint both
    // show, so it is the object's where it has one — reduced to the characters
    // a file name can hold, which is what the Python app does to its asset
    // names (`pagecreator.py:12513`).
    QString base = object.name.isEmpty() ? QStringLiteral("picture") : object.name;
    static const QRegularExpression unsafe(QStringLiteral("[^A-Za-z0-9._-]+"));
    base.replace(unsafe, QStringLiteral("-"));
    base = base.mid(0, 64);
    if (base.isEmpty())
        base = QStringLiteral("picture");
    // PNG whatever it came in as. An embedded picture's bytes may be a JPEG
    // XR or a PSD this build can read and cannot write, and a round trip
    // through a lossy format to come back into the same publication would
    // cost a generation of quality for nothing.
    const QString path = folder + QLatin1Char('/') + base + QStringLiteral(".png");
    if (!bits.image.save(path, "PNG"))
        return {};
    return path;
}

void MainWindow::editInPaintCanvas()
{
    const QString id = pictureTarget();
    if (id.isEmpty())
        return;
    const PageObject *object = m_publication->object(id);
    if (!object || object->source.isEmpty()) {
        showHint(QStringLiteral("That frame has no picture in it yet."));
        return;
    }

    const App::Collection::PictureEditor editor =
        App::Collection::pictureEditor(App::preferences().pictureEditorCommand);
    if (!editor.isInstalled()) {
        // The same offer the Python app makes (`pagecreator.py:12489`), and
        // out of the same table the Launch Another just a… App menu uses, so
        // there is one opinion in this application about what is installed.
        const App::Collection::Sibling paint =
            App::Collection::siblingFor(QStringLiteral("paint"));
        if (QMessageBox::question(
                this, QStringLiteral("Edit in %1").arg(paint.name),
                App::Collection::installHint(paint)
                    + QStringLiteral("\n\nOpen the collection's page now?"))
            == QMessageBox::Yes)
            openUrl(App::Collection::onlineGuideUrl());
        return;
    }

    const bool embedded = object->picture.isEmbedded();
    QString path = object->source;
    if (embedded) {
        path = pictureEditPath(*object);
        if (path.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Edit in %1").arg(editor.name),
                                 QStringLiteral("Could not write the picture out to edit."));
            return;
        }
    } else if (!QFileInfo::exists(path)) {
        // A linked picture is edited where it lives, so a file that is not
        // there is a Relink and not an edit — and saying which is more use
        // than opening an editor on nothing.
        QMessageBox::warning(this, QStringLiteral("Edit in %1").arg(editor.name),
                             QStringLiteral("%1 is not there any more. Relink the picture "
                                            "first — §9.17's Relink, or the Images panel.")
                                 .arg(QDir::toNativeSeparators(path)));
        return;
    }

    if (!App::Collection::openInEditor(editor.executable, path)) {
        QMessageBox::warning(this, QStringLiteral("Edit in %1").arg(editor.name),
                             QStringLiteral("Could not start %1.").arg(editor.executable));
        return;
    }

    if (!m_pictureEditWatcher) {
        m_pictureEditWatcher = new QFileSystemWatcher(this);
        connect(m_pictureEditWatcher, &QFileSystemWatcher::fileChanged, this,
                &MainWindow::pictureEditSaved);
    }
    m_pictureEdits.insert(path, PictureEdit{id, embedded, editor.name});
    if (!m_pictureEditWatcher->files().contains(path))
        m_pictureEditWatcher->addPath(path);

    showHint(QStringLiteral("Editing “%1” in %2 — save there (Ctrl+S) and it updates here.")
                 .arg(QFileInfo(path).completeBaseName(), editor.name));
}

void MainWindow::pictureEditSaved(const QString &path)
{
    // An editor writes a file in more than one step, and the first of them
    // truncates it — the Python app waits 400 ms for the same reason
    // (`pagecreator.py:12531`). Reading on the first signal gets a half-file
    // or no file at all.
    QTimer::singleShot(400, this, [this, path] {
        const PictureEdit edit = m_pictureEdits.value(path);
        if (edit.objectId.isEmpty())
            return;
        // A save that replaced the file rather than rewriting it takes the
        // watch with it, so the watch is put back before anything else.
        if (m_pictureEditWatcher && QFileInfo::exists(path)
            && !m_pictureEditWatcher->files().contains(path))
            m_pictureEditWatcher->addPath(path);
        if (!m_publication->object(edit.objectId)) {
            // The picture was deleted while the editor had it. Nothing to
            // update, and nothing to say either: deleting it was deliberate.
            m_pictureEdits.remove(path);
            return;
        }
        if (reimportEditedPicture(edit.objectId, path, edit.wasEmbedded))
            showHint(QStringLiteral("Picture updated from %1.").arg(edit.editorName));
    });
}

bool MainWindow::reimportEditedPicture(const QString &objectId, const QString &path,
                                       bool wasEmbedded)
{
    if (!QFileInfo::exists(path) || !m_publication->object(objectId))
        return false;

    // The decoded copy has to go, or the page redraws the bitmap that was
    // there before the edit — the same line updateChangedPictures() opens
    // with, and for the same reason.
    Pic::Store::instance().forget(path);
    QString error;
    m_undo->begin();
    if (!m_publication->relinkPicture(objectId, path, &error)) {
        m_undo->abandon();
        showHint(QStringLiteral("Could not read the saved picture: %1").arg(error));
        return false;
    }
    // Back the way it went out. Relinking first and embedding second is what
    // keeps the pan, the zoom, the crop and the filters — relink is the
    // operation that deliberately keeps them — and both halves are inside one
    // begin()/commit(), so it is one undo entry and not two.
    //
    // It embeds as a *new* asset rather than overwriting the one the picture
    // already had, and that is deliberate even though it leaves the previous
    // version in `assets()`. Asset keys are content-addressed, and
    // `Pic::Store::raw()` relies on exactly that to cache an embedded picture
    // with nothing to stat: "the source string already changes when the bits
    // do". Writing new bytes under the old key would satisfy that cache from
    // the copy decoded before the edit — the picture would come back and the
    // page would not show it.
    //
    // The cost is that the version before the edit stays in `assets()`, and
    // `toJson()` writes every asset, so it stays in the saved file too. That
    // is true of every embed here — Replace Picture and Convert to Picture
    // both leave the previous bytes behind in the same way — and collecting
    // unreferenced assets is a question about the model rather than about this
    // command, so this does not open it.
    if (wasEmbedded)
        m_publication->embedPicture(objectId);
    m_undo->commit(QStringLiteral("Edit in PAINTcanvas"));
    m_undo->breakMerge();
    if (m_imagesPanel)
        m_imagesPanel->refresh();
    return true;
}

void MainWindow::goToObject(const QString &objectId, int page)
{
    if (!m_publication || !m_canvas)
        return;
    if (page >= 0 && page < m_publication->pageCount()) {
        m_publication->setEditingMaster(QString());
        m_publication->setCurrentPageIndex(page);
    }
    m_canvas->setSelection({objectId});
    const PageObject *object = m_publication->object(objectId);
    if (object)
        m_canvas->centreOn(object->box.center());
}

void MainWindow::convertToPicture()
{
    if (!m_publication || !m_canvas || !m_undo)
        return;
    const QStringList selection = m_canvas->selection();
    if (selection.isEmpty())
        return;
    const QRectF area = m_publication->boundsOf(selection);
    if (area.isEmpty())
        return;

    // Rasterised at 300 dpi and embedded. Destructive by nature — that is what
    // "convert to a picture" means — so the undo entry is the only way back
    // and it is one entry.
    const double scale = 300.0 / 72.0;
    QImage image(QSize(qMax(1, int(qRound(area.width() * scale))),
                       qMax(1, int(qRound(area.height() * scale)))),
                 QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    Render::Options options;
    options.scale = scale;
    options.origin = -area.topLeft() * scale;
    options.frameEdges = false;
    options.flowIndicators = false;
    options.pageIndex = m_publication->currentPageIndex();
    for (const PageObject &object :
         m_publication->objectsInPaintOrder(m_publication->currentPageIndex()))
        if (selection.contains(object.id))
            Render::paintObject(p, m_publication, object, options);
    p.end();

    const QString uri = Pic::toDataUri(image);
    if (uri.isEmpty())
        return;

    m_undo->begin();
    m_publication->beginBulk();
    for (const QString &id : selection)
        m_publication->removeObject(id);
    PageObject picture;
    picture.type = ObjectType::Picture;
    picture.box = area;
    picture.source = QStringLiteral("asset:") + m_publication->addAsset(uri);
    picture.picture.link = Pic::Link::Embedded;
    picture.picture.pixelWidth = image.width();
    picture.picture.pixelHeight = image.height();
    const QString id = m_publication->addObject(picture);
    m_publication->endBulk();
    m_undo->commit(QStringLiteral("Convert to Picture"));
    m_undo->breakMerge();
    m_canvas->setSelection({id});
    showHint(QStringLiteral("Converted %1 object%2 to one embedded picture at 300 dpi. "
                            "Undo brings the objects back.")
                 .arg(selection.size())
                 .arg(selection.size() == 1 ? QString() : QStringLiteral("s")));
}

// ------------------------------------------------- §9.16–§9.20, the bars

bool MainWindow::wirePictureControl(const QString &rowId, const QString &label, QWidget *widget)
{
    if (!m_publication || !m_undo || !m_canvas)
        return false;

    const auto asButton = [widget] { return qobject_cast<QToolButton *>(widget); };
    const auto asCombo = [widget] { return qobject_cast<QComboBox *>(widget); };
    const auto asSpin = [widget] { return qobject_cast<QDoubleSpinBox *>(widget); };
    const auto asLabel = [widget] { return qobject_cast<QLabel *>(widget); };
    const auto asList = [widget] { return qobject_cast<QListWidget *>(widget); };
    const auto asText = [widget] { return qobject_cast<QLineEdit *>(widget); };

    const auto button = [&](auto &&handler) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        connect(b, &QToolButton::clicked, this, handler);
        return true;
    };
    /** A slider or spin box over one of the picture's own numbers. */
    const auto pictureSpin = [&](double value, double minimum, double maximum,
                                 const QString &suffix,
                                 const std::function<void(Pic::Settings &, double)> &set,
                                 const QString &name) {
        QDoubleSpinBox *s = asSpin();
        if (!s)
            return false;
        s->setRange(minimum, maximum);
        s->setSuffix(suffix);
        s->setValue(value);
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, set, name](double v) {
            m_canvas->editPicture([set, v](Pic::Settings &settings) { set(settings, v); }, name);
        });
        return true;
    };
    /** A toggle over one of the filter stack's switches. */
    const auto filterToggle = [&](Pic::FilterKind kind, const QString &name) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        const QString id = pictureTarget();
        const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
        bool on = false;
        if (object)
            for (const Pic::Filter &filter : object->picture.filters.filters)
                if (filter.kind == kind && filter.enabled)
                    on = true;
        b->setCheckable(true);
        b->setChecked(on);
        connect(b, &QToolButton::toggled, this, [this, kind, name](bool want) {
            m_canvas->editPicture(
                [kind, want](Pic::Settings &settings) {
                    for (int i = settings.filters.filters.size() - 1; i >= 0; --i)
                        if (settings.filters.filters.at(i).kind == kind)
                            settings.filters.filters.removeAt(i);
                    if (want)
                        settings.filters.filters.append(Pic::Filter::make(kind));
                },
                name);
        });
        return true;
    };
    /** A slider over one filter's one parameter, added to the stack when it is
     *  first moved and taken out again when it goes back to nothing. That is
     *  what makes §9.17's Brightness and Contrast sliders the same filters
     *  §14.16 lists rather than a second, parallel adjustment — parity G's
     *  "image adjustments on the context toolbar for the common cases". */
    const auto filterSlider = [&](Pic::FilterKind kind, const QString &name) {
        QDoubleSpinBox *s = asSpin();
        if (!s)
            return false;
        const Pic::FilterDefinition *d = Pic::filterDefinition(kind);
        if (!d || d->parameters.isEmpty())
            return false;
        const Pic::FilterParameter &parameter = d->parameters.first();
        s->setRange(parameter.minimum * 100, parameter.maximum * 100);
        s->setSuffix(parameter.unit.isEmpty() ? QString()
                                              : QStringLiteral(" ") + parameter.unit);
        const QString id = pictureTarget();
        const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
        double current = parameter.initial;
        if (object)
            for (const Pic::Filter &filter : object->picture.filters.filters)
                if (filter.kind == kind)
                    current = filter.value(0);
        s->setValue(current * 100);
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, kind, name](double v) {
            m_canvas->editPicture(
                [kind, v](Pic::Settings &settings) {
                    const double value = v / 100.0;
                    for (int i = settings.filters.filters.size() - 1; i >= 0; --i)
                        if (settings.filters.filters.at(i).kind == kind)
                            settings.filters.filters.removeAt(i);
                    if (!qFuzzyIsNull(value)) {
                        Pic::Filter filter = Pic::Filter::make(kind);
                        filter.setValue(0, value);
                        settings.filters.filters.append(filter);
                    }
                },
                name);
        });
        return true;
    };
    /** §9.17's Auto Levels and Auto Contrast, which differ by whether the
     *  gamma comes with the stretch and by nothing else.
     *
     *  Both write a `Levels` filter into the same stack the sliders beside them
     *  and §14.16's dialog use, so one click is one undo entry and three
     *  numbers to go back and change — not a second, destructive adjustment.
     *  The measurement is taken from the picture's own pixels with the stack
     *  applied *except* its Levels filter, and the new filter replaces that
     *  one: otherwise a second click would stretch an already-stretched
     *  picture and the button would mean something different each time. */
    const auto autoLevelsButton = [&](bool withGamma, const QString &name) {
        QToolButton *b = asButton();
        if (!b)
            return false;
        // Looked up here rather than read off the `picture` the other arms
        // use: that is declared after these lambdas, and `filterToggle` and
        // `filterSlider` above do the same.
        b->setEnabled(!pictureTarget().isEmpty());
        connect(b, &QToolButton::clicked, this, [this, withGamma, name] {
            const QString id = pictureTarget();
            const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
            if (!object)
                return;
            // A megapixel is plenty for a histogram, and decoding a
            // twenty-four-megapixel photograph to read one would stall the
            // window for as long as it took.
            const Pic::Bits bits =
                Doc::pictureBits(m_publication, *object, QSize(1024, 1024));
            if (bits.isNull()) {
                showHint(QStringLiteral("There is no picture here to measure."));
                return;
            }
            Pic::Stack without = object->picture.filters;
            for (int i = without.filters.size() - 1; i >= 0; --i)
                if (without.filters.at(i).kind == Pic::FilterKind::Levels)
                    without.filters.removeAt(i);
            const QImage measured = without.apply(bits.image);
            const Pic::Filter levels = withGamma ? Pic::autoLevels(measured)
                                                 : Pic::autoContrast(measured);
            if (levels.isIdentity()) {
                showHint(QStringLiteral("Nothing to do — this picture already runs from "
                                        "black to white."));
                return;
            }
            m_canvas->editPicture(
                [levels](Pic::Settings &settings) {
                    for (int i = settings.filters.filters.size() - 1; i >= 0; --i)
                        if (settings.filters.filters.at(i).kind == Pic::FilterKind::Levels)
                            settings.filters.filters.removeAt(i);
                    settings.filters.filters.append(levels);
                },
                name);
            showHint(QStringLiteral("%1. Photo Filters shows it as a Levels filter you can "
                                    "adjust; Ctrl+Z takes it off.")
                         .arg(name));
        });
        return true;
    };
    /** One of §9.18's four Crop spin boxes. */
    const auto cropSpin = [&](Qt::Edge edge) {
        QDoubleSpinBox *s = asSpin();
        if (!s)
            return false;
        const Units::Unit unit = m_publication->unit();
        s->setRange(-100000, 100000);
        s->setDecimals(Units::decimals(unit) + 1);
        s->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
        s->setValue(Units::fromPoints(m_canvas->cropAmount(edge), unit));
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, s, edge, unit](double v) {
            if (m_canvas->setCropAmount(edge, Units::pointsFrom(v, unit)))
                return;
            // Nothing changed: put the true amount back and say why, rather
            // than leave a number on the bar that the picture ignores.
            const double actual = Units::fromPoints(m_canvas->cropAmount(edge), unit);
            if (qAbs(actual - v) < 0.5 * std::pow(10.0, -s->decimals()))
                return;
            const QSignalBlocker quiet(s);
            s->setValue(actual);
            cropCommand([] { return false; },
                        m_canvas->cropMode() == CanvasView::CropMode::Content
                            ? QStringLiteral("The picture fills its frame, so there is nothing to "
                                             "slide. Zoom it in first, or turn Crop Mode off to "
                                             "crop the frame.")
                            : QStringLiteral("The frame cannot be cropped past the picture's "
                                             "edge, or down to nothing."));
        });
        return true;
    };
    /** A gallery of the Smart Shape set, for a frame shape or a crop
     *  outline. */
    const auto shapeGallery = [&](const std::function<void(const QString &)> &chose,
                                  bool withTrace) {
        QListWidget *list = asList();
        if (!list)
            return false;
        list->setViewMode(QListView::IconMode);
        if (withTrace) {
            auto *item = new QListWidgetItem(QStringLiteral("Trace"), list);
            item->setData(Qt::UserRole, QStringLiteral("trace"));
        }
        for (const Doc::Shapes::Definition &d : Doc::Shapes::all()) {
            auto *item = new QListWidgetItem(d.name, list);
            item->setData(Qt::UserRole, d.id);
        }
        connect(list, &QListWidget::itemActivated, this,
                [chose](QListWidgetItem *item) { chose(item->data(Qt::UserRole).toString()); });
        connect(list, &QListWidget::itemClicked, this,
                [chose](QListWidgetItem *item) { chose(item->data(Qt::UserRole).toString()); });
        return true;
    };

    const QString target = pictureTarget();
    const PageObject *picture = target.isEmpty() ? nullptr : m_publication->object(target);

    // --- §9.16, the Picture Frame bar ---
    if (rowId == QLatin1String("picture-frame")) {
        if (label == QLatin1String("Frame Shape"))
            return shapeGallery(
                [this](const QString &id) {
                    m_canvas->setFrameShape(id);
                    const QString target = pictureTarget();
                    if (target.isEmpty())
                        return;
                    // With a frame selected the gallery reshapes it, which is
                    // what a gallery on a selection-driven bar has to do.
                    const PageObject *object = m_publication->object(target);
                    if (!object)
                        return;
                    PageObject edited = *object;
                    edited.shapeId = id == QLatin1String("rectangle") ? QString() : id;
                    edited.shapeParameters =
                        edited.shapeId.isEmpty() ? QVector<double>()
                                                 : Doc::Shapes::defaults(edited.shapeId);
                    m_undo->begin();
                    m_publication->updateObject(edited);
                    m_undo->commit(QStringLiteral("Frame Shape"));
                    m_undo->breakMerge();
                },
                false);
        if (label == QLatin1String("Photo Border")) {
            QListWidget *list = asList();
            if (!list)
                return false;
            // The installed photo-based borders, which already exist: they are
            // `Pic::borderTextures()`, the Line panel picks from the same list,
            // and `Ink::Border` is what an object carries. Nothing new to model
            // — this gallery was the one surface that never reached them.
            list->setViewMode(QListView::ListMode);
            list->setFlow(QListView::LeftToRight);
            list->setFixedHeight(Tokens::px(QStringLiteral("field-h"), 22));
            auto *none = new QListWidgetItem(QStringLiteral("None"), list);
            none->setData(Qt::UserRole, QString());
            for (const Pic::Texture &border : Pic::borderTextures()) {
                auto *item = new QListWidgetItem(border.name, list);
                item->setToolTip(QStringLiteral("%1 — %2").arg(border.category, border.name));
                item->setData(Qt::UserRole, border.key);
            }
            for (int i = 0; i < list->count(); ++i) {
                const QString key = list->item(i)->data(Qt::UserRole).toString();
                if (key == (picture ? picture->border.name : QString())) {
                    list->setCurrentRow(i);
                    break;
                }
            }
            connect(list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
                if (!item)
                    return;
                const QString id = pictureTarget();
                if (id.isEmpty()) {
                    showHint(QStringLiteral("Select a frame, then pick a border for it."));
                    return;
                }
                const PageObject *object = m_publication->object(id);
                if (!object)
                    return;
                const QStringList targets = {id};
                Ink::Border border = object->border;
                border.name = item->data(Qt::UserRole).toString();
                // A border being given a design needs a colour, the same rule
                // the Line panel applies when it fills this field in.
                if (border.isSet() && !border.colour.isSet())
                    border.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
                m_undo->begin();
                if (m_publication->setObjectBorder(targets, border) > 0) {
                    m_undo->commit(QStringLiteral("Photo Border"));
                    m_undo->breakMerge();
                } else {
                    m_undo->abandon();
                }
            });
            return true;
        }
        if (label == QLatin1String("Save as Frame Shape")) {
            return button([this] {
                const QString target = pictureTarget();
                if (target.isEmpty()) {
                    showHint(QStringLiteral("Select the frame you want to keep first."));
                    return;
                }
                bool ok = false;
                const QString name = QInputDialog::getText(
                    this, QStringLiteral("Save as Frame Shape"), QStringLiteral("Call it:"),
                    QLineEdit::Normal, QStringLiteral("My frame"), &ok);
                if (!ok || name.trimmed().isEmpty())
                    return;
                // Kept the way every other "save this for next time" in the
                // application keeps things — as a design in My Designs, which
                // is machine-wide and already browsable under Picture Frames'
                // neighbour category. A second store for frames alone would be
                // a second thing to load, save and keep in step.
                QString error;
                const Asset::Design design =
                    Asset::fromPage(m_publication, m_publication->currentPageIndex(), {target});
                if (Asset::addToMyDesigns(name.trimmed(), design, &error).isEmpty()) {
                    QMessageBox::warning(this, QStringLiteral("Save as Frame Shape"), error);
                    return;
                }
                if (m_assetsPanel) {
                    m_assetsPanel->showCategory(Asset::Category::MyDesigns);
                    m_assetsPanel->refresh();
                }
                showHint(QStringLiteral("Kept in My Designs — it is there in every "
                                        "publication."));
            });
        }
        if (label == QLatin1String("Frame Properties"))
            return button([this] {
                PictureDialogs::frameProperties(this, m_publication, m_undo, pictureTarget());
            });
        if (label == QLatin1String("Scaling")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(false);
            for (Pic::Fit fit : {Pic::Fit::ScaleToMinimum, Pic::Fit::ScaleToMaximum,
                                 Pic::Fit::StretchToFit, Pic::Fit::NoScale})
                c->addItem(Pic::fitName(fit), int(fit));
            c->setCurrentIndex(c->findData(int(picture ? picture->picture.fit
                                                       : Pic::Fit::ScaleToMaximum)));
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                const Pic::Fit fit = Pic::Fit(c->itemData(index).toInt());
                m_canvas->editPicture([fit](Pic::Settings &s) { s.fit = fit; },
                                      QStringLiteral("Picture Scaling"));
            });
            return true;
        }
        if (label == QLatin1String("Horizontal Alignment")
            || label == QLatin1String("Vertical Alignment")) {
            // Each of the two is three radio buttons in the specification, and
            // the vocabulary gives them one widget each; cycling through the
            // three on click is the honest single-button reading.
            const bool horizontal = label.startsWith(QLatin1String("Horizontal"));
            return button([this, horizontal] {
                m_canvas->editPicture(
                    [horizontal](Pic::Settings &s) {
                        if (horizontal) {
                            const Qt::Alignment vertical =
                                s.alignment & Qt::AlignVertical_Mask;
                            Qt::Alignment next = Qt::AlignHCenter;
                            if (s.alignment & Qt::AlignHCenter)
                                next = Qt::AlignRight;
                            else if (s.alignment & Qt::AlignRight)
                                next = Qt::AlignLeft;
                            s.alignment = next | vertical;
                        } else {
                            const Qt::Alignment across =
                                s.alignment & Qt::AlignHorizontal_Mask;
                            Qt::Alignment next = Qt::AlignVCenter;
                            if (s.alignment & Qt::AlignVCenter)
                                next = Qt::AlignBottom;
                            else if (s.alignment & Qt::AlignBottom)
                                next = Qt::AlignTop;
                            s.alignment = across | next;
                        }
                    },
                    QStringLiteral("Picture Alignment"));
            });
        }
        if (label == QLatin1String("Insert Picture"))
            return button([this] { insertPicture(); });
        if (label == QLatin1String("Picture from Library"))
            return button([this] { insertPictureFromLibrary(); });
        if (label == QLatin1String("AutoFlow Pictures"))
            return button([this] { autoFlowPictures(); });
        return false;
    }

    // --- §9.17, the Picture bar ---
    if (rowId == QLatin1String("picture")) {
        if (label == QLatin1String("Link State")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(picture && picture->picture.isEmbedded());
            b->setToolTip(Hints::tipFor(label));
            connect(b, &QToolButton::toggled, this, [this](bool embed) {
                const QString id = pictureTarget();
                if (id.isEmpty())
                    return;
                m_undo->begin();
                bool changed = false;
                if (embed) {
                    changed = m_publication->embedPicture(id);
                } else {
                    // Going the other way needs somewhere to put the file,
                    // which is a question rather than a toggle — so the
                    // Extract dialog is what unlinks.
                    const QString path = QFileDialog::getSaveFileName(
                        this, QStringLiteral("Write the picture out and link to it"),
                        Pic::sharedFolder(Pic::SharedFolder::Pictures), Pic::saveFilter());
                    if (!path.isEmpty())
                        changed = m_publication->extractPicture(id, path);
                }
                if (changed)
                    m_undo->commit(embed ? QStringLiteral("Embed Picture")
                                         : QStringLiteral("Extract Picture"));
                else
                    m_undo->abandon();
                m_undo->breakMerge();
                refreshContextToolbar();
            });
            return true;
        }
        if (label == QLatin1String("Resolution")) {
            QLabel *l = asLabel();
            if (!l)
                return false;
            const double dpi = m_canvas->pictureDpi();
            if (dpi <= 0) {
                l->setText(QStringLiteral("—"));
                return true;
            }
            l->setText(QStringLiteral("%1 dpi").arg(qRound(dpi)));
            // The specification's own thresholds: a warning below 150 and a
            // problem below 96 (§9.17).
            const QColor colour = dpi < 96 ? Tokens::colour(QStringLiteral("danger"))
                                           : (dpi < 150 ? Tokens::colour(QStringLiteral("warn"))
                                                        : QColor());
            if (colour.isValid())
                l->setStyleSheet(QStringLiteral("color: %1").arg(colour.name()));
            l->setToolTip(dpi < 96
                              ? QStringLiteral("Too coarse to print at this size")
                              : (dpi < 150 ? QStringLiteral("Low for print at this size")
                                           : QStringLiteral("Fine for print at this size")));
            return true;
        }
        if (label == QLatin1String("Brightness"))
            return filterSlider(Pic::FilterKind::Brightness, QStringLiteral("Brightness"));
        if (label == QLatin1String("Contrast"))
            return filterSlider(Pic::FilterKind::Contrast, QStringLiteral("Contrast"));
        if (label == QLatin1String("Greyscale"))
            return filterToggle(Pic::FilterKind::Greyscale, QStringLiteral("Greyscale"));
        if (label == QLatin1String("Auto Levels"))
            return autoLevelsButton(true, QStringLiteral("Auto Levels"));
        if (label == QLatin1String("Auto Contrast"))
            return autoLevelsButton(false, QStringLiteral("Auto Contrast"));
        if (label == QLatin1String("Opacity")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 100);
            s->setSuffix(QStringLiteral("%"));
            s->setValue((picture ? picture->opacity : 1.0) * 100.0);
            connect(s, &QDoubleSpinBox::valueChanged, this, [this](double v) {
                // Opacity is the object's, not the picture's: every object has
                // one and it belongs to section H.
                const QString id = pictureTarget();
                const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
                if (!object)
                    return;
                PageObject edited = *object;
                edited.opacity = qBound(0.0, v / 100.0, 1.0);
                m_undo->begin();
                m_publication->updateObject(edited);
                m_undo->commit(QStringLiteral("Picture Opacity"),
                               QStringLiteral("opacity:") + id);
            });
            return true;
        }
        if (label == QLatin1String("Pan Within Frame")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->panWithinFrame());
            connect(b, &QToolButton::toggled, this,
                    [this](bool on) { m_canvas->setPanWithinFrame(on); });
            return true;
        }
        if (label == QLatin1String("Zoom Within Frame"))
            return pictureSpin(
                (picture ? picture->picture.zoom : 1.0) * 100.0, 100, 800,
                QStringLiteral("%"),
                [](Pic::Settings &s, double v) { s.zoom = qBound(1.0, v / 100.0, 8.0); },
                QStringLiteral("Zoom Within Frame"));
        if (label == QLatin1String("Replace Picture"))
            return button([this] { insertPicture(); });
        if (label == QLatin1String("Relink")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setEnabled(picture && !picture->picture.isEmbedded());
            connect(b, &QToolButton::clicked, this, [this] {
                const QString id = pictureTarget();
                const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
                if (!object)
                    return;
                const QString path = QFileDialog::getOpenFileName(
                    this, QStringLiteral("Relink this picture"),
                    QFileInfo(object->source).absolutePath(), Pic::openFilter());
                if (path.isEmpty())
                    return;
                QString error;
                m_undo->begin();
                if (m_publication->relinkPicture(id, path, &error))
                    m_undo->commit(QStringLiteral("Relink Picture"));
                else {
                    m_undo->abandon();
                    QMessageBox::warning(this, QStringLiteral("Relink"), error);
                }
                m_undo->breakMerge();
            });
            return true;
        }
        if (label == QLatin1String("Square Crop"))
            return button([this] { setTool(QStringLiteral("square-crop")); });
        if (label == QLatin1String("Irregular Crop"))
            return button([this] { setTool(QStringLiteral("irregular-crop")); });
        if (label == QLatin1String("Crop to Shape")) {
            // The Arrange menu's Crop to Shape is the boolean operation on two
            // objects; this is the picture's own crop outline taking a shape,
            // which is the same words meaning a different thing — so it is
            // §9.19's outline rather than arrange.crop-to-shape.
            return button([this] {
                cropCommand([this] { return m_canvas->setCropOutline(QStringLiteral("ellipse")); },
                            QStringLiteral("This picture cannot take a crop outline."));
            });
        }
        if (label == QLatin1String("Remove Crop"))
            return button([this] { removeCropCommand(); });
        if (label == QLatin1String("Straighten"))
            return pictureSpin(
                picture ? picture->picture.straighten : 0.0, -45, 45, QStringLiteral("°"),
                [](Pic::Settings &s, double v) { s.straighten = qBound(-45.0, v, 45.0); },
                QStringLiteral("Straighten"));
        if (label == QLatin1String("Red-eye"))
            return filterToggle(Pic::FilterKind::RedEye, QStringLiteral("Red-eye"));
        if (label == QLatin1String("Spot Repair")) {
            // Spot repair is a brushed blur: the blemish is replaced by what
            // is around it. Armed here and painted in Photo Filters, which is
            // where the brush lives — rather than a second brush on the canvas
            // that would have to be told about masks all over again.
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            const QString id = pictureTarget();
            const PageObject *object = id.isEmpty() ? nullptr : m_publication->object(id);
            bool armed = false;
            if (object)
                for (const Pic::Filter &filter : object->picture.filters.filters)
                    if (filter.kind == Pic::FilterKind::Blur && !filter.mask.isWholePicture())
                        armed = true;
            b->setChecked(armed);
            connect(b, &QToolButton::toggled, this, [this](bool on) {
                if (!on) {
                    m_canvas->editPicture(
                        [](Pic::Settings &s) {
                            for (int i = s.filters.filters.size() - 1; i >= 0; --i)
                                if (s.filters.filters.at(i).kind == Pic::FilterKind::Blur
                                    && !s.filters.filters.at(i).mask.isWholePicture())
                                    s.filters.filters.removeAt(i);
                        },
                        QStringLiteral("Spot Repair"));
                    return;
                }
                m_canvas->editPicture(
                    [](Pic::Settings &s) {
                        Pic::Filter repair = Pic::Filter::make(Pic::FilterKind::Blur);
                        repair.setValue(0, 8);
                        // An empty mask with "empty means nowhere" is a filter
                        // waiting to be painted: it changes nothing until a
                        // spot is brushed.
                        repair.mask.emptyIsEverywhere = false;
                        s.filters.filters.append(repair);
                    },
                    QStringLiteral("Spot Repair"));
                editInPhotoFilters();
                refreshContextToolbar();
            });
            return true;
        }
        if (label == QLatin1String("Magic Eraser"))
            return button([this] { magicEraser(); });
        if (label == QLatin1String("Magic Expand"))
            return button([this] { magicExpand(); });
        if (label == QLatin1String("Upscale"))
            return button([this] { upscalePicture(); });
        if (label == QLatin1String("Magic Grab"))
            return button([this] { magicGrab(); });
        if (label == QLatin1String("Cutout"))
            return button([this] { editInCutout(); });
        if (label == QLatin1String("Photo Filters"))
            return button([this] { editInPhotoFilters(); });
        if (label == QLatin1String("Edit in PAINTcanvas"))
            return button([this] { editInPaintCanvas(); });
        if (label == QLatin1String("Export as Picture"))
            return button([this] { exportPictureDialog(); });
        return false;
    }

    // --- §9.18, the Square Crop bar ---
    if (rowId == QLatin1String("square-crop")) {
        if (label == QLatin1String("Crop Mode")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(m_canvas->cropMode() == CanvasView::CropMode::Content);
            b->setToolTip(QStringLiteral("Crop the frame, or crop the content"));
            connect(b, &QToolButton::toggled, this, [this](bool content) {
                m_canvas->setCropMode(content ? CanvasView::CropMode::Content
                                              : CanvasView::CropMode::Frame);
            });
            return true;
        }
        if (label == QLatin1String("Aspect")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(false);
            c->addItem(QStringLiteral("Free"), 0.0);
            c->addItem(QStringLiteral("Square"), 1.0);
            c->addItem(QStringLiteral("4:3"), 4.0 / 3.0);
            c->addItem(QStringLiteral("3:2"), 3.0 / 2.0);
            c->addItem(QStringLiteral("16:9"), 16.0 / 9.0);
            // Original is the picture's own aspect, which is the one value
            // that depends on what is selected.
            double original = 0.0;
            if (picture && picture->picture.pixelHeight > 0)
                original = double(picture->picture.pixelWidth)
                    / double(picture->picture.pixelHeight);
            c->addItem(QStringLiteral("Original"), original);
            connect(c, &QComboBox::activated, this, [this, c](int index) {
                m_canvas->setCropAspect(c->itemData(index).toDouble());
            });
            return true;
        }
        if (label == QLatin1String("Feather"))
            return pictureSpin(
                picture ? picture->picture.cropFeather : 0.0, 0, 100, QStringLiteral(" pt"),
                [](Pic::Settings &s, double v) { s.cropFeather = qBound(0.0, v, 100.0); },
                QStringLiteral("Crop Feather"));
        if (label == QLatin1String("Crop Left"))
            return cropSpin(Qt::LeftEdge);
        if (label == QLatin1String("Crop Right"))
            return cropSpin(Qt::RightEdge);
        if (label == QLatin1String("Crop Top"))
            return cropSpin(Qt::TopEdge);
        if (label == QLatin1String("Crop Bottom"))
            return cropSpin(Qt::BottomEdge);
        if (label == QLatin1String("Irregular Crop"))
            return button([this] { setTool(QStringLiteral("irregular-crop")); });
        if (label == QLatin1String("Remove Crop"))
            return button([this] { removeCropCommand(); });
        if (label == QLatin1String("Edit Wrap Outline"))
            return button([this] {
                cropCommand(
                    [this] {
                        const QString id = pictureTarget();
                        const PageObject *object =
                            id.isEmpty() ? nullptr : m_publication->object(id);
                        if (!object || object->wrap.outline.isEmpty())
                            return false;
                        m_canvas->beginWrapOutlineEdit(id);
                        return true;
                    },
                    QStringLiteral("This picture has no wrap outline yet. Turn its text wrap "
                                   "on, or use the Irregular Crop bar's Copy to Wrap Outline."));
            });
        return false;
    }

    // --- §9.19, the Irregular Crop bar ---
    if (rowId == QLatin1String("irregular-crop")) {
        if (label == QLatin1String("Outline Preset"))
            return shapeGallery([this](const QString &id) { m_canvas->setCropOutline(id); },
                                true);
        if (label == QLatin1String("Feather"))
            return pictureSpin(
                picture ? picture->picture.cropFeather : 0.0, 0, 100, QStringLiteral(" pt"),
                [](Pic::Settings &s, double v) { s.cropFeather = qBound(0.0, v, 100.0); },
                QStringLiteral("Crop Feather"));
        if (label == QLatin1String("Reset Outline"))
            return button([this] {
                cropCommand([this] { return m_canvas->resetCropOutline(); },
                            QStringLiteral("This picture cannot take a crop outline."));
            });
        if (label == QLatin1String("Remove Crop"))
            return button([this] { removeCropCommand(); });
        if (label == QLatin1String("Copy to Wrap Outline"))
            return button([this] {
                cropCommand([this] { return m_canvas->copyCropToWrapOutline(); },
                            QStringLiteral("This picture has no crop outline to copy."));
            });
        return false;
    }

    // --- §9.20, the QR Code bar ---
    if (rowId == QLatin1String("qr-code")) {
        const QStringList selection = m_canvas->selection();
        const PageObject *code = selection.size() == 1 ? m_publication->object(selection.first())
                                                       : nullptr;
        if (code && code->type != ObjectType::QrCode)
            code = nullptr;
        const QString codeId = code ? code->id : QString();

        /** Change the selected code's settings as one undo entry. */
        const auto editCode = [this, codeId](const std::function<void(Pic::QrSettings &)> &change,
                                             const QString &name) {
            if (codeId.isEmpty())
                return;
            const PageObject *object = m_publication->object(codeId);
            if (!object)
                return;
            Pic::QrSettings settings = object->qr;
            change(settings);
            QString error;
            m_undo->begin();
            if (m_publication->setQrSettings(codeId, settings, &error))
                m_undo->commit(name);
            else {
                m_undo->abandon();
                showHint(error);
            }
            m_undo->breakMerge();
        };

        if (label == QLatin1String("Code Type")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(false);
            for (Pic::QrType kind : Pic::qrTypes())
                c->addItem(Pic::qrTypeName(kind), int(kind));
            c->setCurrentIndex(c->findData(int(code ? code->qr.content.type
                                                    : Pic::QrType::InternetPage)));
            connect(c, &QComboBox::activated, this, [editCode, c](int index) {
                const Pic::QrType kind = Pic::QrType(c->itemData(index).toInt());
                editCode([kind](Pic::QrSettings &s) { s.content.type = kind; },
                         QStringLiteral("QR Code Type"));
            });
            return true;
        }
        if (label == QLatin1String("Content")) {
            QLineEdit *e = asText();
            if (!e)
                return false;
            const bool single = code && Pic::QrContent::isSingleField(code->qr.content.type);
            e->setEnabled(single);
            if (code) {
                const QStringList names = Pic::QrContent::fieldsFor(code->qr.content.type);
                e->setPlaceholderText(names.value(0));
                if (single)
                    e->setText(code->qr.content.fields.value(names.value(0)));
                else
                    e->setPlaceholderText(QStringLiteral("Several fields — use Edit Content"));
            }
            connect(e, &QLineEdit::editingFinished, this, [this, editCode, e, codeId] {
                if (codeId.isEmpty())
                    return;
                const PageObject *object = m_publication->object(codeId);
                if (!object)
                    return;
                const QStringList names = Pic::QrContent::fieldsFor(object->qr.content.type);
                if (names.size() != 1)
                    return;
                const QString field = names.first();
                const QString value = e->text();
                editCode([field, value](Pic::QrSettings &s) {
                    s.content.fields.insert(field, value);
                }, QStringLiteral("QR Code Content"));
            });
            return true;
        }
        if (label == QLatin1String("Edit Content"))
            return button([this, codeId] {
                if (codeId.isEmpty())
                    return;
                PictureDialogs::qrContent(this, m_publication, m_undo, codeId);
                refreshContextToolbar();
            });
        if (label == QLatin1String("Error Correction")) {
            QComboBox *c = asCombo();
            if (!c)
                return false;
            c->setEditable(false);
            for (Pic::QrEcc level :
                 {Pic::QrEcc::Low, Pic::QrEcc::Medium, Pic::QrEcc::Quartile, Pic::QrEcc::High})
                c->addItem(Pic::qrEccName(level), int(level));
            c->setCurrentIndex(c->findData(int(code ? code->qr.ecc : Pic::QrEcc::Medium)));
            connect(c, &QComboBox::activated, this, [editCode, c](int index) {
                const Pic::QrEcc level = Pic::QrEcc(c->itemData(index).toInt());
                editCode([level](Pic::QrSettings &s) { s.ecc = level; },
                         QStringLiteral("QR Error Correction"));
            });
            return true;
        }
        if (label == QLatin1String("Quiet Zone")) {
            QDoubleSpinBox *s = asSpin();
            if (!s)
                return false;
            s->setRange(0, 8);
            s->setDecimals(0);
            s->setValue(code ? code->qr.quietZone : 4);
            connect(s, &QDoubleSpinBox::valueChanged, this, [editCode](double v) {
                const int modules = qBound(0, int(qRound(v)), 8);
                editCode([modules](Pic::QrSettings &s) { s.quietZone = modules; },
                         QStringLiteral("QR Quiet Zone"));
            });
            return true;
        }
        if (label == QLatin1String("Foreground") || label == QLatin1String("Background")) {
            const bool foreground = label == QLatin1String("Foreground");
            return button([this, editCode, foreground] {
                const QColor chosen = QColorDialog::getColor(
                    foreground ? Qt::black : Qt::white, this,
                    foreground ? QStringLiteral("Foreground") : QStringLiteral("Background"));
                if (!chosen.isValid())
                    return;
                editCode([foreground, chosen](Pic::QrSettings &s) {
                    if (foreground)
                        s.foreground = Ink::Colour::fromQColor(chosen);
                    else
                        s.background = Ink::Colour::fromQColor(chosen);
                }, QStringLiteral("QR Code Colour"));
            });
        }
        if (label == QLatin1String("Lock Square")) {
            QToolButton *b = asButton();
            if (!b)
                return false;
            b->setCheckable(true);
            b->setChecked(code ? code->qr.lockSquare : true);
            connect(b, &QToolButton::toggled, this, [editCode](bool on) {
                editCode([on](Pic::QrSettings &s) { s.lockSquare = on; },
                         QStringLiteral("QR Lock Square"));
            });
            return true;
        }
        return false;
    }

    // §9.26–§9.28 and §9.34: the fill, transparency, shadow and Instant 3D
    // bars (MainWindowColour.cpp).
    return wireColourControl(rowId, label, widget);
}

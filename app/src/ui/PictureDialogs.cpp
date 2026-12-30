#include "PictureDialogs.h"

#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../pic/AiImage.h"
#include "../pic/Inpaint.h"
#include "../pic/PictureLibrary.h"
#include "../pic/Segment.h"
#include "../pic/SelectionMask.h"
#include "../pic/Upscale.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace PictureDialogs {

namespace {

QDialogButtonBox *okCancel(QDialog *dialog)
{
    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

/** The picture a dialog is about, or nullptr. */
const Doc::PageObject *pictureAt(Doc::Publication *publication, const QString &id)
{
    if (!publication)
        return nullptr;
    const Doc::PageObject *object = publication->object(id);
    if (!object)
        return nullptr;
    if (object->type != Doc::ObjectType::Picture && object->type != Doc::ObjectType::Pdf)
        return nullptr;
    return object;
}

/** Write @a settings back onto @a id as one undo entry. */
bool commit(Doc::Publication *publication, Doc::UndoStack *undo, const QString &id,
            const Pic::Settings &settings, const QString &name)
{
    const Doc::PageObject *object = publication ? publication->object(id) : nullptr;
    if (!object || !undo)
        return false;
    if (settings.toJson() == object->picture.toJson())
        return false;
    Doc::PageObject edited = *object;
    edited.picture = settings;
    undo->begin();
    publication->updateObject(edited);
    undo->commit(name);
    undo->breakMerge();
    return true;
}

/** The two alt-text controls (JAN-1087), added to @a form: the words, and
 *  Decorative, which empties and greys the words while it is ticked. */
struct AltFields
{
    QPlainTextEdit *text = nullptr;
    QCheckBox *decorative = nullptr;
};

AltFields addAltFields(QDialog *dialog, QFormLayout *form, const QString &text, bool decorative)
{
    AltFields fields;
    fields.text = new QPlainTextEdit(dialog);
    fields.text->setObjectName(QStringLiteral("altText"));
    fields.text->setPlaceholderText(
        QStringLiteral("Say what the picture shows, as you would to someone on the phone."));
    fields.text->setToolTip(QStringLiteral("Read aloud by a screen reader in place of the "
                                           "picture, and written into a tagged PDF."));
    fields.text->setPlainText(text);
    fields.text->setTabChangesFocus(true);
    fields.text->setMaximumHeight(90);
    form->addRow(QStringLiteral("Alt text"), fields.text);

    fields.decorative = new QCheckBox(QStringLiteral("Decorative — nothing to describe"), dialog);
    fields.decorative->setObjectName(QStringLiteral("altDecorative"));
    fields.decorative->setToolTip(QStringLiteral("A rule, a border or a flourish: a screen "
                                                 "reader skips it and Preflight does not ask "
                                                 "for alt text."));
    fields.decorative->setChecked(decorative);
    fields.text->setEnabled(!decorative);
    QObject::connect(fields.decorative, &QCheckBox::toggled, fields.text,
                     [edit = fields.text](bool on) { edit->setEnabled(!on); });
    form->addRow(QString(), fields.decorative);
    return fields;
}

/** A swatch button that opens a colour dialog. */
QToolButton *colourButton(QWidget *parent, const QColor &initial,
                          const std::function<void(const QColor &)> &set)
{
    auto *button = new QToolButton(parent);
    button->setFixedSize(26, 22);
    const auto paint = [button](const QColor &colour) {
        QPixmap pixmap(20, 16);
        pixmap.fill(colour.isValid() ? colour : QColor(Qt::transparent));
        button->setIcon(QIcon(pixmap));
    };
    paint(initial);
    QObject::connect(button, &QToolButton::clicked, button, [button, paint, set] {
        const QColor chosen = QColorDialog::getColor(Qt::white, button, QStringLiteral("Colour"));
        if (chosen.isValid()) {
            paint(chosen);
            set(chosen);
        }
    });
    return button;
}

/** A preview that paints a picture and lets a brush be dragged over it.
 *
 *  One widget serves both §14.15 and §14.16, because "see the picture and
 *  paint on part of it" is the same job in both. What differs is which mask
 *  the strokes go into, which the caller supplies.
 */
class BrushPreview : public QWidget
{
public:
    BrushPreview(const QImage &picture, QWidget *parent)
        : QWidget(parent)
        , m_picture(picture)
    {
        setMinimumSize(320, 240);
        setObjectName(QStringLiteral("brushPreview"));
        setCursor(Qt::CrossCursor);
    }

    /** What to draw: the processed picture, recomputed by the caller whenever
     *  a control moves. */
    void setPreview(const QImage &image)
    {
        m_preview = image;
        update();
    }
    /** Where a stroke goes, or nullptr for a preview with no brush. */
    void setTarget(Pic::Mask *mask) { m_mask = mask; }
    void setBrush(double radius, bool add)
    {
        m_radius = radius;
        m_add = add;
    }
    /** Called after every stroke, so the caller can re-run the preview. */
    std::function<void()> onStroke;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(0xf2, 0xf4, 0xf6));
        const QImage &image = m_preview.isNull() ? m_picture : m_preview;
        if (image.isNull())
            return;
        m_drawn = fitted(image.size());
        // A chequerboard under the picture, so that transparency a cutout has
        // made reads as transparency rather than as white.
        const int square = 8;
        for (int y = 0; y * square < m_drawn.height(); ++y)
            for (int x = 0; x * square < m_drawn.width(); ++x)
                if ((x + y) % 2)
                    p.fillRect(QRectF(m_drawn.left() + x * square, m_drawn.top() + y * square,
                                      square, square),
                               QColor(0xe2, 0xe6, 0xea));
        p.drawImage(m_drawn, image);
    }

    void mousePressEvent(QMouseEvent *event) override { stroke(event, true); }
    void mouseMoveEvent(QMouseEvent *event) override { stroke(event, false); }
    void mouseReleaseEvent(QMouseEvent *) override
    {
        if (m_stroking && onStroke)
            onStroke();
        m_stroking = false;
    }

private:
    QRectF fitted(const QSize &size) const
    {
        QSizeF scaled(size);
        scaled.scale(rect().size(), Qt::KeepAspectRatio);
        QRectF out(QPointF(0, 0), scaled);
        out.moveCenter(rect().center());
        return out;
    }

    void stroke(QMouseEvent *event, bool begin)
    {
        if (!m_mask || m_drawn.isEmpty())
            return;
        if (!(event->buttons() & Qt::LeftButton))
            return;
        // Normalised, because that is what a mask stores: the strokes have to
        // mean the same thing at this preview's size and at the picture's own.
        const QPointF at((event->position().x() - m_drawn.left()) / m_drawn.width(),
                         (event->position().y() - m_drawn.top()) / m_drawn.height());
        if (at.x() < 0 || at.y() < 0 || at.x() > 1 || at.y() > 1)
            return;
        if (begin || m_mask->strokes.isEmpty() || !m_stroking) {
            Pic::Stroke s;
            s.radius = m_radius;
            s.add = m_add;
            s.points << at;
            m_mask->strokes.append(s);
            m_stroking = true;
        } else {
            m_mask->strokes.last().points << at;
        }
        if (onStroke)
            onStroke();
    }

    QImage m_picture;
    QImage m_preview;
    Pic::Mask *m_mask = nullptr;
    mutable QRectF m_drawn;
    double m_radius = 0.06;
    bool m_add = true;
    bool m_stroking = false;
};

} // namespace

// ------------------------------------------- §14.7 Picture Frame Properties

bool frameProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                     const QString &objectId)
{
    const Doc::PageObject *object = pictureAt(publication, objectId);
    if (!object)
        return false;
    Pic::Settings settings = object->picture;
    const QSizeF natural = Doc::pictureNaturalSize(publication, *object);
    const QRectF frame(QPointF(0, 0), object->box.normalized().size());

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pictureFramePropertiesDialog"));
    dialog.setWindowTitle(QStringLiteral("Picture Frame Properties"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *scaling = new QComboBox(&dialog);
    scaling->setObjectName(QStringLiteral("frameScaling"));
    for (Pic::Fit fit : {Pic::Fit::ScaleToMinimum, Pic::Fit::ScaleToMaximum,
                         Pic::Fit::StretchToFit, Pic::Fit::NoScale})
        scaling->addItem(Pic::fitName(fit), int(fit));
    scaling->setCurrentIndex(scaling->findData(int(settings.fit)));
    form->addRow(QStringLiteral("Scaling"), scaling);

    auto *horizontal = new QComboBox(&dialog);
    horizontal->setObjectName(QStringLiteral("frameHorizontal"));
    horizontal->addItem(QStringLiteral("Left"), int(Qt::AlignLeft));
    horizontal->addItem(QStringLiteral("Centre"), int(Qt::AlignHCenter));
    horizontal->addItem(QStringLiteral("Right"), int(Qt::AlignRight));
    horizontal->setCurrentIndex(settings.alignment & Qt::AlignLeft
                                    ? 0
                                    : (settings.alignment & Qt::AlignRight ? 2 : 1));
    form->addRow(QStringLiteral("Horizontal alignment"), horizontal);

    auto *vertical = new QComboBox(&dialog);
    vertical->setObjectName(QStringLiteral("frameVertical"));
    vertical->addItem(QStringLiteral("Top"), int(Qt::AlignTop));
    vertical->addItem(QStringLiteral("Middle"), int(Qt::AlignVCenter));
    vertical->addItem(QStringLiteral("Bottom"), int(Qt::AlignBottom));
    vertical->setCurrentIndex(settings.alignment & Qt::AlignTop
                                  ? 0
                                  : (settings.alignment & Qt::AlignBottom ? 2 : 1));
    form->addRow(QStringLiteral("Vertical alignment"), vertical);

    auto *zoom = new QDoubleSpinBox(&dialog);
    zoom->setObjectName(QStringLiteral("frameZoom"));
    zoom->setRange(100, 800);
    zoom->setSuffix(QStringLiteral("%"));
    zoom->setValue(settings.zoom * 100.0);
    form->addRow(QStringLiteral("Zoom within frame"), zoom);

    const Units::Unit unit = publication->unit();
    const auto panField = [&](double points) {
        auto *spin = new QDoubleSpinBox(&dialog);
        spin->setDecimals(Units::decimals(unit) + 1);
        spin->setRange(-100000, 100000);
        spin->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
        spin->setValue(Units::fromPoints(points, unit));
        return spin;
    };
    auto *panX = panField(settings.pan.x());
    panX->setObjectName(QStringLiteral("framePanX"));
    auto *panY = panField(settings.pan.y());
    panY->setObjectName(QStringLiteral("framePanY"));
    form->addRow(QStringLiteral("Pan across"), panX);
    form->addRow(QStringLiteral("Pan down"), panY);

    // The effective resolution, which is the number that decides whether the
    // picture will print well — and the one thing in this dialog a person
    // cannot work out for themselves.
    auto *resolution = new QLabel(&dialog);
    resolution->setObjectName(QStringLiteral("frameResolution"));
    const auto refresh = [&] {
        Pic::Settings preview = settings;
        preview.fit = Pic::Fit(scaling->currentData().toInt());
        preview.zoom = zoom->value() / 100.0;
        const double dpi = Pic::effectiveDpi(frame, natural, preview);
        if (dpi <= 0) {
            resolution->setText(QStringLiteral("No picture in this frame."));
            return;
        }
        resolution->setText(QStringLiteral("%1 dpi at this size%2")
                                .arg(qRound(dpi))
                                .arg(dpi < 96 ? QStringLiteral(" — too coarse to print")
                                              : (dpi < 150 ? QStringLiteral(" — low for print")
                                                           : QString())));
    };
    refresh();
    QObject::connect(scaling, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(zoom, &QDoubleSpinBox::valueChanged, &dialog, refresh);
    layout->addWidget(resolution);

    auto *altForm = new QFormLayout;
    layout->addLayout(altForm);
    const AltFields alt = addAltFields(&dialog, altForm, object->altText, object->decorative);

    layout->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;

    settings.fit = Pic::Fit(scaling->currentData().toInt());
    settings.alignment = Qt::Alignment(horizontal->currentData().toInt())
        | Qt::Alignment(vertical->currentData().toInt());
    settings.zoom = zoom->value() / 100.0;
    settings.pan = QPointF(Units::pointsFrom(panX->value(), unit),
                           Units::pointsFrom(panY->value(), unit));
    settings.pan = Pic::clampPan(frame, natural, settings);

    // The frame settings and the alt text are one undo step: one dialog, one OK.
    const Doc::PageObject *current = publication->object(objectId);
    if (!current || !undo)
        return false;
    Doc::PageObject edited = *current;
    edited.picture = settings;
    edited.decorative = alt.decorative->isChecked();
    edited.altText = edited.decorative ? QString() : alt.text->toPlainText().trimmed();
    if (edited.picture.toJson() == current->picture.toJson()
        && edited.altText == current->altText && edited.decorative == current->decorative)
        return false;
    undo->begin();
    publication->updateObject(edited);
    undo->commit(QStringLiteral("Picture Frame Properties"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------------- §14.46 Alt Text

bool altText(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
             const QStringList &objectIds)
{
    if (!publication || !undo || objectIds.isEmpty())
        return false;
    const Doc::PageObject *first = publication->object(objectIds.first());
    if (!first)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("altTextDialog"));
    dialog.setWindowTitle(QStringLiteral("Alt Text"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(
        objectIds.size() == 1
            ? QStringLiteral("What a screen reader says for this %1, and what a tagged PDF "
                             "carries for it.")
                  .arg(Doc::typeName(first->type).toLower())
            : QStringLiteral("The same words for all %1 selected objects.")
                  .arg(objectIds.size()),
        &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    const AltFields alt = addAltFields(&dialog, form, first->altText, first->decorative);
    layout->addWidget(okCancel(&dialog));
    alt.text->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    undo->begin();
    if (publication->setAltText(objectIds, alt.text->toPlainText(),
                                alt.decorative->isChecked())
        == 0) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Alt Text"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------------------ §14.15 Cutout

bool cutout(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
            const QString &objectId)
{
    const Doc::PageObject *object = pictureAt(publication, objectId);
    if (!object)
        return false;
    const QImage picture = Doc::pictureBits(publication, *object, QSize(720, 720)).image;
    if (picture.isNull()) {
        QMessageBox::information(parent, QStringLiteral("Cutout"),
                                 QStringLiteral("That frame has no picture to cut out yet."));
        return false;
    }

    Pic::Settings settings = object->picture;
    Pic::Cutout &cut = settings.cutout;
    if (!cut.isOn())
        cut.mode = Pic::CutoutMode::ConnectedToEdge;
    // The keep and discard brushes are instructions, so an empty stroke list
    // has to mean "nothing said" rather than "everywhere".
    cut.keep.emptyIsEverywhere = false;
    cut.discard.emptyIsEverywhere = false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("cutoutDialog"));
    dialog.setWindowTitle(QStringLiteral("Cutout"));
    dialog.resize(760, 560);
    auto *layout = new QHBoxLayout(&dialog);

    auto *preview = new BrushPreview(picture, &dialog);
    layout->addWidget(preview, 1);

    auto *side = new QVBoxLayout;
    layout->addLayout(side);

    auto *mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("cutoutMode"));
    mode->addItem(QStringLiteral("Remove a uniform background"),
                  int(Pic::CutoutMode::UniformColour));
    mode->addItem(QStringLiteral("Remove the background round the edges"),
                  int(Pic::CutoutMode::ConnectedToEdge));
    mode->addItem(QStringLiteral("Keep and discard by brush"), int(Pic::CutoutMode::Brushed));
    // Only once Magic Grab has found an object: without its outline there is
    // nothing for this mode to keep (JAN-1093).
    if (!cut.keep.coverage.isEmpty())
        mode->addItem(QStringLiteral("Keep the object Magic Grab found"),
                      int(Pic::CutoutMode::Object));
    mode->setCurrentIndex(mode->findData(int(cut.mode)));
    side->addWidget(new QLabel(QStringLiteral("How"), &dialog));
    side->addWidget(mode);

    auto *brushes = new QGroupBox(QStringLiteral("Brush"), &dialog);
    auto *brushLayout = new QVBoxLayout(brushes);
    auto *keep = new QRadioButton(QStringLiteral("Keep"), brushes);
    keep->setObjectName(QStringLiteral("cutoutKeepBrush"));
    keep->setChecked(true);
    auto *discard = new QRadioButton(QStringLiteral("Discard"), brushes);
    discard->setObjectName(QStringLiteral("cutoutDiscardBrush"));
    brushLayout->addWidget(keep);
    brushLayout->addWidget(discard);
    auto *size = new QSlider(Qt::Horizontal, brushes);
    size->setObjectName(QStringLiteral("cutoutBrushSize"));
    size->setRange(1, 40);
    size->setValue(6);
    brushLayout->addWidget(new QLabel(QStringLiteral("Size"), brushes));
    brushLayout->addWidget(size);
    side->addWidget(brushes);

    auto *form = new QFormLayout;
    side->addLayout(form);

    auto *tolerance = new QSlider(Qt::Horizontal, &dialog);
    tolerance->setObjectName(QStringLiteral("cutoutTolerance"));
    tolerance->setRange(1, 100);
    tolerance->setValue(qRound(cut.tolerance * 100));
    form->addRow(QStringLiteral("Tolerance"), tolerance);

    auto *feather = new QSlider(Qt::Horizontal, &dialog);
    feather->setObjectName(QStringLiteral("cutoutFeather"));
    feather->setRange(0, 40);
    feather->setValue(qRound(cut.feather * 1000));
    form->addRow(QStringLiteral("Feather"), feather);

    auto *background = new QCheckBox(QStringLiteral("Sample the background"), &dialog);
    background->setObjectName(QStringLiteral("cutoutSample"));
    background->setChecked(!cut.background.isValid());
    form->addRow(background);
    auto *backgroundColour = colourButton(&dialog, cut.background,
                                          [&cut](const QColor &c) { cut.background = c; });
    backgroundColour->setObjectName(QStringLiteral("cutoutBackground"));
    form->addRow(QStringLiteral("Background"), backgroundColour);

    auto *matte = new QCheckBox(QStringLiteral("Lay it over a colour"), &dialog);
    matte->setObjectName(QStringLiteral("cutoutUseMatte"));
    matte->setChecked(cut.matte.isValid());
    form->addRow(matte);
    auto *matteColour = colourButton(&dialog, cut.matte,
                                     [&cut](const QColor &c) { cut.matte = c; });
    matteColour->setObjectName(QStringLiteral("cutoutMatte"));
    form->addRow(QStringLiteral("Matte"), matteColour);

    auto *clear = new QPushButton(QStringLiteral("Clear the brushwork"), &dialog);
    clear->setObjectName(QStringLiteral("cutoutClear"));
    side->addWidget(clear);
    side->addStretch();

    // The preview is the real thing at preview size: the same Cutout::apply()
    // the renderer calls, so what is seen here is what lands on the page.
    const auto refresh = [&] {
        cut.mode = Pic::CutoutMode(mode->currentData().toInt());
        cut.tolerance = tolerance->value() / 100.0;
        cut.feather = feather->value() / 1000.0;
        if (background->isChecked())
            cut.background = QColor();
        if (!matte->isChecked())
            cut.matte = QColor();
        preview->setPreview(cut.apply(picture));
    };
    preview->setTarget(&cut.keep);
    preview->onStroke = refresh;
    const auto armBrush = [&] {
        preview->setTarget(keep->isChecked() ? &cut.keep : &cut.discard);
        preview->setBrush(size->value() / 200.0, true);
    };
    armBrush();
    refresh();

    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(tolerance, &QSlider::valueChanged, &dialog, refresh);
    QObject::connect(feather, &QSlider::valueChanged, &dialog, refresh);
    QObject::connect(background, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(matte, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(keep, &QRadioButton::toggled, &dialog, armBrush);
    QObject::connect(size, &QSlider::valueChanged, &dialog, armBrush);
    QObject::connect(clear, &QPushButton::clicked, &dialog, [&] {
        cut.keep.strokes.clear();
        cut.discard.strokes.clear();
        refresh();
    });

    side->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;
    refresh();
    return commit(publication, undo, objectId, settings, QStringLiteral("Cutout"));
}

// ------------------------------------------------------ §14.47 Magic Eraser

namespace {

/** Run @a work on a worker thread and keep this one's events going until it
 *  is done, showing @a dialog's progress. A filled square takes seconds on a
 *  CPU, and a window that does not repaint for that long reads as hung. */
void runAside(const std::function<void()> &work)
{
    QEventLoop loop;
    QThread *thread = QThread::create(work);
    QObject::connect(thread, &QThread::finished, &loop, &QEventLoop::quit);
    thread->start();
    loop.exec();
    thread->wait();
    delete thread;
}

/** A model this application downloads on first use, and how. */
struct ModelFiles
{
    const Pic::Inpaint::Model &model;
    bool (*installed)();
    QString (*directory)();
    bool (*download)(const std::function<bool(qint64, qint64)> &, QString *);
    QString usedBy;  ///< "Magic Eraser and Magic Expand work", "Upscale works"
};

ModelFiles lama()
{
    return {Pic::Inpaint::model(), &Pic::Inpaint::isInstalled, &Pic::Inpaint::modelDirectory,
            &Pic::Inpaint::download, QStringLiteral("Magic Eraser and Magic Expand work")};
}

ModelFiles realEsrgan()
{
    return {Pic::Upscale::model(), &Pic::Upscale::isInstalled, &Pic::Upscale::modelDirectory,
            &Pic::Upscale::download, QStringLiteral("Upscale works")};
}

/** The model on disk, fetching it first if this is the first use — after
 *  saying how big it is and what its terms are. @a what is the sentence
 *  saying what the model is for. False when there is no model to use, having
 *  said why. */
bool haveModel(QWidget *parent, const QString &title, const QString &what, const ModelFiles &files)
{
    QString why;
    if (!Pic::Inpaint::isSupported(&why)) {
        QMessageBox::information(parent, title, why);
        return false;
    }
    if (files.installed())
        return true;
    const Pic::Inpaint::Model &m = files.model;
    const double mb = m.bytes / 1e6;
    if (QMessageBox::question(
            parent, title,
            QStringLiteral("%5 with %1, a picture model that runs on this computer. It is "
                           "free (%2 licence) and needs downloading once: <b>%3 MB</b> from "
                           "Hugging Face.<br><br>It is kept in %4 with its licence beside "
                           "it, and after that %6 without the internet.<br><br>Download it "
                           "now?")
                .arg(m.name, m.licence)
                .arg(mb < 20 ? QString::number(mb, 'f', 1) : QString::number(qRound(mb)))
                .arg(QDir::toNativeSeparators(files.directory()), what, files.usedBy))
        != QMessageBox::Yes)
        return false;

    QProgressDialog fetching(QStringLiteral("Downloading %1…").arg(m.name),
                             QStringLiteral("Cancel"), 0, 1000, parent);
    fetching.setWindowTitle(title);
    fetching.setWindowModality(Qt::WindowModal);
    fetching.setMinimumDuration(0);
    fetching.setValue(0);
    QString error;
    const bool ok = files.download(
        [&](qint64 got, qint64 total) {
            if (total <= 0)
                total = m.bytes;
            fetching.setValue(int(1000 * got / qMax<qint64>(1, total)));
            fetching.setLabelText(QStringLiteral("Downloading %1… %2 of %3 MB")
                                      .arg(m.name)
                                      .arg(got / 1e6, 0, 'f', 1)
                                      .arg(total / 1e6, 0, 'f', 1));
            return !fetching.wasCanceled();
        },
        &error);
    fetching.close();
    if (!ok && !fetching.wasCanceled())
        QMessageBox::warning(parent, title, error);
    return ok;
}

/** What runModel() runs on the worker thread: told "part n of m" before each
 *  part, and stopped when that returns false. */
using ModelWork =
    std::function<QImage(const std::function<bool(int, int)> &progress, QString *error)>;

/** Fetch the model if need be, @a load it if @a loaded says it is not yet, and
 *  run @a work on a worker thread under a progress dialog whose Cancel calls
 *  @a cancel. @a doing is the progress line ("Filling in"). The result, or
 *  null having said why (or because Cancel was pressed); @a seconds is how
 *  long the work took. */
QImage runModel(QWidget *dialog, const QString &title, const QString &what,
                const ModelFiles &files, bool loaded, const std::function<bool(QString *)> &load,
                const std::function<void()> &cancel, const QString &doing, const ModelWork &work,
                double *seconds)
{
    if (!haveModel(dialog, title, what, files))
        return {};
    QProgressDialog busy(QStringLiteral("Loading %1…").arg(files.model.name),
                         QStringLiteral("Cancel"), 0, 0, dialog);
    busy.setWindowTitle(title);
    busy.setWindowModality(Qt::WindowModal);
    busy.setMinimumDuration(0);
    busy.show();
    QApplication::processEvents();

    QString error;
    if (!loaded) {
        bool ok = false;
        runAside([&] { ok = load(&error); });
        if (!ok) {
            busy.close();
            QMessageBox::warning(dialog, title, error);
            return {};
        }
    }
    if (busy.wasCanceled())
        return {};

    std::atomic<int> done{0}, total{0};
    std::atomic<bool> stop{false};
    QObject::connect(&busy, &QProgressDialog::canceled, dialog, [&] {
        stop = true;
        cancel();
    });
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &busy, [&] {
        if (total > 0) {
            busy.setMaximum(total);
            busy.setValue(done);
            busy.setLabelText(total == 1 ? QStringLiteral("%1…").arg(doing)
                                         : QStringLiteral("%1, part %2 of %3…")
                                               .arg(doing)
                                               .arg(qMin(done + 1, int(total)))
                                               .arg(int(total)));
        }
    });
    tick.start(100);
    QElapsedTimer clock;
    clock.start();
    QImage result;
    runAside([&] {
        result = work(
            [&](int n, int of) {
                done = n;
                total = of;
                return !stop;
            },
            &error);
    });
    tick.stop();
    busy.close();
    if (seconds)
        *seconds = clock.elapsed() / 1000.0;
    if (result.isNull() && !stop)
        QMessageBox::warning(dialog, title, error);
    return result;
}

/** runModel() for Magic Eraser and Magic Expand: LaMa, in @a engine, each
 *  square through Engine::fill(). */
QImage runLama(QWidget *dialog, const QString &title, const QString &what,
               Pic::Inpaint::Engine &engine,
               const std::function<QImage(const Pic::Inpaint::Filler &,
                                          const std::function<bool(int, int)> &, QString *)> &work,
               double *seconds)
{
    return runModel(
        dialog, title, what, lama(), engine.isLoaded(),
        [&](QString *error) { return engine.load(Pic::Inpaint::modelPath(), error); },
        [&] { engine.cancel(); }, QStringLiteral("Filling in"),
        [&](const std::function<bool(int, int)> &progress, QString *error) {
            return work(
                [&engine](const QImage &image, const QImage &mask, QString *why) {
                    return engine.fill(image, mask, why);
                },
                progress, error);
        },
        seconds);
}

} // namespace

QImage magicEraser(QWidget *parent, const QImage &picture)
{
    if (picture.isNull())
        return {};

    // What is being erased: the picture at its own size, changed by each
    // Erase. The preview is a copy no bigger than the screen needs, because
    // drawing a 24-megapixel photograph on every brush dab is not interactive.
    QImage working = picture;
    const auto previewOf = [](const QImage &image) {
        return image.width() > 1400 || image.height() > 1400
            ? image.scaled(1400, 1400, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : image;
    };
    QImage shown = previewOf(working);
    bool erased = false;

    Pic::Mask brushwork;
    brushwork.emptyIsEverywhere = false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("magicEraserDialog"));
    dialog.setWindowTitle(QStringLiteral("Magic Eraser"));
    dialog.resize(900, 600);
    auto *layout = new QHBoxLayout(&dialog);

    auto *preview = new BrushPreview(shown, &dialog);
    layout->addWidget(preview, 1);

    auto *side = new QVBoxLayout;
    layout->addLayout(side);

    auto *intro = new QLabel(QStringLiteral("Brush over what you want gone, then Erase. "
                                            "It is filled in from what is round it."),
                             &dialog);
    intro->setWordWrap(true);
    intro->setMaximumWidth(240);
    side->addWidget(intro);

    auto *brushes = new QGroupBox(QStringLiteral("Brush"), &dialog);
    auto *brushLayout = new QVBoxLayout(brushes);
    auto *size = new QSlider(Qt::Horizontal, brushes);
    size->setObjectName(QStringLiteral("magicEraserBrushSize"));
    size->setRange(1, 40);
    size->setValue(5);
    size->setToolTip(QStringLiteral("How wide the brush is"));
    brushLayout->addWidget(new QLabel(QStringLiteral("Size"), brushes));
    brushLayout->addWidget(size);
    auto *rubOut = new QCheckBox(QStringLiteral("Rub out brushwork"), brushes);
    rubOut->setObjectName(QStringLiteral("magicEraserRubOut"));
    rubOut->setToolTip(QStringLiteral("Take back part of what you brushed"));
    brushLayout->addWidget(rubOut);
    auto *clear = new QPushButton(QStringLiteral("Clear the brushwork"), brushes);
    clear->setObjectName(QStringLiteral("magicEraserClear"));
    brushLayout->addWidget(clear);
    side->addWidget(brushes);

    auto *erase = new QPushButton(QStringLiteral("Erase"), &dialog);
    erase->setObjectName(QStringLiteral("magicEraserErase"));
    erase->setToolTip(QStringLiteral("Fill in what you brushed over"));
    erase->setEnabled(false);
    side->addWidget(erase);

    auto *again = new QPushButton(QStringLiteral("Start Again"), &dialog);
    again->setObjectName(QStringLiteral("magicEraserStartAgain"));
    again->setToolTip(QStringLiteral("Put the picture back as it was when this opened"));
    again->setEnabled(false);
    side->addWidget(again);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("magicEraserStatus"));
    status->setWordWrap(true);
    status->setMaximumWidth(240);
    const Pic::Inpaint::Model &m = Pic::Inpaint::model();
    status->setText(QStringLiteral("%1 (%2), on this computer. %3")
                        .arg(m.name, m.licence,
                             Pic::Inpaint::isInstalled()
                                 ? QStringLiteral("Ready.")
                                 : QStringLiteral("Downloaded on first Erase (%1 MB).")
                                       .arg(qRound(m.bytes / 1e6))));
    side->addWidget(status);
    side->addStretch();

    auto *buttons = okCancel(&dialog);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    side->addWidget(buttons);

    // The brushwork shows as a red wash over the picture, which is what it is:
    // the part about to be replaced.
    const auto refresh = [&] {
        QImage view = shown.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!brushwork.strokes.isEmpty()) {
            const QImage wash = brushwork.rasterise(view.size());
            QImage red(view.size(), QImage::Format_ARGB32_Premultiplied);
            red.fill(QColor(230, 40, 40));
            red.setAlphaChannel(wash);
            QPainter p(&view);
            p.setOpacity(0.55);
            p.drawImage(0, 0, red);
        }
        preview->setPreview(view);
        erase->setEnabled(!brushwork.strokes.isEmpty());
        again->setEnabled(erased);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(erased);
    };
    const auto armBrush = [&] { preview->setBrush(size->value() / 200.0, !rubOut->isChecked()); };
    preview->setTarget(&brushwork);
    preview->onStroke = refresh;
    armBrush();
    refresh();

    QObject::connect(size, &QSlider::valueChanged, &dialog, armBrush);
    QObject::connect(rubOut, &QCheckBox::toggled, &dialog, armBrush);
    QObject::connect(clear, &QPushButton::clicked, &dialog, [&] {
        brushwork.strokes.clear();
        refresh();
    });
    QObject::connect(again, &QPushButton::clicked, &dialog, [&] {
        working = picture;
        shown = previewOf(working);
        erased = false;
        brushwork.strokes.clear();
        status->setText(QStringLiteral("Back as it was."));
        refresh();
    });

    // One model for as long as the dialog is open: loading it is the slow part
    // of the first Erase, and the second should not pay for it again.
    Pic::Inpaint::Engine engine;
    QObject::connect(erase, &QPushButton::clicked, &dialog, [&] {
        if (brushwork.strokes.isEmpty())
            return;
        const QImage holes = brushwork.rasterise(working.size());
        double seconds = 0;
        const QImage result = runLama(
            &dialog, QStringLiteral("Magic Eraser"),
            QStringLiteral("Magic Eraser fills in what you brush over"), engine,
            [&](const Pic::Inpaint::Filler &fill, const std::function<bool(int, int)> &progress,
                QString *error) {
                return Pic::Inpaint::erase(working, holes, fill, progress, error);
            },
            &seconds);
        if (result.isNull())
            return;
        working = result;
        shown = previewOf(working);
        erased = true;
        brushwork.strokes.clear();
        status->setText(QStringLiteral("Filled in %1 s. Brush again for more, or OK to keep it.")
                            .arg(seconds, 0, 'f', 1));
        refresh();
    });

    if (dialog.exec() != QDialog::Accepted || !erased)
        return {};
    return working;
}

// ------------------------------------------------------- §14.50 Magic Grab

namespace {

/** The picture, the object found so far, and the clicks and box that found
 *  it. A click says "this"; a drag draws a box round it. Shift adds to what
 *  has been said, Alt (or the right button) says "not this". */
class GrabPreview : public QWidget
{
public:
    GrabPreview(const QImage &shown, const QSize &picture, QWidget *parent)
        : QWidget(parent)
        , m_shown(shown)
        , m_picture(picture)
    {
        setMinimumSize(420, 320);
        setObjectName(QStringLiteral("magicGrabPreview"));
        setCursor(Qt::CrossCursor);
        setMouseTracking(false);
    }

    Pic::Segment::Prompt prompt;
    /** Told after every click or box. */
    std::function<void()> onPrompt;

    /** The object, at any scale (it is fitted to the picture), or null. */
    void setMask(const QImage &mask)
    {
        m_outline = QPainterPath();
        m_wash = QImage();
        if (!mask.isNull()) {
            m_outline = Pic::maskOutline(mask);
            m_scale = QSizeF(double(m_shown.width()) / mask.width(),
                             double(m_shown.height()) / mask.height());
            // Everything that is not the object, dimmed: what is left bright
            // is what will be lifted out.
            const QImage fitted = mask.scaled(m_shown.size(), Qt::IgnoreAspectRatio,
                                              Qt::SmoothTransformation)
                                      .convertToFormat(QImage::Format_Grayscale8);
            m_wash = QImage(m_shown.size(), QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < fitted.height(); ++y) {
                const uchar *in = fitted.constScanLine(y);
                QRgb *out = reinterpret_cast<QRgb *>(m_wash.scanLine(y));
                for (int x = 0; x < fitted.width(); ++x)
                    out[x] = qPremultiply(qRgba(16, 24, 32, (255 - in[x]) * 150 / 255));
            }
        }
        update();
    }

    /** Act as a click at @a at, in picture pixels (the tests). */
    void click(const QPointF &at, Qt::KeyboardModifiers modifiers)
    {
        if (modifiers & Qt::AltModifier) {
            if (prompt.isEmpty())
                return;
            prompt.remove << at;
        } else if (modifiers & Qt::ShiftModifier) {
            prompt.add << at;
        } else {
            prompt = {};
            prompt.add << at;
        }
        if (onPrompt)
            onPrompt();
    }
    /** Act as a box dragged from @a a to @a b, in picture pixels. */
    void drag(const QPointF &a, const QPointF &b, Qt::KeyboardModifiers modifiers)
    {
        if (!(modifiers & Qt::ShiftModifier))
            prompt = {};
        prompt.box = QRectF(a, b).normalized();
        if (onPrompt)
            onPrompt();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(0xf2, 0xf4, 0xf6));
        m_drawn = fitted();
        p.drawImage(m_drawn, m_shown);
        if (!m_wash.isNull())
            p.drawImage(m_drawn, m_wash);
        p.setRenderHint(QPainter::Antialiasing, true);
        const double k = m_drawn.width() / m_shown.width();
        if (!m_outline.isEmpty()) {
            QTransform t;
            t.translate(m_drawn.left(), m_drawn.top());
            t.scale(m_scale.width() * k, m_scale.height() * k);
            const QPainterPath edge = t.map(m_outline);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Qt::white, 3));
            p.drawPath(edge);
            p.setPen(QPen(QColor(0x1e, 0x88, 0xe5), 1.5));
            p.drawPath(edge);
        }
        const auto toWidget = [this](const QPointF &at) {
            return QPointF(m_drawn.left() + at.x() / m_picture.width() * m_drawn.width(),
                           m_drawn.top() + at.y() / m_picture.height() * m_drawn.height());
        };
        if (!prompt.box.isEmpty() || m_dragging) {
            const QRectF box = m_dragging ? QRectF(m_from, m_to).normalized()
                                          : QRectF(toWidget(prompt.box.topLeft()),
                                                   toWidget(prompt.box.bottomRight()));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Qt::white, 1.5, Qt::DashLine));
            p.drawRect(box);
        }
        const auto dot = [&](const QPointF &at, const QColor &colour, bool plus) {
            const QPointF c = toWidget(at);
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(colour);
            p.drawEllipse(c, 7, 7);
            p.setPen(QPen(Qt::white, 2));
            p.drawLine(c - QPointF(3.5, 0), c + QPointF(3.5, 0));
            if (plus)
                p.drawLine(c - QPointF(0, 3.5), c + QPointF(0, 3.5));
        };
        for (const QPointF &at : prompt.add)
            dot(at, QColor(0x2e, 0x7d, 0x32), true);
        for (const QPointF &at : prompt.remove)
            dot(at, QColor(0xc6, 0x28, 0x28), false);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        m_from = m_to = event->position();
        m_pressed = true;
        m_dragging = false;
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!m_pressed)
            return;
        m_to = event->position();
        m_dragging = m_dragging || (m_to - m_from).manhattanLength() > 6;
        if (m_dragging)
            update();
    }
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (!m_pressed)
            return;
        m_pressed = false;
        Qt::KeyboardModifiers modifiers = event->modifiers();
        if (event->button() == Qt::RightButton)
            modifiers |= Qt::AltModifier;
        if (m_dragging) {
            m_dragging = false;
            const QRectF box = QRectF(toPicture(m_from), toPicture(m_to)).normalized()
                & QRectF(QPointF(0, 0), QSizeF(m_picture));
            if (box.width() >= 2 && box.height() >= 2)
                drag(box.topLeft(), box.bottomRight(), modifiers);
            else
                update();
            return;
        }
        const QPointF at = toPicture(event->position());
        if (QRectF(QPointF(0, 0), QSizeF(m_picture)).contains(at))
            click(at, modifiers);
    }

private:
    QRectF fitted() const
    {
        QSizeF scaled(m_shown.size());
        scaled.scale(rect().size(), Qt::KeepAspectRatio);
        QRectF out(QPointF(0, 0), scaled);
        out.moveCenter(QRectF(rect()).center());
        return out;
    }
    QPointF toPicture(const QPointF &at) const
    {
        const QRectF drawn = fitted();
        return QPointF((at.x() - drawn.left()) / drawn.width() * m_picture.width(),
                       (at.y() - drawn.top()) / drawn.height() * m_picture.height());
    }

    QImage m_shown;
    QSize m_picture;
    QImage m_wash;
    QPainterPath m_outline;
    QSizeF m_scale{1, 1};
    QRectF m_drawn;
    QPointF m_from, m_to;
    bool m_pressed = false;
    bool m_dragging = false;
};

ModelFiles mobileSam()
{
    return {Pic::Segment::model(), &Pic::Segment::isInstalled, &Pic::Segment::modelDirectory,
            &Pic::Segment::download, QStringLiteral("Magic Grab and Auto Focus work")};
}

/** Magic Grab's dialog, or with @a subject Auto Focus's question put the same
 *  way (JAN-1094): which is the subject, to be kept sharp? The model is the
 *  same and so is the clicking; Auto Focus starts on a guess of its own and
 *  hands back only the outline. */
Grab grabDialog(QWidget *parent, const QImage &picture, bool subject)
{
    if (picture.isNull())
        return {};
    const QString title = subject ? QStringLiteral("Auto Focus") : QStringLiteral("Magic Grab");

    // The model reads the picture once, before the dialog opens: about a
    // second, and every click after it is a tenth of that.
    Pic::Segment::Engine engine;
    const QImage seen = runModel(
        parent, title,
        subject ? QStringLiteral("Auto Focus finds the subject to keep sharp")
                : QStringLiteral("Magic Grab finds the object you click on"),
        mobileSam(),
        false,
        [&](QString *error) {
            return engine.load(Pic::Segment::encoderPath(), Pic::Segment::decoderPath(), error);
        },
        [&] { engine.cancel(); }, QStringLiteral("Looking at the picture"),
        [&](const std::function<bool(int, int)> &progress, QString *error) {
            progress(0, 1);
            if (!engine.see(picture, error))
                return QImage();
            QImage done(1, 1, QImage::Format_Grayscale8);
            done.fill(255);
            return done;
        },
        nullptr);
    if (seen.isNull())
        return {};

    const QImage shown = picture.width() > 1400 || picture.height() > 1400
        ? picture.scaled(1400, 1400, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : picture;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("magicGrabDialog"));
    dialog.setWindowTitle(title);
    dialog.resize(940, 620);
    auto *layout = new QHBoxLayout(&dialog);
    auto *preview = new GrabPreview(shown, picture.size(), &dialog);
    layout->addWidget(preview, 1);
    auto *side = new QVBoxLayout;
    layout->addLayout(side);

    auto *intro = new QLabel(
        (subject ? QStringLiteral("The subject stays sharp and everything behind it is "
                                  "blurred. Auto Focus has made a guess; if it is wrong, click "
                                  "on the subject or drag a box round it.<br><br>")
                 : QStringLiteral("Click on the thing you want, or drag a box round it.<br><br>"))
            + QStringLiteral("<b>Shift</b>-click to add a part it missed, <b>Alt</b>-click (or "
                             "right-click) on a part it should leave."),
        &dialog);
    intro->setWordWrap(true);
    intro->setMaximumWidth(250);
    side->addWidget(intro);

    auto *sizes = new QHBoxLayout;
    auto *smaller = new QPushButton(QStringLiteral("Smaller"), &dialog);
    smaller->setObjectName(QStringLiteral("magicGrabSmaller"));
    smaller->setToolTip(QStringLiteral("Take only a part of it — a face rather than the person"));
    auto *bigger = new QPushButton(QStringLiteral("Bigger"), &dialog);
    bigger->setObjectName(QStringLiteral("magicGrabBigger"));
    bigger->setToolTip(QStringLiteral("Take more of it — the person rather than the face"));
    sizes->addWidget(smaller);
    sizes->addWidget(bigger);
    side->addLayout(sizes);

    auto *again = new QPushButton(QStringLiteral("Start Again"), &dialog);
    again->setObjectName(QStringLiteral("magicGrabStartAgain"));
    again->setToolTip(QStringLiteral("Forget the clicks and the box"));
    side->addWidget(again);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("magicGrabStatus"));
    status->setWordWrap(true);
    status->setMaximumWidth(250);
    side->addWidget(status);

    auto *fill = new QLabel(QStringLiteral("<b>Lift Out</b> makes it a picture of its own, in "
                                           "the same place, and fills the hole it leaves with "
                                           "Magic Eraser. <b>Use as Cutout</b> keeps only it in "
                                           "this picture instead."),
                            &dialog);
    fill->setWordWrap(true);
    fill->setMaximumWidth(250);
    fill->setVisible(!subject);
    side->addWidget(fill);

    const Pic::Inpaint::Model &m = Pic::Segment::model();
    auto *about = new QLabel(QStringLiteral("%1 (%2), on this computer.").arg(m.name, m.licence),
                             &dialog);
    about->setObjectName(QStringLiteral("magicGrabModel"));
    about->setWordWrap(true);
    about->setMaximumWidth(250);
    side->addWidget(about);
    side->addStretch();

    auto *buttons = new QDialogButtonBox(&dialog);
    auto *lift = buttons->addButton(QStringLiteral("Lift Out"), QDialogButtonBox::AcceptRole);
    lift->setObjectName(QStringLiteral("magicGrabLiftOut"));
    auto *asCutout = buttons->addButton(QStringLiteral("Use as Cutout"),
                                        QDialogButtonBox::ActionRole);
    asCutout->setObjectName(QStringLiteral("magicGrabCutout"));
    auto *keepSharp = buttons->addButton(QStringLiteral("Keep This Sharp"),
                                         QDialogButtonBox::ActionRole);
    keepSharp->setObjectName(QStringLiteral("autoFocusKeepSharp"));
    lift->setVisible(!subject);
    asCutout->setVisible(!subject);
    keepSharp->setVisible(subject);
    buttons->addButton(QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    side->addWidget(buttons);

    QVector<Pic::Segment::Candidate> answers;
    QVector<int> choices;
    int chosen = -1;
    QImage mask;  // the chosen answer, specks gone, at the encoder's scale
    const auto show = [&] {
        mask = chosen >= 0 ? Pic::Segment::withoutSpecks(answers.at(choices.at(chosen)).mask)
                           : QImage();
        preview->setMask(mask);
        smaller->setEnabled(chosen > 0);
        bigger->setEnabled(chosen >= 0 && chosen + 1 < choices.size());
        lift->setEnabled(!mask.isNull());
        asCutout->setEnabled(!mask.isNull());
        keepSharp->setEnabled(!mask.isNull());
        again->setEnabled(!preview->prompt.isEmpty());
        if (preview->prompt.isEmpty())
            status->setText(QStringLiteral("Ready."));
        else if (mask.isNull())
            status->setText(QStringLiteral("Nothing found there. Try clicking nearer its middle, "
                                           "or drag a box round it."));
        else
            status->setText(QStringLiteral("Size %1 of %2; the model is %3 % sure of it.")
                                .arg(chosen + 1)
                                .arg(choices.size())
                                .arg(qRound(100 * std::clamp(
                                                answers.at(choices.at(chosen)).score, 0.f, 1.f))));
    };
    preview->onPrompt = [&] {
        QString error;
        answers = engine.answers(preview->prompt, &error);
        choices = Pic::Segment::offered(answers, preview->prompt, &chosen);
        if (choices.isEmpty())
            chosen = -1;
        if (!error.isEmpty())
            status->setText(error);
        show();
        if (!error.isEmpty())
            status->setText(error);
    };
    QObject::connect(smaller, &QPushButton::clicked, &dialog, [&] {
        if (chosen > 0) {
            --chosen;
            show();
        }
    });
    QObject::connect(bigger, &QPushButton::clicked, &dialog, [&] {
        if (chosen + 1 < choices.size()) {
            ++chosen;
            show();
        }
    });
    QObject::connect(again, &QPushButton::clicked, &dialog, [&] {
        preview->prompt = {};
        answers.clear();
        choices.clear();
        chosen = -1;
        show();
    });
    show();
    if (subject) {
        // The guess: a box just inside the picture's edge. Measured on
        // JAN-1094's portraits, a click on the middle finds whatever is
        // there — on a child photographed left of centre, the wall behind —
        // where a box round nearly everything finds the one thing in front.
        preview->prompt.box = QRectF(QPointF(0, 0), QSizeF(picture.size()))
                                  .marginsRemoved(QMarginsF(picture.width() * 0.05,
                                                            picture.height() * 0.05,
                                                            picture.width() * 0.05,
                                                            picture.height() * 0.05));
        preview->onPrompt();
        preview->update();
    }

    Grab result;
    QObject::connect(keepSharp, &QPushButton::clicked, &dialog, [&] {
        if (mask.isNull())
            return;
        result.kind = Grab::Subject;
        result.mask = Pic::Segment::toPicture(mask, picture.size());
        dialog.accept();
    });
    Pic::Inpaint::Engine lama;
    QObject::connect(asCutout, &QPushButton::clicked, &dialog, [&] {
        if (mask.isNull())
            return;
        result.kind = Grab::Cutout;
        result.mask = Pic::Segment::toPicture(mask, picture.size());
        dialog.accept();
    });
    QObject::connect(lift, &QPushButton::clicked, &dialog, [&] {
        if (mask.isNull())
            return;
        const QImage full = Pic::Segment::toPicture(mask, picture.size());
        const QImage holes = Pic::Segment::hole(full);
        const QImage filled = runLama(
            &dialog, title, QStringLiteral("Magic Grab fills the hole an object leaves"), lama,
            [&](const Pic::Inpaint::Filler &filler, const std::function<bool(int, int)> &progress,
                QString *error) {
                return Pic::Inpaint::erase(picture, holes, filler, progress, error);
            },
            nullptr);
        if (filled.isNull())
            return;
        result.kind = Grab::LiftOut;
        result.mask = full;
        result.piece = Pic::Segment::liftOut(picture, full);
        result.filled = filled;
        dialog.accept();
    });
    // Lift Out is the AcceptRole button, but it accepts itself once the hole
    // is filled; the box's own accepted() is not wired.
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return result;
}

} // namespace

Grab magicGrab(QWidget *parent, const QImage &picture)
{
    return grabDialog(parent, picture, false);
}

QImage chooseSubject(QWidget *parent, const QImage &picture)
{
    return grabDialog(parent, picture, true).mask;
}

// ----------------------------------------------------- §14.48 Magic Expand

QImage magicExpand(QWidget *parent, const QImage &picture, double frameRatio, QMargins *added)
{
    if (picture.isNull())
        return {};
    QImage working = picture;
    QMargins total;
    const auto previewOf = [](const QImage &image) {
        return image.width() > 1400 || image.height() > 1400
            ? image.scaled(1400, 1400, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : image;
    };
    QImage shown = previewOf(working);

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("magicExpandDialog"));
    dialog.setWindowTitle(QStringLiteral("Magic Expand"));
    dialog.resize(900, 600);
    auto *layout = new QHBoxLayout(&dialog);

    auto *preview = new BrushPreview(shown, &dialog);
    preview->setCursor(Qt::ArrowCursor);
    layout->addWidget(preview, 1);

    auto *side = new QVBoxLayout;
    layout->addLayout(side);

    auto *intro = new QLabel(
        QStringLiteral("Make the picture bigger past its edges. The new strip is made up from "
                       "what is next to it: sky, walls, grass, water and textures come out "
                       "well, but it will not invent new things. About a quarter at a time "
                       "works best; press Expand again for more."),
        &dialog);
    intro->setWordWrap(true);
    intro->setMaximumWidth(260);
    side->addWidget(intro);

    auto *how = new QGroupBox(QStringLiteral("Grow"), &dialog);
    auto *howLayout = new QVBoxLayout(how);
    auto *bySides = new QRadioButton(QStringLiteral("These sides"), how);
    bySides->setObjectName(QStringLiteral("magicExpandBySides"));
    bySides->setChecked(true);
    howLayout->addWidget(bySides);
    auto *sideGrid = new QGridLayout;
    const auto sideBox = [&](const QString &label, const QString &name, int row, int column) {
        auto *box = new QCheckBox(label, how);
        box->setObjectName(name);
        sideGrid->addWidget(box, row, column);
        return box;
    };
    QCheckBox *top = sideBox(QStringLiteral("Top"), QStringLiteral("magicExpandTop"), 0, 1);
    QCheckBox *left = sideBox(QStringLiteral("Left"), QStringLiteral("magicExpandLeft"), 1, 0);
    QCheckBox *right = sideBox(QStringLiteral("Right"), QStringLiteral("magicExpandRight"), 1, 2);
    QCheckBox *bottom =
        sideBox(QStringLiteral("Bottom"), QStringLiteral("magicExpandBottom"), 2, 1);
    left->setChecked(true);
    right->setChecked(true);
    howLayout->addLayout(sideGrid);

    auto *toShape = new QRadioButton(QStringLiteral("To a shape"), how);
    toShape->setObjectName(QStringLiteral("magicExpandToShape"));
    howLayout->addWidget(toShape);
    auto *shape = new QComboBox(how);
    shape->setObjectName(QStringLiteral("magicExpandShape"));
    if (frameRatio > 0)
        shape->addItem(QStringLiteral("The frame's shape"), frameRatio);
    const struct { const char *label; double ratio; } shapes[] = {
        {"Square", 1.0},          {"4:3 landscape", 4.0 / 3}, {"3:2 landscape", 1.5},
        {"16:9 wide", 16.0 / 9}, {"3:4 portrait", 0.75},     {"2:3 portrait", 2.0 / 3},
        {"9:16 tall", 9.0 / 16},
    };
    for (const auto &s : shapes)
        shape->addItem(QString::fromLatin1(s.label), s.ratio);
    howLayout->addWidget(shape);

    auto *byRow = new QHBoxLayout;
    byRow->addWidget(new QLabel(QStringLiteral("By"), how));
    auto *by = new QSpinBox(how);
    by->setObjectName(QStringLiteral("magicExpandBy"));
    by->setRange(5, 50);
    by->setValue(25);
    by->setSuffix(QStringLiteral("%"));
    by->setToolTip(QStringLiteral("How much one press grows the picture, at most"));
    byRow->addWidget(by);
    byRow->addStretch();
    howLayout->addLayout(byRow);
    side->addWidget(how);

    auto *expand = new QPushButton(QStringLiteral("Expand"), &dialog);
    expand->setObjectName(QStringLiteral("magicExpandExpand"));
    expand->setToolTip(QStringLiteral("Grow the picture and fill the new strip in"));
    side->addWidget(expand);

    auto *again = new QPushButton(QStringLiteral("Start Again"), &dialog);
    again->setObjectName(QStringLiteral("magicExpandStartAgain"));
    again->setToolTip(QStringLiteral("Put the picture back as it was when this opened"));
    again->setEnabled(false);
    side->addWidget(again);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("magicExpandStatus"));
    status->setWordWrap(true);
    status->setMaximumWidth(260);
    const Pic::Inpaint::Model &m = Pic::Inpaint::model();
    status->setText(QStringLiteral("%1 (%2), on this computer. %3")
                        .arg(m.name, m.licence,
                             Pic::Inpaint::isInstalled()
                                 ? QStringLiteral("Ready.")
                                 : QStringLiteral("Downloaded on first Expand (%1 MB).")
                                       .arg(qRound(m.bytes / 1e6))));
    side->addWidget(status);
    side->addStretch();

    auto *buttons = okCancel(&dialog);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    side->addWidget(buttons);

    // What one press adds to the picture as it is now.
    const auto planned = [&]() -> QMargins {
        const double k = by->value() / 100.0;
        if (bySides->isChecked()) {
            const int w = qMax(1, int(std::lround(working.width() * k)));
            const int h = qMax(1, int(std::lround(working.height() * k)));
            return QMargins(left->isChecked() ? w : 0, top->isChecked() ? h : 0,
                            right->isChecked() ? w : 0, bottom->isChecked() ? h : 0);
        }
        QMargins full =
            Pic::Inpaint::marginsForShape(working.size(), shape->currentData().toDouble());
        // No more than By in one press: the rest is the next press's.
        const auto cap = [](QMargins m, int most, bool across) {
            const int now = across ? m.left() + m.right() : m.top() + m.bottom();
            if (now <= most)
                return m;
            const double f = double(most) / now;
            return across ? QMargins(int(m.left() * f), 0, int(m.right() * f), 0)
                          : QMargins(0, int(m.top() * f), 0, int(m.bottom() * f));
        };
        if (full.left() + full.right() > 0)
            return cap(full, int(working.width() * k), true);
        return cap(full, int(working.height() * k), false);
    };

    // The picture as it is, with the strip about to be added hatched round it.
    const auto refresh = [&] {
        const QMargins next = planned();
        const double s = double(shown.width()) / working.width();
        const QMargins n(int(next.left() * s), int(next.top() * s), int(next.right() * s),
                         int(next.bottom() * s));
        QImage view(shown.width() + n.left() + n.right(), shown.height() + n.top() + n.bottom(),
                    QImage::Format_ARGB32_Premultiplied);
        view.fill(QColor(0xd8, 0xdd, 0xe3));
        {
            QPainter p(&view);
            p.fillRect(view.rect(), QBrush(QColor(0xa0, 0xaa, 0xb6), Qt::BDiagPattern));
            p.drawImage(n.left(), n.top(), shown);
            if (!next.isNull()) {
                QPen pen(QColor(0x3d, 0x7a, 0xd6), 2, Qt::DashLine);
                p.setPen(pen);
                p.drawRect(QRectF(n.left(), n.top(), shown.width(), shown.height())
                               .adjusted(1, 1, -1, -1));
            }
        }
        preview->setPreview(view);
        expand->setEnabled(!next.isNull());
        again->setEnabled(!total.isNull());
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!total.isNull());
        shape->setEnabled(toShape->isChecked());
        for (QCheckBox *box : {left, top, right, bottom})
            box->setEnabled(bySides->isChecked());
        if (toShape->isChecked() && next.isNull() && !total.isNull())
            status->setText(QStringLiteral("It is that shape now. OK to keep it."));
    };
    refresh();
    for (QCheckBox *box : {left, top, right, bottom})
        QObject::connect(box, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(bySides, &QRadioButton::toggled, &dialog, refresh);
    QObject::connect(shape, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(by, &QSpinBox::valueChanged, &dialog, refresh);
    QObject::connect(again, &QPushButton::clicked, &dialog, [&] {
        working = picture;
        shown = previewOf(working);
        total = QMargins();
        status->setText(QStringLiteral("Back as it was."));
        refresh();
    });

    Pic::Inpaint::Engine engine;
    QObject::connect(expand, &QPushButton::clicked, &dialog, [&] {
        const QMargins next = planned();
        if (next.isNull())
            return;
        double seconds = 0;
        const QImage result = runLama(
            &dialog, QStringLiteral("Magic Expand"),
            QStringLiteral("Magic Expand makes up the new strip"), engine,
            [&](const Pic::Inpaint::Filler &fill, const std::function<bool(int, int)> &progress,
                QString *error) {
                return Pic::Inpaint::expand(working, next, fill, progress, error);
            },
            &seconds);
        if (result.isNull())
            return;
        working = result;
        shown = previewOf(working);
        total += next;
        status->setText(QStringLiteral("Grown to %1 × %2 in %3 s. Expand again for more, or "
                                       "OK to keep it.")
                            .arg(working.width())
                            .arg(working.height())
                            .arg(seconds, 0, 'f', 1));
        refresh();
    });

    if (dialog.exec() != QDialog::Accepted || total.isNull())
        return {};
    if (added)
        *added = total;
    return working;
}

// ----------------------------------------------------------- §14.49 Upscale

QImage upscale(QWidget *parent, const QImage &picture, double shownWidth, int *factor)
{
    if (picture.isNull())
        return {};
    // Pixels to the inch at the size it is on the page; 0 when not known.
    const double ppi = shownWidth > 0 ? picture.width() / (shownWidth / 72.0) : 0;
    const auto fits = [&](int k) {
        return qint64(picture.width()) * picture.height() * k * k <= Pic::Upscale::kMostPixels;
    };

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("upscaleDialog"));
    dialog.setWindowTitle(QStringLiteral("Upscale"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *intro = new QLabel(
        QStringLiteral("Make the picture two or four times bigger and sharper, for a photo "
                       "that looks soft or blocky at the size it is on the page. Edges, lines "
                       "and faces come out crisper and JPEG blocks and noise are cleaned up. "
                       "Fine texture such as grass or fabric comes out smoother, and it will "
                       "not invent detail that is not there."),
        &dialog);
    intro->setWordWrap(true);
    intro->setMaximumWidth(420);
    layout->addWidget(intro);

    auto *preview = new QLabel(&dialog);
    preview->setAlignment(Qt::AlignCenter);
    preview->setPixmap(QPixmap::fromImage(
        picture.width() > 400 || picture.height() > 260
            ? picture.scaled(400, 260, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : picture));
    layout->addWidget(preview);

    const auto sizeText = [&](int k) {
        QString t = QStringLiteral("%1 × %2 pixels").arg(picture.width() * k).arg(picture.height() * k);
        if (ppi > 0)
            t += QStringLiteral(", %1 ppi on the page").arg(qRound(ppi * k));
        return t;
    };
    auto *now = new QLabel(QStringLiteral("Now: %1.").arg(sizeText(1)), &dialog);
    now->setObjectName(QStringLiteral("upscaleNow"));
    layout->addWidget(now);

    auto *how = new QGroupBox(QStringLiteral("Make it"), &dialog);
    auto *howLayout = new QVBoxLayout(how);
    auto *by2 = new QRadioButton(QStringLiteral("2 × bigger: %1").arg(sizeText(2)), how);
    by2->setObjectName(QStringLiteral("upscaleBy2"));
    auto *by4 = new QRadioButton(QStringLiteral("4 × bigger: %1").arg(sizeText(4)), how);
    by4->setObjectName(QStringLiteral("upscaleBy4"));
    howLayout->addWidget(by2);
    howLayout->addWidget(by4);
    layout->addWidget(how);
    by2->setEnabled(fits(2));
    by4->setEnabled(fits(4));
    // The smaller step that is enough for print (300 ppi), else the bigger.
    (fits(4) && !(ppi > 0 && ppi * 2 >= 300) ? by4 : by2)->setChecked(true);

    auto *warning = new QLabel(&dialog);
    warning->setObjectName(QStringLiteral("upscaleWarning"));
    warning->setWordWrap(true);
    warning->setMaximumWidth(420);
    warning->setStyleSheet(QStringLiteral("color: #b35900;"));
    if (!fits(2))
        warning->setText(QStringLiteral(
            "This picture is too big to upscale here: twice as big would be more than %1 "
            "megapixels.")
                             .arg(Pic::Upscale::kMostPixels / 1'000'000));
    else if (ppi >= 300)
        warning->setText(QStringLiteral(
            "This picture is already %1 ppi at the size it is on the page, which is sharp "
            "enough for print. Upscaling it makes the publication bigger without making the "
            "picture look sharper.")
                             .arg(qRound(ppi)));
    else if (!fits(4))
        warning->setText(QStringLiteral("4 × would be more than %1 megapixels, so only 2 × is "
                                        "offered for a picture this size.")
                             .arg(Pic::Upscale::kMostPixels / 1'000'000));
    warning->setVisible(!warning->text().isEmpty());
    layout->addWidget(warning);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("upscaleStatus"));
    status->setWordWrap(true);
    status->setMaximumWidth(420);
    const Pic::Inpaint::Model &m = Pic::Upscale::model();
    status->setText(QStringLiteral("%1 (%2), on this computer. %3")
                        .arg(m.name, m.licence,
                             Pic::Upscale::isInstalled()
                                 ? QStringLiteral("Ready.")
                                 : QStringLiteral("Downloaded on first use (%1 MB).")
                                       .arg(m.bytes / 1e6, 0, 'f', 1)));
    layout->addWidget(status);

    auto *buttons = okCancel(&dialog);
    QPushButton *go = buttons->button(QDialogButtonBox::Ok);
    go->setText(QStringLiteral("Upscale"));
    go->setObjectName(QStringLiteral("upscaleGo"));
    go->setEnabled(fits(2));
    layout->addWidget(buttons);

    // OK runs the model and closes only once there is a result; Cancel in the
    // progress dialog leaves this one open to choose again.
    QImage result;
    QObject::disconnect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    Pic::Upscale::Engine engine;
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const int k = by4->isChecked() ? 4 : 2;
        double seconds = 0;
        result = runModel(
            &dialog, QStringLiteral("Upscale"),
            QStringLiteral("Upscale makes the picture bigger and sharper"), realEsrgan(),
            engine.isLoaded(),
            [&](QString *error) { return engine.load(Pic::Upscale::modelPath(), error); },
            [&] { engine.cancel(); }, QStringLiteral("Upscaling"),
            [&](const std::function<bool(int, int)> &progress, QString *error) {
                return Pic::Upscale::upscale(
                    picture, k,
                    [&engine](const QImage &image, QString *why) {
                        return engine.enlarge(image, why);
                    },
                    progress, error);
            },
            &seconds);
        if (result.isNull())
            return;
        if (factor)
            *factor = k;
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted)
        return {};
    return result;
}

// ----------------------------------------------------- §14.16 Photo Filters

bool photoFilters(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                  const QString &objectId, const QImage &selection)
{
    const Doc::PageObject *object = pictureAt(publication, objectId);
    if (!object)
        return false;
    const QImage picture = Doc::pictureBits(publication, *object, QSize(720, 720)).image;
    if (picture.isNull()) {
        QMessageBox::information(parent, QStringLiteral("Photo Filters"),
                                 QStringLiteral("That frame has no picture to adjust yet."));
        return false;
    }

    Pic::Settings settings = object->picture;
    Pic::Stack &stack = settings.filters;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("photoFiltersDialog"));
    dialog.setWindowTitle(QStringLiteral("Photo Filters"));
    dialog.resize(900, 600);
    auto *layout = new QHBoxLayout(&dialog);

    auto *preview = new BrushPreview(picture, &dialog);
    layout->addWidget(preview, 1);

    auto *right = new QVBoxLayout;
    layout->addLayout(right);

    // --- the categories, and the filters in each (§14.16's three) ---
    auto *category = new QComboBox(&dialog);
    category->setObjectName(QStringLiteral("filterCategory"));
    category->addItem(QStringLiteral("Favourites"), -1);
    category->addItem(QStringLiteral("Adjustments"), int(Pic::FilterCategory::Adjustment));
    category->addItem(QStringLiteral("Effects"), int(Pic::FilterCategory::Effect));
    category->setCurrentIndex(1);
    right->addWidget(category);

    auto *available = new QListWidget(&dialog);
    available->setObjectName(QStringLiteral("filterCatalogue"));
    available->setMaximumHeight(140);
    right->addWidget(available);

    auto *add = new QPushButton(QStringLiteral("Add to the stack"), &dialog);
    add->setObjectName(QStringLiteral("filterAdd"));
    right->addWidget(add);

    // --- the stack, bottom first, and what is selected in it ---
    right->addWidget(new QLabel(QStringLiteral("Applied, bottom first"), &dialog));
    auto *applied = new QListWidget(&dialog);
    applied->setObjectName(QStringLiteral("filterStack"));
    applied->setMaximumHeight(130);
    right->addWidget(applied);

    auto *row = new QHBoxLayout;
    auto *up = new QPushButton(QStringLiteral("Up"), &dialog);
    up->setObjectName(QStringLiteral("filterUp"));
    auto *down = new QPushButton(QStringLiteral("Down"), &dialog);
    down->setObjectName(QStringLiteral("filterDown"));
    auto *remove = new QPushButton(QStringLiteral("Remove"), &dialog);
    remove->setObjectName(QStringLiteral("filterRemove"));
    row->addWidget(up);
    row->addWidget(down);
    row->addWidget(remove);
    right->addLayout(row);

    // --- the selected filter's own parameters, built from the table ---
    auto *parameters = new QGroupBox(QStringLiteral("Filter"), &dialog);
    parameters->setObjectName(QStringLiteral("filterParameters"));
    auto *parameterForm = new QFormLayout(parameters);
    right->addWidget(parameters);

    auto *brush = new QGroupBox(QStringLiteral("Brush this filter on"), &dialog);
    auto *brushForm = new QFormLayout(brush);
    auto *brushOn = new QCheckBox(QStringLiteral("Paint where it applies"), brush);
    brushOn->setObjectName(QStringLiteral("filterBrushOn"));
    brushForm->addRow(brushOn);
    auto *brushSize = new QSlider(Qt::Horizontal, brush);
    brushSize->setObjectName(QStringLiteral("filterBrushSize"));
    brushSize->setRange(1, 40);
    brushSize->setValue(8);
    brushForm->addRow(QStringLiteral("Size"), brushSize);
    auto *brushErase = new QCheckBox(QStringLiteral("Rub out instead"), brush);
    brushErase->setObjectName(QStringLiteral("filterBrushErase"));
    brushForm->addRow(brushErase);
    right->addWidget(brush);

    // The ants as a mask, encoded once for every filter added under them.
    Pic::Mask inAnts;
    inAnts.setCoverage(selection);
    if (!inAnts.coverage.isEmpty()) {
        // PhotoCraft's adjustment previews and applies through the selection
        // as its mask (adjust_preview.rs `base_document`, adjust_params.rs
        // `destructive_adjust`); here a filter added under the ants starts
        // with them as its mask, which the brush then edits (JAN-1068).
        auto *note = new QLabel(QStringLiteral("A filter you add applies inside the marching "
                                               "ants. Brush to change where."),
                                brush);
        note->setObjectName(QStringLiteral("filterSelectionNote"));
        note->setWordWrap(true);
        brushForm->addRow(note);
    }

    auto *favouriteRow = new QHBoxLayout;
    auto *saveFavourite = new QPushButton(QStringLiteral("Save as favourite"), &dialog);
    saveFavourite->setObjectName(QStringLiteral("filterSaveFavourite"));
    favouriteRow->addWidget(saveFavourite);
    right->addLayout(favouriteRow);
    right->addStretch();

    const auto selected = [applied]() { return applied->currentRow(); };

    // Auto Focus's mask is the background: the subject MobileSAM finds, the
    // other way round, so the brush adds blur and rubs it out as it does for
    // any filter. Asked of a larger copy than the preview, because the mask
    // is kept and drawn again at the size the page is printed at.
    QImage large;
    const auto pickSubject = [&](Pic::Filter &filter) {
        if (large.isNull())
            large = Doc::pictureBits(publication, *object, QSize(2048, 2048)).image;
        QImage background = chooseSubject(&dialog, large);
        if (background.isNull())
            return false;
        background.invertPixels();
        filter.mask = Pic::Mask();
        filter.mask.setCoverage(background);
        return true;
    };

    const auto refreshPreview = [&] { preview->setPreview(stack.apply(picture)); };

    const auto refreshStack = [&] {
        const int keep = applied->currentRow();
        // Quiet, so relabelling the list does not rebuild the parameter form:
        // a value change lands here, and rebuilding would delete the spin box
        // or tick box mid-edit (typing "120" lost the box after the "1").
        // Adding, removing and moving rebuild the form themselves.
        const QSignalBlocker quiet(applied);
        applied->clear();
        for (const Pic::Filter &filter : stack.filters) {
            const Pic::FilterDefinition *d = Pic::filterDefinition(filter.kind);
            QString label = d ? d->label : QStringLiteral("Filter");
            if (!filter.enabled)
                label += QStringLiteral(" (off)");
            if (filter.kind == Pic::FilterKind::AutoFocus && !filter.mask.coverage.isEmpty())
                label += QStringLiteral(" (behind the subject)");
            else if (!filter.mask.coverage.isEmpty() && filter.mask.strokes.isEmpty())
                label += QStringLiteral(" (in the selection)");
            else if (!filter.mask.isWholePicture())
                label += QStringLiteral(" (brushed)");
            applied->addItem(label);
        }
        applied->setCurrentRow(qBound(-1, keep, stack.filters.size() - 1));
        refreshPreview();
    };

    std::function<void()> refreshParameters;
    refreshParameters = [&] {
        // Rebuilt rather than hidden: a filter has between nought and three
        // parameters and the table is the only thing that knows which, so the
        // form is built from the table every time — the same trick the 24
        // Smart Shapes' sliders use.
        while (parameterForm->rowCount())
            parameterForm->removeRow(0);
        const int index = selected();
        if (index < 0 || index >= stack.filters.size()) {
            parameters->setTitle(QStringLiteral("Filter"));
            brush->setEnabled(false);
            return;
        }
        brush->setEnabled(true);
        Pic::Filter &filter = stack.filters[index];
        const Pic::FilterDefinition *d = Pic::filterDefinition(filter.kind);
        parameters->setTitle(d ? d->label : QStringLiteral("Filter"));

        auto *enabled = new QCheckBox(QStringLiteral("Switched on"), parameters);
        enabled->setObjectName(QStringLiteral("filterEnabled"));
        enabled->setChecked(filter.enabled);
        QObject::connect(enabled, &QCheckBox::toggled, parameters,
                         [&filter, &refreshStack](bool on) {
                             filter.enabled = on;
                             refreshStack();
                         });
        parameterForm->addRow(enabled);

        if (!d)
            return;
        // Hue/Saturation's two hues: the turn while Colourise is off, the
        // colour while it is on, so only the one in use can be edited.
        const auto showHues = [parameters, &filter] {
            if (filter.kind != Pic::FilterKind::HueSaturation)
                return;
            const bool colourise = filter.value(3) >= 0.5;
            if (auto *turn = parameters->findChild<QWidget *>(QStringLiteral("filterValue0")))
                turn->setEnabled(!colourise);
            if (auto *colour = parameters->findChild<QWidget *>(QStringLiteral("filterValue4")))
                colour->setEnabled(colourise);
        };
        for (int i = 0; i < d->parameters.size(); ++i) {
            const Pic::FilterParameter &parameter = d->parameters.at(i);
            if (parameter.isSwitch) {
                auto *box = new QCheckBox(parameter.name, parameters);
                box->setObjectName(QStringLiteral("filterValue%1").arg(i));
                box->setChecked(filter.value(i) >= 0.5);
                QObject::connect(box, &QCheckBox::toggled, parameters,
                                 [&filter, i, parameters, showHues, &refreshStack](bool on) {
                                     filter.setValue(i, on ? 1.0 : 0.0);
                                     // PhotoCraft: ticking Colorize starts the
                                     // saturation at 25%, so the tick shows.
                                     if (on && filter.kind == Pic::FilterKind::HueSaturation
                                         && qFuzzyIsNull(filter.value(1))) {
                                         if (auto *sat = parameters->findChild<QDoubleSpinBox *>(
                                                 QStringLiteral("filterValue1")))
                                             sat->setValue(25);
                                     }
                                     showHues();
                                     refreshStack();
                                 });
                parameterForm->addRow(box);
                continue;
            }
            // A "%" parameter is stored as a fraction, 0.5 for 50%, and shown
            // as the percentage a person reads and types (JAN-1079) -- as
            // the context toolbar's Brightness and Contrast already do.
            const bool percent = parameter.unit == QLatin1String("%");
            const double scale = percent ? 100.0 : 1.0;
            auto *spin = new QDoubleSpinBox(parameters);
            spin->setObjectName(QStringLiteral("filterValue%1").arg(i));
            spin->setDecimals(percent ? 0 : 2);
            spin->setRange(parameter.minimum * scale, parameter.maximum * scale);
            spin->setSingleStep((parameter.maximum - parameter.minimum) * scale / 20.0);
            spin->setValue(filter.value(i) * scale);
            if (!parameter.unit.isEmpty())
                spin->setSuffix(QStringLiteral(" ") + parameter.unit);
            QObject::connect(spin, &QDoubleSpinBox::valueChanged, parameters,
                             [&filter, i, scale, &refreshStack](double v) {
                                 filter.setValue(i, v / scale);
                                 refreshStack();
                             });
            parameterForm->addRow(parameter.name, spin);
        }
        showHues();
        if (filter.kind == Pic::FilterKind::AutoFocus) {
            auto *again = new QPushButton(QStringLiteral("Pick the Subject Again…"), parameters);
            again->setObjectName(QStringLiteral("autoFocusPickSubject"));
            QObject::connect(again, &QPushButton::clicked, parameters, [&, index] {
                // The mask is replaced where it is, so the brush still points
                // at it; the form is not rebuilt under the button pressed.
                if (pickSubject(stack.filters[index])) {
                    refreshStack();
                    brushOn->setChecked(true);
                }
            });
            parameterForm->addRow(again);
        }

        brushOn->setChecked(!filter.mask.isWholePicture());
        preview->setTarget(brushOn->isChecked() ? &filter.mask : nullptr);
        preview->setBrush(brushSize->value() / 200.0, !brushErase->isChecked());
    };

    const auto refreshCatalogue = [&] {
        available->clear();
        const int which = category->currentData().toInt();
        if (which < 0) {
            for (const QString &name : Pic::Favourites::names()) {
                auto *item = new QListWidgetItem(name, available);
                item->setData(Qt::UserRole, name);
            }
            return;
        }
        for (const Pic::FilterDefinition &d : Pic::filterDefinitions()) {
            if (int(d.category) != which)
                continue;
            auto *item = new QListWidgetItem(d.label, available);
            item->setData(Qt::UserRole, d.id);
        }
    };

    QObject::connect(category, &QComboBox::currentIndexChanged, &dialog, refreshCatalogue);
    QObject::connect(applied, &QListWidget::currentRowChanged, &dialog,
                     [&refreshParameters] { refreshParameters(); });
    QObject::connect(add, &QPushButton::clicked, &dialog, [&] {
        QListWidgetItem *item = available->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        const qsizetype from = stack.filters.size();
        if (category->currentData().toInt() < 0) {
            // A favourite is a whole stack, which is the point of it: "the
            // three things I always do to a photograph", in one click.
            const Pic::Stack favourite = Pic::Favourites::load(id);
            stack.filters += favourite.filters;
        } else if (const Pic::FilterDefinition *d = Pic::filterDefinition(id)) {
            Pic::Filter filter = Pic::Filter::make(d->kind);
            // Under the ants the ants say where it blurs; otherwise the
            // subject is asked for, and Cancel there is Cancel here.
            if (d->kind == Pic::FilterKind::AutoFocus && inAnts.coverage.isEmpty()
                && !pickSubject(filter))
                return;
            stack.filters.append(filter);
        }
        // Under the ants, what was added applies only inside them, unless a
        // favourite brought brushwork of its own.
        if (!inAnts.coverage.isEmpty())
            for (qsizetype i = from; i < stack.filters.size(); ++i)
                if (stack.filters[i].mask.isWholePicture())
                    stack.filters[i].mask = inAnts;
        refreshStack();
        applied->setCurrentRow(stack.filters.size() - 1);
        refreshParameters();
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int index = selected();
        if (index < 0 || index >= stack.filters.size())
            return;
        stack.filters.removeAt(index);
        refreshStack();
        refreshParameters();
    });
    const auto move = [&](int by) {
        const int index = selected();
        const int to = index + by;
        if (index < 0 || to < 0 || index >= stack.filters.size() || to >= stack.filters.size())
            return;
        stack.filters.move(index, to);
        refreshStack();
        applied->setCurrentRow(to);
        refreshParameters();
    };
    QObject::connect(up, &QPushButton::clicked, &dialog, [&move] { move(-1); });
    QObject::connect(down, &QPushButton::clicked, &dialog, [&move] { move(1); });
    QObject::connect(brushOn, &QCheckBox::toggled, &dialog, [&](bool on) {
        const int index = selected();
        if (index < 0 || index >= stack.filters.size())
            return;
        if (!on)
            stack.filters[index].mask = Pic::Mask();
        preview->setTarget(on ? &stack.filters[index].mask : nullptr);
        refreshStack();
    });
    QObject::connect(brushSize, &QSlider::valueChanged, &dialog, [&] {
        preview->setBrush(brushSize->value() / 200.0, !brushErase->isChecked());
    });
    QObject::connect(brushErase, &QCheckBox::toggled, &dialog, [&] {
        preview->setBrush(brushSize->value() / 200.0, !brushErase->isChecked());
    });
    QObject::connect(saveFavourite, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        const QString name = QInputDialog::getText(&dialog, QStringLiteral("Save as favourite"),
                                                   QStringLiteral("Call it"), QLineEdit::Normal,
                                                   QString(), &ok);
        if (!ok || name.trimmed().isEmpty())
            return;
        Pic::Favourites::save(name, stack);
        if (category->currentData().toInt() < 0)
            refreshCatalogue();
    });
    preview->onStroke = [&refreshStack] { refreshStack(); };

    refreshCatalogue();
    refreshStack();
    refreshParameters();

    right->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;
    return commit(publication, undo, objectId, settings, QStringLiteral("Photo Filters"));
}

// --------------------------------------------------- §14.17 QR Code Content

bool qrContent(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QString &objectId, Pic::QrSettings *out)
{
    Pic::QrSettings settings;
    const Doc::PageObject *object = publication ? publication->object(objectId) : nullptr;
    if (object && object->type == Doc::ObjectType::QrCode)
        settings = object->qr;
    else if (out)
        settings = *out;
    else if (!objectId.isEmpty())
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("qrCodeContentDialog"));
    dialog.setWindowTitle(QStringLiteral("QR Code Content"));
    dialog.resize(520, 520);
    auto *layout = new QVBoxLayout(&dialog);

    auto *type = new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("qrType"));
    for (Pic::QrType kind : Pic::qrTypes())
        type->addItem(Pic::qrTypeName(kind), int(kind));
    type->setCurrentIndex(type->findData(int(settings.content.type)));
    auto *typeForm = new QFormLayout;
    typeForm->addRow(QStringLiteral("This code is"), type);
    layout->addLayout(typeForm);

    // The fields, rebuilt when the type changes: each of the seven types has
    // its own, and the field names come from QrContent rather than from here,
    // so the dialog and the encoder cannot disagree about what a VCard holds.
    auto *fields = new QGroupBox(QStringLiteral("Content"), &dialog);
    auto *fieldForm = new QFormLayout(fields);
    layout->addWidget(fields);

    auto *preview = new QLabel(&dialog);
    preview->setObjectName(QStringLiteral("qrPreview"));
    preview->setMinimumHeight(140);
    preview->setAlignment(Qt::AlignCenter);
    layout->addWidget(preview);

    auto *status = new QLabel(&dialog);
    status->setObjectName(QStringLiteral("qrStatus"));
    status->setWordWrap(true);
    layout->addWidget(status);

    auto *options = new QFormLayout;
    auto *ecc = new QComboBox(&dialog);
    ecc->setObjectName(QStringLiteral("qrEcc"));
    for (Pic::QrEcc level :
         {Pic::QrEcc::Low, Pic::QrEcc::Medium, Pic::QrEcc::Quartile, Pic::QrEcc::High})
        ecc->addItem(Pic::qrEccName(level), int(level));
    ecc->setCurrentIndex(ecc->findData(int(settings.ecc)));
    options->addRow(QStringLiteral("Error correction"), ecc);
    auto *quiet = new QSpinBox(&dialog);
    quiet->setObjectName(QStringLiteral("qrQuietZone"));
    quiet->setRange(0, 8);
    quiet->setValue(settings.quietZone);
    quiet->setSuffix(QStringLiteral(" modules"));
    options->addRow(QStringLiteral("Quiet zone"), quiet);
    auto *square = new QCheckBox(QStringLiteral("Keep it square"), &dialog);
    square->setObjectName(QStringLiteral("qrLockSquare"));
    square->setChecked(settings.lockSquare);
    options->addRow(square);
    layout->addLayout(options);

    std::function<void()> refresh;
    QVector<QLineEdit *> editors;
    QPlainTextEdit *multiline = nullptr;

    const auto readFields = [&] {
        const QStringList names = Pic::QrContent::fieldsFor(settings.content.type);
        for (int i = 0; i < names.size() && i < editors.size(); ++i)
            settings.content.fields.insert(names.at(i), editors.at(i)->text());
        if (multiline && !names.isEmpty())
            settings.content.fields.insert(names.first(), multiline->toPlainText());
    };

    const auto rebuild = [&] {
        editors.clear();
        multiline = nullptr;
        while (fieldForm->rowCount())
            fieldForm->removeRow(0);
        const QStringList names = Pic::QrContent::fieldsFor(settings.content.type);
        if (settings.content.type == Pic::QrType::PlainText) {
            // Plain text is the one type that wants room: a note, an address,
            // a few lines of anything.
            multiline = new QPlainTextEdit(settings.content.fields.value(names.first()), fields);
            multiline->setObjectName(QStringLiteral("qrField0"));
            multiline->setMaximumHeight(90);
            QObject::connect(multiline, &QPlainTextEdit::textChanged, fields,
                             [&refresh] { refresh(); });
            fieldForm->addRow(names.first(), multiline);
            return;
        }
        for (int i = 0; i < names.size(); ++i) {
            auto *edit = new QLineEdit(settings.content.fields.value(names.at(i)), fields);
            edit->setObjectName(QStringLiteral("qrField%1").arg(i));
            QObject::connect(edit, &QLineEdit::textChanged, fields, [&refresh] { refresh(); });
            editors.append(edit);
            fieldForm->addRow(names.at(i), edit);
        }
    };

    refresh = [&] {
        readFields();
        settings.ecc = Pic::QrEcc(ecc->currentData().toInt());
        settings.quietZone = quiet->value();
        settings.lockSquare = square->isChecked();
        const QString text = settings.content.encoded();
        const Pic::QrCode code = settings.code();
        if (text.isEmpty()) {
            preview->setPixmap(QPixmap());
            status->setText(QStringLiteral("Nothing to encode yet."));
            return;
        }
        if (!code.isValid()) {
            preview->setPixmap(QPixmap());
            status->setText(QStringLiteral("That is %1 characters. The most a QR code holds at "
                                           "%2 error correction is %3 — shorten it, or choose "
                                           "less error correction.")
                                .arg(text.size())
                                .arg(Pic::qrEccName(settings.ecc))
                                .arg(Pic::QrCode::capacity(40, settings.ecc)));
            return;
        }
        const int side = 132;
        QImage image(side, side, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawPath(Pic::qrPath(code, side, settings.quietZone));
        p.end();
        preview->setPixmap(QPixmap::fromImage(image));
        status->setText(QStringLiteral("Version %1, %2 error correction, %3 × %3 modules. "
                                       "%4 of %5 characters used.")
                            .arg(code.version)
                            .arg(Pic::qrEccName(code.ecc))
                            .arg(code.size)
                            .arg(text.size())
                            .arg(Pic::QrCode::capacity(code.version, code.ecc)));
    };

    QObject::connect(type, &QComboBox::currentIndexChanged, &dialog, [&] {
        settings.content.type = Pic::QrType(type->currentData().toInt());
        rebuild();
        refresh();
    });
    QObject::connect(ecc, &QComboBox::currentIndexChanged, &dialog, [&refresh] { refresh(); });
    QObject::connect(quiet, &QSpinBox::valueChanged, &dialog, [&refresh] { refresh(); });
    QObject::connect(square, &QCheckBox::toggled, &dialog, [&refresh] { refresh(); });

    rebuild();
    refresh();
    layout->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;
    refresh();

    if (out)
        *out = settings;
    if (objectId.isEmpty() || !publication || !undo)
        return true;
    QString error;
    if (!publication->setQrSettings(objectId, settings, &error)) {
        QMessageBox::warning(parent, QStringLiteral("QR Code"), error);
        return false;
    }
    return true;
}

// ----------------------------------------------- the shared picture library

QString pickFromLibrary(QWidget *parent)
{
    const QVector<Pic::Category> categories = Pic::categories();

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pictureLibraryDialog"));
    dialog.setWindowTitle(QStringLiteral("Picture from Library"));
    dialog.resize(640, 620);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(
        QStringLiteral("The shared <b>just a…</b> picture library. Pick a category, then a "
                       "picture — or browse for one anywhere on this computer."),
        &dialog));

    QString chosen;

    auto *browseRow = new QHBoxLayout;
    auto *browse = new QPushButton(QStringLiteral("Browse…"), &dialog);
    browse->setObjectName(QStringLiteral("libraryBrowse"));
    auto *chosenLabel = new QLabel(QStringLiteral("Nothing chosen yet."), &dialog);
    chosenLabel->setObjectName(QStringLiteral("libraryChosen"));
    browseRow->addWidget(browse);
    browseRow->addWidget(chosenLabel, 1);
    layout->addLayout(browseRow);

    auto *category = new QComboBox(&dialog);
    category->setObjectName(QStringLiteral("libraryCategory"));
    for (const Pic::Category &entry : categories)
        category->addItem(QStringLiteral("%1 (%2)").arg(entry.label).arg(entry.count),
                          entry.path);
    layout->addWidget(category);

    auto *grid = new QListWidget(&dialog);
    grid->setObjectName(QStringLiteral("libraryGrid"));
    grid->setViewMode(QListView::IconMode);
    grid->setIconSize(QSize(96, 96));
    grid->setResizeMode(QListView::Adjust);
    grid->setSpacing(6);
    layout->addWidget(grid, 1);

    if (categories.isEmpty()) {
        category->setEnabled(false);
        category->addItem(
            QStringLiteral("No library yet — put pictures in %1")
                .arg(Pic::sharedFolder(Pic::SharedFolder::Pictures)));
        grid->setEnabled(false);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    const auto choose = [&](const QString &path) {
        chosen = path;
        chosenLabel->setText(QStringLiteral("Chosen: %1").arg(QFileInfo(path).fileName()));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
    };

    // Only the current category's thumbnails are built, and each is decoded
    // small by QImageReader rather than loaded and scaled — the stock
    // photographs are several megabytes each, so a grid of forty loaded at
    // full size is a gigabyte and several seconds (the note in the Python
    // app's library_thumbnail()).
    const auto fill = [&] {
        grid->clear();
        const QString path = category->currentData().toString();
        if (path.isEmpty())
            return;
        for (const QString &picture : Pic::picturesIn(path)) {
            auto *item = new QListWidgetItem(grid);
            const QPixmap thumbnail = Pic::thumbnail(picture, 96);
            if (!thumbnail.isNull())
                item->setIcon(QIcon(thumbnail));
            item->setToolTip(QFileInfo(picture).fileName());
            item->setData(Qt::UserRole, picture);
        }
    };
    QObject::connect(category, &QComboBox::currentIndexChanged, &dialog, fill);
    QObject::connect(grid, &QListWidget::currentItemChanged, &dialog,
                     [&choose](QListWidgetItem *item) {
                         if (item)
                             choose(item->data(Qt::UserRole).toString());
                     });
    QObject::connect(grid, &QListWidget::itemDoubleClicked, &dialog,
                     [&dialog, &choose](QListWidgetItem *item) {
                         choose(item->data(Qt::UserRole).toString());
                         dialog.accept();
                     });
    QObject::connect(browse, &QPushButton::clicked, &dialog, [&] {
        const QString path = QFileDialog::getOpenFileName(
            &dialog, QStringLiteral("Choose a picture"),
            Pic::sharedFolder(Pic::SharedFolder::Pictures), Pic::openFilter());
        if (!path.isEmpty())
            choose(path);
    });
    fill();

    if (dialog.exec() != QDialog::Accepted)
        return QString();
    return chosen;
}

QString aiPrompt(QWidget *parent)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("aiPromptDialog"));
    dialog.setWindowTitle(QStringLiteral("Create with AI"));
    dialog.setMinimumWidth(480);
    auto *layout = new QVBoxLayout(&dialog);

    auto *ask = new QLabel(QStringLiteral("<b>Describe the picture you want:</b>"), &dialog);
    layout->addWidget(ask);

    auto *prompt = new QPlainTextEdit(&dialog);
    prompt->setObjectName(QStringLiteral("aiPromptText"));
    prompt->setPlaceholderText(
        QStringLiteral("a calm watercolour of a lighthouse at dawn, soft colours"));
    prompt->setFixedHeight(84);
    layout->addWidget(prompt);

    // One provider, named, with what it costs, what it needs and what it puts
    // on the picture. There is no control under this line because there is
    // nothing to configure: the whole point of JAN-284 is that this
    // application never asks for a key.
    //
    // The watermark is said here rather than discovered on a proof. The free
    // service marks what it makes, and a page-layout application whose next
    // step is a press-ready PDF has to say so before the picture is on the
    // page, not after.
    auto *who = new QLabel(QStringLiteral("Made by <b>%1</b> — free, no account and no "
                                          "sign-in. It needs the internet, and it puts "
                                          "a small <b>%1</b> mark in the corner of what "
                                          "it makes.")
                               .arg(Pic::Ai::providerName()),
                           &dialog);
    who->setObjectName(QStringLiteral("aiProvider"));
    who->setWordWrap(true);
    layout->addWidget(who);

    auto *buttons = okCancel(&dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Generate"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    layout->addWidget(buttons);

    // Generate is off until there is something to generate from, which is a
    // better answer to an empty box than a message box about it.
    QObject::connect(prompt, &QPlainTextEdit::textChanged, &dialog, [prompt, buttons] {
        buttons->button(QDialogButtonBox::Ok)
            ->setEnabled(!prompt->toPlainText().simplified().isEmpty());
    });

    if (dialog.exec() != QDialog::Accepted)
        return QString();
    return prompt->toPlainText().simplified();
}

} // namespace PictureDialogs

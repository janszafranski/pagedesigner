#include "PictureDialogs.h"

#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../pic/AiImage.h"
#include "../pic/PictureLibrary.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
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
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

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
            if (!filter.mask.coverage.isEmpty() && filter.mask.strokes.isEmpty())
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
            stack.filters.append(Pic::Filter::make(d->kind));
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

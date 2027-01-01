#include "ColourDialogs.h"

#include "../IconLoader.h"
#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../pic/ImageStore.h"
#include "../pic/Texture.h"
#include "Dialogs.h"
#include "Paint.h"
#include "Render.h"
#include "ScreenColour.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

using Doc::PageObject;
using Doc::Publication;

namespace ColourDialogs {

QIcon swatchIcon(const Ink::Colour &colour, const Ink::Context &ink, int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    const QColor shown = Ink::display(colour, ink);
    p.setBrush(shown.isValid() ? shown : QColor(Qt::white));
    p.setPen(QColor(0, 0, 0, 60));
    p.drawRect(0, 0, size - 1, size - 1);
    if (!shown.isValid()) {
        p.setPen(QPen(QColor(200, 60, 60), 1.5));
        p.drawLine(1, size - 2, size - 2, 1);
    }
    p.end();
    return QIcon(pixmap);
}

namespace {

QDialogButtonBox *okCancel(QDialog *dialog)
{
    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

/** The colours a picker offers in one click: the publication's palette, its
 *  scheme's five, then the standard CMYK palette. */
QVector<Ink::Colour> offeredColours(const Publication *publication)
{
    QVector<Ink::Colour> offered;
    if (publication) {
        for (const Ink::Swatch &s : publication->palette().swatches())
            offered.append(s.colour);
        if (!publication->scheme().isEmpty())
            for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot)
                offered.append(Ink::Colour::schemeSlot(slot));
    }
    // Kept alive while it is walked: the temporary's swatches would otherwise
    // be a dangling reference.
    const Ink::Palette standard = Ink::Palette::standardCmyk();
    for (const Ink::Swatch &s : standard.swatches())
        offered.append(s.colour);
    return offered;
}

// inSpace() used to live here. It moved to Ink::inSpace() (colour/Colour.h)
// when the Colour *panel*'s Model drop-down was connected (JAN-805): the panel
// needs the identical conversion, and a second hand-written copy of it is
// exactly how the two drop-downs would drift apart.
using Ink::inSpace;

/** The selection's first object, which is what a dialog over a selection shows
 *  and what Cancel has to leave alone. */
const PageObject *first(Publication *publication, const QStringList &ids)
{
    if (!publication || ids.isEmpty())
        return nullptr;
    return publication->object(ids.first());
}

/** A live preview of one appearance, drawn by the renderer itself so that the
 *  preview and the page cannot disagree. */
class Preview : public QWidget
{
public:
    Preview(QWidget *parent, Publication *publication)
        : QWidget(parent)
        , m_publication(publication)
    {
        setObjectName(QStringLiteral("preview"));
        setMinimumSize(160, 110);
    }

    /** Not `show()`: that is QWidget's, and a preview that hid it would be a
     *  trap for the next person to call it. */
    void setObject(const PageObject &object)
    {
        m_object = object;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(rect(), Qt::white);
        p.setPen(QColor(0, 0, 0, 40));
        p.drawRect(0, 0, width() - 1, height() - 1);

        PageObject sample = m_object;
        const double margin = 18;
        sample.box = QRectF(0, 0, width() - margin * 2, height() - margin * 2);
        sample.rotation = 0;
        sample.shearX = sample.shearY = 0;
        Render::Options options;
        options.scale = 1.0;
        options.origin = QPointF(margin, margin);
        options.frameEdges = false;
        options.flowIndicators = false;
        if (m_publication)
            options.ink = m_publication->inkContext();
        Render::paintObject(p, m_publication, sample, options);
    }

private:
    Publication *m_publication = nullptr;
    PageObject m_object;
};

/** Apply @a change to every unlocked object in @a ids as one undo entry. */
bool applyToSelection(Publication *publication, Doc::UndoStack *undo, const QStringList &ids,
                      const QString &name,
                      const std::function<void(PageObject &)> &change)
{
    if (!publication || !undo || ids.isEmpty())
        return false;
    undo->begin();
    int changed = 0;
    for (const QString &id : ids) {
        const PageObject *o = publication->object(id);
        if (!o || o->locked)
            continue;
        PageObject edited = *o;
        change(edited);
        if (edited.toJson() == o->toJson())
            continue;
        publication->updateObject(edited);
        ++changed;
    }
    if (changed == 0) {
        undo->abandon();
        return false;
    }
    undo->commit(name);
    undo->breakMerge();
    return true;
}

} // namespace

// ------------------------------------------------- §14.33 Colour Selector

Ink::Colour selectColour(QWidget *parent, const Ink::Colour &initial,
                         Publication *publication, const QString &title, bool *accepted)
{
    if (accepted)
        *accepted = false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("colourSelectorDialog"));
    dialog.setWindowTitle(title.isEmpty() ? QStringLiteral("Colour Selector") : title);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    const Ink::Context ink = publication ? publication->inkContext() : Ink::Context();
    Ink::Colour colour = initial.isSet() ? initial : Ink::Colour::cmykPercent(0, 0, 0, 100);

    auto *model = new QComboBox(&dialog);
    model->setObjectName(QStringLiteral("colourModel"));
    for (Ink::Space space : {Ink::Space::Rgb, Ink::Space::Cmyk, Ink::Space::Hsl,
                             Ink::Space::Grey, Ink::Space::Registration})
        model->addItem(Ink::spaceName(space), int(space));
    form->addRow(QStringLiteral("Model"), model);

    QDoubleSpinBox *channel[4] = {nullptr};
    QLabel *channelLabel[4] = {nullptr};
    for (int i = 0; i < 4; ++i) {
        channel[i] = new QDoubleSpinBox(&dialog);
        channel[i]->setObjectName(QStringLiteral("colourChannel%1").arg(i + 1));
        channel[i]->setDecimals(1);
        channel[i]->setRange(0, 360);
        channelLabel[i] = new QLabel(&dialog);
        form->addRow(channelLabel[i], channel[i]);
    }

    auto *hex = new QLineEdit(&dialog);
    hex->setObjectName(QStringLiteral("colourHex"));
    form->addRow(QStringLiteral("Hex"), hex);

    auto *tint = new QDoubleSpinBox(&dialog);
    tint->setObjectName(QStringLiteral("colourTint"));
    tint->setRange(-100, 100);
    tint->setSuffix(QStringLiteral("%"));
    tint->setValue(colour.tint);
    form->addRow(QStringLiteral("Tint"), tint);

    auto *spot = new QCheckBox(QStringLiteral("Spot Colour"), &dialog);
    spot->setObjectName(QStringLiteral("colourSpot"));
    spot->setChecked(colour.space == Ink::Space::Spot);
    form->addRow(spot);

    auto *inkName = new QComboBox(&dialog);
    inkName->setObjectName(QStringLiteral("colourInk"));
    inkName->setEditable(true);
    if (publication)
        for (const QString &name : publication->palette().inkNames())
            inkName->addItem(name);
    const Ink::Palette trade = Ink::Palette::tradeInks();
    for (const QString &name : trade.inkNames())
        if (inkName->findText(name) < 0)
            inkName->addItem(name);
    if (colour.space == Ink::Space::Spot)
        inkName->setCurrentText(colour.spot);
    form->addRow(QStringLiteral("Ink"), inkName);

    auto *gamut = new QLabel(QStringLiteral("Outside the output profile"), &dialog);
    gamut->setObjectName(QStringLiteral("colourGamut"));
    gamut->setVisible(false);
    layout->addWidget(gamut);

    // The palette, the scheme's five, and a preview of what has been chosen.
    auto *swatches = new QListWidget(&dialog);
    swatches->setObjectName(QStringLiteral("colourSwatches"));
    swatches->setViewMode(QListView::IconMode);
    swatches->setFlow(QListView::LeftToRight);
    swatches->setWrapping(true);
    swatches->setIconSize(QSize(20, 20));
    swatches->setFixedHeight(80);
    const QVector<Ink::Colour> offered = offeredColours(publication);
    for (const Ink::Colour &c : offered)
        new QListWidgetItem(swatchIcon(c, ink), QString(), swatches);
    layout->addWidget(swatches);

    auto *preview = new QLabel(&dialog);
    preview->setObjectName(QStringLiteral("colourPreview"));
    preview->setFixedHeight(28);

    // The eyedropper (G6), beside the preview because the preview is what it
    // fills in. Python puts the same button in its colour dialog, and this is
    // the one affordance of its colour button this build did not have.
    auto *fromScreen = new QPushButton(QStringLiteral("Pick from Screen"), &dialog);
    fromScreen->setObjectName(QStringLiteral("colourPickFromScreen"));
    fromScreen->setIcon(Icons::icon(QStringLiteral("act-pick-from-screen")));
    fromScreen->setToolTip(ScreenColour::tooltip());
    auto *previewRow = new QHBoxLayout;
    previewRow->addWidget(preview, 1);
    previewRow->addWidget(fromScreen);
    layout->addLayout(previewRow);

    bool updating = false;
    const auto showColour = [&] {
        updating = true;
        const Ink::Colour shown = colour.space == Ink::Space::Spot && publication
                && publication->palette().ink(colour.spot)
            ? publication->palette().ink(colour.spot)->alternate
            : colour;
        const Ink::Space space = shown.isNamed() ? Ink::Space::Cmyk : shown.space;
        const int at = model->findData(int(space == Ink::Space::None ? Ink::Space::Cmyk
                                                                     : space));
        if (at >= 0)
            model->setCurrentIndex(at);

        static const char *const rgbNames[] = {"Red", "Green", "Blue", ""};
        static const char *const cmykNames[] = {"Cyan", "Magenta", "Yellow", "Black"};
        static const char *const hslNames[] = {"Hue", "Saturation", "Lightness", ""};
        static const char *const greyNames[] = {"Black", "", "", ""};
        const char *const *names = cmykNames;
        int count = 4;
        double values[4] = {0, 0, 0, 0};
        switch (Ink::Space(model->currentData().toInt())) {
        case Ink::Space::Rgb:
            names = rgbNames;
            count = 3;
            values[0] = shown.red() * 255;
            values[1] = shown.green() * 255;
            values[2] = shown.blue() * 255;
            for (int i = 0; i < 3; ++i)
                channel[i]->setRange(0, 255);
            break;
        case Ink::Space::Cmyk:
            values[0] = shown.cyan() * 100;
            values[1] = shown.magenta() * 100;
            values[2] = shown.yellow() * 100;
            values[3] = shown.black() * 100;
            for (int i = 0; i < 4; ++i)
                channel[i]->setRange(0, 100);
            break;
        case Ink::Space::Hsl:
            names = hslNames;
            count = 3;
            values[0] = shown.hue();
            values[1] = shown.saturation() * 100;
            values[2] = shown.lightness() * 100;
            channel[0]->setRange(0, 360);
            channel[1]->setRange(0, 100);
            channel[2]->setRange(0, 100);
            break;
        case Ink::Space::Grey:
            names = greyNames;
            count = 1;
            values[0] = shown.black() * 100;
            channel[0]->setRange(0, 100);
            break;
        default:
            count = 0;
            break;
        }
        for (int i = 0; i < 4; ++i) {
            const bool on = i < count;
            channel[i]->setVisible(on);
            channelLabel[i]->setVisible(on);
            if (!on)
                continue;
            channelLabel[i]->setText(QString::fromLatin1(names[i]));
            channel[i]->setValue(values[i]);
        }
        const QColor rgb = Ink::display(colour, ink);
        hex->setText(rgb.isValid() ? rgb.name(QColor::HexRgb) : QString());
        hex->setEnabled(Ink::Space(model->currentData().toInt()) == Ink::Space::Rgb);
        tint->setValue(colour.tint);
        spot->setChecked(colour.space == Ink::Space::Spot);
        inkName->setEnabled(spot->isChecked());
        if (publication)
            gamut->setVisible(publication->cms().isOutOfGamut(colour));
        QPixmap bar(160, 24);
        bar.fill(rgb.isValid() ? rgb : QColor(Qt::white));
        preview->setPixmap(bar);
        preview->setText(QString());
        updating = false;
    };

    const auto readFields = [&] {
        if (updating)
            return;
        const Ink::Space space = Ink::Space(model->currentData().toInt());
        Ink::Colour read;
        switch (space) {
        case Ink::Space::Rgb:
            read = Ink::Colour::rgb(channel[0]->value() / 255.0, channel[1]->value() / 255.0,
                                    channel[2]->value() / 255.0);
            break;
        case Ink::Space::Cmyk:
            read = Ink::Colour::cmykPercent(channel[0]->value(), channel[1]->value(),
                                            channel[2]->value(), channel[3]->value());
            break;
        case Ink::Space::Hsl:
            read = Ink::Colour::hsl(channel[0]->value(), channel[1]->value() / 100.0,
                                    channel[2]->value() / 100.0);
            break;
        case Ink::Space::Grey:
            read = Ink::Colour::grey(channel[0]->value() / 100.0);
            break;
        case Ink::Space::Registration:
            read = Ink::Colour::registration();
            break;
        default:
            break;
        }
        if (spot->isChecked() && !inkName->currentText().trimmed().isEmpty())
            colour = Ink::Colour::spotInk(inkName->currentText().trimmed(), tint->value());
        else
            colour = read.withTint(tint->value());
        showColour();
    };

    for (int i = 0; i < 4; ++i)
        QObject::connect(channel[i], &QDoubleSpinBox::valueChanged, &dialog,
                         [&readFields] { readFields(); });
    QObject::connect(model, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (updating)
            return;
        // Changing the model converts the colour into that space rather than
        // reinterpreting its numbers — see inSpace().
        colour = inSpace(Ink::display(colour, ink),
                         Ink::Space(model->currentData().toInt()), colour.tint);
        showColour();
    });
    QObject::connect(fromScreen, &QPushButton::clicked, &dialog, [&] {
        const QColor sampled = ScreenColour::pick();
        // Cancelled, or a session that cannot sample: leave the colour alone.
        // Never a colour the user did not choose.
        if (!sampled.isValid())
            return;
        // Into the model the dialog is already on, not back to RGB: somebody
        // who came here for CMYK wants the sampled colour in CMYK. It clears
        // the spot box by the same logic — a spot colour names an ink, and a
        // pixel is not an ink.
        colour = inSpace(sampled, Ink::Space(model->currentData().toInt()), tint->value());
        showColour();
    });
    QObject::connect(tint, &QDoubleSpinBox::valueChanged, &dialog,
                     [&readFields] { readFields(); });
    QObject::connect(spot, &QCheckBox::toggled, &dialog, [&readFields] { readFields(); });
    QObject::connect(inkName, &QComboBox::currentTextChanged, &dialog,
                     [&readFields] { readFields(); });
    QObject::connect(hex, &QLineEdit::editingFinished, &dialog, [&] {
        if (updating)
            return;
        const QColor typed(hex->text().trimmed());
        if (!typed.isValid())
            return;
        colour = Ink::Colour::fromQColor(typed).withTint(tint->value());
        showColour();
    });
    QObject::connect(swatches, &QListWidget::itemClicked, &dialog,
                     [&offered, swatches, &colour, &showColour](QListWidgetItem *item) {
                         const int at = swatches->row(item);
                         if (at >= 0 && at < offered.size()) {
                             colour = offered.at(at);
                             showColour();
                         }
                     });

    layout->addWidget(okCancel(&dialog));
    showColour();
    if (dialog.exec() != QDialog::Accepted)
        return initial;

    // A spot colour that names an ink the publication has not got defines it,
    // with the colour the dialog was showing as its fallback — otherwise
    // choosing "Gold" in a fresh publication would make a colour that
    // separates onto a plate nothing can describe.
    if (colour.space == Ink::Space::Spot && publication
        && !publication->palette().ink(colour.spot)) {
        Ink::Spot definition;
        definition.name = colour.spot;
        definition.alternate = trade.ink(colour.spot)
            ? trade.ink(colour.spot)->alternate
            : Ink::Colour::fromQColor(Ink::display(initial, ink));
        if (trade.ink(colour.spot))
            definition.overprint = trade.ink(colour.spot)->overprint;
        publication->defineInk(definition);
    }
    if (accepted)
        *accepted = true;
    return colour;
}

// ------------------------------------------------------------- §14.34 Fill

bool fill(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
          const QStringList &ids, bool line)
{
    const PageObject *o = first(publication, ids);
    if (!o || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("fillDialog"));
    dialog.setWindowTitle(line ? QStringLiteral("Line Fill") : QStringLiteral("Fill"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *top = new QHBoxLayout;
    layout->addLayout(top);

    Ink::Fill work = line ? o->line.fill : o->fill;
    auto *preview = new Preview(&dialog, publication);
    PageObject sample = *o;

    auto *form = new QFormLayout;
    top->addLayout(form, 1);
    top->addWidget(preview);

    auto *type = new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("fillType"));
    for (Ink::FillType t : {Ink::FillType::None, Ink::FillType::Solid, Ink::FillType::Linear,
                            Ink::FillType::Radial, Ink::FillType::Conical,
                            Ink::FillType::Ellipse, Ink::FillType::Square,
                            Ink::FillType::ThreeColour, Ink::FillType::FourColour,
                            Ink::FillType::Plasma, Ink::FillType::Bitmap})
        type->addItem(Ink::fillTypeName(t), int(t));
    form->addRow(QStringLiteral("Fill Type"), type);

    // The colour, in one click (JAN-1107). Before this the only way to a colour
    // here was double-clicking a Key Colours row, which nothing on the dialog
    // said, so a black box opened a Fill dialog with no way to make it red. No
    // Fill first, then the palette; Choose… is the Colour Selector, with every
    // model and Pick from Screen. On a gradient it colours the key colour
    // selected below, on anything else it makes the fill that solid colour.
    const QVector<Ink::Colour> offered = offeredColours(publication);
    auto *swatches = new QListWidget(&dialog);
    swatches->setObjectName(QStringLiteral("fillSwatches"));
    swatches->setViewMode(QListView::IconMode);
    swatches->setFlow(QListView::LeftToRight);
    swatches->setWrapping(true);
    swatches->setMovement(QListView::Static);
    swatches->setIconSize(QSize(18, 18));
    swatches->setGridSize(QSize(23, 23));
    swatches->setFixedHeight(2 * 23 + 2 * swatches->frameWidth() + 2);
    {
        const Ink::Context ink = publication->inkContext();
        auto *none = new QListWidgetItem(swatchIcon(Ink::Colour::none(), ink, 18), QString(),
                                         swatches);
        none->setToolTip(QStringLiteral("No Fill"));
        for (const Ink::Colour &c : offered) {
            auto *item = new QListWidgetItem(swatchIcon(c, ink, 18), QString(), swatches);
            item->setToolTip(Ink::display(c, ink).name(QColor::HexRgb).toUpper());
        }
    }
    auto *choose = new QPushButton(QStringLiteral("Choose…"), &dialog);
    choose->setObjectName(QStringLiteral("fillColour"));
    choose->setToolTip(QStringLiteral("Any colour: every model, a hex value, or Pick from "
                                      "Screen."));
    auto *colourRow = new QVBoxLayout;
    colourRow->setContentsMargins(0, 0, 0, 0);
    colourRow->addWidget(swatches);
    colourRow->addWidget(choose, 0, Qt::AlignLeft);
    form->addRow(QStringLiteral("Colour"), colourRow);

    // The key colours: a row per stop, each with its position and its colour,
    // which is what "add or subtract key colours from the gradient, apply
    // different key colours to individual handles" needs (`X9` p. 104).
    auto *stops = new QListWidget(&dialog);
    stops->setObjectName(QStringLiteral("fillStops"));
    stops->setIconSize(QSize(20, 20));
    stops->setMaximumHeight(120);
    form->addRow(QStringLiteral("Key Colours"), stops);

    auto *position = new QDoubleSpinBox(&dialog);
    position->setObjectName(QStringLiteral("fillStopPosition"));
    position->setRange(0, 100);
    position->setSuffix(QStringLiteral("%"));
    form->addRow(QStringLiteral("Position"), position);

    auto *bitmap = new QComboBox(&dialog);
    bitmap->setObjectName(QStringLiteral("fillBitmap"));
    for (const Pic::Texture &t : Pic::fillTextures())
        bitmap->addItem(QStringLiteral("%1 — %2").arg(t.category, t.name), t.key);
    bitmap->addItem(QStringLiteral("One of my own pictures…"), QStringLiteral("__browse__"));
    form->addRow(QStringLiteral("Bitmap"), bitmap);

    auto *scale = new QDoubleSpinBox(&dialog);
    scale->setObjectName(QStringLiteral("fillScale"));
    scale->setRange(10, 1000);
    scale->setSuffix(QStringLiteral("%"));
    form->addRow(QStringLiteral("Scale"), scale);

    auto *rotation = new QDoubleSpinBox(&dialog);
    rotation->setObjectName(QStringLiteral("fillRotation"));
    rotation->setRange(-360, 360);
    form->addRow(QStringLiteral("Rotation"), rotation);

    auto *repeat = new QComboBox(&dialog);
    repeat->setObjectName(QStringLiteral("fillRepeat"));
    repeat->addItem(QStringLiteral("None"), int(Ink::Repeat::None));
    repeat->addItem(QStringLiteral("Tile"), int(Ink::Repeat::Tile));
    repeat->addItem(QStringLiteral("Mirror"), int(Ink::Repeat::Mirror));
    repeat->addItem(QStringLiteral("Pad"), int(Ink::Repeat::Pad));
    form->addRow(QStringLiteral("Repeat"), repeat);

    auto *buttons = new QHBoxLayout;
    auto *addStop = new QPushButton(QStringLiteral("Add Stop"), &dialog);
    addStop->setObjectName(QStringLiteral("fillAddStop"));
    auto *deleteStop = new QPushButton(QStringLiteral("Delete Stop"), &dialog);
    deleteStop->setObjectName(QStringLiteral("fillDeleteStop"));
    auto *reverse = new QPushButton(QStringLiteral("Reverse"), &dialog);
    reverse->setObjectName(QStringLiteral("fillReverse"));
    auto *resetPath = new QPushButton(QStringLiteral("Reset Fill Path"), &dialog);
    resetPath->setObjectName(QStringLiteral("fillResetPath"));
    buttons->addWidget(addStop);
    buttons->addWidget(deleteStop);
    buttons->addWidget(reverse);
    buttons->addWidget(resetPath);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    bool updating = false;
    const auto show = [&] {
        updating = true;
        const int at = type->findData(int(work.type));
        if (at >= 0)
            type->setCurrentIndex(at);
        const int row = stops->currentRow();
        stops->clear();
        const Ink::Context ink = publication->inkContext();
        for (const Ink::Stop &s : work.stops) {
            auto *item = new QListWidgetItem(
                swatchIcon(s.colour, ink),
                QStringLiteral("%1%  %2").arg(qRound(s.at * 100)).arg(
                    Ink::spaceName(s.colour.space)),
                stops);
            item->setToolTip(Ink::spaceName(s.colour.space));
        }
        if (!work.stops.isEmpty())
            stops->setCurrentRow(qBound(0, row, int(work.stops.size()) - 1));
        position->setValue(work.stops.isEmpty()
                               ? 0
                               : work.stops.at(qMax(0, stops->currentRow())).at * 100);
        const int bitmapAt = bitmap->findData(work.bitmap);
        if (bitmapAt >= 0)
            bitmap->setCurrentIndex(bitmapAt);
        scale->setValue(work.scale);
        rotation->setValue(work.rotation);
        const int repeatAt = repeat->findData(int(work.repeat));
        if (repeatAt >= 0)
            repeat->setCurrentIndex(repeatAt);

        const bool gradient = Ink::isGradient(work.type);
        const bool isBitmap = work.type == Ink::FillType::Bitmap;
        stops->setEnabled(gradient || work.type == Ink::FillType::Solid);
        position->setEnabled(gradient);
        bitmap->setEnabled(isBitmap);
        scale->setEnabled(isBitmap);
        repeat->setEnabled(isBitmap);
        addStop->setEnabled(gradient);
        deleteStop->setEnabled(gradient && work.stops.size() > Ink::keyColourCount(work.type));
        reverse->setEnabled(gradient);
        resetPath->setEnabled(!work.path.isEmpty());
        choose->setIcon(swatchIcon(
            gradient ? work.stops.value(qMax(0, stops->currentRow())).colour
                     : work.type == Ink::FillType::Solid ? work.colour()
                                                         : Ink::Colour::none(),
            ink));

        if (line)
            sample.line.fill = work;
        else
            sample.fill = work;
        preview->setObject(sample);
        updating = false;
    };

    QObject::connect(type, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (updating)
            return;
        work.type = Ink::FillType(type->currentData().toInt());
        if (work.type == Ink::FillType::Bitmap && work.bitmap.isEmpty())
            work.bitmap = bitmap->itemData(0).toString();
        work.normalise();
        show();
    });
    QObject::connect(stops, &QListWidget::currentRowChanged, &dialog, [&](int row) {
        if (updating || row < 0 || row >= work.stops.size())
            return;
        position->setValue(work.stops.at(row).at * 100);
    });
    QObject::connect(stops, &QListWidget::itemDoubleClicked, &dialog, [&] {
        const int row = stops->currentRow();
        if (row < 0 || row >= work.stops.size())
            return;
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, work.stops.at(row).colour,
                                                publication,
                                                QStringLiteral("Key Colour"), &ok);
        if (!ok)
            return;
        work.stops[row].colour = chosen;
        show();
    });
    QObject::connect(position, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        if (updating)
            return;
        const int row = stops->currentRow();
        if (row < 0 || row >= work.stops.size())
            return;
        work.stops[row].at = v / 100.0;
        show();
    });
    QObject::connect(bitmap, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (updating)
            return;
        const QString key = bitmap->currentData().toString();
        if (key == QLatin1String("__browse__")) {
            // "Bitmap fills, including from the user's own pictures" — the
            // picture is linked by path, as a placed picture is.
            const QString path = QFileDialog::getOpenFileName(
                &dialog, QStringLiteral("Bitmap Fill"), QString(),
                Dialogs::pictureFilter());
            if (path.isEmpty()) {
                show();
                return;
            }
            work.bitmap = path;
            bitmap->setItemData(bitmap->currentIndex(), path);
            bitmap->setItemText(bitmap->currentIndex(), QFileInfo(path).fileName());
        } else {
            work.bitmap = key;
        }
        show();
    });
    QObject::connect(scale, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        if (!updating) {
            work.scale = v;
            show();
        }
    });
    QObject::connect(rotation, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        if (!updating) {
            work.rotation = v;
            show();
        }
    });
    QObject::connect(repeat, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (!updating) {
            work.repeat = Ink::Repeat(repeat->currentData().toInt());
            show();
        }
    });
    QObject::connect(addStop, &QPushButton::clicked, &dialog, [&] {
        const int row = stops->currentRow();
        const double at = row >= 0 && row + 1 < work.stops.size()
            ? (work.stops.at(row).at + work.stops.at(row + 1).at) / 2
            : 0.5;
        work.addStop(at);
        show();
    });
    QObject::connect(deleteStop, &QPushButton::clicked, &dialog, [&] {
        work.removeStop(stops->currentRow());
        show();
    });
    QObject::connect(reverse, &QPushButton::clicked, &dialog, [&] {
        work.reverse();
        show();
    });
    QObject::connect(resetPath, &QPushButton::clicked, &dialog, [&] {
        work.path.clear();
        show();
    });
    /** No colour is No Fill; a colour goes onto the selected key colour of a
     *  gradient, and makes anything else that solid colour. */
    const auto putColour = [&](const Ink::Colour &colour) {
        if (!colour.isSet()) {
            work.type = Ink::FillType::None;
            work.normalise();
        } else if (Ink::isGradient(work.type) && !work.stops.isEmpty()) {
            work.stops[qBound(0, stops->currentRow(), int(work.stops.size()) - 1)].colour =
                colour;
        } else {
            work = Ink::Fill::solid(colour);
        }
        show();
    };
    QObject::connect(swatches, &QListWidget::itemClicked, &dialog,
                     [&](QListWidgetItem *item) {
                         const int at = swatches->row(item);
                         if (at == 0)
                             putColour(Ink::Colour::none());
                         else if (at > 0 && at <= offered.size())
                             putColour(offered.at(at - 1));
                     });
    QObject::connect(choose, &QPushButton::clicked, &dialog, [&] {
        const bool gradient = Ink::isGradient(work.type) && !work.stops.isEmpty();
        const Ink::Colour current = gradient
            ? work.stops.at(qBound(0, stops->currentRow(), int(work.stops.size()) - 1)).colour
            : work.colour();
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, current, publication,
                                                line ? QStringLiteral("Line Colour")
                                                     : QStringLiteral("Fill Colour"),
                                                &ok);
        if (ok)
            putColour(chosen);
    });

    layout->addWidget(okCancel(&dialog));
    show();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    return applyToSelection(publication, undo, ids,
                            line ? QStringLiteral("Line Fill") : QStringLiteral("Fill"),
                            [&work, line](PageObject &object) {
                                if (line) {
                                    object.line.fill = work;
                                    if (work.isSet() && object.line.width <= 0)
                                        object.line.width = 1.0;
                                } else {
                                    object.fill = work;
                                }
                            });
}

// ----------------------------------------------------- §14.35 Transparency

bool transparency(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
                  const QStringList &ids, bool line)
{
    const PageObject *o = first(publication, ids);
    if (!o || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("transparencyDialog"));
    dialog.setWindowTitle(QStringLiteral("Transparency"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *top = new QHBoxLayout;
    layout->addLayout(top);
    auto *form = new QFormLayout;
    top->addLayout(form, 1);
    auto *preview = new Preview(&dialog, publication);
    top->addWidget(preview);

    Ink::Transparency work = line ? o->line.transparency : o->transparency;
    PageObject sample = *o;

    auto *type = new QComboBox(&dialog);
    type->setObjectName(QStringLiteral("transparencyType"));
    for (Ink::FillType t : {Ink::FillType::None, Ink::FillType::Solid, Ink::FillType::Linear,
                            Ink::FillType::Radial, Ink::FillType::Conical,
                            Ink::FillType::Ellipse, Ink::FillType::Square,
                            Ink::FillType::ThreeColour, Ink::FillType::FourColour,
                            Ink::FillType::Plasma, Ink::FillType::Bitmap})
        type->addItem(Ink::fillTypeName(t), int(t));
    form->addRow(QStringLiteral("Transparency Type"), type);

    auto *opacity = new QSlider(Qt::Horizontal, &dialog);
    opacity->setObjectName(QStringLiteral("transparencyOpacity"));
    opacity->setRange(0, 100);
    form->addRow(QStringLiteral("Start Opacity"), opacity);

    auto *endOpacity = new QSlider(Qt::Horizontal, &dialog);
    endOpacity->setObjectName(QStringLiteral("transparencyEndOpacity"));
    endOpacity->setRange(0, 100);
    form->addRow(QStringLiteral("End Opacity"), endOpacity);

    auto *bitmap = new QComboBox(&dialog);
    bitmap->setObjectName(QStringLiteral("transparencyBitmap"));
    for (const Pic::Texture &t : Pic::transparencyTextures())
        bitmap->addItem(t.name, t.key);
    form->addRow(QStringLiteral("Bitmap"), bitmap);

    auto *scale = new QDoubleSpinBox(&dialog);
    scale->setObjectName(QStringLiteral("transparencyScale"));
    scale->setRange(10, 1000);
    scale->setSuffix(QStringLiteral("%"));
    form->addRow(QStringLiteral("Scale"), scale);

    auto *rotation = new QDoubleSpinBox(&dialog);
    rotation->setObjectName(QStringLiteral("transparencyRotation"));
    rotation->setRange(-360, 360);
    form->addRow(QStringLiteral("Rotation"), rotation);

    auto *blend = new QComboBox(&dialog);
    blend->setObjectName(QStringLiteral("transparencyBlend"));
    for (Ink::BlendMode mode : {Ink::BlendMode::Normal, Ink::BlendMode::Multiply,
                                Ink::BlendMode::Screen, Ink::BlendMode::Overlay,
                                Ink::BlendMode::Darken, Ink::BlendMode::Lighten,
                                Ink::BlendMode::Difference, Ink::BlendMode::Hue,
                                Ink::BlendMode::Saturation, Ink::BlendMode::Colour,
                                Ink::BlendMode::Luminosity})
        blend->addItem(Ink::blendModeName(mode), int(mode));
    form->addRow(QStringLiteral("Blend Mode"), blend);

    bool updating = false;
    const auto show = [&] {
        updating = true;
        const int at = type->findData(int(work.type));
        if (at >= 0)
            type->setCurrentIndex(at);
        opacity->setValue(int(work.opacity() * 100));
        endOpacity->setValue(int(work.endOpacity() * 100));
        const int bitmapAt = bitmap->findData(work.bitmap);
        if (bitmapAt >= 0)
            bitmap->setCurrentIndex(bitmapAt);
        scale->setValue(work.scale);
        rotation->setValue(work.rotation);
        const int blendAt = blend->findData(int(work.blend));
        if (blendAt >= 0)
            blend->setCurrentIndex(blendAt);

        const bool gradient = Ink::isGradient(work.type);
        const bool isBitmap = work.type == Ink::FillType::Bitmap;
        opacity->setEnabled(work.type != Ink::FillType::None);
        endOpacity->setEnabled(gradient);
        bitmap->setEnabled(isBitmap);
        scale->setEnabled(isBitmap);

        if (line)
            sample.line.transparency = work;
        else
            sample.transparency = work;
        preview->setObject(sample);
        updating = false;
    };

    QObject::connect(type, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (updating)
            return;
        const Ink::FillType want = Ink::FillType(type->currentData().toInt());
        const double from = work.opacity();
        const double to = work.endOpacity();
        if (want == Ink::FillType::None)
            work = Ink::Transparency();
        else if (want == Ink::FillType::Solid)
            work = Ink::Transparency::solid(from);
        else if (want == Ink::FillType::Bitmap)
            work = Ink::Transparency::bitmapTransparency(
                work.bitmap.isEmpty() ? bitmap->itemData(0).toString() : work.bitmap);
        else
            work = Ink::Transparency::gradient(want, from, to);
        work.blend = Ink::BlendMode(blend->currentData().toInt());
        show();
    });
    QObject::connect(opacity, &QSlider::valueChanged, &dialog, [&](int v) {
        if (!updating) {
            work.setOpacity(v / 100.0);
            show();
        }
    });
    QObject::connect(endOpacity, &QSlider::valueChanged, &dialog, [&](int v) {
        if (!updating) {
            work.setEndOpacity(v / 100.0);
            show();
        }
    });
    QObject::connect(bitmap, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (!updating) {
            work.bitmap = bitmap->currentData().toString();
            show();
        }
    });
    QObject::connect(scale, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        if (!updating) {
            work.scale = v;
            show();
        }
    });
    QObject::connect(rotation, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        if (!updating) {
            work.rotation = v;
            show();
        }
    });
    QObject::connect(blend, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (!updating) {
            work.blend = Ink::BlendMode(blend->currentData().toInt());
            show();
        }
    });

    layout->addWidget(okCancel(&dialog));
    show();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    return applyToSelection(publication, undo, ids, QStringLiteral("Transparency"),
                            [&work, line](PageObject &object) {
                                if (line)
                                    object.line.transparency = work;
                                else
                                    object.transparency = work;
                            });
}

// -------------------------------------------------- §14.36 Line and Border

bool lineAndBorder(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
                   const QStringList &ids)
{
    const PageObject *o = first(publication, ids);
    if (!o || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("lineAndBorderDialog"));
    dialog.setWindowTitle(QStringLiteral("Line and Border"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("lineAndBorderTabs"));
    layout->addWidget(tabs);

    Ink::Stroke stroke = o->line;
    Ink::Border border = o->border;
    PageObject sample = *o;
    auto *preview = new Preview(&dialog, publication);

    const auto refresh = [&] {
        sample.line = stroke;
        sample.border = border;
        preview->setObject(sample);
    };

    // --- the Line tab ---
    auto *linePage = new QWidget(tabs);
    auto *lineForm = new QFormLayout(linePage);
    auto *colour = new QPushButton(QStringLiteral("Choose…"), linePage);
    colour->setObjectName(QStringLiteral("lineColour"));
    colour->setIcon(swatchIcon(stroke.colour(), publication->inkContext()));
    QObject::connect(colour, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, stroke.colour(), publication,
                                                QStringLiteral("Line Colour"), &ok);
        if (!ok)
            return;
        if (stroke.fill.isNone())
            stroke.fill = Ink::Fill::solid(chosen);
        else
            stroke.fill.setColour(chosen);
        colour->setIcon(swatchIcon(chosen, publication->inkContext()));
        refresh();
    });
    lineForm->addRow(QStringLiteral("Colour"), colour);

    auto *width = new QDoubleSpinBox(linePage);
    width->setObjectName(QStringLiteral("lineWidth"));
    width->setRange(0, 200);
    width->setSuffix(QStringLiteral(" pt"));
    width->setValue(stroke.width);
    lineForm->addRow(QStringLiteral("Width"), width);
    QObject::connect(width, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        stroke.width = v;
        refresh();
    });

    auto *hairline = new QCheckBox(QStringLiteral("Hairline"), linePage);
    hairline->setObjectName(QStringLiteral("lineHairline"));
    hairline->setChecked(stroke.hairline);
    lineForm->addRow(hairline);
    QObject::connect(hairline, &QCheckBox::toggled, &dialog, [&](bool on) {
        stroke.hairline = on;
        refresh();
    });

    auto *style = new QComboBox(linePage);
    style->setObjectName(QStringLiteral("lineStyle"));
    for (Ink::LineStyle s : {Ink::LineStyle::None, Ink::LineStyle::Single,
                             Ink::LineStyle::Calligraphic, Ink::LineStyle::Dash,
                             Ink::LineStyle::DashLong, Ink::LineStyle::DashDot,
                             Ink::LineStyle::DashDotDot, Ink::LineStyle::DashFine,
                             Ink::LineStyle::Double, Ink::LineStyle::DoubleThickThin,
                             Ink::LineStyle::DoubleThinThick})
        style->addItem(Ink::lineStyleName(s), int(s));
    style->setCurrentIndex(style->findData(int(stroke.style)));
    lineForm->addRow(QStringLiteral("Style"), style);
    QObject::connect(style, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.style = Ink::LineStyle(style->currentData().toInt());
        refresh();
    });

    auto *cap = new QComboBox(linePage);
    cap->setObjectName(QStringLiteral("lineCap"));
    cap->addItem(QStringLiteral("Butt"), int(Qt::FlatCap));
    cap->addItem(QStringLiteral("Round"), int(Qt::RoundCap));
    cap->addItem(QStringLiteral("Square"), int(Qt::SquareCap));
    cap->setCurrentIndex(cap->findData(int(stroke.cap)));
    lineForm->addRow(QStringLiteral("Cap"), cap);
    QObject::connect(cap, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.cap = Qt::PenCapStyle(cap->currentData().toInt());
        refresh();
    });

    auto *join = new QComboBox(linePage);
    join->setObjectName(QStringLiteral("lineJoin"));
    join->addItem(QStringLiteral("Mitre"), int(Qt::MiterJoin));
    join->addItem(QStringLiteral("Round"), int(Qt::RoundJoin));
    join->addItem(QStringLiteral("Bevel"), int(Qt::BevelJoin));
    join->setCurrentIndex(join->findData(int(stroke.join)));
    lineForm->addRow(QStringLiteral("Join"), join);
    QObject::connect(join, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.join = Qt::PenJoinStyle(join->currentData().toInt());
        refresh();
    });

    auto *mitre = new QDoubleSpinBox(linePage);
    mitre->setObjectName(QStringLiteral("lineMitreLimit"));
    mitre->setRange(1, 20);
    mitre->setValue(stroke.mitreLimit);
    lineForm->addRow(QStringLiteral("Mitre Limit"), mitre);
    QObject::connect(mitre, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        stroke.mitreLimit = v;
        refresh();
    });

    auto *alignment = new QComboBox(linePage);
    alignment->setObjectName(QStringLiteral("lineAlignment"));
    alignment->addItem(QStringLiteral("Inside"), int(Ink::StrokeAlignment::Inside));
    alignment->addItem(QStringLiteral("Centre"), int(Ink::StrokeAlignment::Centre));
    alignment->addItem(QStringLiteral("Outside"), int(Ink::StrokeAlignment::Outside));
    alignment->setCurrentIndex(alignment->findData(int(stroke.alignment)));
    lineForm->addRow(QStringLiteral("Alignment"), alignment);
    QObject::connect(alignment, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.alignment = Ink::StrokeAlignment(alignment->currentData().toInt());
        refresh();
    });

    const auto endingBox = [&](const QString &name, Ink::Ending current) {
        auto *box = new QComboBox(linePage);
        box->setObjectName(name);
        for (Ink::Ending ending : Ink::allEndings())
            box->addItem(Ink::endingName(ending), int(ending));
        box->setCurrentIndex(box->findData(int(current)));
        return box;
    };
    auto *startEnding = endingBox(QStringLiteral("lineStartEnding"), stroke.startEnding);
    auto *endEnding = endingBox(QStringLiteral("lineEndEnding"), stroke.endEnding);
    lineForm->addRow(QStringLiteral("Start End"), startEnding);
    lineForm->addRow(QStringLiteral("End End"), endEnding);
    QObject::connect(startEnding, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.startEnding = Ink::Ending(startEnding->currentData().toInt());
        refresh();
    });
    QObject::connect(endEnding, &QComboBox::currentIndexChanged, &dialog, [&] {
        stroke.endEnding = Ink::Ending(endEnding->currentData().toInt());
        refresh();
    });

    auto *endScale = new QDoubleSpinBox(linePage);
    endScale->setObjectName(QStringLiteral("lineEndScale"));
    endScale->setRange(10, 400);
    endScale->setSuffix(QStringLiteral("%"));
    endScale->setValue(stroke.endingScale);
    lineForm->addRow(QStringLiteral("End Scale"), endScale);
    QObject::connect(endScale, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        stroke.endingScale = v;
        refresh();
    });

    auto *calligraphic = new QDoubleSpinBox(linePage);
    calligraphic->setObjectName(QStringLiteral("lineCalligraphicAngle"));
    calligraphic->setRange(0, 180);
    calligraphic->setValue(stroke.calligraphicAngle);
    lineForm->addRow(QStringLiteral("Calligraphic Angle"), calligraphic);
    QObject::connect(calligraphic, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        stroke.calligraphicAngle = v;
        refresh();
    });
    tabs->addTab(linePage, QStringLiteral("Line"));

    // --- the Border tab (`X5` p. 196) ---
    auto *borderPage = new QWidget(tabs);
    auto *borderForm = new QFormLayout(borderPage);

    auto *borderStyle = new QComboBox(borderPage);
    borderStyle->setObjectName(QStringLiteral("borderStyle"));
    borderStyle->addItem(QStringLiteral("None"), QString());
    for (const Pic::Texture &t : Pic::borderTextures())
        borderStyle->addItem(t.name, t.key);
    borderStyle->setCurrentIndex(qMax(0, borderStyle->findData(border.name)));
    borderForm->addRow(QStringLiteral("Style"), borderStyle);
    QObject::connect(borderStyle, &QComboBox::currentIndexChanged, &dialog, [&] {
        border.name = borderStyle->currentData().toString();
        if (border.isSet() && !border.colour.isSet())
            border.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
        refresh();
    });

    auto *borderWidth = new QDoubleSpinBox(borderPage);
    borderWidth->setObjectName(QStringLiteral("borderWeight"));
    borderWidth->setRange(0, 200);
    borderWidth->setSuffix(QStringLiteral(" pt"));
    borderWidth->setValue(border.width);
    borderForm->addRow(QStringLiteral("Weight"), borderWidth);
    QObject::connect(borderWidth, &QDoubleSpinBox::valueChanged, &dialog, [&](double v) {
        border.width = v;
        refresh();
    });

    auto *borderColour = new QPushButton(QStringLiteral("Choose…"), borderPage);
    borderColour->setObjectName(QStringLiteral("borderColour"));
    borderColour->setIcon(swatchIcon(border.colour, publication->inkContext()));
    borderForm->addRow(QStringLiteral("Colour"), borderColour);
    QObject::connect(borderColour, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, border.colour, publication,
                                                QStringLiteral("Border Colour"), &ok);
        if (!ok)
            return;
        border.colour = chosen;
        borderColour->setIcon(swatchIcon(chosen, publication->inkContext()));
        refresh();
    });

    auto *edges = new QComboBox(borderPage);
    edges->setObjectName(QStringLiteral("borderEdge"));
    edges->addItem(QStringLiteral("All Edges"), 0);
    edges->addItem(QStringLiteral("Top and Bottom"), 1);
    edges->addItem(QStringLiteral("Left and Right"), 2);
    edges->addItem(QStringLiteral("Top Only"), 3);
    edges->addItem(QStringLiteral("Bottom Only"), 4);
    borderForm->addRow(QStringLiteral("Edge"), edges);
    QObject::connect(edges, &QComboBox::currentIndexChanged, &dialog, [&](int which) {
        border.left = which == 0 || which == 2;
        border.right = which == 0 || which == 2;
        border.top = which == 0 || which == 1 || which == 3;
        border.bottom = which == 0 || which == 1 || which == 4;
        refresh();
    });

    auto *borderType = new QComboBox(borderPage);
    borderType->setObjectName(QStringLiteral("borderType"));
    borderType->addItem(QStringLiteral("Tile"), false);
    borderType->addItem(QStringLiteral("Stretch"), true);
    borderType->setCurrentIndex(border.stretch ? 1 : 0);
    borderForm->addRow(QStringLiteral("Type"), borderType);
    QObject::connect(borderType, &QComboBox::currentIndexChanged, &dialog, [&] {
        border.stretch = borderType->currentData().toBool();
        refresh();
    });

    auto *borderAlignment = new QComboBox(borderPage);
    borderAlignment->setObjectName(QStringLiteral("borderAlignment"));
    borderAlignment->addItem(QStringLiteral("Inside"), int(Ink::StrokeAlignment::Inside));
    borderAlignment->addItem(QStringLiteral("Centre"), int(Ink::StrokeAlignment::Centre));
    borderAlignment->addItem(QStringLiteral("Outside"), int(Ink::StrokeAlignment::Outside));
    borderAlignment->setCurrentIndex(borderAlignment->findData(int(border.alignment)));
    borderForm->addRow(QStringLiteral("Alignment"), borderAlignment);
    QObject::connect(borderAlignment, &QComboBox::currentIndexChanged, &dialog, [&] {
        border.alignment = Ink::StrokeAlignment(borderAlignment->currentData().toInt());
        refresh();
    });

    auto *behind = new QCheckBox(QStringLiteral("Behind contents"), borderPage);
    behind->setObjectName(QStringLiteral("borderBehindContents"));
    behind->setChecked(border.behindContents);
    borderForm->addRow(behind);
    QObject::connect(behind, &QCheckBox::toggled, &dialog, [&](bool on) {
        border.behindContents = on;
        refresh();
    });

    // `X5` p. 196's Save Border: a border made from one of the user's own
    // pictures, kept in the publication so it travels with it. The picture is
    // embedded rather than linked, because a border is a few kilobytes of
    // edge and a missing one would leave a frame with a hole in it.
    auto *saveBorder = new QPushButton(QStringLiteral("Border from a picture…"),
                                       borderPage);
    saveBorder->setObjectName(QStringLiteral("borderFromPicture"));
    borderForm->addRow(saveBorder);
    QObject::connect(saveBorder, &QPushButton::clicked, &dialog, [&] {
        const QString path = QFileDialog::getOpenFileName(
            &dialog, QStringLiteral("Border from a Picture"), QString(),
            Dialogs::pictureFilter());
        if (path.isEmpty())
            return;
        const Pic::Bits bits = Pic::read(path);
        if (bits.image.isNull())
            return;
        const QString key = publication->addAsset(Pic::toDataUri(bits.image));
        border.name = QStringLiteral("asset:%1").arg(key);
        if (!border.colour.isSet()) {
            // A photographic border keeps its own colours, which is what
            // `None` means here.
            border.colour = Ink::Colour::none();
        }
        borderStyle->addItem(QFileInfo(path).fileName(), border.name);
        borderStyle->setCurrentIndex(borderStyle->count() - 1);
        refresh();
    });

    auto *scaleWith = new QCheckBox(QStringLiteral("Scale with object"), borderPage);
    scaleWith->setObjectName(QStringLiteral("borderScaleWithObject"));
    scaleWith->setChecked(border.scaleWithObject);
    borderForm->addRow(scaleWith);
    QObject::connect(scaleWith, &QCheckBox::toggled, &dialog, [&](bool on) {
        border.scaleWithObject = on;
        refresh();
    });
    tabs->addTab(borderPage, QStringLiteral("Border"));

    layout->addWidget(preview);
    layout->addWidget(okCancel(&dialog));
    refresh();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    return applyToSelection(publication, undo, ids, QStringLiteral("Line and Border"),
                            [&stroke, &border](PageObject &object) {
                                object.line = stroke;
                                object.border = border;
                            });
}

// --------------------------------------------------- §14.6 Filter Effects

bool filterEffects(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
                   const QStringList &ids)
{
    const PageObject *o = first(publication, ids);
    if (!o || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("filterEffectsDialog"));
    dialog.setWindowTitle(QStringLiteral("Filter Effects"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *top = new QHBoxLayout;
    layout->addLayout(top);

    Doc::Effects work = o->effects;
    PageObject sample = *o;
    auto *preview = new Preview(&dialog, publication);

    // The list down the left: the sixteen 2D effects and the two 3D ones, each
    // with a box — "To apply a particular effect, check its box in the list at
    // left" (`X5` p. 205).
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("effectsList"));
    list->setMaximumWidth(180);
    top->addWidget(list);

    auto *right = new QVBoxLayout;
    top->addLayout(right, 1);
    auto *form = new QFormLayout;
    right->addLayout(form);
    right->addWidget(preview);

    for (Doc::EffectKind kind : Doc::allEffectKinds()) {
        auto *item = new QListWidgetItem(Doc::effectKindName(kind), list);
        item->setData(Qt::UserRole, int(kind));
        const Doc::Effect *have = work.effect(kind);
        item->setCheckState(have && have->on ? Qt::Checked : Qt::Unchecked);
    }
    auto *threeD = new QListWidgetItem(QStringLiteral("3D Effects"), list);
    threeD->setData(Qt::UserRole, -1);
    threeD->setCheckState(work.threeD.on ? Qt::Checked : Qt::Unchecked);
    auto *lighting = new QListWidgetItem(QStringLiteral("3D Lighting"), list);
    lighting->setData(Qt::UserRole, -2);
    lighting->setCheckState(work.threeD.isSet() ? Qt::Checked : Qt::Unchecked);

    // One set of controls, shown and labelled for whichever effect is
    // selected. The dialog is one dialog whose controls change, which is what
    // `X5` p. 205 describes and what keeps sixteen effects from needing
    // sixteen pages.
    auto *colour = new QPushButton(QStringLiteral("Choose…"), &dialog);
    colour->setObjectName(QStringLiteral("effectColour"));
    auto *opacity = new QSlider(Qt::Horizontal, &dialog);
    opacity->setObjectName(QStringLiteral("effectOpacity"));
    opacity->setRange(0, 100);
    auto *blur = new QDoubleSpinBox(&dialog);
    blur->setObjectName(QStringLiteral("effectBlur"));
    blur->setRange(0, 200);
    blur->setSuffix(QStringLiteral(" pt"));
    auto *size = new QDoubleSpinBox(&dialog);
    size->setObjectName(QStringLiteral("effectSize"));
    size->setRange(0, 200);
    auto *offsetX = new QDoubleSpinBox(&dialog);
    offsetX->setObjectName(QStringLiteral("effectOffsetX"));
    offsetX->setRange(-400, 400);
    auto *offsetY = new QDoubleSpinBox(&dialog);
    offsetY->setObjectName(QStringLiteral("effectOffsetY"));
    offsetY->setRange(-400, 400);
    auto *angle = new QDoubleSpinBox(&dialog);
    angle->setObjectName(QStringLiteral("effectAngle"));
    angle->setRange(0, 360);
    // JAN-1080: an echo's number of copies, and a background box's corners.
    // Shown only for the one effect each belongs to.
    auto *copies = new QSpinBox(&dialog);
    copies->setObjectName(QStringLiteral("effectCopies"));
    copies->setRange(1, 20);
    auto *radius = new QDoubleSpinBox(&dialog);
    radius->setObjectName(QStringLiteral("effectRadius"));
    radius->setRange(0, 200);
    radius->setSuffix(QStringLiteral(" pt"));
    auto *depth = new QDoubleSpinBox(&dialog);
    depth->setObjectName(QStringLiteral("effect3dDepth"));
    depth->setRange(0, 200);
    depth->setSuffix(QStringLiteral(" pt"));
    auto *threeDBlur = new QSlider(Qt::Horizontal, &dialog);
    threeDBlur->setObjectName(QStringLiteral("effect3dBlur"));
    threeDBlur->setRange(0, 100);
    auto *surface = new QComboBox(&dialog);
    surface->setObjectName(QStringLiteral("effect3dSurface"));
    for (Doc::Surface3D s : {Doc::Surface3D::None, Doc::Surface3D::BumpFunction,
                             Doc::Surface3D::BumpMap, Doc::Surface3D::PatternFunction,
                             Doc::Surface3D::PatternMap, Doc::Surface3D::ReflectionMap})
        surface->addItem(Doc::surfaceName(s), int(s));
    auto *function = new QComboBox(&dialog);
    function->setObjectName(QStringLiteral("effect3dFunction"));
    for (Doc::Function3D f : Doc::allFunctions())
        function->addItem(Doc::functionName(f), int(f));
    auto *lightAngle = new QDoubleSpinBox(&dialog);
    lightAngle->setObjectName(QStringLiteral("effect3dLightAngle"));
    lightAngle->setRange(0, 360);
    auto *elevation = new QDoubleSpinBox(&dialog);
    elevation->setObjectName(QStringLiteral("effect3dElevation"));
    elevation->setRange(0, 90);
    auto *transparency3d = new QSlider(Qt::Horizontal, &dialog);
    transparency3d->setObjectName(QStringLiteral("effect3dTransparency"));
    transparency3d->setRange(0, 100);
    auto *reflection = new QSlider(Qt::Horizontal, &dialog);
    reflection->setObjectName(QStringLiteral("effect3dReflection"));
    reflection->setRange(0, 100);

    form->addRow(QStringLiteral("Colour"), colour);
    form->addRow(QStringLiteral("Opacity"), opacity);
    form->addRow(QStringLiteral("Blur"), blur);
    form->addRow(QStringLiteral("Size"), size);
    form->addRow(QStringLiteral("Offset X"), offsetX);
    form->addRow(QStringLiteral("Offset Y"), offsetY);
    form->addRow(QStringLiteral("Angle"), angle);
    form->addRow(QStringLiteral("Copies"), copies);
    form->addRow(QStringLiteral("Corner Radius"), radius);
    form->addRow(QStringLiteral("Depth"), depth);
    form->addRow(QStringLiteral("3D Blur"), threeDBlur);
    form->addRow(QStringLiteral("Surface"), surface);
    form->addRow(QStringLiteral("Function"), function);
    form->addRow(QStringLiteral("Light Angle"), lightAngle);
    form->addRow(QStringLiteral("Light Elevation"), elevation);
    form->addRow(QStringLiteral("3D Transparency"), transparency3d);
    form->addRow(QStringLiteral("Reflection"), reflection);

    bool updating = false;
    const auto selectedKind = [list]() -> int {
        const QListWidgetItem *item = list->currentItem();
        return item ? item->data(Qt::UserRole).toInt() : 0;
    };
    const auto show = [&] {
        updating = true;
        const int which = selectedKind();
        const bool is3D = which < 0;
        for (QWidget *w : {static_cast<QWidget *>(colour), static_cast<QWidget *>(opacity),
                           static_cast<QWidget *>(blur), static_cast<QWidget *>(size),
                           static_cast<QWidget *>(offsetX), static_cast<QWidget *>(offsetY),
                           static_cast<QWidget *>(angle)})
            w->setVisible(!is3D);
        copies->setVisible(which == int(Doc::EffectKind::DropShadow));
        radius->setVisible(which == int(Doc::EffectKind::BackgroundBox));
        // A background box's Size is its padding, and the label says so.
        if (auto *sizeLabel = qobject_cast<QLabel *>(form->labelForField(size)))
            sizeLabel->setText(which == int(Doc::EffectKind::BackgroundBox)
                                   ? QStringLiteral("Padding")
                                   : QStringLiteral("Size"));
        for (QWidget *w : {static_cast<QWidget *>(depth),
                           static_cast<QWidget *>(threeDBlur),
                           static_cast<QWidget *>(surface),
                           static_cast<QWidget *>(function),
                           static_cast<QWidget *>(lightAngle),
                           static_cast<QWidget *>(elevation),
                           static_cast<QWidget *>(transparency3d),
                           static_cast<QWidget *>(reflection)})
            w->setVisible(is3D);
        if (QFormLayout *f = form) {
            for (int row = 0; row < f->rowCount(); ++row) {
                QLayoutItem *fieldItem = f->itemAt(row, QFormLayout::FieldRole);
                QLayoutItem *labelItem = f->itemAt(row, QFormLayout::LabelRole);
                if (fieldItem && labelItem && fieldItem->widget() && labelItem->widget())
                    labelItem->widget()->setVisible(fieldItem->widget()->isVisible());
            }
        }

        if (!is3D) {
            const Doc::EffectKind kind = Doc::EffectKind(which);
            const Doc::Effect *have = work.effect(kind);
            const Doc::Effect e = have ? *have : Doc::Effect::defaults(kind);
            colour->setIcon(swatchIcon(e.colour, publication->inkContext()));
            opacity->setValue(int(e.opacity * 100));
            blur->setValue(e.blur);
            size->setValue(e.size);
            offsetX->setValue(e.offsetX);
            offsetY->setValue(e.offsetY);
            angle->setValue(e.angle);
            copies->setValue(e.copies);
            radius->setValue(e.radius);
        } else {
            depth->setValue(work.threeD.depth);
            threeDBlur->setValue(int(work.threeD.blur));
            surface->setCurrentIndex(surface->findData(int(work.threeD.surface)));
            function->setCurrentIndex(function->findData(int(work.threeD.function)));
            const Doc::Light light = work.threeD.effectiveLights().first();
            lightAngle->setValue(light.angle);
            elevation->setValue(light.elevation);
            transparency3d->setValue(int(work.threeD.transparency * 100));
            reflection->setValue(int(work.threeD.reflection * 100));
        }

        sample.effects = work;
        preview->setObject(sample);
        updating = false;
    };

    /** Read the controls into the effect the list has selected. */
    const auto readFields = [&] {
        if (updating)
            return;
        const int which = selectedKind();
        if (which >= 0) {
            const Doc::EffectKind kind = Doc::EffectKind(which);
            Doc::Effect e = work.effect(kind) ? *work.effect(kind)
                                              : Doc::Effect::defaults(kind);
            e.opacity = opacity->value() / 100.0;
            e.blur = blur->value();
            e.size = size->value();
            e.offsetX = offsetX->value();
            e.offsetY = offsetY->value();
            e.angle = angle->value();
            e.copies = copies->value();
            e.radius = radius->value();
            work.set(e);
        } else {
            work.threeD.depth = depth->value();
            work.threeD.blur = threeDBlur->value();
            work.threeD.surface = Doc::Surface3D(surface->currentData().toInt());
            work.threeD.function = Doc::Function3D(function->currentData().toInt());
            Doc::Light light = work.threeD.lights.isEmpty() ? Doc::Light()
                                                            : work.threeD.lights.first();
            light.angle = lightAngle->value();
            light.elevation = elevation->value();
            if (work.threeD.lights.isEmpty())
                work.threeD.lights.append(light);
            else
                work.threeD.lights[0] = light;
            work.threeD.transparency = transparency3d->value() / 100.0;
            work.threeD.reflection = reflection->value() / 100.0;
        }
        show();
    };

    QObject::connect(list, &QListWidget::currentRowChanged, &dialog, [&] { show(); });
    QObject::connect(list, &QListWidget::itemChanged, &dialog, [&](QListWidgetItem *item) {
        if (updating)
            return;
        const int which = item->data(Qt::UserRole).toInt();
        const bool on = item->checkState() == Qt::Checked;
        if (which >= 0) {
            const Doc::EffectKind kind = Doc::EffectKind(which);
            if (on) {
                Doc::Effect e = work.effect(kind) ? *work.effect(kind)
                                                  : Doc::Effect::defaults(kind);
                e.on = true;
                work.set(e);
            } else if (Doc::Effect *have = work.effect(kind)) {
                // Unchecked keeps the effect and its settings: switching one
                // off must not lose how it was set up (`X5` p. 206).
                have->on = false;
            }
        } else if (which == -1) {
            work.threeD.on = on;
        } else {
            work.threeD.instant = on;
        }
        show();
    });
    QObject::connect(colour, &QPushButton::clicked, &dialog, [&] {
        const int which = selectedKind();
        if (which < 0)
            return;
        const Doc::EffectKind kind = Doc::EffectKind(which);
        Doc::Effect e = work.effect(kind) ? *work.effect(kind) : Doc::Effect::defaults(kind);
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, e.colour, publication,
                                                Doc::effectKindName(kind), &ok);
        if (!ok)
            return;
        e.colour = chosen;
        work.set(e);
        show();
    });
    for (QSlider *s : {opacity, threeDBlur, transparency3d, reflection})
        QObject::connect(s, &QSlider::valueChanged, &dialog, [&readFields] { readFields(); });
    for (QDoubleSpinBox *b :
         {blur, size, offsetX, offsetY, angle, radius, depth, lightAngle, elevation})
        QObject::connect(b, &QDoubleSpinBox::valueChanged, &dialog,
                         [&readFields] { readFields(); });
    for (QComboBox *b : {surface, function})
        QObject::connect(b, &QComboBox::currentIndexChanged, &dialog,
                         [&readFields] { readFields(); });
    QObject::connect(copies, &QSpinBox::valueChanged, &dialog, [&readFields] { readFields(); });

    layout->addWidget(okCancel(&dialog));
    list->setCurrentRow(0);
    show();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    return applyToSelection(publication, undo, ids, QStringLiteral("Filter Effects"),
                            [&work](PageObject &object) { object.effects = work; });
}

// -------------------------------------------------- §14.37 Colour Schemes

bool colourSchemes(QWidget *parent, Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("colourSchemesDialog"));
    dialog.setWindowTitle(QStringLiteral("Colour Schemes"));
    auto *layout = new QVBoxLayout(&dialog);

    Ink::Scheme work = publication->scheme();
    bool applyToPublication = false;

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("schemesList"));
    list->setViewMode(QListView::IconMode);
    list->setIconSize(QSize(44, 44));
    list->setFixedHeight(130);
    QVector<Ink::Scheme> schemes = Ink::presetSchemes();
    if (!work.isEmpty()) {
        bool known = false;
        for (const Ink::Scheme &s : schemes)
            known = known || s.id == work.id;
        if (!known)
            schemes.prepend(work);
    }
    const Ink::Context ink = publication->inkContext();
    for (const Ink::Scheme &scheme : schemes) {
        QPixmap pixmap(44, 44);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot) {
            const QColor c = Ink::display(scheme.colourFor(slot), ink);
            p.setPen(Qt::NoPen);
            p.setBrush(c.isValid() ? c : QColor(Qt::white));
            p.drawRect(0, (slot - 1) * 9, 44, 10);
        }
        p.end();
        auto *item = new QListWidgetItem(QIcon(pixmap), scheme.name, list);
        item->setData(Qt::UserRole, scheme.id);
        if (scheme.id == work.id)
            list->setCurrentItem(item);
    }
    layout->addWidget(list);

    auto *name = new QLineEdit(work.name, &dialog);
    name->setObjectName(QStringLiteral("schemeName"));
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Name"), name);
    layout->addLayout(form);

    QPushButton *slotButton[Ink::Scheme::Slots] = {nullptr};
    for (int i = 0; i < Ink::Scheme::Slots; ++i) {
        const int number = i + 1;
        slotButton[i] = new QPushButton(QStringLiteral("Choose…"), &dialog);
        slotButton[i]->setObjectName(QStringLiteral("schemeColour%1").arg(number));
        slotButton[i]->setIcon(swatchIcon(work.colourFor(number), ink));
        form->addRow(QStringLiteral("Scheme Colour %1").arg(number), slotButton[i]);
        QObject::connect(slotButton[i], &QPushButton::clicked, &dialog, [&, number, i] {
            bool ok = false;
            const Ink::Colour chosen =
                selectColour(&dialog, work.colourFor(number), publication,
                             QStringLiteral("Scheme Colour %1").arg(number), &ok);
            if (!ok)
                return;
            work.setColourFor(number, chosen);
            if (work.id.isEmpty()) {
                work.id = QStringLiteral("custom");
                work.name = QStringLiteral("Custom");
                name->setText(work.name);
            }
            slotButton[i]->setIcon(swatchIcon(chosen, publication->inkContext()));
        });
    }

    auto *fromScratch = new QCheckBox(
        QStringLiteral("Assign scheme numbers to the colours already used"), &dialog);
    fromScratch->setObjectName(QStringLiteral("schemeFromScratch"));
    layout->addWidget(fromScratch);
    QObject::connect(fromScratch, &QCheckBox::toggled, &dialog,
                     [&applyToPublication](bool on) { applyToPublication = on; });

    QObject::connect(list, &QListWidget::currentRowChanged, &dialog, [&](int row) {
        if (row < 0 || row >= schemes.size())
            return;
        work = schemes.at(row);
        name->setText(work.name);
        for (int i = 0; i < Ink::Scheme::Slots; ++i)
            slotButton[i]->setIcon(
                swatchIcon(work.colourFor(i + 1), publication->inkContext()));
    });

    layout->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;

    work.name = name->text().trimmed().isEmpty() ? work.name : name->text().trimmed();
    if (work.id.isEmpty())
        work.id = QStringLiteral("custom");

    undo->begin();
    bool changed = false;
    if (!(publication->scheme() == work)) {
        publication->setScheme(work);
        changed = true;
    }
    if (applyToPublication)
        changed = publication->applySchemeToExistingColours(work) > 0 || changed;
    if (!changed) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Colour Scheme"));
    undo->breakMerge();
    return true;
}

// -------------------------------------------------- §14.38 Replace Colour

bool replaceColour(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
                   const Ink::Colour &from)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("replaceColourDialog"));
    dialog.setWindowTitle(QStringLiteral("Replace Colour"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    const Ink::Context ink = publication->inkContext();
    const QVector<Ink::Colour> used = publication->coloursUsed();

    auto *which = new QComboBox(&dialog);
    which->setObjectName(QStringLiteral("replaceFrom"));
    for (const Ink::Colour &c : used) {
        QString label = Ink::spaceName(c.space);
        if (c.space == Ink::Space::Spot)
            label = c.spot;
        else if (c.space == Ink::Space::Scheme)
            label = QStringLiteral("Scheme Colour %1").arg(c.slot);
        else
            label = Ink::display(c, ink).name(QColor::HexRgb) + QStringLiteral(" (")
                + Ink::spaceName(c.space) + QStringLiteral(")");
        which->addItem(swatchIcon(c, ink), label);
    }
    form->addRow(QStringLiteral("Replace"), which);
    if (from.isSet()) {
        for (int i = 0; i < used.size(); ++i)
            if (used.at(i) == from)
                which->setCurrentIndex(i);
    }

    // The replacement opens on something *different* from what is being
    // replaced — a 40% tint of it — so the count underneath is a real number
    // and clicking OK straight away does something rather than nothing.
    Ink::Colour replacement = used.isEmpty()
        ? Ink::Colour::cmykPercent(0, 0, 0, 100)
        : (from.isSet() ? from : used.first()).withTint(40);
    auto *with = new QPushButton(QStringLiteral("Choose…"), &dialog);
    with->setObjectName(QStringLiteral("replaceWith"));
    with->setIcon(swatchIcon(replacement, ink));
    form->addRow(QStringLiteral("With"), with);

    auto *count = new QLabel(&dialog);
    count->setObjectName(QStringLiteral("replaceCount"));
    layout->addWidget(count);

    const auto describe = [&] {
        if (which->currentIndex() < 0 || which->currentIndex() >= used.size()) {
            count->setText(QString());
            return;
        }
        // How many uses will change, counted by doing it on a copy — which is
        // the only way to count that cannot disagree with what the command
        // will actually do.
        Doc::Publication trial;
        trial.loadJson(publication->toJson());
        const int uses = trial.replaceColour(used.at(which->currentIndex()), replacement);
        count->setText(uses == 1 ? QStringLiteral("1 use will change")
                                 : QStringLiteral("%1 uses will change").arg(uses));
    };
    QObject::connect(which, &QComboBox::currentIndexChanged, &dialog, [&] { describe(); });
    QObject::connect(with, &QPushButton::clicked, &dialog, [&] {
        bool ok = false;
        const Ink::Colour chosen = selectColour(&dialog, replacement, publication,
                                                QStringLiteral("Replace With"), &ok);
        if (!ok)
            return;
        replacement = chosen;
        with->setIcon(swatchIcon(replacement, publication->inkContext()));
        describe();
    });

    layout->addWidget(okCancel(&dialog));
    describe();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (which->currentIndex() < 0 || which->currentIndex() >= used.size())
        return false;

    undo->begin();
    const int changed =
        publication->replaceColour(used.at(which->currentIndex()), replacement);
    if (changed == 0) {
        undo->abandon();
        return false;
    }
    undo->commit(QStringLiteral("Replace Colour"));
    undo->breakMerge();
    return true;
}

// --------------------------------------------------- §14.39 Object Style

bool saveObjectStyle(QWidget *parent, Publication *publication, Doc::UndoStack *undo,
                     const QString &objectId)
{
    if (!publication || !undo)
        return false;
    const PageObject *o = publication->object(objectId);
    if (!o)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("objectStyleDialog"));
    dialog.setWindowTitle(QStringLiteral("Save as Style"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *name = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("styleName"));
    name->setText(o->objectStyle.isEmpty() ? QStringLiteral("My Style") : o->objectStyle);
    form->addRow(QStringLiteral("Name"), name);

    auto *category = new QComboBox(&dialog);
    category->setObjectName(QStringLiteral("styleCategory"));
    category->setEditable(true);
    for (const QString &c : Doc::presetStyleCategories())
        category->addItem(c);
    category->setCurrentText(QStringLiteral("My Styles"));
    form->addRow(QStringLiteral("Category"), category);

    // "The freedom to include or exclude certain attributes" (`X5` p. 214).
    auto *includeFill = new QCheckBox(QStringLiteral("Fill"), &dialog);
    includeFill->setObjectName(QStringLiteral("styleIncludeFill"));
    includeFill->setChecked(o->fill.isSet());
    auto *includeLine = new QCheckBox(QStringLiteral("Line"), &dialog);
    includeLine->setObjectName(QStringLiteral("styleIncludeLine"));
    includeLine->setChecked(o->line.isSet());
    auto *includeTransparency = new QCheckBox(QStringLiteral("Transparency"), &dialog);
    includeTransparency->setObjectName(QStringLiteral("styleIncludeTransparency"));
    includeTransparency->setChecked(o->transparency.isSet());
    auto *includeEffects = new QCheckBox(QStringLiteral("Filter Effects"), &dialog);
    includeEffects->setObjectName(QStringLiteral("styleIncludeEffects"));
    includeEffects->setChecked(o->effects.isSet());
    auto *includeBorder = new QCheckBox(QStringLiteral("Border"), &dialog);
    includeBorder->setObjectName(QStringLiteral("styleIncludeBorder"));
    includeBorder->setChecked(o->border.isSet());
    auto *group = new QGroupBox(QStringLiteral("Include"), &dialog);
    auto *groupLayout = new QVBoxLayout(group);
    for (QCheckBox *box : {includeFill, includeLine, includeTransparency, includeEffects,
                           includeBorder})
        groupLayout->addWidget(box);
    layout->addWidget(group);

    layout->addWidget(okCancel(&dialog));
    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (name->text().trimmed().isEmpty())
        return false;

    Doc::ObjectStyle style =
        Doc::ObjectStyle::fromObject(name->text().trimmed(), *o, category->currentText());
    style.hasFill = includeFill->isChecked();
    style.hasLine = includeLine->isChecked();
    style.hasTransparency = includeTransparency->isChecked();
    style.hasEffects = includeEffects->isChecked();
    style.hasBorder = includeBorder->isChecked();
    if (style.isEmpty())
        return false;

    undo->begin();
    if (!publication->setObjectStyle(style)) {
        undo->abandon();
        return false;
    }
    publication->applyObjectStyle({objectId}, style.name);
    undo->commit(QStringLiteral("Save Object Style"));
    undo->breakMerge();
    return true;
}

// ----------------------------------------------- §14.40 Colour Management

bool colourManagement(QWidget *parent, Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("colourManagementDialog"));
    dialog.setWindowTitle(QStringLiteral("Colour Management"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    Ink::CmsSettings work = publication->colourManagement();

    auto *enabled = new QCheckBox(QStringLiteral("Manage colour with ICC profiles"), &dialog);
    enabled->setObjectName(QStringLiteral("cmsEnabled"));
    enabled->setChecked(work.enabled);
    layout->insertWidget(0, enabled);

    auto *primary = new QComboBox(&dialog);
    primary->setObjectName(QStringLiteral("cmsPrimary"));
    primary->addItem(QStringLiteral("RGB"), int(Ink::Space::Rgb));
    primary->addItem(QStringLiteral("CMYK"), int(Ink::Space::Cmyk));
    primary->setCurrentIndex(primary->findData(int(work.primary)));
    form->addRow(QStringLiteral("Primary Colour Mode"), primary);

    // The profiles found on this machine, plus whatever the publication
    // already names — a profile that has gone missing still has to show, or
    // the dialog would quietly drop it.
    const QStringList installed = Ink::Cms::installedProfiles();
    const auto profileBox = [&](const QString &name, const QString &current) {
        auto *box = new QComboBox(&dialog);
        box->setObjectName(name);
        box->addItem(QStringLiteral("(none)"), QString());
        for (const QString &path : installed)
            box->addItem(QFileInfo(path).fileName(), path);
        if (!current.isEmpty() && box->findData(current) < 0)
            box->addItem(QFileInfo(current).fileName(), current);
        box->addItem(QStringLiteral("Browse…"), QStringLiteral("__browse__"));
        box->setCurrentIndex(qMax(0, box->findData(current)));
        QObject::connect(box, &QComboBox::currentIndexChanged, box, [box, &dialog] {
            if (box->currentData().toString() != QLatin1String("__browse__"))
                return;
            const QString path = QFileDialog::getOpenFileName(
                &dialog, QStringLiteral("Colour Profile"), QString(),
                QStringLiteral("ICC profiles (*.icc *.icm)"));
            if (path.isEmpty()) {
                box->setCurrentIndex(0);
                return;
            }
            box->insertItem(box->count() - 1, QFileInfo(path).fileName(), path);
            box->setCurrentIndex(box->count() - 2);
        });
        return box;
    };
    auto *rgb = profileBox(QStringLiteral("cmsRgbProfile"), work.rgbProfile);
    auto *cmyk = profileBox(QStringLiteral("cmsCmykProfile"), work.cmykProfile);
    auto *grey = profileBox(QStringLiteral("cmsGreyProfile"), work.greyProfile);
    auto *display = profileBox(QStringLiteral("cmsDisplayProfile"), work.displayProfile);
    form->addRow(QStringLiteral("RGB Profile"), rgb);
    form->addRow(QStringLiteral("CMYK Profile"), cmyk);
    form->addRow(QStringLiteral("Greyscale Profile"), grey);
    form->addRow(QStringLiteral("Display Profile"), display);

    auto *intent = new QComboBox(&dialog);
    intent->setObjectName(QStringLiteral("cmsIntent"));
    for (Ink::Intent i : {Ink::Intent::Perceptual, Ink::Intent::RelativeColorimetric,
                          Ink::Intent::Saturation, Ink::Intent::AbsoluteColorimetric})
        intent->addItem(Ink::intentName(i), int(i));
    intent->setCurrentIndex(intent->findData(int(work.intent)));
    form->addRow(QStringLiteral("Rendering Intent"), intent);

    auto *blackPoint = new QCheckBox(QStringLiteral("Black point compensation"), &dialog);
    blackPoint->setObjectName(QStringLiteral("cmsBlackPoint"));
    blackPoint->setChecked(work.blackPointCompensation);
    layout->addWidget(blackPoint);

    auto *convert = new QCheckBox(
        QStringLiteral("Convert placed pictures to the working space"), &dialog);
    convert->setObjectName(QStringLiteral("cmsConvertImages"));
    convert->setChecked(work.convertImages);
    layout->addWidget(convert);

    auto *note = new QLabel(&dialog);
    note->setObjectName(QStringLiteral("cmsNote"));
    note->setWordWrap(true);
    layout->addWidget(note);
    const auto describe = [&] {
        if (!Ink::Cms::isSupported()) {
            note->setText(QStringLiteral(
                "This build has no ICC engine, so the textbook colour conversions are "
                "used. Install LittleCMS (lcms2) and rebuild for managed colour."));
            return;
        }
        Ink::CmsSettings trial = work;
        trial.enabled = enabled->isChecked();
        trial.rgbProfile = rgb->currentData().toString();
        trial.cmykProfile = cmyk->currentData().toString();
        trial.greyProfile = grey->currentData().toString();
        trial.displayProfile = display->currentData().toString();
        const Ink::Cms engine(trial);
        if (!engine.errorString().isEmpty())
            note->setText(engine.errorString());
        else if (engine.isManaged())
            note->setText(QStringLiteral("Managed: %1")
                              .arg(engine.profileDescription(trial.displayProfile).isEmpty()
                                       ? QStringLiteral("sRGB display")
                                       : engine.profileDescription(trial.displayProfile)));
        else
            note->setText(QStringLiteral("Unmanaged: the textbook colour conversions."));
    };
    for (QComboBox *box : {rgb, cmyk, grey, display})
        QObject::connect(box, &QComboBox::currentIndexChanged, &dialog,
                         [&describe] { describe(); });
    QObject::connect(enabled, &QCheckBox::toggled, &dialog, [&describe] { describe(); });

    layout->addWidget(okCancel(&dialog));
    describe();
    if (dialog.exec() != QDialog::Accepted)
        return false;

    work.enabled = enabled->isChecked();
    work.primary = Ink::Space(primary->currentData().toInt());
    work.rgbProfile = rgb->currentData().toString();
    work.cmykProfile = cmyk->currentData().toString();
    work.greyProfile = grey->currentData().toString();
    work.displayProfile = display->currentData().toString();
    work.intent = Ink::Intent(intent->currentData().toInt());
    work.blackPointCompensation = blackPoint->isChecked();
    work.convertImages = convert->isChecked();
    for (QString *path : {&work.rgbProfile, &work.cmykProfile, &work.greyProfile,
                          &work.displayProfile})
        if (*path == QLatin1String("__browse__"))
            path->clear();

    if (work == publication->colourManagement())
        return false;
    undo->begin();
    publication->setColourManagement(work);
    undo->commit(QStringLiteral("Colour Management"));
    undo->breakMerge();
    return true;
}

} // namespace ColourDialogs

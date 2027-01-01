#include "Dialogs.h"
#include "../asset/Banner.h"

#include "../doc/Hyperlink.h"
#include "../doc/Publication.h"
#include "../doc/UndoStack.h"
#include "../pic/ImageStore.h"
#include "ColourDialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace Impose = Doc::Impose;

namespace Dialogs {

namespace {

/** A length field in the publication's own measurement unit. Nothing in a
 *  dialog is ever in points: the unit is the lens the user reads through
 *  (docs/FORMATS.md §1). */
QDoubleSpinBox *lengthField(QWidget *parent, double points, Units::Unit unit)
{
    auto *spin = new QDoubleSpinBox(parent);
    spin->setDecimals(Units::decimals(unit) + 1);
    spin->setRange(0, 100000);
    spin->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
    spin->setValue(Units::fromPoints(points, unit));
    return spin;
}

QDialogButtonBox *okCancel(QDialog *dialog)
{
    auto *buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

/** A one-line description of what an imposition will do, so the dialog can say
 *  it rather than leaving the user to find out at the printer. */
QString describe(const Doc::PageSetup &setup, int pageCount)
{
    const Impose::Result r = Impose::impose(setup.impositionSetup(), pageCount);
    if (!r.ok())
        return r.error;
    if (setup.imposition == Impose::Mode::None)
        return QStringLiteral("One page per sheet.");
    const int papers = r.paperCount();
    return QStringLiteral("%1: %2 page%3 on %4 sheet%5 of paper.")
        .arg(Impose::modeName(setup.imposition))
        .arg(pageCount)
        .arg(pageCount == 1 ? QString() : QStringLiteral("s"))
        .arg(papers)
        .arg(papers == 1 ? QString() : QStringLiteral("s"));
}

} // namespace

// ------------------------------------------------------ the picture filter

QString pictureFilter()
{
    return Pic::openFilter();
}

// ------------------------------------------------------- §14.2 page setup

bool publicationSetup(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("publicationSetupDialog"));
    dialog.setWindowTitle(QStringLiteral("Publication Setup"));
    auto *layout = new QVBoxLayout(&dialog);

    const Units::Unit unit = publication->unit();
    Doc::PageSetup setup = publication->setup();

    auto *name = new QLineEdit(publication->name(), &dialog);
    name->setObjectName(QStringLiteral("setupName"));

    // --- the publication type, and the stock sizes it offers ---
    auto *kind = new QComboBox(&dialog);
    kind->setObjectName(QStringLiteral("setupKind"));
    for (Impose::Kind k : {Impose::Kind::Regular, Impose::Kind::Booklet, Impose::Kind::Small,
                           Impose::Kind::Large, Impose::Kind::Folded})
        kind->addItem(Impose::kindName(k), int(k));
    kind->setCurrentIndex(kind->findData(int(setup.kind)));

    auto *stock = new QComboBox(&dialog);
    stock->setObjectName(QStringLiteral("setupStock"));

    auto *booklet = new QComboBox(&dialog);
    booklet->setObjectName(QStringLiteral("setupBooklet"));
    for (Impose::Mode m : {Impose::Mode::None, Impose::Mode::SideFoldBooklet,
                           Impose::Mode::SideFoldBook, Impose::Mode::TopFoldBooklet,
                           Impose::Mode::TopFoldBook})
        booklet->addItem(Impose::modeName(m), int(m));

    auto *portrait = new QRadioButton(QStringLiteral("Portrait"), &dialog);
    auto *landscape = new QRadioButton(QStringLiteral("Landscape"), &dialog);
    portrait->setObjectName(QStringLiteral("setupPortrait"));
    landscape->setObjectName(QStringLiteral("setupLandscape"));
    (setup.isLandscape() ? landscape : portrait)->setChecked(true);

    auto *width = lengthField(&dialog, setup.width, unit);
    auto *height = lengthField(&dialog, setup.height, unit);
    width->setObjectName(QStringLiteral("setupWidth"));
    height->setObjectName(QStringLiteral("setupHeight"));

    auto *facing = new QCheckBox(QStringLiteral("Facing pages"), &dialog);
    facing->setObjectName(QStringLiteral("setupFacingPages"));
    facing->setChecked(setup.facingPages);
    auto *dual = new QCheckBox(QStringLiteral("Dual master pages"), &dialog);
    dual->setObjectName(QStringLiteral("setupDualMasters"));
    dual->setChecked(setup.dualMasters);
    dual->setEnabled(setup.facingPages);
    QObject::connect(facing, &QCheckBox::toggled, dual, &QCheckBox::setEnabled);

    // Publication scale (parity A, §14.2). A lens and not a transform: it
    // changes what the rulers, the status bar's cursor and selection
    // readouts, the Transform panel, §9.2's geometry fields and the tool
    // feedback *say*, and it moves nothing on the page — exactly as the
    // measurement unit does. Editable, because the draughtsman's list is not
    // every ratio anyone will want.
    auto *scale = new QComboBox(&dialog);
    scale->setObjectName(QStringLiteral("setupScale"));
    scale->setEditable(true);
    for (double one : Units::commonScales())
        scale->addItem(Units::scaleText(one), one);
    const int atScale = scale->findText(Units::scaleText(publication->scale()));
    if (atScale >= 0)
        scale->setCurrentIndex(atScale);
    else
        scale->setCurrentText(Units::scaleText(publication->scale()));

    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("setupSummary"));
    summary->setWordWrap(true);

    auto *paper = new QGroupBox(QStringLiteral("Paper"), &dialog);
    auto *paperForm = new QFormLayout(paper);
    paperForm->addRow(QStringLiteral("Name"), name);
    paperForm->addRow(QStringLiteral("Publication type"), kind);
    paperForm->addRow(QStringLiteral("Size"), stock);
    paperForm->addRow(QStringLiteral("Booklet"), booklet);
    auto *orientation = new QWidget(paper);
    auto *orientationLayout = new QVBoxLayout(orientation);
    orientationLayout->setContentsMargins(0, 0, 0, 0);
    orientationLayout->addWidget(portrait);
    orientationLayout->addWidget(landscape);
    paperForm->addRow(QStringLiteral("Orientation"), orientation);
    paperForm->addRow(QStringLiteral("Page width"), width);
    paperForm->addRow(QStringLiteral("Page height"), height);
    paperForm->addRow(QStringLiteral("Scale"), scale);
    paperForm->addRow(QString(), facing);
    paperForm->addRow(QString(), dual);
    paperForm->addRow(summary);
    layout->addWidget(paper);

    auto *margins = new QGroupBox(QStringLiteral("Margins"), &dialog);
    auto *marginForm = new QFormLayout(margins);
    auto *left = lengthField(&dialog, setup.marginLeft, unit);
    auto *right = lengthField(&dialog, setup.marginRight, unit);
    auto *top = lengthField(&dialog, setup.marginTop, unit);
    auto *bottom = lengthField(&dialog, setup.marginBottom, unit);
    auto *bleed = lengthField(&dialog, setup.bleed, unit);
    left->setObjectName(QStringLiteral("setupMarginLeft"));
    marginForm->addRow(QStringLiteral("Left"), left);
    marginForm->addRow(QStringLiteral("Right"), right);
    marginForm->addRow(QStringLiteral("Top"), top);
    marginForm->addRow(QStringLiteral("Bottom"), bottom);
    marginForm->addRow(QStringLiteral("Bleed"), bleed);
    layout->addWidget(margins);

    // --- Intent (`X9` p. 8) ---
    // X9's third menu option in this dialog: what the publication is *for*.
    // The primary colour mode is here and in the Colour Management dialog —
    // the guide says so outright — and this is the way into §14.40.
    auto *intent = new QGroupBox(QStringLiteral("Intent"), &dialog);
    auto *intentForm = new QFormLayout(intent);
    auto *destination = new QComboBox(&dialog);
    destination->setObjectName(QStringLiteral("setupDestination"));
    destination->addItem(QStringLiteral("Print / PDF"));
    destination->addItem(QStringLiteral("eBook / Web"));
    intentForm->addRow(QStringLiteral("Destination"), destination);
    auto *primary = new QComboBox(&dialog);
    primary->setObjectName(QStringLiteral("setupPrimaryColourMode"));
    primary->addItem(QStringLiteral("RGB"), int(Ink::Space::Rgb));
    primary->addItem(QStringLiteral("CMYK"), int(Ink::Space::Cmyk));
    primary->setCurrentIndex(
        primary->findData(int(publication->colourManagement().primary)));
    intentForm->addRow(QStringLiteral("Primary Colour Mode"), primary);
    auto *management = new QPushButton(QStringLiteral("Colour Management…"), &dialog);
    management->setObjectName(QStringLiteral("setupColourManagement"));
    intentForm->addRow(management);
    QObject::connect(management, &QPushButton::clicked, &dialog, [&dialog, publication, undo] {
        ColourDialogs::colourManagement(&dialog, publication, undo);
    });
    // The destination is `P8`'s — it decides how text is composed for output —
    // so it is shown and disabled with the phase that brings it, which is the
    // rule the whole window follows.
    destination->setEnabled(false);
    destination->setToolTip(QStringLiteral("Destination — P8"));
    layout->addWidget(intent);

    layout->addWidget(okCancel(&dialog));

    // The stock list is per publication type, and choosing one fills in the
    // size, the sheet and the imposition together — which is what makes
    // "Greetings card, A5, side fold" one decision rather than five.
    const auto stockFor = [](Impose::Kind k) -> const QVector<Impose::Stock> & {
        switch (k) {
        case Impose::Kind::Small:
            return Impose::smallPublications();
        case Impose::Kind::Large:
            return Impose::largePublications();
        case Impose::Kind::Folded:
            return Impose::foldedPublications();
        case Impose::Kind::Regular:
        case Impose::Kind::Booklet:
            break;
        }
        return Impose::paperSizes();
    };

    bool filling = false;
    const auto refreshSummary = [&] {
        Doc::PageSetup preview = setup;
        preview.width = Units::pointsFrom(width->value(), unit);
        preview.height = Units::pointsFrom(height->value(), unit);
        summary->setText(describe(preview, publication->pageCount()));
    };

    const auto fillStock = [&](bool keepCurrent) {
        filling = true;
        const Impose::Kind k = Impose::Kind(kind->currentData().toInt());
        const QString was = keepCurrent ? setup.stockId : QString();
        stock->clear();
        stock->addItem(QStringLiteral("Custom"), QString());
        for (const Impose::Stock &s : stockFor(k))
            stock->addItem(s.name, s.id);
        const int at = stock->findData(was);
        stock->setCurrentIndex(at >= 0 ? at : 0);
        // The booklet type only belongs to a regular or booklet publication;
        // the other three carry their imposition in the stock entry itself.
        const bool bookletChoice = k == Impose::Kind::Regular || k == Impose::Kind::Booklet;
        booklet->setEnabled(bookletChoice);
        booklet->setCurrentIndex(booklet->findData(
            int(bookletChoice ? setup.imposition : Impose::Mode::None)));
        filling = false;
        refreshSummary();
    };

    QObject::connect(kind, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (filling)
            return;
        setup.kind = Impose::Kind(kind->currentData().toInt());
        setup.stockId.clear();
        fillStock(false);
    });
    QObject::connect(stock, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (filling)
            return;
        const QString id = stock->currentData().toString();
        const Impose::Stock *entry = id.isEmpty() ? nullptr : Impose::stock(id);
        if (!entry) {
            setup.stockId.clear();
            refreshSummary();
            return;
        }
        setup.applyStock(*entry, landscape->isChecked());
        width->setValue(Units::fromPoints(setup.width, unit));
        height->setValue(Units::fromPoints(setup.height, unit));
        filling = true;
        booklet->setCurrentIndex(booklet->findData(int(setup.imposition)));
        filling = false;
        refreshSummary();
    });
    QObject::connect(booklet, &QComboBox::currentIndexChanged, &dialog, [&] {
        if (filling)
            return;
        setup.imposition = Impose::Mode(booklet->currentData().toInt());
        if (setup.imposition != Impose::Mode::None && setup.kind == Impose::Kind::Regular)
            setup.kind = Impose::Kind::Booklet;
        filling = true;
        kind->setCurrentIndex(kind->findData(int(setup.kind)));
        filling = false;
        refreshSummary();
    });
    const auto turn = [&] {
        if (filling)
            return;
        const bool wantLandscape = landscape->isChecked();
        const bool isLandscape = width->value() > height->value();
        if (wantLandscape == isLandscape)
            return;
        const double w = width->value();
        width->setValue(height->value());
        height->setValue(w);
        refreshSummary();
    };
    QObject::connect(portrait, &QRadioButton::toggled, &dialog, turn);
    QObject::connect(landscape, &QRadioButton::toggled, &dialog, turn);
    QObject::connect(width, &QDoubleSpinBox::valueChanged, &dialog, [&] {
        if (!filling)
            refreshSummary();
    });
    QObject::connect(height, &QDoubleSpinBox::valueChanged, &dialog, [&] {
        if (!filling)
            refreshSummary();
    });

    fillStock(true);

    if (dialog.exec() != QDialog::Accepted)
        return false;

    setup.width = Units::pointsFrom(width->value(), unit);
    setup.height = Units::pointsFrom(height->value(), unit);
    setup.marginLeft = Units::pointsFrom(left->value(), unit);
    setup.marginRight = Units::pointsFrom(right->value(), unit);
    setup.marginTop = Units::pointsFrom(top->value(), unit);
    setup.marginBottom = Units::pointsFrom(bottom->value(), unit);
    setup.bleed = Units::pointsFrom(bleed->value(), unit);
    setup.facingPages = facing->isChecked();
    setup.dualMasters = facing->isChecked() && dual->isChecked();

    undo->begin();
    publication->setName(name->text());
    publication->setSetup(setup);
    // A ratio typed as something unreadable leaves the scale as it was rather
    // than quietly resetting the drawing to full size.
    bool readable = false;
    const double ratio = Units::parseScale(scale->currentText(), &readable);
    if (readable)
        publication->setScale(ratio);
    // The primary colour mode goes with the setup: it is what a new colour is
    // authored in, and it is a property of the publication rather than of a
    // page (`X9` p. 8).
    Ink::CmsSettings colour = publication->colourManagement();
    colour.primary = Ink::Space(primary->currentData().toInt());
    publication->setColourManagement(colour);
    undo->commit(QStringLiteral("Publication Setup"));
    undo->breakMerge();
    return true;
}

// ----------------------------------------------- §14.44 resize publication

ResizeChoice resizePublication(QWidget *parent, const Doc::Publication *publication)
{
    ResizeChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("resizePublicationDialog"));
    dialog.setWindowTitle(QStringLiteral("Resize Publication"));
    auto *layout = new QVBoxLayout(&dialog);

    const Units::Unit unit = publication->unit();
    const Doc::PageSetup setup = publication->setup();

    auto *stock = new QComboBox(&dialog);
    stock->setObjectName(QStringLiteral("resizeStock"));
    stock->addItem(QStringLiteral("Custom"), QString());
    for (const Impose::Stock &s : Impose::paperSizes())
        stock->addItem(s.name, s.id);

    auto *portrait = new QRadioButton(QStringLiteral("Portrait"), &dialog);
    auto *landscape = new QRadioButton(QStringLiteral("Landscape"), &dialog);
    portrait->setObjectName(QStringLiteral("resizePortrait"));
    landscape->setObjectName(QStringLiteral("resizeLandscape"));
    (setup.isLandscape() ? landscape : portrait)->setChecked(true);

    auto *width = lengthField(&dialog, setup.width, unit);
    auto *height = lengthField(&dialog, setup.height, unit);
    width->setObjectName(QStringLiteral("resizeWidth"));
    height->setObjectName(QStringLiteral("resizeHeight"));
    width->setMinimum(Units::fromPoints(1.0, unit));
    height->setMinimum(Units::fromPoints(1.0, unit));

    auto *copy = new QRadioButton(QStringLiteral("Make a resized copy, and leave this one as it is"),
                                  &dialog);
    auto *change = new QRadioButton(QStringLiteral("Resize this publication"), &dialog);
    copy->setObjectName(QStringLiteral("resizeCopy"));
    change->setObjectName(QStringLiteral("resizeThis"));
    copy->setChecked(true);

    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("resizeSummary"));
    summary->setWordWrap(true);

    auto *sizeBox = new QGroupBox(QStringLiteral("New size"), &dialog);
    auto *sizeForm = new QFormLayout(sizeBox);
    sizeForm->addRow(QStringLiteral("Size"), stock);
    auto *orientation = new QWidget(sizeBox);
    auto *orientationLayout = new QHBoxLayout(orientation);
    orientationLayout->setContentsMargins(0, 0, 0, 0);
    orientationLayout->addWidget(portrait);
    orientationLayout->addWidget(landscape);
    orientationLayout->addStretch();
    sizeForm->addRow(QStringLiteral("Orientation"), orientation);
    sizeForm->addRow(QStringLiteral("Page width"), width);
    sizeForm->addRow(QStringLiteral("Page height"), height);
    sizeForm->addRow(summary);
    layout->addWidget(sizeBox);

    auto *whichBox = new QGroupBox(QStringLiteral("Which publication"), &dialog);
    auto *whichLayout = new QVBoxLayout(whichBox);
    whichLayout->addWidget(copy);
    whichLayout->addWidget(change);
    layout->addWidget(whichBox);
    layout->addWidget(okCancel(&dialog));

    bool filling = false;
    const auto newSize = [&] {
        return QSizeF(Units::pointsFrom(width->value(), unit),
                      Units::pointsFrom(height->value(), unit));
    };
    // Say what will happen before it does: how much smaller or bigger the
    // design gets, and whether there will be room either side of it.
    const auto refreshSummary = [&] {
        const QSizeF to = newSize();
        const double sx = to.width() / setup.width;
        const double sy = to.height() / setup.height;
        const double s = qMin(sx, sy);
        QString text = QStringLiteral("Everything is scaled to %1%").arg(qRound(s * 100));
        if (qAbs(sx - sy) > 0.005 * qMax(sx, sy))
            text += QStringLiteral(" and centred, with room %1; a background or a "
                                   "band that runs edge to edge is stretched to the new edges.")
                        .arg(sx > sy ? QStringLiteral("at the sides")
                                     : QStringLiteral("above and below"));
        else
            text += QStringLiteral(". The shape of the page is the same.");
        summary->setText(text);
    };
    QObject::connect(stock, &QComboBox::currentIndexChanged, &dialog, [&] {
        const Impose::Stock *entry = Impose::stock(stock->currentData().toString());
        if (!entry)
            return;
        double w = entry->width;
        double h = entry->height;
        if (landscape->isChecked() != (w > h))
            std::swap(w, h);
        filling = true;
        width->setValue(Units::fromPoints(w, unit));
        height->setValue(Units::fromPoints(h, unit));
        filling = false;
        refreshSummary();
    });
    const auto turn = [&] {
        if (filling || landscape->isChecked() == (width->value() > height->value()))
            return;
        filling = true;
        const double w = width->value();
        width->setValue(height->value());
        height->setValue(w);
        filling = false;
        refreshSummary();
    };
    QObject::connect(portrait, &QRadioButton::toggled, &dialog, turn);
    QObject::connect(landscape, &QRadioButton::toggled, &dialog, turn);
    // Typing a size of one's own makes it a custom size.
    const auto typed = [&] {
        if (filling)
            return;
        filling = true;
        stock->setCurrentIndex(0);
        filling = false;
        refreshSummary();
    };
    QObject::connect(width, &QDoubleSpinBox::valueChanged, &dialog, typed);
    QObject::connect(height, &QDoubleSpinBox::valueChanged, &dialog, typed);
    refreshSummary();

    if (dialog.exec() != QDialog::Accepted)
        return choice;

    choice.size = newSize();
    choice.copy = copy->isChecked();
    const Impose::Stock *entry = Impose::stock(stock->currentData().toString());
    if (entry) {
        choice.stockId = entry->id;
        choice.sizeName = entry->name;
        if (landscape->isChecked() && entry->width != entry->height)
            choice.sizeName += QStringLiteral(" landscape");
    } else {
        choice.sizeName = QStringLiteral("%1 × %2")
                              .arg(Units::format(choice.size.width(), unit, false),
                                   Units::format(choice.size.height(), unit, true));
    }
    choice.ok = true;
    return choice;
}

// --------------------------------------------------- §14.45 picture grid

namespace {

/** A drawing of @a layout: its cells in grey on white, with a gap, so the
 *  list shows what each choice will put on the page. */
QIcon pictureGridIcon(const Doc::PictureGridLayout &layout, const QSize &size)
{
    QPixmap pixmap(size);
    pixmap.fill(Qt::white);
    QPainter painter(&pixmap);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x9a, 0xa4, 0xb1));
    Doc::PictureGrid grid;
    grid.columns = layout.columns;
    grid.rows = layout.rows;
    grid.gap = 3;
    grid.margin = 3;
    for (const QRectF &r : Doc::pictureGridRects(QRectF(QPointF(), QSizeF(size)), grid,
                                                 layout.cells))
        painter.drawRect(r);
    return QIcon(pixmap);
}

} // namespace

QString pictureGrid(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pictureGridDialog"));
    dialog.setWindowTitle(QStringLiteral("Picture Grid"));
    auto *layout = new QVBoxLayout(&dialog);
    const Units::Unit unit = publication->unit();

    const QSize iconSize(72, 54);
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("pictureGridLayouts"));
    list->setViewMode(QListView::IconMode);
    list->setIconSize(iconSize);
    list->setMovement(QListView::Static);
    list->setResizeMode(QListView::Adjust);
    list->setWordWrap(true);
    list->setGridSize(QSize(iconSize.width() + 64, iconSize.height() + 44));
    list->setMinimumSize(4 * (iconSize.width() + 64) + 8, 2 * (iconSize.height() + 44) + 8);

    auto *rows = new QSpinBox(&dialog);
    auto *columns = new QSpinBox(&dialog);
    rows->setObjectName(QStringLiteral("pictureGridRows"));
    columns->setObjectName(QStringLiteral("pictureGridColumns"));
    rows->setRange(1, 12);
    columns->setRange(1, 12);
    rows->setValue(2);
    columns->setValue(2);

    auto *plain = new QListWidgetItem(list);
    plain->setData(Qt::UserRole, -1);
    const QVector<Doc::PictureGridLayout> &collages = Doc::pictureGridCollages();
    for (int i = 0; i < collages.size(); ++i) {
        auto *item = new QListWidgetItem(pictureGridIcon(collages.at(i), iconSize),
                                         collages.at(i).name, list);
        item->setData(Qt::UserRole, i);
        item->setToolTip(collages.at(i).name);
    }
    const auto chosen = [&]() -> Doc::PictureGridLayout {
        const int index = list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt()
                                              : -1;
        if (index >= 0 && index < collages.size())
            return collages.at(index);
        return Doc::uniformPictureGrid(rows->value(), columns->value());
    };
    // The plain grid's drawing and name follow the two numbers.
    const auto refreshPlain = [&] {
        const Doc::PictureGridLayout grid =
            Doc::uniformPictureGrid(rows->value(), columns->value());
        plain->setIcon(pictureGridIcon(grid, iconSize));
        plain->setText(grid.name);
        plain->setToolTip(grid.name);
        const bool isPlain = list->currentItem() == plain;
        rows->setEnabled(isPlain);
        columns->setEnabled(isPlain);
    };
    list->setCurrentItem(plain);
    refreshPlain();
    QObject::connect(rows, &QSpinBox::valueChanged, &dialog, refreshPlain);
    QObject::connect(columns, &QSpinBox::valueChanged, &dialog, refreshPlain);
    QObject::connect(list, &QListWidget::currentItemChanged, &dialog, refreshPlain);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);

    auto *gap = lengthField(&dialog, 6.0, unit);
    auto *margin = lengthField(&dialog, 0.0, unit);
    gap->setObjectName(QStringLiteral("pictureGridGap"));
    margin->setObjectName(QStringLiteral("pictureGridMargin"));

    layout->addWidget(new QLabel(QStringLiteral("Layout"), &dialog));
    layout->addWidget(list);
    auto *form = new QFormLayout;
    auto *size = new QWidget(&dialog);
    auto *sizeLayout = new QHBoxLayout(size);
    sizeLayout->setContentsMargins(0, 0, 0, 0);
    sizeLayout->addWidget(rows);
    sizeLayout->addWidget(new QLabel(QStringLiteral("rows by"), size));
    sizeLayout->addWidget(columns);
    sizeLayout->addWidget(new QLabel(QStringLiteral("columns"), size));
    sizeLayout->addStretch();
    form->addRow(QStringLiteral("Grid"), size);
    form->addRow(QStringLiteral("Gap between pictures"), gap);
    form->addRow(QStringLiteral("Margin round the grid"), margin);
    layout->addLayout(form);
    auto *note = new QLabel(QStringLiteral("The grid fills the page's margins. Drop a picture "
                                           "on a cell to fill it; the gap and the margin can "
                                           "be changed afterwards on the context toolbar."),
                            &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addWidget(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return {};

    QRectF box = publication->setup().marginRect();
    if (box.isEmpty())
        box = QRectF(QPointF(), publication->setup().size());
    undo->begin();
    const QString id = publication->insertPictureGrid(box, chosen(),
                                                      Units::pointsFrom(gap->value(), unit),
                                                      Units::pointsFrom(margin->value(), unit));
    if (id.isEmpty()) {
        undo->abandon();
        return {};
    }
    undo->commit(QStringLiteral("Insert Picture Grid"));
    undo->breakMerge();
    return id;
}

// ------------------------------------------------------------ §14.54 banner

QStringList banner(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("bannerDialog"));
    dialog.setWindowTitle(QStringLiteral("Banner"));
    auto *layout = new QVBoxLayout(&dialog);

    const QSize iconSize(240, 64);
    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("bannerPresets"));
    list->setIconSize(iconSize);
    list->setSpacing(2);
    list->setMinimumSize(iconSize.width() + 190, 4 * (iconSize.height() + 8));
    const QVector<Asset::BannerPreset> &presets = Asset::bannerPresets();
    for (const Asset::BannerPreset &preset : presets) {
        // The same picture for the selected row: left to itself the style
        // tints a selected icon with the highlight, and a slate banner
        // turned blue is not the banner that will be inserted.
        const QPixmap picture =
            QPixmap::fromImage(Asset::bannerImage(preset.banner, iconSize * 2));
        QIcon icon(picture);
        icon.addPixmap(picture, QIcon::Selected);
        auto *item = new QListWidgetItem(icon, preset.banner.name(), list);
        item->setData(Qt::UserRole, preset.key);
    }

    auto *tagline = new QLineEdit(&dialog);
    auto *head = new QLineEdit(&dialog);
    auto *tail = new QLineEdit(&dialog);
    tagline->setObjectName(QStringLiteral("bannerTagline"));
    head->setObjectName(QStringLiteral("bannerHead"));
    tail->setObjectName(QStringLiteral("bannerTail"));

    auto *preview = new QLabel(&dialog);
    preview->setObjectName(QStringLiteral("bannerPreview"));
    preview->setAlignment(Qt::AlignCenter);
    const QSize previewSize(480, 128);
    preview->setMinimumSize(previewSize);

    const auto chosen = [&]() -> Asset::Banner {
        Asset::Banner b = Asset::bannerPreset(
            list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString()
                                : QString());
        b.tagline = tagline->text();
        b.head = head->text();
        b.tail = tail->text();
        return b;
    };
    const auto refreshPreview = [&] {
        QPixmap pixmap = QPixmap::fromImage(Asset::bannerImage(chosen(), previewSize * 2));
        pixmap.setDevicePixelRatio(2.0);
        preview->setPixmap(pixmap);
    };
    // Choosing a banner puts its own words in the boxes; the colours are the
    // banner's, whatever the words say.
    const auto takePreset = [&] {
        const Asset::Banner b = Asset::bannerPreset(
            list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString()
                                : QString());
        const QSignalBlocker b1(tagline), b2(head), b3(tail);
        tagline->setText(b.tagline);
        head->setText(b.head);
        tail->setText(b.tail);
        refreshPreview();
    };
    list->setCurrentRow(0);
    takePreset();
    QObject::connect(list, &QListWidget::currentItemChanged, &dialog, takePreset);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    for (QLineEdit *edit : {tagline, head, tail})
        QObject::connect(edit, &QLineEdit::textChanged, &dialog, refreshPreview);

    layout->addWidget(new QLabel(QStringLiteral("Banner"), &dialog));
    layout->addWidget(list);
    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("Small words above"), tagline);
    form->addRow(QStringLiteral("Bold word"), head);
    form->addRow(QStringLiteral("Light word"), tail);
    layout->addLayout(form);
    layout->addWidget(preview);
    auto *note = new QLabel(QStringLiteral("The banner goes at the top of the page as one "
                                           "object. Its words stay editable: double-click "
                                           "them to retype. It keeps its shape when resized; "
                                           "hold Shift to stretch it."),
                            &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *buttons = new QDialogButtonBox(&dialog);
    QPushButton *insert = buttons->addButton(QStringLiteral("Insert"),
                                             QDialogButtonBox::AcceptRole);
    QPushButton *picture = buttons->addButton(QStringLiteral("Insert as Picture"),
                                              QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    insert->setObjectName(QStringLiteral("bannerInsert"));
    picture->setObjectName(QStringLiteral("bannerInsertPicture"));
    insert->setDefault(true);
    bool asPicture = false;
    QObject::connect(picture, &QPushButton::clicked, &dialog, [&] { asPicture = true; });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return {};

    // Centred across the top of the margins — where a heading banner goes.
    QRectF margins = publication->setup().marginRect();
    if (margins.isEmpty())
        margins = QRectF(QPointF(), publication->setup().size());
    const QSizeF size = Asset::bannerSize();
    const QPointF at(margins.center().x() - size.width() / 2.0, margins.top());

    const Asset::Banner b = chosen();
    undo->begin();
    QStringList ids;
    if (asPicture) {
        const QString id = Asset::insertBannerPicture(publication, b, at);
        if (!id.isEmpty())
            ids.append(id);
    } else {
        ids = Asset::insertBanner(publication, b, at);
    }
    if (ids.isEmpty()) {
        undo->abandon();
        return {};
    }
    undo->commit(asPicture ? QStringLiteral("Insert Banner Picture")
                           : QStringLiteral("Insert Banner"));
    undo->breakMerge();
    return ids;
}

// ---------------------------------------------------- §14.3 layout guides

bool layoutGuides(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("layoutGuidesDialog"));
    dialog.setWindowTitle(QStringLiteral("Layout Guides"));
    auto *layout = new QVBoxLayout(&dialog);

    const Units::Unit unit = publication->unit();
    Doc::PageSetup setup = publication->setup();

    auto *marginBox = new QGroupBox(QStringLiteral("Margin guides"), &dialog);
    auto *marginForm = new QFormLayout(marginBox);
    auto *left = lengthField(&dialog, setup.marginLeft, unit);
    auto *right = lengthField(&dialog, setup.marginRight, unit);
    auto *top = lengthField(&dialog, setup.marginTop, unit);
    auto *bottom = lengthField(&dialog, setup.marginBottom, unit);
    left->setObjectName(QStringLiteral("guidesMarginLeft"));
    marginForm->addRow(QStringLiteral("Left"), left);
    marginForm->addRow(QStringLiteral("Right"), right);
    marginForm->addRow(QStringLiteral("Top"), top);
    marginForm->addRow(QStringLiteral("Bottom"), bottom);
    layout->addWidget(marginBox);

    auto *gridBox = new QGroupBox(QStringLiteral("Row and column guides"), &dialog);
    auto *gridForm = new QFormLayout(gridBox);
    auto *rows = new QSpinBox(&dialog);
    rows->setObjectName(QStringLiteral("guidesRows"));
    rows->setRange(1, 60);
    rows->setValue(qMax(1, setup.rows));
    auto *columns = new QSpinBox(&dialog);
    columns->setObjectName(QStringLiteral("guidesColumns"));
    columns->setRange(1, 60);
    columns->setValue(qMax(1, setup.columns));
    auto *rowGutter = lengthField(&dialog, setup.rowGutter, unit);
    auto *columnGutter = lengthField(&dialog, setup.columnGutter, unit);
    gridForm->addRow(QStringLiteral("Rows"), rows);
    gridForm->addRow(QStringLiteral("Row gutter"), rowGutter);
    gridForm->addRow(QStringLiteral("Columns"), columns);
    gridForm->addRow(QStringLiteral("Column gutter"), columnGutter);
    layout->addWidget(gridBox);

    auto *otherBox = new QGroupBox(QStringLiteral("Bleed and grids"), &dialog);
    auto *otherForm = new QFormLayout(otherBox);
    auto *bleed = lengthField(&dialog, setup.bleed, unit);
    auto *grid = lengthField(&dialog, setup.gridSpacing, unit);
    grid->setObjectName(QStringLiteral("guidesGridSpacing"));
    auto *baseline = lengthField(&dialog, setup.baselineSpacing, unit);
    auto *baselineStart = lengthField(&dialog, setup.baselineStart, unit);
    otherForm->addRow(QStringLiteral("Bleed"), bleed);
    otherForm->addRow(QStringLiteral("Dot grid spacing"), grid);
    otherForm->addRow(QStringLiteral("Baseline spacing"), baseline);
    otherForm->addRow(QStringLiteral("Baseline start"), baselineStart);
    layout->addWidget(otherBox);

    layout->addWidget(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    setup.marginLeft = Units::pointsFrom(left->value(), unit);
    setup.marginRight = Units::pointsFrom(right->value(), unit);
    setup.marginTop = Units::pointsFrom(top->value(), unit);
    setup.marginBottom = Units::pointsFrom(bottom->value(), unit);
    // One row and one column is no grid at all, which is how "off" is said.
    setup.rows = rows->value() > 1 ? rows->value() : 0;
    setup.columns = columns->value() > 1 ? columns->value() : 0;
    setup.rowGutter = Units::pointsFrom(rowGutter->value(), unit);
    setup.columnGutter = Units::pointsFrom(columnGutter->value(), unit);
    setup.bleed = Units::pointsFrom(bleed->value(), unit);
    setup.gridSpacing = Units::pointsFrom(grid->value(), unit);
    setup.baselineSpacing = Units::pointsFrom(baseline->value(), unit);
    setup.baselineStart = Units::pointsFrom(baselineStart->value(), unit);

    undo->begin();
    publication->setSetup(setup);
    undo->commit(QStringLiteral("Layout Guides"));
    undo->breakMerge();
    return true;
}

// ------------------------------------------------------------ page manager

bool pageManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pageManagerDialog"));
    dialog.setWindowTitle(QStringLiteral("Page Manager"));
    auto *form = new QFormLayout(&dialog);

    auto *action = new QComboBox(&dialog);
    action->setObjectName(QStringLiteral("pageManagerAction"));
    action->addItem(QStringLiteral("Insert pages"), QStringLiteral("insert"));
    action->addItem(QStringLiteral("Delete pages"), QStringLiteral("delete"));

    auto *count = new QSpinBox(&dialog);
    count->setObjectName(QStringLiteral("pageManagerCount"));
    count->setRange(1, 999);
    count->setValue(2);

    auto *at = new QSpinBox(&dialog);
    at->setObjectName(QStringLiteral("pageManagerAt"));
    at->setRange(1, qMax(1, publication->pageCount()));
    at->setValue(publication->currentPageIndex() + 1);

    form->addRow(QStringLiteral("Do"), action);
    form->addRow(QStringLiteral("How many"), count);
    form->addRow(QStringLiteral("Starting at page"), at);
    form->addRow(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    const bool insert = action->currentData().toString() == QLatin1String("insert");
    undo->begin();
    if (insert) {
        publication->addPages(count->value(), at->value() - 1);
    } else {
        QVector<int> indices;
        for (int i = 0; i < count->value(); ++i)
            indices.append(at->value() - 1 + i);
        publication->removePages(indices);
    }
    undo->commit(insert ? QStringLiteral("Insert Pages") : QStringLiteral("Delete Pages"));
    undo->breakMerge();
    return true;
}

// --------------------------------------------------------- page properties

bool pageProperties(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;
    const int index = publication->currentPageIndex();
    if (index < 0 || index >= publication->pageCount())
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pagePropertiesDialog"));
    dialog.setWindowTitle(QStringLiteral("Page Properties"));
    auto *form = new QFormLayout(&dialog);

    auto *name = new QLineEdit(publication->page(index).title, &dialog);
    name->setObjectName(QStringLiteral("pagePropertiesName"));
    name->selectAll();

    // Which page is being named, because the panel's strip is behind a modal
    // window by the time the user is reading this.
    form->addRow(QStringLiteral("Page"),
                 new QLabel(publication->pageNumberText(index), &dialog));
    form->addRow(QStringLiteral("Page name"), name);
    form->addRow(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    // An emptied field is a cancelled rename rather than a page with no name:
    // every page has one from the moment it is added, the Pages panel's tooltip
    // is it, and a blank there would read as a bug.
    const QString title = name->text().trimmed();
    if (title.isEmpty() || title == publication->page(index).title)
        return false;

    undo->begin();
    publication->setPageTitle(index, title);
    undo->commit(QStringLiteral("Rename Page"));
    undo->breakMerge();
    return true;
}

// ----------------------------------------------------- page number format

bool pageNumberFormat(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;
    const int index = publication->currentPageIndex();

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("pageNumberFormatDialog"));
    dialog.setWindowTitle(QStringLiteral("Page Number Format"));
    auto *layout = new QVBoxLayout(&dialog);

    const int sectionStart = publication->sectionStartOfPage(index);
    Doc::Section section = publication->page(sectionStart).section;
    const bool first = index == 0;

    auto *explain = new QLabel(&dialog);
    explain->setWordWrap(true);
    explain->setText(
        first ? QStringLiteral("Page 1 starts the publication's first section.")
              : QStringLiteral("Page %1 is in the section that starts on page %2.")
                    .arg(index + 1)
                    .arg(sectionStart + 1));
    layout->addWidget(explain);

    auto *form = new QFormLayout();
    auto *startsHere = new QCheckBox(QStringLiteral("Start a new section on this page"),
                                    &dialog);
    startsHere->setObjectName(QStringLiteral("numberingStartsHere"));
    startsHere->setChecked(first || publication->page(index).section.start);
    startsHere->setEnabled(!first);

    auto *name = new QLineEdit(section.name, &dialog);
    auto *continues = new QCheckBox(
        first ? QStringLiteral("Continue from the previous chapter")
              : QStringLiteral("Continue from the previous section"),
        &dialog);
    continues->setObjectName(QStringLiteral("numberingContinues"));
    continues->setChecked(section.continueNumbering);

    auto *startNumber = new QSpinBox(&dialog);
    startNumber->setObjectName(QStringLiteral("numberingStartNumber"));
    startNumber->setRange(1, 99999);
    startNumber->setValue(section.startNumber);
    startNumber->setEnabled(!section.continueNumbering);
    QObject::connect(continues, &QCheckBox::toggled, startNumber,
                     [startNumber](bool on) { startNumber->setEnabled(!on); });

    auto *style = new QComboBox(&dialog);
    style->setObjectName(QStringLiteral("numberingStyle"));
    for (Doc::NumberStyle s :
         {Doc::NumberStyle::Arabic, Doc::NumberStyle::RomanUpper,
          Doc::NumberStyle::RomanLower, Doc::NumberStyle::AlphaUpper,
          Doc::NumberStyle::AlphaLower})
        style->addItem(Doc::numberStyleName(s), int(s));
    style->setCurrentIndex(style->findData(int(section.style)));

    auto *prefix = new QLineEdit(section.prefix, &dialog);
    prefix->setObjectName(QStringLiteral("numberingPrefix"));
    prefix->setPlaceholderText(QStringLiteral("none"));

    form->addRow(QString(), startsHere);
    form->addRow(QStringLiteral("Section name"), name);
    form->addRow(QString(), continues);
    form->addRow(QStringLiteral("First page number"), startNumber);
    form->addRow(QStringLiteral("Style"), style);
    form->addRow(QStringLiteral("Prefix"), prefix);
    layout->addLayout(form);
    layout->addWidget(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    Doc::Section edited;
    edited.start = first || startsHere->isChecked();
    edited.name = name->text();
    edited.continueNumbering = continues->isChecked();
    edited.startNumber = startNumber->value();
    edited.style = Doc::NumberStyle(style->currentData().toInt());
    edited.prefix = prefix->text();

    undo->begin();
    if (startsHere->isChecked() || first) {
        publication->setPageSection(index, edited);
    } else {
        // Not starting a section here: the settings belong to the section this
        // page is already in, and this page stops starting one.
        publication->setPageSection(sectionStart, edited);
        Doc::Section none = publication->page(index).section;
        none.start = false;
        publication->setPageSection(index, none);
    }
    undo->commit(QStringLiteral("Page Number Format"));
    undo->breakMerge();
    return true;
}

// ---------------------------------------------------- headers and footers

bool headersAndFooters(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (!publication || !undo || publication->masters().isEmpty())
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("headersAndFootersDialog"));
    dialog.setWindowTitle(QStringLiteral("Headers and Footers"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *explain = new QLabel(
        QStringLiteral("A header and a footer go on a master page, so they repeat on every "
                       "page that uses it."),
        &dialog);
    explain->setWordWrap(true);
    layout->addWidget(explain);

    auto *form = new QFormLayout();
    auto *master = new QComboBox(&dialog);
    master->setObjectName(QStringLiteral("headerFooterMaster"));
    for (const Doc::Master &m : publication->masters())
        master->addItem(m.name, m.id);
    const Doc::Master *current =
        publication->masterForPage(publication->currentPageIndex());
    if (current)
        master->setCurrentIndex(master->findData(current->id));

    auto *header = new QLineEdit(&dialog);
    header->setObjectName(QStringLiteral("headerText"));
    header->setPlaceholderText(QStringLiteral("leave empty for no header"));
    auto *footer = new QLineEdit(&dialog);
    footer->setObjectName(QStringLiteral("footerText"));
    footer->setPlaceholderText(QStringLiteral("leave empty for no footer"));
    auto *number = new QCheckBox(QStringLiteral("Page number in the footer"), &dialog);
    number->setObjectName(QStringLiteral("footerPageNumber"));
    number->setChecked(true);

    form->addRow(QStringLiteral("Master page"), master);
    form->addRow(QStringLiteral("Header"), header);
    form->addRow(QStringLiteral("Footer"), footer);
    form->addRow(QString(), number);
    layout->addLayout(form);
    layout->addWidget(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;
    if (header->text().isEmpty() && footer->text().isEmpty() && !number->isChecked())
        return false;

    undo->begin();
    const QStringList made = publication->addHeaderFooter(
        master->currentData().toString(), header->text(), footer->text(),
        number->isChecked());
    undo->commit(QStringLiteral("Headers and Footers"));
    undo->breakMerge();
    return !made.isEmpty();
}

// ------------------------------ Move Repeated Objects to Master Page (§L)

bool moveRepeatedObjectsToMaster(QWidget *parent, Doc::Publication *publication,
                                 Doc::UndoStack *undo)
{
    if (!publication || !undo)
        return false;

    const QVector<Doc::Publication::Repeated> repeats = publication->repeatedObjects(2);
    if (repeats.isEmpty()) {
        QMessageBox::information(
            parent, QStringLiteral("just a... PAGEdesigner"),
            QStringLiteral("Nothing on these pages repeats in the same place on two or more "
                           "of them, so there is nothing to promote to a master."));
        return false;
    }

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("moveRepeatedDialog"));
    dialog.setWindowTitle(QStringLiteral("Move Repeated Objects to Master Page"));
    auto *layout = new QVBoxLayout(&dialog);

    auto *explain = new QLabel(
        QStringLiteral("These objects appear in the same place on more than one page. "
                       "Promoting one moves it onto the master, so there is one of it "
                       "instead of several."),
        &dialog);
    explain->setWordWrap(true);
    layout->addWidget(explain);

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("repeatedObjects"));
    for (const Doc::Publication::Repeated &r : repeats) {
        QStringList pages;
        for (int page : r.pages)
            pages.append(QString::number(page + 1));
        const QString what = r.object.name.isEmpty()
            ? (r.object.text.isEmpty() ? Doc::typeName(r.object.type)
                                       : QStringLiteral("%1 “%2”")
                                             .arg(Doc::typeName(r.object.type),
                                                  r.object.text.left(24)))
            : r.object.name;
        auto *item = new QListWidgetItem(
            QStringLiteral("%1 — on pages %2").arg(what, pages.join(QStringLiteral(", "))),
            list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
    }
    layout->addWidget(list, 1);

    auto *form = new QFormLayout();
    auto *master = new QComboBox(&dialog);
    master->setObjectName(QStringLiteral("repeatedMaster"));
    for (const Doc::Master &m : publication->masters())
        master->addItem(m.name, m.id);
    master->addItem(QStringLiteral("A new master page"), QString());
    const Doc::Master *current =
        publication->masterForPage(publication->currentPageIndex());
    if (current)
        master->setCurrentIndex(master->findData(current->id));
    form->addRow(QStringLiteral("Move them to"), master);
    layout->addLayout(form);
    layout->addWidget(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    QVector<Doc::Publication::Repeated> chosen;
    for (int i = 0; i < list->count() && i < repeats.size(); ++i) {
        if (list->item(i)->checkState() == Qt::Checked)
            chosen.append(repeats.at(i));
    }
    if (chosen.isEmpty())
        return false;

    undo->begin();
    QString target = master->currentData().toString();
    if (target.isEmpty())
        target = publication->addMaster();
    const int moved = publication->promoteToMaster(chosen, target);
    undo->commit(QStringLiteral("Move Repeated Objects to Master Page"));
    undo->breakMerge();
    return moved > 0;
}

// ------------------------------------------------------- replicate (§14.31)

bool replicate(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QStringList &selection)
{
    if (!publication || !undo || selection.isEmpty())
        return false;
    const Units::Unit unit = publication->unit();
    const QRectF bounds = publication->boundsOf(selection);

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("replicateDialog"));
    dialog.setWindowTitle(QStringLiteral("Replicate"));
    auto *form = new QFormLayout(&dialog);

    auto *across = new QSpinBox(&dialog);
    across->setObjectName(QStringLiteral("replicateAcross"));
    across->setRange(1, 200);
    across->setValue(3);
    auto *down = new QSpinBox(&dialog);
    down->setObjectName(QStringLiteral("replicateDown"));
    down->setRange(1, 200);
    down->setValue(1);

    auto *mode = new QComboBox(&dialog);
    mode->setObjectName(QStringLiteral("replicateMode"));
    mode->addItem(QStringLiteral("Step between copies"), false);
    mode->addItem(QStringLiteral("Gap between copies"), true);

    // The step starts at the object's own size, so the default replication is
    // a row of copies touching each other rather than a stack in one place.
    auto *stepX = new QDoubleSpinBox(&dialog);
    stepX->setObjectName(QStringLiteral("replicateStepX"));
    stepX->setDecimals(Units::decimals(unit));
    stepX->setRange(-100000, 100000);
    stepX->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
    stepX->setValue(Units::fromPoints(bounds.width(), unit));
    auto *stepY = new QDoubleSpinBox(&dialog);
    stepY->setObjectName(QStringLiteral("replicateStepY"));
    stepY->setDecimals(Units::decimals(unit));
    stepY->setRange(-100000, 100000);
    stepY->setSuffix(QStringLiteral(" ") + Units::suffix(unit));
    stepY->setValue(Units::fromPoints(bounds.height(), unit));

    auto *stagger = new QCheckBox(QStringLiteral("Stagger alternate rows"), &dialog);
    stagger->setObjectName(QStringLiteral("replicateStagger"));

    auto *count = new QLabel(&dialog);
    count->setObjectName(QStringLiteral("replicateCount"));
    const auto describe = [&] {
        const int total = across->value() * down->value();
        count->setText(QStringLiteral("%1 copies in all, the original included.").arg(total));
    };
    describe();
    QObject::connect(across, &QSpinBox::valueChanged, &dialog, describe);
    QObject::connect(down, &QSpinBox::valueChanged, &dialog, describe);
    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog, [&](int index) {
        // Switching between a step and a gap keeps the copies where they are:
        // the gap is the step less the object's own size.
        const double offset = index == 1 ? -1.0 : 1.0;
        stepX->setValue(stepX->value() + offset * Units::fromPoints(bounds.width(), unit));
        stepY->setValue(stepY->value() + offset * Units::fromPoints(bounds.height(), unit));
    });

    form->addRow(QStringLiteral("Across"), across);
    form->addRow(QStringLiteral("Down"), down);
    form->addRow(QStringLiteral("Measure"), mode);
    form->addRow(QStringLiteral("Horizontally"), stepX);
    form->addRow(QStringLiteral("Vertically"), stepY);
    form->addRow(QString(), stagger);
    form->addRow(count);
    form->addRow(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    Doc::Publication::Replication setup;
    setup.across = across->value();
    setup.down = down->value();
    setup.offsetX = Units::pointsFrom(stepX->value(), unit);
    setup.offsetY = Units::pointsFrom(stepY->value(), unit);
    setup.useGap = mode->currentData().toBool();
    setup.stagger = stagger->isChecked();
    if (setup.across * setup.down <= 1)
        return false;

    undo->begin();
    const QStringList made = publication->replicateObjects(selection, setup);
    undo->commit(QStringLiteral("Replicate"));
    undo->breakMerge();
    return !made.isEmpty();
}

// -------------------------------------------------- rotate and shear (§14.32)

bool rotateAndShear(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                    const QStringList &selection)
{
    if (!publication || !undo || selection.isEmpty())
        return false;
    const Doc::PageObject *first = publication->object(selection.first());
    if (!first)
        return false;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("rotateAndShearDialog"));
    dialog.setWindowTitle(QStringLiteral("Rotate and Shear"));
    auto *form = new QFormLayout(&dialog);

    auto *angle = new QDoubleSpinBox(&dialog);
    angle->setObjectName(QStringLiteral("rotateAngle"));
    angle->setRange(-360, 360);
    angle->setDecimals(1);
    angle->setSuffix(QStringLiteral("°"));
    angle->setValue(first->rotation);

    auto *centre = new QComboBox(&dialog);
    centre->setObjectName(QStringLiteral("rotateCentre"));
    for (const QString &name :
         {QStringLiteral("Centre"), QStringLiteral("Top Left"), QStringLiteral("Top"),
          QStringLiteral("Top Right"), QStringLiteral("Left"), QStringLiteral("Right"),
          QStringLiteral("Bottom Left"), QStringLiteral("Bottom"),
          QStringLiteral("Bottom Right")})
        centre->addItem(name);

    auto *shearX = new QDoubleSpinBox(&dialog);
    shearX->setObjectName(QStringLiteral("shearX"));
    shearX->setRange(-89, 89);
    shearX->setDecimals(1);
    shearX->setSuffix(QStringLiteral("°"));
    shearX->setValue(first->shearX);
    auto *shearY = new QDoubleSpinBox(&dialog);
    shearY->setObjectName(QStringLiteral("shearY"));
    shearY->setRange(-89, 89);
    shearY->setDecimals(1);
    shearY->setSuffix(QStringLiteral("°"));
    shearY->setValue(first->shearY);

    form->addRow(QStringLiteral("Rotation"), angle);
    form->addRow(QStringLiteral("About"), centre);
    form->addRow(QStringLiteral("Shear X"), shearX);
    form->addRow(QStringLiteral("Shear Y"), shearY);
    form->addRow(okCancel(&dialog));

    if (dialog.exec() != QDialog::Accepted)
        return false;

    // The dialog's angle is where the object should end up, and rotateObjects
    // turns by a difference — so the difference is what it is asked for.
    const double by = angle->value() - first->rotation;
    const QRectF bounds = publication->boundsOf(selection);
    const double x[3] = {bounds.left(), bounds.center().x(), bounds.right()};
    const double y[3] = {bounds.top(), bounds.center().y(), bounds.bottom()};
    static const int kColumn[9] = {1, 0, 1, 2, 0, 2, 0, 1, 2};
    static const int kRow[9] = {1, 0, 0, 0, 1, 1, 2, 2, 2};
    const int which = qBound(0, centre->currentIndex(), 8);
    const QPointF pivot(x[kColumn[which]], y[kRow[which]]);

    undo->begin();
    publication->rotateObjects(selection, by, pivot, true);
    publication->shearObjects(selection, shearX->value(), shearY->value());
    undo->commit(QStringLiteral("Rotate and Shear"));
    undo->breakMerge();
    return true;
}

// ---------------------------------------------------------------- hyperlinks

bool hyperlink(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
               const QStringList &selection)
{
    if (!publication || !undo || selection.isEmpty())
        return false;

    // The first of the selection is what the fields show; Apply writes them
    // to all of it, which is what makes "link these four buttons to page 2"
    // one operation.
    const Doc::PageObject *first = publication->object(selection.first());
    const QString existing = first ? first->link : QString();

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("hyperlinkDialog"));
    dialog.setWindowTitle(QStringLiteral("Hyperlink"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *kind = new QComboBox(&dialog);
    kind->setObjectName(QStringLiteral("linkKind"));
    static const Doc::LinkKind kKinds[] = {
        Doc::LinkKind::Page,  Doc::LinkKind::Anchor, Doc::LinkKind::Internet,
        Doc::LinkKind::Email, Doc::LinkKind::File,   Doc::LinkKind::PdfAction,
    };
    for (Doc::LinkKind one : kKinds)
        kind->addItem(Doc::linkKindLabel(one), int(one));
    form->addRow(QStringLiteral("Target Kind"), kind);

    // §9.32's Target is a `combo`: a drop-down of the targets of that kind in
    // the publication, and editable for the kinds whose target is typed.
    auto *target = new QComboBox(&dialog);
    target->setObjectName(QStringLiteral("linkTarget"));

    // A file's target is a path, and a path is the one typed target a machine
    // can answer better than a person — so the File kind gets a picker beside
    // the field. It fills the field in; it does not embed the file. The Python
    // app's Add a File… reads the bytes and stores them as a base64 `data:`
    // asset, which is the WEBcreator inheritance JAN-249 excluded; a PDF link
    // carries a path, so a path is what this writes.
    auto *browse = new QPushButton(QStringLiteral("Browse…"), &dialog);
    browse->setObjectName(QStringLiteral("linkBrowse"));
    browse->setAutoDefault(false);
    auto *targetRow = new QWidget(&dialog);
    auto *targetLayout = new QHBoxLayout(targetRow);
    targetLayout->setContentsMargins(0, 0, 0, 0);
    targetLayout->addWidget(target, 1);
    targetLayout->addWidget(browse);
    form->addRow(QStringLiteral("Target"), targetRow);

    auto *tooltip = new QLineEdit(&dialog);
    tooltip->setObjectName(QStringLiteral("linkTooltip"));
    tooltip->setText(first ? first->linkTooltip : QString());
    form->addRow(QStringLiteral("Tooltip"), tooltip);

    auto *openIn = new QComboBox(&dialog);
    openIn->setObjectName(QStringLiteral("linkOpenIn"));
    openIn->addItem(QStringLiteral("Same Window"), false);
    openIn->addItem(QStringLiteral("New Window"), true);
    openIn->setCurrentIndex(first && first->linkNewWindow ? 1 : 0);
    form->addRow(QStringLiteral("Open In"), openIn);

    auto *note = new QLabel(&dialog);
    note->setObjectName(QStringLiteral("linkNote"));
    note->setWordWrap(true);
    layout->addWidget(note);

    const QVector<Doc::Publication::ObjectSite> anchors = publication->anchorTargets();

    const auto fill = [&](Doc::LinkKind which, const QString &value) {
        target->clear();
        switch (which) {
        case Doc::LinkKind::Page:
            target->setEditable(false);
            for (int page = 0; page < publication->pageCount(); ++page) {
                const Doc::Page &one = publication->page(page);
                const QString label =
                    one.title.isEmpty()
                        ? QStringLiteral("Page %1").arg(publication->pageNumberText(page))
                        : QStringLiteral("Page %1 — %2")
                              .arg(publication->pageNumberText(page), one.title);
                target->addItem(label, QString::number(page + 1));
            }
            note->setText(QStringLiteral("A link to a page in this publication. It becomes a "
                                         "PDF destination when the publication is published."));
            break;
        case Doc::LinkKind::Anchor:
            target->setEditable(false);
            for (const Doc::Publication::ObjectSite &site : anchors)
                target->addItem(QStringLiteral("%1 — %2").arg(site.name, site.where),
                                site.objectId);
            note->setText(anchors.isEmpty()
                              ? QStringLiteral("There are no named objects to anchor to yet. "
                                               "Name an object in the Transform panel and it "
                                               "becomes a target.")
                              : QStringLiteral("A link to a named object, wherever it moves "
                                               "to. It is published as a link to the page it "
                                               "is on."));
            break;
        case Doc::LinkKind::PdfAction:
            target->setEditable(false);
            for (const QString &token : Doc::pdfActionTokens())
                target->addItem(Doc::pdfActionLabel(token), token);
            note->setText(QStringLiteral("One of PDF's own named actions, which every reader "
                                         "implements."));
            break;
        case Doc::LinkKind::Internet:
            target->setEditable(true);
            target->setCurrentText(value);
            note->setText(QStringLiteral("An address typed without a scheme is taken as "
                                         "https. PDF has no “new window” for a web link, so "
                                         "Open In is remembered and the reader decides."));
            break;
        case Doc::LinkKind::Email:
            target->setEditable(true);
            target->setCurrentText(value);
            note->setText(QStringLiteral("An email address. It is published as a mailto: "
                                         "link."));
            break;
        case Doc::LinkKind::File:
            target->setEditable(true);
            target->setCurrentText(value);
            note->setText(QStringLiteral("A file on the machine the publication is read on — "
                                         "Browse… fills in its path, which is what is "
                                         "linked; the file itself is not copied into the "
                                         "publication. This is the one kind PDF lets Open In "
                                         "travel with."));
            break;
        case Doc::LinkKind::None:
            break;
        }
        // Open In is §9.32's "Internet Page only" control, plus the one kind
        // the format can actually carry it on.
        openIn->setEnabled(which == Doc::LinkKind::Internet || which == Doc::LinkKind::File);
        browse->setVisible(which == Doc::LinkKind::File);
    };

    QObject::connect(browse, &QPushButton::clicked, &dialog, [&dialog, target] {
        // The folder to start in: whatever is already typed, so a near-miss is
        // corrected where it stands, and otherwise the folder the application
        // last opened from. `lastDirectory` is read and not written — it is
        // the publication's folder, and choosing a document to link to is not
        // the application changing where its own files live.
        const QString typed = target->currentText().trimmed();
        const QString where =
            typed.isEmpty() ? QSettings()
                                  .value(QStringLiteral("lastDirectory"),
                                         QStandardPaths::writableLocation(
                                             QStandardPaths::DocumentsLocation))
                                  .toString()
                            : typed;
        // Python's fifteen suffixes (`pagecreator.py:14419`), which is the set
        // a person arriving from that application will expect to see offered.
        const QString path = QFileDialog::getOpenFileName(
            &dialog, QStringLiteral("Choose a document to link to"), where,
            QStringLiteral("Documents (*.pdf *.doc *.docx *.odt *.xls *.xlsx *.ods *.ppt "
                           "*.pptx *.zip *.txt *.mp3 *.mp4 *.jpg *.png);;All files (*)"));
        if (!path.isEmpty())
            target->setCurrentText(path);
    });

    const Doc::LinkKind existingKind = Doc::linkKind(existing);
    const Doc::LinkKind startKind =
        existingKind == Doc::LinkKind::None ? Doc::LinkKind::Page : existingKind;
    kind->setCurrentIndex(qMax(0, kind->findData(int(startKind))));
    fill(startKind, Doc::linkTarget(existing));
    if (existingKind != Doc::LinkKind::None) {
        const int at = target->findData(Doc::linkTarget(existing));
        if (at >= 0)
            target->setCurrentIndex(at);
    }
    QObject::connect(kind, &QComboBox::currentIndexChanged, &dialog, [&](int index) {
        fill(Doc::LinkKind(kind->itemData(index).toInt()), QString());
    });

    auto *buttons = new QDialogButtonBox(&dialog);
    QPushButton *apply =
        buttons->addButton(QStringLiteral("Apply"), QDialogButtonBox::AcceptRole);
    QPushButton *remove =
        buttons->addButton(QStringLiteral("Remove Hyperlink"), QDialogButtonBox::DestructiveRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    apply->setDefault(true);
    remove->setEnabled(existingKind != Doc::LinkKind::None);
    bool removing = false;
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&dialog, &removing] {
        removing = true;
        dialog.accept();
    });
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return false;

    QString link;
    if (!removing) {
        const Doc::LinkKind chosen = Doc::LinkKind(kind->currentData().toInt());
        const QVariant data = target->currentData();
        const QString value = data.isValid() && !target->isEditable() ? data.toString()
                                                                      : target->currentText();
        link = Doc::makeLink(chosen, value);
        if (link.isEmpty())
            return false;
    }

    undo->begin();
    int changed = 0;
    for (const QString &id : selection)
        if (publication->setHyperlink(id, link, tooltip->text().trimmed(),
                                      openIn->currentData().toBool()))
            ++changed;
    if (changed == 0) {
        undo->abandon();
        return false;
    }
    undo->commit(removing ? QStringLiteral("Remove Hyperlink") : QStringLiteral("Hyperlink"));
    undo->breakMerge();
    return true;
}

QString hyperlinkManager(QWidget *parent, Doc::Publication *publication, Doc::UndoStack *undo,
                         int *page)
{
    if (page)
        *page = -1;
    if (!publication || !undo)
        return {};

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("hyperlinkManagerDialog"));
    dialog.setWindowTitle(QStringLiteral("Hyperlink Manager"));
    dialog.resize(560, 400);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(
        QStringLiteral("Every hyperlink in this publication, in page order."), &dialog));

    auto *list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("hyperlinkList"));
    layout->addWidget(list, 1);

    auto *buttons = new QDialogButtonBox(&dialog);
    QPushButton *goTo = buttons->addButton(QStringLiteral("Go To"), QDialogButtonBox::AcceptRole);
    QPushButton *edit = buttons->addButton(QStringLiteral("Edit…"), QDialogButtonBox::ActionRole);
    QPushButton *remove =
        buttons->addButton(QStringLiteral("Remove"), QDialogButtonBox::DestructiveRole);
    buttons->addButton(QDialogButtonBox::Close);
    layout->addWidget(buttons);

    // The names of the objects an anchor link could be pointing at, so the
    // list can say "Anchor “Contact box”" rather than an object id.
    QHash<QString, QString> anchorNames;
    for (const Doc::Publication::ObjectSite &site : publication->anchorTargets())
        anchorNames.insert(site.objectId, site.name);

    const auto rebuild = [&] {
        const QString wasOn = list->currentItem()
            ? list->currentItem()->data(Qt::UserRole).toString()
            : QString();
        list->clear();
        for (const Doc::Publication::LinkSite &site : publication->hyperlinks()) {
            const QString what = site.name.isEmpty()
                ? QStringLiteral("An object on %1").arg(site.where.toLower())
                : QStringLiteral("%1 (%2)").arg(site.name, site.where);
            auto *item = new QListWidgetItem(
                QStringLiteral("%1  →  %2")
                    .arg(what, Doc::linkDescription(site.link,
                                                    anchorNames.value(
                                                        Doc::linkTarget(site.link)))),
                list);
            item->setData(Qt::UserRole, site.objectId);
            item->setData(Qt::UserRole + 1, site.page);
            if (!site.tooltip.isEmpty())
                item->setToolTip(site.tooltip);
            if (site.objectId == wasOn)
                list->setCurrentItem(item);
        }
        if (!list->currentItem() && list->count() > 0)
            list->setCurrentRow(0);
        const bool any = list->count() > 0;
        goTo->setEnabled(any);
        edit->setEnabled(any);
        remove->setEnabled(any);
        if (!any)
            list->addItem(QStringLiteral("No object in this publication has a hyperlink."));
    };
    rebuild();

    QObject::connect(edit, &QPushButton::clicked, &dialog, [&] {
        QListWidgetItem *item = list->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        if (id.isEmpty())
            return;
        hyperlink(&dialog, publication, undo, {id});
        rebuild();
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        QListWidgetItem *item = list->currentItem();
        if (!item)
            return;
        const QString id = item->data(Qt::UserRole).toString();
        if (id.isEmpty())
            return;
        undo->begin();
        if (publication->removeHyperlink(id)) {
            undo->commit(QStringLiteral("Remove Hyperlink"));
            undo->breakMerge();
        } else {
            undo->abandon();
        }
        rebuild();
    });
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted || !list->currentItem())
        return {};
    if (page)
        *page = list->currentItem()->data(Qt::UserRole + 1).toInt();
    return list->currentItem()->data(Qt::UserRole).toString();
}

} // namespace Dialogs

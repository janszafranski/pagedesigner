#include "OutputDialogs.h"

#include "../doc/Publication.h"
#include "../doc/Units.h"
#include "../out/Pdf.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPrinterInfo>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace OutputDialogs {
namespace {

/** A note under a control, in the muted type the rest of the application
 *  uses for one. */
QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setStyleSheet(QStringLiteral("color: palette(placeholder-text)"));
    return label;
}

QDialogButtonBox *buttons(QDialog *dialog, const QString &acceptText)
{
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     dialog);
    box->button(QDialogButtonBox::Ok)->setText(acceptText);
    box->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("accept"));
    QObject::connect(box, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(box, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return box;
}

/** The page-range controls, which §14.22 and §14.23 share exactly. */
struct RangeControls
{
    QComboBox *range = nullptr;
    QLineEdit *list = nullptr;
    QCheckBox *odd = nullptr;
    QCheckBox *even = nullptr;
    QCheckBox *reverse = nullptr;

    void readInto(Out::Job *job) const
    {
        job->range = Out::PageRange(range->currentData().toInt());
        job->pageList = list->text();
        job->oddPagesOnly = odd->isChecked();
        job->evenPagesOnly = even->isChecked();
        job->reverseOrder = reverse->isChecked();
    }
};

RangeControls addRangeControls(QFormLayout *form, QWidget *parent, const Out::Job &job,
                               bool hasSelection)
{
    RangeControls controls;
    controls.range = new QComboBox(parent);
    controls.range->setObjectName(QStringLiteral("range"));
    controls.range->addItem(QStringLiteral("All pages"), int(Out::PageRange::All));
    controls.range->addItem(QStringLiteral("Current page"), int(Out::PageRange::Current));
    if (hasSelection)
        controls.range->addItem(QStringLiteral("Pages holding the selection"),
                                int(Out::PageRange::Selection));
    controls.range->addItem(QStringLiteral("Pages…"), int(Out::PageRange::Custom));
    for (int i = 0; i < controls.range->count(); ++i)
        if (controls.range->itemData(i).toInt() == int(job.range))
            controls.range->setCurrentIndex(i);
    form->addRow(QStringLiteral("Print"), controls.range);

    controls.list = new QLineEdit(job.pageList, parent);
    controls.list->setObjectName(QStringLiteral("pageList"));
    controls.list->setPlaceholderText(QStringLiteral("1-4, 7, 11-"));
    form->addRow(QStringLiteral("Pages"), controls.list);

    controls.odd = new QCheckBox(QStringLiteral("Odd-numbered pages only"), parent);
    controls.odd->setObjectName(QStringLiteral("oddOnly"));
    controls.odd->setChecked(job.oddPagesOnly);
    controls.even = new QCheckBox(QStringLiteral("Even-numbered pages only"), parent);
    controls.even->setObjectName(QStringLiteral("evenOnly"));
    controls.even->setChecked(job.evenPagesOnly);
    controls.reverse = new QCheckBox(QStringLiteral("Reverse order"), parent);
    controls.reverse->setObjectName(QStringLiteral("reverseOrder"));
    controls.reverse->setChecked(job.reverseOrder);
    form->addRow(QString(), controls.odd);
    form->addRow(QString(), controls.even);
    form->addRow(QString(), controls.reverse);

    // Odd and even are a pair of exclusive states expressed as two boxes,
    // because "neither" is the usual answer and a three-way drop-down for it
    // reads worse than two boxes that cannot both be on.
    QObject::connect(controls.odd, &QCheckBox::toggled, parent, [controls](bool on) {
        if (on)
            controls.even->setChecked(false);
    });
    QObject::connect(controls.even, &QCheckBox::toggled, parent, [controls](bool on) {
        if (on)
            controls.odd->setChecked(false);
    });

    const auto updateList = [controls] {
        controls.list->setEnabled(controls.range->currentData().toInt()
                                  == int(Out::PageRange::Custom));
    };
    QObject::connect(controls.range, &QComboBox::currentIndexChanged, parent,
                     [updateList] { updateList(); });
    updateList();
    return controls;
}

/** The marks controls, which §14.22, §14.23's prepress page and §14.27's
 *  Page Marks toolbar all show. */
struct MarkControls
{
    QCheckBox *crop = nullptr;
    QCheckBox *registration = nullptr;
    QCheckBox *colourBars = nullptr;
    QCheckBox *pageInformation = nullptr;
    QCheckBox *bleedMarks = nullptr;
    QCheckBox *printBleed = nullptr;

    void readInto(Out::Job *job) const
    {
        job->marks.crop = crop->isChecked();
        job->marks.registration = registration->isChecked();
        job->marks.colourBars = colourBars->isChecked();
        job->marks.pageInformation = pageInformation->isChecked();
        job->marks.bleedMarks = bleedMarks->isChecked();
        job->printBleed = printBleed->isChecked();
    }
};

MarkControls addMarkControls(QFormLayout *form, QWidget *parent, const Out::Job &job)
{
    const auto box = [parent](const QString &text, const QString &name, bool on) {
        auto *check = new QCheckBox(text, parent);
        check->setObjectName(name);
        check->setChecked(on);
        return check;
    };
    MarkControls controls;
    controls.crop = box(QStringLiteral("Crop marks"), QStringLiteral("markCrop"),
                        job.marks.crop);
    controls.registration = box(QStringLiteral("Registration targets"),
                                QStringLiteral("markRegistration"), job.marks.registration);
    controls.colourBars = box(QStringLiteral("Colour bars"), QStringLiteral("markColourBars"),
                              job.marks.colourBars);
    controls.pageInformation = box(QStringLiteral("Page information"),
                                   QStringLiteral("markPageInformation"),
                                   job.marks.pageInformation);
    controls.bleedMarks = box(QStringLiteral("Bleed marks"), QStringLiteral("markBleed"),
                              job.marks.bleedMarks);
    controls.printBleed = box(QStringLiteral("Print the bleed area"),
                              QStringLiteral("printBleed"), job.printBleed);
    form->addRow(QStringLiteral("Marks"), controls.crop);
    form->addRow(QString(), controls.registration);
    form->addRow(QString(), controls.colourBars);
    form->addRow(QString(), controls.pageInformation);
    form->addRow(QString(), controls.bleedMarks);
    form->addRow(QStringLiteral("Bleed"), controls.printBleed);
    return controls;
}

/** The separations controls. */
struct ColourControls
{
    QComboBox *output = nullptr;
    QListWidget *plates = nullptr;
    QCheckBox *spotsToProcess = nullptr;
    QCheckBox *overprintBlack = nullptr;
    QCheckBox *negative = nullptr;
    QCheckBox *mirror = nullptr;

    void readInto(Out::Job *job) const
    {
        job->colour = Out::ColourOutput(output->currentData().toInt());
        job->spotsToProcess = spotsToProcess->isChecked();
        job->overprintBlack = overprintBlack->isChecked();
        job->negative = negative->isChecked();
        job->mirror = mirror->isChecked();
        job->plates.clear();
        for (int i = 0; i < plates->count(); ++i)
            if (plates->item(i)->checkState() == Qt::Checked)
                job->plates << plates->item(i)->text();
    }
};

ColourControls addColourControls(QFormLayout *form, QWidget *parent,
                                 Doc::Publication *publication, const Out::Job &job)
{
    ColourControls controls;
    controls.output = new QComboBox(parent);
    controls.output->setObjectName(QStringLiteral("colourOutput"));
    for (int i = 0; i < 4; ++i)
        controls.output->addItem(Out::colourOutputName(Out::ColourOutput(i)), i);
    controls.output->setCurrentIndex(int(job.colour));
    form->addRow(QStringLiteral("Output"), controls.output);

    controls.plates = new QListWidget(parent);
    controls.plates->setObjectName(QStringLiteral("plates"));
    controls.plates->setMaximumHeight(96);
    // The plates the publication actually uses, which is what `Ink::platesFor`
    // answers — not the four process plates whether they are inked or not.
    for (const QString &plate : publication->plates()) {
        auto *item = new QListWidgetItem(plate, controls.plates);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(job.plates.isEmpty() || job.plates.contains(plate)
                                ? Qt::Checked
                                : Qt::Unchecked);
    }
    form->addRow(QStringLiteral("Plates"), controls.plates);

    const auto box = [parent](const QString &text, const QString &name, bool on) {
        auto *check = new QCheckBox(text, parent);
        check->setObjectName(name);
        check->setChecked(on);
        return check;
    };
    controls.spotsToProcess = box(QStringLiteral("Convert spot inks to process"),
                                  QStringLiteral("spotsToProcess"), job.spotsToProcess);
    controls.overprintBlack = box(QStringLiteral("Black overprints"),
                                  QStringLiteral("overprintBlack"), job.overprintBlack);
    controls.negative = box(QStringLiteral("Negative"), QStringLiteral("negative"),
                            job.negative);
    controls.mirror = box(QStringLiteral("Mirror (emulsion down)"),
                          QStringLiteral("mirror"), job.mirror);
    form->addRow(QString(), controls.spotsToProcess);
    form->addRow(QString(), controls.overprintBlack);
    form->addRow(QString(), controls.negative);
    form->addRow(QString(), controls.mirror);

    const auto updatePlates = [controls] {
        const bool separated =
            Out::isSeparated(Out::ColourOutput(controls.output->currentData().toInt()));
        controls.plates->setEnabled(separated);
    };
    QObject::connect(controls.output, &QComboBox::currentIndexChanged, parent,
                     [updatePlates] { updatePlates(); });
    updatePlates();
    return controls;
}

/** The imposition controls, which are §14.27's Imposition toolbar in a
 *  column — the same named setups, read through the same functions, so that
 *  the dialog and the preview cannot offer two different impositions. */
struct ImpositionControls
{
    QCheckBox *override = nullptr;
    QComboBox *setup = nullptr;
    QComboBox *sheet = nullptr;
    QSpinBox *across = nullptr;
    QSpinBox *down = nullptr;
    QDoubleSpinBox *gapX = nullptr;
    QDoubleSpinBox *gapY = nullptr;
    QSpinBox *skip = nullptr;
    QDoubleSpinBox *overlap = nullptr;
    QDoubleSpinBox *scale = nullptr;
    QCheckBox *fit = nullptr;

    Doc::Impose::Preset preset() const
    {
        const Doc::Impose::Preset *entry =
            Doc::Impose::printPreset(setup->currentData().toString());
        return entry ? *entry : Doc::Impose::Preset();
    }

    /** The sheet named, or the publication's own when none is. */
    QSizeF sheetSize(Doc::Publication *publication) const
    {
        const QSizeF chosen = sheet->currentData().toSizeF();
        return chosen.isEmpty() ? publication->setup().impositionSetup().sheetSize : chosen;
    }

    /** The setup the controls describe, for @a publication's page size. */
    Doc::Impose::Setup imposition(Doc::Publication *publication) const
    {
        Doc::Impose::Setup built = Doc::Impose::setupFor(
            preset(), publication->setup().size(), sheetSize(publication));
        built.across = across->value();
        built.down = down->value();
        built.gapX = Units::pointsFrom(gapX->value(), Units::Unit::Millimetres);
        built.gapY = Units::pointsFrom(gapY->value(), Units::Unit::Millimetres);
        built.skip = skip->value();
        built.overlap = Units::pointsFrom(overlap->value(), Units::Unit::Millimetres);
        return built;
    }

    void readInto(Out::Job *job, Doc::Publication *publication) const
    {
        job->overrideImposition = override->isChecked();
        job->imposition = override->isChecked() ? imposition(publication)
                                                : publication->setup().impositionSetup();
        job->scale = scale->value() / 100.0;
        job->fitToSheet = fit->isChecked();
    }
};

ImpositionControls addImpositionControls(QFormLayout *form, QWidget *parent,
                                         Doc::Publication *publication,
                                         const Out::Job &job)
{
    ImpositionControls controls;
    controls.override = new QCheckBox(QStringLiteral("Impose differently from the page "
                                                     "setup"),
                                      parent);
    controls.override->setObjectName(QStringLiteral("overrideImposition"));
    controls.override->setChecked(job.overrideImposition);
    form->addRow(QString(), controls.override);

    const Doc::Impose::Setup opening = job.overrideImposition
                                           ? job.imposition
                                           : publication->setup().impositionSetup();

    controls.setup = new QComboBox(parent);
    controls.setup->setObjectName(QStringLiteral("impositionSetup"));
    for (const Doc::Impose::Preset &preset : Doc::Impose::printPresets())
        controls.setup->addItem(preset.name, preset.id);
    controls.setup->setCurrentIndex(
        qMax(0, controls.setup->findData(Doc::Impose::presetIdFor(opening))));
    form->addRow(QStringLiteral("Layout"), controls.setup);

    controls.sheet = new QComboBox(parent);
    controls.sheet->setObjectName(QStringLiteral("impositionSheet"));
    controls.sheet->addItem(QStringLiteral("As the page setup has it"),
                            QVariant::fromValue(QSizeF()));
    for (const auto &choice : Doc::Impose::sheetChoices())
        controls.sheet->addItem(choice.first, QVariant::fromValue(choice.second));
    controls.sheet->setCurrentIndex(
        qMax(0, controls.sheet->findData(QVariant::fromValue(opening.sheetSize))));
    form->addRow(QStringLiteral("Sheet"), controls.sheet);

    const auto millimetres = [parent](const QString &name, double most, double value) {
        auto *box = new QDoubleSpinBox(parent);
        box->setObjectName(name);
        box->setRange(0, most);
        box->setDecimals(1);
        box->setSuffix(QStringLiteral(" mm"));
        box->setValue(Units::fromPoints(value, Units::Unit::Millimetres));
        return box;
    };

    controls.across = new QSpinBox(parent);
    controls.across->setObjectName(QStringLiteral("impositionAcross"));
    controls.across->setRange(1, 20);
    controls.across->setValue(qMax(1, opening.across));
    form->addRow(QStringLiteral("Across"), controls.across);

    controls.down = new QSpinBox(parent);
    controls.down->setObjectName(QStringLiteral("impositionDown"));
    controls.down->setRange(1, 20);
    controls.down->setValue(qMax(1, opening.down));
    form->addRow(QStringLiteral("Down"), controls.down);

    controls.gapX = millimetres(QStringLiteral("impositionGapX"), 100, opening.gapX);
    form->addRow(QStringLiteral("Gap between columns"), controls.gapX);
    controls.gapY = millimetres(QStringLiteral("impositionGapY"), 100, opening.gapY);
    form->addRow(QStringLiteral("Gap between rows"), controls.gapY);

    controls.skip = new QSpinBox(parent);
    controls.skip->setObjectName(QStringLiteral("impositionSkip"));
    controls.skip->setRange(0, 400);
    controls.skip->setValue(opening.skip);
    controls.skip->setToolTip(QStringLiteral("Leave this many regions of the first sheet "
                                             "empty — the label sheet already partly "
                                             "peeled off (`X5` p. 251)"));
    form->addRow(QStringLiteral("Skip regions"), controls.skip);

    controls.overlap = millimetres(QStringLiteral("tileOverlap"), 200, opening.overlap);
    form->addRow(QStringLiteral("Tile overlap"), controls.overlap);

    controls.scale = new QDoubleSpinBox(parent);
    controls.scale->setObjectName(QStringLiteral("scale"));
    controls.scale->setRange(5, 800);
    controls.scale->setSuffix(QStringLiteral(" %"));
    controls.scale->setValue(job.scale * 100.0);
    form->addRow(QStringLiteral("Scale"), controls.scale);

    controls.fit = new QCheckBox(QStringLiteral("Shrink to fit the paper"), parent);
    controls.fit->setObjectName(QStringLiteral("fitToSheet"));
    controls.fit->setChecked(job.fitToSheet);
    form->addRow(QString(), controls.fit);

    const auto update = [controls] {
        const Doc::Impose::Mode mode = controls.preset().mode;
        const bool on = controls.override->isChecked();
        const bool grid = mode == Doc::Impose::Mode::NUp
            || mode == Doc::Impose::Mode::StepRepeat;
        controls.setup->setEnabled(on);
        controls.sheet->setEnabled(on);
        for (QWidget *w : {static_cast<QWidget *>(controls.across),
                           static_cast<QWidget *>(controls.down),
                           static_cast<QWidget *>(controls.gapX),
                           static_cast<QWidget *>(controls.gapY),
                           static_cast<QWidget *>(controls.skip)})
            w->setEnabled(on && grid);
        controls.overlap->setEnabled(on && mode == Doc::Impose::Mode::Tiled);
        controls.scale->setEnabled(!controls.fit->isChecked());
    };
    // Choosing a setup, or the paper it is imposed onto, fills in the options
    // that setup works out for itself — the grid a card gangs up in, a label
    // sheet's gutter, a poster's overlap. Typed over afterwards, they stay.
    const auto showDefaults = [controls, publication] {
        if (!controls.override->isChecked())
            return;
        const Doc::Impose::Setup setup = Doc::Impose::setupFor(
            controls.preset(), publication->setup().size(), controls.sheetSize(publication));
        controls.across->setValue(qMax(1, setup.across));
        controls.down->setValue(qMax(1, setup.down));
        controls.gapX->setValue(Units::fromPoints(setup.gapX, Units::Unit::Millimetres));
        controls.gapY->setValue(Units::fromPoints(setup.gapY, Units::Unit::Millimetres));
        controls.overlap->setValue(
            Units::fromPoints(setup.overlap, Units::Unit::Millimetres));
        controls.skip->setValue(0);
    };
    QObject::connect(controls.override, &QCheckBox::toggled, parent, [update] { update(); });
    QObject::connect(controls.setup, &QComboBox::currentIndexChanged, parent,
                     [update, showDefaults] {
                         update();
                         showDefaults();
                     });
    QObject::connect(controls.sheet, &QComboBox::currentIndexChanged, parent,
                     [showDefaults] { showDefaults(); });
    QObject::connect(controls.fit, &QCheckBox::toggled, parent, [update] { update(); });
    update();
    return controls;
}

QString suggestedPath(Doc::Publication *publication, const QString &suffix)
{
    const QString base = publication->filePath().isEmpty()
                             ? publication->name()
                             : QFileInfo(publication->filePath()).completeBaseName();
    const QString folder = publication->filePath().isEmpty()
                               ? QDir::homePath()
                               : QFileInfo(publication->filePath()).absolutePath();
    return QDir(folder).filePath((base.isEmpty() ? QStringLiteral("Publication") : base)
                                 + QLatin1Char('.') + suffix);
}

} // namespace

// --------------------------------------------------------------- preflight

PreflightDialog::PreflightDialog(QWidget *parent, Doc::Publication *publication)
    : QDialog(parent), m_publication(publication)
{
    setObjectName(QStringLiteral("preflightDialog"));
    setWindowTitle(QStringLiteral("Preflight Check"));
    resize(640, 480);

    auto *layout = new QVBoxLayout(this);

    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(QStringLiteral("Check against:"), this));
    m_profile = new QComboBox(this);
    m_profile->setObjectName(QStringLiteral("preflightProfile"));
    for (const Out::Profile &profile : Out::Profile::builtIn()) {
        m_profile->addItem(profile.name, profile.id);
        m_profile->setItemData(m_profile->count() - 1, profile.what, Qt::ToolTipRole);
    }
    top->addWidget(m_profile, 1);
    auto *again = new QPushButton(QStringLiteral("Check Again"), this);
    again->setObjectName(QStringLiteral("preflightRecheck"));
    top->addWidget(again);
    layout->addLayout(top);

    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("preflightSummary"));
    layout->addWidget(m_summary);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("preflightTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderLabels({QStringLiteral("Problem"), QStringLiteral("Where"),
                             QStringLiteral("Severity")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->setRootIsDecorated(true);
    layout->addWidget(m_tree, 1);

    m_detail = new QLabel(this);
    m_detail->setObjectName(QStringLiteral("preflightDetail"));
    m_detail->setWordWrap(true);
    m_detail->setMinimumHeight(40);
    m_detail->setStyleSheet(QStringLiteral("color: palette(placeholder-text)"));
    layout->addWidget(m_detail);

    auto *bottom = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto *goTo = bottom->addButton(QStringLiteral("Go to Item"),
                                   QDialogButtonBox::ActionRole);
    goTo->setObjectName(QStringLiteral("preflightGoTo"));
    connect(bottom, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(bottom);

    const auto activate = [this] {
        QTreeWidgetItem *item = m_tree->currentItem();
        if (!item)
            return;
        const QString objectId = item->data(0, Qt::UserRole).toString();
        if (objectId.isEmpty())
            return;
        // Exactly what parity J asks for: an issue is clickable through to
        // the object. The id and the page are on the issue, so there is
        // nothing to look up and nothing to parse.
        Q_EMIT goToObject(objectId, item->data(0, Qt::UserRole + 1).toInt());
    };
    connect(m_tree, &QTreeWidget::itemActivated, this, [activate] { activate(); });
    connect(goTo, &QPushButton::clicked, this, [activate] { activate(); });
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem *item) {
                m_detail->setText(item ? item->data(0, Qt::UserRole + 2).toString()
                                       : QString());
            });
    connect(again, &QPushButton::clicked, this, &PreflightDialog::refresh);
    connect(m_profile, &QComboBox::currentIndexChanged, this,
            [this] { refresh(); });

    refresh();
}

void PreflightDialog::refresh()
{
    if (!m_publication)
        return;
    m_report = Out::run(m_publication, Out::Profile::byId(m_profile->currentData().toString()));
    fill();
}

void PreflightDialog::fill()
{
    m_tree->clear();
    m_detail->clear();
    m_summary->setText(m_report.summary());

    for (const QString &category : m_report.usedCategories()) {
        const QVector<Out::Issue> issues = m_report.inCategory(category);
        auto *parent = new QTreeWidgetItem(m_tree);
        parent->setText(0, QStringLiteral("%1 (%2)").arg(category).arg(issues.size()));
        parent->setFirstColumnSpanned(true);
        parent->setExpanded(true);
        for (const Out::Issue &issue : issues) {
            auto *item = new QTreeWidgetItem(parent);
            item->setText(0, issue.message);
            item->setText(1, issue.page >= 0
                                 ? QStringLiteral("Page %1")
                                       .arg(m_publication->pageNumberText(issue.page))
                             : issue.masterId.isEmpty() ? QStringLiteral("Publication")
                                                        : QStringLiteral("Master"));
            item->setText(2, Out::severityName(issue.severity));
            item->setData(0, Qt::UserRole, issue.objectId);
            item->setData(0, Qt::UserRole + 1, issue.page);
            item->setData(0, Qt::UserRole + 2,
                          issue.detail.isEmpty() ? issue.message : issue.detail);
            if (issue.severity == Out::Severity::Error)
                item->setForeground(2, QBrush(QColor(0xc0, 0x39, 0x2b)));
        }
    }
    if (m_report.isEmpty()) {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, QStringLiteral("Nothing to report."));
        item->setFirstColumnSpanned(true);
    }
}

// ------------------------------------------------------------------- print

PrintChoice print(QWidget *parent, Doc::Publication *publication, const Out::Job &job,
                  const QStringList &selection)
{
    PrintChoice choice;
    if (!publication)
        return choice;
    choice.job = job;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("printDialog"));
    dialog.setWindowTitle(QStringLiteral("Print"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("printTabs"));
    layout->addWidget(tabs, 1);

    // --- General ---
    auto *general = new QWidget(&dialog);
    auto *generalForm = new QFormLayout(general);
    auto *printer = new QComboBox(general);
    printer->setObjectName(QStringLiteral("printer"));
    const QList<QPrinterInfo> printers = QPrinterInfo::availablePrinters();
    for (const QPrinterInfo &info : printers)
        printer->addItem(info.description().isEmpty() ? info.printerName()
                                                      : info.description(),
                         info.printerName());
    if (printers.isEmpty()) {
        printer->addItem(QStringLiteral("No printer is set up on this machine"));
        printer->setEnabled(false);
    }
    generalForm->addRow(QStringLiteral("Printer"), printer);
    if (printers.isEmpty())
        generalForm->addRow(QString(),
                            note(QStringLiteral("Publish a PDF instead, or set a printer "
                                                "up in the system settings."),
                                 general));

    const RangeControls range = addRangeControls(generalForm, general, job,
                                                 !selection.isEmpty());

    auto *copies = new QSpinBox(general);
    copies->setObjectName(QStringLiteral("copies"));
    copies->setRange(1, 999);
    copies->setValue(job.copies);
    generalForm->addRow(QStringLiteral("Copies"), copies);
    auto *collate = new QCheckBox(QStringLiteral("Collate"), general);
    collate->setObjectName(QStringLiteral("collate"));
    collate->setChecked(job.collate);
    generalForm->addRow(QString(), collate);
    auto *selectionOnly = new QCheckBox(QStringLiteral("Print the selection only"), general);
    selectionOnly->setObjectName(QStringLiteral("selectionOnly"));
    selectionOnly->setChecked(job.selectionOnly);
    selectionOnly->setEnabled(!selection.isEmpty());
    generalForm->addRow(QString(), selectionOnly);
    tabs->addTab(general, QStringLiteral("General"));

    // --- Layout ---
    auto *layoutPage = new QWidget(&dialog);
    auto *layoutForm = new QFormLayout(layoutPage);
    const ImpositionControls imposition =
        addImpositionControls(layoutForm, layoutPage, publication, job);
    tabs->addTab(layoutPage, QStringLiteral("Layout"));

    // --- Prepress ---
    auto *prepress = new QWidget(&dialog);
    auto *prepressForm = new QFormLayout(prepress);
    const ColourControls colour = addColourControls(prepressForm, prepress, publication, job);
    const MarkControls marks = addMarkControls(prepressForm, prepress, job);
    tabs->addTab(prepress, QStringLiteral("Prepress"));

    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("printSummary"));
    layout->addWidget(summary);

    auto *box = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto *preview = box->addButton(QStringLiteral("Preview"), QDialogButtonBox::ActionRole);
    preview->setObjectName(QStringLiteral("printPreview"));
    auto *go = box->addButton(QStringLiteral("Print"), QDialogButtonBox::AcceptRole);
    go->setObjectName(QStringLiteral("printGo"));
    go->setEnabled(!printers.isEmpty());
    layout->addWidget(box);

    // Everything the dialog says about the job it reads back out of the job,
    // so the sentence under the buttons cannot disagree with what will come
    // out of the printer.
    const auto rebuild = [&]() -> Out::Job {
        Out::Job built = job;
        range.readInto(&built);
        built.printerName = printer->currentData().toString();
        built.copies = copies->value();
        built.collate = collate->isChecked();
        built.selectionOnly = selectionOnly->isChecked();
        imposition.readInto(&built, publication);
        colour.readInto(&built);
        marks.readInto(&built);
        return built;
    };
    const auto describe = [&] {
        const Out::Job built = rebuild();
        const QVector<Out::Sheet> sheets = Out::sheets(publication, built, selection);
        if (sheets.isEmpty()) {
            // No sheets is either an empty range or an imposition that will
            // not work, and the second one has a reason worth reading.
            const QString why = Out::impositionError(publication, built);
            summary->setText(why.isEmpty()
                                 ? QStringLiteral("That range does not select any pages.")
                                 : QStringLiteral("This cannot be imposed: %1.").arg(why));
            return;
        }
        const QSizeF paper = sheets.first().paperSize;
        summary->setText(
            QStringLiteral("%1 sheet%2 of %3 × %4 mm, %5 sheet%6 of paper, %7 cop%8.")
                .arg(sheets.size())
                .arg(sheets.size() == 1 ? QString() : QStringLiteral("s"))
                .arg(paper.width() / 72.0 * 25.4, 0, 'f', 0)
                .arg(paper.height() / 72.0 * 25.4, 0, 'f', 0)
                .arg(Out::paperCount(sheets))
                .arg(Out::paperCount(sheets) == 1 ? QString() : QStringLiteral("s"))
                .arg(copies->value())
                .arg(copies->value() == 1 ? QStringLiteral("y") : QStringLiteral("ies")));
    };
    const auto watch = [&](QWidget *w) {
        if (auto *c = qobject_cast<QComboBox *>(w))
            QObject::connect(c, &QComboBox::currentIndexChanged, &dialog, [&] { describe(); });
        else if (auto *s = qobject_cast<QSpinBox *>(w))
            QObject::connect(s, &QSpinBox::valueChanged, &dialog, [&] { describe(); });
        else if (auto *d = qobject_cast<QDoubleSpinBox *>(w))
            QObject::connect(d, &QDoubleSpinBox::valueChanged, &dialog, [&] { describe(); });
        else if (auto *b = qobject_cast<QCheckBox *>(w))
            QObject::connect(b, &QCheckBox::toggled, &dialog, [&] { describe(); });
        else if (auto *e = qobject_cast<QLineEdit *>(w))
            QObject::connect(e, &QLineEdit::textChanged, &dialog, [&] { describe(); });
    };
    for (QWidget *w : dialog.findChildren<QWidget *>())
        watch(w);
    describe();

    QObject::connect(go, &QPushButton::clicked, &dialog, [&] {
        choice.action = PrintAction::Print;
        dialog.accept();
    });
    QObject::connect(preview, &QPushButton::clicked, &dialog, [&] {
        choice.action = PrintAction::Preview;
        dialog.accept();
    });
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted || choice.action == PrintAction::None) {
        choice.action = PrintAction::None;
        return choice;
    }
    choice.job = rebuild();
    return choice;
}

// ------------------------------------------------------------- publish pdf

PdfChoice publishPdf(QWidget *parent, Doc::Publication *publication, const Out::Job &job,
                     const QStringList &selection)
{
    PdfChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("publishPdfDialog"));
    dialog.setWindowTitle(QStringLiteral("Publish PDF"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *tabs = new QTabWidget(&dialog);
    tabs->setObjectName(QStringLiteral("pdfTabs"));
    layout->addWidget(tabs, 1);

    Out::PdfOptions options = Out::PdfOptions::forProfile(
        publication->colourManagement().primary == Ink::Space::Rgb ? Out::PdfProfile::Standard
                                                                   : Out::PdfProfile::Press);
    options.title = publication->name();

    // --- General ---
    auto *general = new QWidget(&dialog);
    auto *generalForm = new QFormLayout(general);
    auto *profile = new QComboBox(general);
    profile->setObjectName(QStringLiteral("pdfProfile"));
    for (Out::PdfProfile p : Out::pdfProfiles())
        profile->addItem(Out::pdfProfileName(p), int(p));
    profile->setCurrentIndex(int(options.profile));
    generalForm->addRow(QStringLiteral("Profile"), profile);
    auto *what = note(Out::pdfProfileWhat(options.profile), general);
    what->setObjectName(QStringLiteral("pdfProfileWhat"));
    generalForm->addRow(QString(), what);

    const RangeControls range = addRangeControls(generalForm, general, job,
                                                 !selection.isEmpty());

    auto *title = new QLineEdit(options.title, general);
    title->setObjectName(QStringLiteral("pdfTitle"));
    generalForm->addRow(QStringLiteral("Title"), title);
    auto *author = new QLineEdit(general);
    author->setObjectName(QStringLiteral("pdfAuthor"));
    generalForm->addRow(QStringLiteral("Author"), author);
    auto *keywords = new QLineEdit(general);
    keywords->setObjectName(QStringLiteral("pdfKeywords"));
    generalForm->addRow(QStringLiteral("Keywords"), keywords);
    tabs->addTab(general, QStringLiteral("General"));

    // --- Prepress ---
    auto *prepress = new QWidget(&dialog);
    auto *prepressForm = new QFormLayout(prepress);
    auto *intent = new QComboBox(prepress);
    intent->setObjectName(QStringLiteral("outputIntent"));
    intent->addItem(QStringLiteral("Built-in generic CMYK (generated, not measured)"),
                    QString());
    for (const auto &entry : Out::Pdf::systemProfiles(true))
        intent->addItem(entry.first, entry.second);
    prepressForm->addRow(QStringLiteral("Printing condition"), intent);
    prepressForm->addRow(
        QString(),
        note(QStringLiteral("Every PDF/X file carries a destination profile. Use the one "
                            "your printer asked for; the built-in is there so a file is "
                            "conformant on a machine with no profiles installed."),
             prepress));
    const ColourControls colour = addColourControls(prepressForm, prepress, publication, job);
    const MarkControls marks = addMarkControls(prepressForm, prepress, job);
    auto *separateFiles = new QCheckBox(QStringLiteral("One file per plate"), prepress);
    separateFiles->setObjectName(QStringLiteral("separateFiles"));
    prepressForm->addRow(QString(), separateFiles);
    tabs->addTab(prepress, QStringLiteral("Prepress"));

    // --- Layout ---
    auto *layoutPage = new QWidget(&dialog);
    auto *layoutForm = new QFormLayout(layoutPage);
    const ImpositionControls imposition =
        addImpositionControls(layoutForm, layoutPage, publication, job);
    tabs->addTab(layoutPage, QStringLiteral("Layout"));

    // --- Options ---
    auto *optionsPage = new QWidget(&dialog);
    auto *optionsForm = new QFormLayout(optionsPage);
    auto *resolution = new QSpinBox(optionsPage);
    resolution->setObjectName(QStringLiteral("pdfResolution"));
    resolution->setRange(72, 2400);
    resolution->setSuffix(QStringLiteral(" dpi"));
    resolution->setValue(options.resolution);
    optionsForm->addRow(QStringLiteral("Rasterise at"), resolution);
    auto *downsample = new QSpinBox(optionsPage);
    downsample->setObjectName(QStringLiteral("pdfDownsample"));
    downsample->setRange(0, 1200);
    downsample->setSpecialValueText(QStringLiteral("Leave them alone"));
    downsample->setSuffix(QStringLiteral(" dpi"));
    downsample->setValue(options.imageDownsampling);
    optionsForm->addRow(QStringLiteral("Downsample pictures to"), downsample);
    auto *jpeg = new QSpinBox(optionsPage);
    jpeg->setObjectName(QStringLiteral("pdfJpeg"));
    jpeg->setRange(0, 100);
    jpeg->setSpecialValueText(QStringLiteral("Lossless"));
    jpeg->setValue(options.jpegQuality);
    optionsForm->addRow(QStringLiteral("JPEG quality"), jpeg);

    auto *bookmarks = new QCheckBox(QStringLiteral("Bookmarks, from the headings"),
                                    optionsPage);
    bookmarks->setObjectName(QStringLiteral("pdfBookmarks"));
    bookmarks->setChecked(options.bookmarks);
    optionsForm->addRow(QString(), bookmarks);
    auto *links = new QCheckBox(QStringLiteral("Hyperlinks"), optionsPage);
    links->setObjectName(QStringLiteral("pdfLinks"));
    links->setChecked(options.links);
    optionsForm->addRow(QString(), links);
    auto *forms = new QCheckBox(QStringLiteral("Form fields"), optionsPage);
    forms->setObjectName(QStringLiteral("pdfForms"));
    forms->setChecked(options.forms);
    optionsForm->addRow(QString(), forms);
    auto *tagged = new QCheckBox(QStringLiteral("Tagged for screen readers (accessible PDF)"),
                                 optionsPage);
    tagged->setObjectName(QStringLiteral("pdfTagged"));
    tagged->setChecked(options.tagged);
    tagged->setToolTip(QStringLiteral(
        "Headings, paragraphs and pictures marked up in reading order, with each "
        "picture's alt text and the document's language — what a screen reader "
        "needs. Not in the PDF/X profiles, which are for a press."));
    optionsForm->addRow(QString(), tagged);
    auto *passThrough = new QCheckBox(
        QStringLiteral("Pass a placed PDF through, rather than drawing it"), optionsPage);
    passThrough->setObjectName(QStringLiteral("pdfPassThrough"));
    passThrough->setChecked(options.passThrough);
    passThrough->setToolTip(QStringLiteral(
        "A placed PDF is copied in as the vector artwork it is, at full "
        "fidelity. Switched off, or in any of the PDF/X profiles, it is drawn "
        "— because a PDF/X file makes claims about what is in it that copied "
        "objects have not been checked against."));
    optionsForm->addRow(QString(), passThrough);
    auto *slideshow = new QCheckBox(QStringLiteral("Open as a slideshow"), optionsPage);
    slideshow->setObjectName(QStringLiteral("pdfSlideshow"));
    optionsForm->addRow(QString(), slideshow);
    auto *seconds = new QDoubleSpinBox(optionsPage);
    seconds->setObjectName(QStringLiteral("pdfSlideSeconds"));
    seconds->setRange(0.5, 120);
    seconds->setSuffix(QStringLiteral(" s"));
    seconds->setValue(options.slideSeconds);
    optionsForm->addRow(QStringLiteral("Each slide for"), seconds);
    auto *transition = new QComboBox(optionsPage);
    transition->setObjectName(QStringLiteral("pdfTransition"));
    for (int i = 0; i <= int(Out::Transition::Uncover); ++i)
        transition->addItem(Out::transitionName(Out::Transition(i)), i);
    transition->setCurrentIndex(int(options.transition));
    optionsForm->addRow(QStringLiteral("Transition"), transition);
    optionsForm->addRow(
        QString(),
        note(QStringLiteral("Text is written as outlines: the marks on the page are "
                            "exactly right and nothing depends on a font being embedded, "
                            "but the text cannot be searched or copied."),
             optionsPage));
    tabs->addTab(optionsPage, QStringLiteral("Options"));

    // --- Security (JAN-1088) ---
    auto *securityPage = new QWidget(&dialog);
    securityPage->setObjectName(QStringLiteral("pdfSecurity"));
    auto *securityForm = new QFormLayout(securityPage);
    auto *securityWhy = note(QString(), securityPage);
    securityWhy->setObjectName(QStringLiteral("pdfSecurityWhy"));
    securityForm->addRow(securityWhy);
    auto *securityControls = new QWidget(securityPage);
    auto *controlsForm = new QFormLayout(securityControls);
    controlsForm->setContentsMargins(0, 0, 0, 0);
    auto *openPassword = new QLineEdit(securityControls);
    openPassword->setObjectName(QStringLiteral("pdfOpenPassword"));
    openPassword->setEchoMode(QLineEdit::Password);
    openPassword->setPlaceholderText(QStringLiteral("None — anyone can open it"));
    controlsForm->addRow(QStringLiteral("Password to open"), openPassword);
    auto *permissionsPassword = new QLineEdit(securityControls);
    permissionsPassword->setObjectName(QStringLiteral("pdfPermissionsPassword"));
    permissionsPassword->setEchoMode(QLineEdit::Password);
    permissionsPassword->setPlaceholderText(QStringLiteral("None — no restrictions"));
    controlsForm->addRow(QStringLiteral("Permissions password"), permissionsPassword);
    controlsForm->addRow(
        QString(),
        note(QStringLiteral("With a permissions password, whoever opens the file without it "
                            "can only do what is ticked below. The file is encrypted with "
                            "AES-256 (PDF 2.0)."),
             securityControls));
    auto *allowPrinting = new QCheckBox(QStringLiteral("Allow printing"), securityControls);
    allowPrinting->setObjectName(QStringLiteral("pdfAllowPrinting"));
    allowPrinting->setChecked(true);
    controlsForm->addRow(QString(), allowPrinting);
    auto *allowCopying = new QCheckBox(QStringLiteral("Allow copying text and pictures"),
                                       securityControls);
    allowCopying->setObjectName(QStringLiteral("pdfAllowCopying"));
    allowCopying->setChecked(true);
    controlsForm->addRow(QString(), allowCopying);
    auto *allowEditing = new QCheckBox(QStringLiteral("Allow editing (filling in forms is always allowed)"),
                                       securityControls);
    allowEditing->setObjectName(QStringLiteral("pdfAllowEditing"));
    allowEditing->setChecked(true);
    controlsForm->addRow(QString(), allowEditing);
    auto *showPasswords = new QCheckBox(QStringLiteral("Show the passwords"), securityControls);
    showPasswords->setObjectName(QStringLiteral("pdfShowPasswords"));
    controlsForm->addRow(QString(), showPasswords);
    securityForm->addRow(securityControls);
    tabs->addTab(securityPage, QStringLiteral("Security"));

    const auto applyPermissions = [=] {
        const bool restricted = !permissionsPassword->text().isEmpty();
        allowPrinting->setEnabled(restricted);
        allowCopying->setEnabled(restricted);
        allowEditing->setEnabled(restricted);
    };
    QObject::connect(permissionsPassword, &QLineEdit::textChanged, &dialog,
                     [=] { applyPermissions(); });
    applyPermissions();
    QObject::connect(showPasswords, &QCheckBox::toggled, &dialog, [=](bool show) {
        const auto mode = show ? QLineEdit::Normal : QLineEdit::Password;
        openPassword->setEchoMode(mode);
        permissionsPassword->setEchoMode(mode);
    });

    auto *summary = new QLabel(&dialog);
    summary->setObjectName(QStringLiteral("pdfSummary"));
    layout->addWidget(summary);
    layout->addWidget(buttons(&dialog, QStringLiteral("Publish…")));

    const auto applyProfile = [&] {
        const auto chosen = Out::PdfProfile(profile->currentData().toInt());
        const Out::PdfOptions suggested = Out::PdfOptions::forProfile(chosen);
        resolution->setValue(suggested.resolution);
        downsample->setValue(suggested.imageDownsampling);
        jpeg->setValue(suggested.jpegQuality);
        bookmarks->setChecked(suggested.bookmarks);
        what->setText(Out::pdfProfileWhat(chosen));
        // A PDF/X file is for a press: a slideshow in one is a contradiction
        // and the standard forbids the interactive parts outright.
        const bool x = Out::isPdfX(chosen);
        slideshow->setEnabled(!x);
        seconds->setEnabled(!x);
        transition->setEnabled(!x);
        forms->setEnabled(!x);
        tagged->setEnabled(!x);
        tagged->setChecked(suggested.tagged);
        // ISO 15930 forbids encryption in every PDF/X profile.
        const bool canEncrypt = !x && Out::pdfEncryptionSupported();
        securityControls->setEnabled(canEncrypt);
        securityWhy->setText(
            !Out::pdfEncryptionSupported()
                ? Out::pdfEncryptionUnsupportedReason()
                : x ? QStringLiteral("%1 cannot have a password: the PDF/X standards forbid "
                                     "encryption, because a press has to be able to open "
                                     "the file. Choose another profile to protect it.")
                          .arg(Out::pdfProfileName(chosen))
                    : QStringLiteral("Protect the file with a password."));
        if (x) {
            slideshow->setChecked(false);
            forms->setChecked(false);
        }
        summary->setText(
            QStringLiteral("PDF %1, %2.%3")
                .arg(Out::pdfVersionFor(chosen),
                     Out::colourModelFor(chosen) == Out::ColourModel::Cmyk
                         ? QStringLiteral("process ink")
                         : QStringLiteral("RGB"))
                .arg(Out::carriesTransparency(chosen)
                         ? QString()
                         : QStringLiteral(" Transparency will be flattened.")));
    };
    QObject::connect(profile, &QComboBox::currentIndexChanged, &dialog,
                     [&] { applyProfile(); });
    applyProfile();

    if (dialog.exec() != QDialog::Accepted)
        return choice;

    choice.job = job;
    range.readInto(&choice.job);
    imposition.readInto(&choice.job, publication);
    colour.readInto(&choice.job);
    marks.readInto(&choice.job);

    choice.options = Out::PdfOptions::forProfile(
        Out::PdfProfile(profile->currentData().toInt()));
    choice.options.outputIntentProfile = intent->currentData().toString();
    choice.options.outputIntentName =
        intent->currentIndex() == 0 ? QString() : intent->currentText();
    choice.options.resolution = resolution->value();
    choice.options.imageDownsampling = downsample->value();
    choice.options.jpegQuality = jpeg->value();
    choice.options.bookmarks = bookmarks->isChecked();
    choice.options.links = links->isChecked();
    choice.options.forms = forms->isChecked();
    choice.options.tagged = tagged->isChecked() && !Out::isPdfX(choice.options.profile);
    choice.options.passThrough = passThrough->isChecked();
    choice.options.slideshow = slideshow->isChecked();
    choice.options.slideSeconds = seconds->value();
    choice.options.transition = Out::Transition(transition->currentData().toInt());
    choice.options.separateFiles = separateFiles->isChecked();
    if (securityControls->isEnabled()) {
        choice.options.security.openPassword = openPassword->text();
        choice.options.security.permissionsPassword = permissionsPassword->text();
        choice.options.security.allowPrinting = allowPrinting->isChecked();
        choice.options.security.allowCopying = allowCopying->isChecked();
        choice.options.security.allowEditing = allowEditing->isChecked();
    }
    choice.options.title = title->text();
    choice.options.author = author->text();
    choice.options.keywords = keywords->text();

    choice.path = QFileDialog::getSaveFileName(parent, QStringLiteral("Publish PDF"),
                                               suggestedPath(publication,
                                                             QStringLiteral("pdf")),
                                               QStringLiteral("PDF files (*.pdf)"));
    if (choice.path.isEmpty())
        return choice;
    if (!choice.path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
        choice.path += QStringLiteral(".pdf");
    choice.accepted = true;
    return choice;
}

// --------------------------------------------------------------- pictures

PictureChoice exportPicture(QWidget *parent, Doc::Publication *publication,
                            const QStringList &selection)
{
    PictureChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportPictureDialog"));
    dialog.setWindowTitle(QStringLiteral("Export as Picture"));
    auto *root = new QHBoxLayout(&dialog);
    auto *left = new QVBoxLayout;
    auto *form = new QFormLayout;
    left->addLayout(form);
    root->addLayout(left, 1);

    Out::PictureRequest request;
    request.page = publication->currentPageIndex();

    auto *area = new QComboBox(&dialog);
    area->setObjectName(QStringLiteral("pictureArea"));
    area->addItem(Out::pictureAreaName(Out::PictureArea::Page), int(Out::PictureArea::Page));
    if (!selection.isEmpty())
        area->addItem(QStringLiteral("Current selection (%1 object%2)")
                          .arg(selection.size())
                          .arg(selection.size() == 1 ? QString() : QStringLiteral("s")),
                      int(Out::PictureArea::Selection));
    area->addItem(Out::pictureAreaName(Out::PictureArea::Publication),
                  int(Out::PictureArea::Publication));
    // With something selected, the selection is what is meant — Inkscape's
    // Export opens on Selection too, and §9.17's Export as Picture button on
    // the picture bar comes here (JAN-1050).
    if (!selection.isEmpty())
        area->setCurrentIndex(area->findData(int(Out::PictureArea::Selection)));
    form->addRow(QStringLiteral("Area"), area);

    auto *format = new QComboBox(&dialog);
    format->setObjectName(QStringLiteral("pictureFormat"));
    for (const auto &entry : Out::pictureFormats())
        format->addItem(entry.first, entry.second);
    form->addRow(QStringLiteral("Format"), format);

    auto *sizeBy = new QComboBox(&dialog);
    sizeBy->setObjectName(QStringLiteral("pictureSizeBy"));
    sizeBy->addItem(QStringLiteral("Scale"), int(Out::SizeBy::Scale));
    sizeBy->addItem(QStringLiteral("Resolution"), int(Out::SizeBy::Dpi));
    sizeBy->addItem(QStringLiteral("Pixel width"), int(Out::SizeBy::Width));
    sizeBy->setCurrentIndex(1);
    form->addRow(QStringLiteral("Size by"), sizeBy);

    auto *scale = new QDoubleSpinBox(&dialog);
    scale->setObjectName(QStringLiteral("pictureScale"));
    scale->setRange(5, 800);
    scale->setSuffix(QStringLiteral(" %"));
    scale->setValue(100);
    form->addRow(QStringLiteral("Scale"), scale);
    auto *dpi = new QSpinBox(&dialog);
    dpi->setObjectName(QStringLiteral("pictureDpi"));
    dpi->setRange(18, 1200);
    dpi->setSuffix(QStringLiteral(" dpi"));
    dpi->setValue(150);
    form->addRow(QStringLiteral("Resolution"), dpi);
    auto *width = new QSpinBox(&dialog);
    width->setObjectName(QStringLiteral("pictureWidth"));
    width->setRange(16, 20000);
    width->setSuffix(QStringLiteral(" px"));
    width->setValue(1200);
    form->addRow(QStringLiteral("Pixel width"), width);

    auto *quality = new QSpinBox(&dialog);
    quality->setObjectName(QStringLiteral("pictureQuality"));
    quality->setRange(0, 100);
    quality->setValue(90);
    form->addRow(QStringLiteral("Quality"), quality);

    auto *transparent = new QCheckBox(QStringLiteral("Transparent background"), &dialog);
    transparent->setObjectName(QStringLiteral("pictureTransparent"));
    auto *supersample = new QCheckBox(QStringLiteral("Supersample (render twice the size, "
                                                     "then scale down)"),
                                      &dialog);
    supersample->setObjectName(QStringLiteral("pictureSupersample"));
    supersample->setChecked(true);
    auto *bleedBox = new QCheckBox(QStringLiteral("Include the bleed"), &dialog);
    bleedBox->setObjectName(QStringLiteral("pictureBleed"));
    form->addRow(QString(), transparent);
    form->addRow(QString(), supersample);
    form->addRow(QString(), bleedBox);

    auto *output = new QLabel(&dialog);
    output->setObjectName(QStringLiteral("pictureOutput"));
    form->addRow(QStringLiteral("Output"), output);

    auto *preview = new QLabel(&dialog);
    preview->setObjectName(QStringLiteral("picturePreview"));
    preview->setFixedSize(220, 280);
    preview->setAlignment(Qt::AlignCenter);
    preview->setFrameShape(QFrame::StyledPanel);
    root->addWidget(preview);

    left->addStretch();
    left->addWidget(buttons(&dialog, QStringLiteral("Export…")));

    const auto read = [&]() -> Out::PictureRequest {
        Out::PictureRequest r = request;
        r.area = Out::PictureArea(area->currentData().toInt());
        r.format = format->currentData().toString();
        r.sizeBy = Out::SizeBy(sizeBy->currentData().toInt());
        r.scale = scale->value();
        r.dpi = dpi->value();
        r.pixelWidth = width->value();
        r.quality = quality->value();
        r.transparent = transparent->isChecked();
        r.supersample = supersample->isChecked();
        r.includeBleed = bleedBox->isChecked();
        return r;
    };
    const auto update = [&] {
        const Out::PictureRequest r = read();
        scale->setEnabled(r.sizeBy == Out::SizeBy::Scale);
        dpi->setEnabled(r.sizeBy == Out::SizeBy::Dpi);
        width->setEnabled(r.sizeBy == Out::SizeBy::Width);
        transparent->setEnabled(Out::supportsTransparency(r.format));
        quality->setEnabled(r.format == QLatin1String("jpg")
                            || r.format == QLatin1String("webp"));
        supersample->setEnabled(!Out::isVector(r.format));

        const QSize size = r.pixelSize(publication, selection);
        output->setText(Out::isVector(r.format)
                            ? QStringLiteral("Vector — %1 × %2 pt")
                                  .arg(r.areaRect(publication, selection).width(), 0, 'f', 0)
                                  .arg(r.areaRect(publication, selection).height(), 0, 'f', 0)
                            : QStringLiteral("%1 × %2 pixels").arg(size.width()).arg(
                                  size.height()));

        // The preview is the exporter, at preview size. A preview drawn any
        // other way is a preview that can be wrong.
        Out::PictureRequest small = r;
        small.format = QStringLiteral("png");
        small.sizeBy = Out::SizeBy::Width;
        small.pixelWidth = 200;
        small.supersample = false;
        const QImage image = Out::renderPicture(publication, small, selection);
        preview->setPixmap(image.isNull() ? QPixmap()
                                          : QPixmap::fromImage(image).scaled(
                                                preview->size() - QSize(8, 8),
                                                Qt::KeepAspectRatio,
                                                Qt::SmoothTransformation));
    };
    for (QWidget *w : dialog.findChildren<QWidget *>()) {
        if (auto *c = qobject_cast<QComboBox *>(w))
            QObject::connect(c, &QComboBox::currentIndexChanged, &dialog, [&] { update(); });
        else if (auto *s = qobject_cast<QSpinBox *>(w))
            QObject::connect(s, &QSpinBox::valueChanged, &dialog, [&] { update(); });
        else if (auto *d = qobject_cast<QDoubleSpinBox *>(w))
            QObject::connect(d, &QDoubleSpinBox::valueChanged, &dialog, [&] { update(); });
        else if (auto *b = qobject_cast<QCheckBox *>(w))
            QObject::connect(b, &QCheckBox::toggled, &dialog, [&] { update(); });
    }
    update();

    if (dialog.exec() != QDialog::Accepted)
        return choice;
    choice.request = read();
    const QString suffix = choice.request.format;
    choice.path = QFileDialog::getSaveFileName(
        parent, QStringLiteral("Export as Picture"), suggestedPath(publication, suffix),
        QStringLiteral("%1 files (*.%2)").arg(format->currentText(), suffix));
    if (choice.path.isEmpty())
        return choice;
    if (!choice.path.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        choice.path += QLatin1Char('.') + suffix;
    choice.accepted = true;
    return choice;
}

// ------------------------------------------------------------------- ebook

EpubChoice exportEbook(QWidget *parent, Doc::Publication *publication)
{
    EpubChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportEbookDialog"));
    dialog.setWindowTitle(QStringLiteral("Publish an eBook"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *layoutBox = new QComboBox(&dialog);
    layoutBox->setObjectName(QStringLiteral("epubLayout"));
    layoutBox->addItem(Out::epubLayoutName(Out::EpubLayout::Reflowable),
                       int(Out::EpubLayout::Reflowable));
    layoutBox->addItem(Out::epubLayoutName(Out::EpubLayout::FixedLayout),
                       int(Out::EpubLayout::FixedLayout));
    form->addRow(QStringLiteral("Kind"), layoutBox);
    form->addRow(QString(),
                 note(QStringLiteral("A reflowable book carries the writing and not the "
                                     "layout: every reader sets it differently, which is "
                                     "the point of one. Choose fixed layout when the "
                                     "design is the point."),
                      &dialog));

    auto *title = new QLineEdit(publication->name(), &dialog);
    title->setObjectName(QStringLiteral("epubTitle"));
    form->addRow(QStringLiteral("Title"), title);
    auto *author = new QLineEdit(&dialog);
    author->setObjectName(QStringLiteral("epubAuthor"));
    form->addRow(QStringLiteral("Author"), author);
    auto *language = new QLineEdit(QStringLiteral("en-GB"), &dialog);
    language->setObjectName(QStringLiteral("epubLanguage"));
    form->addRow(QStringLiteral("Language"), language);

    auto *cover = new QCheckBox(QStringLiteral("Make a cover from page one"), &dialog);
    cover->setObjectName(QStringLiteral("epubCover"));
    cover->setChecked(true);
    form->addRow(QString(), cover);
    auto *perPage = new QCheckBox(QStringLiteral("A chapter per page"), &dialog);
    perPage->setObjectName(QStringLiteral("epubChapterPerPage"));
    form->addRow(QString(), perPage);

    auto *dpi = new QSpinBox(&dialog);
    dpi->setObjectName(QStringLiteral("epubDpi"));
    dpi->setRange(72, 600);
    dpi->setSuffix(QStringLiteral(" dpi"));
    dpi->setValue(150);
    form->addRow(QStringLiteral("Pictures at"), dpi);

    auto *kindle = note(Out::kindleAdvice(), &dialog);
    kindle->setObjectName(QStringLiteral("epubKindle"));
    layout->addWidget(kindle);
    layout->addWidget(buttons(&dialog, QStringLiteral("Publish…")));

    if (dialog.exec() != QDialog::Accepted)
        return choice;
    choice.options.layout = Out::EpubLayout(layoutBox->currentData().toInt());
    choice.options.title = title->text();
    choice.options.author = author->text();
    choice.options.language = language->text();
    choice.options.cover = cover->isChecked();
    choice.options.chapterPerPage = perPage->isChecked();
    choice.options.imageDpi = dpi->value();
    choice.path = QFileDialog::getSaveFileName(parent, QStringLiteral("Publish an eBook"),
                                               suggestedPath(publication,
                                                             QStringLiteral("epub")),
                                               QStringLiteral("EPUB books (*.epub)"));
    if (choice.path.isEmpty())
        return choice;
    if (!choice.path.endsWith(QLatin1String(".epub"), Qt::CaseInsensitive))
        choice.path += QStringLiteral(".epub");
    choice.accepted = true;
    return choice;
}

// --------------------------------------------------------------------- eps

EpsChoice exportEps(QWidget *parent, Doc::Publication *publication,
                    const QStringList &selection)
{
    EpsChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportEpsDialog"));
    dialog.setWindowTitle(QStringLiteral("Export EPS"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *page = new QSpinBox(&dialog);
    page->setObjectName(QStringLiteral("epsPage"));
    page->setRange(1, qMax(1, publication->pageCount()));
    page->setValue(publication->currentPageIndex() + 1);
    form->addRow(QStringLiteral("Page"), page);

    auto *level = new QComboBox(&dialog);
    level->setObjectName(QStringLiteral("epsLevel"));
    level->addItem(Out::postScriptLevelName(Out::PostScriptLevel::Level2),
                   int(Out::PostScriptLevel::Level2));
    level->addItem(Out::postScriptLevelName(Out::PostScriptLevel::Level3),
                   int(Out::PostScriptLevel::Level3));
    level->setCurrentIndex(1);
    form->addRow(QStringLiteral("Compatibility"), level);

    auto *colour = new QComboBox(&dialog);
    colour->setObjectName(QStringLiteral("epsColour"));
    for (int i = 0; i <= int(Out::EpsColour::Grey); ++i)
        colour->addItem(Out::epsColourName(Out::EpsColour(i)), i);
    form->addRow(QStringLiteral("Colour"), colour);

    const auto box = [&dialog](const QString &text, const QString &name, bool on) {
        auto *check = new QCheckBox(text, &dialog);
        check->setObjectName(name);
        check->setChecked(on);
        return check;
    };
    auto *spots = box(QStringLiteral("Keep spot inks as separations"),
                      QStringLiteral("epsSpots"), true);
    auto *overprint = box(QStringLiteral("Black overprints"),
                          QStringLiteral("epsOverprint"), false);
    auto *bleed = box(QStringLiteral("Include the bleed"), QStringLiteral("epsBleed"), false);
    auto *selectionOnly = box(QStringLiteral("The selection only"),
                              QStringLiteral("epsSelection"), false);
    selectionOnly->setEnabled(!selection.isEmpty());
    auto *preview = box(QStringLiteral("Embed a preview for applications that cannot "
                                       "interpret PostScript"),
                        QStringLiteral("epsPreview"), true);
    form->addRow(QString(), spots);
    form->addRow(QString(), overprint);
    form->addRow(QString(), bleed);
    form->addRow(QString(), selectionOnly);
    form->addRow(QString(), preview);

    layout->addWidget(buttons(&dialog, QStringLiteral("Export…")));

    if (dialog.exec() != QDialog::Accepted)
        return choice;
    choice.options.page = page->value() - 1;
    choice.options.level = Out::PostScriptLevel(level->currentData().toInt());
    choice.options.colour = Out::EpsColour(colour->currentData().toInt());
    choice.options.keepSpotInks = spots->isChecked();
    choice.options.overprintBlack = overprint->isChecked();
    choice.options.includeBleed = bleed->isChecked();
    choice.options.selectionOnly = selectionOnly->isChecked();
    choice.options.preview = preview->isChecked();
    choice.path = QFileDialog::getSaveFileName(parent, QStringLiteral("Export EPS"),
                                               suggestedPath(publication,
                                                             QStringLiteral("eps")),
                                               QStringLiteral("EPS files (*.eps)"));
    if (choice.path.isEmpty())
        return choice;
    if (!choice.path.endsWith(QLatin1String(".eps"), Qt::CaseInsensitive))
        choice.path += QStringLiteral(".eps");
    choice.accepted = true;
    return choice;
}

// ------------------------------------------------------------------- canva

CanvaChoice exportForCanva(QWidget *parent, Doc::Publication *publication)
{
    CanvaChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportCanvaDialog"));
    dialog.setWindowTitle(QStringLiteral("For Canva"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    auto *format = new QComboBox(&dialog);
    format->setObjectName(QStringLiteral("canvaFormat"));
    for (int i = 0; i <= int(Out::CanvaFormat::Images); ++i)
        format->addItem(Out::canvaFormatName(Out::CanvaFormat(i)), i);
    form->addRow(QStringLiteral("Format"), format);

    auto *what = note(Out::canvaFormatWhat(Out::CanvaFormat::PowerPoint), &dialog);
    what->setObjectName(QStringLiteral("canvaWhat"));
    layout->addWidget(what);

    auto *editable = new QCheckBox(QStringLiteral("Keep the text editable"), &dialog);
    editable->setObjectName(QStringLiteral("canvaEditableText"));
    editable->setChecked(true);
    form->addRow(QString(), editable);

    layout->addWidget(
        note(QStringLiteral("Canva has no file you can open directly. This goes through "
                            "the formats its Upload accepts."),
             &dialog));
    layout->addWidget(buttons(&dialog, QStringLiteral("Export…")));

    QObject::connect(format, &QComboBox::currentIndexChanged, &dialog, [&] {
        const auto chosen = Out::CanvaFormat(format->currentData().toInt());
        what->setText(Out::canvaFormatWhat(chosen));
        editable->setEnabled(chosen == Out::CanvaFormat::PowerPoint);
    });

    if (dialog.exec() != QDialog::Accepted)
        return choice;
    choice.options.format = Out::CanvaFormat(format->currentData().toInt());
    choice.options.editableText = editable->isChecked();

    switch (choice.options.format) {
    case Out::CanvaFormat::Images:
        choice.path = QFileDialog::getExistingDirectory(
            parent, QStringLiteral("For Canva — a folder for the page images"),
            QFileInfo(suggestedPath(publication, QStringLiteral("png"))).absolutePath());
        break;
    case Out::CanvaFormat::Pdf:
        choice.path = QFileDialog::getSaveFileName(
            parent, QStringLiteral("For Canva — PDF"),
            suggestedPath(publication, QStringLiteral("pdf")),
            QStringLiteral("PDF files (*.pdf)"));
        break;
    case Out::CanvaFormat::PowerPoint:
        choice.path = QFileDialog::getSaveFileName(
            parent, QStringLiteral("For Canva — PowerPoint"),
            suggestedPath(publication, QStringLiteral("pptx")),
            QStringLiteral("PowerPoint presentations (*.pptx)"));
        if (!choice.path.isEmpty()
            && !choice.path.endsWith(QLatin1String(".pptx"), Qt::CaseInsensitive))
            choice.path += QStringLiteral(".pptx");
        break;
    }
    choice.accepted = !choice.path.isEmpty();
    return choice;
}

// ----------------------------------------------------------------- collect

CollectChoice collectForOutput(QWidget *parent, Doc::Publication *publication)
{
    CollectChoice choice;
    if (!publication)
        return choice;

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("collectDialog"));
    dialog.setWindowTitle(QStringLiteral("Collect for Output"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    layout->addLayout(form);

    const auto box = [&dialog](const QString &text, const QString &name, bool on) {
        auto *check = new QCheckBox(text, &dialog);
        check->setObjectName(name);
        check->setChecked(on);
        return check;
    };
    auto *pictures = box(QStringLiteral("Linked pictures"), QStringLiteral("collectPictures"),
                         true);
    auto *fonts = box(QStringLiteral("Fonts"), QStringLiteral("collectFonts"), true);
    auto *proof = box(QStringLiteral("A proof PDF"), QStringLiteral("collectProof"), true);
    auto *report = box(QStringLiteral("A report of what is in the folder"),
                       QStringLiteral("collectReport"), true);
    auto *embed = box(QStringLiteral("Embed the pictures instead of copying them"),
                      QStringLiteral("collectEmbed"), false);
    form->addRow(QStringLiteral("Gather"), pictures);
    form->addRow(QString(), fonts);
    form->addRow(QString(), proof);
    form->addRow(QString(), report);
    form->addRow(QString(), embed);

    const int linked = [publication] {
        int n = 0;
        for (const Doc::Publication::PictureUse &use : publication->pictureReport())
            if (!use.embedded && !use.empty)
                ++n;
        return n;
    }();
    layout->addWidget(note(QStringLiteral("%1 linked picture%2 and %3 font%4 are used. "
                                          "Check you are licensed to pass the fonts on "
                                          "before sending the folder anywhere.")
                               .arg(linked)
                               .arg(linked == 1 ? QString() : QStringLiteral("s"))
                               .arg(publication->fontsUsed().size())
                               .arg(publication->fontsUsed().size() == 1
                                        ? QString()
                                        : QStringLiteral("s")),
                           &dialog));
    layout->addWidget(buttons(&dialog, QStringLiteral("Choose a folder…")));

    if (dialog.exec() != QDialog::Accepted)
        return choice;
    choice.options.pictures = pictures->isChecked();
    choice.options.fonts = fonts->isChecked();
    choice.options.proofPdf = proof->isChecked();
    choice.options.report = report->isChecked();
    choice.options.embedPictures = embed->isChecked();
    choice.folder = QFileDialog::getExistingDirectory(
        parent, QStringLiteral("Collect for Output — where it goes"), QDir::homePath());
    choice.accepted = !choice.folder.isEmpty();
    return choice;
}

// ------------------------------------------------------------------ report

void reportResult(QWidget *parent, const std::function<bool(const QString &)> &openUrl,
                  const QString &title, const QStringList &files,
                  const QStringList &warnings, const QString &extra)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportReportDialog"));
    dialog.setWindowTitle(title);
    auto *layout = new QVBoxLayout(&dialog);

    auto *heading = new QLabel(
        files.size() == 1
            ? QStringLiteral("Written to %1.").arg(QFileInfo(files.first()).fileName())
            : QStringLiteral("%1 files written.").arg(files.size()),
        &dialog);
    heading->setObjectName(QStringLiteral("exportHeading"));
    layout->addWidget(heading);

    if (!extra.isEmpty())
        layout->addWidget(note(extra, &dialog));

    if (files.size() > 1) {
        auto *list = new QListWidget(&dialog);
        list->setObjectName(QStringLiteral("exportFiles"));
        for (const QString &file : files)
            list->addItem(QFileInfo(file).fileName());
        list->setMaximumHeight(140);
        layout->addWidget(list);
    }

    if (!warnings.isEmpty()) {
        auto *text = new QPlainTextEdit(warnings.join(QStringLiteral("\n\n")), &dialog);
        text->setObjectName(QStringLiteral("exportWarnings"));
        text->setReadOnly(true);
        text->setMaximumHeight(140);
        layout->addWidget(new QLabel(QStringLiteral("Worth knowing:"), &dialog));
        layout->addWidget(text);
    }

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    if (!files.isEmpty()) {
        auto *open = box->addButton(QStringLiteral("Show the Folder"),
                                    QDialogButtonBox::ActionRole);
        open->setObjectName(QStringLiteral("exportShowFolder"));
        QObject::connect(open, &QPushButton::clicked, &dialog, [files, openUrl] {
            openUrl(QFileInfo(files.first()).absolutePath());
        });
    }
    QObject::connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(box);
    dialog.exec();
}

} // namespace OutputDialogs

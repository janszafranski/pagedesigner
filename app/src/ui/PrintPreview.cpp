#include "PrintPreview.h"

#include "../doc/Publication.h"
#include "../doc/Units.h"
#include "../IconLoader.h"
#include "../Tokens.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPrinterInfo>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolBar>
#include <QtMath>
#include <QToolButton>
#include <QVBoxLayout>

/** The paper, drawn.
 *
 *  Everything on it comes from `Out::paintSheet()`, which is the function the
 *  printer uses. The widget's only job is to decide how big the paper is on
 *  screen and to draw the shadow round it. */
class SheetView : public QWidget
{
public:
    explicit SheetView(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName(QStringLiteral("previewSheet"));
        setAutoFillBackground(true);
        QPalette p = palette();
        const QColor background = Tokens::colour(QStringLiteral("canvas-bg"));
        p.setColor(QPalette::Window,
                   background.isValid() ? background : QColor(0x5a, 0x5f, 0x66));
        setPalette(p);
    }

    void setSheet(const Doc::Publication *publication, const Out::Job &job,
                  const Out::Sheet *sheet, double zoom)
    {
        m_publication = publication;
        m_job = job;
        m_hasSheet = sheet != nullptr;
        if (sheet)
            m_sheet = *sheet;
        m_zoom = zoom;
        updateSize();
        update();
    }

    double effectiveZoom() const
    {
        if (!m_hasSheet || m_sheet.paperSize.isEmpty())
            return 1.0;
        if (m_zoom > 0)
            return m_zoom;
        const QSize room = parentWidget() ? parentWidget()->size() - QSize(48, 48)
                                          : size();
        return qMax(0.05, qMin(room.width() / m_sheet.paperSize.width(),
                               room.height() / m_sheet.paperSize.height()));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        if (!m_hasSheet || !m_publication || m_sheet.paperSize.isEmpty())
            return;

        const double zoom = effectiveZoom();
        const QSizeF paper = m_sheet.paperSize * zoom;
        const QRectF at(QPointF((width() - paper.width()) / 2.0,
                                (height() - paper.height()) / 2.0),
                        paper);

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 60));
        painter.drawRect(at.translated(3, 3));
        painter.setBrush(Qt::white);
        painter.drawRect(at);

        painter.save();
        painter.translate(at.topLeft());
        painter.scale(zoom, zoom);
        painter.setClipRect(QRectF(QPointF(0, 0), m_sheet.paperSize));
        Out::paintSheet(painter, m_publication, m_job, m_sheet);
        painter.restore();

        // The trim, as a hairline the operator can see and the press cannot.
        // It is the one thing drawn here that is not ink.
        painter.setBrush(Qt::NoBrush);
        QPen trim(QColor(0x2b, 0x7a, 0xd4, 160));
        trim.setStyle(Qt::DashLine);
        trim.setCosmetic(true);
        painter.setPen(trim);
        painter.drawRect(QRectF(at.topLeft() + m_sheet.sheetRect.topLeft() * zoom,
                                m_sheet.sheetRect.size() * zoom));
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        update();
    }

private:
    void updateSize()
    {
        if (!m_hasSheet || m_sheet.paperSize.isEmpty()) {
            setMinimumSize(1, 1);
            return;
        }
        if (m_zoom > 0) {
            const QSizeF paper = m_sheet.paperSize * m_zoom;
            setMinimumSize(qCeil(paper.width()) + 48, qCeil(paper.height()) + 48);
        } else {
            setMinimumSize(1, 1);
        }
    }

    const Doc::Publication *m_publication = nullptr;
    Out::Job m_job;
    Out::Sheet m_sheet;
    bool m_hasSheet = false;
    double m_zoom = 0;
};

namespace {

QToolBar *makeBar(const QString &id, const QString &title, QWidget *parent)
{
    auto *bar = new QToolBar(title, parent);
    bar->setObjectName(id);
    bar->setMovable(false);
    bar->setIconSize(QSize(16, 16));
    return bar;
}

} // namespace

PrintPreview::PrintPreview(QWidget *parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("printPreview"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    buildToolBars();
    // §14.27's top row, in its order: Imposition, Page Marks, Margins,
    // Printer, and the merge toolbar which is hidden until there is a merge.
    auto *top = new QWidget(this);
    auto *topRow = new QHBoxLayout(top);
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(0);
    for (const QString &id : {QStringLiteral("preview.imposition"),
                              QStringLiteral("preview.page-marks"),
                              QStringLiteral("preview.margins"),
                              QStringLiteral("preview.printer"),
                              QStringLiteral("preview.merge")})
        topRow->addWidget(m_bars.value(id));
    topRow->addStretch();
    layout->addWidget(top);

    auto *middle = new QHBoxLayout;
    middle->setContentsMargins(0, 0, 0, 0);
    m_thumbnails = new QListWidget(this);
    m_thumbnails->setObjectName(QStringLiteral("previewThumbnails"));
    m_thumbnails->setViewMode(QListView::IconMode);
    m_thumbnails->setIconSize(QSize(72, 72));
    m_thumbnails->setFixedWidth(104);
    m_thumbnails->setMovement(QListView::Static);
    m_thumbnails->setResizeMode(QListView::Adjust);
    m_thumbnails->hide();
    middle->addWidget(m_thumbnails);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("previewScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_view = new SheetView(m_scroll);
    m_scroll->setWidget(m_view);
    middle->addWidget(m_scroll, 1);
    layout->addLayout(middle, 1);

    layout->addWidget(m_bars.value(QStringLiteral("preview.navigation")));

    connect(m_thumbnails, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!m_updating && row >= 0)
            setCurrentSheet(row);
    });
}

void PrintPreview::buildToolBars()
{
    // --- Imposition ---
    auto *imposition = makeBar(QStringLiteral("preview.imposition"),
                               QStringLiteral("Imposition"), this);
    m_impositionMode = new QComboBox(imposition);
    m_impositionMode->setObjectName(QStringLiteral("previewImposition"));
    // The named setups rather than the bare modes: at print time the page size
    // is already decided, so "Business card" and "Label" are the question a
    // person has, and the grid behind them is the paper's arithmetic.
    for (const Doc::Impose::Preset &preset : Doc::Impose::printPresets())
        m_impositionMode->addItem(preset.name, preset.id);
    // No label in front of it: the five bars share one row (§14.27) and on a
    // laptop that row is about a thousand pixels, which is not enough for
    // five labels as well as their controls. The control that matters most
    // is this one, so it is the one that keeps its room.
    m_impositionMode->setToolTip(QStringLiteral("How the pages are laid onto the sheet"));
    m_impositionMode->setMaximumWidth(150);
    imposition->addWidget(m_impositionMode);

    m_sheet = new QComboBox(imposition);
    m_sheet->setObjectName(QStringLiteral("previewSheet"));
    // The sheet is every setup's business — a booklet's, a tiled poster's and
    // a ganged card's alike — so it has no slot of its own to hide.
    m_sheet->addItem(QStringLiteral("Sheet as set up"), QVariant::fromValue(QSizeF()));
    for (const auto &choice : Doc::Impose::sheetChoices())
        m_sheet->addItem(choice.first, QVariant::fromValue(choice.second));
    m_sheet->setToolTip(QStringLiteral("The sheet of paper the pages are imposed onto"));
    m_sheet->setMaximumWidth(150);
    imposition->addWidget(m_sheet);

    // The option controls. Each one belongs to some of the setups and to none
    // of the others, which is what §14.27 means by the Imposition toolbar's
    // contents changing with the mode. The *action* a toolbar makes for a
    // widget is what carries its visibility; hiding the widget itself leaves
    // the toolbar's own slot behind, which is an empty gap where a control
    // used to be.
    const auto slot = [imposition](QWidget *widget, const QString &name) {
        QAction *action = imposition->addWidget(widget);
        action->setObjectName(name);
        return action;
    };
    const auto millimetres = [imposition](const QString &name, double most,
                                          const QString &prefix, const QString &tip) {
        auto *box = new QDoubleSpinBox(imposition);
        box->setObjectName(name);
        box->setRange(0, most);
        box->setDecimals(1);
        box->setPrefix(prefix);
        box->setSuffix(QStringLiteral(" mm"));
        box->setToolTip(tip);
        return box;
    };

    m_across = new QSpinBox(imposition);
    m_across->setObjectName(QStringLiteral("previewAcross"));
    m_across->setRange(1, 20);
    m_across->setPrefix(QStringLiteral("× "));
    m_across->setToolTip(QStringLiteral("How many across the sheet"));
    m_acrossAction = slot(m_across, QStringLiteral("previewAcrossSlot"));
    m_down = new QSpinBox(imposition);
    m_down->setObjectName(QStringLiteral("previewDown"));
    m_down->setRange(1, 20);
    m_down->setPrefix(QStringLiteral("↓ "));
    m_down->setToolTip(QStringLiteral("How many down the sheet"));
    m_downAction = slot(m_down, QStringLiteral("previewDownSlot"));

    m_gapX = millimetres(QStringLiteral("previewGapX"), 100, QStringLiteral("↔ "),
                         QStringLiteral("The gap between the columns"));
    m_gapXAction = slot(m_gapX, QStringLiteral("previewGapXSlot"));
    m_gapY = millimetres(QStringLiteral("previewGapY"), 100, QStringLiteral("↕ "),
                         QStringLiteral("The gap between the rows"));
    m_gapYAction = slot(m_gapY, QStringLiteral("previewGapYSlot"));

    m_skip = new QSpinBox(imposition);
    m_skip->setObjectName(QStringLiteral("previewSkip"));
    m_skip->setRange(0, 400);
    m_skip->setPrefix(QStringLiteral("skip "));
    m_skip->setToolTip(QStringLiteral("Leave this many regions of the first sheet empty — "
                                      "the label sheet already partly peeled off"));
    m_skipAction = slot(m_skip, QStringLiteral("previewSkipSlot"));

    m_overlap = millimetres(QStringLiteral("previewOverlap"), 200, QStringLiteral("⇥ "),
                            QStringLiteral("How much each tile overlaps the one before "
                                           "it, to butt them together"));
    m_overlapAction = slot(m_overlap, QStringLiteral("previewOverlapSlot"));
    m_bars.insert(imposition->objectName(), imposition);

    // --- Page Marks ---
    auto *marks = makeBar(QStringLiteral("preview.page-marks"), QStringLiteral("Page Marks"),
                          this);
    const auto markAction = [this, marks](const QString &name, const QString &text,
                                          bool *field) {
        auto *action = marks->addAction(text);
        action->setObjectName(name);
        action->setCheckable(true);
        connect(action, &QAction::toggled, this, [this, field](bool on) {
            *field = on;
            if (!m_updating)
                rebuildSheets();
        });
        return action;
    };
    // Short labels for the same reason the Imposition bar has no label: five
    // toolbars share one row. The tooltip is the long name.
    markAction(QStringLiteral("previewMarkCrop"), QStringLiteral("Crop"), &m_job.marks.crop)
        ->setToolTip(QStringLiteral("Crop marks"));
    markAction(QStringLiteral("previewMarkRegistration"), QStringLiteral("Reg"),
               &m_job.marks.registration)
        ->setToolTip(QStringLiteral("Registration targets"));
    markAction(QStringLiteral("previewMarkColourBars"), QStringLiteral("Bars"),
               &m_job.marks.colourBars)
        ->setToolTip(QStringLiteral("Colour bars"));
    markAction(QStringLiteral("previewMarkInformation"), QStringLiteral("Info"),
               &m_job.marks.pageInformation)
        ->setToolTip(QStringLiteral("Page information"));
    markAction(QStringLiteral("previewMarkBleed"), QStringLiteral("Bleed"),
               &m_job.marks.bleedMarks)
        ->setToolTip(QStringLiteral("Bleed marks"));
    m_bars.insert(marks->objectName(), marks);

    // --- Margins ---
    auto *margins = makeBar(QStringLiteral("preview.margins"), QStringLiteral("Margins"),
                            this);
    auto *bleed = margins->addAction(QStringLiteral("Bleed area"));
    bleed->setObjectName(QStringLiteral("previewPrintBleed"));
    bleed->setToolTip(QStringLiteral("Print the bleed area as well as the page"));
    bleed->setCheckable(true);
    connect(bleed, &QAction::toggled, this, [this](bool on) {
        m_job.printBleed = on;
        if (!m_updating)
            rebuildSheets();
    });
    auto *fit = margins->addAction(QStringLiteral("Fit"));
    fit->setObjectName(QStringLiteral("previewFitToSheet"));
    fit->setToolTip(QStringLiteral("Shrink each sheet to fit the paper"));
    fit->setCheckable(true);
    connect(fit, &QAction::toggled, this, [this](bool on) {
        m_job.fitToSheet = on;
        if (!m_updating)
            rebuildSheets();
    });
    m_bars.insert(margins->objectName(), margins);

    // --- Printer ---
    auto *printer = makeBar(QStringLiteral("preview.printer"), QStringLiteral("Printer"),
                            this);
    m_printer = new QComboBox(printer);
    m_printer->setObjectName(QStringLiteral("previewPrinter"));
    for (const QPrinterInfo &info : QPrinterInfo::availablePrinters())
        m_printer->addItem(info.printerName(), info.printerName());
    if (m_printer->count() == 0) {
        m_printer->addItem(QStringLiteral("No printer"));
        m_printer->setEnabled(false);
    }
    m_printer->setMaximumWidth(140);
    m_printer->setToolTip(QStringLiteral("Which printer"));
    printer->addWidget(m_printer);
    m_colour = new QComboBox(printer);
    m_colour->setObjectName(QStringLiteral("previewColour"));
    for (int i = 0; i < 4; ++i)
        m_colour->addItem(Out::colourOutputName(Out::ColourOutput(i)), i);
    m_colour->setMaximumWidth(140);
    m_colour->setToolTip(QStringLiteral("Composite, or one sheet per plate"));
    printer->addWidget(m_colour);
    m_plate = new QComboBox(printer);
    m_plate->setObjectName(QStringLiteral("previewPlate"));
    m_plate->setMaximumWidth(120);
    m_plate->setToolTip(QStringLiteral("Which plate to show"));
    printer->addWidget(m_plate);
    auto *print = printer->addAction(QStringLiteral("Print"));
    print->setObjectName(QStringLiteral("previewPrint"));
    connect(print, &QAction::triggered, this, [this] { Q_EMIT printRequested(m_job); });
    auto *publish = printer->addAction(QStringLiteral("Publish PDF"));
    publish->setObjectName(QStringLiteral("previewPublish"));
    connect(publish, &QAction::triggered, this, [this] { Q_EMIT publishRequested(m_job); });
    m_bars.insert(printer->objectName(), printer);

    // --- Mail and Photo Merge, hidden until there is a merge ---
    auto *merge = makeBar(QStringLiteral("preview.merge"),
                          QStringLiteral("Mail and Photo Merge"), this);
    merge->addWidget(new QLabel(QStringLiteral(" Record "), merge));
    m_record = new QSpinBox(merge);
    m_record->setObjectName(QStringLiteral("previewRecord"));
    m_record->setRange(1, 1);
    merge->addWidget(m_record);
    auto *allRecords = merge->addAction(QStringLiteral("All records"));
    allRecords->setObjectName(QStringLiteral("previewAllRecords"));
    allRecords->setCheckable(true);
    allRecords->setChecked(true);
    merge->hide();
    m_bars.insert(merge->objectName(), merge);

    connect(m_record, &QSpinBox::valueChanged, this, [this, allRecords](int value) {
        if (m_updating)
            return;
        allRecords->setChecked(false);
        m_job.mergeRecord = value - 1;
        rebuildSheets();
    });
    connect(allRecords, &QAction::toggled, this, [this](bool on) {
        if (m_updating)
            return;
        m_job.mergeRecord = on ? -1 : m_record->value() - 1;
        rebuildSheets();
    });

    // --- the bottom row: navigation, zoom, thumbnails, Close ---
    auto *navigation = makeBar(QStringLiteral("preview.navigation"),
                               QStringLiteral("Navigation"), this);
    auto *first = navigation->addAction(QStringLiteral("|◀"));
    first->setObjectName(QStringLiteral("previewFirst"));
    auto *previous = navigation->addAction(QStringLiteral("◀"));
    previous->setObjectName(QStringLiteral("previewPrevious"));
    m_sheetNumber = new QSpinBox(navigation);
    m_sheetNumber->setObjectName(QStringLiteral("previewSheetNumber"));
    m_sheetNumber->setRange(1, 1);
    navigation->addWidget(m_sheetNumber);
    auto *next = navigation->addAction(QStringLiteral("▶"));
    next->setObjectName(QStringLiteral("previewNext"));
    auto *last = navigation->addAction(QStringLiteral("▶|"));
    last->setObjectName(QStringLiteral("previewLast"));
    navigation->addSeparator();
    m_caption = new QLabel(navigation);
    m_caption->setObjectName(QStringLiteral("previewCaption"));
    navigation->addWidget(m_caption);
    navigation->addSeparator();
    auto *zoomOut = navigation->addAction(QStringLiteral("−"));
    zoomOut->setObjectName(QStringLiteral("previewZoomOut"));
    auto *zoomFit = navigation->addAction(QStringLiteral("Fit"));
    zoomFit->setObjectName(QStringLiteral("previewZoomFit"));
    auto *zoomIn = navigation->addAction(QStringLiteral("+"));
    zoomIn->setObjectName(QStringLiteral("previewZoomIn"));
    auto *thumbnails = navigation->addAction(QStringLiteral("Thumbnails"));
    thumbnails->setObjectName(QStringLiteral("previewShowThumbnails"));
    thumbnails->setCheckable(true);
    auto *close = navigation->addAction(QStringLiteral("Close Preview"));
    close->setObjectName(QStringLiteral("previewClose"));
    m_bars.insert(navigation->objectName(), navigation);

    connect(first, &QAction::triggered, this, [this] { setCurrentSheet(0); });
    connect(previous, &QAction::triggered, this, [this] { setCurrentSheet(m_current - 1); });
    connect(next, &QAction::triggered, this, [this] { setCurrentSheet(m_current + 1); });
    connect(last, &QAction::triggered, this,
            [this] { setCurrentSheet(m_sheets.size() - 1); });
    connect(m_sheetNumber, &QSpinBox::valueChanged, this, [this](int value) {
        if (!m_updating)
            setCurrentSheet(value - 1);
    });
    connect(zoomOut, &QAction::triggered, this, [this] {
        m_zoom = qMax(0.05, (m_zoom > 0 ? m_zoom : m_view->effectiveZoom()) / 1.25);
        setCurrentSheet(m_current);
    });
    connect(zoomIn, &QAction::triggered, this, [this] {
        m_zoom = qMin(8.0, (m_zoom > 0 ? m_zoom : m_view->effectiveZoom()) * 1.25);
        setCurrentSheet(m_current);
    });
    connect(zoomFit, &QAction::triggered, this, [this] {
        m_zoom = 0;
        setCurrentSheet(m_current);
    });
    connect(thumbnails, &QAction::toggled, this, [this](bool on) {
        m_thumbnails->setVisible(on);
        if (on)
            refreshThumbnails();
    });
    connect(close, &QAction::triggered, this, [this] { Q_EMIT closed(); });

    // Choosing a setup, or the paper it is imposed onto, re-works the options
    // it computes for itself — the grid a card gangs up in is the paper's
    // arithmetic, so new paper means a new grid. Typing in an option afterwards
    // keeps it.
    const auto setupChosen = [this] {
        if (m_updating)
            return;
        showImpositionDefaults();
        readImpositionBar();
        refreshImpositionBar();
        rebuildSheets();
    };
    connect(m_impositionMode, &QComboBox::currentIndexChanged, this,
            [setupChosen] { setupChosen(); });
    connect(m_sheet, &QComboBox::currentIndexChanged, this, [setupChosen] { setupChosen(); });

    const auto optionChanged = [this] {
        if (m_updating)
            return;
        readImpositionBar();
        rebuildSheets();
    };
    connect(m_across, &QSpinBox::valueChanged, this, [optionChanged] { optionChanged(); });
    connect(m_down, &QSpinBox::valueChanged, this, [optionChanged] { optionChanged(); });
    connect(m_skip, &QSpinBox::valueChanged, this, [optionChanged] { optionChanged(); });
    for (QDoubleSpinBox *box : {m_gapX, m_gapY, m_overlap})
        connect(box, &QDoubleSpinBox::valueChanged, this, [optionChanged] { optionChanged(); });
    connect(m_colour, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        m_job.colour = Out::ColourOutput(m_colour->currentData().toInt());
        rebuildSheets();
    });
    connect(m_plate, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        const QString plate = m_plate->currentData().toString();
        m_job.plates = plate.isEmpty() ? QStringList() : QStringList{plate};
        rebuildSheets();
    });
}

void PrintPreview::setPublication(Doc::Publication *publication, const Out::Job &job)
{
    m_publication = publication;
    m_job = job;
    m_current = 0;
    m_zoom = 0;

    m_updating = true;
    for (const auto &pair : QVector<QPair<QString, bool>>{
             {QStringLiteral("previewMarkCrop"), job.marks.crop},
             {QStringLiteral("previewMarkRegistration"), job.marks.registration},
             {QStringLiteral("previewMarkColourBars"), job.marks.colourBars},
             {QStringLiteral("previewMarkInformation"), job.marks.pageInformation},
             {QStringLiteral("previewMarkBleed"), job.marks.bleedMarks},
             {QStringLiteral("previewPrintBleed"), job.printBleed},
             {QStringLiteral("previewFitToSheet"), job.fitToSheet}}) {
        if (auto *action = findChild<QAction *>(pair.first))
            action->setChecked(pair.second);
    }
    // The Imposition toolbar opens showing the imposition the job already has,
    // which for a publication set up as a booklet or a sheet of cards is that
    // publication's own.
    const Doc::Impose::Setup setup =
        publication ? job.impositionFor(publication) : Doc::Impose::Setup();
    const int preset = m_impositionMode->findData(Doc::Impose::presetIdFor(setup));
    m_impositionMode->setCurrentIndex(qMax(0, preset));
    const int sheet = m_sheet->findData(QVariant::fromValue(setup.sheetSize));
    m_sheet->setCurrentIndex(qMax(0, sheet));
    m_across->setValue(qMax(1, setup.across));
    m_down->setValue(qMax(1, setup.down));
    m_gapX->setValue(Units::fromPoints(setup.gapX, Units::Unit::Millimetres));
    m_gapY->setValue(Units::fromPoints(setup.gapY, Units::Unit::Millimetres));
    m_skip->setValue(setup.skip);
    m_overlap->setValue(Units::fromPoints(setup.overlap, Units::Unit::Millimetres));
    m_colour->setCurrentIndex(int(job.colour));

    m_plate->clear();
    m_plate->addItem(QStringLiteral("Every plate"), QString());
    if (publication)
        for (const QString &plate : publication->plates())
            m_plate->addItem(plate, plate);

    // The merge toolbar is hidden by default and appears when there is a
    // merge to step through, which is what §14.27 specifies.
    const int records = Out::mergeRecordCount(publication);
    m_bars.value(QStringLiteral("preview.merge"))->setVisible(records > 0);
    m_record->setRange(1, qMax(1, records));
    m_updating = false;

    refreshImpositionBar();
    rebuildSheets();
}

Doc::Impose::Preset PrintPreview::currentPreset() const
{
    const Doc::Impose::Preset *preset =
        Doc::Impose::printPreset(m_impositionMode->currentData().toString());
    return preset ? *preset : Doc::Impose::Preset();
}

void PrintPreview::refreshImpositionBar()
{
    // The Imposition toolbar's own contents change with the mode, which is
    // what makes it a context toolbar by another name (§14.27).
    const Doc::Impose::Mode mode = currentPreset().mode;
    const bool grid = mode == Doc::Impose::Mode::NUp || mode == Doc::Impose::Mode::StepRepeat;
    m_acrossAction->setVisible(grid);
    m_downAction->setVisible(grid);
    m_gapXAction->setVisible(grid);
    m_gapYAction->setVisible(grid);
    m_skipAction->setVisible(grid);
    m_overlapAction->setVisible(mode == Doc::Impose::Mode::Tiled);
}

void PrintPreview::showImpositionDefaults()
{
    const Doc::Impose::Preset preset = currentPreset();
    // Tiling is the one imposition that cannot work a sheet out for itself —
    // a poster has no idea what paper it is being cut up onto — so choosing it
    // with no sheet named chooses the default paper rather than failing.
    if (preset.mode == Doc::Impose::Mode::Tiled && m_sheet->currentIndex() == 0
        && impositionSheet().isEmpty()) {
        const int a4 = m_sheet->findData(QVariant::fromValue(
            QSizeF(Units::pointsFrom(210, Units::Unit::Millimetres),
                   Units::pointsFrom(297, Units::Unit::Millimetres))));
        if (a4 >= 0) {
            m_updating = true;
            m_sheet->setCurrentIndex(a4);
            m_updating = false;
        }
    }

    const Doc::Impose::Setup setup = Doc::Impose::setupFor(
        preset, m_publication ? m_publication->setup().size() : QSizeF(), impositionSheet());
    m_updating = true;
    m_across->setValue(qMax(1, setup.across));
    m_down->setValue(qMax(1, setup.down));
    m_gapX->setValue(Units::fromPoints(setup.gapX, Units::Unit::Millimetres));
    m_gapY->setValue(Units::fromPoints(setup.gapY, Units::Unit::Millimetres));
    m_overlap->setValue(Units::fromPoints(setup.overlap, Units::Unit::Millimetres));
    m_skip->setValue(0);
    m_updating = false;
}

void PrintPreview::readImpositionBar()
{
    Doc::Impose::Setup setup = Doc::Impose::setupFor(
        currentPreset(), m_publication ? m_publication->setup().size() : QSizeF(),
        impositionSheet());
    // The controls, not the preset's defaults: the preset wrote those into the
    // controls when it was chosen and a person may have typed over them since.
    setup.across = m_across->value();
    setup.down = m_down->value();
    setup.gapX = Units::pointsFrom(m_gapX->value(), Units::Unit::Millimetres);
    setup.gapY = Units::pointsFrom(m_gapY->value(), Units::Unit::Millimetres);
    setup.skip = m_skip->value();
    setup.overlap = Units::pointsFrom(m_overlap->value(), Units::Unit::Millimetres);
    m_job.imposition = setup;
    m_job.overrideImposition = true;
}

QSizeF PrintPreview::impositionSheet() const
{
    const QSizeF chosen = m_sheet->currentData().toSizeF();
    if (!chosen.isEmpty())
        return chosen;
    // "Sheet as set up" is the publication's own, which a plain publication
    // does not have — and then the setup works one out or says it cannot.
    return m_publication ? m_publication->setup().impositionSetup().sheetSize : QSizeF();
}

void PrintPreview::rebuildSheets()
{
    if (!m_publication) {
        m_sheets.clear();
        m_merged.reset();
        m_shown = nullptr;
        m_view->setSheet(nullptr, m_job, nullptr, m_zoom);
        updateCaption();
        return;
    }
    // The merge happens here, once, so the sheet list and the ink are both
    // of the merged publication. A preview of the template would show
    // «Name» where the printer will put a name.
    m_merged.reset();
    m_shown = Out::printable(m_publication, m_job, &m_merged);
    m_sheets = Out::sheets(m_shown, m_job);
    m_current = qBound(0, m_current, qMax(0, m_sheets.size() - 1));

    m_updating = true;
    m_sheetNumber->setRange(1, qMax(1, m_sheets.size()));
    m_sheetNumber->setValue(m_current + 1);
    m_updating = false;

    m_view->setSheet(m_shown, m_job,
                     m_sheets.isEmpty() ? nullptr : &m_sheets[m_current], m_zoom);
    updateCaption();
    if (m_thumbnails->isVisible())
        refreshThumbnails();
}

void PrintPreview::setCurrentSheet(int index)
{
    if (m_sheets.isEmpty())
        return;
    m_current = qBound(0, index, m_sheets.size() - 1);
    m_updating = true;
    m_sheetNumber->setValue(m_current + 1);
    if (m_thumbnails->isVisible())
        m_thumbnails->setCurrentRow(m_current);
    m_updating = false;
    m_view->setSheet(m_shown, m_job, &m_sheets[m_current], m_zoom);
    updateCaption();
}

QString PrintPreview::caption() const
{
    return m_caption->text();
}

void PrintPreview::updateCaption()
{
    if (m_sheets.isEmpty()) {
        // An imposition that will not work produces no sheets, and so does an
        // empty page range. Saying "nothing to print" to someone who has just
        // asked for four cards across a sheet three fit on is telling them the
        // wrong thing.
        const QString why = Out::impositionError(m_shown, m_job);
        m_caption->setText(why.isEmpty()
                               ? QStringLiteral("Nothing to print")
                               : QStringLiteral("Cannot impose: %1").arg(why));
        return;
    }
    const Out::Sheet &sheet = m_sheets.at(m_current);
    m_caption->setText(QStringLiteral("Sheet %1 of %2 · %3 · %4 × %5 mm")
                           .arg(m_current + 1)
                           .arg(m_sheets.size())
                           .arg(sheet.label)
                           .arg(sheet.paperSize.width() / 72.0 * 25.4, 0, 'f', 0)
                           .arg(sheet.paperSize.height() / 72.0 * 25.4, 0, 'f', 0));
}

QImage PrintPreview::renderSheet(int index, int width) const
{
    if (!m_shown || index < 0 || index >= m_sheets.size())
        return {};
    const Out::Sheet &sheet = m_sheets.at(index);
    if (sheet.paperSize.isEmpty())
        return {};
    const double zoom = width / sheet.paperSize.width();
    QImage image(qMax(1, int(sheet.paperSize.width() * zoom)),
                 qMax(1, int(sheet.paperSize.height() * zoom)), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(zoom, zoom);
    Out::paintSheet(painter, m_shown, m_job, sheet);
    painter.end();
    return image;
}

void PrintPreview::refreshThumbnails()
{
    m_updating = true;
    m_thumbnails->clear();
    for (int i = 0; i < m_sheets.size(); ++i) {
        const QImage image = renderSheet(i, 72);
        auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(image)),
                                         QString::number(i + 1), m_thumbnails);
        item->setToolTip(m_sheets.at(i).label);
    }
    m_thumbnails->setCurrentRow(m_current);
    m_updating = false;
}

QToolBar *PrintPreview::toolBar(const QString &id) const
{
    return m_bars.value(id);
}

void PrintPreview::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Escape:
        Q_EMIT closed();
        return;
    case Qt::Key_PageDown:
    case Qt::Key_Right:
        setCurrentSheet(m_current + 1);
        return;
    case Qt::Key_PageUp:
    case Qt::Key_Left:
        setCurrentSheet(m_current - 1);
        return;
    case Qt::Key_Home:
        setCurrentSheet(0);
        return;
    case Qt::Key_End:
        setCurrentSheet(m_sheets.size() - 1);
        return;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

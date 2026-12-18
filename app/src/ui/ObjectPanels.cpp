#include "ObjectPanels.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "PanelCensus.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

using Doc::PageObject;
using Doc::Publication;

namespace {

/** A spin box that reads and writes the publication's own unit. The
 *  publication keeps points and the panel shows millimetres; this is the only
 *  place in the two panels that knows it.
 *
 *  It no longer takes a name: `PanelCensus::wire` names what it connects from
 *  the specification's own label (JAN-632), so an id of our own beside it would
 *  be the second convention that made a census impossible here before. */
QDoubleSpinBox *measureBox(QWidget *parent, double low = -100000, double high = 100000)
{
    auto *box = new QDoubleSpinBox(parent);
    box->setRange(low, high);
    box->setDecimals(2);
    box->setKeyboardTracking(false);
    box->setMinimumWidth(Tokens::px(QStringLiteral("spin"), 72));
    return box;
}

/** @a run is §11.3's label for the whole run of buttons this one belongs to,
 *  which is what the hint is keyed under: *Left* means "by their left edges" in
 *  the Horizontal run and "spaced evenly from the left" in Distribute Across,
 *  and the member label on its own cannot say which (JAN-726). */
QToolButton *iconToggle(QWidget *parent, const QString &label, const QString &icon,
                        const QString &run = {})
{
    auto *b = new QToolButton(parent);
    b->setToolTip(run.isEmpty() ? Hints::tipFor(label) : Hints::tipForMember(run, label));
    b->setProperty("specLabel", label);
    b->setCheckable(true);
    b->setAutoRaise(true);
    const QIcon loaded = Icons::icon(icon);
    if (loaded.isNull())
        b->setText(label.left(1));
    else
        b->setIcon(loaded);
    const int size = Tokens::px(QStringLiteral("btn"), 26);
    b->setFixedSize(size, size);
    return b;
}

/** The Relative To runs, in the order §11.3 lists them. */
const char *const kTransformReferences[] = {"Page", "Spread", "Margins", "Frame",
                                            "Previous Position"};
const char *const kAlignReferences[] = {"Selection", "Page",         "Spread",
                                        "Margins",   "First Object", "Last Object"};

/** The panel ids the census counts these two against — §11.3's own. */
const QLatin1String kTransform("transform");
const QLatin1String kAlign("align");

/** §11.3 calls the four fields and the aspect lock one control, so they share
 *  its name and keep their own tails. */
const QLatin1String kPositionAndSize("Position and Size");

} // namespace

// --------------------------------------------------------------- Transform ---

TransformPanel::TransformPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:transform"));
    build();
}

void TransformPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    // Pressing Return in a field applies it, which is what a numeric field in
    // a panel has to do: nobody types a position and then goes looking for a
    // button. Wiring it is also what claims it for the census, so the two are
    // one call and a field cannot be built without being accounted for.
    const auto applyOnReturn = [this](QDoubleSpinBox *box, const QString &label) {
        return PanelCensus::wire(box, kTransform, label, &QDoubleSpinBox::editingFinished, this,
                                 [this] {
                                     if (!m_refreshing)
                                         apply();
                                 });
    };

    // Position and size: a 2 × 2 with the aspect lock between the size pair,
    // which is the shape §11.3 specifies.
    auto *grid = new QGridLayout;
    grid->setSpacing(2);
    m_x = applyOnReturn(measureBox(this),
                        PanelCensus::part(kPositionAndSize, QStringLiteral("X")));
    m_y = applyOnReturn(measureBox(this),
                        PanelCensus::part(kPositionAndSize, QStringLiteral("Y")));
    m_width = applyOnReturn(measureBox(this, 0.01, 100000),
                            PanelCensus::part(kPositionAndSize, QStringLiteral("Width")));
    m_height = applyOnReturn(measureBox(this, 0.01, 100000),
                             PanelCensus::part(kPositionAndSize, QStringLiteral("Height")));
    m_lockAspect = iconToggle(this, QStringLiteral("Lock Aspect"),
                              QStringLiteral("obj-lock-aspect"));
    // The fifth part of Position and Size, and a read claim rather than a
    // connection: the lock is a modifier on what Apply does with the width and
    // height, so toggling it is not meant to move anything by itself.
    PanelCensus::claimRead(m_lockAspect, kTransform,
                           PanelCensus::part(kPositionAndSize, QStringLiteral("Lock Aspect")),
                           QStringLiteral("apply() reads it to decide whether height "
                                          "follows width"));
    m_lockAspect->setChecked(true);
    grid->addWidget(new QLabel(QStringLiteral("X"), this), 0, 0);
    grid->addWidget(m_x, 0, 1);
    grid->addWidget(new QLabel(QStringLiteral("Y"), this), 0, 2);
    grid->addWidget(m_y, 0, 3);
    grid->addWidget(new QLabel(QStringLiteral("W"), this), 1, 0);
    grid->addWidget(m_width, 1, 1);
    grid->addWidget(new QLabel(QStringLiteral("H"), this), 1, 2);
    grid->addWidget(m_height, 1, 3);
    grid->addWidget(m_lockAspect, 1, 4);
    layout->addLayout(grid);

    // The nine-point reference: which corner, edge or centre X and Y describe.
    auto *anchor = new QGridLayout;
    anchor->setSpacing(1);
    static const char *const names[9] = {"Top Left",    "Top",    "Top Right",
                                         "Left",        "Centre", "Right",
                                         "Bottom Left", "Bottom", "Bottom Right"};
    for (int i = 0; i < 9; ++i) {
        m_reference[i] = new QToolButton(this);
        m_reference[i]->setToolTip(QLatin1String(names[i]));
        m_reference[i]->setCheckable(true);
        m_reference[i]->setAutoRaise(true);
        m_reference[i]->setFixedSize(14, 14);
        m_reference[i]->setChecked(i == m_referencePoint);
        // Nine buttons, one specified control: each carries Reference Point's
        // name with its own corner after it, and all nine have to be claimed
        // before the control is.
        PanelCensus::wire(m_reference[i], kTransform,
                          PanelCensus::part(QStringLiteral("Reference Point"),
                                            QLatin1String(names[i])),
                          &QToolButton::clicked, this, [this, i] {
                              m_referencePoint = i;
                              for (int k = 0; k < 9; ++k)
                                  m_reference[k]->setChecked(k == i);
                              refresh();
                          });
        anchor->addWidget(m_reference[i], i / 3, i % 3);
    }
    auto *anchorRow = new QHBoxLayout;
    anchorRow->addWidget(new QLabel(QStringLiteral("Reference"), this));
    anchorRow->addLayout(anchor);
    anchorRow->addStretch(1);
    layout->addLayout(anchorRow);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(2);
    m_rotation = applyOnReturn(measureBox(this, -360, 360), QStringLiteral("Rotation"));
    m_rotation->setSuffix(QStringLiteral("°"));
    m_shearX = applyOnReturn(measureBox(this, -89, 89), QStringLiteral("Shear X"));
    m_shearX->setSuffix(QStringLiteral("°"));
    m_shearY = applyOnReturn(measureBox(this, -89, 89), QStringLiteral("Shear Y"));
    m_shearY->setSuffix(QStringLiteral("°"));
    m_scaleX = applyOnReturn(measureBox(this, 10, 1000), QStringLiteral("Scale X"));
    m_scaleX->setSuffix(QStringLiteral("%"));
    m_scaleY = applyOnReturn(measureBox(this, 10, 1000), QStringLiteral("Scale Y"));
    m_scaleY->setSuffix(QStringLiteral("%"));
    m_relativeTo = new QComboBox(this);
    for (const char *name : kTransformReferences)
        m_relativeTo->addItem(QLatin1String(name));
    // Unlike Align's, this Relative To *is* connected: the panel's numbers are
    // measured from whatever it names, so changing it has to re-read them.
    PanelCensus::wire(m_relativeTo, kTransform, QStringLiteral("Relative To"),
                      &QComboBox::currentIndexChanged, this, &TransformPanel::refresh);
    m_guide = measureBox(this);

    form->addRow(QStringLiteral("Rotation"), m_rotation);
    form->addRow(QStringLiteral("Shear X"), m_shearX);
    form->addRow(QStringLiteral("Shear Y"), m_shearY);
    form->addRow(QStringLiteral("Scale X"), m_scaleX);
    form->addRow(QStringLiteral("Scale Y"), m_scaleY);
    form->addRow(QStringLiteral("Relative To"), m_relativeTo);
    form->addRow(QStringLiteral("Guide"), m_guide);
    layout->addLayout(form);

    auto *buttons = new QHBoxLayout;
    auto *applyButton = PanelCensus::wire(new QPushButton(QStringLiteral("Apply"), this),
                                          kTransform, QStringLiteral("Apply"),
                                          &QPushButton::clicked, this, &TransformPanel::apply);
    auto *resetButton = PanelCensus::wire(new QPushButton(QStringLiteral("Reset"), this),
                                          kTransform, QStringLiteral("Reset"),
                                          &QPushButton::clicked, this, &TransformPanel::refresh);
    buttons->addWidget(applyButton);
    buttons->addWidget(resetButton);
    layout->addLayout(buttons);
    layout->addStretch(1);

    PanelCensus::wire(m_guide, kTransform, QStringLiteral("Guide Position"),
                      &QDoubleSpinBox::editingFinished, this, [this] {
                          if (m_refreshing || !m_publication || !m_undo || !m_canvas)
                              return;
                          const QStringList guides = m_canvas->guideSelection();
                          if (guides.isEmpty())
                              return;
                          m_undo->begin();
                          for (const QString &id : guides)
                              m_publication->moveGuide(
                                  id, Units::pointsFrom(m_guide->value(), m_publication->unit(),
                                                        m_publication->scale()));
                          m_undo->commit(QStringLiteral("Move Guide"));
                          m_undo->breakMerge();
                      });
}

void TransformPanel::setPublication(Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        connect(m_publication, &Publication::changed, this, &TransformPanel::refresh);
        connect(m_publication, &Publication::currentPageChanged, this,
                &TransformPanel::refresh);
    }
    refresh();
}

void TransformPanel::setCanvas(CanvasView *canvas)
{
    if (m_canvas)
        m_canvas->disconnect(this);
    m_canvas = canvas;
    if (m_canvas) {
        connect(m_canvas, &CanvasView::selectionChanged, this, &TransformPanel::refresh);
        connect(m_canvas, &CanvasView::guideSelectionChanged, this, &TransformPanel::refresh);
    }
    refresh();
}

QStringList TransformPanel::selection() const
{
    return m_canvas ? m_canvas->selection() : QStringList();
}

QRectF TransformPanel::selectionBox() const
{
    const QStringList ids = selection();
    if (!m_publication || ids.isEmpty())
        return {};
    // One object shows its *own* box, not the box its rotation sweeps out:
    // a 200 × 100 rectangle turned 30° is still 200 × 100, and a panel that
    // said otherwise would resize it every time it was applied.
    if (ids.size() == 1) {
        if (const PageObject *o = m_publication->object(ids.first()))
            return o->box.normalized();
    }
    return m_publication->boundsOf(ids);
}

QRectF TransformPanel::reference() const
{
    if (!m_publication)
        return {};
    const Doc::PageSetup setup = m_publication->setup();
    switch (m_relativeTo->currentIndex()) {
    case 1: // Spread
        return m_publication->alignmentRect(selection(), Publication::AlignTo::Spread);
    case 2: // Margins
        return setup.marginRect();
    case 3: { // Frame — the text frame the selection is anchored in, if any
        for (const QString &id : selection()) {
            const PageObject *o = m_publication->object(id);
            if (!o || !o->anchor.isAnchored())
                continue;
            const QString frame = m_publication->story(o->anchor.storyId)
                ? m_publication->story(o->anchor.storyId)->frames.value(0)
                : QString();
            const Publication::FrameSite site = m_publication->frameSite(frame);
            if (site.found)
                return site.box;
        }
        return QRectF(0, 0, setup.width, setup.height);
    }
    case 4: // Previous Position
        return m_previous.isNull() ? QRectF(0, 0, setup.width, setup.height) : m_previous;
    case 0:
    default:
        break;
    }
    return QRectF(0, 0, setup.width, setup.height);
}

QPointF TransformPanel::referencePoint(const QRectF &box) const
{
    const double x[3] = {box.left(), box.center().x(), box.right()};
    const double y[3] = {box.top(), box.center().y(), box.bottom()};
    return QPointF(x[m_referencePoint % 3], y[m_referencePoint / 3]);
}

void TransformPanel::refresh()
{
    if (!m_publication)
        return;
    m_refreshing = true;
    const QSignalBlocker blockers[] = {
        QSignalBlocker(m_x),      QSignalBlocker(m_y),       QSignalBlocker(m_width),
        QSignalBlocker(m_height), QSignalBlocker(m_rotation), QSignalBlocker(m_shearX),
        QSignalBlocker(m_shearY), QSignalBlocker(m_scaleX),  QSignalBlocker(m_scaleY),
        QSignalBlocker(m_guide),
    };
    Q_UNUSED(blockers);

    const Units::Unit unit = m_publication->unit();
    const QString suffix = QStringLiteral(" ") + Units::suffix(unit);
    for (QDoubleSpinBox *box : {m_x, m_y, m_width, m_height, m_guide}) {
        box->setSuffix(suffix);
        box->setDecimals(Units::decimals(unit));
    }

    const QStringList ids = selection();
    const bool any = !ids.isEmpty();
    for (QDoubleSpinBox *w : {m_x, m_y, m_width, m_height, m_rotation, m_shearX, m_shearY,
                              m_scaleX, m_scaleY})
        w->setEnabled(any);
    m_lockAspect->setEnabled(any);

    if (any) {
        const QRectF box = selectionBox();
        const QRectF against = reference();
        const QPointF at = referencePoint(box) - against.topLeft();
        // Parity A's publication scale: the panel is where a measurement is
        // read and typed, so a 1:50 drawing's numbers are the drawing's.
        const double drawing = m_publication->scale();
        m_x->setValue(Units::fromPoints(at.x(), unit, drawing));
        m_y->setValue(Units::fromPoints(at.y(), unit, drawing));
        m_width->setValue(Units::fromPoints(box.width(), unit, drawing));
        m_height->setValue(Units::fromPoints(box.height(), unit, drawing));
        const PageObject *first = m_publication->object(ids.first());
        m_rotation->setValue(first ? first->rotation : 0.0);
        m_shearX->setValue(first ? first->shearX : 0.0);
        m_shearY->setValue(first ? first->shearY : 0.0);
        m_previous = box;
    }
    // Scale is always a fresh 100%: it is an operation and not a property, so
    // leaving the last value in the field would apply it twice.
    m_scaleX->setValue(100.0);
    m_scaleY->setValue(100.0);

    const QStringList guides = m_canvas ? m_canvas->guideSelection() : QStringList();
    m_guide->setEnabled(!guides.isEmpty());
    if (!guides.isEmpty()) {
        if (const Doc::Guide *g = m_publication->guide(guides.first()))
            m_guide->setValue(Units::fromPoints(g->position, unit, m_publication->scale()));
    }
    m_refreshing = false;
}

void TransformPanel::apply()
{
    if (!m_publication || !m_undo)
        return;
    const QStringList ids = selection();
    if (ids.isEmpty())
        return;

    const Units::Unit unit = m_publication->unit();
    const QRectF box = selectionBox();
    const QRectF against = reference();

    // Where the reference point is being asked to go, and how much bigger the
    // selection is being asked to be — the two together are one operation, so
    // they are one undo entry.
    const double drawing = m_publication->scale();
    const QPointF want(against.left() + Units::pointsFrom(m_x->value(), unit, drawing),
                       against.top() + Units::pointsFrom(m_y->value(), unit, drawing));
    const QPointF delta = want - referencePoint(box);

    double width =
        Units::pointsFrom(m_width->value(), unit, drawing) * m_scaleX->value() / 100.0;
    double height =
        Units::pointsFrom(m_height->value(), unit, drawing) * m_scaleY->value() / 100.0;
    if (m_lockAspect->isChecked() && box.width() > 0 && box.height() > 0) {
        // The field the user actually changed wins, which is the one that no
        // longer matches the selection.
        const double aspect = box.width() / box.height();
        if (!qFuzzyCompare(width + 1.0, box.width() + 1.0))
            height = width / aspect;
        else if (!qFuzzyCompare(height + 1.0, box.height() + 1.0))
            width = height * aspect;
    }
    const double sx = box.width() > 0 ? width / box.width() : 1.0;
    const double sy = box.height() > 0 ? height / box.height() : 1.0;

    m_undo->begin();
    for (const QString &id : ids) {
        const PageObject *current = m_publication->object(id);
        if (!current || current->locked)
            continue;
        PageObject next = *current;
        if (!qFuzzyCompare(sx, 1.0) || !qFuzzyCompare(sy, 1.0)) {
            next.box = QRectF(box.left() + (current->box.left() - box.left()) * sx,
                              box.top() + (current->box.top() - box.top()) * sy,
                              current->box.width() * sx, current->box.height() * sy);
            next.scaleGeometry(sx, sy);
        }
        next.box.translate(delta);
        next.rotation = m_rotation->value();
        next.shearX = m_shearX->value();
        next.shearY = m_shearY->value();
        m_publication->updateObject(next);
    }
    m_undo->commit(QStringLiteral("Transform"));
    m_undo->breakMerge();
    refresh();
}

// ------------------------------------------------------------------- Align ---

AlignPanel::AlignPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("panel:align"));
    build();
}

void AlignPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);   // the panel body inset
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    // @a control is the label §11.3 gives the whole run and @a title the words
    // beside it on screen; the two differ for the distributions, where the
    // specification says Distribute Horizontally and the panel says Across.
    // Each of the three buttons carries @a control's name with its own
    // alignment after it, so all three have to be claimed before the run is.
    const auto run = [this, &layout](const QString &title, const QString &control,
                                     const QStringList &labels, const QStringList &icons,
                                     QToolButton **into) {
        auto *row = new QHBoxLayout;
        row->setSpacing(1);
        row->addWidget(new QLabel(title, this));
        for (int i = 0; i < labels.size(); ++i) {
            into[i] = iconToggle(this, labels.at(i), icons.at(i), control);
            // One of each run at a time, and clicking the chosen one again
            // clears it — so "align left and top" and "align left only" are
            // both sayable.
            PanelCensus::wire(into[i], kAlign, PanelCensus::part(control, labels.at(i)),
                              &QToolButton::clicked, this, [into, i] {
                                  for (int k = 0; k < 3; ++k) {
                                      if (k != i)
                                          into[k]->setChecked(false);
                                  }
                              });
            row->addWidget(into[i]);
        }
        row->addStretch(1);
        layout->addLayout(row);
    };

    run(QStringLiteral("Horizontal"), QStringLiteral("Horizontal"),
        {QStringLiteral("Left Edges"), QStringLiteral("Centres"), QStringLiteral("Right Edges")},
        {QStringLiteral("align-left"), QStringLiteral("align-hcentre"),
         QStringLiteral("align-right")},
        m_horizontal);
    run(QStringLiteral("Vertical"), QStringLiteral("Vertical"),
        {QStringLiteral("Top Edges"), QStringLiteral("Middles"),
         QStringLiteral("Bottom Edges")},
        {QStringLiteral("align-top"), QStringLiteral("align-vcentre"),
         QStringLiteral("align-bottom")},
        m_vertical);
    run(QStringLiteral("Distribute Across"), QStringLiteral("Distribute Horizontally"),
        {QStringLiteral("Left"), QStringLiteral("Centre"), QStringLiteral("Right")},
        {QStringLiteral("align-dist-left"), QStringLiteral("align-dist-centre"),
         QStringLiteral("align-dist-right")},
        m_distributeH);
    run(QStringLiteral("Distribute Down"), QStringLiteral("Distribute Vertically"),
        {QStringLiteral("Top"), QStringLiteral("Middle"), QStringLiteral("Bottom")},
        {QStringLiteral("align-dist-top"), QStringLiteral("align-dist-middle"),
         QStringLiteral("align-dist-bottom")},
        m_distributeV);

    auto *evenly = new QHBoxLayout;
    auto *across = PanelCensus::wire(
        new QPushButton(QStringLiteral("Space Across"), this), kAlign,
        QStringLiteral("Space Evenly Across"), &QPushButton::clicked, this,
        [this] { spaceEvenly(Qt::Horizontal); });
    auto *down = PanelCensus::wire(
        new QPushButton(QStringLiteral("Space Down"), this), kAlign,
        QStringLiteral("Space Evenly Down"), &QPushButton::clicked, this,
        [this] { spaceEvenly(Qt::Vertical); });
    evenly->addWidget(across);
    evenly->addWidget(down);
    layout->addLayout(evenly);

    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(2);
    m_spacing = measureBox(this, -1, 100000);
    m_spacing->setSpecialValueText(QStringLiteral("Even"));
    m_spacing->setValue(-1);
    // A read claim: the gap is what Space Evenly Across and Down are told to
    // leave, so typing one is not meant to move anything until a button is
    // pressed.
    PanelCensus::claimRead(m_spacing, kAlign, QStringLiteral("Spacing"),
                           QStringLiteral("spaceEvenly() reads it as the gap to leave"));
    m_relativeTo = new QComboBox(this);
    for (const char *name : kAlignReferences)
        m_relativeTo->addItem(QLatin1String(name));
    // Also a read claim, and the one that needed the most thought. relativeTo()
    // reads it for Apply, for the Arrange menu's alignments and for the two
    // Space buttons, so it does reach the document and is not inert. What it
    // does *not* do is re-run refresh() — and refresh() reads it to decide
    // whether the panel is enabled at all, so a single object cannot be aligned
    // to the page from this panel. That is JAN-667, and a read claim is the
    // honest reading of this control rather than a cover for it.
    PanelCensus::claimRead(m_relativeTo, kAlign, QStringLiteral("Relative To"),
                           QStringLiteral("relativeTo() reads it for Apply, the Arrange menu "
                                          "and both Space buttons"));
    m_includePage = new QCheckBox(QStringLiteral("Include Page"), this);
    form->addRow(QStringLiteral("Spacing"), m_spacing);
    form->addRow(QStringLiteral("Relative To"), m_relativeTo);
    form->addRow(QString(), m_includePage);
    layout->addLayout(form);

    auto *applyButton = PanelCensus::wire(new QPushButton(QStringLiteral("Apply"), this), kAlign,
                                          QStringLiteral("Apply"), &QPushButton::clicked, this,
                                          [this] { apply(); });
    layout->addWidget(applyButton);
    layout->addStretch(1);

    PanelCensus::wire(m_includePage, kAlign, QStringLiteral("Include Page"), &QCheckBox::toggled,
                      this, [this](bool on) {
                          // Including the page is the same question as
                          // "relative to what", so the two controls are kept
                          // honest with each other rather than allowed to
                          // contradict.
                          if (on && m_relativeTo->currentIndex() == 0)
                              m_relativeTo->setCurrentIndex(1);
                          else if (!on && m_relativeTo->currentIndex() == 1)
                              m_relativeTo->setCurrentIndex(0);
                      });
}

void AlignPanel::setPublication(Publication *publication, Doc::UndoStack *undo)
{
    m_publication = publication;
    m_undo = undo;
    refresh();
}

QStringList AlignPanel::selection() const
{
    return m_canvas ? m_canvas->selection() : QStringList();
}

Publication::AlignTo AlignPanel::relativeTo() const
{
    switch (m_relativeTo->currentIndex()) {
    case 1:
        return Publication::AlignTo::Page;
    case 2:
        return Publication::AlignTo::Spread;
    case 3:
        return Publication::AlignTo::Margins;
    case 4:
        return Publication::AlignTo::FirstObject;
    case 5:
        return Publication::AlignTo::LastObject;
    case 0:
    default:
        break;
    }
    return Publication::AlignTo::Selection;
}

void AlignPanel::refresh()
{
    const bool any = selection().size() > 1 || m_relativeTo->currentIndex() > 0;
    setEnabled(m_publication && !selection().isEmpty() && any);
}

int AlignPanel::run(const QString &name, const std::function<int()> &body)
{
    if (!m_publication || !m_undo || selection().isEmpty())
        return 0;
    m_undo->begin();
    const int moved = body();
    if (moved > 0) {
        m_undo->commit(name);
        m_undo->breakMerge();
    } else {
        m_undo->abandon();
    }
    return moved;
}

int AlignPanel::alignTo(Publication::AlignEdge edge)
{
    const QStringList ids = selection();
    return run(QStringLiteral("Align Objects"),
               [this, ids, edge] { return m_publication->alignObjects(ids, edge, relativeTo()); });
}

int AlignPanel::spaceEvenly(Qt::Orientation axis)
{
    const QStringList ids = selection();
    const double spacing = m_spacing->value() < 0
        ? -1.0
        : Units::pointsFrom(m_spacing->value(), m_publication->unit(),
                            m_publication->scale());
    return run(axis == Qt::Horizontal ? QStringLiteral("Space Evenly Across")
                                      : QStringLiteral("Space Evenly Down"),
               [this, ids, axis, spacing] {
                   return m_publication->distributeObjects(ids, axis, relativeTo(), spacing);
               });
}

int AlignPanel::centreOnPage()
{
    const QStringList ids = selection();
    return run(QStringLiteral("Centre on Page"), [this, ids] {
        // The *selection* goes to the middle of the page, keeping the objects'
        // places within it. Aligning each object's centre to the page's would
        // stack them all on top of one another, which is what Align ▸ Centres
        // Horizontally relative to the page means and is a different command.
        const QRectF page(0, 0, m_publication->setup().width, m_publication->setup().height);
        const QRectF box = m_publication->boundsOf(ids);
        if (box.isNull())
            return 0;
        return m_publication->moveObjects(ids, page.center() - box.center());
    });
}

int AlignPanel::apply()
{
    if (!m_publication || !m_undo)
        return 0;
    const QStringList ids = selection();
    if (ids.isEmpty())
        return 0;

    static const Publication::AlignEdge horizontal[3] = {
        Publication::AlignEdge::Left, Publication::AlignEdge::HorizontalCentre,
        Publication::AlignEdge::Right};
    static const Publication::AlignEdge vertical[3] = {
        Publication::AlignEdge::Top, Publication::AlignEdge::VerticalCentre,
        Publication::AlignEdge::Bottom};
    static const Publication::DistributeBy by[3] = {Publication::DistributeBy::LeadingEdges,
                                                    Publication::DistributeBy::Centres,
                                                    Publication::DistributeBy::TrailingEdges};

    return run(QStringLiteral("Align Objects"), [&] {
        int moved = 0;
        for (int i = 0; i < 3; ++i) {
            if (m_horizontal[i]->isChecked())
                moved += m_publication->alignObjects(ids, horizontal[i], relativeTo());
            if (m_vertical[i]->isChecked())
                moved += m_publication->alignObjects(ids, vertical[i], relativeTo());
            if (m_distributeH[i]->isChecked())
                moved += m_publication->distributeObjects(ids, Qt::Horizontal, relativeTo(),
                                                          -1.0, by[i]);
            if (m_distributeV[i]->isChecked())
                moved += m_publication->distributeObjects(ids, Qt::Vertical, relativeTo(), -1.0,
                                                          by[i]);
        }
        return moved;
    });
}

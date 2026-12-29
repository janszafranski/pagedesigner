#include "ColourPanels.h"

#include "../asset/BrandKit.h"

#include "../Hints.h"
#include "../IconLoader.h"
#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "../pic/Texture.h"
#include "CanvasView.h"
#include "Paint.h"
#include "PanelCensus.h"
#include "Render.h"
#include "ScreenColour.h"
#include "TextEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QJsonDocument>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

using Doc::PageObject;
using Doc::Publication;

namespace {

// A panel body sits this far inside its own edge, on all four sides. It is
// --space-4 and not --space-3 because DESIGN-TOKENS §5.1 assigns --space-4 to
// "panel body padding" and the panels were using the rung below it: Jan asked
// on 10 December for the air round a panel to be wider, which is spacing rather
// than a thicker line (JAN-450).
int pad()
{
    return Tokens::px(QStringLiteral("space-4"), 8);
}

/** @a run names the run of buttons @a label belongs to, where it belongs to
 *  one — §11.3's Cap, Join, Alignment and Type. A member label is not unique
 *  in this window: *Round* is a cap and a join, *Solid* is a fill category and
 *  a transparency kind, and each wants its own sentence (JAN-726).
 *
 *  It no longer takes a panel id and no longer names the button:
 *  `PanelCensus::wire` names what it connects, from the specification's own
 *  label, so the name and the claim cannot disagree (JAN-632). */
QToolButton *panelButton(QWidget *parent, const QString &label, const QString &icon,
                         bool checkable = false, const QString &run = {})
{
    auto *b = new QToolButton(parent);
    Hints::seat(b, label,
                run.isEmpty() ? Hints::tipFor(label) : Hints::tipForMember(run, label));
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    const QIcon loaded = Icons::icon(icon);
    if (loaded.isNull())
        b->setText(label.left(2));
    else
        b->setIcon(loaded);
    const int size = Tokens::px(QStringLiteral("btn"), 26);
    b->setFixedSize(size, size);
    return b;
}

QDoubleSpinBox *numberBox(QWidget *parent, double low, double high,
                          const QString &suffix = QString())
{
    auto *box = new QDoubleSpinBox(parent);
    box->setRange(low, high);
    box->setDecimals(2);
    box->setKeyboardTracking(false);
    if (!suffix.isEmpty())
        box->setSuffix(suffix);
    return box;
}

QWidget *labelled(QWidget *parent, const QString &text, QWidget *control)
{
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    auto *label = new QLabel(text, row);
    label->setMinimumWidth(72);
    layout->addWidget(label);
    layout->addWidget(control, 1);
    return row;
}

/** The panel ids the census counts these six against — §11.3's own. */
const QLatin1String kColour("colour");
const QLatin1String kSwatches("swatches");
const QLatin1String kLine("line");
const QLatin1String kTransparency("transparency");
const QLatin1String kStyles("styles");
const QLatin1String kSchemes("schemes");

/** The controls §11.3 counts as one and these panels build as several, so the
 *  widgets share the control's name and keep their own tails. Every part has to
 *  be claimed before the control is, which is the only safe direction: an
 *  unconnected member of a run must not be able to ride in on its wired
 *  neighbours. */
const QLatin1String kTarget("Target");
const QLatin1String kChannels("Channels");
const QLatin1String kCategory("Category");
const QLatin1String kCap("Cap");
const QLatin1String kJoin("Join");
const QLatin1String kAlignment("Alignment");
const QLatin1String kType("Type");
const QLatin1String kSchemeColours("Scheme Colours");

/** A run of radio-like toggles, exclusive by hand — which is what the
 *  specification's `radio` is. */
void makeExclusive(QToolButton **buttons, int count)
{
    for (int i = 0; i < count; ++i) {
        QToolButton *b = buttons[i];
        QObject::connect(b, &QToolButton::clicked, b, [buttons, count, i] {
            for (int j = 0; j < count; ++j)
                buttons[j]->setChecked(j == i);
        });
    }
}

} // namespace

// ------------------------------------------------------------------- base ---

ColourPanelBase::Target ColourPanelBase::s_target = ColourPanelBase::Target::Fill;

QList<ColourPanelBase *> ColourPanelBase::s_panels;

ColourPanelBase::ColourPanelBase(QWidget *parent)
    : QWidget(parent)
{
    s_panels.append(this);
}

ColourPanelBase::~ColourPanelBase()
{
    s_panels.removeOne(this);
}

void ColourPanelBase::setPublication(Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    m_publication = publication;
    m_undo = undo;
    if (m_publication) {
        connect(m_publication, &Publication::changed, this,
                &ColourPanelBase::scheduleRefresh);
        connect(m_publication, &Publication::currentPageChanged, this,
                &ColourPanelBase::scheduleRefresh);
    }
    refresh();
}

void ColourPanelBase::setCanvas(CanvasView *canvas)
{
    if (m_canvas)
        m_canvas->disconnect(this);
    m_canvas = canvas;
    if (m_canvas) {
        connect(m_canvas, &CanvasView::selectionChanged, this,
                &ColourPanelBase::followSelection);
        connect(m_canvas, &CanvasView::selectionChanged, this,
                &ColourPanelBase::scheduleRefresh);
    }
    refresh();
}

void ColourPanelBase::followSelection()
{
    if (!m_publication)
        return;
    const QStringList ids = selection();
    if (ids.isEmpty())
        return;
    bool allText = true;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o || !Doc::isTextual(o->type) || o->field != Doc::Field::None) {
            allText = false;
            break;
        }
    }
    if (allText && s_target == Target::Fill)
        setTarget(Target::Text);
    else if (!allText && s_target == Target::Text)
        setTarget(Target::Fill);
}

QHBoxLayout *ColourPanelBase::buildTargetSwitch(const QString &panel)
{
    auto *row = new QHBoxLayout;
    row->setSpacing(2);
    static const struct {
        const char *label;
        const char *icon;
        Target target;
    } kinds[] = {
        {"Fill", "tool-fill", Target::Fill},
        {"Line", "attr-line-colour", Target::Line},
        {"Text", "text-bold", Target::Text},
    };
    for (int i = 0; i < 3; ++i) {
        const QString label = QString::fromLatin1(kinds[i].label);
        QToolButton *b = panelButton(this, label, QString::fromLatin1(kinds[i].icon), true,
                                     kTarget);
        // Words, not four bare icons: the switch decides where every colour
        // on the panel goes, and an unlabelled one is how a red box came out
        // of a click meant for a red letter (JAN-1027). Text only, because an
        // icon beside each word pushed Swap off a 258px group.
        b->setText(label);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setMinimumWidth(0);
        b->setMaximumWidth(QWIDGETSIZE_MAX);
        b->setChecked(s_target == kinds[i].target);
        m_targetButton[i] = b;
        row->addWidget(b);
        const Target target = kinds[i].target;
        PanelCensus::wire(b, panel, PanelCensus::part(kTarget, label), &QToolButton::clicked,
                          this, [this, target] {
                              setTarget(target);
                              // A second click on the armed one would untick it.
                              syncTargetSwitch();
                          });
    }
    return row;
}

void ColourPanelBase::syncTargetSwitch()
{
    for (int i = 0; i < 3; ++i) {
        if (m_targetButton[i])
            m_targetButton[i]->setChecked(int(s_target) == i);
    }
}

void ColourPanelBase::setTarget(Target target)
{
    if (s_target == target)
        return;
    s_target = target;
    for (ColourPanelBase *panel : std::as_const(s_panels))
        panel->syncTargetSwitch();
    Q_EMIT targetChanged();
    refresh();
}

void ColourPanelBase::scheduleRefresh()
{
    if (m_refreshQueued)
        return;
    m_refreshQueued = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_refreshQueued = false;
            refresh();
        },
        Qt::QueuedConnection);
}

bool ColourPanelBase::shouldRefresh()
{
    if (isVisible())
        return true;
    m_stale = true;
    return false;
}

void ColourPanelBase::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_stale) {
        m_stale = false;
        refresh();
    }
}

QStringList ColourPanelBase::selection() const
{
    return m_canvas ? m_canvas->selection() : QStringList();
}

Ink::Context ColourPanelBase::inkContext() const
{
    return m_publication ? m_publication->inkContext() : Ink::Context();
}

bool ColourPanelBase::run(const QString &name, const std::function<bool()> &body)
{
    if (!m_publication || !m_undo)
        return false;
    m_undo->begin();
    const bool changed = body();
    if (!changed) {
        m_undo->abandon();
        return false;
    }
    m_undo->commit(name);
    m_undo->breakMerge();
    return true;
}

bool ColourPanelBase::applyColour(const Ink::Colour &colour)
{
    return applyToTarget(m_publication, m_undo, m_canvas, colour, true);
}

bool ColourPanelBase::applyToTarget(Doc::Publication *publication, Doc::UndoStack *undo,
                                    CanvasView *canvas, const Ink::Colour &colour,
                                    bool pixels)
{
    if (!publication || !undo)
        return false;
    const auto run = [undo](const QString &name, const std::function<bool()> &body) {
        undo->begin();
        if (!body()) {
            undo->abandon();
            return false;
        }
        undo->commit(name);
        undo->breakMerge();
        return true;
    };
    const QStringList selection = canvas ? canvas->selection() : QStringList();

    // The text target: the caret's selection when there is a caret, which is
    // the text editor's business; otherwise the whole story of every selected
    // text object, which is what PagePlus does with a colour picked for a
    // selected artistic text object (JAN-1027).
    if (s_target == Target::Text) {
        Text::CharFormat format;
        format.colour = colour;
        TextEditor *text = canvas ? canvas->textEditor() : nullptr;
        if (text && text->isActive()) {
            text->applyCharFormat(format, QStringLiteral("Text Colour"));
            return true;
        }
        const QStringList stories = publication->storiesOfTextObjects(selection);
        if (stories.isEmpty())
            return false;
        return run(QStringLiteral("Text Colour"), [publication, &stories, &format] {
            return publication->applyCharFormatToStories(stories, format) > 0;
        });
    }

    // Marching ants on a picture: the colour goes onto the pixels inside
    // them, which is what a colour picked with part of a photograph selected
    // means (JAN-1047). Not for the Eyedropper, whose pick is often from
    // inside those very ants: the ants are left alone, and the selection
    // they are on is not recoloured either (JAN-1067).
    if (canvas && canvas->hasPixelSelection()) {
        if (s_target == Target::Fill && pixels)
            return canvas->fillPixelSelection(colour);
        if (!pixels)
            return false;
    }

    const bool fill = s_target == Target::Fill;
    if (selection.isEmpty()) {
        // Nothing selected: the colour is what the next shape is drawn with,
        // the same pending fill and line the drawing bars set (JAN-1107). Not
        // a document change, so no undo entry.
        if (!canvas)
            return false;
        if (fill) {
            canvas->setToolFill(colour.isSet() ? Ink::Fill::solid(colour) : Ink::Fill::none());
        } else {
            Ink::Stroke line = canvas->toolLine();
            line.fill = colour.isSet() ? Ink::Fill::solid(colour) : Ink::Fill::none();
            if (colour.isSet() && line.style == Ink::LineStyle::None)
                line.style = Ink::LineStyle::Single;
            canvas->setToolLine(line, CanvasView::LineField::Colour);
        }
        return true;
    }
    if (fill && canvas)
        canvas->explainHiddenFill(selection);
    return run(fill ? QStringLiteral("Fill Colour") : QStringLiteral("Line Colour"),
               [publication, &selection, &colour, fill] {
                   return (fill ? publication->setObjectFillColour(selection, colour)
                                : publication->setObjectLineColour(selection, colour))
                       > 0;
               });
}

QIcon ColourPanelBase::swatch(const Ink::Colour &colour, int size) const
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor shown = Ink::display(colour, inkContext());
    if (shown.isValid()) {
        p.setBrush(shown);
        p.setPen(QColor(0, 0, 0, 60));
        p.drawRect(0, 0, size - 1, size - 1);
    } else {
        // No colour is not white: the diagonal is the convention for it, and
        // it is the only way a swatch can say "nothing" at all.
        p.setBrush(Qt::white);
        p.setPen(QColor(0, 0, 0, 60));
        p.drawRect(0, 0, size - 1, size - 1);
        p.setPen(QPen(QColor(200, 60, 60), 1.5));
        p.drawLine(1, size - 2, size - 2, 1);
    }
    // A spot ink and a scheme slot are marked, as X9 marks them, so a swatch
    // that is a reference does not look like a colour.
    if (colour.space == Ink::Space::Spot || colour.space == Ink::Space::Scheme) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawEllipse(QPointF(size - 4.0, 4.0), 2.2, 2.2);
        p.setPen(QPen(QColor(30, 30, 30, 200), 1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(size - 4.0, 4.0), 2.2, 2.2);
    }
    p.end();
    return QIcon(pixmap);
}

QIcon ColourPanelBase::fillSwatch(const Ink::Fill &fill, int size) const
{
    if (fill.type == Ink::FillType::Solid || fill.isNone())
        return swatch(fill.colour(), size);

    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF box(0, 0, size, size);
    p.setPen(Qt::NoPen);
    p.fillRect(box, Paint::brushFor(fill, box, inkContext(), m_publication));
    p.setPen(QColor(0, 0, 0, 60));
    p.setBrush(Qt::NoBrush);
    p.drawRect(0, 0, size - 1, size - 1);
    p.end();
    return QIcon(pixmap);
}

// -------------------------------------------------------- the rainbow block ---

SpectrumBlock::SpectrumBlock(QWidget *parent)
    : QWidget(parent)
{
    // Tall enough to aim at. Below about this the bottom half is a few pixels
    // of near-black and the block stops being a way to reach a colour.
    setMinimumHeight(140);
    setCursor(Qt::CrossCursor);
    Hints::seat(this, QStringLiteral("Spectrum"),
                Hints::tipFor(QStringLiteral("Spectrum")));
}

QColor SpectrumBlock::colourAt(const QPoint &point) const
{
    const double across = qBound(0.0, double(point.x()) / qMax(1, width() - 1), 1.0);
    const double down = qBound(0.0, double(point.y()) / qMax(1, height() - 1), 1.0);
    // The hue gradient ends on the red it began with, so the right-hand edge
    // wraps to 0 rather than being a 360 no colour model accepts.
    const int hue = qRound(across * 360.0) % 360;
    // White is laid over the top half and black under the bottom, so above the
    // middle the saturation comes in and below it the value goes out. The
    // middle row is the pure hue, which is what both overlays reach zero on.
    const double saturation = qMin(1.0, 2.0 * down);
    const double value = qMin(1.0, 2.0 - 2.0 * down);
    return QColor::fromHsvF(hue / 360.0, saturation, value);
}

void SpectrumBlock::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect box = rect();
    QLinearGradient hue(box.topLeft(), box.topRight());
    for (int i = 0; i <= 6; ++i)
        hue.setColorAt(i / 6.0, QColor::fromHsv((i * 60) % 360, 255, 255));
    p.fillRect(box, hue);
    QLinearGradient white(box.topLeft(), box.bottomLeft());
    white.setColorAt(0.0, QColor(255, 255, 255, 255));
    white.setColorAt(0.5, QColor(255, 255, 255, 0));
    p.fillRect(box, white);
    QLinearGradient black(box.topLeft(), box.bottomLeft());
    black.setColorAt(0.5, QColor(0, 0, 0, 0));
    black.setColorAt(1.0, QColor(0, 0, 0, 255));
    p.fillRect(box, black);
    p.setPen(QPen(palette().color(QPalette::Mid), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(box.adjusted(0, 0, -1, -1));
}

void SpectrumBlock::mousePressEvent(QMouseEvent *event)
{
    m_last = colourAt(event->position().toPoint());
    Q_EMIT moved(m_last);
}

void SpectrumBlock::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() == Qt::NoButton)
        return;
    m_last = colourAt(event->position().toPoint());
    Q_EMIT moved(m_last);
}

void SpectrumBlock::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_last.isValid()) // a release that began somewhere else
        return;
    m_last = colourAt(event->position().toPoint());
    Q_EMIT chosen(m_last);
}

// ----------------------------------------------------------------- Colour ---

QVector<Ink::Colour> InkColourPanel::s_picked;

InkColourPanel::InkColourPanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:colour"));
    build();
    refresh();
}

void InkColourPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    // The target: the overlapping line and fill swatches of §11.3, plus the
    // text one X9 has beside them, and the X that swaps the pair.
    //
    // All four are parts of the one specified control. §11.3's Target reads
    // "overlapping line and fill swatches, 28px, click to target, X to swap",
    // so the X belongs to it; the text target is X9's and is counted in for the
    // same reason a part may only ever make the claim harder — four widgets to
    // claim where the specification itemises two is the safe direction.
    QHBoxLayout *targets = buildTargetSwitch(kColour);
    m_swap = panelButton(this, QStringLiteral("Swap"), QStringLiteral("act-swap-all"));
    targets->addWidget(m_swap);
    targets->addStretch(1);
    layout->addLayout(targets);
    PanelCensus::wire(m_swap, kColour, PanelCensus::part(kTarget, QStringLiteral("Swap")),
                      &QToolButton::clicked, this, [this] {
        // X9's X: swap the object's line and fill. A real operation on the
        // document and not a change of what is armed.
        const QStringList ids = selection();
        if (ids.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Swap Line and Fill"), [this, &ids] {
            int changed = 0;
            for (const QString &id : ids) {
                const PageObject *o = m_publication->object(id);
                if (!o)
                    continue;
                PageObject edited = *o;
                const Ink::Fill was = edited.fill;
                edited.fill = edited.line.fill;
                edited.line.fill = was;
                if (edited.line.fill.isSet() && edited.line.width <= 0)
                    edited.line.width = 1.0;
                m_publication->updateObject(edited);
                ++changed;
            }
            return changed > 0;
        });
    });

    m_model = new QComboBox(this);
    for (Ink::Space space : {Ink::Space::Rgb, Ink::Space::Cmyk, Ink::Space::Hsl,
                             Ink::Space::Grey, Ink::Space::Registration})
        m_model->addItem(Ink::spaceName(space), int(space));
    m_model->setCurrentIndex(1);
    layout->addWidget(labelled(this, QStringLiteral("Model"), m_model));
    // Picking a model **converts** the colour already held; it does not
    // reinterpret the numbers in the boxes beside it. That distinction was the
    // whole of JAN-805: unconnected, this drop-down left the rows reading
    // `C M Y K` 0…100 after RGB was picked, and `fromFields()` then read the
    // next edit of `C = 60` as `rgb(60/255, …)` — the colour applied to the
    // selection was not the one on screen.
    //
    // `setColour()` is the whole handler, because it already does both halves:
    // `showModel()` relabels, recounts and re-maxes the rows, and the refill
    // puts the converted colour's own numbers in them. It also re-derives the
    // drop-down from the colour's space, which is why the conversion has to
    // happen first — hand it the unconverted colour and the drop-down snaps
    // straight back to the model it was on.
    PanelCensus::wire(m_model, kColour, QStringLiteral("Model"),
                      &QComboBox::currentIndexChanged, this, [this](int) {
                          if (updating())
                              return;
                          const Ink::Space space = Ink::Space(m_model->currentData().toInt());
                          // Nothing to convert when the target has no colour:
                          // `Ink::display()` answers `None` with an invalid
                          // QColor, which would read as black and turn "no
                          // fill" into solid ink. Reshape the rows and stop.
                          if (!m_colour.isSet()) {
                              showModel(space);
                              return;
                          }
                          // Resolved through display() first: a spot ink and a
                          // scheme slot have no channels of their own to
                          // convert, so picking a process model for one is a
                          // flatten to its appearance.
                          setColour(Ink::inSpace(Ink::display(m_colour, inkContext()), space,
                                                 m_colour.tint));
                      });

    // The channels: four rows, each a spin box and a slider, shown or hidden
    // by the model.
    for (int i = 0; i < 4; ++i) {
        auto *row = new QWidget(this);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(4);
        m_channelLabel[i] = new QLabel(row);
        m_channelLabel[i]->setMinimumWidth(24);
        m_channel[i] = numberBox(row, 0, 360);
        m_channelSlider[i] = new QSlider(Qt::Horizontal, row);
        m_channelSlider[i]->setRange(0, 1000);
        rowLayout->addWidget(m_channelLabel[i]);
        rowLayout->addWidget(m_channel[i]);
        rowLayout->addWidget(m_channelSlider[i], 1);
        layout->addWidget(row);
        // The row holder keeps an id of its own rather than a part name: it is
        // the thing `showModel()` shows and hides and not a control anybody
        // uses, so naming it under Channels would add a ninth widget the census
        // would then want a claim for.
        row->setObjectName(QStringLiteral("panel:colour:channelRow%1").arg(i + 1));

        // Eight widgets for the one specified control, and §11.3 counts them as
        // "3, 4, 3 or 1 spin plus slider, per model" — so all eight carry the
        // Channels name and all eight have to be claimed before it is.
        PanelCensus::wire(m_channel[i], kColour,
                          PanelCensus::part(kChannels,
                                            QStringLiteral("Channel %1").arg(i + 1)),
                          &QDoubleSpinBox::valueChanged, this, [this, i](double v) {
                              if (updating())
                                  return;
                              const QSignalBlocker block(m_channelSlider[i]);
                              m_channelSlider[i]->setValue(
                                  int(v / m_channel[i]->maximum() * 1000));
                              fieldsChanged();
                          });
        PanelCensus::wire(m_channelSlider[i], kColour,
                          PanelCensus::part(kChannels,
                                            QStringLiteral("Slider %1").arg(i + 1)),
                          &QSlider::valueChanged, this, [this, i](int v) {
                              if (updating())
                                  return;
                              const QSignalBlocker block(m_channel[i]);
                              m_channel[i]->setValue(v / 1000.0 * m_channel[i]->maximum());
                              fieldsChanged();
                          });
    }

    m_hex = new QLineEdit(this);
    m_hex->setPlaceholderText(QStringLiteral("#rrggbb"));
    layout->addWidget(labelled(this, QStringLiteral("Hex"), m_hex));
    PanelCensus::wire(m_hex, kColour, QStringLiteral("Hex"), &QLineEdit::editingFinished,
                      this, [this] {
                          if (updating())
                              return;
                          const QColor c(m_hex->text().trimmed());
                          if (c.isValid())
                              setColour(Ink::Colour::fromQColor(c));
                      });

    m_tint = numberBox(this, -100, 100, QStringLiteral("%"));
    layout->addWidget(labelled(this, QStringLiteral("Tint"), m_tint));
    PanelCensus::wire(m_tint, kColour, QStringLiteral("Tint"),
                      &QDoubleSpinBox::valueChanged, this, [this] {
                          if (!updating())
                              fieldsChanged();
                      });

    m_spot = new QCheckBox(QStringLiteral("Spot Colour"), this);
    Hints::seat(m_spot, QStringLiteral("Spot Colour"),
                Hints::tipFor(QStringLiteral("Spot Colour")));
    layout->addWidget(m_spot);
    PanelCensus::wire(m_spot, kColour, QStringLiteral("Spot Colour"), &QCheckBox::toggled,
                      this, [this](bool on) {
        if (updating() || !m_publication)
            return;
        if (!on) {
            // Turning the box off on a spot colour puts the ink's fallback on
            // the object: the colour stays the same and stops being an ink.
            if (m_colour.space == Ink::Space::Spot) {
                const Ink::Spot *ink = m_publication->palette().ink(m_colour.spot);
                setColour(ink ? ink->alternate : Ink::Colour::grey(0.5));
                applyColour(m_colour);
            }
            return;
        }
        // `X9` p. 96: any colour in the palette can be made a spot colour.
        // The ink is named after the colour unless one of that name is there.
        const QColor shown = Ink::display(m_colour, inkContext());
        QString name = QStringLiteral("Spot %1").arg(shown.name(QColor::HexRgb).mid(1));
        run(QStringLiteral("New Spot Colour"), [this, &name] {
            Ink::Spot ink;
            ink.name = name;
            ink.alternate = m_colour;
            if (!m_publication->defineInk(ink))
                return false;
            const Ink::Colour spot = Ink::Colour::spotInk(name);
            setColour(spot);
            applyColour(spot);
            return true;
        });
    });

    m_gamut = new QLabel(this);
    // §11.3 types this one `label`, so it is shown rather than driven or read:
    // `fieldsChanged()` and `setColour()` write it from the profile's answer.
    PanelCensus::claimShows(m_gamut, kColour, QStringLiteral("Out of Gamut"),
                            QStringLiteral("shown by fieldsChanged() and setColour() from "
                                           "Cms::isOutOfGamut()"));
    m_gamut->setText(QStringLiteral("Outside the output profile"));
    {
        // The token the design tokens define for it (§2's --mark-out-of-gamut),
        // with a fallback so the label is still legible if the token is gone.
        const QColor mark = Tokens::colour(QStringLiteral("mark-out-of-gamut"));
        m_gamut->setStyleSheet(QStringLiteral("color: %1")
                                   .arg((mark.isValid() ? mark : QColor("#c0392b")).name()));
    }
    m_gamut->setVisible(false);
    layout->addWidget(m_gamut);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(2);
    m_addToPalette = panelButton(this, QStringLiteral("Add to Palette"),
                                 QStringLiteral("act-add-to-palette"));
    m_none = panelButton(this, QStringLiteral("None"), QStringLiteral("act-none"));
    // The eyedropper (G6). The Python application offers Pick from Screen from
    // its colour button as well as from its colour dialog, and this panel is
    // where a colour is chosen without opening a dialog at all.
    m_fromScreen = panelButton(this, QStringLiteral("Pick from Screen"),
                               QStringLiteral("act-pick-from-screen"));
    // Always enabled: the page can always be sampled (JAN-1036). Where other
    // windows cannot, the hint says so instead of the authored one.
    if (!ScreenColour::otherWindows().isEmpty())
        Hints::reseat(m_fromScreen, ScreenColour::tooltip());
    buttons->addWidget(m_addToPalette);
    buttons->addWidget(m_none);
    buttons->addWidget(m_fromScreen);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    PanelCensus::wire(m_fromScreen, kColour, QStringLiteral("Pick from Screen"),
                      &QToolButton::clicked, this, [this] {
        const QColor sampled = ScreenColour::pick();
        if (!sampled.isValid()) // cancelled: the panel's colour is untouched
            return;
        // It lands as RGB and the model follows it there, which is what this
        // panel does with every colour it is handed — the selection's, the
        // Picked grid's — because here the model drop-down is a view of the
        // colour. The Colour Selector keeps the model the user chose instead,
        // because there it is a choice and not a readout.
        setColour(Ink::Colour::fromQColor(sampled));
        applyColour(m_colour);
    });
    PanelCensus::wire(m_addToPalette, kColour, QStringLiteral("Add to Palette"),
                      &QToolButton::clicked, this, [this] {
        if (!m_publication)
            return;
        run(QStringLiteral("Add to Palette"), [this] {
            Ink::Palette palette = m_publication->palette();
            if (!palette.collect(m_colour))
                return false;
            m_publication->setPalette(palette);
            return true;
        });
    });
    PanelCensus::wire(m_none, kColour, QStringLiteral("None"), &QToolButton::clicked, this,
                      [this] { applyColour(Ink::Colour::none()); });

    // The rainbow block. It takes the slack at the foot of the panel rather
    // than a stretch doing it, because a spectrum is worth more the bigger it
    // is and whitespace is worth nothing: the same decision the Python
    // application's Colour tab made.
    m_spectrum = new SpectrumBlock(this);
    layout->addWidget(m_spectrum, 1);
    // Dragging moves the readout only; the document changes once, on release,
    // so a drag across the block is one undo entry.
    connect(m_spectrum, &SpectrumBlock::moved, this,
            [this](const QColor &c) { setColour(Ink::Colour::fromQColor(c)); });
    PanelCensus::wire(m_spectrum, kColour, QStringLiteral("Spectrum"),
                      &SpectrumBlock::chosen, this, [this](const QColor &c) {
                          setColour(Ink::Colour::fromQColor(c));
                          applyColour(m_colour);
                          Q_EMIT colourPicked(m_colour);
                      });

    m_picked = new QListWidget(this);
    m_picked->setViewMode(QListView::IconMode);
    m_picked->setFlow(QListView::LeftToRight);
    m_picked->setWrapping(true);
    m_picked->setIconSize(QSize(20, 20));
    m_picked->setFixedHeight(60);
    layout->addWidget(labelled(this, QStringLiteral("Picked"), m_picked));
    PanelCensus::wire(m_picked, kColour, QStringLiteral("Picked Colours"),
                      &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
                          const int at = m_picked->row(item);
                          if (at >= 0 && at < s_picked.size()) {
                              setColour(s_picked.at(at));
                              applyColour(m_colour);
                          }
                      });
}

void InkColourPanel::showModel(Ink::Space space)
{
    static const char *const rgb[] = {"R", "G", "B", nullptr};
    static const char *const cmyk[] = {"C", "M", "Y", "K"};
    static const char *const hsl[] = {"H", "S", "L", nullptr};
    static const char *const grey[] = {"K", nullptr, nullptr, nullptr};

    const char *const *names = cmyk;
    int count = 4;
    double maximum = 100;
    switch (space) {
    case Ink::Space::Rgb:
        names = rgb;
        count = 3;
        maximum = 255;
        break;
    case Ink::Space::Hsl:
        names = hsl;
        count = 3;
        maximum = 360;
        break;
    case Ink::Space::Grey:
        names = grey;
        count = 1;
        break;
    case Ink::Space::Registration:
        count = 0;
        break;
    default:
        break;
    }
    for (int i = 0; i < 4; ++i) {
        const bool shown = i < count;
        if (QWidget *row = findChild<QWidget *>(
                QStringLiteral("panel:colour:channelRow%1").arg(i + 1)))
            row->setVisible(shown);
        if (!shown)
            continue;
        m_channelLabel[i]->setText(QString::fromLatin1(names[i]));
        // Hue is degrees, saturation and lightness per cent, RGB 0…255 and
        // the inks per cent: the maximum is the model's, not one number for
        // all of them.
        const double top = (space == Ink::Space::Hsl && i == 0) ? 360.0
                                                                : (space == Ink::Space::Rgb
                                                                       ? 255.0
                                                                       : (space == Ink::Space::Hsl
                                                                              ? 100.0
                                                                              : maximum));
        m_channel[i]->setMaximum(top);
    }
    m_hex->setEnabled(space == Ink::Space::Rgb || space == Ink::Space::Hsl);
}

Ink::Colour InkColourPanel::fromFields() const
{
    const Ink::Space space = Ink::Space(m_model->currentData().toInt());
    Ink::Colour colour;
    switch (space) {
    case Ink::Space::Rgb:
        colour = Ink::Colour::rgb(m_channel[0]->value() / 255.0, m_channel[1]->value() / 255.0,
                                  m_channel[2]->value() / 255.0);
        break;
    case Ink::Space::Cmyk:
        colour = Ink::Colour::cmykPercent(m_channel[0]->value(), m_channel[1]->value(),
                                          m_channel[2]->value(), m_channel[3]->value());
        break;
    case Ink::Space::Hsl:
        colour = Ink::Colour::hsl(m_channel[0]->value(), m_channel[1]->value() / 100.0,
                                  m_channel[2]->value() / 100.0);
        break;
    case Ink::Space::Grey:
        colour = Ink::Colour::grey(m_channel[0]->value() / 100.0);
        break;
    case Ink::Space::Registration:
        colour = Ink::Colour::registration();
        break;
    default:
        break;
    }
    // A spot colour keeps its identity while its channels are edited: the
    // fields are showing the ink's fallback, and editing them redefines the
    // ink rather than replacing it with process colour.
    if (m_colour.space == Ink::Space::Spot)
        return Ink::Colour::spotInk(m_colour.spot, m_tint->value());
    return colour.withTint(m_tint->value());
}

void InkColourPanel::fieldsChanged()
{
    const Ink::Colour colour = fromFields();
    if (colour == m_colour)
        return;
    m_colour = colour;
    // Only the gamut mark and the history follow a field edit; the colour is
    // applied to the selection as it is edited, which is what a panel of
    // sliders in front of a selected object has to do to be any use.
    if (m_publication)
        m_gamut->setVisible(m_publication->cms().isOutOfGamut(m_colour));
    applyColour(m_colour);
    Q_EMIT colourPicked(m_colour);
    if (!s_picked.contains(m_colour)) {
        s_picked.prepend(m_colour);
        while (s_picked.size() > 20)
            s_picked.removeLast();
    }
}

void InkColourPanel::setColour(const Ink::Colour &colour)
{
    m_colour = colour;
    setUpdating(true);
    const Ink::Colour shown = colour.space == Ink::Space::Spot && m_publication
        ? (m_publication->palette().ink(colour.spot)
               ? m_publication->palette().ink(colour.spot)->alternate
               : Ink::Colour::grey(0.5))
        : colour;
    const Ink::Space space = shown.isNamed() ? Ink::Space::Cmyk : shown.space;
    const int at = m_model->findData(int(space == Ink::Space::None ? Ink::Space::Cmyk : space));
    if (at >= 0)
        m_model->setCurrentIndex(at);
    showModel(Ink::Space(m_model->currentData().toInt()));

    const Ink::Colour flat = shown.isNamed() ? shown : shown;
    double values[4] = {0, 0, 0, 0};
    switch (Ink::Space(m_model->currentData().toInt())) {
    case Ink::Space::Rgb:
        values[0] = flat.red() * 255;
        values[1] = flat.green() * 255;
        values[2] = flat.blue() * 255;
        break;
    case Ink::Space::Cmyk:
        values[0] = flat.cyan() * 100;
        values[1] = flat.magenta() * 100;
        values[2] = flat.yellow() * 100;
        values[3] = flat.black() * 100;
        break;
    case Ink::Space::Hsl:
        values[0] = flat.hue();
        values[1] = flat.saturation() * 100;
        values[2] = flat.lightness() * 100;
        break;
    case Ink::Space::Grey:
        values[0] = flat.black() * 100;
        break;
    default:
        break;
    }
    for (int i = 0; i < 4; ++i) {
        m_channel[i]->setValue(values[i]);
        m_channelSlider[i]->setValue(
            int(values[i] / qMax(1.0, m_channel[i]->maximum()) * 1000));
    }
    m_tint->setValue(colour.tint);
    m_spot->setChecked(colour.space == Ink::Space::Spot);
    const QColor rgb = Ink::display(colour, inkContext());
    m_hex->setText(rgb.isValid() ? rgb.name(QColor::HexRgb) : QString());
    if (m_publication)
        m_gamut->setVisible(m_publication->cms().isOutOfGamut(colour));
    setUpdating(false);
}

void InkColourPanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_picked)
        return;
    setUpdating(true);
    syncTargetSwitch();

    m_picked->clear();
    for (const Ink::Colour &c : s_picked) {
        auto *item = new QListWidgetItem(swatch(c), QString(), m_picked);
        item->setToolTip(Ink::spaceName(c.space));
    }
    setUpdating(false);

    // The panel shows the selection's own colour, which is what makes it a
    // view over the selection rather than a second place colour lives.
    const QStringList ids = selection();
    const QStringList stories =
        m_publication && target() == Target::Text ? m_publication->storiesOfTextObjects(ids)
                                                  : QStringList();
    if (!stories.isEmpty()) {
        // With Text armed the panel shows the letters' colour, not the box's.
        const Ink::Colour was = m_publication->storyCharFormat(stories.first()).colour;
        if (was.isSet())
            setColour(was);
    } else if (m_publication && !ids.isEmpty()) {
        if (const PageObject *o = m_publication->object(ids.first())) {
            const Ink::Colour was = target() == Target::Line ? o->line.colour()
                                                             : o->fill.colour();
            if (was.isSet())
                setColour(was);
        }
    } else if (m_publication && m_canvas && ids.isEmpty() && target() != Target::Text) {
        // Nothing selected: what the next shape will be drawn with, which is
        // where a colour picked now goes (JAN-1107).
        const Ink::Colour pending = target() == Target::Line ? m_canvas->toolLine().colour()
                                                             : m_canvas->toolFill().colour();
        if (pending.isSet())
            setColour(pending);
    }
    // No Colour works with nothing selected too: it makes the next shape
    // unfilled (JAN-1107).
    const bool enabled = m_publication && (m_canvas || !ids.isEmpty() || target() == Target::Text);
    m_addToPalette->setEnabled(m_publication != nullptr);
    m_none->setEnabled(enabled);
    m_spot->setEnabled(m_publication != nullptr);
}

// --------------------------------------------------------------- Swatches ---

namespace {

/** The swatch grid's cell, in pixels. 20 was the width of a scrollbar handle
 *  and Jan asked on 18 December for the swatches box icons to be larger
 *  (JAN-745); 28 is what the Python application's Swatches panel uses, so the
 *  two apps now show a colour at the same size. Eight of them still fit across
 *  the Studio at the width it docks at, and four across a panel floated down
 *  to its 180px minimum. */
constexpr int kSwatchCell = 28;

/** Below this many colours the Publication Palette is not a palette to open
 *  on: a new document collects black and little else, and a grid of one
 *  swatch hides the colours behind a drop-down a new user won't try
 *  (JAN-1030). Eight is one row across the Studio at its docked width. */
constexpr int kOneRowOfSwatches = 8;

} // namespace

SwatchesPanel::SwatchesPanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:swatches"));
    build();
    refresh();
}

void SwatchesPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    // The same switch as the Colour panel's, over the same shared target: a
    // swatch clicked here goes wherever it says (JAN-1027).
    QHBoxLayout *targets = buildTargetSwitch(kSwatches);
    targets->addStretch(1);
    layout->addLayout(targets);

    m_palette = new QComboBox(this);
    m_palette->addItem(QStringLiteral("Publication Palette"), QStringLiteral("publication"));
    m_palette->addItem(QStringLiteral("Standard RGB"), QStringLiteral("standard-rgb"));
    m_palette->addItem(QStringLiteral("Standard CMYK"), QStringLiteral("standard-cmyk"));
    m_palette->addItem(QStringLiteral("Trade Inks"), QStringLiteral("trade-inks"));
    m_palette->addItem(QStringLiteral("Scheme Colours"), QStringLiteral("scheme"));
    layout->addWidget(labelled(this, QStringLiteral("Palette"), m_palette));
    PanelCensus::wire(m_palette, kSwatches, QStringLiteral("Palette"),
                      &QComboBox::currentIndexChanged, this, [this] { refresh(); });

    m_swatches = new QListWidget(this);
    m_swatches->setViewMode(QListView::IconMode);
    m_swatches->setFlow(QListView::LeftToRight);
    m_swatches->setWrapping(true);
    m_swatches->setIconSize(QSize(kSwatchCell, kSwatchCell));
    m_swatches->setMinimumHeight(90);
    layout->addWidget(m_swatches);
    // One click applies, as it does in X9: the panel is a palette, not a form.
    PanelCensus::wire(m_swatches, kSwatches, QStringLiteral("Swatches"),
                      &QListWidget::itemClicked, this,
                      [this](QListWidgetItem *) { applyColour(selectedColour()); });

    auto *categories = new QHBoxLayout;
    categories->setSpacing(2);
    static const char *const names[] = {"Solid", "Gradient", "Bitmap", "Scheme"};
    for (int i = 0; i < 4; ++i) {
        // The hint is keyed under Palette and the census under Category: the
        // run's sentence belongs with the drop-down it filters (JAN-726), and
        // the four buttons are §11.3's Category control.
        m_category[i] = panelButton(this, QString::fromLatin1(names[i]), QString(), true,
                                    QStringLiteral("Palette"));
        m_category[i]->setText(QString::fromLatin1(names[i]).left(1));
        m_category[i]->setChecked(i == 0);
        categories->addWidget(m_category[i]);
        PanelCensus::wire(m_category[i], kSwatches,
                          PanelCensus::part(kCategory, QString::fromLatin1(names[i])),
                          &QToolButton::clicked, this, [this, i] {
                              m_shown = i;
                              fillGrid();
                          });
    }
    makeExclusive(m_category, 4);
    categories->addStretch(1);
    layout->addLayout(categories);

    auto *buttons = new QGridLayout;
    buttons->setSpacing(2);
    m_applyFill = panelButton(this, QStringLiteral("Apply to Fill"),
                              QStringLiteral("act-apply-to-fill"));
    m_applyLine = panelButton(this, QStringLiteral("Apply to Line"),
                              QStringLiteral("act-apply-to-line"));
    m_newSwatch = panelButton(this, QStringLiteral("New Swatch"), QStringLiteral("act-new"));
    m_editSwatch = panelButton(this, QStringLiteral("Edit Swatch"),
                               QStringLiteral("act-edit"));
    m_deleteSwatch = panelButton(this, QStringLiteral("Delete Swatch"),
                                 QStringLiteral("act-delete"));
    m_replaceColour = panelButton(this, QStringLiteral("Replace Colour"),
                                  QStringLiteral("act-replace-colour"));
    m_addUsed = panelButton(this, QStringLiteral("Add Used Colours"),
                            QStringLiteral("act-add-used-colours"));
    buttons->addWidget(m_applyFill, 0, 0);
    buttons->addWidget(m_applyLine, 0, 1);
    buttons->addWidget(m_newSwatch, 0, 2);
    buttons->addWidget(m_editSwatch, 0, 3);
    buttons->addWidget(m_deleteSwatch, 1, 0);
    buttons->addWidget(m_replaceColour, 1, 1);
    buttons->addWidget(m_addUsed, 1, 2);
    layout->addLayout(buttons);

    PanelCensus::wire(m_applyFill, kSwatches, QStringLiteral("Apply to Fill"),
                      &QToolButton::clicked, this, [this] {
                          setTarget(Target::Fill);
                          applyColour(selectedColour());
                      });
    PanelCensus::wire(m_applyLine, kSwatches, QStringLiteral("Apply to Line"),
                      &QToolButton::clicked, this, [this] {
                          setTarget(Target::Line);
                          applyColour(selectedColour());
                      });
    PanelCensus::wire(m_newSwatch, kSwatches, QStringLiteral("New Swatch"),
                      &QToolButton::clicked, this, [this] {
        if (!m_publication)
            return;
        run(QStringLiteral("New Swatch"), [this] {
            Ink::Palette palette = m_publication->palette();
            const QStringList ids = selection();
            Ink::Colour colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
            if (!ids.isEmpty()) {
                if (const PageObject *o = m_publication->object(ids.first()))
                    colour = target() == Target::Line ? o->line.colour() : o->fill.colour();
            }
            if (!palette.collect(colour))
                return false;
            m_publication->setPalette(palette);
            return true;
        });
        fillGrid();
    });
    PanelCensus::wire(m_editSwatch, kSwatches, QStringLiteral("Edit Swatch"),
                      &QToolButton::clicked, this, [this] {
                          const int at = m_swatches->currentRow();
                          const Ink::Palette palette = currentPalette();
                          if (at >= 0 && at < palette.swatches().size())
                              Q_EMIT editSwatchRequested(palette.swatches().at(at).name);
                      });
    PanelCensus::wire(m_deleteSwatch, kSwatches, QStringLiteral("Delete Swatch"),
                      &QToolButton::clicked, this, [this] {
        if (!m_publication)
            return;
        const int at = m_swatches->currentRow();
        const Ink::Palette palette = currentPalette();
        if (at < 0 || at >= palette.swatches().size())
            return;
        const QString name = palette.swatches().at(at).name;
        run(QStringLiteral("Delete Swatch"), [this, at, name] {
            Ink::Palette edited = m_publication->palette();
            if (!name.isEmpty()) {
                if (!edited.remove(name))
                    return false;
            } else {
                // An unnamed swatch — a collected colour — is deleted by
                // position, which is the only handle it has.
                QVector<Ink::Swatch> kept = edited.swatches();
                if (at >= kept.size())
                    return false;
                kept.removeAt(at);
                Ink::Palette rebuilt = Ink::Palette::publicationPalette();
                for (const Ink::Spot &ink : edited.inks())
                    rebuilt.defineInk(ink);
                for (const Ink::Swatch &s : kept)
                    rebuilt.add(s);
                edited = rebuilt;
            }
            m_publication->setPalette(edited);
            return true;
        });
        fillGrid();
    });
    PanelCensus::wire(m_replaceColour, kSwatches, QStringLiteral("Replace Colour"),
                      &QToolButton::clicked, this,
                      [this] { Q_EMIT replaceColourRequested(selectedColour()); });
    PanelCensus::wire(m_addUsed, kSwatches, QStringLiteral("Add Used Colours"),
                      &QToolButton::clicked, this, [this] {
                          if (!m_publication)
                              return;
                          run(QStringLiteral("Add Used Colours"),
                              [this] { return m_publication->collectUsedColours() > 0; });
                          fillGrid();
                      });
}

Ink::Palette SwatchesPanel::currentPalette() const
{
    const QString id = m_palette->currentData().toString();
    if (id == QLatin1String("standard-rgb"))
        return Ink::Palette::standardRgb();
    if (id == QLatin1String("standard-cmyk"))
        return Ink::Palette::standardCmyk();
    if (id == QLatin1String("trade-inks"))
        return Ink::Palette::tradeInks();
    if (id.startsWith(QLatin1String("brand:")))
        return Asset::brandKit(id.mid(6)).palette();
    if (id == QLatin1String("scheme")) {
        // The scheme's five, as swatches that apply the *number* rather than
        // the colour — which is what makes them scheme colours (`X9` p. 99).
        Ink::Palette palette(QStringLiteral("scheme"), QStringLiteral("Scheme Colours"),
                             false);
        for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot)
            palette.add(Ink::Swatch{QStringLiteral("Scheme Colour %1").arg(slot),
                                    Ink::Colour::schemeSlot(slot), false});
        return palette;
    }
    return m_publication ? m_publication->palette() : Ink::Palette::publicationPalette();
}

Ink::Colour SwatchesPanel::selectedColour() const
{
    const int at = m_swatches->currentRow();
    const Ink::Palette palette = currentPalette();
    if (at < 0 || at >= palette.swatches().size())
        return Ink::Colour::none();
    return palette.swatches().at(at).colour;
}

void SwatchesPanel::fillGrid()
{
    if (!m_swatches)
        return;
    m_swatches->clear();
    // Solid shows the palette; the other three categories show what can be
    // applied from a gallery rather than from a colour — which is §11.3's
    // Category run.
    if (m_shown == 0) {
        // The palette is held in a local: currentPalette() returns one by
        // value, and swatches() hands out a reference into it, so iterating
        // the call directly would walk a destroyed temporary.
        const Ink::Palette palette = currentPalette();
        for (const Ink::Swatch &s : palette.swatches()) {
            auto *item = new QListWidgetItem(swatch(s.colour, kSwatchCell), QString(),
                                             m_swatches);
            QString tip = s.name;
            if (tip.isEmpty())
                tip = Ink::spaceName(s.colour.space);
            if (s.global)
                tip += QStringLiteral(" (global)");
            item->setToolTip(tip);
        }
        return;
    }
    if (m_shown == 1) {
        for (Ink::FillType type : {Ink::FillType::Linear, Ink::FillType::Radial,
                                   Ink::FillType::Conical, Ink::FillType::Ellipse,
                                   Ink::FillType::Square, Ink::FillType::ThreeColour,
                                   Ink::FillType::FourColour, Ink::FillType::Plasma}) {
            const Ink::Colour from = Ink::Colour::cmykPercent(0, 0, 0, 90);
            const Ink::Fill fill = Ink::Fill::gradient(type, from, Ink::Colour::grey(0));
            auto *item = new QListWidgetItem(fillSwatch(fill, kSwatchCell), QString(),
                                             m_swatches);
            item->setToolTip(Ink::fillTypeName(type));
            item->setData(Qt::UserRole, int(type));
        }
        return;
    }
    if (m_shown == 2) {
        for (const Pic::Texture &t : Pic::fillTextures()) {
            auto *item = new QListWidgetItem(fillSwatch(Ink::Fill::bitmapFill(t.key),
                                                        kSwatchCell),
                                             QString(), m_swatches);
            item->setToolTip(QStringLiteral("%1 — %2").arg(t.category, t.name));
            item->setData(Qt::UserRole, t.key);
        }
        return;
    }
    for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot) {
        auto *item = new QListWidgetItem(swatch(Ink::Colour::schemeSlot(slot), kSwatchCell),
                                         QString(), m_swatches);
        item->setToolTip(QStringLiteral("Scheme Colour %1").arg(slot));
    }
}

QVector<Asset::BrandKit> SwatchesPanel::fillBrandKits()
{
    // The brand kits are the machine's and not the publication's, so they are
    // read again each time: a kit saved in one window is in the next one's
    // drop-down (JAN-1086).
    const QVector<Asset::BrandKit> kits = Asset::brandKits();
    const QSignalBlocker quiet(m_palette);
    const QString was = m_palette->currentData().toString();
    for (int i = m_palette->count() - 1; i >= 0; --i) {
        if (m_palette->itemData(i).toString().startsWith(QLatin1String("brand:")))
            m_palette->removeItem(i);
    }
    for (const Asset::BrandKit &kit : kits)
        m_palette->addItem(QStringLiteral("Brand Kit: %1").arg(kit.name),
                           QStringLiteral("brand:") + kit.id);
    const int at = m_palette->findData(was);
    m_palette->setCurrentIndex(at >= 0 ? at : m_palette->findData(QStringLiteral("publication")));
    return kits;
}

void SwatchesPanel::showBrandKit(const QString &kitId)
{
    fillBrandKits();
    const int at = m_palette->findData(QStringLiteral("brand:") + kitId);
    if (at >= 0)
        m_palette->setCurrentIndex(at);
}

void SwatchesPanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_swatches)
        return;
    const QVector<Asset::BrandKit> kits = fillBrandKits();
    if (m_publication != m_paletteFor) {
        // A new document opens on its own palette when that has colours to
        // choose between, on the first brand kit when there is one, and on
        // Standard RGB when there is neither.
        m_paletteFor = m_publication;
        const bool own = m_publication
                         && m_publication->palette().swatches().size() >= kOneRowOfSwatches;
        const QSignalBlocker quiet(m_palette);
        m_palette->setCurrentIndex(m_palette->findData(
            own              ? QStringLiteral("publication")
            : kits.isEmpty() ? QStringLiteral("standard-rgb")
                             : QStringLiteral("brand:") + kits.first().id));
    }
    syncTargetSwitch();
    fillGrid();
    const bool editable = m_palette->currentData().toString() == QLatin1String("publication");
    m_newSwatch->setEnabled(m_publication && editable);
    m_editSwatch->setEnabled(m_publication && editable);
    m_deleteSwatch->setEnabled(m_publication && editable);
    m_addUsed->setEnabled(m_publication && editable);
    m_replaceColour->setEnabled(m_publication != nullptr);
    m_applyFill->setEnabled(m_publication && !selection().isEmpty());
    m_applyLine->setEnabled(m_publication && !selection().isEmpty());
}

// ------------------------------------------------------------------- Line ---

LinePanel::LinePanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:line"));
    build();
    refresh();
}

void LinePanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    // Every control of this panel applies at once. A panel of line properties
    // in front of a selected object with an Apply button would be a form; this
    // is a panel.
    //
    // Until JAN-632 that was done by sweeping `findChildren` at the end of
    // build() and connecting everything that was a combo, a spin box or a tool
    // button. The sweep connected by *type*, so it could not say which control
    // it had reached and the census could claim nothing from it — and it would
    // equally have connected any later widget of those types that was never
    // meant to apply. Each control is now wired by name instead, which is both
    // the connection and the claim.
    const auto applies = [this](auto *widget, const QString &label, auto signal) {
        return PanelCensus::wire(widget, kLine, label, signal, this, [this] {
            if (!updating())
                apply();
        });
    };
    const auto appliesOnChoice = [&applies](QComboBox *box, const QString &label) {
        return applies(box, label, &QComboBox::currentIndexChanged);
    };
    const auto appliesOnValue = [&applies](QDoubleSpinBox *box, const QString &label) {
        return applies(box, label, &QDoubleSpinBox::valueChanged);
    };

    m_width = new QComboBox(this);
    m_width->setEditable(true);
    // "Hairline" is a width: the thinnest the device can draw, which is not
    // the same as a very small number of points and is not zero.
    m_width->addItem(QStringLiteral("Hairline"));
    for (double w : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0})
        m_width->addItem(QStringLiteral("%1 pt").arg(w));
    layout->addWidget(labelled(this, QStringLiteral("Width"), m_width));
    appliesOnChoice(m_width, QStringLiteral("Width"));
    // The editable combo's own line edit stays unnamed: it is a child of the
    // widget that carries the Width name, and a second widget under that name
    // would be a second claim for one control.
    connect(m_width->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        if (!updating())
            apply();
    });

    m_style = new QComboBox(this);
    for (Ink::LineStyle style : {Ink::LineStyle::None, Ink::LineStyle::Single,
                                 Ink::LineStyle::Calligraphic, Ink::LineStyle::Dash,
                                 Ink::LineStyle::DashLong, Ink::LineStyle::DashDot,
                                 Ink::LineStyle::DashDotDot, Ink::LineStyle::DashFine,
                                 Ink::LineStyle::Double, Ink::LineStyle::DoubleThickThin,
                                 Ink::LineStyle::DoubleThinThick})
        m_style->addItem(Ink::lineStyleName(style), int(style));
    m_style->setCurrentIndex(1);
    layout->addWidget(labelled(this, QStringLiteral("Style"), m_style));
    appliesOnChoice(m_style, QStringLiteral("Style"));

    m_dash = new QListWidget(this);
    m_dash->setViewMode(QListView::IconMode);
    m_dash->setFlow(QListView::LeftToRight);
    m_dash->setIconSize(QSize(44, 12));
    m_dash->setFixedHeight(44);
    for (Ink::LineStyle style : {Ink::LineStyle::Dash, Ink::LineStyle::DashLong,
                                 Ink::LineStyle::DashDot, Ink::LineStyle::DashDotDot,
                                 Ink::LineStyle::DashFine}) {
        // The gallery's cells are drawn from the pattern itself, so a dash
        // pattern and its picture cannot disagree.
        QPixmap pixmap(44, 12);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        QPen pen(Qt::black, 2);
        QVector<qreal> pattern;
        for (double d : Ink::dashPattern(style))
            pattern.append(d);
        pen.setDashPattern(pattern);
        p.setPen(pen);
        p.drawLine(1, 6, 43, 6);
        p.end();
        auto *item = new QListWidgetItem(QIcon(pixmap), QString(), m_dash);
        item->setToolTip(Ink::lineStyleName(style));
        item->setData(Qt::UserRole, int(style));
    }
    layout->addWidget(m_dash);
    PanelCensus::wire(m_dash, kLine, QStringLiteral("Dash Pattern"),
                      &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
                          const int at = m_style->findData(item->data(Qt::UserRole).toInt());
                          if (at >= 0)
                              m_style->setCurrentIndex(at);
                      });

    // §11.3's Cap, Join and Alignment are each one control built as a run of
    // three exclusive toggles. The run is made exclusive *before* it is wired,
    // and that order is the behaviour rather than a tidiness: `strokeFromFields`
    // reads which button is checked, so `apply()` has to run after the click has
    // settled the run and not in the middle of it.
    const auto buttonRun = [this, &layout](QToolButton **into, const char *const *names,
                                           const char *const *icons, const QLatin1String &run,
                                           int checked) {
        auto *row = new QHBoxLayout;
        row->setSpacing(2);
        for (int i = 0; i < 3; ++i) {
            into[i] = panelButton(this, QString::fromLatin1(names[i]),
                                  QString::fromLatin1(icons[i]), true, run);
            row->addWidget(into[i]);
        }
        into[checked]->setChecked(true);
        makeExclusive(into, 3);
        for (int i = 0; i < 3; ++i) {
            PanelCensus::wire(into[i], kLine,
                              PanelCensus::part(run, QString::fromLatin1(names[i])),
                              &QToolButton::clicked, this, [this] {
                                  if (!updating())
                                      apply();
                              });
        }
        row->addStretch(1);
        auto *holder = new QWidget(this);
        holder->setLayout(row);
        layout->addWidget(labelled(this, run, holder));
    };

    static const char *const capNames[] = {"Butt", "Round", "Square"};
    static const char *const capIcons[] = {"mode-cap-butt", "mode-cap-round",
                                           "mode-cap-square"};
    buttonRun(m_cap, capNames, capIcons, kCap, 0);

    static const char *const joinNames[] = {"Mitre", "Round", "Bevel"};
    static const char *const joinIcons[] = {"mode-join-mitre", "mode-join-round",
                                            "mode-join-bevel"};
    buttonRun(m_join, joinNames, joinIcons, kJoin, 0);

    m_mitre = numberBox(this, 1, 20);
    m_mitre->setValue(4);
    layout->addWidget(labelled(this, QStringLiteral("Mitre Limit"), m_mitre));
    appliesOnValue(m_mitre, QStringLiteral("Mitre Limit"));

    static const char *const alignNames[] = {"Inside", "Centre", "Outside"};
    static const char *const alignIcons[] = {"mode-stroke-inside", "mode-stroke-centre",
                                             "mode-stroke-outside"};
    buttonRun(m_alignment, alignNames, alignIcons, kAlignment, 1);

    const auto endingBox = [this] {
        auto *box = new QComboBox(this);
        for (Ink::Ending ending : Ink::allEndings()) {
            QPixmap pixmap(32, 16);
            pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(QPen(Qt::black, 1.5));
            p.drawLine(2, 8, 22, 8);
            const QPainterPath path = Paint::endingPath(ending, QPointF(26, 8), 0, 3);
            p.setBrush(Paint::isHollowEnding(ending) ? QBrush(Qt::NoBrush) : QBrush(Qt::black));
            p.drawPath(path);
            p.end();
            box->addItem(QIcon(pixmap), Ink::endingName(ending), int(ending));
        }
        return box;
    };
    m_startEnding = endingBox();
    m_endEnding = endingBox();
    layout->addWidget(labelled(this, QStringLiteral("Start End"), m_startEnding));
    layout->addWidget(labelled(this, QStringLiteral("End End"), m_endEnding));
    appliesOnChoice(m_startEnding, QStringLiteral("Start End"));
    appliesOnChoice(m_endEnding, QStringLiteral("End End"));

    m_endScale = numberBox(this, 10, 400, QStringLiteral("%"));
    m_endScale->setValue(100);
    layout->addWidget(labelled(this, QStringLiteral("End Scale"), m_endScale));
    appliesOnValue(m_endScale, QStringLiteral("End Scale"));

    m_calligraphic = numberBox(this, 0, 180);
    m_calligraphic->setValue(45);
    layout->addWidget(labelled(this, QStringLiteral("Calligraphic Angle"), m_calligraphic));
    appliesOnValue(m_calligraphic, QStringLiteral("Calligraphic Angle"));

    m_border = new QComboBox(this);
    m_border->addItem(QStringLiteral("None"), QString());
    for (const Pic::Texture &t : Pic::borderTextures())
        m_border->addItem(t.name, t.key);
    layout->addWidget(labelled(this, QStringLiteral("Border"), m_border));
    appliesOnChoice(m_border, QStringLiteral("Border"));

    m_borderWidth = numberBox(this, 0, 200, QStringLiteral(" pt"));
    m_borderWidth->setValue(12);
    layout->addWidget(labelled(this, QStringLiteral("Border Width"), m_borderWidth));
    appliesOnValue(m_borderWidth, QStringLiteral("Border Width"));

    layout->addStretch(1);
}

Ink::Stroke LinePanel::strokeFromFields(const Ink::Stroke &base) const
{
    Ink::Stroke stroke = base;
    const QString width = m_width->currentText().trimmed();
    if (width.compare(QLatin1String("Hairline"), Qt::CaseInsensitive) == 0) {
        stroke.hairline = true;
    } else {
        bool ok = false;
        const double value = width.split(QLatin1Char(' ')).first().toDouble(&ok);
        if (ok) {
            stroke.hairline = false;
            stroke.width = value;
        }
    }
    stroke.style = Ink::LineStyle(m_style->currentData().toInt());
    stroke.cap = m_cap[1]->isChecked() ? Qt::RoundCap
                                       : (m_cap[2]->isChecked() ? Qt::SquareCap : Qt::FlatCap);
    stroke.join = m_join[1]->isChecked()
        ? Qt::RoundJoin
        : (m_join[2]->isChecked() ? Qt::BevelJoin : Qt::MiterJoin);
    stroke.mitreLimit = m_mitre->value();
    stroke.alignment = m_alignment[0]->isChecked()
        ? Ink::StrokeAlignment::Inside
        : (m_alignment[2]->isChecked() ? Ink::StrokeAlignment::Outside
                                       : Ink::StrokeAlignment::Centre);
    stroke.startEnding = Ink::Ending(m_startEnding->currentData().toInt());
    stroke.endEnding = Ink::Ending(m_endEnding->currentData().toInt());
    stroke.endingScale = m_endScale->value();
    stroke.calligraphicAngle = m_calligraphic->value();
    // A line being given a style needs a colour, or setting its dash would
    // appear to do nothing.
    if (stroke.style != Ink::LineStyle::None && stroke.fill.isNone())
        stroke.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(0, 0, 0, 100));
    return stroke;
}

Ink::Border LinePanel::borderFromFields(const Ink::Border &base) const
{
    Ink::Border border = base;
    border.name = m_border->currentData().toString();
    border.width = m_borderWidth->value();
    if (border.isSet() && !border.colour.isSet())
        border.colour = Ink::Colour::cmykPercent(0, 0, 0, 100);
    return border;
}

void LinePanel::apply()
{
    const QStringList ids = selection();
    if (ids.isEmpty() || !m_publication)
        return;
    run(QStringLiteral("Line Properties"), [this, &ids] {
        int changed = 0;
        for (const QString &id : ids) {
            const PageObject *o = m_publication->object(id);
            if (!o || o->locked)
                continue;
            PageObject edited = *o;
            edited.line = strokeFromFields(o->line);
            edited.border = borderFromFields(o->border);
            if (edited.line == o->line && edited.border == o->border)
                continue;
            m_publication->updateObject(edited);
            ++changed;
        }
        return changed > 0;
    });
}

void LinePanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_width)
        return;
    const QStringList ids = selection();
    const PageObject *o = m_publication && !ids.isEmpty() ? m_publication->object(ids.first())
                                                          : nullptr;
    const bool enabled = o != nullptr;
    for (QWidget *w : findChildren<QWidget *>())
        if (qobject_cast<QComboBox *>(w) || qobject_cast<QDoubleSpinBox *>(w)
            || qobject_cast<QToolButton *>(w) || qobject_cast<QListWidget *>(w))
            w->setEnabled(enabled);
    if (!o)
        return;

    setUpdating(true);
    const Ink::Stroke &line = o->line;
    m_width->setCurrentText(line.hairline ? QStringLiteral("Hairline")
                                          : QStringLiteral("%1 pt").arg(line.width));
    const int styleAt = m_style->findData(int(line.style));
    if (styleAt >= 0)
        m_style->setCurrentIndex(styleAt);
    m_cap[0]->setChecked(line.cap == Qt::FlatCap);
    m_cap[1]->setChecked(line.cap == Qt::RoundCap);
    m_cap[2]->setChecked(line.cap == Qt::SquareCap);
    m_join[0]->setChecked(line.join == Qt::MiterJoin);
    m_join[1]->setChecked(line.join == Qt::RoundJoin);
    m_join[2]->setChecked(line.join == Qt::BevelJoin);
    m_mitre->setValue(line.mitreLimit);
    m_alignment[0]->setChecked(line.alignment == Ink::StrokeAlignment::Inside);
    m_alignment[1]->setChecked(line.alignment == Ink::StrokeAlignment::Centre);
    m_alignment[2]->setChecked(line.alignment == Ink::StrokeAlignment::Outside);
    const int startAt = m_startEnding->findData(int(line.startEnding));
    if (startAt >= 0)
        m_startEnding->setCurrentIndex(startAt);
    const int endAt = m_endEnding->findData(int(line.endEnding));
    if (endAt >= 0)
        m_endEnding->setCurrentIndex(endAt);
    m_endScale->setValue(line.endingScale);
    m_calligraphic->setValue(line.calligraphicAngle);
    const int borderAt = m_border->findData(o->border.name);
    m_border->setCurrentIndex(borderAt >= 0 ? borderAt : 0);
    m_borderWidth->setValue(o->border.width);
    m_calligraphic->setEnabled(line.style == Ink::LineStyle::Calligraphic);
    setUpdating(false);
}

// ----------------------------------------------------------- Transparency ---

InkTransparencyPanel::InkTransparencyPanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:transparency"));
    build();
    refresh();
}

void InkTransparencyPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    auto *kinds = new QHBoxLayout;
    kinds->setSpacing(2);
    static const char *const names[] = {"None", "Solid", "Gradient", "Bitmap"};
    for (int i = 0; i < 4; ++i) {
        // Two of these four shared a name with a control of this panel before
        // the census: the Gradient and Bitmap *buttons* were
        // `panel:transparency:Gradient` and `:Bitmap`, and so were the gallery
        // and the grid below, which only `findChild<QListWidget *>` told apart.
        // As parts of Type they are distinct from both (JAN-632).
        m_kind[i] = panelButton(this, QString::fromLatin1(names[i]), QString(), true, kType);
        m_kind[i]->setText(QString::fromLatin1(names[i]).left(1));
        kinds->addWidget(m_kind[i]);
        PanelCensus::wire(m_kind[i], kTransparency,
                          PanelCensus::part(kType, QString::fromLatin1(names[i])),
                          &QToolButton::clicked, this, [this, i] {
                              m_shown = i;
                              if (!updating())
                                  apply();
                          });
    }
    m_kind[0]->setChecked(true);
    makeExclusive(m_kind, 4);
    kinds->addStretch(1);
    layout->addWidget(labelled(this, QStringLiteral("Type"), [&] {
        auto *holder = new QWidget(this);
        holder->setLayout(kinds);
        return holder;
    }()));

    m_gradient = new QListWidget(this);
    m_gradient->setViewMode(QListView::IconMode);
    m_gradient->setFlow(QListView::LeftToRight);
    m_gradient->setWrapping(true);
    m_gradient->setIconSize(QSize(32, 32));
    m_gradient->setFixedHeight(80);
    for (Ink::FillType type : {Ink::FillType::Linear, Ink::FillType::Radial,
                               Ink::FillType::Conical, Ink::FillType::Ellipse,
                               Ink::FillType::Square, Ink::FillType::ThreeColour,
                               Ink::FillType::FourColour, Ink::FillType::Plasma}) {
        // The cell shows the transparency itself: black fading to the paper,
        // which is what "disappearing ink" looks like.
        const Ink::Fill fill = Ink::Fill::gradient(type, Ink::Colour::cmykPercent(0, 0, 0, 100),
                                                   Ink::Colour::grey(0));
        auto *item = new QListWidgetItem(fillSwatch(fill, 32), QString(), m_gradient);
        item->setToolTip(Ink::fillTypeName(type));
        item->setData(Qt::UserRole, int(type));
    }
    layout->addWidget(m_gradient);
    PanelCensus::wire(m_gradient, kTransparency, QStringLiteral("Gradient"),
                      &QListWidget::itemClicked, this, [this] {
                          m_shown = 2;
                          m_kind[2]->setChecked(true);
                          apply();
                      });

    m_bitmap = new QListWidget(this);
    m_bitmap->setViewMode(QListView::IconMode);
    m_bitmap->setFlow(QListView::LeftToRight);
    m_bitmap->setWrapping(true);
    m_bitmap->setIconSize(QSize(44, 44));
    m_bitmap->setFixedHeight(100);
    for (const Pic::Texture &t : Pic::transparencyTextures()) {
        const QImage mask = Pic::transparencyMask(t.key, QSize(44, 44));
        auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(mask)), QString(), m_bitmap);
        item->setToolTip(t.name);
        item->setData(Qt::UserRole, t.key);
    }
    layout->addWidget(m_bitmap);
    PanelCensus::wire(m_bitmap, kTransparency, QStringLiteral("Bitmap"),
                      &QListWidget::itemClicked, this, [this] {
                          m_shown = 3;
                          m_kind[3]->setChecked(true);
                          apply();
                      });

    m_opacity = new QSlider(Qt::Horizontal, this);
    m_opacity->setRange(0, 100);
    m_opacity->setValue(100);
    m_opacityValue = new QLabel(QStringLiteral("100%"), this);
    {
        auto *row = new QWidget(this);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->addWidget(m_opacity, 1);
        rowLayout->addWidget(m_opacityValue);
        layout->addWidget(labelled(this, QStringLiteral("Opacity"), row));
    }
    PanelCensus::wire(m_opacity, kTransparency, QStringLiteral("Opacity"),
                      &QSlider::valueChanged, this, [this](int v) {
                          m_opacityValue->setText(QStringLiteral("%1%").arg(v));
                          if (!updating())
                              apply();
                      });

    // §11.3 types Stops a `curve` and this build has the one end stop, which is
    // a fidelity gap rather than a census one: the widget that is here is driven
    // by the person and reaches the document, which is all this instrument
    // claims of it.
    m_endOpacity = new QSlider(Qt::Horizontal, this);
    m_endOpacity->setRange(0, 100);
    m_endOpacity->setValue(0);
    layout->addWidget(labelled(this, QStringLiteral("End Opacity"), m_endOpacity));
    PanelCensus::wire(m_endOpacity, kTransparency, QStringLiteral("Stops"),
                      &QSlider::valueChanged, this, [this] {
                          if (!updating())
                              apply();
                      });

    m_blend = new QComboBox(this);
    for (Ink::BlendMode mode : {Ink::BlendMode::Normal, Ink::BlendMode::Multiply,
                                Ink::BlendMode::Screen, Ink::BlendMode::Overlay,
                                Ink::BlendMode::Darken, Ink::BlendMode::Lighten,
                                Ink::BlendMode::Difference, Ink::BlendMode::Hue,
                                Ink::BlendMode::Saturation, Ink::BlendMode::Colour,
                                Ink::BlendMode::Luminosity})
        m_blend->addItem(Ink::blendModeName(mode), int(mode));
    layout->addWidget(labelled(this, QStringLiteral("Blend Mode"), m_blend));
    PanelCensus::wire(m_blend, kTransparency, QStringLiteral("Blend Mode"),
                      &QComboBox::currentIndexChanged, this, [this] {
                          if (!updating())
                              apply();
                      });

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(2);
    m_apply = panelButton(this, QStringLiteral("Apply"), QStringLiteral("act-apply"));
    m_remove = panelButton(this, QStringLiteral("Remove"),
                           QStringLiteral("trans-remove-transparency"));
    buttons->addWidget(m_apply);
    buttons->addWidget(m_remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    PanelCensus::wire(m_apply, kTransparency, QStringLiteral("Apply"),
                      &QToolButton::clicked, this, [this] { apply(); });
    PanelCensus::wire(m_remove, kTransparency, QStringLiteral("Remove"),
                      &QToolButton::clicked, this, [this] {
        m_shown = 0;
        m_kind[0]->setChecked(true);
        const QStringList ids = selection();
        if (ids.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Remove Transparency"), [this, &ids] {
            return m_publication->setObjectTransparency(ids, Ink::Transparency()) > 0;
        });
    });

    layout->addStretch(1);
}

Ink::Transparency InkTransparencyPanel::fromFields() const
{
    Ink::Transparency transparency;
    switch (m_shown) {
    case 1:
        transparency = Ink::Transparency::solid(m_opacity->value() / 100.0);
        break;
    case 2: {
        const QListWidgetItem *item = m_gradient->currentItem();
        const Ink::FillType type = item ? Ink::FillType(item->data(Qt::UserRole).toInt())
                                        : Ink::FillType::Linear;
        transparency = Ink::Transparency::gradient(type, m_opacity->value() / 100.0,
                                                   m_endOpacity->value() / 100.0);
        break;
    }
    case 3: {
        const QListWidgetItem *item = m_bitmap->currentItem();
        transparency = Ink::Transparency::bitmapTransparency(
            item ? item->data(Qt::UserRole).toString() : QStringLiteral("fade-down"));
        break;
    }
    default:
        break;
    }
    transparency.blend = Ink::BlendMode(m_blend->currentData().toInt());
    return transparency;
}

void InkTransparencyPanel::apply()
{
    const QStringList ids = selection();
    if (ids.isEmpty() || !m_publication)
        return;
    const Ink::Transparency transparency = fromFields();
    const bool line = target() == Target::Line;
    run(QStringLiteral("Transparency"), [this, &ids, &transparency, line] {
        if (!line)
            return m_publication->setObjectTransparency(ids, transparency) > 0;
        // The Transparency panel's Fill/Line pair: a line has a transparency
        // of its own (`X9` p. 107).
        int changed = 0;
        for (const QString &id : ids) {
            const PageObject *o = m_publication->object(id);
            if (!o || o->locked || o->line.transparency == transparency)
                continue;
            PageObject edited = *o;
            edited.line.transparency = transparency;
            m_publication->updateObject(edited);
            ++changed;
        }
        return changed > 0;
    });
}

void InkTransparencyPanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_opacity)
        return;
    const QStringList ids = selection();
    const PageObject *o = m_publication && !ids.isEmpty() ? m_publication->object(ids.first())
                                                          : nullptr;
    const bool enabled = o != nullptr;
    m_opacity->setEnabled(enabled);
    m_endOpacity->setEnabled(enabled);
    m_blend->setEnabled(enabled);
    m_apply->setEnabled(enabled);
    m_remove->setEnabled(enabled);
    m_gradient->setEnabled(enabled);
    m_bitmap->setEnabled(enabled);
    for (QToolButton *b : m_kind)
        b->setEnabled(enabled);
    if (!o)
        return;

    setUpdating(true);
    const Ink::Transparency &transparency = target() == Target::Line ? o->line.transparency
                                                                     : o->transparency;
    m_shown = transparency.type == Ink::FillType::None
        ? 0
        : (transparency.type == Ink::FillType::Solid
               ? 1
               : (transparency.type == Ink::FillType::Bitmap ? 3 : 2));
    for (int i = 0; i < 4; ++i)
        m_kind[i]->setChecked(i == m_shown);
    m_opacity->setValue(int(transparency.opacity() * 100));
    m_opacityValue->setText(QStringLiteral("%1%").arg(m_opacity->value()));
    m_endOpacity->setValue(int(transparency.endOpacity() * 100));
    const int blendAt = m_blend->findData(int(transparency.blend));
    if (blendAt >= 0)
        m_blend->setCurrentIndex(blendAt);
    m_endOpacity->setEnabled(enabled && m_shown == 2);
    setUpdating(false);
}

// ----------------------------------------------------------------- Styles ---

StylesPanel::StylesPanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:styles"));
    build();
    refresh();
}

void StylesPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    m_category = new QComboBox(this);
    m_category->addItem(QStringLiteral("All"), QString());
    for (const QString &category : Doc::presetStyleCategories())
        m_category->addItem(category, category);
    layout->addWidget(labelled(this, QStringLiteral("Category"), m_category));
    PanelCensus::wire(m_category, kStyles, kCategory, &QComboBox::currentIndexChanged, this,
                      [this] { fillGrid(); });

    // Not Images' Filter (JAN-658): this one is connected to `textChanged`, so
    // typing in it refills the gallery as it is typed.
    m_filter = new QLineEdit(this);
    m_filter->setPlaceholderText(QStringLiteral("Filter"));
    layout->addWidget(m_filter);
    PanelCensus::wire(m_filter, kStyles, QStringLiteral("Filter"), &QLineEdit::textChanged,
                      this, [this] { fillGrid(); });

    m_styles = new QListWidget(this);
    m_styles->setViewMode(QListView::IconMode);
    m_styles->setFlow(QListView::LeftToRight);
    m_styles->setWrapping(true);
    m_styles->setIconSize(QSize(44, 44));
    m_styles->setMinimumHeight(120);
    layout->addWidget(m_styles, 1);
    // One click applies, as the guide says: "Click a style thumbnail to apply
    // it to the selected object(s)" (`X5` p. 215).
    PanelCensus::wire(m_styles, kStyles, QStringLiteral("Styles"), &QListWidget::itemClicked,
                      this, [this] {
        const QString name = selectedStyle();
        const QStringList ids = selection();
        if (name.isEmpty() || ids.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Apply Object Style"), [this, &ids, &name] {
            // A preset is adopted into the publication the first time it is
            // used, which is what makes it survive a save.
            if (!m_publication->objectStyle(name)) {
                for (const Doc::ObjectStyle &style : Doc::presetObjectStyles())
                    if (style.name == name)
                        m_publication->setObjectStyle(style);
            }
            return m_publication->applyObjectStyle(ids, name) > 0;
        });
    });

    auto *buttons = new QGridLayout;
    buttons->setSpacing(2);
    m_apply = panelButton(this, QStringLiteral("Apply"), QStringLiteral("act-apply"));
    m_save = panelButton(this, QStringLiteral("Save Current as Style"),
                         QStringLiteral("act-save-style"));
    m_update = panelButton(this, QStringLiteral("Update Style"),
                           QStringLiteral("act-update-style"));
    m_delete = panelButton(this, QStringLiteral("Delete Style"),
                           QStringLiteral("act-delete"));
    m_clear = panelButton(this, QStringLiteral("Clear Style"),
                          QStringLiteral("act-clear-style"));
    buttons->addWidget(m_apply, 0, 0);
    buttons->addWidget(m_save, 0, 1);
    buttons->addWidget(m_update, 0, 2);
    buttons->addWidget(m_delete, 1, 0);
    buttons->addWidget(m_clear, 1, 1);
    layout->addLayout(buttons);

    PanelCensus::wire(m_apply, kStyles, QStringLiteral("Apply"), &QToolButton::clicked, this,
                      [this] {
                          if (QListWidgetItem *item = m_styles->currentItem())
                              Q_EMIT m_styles->itemClicked(item);
                      });
    PanelCensus::wire(m_save, kStyles, QStringLiteral("Save Current as Style"),
                      &QToolButton::clicked, this,
                      [this] { Q_EMIT saveStyleRequested(); });
    PanelCensus::wire(m_update, kStyles, QStringLiteral("Update Style"),
                      &QToolButton::clicked, this, [this] {
        // Update Style: take the selected object's appearance into the style
        // it is using, which repaints every other object using it.
        const QStringList ids = selection();
        if (ids.isEmpty() || !m_publication)
            return;
        const PageObject *o = m_publication->object(ids.first());
        if (!o || o->objectStyle.isEmpty())
            return;
        const QString name = o->objectStyle;
        run(QStringLiteral("Update Object Style"), [this, &name, &ids] {
            const Doc::ObjectStyle *was = m_publication->objectStyle(name);
            const QString category = was ? was->category : QString();
            return m_publication->saveObjectStyle(name, ids.first(), category);
        });
    });
    PanelCensus::wire(m_delete, kStyles, QStringLiteral("Delete Style"),
                      &QToolButton::clicked, this, [this] {
        const QString name = selectedStyle();
        if (name.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Delete Object Style"),
            [this, &name] { return m_publication->removeObjectStyle(name); });
        fillGrid();
    });
    PanelCensus::wire(m_clear, kStyles, QStringLiteral("Clear Style"), &QToolButton::clicked,
                      this, [this] {
        const QStringList ids = selection();
        if (ids.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Clear Object Style"),
            [this, &ids] { return m_publication->clearObjectStyle(ids) > 0; });
    });
}

QIcon StylesPanel::sample(const Doc::ObjectStyle &style) const
{
    // Drawn once per style and kept: a gallery of forty samples, each of them
    // a real render with real effects, is not something to do on every
    // selection change. The key is the style itself, so a redefined style
    // draws a new sample.
    static QHash<QString, QIcon> cache;
    const QString key = QString::fromUtf8(
        QJsonDocument(style.toJson()).toJson(QJsonDocument::Compact));
    const auto found = cache.constFind(key);
    if (found != cache.constEnd())
        return *found;

    // The gallery's cell: the style on a sample shape, drawn by the renderer
    // itself so that what the cell shows and what the page will show are the
    // same code (`X5` p. 214's cog, as a rounded square).
    const int size = 44;
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);

    PageObject sample;
    sample.type = Doc::ObjectType::Rectangle;
    sample.box = QRectF(0, 0, 26, 20);
    sample.cornerRadius = 3;
    sample.fill = Ink::Fill::solid(Ink::Colour::cmykPercent(10, 6, 0, 8));
    sample.line = Ink::Stroke::solid(Ink::Colour::cmykPercent(0, 0, 0, 40), 0.75);
    style.applyTo(sample);

    Render::Options options;
    options.scale = 1.0;
    options.origin = QPointF(9, 12);
    options.frameEdges = false;
    options.flowIndicators = false;
    options.ink = inkContext();
    Render::paintObject(p, m_publication, sample, options);
    p.end();
    const QIcon icon(QPixmap::fromImage(image));
    cache.insert(key, icon);
    return icon;
}

void StylesPanel::fillGrid()
{
    if (!m_styles)
        return;
    const QString category = m_category->currentData().toString();
    const QString filter = m_filter->text().trimmed();
    m_styles->clear();

    QVector<Doc::ObjectStyle> styles;
    if (m_publication)
        styles = m_publication->objectStyles();
    // The presets, and the publication's own on top of them — a style the
    // publication has redefined shows as the publication's.
    for (const Doc::ObjectStyle &preset : Doc::presetObjectStyles()) {
        bool known = false;
        for (const Doc::ObjectStyle &mine : styles)
            known = known || mine.name == preset.name;
        if (!known)
            styles.append(preset);
    }
    for (const Doc::ObjectStyle &style : styles) {
        if (!category.isEmpty() && style.category != category)
            continue;
        if (!filter.isEmpty() && !style.name.contains(filter, Qt::CaseInsensitive))
            continue;
        auto *item = new QListWidgetItem(sample(style), QString(), m_styles);
        item->setToolTip(QStringLiteral("%1 — %2").arg(style.category, style.name));
        item->setData(Qt::UserRole, style.name);
    }
}

QString StylesPanel::selectedStyle() const
{
    const QListWidgetItem *item = m_styles->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void StylesPanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_styles)
        return;
    fillGrid();
    const QStringList ids = selection();
    const PageObject *o = m_publication && !ids.isEmpty() ? m_publication->object(ids.first())
                                                          : nullptr;
    m_apply->setEnabled(o != nullptr);
    m_save->setEnabled(o != nullptr);
    m_update->setEnabled(o && !o->objectStyle.isEmpty());
    m_clear->setEnabled(o && !o->objectStyle.isEmpty());
    m_delete->setEnabled(m_publication && !selectedStyle().isEmpty());
}

// ---------------------------------------------------------------- Schemes ---

SchemesPanel::SchemesPanel(QWidget *parent)
    : ColourPanelBase(parent)
{
    setObjectName(QStringLiteral("panel:schemes"));
    build();
    refresh();
}

void SchemesPanel::build()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(pad(), pad(), pad(), pad());
    layout->setSpacing(pad());

    m_schemes = new QListWidget(this);
    m_schemes->setViewMode(QListView::IconMode);
    m_schemes->setFlow(QListView::LeftToRight);
    m_schemes->setWrapping(true);
    m_schemes->setIconSize(QSize(44, 44));
    m_schemes->setMinimumHeight(110);
    layout->addWidget(m_schemes, 1);
    // One click applies the scheme, which is `X9` p. 98's whole point: "Click
    // a different colour scheme sample. Objects in the publication that have
    // been assigned one of the colour scheme numbers are updated."
    PanelCensus::wire(m_schemes, kSchemes, QStringLiteral("Schemes"),
                      &QListWidget::itemClicked, this, [this] {
        const Ink::Scheme scheme = selectedScheme();
        if (scheme.isEmpty() || !m_publication)
            return;
        run(QStringLiteral("Apply Colour Scheme"), [this, &scheme] {
            if (m_publication->scheme() == scheme)
                return false;
            m_publication->setScheme(scheme);
            return true;
        });
    });

    m_current = new QLabel(this);
    // §11.3 types this one `label`: `refresh()` writes the scheme's name into
    // it, or "No colour scheme" where there is none.
    PanelCensus::claimShows(m_current, kSchemes, QStringLiteral("Current Scheme"),
                            QStringLiteral("shown by refresh() from Publication::scheme()"));
    layout->addWidget(m_current);

    auto *numbers = new QGridLayout;
    numbers->setSpacing(2);
    for (int i = 0; i < Ink::Scheme::Slots; ++i) {
        const int number = i + 1;
        m_slot[i] = panelButton(this, QStringLiteral("Scheme Colour %1").arg(number),
                                QString());
        numbers->addWidget(new QLabel(QString::number(number), this), 0, i * 2);
        numbers->addWidget(m_slot[i], 0, i * 2 + 1);
        // Clicking a slot applies that *number* to the selection, which is
        // how a scheme is extended to a new object (`X9` p. 100). The five are
        // §11.3's one Scheme Colours control, so they are parts of it.
        PanelCensus::wire(m_slot[i], kSchemes,
                          PanelCensus::part(kSchemeColours, QString::number(number)),
                          &QToolButton::clicked, this,
                          [this, number] { applyColour(Ink::Colour::schemeSlot(number)); });
    }
    layout->addLayout(numbers);

    auto *buttons = new QGridLayout;
    buttons->setSpacing(2);
    m_apply = panelButton(this, QStringLiteral("Apply"), QStringLiteral("act-apply"));
    m_new = panelButton(this, QStringLiteral("New Scheme"), QStringLiteral("act-new"));
    m_edit = panelButton(this, QStringLiteral("Edit Scheme"), QStringLiteral("act-edit"));
    m_delete = panelButton(this, QStringLiteral("Delete Scheme"),
                           QStringLiteral("act-delete"));
    m_applyFromScratch = panelButton(this, QStringLiteral("Apply to From-Scratch Publication"),
                                     QStringLiteral("act-apply-scheme"));
    buttons->addWidget(m_apply, 0, 0);
    buttons->addWidget(m_new, 0, 1);
    buttons->addWidget(m_edit, 0, 2);
    buttons->addWidget(m_delete, 1, 0);
    buttons->addWidget(m_applyFromScratch, 1, 1);
    layout->addLayout(buttons);

    PanelCensus::wire(m_apply, kSchemes, QStringLiteral("Apply"), &QToolButton::clicked, this,
                      [this] {
                          if (QListWidgetItem *item = m_schemes->currentItem())
                              Q_EMIT m_schemes->itemClicked(item);
                      });
    PanelCensus::wire(m_new, kSchemes, QStringLiteral("New Scheme"), &QToolButton::clicked,
                      this, [this] {
        if (!m_publication)
            return;
        // A new scheme from a colour spread: the recipe over the hue of the
        // colour the Colour panel is on, which is `X9` p. 100's "create your
        // own scheme from a colour spread".
        run(QStringLiteral("New Colour Scheme"), [this] {
            const QColor base = Ink::display(m_publication->scheme().colourFor(2),
                                             inkContext());
            const double hue = base.isValid() && base.hue() >= 0 ? base.hue() : 205.0;
            const Ink::Scheme scheme = Ink::schemeFromHue(
                QStringLiteral("custom-%1").arg(int(hue)),
                QStringLiteral("Custom %1").arg(int(hue)), hue + 40);
            m_publication->setScheme(scheme);
            return true;
        });
        fillGrid();
    });
    PanelCensus::wire(m_edit, kSchemes, QStringLiteral("Edit Scheme"), &QToolButton::clicked,
                      this, [this] { Q_EMIT editSchemeRequested(); });
    PanelCensus::wire(m_delete, kSchemes, QStringLiteral("Delete Scheme"),
                      &QToolButton::clicked, this, [this] {
        if (!m_publication)
            return;
        run(QStringLiteral("Delete Colour Scheme"), [this] {
            if (m_publication->scheme().isEmpty())
                return false;
            m_publication->setScheme(Ink::Scheme());
            return true;
        });
        fillGrid();
    });
    PanelCensus::wire(m_applyFromScratch, kSchemes,
                      QStringLiteral("Apply to From-Scratch Publication"),
                      &QToolButton::clicked, this, [this] {
        if (!m_publication)
            return;
        const Ink::Scheme scheme = selectedScheme().isEmpty() ? m_publication->scheme()
                                                              : selectedScheme();
        if (scheme.isEmpty())
            return;
        run(QStringLiteral("Apply Scheme to Publication"), [this, &scheme] {
            return m_publication->applySchemeToExistingColours(scheme) > 0;
        });
    });
}

Ink::Scheme SchemesPanel::selectedScheme() const
{
    const QListWidgetItem *item = m_schemes->currentItem();
    if (!item)
        return Ink::Scheme();
    const QString id = item->data(Qt::UserRole).toString();
    if (m_publication && m_publication->scheme().id == id)
        return m_publication->scheme();
    return Ink::presetScheme(id);
}

void SchemesPanel::fillGrid()
{
    if (!m_schemes)
        return;
    m_schemes->clear();
    QVector<Ink::Scheme> schemes = Ink::presetSchemes();
    // The publication's own scheme first when it is not one of the presets —
    // a custom scheme is still a scheme and has to be pickable.
    if (m_publication && !m_publication->scheme().isEmpty()) {
        bool known = false;
        for (const Ink::Scheme &s : schemes)
            known = known || s.id == m_publication->scheme().id;
        if (!known)
            schemes.prepend(m_publication->scheme());
    }
    for (const Ink::Scheme &scheme : schemes) {
        // The cell is the five colours, as X9's samples are.
        QPixmap pixmap(44, 44);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        for (int slot = 1; slot <= Ink::Scheme::Slots; ++slot) {
            const QColor c = Ink::display(scheme.colourFor(slot), inkContext());
            p.setPen(Qt::NoPen);
            p.setBrush(c.isValid() ? c : QColor(Qt::white));
            p.drawRect(0, (slot - 1) * 44 / Ink::Scheme::Slots, 44,
                       44 / Ink::Scheme::Slots + 1);
        }
        p.setPen(QColor(0, 0, 0, 60));
        p.setBrush(Qt::NoBrush);
        p.drawRect(0, 0, 43, 43);
        p.end();
        auto *item = new QListWidgetItem(QIcon(pixmap), QString(), m_schemes);
        item->setToolTip(scheme.name);
        item->setData(Qt::UserRole, scheme.id);
        if (m_publication && m_publication->scheme().id == scheme.id)
            m_schemes->setCurrentItem(item);
    }
}

void SchemesPanel::refresh()
{
    if (!shouldRefresh())
        return;
    if (!m_schemes)
        return;
    setUpdating(true);
    fillGrid();
    const Ink::Scheme scheme = m_publication ? m_publication->scheme() : Ink::Scheme();
    m_current->setText(scheme.isEmpty() ? QStringLiteral("No colour scheme")
                                        : scheme.name);
    for (int i = 0; i < Ink::Scheme::Slots; ++i) {
        m_slot[i]->setIcon(swatch(scheme.colourFor(i + 1)));
        m_slot[i]->setEnabled(m_publication && !selection().isEmpty());
    }
    m_apply->setEnabled(m_publication != nullptr);
    m_new->setEnabled(m_publication != nullptr);
    m_edit->setEnabled(m_publication && !scheme.isEmpty());
    m_delete->setEnabled(m_publication && !scheme.isEmpty());
    m_applyFromScratch->setEnabled(m_publication != nullptr);
    setUpdating(false);
}

#include "StoryEditor.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "CanvasView.h"
#include "PanelCensus.h"
#include "Render.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The air either side of the column, in galley points. Enough that the text
 *  does not touch the scrollbar and that a hanging indent has somewhere to
 *  hang. */
constexpr double kMargin = 24.0;

/** An upper bound on the height the story can possibly need, for the synthetic
 *  column.
 *
 *  The column has to be taller than the story so that nothing overflows out of
 *  it — a galley that overflowed would be showing part of the story, which is
 *  the one thing §14.5 says it must not do. It costs nothing to make it
 *  generous: `Text::layout()`'s column loop ends when the *paragraphs* run
 *  out, not when the column does, so the height only has to be large enough
 *  never to be reached. Thirty points per character and two hundred per
 *  paragraph is far past any real setting, and bounding it rather than passing
 *  an enormous constant keeps the coordinates in a range a double adds
 *  exactly. */
double columnHeightFor(const Text::Story &story)
{
    return 1000.0 + story.length() * 30.0 + story.paragraphCount() * 200.0;
}

} // namespace

// ------------------------------------------------------------- the galley ---

QString StoryGalley::columnId()
{
    // Deliberately not a frame id the publication could ever mint: the caret
    // asks the host which frame a point is in, and in here the answer is
    // always this one column. A collision with a real frame would make
    // `caretAt()` read the page's flow while drawing the galley's.
    return QStringLiteral("story-editor:column");
}

StoryGalley::StoryGalley(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setObjectName(QStringLiteral("story:galley"));
    viewport()->setAutoFillBackground(false);
    setFocusPolicy(Qt::StrongFocus);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_text = new TextEditor(this, this);
    connect(m_text, &TextEditor::changed, this, &StoryGalley::changed);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(),
            QOverload<>::of(&QWidget::update));
}

void StoryGalley::setStory(Doc::Publication *publication, Doc::UndoStack *undo,
                           const QString &storyId, const Text::Caret &at)
{
    if (m_publication != publication) {
        if (m_publication)
            disconnect(m_publication, nullptr, this, nullptr);
        m_publication = publication;
        if (m_publication) {
            // The page and the galley write to the same story, so either can
            // be the one that changed it. Re-flowing on the publication's own
            // signal is what makes the galley follow an edit made on the page
            // as well as one made here.
            connect(m_publication, &Doc::Publication::changed, this, [this] {
                relayout();
                viewport()->update();
                Q_EMIT changed();
            });
        }
    }
    m_undo = undo;
    m_storyId = storyId;
    relayout();
    m_text->beginStory(storyId, at);
    viewport()->update();
}

void StoryGalley::clearStory()
{
    m_text->end();
    m_storyId.clear();
    m_result = Text::Result();
    updateScrollBars();
    viewport()->update();
}

void StoryGalley::setZoom(double zoom)
{
    const double wanted = qBound(0.5, zoom, 4.0);
    if (qFuzzyCompare(wanted, m_zoom))
        return;
    m_zoom = wanted;
    relayout();
    viewport()->update();
}

void StoryGalley::relayout()
{
    m_result = Text::Result();
    const Text::Story *story = m_publication ? m_publication->story(m_storyId) : nullptr;
    if (!story) {
        updateScrollBars();
        return;
    }

    // One column, the width of the viewport and taller than the story can be.
    // That is the whole of "independent of the frames showing it": the same
    // `Text::layout()` the page calls, handed a different set of boxes.
    Text::FrameBox column;
    column.id = columnId();
    column.rect = QRectF(kMargin, kMargin,
                         qMax(96.0, viewport()->width() / m_zoom - 2 * kMargin),
                         columnHeightFor(*story));
    column.columns = 1;
    column.page = 0;

    Text::LayoutOptions options = m_publication->layoutOptions(m_storyId);
    // Two of the publication's options are statements about a *page* and are
    // not true of a galley. The baseline grid is positioned from the top of a
    // page, so locking to it here would snap lines to a grid this column is
    // not on; and the autofit scale is the number that made the text fit the
    // *frames*, which is exactly the constraint §14.5 exists to step outside.
    // The story editor shows the text at the size it is set in.
    options.baselineSpacing = 0;
    options.baselineStart = 0;
    options.scale = 1.0;

    m_result = Text::layout(*story, {column}, options);
    updateScrollBars();
}

double StoryGalley::contentHeight() const
{
    const Text::FrameResult *column = m_result.frame(columnId());
    if (!column || column->lines.isEmpty())
        return 2 * kMargin;
    return column->usedBottom + kMargin;
}

void StoryGalley::updateScrollBars()
{
    const int height = int(contentHeight() * m_zoom);
    QScrollBar *bar = verticalScrollBar();
    bar->setPageStep(viewport()->height());
    bar->setSingleStep(qMax(1, int(16 * m_zoom)));
    bar->setRange(0, qMax(0, height - viewport()->height()));
}

QPointF StoryGalley::toGalley(const QPointF &viewportPoint) const
{
    return QPointF(viewportPoint.x() / m_zoom,
                   (viewportPoint.y() + verticalScrollBar()->value()) / m_zoom);
}

QPointF StoryGalley::toViewport(const QPointF &galleyPoint) const
{
    return QPointF(galleyPoint.x() * m_zoom, galleyPoint.y() * m_zoom
                                                 - verticalScrollBar()->value());
}

// --- TextEditorHost: one column, and a scrollbar onto it ---------------------

const Text::Result *StoryGalley::storyFlow(const QString &storyId) const
{
    if (storyId.isEmpty() || storyId != m_storyId)
        return nullptr;
    return &m_result;
}

QString StoryGalley::storyFrameAt(const QString &storyId, const QPointF &point) const
{
    if (storyId != m_storyId)
        return {};
    const Text::FrameResult *column = m_result.frame(columnId());
    if (!column)
        return {};
    // The column and not its lines: clicking in the air to the right of a short
    // line has to put the caret at the end of that line, which is what
    // `caretAt()` does once it is told which frame to look in.
    if (point.x() < 0 || point.x() > kMargin * 2 + viewport()->width() / m_zoom)
        return {};
    return columnId();
}

void StoryGalley::revealStoryCaret(const QString &storyId, const Text::Caret &caret)
{
    if (storyId != m_storyId)
        return;
    const QRectF rect = Text::caretRect(m_result, caret);
    if (rect.isEmpty())
        return;
    const double top = rect.top() * m_zoom;
    const double bottom = rect.bottom() * m_zoom;
    QScrollBar *bar = verticalScrollBar();
    if (top < bar->value())
        bar->setValue(int(top));
    else if (bottom > bar->value() + viewport()->height())
        bar->setValue(int(bottom) - viewport()->height());
}

void StoryGalley::repaintStory()
{
    viewport()->update();
}

int StoryGalley::storyPageStep() const
{
    return qMax(1, int(viewport()->height() / m_zoom / 14.0));
}

// --- events ------------------------------------------------------------------

void StoryGalley::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), token("surface-panel", QColor("#ffffff")));
    const Text::FrameResult *column = m_result.frame(columnId());
    if (!column)
        return;

    Render::Options options;
    options.scale = m_zoom;
    options.origin = QPointF(0, -verticalScrollBar()->value());
    options.frameEdges = false;
    options.flowIndicators = false;
    if (m_publication)
        options.ink = m_publication->inkContext();

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // The selection goes under the text and the caret over it, through the
    // same two calls the canvas makes. They filter by page against
    // `frameSite()`, which does not find the synthetic column and so lets it
    // through — the galley is page 0 and has only ever one frame.
    m_text->paintBehind(p, options, 0);

    const double top = verticalScrollBar()->value() / m_zoom;
    const double bottom = top + viewport()->height() / m_zoom;
    for (const Text::Line &line : column->lines) {
        // A 1,000-footnote manuscript is tens of thousands of lines; drawing
        // the ones that are off screen is the difference between scrolling and
        // stalling. The lines are in flow order, so this could bisect — it
        // walks instead because the comparison is two doubles and bisecting a
        // vector of 40,000 saves less than the first `drawText`.
        if (line.top > bottom)
            break;
        if (line.top + line.height < top)
            continue;
        Render::paintLine(p, line, options);
    }

    m_text->paintOver(p, options, 0);
}

void StoryGalley::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    // The column is the viewport's width, so a resize is a reflow. This is the
    // honest behaviour for a galley and the reason it is not a preview of the
    // page: the line breaks here are the galley's own.
    relayout();
    viewport()->update();
}

void StoryGalley::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    m_text->clickAt(toGalley(event->position()),
                    event->modifiers().testFlag(Qt::ShiftModifier));
}

void StoryGalley::mouseMoveEvent(QMouseEvent *event)
{
    if (!event->buttons().testFlag(Qt::LeftButton)) {
        QAbstractScrollArea::mouseMoveEvent(event);
        return;
    }
    m_text->dragTo(toGalley(event->position()));
}

void StoryGalley::mouseReleaseEvent(QMouseEvent *event)
{
    QAbstractScrollArea::mouseReleaseEvent(event);
}

void StoryGalley::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    m_text->selectWordAt(toGalley(event->position()));
}

void StoryGalley::keyPressEvent(QKeyEvent *event)
{
    if (m_text->isActive() && m_text->keyPress(event)) {
        event->accept();
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

// ------------------------------------------------------------- the window ---

StoryEditorWindow::StoryEditorWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setObjectName(QStringLiteral("window:Story Editor"));
    setWindowTitle(QStringLiteral("Story Editor"));

    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-4"), 8);
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(Tokens::px(QStringLiteral("space-2"), 4));

    m_style = new QComboBox(this);
    m_style->setObjectName(QStringLiteral("story:Paragraph Style"));
    m_style->setEditable(false);
    m_style->setMinimumWidth(140);
    bar->addWidget(m_style);

    const auto toggle = [this, bar](const QString &label, const QString &text) {
        auto *button = new QToolButton(this);
        button->setObjectName(QStringLiteral("story:%1").arg(label));
        button->setText(text);
        button->setCheckable(true);
        button->setToolTip(label);
        bar->addWidget(button);
        return button;
    };
    m_bold = toggle(QStringLiteral("Bold"), QStringLiteral("B"));
    m_italic = toggle(QStringLiteral("Italic"), QStringLiteral("I"));
    m_underline = toggle(QStringLiteral("Underline"), QStringLiteral("U"));

    bar->addStretch(1);

    m_extent = new QLabel(this);
    m_extent->setObjectName(QStringLiteral("story:Extent"));
    bar->addWidget(m_extent);

    m_zoom = new QComboBox(this);
    m_zoom->setObjectName(QStringLiteral("story:Zoom"));
    for (const int percent : {75, 100, 125, 150, 200})
        m_zoom->addItem(QStringLiteral("%1%").arg(percent), percent);
    m_zoom->setCurrentIndex(
        m_zoom->findData(int(qRound(StoryGalley::defaultZoom * 100))));
    bar->addWidget(m_zoom);

    layout->addLayout(bar);

    m_galley = new StoryGalley(this);
    layout->addWidget(m_galley, 1);

    connect(m_galley, &StoryGalley::changed, this, &StoryEditorWindow::refresh);
    connect(m_zoom, &QComboBox::activated, this, [this](int index) {
        m_galley->setZoom(m_zoom->itemData(index).toInt() / 100.0);
    });
    connect(m_style, &QComboBox::activated, this, [this](int index) {
        if (m_refreshing)
            return;
        m_galley->textEditor()->setParagraphStyle(m_style->itemText(index));
    });

    connect(m_bold, &QToolButton::clicked, this, [this](bool on) {
        Text::CharFormat format;
        format.bold = on;
        m_galley->textEditor()->applyCharFormat(format, QStringLiteral("Bold"));
    });
    connect(m_italic, &QToolButton::clicked, this, [this](bool on) {
        Text::CharFormat format;
        format.italic = on;
        m_galley->textEditor()->applyCharFormat(format, QStringLiteral("Italic"));
    });
    connect(m_underline, &QToolButton::clicked, this, [this](bool on) {
        Text::CharFormat format;
        format.underline = on;
        m_galley->textEditor()->applyCharFormat(format, QStringLiteral("Underline"));
    });

    resize(640, 720);
}

void StoryEditorWindow::open(Doc::Publication *publication, Doc::UndoStack *undo,
                             const QString &storyId, const Text::Caret &at)
{
    m_galley->setStory(publication, undo, storyId, at);

    m_refreshing = true;
    m_style->clear();
    if (publication) {
        for (const Text::Style &style : publication->textStyles().styles()) {
            if (style.kind == Text::StyleKind::Paragraph)
                m_style->addItem(style.name);
        }
    }
    m_refreshing = false;

    refresh();
    show();
    raise();
    activateWindow();
    m_galley->setFocus(Qt::OtherFocusReason);
}

void StoryEditorWindow::refresh()
{
    Doc::Publication *publication = m_galley->publication();
    const Text::Story *story = publication ? publication->story(m_galley->storyId()) : nullptr;
    if (!story) {
        m_extent->clear();
        return;
    }

    // The readout is the one thing in this window that is about the frames, and
    // it is here on purpose: the whole claim is "this is the story, not the
    // frames", so saying out loud how many frames and which pages are showing
    // it is what makes that claim checkable by the person reading it.
    const Text::Counts counts = Text::count(*story, &publication->layoutFor(story->id));
    QString pages;
    int first = -1;
    int last = -1;
    for (const QString &frameId : story->frames) {
        const Doc::Publication::FrameSite site = publication->frameSite(frameId);
        if (!site.found || site.page < 0)
            continue;
        first = first < 0 ? site.page : qMin(first, site.page);
        last = qMax(last, site.page);
    }
    if (first >= 0 && last > first)
        pages = QStringLiteral(", pages %1–%2").arg(first + 1).arg(last + 1);
    else if (first >= 0)
        pages = QStringLiteral(", page %1").arg(first + 1);

    m_extent->setText(QStringLiteral("%1 words · %2 paragraphs · %3 %4%5")
                          .arg(counts.words)
                          .arg(counts.paragraphs)
                          .arg(story->frameCount())
                          .arg(story->frameCount() == 1 ? QStringLiteral("frame")
                                                        : QStringLiteral("frames"),
                               pages));

    TextEditor *text = m_galley->textEditor();
    const Text::CharFormat shown = text->shownCharFormat();
    QSignalBlocker blockBold(m_bold);
    QSignalBlocker blockItalic(m_italic);
    QSignalBlocker blockUnderline(m_underline);
    m_bold->setChecked(shown.bold.value_or(false));
    m_italic->setChecked(shown.italic.value_or(false));
    m_underline->setChecked(shown.underline.value_or(false));

    m_refreshing = true;
    const int index = m_style->findText(text->shownParagraphStyle());
    if (index >= 0)
        m_style->setCurrentIndex(index);
    m_refreshing = false;
}

// -------------------------------------------------------------- the panel ---

StoryPanel::StoryPanel(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    const int pad = Tokens::px(QStringLiteral("space-2"), 4);
    layout->setContentsMargins(pad, pad, pad, pad);
    layout->setSpacing(pad);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(pad);

    m_open = new QToolButton(this);
    m_open->setText(QStringLiteral("Open in Story Editor"));
    m_open->setToolTip(QStringLiteral("Open in Story Editor"));
    bar->addWidget(m_open);
    bar->addStretch(1);

    m_zoom = new QComboBox(this);
    for (const int percent : {75, 100, 125, 150, 200})
        m_zoom->addItem(QStringLiteral("%1%").arg(percent), percent);
    m_zoom->setCurrentIndex(
        m_zoom->findData(int(qRound(StoryGalley::defaultZoom * 100))));
    bar->addWidget(m_zoom);
    layout->addLayout(bar);

    m_galley = new StoryGalley(this);
    layout->addWidget(m_galley, 1);

    // The census's claim *is* the connection — see `PanelCensus`. The galley is
    // §11.3's `Story` compound, and what drives it is a person typing in it, so
    // `changed()` is the signal that proves it is attached to anything.
    PanelCensus::wire(m_galley, QStringLiteral("story"), QStringLiteral("Story"),
                      &StoryGalley::changed, this, [this] {
                          m_open->setEnabled(!m_galley->storyId().isEmpty());
                      });
    PanelCensus::wire(m_open, QStringLiteral("story"),
                      QStringLiteral("Open in Story Editor"), &QToolButton::clicked, this,
                      [this] {
                          if (!m_galley->storyId().isEmpty()) {
                              Q_EMIT openRequested(m_galley->storyId(),
                                                   m_galley->textEditor()->caret());
                          }
                      });
    PanelCensus::wire(m_zoom, QStringLiteral("story"), QStringLiteral("Zoom"),
                      &QComboBox::activated, this, [this](int index) {
                          m_galley->setZoom(m_zoom->itemData(index).toInt() / 100.0);
                      });

    refresh();
}

void StoryPanel::follow(CanvasView *canvas)
{
    if (m_canvas == canvas)
        return;
    if (m_canvas)
        disconnect(m_canvas, nullptr, this, nullptr);
    m_canvas = canvas;
    if (m_canvas) {
        connect(m_canvas, &CanvasView::selectionChanged, this, &StoryPanel::refresh);
        connect(m_canvas, &CanvasView::textEditingChanged, this, &StoryPanel::refresh);
    }
    refresh();
}

void StoryPanel::refresh()
{
    Doc::Publication *publication = m_canvas ? m_canvas->publication() : nullptr;
    if (!publication) {
        m_galley->clearStory();
        m_open->setEnabled(false);
        return;
    }

    // The caret first, then the selection: a caret in a frame is a statement
    // about *which* story, and a selected frame is only a statement about which
    // frame. §8's rule, the same way round the context toolbars read it.
    QString storyId;
    Text::Caret at;
    TextEditor *text = m_canvas->textEditor();
    if (text && text->isActive()) {
        storyId = text->storyId();
        at = text->caret();
    } else {
        for (const QString &id : m_canvas->selection()) {
            const Doc::PageObject *object = publication->object(id);
            if (object && !object->storyId.isEmpty() && publication->story(object->storyId)) {
                storyId = object->storyId;
                break;
            }
        }
    }

    if (storyId.isEmpty()) {
        m_galley->clearStory();
        m_open->setEnabled(false);
        return;
    }
    if (m_galley->storyId() != storyId)
        m_galley->setStory(publication, m_canvas->undoStack(), storyId, at);
    m_open->setEnabled(true);
}

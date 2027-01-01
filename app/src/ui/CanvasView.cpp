#include "CanvasView.h"

#include "../Tokens.h"
#include "../app/Glass.h"
#include "../doc/UndoStack.h"
#include "../pic/ImageStore.h"
#include "Render.h"
#include "SizingReadout.h"
#include "TextEditor.h"
#include "TextFloatBar.h"
#include "ToolCursors.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QFontMetricsF>
#include <QHash>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScopeGuard>
#include <QScrollBar>
#include <QTextOption>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <utility>

using Doc::ObjectType;
using Doc::PageObject;
using Doc::Snap::Source;

namespace {

/** The two tools whose press in text is a text gesture (JAN-1055). */
bool isTextTool(const QString &tool)
{
    return tool == QLatin1String("frame-text") || tool == QLatin1String("artistic-text");
}

/** The zoom stops Ctrl+plus, the wheel and the status bar's slider step
 *  through. */
const double kZoomStops[] = {0.05,  0.1,  0.125, 0.25, 0.333, 0.5,  0.667,
                             0.75,  1.0,  1.25,  1.5,  2.0,   3.0,  4.0,
                             6.0,   8.0,  12.0,  16.0, 24.0,  32.0};
constexpr double kZoomMin = 0.05;
constexpr double kZoomMax = 32.0;

/** How far apart the sheets are in booklet view, in points. */
constexpr double kSheetGap = 36.0;
/** The gutter between pages in multi-page view. Narrower than the gap between
 *  sheets of paper, because these are pages of one publication and not
 *  separate sheets. */
constexpr double kPageGap = 18.0;

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The colour §13.3 gives each kind of guide. */
QColor colourFor(Source source)
{
    switch (source) {
    case Source::Grid:
        return token("grid-dot", QColor("#c8ced6"));
    case Source::Margin:
        return token("guide-margin", QColor("#9fd0e8"));
    case Source::RowColumn:
        return token("guide-rowcol", QColor("#bfa8e0"));
    case Source::Object:
    case Source::Dynamic:
        return token("guide-dynamic", QColor("#e05fa0"));
    case Source::Page:
        return token("border-strong", QColor("#b4bcc5"));
    case Source::Guide:
        break;
    }
    return token("guide", QColor("#3bb4a0"));
}

} // namespace

CanvasView::CanvasView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    m_text = new TextEditor(this, this);
    connect(m_text, &TextEditor::changed, this, &CanvasView::textEditingChanged);
    m_textBar = new TextFloatBar(this);
    setMinimumSize(Tokens::px(QStringLiteral("region-canvas-min-w"), 320),
                   Tokens::px(QStringLiteral("region-canvas-min-h"), 240));
    // The starting policy only; `updateScrollBars()` decides it from here on,
    // per axis and from the page rather than the scene — see the note there.
    // With the opening view fitting the page (zoomToDefault) the common case is
    // a canvas with neither bar, which is two fewer lines of chrome round the
    // work than this window has ever opened with.
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // §13.3's defaults: the four kinds of layout guide on, the two grids off,
    // snapping on over all five targets.
    for (const QString &name : viewOptionNames()) {
        const bool off = name == QLatin1String("dot-grid")
            || name == QLatin1String("baseline-grid")
            || name == QLatin1String("crosshair")
            || name == QLatin1String("formatting-marks");
        m_viewOptions.insert(name, !off);
    }
    // The starting tool's cursor, so cursorName() is never a cursor nobody set.
    applyCursor();
}

void CanvasView::setPublication(Doc::Publication *publication, Doc::UndoStack *undo)
{
    if (m_publication)
        m_publication->disconnect(this);
    if (m_undo)
        m_undo->disconnect(this);

    m_publication = publication;
    m_undo = undo;
    m_selection.clear();
    m_guideSelection.clear();
    clearPixelSelection();
    m_lastPixels = {};
    m_polygon.clear();
    invalidateLayout();
    endTextEdit();

    if (m_publication) {
        connect(m_publication, &Doc::Publication::changed, this, [this] {
            // An object the selection names may have gone — undo can remove one.
            QStringList live;
            for (const QString &id : m_selection) {
                if (m_publication->object(id))
                    live.append(id);
            }
            if (live != m_selection) {
                m_selection = live;
                Q_EMIT selectionChanged();
            }
            // Undo can take away the picture the ants are on, too.
            if (hasPixelSelection() && !m_publication->object(m_pixelPicture))
                clearPixelSelection();
            viewport()->update();
        });
        connect(m_publication, &Doc::Publication::structureChanged, this, [this] {
            invalidateLayout();
            updateScrollBars();
            viewport()->update();
            Q_EMIT viewChanged();
        });
        connect(m_publication, &Doc::Publication::guidesChanged, this, [this] {
            QStringList live;
            for (const QString &id : m_guideSelection) {
                if (m_publication->guide(id))
                    live.append(id);
            }
            if (live != m_guideSelection) {
                m_guideSelection = live;
                Q_EMIT guideSelectionChanged();
            }
            viewport()->update();
        });
        connect(m_publication, &Doc::Publication::editingMasterChanged, this, [this] {
            // A master has no layers and no page number; the selection on the
            // page it came from means nothing here.
            invalidateLayout();
            m_selection.clear();
            m_guideSelection.clear();
            endTextEdit();
            Q_EMIT selectionChanged();
            Q_EMIT guideSelectionChanged();
            viewport()->update();
        });
        connect(m_publication, &Doc::Publication::currentPageChanged, this, [this] {
            invalidateLayout();
            m_guideSelection.clear();
            Q_EMIT guideSelectionChanged();
            updateScrollBars();
            viewport()->update();
            Q_EMIT viewChanged();
        });
    }

    if (m_undo) {
        // An undo reloads the whole publication, and the reload announces a new
        // current page and a new editing master — which the handlers above read,
        // correctly, as "this is a different document, the selection means
        // nothing". For an undo that is wrong: the object the person had
        // selected is still there afterwards, and X9 leaves the selection on it.
        // So the selection is stashed across the reload and put back after it.
        // setSelection() drops whatever the undo removed, which is what makes
        // undoing a Draw leave nothing selected rather than a dangling id.
        //
        // The same goes for a caret: Ctrl+Z while typing undoes the typing and
        // leaves you typing, in every editor there is. The reload ended the
        // edit, so it is opened again on the same object with the caret where
        // it was, as near as the restored text allows. Without it the next
        // Backspace went to the canvas and deleted the whole object (JAN-1055).
        connect(m_undo, &Doc::UndoStack::aboutToApplySnapshot, this, [this] {
            m_snapshotSelection = m_selection;
            m_snapshotGuideSelection = m_guideSelection;
            const bool editing = m_text && m_text->isActive();
            m_snapshotTextFrame = editing ? m_text->caretFrameId() : QString();
            m_snapshotCaret = editing ? m_text->caret() : Text::Caret();
            // The end of the highlight that is not the caret.
            const Text::Range lit = editing ? m_text->selection() : Text::Range();
            m_snapshotAnchor = lit.from == m_snapshotCaret ? lit.to : lit.from;
        });
        connect(m_undo, &Doc::UndoStack::snapshotApplied, this, [this] {
            setSelection(m_snapshotSelection);
            setGuideSelection(m_snapshotGuideSelection);
            m_snapshotSelection.clear();
            m_snapshotGuideSelection.clear();
            const QString frame = std::exchange(m_snapshotTextFrame, QString());
            if (!frame.isEmpty() && m_publication && m_publication->object(frame)) {
                beginTextEdit(frame);
                if (m_text && m_text->isActive()) {
                    // The highlight as well as the caret: JAN-1151's Ctrl+Z of
                    // a colour from the bar left only a caret, so the letters
                    // had to be found and highlighted again. Its anchor first,
                    // then the caret extends to it, so the caret's end is the
                    // one that is revealed.
                    m_text->setCaret(m_snapshotAnchor);
                    m_text->setCaret(m_snapshotCaret, true);
                }
            }
        });
    }

    updateScrollBars();
    viewport()->update();
    Q_EMIT selectionChanged();
    Q_EMIT viewChanged();
}

// --------------------------------------------------------------- view options

QStringList CanvasView::viewOptionNames()
{
    // The names are the View menu's own ids, so the window wires a menu item
    // to a canvas option without a translation table in between.
    return {QStringLiteral("ruler-guides"),        QStringLiteral("margin-guides"),
            QStringLiteral("row-and-column-guides"), QStringLiteral("bleed-guides"),
            QStringLiteral("dot-grid"),            QStringLiteral("baseline-grid"),
            QStringLiteral("crosshair"),           QStringLiteral("frame-edges"),
            QStringLiteral("master-page-objects"),
            // The two `P3` additions, both named after their View menu items
            // (UI spec §3): the paragraph and space marks, and the arrows
            // between linked frames plus the overflow indicator.
            QStringLiteral("formatting-marks"),    QStringLiteral("text-flow-indicators"),
            QStringLiteral("snapping"),
            QStringLiteral("snap-grid"),           QStringLiteral("snap-guides"),
            QStringLiteral("snap-margins"),        QStringLiteral("snap-objects"),
            QStringLiteral("snap-dynamic-guides")};
}

QStringList CanvasView::cleanDesignOptionNames()
{
    // §13.3's four kinds of layout guide, which is what X9's Clean Design
    // hides: "the page margins and guides are not currently displayed"
    // (`6d1h64D-Uq4`). Not the two grids and not the crosshair — those are
    // drawing aids rather than the layout's own furniture, and X9 leaves them
    // alone.
    return {QStringLiteral("ruler-guides"), QStringLiteral("margin-guides"),
            QStringLiteral("row-and-column-guides"), QStringLiteral("bleed-guides")};
}

bool CanvasView::viewOption(const QString &name) const
{
    return m_viewOptions.value(name, false);
}

void CanvasView::setViewOption(const QString &name, bool on)
{
    // A name this canvas does not hold is a caller bug, not a no-op worth
    // keeping quiet about: the view options and the View menu's ids are one
    // `snap-to.` apart, and a silent return let the Options dialog's
    // dynamic-guides preference do nothing for as long as it existed
    // (JAN-880). Said the way connectViewOptions() says it for a missing menu
    // item, and with qWarning rather than Q_ASSERT so the build people run is
    // the one that says it.
    if (!m_viewOptions.contains(name)) {
        qWarning("no canvas view option \"%s\"", qPrintable(name));
        return;
    }
    if (m_viewOptions.value(name) == on)
        return;
    m_viewOptions.insert(name, on);
    // Showing one of the four by hand is a decision that Clean Design is over.
    // Leaving it lit would be a button claiming the guides are hidden over a
    // page that is drawing them.
    if (on && m_cleanDesign && cleanDesignOptionNames().contains(name)) {
        m_cleanDesign = false;
        m_cleanDesignWere.clear();
    }
    applyCursor();
    viewport()->update();
}

void CanvasView::setCleanDesign(bool on)
{
    if (m_cleanDesign == on)
        return;
    const QStringList names = cleanDesignOptionNames();
    if (on) {
        m_cleanDesignWere.clear();
        for (const QString &name : names)
            if (viewOption(name))
                m_cleanDesignWere.append(name);
        // Set the flag first: `setViewOption` clears it on the way *on*, and
        // these four calls are going the other way.
        m_cleanDesign = true;
        for (const QString &name : names)
            setViewOption(name, false);
    } else {
        m_cleanDesign = false;
        const QStringList were = m_cleanDesignWere;
        m_cleanDesignWere.clear();
        for (const QString &name : were)
            setViewOption(name, true);
    }
    viewport()->update();
}

void CanvasView::setSnapTolerance(int pixels)
{
    m_snapTolerance = qBound(0, pixels, 64);
}

// ---------------------------------------------------------------- the layout

QString CanvasView::viewModeName(ViewMode mode)
{
    switch (mode) {
    case ViewMode::Spread:
        return QStringLiteral("Spread");
    case ViewMode::Booklet:
        return QStringLiteral("Booklet");
    case ViewMode::Multi:
        return QStringLiteral("Multi-page");
    case ViewMode::Page:
        break;
    }
    return QStringLiteral("Page");
}

void CanvasView::setViewMode(ViewMode mode)
{
    if (m_viewMode == mode)
        return;
    m_viewMode = mode;
    invalidateLayout();
    endTextEdit();
    if (mode == ViewMode::Booklet) {
        // Booklet view is the imposed page order — a view of how the thing
        // prints, not a place to edit it (`X5` p. 251's preview modes).
        m_selection.clear();
        m_guideSelection.clear();
        Q_EMIT selectionChanged();
        Q_EMIT guideSelectionChanged();
    }
    updateScrollBars();
    if (mode == ViewMode::Booklet) {
        // Fit the first sheet of paper, both sides of it, rather than the
        // whole run: sixteen printed sides at once is a diagram, not a
        // preview. The rest is a scroll away.
        const QVector<QRectF> sheets = sheetRects();
        if (sheets.size() >= 2)
            zoomToRect(sheets.at(0).united(sheets.at(1)).adjusted(-24, -24, 24, 24));
        else
            zoomToFitSpread();
    }
    if (mode == ViewMode::Multi)
        zoomToFitSpread();
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::setMultiPageGrid(int columns, int rows)
{
    const int wantColumns = qMax(1, columns);
    const int wantRows = qMax(1, rows);
    const bool sameGrid = wantColumns == m_multiColumns && wantRows == m_multiRows;
    m_multiColumns = wantColumns;
    m_multiRows = wantRows;
    if (m_viewMode != ViewMode::Multi) {
        // setViewMode() invalidates the layout and fits the block, so the grid
        // only has to be set before it is asked for.
        setViewMode(ViewMode::Multi);
        return;
    }
    if (sameGrid)
        return;
    invalidateLayout();
    updateScrollBars();
    zoomToFitSpread();
    viewport()->update();
    Q_EMIT viewChanged();
}

const QVector<CanvasView::Placement> &CanvasView::placements() const
{
    if (m_layoutDirty)
        rebuildLayout();
    return m_placements;
}

const QVector<QRectF> &CanvasView::sheetRects() const
{
    if (m_layoutDirty)
        rebuildLayout();
    return m_sheets;
}

QPointF CanvasView::sheetOrigin(const Doc::Impose::Sheet &sheet) const
{
    // One row per sheet of paper, its front on the left and its back on the
    // right — which is how a duplex job is actually collated, and what makes
    // the preview answer "what comes out of the printer" rather than "what
    // order are the sides in".
    const double width = sheet.size.width() + kSheetGap;
    const double height = sheet.size.height() + kSheetGap;
    return QPointF(sheet.front ? 0 : width, sheet.paper * height);
}

CanvasView::Placement CanvasView::placementAt(const QPointF &scenePoint) const
{
    const QVector<Placement> &places = placements();
    // Topmost first: a later placement is drawn over an earlier one.
    for (int i = places.size() - 1; i >= 0; --i) {
        if (places.at(i).rect().contains(scenePoint))
            return places.at(i);
    }
    return {};
}

QPointF CanvasView::currentPageOrigin() const
{
    if (m_layoutDirty)
        rebuildLayout();
    return m_currentOrigin;
}

void CanvasView::invalidateLayout()
{
    m_layoutDirty = true;
}

void CanvasView::rebuildLayout() const
{
    m_layoutDirty = false;
    m_placements.clear();
    m_sheets.clear();
    m_layoutRect = QRectF();
    m_currentOrigin = QPointF();
    if (!m_publication)
        return;

    const Doc::PageSetup setup = m_publication->setup();
    const QSizeF size = setup.size();
    if (size.isEmpty())
        return;

    if (m_publication->isEditingMaster()) {
        // A master is edited as a single page, whatever the view mode: it is
        // not a page of the publication and has no place in a spread or on a
        // printed sheet.
        Placement one;
        one.page = -1;
        one.size = size;
        m_placements.append(one);
    } else if (m_viewMode == ViewMode::Page) {
        Placement one;
        one.page = m_publication->currentPageIndex();
        one.size = size;
        m_placements.append(one);
    } else if (m_viewMode == ViewMode::Multi) {
        // X9's multi-page view (`X5` p. 47). The grid shows the **block** the
        // current page is in rather than every page of the publication: "four
        // pages at a time" is the whole point of it, and a 100-page scroll
        // would be the Pages panel with the wrong zoom.
        const int perBlock = m_multiColumns * m_multiRows;
        const int block = m_publication->currentPageIndex() / perBlock;
        const double stepX = size.width() + kPageGap;
        const double stepY = size.height() + kPageGap;
        for (int i = 0; i < perBlock; ++i) {
            const int page = block * perBlock + i;
            if (page >= m_publication->pageCount())
                break;
            Placement place;
            place.page = page;
            place.size = size;
            place.origin = QPointF((i % m_multiColumns) * stepX, (i / m_multiColumns) * stepY);
            m_placements.append(place);
        }
    } else if (m_viewMode == ViewMode::Spread) {
        const QVector<int> pages =
            m_publication->spreadFor(m_publication->currentPageIndex());
        for (int i = 0; i < pages.size(); ++i) {
            Placement place;
            place.page = pages.at(i);
            place.size = size;
            // The first page of a publication with facing pages stands alone
            // on the *right* of its spread, which is how a bound book opens.
            const bool loneRight =
                pages.size() == 1 && pages.first() == 0 && setup.facingPages;
            place.origin = QPointF((loneRight ? 1 : i) * size.width(), 0);
            m_placements.append(place);
        }
    } else {
        const Doc::Impose::Result imposed = m_publication->imposition();
        for (const Doc::Impose::Sheet &sheet : imposed.sheets) {
            const QPointF corner = sheetOrigin(sheet);
            m_sheets.append(QRectF(corner, sheet.size));
            for (const Doc::Impose::Place &place : sheet.places) {
                if (place.page < 0)
                    continue;
                Placement p;
                p.page = place.page;
                p.origin = place.rect.topLeft() + corner;
                p.size = place.rect.size();
                p.rotation = place.rotation;
                m_placements.append(p);
            }
        }
    }

    for (const QRectF &sheet : m_sheets)
        m_layoutRect = m_layoutRect.isNull() ? sheet : m_layoutRect.united(sheet);
    for (const Placement &place : m_placements) {
        m_layoutRect =
            m_layoutRect.isNull() ? place.rect() : m_layoutRect.united(place.rect());
    }
    if (m_layoutRect.isNull()) {
        m_layoutRect = QRectF(QPointF(0, 0), size);
    } else {
        // The bleed hangs outside the trim and has to be reachable.
        m_layoutRect = m_layoutRect.adjusted(-setup.bleed, -setup.bleed, setup.bleed,
                                             setup.bleed);
    }

    const int current =
        m_publication->isEditingMaster() ? -1 : m_publication->currentPageIndex();
    for (const Placement &place : m_placements) {
        if (place.page == current) {
            m_currentOrigin = place.origin;
            break;
        }
    }
}

// ---------------------------------------------------------------- geometry

double CanvasView::scale() const
{
    // 100% means the page at its physical size. A point is 1/72 inch, so the
    // conversion is the screen's own resolution — which is also what makes the
    // rulers agree with a real ruler held against the glass.
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    return m_zoom * dpi / 72.0;
}

QRectF CanvasView::pageRect() const
{
    if (!m_publication)
        return {};
    const Doc::PageSetup s = m_publication->setup();
    return QRectF(0, 0, s.width, s.height);
}

QRectF CanvasView::layoutRect() const
{
    if (m_layoutDirty)
        rebuildLayout();
    return m_layoutRect;
}

QRectF CanvasView::sceneRect() const
{
    const QRectF layout = layoutRect();
    if (layout.isEmpty())
        return QRectF(0, 0, 1, 1);
    // The pasteboard margin is a token in logical pixels; on the scene it is a
    // measurement, so it is converted once at the current zoom.
    const double margin = Tokens::px(QStringLiteral("pasteboard-margin"), 48)
        / (scale() > 0 ? scale() : 1.0);
    return layout.adjusted(-margin, -margin, margin, margin);
}

QPointF CanvasView::toViewport(const QPointF &pagePoint) const
{
    const double s = scale();
    const QRectF scene = sceneRect();
    const QSizeF content(scene.width() * s, scene.height() * s);
    // When the scene is smaller than the viewport it is centred, which is what
    // makes a page at Fit Page sit in the middle rather than in the corner.
    const double cx = content.width() < viewport()->width()
        ? (viewport()->width() - content.width()) / 2.0
        : -horizontalScrollBar()->value();
    const double cy = content.height() < viewport()->height()
        ? (viewport()->height() - content.height()) / 2.0
        : -verticalScrollBar()->value();
    const QPointF scenePoint = pagePoint + currentPageOrigin();
    return QPointF((scenePoint.x() - scene.left()) * s + cx,
                   (scenePoint.y() - scene.top()) * s + cy);
}

QPointF CanvasView::toPage(const QPointF &viewportPoint) const
{
    const double s = scale();
    if (qFuzzyIsNull(s))
        return {};
    const QPointF zero = toViewport(QPointF(0, 0));
    return QPointF((viewportPoint.x() - zero.x()) / s, (viewportPoint.y() - zero.y()) / s);
}

QRectF CanvasView::toViewport(const QRectF &pageRectIn) const
{
    const QPointF tl = toViewport(pageRectIn.topLeft());
    const QPointF br = toViewport(pageRectIn.bottomRight());
    return QRectF(tl, br).normalized();
}

void CanvasView::updateScrollBars()
{
    const double s = scale();
    const QRectF scene = sceneRect();
    const int w = int(qCeil(scene.width() * s));
    const int h = int(qCeil(scene.height() * s));

    horizontalScrollBar()->setRange(0, qMax(0, w - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    horizontalScrollBar()->setSingleStep(qMax(1, viewport()->width() / 20));
    verticalScrollBar()->setRange(0, qMax(0, h - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(qMax(1, viewport()->height() / 20));

    // A bar only when there is more than the page to see. Jan, 11 December:
    // *"when the page width is smaller than the canvas... do not show the
    // scroll bar. Same for the vertical scroll bar."*
    //
    // `ScrollBarAsNeeded` alone does not do it, and the reason is the desk: the
    // range above is the *scene*, which is the page plus `--pasteboard-margin`
    // of desk all round it, so it is never empty and a fitted page still had a
    // bar down each side. The question Jan is asking is about the page, so the
    // page is what decides — and the desk is still reachable, by the pan drags
    // and by a bar as soon as a zoom makes the page bigger than the window.
    //
    // The policy is read before it is written because setting it relayouts the
    // scroll area, which resizes the viewport, which comes back through here: a
    // write on every pass would be an endless one.
    const QRectF page = pageRect();
    const auto bar = [](bool fits) {
        return fits ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded;
    };
    const Qt::ScrollBarPolicy wantH = bar(!page.isEmpty()
                                          && page.width() * s <= viewport()->width());
    const Qt::ScrollBarPolicy wantV = bar(!page.isEmpty()
                                          && page.height() * s <= viewport()->height());
    if (horizontalScrollBarPolicy() != wantH)
        setHorizontalScrollBarPolicy(wantH);
    if (verticalScrollBarPolicy() != wantV)
        setVerticalScrollBarPolicy(wantV);
}

void CanvasView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    // The default view is a function of the viewport, and the view is asked for
    // it before it has one: MainWindow sets the publication and calls
    // zoomToDefault() from its constructor, long before the window is shown and
    // the layout has given the canvas its size. So the opening zoom was
    // computed against a viewport a few hundred pixels wide and never
    // recomputed, which is the whole of "the page opens a strip in a wide
    // canvas" — the fit was working exactly as written on a number that was
    // wrong by a factor of five.
    //
    // Re-fitting on every resize while the default is still owed also covers
    // the Wayland case, where the compositor hands the toplevel its real size
    // in a second pass after the layout has already settled on one. It covers
    // one more pass now that the bars come and go (ScrollBarAsNeeded, in the
    // constructor): dropping a bar gives the viewport ten pixels back, and the
    // fit that is then one bar's width short is re-taken rather than left. The
    // flag is cleared the moment a person chooses a zoom, so this can never
    // take a view back off them.
    if (m_defaultZoomPending)
        fitPageToViewport();
    updateScrollBars();
    Q_EMIT viewChanged();
}

void CanvasView::scrollContentsBy(int dx, int dy)
{
    QAbstractScrollArea::scrollContentsBy(dx, dy);
    Q_EMIT viewChanged();
}

// -------------------------------------------------------------------- zoom

void CanvasView::setZoom(double zoom, const QPoint &anchor)
{
    // Cleared before the early return, because asking for the zoom the view is
    // already at is still a person naming a zoom, and a later resize must not
    // pull them back to fit-width for having picked it.
    m_defaultZoomPending = false;

    const double next = qBound(kZoomMin, zoom, kZoomMax);
    if (qFuzzyCompare(next, m_zoom))
        return;

    const QPoint at = anchor.x() >= 0
        ? anchor
        : QPoint(viewport()->width() / 2, viewport()->height() / 2);
    const QPointF pageUnderAnchor = toPage(QPointF(at));

    m_zoom = next;
    updateScrollBars();

    // Put the same page point back under the anchor, so zooming does not walk
    // the page out of the window.
    const QPointF now = toViewport(pageUnderAnchor);
    const QPointF delta = now - QPointF(at);
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(qRound(delta.x())));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(qRound(delta.y())));

    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomToFitPage()
{
    // View ▸ Fit Page and the Fit button are a person naming this view, which
    // zoomToDefault()'s comment already records as deliberately not coming
    // through it. So it settles the default too — and it has to, even though
    // the default is now this same fit: a person who asks for Fit Page has
    // chosen a zoom, and a later resize must leave it where they put it rather
    // than re-fit it behind them.
    m_defaultZoomPending = false;
    fitPageToViewport();
}

void CanvasView::fitPageToViewport()
{
    const QRectF page = pageRect();
    if (page.isEmpty())
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double pad = 24.0;

    // To a fixed point, because the fit changes its own input. `updateScrollBars()`
    // decides each bar from the page at the new zoom, and taking a bar away gives
    // the viewport that bar's extent back — so the one-pass fit was left short by
    // exactly the bar it had just made unnecessary, with no way to notice.
    //
    // resizeEvent()'s `m_defaultZoomPending` re-fit does not cover it: that fires
    // when the *view* is resized, and this is the **viewport** changing inside a
    // view that stayed the same size. Measured on JAN-509 — a 350x495 page in a
    // 388x571 viewport where the fit wanted 364 wide, 14px short, which is one
    // bar's extent plus the pad's own rounding. It only showed up now because
    // §11.1's fourth group narrows the canvas enough to change which bars the
    // opening view needs; the fault is older than the group.
    //
    // Three passes, not `while`: each pass can only remove a bar it needed or add
    // one it did not, so it settles in two in practice, and a bound is the
    // difference between converging and oscillating in a paint path.
    QSize was;
    for (int pass = 0; pass < 3 && viewport()->size() != was; ++pass) {
        was = viewport()->size();
        const double zx = (viewport()->width() - pad) / (page.width() * dpi / 72.0);
        const double zy = (viewport()->height() - pad) / (page.height() * dpi / 72.0);
        m_zoom = qBound(kZoomMin, qMin(zx, zy), kZoomMax);
        updateScrollBars();
    }
    // Centre the *page*, not the scene. The scene is the page plus the
    // pasteboard all round it and is always bigger, so scrolling to the top of
    // the scene would leave the page hanging off the bottom of a window it
    // was just made to fit.
    centreOn(page.center());
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomToFitSpread()
{
    m_defaultZoomPending = false;

    const QRectF layout = layoutRect();
    if (layout.isEmpty())
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double pad = 24.0;
    const double zx = (viewport()->width() - pad) / (layout.width() * dpi / 72.0);
    const double zy = (viewport()->height() - pad) / (layout.height() * dpi / 72.0);
    m_zoom = qBound(kZoomMin, qMin(zx, zy), kZoomMax);
    updateScrollBars();
    // The layout is in scene coordinates and centreOn() takes page ones, so
    // the current page's offset comes back off first.
    centreOn(layout.center() - currentPageOrigin());
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::centreOn(const QPointF &pagePoint)
{
    const QPointF at = toViewport(pagePoint);
    const QPointF want(viewport()->width() / 2.0, viewport()->height() / 2.0);
    horizontalScrollBar()->setValue(horizontalScrollBar()->value()
                                    + int(qRound(at.x() - want.x())));
    verticalScrollBar()->setValue(verticalScrollBar()->value()
                                  + int(qRound(at.y() - want.y())));
}

void CanvasView::zoomToFitWidth()
{
    const QRectF page = pageRect();
    if (page.isEmpty())
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double pad = 24.0;
    m_zoom = qBound(kZoomMin, (viewport()->width() - pad) / (page.width() * dpi / 72.0), kZoomMax);
    updateScrollBars();
    const QPointF topLeft = toViewport(page.topLeft());
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(qRound(topLeft.y())));
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomToDefault()
{
    // Set before fitting, not after: the view owes its default from here until
    // somebody chooses a zoom, and resizeEvent() is what finally pays it once
    // the viewport is real. See the note there.
    m_defaultZoomPending = true;
    fitPageToViewport();
}

void CanvasView::zoomActualSize()
{
    setZoom(1.0);
}

void CanvasView::zoomToRect(const QRectF &pageRectIn)
{
    m_defaultZoomPending = false;

    const QRectF r = pageRectIn.normalized();
    if (r.width() < 0.5 || r.height() < 0.5)
        return;
    const double dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    const double zx = viewport()->width() / (r.width() * dpi / 72.0);
    const double zy = viewport()->height() / (r.height() * dpi / 72.0);
    m_zoom = qBound(kZoomMin, qMin(zx, zy), kZoomMax);
    updateScrollBars();
    centreOn(r.center());
    viewport()->update();
    Q_EMIT viewChanged();
}

void CanvasView::zoomIn(const QPoint &anchor)
{
    for (double stop : kZoomStops) {
        if (stop > m_zoom * 1.001) {
            setZoom(stop, anchor);
            return;
        }
    }
    setZoom(kZoomMax, anchor);
}

void CanvasView::zoomOut(const QPoint &anchor)
{
    double best = kZoomMin;
    for (double stop : kZoomStops) {
        if (stop < m_zoom * 0.999)
            best = stop;
    }
    setZoom(best, anchor);
}

void CanvasView::setRulerOrigin(const QPointF &pagePoint)
{
    if (m_rulerOrigin == pagePoint)
        return;
    m_rulerOrigin = pagePoint;
    viewport()->update();
    Q_EMIT viewChanged();
}

// -------------------------------------------------------------------- tools

void CanvasView::setTool(const QString &id)
{
    // JAN-1066: a crop tool chosen with ants on show starts its frame at their
    // bounds, as PhotoCraft's Crop tool does; the Irregular Crop takes their
    // shape too. Choosing it again while it is already the tool — ants brought
    // back by Select ▸ Reselect, say — crops as well (JAN-1076).
    const bool cropToAnts =
        (id == QLatin1String("square-crop") || id == QLatin1String("irregular-crop"))
        && hasPixelSelection();
    if (m_tool == id) {
        if (cropToAnts)
            cropToPixelSelection(id == QLatin1String("irregular-crop"));
        // JAN-1142: choosing a text tool again while its text is still being
        // typed is starting afresh, so the next press draws a new box rather
        // than being spent finishing the old one. Jan had to pick another
        // tool and come back before the Text tool would draw again.
        if (isTextTool(id))
            endTextEdit();
        return;
    }
    endTextEdit();
    // A curve part way through the Pen is kept, not thrown away: changing
    // tool is not a cancellation, and PagePlus keeps it too.
    finishCurve(true);
    m_tool = id;
    m_drag = Drag::None;
    m_brushStroke.reset();
    m_brushBefore = QImage();
    m_stroke.clear();
    m_lasso.clear();
    m_polygon.clear();
    m_dragNode = -1;
    m_dragSlider = -1;
    m_dragMeshNode = -1;
    m_warpNode = -1;
    m_pivotSet = false;
    setFeedback(QString());
    setNodeSelection({});
    if (id != QLatin1String("guide") && !m_guideSelection.isEmpty()) {
        m_guideSelection.clear();
        Q_EMIT guideSelectionChanged();
    }
    if (cropToAnts)
        cropToPixelSelection(id == QLatin1String("irregular-crop"));
    applyCursor();
    viewport()->update();
}

void CanvasView::setShapeKind(ObjectType type)
{
    m_shapeKind = type;
}

QString CanvasView::toolCursorName(Qt::KeyboardModifiers modifiers) const
{
    // A middle-drag pans whatever the tool is, and the hand says so.
    if (m_drag == Drag::Pan)
        return QStringLiteral("closed-hand");
    if (m_tool == QLatin1String("pan") || m_spacePanning)
        return QStringLiteral("open-hand");
    if (m_tool == QLatin1String("zoom"))
        return (modifiers & Qt::ShiftModifier) ? QStringLiteral("zoom-out")
                                               : QStringLiteral("zoom-in");
    if (m_tool == QLatin1String("pointer")) {
        // The crosshair cursor is the current PAGEdesigner's own option
        // (docs/CARRY-OVER.md §1) and it is a help when placing by eye.
        return viewOption(QStringLiteral("crosshair")) ? QStringLiteral("cross")
                                                       : QStringLiteral("arrow");
    }
    if (m_tool == QLatin1String("guide"))
        return QStringLiteral("cross");
    // Alt with the Fill tool or the Brush picks a colour (JAN-1067), and the
    // pointer says so before the click, as PhotoCraft's does.
    if ((modifiers & Qt::AltModifier)
        && (isFillTool() || m_tool == QLatin1String("brush")))
        return QStringLiteral("eyedropper");
    // Every other tool wears its own: the crosshair or I-beam that says where
    // the click lands, and the tool's rail icon beside it (JAN-1035).
    return m_tool;
}

void CanvasView::setViewportCursor(const QString &name)
{
    // The system's own shapes where there is one, so a move or a resize looks
    // like it does in every other window on the desktop.
    static const QHash<QString, Qt::CursorShape> system = {
        {QStringLiteral("arrow"), Qt::ArrowCursor},
        {QStringLiteral("cross"), Qt::CrossCursor},
        {QStringLiteral("ibeam"), Qt::IBeamCursor},
        {QStringLiteral("open-hand"), Qt::OpenHandCursor},
        {QStringLiteral("closed-hand"), Qt::ClosedHandCursor},
        {QStringLiteral("move"), Qt::SizeAllCursor},
        {QStringLiteral("resize-fdiag"), Qt::SizeFDiagCursor},
        {QStringLiteral("resize-bdiag"), Qt::SizeBDiagCursor},
        {QStringLiteral("resize-ver"), Qt::SizeVerCursor},
        {QStringLiteral("resize-hor"), Qt::SizeHorCursor},
        {QStringLiteral("split-h"), Qt::SplitHCursor},
        {QStringLiteral("split-v"), Qt::SplitVCursor},
    };
    if (name == m_cursorName)
        return;
    m_cursorName = name;
    const auto it = system.constFind(name);
    if (it != system.cend())
        viewport()->setCursor(*it);
    else
        viewport()->setCursor(ToolCursors::cursor(name));
}

void CanvasView::applyCursor()
{
    applyCursor(QGuiApplication::keyboardModifiers());
}

void CanvasView::applyCursor(Qt::KeyboardModifiers mods)
{
    followCropMarkers(mods);
    // Where the pointer is, when it is over the canvas, so a tool switch or a
    // modifier shows the hover cursor at once rather than on the next move.
    const QPoint vp = viewport()->mapFromGlobal(QCursor::pos());
    if (m_drag == Drag::None && m_publication && viewport()->rect().contains(vp))
        setViewportCursor(hoverCursorName(vp, toPage(QPointF(vp)), mods));
    else
        setViewportCursor(toolCursorName(mods));
}

void CanvasView::followCropMarkers(Qt::KeyboardModifiers mods)
{
    // JAN-1105: with Shift down the selected picture's handles crop, so they
    // are drawn as crop marks for as long as it is held — and through a crop
    // drag, which the press decided, whatever Shift does after it.
    const bool on = m_drag == Drag::None ? shiftCropArmed(mods) : m_shiftCrop;
    if (on == m_cropMarkers)
        return;
    m_cropMarkers = on;
    viewport()->update();
}

QString CanvasView::hoverCursorName(const QPoint &vp, const QPointF &page,
                                    Qt::KeyboardModifiers modifiers) const
{
    const bool textTool = m_tool == QLatin1String("frame-text")
        || m_tool == QLatin1String("artistic-text");
    if (m_spacePanning)
        return toolCursorName(modifiers);
    // The handles on the box being typed into resize it (JAN-1142); its
    // knob turns it and its edge moves it (JAN-1150).
    if (textTool) {
        if (showsTurnHandle() && onTurnKnob(vp, selectionKnob()))
            return QStringLiteral("rotate-handle");
        if (const Handle h = handleAt(vp); h != NoHandle)
            return cursorForHandle(h);
        if (onTextBoxEdge(vp))
            return QStringLiteral("move");
    }
    // Over the text being edited, the pointer and the text tools both place
    // the caret, which blinks in the text (TextEditor).
    if ((textTool || m_tool == QLatin1String("pointer")) && m_text && m_text->isActive()
        && !m_text->frameAt(page).isEmpty())
        return QStringLiteral("ibeam");
    // JAN-1103, JAN-1112: the knob on the stalk wears the turn cursor, and
    // with Ctrl the centre marker a crosshair — for the Pointer's selection
    // and for the ants alike. Without Ctrl the middle is what it was: a move.
    const bool ctrl = modifiers & Qt::ControlModifier;
    if (m_tool == QLatin1String("pointer") && showsTurnHandle()) {
        if (ctrl && onPivotMarker(vp, rotationCentre()))
            return QStringLiteral("cross");
        if (!ctrl && onTurnKnob(vp, selectionKnob()))
            return QStringLiteral("rotate-handle");
    }
    if (const QRectF ants = antsTurnBox(); !ants.isNull()) {
        if (ctrl && onPivotMarker(vp, antsRotationCentre()))
            return QStringLiteral("cross");
        if (!ctrl && onTurnKnob(vp, knobFor(antsRotationCentre(), QPolygonF(ants), 0)))
            return QStringLiteral("rotate-handle");
    }
    if (m_tool == QLatin1String("pointer")) {
        const Handle h = handleAt(vp);
        if (h != NoHandle)
            return shiftCropArmed(modifiers) ? QStringLiteral("square-crop") : cursorForHandle(h);
        const QString hit = objectAt(page);
        if (hit.isEmpty())
            return toolCursorName(modifiers);
        // A double-click on text puts the caret in it (mouseDoubleClickEvent),
        // so over text the Pointer says so; a drag still moves the frame.
        const PageObject *o = m_publication ? m_publication->object(hit) : nullptr;
        return o && Doc::isTextual(o->type) ? QStringLiteral("ibeam") : QStringLiteral("move");
    }
    if (textTool) {
        // A click on a text object puts the caret in it (mousePressEvent).
        const QString hit = objectAt(page);
        const PageObject *o = hit.isEmpty() ? nullptr : m_publication->object(hit);
        if (o && Doc::isTextual(o->type) && o->field == Doc::Field::None)
            return QStringLiteral("ibeam");
    }
    // The Polygonal Lasso's close badge, where the next click closes the
    // outline: near its first corner, or with Ctrl held (JAN-1060; PhotoCraft
    // polygon.rs `cursor()`).
    if (m_tool == QLatin1String("polygonal-lasso") && !m_polygon.isEmpty()) {
        const bool ctrl = (modifiers & ~m_polygonHeldFromPress) & Qt::ControlModifier;
        if ((ctrl && m_polygon.size() >= 2) || polygonNearStart(page))
            return QStringLiteral("polygonal-lasso-close");
    }
    // Inside the ants a selection tool's drag moves them, or with Ctrl their
    // pixels (JAN-1062; PhotoCraft drag.rs `cursor_over`).
    const bool selecting = m_tool == QLatin1String("lasso")
        || m_tool == QLatin1String("rectangle-select") || m_tool == QLatin1String("ellipse-select")
        || m_tool == QLatin1String("magic-wand")
        || (m_tool == QLatin1String("polygonal-lasso") && m_polygon.isEmpty());
    if (selecting && hasPixelSelection() && pixelSelection().contains(page)
        && ((modifiers & Qt::ControlModifier) ? !(modifiers & Qt::ShiftModifier)
                                              : !(modifiers & (Qt::ShiftModifier | Qt::AltModifier))
                                                  && m_selectionMode == SelectionMode::Replace))
        return QStringLiteral("move");
    if (m_tool == QLatin1String("guide")) {
        const QString over = guideAt(page);
        if (!over.isEmpty()) {
            const Doc::Guide *g = m_publication ? m_publication->guide(over) : nullptr;
            return g && g->orientation == Qt::Vertical ? QStringLiteral("split-h")
                                                       : QStringLiteral("split-v");
        }
    }
    return toolCursorName(modifiers);
}

// ---------------------------------------------------------------- selection

void CanvasView::setSelection(const QStringList &ids)
{
    QStringList live;
    for (const QString &id : ids) {
        if (m_publication && m_publication->object(id) && !live.contains(id))
            live.append(id);
    }
    // The ants are on one picture, and go when it stops being selected.
    if (hasPixelSelection() && !live.contains(m_pixelPicture))
        clearPixelSelection();
    if (live == m_selection)
        return;
    m_selection = live;
    // A cell selection is a sub-selection of one table, so it goes when the
    // object selection changes — the same rule the nodes follow (parity F).
    if (m_cellEditing)
        endCellEdit();
    m_cellRow = m_cellColumn = m_cellRowTo = m_cellColumnTo = -1;
    // The nodes on show belong to the object that was selected, so they go
    // when it does.
    m_nodeSelection.clear();
    m_dragNode = -1;
    m_pivotSet = false;
    viewport()->update();
    Q_EMIT selectionChanged();
}

void CanvasView::selectAll()
{
    if (!m_publication)
        return;
    // With marching ants on show, Select All is the whole picture, as in a
    // paint program; otherwise it is every object on the page.
    if (hasPixelSelection()) {
        selectAllPixels();
        return;
    }
    QStringList ids;
    for (const PageObject &o : m_publication->objects()) {
        if (!o.hidden && m_publication->isSelectable(o))
            ids.append(o.id);
    }
    setSelection(ids);
}

void CanvasView::clearSelection()
{
    setSelection({});
}

QRectF CanvasView::selectionBounds() const
{
    if (!m_publication)
        return {};
    QRectF out;
    for (const QString &id : m_selection) {
        if (const PageObject *o = m_publication->object(id))
            out = out.isNull() ? o->bounds() : out.united(o->bounds());
    }
    return out;
}

void CanvasView::deleteSelection()
{
    if (!m_publication || !m_undo || m_selection.isEmpty())
        return;
    // Delete with ants on a picture clears the pixels inside them and keeps
    // the picture and the selection, as Pinta's Erase Selection does.
    if (hasPixelSelection()) {
        const PageObject *object = m_publication->object(m_pixelPicture);
        if (!object)
            return;
        if (object->locked) {
            Q_EMIT hint(QStringLiteral("That picture is locked. Unlock it before deleting part "
                                       "of it."));
            return;
        }
        PicturePixels pixels = picturePixels(*object);
        if (pixels.image.isNull())
            return;
        // Each pixel clears by how much of it is selected: an anti-aliased
        // or feathered edge fades (JAN-1063).
        eraseByMask(pixels.image, pixelMask(*object, pixels));
        replacePicture(*object, pixels.image, QStringLiteral("Delete Pixels"));
        return;
    }
    QStringList removable;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (o && !o->locked)
            removable.append(id);
    }
    if (removable.isEmpty()) {
        Q_EMIT hint(QStringLiteral("That object is locked. Unlock it before deleting it."));
        return;
    }

    m_undo->begin();
    for (const QString &id : removable)
        m_publication->removeObject(id);
    m_undo->commit(removable.size() == 1 ? QStringLiteral("Delete Object")
                                         : QStringLiteral("Delete Objects"));
    m_undo->breakMerge();
    clearSelection();
}

QString CanvasView::objectAt(const QPointF &pagePoint) const
{
    if (!m_publication)
        return {};
    const QVector<PageObject> &objs = m_publication->objects();
    // Topmost first: the last in the list is drawn last and so is on top.
    for (int i = objs.size() - 1; i >= 0; --i) {
        const PageObject &o = objs.at(i);
        if (o.hidden || !m_publication->isSelectable(o))
            continue;
        if (hitsAtThisZoom(o, pagePoint))
            return o.id;
    }
    return {};
}

bool CanvasView::hitsAtThisZoom(const PageObject &object, const QPointF &pagePoint) const
{
    // An inch on screen: body text and headings at any working zoom are taken
    // by their line's box, so the hole in an e or the gap between two letters
    // is the text. Display type bigger than that is hit on its letters, as
    // Jan's 1322pt "6" has to be (JAN-1031) — its line's box is the page.
    const double lineBoxBelow = 96.0 / qMax(0.01, scale());
    return m_publication->hits(object, pagePoint, lineBoxBelow);
}

// ------------------------------------------------------------------- guides

void CanvasView::setGuideSelection(const QStringList &ids)
{
    QStringList live;
    for (const QString &id : ids) {
        if (m_publication && m_publication->guide(id) && !live.contains(id))
            live.append(id);
    }
    if (live == m_guideSelection)
        return;
    m_guideSelection = live;
    viewport()->update();
    Q_EMIT guideSelectionChanged();
}

QString CanvasView::guideAt(const QPointF &pagePoint) const
{
    if (!m_publication || !viewOption(QStringLiteral("ruler-guides")))
        return {};
    // The hit area is in screen pixels, so a guide is as easy to grab at Fit
    // Page as it is at 400%.
    const double tolerance = 4.0 / qMax(0.01, scale());
    for (const Doc::Guide &g : m_publication->guides()) {
        const double at = g.orientation == Qt::Vertical ? pagePoint.x() : pagePoint.y();
        if (qAbs(at - g.position) <= tolerance)
            return g.id;
    }
    return {};
}

QString CanvasView::newGuide(Qt::Orientation orientation)
{
    if (!m_publication || !m_undo)
        return {};
    const Doc::PageSetup s = m_publication->setup();
    m_undo->begin();
    const QString id = m_publication->addGuide(
        orientation, orientation == Qt::Vertical ? s.width / 2.0 : s.height / 2.0);
    m_undo->commit(QStringLiteral("New Guide"));
    m_undo->breakMerge();
    if (!id.isEmpty())
        setGuideSelection({id});
    return id;
}

void CanvasView::duplicateSelectedGuides()
{
    if (!m_publication || !m_undo || m_guideSelection.isEmpty())
        return;
    QStringList made;
    m_undo->begin();
    for (const QString &id : m_guideSelection) {
        const Doc::Guide *g = m_publication->guide(id);
        if (!g)
            continue;
        // Far enough off the original to be grabbed separately.
        const QString copy = m_publication->addGuide(g->orientation, g->position + 10);
        if (!copy.isEmpty())
            made.append(copy);
    }
    m_undo->commit(QStringLiteral("Duplicate Guide"));
    m_undo->breakMerge();
    setGuideSelection(made);
}

void CanvasView::deleteSelectedGuides()
{
    if (!m_publication || !m_undo || m_guideSelection.isEmpty())
        return;
    m_undo->begin();
    for (const QString &id : m_guideSelection)
        m_publication->removeGuide(id);
    m_undo->commit(m_guideSelection.size() == 1 ? QStringLiteral("Delete Guide")
                                                : QStringLiteral("Delete Guides"));
    m_undo->breakMerge();
    setGuideSelection({});
}

void CanvasView::beginRulerGuide(Qt::Orientation orientation, double position)
{
    if (!m_publication || !m_undo || m_publication->guidesLocked())
        return;
    m_undo->begin();
    m_rulerGuide = m_publication->addGuide(orientation, position);
    // The whole gesture is one undo entry: making the guide and dragging it
    // into place carry the same merge key, so one Undo takes the guide away
    // rather than leaving it at the top of the page.
    m_undo->commit(QStringLiteral("New Guide"), QStringLiteral("guide:") + m_rulerGuide);
    setGuideSelection({m_rulerGuide});
    Q_EMIT hint(QStringLiteral("Drop the guide on the page. Drop it back on the ruler to "
                               "throw it away."));
}

void CanvasView::updateRulerGuide(double position)
{
    if (m_rulerGuide.isEmpty() || !m_publication || !m_undo)
        return;
    const Doc::Guide *g = m_publication->guide(m_rulerGuide);
    if (!g)
        return;
    m_undo->begin();
    m_publication->moveGuide(m_rulerGuide, snapGuide(g->orientation, position));
    m_undo->commit(QStringLiteral("New Guide"), QStringLiteral("guide:") + m_rulerGuide);
    viewport()->update();
}

void CanvasView::finishRulerGuide(bool discard)
{
    if (m_rulerGuide.isEmpty())
        return;
    if (discard && m_publication && m_undo) {
        m_undo->begin();
        m_publication->removeGuide(m_rulerGuide);
        m_undo->commit(QStringLiteral("New Guide"), QStringLiteral("guide:") + m_rulerGuide);
        setGuideSelection({});
    }
    if (m_undo)
        m_undo->breakMerge();
    m_rulerGuide.clear();
    m_snappedX = m_snappedY = false;
    viewport()->update();
}

// ------------------------------------------------------------------ snapping

QPointF CanvasView::snapDelta(const QRectF &rect, const QStringList &ignore)
{
    m_snappedX = m_snappedY = false;
    if (!m_publication || !viewOption(QStringLiteral("snapping")))
        return {};

    const double tolerance = m_snapTolerance / qMax(0.01, scale());
    const Doc::PageSetup setup = m_publication->setup();

    Doc::Snap::Request request;
    request.rect = rect;
    request.tolerance = tolerance;

    const auto add = [](QVector<Doc::Snap::Line> &into, double at, Source source) {
        Doc::Snap::Line line;
        line.at = at;
        line.source = source;
        into.append(line);
    };

    // The order is the priority order: a guide the user put there beats a
    // margin, and the grid — which is everywhere — comes last.
    if (viewOption(QStringLiteral("snap-guides"))) {
        for (const Doc::Guide &g : m_publication->guides()) {
            if (g.orientation == Qt::Vertical)
                add(request.vertical, g.position, Source::Guide);
            else
                add(request.horizontal, g.position, Source::Guide);
        }
    }
    if (viewOption(QStringLiteral("snap-margins"))) {
        const QRectF m = setup.marginRect();
        add(request.vertical, m.left(), Source::Margin);
        add(request.vertical, m.right(), Source::Margin);
        add(request.horizontal, m.top(), Source::Margin);
        add(request.horizontal, m.bottom(), Source::Margin);
        // The page edges too: an object flush with the trim is a real target.
        add(request.vertical, 0, Source::Page);
        add(request.vertical, setup.width, Source::Page);
        add(request.horizontal, 0, Source::Page);
        add(request.horizontal, setup.height, Source::Page);
        for (double x : setup.columnGuides())
            add(request.vertical, x, Source::RowColumn);
        for (double y : setup.rowGuides())
            add(request.horizontal, y, Source::RowColumn);
    }
    const bool objects = viewOption(QStringLiteral("snap-objects"));
    const bool dynamic = viewOption(QStringLiteral("snap-dynamic-guides"));
    if (objects || dynamic) {
        for (const PageObject &o : m_publication->objects()) {
            if (o.hidden || ignore.contains(o.id))
                continue;
            const QRectF b = o.bounds();
            if (objects) {
                add(request.vertical, b.left(), Source::Object);
                add(request.vertical, b.right(), Source::Object);
                add(request.horizontal, b.top(), Source::Object);
                add(request.horizontal, b.bottom(), Source::Object);
            }
            if (dynamic) {
                // A dynamic guide is the alignment itself: centres and
                // middles, shown only while the drag is happening (§13.3).
                add(request.vertical, b.center().x(), Source::Dynamic);
                add(request.horizontal, b.center().y(), Source::Dynamic);
            }
        }
    }
    // Only a grid that is on screen is snapped to. Snapping to an invisible
    // grid moves things for no reason the user can see, so View ▸ Dot Grid
    // gates it — which is also why §13.3 defaults the grid off and the snap on.
    if (viewOption(QStringLiteral("snap-grid")) && viewOption(QStringLiteral("dot-grid"))
        && setup.gridSpacing > 0) {
        request.vertical += Doc::Snap::gridLines(setup.gridSpacing, rect.left() - tolerance,
                                                 rect.right() + tolerance);
        request.horizontal += Doc::Snap::gridLines(setup.gridSpacing, rect.top() - tolerance,
                                                   rect.bottom() + tolerance);
    }

    const Doc::Snap::Outcome outcome = Doc::Snap::snap(request);
    m_snappedX = outcome.snappedX;
    m_snappedY = outcome.snappedY;
    m_snapLineX = outcome.lineX;
    m_snapLineY = outcome.lineY;
    return outcome.delta;
}

double CanvasView::snapGuide(Qt::Orientation orientation, double position)
{
    if (!m_publication || !viewOption(QStringLiteral("snapping")))
        return position;
    // A guide snaps to the same things an object does, but only on its own
    // axis — and only to its own edge, not to a centre it does not have.
    QRectF rect = orientation == Qt::Vertical ? QRectF(position, 0, 0, 0)
                                              : QRectF(0, position, 0, 0);
    const QPointF delta = snapDelta(rect, {});
    return position + (orientation == Qt::Vertical ? delta.x() : delta.y());
}

void CanvasView::updateStickiness(const QStringList &ids)
{
    if (!m_publication)
        return;
    const QVector<Doc::Guide> guides = m_publication->guides();
    if (guides.isEmpty())
        return;
    // "Snapped to" is a position, not a history: an object whose edge sits on a
    // guide is stuck to it, and one that has been dragged off is not. That is
    // what makes a sticky guide predictable (`X5` p. 55).
    const double tolerance = 0.5;
    for (const QString &id : ids) {
        const PageObject *o = m_publication->object(id);
        if (!o)
            continue;
        PageObject edited = *o;
        QStringList stuck;
        const QRectF b = edited.bounds();
        for (const Doc::Guide &g : guides) {
            const bool vertical = g.orientation == Qt::Vertical;
            const double a = vertical ? b.left() : b.top();
            const double c = vertical ? b.center().x() : b.center().y();
            const double d = vertical ? b.right() : b.bottom();
            if (qAbs(a - g.position) < tolerance || qAbs(c - g.position) < tolerance
                || qAbs(d - g.position) < tolerance)
                stuck.append(g.id);
        }
        if (stuck == edited.stuckTo)
            continue;
        edited.stuckTo = stuck;
        m_publication->updateObject(edited);
    }
}

// ------------------------------------------------------------------- handles

void CanvasView::handleRects(const QRectF &pageBounds, QRectF *out) const
{
    const QRectF v = toViewport(pageBounds);
    const double h = Tokens::px(QStringLiteral("handle"), 7);
    const QPointF points[HandleCount] = {
        v.topLeft(),                           // TopLeft
        QPointF(v.center().x(), v.top()),      // Top
        v.topRight(),                          // TopRight
        QPointF(v.right(), v.center().y()),    // Right
        v.bottomRight(),                       // BottomRight
        QPointF(v.center().x(), v.bottom()),   // Bottom
        v.bottomLeft(),                        // BottomLeft
        QPointF(v.left(), v.center().y()),     // Left
    };
    for (int i = 0; i < HandleCount; ++i)
        out[i] = QRectF(points[i].x() - h / 2.0, points[i].y() - h / 2.0, h, h);
}

CanvasView::Handle CanvasView::handleAt(const QPoint &viewportPoint) const
{
    // The Rotate tool has handles too — its side ones shear (§9.5) — and so
    // does the Square Crop tool, whose eight handles crop rather than resize
    // (§9.18). All three ask the same question the Pointer does; what differs
    // is what the drag then means.
    // JAN-1142: and a text tool, on the box round the text it is typing,
    // which shows handles and so has to answer to them.
    if (m_selection.isEmpty()
        || (m_tool != QLatin1String("pointer") && m_tool != QLatin1String("rotate")
            && m_tool != QLatin1String("square-crop")
            && !textToolBoxShown()))
        return NoHandle;
    const QRectF bounds = selectionBounds();
    if (bounds.isNull())
        return NoHandle;

    QRectF rects[HandleCount];
    handleRects(bounds, rects);
    // The hit area is larger than the drawn handle, so a 7px square is still
    // easy to grab — `--handle-hit` is the token for exactly this.
    const double grow = (Tokens::px(QStringLiteral("handle-hit"), 11)
                         - Tokens::px(QStringLiteral("handle"), 7))
        / 2.0;
    for (int i = 0; i < HandleCount; ++i) {
        if (!rects[i].adjusted(-grow, -grow, grow, grow).contains(QPointF(viewportPoint)))
            continue;
        // The grab margin round a handle gives way to the letters of a
        // selected artistic text: a short headline at a fitted zoom is a box a
        // few handles wide, and the margins covered its letters, so a drag
        // meant to move it resized it instead (JAN-1055). The drawn handle
        // itself is still a handle.
        //
        // And a selection drawn smaller than four handles across has no inside
        // left that is not a handle, so there a press inside it on the object
        // moves it and the handles are grabbed from outside the box.
        if (m_tool == QLatin1String("pointer")) {
            const QRectF onScreen = toViewport(bounds);
            const double crowded = 4 * Tokens::px(QStringLiteral("handle"), 7);
            const bool small = onScreen.width() < crowded || onScreen.height() < crowded;
            const bool inside = onScreen.contains(QPointF(viewportPoint));
            if (!rects[i].contains(QPointF(viewportPoint)) || (small && inside)) {
                const QString hit = objectAt(toPage(QPointF(viewportPoint)));
                const PageObject *o = hit.isEmpty() ? nullptr : m_publication->object(hit);
                if (o && m_selection.contains(hit)
                    && (small || o->type == ObjectType::ArtisticText))
                    continue;
            }
        }
        return Handle(i);
    }
    return NoHandle;
}

QString CanvasView::cursorForHandle(Handle handle) const
{
    switch (handle) {
    case TopLeft:
    case BottomRight:
        return QStringLiteral("resize-fdiag");
    case TopRight:
    case BottomLeft:
        return QStringLiteral("resize-bdiag");
    case Top:
    case Bottom:
        return QStringLiteral("resize-ver");
    case Left:
    case Right:
        return QStringLiteral("resize-hor");
    case NoHandle:
    case HandleCount:
        break;
    }
    return QStringLiteral("arrow");
}

// ------------------------------------------------------------------- input

void CanvasView::mousePressEvent(QMouseEvent *event)
{
    if (!m_publication) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    m_pointerDown = true;

    const QPoint vp = event->position().toPoint();
    const QPointF page = toPage(QPointF(vp));
    m_dragStartViewport = vp;
    m_dragStartPage = page;
    m_dragMoved = false;
    m_pointerTextClick.clear();

    // Middle-drag pans whatever the tool is, as every drawing application does.
    if (event->button() == Qt::MiddleButton || m_spacePanning
        || m_tool == QLatin1String("pan")) {
        m_drag = Drag::Pan;
        applyCursor();
        return;
    }

    // JAN-417: and so does the right button — but a right-press has not decided
    // yet, so it does nothing at all. It arms a candidate pan; `mouseMoveEvent`
    // turns that into a pan once the pointer passes the drag threshold, and
    // `mouseReleaseEvent` makes it a right-click, and so the context menu
    // (JAN-1028), if it never did.
    //
    // `m_drag == Drag::None` because a right-press *during* somebody else's
    // drag is not a candidate pan: there is already a gesture in flight, and
    // hijacking it would be a change to what a chorded press does today.
    if (event->button() == Qt::RightButton && m_drag == Drag::None) {
        m_rightPan = RightPan::Armed;
        m_rightPressViewport = vp;
        m_rightPanBars = QPoint(horizontalScrollBar()->value(),
                                verticalScrollBar()->value());
        return;
    }

    if (event->button() != Qt::LeftButton) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }

    if (m_tool == QLatin1String("zoom")) {
        m_drag = Drag::ZoomMarquee;
        m_marquee = QRectF(page, page);
        return;
    }

    // Booklet view is a preview of the printed order: it is not edited.
    if (m_viewMode == ViewMode::Booklet) {
        Q_EMIT hint(QStringLiteral("Booklet view shows the printed page order. Switch to "
                                   "Page or Spread to edit."));
        return;
    }

    if (m_tool == QLatin1String("guide")) {
        const QString hit = guideAt(page);
        const bool additive = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
        if (hit.isEmpty()) {
            if (!additive)
                setGuideSelection({});
            return;
        }
        if (additive) {
            QStringList next = m_guideSelection;
            if (next.contains(hit))
                next.removeAll(hit);
            else
                next.append(hit);
            setGuideSelection(next);
        } else if (!m_guideSelection.contains(hit)) {
            setGuideSelection({hit});
        }
        if (m_publication->guidesLocked()) {
            Q_EMIT hint(QStringLiteral("The guides are locked. Unlock them to move one."));
            return;
        }
        m_drag = Drag::MoveGuide;
        m_guideOriginals.clear();
        for (const QString &id : m_guideSelection) {
            if (const Doc::Guide *g = m_publication->guide(id))
                m_guideOriginals.insert(id, g->position);
        }
        return;
    }

    // The Hyperlink tool (§9.32, parity I): a click on an object selects it
    // and asks for the link. It has no drag — a hyperlink is a property of
    // something that is already on the page, not a thing that is drawn.
    if (m_tool == QLatin1String("hyperlink")) {
        m_drag = Drag::None;
        const QString hit = objectAt(page);
        if (hit.isEmpty()) {
            setSelection({});
            Q_EMIT hint(QStringLiteral("Click an object to give it a link."));
            return;
        }
        setSelection({hit});
        Q_EMIT hyperlinkRequested(hit);
        return;
    }

    // The Eyedropper, and Alt with the Fill tool or the Brush
    // (CanvasEyedropper.cpp). First, because with Alt held the press is a
    // pick and not the tool's own.
    if (eyedropperPress(event, page))
        return;

    // The `P5` picture tools: the two crop tools, and panning a picture
    // inside its frame (CanvasPictures.cpp). They come before the `P4` tools
    // because a crop tool's press on a resize handle is a crop and not a
    // resize, and before the Pointer's own press for the same reason.
    if (picturePress(event, page))
        return;

    // The `P6` colour tools: Fill, Transparency and Shadow (CanvasColour.cpp).
    // They come before the Pointer's press for the same reason the crop tools
    // do: a press on a gradient's handle is a gradient edit, not a resize.
    if (colourPress(event, page))
        return;

    // The `P4` tools: the Pencil, the Pen, the Straight Line, the Lasso, the
    // Rotate tool and the Mesh Warp tool (CanvasTools.cpp).
    if (toolPress(event, page))
        return;

    // §9.13's cell selection, the Connector tool's drag and the Connection
    // Point tool's click (CanvasContent.cpp). Before the Pointer's own press
    // for the same reason the crop tools are: a press inside a selected table
    // chooses a cell rather than starting a move.
    if (contentPress(event, page))
        return;

    if (m_tool == QLatin1String("frame-text") || m_tool == QLatin1String("artistic-text")) {
        // With a text tool in hand every press in text is a text gesture: a
        // caret, a drag across letters, a double-click for the word. That is
        // the whole difference between this tool and the Pointer, whose drag
        // moves the box (JAN-1055) — so it is asked before anything else,
        // bar the handles on the box being typed into (JAN-1142), which sit
        // outside the letters.
        // JAN-1150: and bar the knob on its stalk, which turns it, and the
        // box's own edge, which picks it up and moves it — both straight
        // away, without going to the Pointer first.
        if (turnPress(event, page))
            return;
        if (const Handle handle = handleAt(vp); handle != NoHandle) {
            beginResize(handle);
            return;
        }
        if (onTextBoxEdge(vp)) {
            m_drag = Drag::Move;
            m_dragOriginals.clear();
            if (const PageObject *o = m_publication->object(m_selection.constFirst()))
                m_dragOriginals.append(*o);
            m_dragOriginalBounds = selectionBounds();
            return;
        }
        if (textPress(event, page, false))
            return;
        // Clicking an existing text frame with a text tool puts a caret in it
        // where it was clicked; dragging on empty paper draws a new one. That
        // is what PagePlus does and it is why the Text tool is not modal.
        const QString hit = objectAt(page);
        const PageObject *over = hit.isEmpty() ? nullptr : m_publication->object(hit);
        if (over && Doc::isTextual(over->type) && over->field == Doc::Field::None) {
            setSelection({hit});
            beginTextEdit(hit);
            // Counted, so that this press is the first rung of the click
            // ladder and the double-click that follows it selects a word.
            textClickStep(event);
            if (m_text && m_text->isActive())
                m_text->clickAt(page, false);
            m_drag = Drag::None;
            return;
        }
        // A click away from the text being edited finishes it, as the hint
        // says. Only the next click draws a new object: otherwise every click
        // that meant "done" leaves an empty text object behind on the page.
        //
        // JAN-1150: the tool stays in hand and the text stays selected, its
        // box and turn knob on show, for as long as the tool is the Text
        // tool — so it can be moved, resized and turned from here. JAN-1142
        // went back to the Pointer at this click for that, which Jan found
        // took the box away instead.
        if (m_text && m_text->isActive()) {
            endTextEdit();
            m_drag = Drag::None;
            return;
        }
    }

    if (m_tool != QLatin1String("pointer")) {
        m_drag = Drag::Create;
        m_marquee = QRectF(page, page);
        return;
    }

    // --- the Pointer tool ---
    if (!m_wrapOutlineId.isEmpty()) {
        const int node = wrapNodeAt(vp);
        if (node >= 0) {
            m_drag = Drag::WrapNode;
            m_wrapNode = node;
            return;
        }
        // A click away from the outline finishes editing it, which is the
        // same gesture that finishes editing text.
        endWrapOutlineEdit();
    }

    // A click inside the text being edited moves the caret rather than
    // selecting the frame: once there is a caret in a story, the story is what
    // the pointer is pointing at. Except that a *drag* on artistic text with
    // the Pointer moves it (JAN-1055): artistic text is artwork, and the
    // Pointer is the tool that moves artwork.
    if (m_text && m_text->isActive()) {
        if (textPress(event, page, true))
            return;
        endTextEdit();
    }

    // A node, a node's handle or a Smart Shape's slider, which all sit on top
    // of the object and so get the press before the resize handles do.
    if (overlayPress(event, page))
        return;

    // JAN-1103, JAN-1112: the knob on the stalk turns the selection about its
    // centre marker, and Ctrl drags the marker. It comes before the handles
    // and the move, which it is clear of.
    if (turnPress(event, page))
        return;

    const Handle handle = handleAt(vp);
    if (handle != NoHandle) {
        beginResize(handle);
        return;
    }

    // A spread shows two pages and multi-page view a grid of them; clicking
    // another one makes it current, which is what PagePlus does and what makes
    // either of them editable at all.
    if ((m_viewMode == ViewMode::Spread || m_viewMode == ViewMode::Multi)
        && !m_publication->isEditingMaster()) {
        const Placement under = placementAt(page + currentPageOrigin());
        if (under.page >= 0 && under.page != m_publication->currentPageIndex()) {
            m_publication->setCurrentPageIndex(under.page);
            clearSelection();
            // The page under the pointer moved, so the page coordinate did too.
            m_dragStartPage = toPage(QPointF(vp));
        }
    }

    const QPointF at = toPage(QPointF(vp));
    const QString hit = objectAt(at);
    const bool additive = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
    if (hit.isEmpty()) {
        if (!additive)
            clearSelection();
        m_drag = Drag::Marquee;
        m_marquee = QRectF(at, at);
        return;
    }

    // Clicking one member of a group selects the group, unless the canvas has
    // stepped inside it (parity I, "enter a group to edit one member").
    const QStringList picked = pickFor(hit);
    if (additive) {
        QStringList next = m_selection;
        if (next.contains(hit)) {
            for (const QString &id : picked)
                next.removeAll(id);
        } else {
            next += picked;
        }
        setSelection(next);
    } else if (!m_selection.contains(hit)) {
        setSelection(picked);
    }
    Q_EMIT objectClicked(hit, at);
    // JAN-1150: a click on text with the Pointer — one that does not become
    // a drag — hands over to the Text tool (mouseReleaseEvent()).
    if (const PageObject *o = m_publication->object(hit);
        !additive && picked == QStringList{hit} && m_selection == picked && o
        && Doc::isTextual(o->type) && o->field == Doc::Field::None && !o->locked)
        m_pointerTextClick = hit;

    m_drag = Drag::Move;
    m_dragOriginals.clear();
    for (const QString &id : m_selection) {
        if (const PageObject *o = m_publication->object(id))
            m_dragOriginals.append(*o);
    }
    m_dragOriginalBounds = selectionBounds();
}

void CanvasView::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint vp = event->position().toPoint();
    const QPointF page = toPage(QPointF(vp));
    Q_EMIT pointerMoved(page);

    // JAN-417: an undecided right-press, deciding. Ahead of every drag handler
    // because a candidate right-pan is not a drag yet — no tool has been told
    // anything and none will be if the pointer keeps going.
    if (m_rightPan != RightPan::None) {
        const QPoint moved = vp - m_rightPressViewport;
        if (m_rightPan == RightPan::Armed) {
            if (moved.manhattanLength() < QApplication::startDragDistance())
                return;
            m_rightPan = RightPan::Panning;
            setViewportCursor(QStringLiteral("closed-hand"));
        }
        // From where the button went down, so a right-drag covers exactly the
        // ground a middle-drag covers.
        horizontalScrollBar()->setValue(m_rightPanBars.x() - moved.x());
        verticalScrollBar()->setValue(m_rightPanBars.y() - moved.y());
        return;
    }

    if (eyedropperMove(event, page))
        return;

    if (contentMove(event, page))
        return;

    if (pictureMove(event, page))
        return;

    if (colourMove(event, page))
        return;

    if (toolMove(event, page))
        return;

    if (m_drag == Drag::WrapNode && m_publication && m_wrapNode >= 0) {
        const PageObject *object = m_publication->object(m_wrapOutlineId);
        if (object) {
            m_wrapNodes[m_wrapNode] = page - object->box.normalized().topLeft();
            m_dragMoved = true;
            viewport()->update();
        }
        return;
    }
    if (m_drag == Drag::DragText) {
        if ((event->buttons() & Qt::LeftButton) && !m_dragMoved
            && (vp - m_dragStartViewport).manhattanLength() > 4)
            m_dragMoved = true;
        return;
    }
    if (m_text && m_text->isActive() && m_drag == Drag::None
        && (event->buttons() & Qt::LeftButton)) {
        m_text->dragTo(page);
        return;
    }

    if (m_drag == Drag::None) {
        followCropMarkers(event->modifiers());
        setViewportCursor(hoverCursorName(vp, page, event->modifiers()));
        return;
    }

    if ((vp - m_dragStartViewport).manhattanLength() > 2)
        m_dragMoved = true;

    switch (m_drag) {
    case Drag::Pan: {
        const QPoint delta = vp - m_dragStartViewport;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
        m_dragStartViewport = vp;
        break;
    }
    case Drag::Marquee:
    case Drag::ZoomMarquee:
    case Drag::Create: {
        QPointF corner = page;
        if (m_drag == Drag::Create) {
            // A new object snaps as it is drawn, or every frame has to be
            // nudged onto the margin afterwards. Only the corner under the
            // pointer snaps: the one the drag started from is already placed.
            corner += snapDelta(QRectF(corner, QSizeF(0, 0)), {});
        }
        m_marquee = QRectF(m_dragStartPage, corner).normalized();
        if (m_drag == Drag::Create && (event->modifiers() & Qt::ShiftModifier)) {
            // Shift draws a square or a circle.
            const double side = qMax(m_marquee.width(), m_marquee.height());
            m_marquee.setSize(QSizeF(side, side));
            if (corner.x() < m_dragStartPage.x())
                m_marquee.moveRight(m_dragStartPage.x());
            if (corner.y() < m_dragStartPage.y())
                m_marquee.moveBottom(m_dragStartPage.y());
        }
        viewport()->update();
        break;
    }
    case Drag::Move:
        applyMove(page, event->modifiers() & Qt::ShiftModifier);
        break;
    case Drag::Resize:
        applyResize(page, event->modifiers() & Qt::ShiftModifier);
        break;
    case Drag::MoveGuide: {
        if (!m_publication || !m_undo)
            break;
        const QPointF delta = page - m_dragStartPage;
        m_undo->begin();
        for (auto it = m_guideOriginals.cbegin(); it != m_guideOriginals.cend(); ++it) {
            const Doc::Guide *g = m_publication->guide(it.key());
            if (!g)
                continue;
            const bool vertical = g->orientation == Qt::Vertical;
            const double want = it.value() + (vertical ? delta.x() : delta.y());
            m_publication->moveGuide(it.key(), snapGuide(g->orientation, want));
        }
        m_undo->commit(QStringLiteral("Move Guide"),
                       QStringLiteral("guide:") + m_guideSelection.join(QLatin1Char(',')));
        viewport()->update();
        break;
    }
    case Drag::None:
        break;

    // The sixteen remaining drags never reach this switch, because each is
    // claimed and returned true for by one of the four handlers at the top of
    // this function: toolMove() takes Freehand, PenHandle, CurveNode,
    // CurveHandle, ShapeSlider, MeshNode, Rotate, Shear, Pivot and Lasso;
    // pictureMove() takes CropHandle, CropNode and PanPicture; colourMove()
    // takes FillHandle, FillPath and ShadowHandle. (WrapNode and DragText are
    // the two that return from the explicit ifs above.)
    //
    // So this is a documented default rather than a silent fall-through, and
    // deliberately not sixteen empty cases: a handler is where a new drag kind
    // gets added, and if one ever declines a drag it started, doing nothing
    // with the pointer is the right answer.
    default:
        break;
    }
}

void CanvasView::applyMove(const QPointF &pagePoint, bool constrainAxis)
{
    if (!m_publication || !m_undo || m_dragOriginals.isEmpty())
        return;
    QPointF delta = pagePoint - m_dragStartPage;
    if (constrainAxis) {
        if (qAbs(delta.x()) > qAbs(delta.y()))
            delta.setY(0);
        else
            delta.setX(0);
    }
    delta += snapDelta(m_dragOriginalBounds.translated(delta), m_selection);

    // One undo entry for the whole drag: every move during it carries the same
    // merge key, so it coalesces (UndoStack's own doc comment explains why).
    m_undo->begin();
    QStringList moved;
    for (const PageObject &original : m_dragOriginals) {
        if (original.fixedInPlace())
            continue;
        PageObject object = original;
        object.box.translate(delta);
        m_publication->updateObject(object);
        moved.append(object.id);
    }
    updateStickiness(moved);
    m_undo->commit(QStringLiteral("Move Object"),
                   QStringLiteral("move:") + m_selection.join(QLatin1Char(',')));
    setFeedback(QStringLiteral("%1, %2")
                    .arg(Units::format(m_dragOriginalBounds.left() + delta.x(),
                                       m_publication->unit(), false,
                                       m_publication->scale()),
                         Units::format(m_dragOriginalBounds.top() + delta.y(),
                                       m_publication->unit(), true,
                                       m_publication->scale())));
    viewport()->update();
}

void CanvasView::applyResize(const QPointF &pagePoint, bool keepProportions)
{
    if (!m_publication || !m_undo || m_dragOriginals.isEmpty()
        || m_dragOriginalBounds.isEmpty())
        return;

    QPointF corner = pagePoint;
    {
        // The handle being dragged is what snaps: a resize lands the edge on
        // the guide, not the whole box.
        const QPointF delta = snapDelta(QRectF(corner, QSizeF(0, 0)), m_selection);
        corner += delta;
    }

    QRectF want = m_dragOriginalBounds;
    switch (m_handle) {
    case TopLeft:
        want.setTopLeft(corner);
        break;
    case Top:
        want.setTop(corner.y());
        break;
    case TopRight:
        want.setTopRight(corner);
        break;
    case Right:
        want.setRight(corner.x());
        break;
    case BottomRight:
        want.setBottomRight(corner);
        break;
    case Bottom:
        want.setBottom(corner.y());
        break;
    case BottomLeft:
        want.setBottomLeft(corner);
        break;
    case Left:
        want.setLeft(corner.x());
        break;
    default:
        return;
    }
    want = want.normalized();

    // A banner is artwork: stretched, its words come away from its
    // background. So it keeps its shape unless Shift is held, the other way
    // round from everything else (JAN-1154).
    for (const PageObject &original : m_dragOriginals) {
        const Doc::Group *group =
            m_publication->group(m_publication->outermostGroup(original.id));
        if (group && group->keepProportions) {
            keepProportions = !keepProportions;
            break;
        }
    }

    if (keepProportions && m_dragOriginalBounds.height() > 0) {
        const double aspect = m_dragOriginalBounds.width() / m_dragOriginalBounds.height();
        // Let the larger change win, so the drag feels like it follows the
        // pointer rather than fighting it.
        if (qAbs(want.width() - m_dragOriginalBounds.width())
            >= qAbs(want.height() - m_dragOriginalBounds.height()))
            want.setHeight(want.width() / aspect);
        else
            want.setWidth(want.height() * aspect);
    }

    // A zero-sized box would make the next resize meaningless, so the smallest
    // a drag can make something is a quarter of a point.
    const double minimum = 0.25;
    if (want.width() < minimum)
        want.setWidth(minimum);
    if (want.height() < minimum)
        want.setHeight(minimum);

    const double sx = want.width() / m_dragOriginalBounds.width();
    const double sy = want.height() / m_dragOriginalBounds.height();

    m_undo->begin();
    QStringList sizedIds;
    for (const PageObject &original : m_dragOriginals) {
        if (original.fixedInPlace())
            continue;
        PageObject sized = original;
        // Each object keeps its place within the selection as the whole
        // selection is scaled, which is what makes resizing several at once
        // behave like resizing a group.
        sized.box = QRectF(
            want.left() + (original.box.left() - m_dragOriginalBounds.left()) * sx,
            want.top() + (original.box.top() - m_dragOriginalBounds.top()) * sy,
            original.box.width() * sx, original.box.height() * sy);
        sized.scaleGeometry(sx, sy);
        // A group may ask for its strokes and its type to scale with it
        // (§9.33's two toggles).
        if (const Doc::Group *group = m_publication->group(original.groupId)) {
            if (group->scaleLineWidths && original.line.width > 0)
                sized.line.width = original.line.width * qMin(sx, sy);
        }
        if (sized.type == ObjectType::ArtisticText) {
            // Artistic text scales as artwork does — the type goes with the
            // box (parity B, "scales as artwork when resized"). The sizes are
            // in the story now, so the scale is applied to every run of it
            // and not to the object's own TextStyle, which only a field still
            // reads.
            //
            // A side handle scales by the one axis it moves; a corner by the
            // smaller of the two. And the box takes the same single factor as
            // the type, held on the edges the handle is not moving: a box
            // stretched one way while its type stays put ends up nowhere
            // near the letters (a "6" in a box six times the page, JAN-1031).
            const bool horizontal = m_handle == Left || m_handle == Right;
            const bool vertical = m_handle == Top || m_handle == Bottom;
            const double factor = horizontal ? sx : vertical ? sy : qMin(sx, sy);
            const bool fromLeft =
                m_handle == Left || m_handle == TopLeft || m_handle == BottomLeft;
            const bool fromTop = m_handle == Top || m_handle == TopLeft || m_handle == TopRight;
            const QSizeF size = original.box.normalized().size() * factor;
            const QRectF placed = sized.box.normalized();
            sized.box = QRectF(fromLeft ? placed.right() - size.width() : placed.left(),
                               fromTop ? placed.bottom() - size.height() : placed.top(),
                               size.width(), size.height());
            sized.style.size = original.style.size * factor;
            const auto started = m_dragStories.constFind(sized.storyId);
            if (started != m_dragStories.cend() && !qFuzzyCompare(factor, 1.0)) {
                Text::Story scaled = *started;
                for (Text::Paragraph &paragraph : scaled.paragraphs) {
                    if (paragraph.runs.isEmpty())
                        paragraph.flatten();
                    for (Text::Run &run : paragraph.runs) {
                        const Text::ResolvedChar resolved =
                            m_publication->textStyles().resolve(scaled, paragraph, run.format);
                        run.format.size = resolved.size * factor;
                    }
                }
                m_publication->setStory(scaled);
            }
        }
        m_publication->updateObject(sized);
        sizedIds.append(sized.id);
    }
    updateStickiness(sizedIds);
    m_undo->commit(QStringLiteral("Resize Object"),
                   QStringLiteral("resize:") + m_selection.join(QLatin1Char(',')));
    // X9's tool feedback: the size as it changes, on the object (§13.4).
    setFeedback(QStringLiteral("%1 × %2")
                    .arg(Units::format(want.width(), m_publication->unit(), false,
                                       m_publication->scale()),
                         Units::format(want.height(), m_publication->unit(), true,
                                       m_publication->scale())));
    viewport()->update();
}

QRectF CanvasView::artisticBoxToFill(const Text::ResolvedChar &format, const QRectF &drawn,
                                     double *size)
{
    // The letters are what fills the box: a capital's top at the drawn top
    // and the baseline at the drawn bottom, descenders below it as in any
    // line. A line of text is the font's ascent and descent tall
    // (Text::layout) and starts at the frame's top, so the frame goes up by
    // the room the font keeps above its capitals. All of it is in proportion
    // to the size, measured at sixteen units a point as the layout measures,
    // so hinting does not round a small face.
    const double at = qMax(1.0, format.effectiveSize());
    const QFontMetricsF metrics(format.font(16.0));
    const double cap = metrics.capHeight() / 16.0 / at;
    const double ascent = metrics.ascent() / 16.0 / at;
    const double descent = metrics.descent() / 16.0 / at;
    const double effective = cap > 0 ? qMax(4.0, drawn.height() / cap) : qMax(4.0, drawn.height());
    *size = effective * (format.size / at);
    // A point more than the line, which is the slack `hugArtisticText` keeps.
    return QRectF(drawn.left(), drawn.top() - (ascent - cap) * effective, drawn.width(),
                  (ascent + descent) * effective + 1.0);
}

PageObject CanvasView::newObjectFor(const QRectF &pageRectIn) const
{
    PageObject o;
    o.box = pageRectIn.normalized();

    if (m_tool == QLatin1String("frame-text")) {
        o.type = ObjectType::TextFrame;
        o.style.inset = 4.0;
        // The frame edge is drawn as a guide rather than as a line, so the
        // object has the colour and no width (Render draws the dotted edge).
        o.line = Ink::Stroke::solidRgb(token("frame-edge", QColor("#9aa4af")), 0.0);
    } else if (m_tool == QLatin1String("artistic-text")) {
        o.type = ObjectType::ArtisticText;
        o.style.size = qMax(8.0, o.box.height() * 0.7);
        o.style.inset = 0.0;
    } else if (m_tool == QLatin1String("straight-line")) {
        o.type = ObjectType::Line;
        o.line = toolLine();
    } else if (m_tool == QLatin1String("picture-frame")
               || m_tool == QLatin1String("picture")) {
        o.type = ObjectType::Picture;
        o.line = Ink::Stroke::solidRgb(token("frame-edge", QColor("#9aa4af")), 0.5);
        // §9.16's fourteen frame shapes are the Smart Shape table's, so a
        // shaped frame is a picture frame with a `shapeId` (`P5`, parity G).
        if (m_tool == QLatin1String("picture-frame") && !m_frameShape.isEmpty()) {
            o.shapeId = m_frameShape;
            o.shapeParameters = Doc::Shapes::defaults(m_frameShape);
        }
    } else if (m_tool == QLatin1String("qr-code")) {
        o.type = ObjectType::QrCode;
        o.qr.content.type = Pic::QrType::InternetPage;
    } else {
        // A Smart Shape stays a shape: its id and its parameters are what it
        // is, so a rectangle's corner radius is a number to go back and
        // change rather than nodes to redraw (`X5` p. 202).
        o.type = ObjectType::SmartShape;
        o.shapeId = m_shapeId;
        o.shapeParameters = Doc::Shapes::defaults(m_shapeId);
        o.fill = toolFill();
        o.line = toolLine();
    }
    return o;
}

// ------------------------------- what the drawing tools draw with (§9.21–§9.24,
// §9.30's zone B)

Ink::Stroke CanvasView::defaultToolLine() const
{
    if (m_tool == QLatin1String("connector") || m_tool == QLatin1String("elbow-connector")) {
        // §9.30's own default, and the same one `Publication::addConnector`
        // gives a connector nobody has set a line on.
        Ink::Stroke line = Ink::Stroke::solid(Ink::Colour::defaultInk(), 1.0);
        line.endEnding = Ink::Ending::Arrow;
        return line;
    }
    // A Smart Shape's outline is half a point and a drawn curve's is one; that
    // difference is older than this helper and is kept rather than levelled,
    // because levelling it would change what every existing gesture draws. It
    // is kept for as long as nobody sets a width and no longer: `toolLine()`
    // overlays the pending width on this one, and only the pending width.
    const double width = m_tool == QLatin1String("smart-shapes") ? 0.5 : 1.0;
    return Ink::Stroke::solidRgb(defaultShapeLine(), width);
}

Ink::Fill CanvasView::defaultToolFill() const
{
    if (m_tool == QLatin1String("connector") || m_tool == QLatin1String("elbow-connector"))
        return Ink::Fill::none();
    return Ink::Fill::solidRgb(defaultShapeFill());
}

Ink::Stroke CanvasView::toolLine() const
{
    // Field by field, not all or nothing (JAN-654). The pending line supplies
    // the fields a drawing bar has actually set and the tool's own default
    // supplies the rest, which is the only arrangement that keeps both halves
    // of what the group is for: a colour picked once is what every drawing tool
    // then uses, and a connector nobody has set an ending on still comes out
    // with §9.30's arrowhead.
    Ink::Stroke line = defaultToolLine();
    if (m_toolLineSet.colour)
        line.fill = m_toolLine.fill;
    if (m_toolLineSet.width) {
        line.width = m_toolLine.width;
        line.hairline = m_toolLine.hairline;
    }
    if (m_toolLineSet.style)
        line.style = m_toolLine.style;
    if (m_toolLineSet.startEnding)
        line.startEnding = m_toolLine.startEnding;
    if (m_toolLineSet.endEnding)
        line.endEnding = m_toolLine.endEnding;
    if (m_toolLineSet.endingScale)
        line.endingScale = m_toolLine.endingScale;
    return line;
}

Ink::Fill CanvasView::toolFill() const
{
    return m_toolFill ? *m_toolFill : defaultToolFill();
}

void CanvasView::setToolLine(const Ink::Stroke &line, LineField field)
{
    // Two things mark a field. The control names the one it owns, so choosing
    // the value a field already showed still counts as having set it. The
    // comparison beside it catches the fields a control repairs on its way past
    // — Line Colour switching a line that was off back on, Line Width giving a
    // line with no colour one — so no repair can be written in here and then
    // not read back out.
    const Ink::Stroke was = toolLine();
    m_toolLineSet.colour |= field == LineField::Colour || line.fill != was.fill;
    m_toolLineSet.width |= field == LineField::Width || line.width != was.width
                           || line.hairline != was.hairline;
    m_toolLineSet.style |= field == LineField::Style || line.style != was.style;
    m_toolLineSet.startEnding |=
        field == LineField::StartEnding || line.startEnding != was.startEnding;
    m_toolLineSet.endEnding |= field == LineField::EndEnding || line.endEnding != was.endEnding;
    m_toolLineSet.endingScale |=
        field == LineField::EndingScale || line.endingScale != was.endingScale;
    m_toolLine = line;
}

void CanvasView::setToolFill(const Ink::Fill &fill)
{
    m_toolFill = fill;
}

QVector<QRectF> CanvasView::textSelectionOnScreen() const
{
    QVector<QRectF> out;
    if (!m_publication || !m_text || !m_text->isActive())
        return out;
    const QPointF currentOrigin = currentPageOrigin();
    const QRectF visible = viewport()->rect();
    for (const auto &[frameId, rect] : m_text->selectionRects()) {
        const Doc::Publication::FrameSite site = m_publication->frameSite(frameId);
        QPointF offset;
        if (site.found && site.page >= 0 && site.page != m_publication->currentPageIndex()) {
            // Another page of the spread: where that page is drawn, or not at
            // all when it is not on screen.
            bool shown = false;
            for (const Placement &place : placements()) {
                if (place.page == site.page) {
                    offset = place.origin - currentOrigin;
                    shown = true;
                    break;
                }
            }
            if (!shown)
                continue;
        }
        // On turned text, the box round the turned line (JAN-1150).
        const PageObject *frame = m_publication->object(frameId);
        const QRectF turned = frame ? frame->transform().mapRect(rect) : rect;
        const QRectF onScreen = toViewport(turned.translated(offset));
        if (onScreen.intersects(visible))
            out.append(onScreen);
    }
    return out;
}

void CanvasView::contextClick(const QPoint &vp, const QPoint &global)
{
    // Booklet view is a preview of the printed order, and nothing on it is
    // edited — the same rule the left button follows.
    if (!m_publication || m_viewMode == ViewMode::Booklet)
        return;
    QPointF page = toPage(QPointF(vp));

    // Inside the story being edited the menu is about its text: the caret and
    // the text selection stay, so Cut and Copy take the selected words.
    if (m_text && m_text->isActive()) {
        const QString frame = m_text->frameAt(page);
        if (!frame.isEmpty()) {
            Q_EMIT contextMenuRequested(frame, global);
            return;
        }
        endTextEdit();
    }
    if (!m_wrapOutlineId.isEmpty())
        endWrapOutlineEdit();

    // Another page of a spread becomes current first, as a left-click makes it.
    if ((m_viewMode == ViewMode::Spread || m_viewMode == ViewMode::Multi)
        && !m_publication->isEditingMaster()) {
        const Placement under = placementAt(page + currentPageOrigin());
        if (under.page >= 0 && under.page != m_publication->currentPageIndex()) {
            m_publication->setCurrentPageIndex(under.page);
            clearSelection();
            page = toPage(QPointF(vp));
        }
    }

    // What every desktop does: right-clicking something outside the selection
    // selects it — the group it is in, as a left-click would — and
    // right-clicking inside the selection keeps all of it, so a menu over one
    // of three objects acts on all three. Empty paper clears the selection,
    // so the page's own menu is not read as being about something else.
    const QString hit = objectAt(page);
    if (hit.isEmpty())
        clearSelection();
    else if (!m_selection.contains(hit))
        setSelection(pickFor(hit));
    Q_EMIT contextMenuRequested(hit, global);
}

void CanvasView::contextMenuEvent(QContextMenuEvent *event)
{
    // The mouse's own right-click is settled in `mouseReleaseEvent`, because
    // only the release knows whether it was a pan (JAN-417) — and Qt sends
    // this event on the *press* here, before that is known. So a mouse one is
    // taken and dropped, and the keyboard's Menu key opens the menu over
    // the selection, or over the middle of the view when there is none.
    event->accept();
    if (event->reason() == QContextMenuEvent::Mouse || !m_publication
        || m_viewMode == ViewMode::Booklet)
        return;
    const QPoint at = m_selection.isEmpty()
            ? viewport()->rect().center()
            : toViewport(selectionBounds()).center().toPoint();
    Q_EMIT contextMenuRequested(m_selection.value(0), viewport()->mapToGlobal(at));
}

void CanvasView::mouseReleaseEvent(QMouseEvent *event)
{
    // Whichever way the release below returns, the gesture is over once it has.
    const auto released = qScopeGuard([this] {
        if (std::exchange(m_pointerDown, false))
            Q_EMIT pointerReleased();
    });
    // JAN-417: the right button comes up and the candidate is settled. A pan
    // that happened eats the right-click. One that never started is the
    // right-click, at the place the button went down (JAN-1028).
    if (m_rightPan != RightPan::None) {
        const bool panned = m_rightPan == RightPan::Panning;
        m_rightPan = RightPan::None;
        if (panned) {
            applyCursor();
            return;
        }
        // With the Fill tool a right-click fills what is under it with the
        // background colour instead (JAN-1029), bare page included — it is
        // the page's background then (JAN-1046). The Menu key is still the
        // menu.
        if (isFillTool()
            && clickFill(toPage(QPointF(m_rightPressViewport)), m_fillBackground))
            return;
        contextClick(m_rightPressViewport,
                     viewport()->mapToGlobal(m_rightPressViewport));
        return;
    }

    if (eyedropperRelease(event, toPage(event->position())))
        return;

    if (contentRelease(event, toPage(event->position()))) {
        applyCursor();
        return;
    }

    if (pictureRelease(event, toPage(event->position()))) {
        return;
    }

    if (colourRelease(event, toPage(event->position()))) {
        applyCursor();
        return;
    }

    if (toolRelease(event, toPage(event->position()))) {
        applyCursor();
        return;
    }

    const Drag was = m_drag;
    m_drag = Drag::None;
    m_handle = NoHandle;
    applyCursor();

    switch (was) {
    case Drag::WrapNode: {
        if (m_publication && m_undo && m_dragMoved && !m_wrapOutlineId.isEmpty()) {
            const PageObject *object = m_publication->object(m_wrapOutlineId);
            if (object) {
                PageObject edited = *object;
                QPainterPath path;
                path.addPolygon(m_wrapNodes);
                path.closeSubpath();
                edited.wrap.outline = path;
                m_undo->begin();
                m_publication->updateObject(edited);
                m_undo->commit(QStringLiteral("Edit Wrap Outline"),
                               QStringLiteral("wrap:") + m_wrapOutlineId);
                m_undo->breakMerge();
            }
        }
        m_wrapNode = -1;
        viewport()->update();
        break;
    }

    case Drag::DragText: {
        const QPointF at = toPage(event->position());
        if (m_text && m_text->isActive()) {
            if (m_dragMoved && m_textDragPending) {
                // Dragging the selected text moves it; holding Control
                // copies it, the convention every text surface uses.
                if (!m_text->dropTextAt(at, event->modifiers() & Qt::ControlModifier))
                    m_text->clickAt(at, false);
            } else {
                m_text->clickAt(at, false);
            }
        }
        m_textDragPending = false;
        break;
    }

    case Drag::ZoomMarquee:
        if (m_dragMoved && m_marquee.width() > 1 && m_marquee.height() > 1) {
            zoomToRect(m_marquee);
        } else if (event->modifiers() & Qt::ShiftModifier) {
            zoomOut(event->position().toPoint());
        } else {
            zoomIn(event->position().toPoint());
        }
        m_marquee = QRectF();
        viewport()->update();
        break;

    case Drag::Marquee: {
        if (m_publication && m_dragMoved) {
            QStringList hit;
            for (const PageObject &o : m_publication->objects()) {
                if (!o.hidden && m_publication->isSelectable(o)
                    && m_marquee.intersects(o.bounds())) {
                    for (const QString &id : pickFor(o.id)) {
                        if (!hit.contains(id))
                            hit.append(id);
                    }
                }
            }
            if (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier))
                hit = m_selection + hit;
            setSelection(hit);
        }
        m_marquee = QRectF();
        viewport()->update();
        break;
    }

    case Drag::Create: {
        if (!m_publication || !m_undo)
            break;
        QRectF box = m_marquee;
        const bool clicked = !m_dragMoved || box.width() < 2 || box.height() < 2;
        if (clicked) {
            // A click rather than a drag gets a default-sized object there,
            // which is how PagePlus's text and shape tools behave.
            QSizeF fallback = m_tool == QLatin1String("artistic-text")
                ? QSizeF(180, 40)
                : QSizeF(200, 120);
            // The Picture tool's click places the armed picture at full size,
            // as its hint says and as X9's placement cursor does.
            QSize pixels;
            if (m_tool == QLatin1String("picture") && !m_pendingPicture.isEmpty()
                && Pic::probe(m_pendingPicture, &pixels, nullptr) && !pixels.isEmpty())
                fallback = placedPictureSize(pixels);
            box = QRectF(m_dragStartPage, fallback);
        }
        // The Table, Chart and Calendar tools are made by the publication
        // rather than by a bare object: a table arrives with a grid in it and
        // a calendar with a month (parity F).
        if (m_tool == QLatin1String("table") || m_tool == QLatin1String("chart")
            || m_tool == QLatin1String("calendar")) {
            m_undo->begin();
            const QString id = createContentObject(box);
            if (id.isEmpty()) {
                m_undo->abandon();
                m_marquee = QRectF();
                break;
            }
            m_undo->commit(QStringLiteral("Insert %1")
                               .arg(Doc::typeName(m_publication->object(id)->type)));
            m_undo->breakMerge();
            m_marquee = QRectF();
            m_snappedX = m_snappedY = false;
            setSelection({id});
            Q_EMIT toolFinished();
            break;
        }

        PageObject o = newObjectFor(box);
        m_undo->begin();
        QString id;
        if (Doc::isTextual(o.type)) {
            // A text frame comes with a story of its own, so there is no such
            // thing as a frame with nowhere to put the words. The tool's own
            // defaults — the inset, the frame edge, the starting point size —
            // go on top of what the publication made.
            id = m_publication->addTextFrame(o.box, o.type);
            PageObject frame = *m_publication->object(id);
            frame.style = o.style;
            frame.fill = o.fill;
            frame.line = o.line;
            // JAN-1106: a drawn box is the height of the letters, not a frame
            // with ordinary type in it. Their size comes from the box, and the
            // frame is the line those letters need; the width follows the text
            // once it is typed (Publication::hugArtisticText). A click draws
            // no box and gets the tool's ordinary size.
            if (o.type == ObjectType::ArtisticText && !clicked) {
                frame.box = artisticBoxToFill(m_publication->storyCharFormat(frame.storyId),
                                              o.box, &frame.style.size);
                o.style.size = frame.style.size;
            }
            m_publication->updateObject(frame);
        } else {
            id = m_publication->addObject(o);
        }
        // A picture frame may arrive with a picture already in it, and a QR
        // code arrives square: both are the created object being finished
        // rather than a second operation, so they happen inside the one undo
        // entry and name it (CanvasPictures.cpp).
        const QString named = finishPictureCreate(id);
        m_undo->commit(named.isEmpty() ? QStringLiteral("Draw %1").arg(Doc::typeName(o.type))
                                       : named);
        m_undo->breakMerge();
        m_marquee = QRectF();
        m_snappedX = m_snappedY = false;
        setSelection({id});
        // A text tool stays in hand while its text is typed: the caret is in
        // it, and every gesture in it — a drag across letters, a double-click
        // on a word — is the text tool's (JAN-1055). Going back to the Pointer
        // here made Jan's drag over what he had just typed move the box
        // instead, and his double-click a Pointer double-click. PhotoCraft's
        // and DesignCraft's type tools stay in hand the same way. Every other
        // tool goes back to the Pointer.
        if (Doc::isTextual(o.type)) {
            beginTextEdit(id);
            // "Drag to set the size": the size the Artistic Text tool worked
            // out from the drag is what the first letter typed takes. It was
            // only ever written on the object, which the characters do not
            // read, so every headline came out at the 11 pt body default.
            if (o.type == ObjectType::ArtisticText && m_text && m_text->isActive()) {
                Text::CharFormat size;
                size.size = o.style.size;
                m_text->applyCharFormat(size, QStringLiteral("Font Size"));
                m_newArtisticId = id;
                m_newArtisticIndex = m_undo->stack()->index();
                m_newArtisticByClick = clicked;
            }
        } else {
            Q_EMIT toolFinished();
        }
        break;
    }

    case Drag::MoveGuide: {
        // Dragged off the page: that is how a guide is thrown away (`X5` p. 55).
        if (m_publication && m_undo && m_dragMoved) {
            const QRectF page = pageRect().adjusted(-12, -12, 12, 12);
            QStringList gone;
            for (const QString &id : m_guideSelection) {
                const Doc::Guide *g = m_publication->guide(id);
                if (!g)
                    continue;
                const bool vertical = g->orientation == Qt::Vertical;
                const double at = g->position;
                if (vertical ? (at < page.left() || at > page.right())
                             : (at < page.top() || at > page.bottom()))
                    gone.append(id);
            }
            if (!gone.isEmpty()) {
                m_undo->begin();
                for (const QString &id : gone)
                    m_publication->removeGuide(id);
                m_undo->commit(QStringLiteral("Delete Guide"));
                QStringList left = m_guideSelection;
                for (const QString &id : gone)
                    left.removeAll(id);
                setGuideSelection(left);
            }
        }
        m_guideOriginals.clear();
        m_snappedX = m_snappedY = false;
        if (m_undo)
            m_undo->breakMerge();
        viewport()->update();
        break;
    }

    case Drag::Move:
        // JAN-1150: the Pointer clicked text and did not drag it, so the Text
        // tool takes over — its box comes back, the rail and the cursor say
        // Text, and the caret goes where the click was.
        if (const QString id = std::exchange(m_pointerTextClick, QString());
            !id.isEmpty() && !m_dragMoved && m_tool == QLatin1String("pointer"))
            handPointerClickToText(id, event);
        [[fallthrough]];
    case Drag::Resize:
        // The drag is over, so the next one is its own undo entry even though
        // it carries the same merge key.
        setFeedback(QString());
        m_snappedX = m_snappedY = false;
        if (m_undo)
            m_undo->breakMerge();
        viewport()->update();
        break;

    case Drag::Pan:
    case Drag::None:
        break;

    // The release path's half of the same split documented in
    // mouseMoveEvent(): the sixteen drags missing from this switch are each
    // claimed by one of the four handlers above, which return true for their
    // own and leave `was` alone otherwise. toolRelease() takes Freehand,
    // PenHandle, CurveNode, CurveHandle, ShapeSlider, MeshNode, Rotate, Shear,
    // Pivot and Lasso; pictureRelease() takes CropHandle, CropNode and
    // PanPicture; colourRelease() takes FillHandle, FillPath and ShadowHandle.
    // Each of those does its own breakMerge() and cursor reset, which is why
    // there is nothing left here to do for them.
    default:
        break;
    }
    m_dragOriginals.clear();
}

bool CanvasView::textPress(QMouseEvent *event, const QPointF &page, bool pointer)
{
    if (!m_text || !m_text->isActive() || m_text->frameAt(page).isEmpty())
        return false;
    const bool extend = event->modifiers() & Qt::ShiftModifier;
    // The odd steps of Serif's click ladder (JAN-931): Qt delivers the third
    // and fifth clicks of a burst as ordinary presses, the second and fourth
    // as double-clicks, so this is where the triple-click lands. It is counted
    // before anything else is decided — a third click is inside the word the
    // second one selected, so without this the press below reads it as the
    // start of a drag of that word and the release collapses it to a caret.
    // JAN-1150: the third click is the whole text, as Jan asked — a
    // double-click the word, a triple-click everything in the box (and the
    // rest of its chain).
    const int step = textClickStep(event);
    if (!extend && step >= 3) {
        m_text->selectAll();
        m_drag = Drag::None;
        return true;
    }
    // A press inside the selection might be the start of a drag of the text
    // rather than a new caret, and only the release knows which.
    if (!extend && m_text->isInSelection(page)) {
        m_textDragPending = true;
        m_drag = Drag::DragText;
        return true;
    }
    if (!m_text->clickAt(page, extend))
        return false;
    m_drag = Drag::None;
    Q_EMIT objectClicked(m_text->caretFrameId(), page);
    // The Pointer on artistic text: the caret goes where the click was, and
    // if the button then travels the object goes with it. A release that has
    // not moved leaves just the caret, so a click still edits.
    const PageObject *o = m_publication->object(m_text->caretFrameId());
    if (pointer && !extend && o && o->type == ObjectType::ArtisticText && !o->locked) {
        setSelection({o->id});
        m_pointerTextClick = o->id;
        m_drag = Drag::Move;
        m_dragOriginals = {*o};
        m_dragOriginalBounds = selectionBounds();
    }
    return true;
}

int CanvasView::textClickStep(const QMouseEvent *event)
{
    // The same two questions Qt's own double-click detection asks — close
    // enough in time, close enough in place — so the ladder ends exactly where
    // the platform decides a burst of clicks has ended.
    const quint64 interval = quint64(qMax(0, QApplication::doubleClickInterval()));
    const QPoint vp = event->position().toPoint();
    const bool sameBurst = m_textClickStep > 0 && event->timestamp() >= m_textClickAt
        && event->timestamp() - m_textClickAt <= interval
        && (vp - m_textClickViewport).manhattanLength() <= QApplication::startDragDistance();
    m_textClickStep = sameBurst ? qMin(m_textClickStep + 1, 4) : 1;
    m_textClickAt = event->timestamp();
    m_textClickViewport = vp;
    return m_textClickStep;
}

void CanvasView::mouseDoubleClickEvent(QMouseEvent *event)
{
    // The Polygonal Lasso: a double-click puts a corner where it is and
    // closes the outline (JAN-1060). A desktop's double-click has already
    // done both through its presses (the second lands on the last corner), so
    // this only acts when the double-click comes without them.
    if (m_tool == QLatin1String("polygonal-lasso") && !m_polygon.isEmpty()
        && event->button() == Qt::LeftButton) {
        closePolygonAt(toPage(event->position()), event->modifiers());
        return;
    }
    // JAN-1103: a double-click on the centre marker puts it back in the
    // middle — of the selection, for the Pointer and the Rotate tool, or of
    // the ants. Only once it has been moved: a marker still in the middle has
    // nothing to reset, and the middle of a text frame is where a
    // double-click puts the caret.
    if (event->button() == Qt::LeftButton && m_publication) {
        const QPoint vp = event->position().toPoint();
        const bool turning = showsTurnHandle()
            || (m_tool == QLatin1String("rotate") && !m_selection.isEmpty());
        if (turning && isRotationCentreMoved() && onPivotMarker(vp, rotationCentre())) {
            m_drag = Drag::None;
            setRotationCentre(selectionBounds().center(), false);
            if (m_undo)
                m_undo->breakMerge();
            return;
        }
        if (m_antsPivotSet && !antsTurnBox().isNull()
            && onPivotMarker(vp, antsRotationCentre())) {
            m_drag = Drag::None;
            m_antsPivotSet = false;
            viewport()->update();
            return;
        }
    }
    const bool textTool = m_tool == QLatin1String("frame-text")
        || m_tool == QLatin1String("artistic-text");
    if (!m_publication || (m_tool != QLatin1String("pointer") && !textTool)) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    const QPointF at = toPage(event->position());
    // The text tools' double-click is the word, exactly as the Pointer's is
    // once there is a caret (JAN-1055: it used to fall through to nothing, so
    // a double-click on a word with the Artistic Text tool in hand did not
    // select it). Anywhere else it is just a second click.
    if (textTool && !(m_text && m_text->isActive() && !m_text->frameAt(at).isEmpty())) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    // A double-click inside a selected table puts the caret in the cell —
    // the same gesture that puts one in a text frame (parity F).
    if (contentDoubleClick(at))
        return;
    if (m_text && m_text->isActive() && !m_text->frameAt(at).isEmpty()) {
        // A double-click in text selects a word, a triple-click the
        // paragraph — the behaviour every text surface on the desktop has —
        // and a quadruple-click the whole story, which is the step Serif
        // teaches by name in two of its own tutorials (JAN-931). The story is
        // the chain, so the fourth click reaches the text in every linked
        // frame and not only the one under the pointer.
        //
        // Qt hands a widget the *second* and *fourth* clicks of a burst as
        // double-clicks and the third and fifth as ordinary presses, so the
        // even steps of the ladder arrive here and the odd ones in
        // mousePressEvent(). The step is counted rather than read off the
        // event: `Qt::MouseEventCreatedDoubleClick` is set on the press
        // QGuiApplication turned into this double-click, which it then does
        // not deliver, so the flag is never seen here at all (measured on
        // Qt 6.12 — reading it was this code's bug, not only its gap: with
        // the flag always false, a plain double-click selected the paragraph).
        //
        // JAN-1150: from the third click on it is the whole text — Jan's
        // "double click a word, then the whole text is selected" — so the
        // paragraph rung is gone from the page's ladder.
        if (textClickStep(event) <= 2)
            m_text->selectWordAt(at);
        else
            m_text->selectAll();
        return;
    }
    // A double-click on the curve being edited adds a node where it landed,
    // which is the gesture PagePlus uses and the only one that does not need a
    // modifier nobody can guess.
    const QString curveTarget = nodeEditTarget();
    if (!curveTarget.isEmpty() && m_undo) {
        const Doc::PageObject *o = m_publication->object(curveTarget);
        Doc::Curve edit = o->curve;
        const double tolerance = Tokens::px(QStringLiteral("handle-hit"), 11)
            / qMax(0.01, scale());
        const int added = edit.addNodeNear(at - o->box.normalized().topLeft(), tolerance);
        if (added >= 0) {
            if (commitCurve(edit, QStringLiteral("Add Node"))) {
                m_undo->breakMerge();
                setNodeSelection({added});
            }
            return;
        }
    }

    const QString hit = objectAt(at);
    // A double-click on a group steps inside it, which is how one member of a
    // group is reached without taking the group apart.
    if (!hit.isEmpty() && m_publication && !m_publication->outermostGroup(hit).isEmpty()
        && m_publication->groupWithin(hit, m_groupContext) != QString()) {
        setSelection({hit});
        if (enterGroup())
            return;
    }
    if (hit.isEmpty()) {
        // Nothing of the page's own here: a double-click on a master object is
        // the gesture that takes an editable copy of it onto this page, which
        // is how PagePlus lets a page differ from its master.
        if (m_publication->isEditingMaster() || !m_undo)
            return;
        for (const PageObject &o : m_publication->masterObjectsForPage(
                 m_publication->currentPageIndex())) {
            if (!o.contains(at))
                continue;
            m_undo->begin();
            const QString copy = m_publication->overrideMasterObject(
                m_publication->currentPageIndex(), o.id);
            m_undo->commit(QStringLiteral("Edit Master Object on This Page"));
            m_undo->breakMerge();
            if (!copy.isEmpty()) {
                setSelection({copy});
                Q_EMIT hint(QStringLiteral("This page now has its own copy of that master "
                                           "object. The master is unchanged."));
            }
            return;
        }
        return;
    }
    const PageObject *o = m_publication->object(hit);
    if (o && Doc::isTextual(o->type)) {
        setSelection({hit});
        beginTextEdit(hit);
    }
}

void CanvasView::wheelEvent(QWheelEvent *event)
{
    // The plain wheel is the zoom, about the pointer, and so is Ctrl+wheel;
    // Shift scrolls across. The plain half is the other way round from most of
    // the desktop, and it is GRAPHICartist's mapping — `app/src/CanvasView.cpp`
    // ▸ `wheelEvent` there. Jan asked for it on JAN-252 and JAN-336 settled it:
    // the two applications ship in one collection, so the wheel gets one
    // answer and not two. Laying a page out, the zoom is the gesture of the
    // hour and the scroll bars are right there for the other one.
    //
    // Ctrl+wheel zooming is the second answer on JAN-336. It cost nothing to
    // give back: Ctrl+wheel is zoom in every browser and in Inkscape, GIMP and
    // VS Code, so fighting that habit would be a small irritation on every
    // document, and GRAPHICartist took the same decision on JAN-360. It makes
    // Ctrl a modifier that does nothing surprising, which is worth more than
    // one that does something unique. The vertical scroll it displaces is not
    // homeless — `updateScrollBars()` puts a bar down the side exactly when
    // the page is taller than the viewport, which is exactly when there is
    // something to scroll down to, and PageUp/PageDown fall through to the
    // base class — whereas scrolling across has nowhere else to live, so Shift
    // still wins when both are held.
    //
    // A notch is 120 of QWheelEvent's units, and a device that reports smooth
    // scrolling rather than rotation sends an angle of nothing at all and puts
    // the whole movement in pixelDelta. Handing that case to the base class —
    // which is what reading angleDelta alone amounts to — means such a wheel
    // scrolls when Jan asked it to zoom. 50px is one notch's worth of
    // distance: Qt's own three-lines-per-notch default on a 16px line, and the
    // same figure GRAPHICartist uses, so a touchpad covers the same ground in
    // both applications.
    const int angle = event->angleDelta().y();
    const int pixels = event->pixelDelta().y();
    const int dy = angle != 0 ? angle : qRound(pixels * (120.0 / 50.0));
    if (dy == 0) {
        QAbstractScrollArea::wheelEvent(event);
        return;
    }

    // Scrolling is a distance, so it spends the pixels where there are pixels
    // and falls back to the angle where there are not.
    if (event->modifiers() & Qt::ShiftModifier) {
        const int by = pixels != 0 ? pixels : angle;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - by);
        event->accept();
        return;
    }

    // Spend whole notches only. The zoom table is coarse — 100% is two stops
    // from 50% — so a touchpad's stream of eight-unit deltas has to bank up to
    // a notch rather than take a stop each. A change of direction forfeits
    // what is banked, so a flick back the other way answers at once.
    //
    // This is the one place the two applications differ on purpose:
    // GRAPHICartist scales continuously, `zoomBy(pow(1.15, dy / 120))`, which
    // it can because its zoom is a number. Ours is a table of named stops that
    // the zoom box and the View menu both show, so it has to land on one.
    if ((dy > 0) != (m_wheelBank > 0))
        m_wheelBank = 0;
    m_wheelBank += dy;
    const QPoint at = event->position().toPoint();
    while (m_wheelBank >= 120) {
        m_wheelBank -= 120;
        zoomIn(at);
    }
    while (m_wheelBank <= -120) {
        m_wheelBank += 120;
        zoomOut(at);
    }
    event->accept();
}

bool CanvasView::event(QEvent *event)
{
    // With a Polygonal Lasso outline open, Enter, Esc, Backspace and Delete
    // are the outline's, not Edit ▸ Delete's (JAN-1060).
    if (event->type() == QEvent::ShortcutOverride && !m_polygon.isEmpty()) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->modifiers() == Qt::NoModifier || key->modifiers() == Qt::KeypadModifier) {
            switch (key->key()) {
            case Qt::Key_Backspace:
            case Qt::Key_Delete:
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Escape:
                event->accept();
                return true;
            default:
                break;
            }
        }
    }
    // Typing an "s" into a text frame and pressing the Smart Shapes tool's
    // shortcut are the same key press, and Qt offers it to the shortcut
    // first. While there is a caret in a story the text wins: a letter is a
    // letter. Anything with Control or Alt in it is a command and still goes
    // to the menus, which is what keeps Ctrl+S saving while typing.
    if (event->type() == QEvent::ShortcutOverride && isEditingText()) {
        auto *key = static_cast<QKeyEvent *>(event);
        const bool chord = key->modifiers().testFlag(Qt::ControlModifier)
            || key->modifiers().testFlag(Qt::AltModifier)
            || key->modifiers().testFlag(Qt::MetaModifier);
        const bool navigation = key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Delete
            || key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter
            || key->key() == Qt::Key_Tab || key->key() == Qt::Key_Home
            || key->key() == Qt::Key_End || key->key() == Qt::Key_Left
            || key->key() == Qt::Key_Right || key->key() == Qt::Key_Up
            || key->key() == Qt::Key_Down;
        const bool typed = !key->text().isEmpty() && key->text().at(0).isPrint();
        if (!chord && (typed || navigation)) {
            event->accept();
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

void CanvasView::keyPressEvent(QKeyEvent *event)
{
    // Shift, Alt and Ctrl during a Rectangle or Ellipse Select drag square
    // and centre the box at once (JAN-1059).
    if (selectionKey(event, true)) {
        event->accept();
        return;
    }
    // [ and ] size the Brush, with Shift its hardness (JAN-1064).
    if (brushKey(event)) {
        event->accept();
        return;
    }

    // With a caret in a story, the keyboard belongs to the text — except for
    // Escape, which leaves it, and for the chords the editor declines so that
    // the menus' shortcuts still work while typing.
    if (m_text && m_text->isActive() && event->key() != Qt::Key_Escape) {
        if (m_text->keyPress(event)) {
            refreshMisspellings();
            event->accept();
            return;
        }
    }

    // With a cell selected, the keyboard belongs to the table: typing goes
    // into the cell, Tab and Return move on, and the arrows walk the grid
    // (parity F).
    if (contentKey(event)) {
        event->accept();
        return;
    }

    // The Polygonal Lasso's open outline (CanvasSelection.cpp; PhotoCraft
    // polygon.rs `key()`): Enter closes it, Esc drops it, Backspace and
    // Delete take back the last corner.
    if (!m_polygon.isEmpty()) {
        switch (event->key()) {
        case Qt::Key_Backspace:
        case Qt::Key_Delete:
            retractPolygonCorner();
            event->accept();
            return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            closePolygon();
            event->accept();
            return;
        case Qt::Key_Escape:
            cancelPolygon();
            event->accept();
            return;
        default:
            break;
        }
    }

    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (m_tool == QLatin1String("guide") && !m_guideSelection.isEmpty())
            deleteSelectedGuides();
        else if (!m_nodeSelection.isEmpty() && !nodeEditTarget().isEmpty())
            deleteSelectedNodes();
        else
            deleteSelection();
        event->accept();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        // The Pen's curve is finished by Enter and thrown away by Escape,
        // which is the pair of keys every Bézier tool uses.
        if (m_penActive) {
            finishCurve(true);
            Q_EMIT toolFinished();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Escape:
        if (cancelAntsDrag()) {
            // The ants drag is dropped and nothing has changed.
        } else if (m_penActive)
            finishCurve(false);
        else if (!m_wrapOutlineId.isEmpty())
            endWrapOutlineEdit();
        else if (isEditingText())
            finishTextToolEdit();
        else if (m_tool == QLatin1String("guide"))
            setGuideSelection({});
        else if (hasPixelSelection())
            clearPixelSelection();
        else if (!m_nodeSelection.isEmpty())
            setNodeSelection({});
        else if (!m_groupContext.isEmpty())
            leaveGroup();
        else
            clearSelection();
        event->accept();
        return;
    case Qt::Key_Control:
        // Ctrl is the Polygonal Lasso's close, and its cursor says so.
        applyCursor(event->modifiers() | Qt::ControlModifier);
        break;
    case Qt::Key_Shift:
        // Shift is the Zoom tool's zoom-out, and its cursor shows the minus
        // while the key is down. From the event, because on X11 a modifier's
        // own press does not carry the modifier yet.
        applyCursor(event->modifiers() | Qt::ShiftModifier);
        break;
    case Qt::Key_Space:
        if (!event->isAutoRepeat() && !isEditingText()) {
            m_spacePanning = true;
            applyCursor();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down: {
        if (!m_publication || !m_undo)
            break;
        // One point a press, ten with Shift — a nudge and a bigger nudge.
        const double step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
        QPointF delta;
        if (event->key() == Qt::Key_Left)
            delta.setX(-step);
        else if (event->key() == Qt::Key_Right)
            delta.setX(step);
        else if (event->key() == Qt::Key_Up)
            delta.setY(-step);
        else
            delta.setY(step);

        if (m_tool == QLatin1String("guide") && !m_guideSelection.isEmpty()) {
            m_undo->begin();
            for (const QString &id : m_guideSelection) {
                const Doc::Guide *g = m_publication->guide(id);
                if (!g)
                    continue;
                const double move = g->orientation == Qt::Vertical ? delta.x() : delta.y();
                if (qFuzzyIsNull(move))
                    continue;
                m_publication->moveGuide(id, g->position + move);
            }
            m_undo->commit(QStringLiteral("Nudge Guide"),
                           QStringLiteral("nudge-guide:")
                               + m_guideSelection.join(QLatin1Char(',')));
            viewport()->update();
            event->accept();
            return;
        }

        if (m_selection.isEmpty())
            break;
        m_undo->begin();
        QStringList moved;
        for (const QString &id : m_selection) {
            const PageObject *o = m_publication->object(id);
            if (!o || o->fixedInPlace())
                continue;
            PageObject object = *o;
            object.box.translate(delta);
            m_publication->updateObject(object);
            moved.append(id);
        }
        updateStickiness(moved);
        m_undo->commit(QStringLiteral("Nudge Object"),
                       QStringLiteral("nudge:") + m_selection.join(QLatin1Char(',')));
        viewport()->update();
        event->accept();
        return;
    }
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void CanvasView::keyReleaseEvent(QKeyEvent *event)
{
    if (selectionKey(event, false)) {
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Shift)
        applyCursor(event->modifiers() & ~Qt::ShiftModifier);
    if (event->key() == Qt::Key_Control)
        applyCursor(event->modifiers() & ~Qt::ControlModifier);
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat() && m_spacePanning) {
        m_spacePanning = false;
        applyCursor();
        event->accept();
        return;
    }
    QAbstractScrollArea::keyReleaseEvent(event);
}

void CanvasView::leaveEvent(QEvent *event)
{
    // The Brush's ring goes with the pointer.
    if (m_brushHover && m_drag != Drag::Brush) {
        m_brushHover.reset();
        viewport()->update();
    }
    Q_EMIT pointerLeft();
    QAbstractScrollArea::leaveEvent(event);
}

// ------------------------------------------------------------ text editing

// ------------------------------------------- the page, as the caret sees it ---
// `TextEditorHost`. The five answers that are about the page specifically; the
// Story Editor's galley answers the same five about one tall column, and that
// difference is the whole of UI spec §14.5.

const Text::Result *CanvasView::storyFlow(const QString &storyId) const
{
    if (!m_publication || storyId.isEmpty())
        return nullptr;
    return &m_publication->layoutFor(storyId);
}

QString CanvasView::storyFrameAt(const QString &storyId, const QPointF &pagePoint) const
{
    const Text::Story *story = m_publication ? m_publication->story(storyId) : nullptr;
    if (!story)
        return {};
    for (const QString &frameId : story->frames) {
        const PageObject *frame = m_publication->object(frameId);
        if (frame && frame->box.normalized().contains(pagePoint))
            return frameId;
    }
    return {};
}

void CanvasView::revealStoryCaret(const QString &storyId, const Text::Caret &caret)
{
    if (!m_publication || storyId.isEmpty())
        return;
    const Text::Result &laid = m_publication->layoutFor(storyId);
    QString frameId;
    const QRectF rect = Text::caretRect(laid, caret, &frameId);
    if (rect.isEmpty() || frameId.isEmpty())
        return;

    // The caret may have walked into a frame on another page. Following it is
    // the whole value of a story that spans pages, so the canvas goes there.
    const Doc::Publication::FrameSite site = m_publication->frameSite(frameId);
    if (site.found && site.page >= 0 && site.page != m_publication->currentPageIndex())
        m_publication->setCurrentPageIndex(site.page);

    const QPointF at = toViewport(rect.center());
    const QRect view = viewport()->rect().adjusted(24, 24, -24, -24);
    if (!view.contains(at.toPoint()))
        centreOn(rect.center());
}

void CanvasView::repaintStory()
{
    viewport()->update();
}

int CanvasView::storyPageStep() const
{
    // A screenful, counted in lines, which is what a page key means in a
    // document whose pages are not the same thing as the viewport.
    return qMax(1, int(viewport()->height() / qMax(1.0, scale()) / 14.0));
}

void CanvasView::beginTextEdit(const QString &id)
{
    if (!m_publication || !m_text)
        return;
    // Moving the caret to another frame ends this edit, and an empty new
    // artistic text left behind goes the way it would on Escape (JAN-1071).
    if (m_text->isActive() && m_text->frameId() != id)
        endTextEdit();
    const PageObject *o = m_publication->object(id);
    if (!o || !Doc::isTextual(o->type))
        return;
    if (o->locked) {
        Q_EMIT hint(QStringLiteral("That frame is locked. Unlock it to type in it."));
        return;
    }
    if (o->field != Doc::Field::None) {
        Q_EMIT hint(QStringLiteral("That is a page-number field. It is filled in from the "
                                   "publication, not typed."));
        return;
    }
    if (!m_text->begin(id))
        return;

    setFocus(Qt::OtherFocusReason);
    Q_EMIT hint(m_publication->nextFrame(id).isEmpty()
                    ? QStringLiteral("Type into the frame. Escape, or a click outside it, "
                                     "finishes.")
                    : QStringLiteral("Type into the frame. The text carries on into the next "
                                     "frame of the chain."));
    Q_EMIT textEditingChanged();
    viewport()->update();
}

void CanvasView::endTextEdit()
{
    if (!m_text || !m_text->isActive())
        return;
    // Nothing to write back: every keystroke went into the story as it was
    // typed, which is also why closing the window cannot lose anything.
    const QString frame = m_text->frameId();
    m_text->end();
    dropNewArtisticIfEmpty(frame);
    Q_EMIT textEditingChanged();
    viewport()->update();
}

void CanvasView::beginResize(Handle handle)
{
    m_drag = Drag::Resize;
    m_handle = handle;
    m_dragOriginals.clear();
    m_dragStories.clear();
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (!o)
            continue;
        m_dragOriginals.append(*o);
        if (const Text::Story *story = m_publication->story(o->storyId))
            m_dragStories.insert(o->storyId, *story);
    }
    m_dragOriginalBounds = selectionBounds();
}

void CanvasView::finishTextToolEdit()
{
    endTextEdit();
    // JAN-1142: the text tool stays in hand while its text is typed (JAN-1055)
    // and goes back to the Pointer when the typing is finished, as every
    // other drawing tool does once its object is made. Left in hand, the next
    // click on the finished text put a caret in it instead of selecting it,
    // so it could not be picked up, moved, resized or turned.
    if (isTextTool(m_tool))
        Q_EMIT toolFinished();
}

bool CanvasView::textToolBoxShown() const
{
    if (!isTextTool(m_tool) || m_selection.size() != 1 || !m_publication)
        return false;
    const PageObject *o = m_publication->object(m_selection.constFirst());
    return o && Doc::isTextual(o->type) && selectionBoxShown();
}

bool CanvasView::onTextBoxEdge(const QPoint &vp) const
{
    if (!textToolBoxShown())
        return false;
    const PageObject *o = m_publication->object(m_selection.constFirst());
    if (o->fixedInPlace())
        return false;
    // The outline paintSelection() draws and a few pixels outside it — none
    // inside, because Artistic Text's box hugs its letters and a press at the
    // start of the first one is a drag across the word, not a move.
    const QRectF box = toViewport(o->bounds());
    const double outside = qMax(3.0, Tokens::px(QStringLiteral("handle"), 7) / 2.0 + 1.0);
    const QPointF at(vp);
    if (!box.adjusted(-outside, -outside, outside, outside).contains(at))
        return false;
    return !box.adjusted(0.5, 0.5, -0.5, -0.5).contains(at);
}

void CanvasView::handPointerClickToText(const QString &id, QMouseEvent *event)
{
    const PageObject *o = m_publication ? m_publication->object(id) : nullptr;
    if (!o)
        return;
    const QString tool = o->type == ObjectType::ArtisticText ? QStringLiteral("artistic-text")
                                                             : QStringLiteral("frame-text");
    // The window maps the tool onto the rail and sets it here; a canvas with
    // no window round it (the tests' bare one) sets it itself.
    Q_EMIT toolRequested(tool);
    if (m_tool != tool)
        setTool(tool);
    setSelection({id});
    beginTextEdit(id);
    if (!m_text || !m_text->isActive())
        return;
    // The first rung of the click ladder, so a double-click that follows
    // selects the word and a triple-click the text.
    textClickStep(event);
    m_text->clickAt(toPage(event->position()), false);
}

void CanvasView::dropNewArtisticIfEmpty(const QString &frame)
{
    // An undo or redo reloading the publication ends the edit too; that is
    // not the person finishing, and the stack is mid-change.
    if (m_newArtisticId.isEmpty() || !m_publication || !m_undo || m_undo->isApplying())
        return;
    const QString id = std::exchange(m_newArtisticId, QString());
    if (frame != id)
        return;
    const PageObject *o = m_publication->object(id);
    const Text::Story *story = o ? m_publication->story(o->storyId) : nullptr;
    if (!story || !story->isEmpty())
        return;
    // Artistic text with nothing in it is invisible and still there to be hit
    // and selected, so ending its edit takes it away, as PhotoCraft does a
    // point-text layer left empty. And if everything done since it was drawn
    // was to it -- typing rubbed out again, a size chosen for letters never
    // typed -- the Draw, those and the Delete add up to nothing and leave the
    // undo stack together, so neither Ctrl+Z nor Ctrl+Y can bring back an
    // empty box (JAN-1071).
    const QString storyId = o->storyId;
    m_undo->begin();
    m_publication->removeObject(id);
    m_publication->removeStory(storyId);
    m_undo->commit(QStringLiteral("Delete Empty Text"));
    m_undo->breakMerge();
    m_undo->collapseFrom(m_newArtisticIndex - 1);
    setSelection(m_selection);
}

void CanvasView::beginWrapOutlineEdit(const QString &id)
{
    if (!m_publication)
        return;
    const PageObject *object = m_publication->object(id);
    if (!object || object->wrap.outline.isEmpty())
        return;
    endTextEdit();
    m_wrapOutlineId = id;
    m_wrapNode = -1;
    const QList<QPolygonF> polygons = object->wrap.outline.toSubpathPolygons();
    m_wrapNodes = polygons.isEmpty() ? QPolygonF() : polygons.first();
    setSelection({id});
    Q_EMIT hint(QStringLiteral("Drag a node to change where the text keeps out. This is the "
                               "wrap outline, not the object's shape. Escape finishes."));
    viewport()->update();
}

void CanvasView::endWrapOutlineEdit()
{
    if (m_wrapOutlineId.isEmpty())
        return;
    m_wrapOutlineId.clear();
    m_wrapNodes.clear();
    m_wrapNode = -1;
    viewport()->update();
}

int CanvasView::wrapNodeAt(const QPoint &viewportPoint) const
{
    if (m_wrapOutlineId.isEmpty() || !m_publication)
        return -1;
    const PageObject *object = m_publication->object(m_wrapOutlineId);
    if (!object)
        return -1;
    const QPointF origin = object->box.normalized().topLeft();
    for (int i = 0; i < m_wrapNodes.size(); ++i) {
        const QPointF at = toViewport(origin + m_wrapNodes.at(i));
        if (QRectF(at.x() - 4, at.y() - 4, 9, 9).contains(QPointF(viewportPoint)))
            return i;
    }
    return -1;
}

void CanvasView::paintWrapOutline(QPainter &p)
{
    if (m_wrapOutlineId.isEmpty() || !m_publication)
        return;
    const PageObject *object = m_publication->object(m_wrapOutlineId);
    if (!object)
        return;
    const QPointF origin = object->box.normalized().topLeft();

    QPolygonF viewportPolygon;
    for (const QPointF &node : m_wrapNodes)
        viewportPolygon << toViewport(origin + node);

    QPen pen(token("accent", QColor("#2f6fd0")));
    pen.setWidth(1);
    pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(viewportPolygon);

    p.setPen(QPen(token("accent", QColor("#2f6fd0")), 1));
    p.setBrush(Qt::white);
    for (const QPointF &at : viewportPolygon)
        p.drawRect(QRectF(at.x() - 3, at.y() - 3, 6, 6));
}

bool CanvasView::isEditingText() const
{
    return m_text && m_text->isActive();
}

void CanvasView::setSpellAsYouType(bool on)
{
    if (m_spellAsYouType == on)
        return;
    m_spellAsYouType = on;
    refreshMisspellings();
}

void CanvasView::refreshMisspellings()
{
    // Spell-as-you-type. Checking happens here, once per edit, and the result
    // is handed to the renderer — so drawing a page never runs a spell check,
    // which is what keeps a hundred-page publication scrolling.
    if (!m_publication || !m_spellAsYouType || !m_text || !m_text->isActive()) {
        if (!m_misspellings.isEmpty()) {
            m_misspellings.clear();
            viewport()->update();
        }
        return;
    }
    const Text::Story *story = m_publication->story(m_text->storyId());
    if (!story)
        return;
    if (!m_speller) {
        m_speller = std::make_unique<Text::SpellChecker>();
        m_speller->setLanguage(m_publication->textStyles().baseChar().language);
    }
    QVector<QPair<int, int>> found;
    if (m_speller->isAvailable())
        for (const Text::Misspelling &miss : m_speller->check(story->plainText()))
            found.append({miss.offset, miss.length});
    m_misspellings.insert(m_text->storyId(), found);
    viewport()->update();
}

// ---------------------------------------------------------------- painting

void CanvasView::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    // Cleared here rather than where the readout is painted, so that a frame
    // which returns early still reports honestly that it drew no labels.
    m_readout = Readout();
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // The desk round the page. With glass on it is see-through, and it has to
    // *replace* what is under it rather than blend over it: the viewport's own
    // background is solid, and over a scroll the strip Qt exposes would
    // otherwise build up layer on layer (the Stage 0 trial's smear, JAN-1124).
    // The page and everything on it is painted over this as before — solid.
    // Its glass is §3.11's `--glass-desk`, in place of the window's sheet: its
    // own tint, more solid than the chrome, so the publication stays the subject.
    if (App::Glass::paints(viewport())) {
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(viewport()->rect(), App::Glass::deskColour());
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    } else {
        p.fillRect(viewport()->rect(), token("pasteboard", QColor("#8e959d")));
    }

    if (!m_publication)
        return;

    paintSheets(p);

    const QPointF currentOrigin = currentPageOrigin();
    const bool onMaster = m_publication->isEditingMaster();

    for (const Placement &place : placements()) {
        // Every placement is drawn in the current page's coordinates, offset by
        // the difference between the two origins — which is zero in page view
        // and is the whole trick in a spread and in booklet view.
        const QPointF offset = place.origin - currentOrigin;
        const QRectF v = toViewport(QRectF(offset, place.size));

        p.save();
        if (!qFuzzyIsNull(place.rotation)) {
            p.translate(v.center());
            p.rotate(place.rotation);
            p.translate(-v.center());
        }

        Placement shifted = place;
        shifted.origin = offset;
        paintPageFurniture(p, shifted);
        paintGrid(p, shifted);

        Render::Options options;
        options.scale = scale();
        options.origin = toViewport(offset);
        options.frameEdges =
            viewOption(QStringLiteral("frame-edges")) && m_viewMode != ViewMode::Booklet;
        options.showMaster = viewOption(QStringLiteral("master-page-objects"));
        options.pageIndex = place.page;
        options.formattingMarks = viewOption(QStringLiteral("formatting-marks"));
        options.flowIndicators = viewOption(QStringLiteral("text-flow-indicators"));
        options.misspellings = m_misspellings.isEmpty() ? nullptr : &m_misspellings;

        p.save();
        p.setClipRect(v.adjusted(-1, -1, 1, 1));
        if (onMaster) {
            Render::paintMasterObjects(p, m_publication, m_publication->editingMaster(),
                                       options);
        } else {
            options.masterTint = true;
            Render::paintPage(p, m_publication, place.page, options);
        }
        // The selection's wash and the caret go over the text, where no
        // frame's own fill can cover them (JAN-1150).
        if (m_text && m_text->isActive())
            m_text->paintOver(p, options, place.page);
        p.restore();

        if (m_viewMode != ViewMode::Booklet)
            paintGuides(p, shifted);
        p.restore();
    }

    paintSelection(p);
    paintWrapOutline(p);
    paintTools(p);
    paintBrush(p);
    paintPixelSelection(p);
    paintPictureTools(p);
    paintColourTools(p);
    paintContentTools(p);
    paintSnapFeedback(p);

    if (!m_marquee.isNull() && (m_drag == Drag::Marquee || m_drag == Drag::ZoomMarquee
                                || m_drag == Drag::Create)) {
        const QRectF v = toViewport(m_marquee);
        QPen pen(token("selection", QColor("#2f6fd0")));
        pen.setStyle(m_drag == Drag::Create ? Qt::SolidLine : Qt::DashLine);
        pen.setWidth(1);
        p.setPen(pen);
        p.setBrush(QColor(47, 111, 208, 28));
        p.drawRect(v);
    }

    // Last, so the two labels are over everything they are measuring.
    paintSizingReadout(p);
}

QRectF CanvasView::readoutBox() const
{
    switch (m_drag) {
    case Drag::Create:
    case Drag::Marquee:
    case Drag::ZoomMarquee:
        // The rubber band itself, which is the box being sized.
        return m_marquee;
    case Drag::Resize:
        // `applyResize` has already moved the objects, so the selection's
        // bounds are the box as it stands this frame.
        return selectionBounds();
    case Drag::CropHandle:
        // The Square Crop tool's frame drag changes the frame's size, so it is
        // one of these. Crop Content does not — it scales the photograph inside
        // a frame that stays put — and neither do Rotate or Shear: a label that
        // reported the same two numbers for the whole gesture would be
        // furniture rather than feedback. Move is out of *this* one for the same
        // reason and is `readoutMoveBox()` instead, where it reports where the
        // box is rather than how long it is (JAN-415).
        return m_cropMode == CropMode::Frame ? selectionBounds() : QRectF();
    default:
        return QRectF();
    }
}

QRectF CanvasView::readoutMoveBox() const
{
    // One gesture: the Pointer dragging the selection about. `m_dragMoved` is
    // the canvas's own "the pointer has travelled far enough to be a drag"
    // flag — the press that selects an object sets a Move drag up on its first
    // event, so without it a plain click would flash a position at you.
    if (m_drag != Drag::Move || !m_dragMoved)
        return QRectF();
    // `applyMove` has already moved the objects, so the selection's bounds are
    // where the box stands this frame — the same rect a resize reports above.
    return selectionBounds();
}

void CanvasView::paintSizingReadout(QPainter &p)
{
    const QRectF sized = readoutBox();
    // Sizing wins if both are ever live, and they cannot both be: a move
    // changes no length and a resize is not where the object is going.
    const QRectF moved = sized.isNull() ? readoutMoveBox() : QRectF();
    const QRectF box = sized.isNull() ? moved : sized;
    if (box.isNull() || !m_publication)
        return;

    // Everything in the document is in points; the unit and the publication
    // scale are the lens a person reads through (app/src/doc/Units.h), and the
    // rulers and the status bar read through the same one.
    const Units::Unit unit = m_publication->unit();
    const double scale = m_publication->scale();
    m_readout.painted = 1;
    m_readout.kind = sized.isNull() ? Readout::Kind::Position : Readout::Kind::Size;
    m_readout.box = toViewport(box);
    m_readout.unit = unit;
    if (m_readout.kind == Readout::Kind::Size) {
        m_readout.across = Units::fromPoints(box.width(), unit, scale);
        m_readout.down = Units::fromPoints(box.height(), unit, scale);
        SizingReadout::drawSize(p, viewport(), m_readout.box, m_readout.across, m_readout.down,
                                unit, &m_readout.along, &m_readout.beside);
    } else {
        // The box's top-left corner, off the point the rulers call zero —
        // `Ruler::paintEvent` labels its ticks `at - rulerOrigin()` through the
        // same `Units::fromPoints`, so the readout and the rulers cannot
        // disagree about where the thing is. Negative is possible and is shown:
        // an object dragged above the origin is at a negative coordinate and
        // saying so is the point.
        const QPointF at = box.topLeft() - m_rulerOrigin;
        m_readout.across = Units::fromPoints(at.x(), unit, scale);
        m_readout.down = Units::fromPoints(at.y(), unit, scale);
        SizingReadout::drawPosition(p, viewport(), m_readout.box, m_readout.across,
                                    m_readout.down, unit, &m_readout.along, &m_readout.beside);
    }
    if (m_readout.along.isEmpty()) {
        // A click-sized box: the kit drew nothing.
        m_readout.painted = 0;
        m_readout.kind = Readout::Kind::None;
    }
}

void CanvasView::paintSheets(QPainter &p)
{
    const QVector<QRectF> &sheets = sheetRects();
    if (sheets.isEmpty())
        return;
    const QPointF currentOrigin = currentPageOrigin();
    const Doc::Impose::Result imposed = m_publication->imposition();

    QFont label = p.font();
    label.setPixelSize(10);

    for (int i = 0; i < sheets.size(); ++i) {
        const QRectF v = toViewport(sheets.at(i).translated(-currentOrigin));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawRect(v.translated(3, 3));
        p.setBrush(token("page-inactive", QColor("#f3f5f7")));
        p.drawRect(v);
        p.setPen(QPen(token("border-strong", QColor("#b4bcc5")), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(v);

        if (i < imposed.sheets.size()) {
            const Doc::Impose::Sheet &sheet = imposed.sheets.at(i);
            p.setPen(token("text-faint", QColor("#8d97a1")));
            p.setFont(label);
            p.drawText(QRectF(v.left(), v.top() - 16, v.width(), 14),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QStringLiteral("Sheet %1, %2")
                           .arg(sheet.paper + 1)
                           .arg(sheet.front ? QStringLiteral("front")
                                            : QStringLiteral("back")));
        }
    }
}

void CanvasView::paintPageFurniture(QPainter &p, const Placement &placement)
{
    const Doc::PageSetup setup = m_publication->setup();
    const QRectF page(placement.origin, placement.size);
    const QRectF v = toViewport(page);

    // The bleed, outside the trim, then the sheet, then the margins.
    if (setup.bleed > 0 && viewOption(QStringLiteral("bleed-guides"))
        && m_viewMode != ViewMode::Booklet) {
        const QRectF bleed = toViewport(page.adjusted(-setup.bleed, -setup.bleed,
                                                      setup.bleed, setup.bleed));
        QPen pen(token("guide-bleed", QColor("#c0773a")));
        pen.setWidth(1);
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(bleed);
    }

    p.setPen(Qt::NoPen);
    if (m_viewMode != ViewMode::Booklet) {
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawRect(v.translated(3, 3));
    }
    // The non-current page of a spread is drawn in `--page-inactive` (§13.2),
    // so it is clear which page an object would be added to. In booklet view
    // no page is current — nothing there is being edited — so every one of
    // them is paper.
    const bool current = m_publication->isEditingMaster()
        || m_viewMode == ViewMode::Booklet
        || placement.page == m_publication->currentPageIndex();
    p.setBrush(current ? token("page", QColor("#ffffff"))
                       : token("page-inactive", QColor("#f3f5f7")));
    p.drawRect(v);

    if (m_viewMode == ViewMode::Booklet)
        return;

    if (viewOption(QStringLiteral("margin-guides"))) {
        const QRectF margins = toViewport(setup.marginRect().translated(placement.origin));
        if (margins.isValid() && margins.width() > 2 && margins.height() > 2) {
            QPen pen(colourFor(Source::Margin));
            pen.setWidth(1);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRect(margins);
        }
    }

    if (viewOption(QStringLiteral("row-and-column-guides"))) {
        QPen pen(colourFor(Source::RowColumn));
        pen.setWidth(1);
        p.setPen(pen);
        const QRectF m = setup.marginRect().translated(placement.origin);
        for (double x : setup.columnGuides()) {
            const QPointF a = toViewport(QPointF(x + placement.origin.x(), m.top()));
            const QPointF b = toViewport(QPointF(x + placement.origin.x(), m.bottom()));
            p.drawLine(a, b);
        }
        for (double y : setup.rowGuides()) {
            const QPointF a = toViewport(QPointF(m.left(), y + placement.origin.y()));
            const QPointF b = toViewport(QPointF(m.right(), y + placement.origin.y()));
            p.drawLine(a, b);
        }
    }

    QPen edge(token("border-strong", QColor("#b4bcc5")));
    edge.setWidth(1);
    p.setPen(edge);
    p.setBrush(Qt::NoBrush);
    p.drawRect(v);
}

void CanvasView::paintGrid(QPainter &p, const Placement &placement)
{
    // The grids are editing furniture, and booklet view is a preview of the
    // printed sheets rather than a place to edit.
    if (m_viewMode == ViewMode::Booklet)
        return;
    const Doc::PageSetup setup = m_publication->setup();
    const QRectF page(placement.origin, placement.size);

    if (viewOption(QStringLiteral("dot-grid")) && setup.gridSpacing > 0) {
        // A dot every division, every fifth one in `--grid-major` (§13.3). The
        // dots are skipped altogether when they would be closer than three
        // pixels: a grey page is not a grid.
        const double step = setup.gridSpacing * scale();
        if (step >= 3.0) {
            const QColor minor = token("grid-dot", QColor("#c8ced6"));
            const QColor major = token("grid-major", QColor("#9aa4af"));
            // Only the dots on screen. The page can be a two-metre banner at
            // 3200%, and the grid covers all of it: walking the whole page is
            // tens of millions of dots and a frozen window.
            const QRectF visible =
                QRectF(toPage(QPointF(0, 0)),
                       toPage(QPointF(viewport()->width(), viewport()->height())))
                    .normalized()
                    .intersected(page);
            if (!visible.isEmpty()) {
                const int firstX = int(qFloor((visible.left() - page.left())
                                              / setup.gridSpacing));
                const int lastX = int(qCeil((visible.right() - page.left())
                                            / setup.gridSpacing));
                const int firstY = int(qFloor((visible.top() - page.top())
                                              / setup.gridSpacing));
                const int lastY = int(qCeil((visible.bottom() - page.top())
                                            / setup.gridSpacing));
                for (int cx = qMax(0, firstX); cx <= lastX; ++cx) {
                    for (int cy = qMax(0, firstY); cy <= lastY; ++cy) {
                        const QPointF at = toViewport(
                            QPointF(page.left() + cx * setup.gridSpacing,
                                    page.top() + cy * setup.gridSpacing));
                        const bool isMajor = cx % 5 == 0 && cy % 5 == 0;
                        p.setPen(QPen(isMajor ? major : minor, isMajor ? 1.6 : 1.0));
                        p.drawPoint(at);
                    }
                }
            }
        }
    }

    if (viewOption(QStringLiteral("baseline-grid")) && setup.baselineSpacing > 0) {
        const double step = setup.baselineSpacing * scale();
        if (step >= 3.0) {
            p.setPen(QPen(token("baseline", QColor("#d9c7a8")), 1));
            const QRectF m = setup.marginRect().translated(placement.origin);
            for (double y = setup.baselineStart; y <= placement.size.height();
                 y += setup.baselineSpacing) {
                const QPointF a = toViewport(QPointF(m.left(), page.top() + y));
                const QPointF b = toViewport(QPointF(m.right(), page.top() + y));
                p.drawLine(a, b);
            }
        }
    }
}

void CanvasView::paintGuides(QPainter &p, const Placement &placement)
{
    if (!viewOption(QStringLiteral("ruler-guides")))
        return;
    const QRectF page(placement.origin, placement.size);
    const double bleed = m_publication->setup().bleed;

    // The page's own guides, and the ones its masters carry — a guide on a
    // master is on every page that uses it, which is half of why masters are
    // useful for a grid.
    QVector<Doc::Guide> guides;
    const bool onMaster = m_publication->isEditingMaster();
    if (onMaster) {
        if (const Doc::Master *m = m_publication->master(m_publication->editingMaster()))
            guides = m->guides;
    } else {
        guides = m_publication->page(placement.page).guides;
    }
    QVector<Doc::Guide> inherited;
    if (!onMaster) {
        for (const Doc::Master *m : m_publication->mastersForPage(placement.page))
            inherited += m->guides;
    }

    const auto draw = [&](const QVector<Doc::Guide> &list, bool own) {
        for (const Doc::Guide &g : list) {
            const bool selected = own && m_guideSelection.contains(g.id);
            QColor colour = g.sticky ? token("guide-sticky", QColor("#e0a63b"))
                                     : colourFor(Source::Guide);
            if (selected)
                colour = token("guide-selected", QColor("#1f8f7a"));
            QPen pen(colour);
            // A selected guide thickens to 2px (§13.4); an inherited one is
            // dashed, because it cannot be moved from here.
            pen.setWidthF(selected ? 2.0 : 1.0);
            if (!own)
                pen.setStyle(Qt::DashLine);
            p.setPen(pen);
            if (g.orientation == Qt::Vertical) {
                const double x = page.left() + g.position;
                p.drawLine(toViewport(QPointF(x, page.top() - bleed)),
                           toViewport(QPointF(x, page.bottom() + bleed)));
            } else {
                const double y = page.top() + g.position;
                p.drawLine(toViewport(QPointF(page.left() - bleed, y)),
                           toViewport(QPointF(page.right() + bleed, y)));
            }
        }
    };
    draw(inherited, false);
    draw(guides, true);
}

bool CanvasView::selectionBoxShown() const
{
    if (m_selection.isEmpty())
        return false;
    // A selection tool's ants on a picture are a region of it, not the
    // picture picked up (JAN-1105): the picture is selected underneath, so
    // Fill, Delete and Crop to Selection know whose pixels to change, but its
    // handles would say "this object" and cannot be dragged by these tools
    // anyway. The ants are what shows. Back to the Pointer, the handles are.
    const bool selecting = m_tool == QLatin1String("lasso")
        || m_tool == QLatin1String("polygonal-lasso")
        || m_tool == QLatin1String("rectangle-select")
        || m_tool == QLatin1String("ellipse-select") || m_tool == QLatin1String("magic-wand");
    if (selecting && hasPixelSelection() && m_selection == QStringList{m_pixelPicture})
        return false;
    // JAN-1106: text started with a click is a caret and the letters, with no
    // box round them while they are typed. The box comes when the typing is
    // finished, which is when `m_newArtisticId` is let go.
    if (m_newArtisticByClick && !m_newArtisticId.isEmpty() && isEditingText()
        && m_text->frameId() == m_newArtisticId)
        return false;
    return !selectionBounds().isNull();
}

void CanvasView::paintSelection(QPainter &p)
{
    if (!selectionBoxShown())
        return;
    const QRectF bounds = selectionBounds();

    // Every selected object gets a thin outline, and the selection as a whole
    // gets the handles — so a multiple selection shows both what is in it and
    // what resizing it will do.
    QPen each(token("selection", QColor("#2f6fd0")));
    each.setWidth(1);
    p.setPen(each);
    p.setBrush(Qt::NoBrush);
    bool anyLocked = false;
    bool anyPinned = false;
    for (const QString &id : m_selection) {
        const PageObject *o = m_publication->object(id);
        if (!o)
            continue;
        anyLocked = anyLocked || o->locked;
        anyPinned = anyPinned || o->positionLocked;
        p.drawRect(toViewport(o->bounds()));
    }

    // JAN-1112: the stalk to the turn knob, under the handles, so the
    // top-middle one it passes through is drawn whole on top of it.
    if (showsTurnHandle())
        paintTurnMarks(p, rotationCentre(), selectionKnob(), m_tool == QLatin1String("pointer"));

    QRectF rects[HandleCount];
    handleRects(bounds, rects);
    const QColor fill = anyLocked ? token("locked-handle", QColor("#9aa4af"))
        : anyPinned               ? token("position-locked-handle", QColor("#e0a63b"))
                                  : token("handle-fill", QColor("#ffffff"));
    if (showsCropMarks()) {
        paintCropMarkers(p, toViewport(bounds));
    } else {
        p.setPen(QPen(token("handle-stroke", QColor("#2f6fd0")), 1));
        p.setBrush(fill);
        for (int i = 0; i < HandleCount; ++i)
            p.drawRect(rects[i]);
    }

    if (anyLocked || anyPinned)
        paintLockBadge(p, rects[TopRight], anyLocked);
}

bool CanvasView::showsCropMarks() const
{
    return (m_cropMarkers && shiftCropArmed(Qt::ShiftModifier))
        || (m_shiftCrop && m_drag == Drag::CropHandle);
}

void CanvasView::paintCropMarkers(QPainter &p, const QRectF &box) const
{
    // A crop mark in place of each of the eight squares (JAN-1105): an L at
    // each corner and a bar along each edge, in the crop outline's colour on
    // a white halo so it reads on any picture. The squares mean resize; these
    // mean the edge moves and the picture stays, which is what every crop
    // tool's frame looks like.
    const double arm = 3 * Tokens::px(QStringLiteral("handle"), 7) / 2.0;
    const QColor ink = token("crop-outline", QColor("#b4751a"));
    const QPointF c = box.center();
    QPainterPath marks;
    const auto corner = [&](QPointF at, double dx, double dy) {
        marks.moveTo(at + QPointF(dx * arm, 0));
        marks.lineTo(at);
        marks.lineTo(at + QPointF(0, dy * arm));
    };
    corner(box.topLeft(), 1, 1);
    corner(box.topRight(), -1, 1);
    corner(box.bottomRight(), -1, -1);
    corner(box.bottomLeft(), 1, -1);
    const auto bar = [&](QPointF a, QPointF b) {
        marks.moveTo(a);
        marks.lineTo(b);
    };
    bar(QPointF(c.x() - arm / 2, box.top()), QPointF(c.x() + arm / 2, box.top()));
    bar(QPointF(c.x() - arm / 2, box.bottom()), QPointF(c.x() + arm / 2, box.bottom()));
    bar(QPointF(box.left(), c.y() - arm / 2), QPointF(box.left(), c.y() + arm / 2));
    bar(QPointF(box.right(), c.y() - arm / 2), QPointF(box.right(), c.y() + arm / 2));
    p.save();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(token("handle-fill", QColor("#ffffff")), 6, Qt::SolidLine, Qt::SquareCap,
                  Qt::MiterJoin));
    p.drawPath(marks);
    p.setPen(QPen(ink, 3, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.drawPath(marks);
    p.restore();
}

void CanvasView::paintLockBadge(QPainter &p, const QRectF &corner, bool full) const
{
    // A badge just outside the top-right handle says which lock it is
    // (JAN-1085): a closed padlock for Lock Object, which fixes everything,
    // and a pin for Lock Position, which fixes only where the object sits.
    const double size = 14.0;
    const QRectF badge(corner.right() + 3.0, corner.top() - size - 1.0, size, size);
    const QColor ink = full ? token("locked-handle", QColor("#9aa4af"))
                            : token("position-locked-handle", QColor("#e0a63b"));
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(ink, 1));
    p.setBrush(token("handle-fill", QColor("#ffffff")));
    p.drawRoundedRect(badge, 3, 3);
    const QPointF c = badge.center();
    if (full) {
        p.setBrush(ink);
        p.drawRect(QRectF(c.x() - 4, c.y() - 1, 8, 5.5));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 1.5));
        p.drawArc(QRectF(c.x() - 2.75, c.y() - 5.5, 5.5, 8), 0, 180 * 16);
    } else {
        p.setPen(QPen(ink, 1.5));
        p.drawLine(QPointF(c.x(), c.y() - 1), QPointF(c.x(), c.y() + 5));
        p.setPen(QPen(ink, 1));
        p.setBrush(ink);
        p.drawEllipse(QPointF(c.x(), c.y() - 2.5), 3, 3);
    }
    p.restore();
}

void CanvasView::paintSnapFeedback(QPainter &p)
{
    if (m_drag == Drag::None && m_rulerGuide.isEmpty())
        return;
    if (!m_snappedX && !m_snappedY)
        return;
    const QRectF scene = sceneRect().translated(-currentPageOrigin());

    const auto line = [&](const Doc::Snap::Line &at, bool vertical) {
        QPen pen(colourFor(at.source));
        pen.setWidth(1);
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        if (vertical)
            p.drawLine(toViewport(QPointF(at.at, scene.top())),
                       toViewport(QPointF(at.at, scene.bottom())));
        else
            p.drawLine(toViewport(QPointF(scene.left(), at.at)),
                       toViewport(QPointF(scene.right(), at.at)));
    };
    if (m_snappedX)
        line(m_snapLineX, true);
    if (m_snappedY)
        line(m_snapLineY, false);
}

#pragma once

#include "Hyphenator.h"
#include "Story.h"
#include "TextStyles.h"

#include <QHash>
#include <QLineF>
#include <QPainterPath>
#include <QRectF>
#include <QVector>

// Flowing a story through frames: the line breaking, the columns, the baseline
// grid, the hyphenation, the text wrap and the keeps.
//
// This is a **pure function**. It takes a story, a list of frame rectangles
// and a set of options, and it returns lines. It does not read the
// publication, it does not touch a widget, and it does not measure anything at
// the screen's resolution — every width is measured at a fixed internal
// oversample and divided back down to points, so the same inputs give the same
// line breaks on a 4K laptop, in a PDF, and in a headless test.
//
// That is not tidiness. The phase's acceptance test is "a 100-page book flows
// through linked frames across spreads with correct hyphenation and **no
// reflow drift on reopen**", and the only way to assert that is for layout to
// be a function of the document rather than of the machine it is drawn on.
namespace Text {

/** How an object's wrap outline displaces text (`X5` p. 177, and the Text
 *  Wrap dialog at UI spec §14.9). */
enum class WrapMode {
    /** Text ignores the object and runs under it. */
    None,
    /** Text keeps out of the object's bounding box. */
    Square,
    /** Text keeps out of the wrap outline itself. */
    Tight,
    /** Text stops above the object and starts again below it. */
    Jump,
    /** Text only to the left of the object, or only to the right. */
    Left,
    Right,
};

QString wrapModeToken(WrapMode mode);
WrapMode wrapModeFromToken(const QString &token);

/** Where the text sits in a column it does not fill (UI spec §9.11 control 6,
 *  `X5` p. 169).
 *
 *  Applied after the flow rather than during it, and that is the whole reason
 *  it can be a short pass: what fits in a frame is the same question whichever
 *  end of the column the answer is then pushed to, so the break decisions, the
 *  overflow point and the frame-to-frame chaining are all untouched. */
enum class VerticalAlign {
    /** The default, and the only one that needs no work. */
    Top,
    Centre,
    Bottom,
    /** The leftover room is shared out between the lines rather than put at
     *  one end. A single line has no gap to grow, so it stays at the top. */
    Justify,
};

QString verticalAlignToken(VerticalAlign align);
VerticalAlign verticalAlignFromToken(const QString &token);

/** Something text flows around: one object's wrap outline, already in the
 *  same coordinates as the frames. */
struct Obstacle
{
    /** The wrap outline. For Square and Jump only its bounding box matters,
     *  which is why a crop outline and a wrap outline are separate editable
     *  things — cropping a picture changes what is seen, wrapping changes
     *  where the text goes, and they are not the same shape. */
    QPainterPath outline;
    WrapMode mode = WrapMode::Square;
    /** Air between the outline and the text, per side. */
    double insetLeft = 0;
    double insetRight = 0;
    double insetTop = 0;
    double insetBottom = 0;

    /** The outline grown by the insets. */
    QRectF bounds() const;
};

/** A frame the story flows into. Geometry is the frame's **text area** — the
 *  box after its own inset — in page coordinates. */
struct FrameBox
{
    QString id;
    QRectF rect;
    int columns = 1;
    double columnGap = 12.0;
    /** Even the columns out so the last one is not nearly empty. */
    bool balanceColumns = false;
    /** Where the lines sit in a column they do not fill. */
    VerticalAlign verticalAlign = VerticalAlign::Top;
    /** Which page the frame is on. Carried through to the result so that a
     *  caller can say "the story runs from page 4 to page 11". */
    int page = 0;
    QVector<Obstacle> obstacles;
    /** Set by the column-balancing pass; not something a caller sets. */
    int columnLineLimit = 0;

    /** The columns' rectangles, left to right. */
    QVector<QRectF> columnRects() const;
};

struct LayoutOptions
{
    /** Where styles are resolved. Never null in practice; a null one means
     *  "the defaults", which is what an empty publication has. */
    const StyleSheet *styles = nullptr;
    /** One hyphenator per language tag. A language with no entry is not
     *  hyphenated, which is the honest answer when no dictionary is
     *  installed. */
    QHash<QString, const Hyphenator *> hyphenators;
    /** The publication's baseline grid: spacing and the first baseline's y,
     *  in page coordinates. Zero spacing is no grid. */
    double baselineSpacing = 0;
    double baselineStart = 0;
    /** Multiplies every point size — what Autofit and Shrink-on-overflow
     *  settle on. 1.0 is the text at the size it is set in. */
    double scale = 1.0;
    /** The size of an anchored object, by id, for the inline ones that take
     *  up room on a line. */
    QHash<QString, QSizeF> anchoredSizes;
    /** How footnotes and endnotes are numbered and set (§14.43). */
    NoteOptions notes;
};

/** One drawn piece of a line: a word, a run of spaces, a tab, or the place an
 *  inline object sits. Split at run boundaries and at spaces, because that is
 *  what justification needs and because shaping does not cross a change of
 *  font anyway. */
struct Item
{
    /** Where this came from in the story. */
    int paragraph = 0;
    int start = 0;
    int length = 0;
    /** What is drawn: the source characters with the case property applied and
     *  any soft hyphens taken out. */
    QString text;
    ResolvedChar format;
    /** Page coordinates: the left edge, and the advance. */
    double x = 0;
    double width = 0;
    bool isSpace = false;
    bool isTab = false;
    /** Non-empty when this item is an object anchored inline in the text. */
    QString anchoredObject;
    /** Non-empty when this item is a note's reference mark. `text` is then the
     *  number the numbering pass derived, not the mark character — the mark
     *  character is never drawn, in the same way a list marker is drawn from
     *  `Line::marker` and not from the paragraph's text. */
    QString noteId;
};

struct Line
{
    int paragraph = 0;
    /** The range of the paragraph's text this line shows. */
    int start = 0;
    int length = 0;
    int column = 0;
    /** Page coordinates. `x` and `width` are the line's own box after
     *  indents, wrap and alignment. */
    double x = 0;
    double width = 0;
    double top = 0;
    double height = 0;
    double baseline = 0;
    double ascent = 0;
    double descent = 0;
    QVector<Item> items;
    /** The list marker drawn to the left of the text, and where. Empty for a
     *  paragraph that is not in a list, and for every line of one but the
     *  first. */
    QString marker;
    double markerX = 0;
    ResolvedChar markerFormat;
    /** This line was broken inside a word and a hyphen is drawn after its
     *  last item. */
    bool hyphenated = false;
    /** The first line of its paragraph — what justification needs to know to
     *  leave the *last* line ragged. */
    bool firstOfParagraph = false;
    bool lastOfParagraph = false;
    /** This line ends at a soft return the author typed, rather than at a wrap
     *  or at the end of the paragraph. Justification leaves it ragged as it
     *  would a last line, and the formatting marks draw it as a soft return
     *  rather than as a paragraph mark. */
    bool softBreak = false;
    /** This line's baseline was snapped to the publication's baseline grid —
     *  its paragraph asked to be locked *and* there was a grid to lock it to.
     *  Vertical alignment reads it to tell a column that has to stay in
     *  register from one that is free to move by any amount at all. */
    bool lockedToBaseline = false;

    /** The box the line occupies, for hit testing and for an overflow check. */
    QRectF rect() const { return QRectF(x, top, width, height); }
};

/** Where an object anchored into the text ended up. The caller moves the
 *  object there; layout does not mutate the publication. */
struct AnchorPlacement
{
    QString objectId;
    QString frameId;
    int page = 0;
    /** The baseline position of the anchor character. */
    QPointF baseline;
    /** The line it is anchored in. */
    QRectF lineRect;
};

struct FrameResult
{
    QString frameId;
    int page = 0;
    QVector<Line> lines;
    /** The range of the story this frame shows. Equal when the frame got
     *  nothing — which is what happens to every frame after the one the text
     *  ran out in. */
    Caret from;
    Caret to;
    /** The bottom of the lowest line, for Fit Frame to Text. */
    double usedBottom = 0;
};

/** A note, laid out where it ended up.
 *
 *  The lines are in page coordinates and are ordinary `Line`s, because the
 *  note's text went through the same `Text::layout()` the body did: it has real
 *  styles, real hyphenation and real line breaking, and the painter draws it
 *  with the same function it draws a body line with. */
struct NotePlacement
{
    QString noteId;
    NoteKind kind = NoteKind::Footnote;
    /** The number the numbering pass derived, already formatted — what the
     *  reference mark in the text shows, and what the note is labelled with. */
    QString number;
    /** Where the *mark* landed, which is what decides where the note goes. */
    QString frameId;
    int page = 0;
    int column = 0;
    QVector<Line> lines;

    /** The box the note's own text occupies. */
    QRectF bounds() const;
};

/** One column's reserved note strip: the room the text gave up, and the rule
 *  drawn above the notes in it.
 *
 *  Carried in the result rather than worked out by the painter because it is a
 *  layout decision — `reserved` is exactly what came off `column.bottom()`
 *  while the lines above it were being broken, and a painter re-deriving it
 *  could not get the same answer without re-running the flow. */
struct NoteColumn
{
    QString frameId;
    int page = 0;
    int column = 0;
    /** The column's full rectangle, before the strip came off it. */
    QRectF columnRect;
    /** How much of the column's height the notes took. */
    double reserved = 0;
    /** The rule between the text and the notes. A null line means none. */
    QLineF separator;
    double separatorThickness = 0;
};

struct Result
{
    QVector<FrameResult> frames;
    /** True when the story did not fit: the overflow indicator lights, and
     *  the context toolbar grows its overflow overlay (UI spec §10). */
    bool overflows = false;
    /** The first character that did not fit. Equal to the story's end when it
     *  all did. */
    Caret overflow;
    QVector<AnchorPlacement> anchors;
    int lineCount = 0;
    /** Every note whose mark was placed, in flow order — footnotes at the foot
     *  of the column their mark landed in, endnotes after the story. A note
     *  whose mark did not fit anywhere is not here, because it has no page to
     *  be on. */
    QVector<NotePlacement> notes;
    /** The columns that gave room up to footnotes. */
    QVector<NoteColumn> noteColumns;

    const FrameResult *frame(const QString &frameId) const;
    /** Every line in flow order, across frames. */
    QVector<const Line *> allLines() const;
    /** @a noteId's placement, or null when its mark did not land. */
    const NotePlacement *note(const QString &noteId) const;
    /** The number @a noteId's reference mark shows, or empty. */
    QString noteNumber(const QString &noteId) const;
    /** The notes placed in @a frameId, optionally in one column only. */
    QVector<const NotePlacement *> notesIn(const QString &frameId, int column = -1) const;
};

/** Flow @a story through @a frames. */
Result layout(const Story &story, const QVector<FrameBox> &frames, const LayoutOptions &options);

/** The scale, as a multiplier, that makes @a story fit @a frames.
 *
 *  `Autofit` searches up as well as down; `ShrinkOnOverflow` only ever
 *  shrinks and returns 1.0 when the text already fits. Returns 1.0 for the
 *  other two modes. The search is a bisection over a bounded range and is
 *  deterministic, so the number it settles on is the number the file carries
 *  and the number a reopened publication lays out with. */
double fitScale(const Story &story, const QVector<FrameBox> &frames,
                const LayoutOptions &options, Autofit mode);

/** The point size that makes @a story exactly fill @a frames — the Text
 *  menu's one-off Fit Text, Enlarge Text to Fit and Shrink Text on Overflow,
 *  which change the text rather than carrying a scale beside it. */
double fitPointScale(const Story &story, const QVector<FrameBox> &frames,
                     const LayoutOptions &options, bool allowGrow, bool allowShrink);

// --- geometry, for the caret and for hit testing ---------------------------

/** The story position at @a point (page coordinates) in frame @a frameId. */
Caret caretAt(const Result &result, const QString &frameId, const QPointF &point);
/** The nearest story position to @a point anywhere in @a result. */
Caret nearestCaret(const Result &result, const QPointF &point, QString *frameId = nullptr);
/** The caret's own thin rectangle, and which frame it is in. Returns an empty
 *  rectangle when @a caret is past the end of what fits. */
QRectF caretRect(const Result &result, const Caret &caret, QString *frameId = nullptr);
/** The rectangles that cover @a range, one per line, for drawing a selection. */
QVector<QRectF> selectionRects(const Result &result, const Range &range,
                               const QString &frameId = {});
/** The line @a caret falls on, or nullptr. */
const Line *lineFor(const Result &result, const Caret &caret, QString *frameId = nullptr);
/** One line up or down from @a caret, keeping the horizontal position — the
 *  up and down arrow keys, which have to cross a frame boundary.
 *
 *  @a goal, when given, is the position along the line to keep: read when it
 *  is not negative, and written with the caret's own when it is. That is the
 *  column a run of Up and Down presses remembers, so a caret that passes a
 *  short line comes back out where it went in (JAN-1055; PhotoCraft's
 *  `line_step` keeps the starting caret's x the same way). */
Caret caretLineStep(const Result &result, const Caret &caret, int delta, double *goal = nullptr);

/** How many words, characters and paragraphs a story holds — Text ▸ Word
 *  Count. */
struct Counts
{
    int characters = 0;
    int charactersNoSpaces = 0;
    int words = 0;
    int paragraphs = 0;
    int lines = 0;
};
Counts count(const Story &story, const Result *result = nullptr);

} // namespace Text

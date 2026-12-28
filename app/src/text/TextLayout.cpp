#include "TextLayout.h"

#include <QFontMetricsF>
#include <QTextBoundaryFinder>

#include <algorithm>
#include <memory>
#include <cmath>

namespace Text {

QString wrapModeToken(WrapMode mode)
{
    switch (mode) {
    case WrapMode::Square:
        return QStringLiteral("square");
    case WrapMode::Tight:
        return QStringLiteral("tight");
    case WrapMode::Jump:
        return QStringLiteral("jump");
    case WrapMode::Left:
        return QStringLiteral("left");
    case WrapMode::Right:
        return QStringLiteral("right");
    case WrapMode::None:
        break;
    }
    return QStringLiteral("none");
}

WrapMode wrapModeFromToken(const QString &token)
{
    if (token == QLatin1String("square"))
        return WrapMode::Square;
    if (token == QLatin1String("tight"))
        return WrapMode::Tight;
    if (token == QLatin1String("jump"))
        return WrapMode::Jump;
    if (token == QLatin1String("left"))
        return WrapMode::Left;
    if (token == QLatin1String("right"))
        return WrapMode::Right;
    return WrapMode::None;
}

QString verticalAlignToken(VerticalAlign align)
{
    switch (align) {
    case VerticalAlign::Centre:
        return QStringLiteral("centre");
    case VerticalAlign::Bottom:
        return QStringLiteral("bottom");
    case VerticalAlign::Justify:
        return QStringLiteral("justify");
    case VerticalAlign::Top:
        break;
    }
    return QStringLiteral("top");
}

VerticalAlign verticalAlignFromToken(const QString &token)
{
    if (token == QLatin1String("centre"))
        return VerticalAlign::Centre;
    if (token == QLatin1String("bottom"))
        return VerticalAlign::Bottom;
    if (token == QLatin1String("justify"))
        return VerticalAlign::Justify;
    return VerticalAlign::Top;
}

QRectF Obstacle::bounds() const
{
    return outline.boundingRect().adjusted(-insetLeft, -insetTop, insetRight, insetBottom);
}

QVector<QRectF> FrameBox::columnRects() const
{
    QVector<QRectF> out;
    const QRectF box = rect.normalized();
    const int count = qMax(1, columns);
    const double gap = count > 1 ? qMax(0.0, columnGap) : 0.0;
    const double width = (box.width() - gap * (count - 1)) / count;
    if (width <= 0) {
        out.append(box);
        return out;
    }
    for (int i = 0; i < count; ++i)
        out.append(QRectF(box.left() + i * (width + gap), box.top(), width, box.height()));
    return out;
}

const FrameResult *Result::frame(const QString &frameId) const
{
    for (const FrameResult &frame : frames)
        if (frame.frameId == frameId)
            return &frame;
    return nullptr;
}

QRectF NotePlacement::bounds() const
{
    QRectF box;
    for (const Line &line : lines)
        box = box.isNull() ? line.rect() : box.united(line.rect());
    return box;
}

const NotePlacement *Result::note(const QString &noteId) const
{
    for (const NotePlacement &placement : notes)
        if (placement.noteId == noteId)
            return &placement;
    return nullptr;
}

QString Result::noteNumber(const QString &noteId) const
{
    const NotePlacement *placement = note(noteId);
    return placement ? placement->number : QString();
}

QVector<const NotePlacement *> Result::notesIn(const QString &frameId, int column) const
{
    QVector<const NotePlacement *> out;
    for (const NotePlacement &placement : notes) {
        if (placement.frameId != frameId)
            continue;
        if (column >= 0 && placement.column != column)
            continue;
        out.append(&placement);
    }
    return out;
}

QVector<const Line *> Result::allLines() const
{
    QVector<const Line *> out;
    out.reserve(lineCount);
    for (const FrameResult &frame : frames)
        for (const Line &line : frame.lines)
            out.append(&line);
    return out;
}

namespace {

/** Text is measured at sixteen device units to the point and divided back
 *  down. `QFont::setPixelSize` takes an integer, so measuring at 1:1 would
 *  round an 11pt face to 11 whole units and give visibly wrong line breaks at
 *  small sizes; measuring at the screen's own resolution would make the line
 *  breaks depend on the screen. Sixteen is enough precision for a page and is
 *  a power of two, so the division is exact. */
constexpr double kMeasureScale = 16.0;

/** Widths are compared with a hair of slack, so that a line which fills its
 *  column to the last thousandth of a point is not pushed over by floating
 *  point. */
constexpr double kSlack = 1e-6;

/** A font and its metrics, cached. The same handful of resolved formats is
 *  asked about once per word in the publication, and constructing
 *  QFontMetricsF is not free. */
class FontCache
{
public:
    const QFontMetricsF &metrics(const ResolvedChar &format)
    {
        // The one-entry memo in front of the hash is not a micro-optimisation
        // worth apologising for: a paragraph is almost always set in one
        // format, so a book asks this question sixty thousand times in a row
        // with the same answer, and building the hash key means eight number
        // conversions and a string. Comparing two resolved formats is cheaper
        // than writing one down.
        if (m_recent && format == m_recentFormat)
            return *m_recent;
        const QString key = keyOf(format);
        auto found = m_metrics.find(key);
        if (found == m_metrics.end())
            found = m_metrics.insert(
                key, std::make_shared<QFontMetricsF>(format.font(kMeasureScale)));
        m_recentFormat = format;
        m_recent = *found;
        return *m_recent;
    }

    double width(const ResolvedChar &format, const QString &text)
    {
        if (text.isEmpty())
            return 0;
        return metrics(format).horizontalAdvance(text) / kMeasureScale;
    }

    double ascent(const ResolvedChar &format)
    {
        return metrics(format).ascent() / kMeasureScale;
    }
    double descent(const ResolvedChar &format)
    {
        return metrics(format).descent() / kMeasureScale;
    }
    double lineHeight(const ResolvedChar &format)
    {
        return metrics(format).lineSpacing() / kMeasureScale;
    }

private:
    static QString keyOf(const ResolvedChar &format)
    {
        return format.family + QLatin1Char('|') + QString::number(format.effectiveSize(), 'f', 4)
            + QLatin1Char('|') + QString::number(int(format.bold)) + QString::number(int(format.italic))
            + QLatin1Char('|') + QString::number(format.tracking + format.kerning, 'f', 3)
            + QLatin1Char('|') + QString::number(format.horizontalScale, 'f', 2)
            + QLatin1Char('|') + QString::number(format.verticalScale, 'f', 2)
            + QLatin1Char('|') + QString::number(int(format.gposKerning))
            + QLatin1Char('|') + QString::number(int(format.textCase));
    }

    // Shared pointers so that the memo above cannot be left holding a
    // dangling one when the hash rehashes.
    QHash<QString, std::shared_ptr<QFontMetricsF>> m_metrics;
    ResolvedChar m_recentFormat;
    std::shared_ptr<QFontMetricsF> m_recent;
};

/** The smallest piece of text with one format: a word, a run of spaces, a tab,
 *  a break character, or an object anchored inline. */
struct Atom
{
    int start = 0;
    int length = 0;
    QString text; //!< drawn: case applied, soft hyphens removed
    ResolvedChar format;
    double width = 0;
    bool space = false;
    bool tab = false;
    QChar breakChar;
    /** A soft return. Kept apart from `breakChar` because the two are acted on
     *  in different places: a break character is handed to the column, frame
     *  and page loop, a soft return only ends the line it is on. */
    bool softBreak = false;
    QString anchor;
    QSizeF anchorSize;
    /** A footnote or endnote reference mark. Its `text` and `width` are left
     *  empty here and filled in at line-build time, because the number it draws
     *  depends on which page the line lands on and the plan is deliberately
     *  frame-independent. */
    QString noteId;
    NoteKind noteKind = NoteKind::Footnote;
    /** Offsets into `text` after which a hyphen may be placed. */
    QVector<int> hyphens;
};

/** What a line may be broken between. A word whose letters change format
 *  half way through is several atoms and one unit, because a line break
 *  inside it would be wrong. */
struct Unit
{
    enum class Kind { Word, Space, Tab, Break, SoftBreak, Anchor, Note };
    Kind kind = Kind::Word;
    int first = 0; //!< index of its first atom
    int last = 0;  //!< index one past its last atom
    double width = 0;
    int start = 0; //!< source offset of its first character
    int end = 0;   //!< source offset one past its last character
    /** No line break between this unit and the next: the two meet inside a
     *  No Break run (§11.3, JAN-972). Only ever set between words and spaces —
     *  see where it is worked out. */
    bool glued = false;
};

/** Everything about one paragraph that does not depend on the frame it lands
 *  in: its resolved formatting, its atoms, and its break units. Worked out
 *  once per layout pass rather than once per line. */
struct ParagraphPlan
{
    ResolvedPara para;
    QVector<Atom> atoms;
    QVector<Unit> units;
    /** The tallest run in the paragraph, which sets the line height when the
     *  spacing is a multiple. */
    double naturalHeight = 0;
    double dominantSize = 12;
    /** The format the list marker and an empty line are set in. */
    ResolvedChar markerFormat;
};

bool isWordCharacter(QChar c)
{
    return c.isLetter() || c == QLatin1Char('\'') || c == QChar(0x2019);
}

/** `rect` minus the obstacles, as the x intervals a line of this band may use.
 *  Empty means the whole band is blocked, which is what a Jump wrap does. */
QVector<QPair<double, double>> availableSpans(const QRectF &column,
                                              const QVector<Obstacle> &obstacles, double top,
                                              double height)
{
    QVector<QPair<double, double>> spans;
    spans.append({column.left(), column.right()});
    if (obstacles.isEmpty())
        return spans;

    const QRectF band(column.left(), top, column.width(), qMax(0.01, height));
    for (const Obstacle &obstacle : obstacles) {
        if (obstacle.mode == WrapMode::None)
            continue;
        QRectF blocked = obstacle.bounds();
        if (!blocked.intersects(band))
            continue;
        if (obstacle.mode == WrapMode::Tight) {
            // The wrap outline itself, not its box: intersect the outline with
            // this band and take what is left. One rectangle per band is a
            // close enough approximation of a curve at text size, and it is
            // the one a reader cannot tell from the exact answer.
            QPainterPath bandPath;
            bandPath.addRect(band);
            const QRectF tight = obstacle.outline.intersected(bandPath).boundingRect();
            if (tight.isEmpty())
                continue;
            blocked = tight.adjusted(-obstacle.insetLeft, -obstacle.insetTop, obstacle.insetRight,
                                     obstacle.insetBottom);
        }
        if (obstacle.mode == WrapMode::Jump) {
            spans.clear();
            return spans;
        }
        if (obstacle.mode == WrapMode::Left)
            blocked.setRight(column.right());
        else if (obstacle.mode == WrapMode::Right)
            blocked.setLeft(column.left());

        QVector<QPair<double, double>> next;
        for (const auto &span : spans) {
            if (blocked.right() <= span.first || blocked.left() >= span.second) {
                next.append(span);
                continue;
            }
            if (blocked.left() > span.first)
                next.append({span.first, blocked.left()});
            if (blocked.right() < span.second)
                next.append({blocked.right(), span.second});
        }
        spans = next;
        if (spans.isEmpty())
            return spans;
    }
    return spans;
}

} // namespace

// ---------------------------------------------------------------- the flow ---

namespace {

/** The flow itself. A class only so that the state — where we are in the
 *  story, what the list counters are at, what the previous paragraph's space
 *  after was — is named once rather than threaded through a dozen arguments. */
class Flow
{
public:
    Flow(const Story &story, const LayoutOptions &options) : m_story(story), m_options(options)
    {
        static const StyleSheet fallback = StyleSheet::withDefaults();
        m_styles = options.styles ? options.styles : &fallback;
        m_plans.resize(story.paragraphCount());
        m_planned.resize(story.paragraphCount());
        m_planned.fill(false);
        m_hasNotes = !story.notes.isEmpty();
        // By id, because a thousand-note story asks "which note is this mark
        // for" once per mark per pass and a linear search would make that a
        // million comparisons.
        for (const Note &note : story.notes)
            m_noteById.insert(note.id, &note);
    }

    Result run(const QVector<FrameBox> &frames);

private:
    const ParagraphPlan &plan(int index);
    void buildPlan(int index, ParagraphPlan &plan);
    const Hyphenator *hyphenatorFor(const QString &language) const;
    /** The list marker of every paragraph, worked out in one walk before any
     *  frame is touched.
     *
     *  It has to be a pre-pass. Numbering depends on how many list paragraphs
     *  came before this one and on nothing else — not on which frame they
     *  landed in — and a paragraph that is laid out, pushed over by a keep and
     *  laid out again would otherwise take two numbers. */
    void numberLists();

    /** Lay one line of paragraph @a index starting at (unit, offset).
     *  Returns false when there is nothing left to lay. */
    struct LineBuild
    {
        bool valid = false;
        Line line;
        int nextUnit = 0;
        int nextOffset = 0;
        /** The break character this line stopped on, consumed. */
        QChar consumedBreak;
        /** This line stopped on a soft return, consumed. Unlike a break
         *  character that is the end of it: the next line carries on in the
         *  same paragraph, in the same column. */
        bool consumedSoftBreak = false;
    };
    LineBuild buildLine(int index, int unit, int offset, const QRectF &column,
                        const QVector<Obstacle> &obstacles, double top, bool firstInColumn);

    // --- footnotes and endnotes -------------------------------------------
    /** Lay one column's lines, from wherever the flow has got to, into
     *  @a column. Everything the column loop used to do inline — it is a method
     *  so that a column can be laid *again* with a shorter bottom once it is
     *  known which reference marks broke into it. */
    void layoutColumn(const FrameBox &frame, int columnIndex, const QRectF &column,
                      FrameResult &frameResult);

    /** Where we are in the story, the counters, and how much of the frame has
     *  been filled: everything the fixpoint has to be able to put back. */
    struct FlowState
    {
        int para = 0;
        int unit = 0;
        int offset = 0;
        double pendingSpaceAfter = 0;
        QString previousStyle;
        bool previousValid = false;
        int consecutiveHyphens = 0;
        QChar pendingBreak;
        int breakPage = -1;
        int linePage = -1;
        int anchors = 0;
        int marks = 0;
        QHash<QString, int> counters;
        int lines = 0;
        double usedBottom = 0;
    };
    FlowState save(const FrameResult &frameResult) const;
    void restore(const FlowState &state, FrameResult &frameResult);

    /** The number @a noteId's mark would take if it were placed on the page
     *  now being filled, with @a ahead marks of the same scope already placed
     *  on the line being built. Reads the counters; never writes them. */
    QString prospectiveNumber(const Atom &atom, int ahead) const;
    /** The numbering scope @a atom's mark would be counted in, were it placed
     *  on the page now being filled. */
    QString noteScopeKeyOf(const Atom &atom) const;
    /** The number @a noteId's mark was given when it was kept, or empty. */
    QString placedNumber(const QString &noteId) const;
    /** Count @a line's reference marks against the counters and record where
     *  they landed. Called once, when the line is kept. */
    void commitLineMarks(const Line &line, const QString &frameId, int page, int column);
    /** Put the counters back to @a counters and @a marks, then count the marks
     *  on the lines from @a fromLine on again — what a keep or a widow has left
     *  standing. Lines are kept in order and marks are counted in order, so
     *  replaying gives each surviving mark the number it already carries. */
    void rewindMarks(const QHash<QString, int> &counters, int marks,
                     const FrameResult &frameResult, int fromLine, const QString &frameId,
                     int page, int column);

    /** One note's text, laid out to @a width, with its lines at (0, 0). Cached
     *  by (note, number, width): a 1,000-note document lays each note out once
     *  however many times the column fixpoint goes round. */
    struct NoteLayout
    {
        QVector<Line> lines;
        double height = 0;
    };
    const NoteLayout &noteLayout(const Note &note, const QString &number, double width);
    /** How much room the notes for @a marks need at the foot of a column
     *  @a width wide, rule and air included. Zero for no marks. */
    double noteBlockHeight(const QStringList &noteIds, double width);
    /** Put the footnote block for @a noteIds at the foot of @a columnRect, and
     *  append the placements and the column's strip to @a result. */
    void placeFootnotes(const QStringList &noteIds, const FrameBox &frame, int columnIndex,
                        const QRectF &columnRect, Result &result);
    /** Collect the endnotes after the story, in whatever room the frames have
     *  left (§14.43). */
    void placeEndnotes(const QVector<FrameBox> &frames, Result &result);
    /** The ids, in flow order, of the notes of @a kind whose marks were placed
     *  in @a frameId's column @a column. */
    QStringList marksIn(NoteKind kind, const QString &frameId, int column) const;

    /** How many lines the rest of paragraph @a index would take in a column of
     *  this width, with no height limit — what widow control needs to know. */
    int remainingLines(int index, int unit, int offset, const QRectF &column);

    double tabAdvance(const ResolvedPara &para, double x) const;

    Caret caretHere();
    int sourceOffset(int paragraph, int unit, int offset);

    const Story &m_story;
    LayoutOptions m_options;
    const StyleSheet *m_styles = nullptr;
    FontCache m_fonts;
    QVector<ParagraphPlan> m_plans;
    QVector<bool> m_planned;

    // --- where we are -----------------------------------------------------
    int m_para = 0;
    int m_unit = 0;
    int m_offset = 0;
    double m_pendingSpaceAfter = 0;
    QString m_previousStyle;
    bool m_previousValid = false;
    /** One marker per paragraph, filled in by numberLists(). Empty for a
     *  paragraph that is not in a list. */
    QVector<QString> m_markers;
    int m_consecutiveHyphens = 0;
    QVector<AnchorPlacement> m_anchors;
    /** An explicit break the text has just run into, waiting for the column,
     *  frame or page loop to act on it. */
    QChar m_pendingBreak;
    int m_breakPage = -1;
    /** The page the last line was placed on, or -1 before the first. A
     *  paragraph that asks to start a page has nothing to do when the page it
     *  arrives on is still empty — and, since a forced break leaves it on a
     *  fresh page, this is also what stops it asking again and skipping every
     *  page in the publication (JAN-969). */
    int m_linePage = -1;

    // --- notes ------------------------------------------------------------
    /** One counter per numbering scope — `noteScopeKey()`'s answer. Bumped as
     *  a reference mark is *kept*, which is what makes the numbering a function
     *  of the flow rather than of the model. */
    QHash<QString, int> m_noteCounters;
    /** Every mark that has been kept, in flow order. */
    struct PlacedMark
    {
        QString noteId;
        NoteKind kind = NoteKind::Footnote;
        QString number;
        QString frameId;
        int page = 0;
        int column = 0;
    };
    QVector<PlacedMark> m_marks;
    // Shared pointers for the same reason FontCache uses them: a caller holds
    // the reference across the next lookup, and a rehash would otherwise leave
    // it dangling.
    QHash<QString, std::shared_ptr<NoteLayout>> m_noteLayouts;
    /** The page the column now being filled is on — what per-page numbering
     *  groups by, and the reason a mark's number cannot be worked out before
     *  the flow reaches it. */
    int m_page = 0;
    /** True when the story holds no notes at all, which is nearly every story:
     *  it turns the whole of the below into one comparison per column. */
    bool m_hasNotes = false;
    /** The story's notes by id. The story outlives the flow — `m_story` is a
     *  reference — so these pointers are safe for as long as this object is. */
    QHash<QString, const Note *> m_noteById;

    const Note *noteById(const QString &id) const { return m_noteById.value(id, nullptr); }
};

const Hyphenator *Flow::hyphenatorFor(const QString &language) const
{
    const auto found = m_options.hyphenators.constFind(language);
    if (found != m_options.hyphenators.cend())
        return *found;
    // "en_GB" asked for, "en" installed: a dialect of the same language
    // hyphenates far better than nothing.
    const QString base = language.section(QLatin1Char('_'), 0, 0);
    for (auto it = m_options.hyphenators.cbegin(); it != m_options.hyphenators.cend(); ++it)
        if (it.key() == base || it.key().startsWith(base + QLatin1Char('_')))
            return it.value();
    return nullptr;
}

const ParagraphPlan &Flow::plan(int index)
{
    if (!m_planned.at(index)) {
        buildPlan(index, m_plans[index]);
        m_planned[index] = true;
    }
    return m_plans.at(index);
}

void Flow::buildPlan(int index, ParagraphPlan &out)
{
    const Paragraph &paragraph = m_story.paragraphs.at(index);
    out = ParagraphPlan();
    out.para = m_styles->resolve(m_story, paragraph);

    // Autofit scales the type, and the air around it with it: a 70% fit that
    // left the paragraph spacing alone would read as cramped type in a loose
    // column (`X5` p. 171).
    const double scale = m_options.scale > 0 ? m_options.scale : 1.0;
    out.para.spaceBefore *= scale;
    out.para.spaceAfter *= scale;
    if (out.para.lineSpacingMode == LineSpacing::Exact
        || out.para.lineSpacingMode == LineSpacing::AtLeast)
        out.para.lineSpacing *= scale;

    const QString &text = paragraph.text;
    int at = 0;
    for (const Run &run : paragraph.runs) {
        ResolvedChar format = m_styles->resolve(m_story, paragraph, run.format);
        format.size *= scale;
        out.naturalHeight = qMax(out.naturalHeight, m_fonts.lineHeight(format));
        out.dominantSize = qMax(out.dominantSize, format.size);

        const int runEnd = qMin(at + run.length, text.size());
        int i = at;
        while (i < runEnd) {
            const QChar c = text.at(i);

            if (c == objectReplacement() && run.format.anchoredObject) {
                Atom atom;
                atom.start = i;
                atom.length = 1;
                atom.format = format;
                atom.anchor = *run.format.anchoredObject;
                atom.anchorSize = m_options.anchoredSizes.value(atom.anchor);
                atom.width = atom.anchorSize.width();
                out.atoms.append(atom);
                ++i;
                continue;
            }
            if (c == noteMark()) {
                // A reference mark, whose number is not known until the line
                // it is on has a page. A mark naming a note the story has not
                // got still takes its character — drawing nothing rather than
                // the mark character itself, and never the note's text, which
                // is what stops a note pasted into a note from recursing.
                Atom atom;
                atom.start = i;
                atom.length = 1;
                atom.format = format;
                if (run.format.noteId) {
                    if (const Note *note = noteById(*run.format.noteId)) {
                        atom.noteId = note->id;
                        atom.noteKind = note->kind;
                    }
                }
                out.atoms.append(atom);
                ++i;
                continue;
            }
            if (isBreak(c)) {
                Atom atom;
                atom.start = i;
                atom.length = 1;
                atom.format = format;
                atom.breakChar = c;
                out.atoms.append(atom);
                ++i;
                continue;
            }
            if (c == lineBreak()) {
                Atom atom;
                atom.start = i;
                atom.length = 1;
                atom.format = format;
                atom.softBreak = true;
                out.atoms.append(atom);
                ++i;
                continue;
            }
            if (c == QLatin1Char('\t')) {
                Atom atom;
                atom.start = i;
                atom.length = 1;
                atom.format = format;
                atom.tab = true;
                out.atoms.append(atom);
                ++i;
                continue;
            }
            if (c.isSpace()) {
                const int from = i;
                // U+000B and U+2028 answer isSpace() and are not spaces: a
                // run of blanks must stop at one rather than swallow it, or
                // the break it stands for is never seen again.
                while (i < runEnd && text.at(i).isSpace() && text.at(i) != QLatin1Char('\t')
                       && !isBreak(text.at(i)) && text.at(i) != lineBreak())
                    ++i;
                Atom atom;
                atom.start = from;
                atom.length = i - from;
                atom.format = format;
                atom.space = true;
                atom.text = text.mid(from, atom.length);
                atom.width = m_fonts.width(format, atom.text);
                out.atoms.append(atom);
                continue;
            }

            const int from = i;
            while (i < runEnd) {
                const QChar w = text.at(i);
                if (w.isSpace() || isBreak(w) || w == lineBreak() || w == objectReplacement()
                    || w == noteMark())
                    break;
                ++i;
                // A hyphen or a slash already in the text is a break
                // opportunity, and the atom ends there so that the line
                // breaker can use it.
                if (w == QLatin1Char('-') || w == QLatin1Char('/'))
                    break;
            }
            Atom atom;
            atom.start = from;
            atom.length = i - from;
            const QString source = text.mid(from, atom.length);
            // Soft hyphens are break opportunities, not characters: they come
            // out of the drawn string and go into the break list.
            QString drawn;
            drawn.reserve(source.size());
            for (const QChar s : source) {
                if (s == softHyphen())
                    atom.hyphens.append(drawn.size());
                else
                    drawn.append(s);
            }
            atom.format = format;
            atom.text = format.applyCase(drawn);
            atom.width = m_fonts.width(format, atom.text);
            out.atoms.append(atom);
        }
        at = runEnd;
    }

    if (out.naturalHeight <= 0) {
        // An empty paragraph still has a height, and it is the height its own
        // formatting gives it — an empty line between two headings is as tall
        // as the style says, not as tall as nothing.
        ResolvedChar format = m_styles->resolve(m_story, paragraph, paragraph.formatAt(0));
        format.size *= scale;
        out.naturalHeight = m_fonts.lineHeight(format);
        out.dominantSize = format.size;
        out.markerFormat = format;
    }

    // Hyphenation, once per word rather than once per line it is tried on.
    if (out.para.hyphenate) {
        for (Atom &atom : out.atoms) {
            if (atom.space || atom.tab || atom.softBreak || !atom.anchor.isEmpty()
                || !atom.noteId.isEmpty() || !atom.breakChar.isNull())
                continue;
            if (!atom.hyphens.isEmpty())
                continue; // the author's own soft hyphens win outright
            if (atom.text.size() < qMax(4, out.para.hyphenMinWord))
                continue;
            if (!std::all_of(atom.text.cbegin(), atom.text.cend(), isWordCharacter))
                continue;
            const Hyphenator *hyphenator = hyphenatorFor(atom.format.language);
            if (!hyphenator || hyphenator->isEmpty())
                continue;
            atom.hyphens = hyphenator->breaks(atom.text, out.para.hyphenMinPrefix,
                                              out.para.hyphenMinSuffix);
        }
    }

    // The break units: consecutive word atoms with nothing between them are
    // one word, however many formats it is set in.
    for (int i = 0; i < out.atoms.size();) {
        const Atom &atom = out.atoms.at(i);
        Unit unit;
        unit.first = i;
        if (atom.space) {
            unit.kind = Unit::Kind::Space;
            unit.last = i + 1;
        } else if (atom.tab) {
            unit.kind = Unit::Kind::Tab;
            unit.last = i + 1;
        } else if (!atom.breakChar.isNull()) {
            unit.kind = Unit::Kind::Break;
            unit.last = i + 1;
        } else if (atom.softBreak) {
            unit.kind = Unit::Kind::SoftBreak;
            unit.last = i + 1;
        } else if (!atom.anchor.isEmpty()) {
            unit.kind = Unit::Kind::Anchor;
            unit.last = i + 1;
        } else if (!atom.noteId.isEmpty()) {
            unit.kind = Unit::Kind::Note;
            unit.last = i + 1;
        } else {
            unit.kind = Unit::Kind::Word;
            int j = i;
            while (j < out.atoms.size()) {
                const Atom &next = out.atoms.at(j);
                if (next.space || next.tab || next.softBreak || !next.breakChar.isNull()
                    || !next.anchor.isEmpty() || !next.noteId.isEmpty())
                    break;
                ++j;
                // An atom that ends on a hyphen or a slash is a place a line
                // may break, so the unit ends with it.
                const QChar last = next.text.isEmpty() ? QChar() : next.text.back();
                if (last == QLatin1Char('-') || last == QLatin1Char('/'))
                    break;
            }
            unit.last = j;
        }
        for (int k = unit.first; k < unit.last; ++k)
            unit.width += out.atoms.at(k).width;
        unit.start = out.atoms.at(unit.first).start;
        unit.end = out.atoms.at(unit.last - 1).start + out.atoms.at(unit.last - 1).length;
        out.units.append(unit);
        i = unit.last;
    }

    // §11.3's No Break (JAN-972). A line may not break between two units that
    // meet inside a No Break run: the atom either side of the join is marked.
    // Words and spaces only. A tab's width depends on where on the line it
    // lands, so it cannot be measured as part of a glued run in advance; and
    // an explicit break, a soft return, an anchored object and a note mark all
    // keep their own rules, because the author's own break is a stronger
    // statement than a property saying not to.
    const auto gluable = [](const Unit &u) {
        return u.kind == Unit::Kind::Word || u.kind == Unit::Kind::Space;
    };
    for (int k = 0; k + 1 < out.units.size(); ++k) {
        Unit &here = out.units[k];
        const Unit &next = out.units.at(k + 1);
        here.glued = gluable(here) && gluable(next)
            && out.atoms.at(here.last - 1).format.noBreak
            && out.atoms.at(next.first).format.noBreak;
    }

    if (out.markerFormat.family.isEmpty() || out.markerFormat.size <= 0) {
        ResolvedChar format = m_styles->resolve(m_story, paragraph, paragraph.formatAt(0));
        format.size *= scale;
        out.markerFormat = format;
    }
}

void Flow::numberLists()
{
    m_markers.assign(m_story.paragraphCount(), QString());
    QVector<int> counters;
    for (int index = 0; index < m_story.paragraphCount(); ++index) {
        const Paragraph &paragraph = m_story.paragraphs.at(index);
        const ResolvedPara para = m_styles->resolve(m_story, paragraph);
        if (para.list.isEmpty()) {
            // A paragraph that is not in a list ends the list: the next one
            // starts again at the scheme's own first number.
            counters.clear();
            continue;
        }
        const int level = qBound(0, para.listLevel, 32);
        if (counters.size() <= level)
            counters.resize(level + 1);
        const ListLevel &scheme = para.list.level(level);
        counters[level] = counters.at(level) <= 0 ? scheme.startAt : counters.at(level) + 1;
        for (int deeper = level + 1; deeper < counters.size(); ++deeper)
            counters[deeper] = 0;
        QVector<int> parents;
        for (int above = 0; above < level; ++above)
            parents.append(qMax(1, counters.at(above)));
        if (scheme.kind != ListKind::None)
            m_markers[index] = formatListNumber(counters.at(level), scheme, parents);
    }
}

double Flow::tabAdvance(const ResolvedPara &para, double x) const
{
    for (const TabStop &stop : para.tabs)
        if (stop.position > x + kSlack)
            return stop.position - x;
    const double width = para.defaultTabWidth > 0 ? para.defaultTabWidth : 36.0;
    const double next = std::floor(x / width + 1.0) * width;
    return qMax(width * 0.1, next - x);
}

int Flow::sourceOffset(int paragraph, int unit, int offset)
{
    // Through plan(), not m_plans directly: the very first call happens
    // before any paragraph has been planned, when a frame records where it
    // starts.
    const ParagraphPlan &p = plan(paragraph);
    if (unit >= p.units.size())
        return m_story.paragraphs.at(paragraph).length();
    const Unit &u = p.units.at(unit);
    if (offset <= 0)
        return u.start;
    // Inside a word that was hyphenated: the offset counts drawn characters,
    // and soft hyphens were taken out of those, so a word with one is counted
    // back through its source.
    const Atom &atom = p.atoms.at(u.first);
    if (atom.hyphens.isEmpty() || atom.text.size() == atom.length)
        return atom.start + qMin(offset, atom.length);
    int drawn = 0;
    const QString &text = m_story.paragraphs.at(paragraph).text;
    for (int i = atom.start; i < atom.start + atom.length; ++i) {
        if (text.at(i) == softHyphen())
            continue;
        if (drawn == offset)
            return i;
        ++drawn;
    }
    return atom.start + atom.length;
}

Caret Flow::caretHere()
{
    if (m_para >= m_story.paragraphCount())
        return m_story.end();
    return {m_para, sourceOffset(m_para, m_unit, m_offset)};
}

Flow::LineBuild Flow::buildLine(int index, int startUnit, int startOffset, const QRectF &column,
                                const QVector<Obstacle> &obstacles, double top,
                                bool firstInColumn)
{
    const ParagraphPlan &p = plan(index);
    LineBuild build;

    const bool first = startUnit == 0 && startOffset == 0;
    // A paragraph that ends on a soft return has one line more than it has
    // text: the blank one the caret sits on after Shift+Return at the end of
    // it. We are on it when the units are all used up and the last of them
    // was the soft return.
    const bool trailingBlank = startUnit == p.units.size() && startUnit > 0 && startOffset == 0
        && p.units.at(startUnit - 1).kind == Unit::Kind::SoftBreak;
    double indentLeft = p.para.indentLeft;
    const double indentRight = p.para.indentRight;
    if (first)
        indentLeft += p.para.indentFirst;
    if (!p.para.list.isEmpty()) {
        // The text starts at the level's text indent on every line, first or
        // not, and the marker hangs to its left at the marker indent. That is
        // what a hanging indent is, and it is why the two indents are
        // separate numbers in the scheme.
        const ListLevel &level = p.para.list.level(p.para.listLevel);
        indentLeft = p.para.indentLeft + level.textIndent;
    }

    // The band this line will occupy, needed before the line exists in order
    // to know how wide it may be. The paragraph's own line height is a good
    // enough estimate, and a line taller than that simply wraps round a
    // little more of the obstacle than it strictly had to.
    const double estimated = p.para.baselineStep(p.naturalHeight, p.dominantSize);
    const QVector<QPair<double, double>> spans =
        availableSpans(column, obstacles, top, estimated);
    if (spans.isEmpty())
        return build; // the whole band is blocked: the caller moves down

    // The widest free span, which is PagePlus's "largest side".
    QPair<double, double> span = spans.first();
    for (const auto &candidate : spans)
        if (candidate.second - candidate.first > span.second - span.first)
            span = candidate;

    const double left = qMax(span.first, column.left() + indentLeft);
    const double right = qMin(span.second, column.right() - indentRight);
    const double available = right - left;
    if (available <= 0)
        return build;

    struct Placed
    {
        QString text;
        double width;
        /** The source range this piece covers, which is not the atom's own
         *  range when a word was hyphenated or resumed mid-word. */
        int start;
        int length;
        const Atom *source;
    };
    QVector<Placed> placed;
    double x = 0;
    int unit = startUnit;
    int offset = startOffset;
    bool hyphenated = false;
    bool anyWord = false;
    /** Marks already taken on this line, per numbering scope, so that two
     *  notes referred to in one sentence are numbered 4 and 5 rather than both
     *  4 — and so that a footnote and an endnote on one line do not count
     *  against each other. */
    QHash<QString, int> marksOnLine;

    const auto appendUnit = [&](const Unit &u, double width) {
        for (int k = u.first; k < u.last; ++k) {
            const Atom &atom = p.atoms.at(k);
            placed.append({atom.text, atom.width, atom.start, atom.length, &atom});
        }
        x += width;
    };

    /** What the line measures as it stands: everything placed so far less any
     *  trailing spaces, which a line is not measured to. `x` is not that
     *  number — it counts the spaces — and the difference is the whole of what
     *  a hyphenation zone is about, because the zone is a distance from the
     *  right margin and the margin is measured to the ink. The finished line's
     *  `width` below is this same number, by construction rather than by
     *  coincidence. */
    const auto measured = [&] {
        int last = placed.size() - 1;
        while (last >= 0 && placed.at(last).source->space)
            --last;
        double ink = 0;
        for (int i = 0; i <= last; ++i)
            ink += placed.at(i).width;
        return ink;
    };

    /** Units before this one are set by the ordinary rules even if glued: a
     *  No Break run too long for the line it starts. See below. */
    int unglueBefore = startUnit;

    while (unit < p.units.size()) {
        const Unit &u = p.units.at(unit);

        // §11.3's No Break (JAN-972): a word that begins a glued run is placed
        // with the whole run or not at all. Its trailing spaces are left out of
        // the run — they are where the line *may* break, and they are set by
        // the space rule below like any others.
        if (u.kind == Unit::Kind::Word && offset == 0 && u.glued && unit >= unglueBefore) {
            int end = unit;
            while (end + 1 < p.units.size() && p.units.at(end).glued)
                ++end;
            while (p.units.at(end).kind == Unit::Kind::Space)
                --end;
            double runWidth = 0;
            for (int k = unit; k <= end; ++k)
                runWidth += p.units.at(k).width;
            if (x + runWidth <= available + kSlack) {
                for (int k = unit; k <= end; ++k)
                    appendUnit(p.units.at(k), p.units.at(k).width);
                anyWord = true;
                unit = end + 1;
                continue;
            }
            if (anyWord)
                break; // the run goes to the next line whole
            // The decision this card carried: the run is wider than the line it
            // starts on, which is an empty line, so no line will hold it. It is
            // broken at its ordinary break opportunities — spaces, hyphens and
            // slashes, but still never a hyphenation point — and the rest of it
            // is tried whole again on the next line, so it splits as few times
            // as the column forces. Not overhung, as an over-wide single word
            // is: a word has no break in it, a run of words has, and setting
            // several words past the frame edge would put them out of the frame
            // in print to honour a request the column cannot meet. Not dropped
            // or looped on either — both would lose text.
            unglueBefore = end + 1;
        }

        if (u.kind == Unit::Kind::Break) {
            if (anyWord)
                break; // the break starts the next line, not this one
            build.consumedBreak = p.atoms.at(u.first).breakChar;
            ++unit;
            offset = 0;
            break;
        }

        if (u.kind == Unit::Kind::SoftBreak) {
            // A soft return ends this line and nothing else. It is taken on
            // the line it ends — the caret after it belongs to the line
            // below — and two in a row therefore leave a blank line between
            // them, which is what makes it usable for an address.
            build.consumedSoftBreak = true;
            ++unit;
            offset = 0;
            break;
        }

        if (u.kind == Unit::Kind::Space) {
            // Spaces at the end of a line cost nothing: a justified line is
            // measured to its last word, and a right-aligned one would
            // otherwise sit a space short of the margin.
            appendUnit(u, u.width);
            ++unit;
            offset = 0;
            continue;
        }

        if (u.kind == Unit::Kind::Note) {
            // A reference mark is drawn as the number this pass derives, and
            // the number is as wide as it is — "1" and "127" are not the same
            // piece of text, so the width has to be measured here rather than
            // in the frame-independent plan. The mark never starts a line on
            // its own: it belongs to the word it follows.
            const Atom &atom = p.atoms.at(u.first);
            const QString scope = noteScopeKeyOf(atom);
            const QString number = prospectiveNumber(atom, marksOnLine.value(scope, 0));
            const double width = m_fonts.width(atom.format, number);
            if (x + width > available + kSlack && anyWord)
                break;
            placed.append({number, width, atom.start, atom.length, &atom});
            x += width;
            ++marksOnLine[scope];
            anyWord = true;
            ++unit;
            offset = 0;
            continue;
        }

        if (u.kind == Unit::Kind::Tab) {
            const double advance = tabAdvance(p.para, x);
            if (x + advance > available + kSlack && anyWord)
                break;
            const Atom &atom = p.atoms.at(u.first);
            placed.append({QString(), advance, atom.start, atom.length, &atom});
            x += advance;
            ++unit;
            offset = 0;
            continue;
        }

        const Atom &atom = p.atoms.at(u.first);
        const int resumedAt = offset > 0 ? sourceOffset(index, unit, offset) : atom.start;
        double width = u.width;
        QString text = atom.text;
        if (offset > 0) {
            text = atom.text.mid(offset);
            width = m_fonts.width(atom.format, text);
        }

        if (x + width <= available + kSlack) {
            if (offset > 0) {
                placed.append({text, width, resumedAt,
                               atom.start + atom.length - resumedAt, &atom});
                x += width;
            } else {
                appendUnit(u, width);
            }
            anyWord = true;
            ++unit;
            offset = 0;
            continue;
        }

        // It does not fit. Hyphenation first — but only inside a one-atom
        // word, because a word set in two faces has no sensible place for us
        // to put a hyphen that is not also a change of face.
        //
        // And only if the break is worth taking. `hyphenZone` is a distance
        // from the right margin inside which a line is deemed tight enough
        // already: if moving this word down whole would leave a gap smaller
        // than the zone, the hyphen buys almost no raggedness back and is not
        // worth a broken word, so the word goes down intact. A bigger gap is
        // worth a hyphen. That is the knob a person reaches for when a column
        // looks over-hyphenated, and it is the one §11.3 asks for (JAN-970).
        //
        // 0 is the default and allows every break the dictionary offers, which
        // is the behaviour this had before the zone existed. It is tested
        // separately from the comparison because `kSlack` lets a placed line
        // sit a hair over `available`, which would otherwise read as a
        // negative gap and refuse a break the old code took.
        const bool worthBreaking = p.para.hyphenZone <= 0
            || available - measured() >= p.para.hyphenZone;
        // A No Break run is not hyphenated even when it is broken for being
        // wider than the line: a hyphen is the one break a run of words does
        // not need (JAN-972).
        if (u.last - u.first == 1 && !atom.hyphens.isEmpty() && worthBreaking
            && !atom.format.noBreak
            && (p.para.hyphenMaxConsecutive <= 0
                || m_consecutiveHyphens < p.para.hyphenMaxConsecutive)) {
            int chosen = -1;
            double chosenWidth = 0;
            QString chosenText;
            for (int at : atom.hyphens) {
                if (at <= offset)
                    continue;
                const QString candidate = atom.text.mid(offset, at - offset) + QLatin1Char('-');
                const double candidateWidth = m_fonts.width(atom.format, candidate);
                if (x + candidateWidth > available + kSlack)
                    break;
                chosen = at;
                chosenWidth = candidateWidth;
                chosenText = candidate;
            }
            if (chosen > 0) {
                const int chosenSource = sourceOffset(index, unit, chosen);
                placed.append({chosenText, chosenWidth, resumedAt, chosenSource - resumedAt,
                               &atom});
                x += chosenWidth;
                hyphenated = true;
                anyWord = true;
                offset = chosen;
                break;
            }
        }

        if (!anyWord) {
            // Nothing on the line yet and the word is wider than the column.
            // It goes on anyway and overhangs: refusing would mean laying no
            // line at all, and a loop that never advances.
            if (offset > 0) {
                placed.append({text, width, resumedAt,
                               atom.start + atom.length - resumedAt, &atom});
                x += width;
            } else {
                appendUnit(u, width);
            }
            anyWord = true;
            ++unit;
            offset = 0;
        }
        break;
    }

    if (placed.isEmpty() && build.consumedBreak.isNull() && !build.consumedSoftBreak
        && !trailingBlank)
        return build; // the paragraph is finished

    // --- turn what was placed into a line -------------------------------
    Line line;
    line.paragraph = index;
    line.column = 0;
    line.firstOfParagraph = first;
    // A line that ends on a soft return is not the paragraph's last, even when
    // it has used the last of its text: the blank line after the soft return
    // is, and that is where the paragraph mark belongs.
    line.lastOfParagraph = unit >= p.units.size() && !build.consumedSoftBreak;
    line.softBreak = build.consumedSoftBreak;
    line.hyphenated = hyphenated;

    // Trailing spaces belong to this line but are not part of its measured
    // width, so they neither stretch a justified line nor push a centred one
    // off centre.
    int lastInk = placed.size() - 1;
    while (lastInk >= 0 && placed.at(lastInk).source->space)
        --lastInk;
    const double ink = measured();

    double ascent = 0;
    double descent = 0;
    for (const Placed &item : placed) {
        if (!item.source->anchor.isEmpty()) {
            // An inline object sits on the baseline and pushes the line's
            // ascent up to its own height.
            ascent = qMax(ascent, item.source->anchorSize.height());
            continue;
        }
        const double offsetY = item.source->format.baselineOffset();
        ascent = qMax(ascent, m_fonts.ascent(item.source->format) - offsetY);
        descent = qMax(descent, m_fonts.descent(item.source->format) + offsetY);
    }
    if (ascent <= 0 && descent <= 0) {
        ascent = m_fonts.ascent(p.markerFormat);
        descent = m_fonts.descent(p.markerFormat);
    }
    line.ascent = ascent;
    line.descent = descent;

    // Justification. Every line of a justified paragraph is stretched to both
    // margins except its last, which is placed rather than stretched — that is
    // what justified text means — unless the alignment is the force-justify
    // one. A line that ends on an explicit break, or on a soft return, is a
    // last line too.
    const bool lastLine = line.lastOfParagraph || !build.consumedBreak.isNull()
        || build.consumedSoftBreak;
    const bool justify = isJustified(p.para.align)
        && (p.para.align == Align::JustifyAll || !lastLine);
    double extraPerSpace = 0;
    if (justify && lastInk >= 0) {
        int gaps = 0;
        for (int i = 0; i < lastInk; ++i)
            if (placed.at(i).source->space)
                ++gaps;
        if (gaps > 0 && available - ink > 0)
            extraPerSpace = (available - ink) / gaps;
    }

    // Where a line that is not being stretched starts. For a justified
    // paragraph that is its last line, and §11.3's Justification drop is which
    // of Left, Centre and Right it gets; for everything else it is the
    // paragraph's own alignment, which `lastLineAlign()` returns unchanged.
    double startX = left;
    if (!justify) {
        const Align placedAs = lastLineAlign(p.para.align);
        if (placedAs == Align::Centre)
            startX = left + (available - ink) / 2.0;
        else if (placedAs == Align::Right)
            startX = left + (available - ink);
    }

    double cursorX = startX;
    for (int i = 0; i < placed.size(); ++i) {
        const Placed &source = placed.at(i);
        Item item;
        item.paragraph = index;
        item.format = source.source->format;
        item.isSpace = source.source->space;
        item.isTab = source.source->tab;
        item.anchoredObject = source.source->anchor;
        item.noteId = source.source->noteId;
        item.text = source.text;
        item.width = source.width;
        if (item.isSpace && i < lastInk)
            item.width += extraPerSpace;
        item.start = source.start;
        item.length = source.length;
        item.x = cursorX;
        cursorX += item.width;
        line.items.append(item);
    }

    // The line's own box stops at its last piece of ink. Trailing spaces are
    // part of the line and can be selected, but they are not part of its
    // width — or a right-aligned line would sit a space short of the margin
    // and a wrapped line would measure wider than the column it fits in.
    line.x = startX;
    double inkRight = startX;
    for (int i = 0; i <= lastInk && i < line.items.size(); ++i)
        inkRight = qMax(inkRight, line.items.at(i).x + line.items.at(i).width);
    line.width = qMax(0.0, inkRight - startX);
    Q_UNUSED(cursorX);

    line.start = placed.isEmpty() ? sourceOffset(index, startUnit, startOffset)
                                  : placed.first().start;
    const int endOffset = unit >= p.units.size() ? m_story.paragraphs.at(index).length()
                                                 : sourceOffset(index, unit, offset);
    line.length = qMax(0, endOffset - line.start);

    if (first && index < m_markers.size() && !m_markers.at(index).isEmpty()) {
        line.marker = m_markers.at(index);
        line.markerFormat = p.markerFormat;
        const ListLevel &level = p.para.list.level(p.para.listLevel);
        line.markerX = column.left() + p.para.indentLeft + level.markerIndent;
    }

    build.valid = true;
    build.line = line;
    build.nextUnit = unit;
    build.nextOffset = offset;
    Q_UNUSED(firstInColumn);
    return build;
}

int Flow::remainingLines(int index, int unit, int offset, const QRectF &column)
{
    const ParagraphPlan &p = plan(index);
    int lines = 0;
    // No obstacles and no height limit: this is a count, not a layout, and it
    // is only used to decide whether a widow would be left behind.
    const QVector<Obstacle> none;
    double y = column.top();
    while (unit < p.units.size() && lines < 10000) {
        const LineBuild build = buildLine(index, unit, offset, column, none, y, false);
        if (!build.valid)
            break;
        ++lines;
        y += p.para.baselineStep(p.naturalHeight, p.dominantSize);
        if (build.nextUnit == unit && build.nextOffset == offset)
            break;
        unit = build.nextUnit;
        offset = build.nextOffset;
    }
    return lines;
}

// ------------------------------------------------- footnotes and endnotes ---

/** How many times a column may be laid again to settle its note strip.
 *
 *  The iteration terminates on its own — the reserve only grows and the mark
 *  set only shrinks — so this is not the termination condition, it is a cap on
 *  a pathological document. Eight is far past anything a real page reaches: a
 *  column with twelve notes in it settles in two passes, because the second
 *  pass is already the answer and the third only confirms it. */
constexpr int kNoteFixpointPasses = 8;

/** @a lines moved to (@a dx, @a dy), items and all — a note's text is laid out
 *  at the origin and then put where the strip is. */
QVector<Line> translatedLines(const QVector<Line> &lines, double dx, double dy)
{
    QVector<Line> out = lines;
    for (Line &line : out) {
        line.x += dx;
        line.top += dy;
        line.baseline += dy;
        line.markerX += dx;
        for (Item &item : line.items)
            item.x += dx;
    }
    return out;
}

Flow::FlowState Flow::save(const FrameResult &frameResult) const
{
    FlowState state;
    state.para = m_para;
    state.unit = m_unit;
    state.offset = m_offset;
    state.pendingSpaceAfter = m_pendingSpaceAfter;
    state.previousStyle = m_previousStyle;
    state.previousValid = m_previousValid;
    state.consecutiveHyphens = m_consecutiveHyphens;
    state.pendingBreak = m_pendingBreak;
    state.breakPage = m_breakPage;
    state.linePage = m_linePage;
    state.anchors = m_anchors.size();
    state.marks = m_marks.size();
    state.counters = m_noteCounters;
    state.lines = frameResult.lines.size();
    state.usedBottom = frameResult.usedBottom;
    return state;
}

void Flow::restore(const FlowState &state, FrameResult &frameResult)
{
    m_para = state.para;
    m_unit = state.unit;
    m_offset = state.offset;
    m_pendingSpaceAfter = state.pendingSpaceAfter;
    m_previousStyle = state.previousStyle;
    m_previousValid = state.previousValid;
    m_consecutiveHyphens = state.consecutiveHyphens;
    m_pendingBreak = state.pendingBreak;
    m_breakPage = state.breakPage;
    m_linePage = state.linePage;
    m_anchors.resize(qMin(state.anchors, m_anchors.size()));
    m_marks.resize(qMin(state.marks, m_marks.size()));
    m_noteCounters = state.counters;
    frameResult.lines.resize(qMin(state.lines, frameResult.lines.size()));
    frameResult.usedBottom = state.usedBottom;
}

QString Flow::noteScopeKeyOf(const Atom &atom) const
{
    return noteScopeKey(atom.noteKind, m_page, m_options.notes);
}

QString Flow::prospectiveNumber(const Atom &atom, int ahead) const
{
    const NoteOptions &notes = m_options.notes;
    const bool endnote = atom.noteKind == NoteKind::Endnote;
    const int from = endnote ? notes.endnoteStart : notes.footnoteStart;
    const int index = m_noteCounters.value(noteScopeKeyOf(atom), 0) + ahead;
    return formatNoteNumber(index + qMax(1, from), endnote ? notes.endnoteFormat
                                                           : notes.footnoteFormat);
}

void Flow::commitLineMarks(const Line &line, const QString &frameId, int page, int column)
{
    if (!m_hasNotes)
        return;
    for (const Item &item : line.items) {
        if (item.noteId.isEmpty())
            continue;
        const Note *note = noteById(item.noteId);
        if (!note)
            continue;
        ++m_noteCounters[noteScopeKey(note->kind, page, m_options.notes)];
        PlacedMark mark;
        mark.noteId = item.noteId;
        mark.kind = note->kind;
        // The number the line was *measured* with, which is the number the
        // reader sees. Taking it off the item rather than deriving it again is
        // what guarantees the two cannot disagree.
        mark.number = item.text;
        mark.frameId = frameId;
        mark.page = page;
        mark.column = column;
        m_marks.append(mark);
    }
}

void Flow::rewindMarks(const QHash<QString, int> &counters, int marks,
                       const FrameResult &frameResult, int fromLine, const QString &frameId,
                       int page, int column)
{
    if (!m_hasNotes)
        return;
    m_noteCounters = counters;
    m_marks.resize(qMin(marks, m_marks.size()));
    for (int i = qMax(0, fromLine); i < frameResult.lines.size(); ++i)
        commitLineMarks(frameResult.lines.at(i), frameId, page, column);
}

QString Flow::placedNumber(const QString &noteId) const
{
    // Backwards: the only notes anybody asks about are the ones in the column
    // being settled, and those are the marks most recently kept. Forwards this
    // would be a thousand comparisons per note on page 100.
    for (int i = m_marks.size() - 1; i >= 0; --i)
        if (m_marks.at(i).noteId == noteId)
            return m_marks.at(i).number;
    return QString();
}

QStringList Flow::marksIn(NoteKind kind, const QString &frameId, int column) const
{
    QStringList ids;
    for (const PlacedMark &mark : m_marks) {
        if (mark.kind != kind || mark.frameId != frameId || mark.column != column)
            continue;
        ids << mark.noteId;
    }
    return ids;
}

const Flow::NoteLayout &Flow::noteLayout(const Note &note, const QString &number, double width)
{
    const QString key = note.id + QLatin1Char('\x1f') + number + QLatin1Char('\x1f')
        + QString::number(width, 'f', 3);
    const auto found = m_noteLayouts.constFind(key);
    if (found != m_noteLayouts.cend())
        return **found;

    // The note's text is a story in miniature, laid out by the same function
    // the body is laid out by. That is the whole of "no second text engine":
    // the note gets the style named for it, the publication's hyphenators, the
    // autofit scale, and real line breaking, and this function knows nothing
    // about any of them.
    Story text;
    text.id = note.id;
    text.baseStyle = note.kind == NoteKind::Endnote ? m_options.notes.endnoteStyle
                                                    : m_options.notes.footnoteStyle;
    text.paragraphs = note.paragraphs;
    if (text.paragraphs.isEmpty())
        text.paragraphs.append(Paragraph());
    if (!number.isEmpty()) {
        // The number goes into the note's first paragraph rather than being
        // drawn beside it, so that the first line is broken and justified
        // around it — a `***` in a symbol sequence is three characters wide and
        // has to push the words along, not print over them.
        Paragraph &first = text.paragraphs[0];
        const QString label = number + QChar(0x2002); // EN SPACE
        first.text.prepend(label);
        Run run;
        run.length = label.size();
        run.format.position = Position::Superscript;
        first.runs.prepend(run);
        first.normalise();
    }

    FrameBox box;
    box.id = QStringLiteral("note");
    // No height limit: how *tall* the note is is the question being asked, and
    // the answer is what the column then has to give up.
    box.rect = QRectF(0, 0, qMax(1.0, width), 1.0e6);

    LayoutOptions options = m_options;
    // A note has no notes of its own. Clearing them is belt and braces — a mark
    // inside a note names a note the note's story has not got, and
    // `buildPlan()` already draws nothing for one — but it also says plainly
    // that this recursion is one level deep and cannot be more.
    options.notes = NoteOptions();
    options.anchoredSizes.clear();

    auto laid = std::make_shared<NoteLayout>();
    const Result flowed = layout(text, {box}, options);
    if (!flowed.frames.isEmpty()) {
        laid->lines = flowed.frames.first().lines;
        laid->height = qMax(0.0, flowed.frames.first().usedBottom);
    }
    return **m_noteLayouts.insert(key, laid);
}

double Flow::noteBlockHeight(const QStringList &noteIds, double width)
{
    if (noteIds.isEmpty())
        return 0;
    const NoteOptions &notes = m_options.notes;
    double height = notes.separatorSpaceAbove;
    if (!qFuzzyIsNull(notes.separatorLength) && notes.separatorThickness > 0)
        height += notes.separatorThickness + notes.separatorSpaceBelow;
    for (int i = 0; i < noteIds.size(); ++i) {
        const Note *note = noteById(noteIds.at(i));
        if (!note)
            continue;
        height += noteLayout(*note, placedNumber(noteIds.at(i)), width).height;
        if (i + 1 < noteIds.size())
            height += notes.noteSpacing;
    }
    return height;
}

void Flow::placeFootnotes(const QStringList &noteIds, const FrameBox &frame, int columnIndex,
                          const QRectF &columnRect, Result &result)
{
    if (noteIds.isEmpty())
        return;
    const NoteOptions &notes = m_options.notes;

    NoteColumn strip;
    strip.frameId = frame.id;
    strip.page = frame.page;
    strip.column = columnIndex;
    strip.columnRect = columnRect;
    strip.reserved = noteBlockHeight(noteIds, columnRect.width());

    // Against the bottom of the column. Where the reserve ended up a shade
    // larger than the notes need, the slack is above the rule — air between
    // the text and the notes, which is what air there belongs to anyway.
    double y = columnRect.bottom() - strip.reserved + notes.separatorSpaceAbove;
    if (!qFuzzyIsNull(notes.separatorLength) && notes.separatorThickness > 0) {
        const double length = notes.separatorLength < 0
            ? columnRect.width()
            : qMin(notes.separatorLength, columnRect.width());
        const double rule = y + notes.separatorThickness / 2.0;
        strip.separator = QLineF(columnRect.left(), rule, columnRect.left() + length, rule);
        strip.separatorThickness = notes.separatorThickness;
        y += notes.separatorThickness + notes.separatorSpaceBelow;
    }

    for (int i = 0; i < noteIds.size(); ++i) {
        const Note *note = noteById(noteIds.at(i));
        if (!note)
            continue;
        const QString number = placedNumber(noteIds.at(i));
        const NoteLayout &laid = noteLayout(*note, number, columnRect.width());
        NotePlacement placement;
        placement.noteId = note->id;
        placement.kind = note->kind;
        placement.number = number;
        placement.frameId = frame.id;
        placement.page = frame.page;
        placement.column = columnIndex;
        placement.lines = translatedLines(laid.lines, columnRect.left(), y);
        result.notes.append(placement);
        y += laid.height;
        if (i + 1 < noteIds.size())
            y += notes.noteSpacing;
    }
    result.noteColumns.append(strip);
}

void Flow::placeEndnotes(const QVector<FrameBox> &frames, Result &result)
{
    QVector<PlacedMark> endnotes;
    for (const PlacedMark &mark : m_marks)
        if (mark.kind == NoteKind::Endnote)
            endnotes.append(mark);
    if (endnotes.isEmpty())
        return;

    // --- the room left after the story -----------------------------------
    // Endnotes go after the end of the document, so the first room they may
    // use is what is left in the column the story ran out in, and then every
    // column after it. A column that footnotes have already taken room from
    // offers what is left over, which is why this reads `result.noteColumns`
    // rather than the frame rectangles alone.
    struct Room
    {
        QString frameId;
        int page = 0;
        int column = 0;
        QRectF rect;
    };
    // Where the story ran out: the last frame holding a line, and the last of
    // its columns to hold one. A column *before* that is full of the story and
    // is not room, however many points are left under its last line — putting
    // an endnote in one would put it in the middle of the document.
    int lastFrame = -1;
    int lastColumn = 0;
    for (int f = 0; f < frames.size(); ++f) {
        const FrameResult *laid = result.frame(frames.at(f).id);
        if (!laid || laid->lines.isEmpty())
            continue;
        lastFrame = f;
        lastColumn = 0;
        for (const Line &line : laid->lines)
            lastColumn = qMax(lastColumn, line.column);
    }
    if (lastFrame < 0)
        return; // no story on any page: there is no "after the story"

    QVector<Room> room;
    for (int f = lastFrame; f < frames.size(); ++f) {
        const FrameBox &frame = frames.at(f);
        const FrameResult *laid = result.frame(frame.id);
        const QVector<QRectF> columns = frame.columnRects();
        for (int c = (f == lastFrame ? lastColumn : 0); c < columns.size(); ++c) {
            QRectF rect = columns.at(c);
            for (const NoteColumn &strip : result.noteColumns)
                if (strip.frameId == frame.id && strip.column == c)
                    rect.setBottom(rect.bottom() - strip.reserved);

            double used = rect.top();
            if (laid) {
                for (const Line &line : laid->lines)
                    if (line.column == c)
                        used = qMax(used, line.top + line.height);
            }
            if (used > rect.top() + kSlack)
                rect.setTop(used + m_options.notes.separatorSpaceAbove);
            if (rect.height() <= kSlack)
                continue;
            room.append({frame.id, frame.page, c, rect});
        }
    }
    if (room.isEmpty())
        return;

    // --- one story of every endnote --------------------------------------
    // Laid out in a single pass so that a note too long for the room left on
    // one page carries on to the next, which is what any other block of text in
    // this engine does and is not worth a second mechanism.
    Story text;
    text.id = QStringLiteral("endnotes");
    text.baseStyle = m_options.notes.endnoteStyle;
    QVector<QPair<int, int>> ranges; // per endnote: first paragraph, count
    for (const PlacedMark &mark : endnotes) {
        const Note *note = noteById(mark.noteId);
        if (!note)
            continue;
        QVector<Paragraph> paragraphs = note->paragraphs;
        if (paragraphs.isEmpty())
            paragraphs.append(Paragraph());
        Paragraph &first = paragraphs[0];
        const QString label = mark.number + QChar(0x2002);
        first.text.prepend(label);
        Run run;
        run.length = label.size();
        run.format.position = Position::Superscript;
        first.runs.prepend(run);
        first.normalise();
        ranges.append({text.paragraphs.size(), paragraphs.size()});
        text.paragraphs += paragraphs;
    }
    if (text.paragraphs.isEmpty())
        return;

    QVector<FrameBox> boxes;
    for (const Room &one : room) {
        FrameBox box;
        // One synthetic single-column frame per column of room, so that the
        // flow's own column and frame handling does the carrying-on. The id is
        // the index into `room`, which is how the lines find their way back to
        // the page they are on.
        box.id = QString::number(boxes.size());
        box.rect = one.rect;
        box.page = one.page;
        boxes.append(box);
    }

    LayoutOptions options = m_options;
    options.notes = NoteOptions();
    options.anchoredSizes.clear();
    const Result flowed = layout(text, boxes, options);

    // --- back to placements ----------------------------------------------
    // One placement per note per column it occupies: a note continued on the
    // next page is two placements with one number, because the painter draws a
    // page at a time and has to be able to ask what is on this one.
    for (int r = 0; r < ranges.size() && r < endnotes.size(); ++r) {
        const int firstParagraph = ranges.at(r).first;
        const int lastParagraph = firstParagraph + ranges.at(r).second - 1;
        for (int b = 0; b < flowed.frames.size() && b < room.size(); ++b) {
            const FrameResult &frame = flowed.frames.at(b);
            QVector<Line> mine;
            for (const Line &line : frame.lines)
                if (line.paragraph >= firstParagraph && line.paragraph <= lastParagraph)
                    mine.append(line);
            if (mine.isEmpty())
                continue;
            NotePlacement placement;
            placement.noteId = endnotes.at(r).noteId;
            placement.kind = NoteKind::Endnote;
            placement.number = endnotes.at(r).number;
            placement.frameId = room.at(b).frameId;
            placement.page = room.at(b).page;
            placement.column = room.at(b).column;
            placement.lines = mine;
            result.notes.append(placement);
        }
    }

    // The rule above the collected endnotes, in the first column they use.
    const NoteOptions &notes = m_options.notes;
    if (qFuzzyIsNull(notes.separatorLength) || notes.separatorThickness <= 0)
        return;
    for (int b = 0; b < flowed.frames.size() && b < room.size(); ++b) {
        if (flowed.frames.at(b).lines.isEmpty())
            continue;
        const Room &one = room.at(b);
        NoteColumn strip;
        strip.frameId = one.frameId;
        strip.page = one.page;
        strip.column = one.column;
        strip.columnRect = one.rect;
        strip.reserved = 0; // endnotes take what is left, they do not reserve
        const double length = notes.separatorLength < 0
            ? one.rect.width()
            : qMin(notes.separatorLength, one.rect.width());
        const double rule = one.rect.top() - notes.separatorSpaceBelow;
        strip.separator = QLineF(one.rect.left(), rule, one.rect.left() + length, rule);
        strip.separatorThickness = notes.separatorThickness;
        result.noteColumns.append(strip);
        break;
    }
}

/** One column of the flow, from wherever the story has got to.
 *
 *  Lifted out of `run()` whole when footnotes arrived, because a column with
 *  notes in it has to be laid **again** with a shorter bottom: the height of a
 *  column depends on which notes landed in it, and which notes landed in it
 *  depends on where the column broke. Nothing else about it changed. */
void Flow::layoutColumn(const FrameBox &frame, int columnIndex, const QRectF &column,
                        FrameResult &frameResult)
{
    m_consecutiveHyphens = 0;
    double y = column.top();
    int linesInColumn = 0;
    bool columnFirst = true;

    while (m_para < m_story.paragraphCount()) {
        const ParagraphPlan &p = plan(m_para);
        const Paragraph &paragraph = m_story.paragraphs.at(m_para);
        const bool paragraphStart = m_unit == 0 && m_offset == 0;

        // --- §11.3's page break before ---------------------
        // The paragraph property, which is not the U+001D the Insert menu
        // writes into the story. It asks for the same thing the character asks
        // for, so it is raised as the same pending break and `run()` below
        // satisfies it the same way — by skipping past every remaining frame on
        // this page. A paragraph carrying both breaks once.
        //
        // Nothing to do when this page has no line on it yet: the paragraph
        // already starts the page. That is also what makes this terminate —
        // after the break the paragraph is tried again at the top of the next
        // page, where the test is false and it lays (JAN-969).
        if (paragraphStart && p.para.pageBreakBefore && m_linePage == frame.page) {
            m_pendingBreak = pageBreak();
            m_breakPage = frame.page;
            break; // this column, and this frame, are finished
        }

        // --- the gap above the paragraph -------------------
        double gap = 0;
        if (paragraphStart) {
            if (!columnFirst && m_previousValid) {
                gap = p.para.combineSpacing
                    ? m_pendingSpaceAfter + p.para.spaceBefore
                    : qMax(m_pendingSpaceAfter, p.para.spaceBefore);
                // X9's first spacing option: two paragraphs of the
                // same style sit tight against one another.
                if (p.para.suppressSpaceSameStyle && m_previousStyle == paragraph.style)
                    gap = 0;
            } else if (columnFirst && p.para.spaceBeforeAtFrameStart) {
                // X9's second: "space before" is normally dropped
                // at the top of a frame or column, and this is
                // the option to stop dropping it.
                gap = p.para.spaceBefore;
            }
        }

        // Marks, so that a keep can put the paragraph back and
        // start it in the next column instead.
        const int paragraphFirstLine = frameResult.lines.size();
        const double yAtParagraph = y;
        const int unitAtParagraph = m_unit;
        const int offsetAtParagraph = m_offset;
        const int paragraphIndex = m_para;
        const bool paragraphStartedColumn = columnFirst;
        // The note counters as they stood before this paragraph. A keep or a
        // widow can put lines back, and a mark that is put back has not been
        // numbered: the number belongs to where the mark is kept, not to where
        // it was tried.
        const QHash<QString, int> countersAtParagraph = m_noteCounters;
        const int marksAtParagraph = m_marks.size();

        if (paragraphStart)
            y += gap;

        // --- the paragraph's lines --------------------------
        bool columnFull = false;
        bool brokeExplicitly = false;
        int linesThisParagraph = 0;
        const bool empty = p.units.isEmpty();
        bool done = false;

        while (!done) {
            if (frame.columnLineLimit > 0 && linesInColumn >= frame.columnLineLimit) {
                columnFull = true;
                break;
            }

            Flow::LineBuild build;
            if (empty) {
                // An empty paragraph is one empty line: the caret
                // has to have somewhere to sit in it.
                build.valid = true;
                build.line.paragraph = m_para;
                build.line.firstOfParagraph = true;
                build.line.lastOfParagraph = true;
                build.line.ascent = m_fonts.ascent(p.markerFormat);
                build.line.descent = m_fonts.descent(p.markerFormat);
                build.line.x = column.left() + p.para.indentLeft;
                build.line.width = 0;
                build.nextUnit = 0;
                build.nextOffset = 0;
            } else {
                build = buildLine(m_para, m_unit, m_offset, column, frame.obstacles, y,
                                  linesInColumn == 0);
            }
            if (!build.valid) {
                if (empty)
                    break;
                // The band is blocked by an obstacle: step down
                // past it rather than giving up on the column.
                const double step = p.para.baselineStep(p.naturalHeight, p.dominantSize);
                if (y + step >= column.bottom()) {
                    columnFull = true;
                    break;
                }
                y += step;
                continue;
            }

            Line line = build.line;
            double baseline = y + line.ascent;
            if (p.para.lockToBaseline && m_options.baselineSpacing > 0) {
                // Lock to baseline: the baseline goes to the next
                // grid line at or below where it naturally fell,
                // which is what keeps facing columns in register.
                const double spacing = m_options.baselineSpacing;
                const double grid = m_options.baselineStart;
                const double steps = std::ceil((baseline - grid) / spacing - 1e-9);
                baseline = grid + qMax(0.0, steps) * spacing;
                line.lockedToBaseline = true;
            }
            line.baseline = baseline;
            line.top = baseline - line.ascent;
            line.height = line.ascent + line.descent;
            line.column = columnIndex;

            if (baseline + line.descent > column.bottom() + kSlack) {
                columnFull = true;
                break;
            }

            // Place it. A line holding nothing but a column, frame
            // or page break is dropped: that break moves the text
            // on, it does not take a line of its own. A line
            // holding nothing but a soft return is a blank line
            // and stays, which is the difference between the two.
            const bool breakOnly =
                line.items.isEmpty() && !build.consumedBreak.isNull();
            if (!breakOnly) {
                for (Item &item : line.items) {
                    if (item.anchoredObject.isEmpty())
                        continue;
                    AnchorPlacement placement;
                    placement.objectId = item.anchoredObject;
                    placement.frameId = frame.id;
                    placement.page = frame.page;
                    placement.baseline = QPointF(item.x, baseline);
                    placement.lineRect =
                        QRectF(line.x, line.top, line.width, line.height);
                    m_anchors.append(placement);
                }
                frameResult.lines.append(line);
                commitLineMarks(line, frame.id, frame.page, columnIndex);
                frameResult.usedBottom =
                    qMax(frameResult.usedBottom, baseline + line.descent);
                ++linesInColumn;
                ++linesThisParagraph;
                columnFirst = false;
                m_linePage = frame.page;
                m_consecutiveHyphens = line.hyphenated ? m_consecutiveHyphens + 1 : 0;
                y = line.top + p.para.baselineStep(p.naturalHeight, p.dominantSize);
            }

            if (!build.consumedBreak.isNull() && !empty) {
                m_pendingBreak = build.consumedBreak;
                m_breakPage = frame.page;
                columnFull = true;
                brokeExplicitly = true;
                m_unit = build.nextUnit;
                m_offset = build.nextOffset;
                if (m_unit >= p.units.size()) {
                    m_unit = 0;
                    m_offset = 0;
                    m_previousValid = true;
                    m_previousStyle = paragraph.style;
                    m_pendingSpaceAfter = p.para.spaceAfter;
                    ++m_para;
                }
                break;
            }

            if (empty) {
                done = true;
                break;
            }
            if (build.nextUnit == m_unit && build.nextOffset == m_offset) {
                // A line that consumed nothing. The blank line
                // after a paragraph's closing soft return is one
                // on purpose, and it has been placed above; any
                // other would be a bug, and the publication
                // should not hang on it either way.
                done = true;
                break;
            }
            m_unit = build.nextUnit;
            m_offset = build.nextOffset;

            // The text is used up — unless it ended on a soft
            // return, which asks for one more, blank, line.
            if (m_unit >= p.units.size() && !build.consumedSoftBreak) {
                done = true;
                break;
            }
        }

        if (done) {
            // The paragraph finished. Keep-with-next is checked
            // when the next one cannot start here.
            m_unit = 0;
            m_offset = 0;
            m_previousValid = true;
            m_previousStyle = paragraph.style;
            m_pendingSpaceAfter = p.para.spaceAfter;
            ++m_para;

            const bool more = m_para < m_story.paragraphCount();
            if (more && p.para.keepWithNext && !paragraphStartedColumn) {
                const ParagraphPlan &next = plan(m_para);
                const double needed =
                    next.para.baselineStep(next.naturalHeight, next.dominantSize);
                if (y + needed > column.bottom() + kSlack) {
                    // Put this paragraph back and let it start the
                    // next column with the one it belongs to.
                    frameResult.lines.resize(paragraphFirstLine);
                    rewindMarks(countersAtParagraph, marksAtParagraph, frameResult,
                                paragraphFirstLine, frame.id, frame.page, columnIndex);
                    y = yAtParagraph;
                    m_para = paragraphIndex;
                    m_unit = unitAtParagraph;
                    m_offset = offsetAtParagraph;
                    linesInColumn -= linesThisParagraph;
                    frameResult.usedBottom = frame.rect.top();
                    for (const Line &kept : frameResult.lines)
                        frameResult.usedBottom =
                            qMax(frameResult.usedBottom, kept.baseline + kept.descent);
                    break; // the column is finished
                }
            }
            continue;
        }

        if (columnFull && !brokeExplicitly) {
            // The column filled part way through a paragraph.
            // Orphans, widows and keep-together decide whether
            // what we placed may stay. An author's own break is
            // not a shortage of room and none of that applies.
            const bool startedHere = paragraphFirstLine == 0 && paragraphStartedColumn;
            if (!startedHere && linesThisParagraph > 0) {
                bool rollBackAll = p.para.keepTogether
                    || linesThisParagraph < p.para.orphanLines;
                if (!rollBackAll && p.para.widowLines > 1) {
                    const int left = remainingLines(m_para, m_unit, m_offset, column);
                    if (left > 0 && left < p.para.widowLines) {
                        const int move = p.para.widowLines - left;
                        if (linesThisParagraph - move < p.para.orphanLines) {
                            rollBackAll = true;
                        } else {
                            // Push the last few lines over, so the
                            // next column gets a run of lines
                            // rather than one stray.
                            const int keep = linesThisParagraph - move;
                            const Line &boundary =
                                frameResult.lines.at(paragraphFirstLine + keep);
                            m_unit = 0;
                            m_offset = 0;
                            // Re-walk the paragraph to the line we
                            // are keeping up to, so the position
                            // is exact rather than estimated.
                            int unit = unitAtParagraph;
                            int offset = offsetAtParagraph;
                            double walkY = yAtParagraph;
                            for (int i = 0; i < keep; ++i) {
                                const LineBuild step =
                                    buildLine(m_para, unit, offset, column,
                                              frame.obstacles, walkY, false);
                                if (!step.valid)
                                    break;
                                walkY = step.line.top
                                    + p.para.baselineStep(p.naturalHeight,
                                                          p.dominantSize);
                                unit = step.nextUnit;
                                offset = step.nextOffset;
                            }
                            m_unit = unit;
                            m_offset = offset;
                            frameResult.lines.resize(paragraphFirstLine + keep);
                            rewindMarks(countersAtParagraph, marksAtParagraph, frameResult,
                                        paragraphFirstLine, frame.id, frame.page, columnIndex);
                            linesInColumn -= move;
                            Q_UNUSED(boundary);
                        }
                    }
                }
                if (rollBackAll) {
                    frameResult.lines.resize(paragraphFirstLine);
                    rewindMarks(countersAtParagraph, marksAtParagraph, frameResult,
                                paragraphFirstLine, frame.id, frame.page, columnIndex);
                    m_para = paragraphIndex;
                    m_unit = unitAtParagraph;
                    m_offset = offsetAtParagraph;
                    linesInColumn -= linesThisParagraph;
                }
                frameResult.usedBottom = frame.rect.top();
                for (const Line &kept : frameResult.lines)
                    frameResult.usedBottom =
                        qMax(frameResult.usedBottom, kept.baseline + kept.descent);
            }
            break; // next column
        }

        break;
    }
}

Result Flow::run(const QVector<FrameBox> &frames)
{
    Result result;
    numberLists();

    for (const FrameBox &frame : frames) {
        FrameResult frameResult;
        frameResult.frameId = frame.id;
        frameResult.page = frame.page;
        frameResult.from = caretHere();
        frameResult.usedBottom = frame.rect.top();

        // An explicit break the previous frame ran into. A frame break is
        // satisfied by arriving here; a page break is only satisfied by a
        // frame on a different page, so a chain of frames on one page is
        // skipped past.
        bool skipFrame = false;
        if (m_pendingBreak == frameBreak()) {
            m_pendingBreak = QChar();
        } else if (m_pendingBreak == pageBreak()) {
            if (frame.page == m_breakPage)
                skipFrame = true;
            else
                m_pendingBreak = QChar();
        }

        if (!skipFrame) {
            const QVector<QRectF> columns = frame.columnRects();
            for (int columnIndex = 0; columnIndex < columns.size(); ++columnIndex) {
                if (!m_pendingBreak.isNull()) {
                    if (m_pendingBreak == columnBreak())
                        m_pendingBreak = QChar(); // this new column satisfies it
                    else
                        break; // a frame or page break: leave this frame
                }
                const QRectF full = columns.at(columnIndex);
                m_page = frame.page;

                if (!m_hasNotes) {
                    layoutColumn(frame, columnIndex, full, frameResult);
                    continue;
                }

                // --- the fixpoint ------------------------------------
                // Lay the column, see which reference marks broke into it,
                // reserve room for their notes at its foot, lay it again.
                // It terminates because the reserve only ever grows and a
                // taller reserve can only take lines *off* the column, so
                // the set of marks shrinks monotonically and is bounded by
                // the number of notes in the story.
                //
                // The reserve is accepted as soon as the notes fit inside
                // it. It can end a hair larger than they need — the pass
                // that found three marks reserved for three and the next
                // found only two — and the strip is then drawn against the
                // bottom of the column, so the slack falls above the rule
                // where a reader reads it as air rather than as a gap.
                const FlowState before = save(frameResult);
                // One line of text has to survive, or a note taller than the
                // page would reserve the whole column, place no mark, need
                // no reserve, and oscillate. Here the note is clipped and the
                // text keeps its line, which is the error a reader can see
                // and recover from.
                const double cap = qMax(0.0, full.height() - 1.0);
                double reserve = 0;
                QStringList marks;
                for (int pass = 0; pass < kNoteFixpointPasses; ++pass) {
                    restore(before, frameResult);
                    QRectF text = full;
                    text.setBottom(full.bottom() - reserve);
                    layoutColumn(frame, columnIndex, text, frameResult);
                    marks = marksIn(NoteKind::Footnote, frame.id, columnIndex);
                    const double needed = noteBlockHeight(marks, full.width());
                    if (needed <= reserve + kSlack)
                        break;
                    const double grown = qMin(needed, cap);
                    if (grown <= reserve + kSlack)
                        break; // capped: the notes are clipped, the text stays
                    reserve = grown;
                }
                placeFootnotes(marks, frame, columnIndex, full, result);
            }
        }

        frameResult.to = caretHere();
        result.frames.append(frameResult);
        result.lineCount += frameResult.lines.size();
    }

    if (m_hasNotes)
        placeEndnotes(frames, result);
    result.anchors = m_anchors;
    result.overflow = caretHere();
    // A paragraph is only counted as finished when its last line is placed,
    // so "we did not reach the end of the list" is exactly the overflow
    // condition — including the case of one empty paragraph left over, which
    // still needs a frame to put its caret in.
    result.overflows = m_para < m_story.paragraphCount();
    return result;
}

/** §9.11 control 6, applied to the finished flow: push each column's lines
 *  down into the room they did not use.
 *
 *  Per column rather than per frame, because a two-column frame set to Centre
 *  centres each column in its own right — centring the pair would leave the
 *  short column hanging off the long one. The anchored objects on a moved line
 *  move with it; they are matched by object id, which is unique.
 *
 *  Where a column holds lines locked to the baseline grid the grid wins and
 *  the alignment gives way, as it does in `X5`: the shift is rounded *down* to
 *  a whole number of grid steps, so a locked line lands on another grid slot
 *  rather than between two. Centre and Bottom move the column by one such
 *  whole-step amount; Justify shares whole steps out between the lines and
 *  leaves the remainder at the foot. A column with less than one step of slack
 *  therefore does not move at all — giving up the alignment is the cheaper
 *  error, because a line off its slot is visible against every other column on
 *  the spread while a column sitting a few points high is not.
 *
 *  "Locked" is per line and not merely "the publication has a grid": the
 *  default page setup carries a baseline spacing, so keying off the spacing
 *  alone would quantise ordinary unlocked text and stop Centre from actually
 *  centring it. A column with no locked line in it is still shifted by the
 *  exact real amount, which is also what a publication with no grid at all
 *  (`baselineSpacing == 0`) gets. */
void alignVertically(Result &result, const QVector<FrameBox> &boxes,
                     const LayoutOptions &options)
{
    for (const FrameBox &box : boxes) {
        if (box.verticalAlign == VerticalAlign::Top)
            continue;
        FrameResult *frame = nullptr;
        for (FrameResult &candidate : result.frames)
            if (candidate.frameId == box.id)
                frame = &candidate;
        if (!frame || frame->lines.isEmpty())
            continue;

        const QVector<QRectF> columns = box.columnRects();
        for (int index = 0; index < columns.size(); ++index) {
            QVector<Line *> lines;
            double bottom = 0;
            bool locked = false;
            for (Line &line : frame->lines) {
                if (line.column != index)
                    continue;
                bottom = lines.isEmpty() ? line.top + line.height
                                         : qMax(bottom, line.top + line.height);
                locked = locked || line.lockedToBaseline;
                lines.append(&line);
            }
            if (lines.isEmpty())
                continue;
            // The column's bottom is the text's bottom, which is not the
            // frame's when a footnote strip has taken room off it: centring
            // against the full column would push the last lines into the notes.
            double floor = columns.at(index).bottom();
            for (const NoteColumn &strip : result.noteColumns)
                if (strip.frameId == box.id && strip.column == index)
                    floor -= strip.reserved;
            const double room = floor - bottom;
            if (room <= kSlack)
                continue;

            // The unit the shift has to be a multiple of, or zero where the
            // column is free to move by any amount.
            const double step = locked ? options.baselineSpacing : 0.0;
            const auto wholeSteps = [step](double amount) {
                if (step <= 0)
                    return amount;
                return std::floor(amount / step + 1e-9) * step;
            };

            for (int i = 0; i < lines.size(); ++i) {
                double shift = 0;
                switch (box.verticalAlign) {
                case VerticalAlign::Centre:
                    shift = wholeSteps(room / 2.0);
                    break;
                case VerticalAlign::Bottom:
                    shift = wholeSteps(room);
                    break;
                case VerticalAlign::Justify:
                    // Shared out between the lines: the first stays put and
                    // the last lands on the column's bottom edge. One line on
                    // its own has no gap to grow into. Taking whole steps of
                    // each line's share in turn is what leaves the remainder
                    // at the foot, and keeps the shifts in order.
                    if (lines.size() > 1)
                        shift = wholeSteps(room * i / double(lines.size() - 1));
                    break;
                case VerticalAlign::Top:
                    break;
                }
                if (qFuzzyIsNull(shift))
                    continue;
                Line *line = lines.at(i);
                line->top += shift;
                line->baseline += shift;
                for (const Item &item : line->items) {
                    if (item.anchoredObject.isEmpty())
                        continue;
                    for (AnchorPlacement &anchor : result.anchors) {
                        if (anchor.frameId != box.id
                            || anchor.objectId != item.anchoredObject)
                            continue;
                        anchor.baseline.ry() += shift;
                        anchor.lineRect.translate(0, shift);
                    }
                }
                frame->usedBottom = qMax(frame->usedBottom, line->top + line->height);
            }
        }
    }
}

} // namespace

Result layout(const Story &story, const QVector<FrameBox> &frames, const LayoutOptions &options)
{
    QVector<FrameBox> boxes = frames;

    // Column balancing. The frame the story ends in is the only one where the
    // columns can be uneven, so it is the only one that needs evening out: a
    // first pass says how many lines it holds, and a second caps each column
    // at its fair share.
    bool balance = false;
    for (const FrameBox &box : boxes)
        if (box.balanceColumns && box.columns > 1)
            balance = true;
    if (!balance) {
        Flow flow(story, options);
        Result result = flow.run(boxes);
        alignVertically(result, boxes, options);
        return result;
    }

    Flow first(story, options);
    const Result trial = first.run(boxes);
    for (FrameBox &box : boxes) {
        if (!box.balanceColumns || box.columns < 2)
            continue;
        const FrameResult *frame = trial.frame(box.id);
        if (!frame)
            continue;
        // Only the frame the text ran out in: a full frame's columns are
        // already even, and capping them would push text out of it.
        const bool endsHere = !trial.overflows && frame->to == story.end();
        if (!endsHere || frame->lines.isEmpty())
            continue;
        box.columnLineLimit = (frame->lines.size() + box.columns - 1) / box.columns;
    }
    Flow second(story, options);
    Result result = second.run(boxes);
    alignVertically(result, boxes, options);
    return result;
}

double fitScale(const Story &story, const QVector<FrameBox> &frames,
                const LayoutOptions &options, Autofit mode)
{
    if (mode != Autofit::Autofit && mode != Autofit::ShrinkOnOverflow)
        return 1.0;

    const auto fits = [&](double scale) {
        LayoutOptions attempt = options;
        attempt.scale = scale;
        return !layout(story, frames, attempt).overflows;
    };

    if (fits(1.0)) {
        if (mode == Autofit::ShrinkOnOverflow)
            return 1.0;
        // Autofit grows as well as shrinks. Find a scale that is too big,
        // then bisect down to the largest one that is not.
        double low = 1.0;
        double high = 1.0;
        for (int i = 0; i < 8 && fits(high * 1.5); ++i) {
            low = high * 1.5;
            high = low;
        }
        if (qFuzzyCompare(low, 1.0))
            high = 1.5;
        else
            high = low * 1.5;
        for (int i = 0; i < 16; ++i) {
            const double middle = (low + high) / 2.0;
            if (fits(middle))
                low = middle;
            else
                high = middle;
        }
        return std::floor(low * 1000.0) / 1000.0;
    }

    // Too much text: bisect between a floor that is certainly small enough
    // and 1.0. Twenty-five per cent is the floor PagePlus stops at too — past
    // that the result is unreadable and the honest answer is "it does not
    // fit".
    double low = 0.25;
    double high = 1.0;
    if (!fits(low))
        return low;
    for (int i = 0; i < 16; ++i) {
        const double middle = (low + high) / 2.0;
        if (fits(middle))
            low = middle;
        else
            high = middle;
    }
    return std::floor(low * 1000.0) / 1000.0;
}

double fitPointScale(const Story &story, const QVector<FrameBox> &frames,
                     const LayoutOptions &options, bool allowGrow, bool allowShrink)
{
    LayoutOptions plain = options;
    plain.scale = 1.0;
    const bool overflows = layout(story, frames, plain).overflows;
    if (overflows && !allowShrink)
        return 1.0;
    if (!overflows && !allowGrow)
        return 1.0;
    return fitScale(story, frames, options, Autofit::Autofit);
}

// ---------------------------------------------------------------- geometry ---

namespace {

/** The measurer the caret and the selection use. The same cache as the flow,
 *  but kept separately because these are called from a mouse event rather
 *  than from a layout pass and must not keep a whole layout's worth of fonts
 *  alive. */
FontCache &geometryFonts()
{
    static FontCache cache;
    return cache;
}

/** The width of @a item's first @a characters characters. A space item may
 *  have been stretched by justification, and then its own characters are
 *  wider than the font says, so it is divided up instead of measured. */
double prefixWidth(const Item &item, int characters)
{
    const int count = qBound(0, characters, item.text.size());
    if (count == 0)
        return 0;
    if (count >= item.text.size())
        return item.width;
    if (item.isSpace || item.isTab)
        return item.width * double(count) / double(qMax(1, item.text.size()));
    return qMin(item.width, geometryFonts().width(item.format, item.text.left(count)));
}

/** The x position of @a offset inside @a line, or the line's end. */
double xForOffset(const Line &line, int offset)
{
    for (const Item &item : line.items) {
        if (offset <= item.start)
            return item.x;
        if (offset < item.start + item.length)
            return item.x + prefixWidth(item, offset - item.start);
    }
    if (line.items.isEmpty())
        return line.x;
    const Item &last = line.items.last();
    return last.x + last.width;
}

int offsetForX(const Line &line, double x)
{
    if (line.items.isEmpty())
        return line.start;
    if (x <= line.items.first().x)
        return line.items.first().start;
    for (const Item &item : line.items) {
        if (x >= item.x + item.width)
            continue;
        // The character whose own box the point falls in, taking the nearer
        // of its two edges — which is what puts the caret before the letter
        // you clicked the left half of.
        const int count = item.text.isEmpty() ? item.length : item.text.size();
        if (count <= 0)
            return item.start;
        for (int i = 0; i < count; ++i) {
            const double from = item.x + prefixWidth(item, i);
            const double to = item.x + prefixWidth(item, i + 1);
            if (x < to) {
                const int step = qMax(1, item.length / qMax(1, count));
                return item.start + qMin(item.length, (x - from < to - x ? i : i + 1) * step);
            }
        }
        return item.start + item.length;
    }
    const Item &last = line.items.last();
    return last.start + last.length;
}

} // namespace

Caret caretAt(const Result &result, const QString &frameId, const QPointF &point)
{
    const FrameResult *frame = result.frame(frameId);
    if (!frame || frame->lines.isEmpty())
        return frame ? frame->from : Caret{0, 0};

    const Line *best = &frame->lines.first();
    double bestDistance = -1;
    for (const Line &line : frame->lines) {
        const double distance = point.y() < line.top
            ? line.top - point.y()
            : (point.y() > line.top + line.height ? point.y() - line.top - line.height : 0.0);
        if (bestDistance < 0 || distance < bestDistance) {
            bestDistance = distance;
            best = &line;
        }
        if (distance == 0 && point.x() <= line.x + line.width)
            break;
    }
    return {best->paragraph, offsetForX(*best, point.x())};
}

Caret nearestCaret(const Result &result, const QPointF &point, QString *frameId)
{
    Caret best{0, 0};
    double bestDistance = -1;
    for (const FrameResult &frame : result.frames) {
        for (const Line &line : frame.lines) {
            const QRectF box(line.x, line.top, qMax(1.0, line.width), qMax(1.0, line.height));
            const double dx = point.x() < box.left() ? box.left() - point.x()
                                                     : qMax(0.0, point.x() - box.right());
            const double dy = point.y() < box.top() ? box.top() - point.y()
                                                    : qMax(0.0, point.y() - box.bottom());
            const double distance = dx * dx + dy * dy;
            if (bestDistance < 0 || distance < bestDistance) {
                bestDistance = distance;
                best = {line.paragraph, offsetForX(line, point.x())};
                if (frameId)
                    *frameId = frame.frameId;
            }
        }
    }
    return best;
}

const Line *lineFor(const Result &result, const Caret &caret, QString *frameId)
{
    const Line *best = nullptr;
    for (const FrameResult &frame : result.frames) {
        for (const Line &line : frame.lines) {
            if (line.paragraph != caret.paragraph)
                continue;
            if (caret.offset < line.start)
                continue;
            if (caret.offset > line.start + line.length)
                continue;
            best = &line;
            if (frameId)
                *frameId = frame.frameId;
            // The caret at a line's very end also belongs to the next line's
            // start; the earlier line wins, which is where a person who just
            // typed the last character expects to see it.
            if (caret.offset < line.start + line.length)
                return best;
        }
    }
    return best;
}

QRectF caretRect(const Result &result, const Caret &caret, QString *frameId)
{
    const Line *line = lineFor(result, caret, frameId);
    if (!line)
        return {};
    const double x = xForOffset(*line, caret.offset);
    return QRectF(x, line->top, 1.0, qMax(1.0, line->height));
}

QVector<QRectF> selectionRects(const Result &result, const Range &range, const QString &frameId)
{
    QVector<QRectF> rects;
    if (range.isEmpty())
        return rects;
    for (const FrameResult &frame : result.frames) {
        if (!frameId.isEmpty() && frame.frameId != frameId)
            continue;
        for (const Line &line : frame.lines) {
            const Caret lineStart{line.paragraph, line.start};
            const Caret lineEnd{line.paragraph, line.start + line.length};
            if (lineEnd < range.from || range.to < lineStart)
                continue;
            const int from = qMax(line.start, range.from.paragraph == line.paragraph
                                                  ? range.from.offset
                                                  : line.start);
            const int to = qMin(line.start + line.length,
                                range.to.paragraph == line.paragraph ? range.to.offset
                                                                     : line.start + line.length);
            if (to <= from && !(range.from < lineStart && lineEnd < range.to))
                continue;
            const double left = xForOffset(line, from);
            const double right = xForOffset(line, qMax(from, to));
            rects.append(QRectF(left, line.top, qMax(1.0, right - left), qMax(1.0, line.height)));
        }
    }
    return rects;
}

Caret caretLineStep(const Result &result, const Caret &caret, int delta, double *goal)
{
    const QVector<const Line *> lines = result.allLines();
    if (lines.isEmpty())
        return caret;
    int at = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const Line *line = lines.at(i);
        if (line->paragraph == caret.paragraph && caret.offset >= line->start
            && caret.offset <= line->start + line->length) {
            at = i;
            if (caret.offset < line->start + line->length)
                break;
        }
    }
    if (at < 0)
        return caret;
    // How far along its own line the caret is, not where it is on the page.
    // The next line up or down may be in another frame, another column or
    // another page, and "keep the horizontal position" means keep it within
    // the line — not keep the page coordinate, which would walk the caret off
    // the end of a frame that happens to sit further left.
    const Line *from = lines.at(at);
    double along = xForOffset(*from, caret.offset) - from->x;
    if (goal && *goal >= 0)
        along = *goal;
    else if (goal)
        *goal = along;
    const int target = qBound(0, at + delta, lines.size() - 1);
    if (target == at)
        return caret;
    const Line *line = lines.at(target);
    return {line->paragraph, offsetForX(*line, line->x + along)};
}

Counts count(const Story &story, const Result *result)
{
    Counts counts;
    counts.paragraphs = story.paragraphCount();
    for (const Paragraph &paragraph : story.paragraphs) {
        counts.characters += paragraph.length();
        for (const QChar c : paragraph.text)
            if (!c.isSpace())
                ++counts.charactersNoSpaces;

        QTextBoundaryFinder finder(QTextBoundaryFinder::Word, paragraph.text);
        int start = 0;
        while (finder.toNextBoundary() >= 0) {
            const int end = finder.position();
            if (end <= start)
                break;
            const QString word = paragraph.text.mid(start, end - start);
            if (std::any_of(word.cbegin(), word.cend(), [](QChar c) { return c.isLetterOrNumber(); }))
                ++counts.words;
            start = end;
        }
    }
    if (result)
        counts.lines = result->lineCount;
    return counts;
}

} // namespace Text

#pragma once

#include "OpenType.h"

#include "../colour/Colour.h"

#include <QColor>
#include <QFont>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include <optional>

// Character and paragraph properties (parity E, "Text properties" and
// "Paragraph properties"), and the resolved forms the layout engine reads.
//
// Every property here is **optional**. That is the whole design: a style sheet
// is a chain of partial formats — the paragraph style, the character style it
// is based on, the local override a person typed over the top — and "unset"
// has to be a value the model can hold or inheritance cannot work. A bold flag
// that is `false` because nobody touched it is indistinguishable from one a
// person switched off, and "update style from selection" then has nothing to
// go on.
//
// `CharFormat` and `ParaFormat` are those partial forms. `ResolvedChar` and
// `ResolvedPara` are what falls out of the bottom of the chain with every
// field filled in, and they are the only thing TextLayout and Render look at.
namespace Text {

/** Format ▸ Case (UI spec §3's Format menu). A case change is a property of
 *  the text, not a destructive edit of it, so the characters a person typed
 *  survive switching it back. */
enum class TextCase {
    AsTyped,
    Sentence,
    Lower,
    Upper,
    Title,
    Toggle,
    SmallCaps,
};

/** Superscript and subscript as a property rather than as a baseline shift and
 *  a size change applied by hand, because that is what a style has to be able
 *  to carry. */
enum class Position {
    Normal,
    Superscript,
    Subscript,
};

enum class UnderlineStyle {
    None,
    Single,
    Double,
    Thick,
    Dotted,
    Dashed,
    Wavy,
};

/** How a paragraph's lines are set across the column.
 *
 *  Four of the six justify, and differ only in what becomes of the **last**
 *  line — which is what §11.3's Justification drop chooses between: "Last Line
 *  Left, Centre, Right, Justified". That treatment lives here, on the field the
 *  alignment already travels in, rather than on a `justification` field of its
 *  own. Two fields could disagree about a paragraph PagePlus describes with
 *  one, and then the file, the layout and the EPUB export would each have to
 *  decide which of the two won. */
enum class Align {
    Left,
    Centre,
    Right,
    /** Justified, with the last line left ragged — what justified text means
     *  unless one of the two below says otherwise. */
    Justify,
    /** Justified, with the last line centred. */
    JustifyLastCentre,
    /** Justified, with the last line pushed out to the right margin. */
    JustifyLastRight,
    /** Justify every line including the last — PagePlus's "force justify". */
    JustifyAll,
};

/** How the distance between baselines is arrived at (`X5` p. 155). */
enum class LineSpacing {
    /** A multiple of the font's natural line height — 1.0 is single. */
    Multiple,
    /** Exactly this many points, whatever the font asks for. */
    Exact,
    /** This many points, or the font's own height if that is larger. */
    AtLeast,
    /** A percentage of the point size. */
    Proportional,
};

/** A list paragraph's marker (parity E, "Bulleted and numbered lists"). */
enum class ListKind {
    None,
    Bullet,
    Number,
};

enum class NumberFormat {
    Arabic,     //!< 1. 2. 3.
    RomanUpper, //!< I. II. III.
    RomanLower, //!< i. ii. iii.
    AlphaUpper, //!< A. B. C.
    AlphaLower, //!< a. b. c.
};

enum class TabKind {
    Left,
    Centre,
    Right,
    Decimal,
};

struct TabStop
{
    double position = 0; // points from the left indent
    TabKind kind = TabKind::Left;
    /** The character drawn repeatedly up to the stop — a dot leader. Null for
     *  none. */
    QChar leader;

    bool operator==(const TabStop &o) const;
    bool operator!=(const TabStop &o) const { return !(*this == o); }
};

/** One level of a multi-level list scheme. A scheme is a list format with a
 *  level for each depth; level 0 is the outermost. */
struct ListLevel
{
    ListKind kind = ListKind::Bullet;
    /** The bullet character, for ListKind::Bullet. */
    QString bullet = QString(QChar(0x2022)); // •
    NumberFormat format = NumberFormat::Arabic;
    int startAt = 1;
    /** Printed before and after the number — "(" and ")" give (1), (2). */
    QString prefix;
    QString suffix = QStringLiteral(".");
    /** Include the enclosing levels' numbers: 1.2.3 rather than 3. */
    bool includeParentNumbers = false;
    /** Where the marker is drawn and where the text starts, both points from
     *  the paragraph's left indent. */
    double markerIndent = 0;
    double textIndent = 18;

    bool operator==(const ListLevel &o) const;
    bool operator!=(const ListLevel &o) const { return !(*this == o); }

    QJsonObject toJson() const;
    static ListLevel fromJson(const QJsonObject &o);
};

/** A named list scheme, which is what makes "list formats in text styles" a
 *  real thing rather than a per-paragraph setting. An unnamed format with one
 *  level is the simple case the Bulleted List toggle makes. */
struct ListFormat
{
    QString name;
    QVector<ListLevel> levels;

    /** The level at @a depth, clamping past the end so a list that is indented
     *  deeper than its scheme defines still has a marker. */
    const ListLevel &level(int depth) const;
    bool isEmpty() const { return levels.isEmpty(); }

    bool operator==(const ListFormat &o) const;
    bool operator!=(const ListFormat &o) const { return !(*this == o); }

    /** The default bulleted and numbered schemes the two toggles apply, three
     *  levels deep. */
    static ListFormat bullets();
    static ListFormat numbers();

    QJsonObject toJson() const;
    static ListFormat fromJson(const QJsonObject &o);
};

// ---------------------------------------------------------------- character ---

/** Character properties, every one optional. */
struct CharFormat
{
    std::optional<QString> family;
    std::optional<double> size;         // points
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<bool> underline;
    std::optional<UnderlineStyle> underlineStyle;
    std::optional<bool> strikethrough;
    /** The text's own colour, in whatever space it was authored in — an
     *  Ink::Colour and not a QColor, because text is as much of a print
     *  publication as a shape is and a headline set in a spot ink has to
     *  separate onto that ink's plate (parity H, "Characters in text objects
     *  can have a background fill, line, and text colour"). */
    std::optional<Ink::Colour> colour;
    /** The highlight behind the text — the Character panel's second swatch. */
    std::optional<Ink::Colour> highlight;
    /** The letters' own outline: its colour and its width in points
     *  (JAN-1106, Text Properties' "Outline"). No colour, or no width, is no
     *  outline, which is the common case. */
    std::optional<Ink::Colour> outline;
    std::optional<double> outlineWidth;
    /** Tracking: thousandths of an em added between every character. */
    std::optional<double> tracking;
    /** Manual kerning for this run, thousandths of an em. Independent of
     *  `gposKerning`, which is whether the font's own pair table is used. */
    std::optional<double> kerning;
    /** X9's GPOS kerning (`X9` p. 10): use the font's OpenType pair table. */
    std::optional<bool> gposKerning;
    /** The OpenType features this run asks the font for, as four-character
     *  tags — Format ▸ OpenType Features, §9.12's control 27 and the
     *  Character panel's OpenType tree. Unset means the font's own defaults;
     *  set means *exactly* this list, so a run that has had Ligatures turned
     *  off carries a list without `liga` in it rather than nothing at all.
     *  See Text::applyFeatures(). */
    std::optional<QStringList> features;
    std::optional<double> baselineShift; // points, positive is up
    /** Horizontal and vertical scale, as a percentage. */
    std::optional<double> horizontalScale;
    std::optional<double> verticalScale;
    std::optional<TextCase> textCase;
    std::optional<Position> position;
    /** The dictionary this run is spelled and hyphenated against — "en_GB".
     *  Per run, which is what makes X9's cross-language checking possible. */
    std::optional<QString> language;
    /** §11.3's No Break: the line breaker may not break *inside* this run — not
     *  at a space, not at a hyphen or slash, not at a hyphenation point — so the
     *  run moves to the next line whole rather than splitting (JAN-972). A
     *  property and not U+00A0, for the reason `ParaFormat::pageBreakBefore` is
     *  one: it travels in a text style and survives the text around it being
     *  edited. What a run too long for any line does is `TextLayout`'s to say,
     *  and it says it in `buildLine`. */
    std::optional<bool> noBreak;
    /** The named character style applied to this run, if any. The run's own
     *  fields win over it; it wins over the paragraph. */
    std::optional<QString> charStyle;
    /** The id of the object anchored at this run's object-replacement
     *  character. Never set by a style, only by anchoring an object. */
    std::optional<QString> anchoredObject;
    /** An index entry mark on this run — `Main` or `Main:Sub` (`X5` p. 165,
     *  and parity F's index generation). A mark rather than a property: it
     *  changes nothing about how the text is drawn, and `Content::buildIndex`
     *  is the only thing that reads it. It lives on a run because an index
     *  entry is about a word rather than about a position, which is what lets
     *  "Cats" be found again when the text around it is edited. */
    std::optional<QString> indexEntry;
    /** The note this run's reference mark belongs to, by `Text::Note::id`
     *  (§14.43). Set on the single `Text::noteMark()` character and nowhere
     *  else, and never by a style.
     *
     *  A mark on a run for the same reason `indexEntry` is one: it is a
     *  position in the text that survives the text around it being edited.
     *  Unlike `indexEntry` it *is* drawn — the layout pass substitutes the
     *  number it derives for the mark character — but the number is not stored
     *  here, because under per-page numbering it is a property of where the
     *  mark landed rather than of the run. */
    std::optional<QString> noteId;

    bool isEmpty() const;
    /** Fields set in @a over replace ours; ours survive where @a over says
     *  nothing. */
    CharFormat mergedWith(const CharFormat &over) const;
    /** Drop every field @a other sets to the same value — what "this run only
     *  differs from the style in these two ways" means. */
    CharFormat withoutMatching(const struct ResolvedChar &base) const;
    /** Fields the two disagree on are cleared: the common formatting of a
     *  mixed selection, which is what the Character panel shows. */
    static CharFormat common(const CharFormat &a, const CharFormat &b);

    bool operator==(const CharFormat &o) const;
    bool operator!=(const CharFormat &o) const { return !(*this == o); }

    QJsonObject toJson() const;
    static CharFormat fromJson(const QJsonObject &o);
};

/** Character properties with nothing left unset. */
struct ResolvedChar
{
    QString family = QStringLiteral("Noto Sans");
    double size = 12.0;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    UnderlineStyle underlineStyle = UnderlineStyle::Single;
    bool strikethrough = false;
    Ink::Colour colour = Ink::Colour::defaultInk();
    /** No colour means no highlight, which is the common case. */
    Ink::Colour highlight;
    /** No colour or no width means no outline round the letters. */
    Ink::Colour outline;
    double outlineWidth = 0;
    bool hasOutline() const { return outline.isSet() && outlineWidth > 0; }
    double tracking = 0;
    double kerning = 0;
    bool gposKerning = true;
    /** The OpenType feature tags in force. `Text::defaultFeatures()` for text
     *  nobody has changed — the features a font applies unasked. */
    QStringList features = defaultFeatures();
    double baselineShift = 0;
    double horizontalScale = 100;
    double verticalScale = 100;
    TextCase textCase = TextCase::AsTyped;
    Position position = Position::Normal;
    QString language = QStringLiteral("en_GB");
    bool noBreak = false;
    QString anchoredObject;
    /** The note this character is the reference mark for, or empty. */
    QString noteId;

    /** The font this resolves to at @a scale device units per point.
     *  Superscript and subscript are folded in, so the caller does not have to
     *  know they shrink the face. */
    QFont font(double scale = 1.0) const;
    /** The point size after superscript/subscript shrinking. */
    double effectiveSize() const;
    /** The baseline offset in points, positive **down** in page coordinates:
     *  `baselineShift` inverted, plus the super/subscript rise or drop. */
    double baselineOffset() const;
    /** @a text with the case property applied — what is actually drawn. */
    QString applyCase(const QString &text) const;

    void apply(const CharFormat &format);
    bool operator==(const ResolvedChar &o) const;
    bool operator!=(const ResolvedChar &o) const { return !(*this == o); }
};

// ---------------------------------------------------------------- paragraph ---

struct ParaFormat
{
    std::optional<Align> align;
    std::optional<double> indentLeft;
    std::optional<double> indentRight;
    /** Added to the left indent on the first line. Negative is a hanging
     *  indent. */
    std::optional<double> indentFirst;
    std::optional<double> spaceBefore;
    std::optional<double> spaceAfter;
    std::optional<LineSpacing> lineSpacingMode;
    std::optional<double> lineSpacing;
    /** Keep this paragraph with the one after it, and keep all of its own
     *  lines together (`X5` p. 158). */
    std::optional<bool> keepWithNext;
    std::optional<bool> keepTogether;
    /** The fewest lines that may be left behind at the bottom of a frame, and
     *  the fewest that may be carried over to the top of the next. */
    std::optional<int> orphanLines;
    std::optional<int> widowLines;
    /** Start this paragraph on a new page (§11.3, `X5` p. 158).
     *
     *  Not the same thing as `Text::pageBreak()`, the U+001D the Insert menu
     *  puts in the story: that character sits *between* two paragraphs and
     *  moves when the text around it is edited, this belongs to the paragraph
     *  and so survives into a text style, which is what the specification asks
     *  for. The two cannot contradict one another — each asks for a break and
     *  neither can forbid one — so the layout honours whichever it meets first
     *  and a paragraph carrying both still breaks once (JAN-969). */
    std::optional<bool> pageBreakBefore;
    std::optional<bool> hyphenate;
    std::optional<int> hyphenMinWord;
    std::optional<int> hyphenMinPrefix;
    std::optional<int> hyphenMinSuffix;
    /** How much raggedness a break has to save, in points, before it is worth
     *  taking. A word that would leave a gap at the right margin *smaller*
     *  than this is set whole and moved down — the line is already tight
     *  enough that a hyphen buys nothing — and one that would leave a bigger
     *  gap is broken. So this is the knob that trades raggedness against
     *  hyphen frequency, and 0, the default, allows every break the
     *  dictionary offers. */
    std::optional<double> hyphenZone;
    /** The most consecutive lines that may end in a hyphen. 0 is no limit. */
    std::optional<int> hyphenMaxConsecutive;
    std::optional<bool> lockToBaseline;

    // --- X9's spacing options (`X9` p. 10) --------------------------------
    /** Drop the space between two adjacent paragraphs of the same style. */
    std::optional<bool> suppressSpaceSameStyle;
    /** Keep "space before" at the top of a frame or column. PagePlus's own
     *  default is to suppress it; X9 added the option to stop suppressing. */
    std::optional<bool> spaceBeforeAtFrameStart;
    /** Between two paragraphs, use the sum of the first's "space after" and
     *  the second's "space before" rather than the larger of the two. */
    std::optional<bool> combineSpacing;

    std::optional<ListFormat> list;
    std::optional<int> listLevel;
    std::optional<QVector<TabStop>> tabs;
    /** The default distance between tab stops past the last explicit one. */
    std::optional<double> defaultTabWidth;

    bool isEmpty() const;
    ParaFormat mergedWith(const ParaFormat &over) const;
    static ParaFormat common(const ParaFormat &a, const ParaFormat &b);

    bool operator==(const ParaFormat &o) const;
    bool operator!=(const ParaFormat &o) const { return !(*this == o); }

    QJsonObject toJson() const;
    static ParaFormat fromJson(const QJsonObject &o);
};

struct ResolvedPara
{
    Align align = Align::Left;
    double indentLeft = 0;
    double indentRight = 0;
    double indentFirst = 0;
    double spaceBefore = 0;
    double spaceAfter = 0;
    LineSpacing lineSpacingMode = LineSpacing::Multiple;
    double lineSpacing = 1.0;
    bool keepWithNext = false;
    bool keepTogether = false;
    int orphanLines = 2;
    int widowLines = 2;
    bool pageBreakBefore = false;
    bool hyphenate = false;
    int hyphenMinWord = 5;
    int hyphenMinPrefix = 2;
    int hyphenMinSuffix = 3;
    double hyphenZone = 0;
    int hyphenMaxConsecutive = 0;
    bool lockToBaseline = false;
    bool suppressSpaceSameStyle = false;
    bool spaceBeforeAtFrameStart = false;
    bool combineSpacing = false;
    ListFormat list;
    int listLevel = 0;
    QVector<TabStop> tabs;
    double defaultTabWidth = 36;

    /** The distance from this line's baseline to the next.
     *
     *  @a naturalHeight is the tallest run's own line height in points and
     *  @a pointSize its size. They are passed in rather than measured here so
     *  that nothing in this file needs a font database — the layout engine has
     *  the metrics already and a unit test of the arithmetic needs no screen. */
    double baselineStep(double naturalHeight, double pointSize) const;

    void apply(const ParaFormat &format);
    bool operator==(const ResolvedPara &o) const;
    bool operator!=(const ResolvedPara &o) const { return !(*this == o); }
};

// ------------------------------------------------------------------ tokens ---
// The strings the file format and the specification use. Each `…FromToken`
// falls back to the default rather than failing, because a file written by a
// later version naming a property value we do not have should still open.

QString caseToken(TextCase value);
TextCase caseFromToken(const QString &token);
QString positionToken(Position value);
Position positionFromToken(const QString &token);
QString underlineToken(UnderlineStyle value);
UnderlineStyle underlineFromToken(const QString &token);
QString alignToken(Align value);
Align alignFromToken(const QString &token);
/** The Qt alignment flag @a value paints as. */
Qt::Alignment alignToQt(Align value);
Align alignFromQt(Qt::Alignment flags);

/** True for the four alignments that justify, whatever each does with the last
 *  line. This is the question nearly every caller of `Align` actually has — a
 *  Justify button shows checked, the Format menu ticks its item, and a line
 *  that is not the paragraph's last is stretched, for all four alike. Written
 *  once because spelling it out per site is how `JustifyAll` came to be left
 *  out of three of them (JAN-825). */
bool isJustified(Align value);

/** Where the last line of a justified paragraph sits — `Left`, `Centre` or
 *  `Right`.
 *
 *  `JustifyAll` answers `Left`: its last line is stretched to both margins and
 *  so is never placed by this, and a caller asking the question has already
 *  decided not to justify the line. An alignment that is not justified answers
 *  itself, so a caller need not test first. */
Align lastLineAlign(Align value);
QString lineSpacingToken(LineSpacing value);
LineSpacing lineSpacingFromToken(const QString &token);
QString listKindToken(ListKind value);
ListKind listKindFromToken(const QString &token);
QString numberFormatToken(NumberFormat value);
NumberFormat numberFormatFromToken(const QString &token);
QString tabKindToken(TabKind value);
TabKind tabKindFromToken(const QString &token);

/** @a number written in @a format, markers and all: "iv.", "(3)", "C.". */
QString formatListNumber(int number, const ListLevel &level, const QVector<int> &parents);

} // namespace Text

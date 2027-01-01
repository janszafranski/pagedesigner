#pragma once

#include "Notes.h"
#include "TextFormat.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// The story: the text itself, held apart from the frames that show it.
//
// This separation is the point of the whole phase, and the reason it is here
// and not inside PageObject. In PagePlus a story is a continuous piece of
// writing; a text frame is a window onto part of one, and a chain of linked
// frames is several windows onto the same story (`X5` ch. 5, "Flowing text
// through frames"). Delete a frame in the middle of a chain and the words do
// not go anywhere — they reflow into the frames that are left. Put the
// words in the frame and that behaviour is unimplementable without a rewrite,
// which is why the issue says not to retrofit it.
//
// So: `Story` owns the paragraphs and the ordered list of frame ids that show
// them. A text frame object owns a `storyId` and nothing else about the text.
// The frame chain lives on the story because it is a property of the story's
// flow, not of any one frame — and because then "unlink this frame" is one
// edit in one place rather than two pointers to keep consistent.
namespace Text {

/** A run of characters sharing local character formatting. Runs tile the
 *  paragraph's text exactly; `normalise()` is what keeps that true. */
struct Run
{
    int length = 0;
    CharFormat format;

    QJsonObject toJson() const;
    static Run fromJson(const QJsonObject &o);
};

/** The character an anchored or inline object occupies in the text. U+FFFC,
 *  OBJECT REPLACEMENT CHARACTER, which is what Unicode is for. The run
 *  covering it carries `CharFormat::anchoredObject`. */
QChar objectReplacement();
/** The character a footnote or endnote reference mark occupies in the text.
 *  U+FFF9, INTERLINEAR ANNOTATION ANCHOR — which is what it is: the place an
 *  annotation is anchored to. The run covering it carries
 *  `CharFormat::noteId`, and the layout pass draws the derived number in its
 *  place rather than the character itself, exactly as it draws a list marker
 *  nobody typed. */
QChar noteMark();
/** U+00AD SOFT HYPHEN — an optional hyphen the user inserted by hand, which
 *  the layout engine may break at and otherwise does not draw. */
QChar softHyphen();
/** The three explicit breaks the Insert menu offers. They are characters in
 *  the text rather than paragraph properties, because that is what they are:
 *  a position, not a setting. */
QChar columnBreak(); //!< U+000B
QChar frameBreak();  //!< U+001C
QChar pageBreak();   //!< U+001D
bool isBreak(QChar c);
/** U+2028 LINE SEPARATOR: the soft return Shift+Return inserts — a line break
 *  that is *not* a paragraph break.
 *
 *  Deliberately not one of `isBreak()`'s three. Those move the text on to the
 *  next column, frame or page and are acted on by the frame loop; this one
 *  only ends the line, and the paragraph it is in carries on around it. That
 *  is the whole distinction a multi-line address in one paragraph depends on:
 *  the spacing above and below, and the first-line indent, belong to the
 *  paragraph and are not spent again on the line after a soft return. */
QChar lineBreak();

struct Paragraph
{
    /** The characters, with no trailing newline: a paragraph break is the gap
     *  between two entries in Story::paragraphs, not a character. */
    QString text;
    QVector<Run> runs;
    /** Local paragraph formatting, over the top of `style`. */
    ParaFormat format;
    /** The named paragraph style, or empty for the story's base style. */
    QString style;

    int length() const { return text.size(); }
    /** The local character formatting at @a offset — the run that covers it,
     *  or the one before the caret at the end of the paragraph. */
    CharFormat formatAt(int offset) const;
    /** Make the runs tile `text` exactly, merging adjacent runs that say the
     *  same thing and dropping empty ones. Every mutation ends with this. */
    void normalise();
    /** One run covering everything, taking the formatting at offset 0. */
    void flatten();

    QJsonObject toJson() const;
    static Paragraph fromJson(const QJsonObject &o);
};

/** A position in a story: which paragraph, and how many characters into it. */
struct Caret
{
    int paragraph = 0;
    int offset = 0;

    bool operator==(const Caret &o) const
    {
        return paragraph == o.paragraph && offset == o.offset;
    }
    bool operator!=(const Caret &o) const { return !(*this == o); }
    bool operator<(const Caret &o) const
    {
        return paragraph != o.paragraph ? paragraph < o.paragraph : offset < o.offset;
    }
    bool operator<=(const Caret &o) const { return *this < o || *this == o; }
};

/** A range of a story, normalised so that `from <= to`. */
struct Range
{
    Caret from;
    Caret to;

    Range() = default;
    Range(const Caret &a, const Caret &b) : from(qMin(a, b)), to(qMax(a, b)) {}
    bool isEmpty() const { return from == to; }
};

/** What happens when a story has more text than its frames can hold
 *  (`X5` p. 171, and the Text menu's Autofit Options). */
enum class Autofit {
    /** Nothing: the overflow indicator lights and the text is clipped. */
    None,
    /** Shrink the text, down to a floor, until it fits. */
    ShrinkOnOverflow,
    /** Shrink *or* grow the text to fill the frames exactly. */
    Autofit,
    /** X9's auto-flowing frames: make frames and pages as the text grows, and
     *  take them away again as it shrinks. */
    AutoFrame,
};

QString autofitToken(Autofit value);
Autofit autofitFromToken(const QString &token);

class Story
{
public:
    Story() = default;

    QString id;
    /** The frames that show this story, in flow order. The first is where the
     *  text starts; text that will not fit goes to the next. */
    QStringList frames;
    QVector<Paragraph> paragraphs;
    Autofit autofit = Autofit::None;
    /** The scale the last Autofit or Shrink-on-overflow settled on, as a
     *  percentage. Stored because it is a result the file has to carry: a
     *  reopened publication must look identical without re-deriving it, which
     *  is half of "no reflow drift on reopen". */
    double fitScale = 100.0;
    /** The story's base paragraph style — the one every paragraph that names
     *  no style of its own inherits. */
    QString baseStyle = QStringLiteral("Normal");
    /** The footnotes and endnotes this story's text refers to, in no
     *  particular order: the order that matters is the order of the reference
     *  marks, which `noteIdsInFlowOrder()` reads out of the text itself. */
    QVector<Note> notes;

    bool isEmpty() const;
    int paragraphCount() const { return paragraphs.size(); }
    /** The whole story as plain text, paragraphs joined with newlines — what
     *  Find and Replace, the word count and Edit Story work on. */
    QString plainText() const;
    /** Characters, counting one paragraph break per gap. */
    int length() const;

    /** The last position in the story. */
    Caret end() const;
    Caret begin() const { return {0, 0}; }
    /** @a caret clamped to a position that exists. */
    Caret clamp(const Caret &caret) const;
    /** Offset into `plainText()` of @a caret, and back. The two are inverses,
     *  which is what lets Find and Replace work on the flat string and apply
     *  its result to the structure. */
    int toOffset(const Caret &caret) const;
    Caret fromOffset(int offset) const;

    // --- editing ----------------------------------------------------------
    /** Insert @a text at @a at, honouring newlines as paragraph breaks, and
     *  return where the caret ends up. @a format, when given, is the local
     *  formatting the new characters take; otherwise they take the formatting
     *  at the insertion point. */
    Caret insert(const Caret &at, const QString &text, const CharFormat *format = nullptr);
    /** Split the paragraph at @a at into two, the second keeping the first's
     *  paragraph formatting and style. */
    Caret splitParagraph(const Caret &at);
    /** Remove @a range and return where the caret ends up. */
    Caret remove(const Range &range);
    /** The text of @a range, paragraph breaks and all. */
    QString textOf(const Range &range) const;
    /** Replace @a range with @a text as one operation, set like the range's
     *  first character. */
    Caret replace(const Range &range, const QString &text);

    /** Set every field @a format sets on the characters in @a range, leaving
     *  the fields it says nothing about alone. An empty range sets nothing —
     *  the caller holds a "formatting for the next character typed" itself,
     *  because this class has no caret. */
    void applyCharFormat(const Range &range, const CharFormat &format);
    /** Clear local character formatting *and the character style* over
     *  @a range, back to what the paragraph style says — Format ▸ Clear
     *  Formatting. Anchors, note marks and index entries survive. */
    void clearCharFormat(const Range &range);
    /** Set every field @a format sets on each paragraph @a range touches. */
    void applyParaFormat(const Range &range, const ParaFormat &format);
    void setParagraphStyle(const Range &range, const QString &style);
    /** The common local character formatting over @a range: the fields every
     *  character agrees on, the rest unset. What the Character panel shows. */
    CharFormat charFormatOf(const Range &range) const;
    ParaFormat paraFormatOf(const Range &range) const;
    /** The paragraph style over @a range, or empty when it is mixed. */
    QString styleOf(const Range &range) const;

    /** The paragraph indices @a range touches, always at least one. */
    QVector<int> paragraphsIn(const Range &range) const;

    // --- anchored objects --------------------------------------------------
    /** Put an object-replacement character at @a at, anchored to @a objectId.
     *  Returns the caret after it. */
    Caret anchorObject(const Caret &at, const QString &objectId);
    /** Take @a objectId's anchor character out again. True when there was one. */
    bool removeAnchor(const QString &objectId);
    /** Every object anchored into this story, in reading order. */
    QStringList anchoredObjects() const;
    /** Where @a objectId is anchored, or an invalid caret (paragraph -1). */
    Caret anchorOf(const QString &objectId) const;

    // --- footnotes and endnotes -------------------------------------------
    /** Put @a note's reference mark at @a at and the note itself in the story.
     *  Gives the note an id if it has none. Returns the caret after the mark.
     *
     *  The mark's run is set superscript, which is what a reference mark is;
     *  it is ordinary local formatting and the user may change it. */
    Caret insertNote(const Caret &at, Note note);
    /** Take @a noteId and its reference mark out. True when there was one. */
    bool removeNote(const QString &noteId);
    const Note *note(const QString &noteId) const;
    /** Replace @a note, matched by id. True when it was there. */
    bool setNote(const Note &note);
    /** Where @a noteId's mark is, or an invalid caret (paragraph -1). */
    Caret noteMarkOf(const QString &noteId) const;
    /** The note ids whose marks appear in the text, in reading order — the
     *  order the numbering pass counts in. A note with no mark left in the
     *  text is not in this list, and nor is a mark naming a note the story has
     *  not got. */
    QStringList noteIdsInFlowOrder() const;
    /** An id no note in this story holds. */
    QString nextNoteId() const;
    /** Notes whose marks the text no longer holds — what a deletion leaves
     *  behind. Taking them out is `pruneNotes()`. */
    int pruneNotes();

    // --- the frame chain ---------------------------------------------------
    int frameCount() const { return frames.size(); }
    int indexOfFrame(const QString &frameId) const { return frames.indexOf(frameId); }
    /** Put @a frameId at the end of the chain, or at @a position. */
    void addFrame(const QString &frameId, int position = -1);
    /** Take @a frameId out of the chain. The text it held reflows into the
     *  frames that remain — which needs no work here, because the text was
     *  never in the frame. */
    void removeFrame(const QString &frameId);
    void moveFrame(const QString &frameId, int to);

    /** A story holding @a text as one paragraph per line. */
    static Story fromPlainText(const QString &id, const QString &text);

    QJsonObject toJson() const;
    static Story fromJson(const QJsonObject &o);

private:
    /** Insert @a text, which holds no newline, into one paragraph. */
    void insertInParagraph(int index, int offset, const QString &text, const CharFormat &format);
    void ensureParagraph();
};

} // namespace Text

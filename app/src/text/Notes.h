#pragma once

#include <QJsonObject>
#include <QHash>
#include <QString>
#include <QVector>

// Footnotes and endnotes (UI spec §14.43, parity E).
//
// The register puts this above everything else — Affinity Publisher "has still
// failed to produce a solution for footnotes/endnotes and cannot match the
// convenience of PagePlus's WritePlus", and one forum user has run 1,000+ real
// footnotes through a single project. So the model is built for that number
// rather than for a demonstration.
//
// **A note carries no number.** It carries an identity, a kind, and its own
// paragraphs; the number is *derived* by a pass over the flow once it is known
// which page each reference mark landed on. That is not fastidiousness: the
// number of a note under per-page numbering is a function of the layout result
// and not of the document, so a model that stored it would be storing a
// conclusion it cannot keep true. Deriving it is also what makes per-chapter
// restart — which waits on the book facility — one more `NoteScope` value and
// one more case in `noteScopeKey()`, rather than a schema change.
namespace Text {

struct Paragraph;

/** Where a note's text is set. The two differ in where the text goes and in
 *  nothing else: both carry a reference mark in the story, both are numbered
 *  by the same pass, both are styled by a named paragraph style. */
enum class NoteKind {
    /** At the foot of the column the reference mark landed in. */
    Footnote,
    /** Collected after the end of the story. */
    Endnote,
};

QString noteKindToken(NoteKind kind);
NoteKind noteKindFromToken(const QString &token);

/** What the numbering restarts at (`X5` p. 165's footnote options).
 *
 *  `PerChapter` is deliberately present and deliberately not reachable: the
 *  book facility is a separate card, and when it lands the only change here is
 *  that `noteScopeKey()` learns to answer for it. Leaving the value out would
 *  make adding it a file-format change. */
enum class NoteScope {
    /** One sequence for the whole story. */
    Continuous,
    /** Restarts on every page. */
    PerPage,
    /** Restarts at each publication section (§14.29). */
    PerSection,
    /** Restarts at each book chapter. Reserved for the book facility. */
    PerChapter,
};

QString noteScopeToken(NoteScope scope);
NoteScope noteScopeFromToken(const QString &token);

/** How the derived index is written. A *format*, applied to a number the
 *  numbering pass has already worked out — exactly as a list scheme formats a
 *  list marker, and for the same reason: the symbol sequence is not a
 *  different way of counting, it is a different way of writing the count. */
enum class NoteFormat {
    Decimal,     //!< 1, 2, 3
    LowerRoman,  //!< i, ii, iii
    UpperRoman,  //!< I, II, III
    LowerAlpha,  //!< a, b, c
    UpperAlpha,  //!< A, B, C
    /** `*`, `†`, `‡`, `§`, `¶`, then doubled: `**`, `††`, … — the traditional
     *  sequence, and what a page with two or three notes on it reads best as. */
    Symbols,
};

QString noteFormatToken(NoteFormat format);
NoteFormat noteFormatFromToken(const QString &token);

/** @a index (1-based) written in @a format. */
QString formatNoteNumber(int index, NoteFormat format);

/** One note: an identity, a kind, and its text.
 *
 *  The text is paragraphs rather than a string because a note is a piece of
 *  writing and gets the same styles, the same hyphenation and the same line
 *  breaking as the body — `Text::layout()` is handed the note's paragraphs as
 *  a story in miniature and does the rest. There is no second text engine, and
 *  there is no note-text renderer. */
struct Note
{
    /** Unique within the story. The run carrying the reference mark names it
     *  in `CharFormat::noteId`. */
    QString id;
    NoteKind kind = NoteKind::Footnote;
    /** The note's own text. Never empty in practice — an empty note still gets
     *  one empty paragraph so the dialog has something to show. */
    QVector<Paragraph> paragraphs;

    QJsonObject toJson() const;
    static Note fromJson(const QJsonObject &o);
};

/** How notes are numbered and set, for a whole publication.
 *
 *  Carried in `LayoutOptions` rather than read out of the publication, because
 *  `Text::layout()` is a pure function of what it is handed and these are
 *  inputs to it like the baseline grid is. */
struct NoteOptions
{
    NoteScope footnoteScope = NoteScope::Continuous;
    NoteFormat footnoteFormat = NoteFormat::Decimal;
    /** The number the first note of each scope takes. */
    int footnoteStart = 1;
    NoteScope endnoteScope = NoteScope::Continuous;
    NoteFormat endnoteFormat = NoteFormat::Decimal;
    int endnoteStart = 1;

    /** The paragraph style the note's own text is set in. A named style, so
     *  that "the note area's font and size are stylable" is the machinery that
     *  already exists rather than six more fields here. */
    QString footnoteStyle = QStringLiteral("Footnote Text");
    QString endnoteStyle = QStringLiteral("Endnote Text");

    /** The rule drawn between the text and the notes below it. A length of 0
     *  means none; a negative length means the full column width. */
    double separatorLength = 72.0;
    double separatorThickness = 0.5;
    /** Air above the rule, and between the rule and the first note. */
    double separatorSpaceAbove = 7.0;
    double separatorSpaceBelow = 4.0;
    /** Air between one note and the next. */
    double noteSpacing = 2.0;

    /** Which section each page belongs to, by the page index its section
     *  starts at — `Publication::sectionStartOfPage()`. Only `PerSection`
     *  reads it, and a page with no entry is in section 0. */
    QHash<int, int> sectionOfPage;

    bool operator==(const NoteOptions &o) const;
    bool operator!=(const NoteOptions &o) const { return !(*this == o); }

    QJsonObject toJson() const;
    static NoteOptions fromJson(const QJsonObject &o);
};

/** The key the numbering pass groups by: notes sharing a key are one sequence,
 *  numbered in flow order.
 *
 *  This one function is the whole extension point. Per-page answers with the
 *  page the *mark* landed on, which is why numbering cannot be a pre-pass over
 *  the model; per-section answers with the section that page is in;
 *  per-chapter will answer with the book member, and that is the only line the
 *  book facility has to add. */
QString noteScopeKey(NoteKind kind, int page, const NoteOptions &options);

} // namespace Text

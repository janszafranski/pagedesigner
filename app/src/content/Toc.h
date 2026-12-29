#pragma once

#include "../text/Story.h"
#include "../text/TextStyles.h"

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Tables of contents and indexes (`X5` pp. 164–166; UI spec §3's Insert ▸
// Table of Contents… and Index…).
//
// Both are **generated text in an ordinary text frame**. `X5` p. 165: "When
// the table of contents is created, PagePlus formats it using built-in text
// styles … 'Contents-Title' and 'Contents-1st' through 'Contents-6th'. You can
// easily change the look of your table of contents by changing the style
// definitions." That is the design, and it is a good one: the generated
// paragraphs carry style names and no formatting of their own, so changing how
// a contents list looks is editing a style rather than regenerating anything.
//
// The two halves are split on purpose. **Collecting** the entries needs the
// whole publication — the stories, the styles each paragraph is in, the page
// each frame is on — and so lives in `Doc::Publication` (`doc/Content.cpp`).
// **Building the story** out of the entries is a pure function of the entries
// and the settings, and lives here where a test can state exactly what it
// produces.
//
// An index entry is a mark on a run of text, carried by
// `Text::CharFormat::indexEntry` as `Main` or `Main:Sub`. `X5` p. 166 says
// those marks are "invisible on the PagePlus screen and can only be added or
// edited in WritePlus" — ours are editable from the Story Editor and from the
// Index dialog's own list, which is the same idea without the restriction.
namespace Content {

/** The style names a generated contents list uses. Named here rather than
 *  hard-coded at each use so that the dialog, the generator and the style
 *  sheet's defaults cannot disagree. */
QString contentsTitleStyle();
/** Level 1…6. */
QString contentsStyle(int level);
QString indexTitleStyle();
/** A main entry's style, and a sub-entry's. */
QString indexEntryStyle(int level);
/** The styles a publication needs for these two to look like anything, added
 *  to @a sheet when they are not already in it. Returns how many were added. */
int addGeneratedStyles(Text::StyleSheet &sheet);

/** The heading level a paragraph style stands for, 1…6, or 0 for a style that
 *  is not a heading: "Title" and "Heading" are 1, "Heading 3" is 3, and
 *  "Subtitle" and "Subheading" are 2. What a tagged PDF's H1…H6 and the
 *  accessibility checks' "body text" are read from (JAN-1087). */
int headingLevel(const QString &styleName);

/** §14's Table of Contents dialog: which styles are headings at which level,
 *  and what the list looks like. */
struct TocSettings
{
    /** Paragraph style name → level, 1…6. A style not in the map is not a
     *  heading. `X5` p. 165: "you will check boxes to include text of a given
     *  style as a heading at a particular level (1 through 6)." */
    QHash<QString, int> levels;
    QString title = QStringLiteral("Contents");
    bool includeTitle = true;
    /** Print the page number each entry is on. */
    bool pageNumbers = true;
    /** A dot leader between the text and the number. */
    bool leaders = true;
    /** Make each number a link to its page (`X5` p. 165's optional
     *  hyperlinking). Stored here; the link itself is `P8`'s PDF export. */
    bool hyperlinks = false;
    /** Indent each level by this many points per level. */
    double indentPerLevel = 12.0;

    /** The default mapping for a publication whose styles are the built-in
     *  ones: Heading 1 → 1, Heading 2 → 2, and so on. */
    static TocSettings forStyles(const Text::StyleSheet &sheet);

    QJsonObject toJson() const;
    static TocSettings fromJson(const QJsonObject &o);
};

/** One line of a contents list, as collected from the publication. */
struct TocEntry
{
    QString text;
    int level = 1;
    /** The page it is on, counted the way the publication numbers its pages —
     *  so a roman-numbered front section reads `iv` and not `4`. */
    QString pageNumber;
    /** Where it came from, so an entry can be clicked through to. */
    QString storyId;
    int paragraph = 0;
    int page = 0;
};

/** §14's Index dialog. */
struct IndexSettings
{
    QString title = QStringLiteral("Index");
    bool includeTitle = true;
    /** Group the entries under a heading per initial letter. */
    bool letterHeadings = true;
    bool pageNumbers = true;
    /** Run the page numbers of several occurrences together — "Cats 4, 9,
     *  12" — rather than repeating the entry. */
    bool combinePageNumbers = true;
    double indentPerLevel = 12.0;

    QJsonObject toJson() const;
    static IndexSettings fromJson(const QJsonObject &o);
};

/** One index entry: the main term, an optional sub-term, and the pages it is
 *  marked on. */
struct IndexEntry
{
    QString main;
    QString sub;
    /** The page numbers, as the publication writes them, in page order and
     *  deduplicated. */
    QStringList pageNumbers;
    QVector<int> pages;

    /** `Main:Sub`, the form `Text::CharFormat::indexEntry` stores. */
    QString mark() const;
    /** The reverse. */
    static IndexEntry fromMark(const QString &mark);
};

/** The contents list as a story — paragraphs in the `Contents-*` styles, with
 *  a right-aligned tab stop and a dot leader where the settings ask for one. */
Text::Story buildContents(const QVector<TocEntry> &entries, const TocSettings &settings,
                          const QString &storyId, double width);

/** The index as a story, in the `Index-*` styles. @a entries need not be
 *  sorted; this sorts them, groups the sub-entries under their main ones and
 *  adds the letter headings. */
Text::Story buildIndex(const QVector<IndexEntry> &entries, const IndexSettings &settings,
                       const QString &storyId, double width);

} // namespace Content

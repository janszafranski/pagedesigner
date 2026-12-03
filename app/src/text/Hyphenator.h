#pragma once

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

// Hyphenation (parity E, "Spell check and hyphenation via Hunspell
// dictionaries, cross-language").
//
// The Hunspell family's hyphenation dictionaries — `hyph_en_GB.dic` and its
// siblings — hold Liang patterns, the same table TeX has used since 1983. A
// pattern is letters with digits wedged between them: `hy3ph` says a break
// after `hy` inside `…hyph…` scores 3, and `4no5m` says one before `nom`
// scores 4 against and one inside it scores 5 for. Every pattern that matches
// anywhere in the word contributes, the highest score at each position wins,
// and an **odd** score means a break is allowed there.
//
// The algorithm is implemented here rather than linked against `libhyphen`
// for two reasons, and both of them are about the phase's own acceptance
// test — "a 100-page book flows … with correct hyphenation and no reflow
// drift on reopen":
//
//  - it is **deterministic and inspectable**. The same patterns give the same
//    break points on every machine and in every build, which is what makes
//    "no reflow drift" something a test can assert rather than hope for;
//  - it is **testable with no system dictionary**. A test writes its own
//    pattern file and gets exact, known answers. `docs/STACK.md` says
//    dictionaries are system files and are not vendored, so a build machine
//    with none installed is the normal case, not an edge case.
//
// What we do *not* do is invent patterns. With no dictionary for a language
// this hyphenates nothing at all and says so, rather than guessing at English
// and breaking "the-rapist" across a line.
namespace Text {

class Hyphenator
{
public:
    Hyphenator() = default;

    /** Load a Hunspell-family `hyph_*.dic`. The first line is its encoding;
     *  `%` begins a comment; a line with a `-` in it is an explicit exception
     *  (`as-so-ciate`); everything else is a Liang pattern. Returns false and
     *  leaves the hyphenator empty if the file cannot be read. */
    bool loadFile(const QString &path);
    /** Load from the contents of such a file, for a test or an embedded set. */
    bool loadPatterns(const QString &contents);

    bool isEmpty() const { return m_patterns.isEmpty() && m_exceptions.isEmpty(); }
    QString language() const { return m_language; }
    void setLanguage(const QString &language) { m_language = language; }
    /** Where it was loaded from, for the Hyphenation dialog's "using…" line. */
    QString path() const { return m_path; }

    /** The dictionary's own minimum prefix and suffix, from its
     *  `LEFTHYPHENMIN` and `RIGHTHYPHENMIN` lines. Zero when it says nothing,
     *  in which case the paragraph's own setting is used alone. */
    int leftMin() const { return m_leftMin; }
    int rightMin() const { return m_rightMin; }

    /** The offsets inside @a word after which a hyphen may be placed, in
     *  ascending order. An offset of 3 means `wor-d`.
     *
     *  @a minPrefix and @a minSuffix are the paragraph's own limits, and the
     *  dictionary's are applied on top of them — whichever is stricter wins,
     *  because a dictionary that says "never fewer than three" is stating a
     *  fact about the language.
     *
     *  Results are cached: a 100-page book asks about the same few thousand
     *  words thousands of times, once for every line it is considered for. */
    QVector<int> breaks(const QString &word, int minPrefix = 2, int minSuffix = 3) const;

    /** Every place a dictionary was found, keyed by language tag — "en_GB" to
     *  `/usr/share/hyphen/hyph_en_GB.dic`. Searched in the XDG data
     *  directories, beside the binary, and in `$PAGEDESIGNER_DICTIONARIES`. */
    static QHash<QString, QString> available();
    /** The directories `available()` looks in, in order. */
    static QStringList searchPaths();
    /** A hyphenator for @a language — "en_GB", or "en" to take any English —
     *  or an empty one when there is no dictionary for it. */
    static Hyphenator forLanguage(const QString &language);

private:
    /** `hy3ph` becomes the key "hyph" and the scores {0,0,3,0,0}: one more
     *  score than there are letters, because a score sits between letters and
     *  at each end. */
    void addPattern(const QString &pattern);

    QHash<QString, QVector<quint8>> m_patterns;
    /** Explicit hyphenation for a word the patterns get wrong, by lower-cased
     *  word: `as-so-ciate` gives {2, 4}. */
    QHash<QString, QVector<int>> m_exceptions;
    int m_longest = 0;
    int m_leftMin = 0;
    int m_rightMin = 0;
    QString m_language;
    QString m_path;
    mutable QHash<QString, QVector<int>> m_cache;
};

} // namespace Text

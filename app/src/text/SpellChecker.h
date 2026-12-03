#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

// Spell check (parity E, "Spell check and hyphenation via Hunspell
// dictionaries, cross-language; spell-as-you-type, auto-correct").
//
// Hunspell proper, linked when the build finds it, with every call behind an
// interface that works without it. That is not defensiveness for its own
// sake: `docs/STACK.md` says dictionaries are system files and are never
// vendored, so "no dictionary for this language" is an ordinary state of the
// application and has to be a sentence in the user interface rather than a
// crash. `Checker::isAvailable()` is what the Spell Check dialog reads to say
// so.
//
// Cross-language is X9's new feature and falls out of the model: a run carries
// its own `language`, so one checker per language is held here and the caller
// asks the right one per run.
namespace Text {

/** One misspelling found in a string: where it is, and what to do about it. */
struct Misspelling
{
    int offset = 0;
    int length = 0;
    QString word;
    QStringList suggestions;
};

class SpellChecker
{
public:
    SpellChecker();
    ~SpellChecker();
    SpellChecker(const SpellChecker &) = delete;
    SpellChecker &operator=(const SpellChecker &) = delete;

    /** True when this build links Hunspell at all. False makes every check
     *  pass, which is the only honest answer with no checker. */
    static bool isSupported();

    /** Every language a dictionary pair (`.aff` and `.dic`) was found for.
     *  The same search path as the hyphenation dictionaries. */
    static QStringList availableLanguages();

    /** Load the dictionary for @a language, falling back to another dialect of
     *  the same language. Returns false when there is none, in which case
     *  `check()` finds nothing. Repeated calls for the same language are free. */
    bool setLanguage(const QString &language);
    QString language() const { return m_language; }
    bool isAvailable() const { return m_handles.contains(m_language); }

    /** Is @a word spelled correctly — or is it a word we have been told to
     *  ignore, or one in the user's own dictionary? */
    bool isCorrect(const QString &word) const;
    QStringList suggest(const QString &word) const;

    /** Every misspelling in @a text, word by word. Words are found with
     *  Unicode word boundaries, so an apostrophe stays inside `don't` and a
     *  number is not a word at all. */
    QList<Misspelling> check(const QString &text) const;

    /** "Ignore All" for this session, and "Add to Dictionary" which persists
     *  into the user's own word list. */
    void ignore(const QString &word);
    void addToDictionary(const QString &word);
    QStringList userWords() const;
    /** Where the user's own words are kept, and reading them back at start-up. */
    static QString userDictionaryPath();
    void loadUserDictionary();

    /** The AutoCorrect table: what is replaced as it is typed. The defaults
     *  are the ones everybody expects — straight quotes to typographic ones,
     *  `--` to an en dash, `(c)` to ©. */
    static QHash<QString, QString> autoCorrections();
    /** @a word corrected, or an empty string when there is no correction. */
    static QString autoCorrect(const QString &word);

private:
    /** One Hunspell handle per language, opened on demand. Opaque so that
     *  nothing outside this file needs Hunspell's headers. */
    QHash<QString, void *> m_handles;
    QString m_language;
    QSet<QString> m_ignored;
    QSet<QString> m_user;
};

} // namespace Text

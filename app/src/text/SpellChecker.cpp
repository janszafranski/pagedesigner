#include "SpellChecker.h"

#include "Hyphenator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBoundaryFinder>
#include <QTextStream>

#ifdef PAGEDESIGNER_HAVE_HUNSPELL
#include <hunspell/hunspell.hxx>
#endif

namespace Text {

namespace {

#ifdef PAGEDESIGNER_HAVE_HUNSPELL
Hunspell *handleOf(void *pointer)
{
    return static_cast<Hunspell *>(pointer);
}
#endif

/** The dictionary pair for @a language, `.aff` and `.dic` beside each other.
 *  Hunspell needs both and will not say which is missing, so this checks. */
QString dictionaryBase(const QString &language)
{
    for (const QString &path : Hyphenator::searchPaths()) {
        const QDir dir(path);
        if (!dir.exists())
            continue;
        const QString base = dir.absoluteFilePath(language);
        if (QFileInfo::exists(base + QLatin1String(".aff"))
            && QFileInfo::exists(base + QLatin1String(".dic")))
            return base;
    }
    return {};
}

} // namespace

SpellChecker::SpellChecker()
{
    loadUserDictionary();
}

SpellChecker::~SpellChecker()
{
#ifdef PAGEDESIGNER_HAVE_HUNSPELL
    for (void *handle : m_handles)
        delete handleOf(handle);
#endif
}

bool SpellChecker::isSupported()
{
#ifdef PAGEDESIGNER_HAVE_HUNSPELL
    return true;
#else
    return false;
#endif
}

QStringList SpellChecker::availableLanguages()
{
    QStringList languages;
    for (const QString &path : Hyphenator::searchPaths()) {
        QDir dir(path);
        if (!dir.exists())
            continue;
        const QFileInfoList entries =
            dir.entryInfoList({QStringLiteral("*.dic")}, QDir::Files, QDir::Name);
        for (const QFileInfo &entry : entries) {
            const QString base = entry.completeBaseName();
            if (base.startsWith(QLatin1String("hyph_")))
                continue; // a hyphenation table, not a word list
            if (!QFileInfo::exists(entry.absolutePath() + QLatin1Char('/') + base
                                   + QLatin1String(".aff")))
                continue;
            if (!languages.contains(base))
                languages << base;
        }
    }
    languages.sort();
    return languages;
}

bool SpellChecker::setLanguage(const QString &language)
{
    if (language.isEmpty())
        return false;
    m_language = language;
    if (m_handles.contains(language))
        return true;

#ifdef PAGEDESIGNER_HAVE_HUNSPELL
    QString base = dictionaryBase(language);
    if (base.isEmpty()) {
        // Another dialect of the same language is far better than nothing:
        // "colour" flagged by a US dictionary is a wrong answer a person can
        // see and ignore, and no checking at all is one they cannot.
        const QString prefix = language.section(QLatin1Char('_'), 0, 0);
        for (const QString &candidate : availableLanguages()) {
            if (candidate == prefix || candidate.startsWith(prefix + QLatin1Char('_'))) {
                base = dictionaryBase(candidate);
                if (!base.isEmpty())
                    break;
            }
        }
    }
    if (base.isEmpty())
        return false;

    auto *handle = new Hunspell((base + QLatin1String(".aff")).toLocal8Bit().constData(),
                                (base + QLatin1String(".dic")).toLocal8Bit().constData());
    m_handles.insert(language, handle);
    return true;
#else
    return false;
#endif
}

bool SpellChecker::isCorrect(const QString &word) const
{
    if (word.isEmpty())
        return true;
    if (m_ignored.contains(word) || m_user.contains(word))
        return true;
#ifdef PAGEDESIGNER_HAVE_HUNSPELL
    const auto handle = m_handles.constFind(m_language);
    if (handle == m_handles.cend())
        return true;
    return handleOf(*handle)->spell(word.toStdString());
#else
    return true;
#endif
}

QStringList SpellChecker::suggest(const QString &word) const
{
    QStringList out;
#ifdef PAGEDESIGNER_HAVE_HUNSPELL
    const auto handle = m_handles.constFind(m_language);
    if (handle == m_handles.cend())
        return out;
    for (const std::string &suggestion : handleOf(*handle)->suggest(word.toStdString()))
        out << QString::fromStdString(suggestion);
#else
    Q_UNUSED(word);
#endif
    return out;
}

QList<Misspelling> SpellChecker::check(const QString &text) const
{
    QList<Misspelling> out;
    if (text.isEmpty())
        return out;

    // Unicode word boundaries rather than splitting on spaces, so that
    // "don't" is one word and "12:30" is not one at all.
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    int start = 0;
    while (finder.toNextBoundary() >= 0) {
        const int end = finder.position();
        if (end <= start)
            break;
        const QString word = text.mid(start, end - start);
        const bool looksLikeAWord = !word.trimmed().isEmpty()
            && std::all_of(word.cbegin(), word.cend(), [](QChar c) {
                   return c.isLetter() || c == QLatin1Char('\'') || c == QChar(0x2019)
                       || c == QLatin1Char('-');
               })
            && std::any_of(word.cbegin(), word.cend(), [](QChar c) { return c.isLetter(); });
        if (looksLikeAWord && !isCorrect(word)) {
            Misspelling miss;
            miss.offset = start;
            miss.length = word.size();
            miss.word = word;
            miss.suggestions = suggest(word);
            out.append(miss);
        }
        start = end;
    }
    return out;
}

void SpellChecker::ignore(const QString &word)
{
    m_ignored.insert(word);
}

QString SpellChecker::userDictionaryPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + QLatin1String("/user-dictionary.txt");
}

void SpellChecker::loadUserDictionary()
{
    QFile file(userDictionaryPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString word = stream.readLine().trimmed();
        if (!word.isEmpty())
            m_user.insert(word);
    }
}

void SpellChecker::addToDictionary(const QString &word)
{
    if (word.isEmpty() || m_user.contains(word))
        return;
    m_user.insert(word);
    const QString path = userDictionaryPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::Append | QIODevice::Text))
        return;
    QTextStream stream(&file);
    stream << word << '\n';
}

QStringList SpellChecker::userWords() const
{
    QStringList words = QStringList(m_user.cbegin(), m_user.cend());
    words.sort();
    return words;
}

QHash<QString, QString> SpellChecker::autoCorrections()
{
    // Typographic corrections, not a misspelling list: a dictionary already
    // catches misspellings, and a hard-coded list of them would be a second
    // dictionary to argue with.
    static const QHash<QString, QString> table = {
        {QStringLiteral("--"), QString(QChar(0x2013))},   // en dash
        {QStringLiteral("---"), QString(QChar(0x2014))},  // em dash
        {QStringLiteral("(c)"), QString(QChar(0x00A9))},  // ©
        {QStringLiteral("(r)"), QString(QChar(0x00AE))},  // ®
        {QStringLiteral("(tm)"), QString(QChar(0x2122))}, // ™
        {QStringLiteral("..."), QString(QChar(0x2026))},  // …
        {QStringLiteral("1/2"), QString(QChar(0x00BD))},
        {QStringLiteral("1/4"), QString(QChar(0x00BC))},
        {QStringLiteral("3/4"), QString(QChar(0x00BE))},
        {QStringLiteral("teh"), QStringLiteral("the")},
        {QStringLiteral("adn"), QStringLiteral("and")},
    };
    return table;
}

QString SpellChecker::autoCorrect(const QString &word)
{
    const QHash<QString, QString> table = autoCorrections();
    const auto found = table.constFind(word);
    if (found != table.cend())
        return *found;
    const auto lower = table.constFind(word.toLower());
    if (lower != table.cend()) {
        // "Teh" corrects to "The", keeping the capital the person typed.
        QString corrected = *lower;
        if (!corrected.isEmpty() && word.at(0).isUpper())
            corrected[0] = corrected.at(0).toUpper();
        return corrected;
    }
    return {};
}

} // namespace Text

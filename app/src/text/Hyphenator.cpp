#include "Hyphenator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTextStream>

namespace Text {

namespace {

/** The dot that marks the start and the end of a word in a pattern file, and
 *  in the word being hyphenated. A pattern beginning `.` only matches at the
 *  start of a word. */
constexpr QChar kEdge = QLatin1Char('.');

} // namespace

void Hyphenator::addPattern(const QString &pattern)
{
    QString letters;
    QVector<quint8> scores;
    scores.append(0);
    for (const QChar c : pattern) {
        if (c.isDigit()) {
            scores[scores.size() - 1] = quint8(c.digitValue());
        } else {
            letters.append(c);
            scores.append(0);
        }
    }
    if (letters.isEmpty())
        return;
    m_longest = qMax(m_longest, letters.size());
    // A duplicate pattern takes the stronger score at each position, which is
    // the same rule as matching: the table is a maximum, not a sequence.
    QVector<quint8> &stored = m_patterns[letters];
    if (stored.size() < scores.size())
        stored.resize(scores.size());
    for (int i = 0; i < scores.size(); ++i)
        stored[i] = qMax(stored.at(i), scores.at(i));
}

bool Hyphenator::loadPatterns(const QString &contents)
{
    m_patterns.clear();
    m_exceptions.clear();
    m_cache.clear();
    m_longest = 0;
    m_leftMin = 0;
    m_rightMin = 0;

    const QStringList lines = contents.split(QLatin1Char('\n'));
    bool first = true;
    for (const QString &raw : lines) {
        QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (line.startsWith(QLatin1Char('%')) || line.startsWith(QLatin1String("#")))
            continue;
        if (first) {
            // The format's first non-comment line is always the file's
            // encoding, and loadFile() has already decoded with it by the
            // time the text reaches here. A pattern file therefore starts
            // with one line this reader discards, which is what the format
            // says and what every such file on disk does.
            first = false;
            continue;
        }

        if (line.startsWith(QLatin1String("LEFTHYPHENMIN"))) {
            m_leftMin = line.section(QLatin1Char(' '), 1).trimmed().toInt();
            continue;
        }
        if (line.startsWith(QLatin1String("RIGHTHYPHENMIN"))) {
            m_rightMin = line.section(QLatin1Char(' '), 1).trimmed().toInt();
            continue;
        }
        if (line.startsWith(QLatin1String("COMPOUND")) || line.startsWith(QLatin1String("NEXTLEVEL"))
            || line.startsWith(QLatin1String("HYPHEN"))) {
            // Compound-word levels and the custom hyphen character are
            // libhyphen extensions we do not implement. Skipping them loses
            // nothing a reader would notice; guessing at them would not.
            continue;
        }

        // libhyphen's non-standard replacement syntax, `a1bc/ab=c,1,2`, gives
        // a different spelling either side of the break. We take the pattern
        // and leave the respelling alone — a break in the right place with
        // the letters unchanged, rather than no break at all.
        const int slash = line.indexOf(QLatin1Char('/'));
        if (slash >= 0)
            line = line.left(slash);

        if (line.contains(QLatin1Char('-'))) {
            // An exception: `as-so-ciate` names its own break points.
            const QString word = QString(line).remove(QLatin1Char('-')).toLower();
            QVector<int> positions;
            int at = 0;
            for (const QChar c : line) {
                if (c == QLatin1Char('-'))
                    positions.append(at);
                else
                    ++at;
            }
            if (!word.isEmpty())
                m_exceptions.insert(word, positions);
            continue;
        }

        addPattern(line.toLower());
    }
    return !isEmpty();
}

bool Hyphenator::loadFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_patterns.clear();
        m_exceptions.clear();
        return false;
    }
    const QByteArray bytes = file.readAll();

    // The first line names the encoding, and most of these files are in a
    // single-byte one rather than UTF-8 — `hyph_de_DE.dic` is ISO8859-1 and
    // its umlauts are meaningless read as UTF-8.
    const int newline = bytes.indexOf('\n');
    const QByteArray encoding = newline < 0 ? QByteArray() : bytes.left(newline).trimmed();
    QString contents;
    auto decoder = QStringDecoder(encoding.constData());
    if (decoder.isValid())
        contents = decoder.decode(bytes);
    else
        contents = QString::fromUtf8(bytes);

    const bool ok = loadPatterns(contents);
    if (ok) {
        m_path = path;
        // hyph_en_GB.dic -> en_GB
        const QString base = QFileInfo(path).completeBaseName();
        m_language = base.startsWith(QLatin1String("hyph_")) ? base.mid(5) : base;
    }
    return ok;
}

QVector<int> Hyphenator::breaks(const QString &word, int minPrefix, int minSuffix) const
{
    if (word.size() < 4 || isEmpty())
        return {};

    const QString lower = word.toLower();
    const int prefix = qMax(qMax(1, minPrefix), m_leftMin);
    const int suffix = qMax(qMax(1, minSuffix), m_rightMin);

    // The cache is keyed on the limits as well as the word: the same word in a
    // paragraph that allows two-letter prefixes and one that does not has two
    // different answers.
    const QString key = lower + QLatin1Char('\x1f') + QString::number(prefix)
        + QLatin1Char('\x1f') + QString::number(suffix);
    const auto cached = m_cache.constFind(key);
    if (cached != m_cache.cend())
        return *cached;

    QVector<int> result;
    const auto exception = m_exceptions.constFind(lower);
    if (exception != m_exceptions.cend()) {
        for (int at : *exception)
            if (at >= prefix && lower.size() - at >= suffix)
                result.append(at);
        m_cache.insert(key, result);
        return result;
    }

    const QString padded = kEdge + lower + kEdge;
    // One score per gap in the padded word, so scores[i] is the gap before
    // padded[i]. A break after the k'th letter of the word is scores[k + 1].
    QVector<quint8> scores(padded.size() + 1, 0);
    for (int i = 0; i < padded.size(); ++i) {
        const int longest = qMin(m_longest, padded.size() - i);
        for (int length = 1; length <= longest; ++length) {
            const auto found = m_patterns.constFind(padded.mid(i, length));
            if (found == m_patterns.cend())
                continue;
            const QVector<quint8> &pattern = *found;
            for (int j = 0; j < pattern.size() && i + j < scores.size(); ++j)
                scores[i + j] = qMax(scores.at(i + j), pattern.at(j));
        }
    }

    for (int at = prefix; at <= lower.size() - suffix; ++at)
        if (scores.at(at + 1) % 2 == 1)
            result.append(at);

    m_cache.insert(key, result);
    return result;
}

QStringList Hyphenator::searchPaths()
{
    QStringList paths;
    // An explicit override first, so a packaged build or a test can point at
    // its own set without touching the system.
    const QString override = qEnvironmentVariable("PAGEDESIGNER_DICTIONARIES");
    if (!override.isEmpty())
        paths += override.split(QLatin1Char(':'), Qt::SkipEmptyParts);

    const QString binary = QCoreApplication::applicationDirPath();
    if (!binary.isEmpty()) {
        paths << binary + QLatin1String("/dictionaries");
        paths << binary + QLatin1String("/../share/pagedesigner/dictionaries");
    }
    for (const QString &data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        paths << data + QLatin1String("/hyphen");
        paths << data + QLatin1String("/hunspell");
        paths << data + QLatin1String("/myspell");
        paths << data + QLatin1String("/myspell/dicts");
    }
    paths << QStringLiteral("/usr/share/hyphen") << QStringLiteral("/usr/share/hunspell")
          << QStringLiteral("/usr/share/myspell") << QStringLiteral("/usr/share/myspell/dicts")
          << QStringLiteral("/usr/share/libreoffice/share/extensions");
    paths.removeDuplicates();
    return paths;
}

QHash<QString, QString> Hyphenator::available()
{
    QHash<QString, QString> found;
    for (const QString &path : searchPaths()) {
        QDir dir(path);
        if (!dir.exists())
            continue;
        const QFileInfoList entries =
            dir.entryInfoList({QStringLiteral("hyph_*.dic")}, QDir::Files, QDir::Name);
        for (const QFileInfo &entry : entries) {
            const QString language = entry.completeBaseName().mid(5);
            // The first directory in the search order wins, which is what
            // makes the override an override.
            if (!language.isEmpty() && !found.contains(language))
                found.insert(language, entry.absoluteFilePath());
        }
    }
    return found;
}

Hyphenator Hyphenator::forLanguage(const QString &language)
{
    Hyphenator hyphenator;
    if (language.isEmpty())
        return hyphenator;
    const QHash<QString, QString> dictionaries = available();

    // "en_GB" exactly, then any "en_*", then "en" — so a publication set in
    // British English still hyphenates on a machine that only has American.
    QString path = dictionaries.value(language);
    if (path.isEmpty()) {
        const QString base = language.section(QLatin1Char('_'), 0, 0);
        QStringList candidates;
        for (auto it = dictionaries.cbegin(); it != dictionaries.cend(); ++it)
            if (it.key() == base || it.key().startsWith(base + QLatin1Char('_')))
                candidates << it.key();
        candidates.sort();
        if (!candidates.isEmpty())
            path = dictionaries.value(candidates.first());
    }
    if (!path.isEmpty())
        hyphenator.loadFile(path);
    if (hyphenator.m_language.isEmpty())
        hyphenator.m_language = language;
    return hyphenator;
}

} // namespace Text

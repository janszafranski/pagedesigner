#include "FindReplace.h"

#include <QRegularExpression>

namespace Text {
namespace Find {

namespace {

bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

/** Does a match at [@a at, @a at + @a length) stand on its own word
 *  boundaries? */
bool wholeWordAt(const QString &haystack, int at, int length)
{
    if (at > 0 && isWordChar(haystack.at(at - 1)))
        return false;
    const int end = at + length;
    if (end < haystack.size() && isWordChar(haystack.at(end)))
        return false;
    return true;
}

QRegularExpression expressionFor(const Options &options)
{
    QRegularExpression::PatternOptions flags = QRegularExpression::NoPatternOption;
    if (!options.matchCase)
        flags |= QRegularExpression::CaseInsensitiveOption;
    QString pattern = options.regularExpression ? options.what
                                                : QRegularExpression::escape(options.what);
    if (options.wholeWord)
        pattern = QLatin1String("\\b(?:") + pattern + QLatin1String(")\\b");
    return QRegularExpression(pattern, flags);
}

QVector<QPair<int, int>> flatMatches(const QString &haystack, const Options &options)
{
    QVector<QPair<int, int>> out;
    if (options.what.isEmpty())
        return out;

    if (options.regularExpression || options.wholeWord) {
        // A regular expression handles the word boundaries too, and `\b` is
        // exactly the rule the plain search below applies by hand.
        const QRegularExpression expression = expressionFor(options);
        if (!expression.isValid())
            return out;
        auto it = expression.globalMatch(haystack);
        while (it.hasNext()) {
            const QRegularExpressionMatch match = it.next();
            if (match.capturedLength() <= 0)
                continue;
            out.append({match.capturedStart(), match.capturedLength()});
        }
        return out;
    }

    const Qt::CaseSensitivity sensitivity =
        options.matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    int at = 0;
    while (at <= haystack.size() - options.what.size()) {
        const int found = haystack.indexOf(options.what, at, sensitivity);
        if (found < 0)
            break;
        out.append({found, options.what.size()});
        at = found + 1; // overlapping matches are still matches
    }
    return out;
}

} // namespace

QVector<Range> all(const Story &story, const Options &options)
{
    QVector<Range> ranges;
    const QString haystack = story.plainText();
    for (const auto &match : flatMatches(haystack, options)) {
        if (options.wholeWord && !options.regularExpression
            && !wholeWordAt(haystack, match.first, match.second))
            continue;
        ranges.append(Range(story.fromOffset(match.first),
                            story.fromOffset(match.first + match.second)));
    }
    return ranges;
}

Match find(const Story &story, const Options &options, const Caret &from)
{
    Match result;
    const QVector<Range> ranges = all(story, options);
    if (ranges.isEmpty())
        return result;

    const Caret at = story.clamp(from);
    if (options.backwards) {
        for (int i = ranges.size() - 1; i >= 0; --i) {
            if (ranges.at(i).to <= at) {
                result.found = true;
                result.range = ranges.at(i);
                break;
            }
        }
        if (!result.found && options.wrap) {
            result.found = true;
            result.range = ranges.last();
        }
    } else {
        for (const Range &range : ranges) {
            if (at <= range.from) {
                result.found = true;
                result.range = range;
                break;
            }
        }
        if (!result.found && options.wrap) {
            result.found = true;
            result.range = ranges.first();
        }
    }
    if (result.found)
        result.text = story.textOf(result.range);
    return result;
}

Caret replace(Story &story, const Range &range, const QString &with)
{
    // The replacement takes the formatting of the first character it replaces,
    // which is what a person means by replacing a word in a styled paragraph.
    const Caret start = story.clamp(range.from);
    const CharFormat format = story.paragraphs.at(start.paragraph).formatAt(start.offset);
    const Caret at = story.remove(range);
    return story.insert(at, with, &format);
}

int replaceAll(Story &story, const Options &options, const QString &with)
{
    // Back to front, so that each replacement leaves the offsets of the
    // matches before it untouched.
    const QVector<Range> ranges = all(story, options);
    for (int i = ranges.size() - 1; i >= 0; --i)
        replace(story, ranges.at(i), with);
    return ranges.size();
}

} // namespace Find
} // namespace Text

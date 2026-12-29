#include "Toc.h"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

namespace Content {

namespace {

/** A generated paragraph: the text, the style it is in, and the tab stops it
 *  needs. No local formatting of any kind, which is what makes "change the
 *  style definition" the way to change how a contents list looks. */
Text::Paragraph generated(const QString &text, const QString &style)
{
    Text::Paragraph p;
    p.text = text;
    p.style = style;
    Text::Run run;
    run.length = text.size();
    p.runs.append(run);
    p.normalise();
    return p;
}

/** The letter an index entry is grouped under: its first character, upper
 *  case, with anything that is not a letter grouped under a symbol heading. */
QString letterOf(const QString &term)
{
    for (const QChar c : term) {
        if (c.isLetter())
            return c.toUpper();
        if (c.isDigit())
            return QStringLiteral("0–9");
    }
    return QStringLiteral("Symbols");
}

} // namespace

QString contentsTitleStyle()
{
    return QStringLiteral("Contents Title");
}

QString contentsStyle(int level)
{
    return QStringLiteral("Contents %1").arg(qBound(1, level, 6));
}

QString indexTitleStyle()
{
    return QStringLiteral("Index Title");
}

QString indexEntryStyle(int level)
{
    return level <= 1 ? QStringLiteral("Index Entry") : QStringLiteral("Index Sub-entry");
}

int addGeneratedStyles(Text::StyleSheet &sheet)
{
    int added = 0;
    const auto add = [&sheet, &added](const Text::Style &style) {
        if (sheet.contains(style.name))
            return;
        if (sheet.setStyle(style))
            ++added;
    };

    {
        Text::Style title;
        title.name = contentsTitleStyle();
        title.basedOn = QStringLiteral("Normal");
        title.builtIn = true;
        title.character.size = 18.0;
        title.character.bold = true;
        title.paragraph.spaceAfter = 8.0;
        add(title);
    }
    for (int level = 1; level <= 6; ++level) {
        Text::Style style;
        style.name = contentsStyle(level);
        style.basedOn = QStringLiteral("Normal");
        style.builtIn = true;
        // Each level a little smaller and a little further in, and the first
        // two bold: a contents list has to be scannable before it is pretty.
        style.character.size = qMax(8.5, 12.0 - (level - 1) * 0.5);
        if (level == 1)
            style.character.bold = true;
        style.paragraph.indentLeft = (level - 1) * 12.0;
        style.paragraph.spaceBefore = level == 1 ? 4.0 : 0.0;
        add(style);
    }
    {
        Text::Style title;
        title.name = indexTitleStyle();
        title.basedOn = QStringLiteral("Normal");
        title.builtIn = true;
        title.character.size = 18.0;
        title.character.bold = true;
        title.paragraph.spaceAfter = 8.0;
        add(title);
    }
    {
        Text::Style entry;
        entry.name = indexEntryStyle(1);
        entry.basedOn = QStringLiteral("Normal");
        entry.builtIn = true;
        entry.character.size = 10.0;
        // A hanging indent, so a term with many page numbers wraps under
        // itself rather than back to the margin.
        entry.paragraph.indentLeft = 12.0;
        entry.paragraph.indentFirst = -12.0;
        add(entry);
    }
    {
        Text::Style sub;
        sub.name = indexEntryStyle(2);
        sub.basedOn = indexEntryStyle(1);
        sub.builtIn = true;
        sub.paragraph.indentLeft = 24.0;
        sub.paragraph.indentFirst = -12.0;
        add(sub);
    }
    {
        Text::Style letter;
        letter.name = QStringLiteral("Index Letter");
        letter.basedOn = QStringLiteral("Normal");
        letter.builtIn = true;
        letter.character.size = 11.0;
        letter.character.bold = true;
        letter.paragraph.spaceBefore = 6.0;
        letter.paragraph.spaceAfter = 2.0;
        add(letter);
    }
    return added;
}

// ------------------------------------------------------------ TocSettings ---

int headingLevel(const QString &styleName)
{
    const QString name = styleName.trimmed();
    if (name.compare(QLatin1String("Title"), Qt::CaseInsensitive) == 0)
        return 1;
    if (name.compare(QLatin1String("Subtitle"), Qt::CaseInsensitive) == 0
        || name.compare(QLatin1String("Subheading"), Qt::CaseInsensitive) == 0)
        return 2;
    if (!name.startsWith(QLatin1String("Heading"), Qt::CaseInsensitive))
        return 0;
    const QString tail = name.mid(QStringLiteral("Heading").size()).trimmed();
    if (tail.isEmpty())
        return 1;
    bool ok = false;
    const int level = tail.toInt(&ok);
    return ok ? qBound(1, level, 6) : 0;
}

TocSettings TocSettings::forStyles(const Text::StyleSheet &sheet)
{
    TocSettings settings;
    // Any style whose name ends in a number 1…6 and begins with "Heading" is
    // that level. The publication's own styles are what `X5` p. 165 asks the
    // user to tick; this is the sensible first guess the dialog opens with.
    for (const Text::Style &style : sheet.styles()) {
        if (style.kind != Text::StyleKind::Paragraph)
            continue;
        if (!style.name.startsWith(QStringLiteral("Heading"), Qt::CaseInsensitive))
            continue;
        const QString tail = style.name.mid(QStringLiteral("Heading").size()).trimmed();
        bool ok = false;
        const int level = tail.toInt(&ok);
        settings.levels.insert(style.name, ok ? qBound(1, level, 6) : 1);
    }
    return settings;
}

QJsonObject TocSettings::toJson() const
{
    QJsonObject o;
    QJsonObject map;
    for (auto it = levels.constBegin(); it != levels.constEnd(); ++it)
        map[it.key()] = it.value();
    o[QStringLiteral("levels")] = map;
    o[QStringLiteral("title")] = title;
    o[QStringLiteral("includeTitle")] = includeTitle;
    o[QStringLiteral("pageNumbers")] = pageNumbers;
    o[QStringLiteral("leaders")] = leaders;
    o[QStringLiteral("hyperlinks")] = hyperlinks;
    o[QStringLiteral("indentPerLevel")] = indentPerLevel;
    return o;
}

TocSettings TocSettings::fromJson(const QJsonObject &o)
{
    TocSettings s;
    const QJsonObject map = o.value(QStringLiteral("levels")).toObject();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it)
        s.levels.insert(it.key(), qBound(1, it.value().toInt(1), 6));
    s.title = o.value(QStringLiteral("title")).toString(QStringLiteral("Contents"));
    s.includeTitle = o.value(QStringLiteral("includeTitle")).toBool(true);
    s.pageNumbers = o.value(QStringLiteral("pageNumbers")).toBool(true);
    s.leaders = o.value(QStringLiteral("leaders")).toBool(true);
    s.hyperlinks = o.value(QStringLiteral("hyperlinks")).toBool(false);
    s.indentPerLevel = o.value(QStringLiteral("indentPerLevel")).toDouble(12.0);
    return s;
}

QJsonObject IndexSettings::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("title")] = title;
    o[QStringLiteral("includeTitle")] = includeTitle;
    o[QStringLiteral("letterHeadings")] = letterHeadings;
    o[QStringLiteral("pageNumbers")] = pageNumbers;
    o[QStringLiteral("combinePageNumbers")] = combinePageNumbers;
    o[QStringLiteral("indentPerLevel")] = indentPerLevel;
    return o;
}

IndexSettings IndexSettings::fromJson(const QJsonObject &o)
{
    IndexSettings s;
    s.title = o.value(QStringLiteral("title")).toString(QStringLiteral("Index"));
    s.includeTitle = o.value(QStringLiteral("includeTitle")).toBool(true);
    s.letterHeadings = o.value(QStringLiteral("letterHeadings")).toBool(true);
    s.pageNumbers = o.value(QStringLiteral("pageNumbers")).toBool(true);
    s.combinePageNumbers = o.value(QStringLiteral("combinePageNumbers")).toBool(true);
    s.indentPerLevel = o.value(QStringLiteral("indentPerLevel")).toDouble(12.0);
    return s;
}

// ------------------------------------------------------------- IndexEntry ---

QString IndexEntry::mark() const
{
    return sub.isEmpty() ? main : QStringLiteral("%1:%2").arg(main, sub);
}

IndexEntry IndexEntry::fromMark(const QString &mark)
{
    IndexEntry entry;
    const int colon = mark.indexOf(QLatin1Char(':'));
    if (colon < 0) {
        entry.main = mark.trimmed();
        return entry;
    }
    entry.main = mark.left(colon).trimmed();
    entry.sub = mark.mid(colon + 1).trimmed();
    return entry;
}

// ----------------------------------------------------------- the builders ---

Text::Story buildContents(const QVector<TocEntry> &entries, const TocSettings &settings,
                          const QString &storyId, double width)
{
    Text::Story story;
    story.id = storyId;
    if (settings.includeTitle && !settings.title.isEmpty())
        story.paragraphs.append(generated(settings.title, contentsTitleStyle()));
    const int beforeEntries = story.paragraphs.size();

    for (const TocEntry &entry : entries) {
        QString text = entry.text.simplified();
        if (text.isEmpty())
            continue;
        const int level = qBound(1, entry.level, 6);
        Text::Paragraph p = generated(text, contentsStyle(level));
        if (settings.pageNumbers && !entry.pageNumber.isEmpty()) {
            // A tab, then the number: the number's position is a right-aligned
            // tab stop at the frame's own width, which is what keeps a column
            // of page numbers in a column when the entries are of different
            // lengths. Done with a tab stop rather than with spaces for the
            // same reason a table is not made of spaces.
            p.text = text + QLatin1Char('\t') + entry.pageNumber;
            Text::TabStop stop;
            stop.position = qMax(36.0, width - settings.indentPerLevel * (level - 1));
            stop.kind = Text::TabKind::Right;
            if (settings.leaders)
                stop.leader = QLatin1Char('.');
            p.format.tabs = QVector<Text::TabStop>{stop};
            // The indent is the style's job, but the level's share of it has
            // to be known here too, or the tab stop lands in the wrong place
            // for an indented level.
            p.format.indentLeft = settings.indentPerLevel * (level - 1);
            Text::Run run;
            run.length = p.text.size();
            p.runs.clear();
            p.runs.append(run);
            p.normalise();
        }
        story.paragraphs.append(p);
    }

    if (story.paragraphs.size() == beforeEntries) {
        // An empty contents list says so rather than being a frame with
        // nothing in it, which reads as a bug rather than as "no headings were
        // found".
        story.paragraphs.append(generated(
            QStringLiteral("No headings were found. Choose which text styles are headings, "
                           "and apply them to the text."),
            contentsStyle(1)));
    }
    return story;
}

Text::Story buildIndex(const QVector<IndexEntry> &entries, const IndexSettings &settings,
                       const QString &storyId, double width)
{
    Q_UNUSED(width);
    Text::Story story;
    story.id = storyId;
    if (settings.includeTitle && !settings.title.isEmpty())
        story.paragraphs.append(generated(settings.title, indexTitleStyle()));

    // Combine first: the same term marked on four pages is one entry with four
    // page numbers, which is what `combinePageNumbers` means and what an index
    // is for.
    QVector<IndexEntry> combined;
    for (const IndexEntry &entry : entries) {
        if (entry.main.trimmed().isEmpty())
            continue;
        IndexEntry *existing = nullptr;
        if (settings.combinePageNumbers) {
            for (IndexEntry &candidate : combined) {
                if (candidate.main.compare(entry.main, Qt::CaseInsensitive) == 0
                    && candidate.sub.compare(entry.sub, Qt::CaseInsensitive) == 0) {
                    existing = &candidate;
                    break;
                }
            }
        }
        if (!existing) {
            combined.append(entry);
            existing = &combined.last();
            existing->pageNumbers.clear();
            existing->pages.clear();
        }
        for (int i = 0; i < entry.pages.size(); ++i) {
            if (existing->pages.contains(entry.pages.at(i)))
                continue;
            existing->pages.append(entry.pages.at(i));
            existing->pageNumbers.append(entry.pageNumbers.value(i));
        }
        // An entry that came with numbers but no page indices — a test, or an
        // imported list — keeps its numbers.
        if (entry.pages.isEmpty()) {
            for (const QString &number : entry.pageNumbers)
                if (!existing->pageNumbers.contains(number))
                    existing->pageNumbers.append(number);
        }
    }

    std::sort(combined.begin(), combined.end(), [](const IndexEntry &a, const IndexEntry &b) {
        const int order = a.main.compare(b.main, Qt::CaseInsensitive);
        if (order != 0)
            return order < 0;
        return a.sub.compare(b.sub, Qt::CaseInsensitive) < 0;
    });

    QString letter;
    QString lastMain;
    for (const IndexEntry &entry : combined) {
        if (settings.letterHeadings) {
            const QString initial = letterOf(entry.main);
            if (initial != letter) {
                letter = initial;
                story.paragraphs.append(generated(letter, QStringLiteral("Index Letter")));
            }
        }
        // A sub-entry's main term is printed once, above its sub-entries —
        // "You must include a main entry for each sub-entry" (`X5` p. 166).
        if (!entry.sub.isEmpty() && entry.main != lastMain) {
            story.paragraphs.append(generated(entry.main, indexEntryStyle(1)));
            lastMain = entry.main;
        }
        QString text = entry.sub.isEmpty() ? entry.main : entry.sub;
        if (settings.pageNumbers && !entry.pageNumbers.isEmpty())
            text += QStringLiteral("  ") + entry.pageNumbers.join(QStringLiteral(", "));
        story.paragraphs.append(
            generated(text, indexEntryStyle(entry.sub.isEmpty() ? 1 : 2)));
        if (entry.sub.isEmpty())
            lastMain = entry.main;
    }

    if (combined.isEmpty())
        story.paragraphs.append(generated(
            QStringLiteral("No index entries were found. Mark a word in the text with "
                           "Insert ▸ Index Entry first."),
            indexEntryStyle(1)));
    return story;
}

} // namespace Content

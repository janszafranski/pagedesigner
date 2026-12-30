#include "Publication.h"

#include "../text/Translate.h"

#include <QSet>

// Text ▸ Translate Publication (JAN-1095): the words of a publication put into
// another language. Publication's file for it, like Resize.cpp; the model is
// in text/Translate.cpp, and this is only where the words are and where the
// translations go back. The caller runs it on a copy of the publication.
namespace Doc {

namespace {

namespace Tr = Text::Translate;

/** A plain string as the one paragraph Tr::translated() works on. */
QVector<Text::Paragraph> asParagraphs(const QString &text)
{
    Text::Paragraph p;
    p.text = text;
    p.runs.append(Text::Run{int(text.size()), Text::CharFormat()});
    return {p};
}

/** Every object on every page and master, with its page (or -1) and its
 *  master's id; const or not as @a pages and @a masters are. */
template<typename Pages, typename Masters, typename Visit>
void eachObject(Pages &pages, Masters &masters, Visit visit)
{
    for (int i = 0; i < pages.size(); ++i)
        for (auto &o : pages[i].objects)
            visit(o, i, QString());
    for (auto &m : masters) {
        for (auto &o : m.objects)
            visit(o, -1, m.id);
        for (auto &o : m.rightObjects)
            visit(o, -1, m.id);
    }
}

/** The cells of @a o that hold typed words: a table's, not a calendar's,
 *  whose dates are made, and not a formula's result. */
bool translatable(const Content::Cell &cell)
{
    return cell.formula.isEmpty() && !cell.isCovered() && !cell.paragraphs.isEmpty();
}

} // namespace

QStringList Publication::sentencesToTranslate() const
{
    QStringList out;
    QSet<QString> seen;
    const auto take = [&](const QVector<Text::Paragraph> &paragraphs) {
        for (const QString &s : Tr::sentencesOf(paragraphs))
            if (!seen.contains(s)) {
                seen.insert(s);
                out << s;
            }
    };
    for (const QString &id : storyIds()) {
        const Text::Story *story = this->story(id);
        if (!story)
            continue;
        take(story->paragraphs);
        for (const Text::Note &note : story->notes)
            take(note.paragraphs);
    }
    eachObject(m_pages, m_masters, [&](const PageObject &o, int, const QString &) {
        if (o.type == ObjectType::Table)
            for (const auto &row : std::as_const(o.table.cells))
                for (const Content::Cell &cell : row)
                    if (translatable(cell))
                        take(cell.paragraphs);
        if (!o.altText.isEmpty())
            take(asParagraphs(o.altText));
    });
    return out;
}

Publication::TranslateResult Publication::translateText(const QHash<QString, QString> &done,
                                                        const QString &locale)
{
    TranslateResult result;
    QSet<QString> overflowedBefore;
    for (const QString &id : storyIds())
        if (storyOverflows(id))
            overflowedBefore.insert(id);

    QStringList changedStories;
    for (const QString &id : storyIds()) {
        Text::Story story = *this->story(id);
        const QVector<Text::Paragraph> before = story.paragraphs;
        story.paragraphs = Tr::translated(story.paragraphs, done, locale, &result.mixed);
        bool changed = story.paragraphs.size() != before.size();
        for (int i = 0; !changed && i < before.size(); ++i)
            changed = story.paragraphs.at(i).text != before.at(i).text;
        for (Text::Note &note : story.notes) {
            const QVector<Text::Paragraph> was = note.paragraphs;
            note.paragraphs = Tr::translated(note.paragraphs, done, locale, &result.mixed);
            for (int i = 0; !changed && i < was.size(); ++i)
                changed = note.paragraphs.at(i).text != was.at(i).text;
        }
        if (changed) {
            setStory(story);
            changedStories << id;
        }
    }
    result.stories = changedStories.size();

    eachObject(m_pages, m_masters, [&](PageObject &o, int, const QString &) {
        if (o.type == ObjectType::Table) {
            for (auto &row : o.table.cells)
                for (Content::Cell &cell : row) {
                    if (!translatable(cell))
                        continue;
                    const QString was = cell.text();
                    cell.paragraphs = Tr::translated(cell.paragraphs, done, locale,
                                                     &result.mixed);
                    if (cell.text() != was)
                        ++result.cells;
                }
        }
        if (!o.altText.isEmpty()) {
            const QVector<Text::Paragraph> p =
                Tr::translated(asParagraphs(o.altText), done, locale);
            if (!p.isEmpty() && p.first().text != o.altText) {
                o.altText = p.first().text;
                ++result.altTexts;
            }
        }
    });

    touch();
    // As every text edit: the autofit worked out again for the new words, and
    // the objects anchored in them put back where their anchors now are.
    for (const QString &id : std::as_const(changedStories)) {
        applyAutofit(id);
        placeAnchoredObjects(id);
    }
    Q_EMIT structureChanged();
    Q_EMIT storiesChanged();

    // What overflows now is measured after the change, against the new words.
    eachObject(m_pages, m_masters, [&](PageObject &o, int page, const QString &masterId) {
        const Text::Story *story = storyForFrame(o.id);
        if (!story || story->frames.isEmpty() || story->frames.last() != o.id)
            return;
        if (overflowedBefore.contains(story->id) || !storyOverflows(story->id))
            return;
        result.overflowing.append(TranslateResult::Overflow{o.id, page, masterId});
    });
    return result;
}

} // namespace Doc

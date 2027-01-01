#include "Story.h"

#include <QJsonArray>
#include <QSet>

#include <algorithm>

namespace Text {

namespace {

/** The formatting a newly typed character takes, which is never one of the two
 *  marks that name something: an object-replacement character's run names the
 *  object it stands for and a reference mark's run names its note, and copying
 *  either onto the character typed beside it would give the publication two
 *  anchors for one object, or two marks for one footnote. */
CharFormat withoutMarks(CharFormat format)
{
    format.anchoredObject.reset();
    if (format.noteId) {
        format.noteId.reset();
        // And the superscript with it. A reference mark is raised by the act
        // of inserting one and not by the author, so the character typed
        // straight after a footnote mark is ordinary text — which is not true
        // of the character typed after a word the author set superscript
        // himself, and is why this is conditional on there having been a mark.
        format.position.reset();
    }
    return format;
}

/** Make sure a run boundary exists at @a offset, splitting a run in two if it
 *  does not, and return the index of the run that starts there — `runs.size()`
 *  when @a offset is the end of the paragraph.
 *
 *  Every character-level edit is "split here, split there, do something to the
 *  runs in between", so this is the only function that cuts a run. */
int splitRunsAt(Paragraph &paragraph, int offset)
{
    int at = 0;
    for (int i = 0; i < paragraph.runs.size(); ++i) {
        if (at == offset)
            return i;
        const int length = paragraph.runs.at(i).length;
        if (offset < at + length) {
            Run tail = paragraph.runs.at(i);
            paragraph.runs[i].length = offset - at;
            tail.length = at + length - offset;
            paragraph.runs.insert(i + 1, tail);
            return i + 1;
        }
        at += length;
    }
    return paragraph.runs.size();
}

} // namespace

QChar objectReplacement() { return QChar(0xFFFC); }
QChar noteMark() { return QChar(0xFFF9); }
QChar softHyphen() { return QChar(0x00AD); }
QChar columnBreak() { return QChar(0x000B); }
QChar frameBreak() { return QChar(0x001C); }
QChar pageBreak() { return QChar(0x001D); }

bool isBreak(QChar c)
{
    return c == columnBreak() || c == frameBreak() || c == pageBreak();
}

QChar lineBreak() { return QChar(0x2028); }

QString autofitToken(Autofit value)
{
    switch (value) {
    case Autofit::ShrinkOnOverflow:
        return QStringLiteral("shrink-on-overflow");
    case Autofit::Autofit:
        return QStringLiteral("autofit");
    case Autofit::AutoFrame:
        return QStringLiteral("auto-frame");
    case Autofit::None:
        break;
    }
    return QStringLiteral("none");
}

Autofit autofitFromToken(const QString &token)
{
    if (token == QLatin1String("shrink-on-overflow"))
        return Autofit::ShrinkOnOverflow;
    if (token == QLatin1String("autofit"))
        return Autofit::Autofit;
    if (token == QLatin1String("auto-frame"))
        return Autofit::AutoFrame;
    return Autofit::None;
}

// --------------------------------------------------------------------- Run ---

QJsonObject Run::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("n")] = length;
    const QJsonObject f = format.toJson();
    if (!f.isEmpty())
        o[QStringLiteral("format")] = f;
    return o;
}

Run Run::fromJson(const QJsonObject &o)
{
    Run run;
    run.length = o.value(QStringLiteral("n")).toInt();
    run.format = CharFormat::fromJson(o.value(QStringLiteral("format")).toObject());
    return run;
}

// --------------------------------------------------------------- Paragraph ---

CharFormat Paragraph::formatAt(int offset) const
{
    if (runs.isEmpty())
        return {};
    int at = 0;
    for (const Run &run : runs) {
        if (offset < at + run.length)
            return run.format;
        at += run.length;
    }
    // At the very end of the paragraph the caret inherits the last run, which
    // is what makes typing on after a bold word stay bold.
    return runs.last().format;
}

void Paragraph::normalise()
{
    QVector<Run> out;
    int total = 0;
    for (Run run : runs) {
        if (run.length <= 0)
            continue;
        run.length = qMin(run.length, text.size() - total);
        if (run.length <= 0)
            break;
        if (!out.isEmpty() && out.last().format == run.format)
            out.last().length += run.length;
        else
            out.append(run);
        total += run.length;
    }
    if (total < text.size()) {
        Run tail;
        tail.length = text.size() - total;
        if (!out.isEmpty())
            tail.format = withoutMarks(out.last().format);
        if (!out.isEmpty() && out.last().format == tail.format)
            out.last().length += tail.length;
        else
            out.append(tail);
    }
    runs = out;
}

void Paragraph::flatten()
{
    const CharFormat format = withoutMarks(formatAt(0));
    runs.clear();
    if (!text.isEmpty()) {
        Run run;
        run.length = text.size();
        run.format = format;
        runs.append(run);
    }
}

QJsonObject Paragraph::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("text")] = text;
    if (!style.isEmpty())
        o[QStringLiteral("style")] = style;
    const QJsonObject f = format.toJson();
    if (!f.isEmpty())
        o[QStringLiteral("format")] = f;
    // One unformatted run covering the whole paragraph is the common case, and
    // writing it out would double the size of a plain file for no information.
    const bool trivial = runs.isEmpty()
        || (runs.size() == 1 && runs.first().format.isEmpty()
            && runs.first().length == text.size());
    if (!trivial) {
        QJsonArray array;
        for (const Run &run : runs)
            array.append(run.toJson());
        o[QStringLiteral("runs")] = array;
    }
    return o;
}

Paragraph Paragraph::fromJson(const QJsonObject &o)
{
    Paragraph paragraph;
    paragraph.text = o.value(QStringLiteral("text")).toString();
    paragraph.style = o.value(QStringLiteral("style")).toString();
    paragraph.format = ParaFormat::fromJson(o.value(QStringLiteral("format")).toObject());
    const QJsonArray array = o.value(QStringLiteral("runs")).toArray();
    for (const QJsonValue &value : array)
        paragraph.runs.append(Run::fromJson(value.toObject()));
    paragraph.normalise();
    return paragraph;
}

// ------------------------------------------------------------------- Story ---

bool Story::isEmpty() const
{
    for (const Paragraph &paragraph : paragraphs)
        if (!paragraph.text.isEmpty())
            return false;
    return true;
}

QString Story::plainText() const
{
    QStringList lines;
    lines.reserve(paragraphs.size());
    for (const Paragraph &paragraph : paragraphs)
        lines << paragraph.text;
    return lines.join(QLatin1Char('\n'));
}

int Story::length() const
{
    int total = qMax(0, paragraphs.size() - 1); // the paragraph breaks
    for (const Paragraph &paragraph : paragraphs)
        total += paragraph.length();
    return total;
}

Caret Story::end() const
{
    if (paragraphs.isEmpty())
        return {0, 0};
    return {int(paragraphs.size()) - 1, paragraphs.last().length()};
}

Caret Story::clamp(const Caret &caret) const
{
    if (paragraphs.isEmpty())
        return {0, 0};
    Caret out;
    out.paragraph = qBound(0, caret.paragraph, paragraphs.size() - 1);
    out.offset = qBound(0, caret.offset, paragraphs.at(out.paragraph).length());
    return out;
}

int Story::toOffset(const Caret &caret) const
{
    const Caret at = clamp(caret);
    int offset = 0;
    for (int i = 0; i < at.paragraph; ++i)
        offset += paragraphs.at(i).length() + 1;
    return offset + at.offset;
}

Caret Story::fromOffset(int offset) const
{
    int left = qMax(0, offset);
    for (int i = 0; i < paragraphs.size(); ++i) {
        const int length = paragraphs.at(i).length();
        if (left <= length)
            return {i, left};
        left -= length + 1;
    }
    return end();
}

void Story::ensureParagraph()
{
    if (paragraphs.isEmpty())
        paragraphs.append(Paragraph());
}

void Story::insertInParagraph(int index, int offset, const QString &text, const CharFormat &format)
{
    Paragraph &paragraph = paragraphs[index];
    const int at = splitRunsAt(paragraph, qBound(0, offset, paragraph.length()));
    Run run;
    run.length = text.size();
    run.format = format;
    paragraph.runs.insert(at, run);
    paragraph.text.insert(qBound(0, offset, paragraph.text.size()), text);
    paragraph.normalise();
}

Caret Story::insert(const Caret &at, const QString &text, const CharFormat *format)
{
    ensureParagraph();
    Caret caret = clamp(at);
    if (text.isEmpty())
        return caret;

    QString normalised = text;
    normalised.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalised.replace(QLatin1Char('\r'), QLatin1Char('\n'));

    const CharFormat typed = format
        ? withoutMarks(*format)
        : withoutMarks(paragraphs.at(caret.paragraph).formatAt(caret.offset));

    const QStringList lines = normalised.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        if (i > 0)
            caret = splitParagraph(caret);
        const QString &line = lines.at(i);
        if (line.isEmpty())
            continue;
        insertInParagraph(caret.paragraph, caret.offset, line, typed);
        caret.offset += line.size();
    }
    return caret;
}

Caret Story::splitParagraph(const Caret &at)
{
    ensureParagraph();
    const Caret caret = clamp(at);

    Paragraph tail;
    {
        Paragraph &head = paragraphs[caret.paragraph];
        tail.format = head.format;
        tail.style = head.style;
        tail.text = head.text.mid(caret.offset);
        const int split = splitRunsAt(head, caret.offset);
        for (int i = split; i < head.runs.size(); ++i)
            tail.runs.append(head.runs.at(i));
        head.runs.resize(split);
        head.text.truncate(caret.offset);
        head.normalise();
    }
    tail.normalise();
    paragraphs.insert(caret.paragraph + 1, tail);
    return {caret.paragraph + 1, 0};
}

Caret Story::remove(const Range &range)
{
    ensureParagraph();
    const Caret from = clamp(range.from);
    const Caret to = clamp(range.to);
    if (from == to || to < from)
        return from;

    if (from.paragraph == to.paragraph) {
        Paragraph &paragraph = paragraphs[from.paragraph];
        const int first = splitRunsAt(paragraph, from.offset);
        const int last = splitRunsAt(paragraph, to.offset);
        paragraph.runs.remove(first, last - first);
        paragraph.text.remove(from.offset, to.offset - from.offset);
        paragraph.normalise();
        return from;
    }

    // Across paragraphs the first keeps its head and the last keeps its tail,
    // and the two join into one paragraph with the first's formatting — which
    // is what every text editor does and what undo expects to see.
    Paragraph head = paragraphs.at(from.paragraph);
    {
        const int split = splitRunsAt(head, from.offset);
        head.runs.resize(split);
        head.text.truncate(from.offset);
    }
    Paragraph tail = paragraphs.at(to.paragraph);
    {
        const int split = splitRunsAt(tail, to.offset);
        tail.runs.remove(0, split);
        tail.text.remove(0, to.offset);
    }
    head.text += tail.text;
    head.runs += tail.runs;
    head.normalise();

    paragraphs.remove(from.paragraph, to.paragraph - from.paragraph + 1);
    paragraphs.insert(from.paragraph, head);
    return from;
}

QString Story::textOf(const Range &range) const
{
    const Caret from = clamp(range.from);
    const Caret to = clamp(range.to);
    if (from == to || to < from)
        return {};
    if (from.paragraph == to.paragraph)
        return paragraphs.at(from.paragraph).text.mid(from.offset, to.offset - from.offset);

    QStringList lines;
    lines << paragraphs.at(from.paragraph).text.mid(from.offset);
    for (int i = from.paragraph + 1; i < to.paragraph; ++i)
        lines << paragraphs.at(i).text;
    lines << paragraphs.at(to.paragraph).text.left(to.offset);
    return lines.join(QLatin1Char('\n'));
}

Caret Story::replace(const Range &range, const QString &text)
{
    // What replaces a selection is set like its first character, as in every
    // word processor: select a bold word, type, and the new word is bold —
    // not whatever follows it (JAN-1154, retyping a banner's head word).
    if (range.isEmpty())
        return insert(clamp(range.from), text);
    ensureParagraph();
    const Caret from = clamp(range.from);
    const CharFormat first = paragraphs.at(from.paragraph).formatAt(from.offset);
    const Caret at = remove(range);
    return insert(at, text, &first);
}

QVector<int> Story::paragraphsIn(const Range &range) const
{
    QVector<int> out;
    if (paragraphs.isEmpty())
        return out;
    const int first = qBound(0, range.from.paragraph, paragraphs.size() - 1);
    const int last = qBound(first, range.to.paragraph, paragraphs.size() - 1);
    for (int i = first; i <= last; ++i)
        out.append(i);
    return out;
}

void Story::applyCharFormat(const Range &range, const CharFormat &format)
{
    // An anchor is placed by anchorObject() and nowhere else; applying one
    // over a range would give several characters the same anchored object.
    const CharFormat applied = withoutMarks(format);
    if (applied.isEmpty())
        return;

    for (int index : paragraphsIn(range)) {
        Paragraph &paragraph = paragraphs[index];
        const int start = index == range.from.paragraph
            ? qBound(0, range.from.offset, paragraph.length())
            : 0;
        const int end = index == range.to.paragraph
            ? qBound(0, range.to.offset, paragraph.length())
            : paragraph.length();
        if (end <= start)
            continue;
        const int first = splitRunsAt(paragraph, start);
        const int last = splitRunsAt(paragraph, end);
        for (int i = first; i < last; ++i)
            paragraph.runs[i].format = paragraph.runs.at(i).format.mergedWith(applied);
        paragraph.normalise();
    }
}

void Story::clearCharFormat(const Range &range)
{
    for (int index : paragraphsIn(range)) {
        Paragraph &paragraph = paragraphs[index];
        const int start = index == range.from.paragraph
            ? qBound(0, range.from.offset, paragraph.length())
            : 0;
        const int end = index == range.to.paragraph
            ? qBound(0, range.to.offset, paragraph.length())
            : paragraph.length();
        if (end <= start)
            continue;
        const int first = splitRunsAt(paragraph, start);
        const int last = splitRunsAt(paragraph, end);
        for (int i = first; i < last; ++i) {
            // An anchored object, a reference mark and an index entry survive
            // Clear Formatting: each is a position in the text rather than a
            // piece of styling, and clearing one would delete a footnote or an
            // index entry from a gesture that says nothing about either.
            CharFormat kept;
            kept.anchoredObject = paragraph.runs.at(i).format.anchoredObject;
            kept.noteId = paragraph.runs.at(i).format.noteId;
            kept.indexEntry = paragraph.runs.at(i).format.indexEntry;
            paragraph.runs[i].format = kept;
        }
        paragraph.normalise();
    }
}

void Story::applyParaFormat(const Range &range, const ParaFormat &format)
{
    if (format.isEmpty())
        return;
    for (int index : paragraphsIn(range))
        paragraphs[index].format = paragraphs.at(index).format.mergedWith(format);
}

void Story::setParagraphStyle(const Range &range, const QString &style)
{
    for (int index : paragraphsIn(range))
        paragraphs[index].style = style;
}

CharFormat Story::charFormatOf(const Range &range) const
{
    if (paragraphs.isEmpty())
        return {};
    if (range.isEmpty()) {
        const Caret at = clamp(range.from);
        return withoutMarks(paragraphs.at(at.paragraph).formatAt(at.offset));
    }

    bool first = true;
    CharFormat common;
    for (int index : paragraphsIn(range)) {
        const Paragraph &paragraph = paragraphs.at(index);
        const int start = index == range.from.paragraph
            ? qBound(0, range.from.offset, paragraph.length())
            : 0;
        const int end = index == range.to.paragraph
            ? qBound(0, range.to.offset, paragraph.length())
            : paragraph.length();
        int at = 0;
        for (const Run &run : paragraph.runs) {
            const int runEnd = at + run.length;
            if (runEnd > start && at < end) {
                const CharFormat format = withoutMarks(run.format);
                common = first ? format : CharFormat::common(common, format);
                first = false;
            }
            at = runEnd;
        }
    }
    return common;
}

ParaFormat Story::paraFormatOf(const Range &range) const
{
    bool first = true;
    ParaFormat common;
    for (int index : paragraphsIn(range)) {
        const ParaFormat &format = paragraphs.at(index).format;
        common = first ? format : ParaFormat::common(common, format);
        first = false;
    }
    return common;
}

QString Story::styleOf(const Range &range) const
{
    QString style;
    bool first = true;
    for (int index : paragraphsIn(range)) {
        const QString &paragraphStyle = paragraphs.at(index).style;
        if (first)
            style = paragraphStyle;
        else if (style != paragraphStyle)
            return {};
        first = false;
    }
    return style;
}

Caret Story::anchorObject(const Caret &at, const QString &objectId)
{
    ensureParagraph();
    const Caret caret = clamp(at);
    CharFormat format = withoutMarks(paragraphs.at(caret.paragraph).formatAt(caret.offset));
    format.anchoredObject = objectId;
    insertInParagraph(caret.paragraph, caret.offset, QString(objectReplacement()), format);
    return {caret.paragraph, caret.offset + 1};
}

bool Story::removeAnchor(const QString &objectId)
{
    const Caret at = anchorOf(objectId);
    if (at.paragraph < 0)
        return false;
    remove(Range(at, Caret{at.paragraph, at.offset + 1}));
    return true;
}

QStringList Story::anchoredObjects() const
{
    QStringList ids;
    for (const Paragraph &paragraph : paragraphs)
        for (const Run &run : paragraph.runs)
            if (run.format.anchoredObject && !run.format.anchoredObject->isEmpty())
                ids << *run.format.anchoredObject;
    return ids;
}

Caret Story::anchorOf(const QString &objectId) const
{
    for (int index = 0; index < paragraphs.size(); ++index) {
        int at = 0;
        for (const Run &run : paragraphs.at(index).runs) {
            if (run.format.anchoredObject && *run.format.anchoredObject == objectId)
                return {index, at};
            at += run.length;
        }
    }
    return {-1, 0};
}

Caret Story::insertNote(const Caret &at, Note note)
{
    ensureParagraph();
    if (note.id.isEmpty())
        note.id = nextNoteId();
    if (note.paragraphs.isEmpty())
        note.paragraphs.append(Paragraph());
    const Caret caret = clamp(at);
    CharFormat format = withoutMarks(paragraphs.at(caret.paragraph).formatAt(caret.offset));
    format.noteId = note.id;
    // A reference mark is superscript. Set as local formatting rather than
    // forced by the renderer, because a publication that wants its marks set
    // on the line — some do — must be able to say so by selecting the mark and
    // turning it off, which is the same gesture as for any other character.
    format.position = Position::Superscript;
    insertInParagraph(caret.paragraph, caret.offset, QString(noteMark()), format);
    notes.append(note);
    return {caret.paragraph, caret.offset + 1};
}

bool Story::removeNote(const QString &noteId)
{
    bool found = false;
    for (int i = notes.size() - 1; i >= 0; --i)
        if (notes.at(i).id == noteId) {
            notes.removeAt(i);
            found = true;
        }
    const Caret at = noteMarkOf(noteId);
    if (at.paragraph >= 0) {
        remove(Range(at, Caret{at.paragraph, at.offset + 1}));
        found = true;
    }
    return found;
}

const Note *Story::note(const QString &noteId) const
{
    for (const Note &note : notes)
        if (note.id == noteId)
            return &note;
    return nullptr;
}

bool Story::setNote(const Note &note)
{
    for (Note &existing : notes)
        if (existing.id == note.id) {
            existing = note;
            if (existing.paragraphs.isEmpty())
                existing.paragraphs.append(Paragraph());
            return true;
        }
    return false;
}

Caret Story::noteMarkOf(const QString &noteId) const
{
    for (int index = 0; index < paragraphs.size(); ++index) {
        int at = 0;
        for (const Run &run : paragraphs.at(index).runs) {
            if (run.format.noteId && *run.format.noteId == noteId)
                return {index, at};
            at += run.length;
        }
    }
    return {-1, 0};
}

QStringList Story::noteIdsInFlowOrder() const
{
    QStringList ids;
    for (const Paragraph &paragraph : paragraphs)
        for (const Run &run : paragraph.runs) {
            if (!run.format.noteId || run.format.noteId->isEmpty())
                continue;
            if (!note(*run.format.noteId))
                continue; // a mark whose note has gone: not a note
            ids << *run.format.noteId;
        }
    return ids;
}

QString Story::nextNoteId() const
{
    // The number rather than a UUID: a note id goes into the file and into
    // every run that marks it, and "note-7" is something a person reading a
    // `.pagc` can follow back to the seventh note.
    int next = notes.size() + 1;
    const auto taken = [this](const QString &candidate) {
        for (const Note &note : notes)
            if (note.id == candidate)
                return true;
        return false;
    };
    QString candidate = QStringLiteral("note-%1").arg(next);
    while (taken(candidate))
        candidate = QStringLiteral("note-%1").arg(++next);
    return candidate;
}

int Story::pruneNotes()
{
    QSet<QString> marked;
    for (const Paragraph &paragraph : paragraphs)
        for (const Run &run : paragraph.runs)
            if (run.format.noteId && !run.format.noteId->isEmpty())
                marked.insert(*run.format.noteId);
    int removed = 0;
    for (int i = notes.size() - 1; i >= 0; --i) {
        if (marked.contains(notes.at(i).id))
            continue;
        notes.removeAt(i);
        ++removed;
    }
    return removed;
}

void Story::addFrame(const QString &frameId, int position)
{
    if (frameId.isEmpty() || frames.contains(frameId))
        return;
    if (position < 0 || position >= frames.size())
        frames.append(frameId);
    else
        frames.insert(position, frameId);
}

void Story::removeFrame(const QString &frameId)
{
    frames.removeAll(frameId);
}

void Story::moveFrame(const QString &frameId, int to)
{
    const int from = frames.indexOf(frameId);
    if (from < 0)
        return;
    frames.move(from, qBound(0, to, frames.size() - 1));
}

Story Story::fromPlainText(const QString &id, const QString &text)
{
    Story story;
    story.id = id;
    QString normalised = text;
    normalised.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    normalised.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QStringList lines = normalised.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        Paragraph paragraph;
        paragraph.text = line;
        paragraph.normalise();
        story.paragraphs.append(paragraph);
    }
    if (story.paragraphs.isEmpty())
        story.paragraphs.append(Paragraph());
    return story;
}

QJsonObject Story::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("id")] = id;
    if (!frames.isEmpty()) {
        QJsonArray array;
        for (const QString &frame : frames)
            array.append(frame);
        o[QStringLiteral("frames")] = array;
    }
    if (autofit != Autofit::None)
        o[QStringLiteral("autofit")] = autofitToken(autofit);
    if (!qFuzzyCompare(fitScale, 100.0))
        o[QStringLiteral("fitScale")] = fitScale;
    if (baseStyle != QLatin1String("Normal"))
        o[QStringLiteral("baseStyle")] = baseStyle;
    if (!notes.isEmpty()) {
        QJsonArray written;
        for (const Note &note : notes)
            written.append(note.toJson());
        o[QStringLiteral("notes")] = written;
    }
    QJsonArray array;
    for (const Paragraph &paragraph : paragraphs)
        array.append(paragraph.toJson());
    o[QStringLiteral("paragraphs")] = array;
    return o;
}

Story Story::fromJson(const QJsonObject &o)
{
    Story story;
    story.id = o.value(QStringLiteral("id")).toString();
    const QJsonArray frames = o.value(QStringLiteral("frames")).toArray();
    for (const QJsonValue &value : frames)
        story.frames << value.toString();
    story.autofit = autofitFromToken(o.value(QStringLiteral("autofit")).toString());
    story.fitScale = o.value(QStringLiteral("fitScale")).toDouble(100.0);
    story.baseStyle = o.value(QStringLiteral("baseStyle")).toString(QStringLiteral("Normal"));
    const QJsonArray notes = o.value(QStringLiteral("notes")).toArray();
    for (const QJsonValue &value : notes)
        story.notes.append(Note::fromJson(value.toObject()));
    const QJsonArray array = o.value(QStringLiteral("paragraphs")).toArray();
    for (const QJsonValue &value : array)
        story.paragraphs.append(Paragraph::fromJson(value.toObject()));
    if (story.paragraphs.isEmpty())
        story.paragraphs.append(Paragraph());
    return story;
}

} // namespace Text

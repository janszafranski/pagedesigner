#include "TextEditor.h"

#include "../Tokens.h"
#include "../doc/UndoStack.h"
#include "../text/SpellChecker.h"

#include <QApplication>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QTextBoundaryFinder>

using Doc::PageObject;

namespace {

/** The clipboard format Copy puts the runs in, beside the plain text. */
constexpr const char *kFormattedTextMime = "application/x-pagedesigner-text";

QColor token(const char *name, const QColor &fallback)
{
    const QColor c = Tokens::colour(QLatin1String(name));
    return c.isValid() ? c : fallback;
}

/** The start of the word @a offset is in, and the end of it — Ctrl+Left and
 *  Ctrl+Right, and what a double-click selects. Unicode word boundaries, so
 *  `don't` is one word. */
int wordStart(const QString &text, int offset)
{
    if (text.isEmpty())
        return 0;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    finder.setPosition(qBound(0, offset, text.size()));
    if (finder.toPreviousBoundary() < 0)
        return 0;
    return finder.position();
}

int wordEnd(const QString &text, int offset)
{
    if (text.isEmpty())
        return 0;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    finder.setPosition(qBound(0, offset, text.size()));
    if (finder.toNextBoundary() < 0)
        return text.size();
    return finder.position();
}

/** A letter of a word, for Ctrl+Left and Ctrl+Right: letters, digits and the
 *  apostrophes inside "don't" — DesignCraft's `is_word`
 *  (crates/engine/src/cmd/text/caret.rs). */
bool isWordCharacter(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('\'') || c == QChar(0x2019);
}

/** Where Ctrl+Left stops: the start of the word the caret is in, or of the
 *  word before it when it is already at one. Unlike `wordStart()`, a run of
 *  spaces is not a stop of its own (JAN-1055: from the start of "world" in
 *  "Hello world" it went to the space, and selected " world"). */
int previousWordStop(const QString &text, int offset)
{
    int at = qBound(0, offset, int(text.size()));
    while (at > 0 && !isWordCharacter(text.at(at - 1)))
        --at;
    while (at > 0 && isWordCharacter(text.at(at - 1)))
        --at;
    return at;
}

/** Where Ctrl+Right stops: the start of the next word, past the end of this
 *  one and the spaces after it — what every text box on Windows and Linux
 *  does, PhotoCraft's `next_word_start` included. The end of the paragraph
 *  when there is no next word. */
int nextWordStop(const QString &text, int offset)
{
    const int size = int(text.size());
    int at = qBound(0, offset, size);
    while (at < size && isWordCharacter(text.at(at)))
        ++at;
    while (at < size && !isWordCharacter(text.at(at)))
        ++at;
    return at;
}

} // namespace

TextEditor::TextEditor(TextEditorHost *host, QObject *parent)
    : QObject(parent)
    , m_host(host)
{
    // The caret blinks at the platform's own rate so it looks like every other
    // caret on the desktop.
    m_blink.setInterval(QApplication::cursorFlashTime() / 2);
    connect(&m_blink, &QTimer::timeout, this, [this] {
        m_blinkOn = !m_blinkOn;
        if (m_host)
            m_host->repaintStory();
    });
}

Doc::Publication *TextEditor::publication() const
{
    return m_host ? m_host->publication() : nullptr;
}

const Text::Story *TextEditor::story() const
{
    Doc::Publication *doc = publication();
    return doc ? doc->story(m_storyId) : nullptr;
}

const Text::Result *TextEditor::result() const
{
    if (!m_host || m_storyId.isEmpty())
        return nullptr;
    return m_host->storyFlow(m_storyId);
}

bool TextEditor::begin(const QString &frameId)
{
    Doc::Publication *doc = publication();
    if (!doc)
        return false;
    const PageObject *frame = doc->object(frameId);
    if (!frame || !Doc::isTextual(frame->type) || frame->locked)
        return false;
    if (frame->field != Doc::Field::None)
        return false;
    if (frame->storyId.isEmpty() || !doc->story(frame->storyId))
        return false;

    if (m_storyId == frame->storyId && m_frameId == frameId)
        return true;
    end();

    m_frameId = frameId;
    m_storyId = frame->storyId;
    // The caret starts at the end of the part of the story this frame shows —
    // not at the end of the story, which may be several pages away.
    const Text::Result &laid = doc->layoutFor(m_storyId);
    const Text::FrameResult *mine = laid.frame(frameId);
    m_caret = mine ? mine->to : doc->story(m_storyId)->end();
    m_anchor = m_caret;
    m_hasPending = false;
    m_blinkOn = true;
    m_blink.start();
    Q_EMIT changed();
    return true;
}

bool TextEditor::beginStory(const QString &storyId, const Text::Caret &at, const QString &frameId)
{
    Doc::Publication *doc = publication();
    const Text::Story *target = doc ? doc->story(storyId) : nullptr;
    if (!target)
        return false;
    if (m_storyId != storyId)
        end();

    m_frameId = frameId;
    m_storyId = storyId;
    m_caret = target->clamp(at);
    m_anchor = m_caret;
    m_hasPending = false;
    m_blinkOn = true;
    m_blink.start();
    Q_EMIT changed();
    return true;
}

void TextEditor::end()
{
    if (m_storyId.isEmpty())
        return;
    m_storyId.clear();
    m_frameId.clear();
    m_hasPending = false;
    m_blink.stop();
    if (m_host && m_host->undoStack())
        m_host->undoStack()->breakMerge();
    Q_EMIT changed();
}

QString TextEditor::caretFrameId() const
{
    const Text::Result *laid = result();
    if (!laid)
        return m_frameId;
    QString frameId;
    if (!Text::caretRect(*laid, m_caret, &frameId).isEmpty() && !frameId.isEmpty())
        return frameId;
    return m_frameId;
}

void TextEditor::setCaret(const Text::Caret &caret, bool extend)
{
    const Text::Story *story = this->story();
    if (!story)
        return;
    m_caret = story->clamp(caret);
    if (!extend)
        m_anchor = m_caret;
    m_hasPending = false;
    breakTypingRun();
    m_blinkOn = true;
    m_blink.start();
    revealCaret();
    if (m_host)
        m_host->repaintStory();
    Q_EMIT changed();
}

void TextEditor::breakTypingRun()
{
    m_goalAlong = -1.0;
    // Typing merges into one undo entry, Returns and all — but only while the
    // caret is where the typing left it. Moving it starts a new run, so Ctrl+Z
    // takes back what was typed *there* and not everything typed since the
    // text was opened (JAN-1055). `edit()` moves the caret itself and does
    // not come through here, which is what keeps a burst of typing one entry.
    if (m_host && m_host->undoStack())
        m_host->undoStack()->breakMerge();
}

void TextEditor::setSelection(const Text::Range &range)
{
    const Text::Story *story = this->story();
    if (!story)
        return;
    m_anchor = story->clamp(range.from);
    m_caret = story->clamp(range.to);
    m_hasPending = false;
    breakTypingRun();
    if (m_host)
        m_host->repaintStory();
    Q_EMIT changed();
}

QString TextEditor::frameAt(const QPointF &pagePoint) const
{
    return m_host ? m_host->storyFrameAt(m_storyId, pagePoint) : QString();
}

bool TextEditor::clickAt(const QPointF &pagePoint, bool extend)
{
    const Text::Result *laid = result();
    if (!laid)
        return false;
    const QString frameId = frameAt(pagePoint);
    if (frameId.isEmpty())
        return false;
    m_dragging = true;
    setCaret(Text::caretAt(*laid, frameId, pagePoint), extend);
    return true;
}

void TextEditor::dragTo(const QPointF &pagePoint)
{
    if (!m_dragging)
        return;
    const Text::Result *laid = result();
    if (!laid)
        return;
    const QString frameId = frameAt(pagePoint);
    // Dragging out of the frame still selects: the nearest line in any of the
    // story's frames is what the pointer is pointing at.
    const Text::Caret at = frameId.isEmpty() ? Text::nearestCaret(*laid, pagePoint)
                                             : Text::caretAt(*laid, frameId, pagePoint);
    setCaret(at, true);
}

void TextEditor::selectWordAt(const QPointF &pagePoint)
{
    const Text::Result *laid = result();
    const Text::Story *story = this->story();
    if (!laid || !story)
        return;
    const QString frameId = frameAt(pagePoint);
    if (frameId.isEmpty())
        return;
    const Text::Caret at = Text::caretAt(*laid, frameId, pagePoint);
    const QString &text = story->paragraphs.at(at.paragraph).text;
    setSelection(Text::Range(Text::Caret{at.paragraph, wordStart(text, at.offset)},
                             Text::Caret{at.paragraph, wordEnd(text, at.offset)}));
    m_dragging = false;
}

void TextEditor::selectParagraphAt(const QPointF &pagePoint)
{
    const Text::Result *laid = result();
    const Text::Story *story = this->story();
    if (!laid || !story)
        return;
    const QString frameId = frameAt(pagePoint);
    if (frameId.isEmpty())
        return;
    const Text::Caret at = Text::caretAt(*laid, frameId, pagePoint);
    setSelection(Text::Range(Text::Caret{at.paragraph, 0},
                             Text::Caret{at.paragraph,
                                         story->paragraphs.at(at.paragraph).length()}));
    m_dragging = false;
}

bool TextEditor::isInSelection(const QPointF &pagePoint) const
{
    const Text::Result *laid = result();
    if (!laid || !hasSelection())
        return false;
    const QString frameId = frameAt(pagePoint);
    if (frameId.isEmpty())
        return false;
    for (const QRectF &rect : Text::selectionRects(*laid, selection(), frameId))
        if (rect.adjusted(-1, -1, 1, 1).contains(pagePoint))
            return true;
    return false;
}

bool TextEditor::dropTextAt(const QPointF &pagePoint, bool copy)
{
    const Text::Result *laid = result();
    const Text::Story *current = story();
    if (!laid || !current || !hasSelection())
        return false;
    const QString frameId = frameAt(pagePoint);
    if (frameId.isEmpty())
        return false;

    const Text::Range range = selection();
    const Text::Caret target = Text::caretAt(*laid, frameId, pagePoint);
    const int from = current->toOffset(range.from);
    const int to = current->toOffset(range.to);
    int at = current->toOffset(target);
    if (at >= from && at <= to)
        return false; // dropped on itself

    const QString moved = current->textOf(range);
    // Moving out of the middle of a story shifts everything after it, so the
    // drop point is corrected before the removal rather than after it: the
    // alternative is an off-by-the-length-of-the-selection bug that only
    // shows up when dragging text forwards.
    if (!copy && at > to)
        at -= (to - from);

    edit(
        [&](Text::Story &story) {
            if (!copy)
                story.remove(Text::Range(story.fromOffset(from), story.fromOffset(to)));
            return story.insert(story.fromOffset(at), moved);
        },
        copy ? QStringLiteral("Copy Text") : QStringLiteral("Move Text"));
    return true;
}

void TextEditor::selectAll()
{
    const Text::Story *story = this->story();
    if (!story)
        return;
    setSelection(Text::Range(story->begin(), story->end()));
}

// ------------------------------------------------------------------ editing ---

void TextEditor::edit(const std::function<Text::Caret(Text::Story &)> &body, const QString &what,
                      const QString &mergeKey)
{
    Doc::Publication *doc = publication();
    const Text::Story *current = story();
    if (!doc || !current)
        return;
    Doc::UndoStack *undo = m_host ? m_host->undoStack() : nullptr;

    Text::Story copy = *current;
    const Text::Caret after = body(copy);

    if (undo)
        undo->begin();
    doc->setStory(copy);
    m_caret = copy.clamp(after);
    m_anchor = m_caret;
    m_goalAlong = -1.0;
    afterChange();
    if (undo)
        undo->commit(what, mergeKey);

    m_hasPending = false;
    m_blinkOn = true;
    m_blink.start();
    revealCaret();
    if (m_host)
        m_host->repaintStory();
    Q_EMIT changed();
}

void TextEditor::afterChange()
{
    Doc::Publication *doc = publication();
    if (!doc || m_storyId.isEmpty())
        return;
    // Autofit and X9's auto-flowing frames both react to the text changing,
    // and an anchored object follows the line it is anchored to. All three are
    // part of the same edit, so they go inside the undo entry.
    doc->applyAutofit(m_storyId);
    doc->placeAnchoredObjects(m_storyId);
}

void TextEditor::insertText(const QString &text)
{
    if (text.isEmpty())
        return;
    const Text::Range range = selection();
    const bool hadPending = m_hasPending;
    const Text::CharFormat pending = m_pending;
    edit(
        [&](Text::Story &story) {
            if (hadPending) {
                const Text::Caret at =
                    range.isEmpty() ? story.clamp(range.from) : story.remove(range);
                return story.insert(at, text, &pending);
            }
            return story.replace(range, text);
        },
        QStringLiteral("Type Text"), QStringLiteral("type:") + m_storyId);
}

QString TextEditor::insertNote(bool endnote, const QVector<Text::Paragraph> &paragraphs)
{
    if (!isActive())
        return QString();
    const Text::Story *current = story();
    if (!current)
        return QString();

    Text::Note note;
    note.id = current->nextNoteId();
    note.kind = endnote ? Text::NoteKind::Endnote : Text::NoteKind::Footnote;
    note.paragraphs = paragraphs;
    if (note.paragraphs.isEmpty())
        note.paragraphs.append(Text::Paragraph());

    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            // A selection is replaced, as every other insertion replaces one:
            // the mark goes where the text the user was pointing at was.
            Text::Caret at = range.isEmpty() ? story.clamp(range.from) : story.remove(range);
            return story.insertNote(at, note);
        },
        endnote ? QStringLiteral("Insert Endnote") : QStringLiteral("Insert Footnote"));
    return note.id;
}

bool TextEditor::setNoteText(const QString &noteId, const QVector<Text::Paragraph> &paragraphs)
{
    const Text::Story *current = story();
    if (!current || !current->note(noteId))
        return false;
    Text::Note note = *current->note(noteId);
    note.paragraphs = paragraphs;
    if (note.paragraphs.isEmpty())
        note.paragraphs.append(Text::Paragraph());
    const Text::Caret where = m_caret;
    edit([&](Text::Story &story) {
            story.setNote(note);
            return story.clamp(where);
        },
        QStringLiteral("Edit Note"));
    return true;
}

QString TextEditor::noteAtCaret() const
{
    const Text::Story *current = story();
    if (!current || current->notes.isEmpty())
        return QString();
    const Text::Caret at = current->clamp(m_caret);
    const Text::Paragraph &paragraph = current->paragraphs.at(at.paragraph);
    // The character the caret is on, and the one before it: a caret typed
    // straight after a mark is "on" that mark as far as Edit Note is
    // concerned, which is the same rule Ctrl+B follows for bold.
    for (const int offset : {at.offset, at.offset - 1}) {
        if (offset < 0 || offset >= paragraph.length())
            continue;
        if (paragraph.text.at(offset) != Text::noteMark())
            continue;
        const Text::CharFormat format = paragraph.formatAt(offset);
        if (format.noteId && current->note(*format.noteId))
            return *format.noteId;
    }
    return QString();
}

void TextEditor::insertSpecial(QChar character)
{
    insertText(QString(character));
}

void TextEditor::deleteSelection()
{
    if (!hasSelection())
        return;
    const Text::Range range = selection();
    edit([&](Text::Story &story) { return story.remove(range); },
         QStringLiteral("Delete Text"));
}

void TextEditor::applyCharFormat(const Text::CharFormat &format, const QString &what)
{
    if (format.isEmpty())
        return;
    if (!hasSelection()) {
        // No selection: the formatting arms itself for the next character
        // typed, which is what Ctrl+B in the middle of a word has to do.
        m_pending = (m_hasPending ? m_pending : shownCharFormat()).mergedWith(format);
        m_hasPending = true;
        Q_EMIT changed();
        return;
    }
    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            story.applyCharFormat(range, format);
            return range.to;
        },
        what);
    setSelection(range);
}

void TextEditor::applyParaFormat(const Text::ParaFormat &format, const QString &what)
{
    if (format.isEmpty())
        return;
    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            story.applyParaFormat(range, format);
            return m_caret;
        },
        what);
    if (!range.isEmpty())
        setSelection(range);
}

void TextEditor::setParagraphStyle(const QString &style)
{
    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            story.setParagraphStyle(range, style);
            return m_caret;
        },
        QStringLiteral("Apply Paragraph Style"));
    if (!range.isEmpty())
        setSelection(range);
}

void TextEditor::setCharacterStyle(const QString &style)
{
    Text::CharFormat format;
    format.charStyle = style;
    applyCharFormat(format, QStringLiteral("Apply Character Style"));
}

void TextEditor::clearFormatting()
{
    const Text::Story *current = story();
    if (!current)
        return;
    Text::Range range = selection();
    if (range.isEmpty())
        range = Text::Range(Text::Caret{m_caret.paragraph, 0},
                            Text::Caret{m_caret.paragraph,
                                        current->paragraphs.at(m_caret.paragraph).length()});
    edit(
        [&](Text::Story &story) {
            story.clearCharFormat(range);
            for (int index : story.paragraphsIn(range))
                story.paragraphs[index].format = Text::ParaFormat();
            return m_caret;
        },
        QStringLiteral("Clear Formatting"));
}

void TextEditor::reapplyStyle()
{
    const Text::Story *current = story();
    if (!current)
        return;
    Text::Range range = selection();
    if (range.isEmpty())
        range = Text::Range(Text::Caret{m_caret.paragraph, 0},
                            Text::Caret{m_caret.paragraph,
                                        current->paragraphs.at(m_caret.paragraph).length()});
    const QString style = current->paragraphs.at(range.from.paragraph).style;
    edit(
        [&](Text::Story &story) {
            story.clearCharFormat(range);
            for (int index : story.paragraphsIn(range)) {
                story.paragraphs[index].format = Text::ParaFormat();
                story.paragraphs[index].style = style;
            }
            return m_caret;
        },
        QStringLiteral("Reapply Style"));
}

bool TextEditor::defineStyleFromSelection(const QString &name, Text::StyleKind kind)
{
    Doc::Publication *doc = publication();
    const Text::Story *current = story();
    if (!doc || !current || name.isEmpty())
        return false;

    Text::Style style;
    style.name = name;
    style.kind = kind;
    if (kind == Text::StyleKind::Paragraph) {
        // Based on the style the selection already has, so the new style says
        // only how it differs — which is the whole value of a based-on chain.
        style.basedOn = shownParagraphStyle();
        if (style.basedOn == name)
            style.basedOn.clear();
        style.paragraph = shownParaFormat();
        style.nextStyle = style.basedOn.isEmpty() ? QString() : style.basedOn;
    }
    style.character = shownCharFormat();
    style.character.charStyle.reset();

    Doc::UndoStack *undo = m_host ? m_host->undoStack() : nullptr;
    if (undo)
        undo->begin();
    Text::StyleSheet sheet = doc->textStyles();
    if (!sheet.setStyle(style)) {
        if (undo)
            undo->abandon();
        return false;
    }
    doc->setTextStyles(sheet);
    // And apply it, dropping the local formatting it was made out of: a style
    // that leaves the overrides behind it looks identical and behaves nothing
    // like the thing it was made from.
    const Text::Range range = selection();
    Text::Story copy = *current;
    if (kind == Text::StyleKind::Paragraph) {
        copy.setParagraphStyle(range, name);
        copy.clearCharFormat(range);
        for (int index : copy.paragraphsIn(range))
            copy.paragraphs[index].format = Text::ParaFormat();
    } else {
        copy.clearCharFormat(range);
        Text::CharFormat applied;
        applied.charStyle = name;
        copy.applyCharFormat(range, applied);
    }
    doc->setStory(copy);
    afterChange();
    if (undo)
        undo->commit(QStringLiteral("Define Text Style"));
    Q_EMIT changed();
    return true;
}

bool TextEditor::updateStyleFromSelection(const QString &name)
{
    Doc::Publication *doc = publication();
    const Text::Story *current = story();
    if (!doc || !current)
        return false;
    const Text::Style *existing = doc->textStyles().style(name);
    if (!existing)
        return false;

    // What the selection looks like now, as the style's own definition: the
    // resolved formatting minus what the style's base already says, so the
    // chain is kept rather than flattened.
    Text::Style style = *existing;
    const Text::ResolvedChar base = doc->textStyles().resolveStyleChar(existing->basedOn);
    Text::CharFormat character;
    const Text::ResolvedChar resolved = resolvedCharFormat();
    if (resolved.family != base.family)
        character.family = resolved.family;
    if (!qFuzzyCompare(resolved.size, base.size))
        character.size = resolved.size;
    if (resolved.bold != base.bold)
        character.bold = resolved.bold;
    if (resolved.italic != base.italic)
        character.italic = resolved.italic;
    if (resolved.underline != base.underline)
        character.underline = resolved.underline;
    if (resolved.colour != base.colour)
        character.colour = resolved.colour;
    if (!qFuzzyCompare(resolved.tracking + 1.0, base.tracking + 1.0))
        character.tracking = resolved.tracking;
    style.character = character;
    if (style.kind == Text::StyleKind::Paragraph)
        style.paragraph = shownParaFormat();

    Doc::UndoStack *undo = m_host ? m_host->undoStack() : nullptr;
    if (undo)
        undo->begin();
    Text::StyleSheet sheet = doc->textStyles();
    if (!sheet.setStyle(style)) {
        if (undo)
            undo->abandon();
        return false;
    }
    doc->setTextStyles(sheet);
    // The local formatting the update was derived from goes, or the paragraph
    // would carry it twice and editing the style would appear to do nothing.
    Text::Range range = selection();
    if (range.isEmpty())
        range = Text::Range(Text::Caret{m_caret.paragraph, 0},
                            Text::Caret{m_caret.paragraph,
                                        current->paragraphs.at(m_caret.paragraph).length()});
    Text::Story copy = *current;
    copy.clearCharFormat(range);
    if (style.kind == Text::StyleKind::Paragraph)
        for (int index : copy.paragraphsIn(range))
            copy.paragraphs[index].format = Text::ParaFormat();
    doc->setStory(copy);
    afterChange();
    if (undo)
        undo->commit(QStringLiteral("Update Text Style"));
    Q_EMIT changed();
    return true;
}

void TextEditor::changeListLevel(int delta)
{
    const Text::ResolvedPara para = resolvedParaFormat();
    Text::ParaFormat format;
    format.listLevel = qBound(0, para.listLevel + delta, 8);
    applyParaFormat(format, delta > 0 ? QStringLiteral("Increase List Level")
                                      : QStringLiteral("Decrease List Level"));
}

void TextEditor::setList(Text::ListKind kind)
{
    Text::ParaFormat format;
    switch (kind) {
    case Text::ListKind::Bullet:
        format.list = Text::ListFormat::bullets();
        break;
    case Text::ListKind::Number:
        format.list = Text::ListFormat::numbers();
        break;
    case Text::ListKind::None:
        format.list = Text::ListFormat();
        break;
    }
    format.listLevel = 0;
    applyParaFormat(format, QStringLiteral("Bullets and Numbering"));
}

void TextEditor::copy() const
{
    const Text::Story *current = story();
    if (!current || !hasSelection())
        return;
    // The plain text for everything else on the desktop, and beside it the
    // runs with their letter formatting, so Paste inside PAGE keeps the bold
    // and the colour and Paste Unformatted Text has something to leave out
    // (JAN-1143). The slice is the story with what is outside the selection
    // taken away, which keeps the runs exactly as they were.
    const Text::Range range = selection();
    Text::Story slice = *current;
    slice.remove(Text::Range(range.to, slice.end()));
    slice.remove(Text::Range(slice.begin(), range.from));
    QJsonArray paragraphs;
    for (const Text::Paragraph &paragraph : std::as_const(slice.paragraphs))
        paragraphs.append(paragraph.toJson());
    auto *data = new QMimeData;
    const QString text = current->textOf(range);
    data->setText(text);
    data->setData(QLatin1String(kFormattedTextMime),
                  QJsonDocument(QJsonObject{{QStringLiteral("text"), text},
                                            {QStringLiteral("paragraphs"), paragraphs}})
                          .toJson(QJsonDocument::Compact));
    QApplication::clipboard()->setMimeData(data);
}

void TextEditor::cut()
{
    copy();
    deleteSelection();
}

void TextEditor::paste()
{
    // Formatted only when the runs on the clipboard are the ones PAGE put
    // there with the text that is still on it; anything copied since, from
    // anywhere, is plain text.
    const QMimeData *data = QApplication::clipboard()->mimeData();
    if (!data)
        return;
    const QJsonObject formatted =
            QJsonDocument::fromJson(data->data(QLatin1String(kFormattedTextMime))).object();
    if (formatted.isEmpty() || formatted.value(QStringLiteral("text")).toString() != data->text()) {
        pasteUnformatted(QStringLiteral("Paste Text"));
        return;
    }
    QVector<Text::Paragraph> paragraphs;
    for (const QJsonValue &value : formatted.value(QStringLiteral("paragraphs")).toArray())
        paragraphs.append(Text::Paragraph::fromJson(value.toObject()));
    if (paragraphs.isEmpty())
        return;
    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            Text::Caret at = range.isEmpty() ? story.clamp(range.from) : story.remove(range);
            for (int i = 0; i < paragraphs.size(); ++i) {
                if (i > 0)
                    at = story.splitParagraph(at);
                const Text::Paragraph &paragraph = paragraphs.at(i);
                int from = 0;
                for (const Text::Run &run : paragraph.runs) {
                    QString piece = paragraph.text.mid(from, run.length);
                    from += run.length;
                    // An anchored object or a note mark is a position in its
                    // own story; a copy of the character is not a copy of it.
                    piece.remove(Text::objectReplacement());
                    piece.remove(Text::noteMark());
                    if (!piece.isEmpty())
                        at = story.insert(at, piece, &run.format);
                }
            }
            return at;
        },
        QStringLiteral("Paste Text"));
}

void TextEditor::pasteUnformatted(const QString &what)
{
    const QString text = QApplication::clipboard()->text();
    if (text.isEmpty())
        return;
    const Text::Range range = selection();
    edit(
        [&](Text::Story &story) {
            const Text::Caret at = range.isEmpty() ? story.clamp(range.from)
                                                   : story.remove(range);
            return story.insert(at, text);
        },
        what);
}

void TextEditor::insertParagraph(bool above)
{
    const Text::Story *current = story();
    if (!current)
        return;
    const Text::Range range = selection();
    const int paragraph = above ? range.from.paragraph : range.to.paragraph;
    edit(
        [&](Text::Story &story) {
            if (above) {
                story.splitParagraph(Text::Caret{paragraph, 0});
                return Text::Caret{paragraph, 0};
            }
            const Text::Caret end{paragraph, story.paragraphs.at(paragraph).length()};
            return story.splitParagraph(end);
        },
        above ? QStringLiteral("Insert Paragraph Above")
              : QStringLiteral("Insert Paragraph Below"));
}

QVector<QPair<QString, QRectF>> TextEditor::selectionRects() const
{
    QVector<QPair<QString, QRectF>> out;
    const Text::Result *laid = result();
    if (!laid || !hasSelection())
        return out;
    for (const Text::FrameResult &frame : laid->frames) {
        if (frame.lines.isEmpty())
            continue;
        for (const QRectF &rect : Text::selectionRects(*laid, selection(), frame.frameId))
            out.append({frame.frameId, rect});
    }
    return out;
}

// ------------------------------------------------------------- what is shown ---

Text::CharFormat TextEditor::shownCharFormat() const
{
    if (m_hasPending)
        return m_pending;
    const Text::Story *current = story();
    return current ? current->charFormatOf(selection()) : Text::CharFormat();
}

Text::ParaFormat TextEditor::shownParaFormat() const
{
    const Text::Story *current = story();
    return current ? current->paraFormatOf(selection()) : Text::ParaFormat();
}

QString TextEditor::shownParagraphStyle() const
{
    const Text::Story *current = story();
    if (!current)
        return {};
    const QString style = current->styleOf(selection());
    return style.isEmpty() ? current->baseStyle : style;
}

Text::ResolvedChar TextEditor::resolvedCharFormat() const
{
    Doc::Publication *doc = publication();
    const Text::Story *current = story();
    if (!doc || !current)
        return {};
    const Text::Caret at = current->clamp(selection().from);
    return doc->textStyles().resolve(*current, current->paragraphs.at(at.paragraph),
                                     shownCharFormat());
}

Text::ResolvedPara TextEditor::resolvedParaFormat() const
{
    Doc::Publication *doc = publication();
    const Text::Story *current = story();
    if (!doc || !current)
        return {};
    const Text::Caret at = current->clamp(selection().from);
    return doc->textStyles().resolve(*current, current->paragraphs.at(at.paragraph));
}

QRectF TextEditor::caretRect() const
{
    const Text::Result *laid = result();
    if (!laid)
        return {};
    return Text::caretRect(*laid, m_caret);
}

// -------------------------------------------------------------- the keyboard ---

bool TextEditor::keyPress(QKeyEvent *event)
{
    const Text::Story *current = story();
    if (!current)
        return false;

    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    const bool control = event->modifiers().testFlag(Qt::ControlModifier);
    const bool alt = event->modifiers().testFlag(Qt::AltModifier);

    switch (event->key()) {
    case Qt::Key_Left: {
        Text::Caret at = m_caret;
        if (control) {
            at.offset = previousWordStop(current->paragraphs.at(at.paragraph).text, at.offset);
            if (at == m_caret && at.paragraph > 0) {
                --at.paragraph;
                at.offset = current->paragraphs.at(at.paragraph).length();
            }
        } else if (at.offset > 0) {
            --at.offset;
        } else if (at.paragraph > 0) {
            --at.paragraph;
            at.offset = current->paragraphs.at(at.paragraph).length();
        }
        setCaret(at, shift);
        return true;
    }
    case Qt::Key_Right: {
        Text::Caret at = m_caret;
        const int length = current->paragraphs.at(at.paragraph).length();
        if (control) {
            at.offset = nextWordStop(current->paragraphs.at(at.paragraph).text, at.offset);
            if (at == m_caret && at.paragraph + 1 < current->paragraphCount()) {
                ++at.paragraph;
                at.offset = 0;
            }
        } else if (at.offset < length) {
            ++at.offset;
        } else if (at.paragraph + 1 < current->paragraphCount()) {
            ++at.paragraph;
            at.offset = 0;
        }
        setCaret(at, shift);
        return true;
    }
    case Qt::Key_Up:
    case Qt::Key_Down: {
        const Text::Result *laid = result();
        if (!laid)
            return true;
        double goal = m_goalAlong;
        const Text::Caret to =
            Text::caretLineStep(*laid, m_caret, event->key() == Qt::Key_Down ? 1 : -1, &goal);
        setCaret(to, shift);
        m_goalAlong = goal;
        return true;
    }
    case Qt::Key_Home: {
        if (control) {
            setCaret(current->begin(), shift);
            return true;
        }
        // The start of the *line*, not of the paragraph — a wrapped paragraph
        // has several lines and Home goes to the start of the one you are on.
        const Text::Result *laid = result();
        const Text::Line *line = laid ? Text::lineFor(*laid, m_caret) : nullptr;
        setCaret(line ? Text::Caret{line->paragraph, line->start}
                      : Text::Caret{m_caret.paragraph, 0},
                 shift);
        return true;
    }
    case Qt::Key_End: {
        if (control) {
            setCaret(current->end(), shift);
            return true;
        }
        const Text::Result *laid = result();
        const Text::Line *line = laid ? Text::lineFor(*laid, m_caret) : nullptr;
        setCaret(line ? Text::Caret{line->paragraph, line->start + line->length}
                      : Text::Caret{m_caret.paragraph,
                                    current->paragraphs.at(m_caret.paragraph).length()},
                 shift);
        return true;
    }
    case Qt::Key_PageUp:
    case Qt::Key_PageDown: {
        const Text::Result *laid = result();
        if (!laid)
            return true;
        // A screenful, counted in lines, which is what a page key means in a
        // document whose pages are not the same thing as the viewport.
        const int lines = m_host ? qMax(1, m_host->storyPageStep()) : 1;
        double goal = m_goalAlong;
        const Text::Caret to = Text::caretLineStep(
            *laid, m_caret, event->key() == Qt::Key_PageDown ? lines : -lines, &goal);
        setCaret(to, shift);
        m_goalAlong = goal;
        return true;
    }

    case Qt::Key_Backspace: {
        // JAN-1150: Shift+Backspace selects all the text, and deletes nothing —
        // Jan's own shortcut, asked for alongside Ctrl+A.
        if (shift && !control && !alt) {
            selectAll();
            return true;
        }
        if (hasSelection()) {
            deleteSelection();
            return true;
        }
        Text::Caret from = m_caret;
        if (from.offset > 0) {
            // Ctrl+Backspace takes the word before the caret, as Ctrl+Left
            // walks to its start.
            from.offset = control
                ? previousWordStop(current->paragraphs.at(from.paragraph).text, from.offset)
                : from.offset - 1;
        } else if (from.paragraph > 0) {
            --from.paragraph;
            from.offset = current->paragraphs.at(from.paragraph).length();
        } else {
            return true;
        }
        const Text::Range range(from, m_caret);
        edit([&](Text::Story &story) { return story.remove(range); },
             QStringLiteral("Delete Text"), QStringLiteral("erase:") + m_storyId);
        return true;
    }
    case Qt::Key_Delete: {
        if (hasSelection()) {
            deleteSelection();
            return true;
        }
        Text::Caret to = m_caret;
        const int length = current->paragraphs.at(to.paragraph).length();
        if (to.offset < length) {
            // Ctrl+Delete takes the rest of the word and the space after it.
            to.offset = control ? nextWordStop(current->paragraphs.at(to.paragraph).text, to.offset)
                                : to.offset + 1;
        } else if (to.paragraph + 1 < current->paragraphCount()) {
            ++to.paragraph;
            to.offset = 0;
        } else {
            return true;
        }
        const Text::Range range(m_caret, to);
        edit([&](Text::Story &story) { return story.remove(range); },
             QStringLiteral("Delete Text"), QStringLiteral("erase:") + m_storyId);
        return true;
    }

    case Qt::Key_Return:
    case Qt::Key_Enter: {
        // Insert ▸ Break, in the mapping both guides give: "To flow text to
        // the next column (Column Break), frame (Frame Break) or page (Page
        // Break): Press Ctrl+Return, Alt+Return or Ctrl+Shift+Return,
        // respectively" (x9. 60, x5. 118). Ctrl+Shift is asked before Ctrl,
        // or the page break would never be reached.
        if (control && shift) {
            insertSpecial(Text::pageBreak());
            return true;
        }
        if (control) {
            insertSpecial(Text::columnBreak());
            return true;
        }
        if (alt) {
            insertSpecial(Text::frameBreak());
            return true;
        }
        if (shift) {
            // A soft return: the line ends, the paragraph does not. Serif
            // demonstrate it on an address — a return between the house
            // number and the street would make each line its own paragraph
            // and pay the paragraph spacing again on every one of them.
            insertSpecial(Text::lineBreak());
            return true;
        }
        const Text::Range range = selection();
        Doc::Publication *doc = publication();
        // The style the next paragraph takes: pressing Return at the end of a
        // Heading gives you Body, not another Heading (`X5` p. 136).
        QString next;
        if (doc) {
            const Text::Style *style = doc->textStyles().style(shownParagraphStyle());
            if (style && !style->nextStyle.isEmpty()
                && m_caret.offset >= current->paragraphs.at(m_caret.paragraph).length())
                next = style->nextStyle;
        }
        // The letters typed on the new line look like the ones before the
        // caret. An empty paragraph has no run to hold that, so it is armed as
        // the typing format -- without it a 28 pt headline's second line came
        // out at the 11 pt body default (JAN-1073). PhotoCraft gets the same
        // by keeping the break as a '\n' inside the styled runs
        // (`type_tool/editing.rs`).
        const bool hadPending = m_hasPending;
        Text::CharFormat carry = m_pending;
        bool emptyLine = false;
        edit(
            [&](Text::Story &story) {
                const Text::Caret at = range.isEmpty() ? story.clamp(range.from)
                                                       : story.remove(range);
                if (!hadPending)
                    carry = story.paragraphs.at(at.paragraph).formatAt(at.offset);
                const Text::Caret after = story.splitParagraph(at);
                if (!next.isEmpty())
                    story.paragraphs[after.paragraph].style = next;
                emptyLine = story.paragraphs.at(after.paragraph).text.isEmpty();
                return after;
            },
            // The same merge key as typing: a burst of typing is one undo
            // entry even when it has a Return in the middle of it, which is
            // what "typing a word is not twenty-six undo entries" means for
            // a sentence. Leaving the frame, or any other operation, ends the
            // run through UndoStack::breakMerge().
            QStringLiteral("New Paragraph"), QStringLiteral("type:") + m_storyId);
        if (emptyLine && !carry.isEmpty()) {
            m_pending = carry;
            m_hasPending = true;
            Q_EMIT changed();
        }
        return true;
    }

    case Qt::Key_Tab:
        if (control)
            return false;
        insertText(QStringLiteral("\t"));
        return true;

    case Qt::Key_A:
        if (control) {
            selectAll();
            return true;
        }
        break;
    case Qt::Key_C:
        if (control) {
            copy();
            return true;
        }
        break;
    case Qt::Key_X:
        if (control) {
            cut();
            return true;
        }
        break;
    case Qt::Key_V:
        if (control) {
            paste();
            return true;
        }
        break;
    default:
        break;
    }

    // An ordinary character. Control and Alt chords are not text, and go back
    // to the window so the menus' shortcuts still work with a caret in a
    // frame.
    const QString typed = event->text();
    if (typed.isEmpty() || control || event->modifiers().testFlag(Qt::AltModifier))
        return false;
    if (typed.at(0).isPrint() || typed.at(0) == QLatin1Char('\t')) {
        insertText(typed);

        // AutoCorrect, after the character that ended a word. Ours and not a
        // dictionary's: it turns `--` into an en dash and `(c)` into ©, which
        // is typography rather than spelling.
        if (!typed.at(0).isLetterOrNumber()) {
            const Text::Story *updated = story();
            if (!updated)
                return true;
            const QString &line = updated->paragraphs.at(m_caret.paragraph).text;
            const int end = m_caret.offset - 1;
            if (end > 0) {
                const int start = wordStart(line, end);
                const QString word = line.mid(start, end - start);
                const QString corrected = Text::SpellChecker::autoCorrect(word);
                if (!corrected.isEmpty() && corrected != word) {
                    const Text::Range range(Text::Caret{m_caret.paragraph, start},
                                            Text::Caret{m_caret.paragraph, end});
                    edit(
                        [&](Text::Story &story) {
                            const Text::Caret at = story.remove(range);
                            return story.insert(at, corrected);
                        },
                        QStringLiteral("AutoCorrect"),
                        QStringLiteral("type:") + m_storyId);
                    setCaret(Text::Caret{m_caret.paragraph, m_caret.offset + 1});
                }
            }
        }
        return true;
    }
    return false;
}

// --------------------------------------------------------------- the drawing ---

void TextEditor::revealCaret()
{
    if (!m_host)
        return;
    // Which frame the caret has walked into is a question about the flow, so
    // it is answered here. *Going* there is a question about the surface —
    // the page scrolls and changes page, the Story Editor's galley only
    // scrolls — so that is the host's.
    const Text::Result *laid = result();
    QString frameId;
    if (laid && !Text::caretRect(*laid, m_caret, &frameId).isEmpty() && !frameId.isEmpty())
        m_frameId = frameId;
    m_host->revealStoryCaret(m_storyId, m_caret);
}

QTransform TextEditor::frameTransform(const QString &frameId) const
{
    const Doc::Publication *doc = publication();
    const Doc::PageObject *o = doc ? doc->object(frameId) : nullptr;
    return o ? o->transform() : QTransform();
}

void TextEditor::paintOver(QPainter &p, const Render::Options &options, int pageIndex) const
{
    Doc::Publication *doc = publication();
    const Text::Result *laid = result();
    if (!doc || !laid)
        return;

    // The highlight is a translucent wash laid *over* the letters (JAN-1150).
    // It used to go under the page's objects, so any frame with a fill of its
    // own painted straight over it and a drag across the text showed nothing
    // at all. It is drawn in the frame's own turn, so it sits on rotated text
    // where the letters are rather than where they would be unturned.
    if (hasSelection()) {
        QColor wash = token("selection", QColor(47, 111, 208));
        wash.setAlpha(90);
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(wash);
        for (const Text::FrameResult &frame : laid->frames) {
            if (frame.lines.isEmpty())
                continue;
            const Doc::Publication::FrameSite site = doc->frameSite(frame.frameId);
            if (site.found && site.page >= 0 && site.page != pageIndex)
                continue;
            const QTransform turn = frameTransform(frame.frameId);
            for (const QRectF &rect : Text::selectionRects(*laid, selection(), frame.frameId)) {
                QPolygonF shape = turn.map(QPolygonF(rect));
                for (QPointF &corner : shape)
                    corner = options.map(corner);
                p.drawPolygon(shape);
            }
        }
        p.restore();
    }

    QString frameId;
    const QRectF rect = Text::caretRect(*laid, m_caret, &frameId);
    if (rect.isEmpty())
        return;
    const Doc::Publication::FrameSite site = doc->frameSite(frameId);
    if (site.found && site.page >= 0 && site.page != pageIndex)
        return;

    if (!m_blinkOn && !hasSelection())
        return;
    const QTransform turn = frameTransform(frameId);
    QPen pen(token("text", QColor("#1b2026")));
    pen.setWidth(1);
    p.setPen(pen);
    p.drawLine(options.map(turn.map(rect.topLeft())), options.map(turn.map(rect.bottomLeft())));
}

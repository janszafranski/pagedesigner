#include "PdfPassThrough.h"

#include <QFileInfo>

namespace Out {
namespace PassThrough {

QByteArray stripMarkedContent(const QByteArray &content)
{
    const auto isSpace = [](char c) {
        return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
    };
    const auto isDelimiter = [&](char c) {
        return isSpace(c) || QByteArray("()<>[]{}/%").contains(c);
    };
    const qsizetype n = content.size();
    QByteArray out;
    out.reserve(n);
    qsizetype operands = 0; // where the operands of the next operator begin
    qsizetype i = 0;
    QVector<bool> kept;     // per open sequence: was its BMC or BDC kept?
    QByteArray firstName;   // the first name among the pending operands
    while (i < n) {
        const char c = content.at(i);
        if (isSpace(c)) {
            ++i;
        } else if (c == '%') {
            while (i < n && content.at(i) != '\n' && content.at(i) != '\r')
                ++i;
        } else if (c == '(') {
            int depth = 0;
            for (; i < n; ++i) {
                const char s = content.at(i);
                if (s == '\\') {
                    ++i;
                } else if (s == '(') {
                    ++depth;
                } else if (s == ')' && --depth == 0) {
                    ++i;
                    break;
                }
            }
        } else if (c == '<' && i + 1 < n && content.at(i + 1) == '<') {
            i += 2;
        } else if (c == '>' && i + 1 < n && content.at(i + 1) == '>') {
            i += 2;
        } else if (c == '<') {
            while (i < n && content.at(i) != '>')
                ++i;
            ++i;
        } else if (c == '[' || c == ']' || c == '{' || c == '}' || c == '>' || c == ')') {
            ++i;
        } else if (c == '/') {
            const qsizetype start = ++i;
            while (i < n && !isDelimiter(content.at(i)))
                ++i;
            if (firstName.isEmpty())
                firstName = content.mid(start, i - start);
        } else {
            const qsizetype start = i;
            while (i < n && !isDelimiter(content.at(i)))
                ++i;
            const QByteArray word = content.mid(start, i - start);
            const char lead = word.at(0);
            const bool number = lead == '-' || lead == '+' || lead == '.'
                || (lead >= '0' && lead <= '9');
            if (number || word == "true" || word == "false" || word == "null")
                continue; // an operand
            bool drop = false;
            if (word == "BMC" || word == "BDC") {
                const bool keep = firstName == "OC";
                kept.append(keep);
                drop = !keep;
            } else if (word == "EMC") {
                drop = kept.isEmpty() || !kept.takeLast();
            } else if (word == "MP" || word == "DP") {
                drop = true;
            }
            if (drop)
                out.append(' ');
            else
                out.append(content.constData() + operands, i - operands);
            if (word == "ID") {
                // An inline image's data runs to whitespace, EI, whitespace.
                qsizetype end = i;
                while (end + 2 < n
                       && !(isSpace(content.at(end)) && content.at(end + 1) == 'E'
                            && content.at(end + 2) == 'I'
                            && (end + 3 >= n || isDelimiter(content.at(end + 3)))))
                    ++end;
                out.append(content.constData() + i, end - i);
                i = end;
            }
            operands = i;
            firstName.clear();
        }
    }
    out.append(content.constData() + operands, n - operands);
    return out;
}
namespace {

QString key(const QString &path, int page)
{
    return QStringLiteral("%1#%2").arg(path).arg(page);
}

/** A read value as the bytes that go in the file. Strings come out as hex
 *  whatever they went in as: a hex string needs no escaping and cannot be got
 *  wrong, and nothing downstream can tell the difference. */
Pdf::Value literal(const PdfIn::Value &value)
{
    switch (value.kind) {
    case PdfIn::Kind::Bool:
        return Pdf::boolean(value.boolean);
    case PdfIn::Kind::Number:
        return Pdf::number(value.number);
    case PdfIn::Kind::String:
        return Pdf::hexString(value.bytes);
    case PdfIn::Kind::Name:
        return Pdf::name(QString::fromLatin1(value.bytes));
    default:
        break;
    }
    return Pdf::null();
}

/** Keys that are not copied.
 *
 *  `/Length` because the writer works it out — the source's would be the
 *  length before our own re-deflation, or an indirect reference to an object
 *  that is not being copied. `/Parent` because inside a resource graph it is
 *  always a page-tree back-pointer, and following one would drag the whole
 *  source document into the output. */
bool skipped(const QByteArray &key)
{
    return key == "Length" || key == "Parent";
}

} // namespace

Forms::Source *Forms::open(const QString &path)
{
    const auto found = m_sources.find(path);
    if (found != m_sources.end())
        return &*found;
    Source source;
    source.document = std::make_shared<PdfIn::Document>();
    QString error;
    if (!source.document->load(path, &error)) {
        source.error = error;
        source.document.reset();
    }
    return &*m_sources.insert(path, source);
}

Pdf::Value Forms::copy(const PdfIn::Document &document, const PdfIn::Value &value,
                       QHash<int, Pdf::Ref> *done, int depth)
{
    // A resource graph that deep is a resource graph that loops; every real
    // one is a handful of levels.
    if (depth > 48)
        return Pdf::null();

    switch (value.kind) {
    case PdfIn::Kind::Reference: {
        const int number = value.reference;
        const auto already = done->constFind(number);
        if (already != done->constEnd())
            return Pdf::reference(*already);
        // Reserved *before* the object is copied, so a cycle — a font naming a
        // descendant that names it back — resolves to the reference being
        // written rather than recursing for ever.
        const Pdf::Ref ref = m_writer->reserve();
        done->insert(number, ref);
        const PdfIn::Value object = document.object(number);
        if (object.kind == PdfIn::Kind::Stream) {
            // **The bytes go through untouched**, filters and all: this is
            // what makes it pass-through. A JPEG in the source is the same
            // JPEG in the output.
            QList<QPair<QString, Pdf::Value>> entries;
            for (const auto &entry : object.dict) {
                if (skipped(entry.first))
                    continue;
                entries.append({QString::fromLatin1(entry.first),
                                copy(document, entry.second, done, depth + 1)});
            }
            m_writer->writeStream(ref, object.stream, entries, /*compress=*/false);
        } else {
            m_writer->write(ref, copy(document, object, done, depth + 1));
        }
        return Pdf::reference(ref);
    }
    case PdfIn::Kind::Array: {
        QList<Pdf::Value> items;
        items.reserve(value.array.size());
        for (const PdfIn::Value &item : value.array)
            items.append(copy(document, item, done, depth + 1));
        return Pdf::array(items);
    }
    case PdfIn::Kind::Dict:
    case PdfIn::Kind::Stream: {
        QList<QPair<QString, Pdf::Value>> entries;
        for (const auto &entry : value.dict) {
            if (skipped(entry.first))
                continue;
            entries.append({QString::fromLatin1(entry.first),
                            copy(document, entry.second, done, depth + 1)});
        }
        return Pdf::dictionary(entries);
    }
    default:
        break;
    }
    return literal(value);
}

Pdf::Ref Forms::form(const QString &path, int page)
{
    m_reason.clear();
    const QString id = key(path, page);
    const auto cached = m_forms.constFind(id);
    if (cached != m_forms.constEnd()) {
        if (*cached == 0)
            m_reason = QStringLiteral("%1 cannot be passed through")
                           .arg(QFileInfo(path).fileName());
        return *cached;
    }

    const auto remember = [&](Pdf::Ref ref, const QSizeF &size, const QString &why) {
        m_forms.insert(id, ref);
        m_boxes.insert(id, size);
        if (ref == 0 && !why.isEmpty()) {
            m_reason = why;
            if (!m_reasons.contains(why))
                m_reasons.append(why);
        }
        return ref;
    };

    Source *source = open(path);
    if (!source->document) {
        return remember(0, QSizeF(),
                        QStringLiteral("%1 could not be read as a PDF, so it is drawn "
                                       "rather than passed through: %2")
                            .arg(QFileInfo(path).fileName(), source->error));
    }
    const PdfIn::Document &document = *source->document;
    const int index = qBound(0, page - 1, document.pageCount() - 1);
    const PdfIn::Value pageDict = document.page(index);
    if (!pageDict.isDictLike()) {
        return remember(0, QSizeF(), QStringLiteral("%1 has no page %2")
                                         .arg(QFileInfo(path).fileName())
                                         .arg(page));
    }

    // The content streams, decoded and joined. A page may carry one or an
    // array of them, and an array is one stream split at an arbitrary byte —
    // so joining them needs a newline between, not nothing.
    const PdfIn::Value contents = document.get(pageDict, "Contents");
    QByteArray content;
    const auto append = [&](const PdfIn::Value &stream) {
        QByteArray bytes;
        if (!document.decodeStream(stream, &bytes))
            return false;
        if (!content.isEmpty())
            content.append('\n');
        content.append(bytes);
        return true;
    };
    bool decoded = true;
    if (contents.kind == PdfIn::Kind::Stream) {
        decoded = append(contents);
    } else if (contents.kind == PdfIn::Kind::Array) {
        for (const PdfIn::Value &one : contents.array) {
            const PdfIn::Value stream = document.resolve(one);
            if (stream.kind != PdfIn::Kind::Stream)
                continue;
            if (!append(stream)) {
                decoded = false;
                break;
            }
        }
    } else {
        decoded = false;
    }
    if (!decoded || content.isEmpty()) {
        return remember(0, QSizeF(),
                        QStringLiteral("%1's page %2 uses a filter this build cannot undo, "
                                       "so it is drawn rather than passed through")
                            .arg(QFileInfo(path).fileName())
                            .arg(page));
    }

    if (m_strip)
        content = stripMarkedContent(content);
    const QRectF media = document.mediaBox(index);

    // Everything the content names, copied in. Inline rather than indirect,
    // so a form carries its own resources and nothing outside it has to be
    // read to understand it.
    QHash<int, Pdf::Ref> done;
    Pdf::Value resources = Pdf::dictionary({});
    const PdfIn::Value resolved = document.get(pageDict, "Resources");
    if (resolved.isDictLike())
        resources = copy(document, resolved, &done, 0);

    const Pdf::Ref form = m_writer->addStream(
        content,
        {
            {QStringLiteral("Type"), Pdf::name(QStringLiteral("XObject"))},
            {QStringLiteral("Subtype"), Pdf::name(QStringLiteral("Form"))},
            {QStringLiteral("FormType"), Pdf::integer(1)},
            // The source's media box *in its own coordinates*, so a page
            // whose origin is not at zero lands where it should.
            {QStringLiteral("BBox"), Pdf::rectangle(media)},
            {QStringLiteral("Resources"), resources},
        });
    return remember(form, media.size(), QString());
}

QSizeF Forms::boxSize(const QString &path, int page)
{
    const QString id = key(path, page);
    if (!m_boxes.contains(id))
        form(path, page);
    return m_boxes.value(id);
}

} // namespace PassThrough
} // namespace Out

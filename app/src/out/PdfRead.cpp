#include "PdfRead.h"

#include <QFile>
#include <QSet>
#include <QtGlobal>

#include <zlib.h>

namespace Out {
namespace PdfIn {

// ------------------------------------------------------------------ values ---

Value Value::makeNumber(double n)
{
    Value v;
    v.kind = Kind::Number;
    v.number = n;
    return v;
}

Value Value::makeName(const QByteArray &name)
{
    Value v;
    v.kind = Kind::Name;
    v.bytes = name;
    return v;
}

Value Value::makeReference(int number)
{
    Value v;
    v.kind = Kind::Reference;
    v.reference = number;
    return v;
}

Value Value::at(const char *key) const
{
    for (const auto &entry : dict) {
        if (entry.first == key)
            return entry.second;
    }
    return {};
}

namespace {

bool isWhite(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\0';
}

bool isDelimiter(char c)
{
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{'
        || c == '}' || c == '/' || c == '%';
}

int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/** `FlateDecode`, and only that: every other filter is left on the bytes
 *  because pass-through does not re-encode. zlib is not a new dependency —
 *  Qt links it and `out/Zip.cpp` already uses it directly. */
bool inflateZlib(const QByteArray &in, QByteArray *out)
{
    if (in.isEmpty()) {
        out->clear();
        return true;
    }
    z_stream stream{};
    if (inflateInit(&stream) != Z_OK)
        return false;
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    stream.avail_in = uInt(in.size());
    QByteArray result;
    QByteArray chunk(64 * 1024, Qt::Uninitialized);
    int status = Z_OK;
    do {
        stream.next_out = reinterpret_cast<Bytef *>(chunk.data());
        stream.avail_out = uInt(chunk.size());
        status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR) {
            inflateEnd(&stream);
            return false;
        }
        result.append(chunk.constData(), chunk.size() - int(stream.avail_out));
        if (status == Z_BUF_ERROR && stream.avail_in == 0)
            break;
    } while (status != Z_STREAM_END);
    inflateEnd(&stream);
    *out = result;
    return true;
}

/** The PNG predictors a cross-reference stream is written with
 *  (`/Predictor` 10 to 15). @a columns is `/Columns` × `/Colors` ×
 *  `/BitsPerComponent` / 8, which for an xref stream is the row width. */
bool unpredictPng(const QByteArray &in, int columns, QByteArray *out)
{
    if (columns <= 0)
        return false;
    const int rowBytes = columns;
    QByteArray previous(rowBytes, '\0');
    QByteArray result;
    int at = 0;
    while (at + 1 <= in.size() - 1) {
        const int filter = uchar(in.at(at));
        ++at;
        if (at + rowBytes > in.size())
            return false;
        QByteArray row = in.mid(at, rowBytes);
        at += rowBytes;
        for (int i = 0; i < rowBytes; ++i) {
            const int raw = uchar(row.at(i));
            const int left = i > 0 ? uchar(row.at(i - 1)) : 0;
            const int up = uchar(previous.at(i));
            const int upLeft = i > 0 ? uchar(previous.at(i - 1)) : 0;
            int value = raw;
            switch (filter) {
            case 0:
                break;
            case 1:
                value = raw + left;
                break;
            case 2:
                value = raw + up;
                break;
            case 3:
                value = raw + (left + up) / 2;
                break;
            case 4: {
                const int p = left + up - upLeft;
                const int pa = qAbs(p - left);
                const int pb = qAbs(p - up);
                const int pc = qAbs(p - upLeft);
                value = raw + (pa <= pb && pa <= pc ? left : (pb <= pc ? up : upLeft));
                break;
            }
            default:
                return false;
            }
            row[i] = char(value & 0xff);
        }
        result.append(row);
        previous = row;
    }
    *out = result;
    return true;
}

/** The lexer and the parser, over one buffer. Position-based rather than
 *  stream-based because every offset in a PDF is a byte offset into the whole
 *  file, and a reader that could not seek could not follow one. */
class Parser
{
public:
    Parser(const QByteArray &data, int at) : m_data(data), m_at(at) {}

    int position() const { return m_at; }
    void seek(int at) { m_at = at; }

    void skipWhite()
    {
        while (m_at < m_data.size()) {
            const char c = m_data.at(m_at);
            if (isWhite(c)) {
                ++m_at;
                continue;
            }
            if (c == '%') { // a comment runs to the end of the line
                while (m_at < m_data.size() && m_data.at(m_at) != '\n'
                       && m_data.at(m_at) != '\r')
                    ++m_at;
                continue;
            }
            return;
        }
    }

    /** The next token as raw bytes: a keyword, a number, or a single
     *  delimiter. Does not parse. */
    QByteArray peekToken()
    {
        const int was = m_at;
        const QByteArray token = readToken();
        m_at = was;
        return token;
    }

    QByteArray readToken()
    {
        skipWhite();
        if (m_at >= m_data.size())
            return {};
        const char c = m_data.at(m_at);
        if (c == '<' && m_at + 1 < m_data.size() && m_data.at(m_at + 1) == '<') {
            m_at += 2;
            return QByteArrayLiteral("<<");
        }
        if (c == '>' && m_at + 1 < m_data.size() && m_data.at(m_at + 1) == '>') {
            m_at += 2;
            return QByteArrayLiteral(">>");
        }
        if (isDelimiter(c)) {
            ++m_at;
            return QByteArray(1, c);
        }
        const int start = m_at;
        while (m_at < m_data.size() && !isWhite(m_data.at(m_at))
               && !isDelimiter(m_data.at(m_at)))
            ++m_at;
        return m_data.mid(start, m_at - start);
    }

    /** One object. @a ok is false at the end of the buffer or on something
     *  this reader does not understand. */
    Value readValue(bool *ok = nullptr)
    {
        if (ok)
            *ok = true;
        skipWhite();
        if (m_at >= m_data.size()) {
            if (ok)
                *ok = false;
            return {};
        }
        const char c = m_data.at(m_at);
        if (c == '/')
            return readName();
        if (c == '(')
            return readLiteralString();
        if (c == '[')
            return readArray(ok);
        if (c == '<') {
            if (m_at + 1 < m_data.size() && m_data.at(m_at + 1) == '<')
                return readDictOrStream(ok);
            return readHexString();
        }
        // A number, a keyword, or `N G R`.
        const int was = m_at;
        const QByteArray token = readToken();
        if (token == "true" || token == "false") {
            Value v;
            v.kind = Kind::Bool;
            v.boolean = token == "true";
            return v;
        }
        if (token == "null")
            return {};
        bool isNumber = false;
        const double number = token.toDouble(&isNumber);
        if (!isNumber) {
            // A keyword that is not a value — `endobj`, `stream`, an operator.
            m_at = was;
            if (ok)
                *ok = false;
            return {};
        }
        // `12 0 R` has to be read as one thing, and `12 0` as two numbers.
        const int afterFirst = m_at;
        const QByteArray second = readToken();
        bool secondIsNumber = false;
        second.toDouble(&secondIsNumber);
        if (secondIsNumber && !second.contains('.')) {
            const QByteArray third = readToken();
            if (third == "R" && number >= 0 && number == qint64(number))
                return Value::makeReference(int(number));
        }
        m_at = afterFirst;
        return Value::makeNumber(number);
    }

private:
    Value readName()
    {
        ++m_at; // the slash
        QByteArray name;
        while (m_at < m_data.size() && !isWhite(m_data.at(m_at))
               && !isDelimiter(m_data.at(m_at))) {
            char c = m_data.at(m_at);
            if (c == '#' && m_at + 2 < m_data.size()) {
                const int hi = hexDigit(m_data.at(m_at + 1));
                const int lo = hexDigit(m_data.at(m_at + 2));
                if (hi >= 0 && lo >= 0) {
                    name.append(char(hi * 16 + lo));
                    m_at += 3;
                    continue;
                }
            }
            name.append(c);
            ++m_at;
        }
        return Value::makeName(name);
    }

    Value readLiteralString()
    {
        ++m_at; // the open bracket
        QByteArray out;
        int depth = 1;
        while (m_at < m_data.size()) {
            const char c = m_data.at(m_at++);
            if (c == '\\') {
                if (m_at >= m_data.size())
                    break;
                const char escape = m_data.at(m_at++);
                switch (escape) {
                case 'n': out.append('\n'); break;
                case 'r': out.append('\r'); break;
                case 't': out.append('\t'); break;
                case 'b': out.append('\b'); break;
                case 'f': out.append('\f'); break;
                case '\n': break;
                case '\r':
                    if (m_at < m_data.size() && m_data.at(m_at) == '\n')
                        ++m_at;
                    break;
                default:
                    if (escape >= '0' && escape <= '7') {
                        int value = escape - '0';
                        for (int i = 0; i < 2 && m_at < m_data.size(); ++i) {
                            const char digit = m_data.at(m_at);
                            if (digit < '0' || digit > '7')
                                break;
                            value = value * 8 + (digit - '0');
                            ++m_at;
                        }
                        out.append(char(value & 0xff));
                    } else {
                        out.append(escape);
                    }
                }
                continue;
            }
            if (c == '(') {
                ++depth;
                out.append(c);
                continue;
            }
            if (c == ')') {
                if (--depth == 0)
                    break;
                out.append(c);
                continue;
            }
            out.append(c);
        }
        Value v;
        v.kind = Kind::String;
        v.bytes = out;
        return v;
    }

    Value readHexString()
    {
        ++m_at; // the <
        QByteArray out;
        int high = -1;
        while (m_at < m_data.size()) {
            const char c = m_data.at(m_at++);
            if (c == '>')
                break;
            const int digit = hexDigit(c);
            if (digit < 0)
                continue;
            if (high < 0) {
                high = digit;
            } else {
                out.append(char(high * 16 + digit));
                high = -1;
            }
        }
        if (high >= 0)
            out.append(char(high * 16)); // an odd digit count means a trailing zero
        Value v;
        v.kind = Kind::String;
        v.bytes = out;
        return v;
    }

    Value readArray(bool *ok)
    {
        ++m_at; // the [
        Value v;
        v.kind = Kind::Array;
        while (true) {
            skipWhite();
            if (m_at >= m_data.size()) {
                if (ok)
                    *ok = false;
                return v;
            }
            if (m_data.at(m_at) == ']') {
                ++m_at;
                return v;
            }
            bool itemOk = false;
            const Value item = readValue(&itemOk);
            if (!itemOk) {
                // Something that is not a value inside an array: skip the
                // token rather than looping on it for ever.
                readToken();
                continue;
            }
            v.array.append(item);
        }
    }

    Value readDictOrStream(bool *ok)
    {
        m_at += 2; // the <<
        Value v;
        v.kind = Kind::Dict;
        while (true) {
            skipWhite();
            if (m_at >= m_data.size()) {
                if (ok)
                    *ok = false;
                return v;
            }
            if (m_data.at(m_at) == '>' && m_at + 1 < m_data.size()
                && m_data.at(m_at + 1) == '>') {
                m_at += 2;
                break;
            }
            if (m_data.at(m_at) != '/') {
                readToken(); // not a key; step over it
                continue;
            }
            const Value key = readName();
            bool valueOk = false;
            const Value item = readValue(&valueOk);
            v.dict.append({key.bytes, valueOk ? item : Value()});
        }

        // A stream follows a dictionary when the next keyword says so. Its
        // length is `/Length`, which may be an indirect reference — the
        // caller resolves that, so the raw extent is found here by the
        // keyword and corrected afterwards if it has to be.
        const int afterDict = m_at;
        skipWhite();
        if (m_data.mid(m_at, 6) != QByteArrayLiteral("stream")) {
            m_at = afterDict;
            return v;
        }
        m_at += 6;
        if (m_at < m_data.size() && m_data.at(m_at) == '\r')
            ++m_at;
        if (m_at < m_data.size() && m_data.at(m_at) == '\n')
            ++m_at;
        v.kind = Kind::Stream;
        v.number = m_at; // where the bytes start; the document fills in the rest
        return v;
    }

    const QByteArray &m_data;
    int m_at = 0;
};

struct Entry
{
    /** 1: at `offset` in the file. 2: item `index` of object stream
     *  `container`. */
    int type = 0;
    qint64 offset = 0;
    int container = 0;
    int index = 0;
};

} // namespace

// ---------------------------------------------------------------- document ---

struct Document::Private
{
    QByteArray data;
    QHash<int, Entry> entries;
    Value trailer;
    mutable QHash<int, Value> cache;
    mutable QSet<int> parsing;
    QVector<Value> pages;
    QString error;

    bool readXref(qint64 at, QSet<qint64> *seen, const Document *owner);
    bool readClassicXref(Parser &parser, const Document *owner, QSet<qint64> *seen);
    bool readXrefStream(const Value &stream, const Document *owner, QSet<qint64> *seen);
    void note(int number, const Entry &entry)
    {
        // First wins: the chain is walked newest first, so an entry already
        // here is the current one and an older section must not overwrite it.
        if (!entries.contains(number))
            entries.insert(number, entry);
    }
    void collectPages(const Document *owner, const Value &node, const Dict &inherited,
                      int depth);
};

Document::Document() : d(std::make_unique<Private>()) {}
Document::~Document() = default;

QString Document::error() const
{
    return d->error;
}

bool Document::load(const QString &path, QString *error)
{
    const auto fail = [&](const QString &why) {
        d->error = why;
        if (error)
            *error = why;
        return false;
    };

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return fail(file.errorString());
    d->data = file.readAll();
    file.close();
    if (!d->data.startsWith("%PDF-"))
        return fail(QStringLiteral("that file does not begin %PDF-"));

    // `startxref` is in the last kilobyte or so of every conforming file.
    const int tailFrom = qMax(0, int(d->data.size()) - 2048);
    const int marker = d->data.lastIndexOf("startxref", -1);
    if (marker < tailFrom - 1 || marker < 0)
        return fail(QStringLiteral("that PDF has no startxref"));
    Parser tail(d->data, marker + 9);
    bool ok = false;
    const Value offset = tail.readValue(&ok);
    if (!ok || !offset.isNumber())
        return fail(QStringLiteral("that PDF's startxref is not a number"));

    QSet<qint64> seen;
    if (!d->readXref(qint64(offset.number), &seen, this))
        return fail(d->error.isEmpty()
                        ? QStringLiteral("that PDF's cross-reference table could not be read")
                        : d->error);

    if (!d->trailer.at("Encrypt").isNull())
        return fail(QStringLiteral("that PDF is encrypted"));

    const Value root = resolve(d->trailer.at("Root"));
    const Value pages = get(root, "Pages");
    if (!pages.isDictLike())
        return fail(QStringLiteral("that PDF has no page tree"));
    d->collectPages(this, pages, Dict(), 0);
    if (d->pages.isEmpty())
        return fail(QStringLiteral("that PDF has no pages"));
    return true;
}

bool Document::Private::readXref(qint64 at, QSet<qint64> *seen, const Document *owner)
{
    if (at <= 0 || at >= data.size() || seen->contains(at))
        return !seen->isEmpty(); // a loop, or past the end: what was read stands
    seen->insert(at);

    Parser parser(data, int(at));
    parser.skipWhite();
    if (data.mid(parser.position(), 4) == QByteArrayLiteral("xref"))
        return readClassicXref(parser, owner, seen);

    // A cross-reference *stream*: `N G obj << /Type /XRef … >> stream`.
    parser.readToken(); // the object number
    parser.readToken(); // the generation
    if (parser.readToken() != QByteArrayLiteral("obj")) {
        error = QStringLiteral("there is no cross-reference table at %1").arg(at);
        return false;
    }
    bool ok = false;
    Value stream = parser.readValue(&ok);
    if (!ok || stream.kind != Kind::Stream) {
        error = QStringLiteral("the cross-reference at %1 is neither a table nor a stream")
                    .arg(at);
        return false;
    }
    // The stream's own `/Length` cannot be indirect in a cross-reference
    // stream — PDF 32000-1 §7.5.8 — so it is read straight off.
    const Value length = stream.at("Length");
    const int start = int(stream.number);
    const int bytes = length.isNumber() ? int(length.number)
                                        : qMax(0, int(data.size()) - start);
    stream.stream = data.mid(start, bytes);
    return readXrefStream(stream, owner, seen);
}

bool Document::Private::readClassicXref(Parser &parser, const Document *owner,
                                        QSet<qint64> *seen)
{
    parser.readToken(); // `xref`
    while (true) {
        const QByteArray token = parser.peekToken();
        if (token.isEmpty())
            return false;
        if (token == QByteArrayLiteral("trailer"))
            break;
        bool ok = false;
        const Value first = parser.readValue(&ok);
        if (!ok || !first.isNumber())
            return false;
        const Value count = parser.readValue(&ok);
        if (!ok || !count.isNumber())
            return false;
        const int from = int(first.number);
        const int howMany = int(count.number);
        for (int i = 0; i < howMany; ++i) {
            const QByteArray offsetToken = parser.readToken();
            const QByteArray generationToken = parser.readToken();
            const QByteArray kind = parser.readToken();
            Q_UNUSED(generationToken);
            if (kind != QByteArrayLiteral("n"))
                continue; // a free entry
            Entry entry;
            entry.type = 1;
            entry.offset = offsetToken.toLongLong();
            note(from + i, entry);
        }
    }
    parser.readToken(); // `trailer`
    bool ok = false;
    const Value dictionary = parser.readValue(&ok);
    if (!ok || !dictionary.isDictLike())
        return false;
    if (trailer.isNull())
        trailer = dictionary;
    else
        for (const auto &entry : dictionary.dict)
            if (trailer.at(entry.first).isNull())
                trailer.dict.append(entry);

    // A hybrid file keeps the objects a 1.4 reader must not see in a stream
    // beside the table, and names it `/XRefStm`. It is read *first*, because
    // its entries are the newer ones.
    const Value hybrid = dictionary.at("XRefStm");
    if (hybrid.isNumber())
        readXref(qint64(hybrid.number), seen, owner);
    const Value previous = dictionary.at("Prev");
    if (previous.isNumber())
        readXref(qint64(previous.number), seen, owner);
    return true;
}

bool Document::Private::readXrefStream(const Value &stream, const Document *owner,
                                       QSet<qint64> *seen)
{
    QByteArray bytes;
    if (!owner->decodeStream(stream, &bytes)) {
        error = QStringLiteral("that PDF's cross-reference stream could not be decoded");
        return false;
    }
    const Value widths = stream.at("W");
    if (widths.kind != Kind::Array || widths.array.size() < 3) {
        error = QStringLiteral("that PDF's cross-reference stream has no /W");
        return false;
    }
    const int w0 = int(widths.array.at(0).number);
    const int w1 = int(widths.array.at(1).number);
    const int w2 = int(widths.array.at(2).number);
    const int rowBytes = w0 + w1 + w2;
    if (rowBytes <= 0)
        return false;

    // `/Index` is pairs of (first object, count); with none, it is the whole
    // range from zero to `/Size`.
    QVector<QPair<int, int>> ranges;
    const Value index = stream.at("Index");
    if (index.kind == Kind::Array) {
        for (int i = 0; i + 1 < index.array.size(); i += 2)
            ranges.append({int(index.array.at(i).number), int(index.array.at(i + 1).number)});
    } else {
        const Value size = stream.at("Size");
        ranges.append({0, size.isNumber() ? int(size.number) : int(bytes.size() / rowBytes)});
    }

    const auto field = [&bytes](int at, int width) -> qint64 {
        qint64 value = 0;
        for (int i = 0; i < width; ++i)
            value = (value << 8) | uchar(bytes.at(at + i));
        return value;
    };

    int at = 0;
    for (const auto &range : ranges) {
        for (int i = 0; i < range.second; ++i) {
            if (at + rowBytes > bytes.size())
                break;
            // A `/W` first field of zero means "type 1", which is the default.
            const qint64 type = w0 == 0 ? 1 : field(at, w0);
            const qint64 second = field(at + w0, w1);
            const qint64 third = field(at + w0 + w1, w2);
            at += rowBytes;
            Entry entry;
            if (type == 1) {
                entry.type = 1;
                entry.offset = second;
            } else if (type == 2) {
                entry.type = 2;
                entry.container = int(second);
                entry.index = int(third);
            } else {
                continue; // free
            }
            note(range.first + i, entry);
        }
    }

    if (trailer.isNull()) {
        trailer.kind = Kind::Dict;
        trailer.dict = stream.dict;
    } else {
        for (const auto &entry : stream.dict)
            if (trailer.at(entry.first).isNull())
                trailer.dict.append(entry);
    }
    const Value previous = stream.at("Prev");
    if (previous.isNumber())
        readXref(qint64(previous.number), seen, owner);
    return true;
}

void Document::Private::collectPages(const Document *owner, const Value &node,
                                     const Dict &inherited, int depth)
{
    if (depth > 64 || pages.size() > 8192)
        return; // a page tree that deep is a page tree that loops

    // The five attributes a page inherits (PDF 32000-1 §7.7.3.4).
    static const char *const kInheritable[] = {"Resources", "MediaBox", "CropBox", "Rotate"};
    Dict carried = inherited;
    for (const char *key : kInheritable) {
        const Value own = node.at(key);
        if (own.isNull())
            continue;
        bool replaced = false;
        for (auto &entry : carried) {
            if (entry.first == key) {
                entry.second = own;
                replaced = true;
            }
        }
        if (!replaced)
            carried.append({QByteArray(key), own});
    }

    const Value kids = owner->get(node, "Kids");
    if (kids.kind != Kind::Array) {
        // A leaf. Give it what it inherits, without overwriting its own.
        Value page = node;
        page.kind = Kind::Dict;
        for (const auto &entry : carried)
            if (page.at(entry.first).isNull())
                page.dict.append(entry);
        pages.append(page);
        return;
    }
    for (const Value &kid : kids.array) {
        const Value child = owner->resolve(kid);
        if (child.isDictLike())
            collectPages(owner, child, carried, depth + 1);
    }
}

int Document::pageCount() const
{
    return d->pages.size();
}

const Value &Document::page(int index) const
{
    static const Value none;
    if (index < 0 || index >= d->pages.size())
        return none;
    return d->pages.at(index);
}

Value Document::resolve(const Value &value) const
{
    Value current = value;
    for (int steps = 0; steps < 64; ++steps) {
        if (current.kind != Kind::Reference)
            return current;
        current = object(current.reference);
    }
    return {};
}

Value Document::get(const Value &dict, const char *key) const
{
    return resolve(dict.at(key));
}

QVector<int> Document::objectNumbers() const
{
    QVector<int> out;
    out.reserve(d->entries.size());
    for (auto it = d->entries.constBegin(); it != d->entries.constEnd(); ++it)
        out.append(it.key());
    std::sort(out.begin(), out.end());
    return out;
}

const Value &Document::object(int number) const
{
    static const Value none;
    const auto cached = d->cache.constFind(number);
    if (cached != d->cache.constEnd())
        return *cached;
    const auto found = d->entries.constFind(number);
    if (found == d->entries.constEnd())
        return none;
    if (d->parsing.contains(number))
        return none; // `/Length 12 0 R` where object 12 is this one
    d->parsing.insert(number);

    Value parsed;
    const Entry entry = *found;
    if (entry.type == 1) {
        if (entry.offset > 0 && entry.offset < d->data.size()) {
            Parser parser(d->data, int(entry.offset));
            const QByteArray numberToken = parser.readToken();
            parser.readToken(); // the generation
            const QByteArray objToken = parser.readToken();
            if (objToken == QByteArrayLiteral("obj")
                && numberToken.toInt() == number) {
                bool ok = false;
                parsed = parser.readValue(&ok);
                if (!ok)
                    parsed = Value();
                if (parsed.kind == Kind::Stream) {
                    const int start = int(parsed.number);
                    const Value length = resolve(parsed.at("Length"));
                    int bytes = length.isNumber() ? int(length.number) : -1;
                    if (bytes < 0 || start + bytes > d->data.size()) {
                        // A `/Length` that is wrong or missing: the stream runs
                        // to `endstream`, which is what every repairing reader
                        // falls back to and the only way a hand-written file
                        // can be read at all.
                        const int end = d->data.indexOf("endstream", start);
                        bytes = end < 0 ? 0 : end - start;
                        while (bytes > 0 && isWhite(d->data.at(start + bytes - 1)))
                            --bytes;
                    }
                    parsed.stream = d->data.mid(start, bytes);
                }
            }
        }
    } else if (entry.type == 2) {
        // An object stream: `/N` objects, a header of number/offset pairs, and
        // `/First` the offset the first one starts at.
        const Value container = object(entry.container);
        QByteArray bytes;
        if (container.kind == Kind::Stream && decodeStream(container, &bytes)) {
            const Value first = resolve(container.at("First"));
            const Value count = resolve(container.at("N"));
            const int firstAt = first.isNumber() ? int(first.number) : 0;
            const int howMany = count.isNumber() ? int(count.number) : 0;
            Parser header(bytes, 0);
            for (int i = 0; i < howMany; ++i) {
                const int itemNumber = header.readToken().toInt();
                const int itemOffset = header.readToken().toInt();
                if (itemNumber != number)
                    continue;
                Parser item(bytes, firstAt + itemOffset);
                bool ok = false;
                parsed = item.readValue(&ok);
                if (!ok)
                    parsed = Value();
                break;
            }
        }
    }

    d->parsing.remove(number);
    d->cache.insert(number, parsed);
    return d->cache[number];
}

bool Document::decodeStream(const Value &stream, QByteArray *out) const
{
    if (!out || stream.kind != Kind::Stream)
        return false;

    // The filters, as a list however they were written.
    QStringList filters;
    const Value filter = resolve(stream.at("Filter"));
    if (filter.kind == Kind::Name) {
        filters << QString::fromLatin1(filter.bytes);
    } else if (filter.kind == Kind::Array) {
        for (const Value &one : filter.array) {
            const Value name = resolve(one);
            if (name.kind == Kind::Name)
                filters << QString::fromLatin1(name.bytes);
        }
    }

    QByteArray bytes = stream.stream;
    if (filters.isEmpty()) {
        *out = bytes;
        return true;
    }
    if (filters.size() != 1
        || (filters.first() != QLatin1String("FlateDecode")
            && filters.first() != QLatin1String("Fl")))
        return false; // not ours to undo — see this file's header

    QByteArray inflated;
    if (!inflateZlib(bytes, &inflated))
        return false;

    // A predictor, which a cross-reference stream always has and an image
    // sometimes does.
    const Value parms = resolve(stream.at("DecodeParms"));
    const Value predictor = parms.isDictLike() ? resolve(parms.at("Predictor")) : Value();
    if (!predictor.isNumber() || int(predictor.number) <= 1) {
        *out = inflated;
        return true;
    }
    if (int(predictor.number) < 10)
        return false; // TIFF predictor 2, which nothing here writes
    const Value columns = resolve(parms.at("Columns"));
    const Value colours = resolve(parms.at("Colors"));
    const Value bits = resolve(parms.at("BitsPerComponent"));
    const int width = (columns.isNumber() ? int(columns.number) : 1)
        * (colours.isNumber() ? int(colours.number) : 1)
        * (bits.isNumber() ? int(bits.number) : 8) / 8;
    return unpredictPng(inflated, qMax(1, width), out);
}

QRectF Document::mediaBox(int index) const
{
    const Value box = get(page(index), "MediaBox");
    if (box.kind == Kind::Array && box.array.size() == 4) {
        const double x0 = resolve(box.array.at(0)).number;
        const double y0 = resolve(box.array.at(1)).number;
        const double x1 = resolve(box.array.at(2)).number;
        const double y1 = resolve(box.array.at(3)).number;
        const QRectF rect = QRectF(QPointF(x0, y0), QPointF(x1, y1)).normalized();
        if (!rect.isEmpty())
            return rect;
    }
    // US Letter, which is what a page with no media box means everywhere.
    return QRectF(0, 0, 612, 792);
}

int Document::rotation(int index) const
{
    const Value rotate = get(page(index), "Rotate");
    if (!rotate.isNumber())
        return 0;
    int degrees = int(rotate.number) % 360;
    if (degrees < 0)
        degrees += 360;
    return (degrees / 90) * 90;
}

} // namespace PdfIn
} // namespace Out

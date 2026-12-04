#pragma once

#include <QByteArray>
#include <QHash>
#include <QPair>
#include <QRectF>
#include <QString>
#include <QVector>

#include <memory>

// Reading a PDF at the object level — the inverse of Pdf.h, and the half
// **PDF pass-through** needs (parity C, `docs/FORMATS.md` §5).
//
// `P1` places a PDF and draws it through `QPdfDocument`, which renders. `P8`
// writes a PDF. Pass-through is the piece between them: a placed PDF exported
// as the *vector* content it is rather than as a raster of it, which means
// copying the source page's content stream and the transitive closure of
// everything its resources name into our own file as a Form XObject.
//
// Qt cannot do it. `QPdfDocument` renders a page to an image and exposes
// nothing of the file's structure, so the objects have to be read. That is
// this file: a lexer, a cross-reference table — the classic kind *and* the
// 1.5 stream kind, with object streams — and a page tree walk that resolves
// the attributes a page inherits.
//
// **What it deliberately does not do.** It does not decrypt, it does not
// repair a broken file by scanning for `obj` keywords, and it decodes only the
// one filter it has to: `FlateDecode`, because cross-reference and object
// streams are always flated and a content stream has to be decoded before it
// can be concatenated with another. Every *other* stream — an image, a font,
// an ICC profile — is copied with its bytes and its filters untouched, which
// is the whole point: pass-through does not re-encode.
namespace Out {
namespace PdfIn {

enum class Kind {
    Null,
    Bool,
    Number,
    /** A literal or hex string, decoded to its bytes. */
    String,
    /** A name, without the leading slash and with `#xx` decoded. */
    Name,
    Array,
    Dict,
    /** A dictionary with a stream after it. `stream` holds the raw bytes as
     *  stored, filters and all. */
    Stream,
    /** `12 0 R`. The generation is not kept: a file that needs it is a file
     *  with incremental updates this reader does not follow past the
     *  cross-reference chain, and every entry that chain yields is the
     *  current one. */
    Reference,
};

struct Value;
using Array = QVector<Value>;
/** Order is kept, because a copied dictionary should come out in the order it
 *  went in — which makes two exports of one publication diffable. */
using Dict = QVector<QPair<QByteArray, Value>>;

struct Value
{
    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0;
    QByteArray bytes;
    Array array;
    Dict dict;
    QByteArray stream;
    int reference = 0;

    bool isNull() const { return kind == Kind::Null; }
    bool isNumber() const { return kind == Kind::Number; }
    bool isName(const char *name) const { return kind == Kind::Name && bytes == name; }
    bool isDictLike() const { return kind == Kind::Dict || kind == Kind::Stream; }
    /** The entry @a key, unresolved, or a null value. */
    Value at(const char *key) const;
    bool has(const char *key) const { return !at(key).isNull(); }

    static Value makeNumber(double n);
    static Value makeName(const QByteArray &name);
    static Value makeReference(int number);
};

/** A PDF file, read. Copyable only by `std::shared_ptr`, which is why this
 *  hands out a document rather than being one. */
class Document
{
public:
    Document();
    ~Document();
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;

    /** Read @a path's cross-reference chain and trailer. False with @a error
     *  set for a file that is not a PDF, is encrypted, or whose
     *  cross-reference table this reader cannot follow. */
    bool load(const QString &path, QString *error = nullptr);

    /** The pages, in order, each with the attributes it inherits from the page
     *  tree already on it: `/Resources`, `/MediaBox`, `/CropBox`, `/Rotate`. */
    int pageCount() const;
    const Value &page(int index) const;

    /** @a value with any reference followed, repeatedly. A reference that
     *  loops gives a null value rather than hanging. */
    Value resolve(const Value &value) const;
    /** @a dict's entry @a key, resolved. */
    Value get(const Value &dict, const char *key) const;
    /** Object @a number, parsed and cached. */
    const Value &object(int number) const;
    /** Every object number the cross-reference chain yielded. */
    QVector<int> objectNumbers() const;

    /** @a stream's bytes with `FlateDecode` undone, including the PNG
     *  predictors a cross-reference stream uses. False for a stream whose
     *  filters this reader does not know — the caller then has the choice of
     *  copying it untouched or giving up, and for a content stream that means
     *  giving up on pass-through for that page. */
    bool decodeStream(const Value &stream, QByteArray *out) const;

    /** A page's `/MediaBox`, in points. A page with none inherits the usual
     *  US Letter default, which is what every reader does. */
    QRectF mediaBox(int index) const;
    /** A page's `/Rotate`, normalised to 0, 90, 180 or 270. */
    int rotation(int index) const;

    QString error() const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace PdfIn
} // namespace Out

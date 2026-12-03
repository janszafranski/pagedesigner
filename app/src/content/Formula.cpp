#include "Formula.h"

#include <QDate>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QTime>

#include <algorithm>
#include <cmath>

namespace Formula {

namespace {

/** The one place a reference's shape is written down, so the tokeniser, the
 *  range parser and `shiftReferences()` cannot disagree about it. */
QRegularExpression refPattern()
{
    static const QRegularExpression re(
        QStringLiteral("(\\$?)([A-Za-z]{1,3})(\\$?)([0-9]{1,5})"));
    return re;
}

bool isNameChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.');
}

// ------------------------------------------------------------------ tokens ---

enum class Tok {
    End,
    Number,
    String,
    Name,       //!< a function name, TRUE, FALSE, or a bare word
    Reference,  //!< A1
    Open,
    Close,
    Comma,
    Colon,
    Plus,
    Minus,
    Star,
    Slash,
    Caret,
    Percent,
    Ampersand,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
};

struct Token
{
    Tok kind = Tok::End;
    double number = 0;
    QString text;
    Ref ref;
};

/** The tokeniser. Small enough to be obviously right, which matters more here
 *  than anywhere else in the file: a formula is user input and everything
 *  downstream trusts this. */
class Lexer
{
public:
    explicit Lexer(const QString &source) : m_source(source) { advance(); }

    const Token &peek() const { return m_token; }
    Token take()
    {
        Token t = m_token;
        advance();
        return t;
    }

private:
    void advance()
    {
        m_token = Token();
        while (m_at < m_source.size() && m_source.at(m_at).isSpace())
            ++m_at;
        if (m_at >= m_source.size())
            return;

        const QChar c = m_source.at(m_at);

        // A reference has to be tried before a bare name, because `A1` begins
        // with letters and `SUM` does not end with digits.
        if (c.isLetter() || c == QLatin1Char('$')) {
            const QRegularExpressionMatch m = refPattern().match(m_source, m_at);
            // `A1` is a reference; `A1B` is not, it is a name that happens to
            // start like one.
            if (m.hasMatch() && m.capturedStart() == m_at
                && (m.capturedEnd() >= m_source.size()
                    || !isNameChar(m_source.at(m.capturedEnd())))) {
                m_token.kind = Tok::Reference;
                m_token.ref.absoluteColumn = !m.captured(1).isEmpty();
                m_token.ref.column = columnFromName(m.captured(2));
                m_token.ref.absoluteRow = !m.captured(3).isEmpty();
                m_token.ref.row = m.captured(4).toInt() - 1;
                m_token.text = m.captured(0);
                m_at = m.capturedEnd();
                return;
            }
            int start = m_at;
            while (m_at < m_source.size() && isNameChar(m_source.at(m_at)))
                ++m_at;
            m_token.kind = Tok::Name;
            m_token.text = m_source.mid(start, m_at - start);
            return;
        }

        if (c.isDigit() || c == QLatin1Char('.')) {
            int start = m_at;
            bool seenPoint = false;
            while (m_at < m_source.size()) {
                const QChar d = m_source.at(m_at);
                if (d.isDigit()) {
                    ++m_at;
                } else if (d == QLatin1Char('.') && !seenPoint) {
                    seenPoint = true;
                    ++m_at;
                } else {
                    break;
                }
            }
            m_token.kind = Tok::Number;
            m_token.number = m_source.mid(start, m_at - start).toDouble();
            return;
        }

        if (c == QLatin1Char('"')) {
            ++m_at;
            QString text;
            while (m_at < m_source.size()) {
                const QChar d = m_source.at(m_at++);
                if (d == QLatin1Char('"')) {
                    // A doubled quote is a quote, as in every spreadsheet.
                    if (m_at < m_source.size() && m_source.at(m_at) == QLatin1Char('"')) {
                        text.append(d);
                        ++m_at;
                        continue;
                    }
                    break;
                }
                text.append(d);
            }
            m_token.kind = Tok::String;
            m_token.text = text;
            return;
        }

        ++m_at;
        switch (c.unicode()) {
        case '(': m_token.kind = Tok::Open; return;
        case ')': m_token.kind = Tok::Close; return;
        case ',': m_token.kind = Tok::Comma; return;
        case ';': m_token.kind = Tok::Comma; return; // a locale that separates with ;
        case ':': m_token.kind = Tok::Colon; return;
        case '+': m_token.kind = Tok::Plus; return;
        case '-': m_token.kind = Tok::Minus; return;
        case '*': m_token.kind = Tok::Star; return;
        case '/': m_token.kind = Tok::Slash; return;
        case '^': m_token.kind = Tok::Caret; return;
        case '%': m_token.kind = Tok::Percent; return;
        case '&': m_token.kind = Tok::Ampersand; return;
        case '=': m_token.kind = Tok::Equal; return;
        case '<':
            if (m_at < m_source.size() && m_source.at(m_at) == QLatin1Char('>')) {
                ++m_at;
                m_token.kind = Tok::NotEqual;
            } else if (m_at < m_source.size() && m_source.at(m_at) == QLatin1Char('=')) {
                ++m_at;
                m_token.kind = Tok::LessEqual;
            } else {
                m_token.kind = Tok::Less;
            }
            return;
        case '>':
            if (m_at < m_source.size() && m_source.at(m_at) == QLatin1Char('=')) {
                ++m_at;
                m_token.kind = Tok::GreaterEqual;
            } else {
                m_token.kind = Tok::Greater;
            }
            return;
        default:
            // Anything else is not part of the language. Reported as #VALUE!
            // by the parser, which sees a token it cannot use.
            m_token.kind = Tok::Name;
            m_token.text = QString(c);
            return;
        }
    }

    QString m_source;
    int m_at = 0;
    Token m_token;
};

// ------------------------------------------------------------- the functions ---

struct FunctionEntry
{
    const char *name;
    const char *help;
};

/** Every function, in the order §9.13's split button lists them: the nine it
 *  names, then the rest under its More… */
const QVector<FunctionEntry> &functionTable()
{
    static const QVector<FunctionEntry> table = {
        {"SUM", "SUM(range) — adds the numbers in the range."},
        {"AVERAGE", "AVERAGE(range) — the mean of the numbers, ignoring empty cells."},
        {"COUNT", "COUNT(range) — how many cells hold a number."},
        {"MIN", "MIN(range) — the smallest number."},
        {"MAX", "MAX(range) — the largest number."},
        {"PRODUCT", "PRODUCT(range) — multiplies the numbers together."},
        {"MEDIAN", "MEDIAN(range) — the middle number."},
        {"ROUND", "ROUND(number, places) — rounds to that many decimal places."},
        {"IF", "IF(test, then, else) — one value when the test holds, another when it does not."},
        {"COUNTA", "COUNTA(range) — how many cells hold anything at all."},
        {"ABS", "ABS(number) — the number without its sign."},
        {"INT", "INT(number) — the number with its fraction dropped."},
        {"MOD", "MOD(number, divisor) — the remainder."},
        {"POWER", "POWER(number, exponent) — the number raised to the exponent."},
        {"SQRT", "SQRT(number) — the square root."},
        {"ROUNDUP", "ROUNDUP(number, places) — rounds away from zero."},
        {"ROUNDDOWN", "ROUNDDOWN(number, places) — rounds towards zero."},
        {"STDEV", "STDEV(range) — the sample standard deviation."},
        {"VAR", "VAR(range) — the sample variance."},
        {"AND", "AND(tests) — true when every test holds."},
        {"OR", "OR(tests) — true when any test holds."},
        {"NOT", "NOT(test) — the opposite of the test."},
        {"CONCATENATE", "CONCATENATE(values) — joins the values into one string."},
        {"LEN", "LEN(text) — how many characters."},
        {"UPPER", "UPPER(text) — the text in capitals."},
        {"LOWER", "LOWER(text) — the text in lower case."},
        {"TRIM", "TRIM(text) — the text without its leading and trailing spaces."},
        {"LEFT", "LEFT(text, count) — the first characters."},
        {"RIGHT", "RIGHT(text, count) — the last characters."},
        {"MID", "MID(text, start, count) — characters from the middle."},
        {"PERCENT", "PERCENT(part, whole) — the part as a percentage of the whole."},
        {"TODAY", "TODAY() — today's date."},
        {"YEAR", "YEAR(date) — the year of a date."},
    };
    return table;
}

/** An argument, which is either one value or a whole range. Kept apart so
 *  `SUM(A1:A4)` can see four cells and `ROUND(A1, 2)` can see one. */
struct Argument
{
    bool isArea = false;
    Area area;
    Value value;
    /** Every value the argument stands for, ranges flattened. */
    QVector<Value> values(const Lookup &lookup) const
    {
        if (!isArea)
            return {value};
        QVector<Value> out;
        const Area a = area.normalised();
        for (int r = a.from.row; r <= a.to.row; ++r)
            for (int c = a.from.column; c <= a.to.column; ++c)
                out.append(lookup ? lookup(Ref{r, c, false, false}) : Value::empty());
        return out;
    }
};

/** The numbers in @a args, text and empties skipped — what every statistical
 *  function wants. A cell holding "12" counts: a table's figures are
 *  characters in cells, and a column typed in by hand is full of them. */
QVector<double> numbersIn(const QVector<Argument> &args, const Lookup &lookup, bool *error)
{
    QVector<double> out;
    for (const Argument &a : args) {
        for (const Value &v : a.values(lookup)) {
            if (v.isError()) {
                *error = true;
                return {};
            }
            if (v.isEmpty())
                continue;
            // A range's text cells are skipped — a column heading is not a
            // zero. A text *argument* is an error, because `ROUND("x", 2)` is
            // a mistake rather than a heading.
            //
            // Whether a cell is a number is the *cell's* decision and not
            // this function's: `Table::compute()` reads a General cell holding
            // "12" as the number twelve and a cell formatted as Text as text,
            // which is the whole purpose of that format. Coercing here would
            // overrule it.
            if (v.isNumber())
                out.append(v.number);
            else if (!a.isArea)
                *error = true;
        }
    }
    return out;
}

bool truth(const Value &v)
{
    if (v.kind == Value::Kind::Text)
        return v.text.compare(QStringLiteral("TRUE"), Qt::CaseInsensitive) == 0;
    return !qFuzzyIsNull(v.number);
}

Value boolean(bool b)
{
    // A number, so that `SUM(IF(...))` adds rather than refusing: TRUE is 1
    // in every spreadsheet there has ever been.
    return Value::fromNumber(b ? 1 : 0);
}

double roundTo(double value, int places)
{
    const double factor = std::pow(10.0, places);
    return std::round(value * factor) / factor;
}

// --------------------------------------------------------------- the parser ---

class Parser
{
public:
    Parser(const QString &source, const Lookup &lookup) : m_lexer(source), m_lookup(lookup) {}

    Value parse()
    {
        Value v = comparison();
        if (m_lexer.peek().kind != Tok::End && !v.isError())
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("There is something after the end of the formula."));
        return v;
    }

private:
    Value comparison()
    {
        Value left = concatenation();
        for (;;) {
            const Tok k = m_lexer.peek().kind;
            if (k != Tok::Equal && k != Tok::NotEqual && k != Tok::Less && k != Tok::LessEqual
                && k != Tok::Greater && k != Tok::GreaterEqual)
                return left;
            m_lexer.take();
            const Value right = concatenation();
            if (left.isError())
                return left;
            if (right.isError())
                return right;
            int order = 0;
            if (left.kind == Value::Kind::Text || right.kind == Value::Kind::Text) {
                order = QString::compare(left.toText(), right.toText(), Qt::CaseInsensitive);
            } else {
                const double a = left.toNumber();
                const double b = right.toNumber();
                order = qFuzzyCompare(a + 1.0, b + 1.0) ? 0 : (a < b ? -1 : 1);
            }
            switch (k) {
            case Tok::Equal: left = boolean(order == 0); break;
            case Tok::NotEqual: left = boolean(order != 0); break;
            case Tok::Less: left = boolean(order < 0); break;
            case Tok::LessEqual: left = boolean(order <= 0); break;
            case Tok::Greater: left = boolean(order > 0); break;
            default: left = boolean(order >= 0); break;
            }
        }
    }

    Value concatenation()
    {
        Value left = additive();
        while (m_lexer.peek().kind == Tok::Ampersand) {
            m_lexer.take();
            const Value right = additive();
            if (left.isError())
                return left;
            if (right.isError())
                return right;
            left = Value::fromText(left.toText() + right.toText());
        }
        return left;
    }

    Value additive()
    {
        Value left = multiplicative();
        for (;;) {
            const Tok k = m_lexer.peek().kind;
            if (k != Tok::Plus && k != Tok::Minus)
                return left;
            m_lexer.take();
            const Value right = multiplicative();
            if (left.isError())
                return left;
            if (right.isError())
                return right;
            bool ok = true;
            const double a = numberOf(left, &ok);
            const double b = numberOf(right, &ok);
            if (!ok)
                return Value::error(QStringLiteral("#VALUE!"),
                                    QStringLiteral("That is text where a number is needed."));
            left = Value::fromNumber(k == Tok::Plus ? a + b : a - b);
        }
    }

    Value multiplicative()
    {
        Value left = power();
        for (;;) {
            const Tok k = m_lexer.peek().kind;
            if (k != Tok::Star && k != Tok::Slash)
                return left;
            m_lexer.take();
            const Value right = power();
            if (left.isError())
                return left;
            if (right.isError())
                return right;
            bool ok = true;
            const double a = numberOf(left, &ok);
            const double b = numberOf(right, &ok);
            if (!ok)
                return Value::error(QStringLiteral("#VALUE!"),
                                    QStringLiteral("That is text where a number is needed."));
            if (k == Tok::Slash) {
                if (qFuzzyIsNull(b))
                    return Value::error(QStringLiteral("#DIV/0!"),
                                        QStringLiteral("That formula divides by zero."));
                left = Value::fromNumber(a / b);
            } else {
                left = Value::fromNumber(a * b);
            }
        }
    }

    Value power()
    {
        Value left = unary();
        if (m_lexer.peek().kind != Tok::Caret)
            return left;
        m_lexer.take();
        // Right-associative, so 2^3^2 is 2^9.
        const Value right = power();
        if (left.isError())
            return left;
        if (right.isError())
            return right;
        bool ok = true;
        const double a = numberOf(left, &ok);
        const double b = numberOf(right, &ok);
        if (!ok)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("That is text where a number is needed."));
        return Value::fromNumber(std::pow(a, b));
    }

    Value unary()
    {
        if (m_lexer.peek().kind == Tok::Minus) {
            m_lexer.take();
            const Value v = unary();
            if (v.isError())
                return v;
            bool ok = true;
            const double n = numberOf(v, &ok);
            if (!ok)
                return Value::error(QStringLiteral("#VALUE!"),
                                    QStringLiteral("That is text where a number is needed."));
            return Value::fromNumber(-n);
        }
        if (m_lexer.peek().kind == Tok::Plus) {
            m_lexer.take();
            return unary();
        }
        return postfix();
    }

    Value postfix()
    {
        Value v = primary();
        while (m_lexer.peek().kind == Tok::Percent) {
            m_lexer.take();
            if (v.isError())
                return v;
            v = Value::fromNumber(v.toNumber() / 100.0);
        }
        return v;
    }

    Value primary()
    {
        const Token t = m_lexer.take();
        switch (t.kind) {
        case Tok::Number:
            return Value::fromNumber(t.number);
        case Tok::String:
            return Value::fromText(t.text);
        case Tok::Open: {
            const Value v = comparison();
            if (m_lexer.peek().kind != Tok::Close)
                return Value::error(QStringLiteral("#VALUE!"),
                                    QStringLiteral("A bracket was left open."));
            m_lexer.take();
            return v;
        }
        case Tok::Reference: {
            // A bare range outside a function — `=A1:A4` — reads as its first
            // cell, which is what a spreadsheet does with one.
            if (m_lexer.peek().kind == Tok::Colon) {
                m_lexer.take();
                const Token end = m_lexer.take();
                if (end.kind != Tok::Reference)
                    return Value::error(QStringLiteral("#REF!"),
                                        QStringLiteral("That range has no end."));
            }
            return m_lookup ? m_lookup(t.ref) : Value::empty();
        }
        case Tok::Name: {
            const QString name = t.text.toUpper();
            if (m_lexer.peek().kind == Tok::Open) {
                m_lexer.take();
                QVector<Argument> args;
                if (m_lexer.peek().kind != Tok::Close) {
                    for (;;) {
                        args.append(argument());
                        if (m_lexer.peek().kind != Tok::Comma)
                            break;
                        m_lexer.take();
                    }
                }
                if (m_lexer.peek().kind != Tok::Close)
                    return Value::error(QStringLiteral("#VALUE!"),
                                        QStringLiteral("A bracket was left open."));
                m_lexer.take();
                return call(name, args);
            }
            if (name == QLatin1String("TRUE"))
                return boolean(true);
            if (name == QLatin1String("FALSE"))
                return boolean(false);
            return Value::error(QStringLiteral("#NAME?"),
                                QStringLiteral("There is no function called \"%1\".").arg(t.text));
        }
        default:
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("That formula is incomplete."));
        }
    }

    /** One argument: a range when it is `A1:D4`, otherwise an expression. */
    Argument argument()
    {
        Argument arg;
        if (m_lexer.peek().kind == Tok::Reference) {
            const Token first = m_lexer.take();
            if (m_lexer.peek().kind == Tok::Colon) {
                m_lexer.take();
                const Token second = m_lexer.take();
                if (second.kind != Tok::Reference) {
                    arg.value = Value::error(QStringLiteral("#REF!"),
                                             QStringLiteral("That range has no end."));
                    return arg;
                }
                arg.isArea = true;
                arg.area = Area{first.ref, second.ref}.normalised();
                return arg;
            }
            // One reference, but it may be the start of `A1*2`: hand the rest
            // of the expression back to the grammar with the cell's value as
            // its first term. The simplest way to do that without a
            // push-back token is to read the cell and carry on, which is what
            // `continueFrom()` does.
            arg.value = continueFrom(m_lookup ? m_lookup(first.ref) : Value::empty());
            return arg;
        }
        arg.value = comparison();
        return arg;
    }

    /** Carry on parsing an expression whose first term has already been
     *  consumed. Only the operators that can follow a term are possible here,
     *  so this is `comparison()` with its first `concatenation()` supplied. */
    Value continueFrom(Value left)
    {
        // Postfix and the multiplicative, additive, concatenation and
        // comparison levels, in that order, each written as "while the next
        // token is mine". The duplication with the methods above is the price
        // of not having a push-back lexer, and it is confined to this method.
        while (m_lexer.peek().kind == Tok::Percent) {
            m_lexer.take();
            left = Value::fromNumber(left.toNumber() / 100.0);
        }
        if (m_lexer.peek().kind == Tok::Caret) {
            m_lexer.take();
            const Value right = power();
            if (right.isError())
                return right;
            left = Value::fromNumber(std::pow(left.toNumber(), right.toNumber()));
        }
        for (;;) {
            const Tok k = m_lexer.peek().kind;
            if (k == Tok::Star || k == Tok::Slash) {
                m_lexer.take();
                const Value right = power();
                if (right.isError())
                    return right;
                if (k == Tok::Slash) {
                    if (qFuzzyIsNull(right.toNumber()))
                        return Value::error(QStringLiteral("#DIV/0!"),
                                            QStringLiteral("That formula divides by zero."));
                    left = Value::fromNumber(left.toNumber() / right.toNumber());
                } else {
                    left = Value::fromNumber(left.toNumber() * right.toNumber());
                }
                continue;
            }
            if (k == Tok::Plus || k == Tok::Minus) {
                m_lexer.take();
                const Value right = multiplicative();
                if (right.isError())
                    return right;
                left = Value::fromNumber(k == Tok::Plus ? left.toNumber() + right.toNumber()
                                                        : left.toNumber() - right.toNumber());
                continue;
            }
            if (k == Tok::Ampersand) {
                m_lexer.take();
                const Value right = additive();
                if (right.isError())
                    return right;
                left = Value::fromText(left.toText() + right.toText());
                continue;
            }
            if (k == Tok::Equal || k == Tok::NotEqual || k == Tok::Less || k == Tok::LessEqual
                || k == Tok::Greater || k == Tok::GreaterEqual) {
                m_lexer.take();
                const Value right = concatenation();
                if (right.isError())
                    return right;
                int order = 0;
                if (left.kind == Value::Kind::Text || right.kind == Value::Kind::Text) {
                    order = QString::compare(left.toText(), right.toText(), Qt::CaseInsensitive);
                } else {
                    const double a = left.toNumber();
                    const double b = right.toNumber();
                    order = qFuzzyCompare(a + 1.0, b + 1.0) ? 0 : (a < b ? -1 : 1);
                }
                switch (k) {
                case Tok::Equal: left = boolean(order == 0); break;
                case Tok::NotEqual: left = boolean(order != 0); break;
                case Tok::Less: left = boolean(order < 0); break;
                case Tok::LessEqual: left = boolean(order <= 0); break;
                case Tok::Greater: left = boolean(order > 0); break;
                default: left = boolean(order >= 0); break;
                }
                continue;
            }
            return left;
        }
    }

    /** The number a term contributes to an expression. An empty cell is zero,
     *  which is what makes `=A1+A2` work on a table someone has only half
     *  filled in; text is an error, because a cell formatted as Text is text
     *  and `=A1*2` over it is a mistake worth saying out loud. */
    double numberOf(const Value &v, bool *ok) const
    {
        if (v.isNumber())
            return v.number;
        if (v.isEmpty())
            return 0;
        *ok = false;
        return 0;
    }

    Value call(const QString &name, const QVector<Argument> &args);

    Lexer m_lexer;
    Lookup m_lookup;
};

Value Parser::call(const QString &name, const QVector<Argument> &args)
{
    const auto noFunction = [&name] {
        return Value::error(QStringLiteral("#NAME?"),
                            QStringLiteral("There is no function called \"%1\".").arg(name));
    };
    const auto wrongCount = [&name] {
        return Value::error(QStringLiteral("#VALUE!"),
                            QStringLiteral("%1 was given the wrong number of values.").arg(name));
    };
    // The first error anywhere in the arguments wins, so `=SUM(A1/0)` is
    // `#DIV/0!` rather than a number that quietly left a term out.
    for (const Argument &a : args)
        if (!a.isArea && a.value.isError())
            return a.value;

    const auto single = [&](int index) {
        return args.value(index).isArea
            ? (m_lookup ? m_lookup(args.at(index).area.normalised().from) : Value::empty())
            : args.value(index).value;
    };

    bool bad = false;
    if (name == QLatin1String("SUM") || name == QLatin1String("AVERAGE")
        || name == QLatin1String("MIN") || name == QLatin1String("MAX")
        || name == QLatin1String("PRODUCT") || name == QLatin1String("MEDIAN")
        || name == QLatin1String("STDEV") || name == QLatin1String("VAR")) {
        QVector<double> numbers = numbersIn(args, m_lookup, &bad);
        if (bad)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("%1 was given something that is not a number.")
                                    .arg(name));
        if (name == QLatin1String("SUM")) {
            double total = 0;
            for (double n : numbers)
                total += n;
            return Value::fromNumber(total);
        }
        if (numbers.isEmpty())
            return Value::error(QStringLiteral("#DIV/0!"),
                                QStringLiteral("%1 was given no numbers.").arg(name));
        if (name == QLatin1String("AVERAGE")) {
            double total = 0;
            for (double n : numbers)
                total += n;
            return Value::fromNumber(total / numbers.size());
        }
        if (name == QLatin1String("MIN"))
            return Value::fromNumber(*std::min_element(numbers.begin(), numbers.end()));
        if (name == QLatin1String("MAX"))
            return Value::fromNumber(*std::max_element(numbers.begin(), numbers.end()));
        if (name == QLatin1String("PRODUCT")) {
            double product = 1;
            for (double n : numbers)
                product *= n;
            return Value::fromNumber(product);
        }
        if (name == QLatin1String("MEDIAN")) {
            std::sort(numbers.begin(), numbers.end());
            const int n = numbers.size();
            return Value::fromNumber(n % 2 ? numbers.at(n / 2)
                                           : (numbers.at(n / 2 - 1) + numbers.at(n / 2)) / 2.0);
        }
        // STDEV and VAR, both on a sample rather than a population: a table
        // column is a sample of something.
        if (numbers.size() < 2)
            return Value::error(QStringLiteral("#DIV/0!"),
                                QStringLiteral("%1 needs at least two numbers.").arg(name));
        double mean = 0;
        for (double n : numbers)
            mean += n;
        mean /= numbers.size();
        double sum = 0;
        for (double n : numbers)
            sum += (n - mean) * (n - mean);
        const double variance = sum / (numbers.size() - 1);
        return Value::fromNumber(name == QLatin1String("VAR") ? variance : std::sqrt(variance));
    }

    if (name == QLatin1String("COUNT") || name == QLatin1String("COUNTA")) {
        int count = 0;
        for (const Argument &a : args) {
            for (const Value &v : a.values(m_lookup)) {
                if (v.isError())
                    return v;
                if (name == QLatin1String("COUNTA")) {
                    if (!v.isEmpty())
                        ++count;
                } else {
                    bool ok = false;
                    v.toNumber(&ok);
                    if (ok && !v.isEmpty())
                        ++count;
                }
            }
        }
        return Value::fromNumber(count);
    }

    if (name == QLatin1String("IF")) {
        if (args.size() < 2 || args.size() > 3)
            return wrongCount();
        const Value test = single(0);
        if (test.isError())
            return test;
        if (truth(test))
            return single(1);
        return args.size() == 3 ? single(2) : boolean(false);
    }

    if (name == QLatin1String("AND") || name == QLatin1String("OR")) {
        if (args.isEmpty())
            return wrongCount();
        bool all = true;
        bool any = false;
        for (const Argument &a : args) {
            for (const Value &v : a.values(m_lookup)) {
                if (v.isError())
                    return v;
                if (v.isEmpty())
                    continue;
                truth(v) ? any = true : all = false;
            }
        }
        return boolean(name == QLatin1String("AND") ? all : any);
    }

    if (name == QLatin1String("NOT")) {
        if (args.size() != 1)
            return wrongCount();
        return boolean(!truth(single(0)));
    }

    if (name == QLatin1String("TODAY")) {
        if (!args.isEmpty())
            return wrongCount();
        return Value::fromText(QLocale().toString(QDate::currentDate(), QLocale::ShortFormat));
    }

    if (name == QLatin1String("YEAR")) {
        if (args.size() != 1)
            return wrongCount();
        const Value v = single(0);
        const QDate date = QDate::fromString(v.toText(), Qt::ISODate);
        if (date.isValid())
            return Value::fromNumber(date.year());
        const QDate local = QLocale().toDate(v.toText(), QLocale::ShortFormat);
        if (local.isValid())
            return Value::fromNumber(local.year());
        return Value::error(QStringLiteral("#VALUE!"),
                            QStringLiteral("YEAR was given something that is not a date."));
    }

    // The one- and two-number functions.
    const auto number = [&](int index, bool *ok) {
        const Value v = single(index);
        if (v.isError()) {
            *ok = false;
            return 0.0;
        }
        if (v.isNumber())
            return v.number;
        if (!v.isEmpty())
            *ok = false;
        return 0.0;
    };

    bool ok = true;
    if (name == QLatin1String("ABS") || name == QLatin1String("INT")
        || name == QLatin1String("SQRT")) {
        if (args.size() != 1)
            return wrongCount();
        const double n = number(0, &ok);
        if (!ok)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("%1 needs a number.").arg(name));
        if (name == QLatin1String("ABS"))
            return Value::fromNumber(std::fabs(n));
        if (name == QLatin1String("INT"))
            return Value::fromNumber(std::trunc(n));
        if (n < 0)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("SQRT needs a number that is not negative."));
        return Value::fromNumber(std::sqrt(n));
    }

    if (name == QLatin1String("ROUND") || name == QLatin1String("ROUNDUP")
        || name == QLatin1String("ROUNDDOWN")) {
        if (args.isEmpty() || args.size() > 2)
            return wrongCount();
        const double n = number(0, &ok);
        const int places = args.size() == 2 ? int(number(1, &ok)) : 0;
        if (!ok)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("%1 needs a number.").arg(name));
        if (name == QLatin1String("ROUND"))
            return Value::fromNumber(roundTo(n, places));
        const double factor = std::pow(10.0, places);
        const double scaled = n * factor;
        const double whole = name == QLatin1String("ROUNDUP")
            ? (n < 0 ? std::floor(scaled) : std::ceil(scaled))
            : std::trunc(scaled);
        return Value::fromNumber(whole / factor);
    }

    if (name == QLatin1String("MOD") || name == QLatin1String("POWER")
        || name == QLatin1String("PERCENT")) {
        if (args.size() != 2)
            return wrongCount();
        const double a = number(0, &ok);
        const double b = number(1, &ok);
        if (!ok)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("%1 needs two numbers.").arg(name));
        if (name == QLatin1String("POWER"))
            return Value::fromNumber(std::pow(a, b));
        if (qFuzzyIsNull(b))
            return Value::error(QStringLiteral("#DIV/0!"),
                                QStringLiteral("%1 divides by zero.").arg(name));
        if (name == QLatin1String("MOD"))
            return Value::fromNumber(std::fmod(a, b));
        return Value::fromNumber(a / b * 100.0);
    }

    if (name == QLatin1String("CONCATENATE")) {
        QString text;
        for (const Argument &a : args) {
            for (const Value &v : a.values(m_lookup)) {
                if (v.isError())
                    return v;
                text.append(v.toText());
            }
        }
        return Value::fromText(text);
    }

    if (name == QLatin1String("LEN") || name == QLatin1String("UPPER")
        || name == QLatin1String("LOWER") || name == QLatin1String("TRIM")) {
        if (args.size() != 1)
            return wrongCount();
        const Value v = single(0);
        if (v.isError())
            return v;
        const QString text = v.toText();
        if (name == QLatin1String("LEN"))
            return Value::fromNumber(text.size());
        if (name == QLatin1String("UPPER"))
            return Value::fromText(text.toUpper());
        if (name == QLatin1String("LOWER"))
            return Value::fromText(text.toLower());
        return Value::fromText(text.trimmed());
    }

    if (name == QLatin1String("LEFT") || name == QLatin1String("RIGHT")) {
        if (args.isEmpty() || args.size() > 2)
            return wrongCount();
        const Value v = single(0);
        if (v.isError())
            return v;
        const int count = args.size() == 2 ? int(number(1, &ok)) : 1;
        if (!ok || count < 0)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("%1 needs a count that is not negative.").arg(name));
        return Value::fromText(name == QLatin1String("LEFT") ? v.toText().left(count)
                                                             : v.toText().right(count));
    }

    if (name == QLatin1String("MID")) {
        if (args.size() != 3)
            return wrongCount();
        const Value v = single(0);
        if (v.isError())
            return v;
        const int start = int(number(1, &ok));
        const int count = int(number(2, &ok));
        if (!ok || start < 1 || count < 0)
            return Value::error(QStringLiteral("#VALUE!"),
                                QStringLiteral("MID needs a start of 1 or more."));
        return Value::fromText(v.toText().mid(start - 1, count));
    }

    return noFunction();
}

} // namespace

// ------------------------------------------------------------------ Area ---

Area Area::normalised() const
{
    Area a;
    a.from.row = qMin(from.row, to.row);
    a.from.column = qMin(from.column, to.column);
    a.from.absoluteRow = from.absoluteRow;
    a.from.absoluteColumn = from.absoluteColumn;
    a.to.row = qMax(from.row, to.row);
    a.to.column = qMax(from.column, to.column);
    a.to.absoluteRow = to.absoluteRow;
    a.to.absoluteColumn = to.absoluteColumn;
    return a;
}

// ----------------------------------------------------------------- Value ---

double Value::toNumber(bool *ok) const
{
    if (ok)
        *ok = false;
    switch (kind) {
    case Kind::Number:
        if (ok)
            *ok = true;
        return number;
    case Kind::Text: {
        // A cell holding "1,234.50" or "£12.00" is a number a person typed.
        // Stripping the furniture is what makes SUM work on a real table.
        QString cleaned = text.trimmed();
        cleaned.remove(QLatin1Char(','));
        cleaned.remove(QLatin1Char(' '));
        bool percent = false;
        if (cleaned.endsWith(QLatin1Char('%'))) {
            percent = true;
            cleaned.chop(1);
        }
        while (!cleaned.isEmpty() && !cleaned.at(0).isDigit() && cleaned.at(0) != QLatin1Char('-')
               && cleaned.at(0) != QLatin1Char('+') && cleaned.at(0) != QLatin1Char('.'))
            cleaned.remove(0, 1);
        bool mine = false;
        const double n = cleaned.toDouble(&mine);
        if (!mine)
            return 0;
        if (ok)
            *ok = true;
        return percent ? n / 100.0 : n;
    }
    case Kind::Empty:
    case Kind::Error:
        break;
    }
    return 0;
}

QString Value::toText() const
{
    switch (kind) {
    case Kind::Number: {
        // Up to ten significant figures and no trailing zeros, so 1/3 reads as
        // a number rather than as a float's full expansion.
        QString out = QString::number(number, 'g', 10);
        return out;
    }
    case Kind::Text:
    case Kind::Error:
        return text;
    case Kind::Empty:
        break;
    }
    return QString();
}

Value Value::fromNumber(double n)
{
    Value v;
    v.kind = Kind::Number;
    v.number = n;
    return v;
}

Value Value::fromText(const QString &text)
{
    Value v;
    v.kind = Kind::Text;
    v.text = text;
    return v;
}

Value Value::error(const QString &code, const QString &detail)
{
    Value v;
    v.kind = Kind::Error;
    v.text = code;
    v.detail = detail;
    return v;
}

// ------------------------------------------------------------ references ---

QString columnName(int column)
{
    if (column < 0)
        return QString();
    QString out;
    int n = column;
    for (;;) {
        out.prepend(QChar(QLatin1Char('A').unicode() + n % 26));
        n = n / 26 - 1;
        if (n < 0)
            break;
    }
    return out;
}

int columnFromName(const QString &name)
{
    if (name.isEmpty())
        return -1;
    int value = 0;
    for (QChar c : name) {
        if (!c.isLetter())
            return -1;
        value = value * 26 + (c.toUpper().unicode() - QLatin1Char('A').unicode() + 1);
    }
    return value - 1;
}

bool parseRef(const QString &text, Ref *ref)
{
    const QRegularExpressionMatch m = refPattern().match(text.trimmed());
    if (!m.hasMatch() || m.capturedStart() != 0 || m.capturedLength() != text.trimmed().size())
        return false;
    if (ref) {
        ref->absoluteColumn = !m.captured(1).isEmpty();
        ref->column = columnFromName(m.captured(2));
        ref->absoluteRow = !m.captured(3).isEmpty();
        ref->row = m.captured(4).toInt() - 1;
    }
    return m.captured(4).toInt() >= 1;
}

QString refToString(const Ref &ref)
{
    return QStringLiteral("%1%2%3%4")
        .arg(ref.absoluteColumn ? QStringLiteral("$") : QString())
        .arg(columnName(ref.column))
        .arg(ref.absoluteRow ? QStringLiteral("$") : QString())
        .arg(ref.row + 1);
}

bool parseArea(const QString &text, Area *area)
{
    const QStringList parts = text.trimmed().split(QLatin1Char(':'));
    if (parts.size() == 1) {
        Ref one;
        if (!parseRef(parts.at(0), &one))
            return false;
        if (area)
            *area = Area{one, one};
        return true;
    }
    if (parts.size() != 2)
        return false;
    Ref from;
    Ref to;
    if (!parseRef(parts.at(0), &from) || !parseRef(parts.at(1), &to))
        return false;
    if (area)
        *area = Area{from, to}.normalised();
    return true;
}

QString areaToString(const Area &area)
{
    if (area.isSingle())
        return refToString(area.from);
    return refToString(area.from) + QLatin1Char(':') + refToString(area.to);
}

// ------------------------------------------------------------- the surface ---

QStringList functionNames()
{
    QStringList out;
    for (const FunctionEntry &e : functionTable())
        out.append(QString::fromLatin1(e.name));
    return out;
}

QString functionHelp(const QString &name)
{
    const QString wanted = name.toUpper();
    for (const FunctionEntry &e : functionTable())
        if (wanted == QLatin1String(e.name))
            return QString::fromLatin1(e.help);
    return QString();
}

bool isFunction(const QString &name)
{
    return !functionHelp(name).isEmpty();
}

Value evaluate(const QString &formula, const Lookup &lookup)
{
    QString source = formula.trimmed();
    if (source.startsWith(QLatin1Char('=')))
        source.remove(0, 1);
    if (source.trimmed().isEmpty())
        return Value::empty();
    Parser parser(source, lookup);
    return parser.parse();
}

QVector<Ref> references(const QString &formula)
{
    QVector<Ref> out;
    QString source = formula.trimmed();
    if (source.startsWith(QLatin1Char('=')))
        source.remove(0, 1);

    // The lexer is the authority on what a reference is, so the dependency
    // walk uses it rather than a second regular expression that could differ.
    Lexer lexer(source);
    Ref pending;
    bool havePending = false;
    for (;;) {
        const Token t = lexer.take();
        if (t.kind == Tok::End)
            break;
        if (t.kind == Tok::Reference) {
            if (havePending)
                out.append(pending);
            pending = t.ref;
            havePending = true;
            continue;
        }
        if (t.kind == Tok::Colon && havePending) {
            const Token end = lexer.take();
            if (end.kind == Tok::Reference) {
                const Area a = Area{pending, end.ref}.normalised();
                for (int r = a.from.row; r <= a.to.row; ++r)
                    for (int c = a.from.column; c <= a.to.column; ++c)
                        out.append(Ref{r, c, false, false});
                havePending = false;
                continue;
            }
            if (end.kind == Tok::End)
                break;
            continue;
        }
        if (havePending) {
            out.append(pending);
            havePending = false;
        }
    }
    if (havePending)
        out.append(pending);
    return out;
}

QString shiftReferences(const QString &formula, int rows, int columns)
{
    QString out;
    int at = 0;
    QRegularExpressionMatchIterator it = refPattern().globalMatch(formula);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        // Only a token that really is a reference: `A1` in `NAMED1` is not.
        const bool wordBefore = m.capturedStart() > 0
            && isNameChar(formula.at(m.capturedStart() - 1));
        const bool wordAfter = m.capturedEnd() < formula.size()
            && isNameChar(formula.at(m.capturedEnd()));
        if (wordBefore || wordAfter)
            continue;
        Ref ref;
        ref.absoluteColumn = !m.captured(1).isEmpty();
        ref.column = columnFromName(m.captured(2));
        ref.absoluteRow = !m.captured(3).isEmpty();
        ref.row = m.captured(4).toInt() - 1;
        if (!ref.absoluteRow)
            ref.row = qMax(0, ref.row + rows);
        if (!ref.absoluteColumn)
            ref.column = qMax(0, ref.column + columns);
        out.append(formula.mid(at, m.capturedStart() - at));
        out.append(refToString(ref));
        at = m.capturedEnd();
    }
    out.append(formula.mid(at));
    return out;
}

} // namespace Formula

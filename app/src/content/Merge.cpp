#include "Merge.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTextStream>

#ifdef PAGEDESIGNER_HAVE_QTSQL
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>
#endif

#include <algorithm>

namespace Content {

namespace {

QChar delimiterChar(Delimiter d)
{
    switch (d) {
    case Delimiter::Tab: return QLatin1Char('\t');
    case Delimiter::Comma: return QLatin1Char(',');
    case Delimiter::Semicolon: return QLatin1Char(';');
    case Delimiter::Paragraph: break;
    }
    return QLatin1Char(',');
}

/** One record of a delimited file, read a character at a time because a quoted
 *  field may hold the delimiter, a newline, or a doubled quote (RFC 4180). A
 *  `split()` on the delimiter gets the easy half of a CSV right and the half
 *  that matters wrong — an address with a comma in it is not an edge case, it
 *  is most addresses. */
class DelimitedReader
{
public:
    DelimitedReader(const QString &text, QChar delimiter)
        : m_text(text), m_delimiter(delimiter)
    {
    }

    bool atEnd() const { return m_at >= m_text.size(); }

    QStringList next()
    {
        QStringList fields;
        QString field;
        bool quoted = false;
        bool any = false;
        while (m_at < m_text.size()) {
            const QChar c = m_text.at(m_at++);
            if (quoted) {
                if (c == QLatin1Char('"')) {
                    if (m_at < m_text.size() && m_text.at(m_at) == QLatin1Char('"')) {
                        field.append(QLatin1Char('"'));
                        ++m_at;
                        continue;
                    }
                    quoted = false;
                    continue;
                }
                field.append(c);
                continue;
            }
            if (c == QLatin1Char('"') && field.isEmpty()) {
                quoted = true;
                any = true;
                continue;
            }
            if (c == m_delimiter) {
                fields.append(field);
                field.clear();
                any = true;
                continue;
            }
            if (c == QLatin1Char('\r')) {
                if (m_at < m_text.size() && m_text.at(m_at) == QLatin1Char('\n'))
                    ++m_at;
                fields.append(field);
                return fields;
            }
            if (c == QLatin1Char('\n')) {
                fields.append(field);
                return fields;
            }
            field.append(c);
            any = true;
        }
        if (any || !field.isEmpty())
            fields.append(field);
        return fields;
    }

private:
    QString m_text;
    QChar m_delimiter;
    int m_at = 0;
};

/** The tag soup a `<table>` is, read with a regular expression because this is
 *  not a browser and does not need to be: PagePlus reads "tables from HTML web
 *  pages" and the table it wants is `<tr>`s of `<td>`s. */
QVector<QStringList> htmlRows(const QString &html, int index, QStringList *headings)
{
    static const QRegularExpression tableRe(
        QStringLiteral("<table[^>]*>(.*?)</table>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression rowRe(
        QStringLiteral("<tr[^>]*>(.*?)</tr>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression cellRe(
        QStringLiteral("<(t[dh])[^>]*>(.*?)</\\1>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));

    QVector<QStringList> rows;
    int found = 0;
    QRegularExpressionMatchIterator tables = tableRe.globalMatch(html);
    while (tables.hasNext()) {
        const QRegularExpressionMatch table = tables.next();
        if (found++ != index)
            continue;
        bool firstRowIsHeadings = false;
        QRegularExpressionMatchIterator rowsIt = rowRe.globalMatch(table.captured(1));
        while (rowsIt.hasNext()) {
            const QRegularExpressionMatch row = rowsIt.next();
            QStringList cells;
            bool sawHeader = false;
            QRegularExpressionMatchIterator cellsIt = cellRe.globalMatch(row.captured(1));
            while (cellsIt.hasNext()) {
                const QRegularExpressionMatch cell = cellsIt.next();
                if (cell.captured(1).compare(QLatin1String("th"), Qt::CaseInsensitive) == 0)
                    sawHeader = true;
                QString text = cell.captured(2);
                text.remove(tagRe);
                text.replace(QLatin1String("&nbsp;"), QStringLiteral(" "));
                text.replace(QLatin1String("&amp;"), QStringLiteral("&"));
                text.replace(QLatin1String("&lt;"), QStringLiteral("<"));
                text.replace(QLatin1String("&gt;"), QStringLiteral(">"));
                text.replace(QLatin1String("&quot;"), QStringLiteral("\""));
                cells.append(text.simplified());
            }
            if (cells.isEmpty())
                continue;
            if (rows.isEmpty() && sawHeader) {
                firstRowIsHeadings = true;
                if (headings)
                    *headings = cells;
                continue;
            }
            rows.append(cells);
        }
        if (!firstRowIsHeadings && headings && !rows.isEmpty()) {
            *headings = rows.first();
            rows.removeFirst();
        }
        break;
    }
    return rows;
}

#ifdef PAGEDESIGNER_HAVE_QTSQL
/** A connection name nothing else is using, so two merges can read two
 *  databases at once and neither closes the other's. */
QString freeConnectionName()
{
    return QStringLiteral("pagedesigner-merge-%1")
        .arg(QUuid::createUuid().toString(QUuid::Id128));
}

/** The driver a file most likely wants. SQLite covers `.db`, `.sqlite` and
 *  Serif's own `.sdb` — which is worth trying, because a file that is not
 *  SQLite simply fails to open and says so. */
QString driverFor(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("mdb") || suffix == QLatin1String("accdb")
        || suffix == QLatin1String("dbf"))
        return QStringLiteral("QODBC");
    return QStringLiteral("QSQLITE");
}

MergeData readQuery(QSqlDatabase &db, const QString &table, QString *error)
{
    MergeData data;
    // The table name is quoted and checked rather than interpolated raw: it
    // arrives from a Select Table list, but a name with a quote in it would
    // otherwise be a way to end the statement early.
    QString safe = table;
    safe.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT * FROM \"%1\"").arg(safe))) {
        if (error)
            *error = query.lastError().text();
        return data;
    }
    const QSqlRecord record = query.record();
    for (int i = 0; i < record.count(); ++i)
        data.fields.append(record.fieldName(i));
    while (query.next()) {
        QStringList row;
        for (int i = 0; i < record.count(); ++i)
            row.append(query.value(i).toString());
        data.records.append(row);
    }
    data.normalise();
    return data;
}
#endif

} // namespace

// ------------------------------------------------------------- the tokens ---

QString sourceKindToken(SourceKind kind)
{
    switch (kind) {
    case SourceKind::None: return QStringLiteral("none");
    case SourceKind::Delimited: return QStringLiteral("delimited");
    case SourceKind::Html: return QStringLiteral("html");
    case SourceKind::Database: return QStringLiteral("database");
    case SourceKind::Odbc: return QStringLiteral("odbc");
    }
    return QStringLiteral("none");
}

SourceKind sourceKindFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("delimited")) return SourceKind::Delimited;
    if (t == QLatin1String("html")) return SourceKind::Html;
    if (t == QLatin1String("database")) return SourceKind::Database;
    if (t == QLatin1String("odbc")) return SourceKind::Odbc;
    return SourceKind::None;
}

QString sourceKindName(SourceKind kind)
{
    switch (kind) {
    case SourceKind::None: return QStringLiteral("No data");
    case SourceKind::Delimited: return QStringLiteral("Delimited text");
    case SourceKind::Html: return QStringLiteral("HTML table");
    case SourceKind::Database: return QStringLiteral("Database file");
    case SourceKind::Odbc: return QStringLiteral("ODBC");
    }
    return QStringLiteral("No data");
}

QString DataSource::describe() const
{
    switch (kind) {
    case SourceKind::None:
        return QStringLiteral("No data source");
    case SourceKind::Delimited:
        return QStringLiteral("%1 (%2)").arg(QFileInfo(path).fileName(),
                                             delimiterName(delimiter).toLower());
    case SourceKind::Html:
        return QStringLiteral("%1, table %2").arg(QFileInfo(path).fileName(),
                                                  QString::number(table.toInt() + 1));
    case SourceKind::Database:
        return QStringLiteral("%1 — %2").arg(QFileInfo(path).fileName(), table);
    case SourceKind::Odbc:
        return QStringLiteral("%1 — %2").arg(connection, table);
    }
    return QString();
}

QJsonObject DataSource::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("kind")] = sourceKindToken(kind);
    if (!path.isEmpty())
        o[QStringLiteral("path")] = path;
    if (!table.isEmpty())
        o[QStringLiteral("table")] = table;
    if (!connection.isEmpty())
        o[QStringLiteral("connection")] = connection;
    o[QStringLiteral("delimiter")] = delimiterToken(delimiter);
    return o;
}

DataSource DataSource::fromJson(const QJsonObject &o)
{
    DataSource s;
    s.kind = sourceKindFromToken(o.value(QStringLiteral("kind")).toString());
    s.path = o.value(QStringLiteral("path")).toString();
    s.table = o.value(QStringLiteral("table")).toString();
    s.connection = o.value(QStringLiteral("connection")).toString();
    s.delimiter = delimiterFromToken(o.value(QStringLiteral("delimiter")).toString());
    return s;
}

// -------------------------------------------------------------- MergeData ---

void MergeData::normalise()
{
    while (selected.size() > records.size())
        selected.removeLast();
    while (selected.size() < records.size())
        selected.append(true);
    while (included.size() > fields.size())
        included.removeLast();
    while (included.size() < fields.size())
        included.append(true);
    // Every record has a value for every field, even when the source gave a
    // short row: a letter that merged an address with four lines into a
    // template that wants five must print four and a blank, not refuse.
    for (QStringList &row : records)
        while (row.size() < fields.size())
            row.append(QString());
}

int MergeData::selectedCount() const
{
    int count = 0;
    for (int i = 0; i < records.size(); ++i)
        if (selected.value(i, true))
            ++count;
    return count;
}

QVector<int> MergeData::selectedRecords() const
{
    QVector<int> out;
    for (int i = 0; i < records.size(); ++i)
        if (selected.value(i, true))
            out.append(i);
    return out;
}

int MergeData::fieldIndex(const QString &name) const
{
    for (int i = 0; i < fields.size(); ++i)
        if (fields.at(i).compare(name, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

QString MergeData::value(int record, const QString &field) const
{
    return value(record, fieldIndex(field));
}

QString MergeData::value(int record, int field) const
{
    if (record < 0 || record >= records.size() || field < 0)
        return QString();
    return records.at(record).value(field);
}

void MergeData::selectAll(bool on)
{
    normalise();
    for (int i = 0; i < selected.size(); ++i)
        selected[i] = on;
}

void MergeData::toggleSelection()
{
    normalise();
    for (int i = 0; i < selected.size(); ++i)
        selected[i] = !selected.at(i);
}

void MergeData::includeAll(bool on)
{
    normalise();
    for (int i = 0; i < included.size(); ++i)
        included[i] = on;
}

bool MergeData::isIncluded(const QString &field) const
{
    const int index = fieldIndex(field);
    return index >= 0 && included.value(index, true);
}

QStringList MergeData::includedFields() const
{
    QStringList out;
    for (int i = 0; i < fields.size(); ++i)
        if (included.value(i, true))
            out.append(fields.at(i));
    return out;
}

QJsonObject MergeData::toJson() const
{
    QJsonObject o;
    QJsonArray names;
    for (const QString &field : fields)
        names.append(field);
    o[QStringLiteral("fields")] = names;
    QJsonArray rows;
    for (const QStringList &row : records) {
        QJsonArray line;
        for (const QString &cell : row)
            line.append(cell);
        rows.append(line);
    }
    o[QStringLiteral("records")] = rows;
    QJsonArray ticks;
    for (bool on : selected)
        ticks.append(on);
    o[QStringLiteral("selected")] = ticks;
    QJsonArray fieldTicks;
    for (bool on : included)
        fieldTicks.append(on);
    o[QStringLiteral("included")] = fieldTicks;
    o[QStringLiteral("source")] = source.toJson();
    return o;
}

MergeData MergeData::fromJson(const QJsonObject &o)
{
    MergeData data;
    for (const QJsonValue &v : o.value(QStringLiteral("fields")).toArray())
        data.fields.append(v.toString());
    for (const QJsonValue &v : o.value(QStringLiteral("records")).toArray()) {
        QStringList row;
        for (const QJsonValue &c : v.toArray())
            row.append(c.toString());
        data.records.append(row);
    }
    for (const QJsonValue &v : o.value(QStringLiteral("selected")).toArray())
        data.selected.append(v.toBool(true));
    for (const QJsonValue &v : o.value(QStringLiteral("included")).toArray())
        data.included.append(v.toBool(true));
    data.source = DataSource::fromJson(o.value(QStringLiteral("source")).toObject());
    data.normalise();
    return data;
}

// ---------------------------------------------------------------- filters ---

QString filterOpToken(FilterOp op)
{
    switch (op) {
    case FilterOp::Equals: return QStringLiteral("equals");
    case FilterOp::NotEquals: return QStringLiteral("not-equals");
    case FilterOp::Contains: return QStringLiteral("contains");
    case FilterOp::DoesNotContain: return QStringLiteral("does-not-contain");
    case FilterOp::StartsWith: return QStringLiteral("starts-with");
    case FilterOp::EndsWith: return QStringLiteral("ends-with");
    case FilterOp::GreaterThan: return QStringLiteral("greater-than");
    case FilterOp::LessThan: return QStringLiteral("less-than");
    case FilterOp::IsEmpty: return QStringLiteral("is-empty");
    case FilterOp::IsNotEmpty: return QStringLiteral("is-not-empty");
    }
    return QStringLiteral("equals");
}

FilterOp filterOpFromToken(const QString &token)
{
    const QString t = token.toLower();
    if (t == QLatin1String("not-equals")) return FilterOp::NotEquals;
    if (t == QLatin1String("contains")) return FilterOp::Contains;
    if (t == QLatin1String("does-not-contain")) return FilterOp::DoesNotContain;
    if (t == QLatin1String("starts-with")) return FilterOp::StartsWith;
    if (t == QLatin1String("ends-with")) return FilterOp::EndsWith;
    if (t == QLatin1String("greater-than")) return FilterOp::GreaterThan;
    if (t == QLatin1String("less-than")) return FilterOp::LessThan;
    if (t == QLatin1String("is-empty")) return FilterOp::IsEmpty;
    if (t == QLatin1String("is-not-empty")) return FilterOp::IsNotEmpty;
    return FilterOp::Equals;
}

QString filterOpName(FilterOp op)
{
    switch (op) {
    case FilterOp::Equals: return QStringLiteral("is");
    case FilterOp::NotEquals: return QStringLiteral("is not");
    case FilterOp::Contains: return QStringLiteral("contains");
    case FilterOp::DoesNotContain: return QStringLiteral("does not contain");
    case FilterOp::StartsWith: return QStringLiteral("starts with");
    case FilterOp::EndsWith: return QStringLiteral("ends with");
    case FilterOp::GreaterThan: return QStringLiteral("is more than");
    case FilterOp::LessThan: return QStringLiteral("is less than");
    case FilterOp::IsEmpty: return QStringLiteral("is empty");
    case FilterOp::IsNotEmpty: return QStringLiteral("is not empty");
    }
    return QStringLiteral("is");
}

QJsonObject FilterRule::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("field")] = field;
    o[QStringLiteral("op")] = filterOpToken(op);
    o[QStringLiteral("value")] = value;
    if (orWithPrevious)
        o[QStringLiteral("or")] = true;
    return o;
}

FilterRule FilterRule::fromJson(const QJsonObject &o)
{
    FilterRule r;
    r.field = o.value(QStringLiteral("field")).toString();
    r.op = filterOpFromToken(o.value(QStringLiteral("op")).toString());
    r.value = o.value(QStringLiteral("value")).toString();
    r.orWithPrevious = o.value(QStringLiteral("or")).toBool(false);
    return r;
}

namespace {

bool matches(const QString &cell, const FilterRule &rule)
{
    switch (rule.op) {
    case FilterOp::Equals:
        return cell.compare(rule.value, Qt::CaseInsensitive) == 0;
    case FilterOp::NotEquals:
        return cell.compare(rule.value, Qt::CaseInsensitive) != 0;
    case FilterOp::Contains:
        return cell.contains(rule.value, Qt::CaseInsensitive);
    case FilterOp::DoesNotContain:
        return !cell.contains(rule.value, Qt::CaseInsensitive);
    case FilterOp::StartsWith:
        return cell.startsWith(rule.value, Qt::CaseInsensitive);
    case FilterOp::EndsWith:
        return cell.endsWith(rule.value, Qt::CaseInsensitive);
    case FilterOp::GreaterThan:
    case FilterOp::LessThan: {
        // Numbers when both sides read as numbers, characters otherwise — so
        // "more than 100" works on a price column and "after M" works on a
        // surname.
        bool mine = false;
        bool theirs = false;
        const double a = Formula::Value::fromText(cell).toNumber(&mine);
        const double b = Formula::Value::fromText(rule.value).toNumber(&theirs);
        if (mine && theirs)
            return rule.op == FilterOp::GreaterThan ? a > b : a < b;
        const int order = cell.compare(rule.value, Qt::CaseInsensitive);
        return rule.op == FilterOp::GreaterThan ? order > 0 : order < 0;
    }
    case FilterOp::IsEmpty:
        return cell.trimmed().isEmpty();
    case FilterOp::IsNotEmpty:
        return !cell.trimmed().isEmpty();
    }
    return false;
}

} // namespace

int applyFilter(MergeData &data, const QVector<FilterRule> &rules)
{
    data.normalise();
    if (rules.isEmpty()) {
        data.selectAll(true);
        return data.recordCount();
    }
    for (int r = 0; r < data.recordCount(); ++r) {
        // Row by row, left to right: a rule joined with Or starts a new term
        // and a rule joined with And narrows the current one. Plain
        // left-to-right evaluation of alternating terms, which is how the
        // dialog's row-by-row builder reads.
        bool result = false;
        bool term = true;
        bool started = false;
        for (const FilterRule &rule : rules) {
            if (rule.field.isEmpty())
                continue;
            const bool hit = matches(data.value(r, rule.field), rule);
            if (!started) {
                term = hit;
                started = true;
                continue;
            }
            if (rule.orWithPrevious) {
                result = result || term;
                term = hit;
            } else {
                term = term && hit;
            }
        }
        data.selected[r] = started ? (result || term) : true;
    }
    return data.selectedCount();
}

bool sortRecords(MergeData &data, const QVector<SortKey> &keys)
{
    data.normalise();
    if (keys.isEmpty() || data.recordCount() < 2)
        return false;
    QVector<int> order;
    for (int i = 0; i < data.recordCount(); ++i)
        order.append(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        for (const SortKey &key : keys) {
            if (key.column < 0 || key.column >= data.fieldCount())
                continue;
            const QString x = data.value(a, key.column);
            const QString y = data.value(b, key.column);
            int comparison = 0;
            bool mine = false;
            bool theirs = false;
            const double nx = Formula::Value::fromText(x).toNumber(&mine);
            const double ny = Formula::Value::fromText(y).toNumber(&theirs);
            if (key.numeric || (mine && theirs))
                comparison = qFuzzyCompare(nx + 1.0, ny + 1.0) ? 0 : (nx < ny ? -1 : 1);
            else
                comparison = QString::compare(x, y, Qt::CaseInsensitive);
            if (comparison != 0)
                return key.ascending ? comparison < 0 : comparison > 0;
        }
        return false;
    });
    QVector<QStringList> records;
    QVector<bool> selected;
    for (int i : order) {
        records.append(data.records.at(i));
        selected.append(data.selected.value(i, true));
    }
    data.records = records;
    data.selected = selected;
    return true;
}

// ---------------------------------------------------------------- readers ---

MergeData parseDelimited(const QString &text, Delimiter delimiter, const QString &name)
{
    MergeData data;
    Delimiter used = delimiter;
    if (used == Delimiter::Paragraph)
        used = detectDelimiter(text);
    if (used == Delimiter::Paragraph)
        used = Delimiter::Comma; // one column per line is still a column
    DelimitedReader reader(text, delimiterChar(used));
    bool first = true;
    while (!reader.atEnd()) {
        const QStringList row = reader.next();
        if (row.isEmpty())
            continue;
        if (first) {
            data.fields = row;
            for (QString &field : data.fields)
                field = field.trimmed();
            first = false;
            continue;
        }
        // A trailing newline gives one empty field; a record of nothing but
        // empty fields is not a record.
        bool anything = false;
        for (const QString &cell : row)
            if (!cell.trimmed().isEmpty())
                anything = true;
        if (!anything)
            continue;
        data.records.append(row);
    }
    data.source.kind = SourceKind::Delimited;
    data.source.path = name;
    data.source.delimiter = used;
    data.normalise();
    return data;
}

MergeData readDelimited(const QString &path, Delimiter delimiter, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("%1 could not be opened: %2")
                         .arg(QFileInfo(path).fileName(), file.errorString());
        return MergeData();
    }
    QTextStream stream(&file);
    stream.setAutoDetectUnicode(true);
    MergeData data = parseDelimited(stream.readAll(), delimiter, path);
    if (data.fields.isEmpty() && error)
        *error = QStringLiteral("%1 holds no fields — the first line should name them.")
                     .arg(QFileInfo(path).fileName());
    return data;
}

QStringList htmlTables(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("%1 could not be opened: %2")
                         .arg(QFileInfo(path).fileName(), file.errorString());
        return {};
    }
    QTextStream stream(&file);
    const QString html = stream.readAll();
    QStringList out;
    for (int i = 0;; ++i) {
        QStringList headings;
        const QVector<QStringList> rows = htmlRows(html, i, &headings);
        if (rows.isEmpty() && headings.isEmpty())
            break;
        out.append(QStringLiteral("Table %1 — %2 records of %3")
                       .arg(i + 1)
                       .arg(rows.size())
                       .arg(headings.isEmpty() ? QStringLiteral("unnamed fields")
                                               : headings.join(QStringLiteral(", "))));
    }
    if (out.isEmpty() && error)
        *error = QStringLiteral("%1 holds no tables.").arg(QFileInfo(path).fileName());
    return out;
}

MergeData parseHtmlTable(const QString &html, int index, QString *error)
{
    MergeData data;
    QStringList headings;
    const QVector<QStringList> rows = htmlRows(html, index, &headings);
    if (headings.isEmpty() && rows.isEmpty()) {
        if (error)
            *error = QStringLiteral("There is no table %1 in that file.").arg(index + 1);
        return data;
    }
    data.fields = headings;
    data.records = rows;
    data.source.kind = SourceKind::Html;
    data.source.table = QString::number(index);
    data.normalise();
    return data;
}

MergeData readHtmlTable(const QString &path, int index, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QStringLiteral("%1 could not be opened: %2")
                         .arg(QFileInfo(path).fileName(), file.errorString());
        return MergeData();
    }
    QTextStream stream(&file);
    MergeData data = parseHtmlTable(stream.readAll(), index, error);
    data.source.path = path;
    return data;
}

bool databaseSupported()
{
#ifdef PAGEDESIGNER_HAVE_QTSQL
    return true;
#else
    return false;
#endif
}

QStringList databaseDrivers()
{
#ifdef PAGEDESIGNER_HAVE_QTSQL
    return QSqlDatabase::drivers();
#else
    return {};
#endif
}

#ifdef PAGEDESIGNER_HAVE_QTSQL

QStringList databaseTables(const QString &path, QString *error)
{
    if (!QFileInfo::exists(path)) {
        if (error)
            *error = QStringLiteral("%1 is not there.").arg(QFileInfo(path).fileName());
        return {};
    }
    const QString name = freeConnectionName();
    QStringList tables;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(driverFor(path), name);
        db.setDatabaseName(path);
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            tables = db.tables(QSql::Tables);
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    if (tables.isEmpty() && error && error->isEmpty())
        *error = QStringLiteral("%1 holds no tables.").arg(QFileInfo(path).fileName());
    return tables;
}

MergeData readDatabase(const QString &path, const QString &table, QString *error)
{
    MergeData data;
    const QString name = freeConnectionName();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(driverFor(path), name);
        db.setDatabaseName(path);
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            QString wanted = table;
            if (wanted.isEmpty()) {
                const QStringList tables = db.tables(QSql::Tables);
                wanted = tables.value(0);
            }
            if (wanted.isEmpty()) {
                if (error)
                    *error = QStringLiteral("%1 holds no tables.")
                                 .arg(QFileInfo(path).fileName());
            } else {
                data = readQuery(db, wanted, error);
                data.source.kind = SourceKind::Database;
                data.source.path = path;
                data.source.table = wanted;
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return data;
}

QStringList odbcTables(const QString &connection, QString *error)
{
    const QString name = freeConnectionName();
    QStringList tables;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QODBC"), name);
        db.setDatabaseName(connection);
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            tables = db.tables(QSql::Tables);
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return tables;
}

MergeData readOdbc(const QString &connection, const QString &table, QString *error)
{
    MergeData data;
    const QString name = freeConnectionName();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QODBC"), name);
        db.setDatabaseName(connection);
        if (!db.open()) {
            if (error)
                *error = db.lastError().text();
        } else {
            QString wanted = table;
            if (wanted.isEmpty())
                wanted = db.tables(QSql::Tables).value(0);
            if (wanted.isEmpty()) {
                if (error)
                    *error = QStringLiteral("That connection offers no tables.");
            } else {
                data = readQuery(db, wanted, error);
                data.source.kind = SourceKind::Odbc;
                data.source.connection = connection;
                data.source.table = wanted;
            }
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
    return data;
}

#else // no Qt SQL

namespace {
/** The one sentence every database path says in a build without Qt SQL. Said
 *  rather than silently returning nothing, so the dialog can repeat it. */
QString noSql()
{
    return QStringLiteral("This build has no database support: Qt's SQL module was not "
                          "found when it was compiled. CSV and HTML table sources still "
                          "work.");
}
} // namespace

QStringList databaseTables(const QString &, QString *error)
{
    if (error)
        *error = noSql();
    return {};
}

MergeData readDatabase(const QString &, const QString &, QString *error)
{
    if (error)
        *error = noSql();
    return MergeData();
}

QStringList odbcTables(const QString &, QString *error)
{
    if (error)
        *error = noSql();
    return {};
}

MergeData readOdbc(const QString &, const QString &, QString *error)
{
    if (error)
        *error = noSql();
    return MergeData();
}

#endif

MergeData reread(const DataSource &source, QString *error)
{
    switch (source.kind) {
    case SourceKind::None:
        break;
    case SourceKind::Delimited:
        return readDelimited(source.path, source.delimiter, error);
    case SourceKind::Html:
        return readHtmlTable(source.path, source.table.toInt(), error);
    case SourceKind::Database:
        return readDatabase(source.path, source.table, error);
    case SourceKind::Odbc:
        return readOdbc(source.connection, source.table, error);
    }
    if (error)
        *error = QStringLiteral("There is no data source to read again.");
    return MergeData();
}

// ------------------------------------------------------------- the fields ---

QString fieldToken(const QString &field)
{
    return QStringLiteral("«%1»").arg(field);
}

QStringList fieldsIn(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("«([^«»]*)»"));
    QStringList out;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext())
        out.append(it.next().captured(1));
    return out;
}

QString substituteFields(const QString &text, const MergeData &data, int record)
{
    static const QRegularExpression re(QStringLiteral("«([^«»]*)»"));
    QString out;
    int at = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append(text.mid(at, m.capturedStart() - at));
        out.append(data.value(record, m.captured(1)));
        at = m.capturedEnd();
    }
    out.append(text.mid(at));
    return out;
}

QString mergeSourceField(const QString &source)
{
    static const QLatin1String prefix("merge:");
    if (!source.startsWith(prefix))
        return QString();
    return source.mid(prefix.size());
}

QString mergeSource(const QString &field)
{
    return QStringLiteral("merge:%1").arg(field);
}

} // namespace Content

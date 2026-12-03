#pragma once

#include "Table.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

// Mail and Photo Merge: the data (`X5` p. 172, `X9` p. 68's QR code fields;
// UI spec §14.24 and §10's "Part of a mail-merge repeating area").
//
// `X5` p. 163 lists the sources: "Serif databases (*.sdb), Microsoft Access,
// dBASE, as well as from HTML files, Excel files, ODBC, and various delimited
// text files". Of those, the ones that can be read without a proprietary
// library are **delimited text** (CSV and friends), **HTML tables**, and
// anything with a **Qt SQL driver** — which on a normal installation is
// SQLite, ODBC, MySQL and PostgreSQL. Access and dBASE are reachable through
// ODBC where a driver is installed, which is also how PagePlus reached them.
// Qt's SQL module is optional at build time for the same reason Hunspell and
// LittleCMS are: a machine without the drivers is a machine where the dialog
// says so, not one where the build fails. `databaseSupported()` reports which
// build this is.
//
// A **merge field** in text is written `«Name»` — the guillemets PagePlus
// shows, and characters nobody types by accident. A picture frame's merge
// field is a `source` of `merge:Name`, the same shape as the `asset:` sources
// already in the model, and a QR code's is `«Name»` inside its content. One
// substitution pass over a copy of the template is the whole merge; it lives
// in `Doc::Publication` because only the publication can clone pages.
namespace Content {

/** Where the data came from. Kept with the data so the Merge List can say
 *  what it is a list of, and so a saved publication can re-read it. */
enum class SourceKind {
    None,
    /** A delimited text file: CSV, TSV, or semicolon-separated. */
    Delimited,
    /** A table in an HTML file. */
    Html,
    /** A database file a Qt SQL driver can open — SQLite, and anything else
     *  installed. */
    Database,
    /** A live ODBC connection. */
    Odbc,
};

QString sourceKindToken(SourceKind kind);
SourceKind sourceKindFromToken(const QString &token);
QString sourceKindName(SourceKind kind);

struct DataSource
{
    SourceKind kind = SourceKind::None;
    /** The file, for Delimited, Html and Database. */
    QString path;
    /** Which table, for the multi-table sources — `X5` p. 163's Select
     *  Table dialog. For Html it is the table's index as a string, because an
     *  HTML table has no name of its own. */
    QString table;
    /** The ODBC connection string or DSN name. */
    QString connection;
    /** The delimiter a text source was read with, so re-reading it gives the
     *  same fields. */
    Delimiter delimiter = Delimiter::Comma;

    QString describe() const;
    QJsonObject toJson() const;
    static DataSource fromJson(const QJsonObject &o);
};

/** §14.24's Merge List: the fields, the records, and which of them are in. */
struct MergeData
{
    QStringList fields;
    QVector<QStringList> records;
    /** One per record. `X5` p. 163's Select All / Toggle Select / Filter all
     *  act on this; a record that is not selected is not merged. */
    QVector<bool> selected;
    /** Which fields are included — `X5`'s Select Fields dialog. A field that
     *  is not included is still in `fields` and still readable; it simply is
     *  not offered by the Insert Merge Field menu. */
    QVector<bool> included;
    DataSource source;

    int recordCount() const { return records.size(); }
    int fieldCount() const { return fields.size(); }
    int selectedCount() const;
    /** The indices of the selected records, in order — what the merge walks. */
    QVector<int> selectedRecords() const;
    int fieldIndex(const QString &name) const;
    /** Record @a record's @a field, or an empty string. */
    QString value(int record, const QString &field) const;
    QString value(int record, int field) const;

    void selectAll(bool on = true);
    /** Invert every record's selection — `X5`'s Toggle Select. */
    void toggleSelection();
    void includeAll(bool on = true);
    bool isIncluded(const QString &field) const;
    /** The fields the Insert Merge Field menu offers. */
    QStringList includedFields() const;
    bool isEmpty() const { return fields.isEmpty() && records.isEmpty(); }
    /** Make `selected` and `included` the right length, with anything new
     *  switched on. Called by every reader, so no reader has to remember. */
    void normalise();

    QJsonObject toJson() const;
    static MergeData fromJson(const QJsonObject &o);
};

/** §14.24's Filter Records tab. */
enum class FilterOp {
    Equals,
    NotEquals,
    Contains,
    DoesNotContain,
    StartsWith,
    EndsWith,
    GreaterThan,
    LessThan,
    IsEmpty,
    IsNotEmpty,
};

QString filterOpToken(FilterOp op);
FilterOp filterOpFromToken(const QString &token);
QString filterOpName(FilterOp op);

struct FilterRule
{
    QString field;
    FilterOp op = FilterOp::Equals;
    QString value;
    /** Joined to the rule before it with Or rather than And — `X5` p. 164's
     *  "Boolean operators And and Or to build up your filter criteria
     *  row-by-row". */
    bool orWithPrevious = false;

    QJsonObject toJson() const;
    static FilterRule fromJson(const QJsonObject &o);
};

/** Select exactly the records @a rules admit. An empty rule list selects
 *  everything. Returns how many are selected afterwards. */
int applyFilter(MergeData &data, const QVector<FilterRule> &rules);
/** Sort the records on up to three keys — the Sort Records tab. The selection
 *  travels with the records it is about. */
bool sortRecords(MergeData &data, const QVector<SortKey> &keys);

// ---------------------------------------------------------------- readers ---

/** A delimited text file. The first line is the field names. @a delimiter of
 *  `Delimiter::Paragraph` means "work it out", which is what the Open dialog
 *  does. Quoted fields with embedded delimiters, newlines and doubled quotes
 *  are read as RFC 4180 describes. */
MergeData readDelimited(const QString &path, Delimiter delimiter, QString *error = nullptr);
/** The same, from text already in hand — what the tests use and what a paste
 *  into the Merge List would. */
MergeData parseDelimited(const QString &text, Delimiter delimiter,
                         const QString &name = {});

/** How many tables an HTML file holds, and a one-line description of each —
 *  its caption, or its first row. */
QStringList htmlTables(const QString &path, QString *error = nullptr);
/** Table @a index of an HTML file. `<th>` cells in the first row are the field
 *  names; without them the first `<tr>` is used. */
MergeData readHtmlTable(const QString &path, int index = 0, QString *error = nullptr);
MergeData parseHtmlTable(const QString &html, int index = 0, QString *error = nullptr);

/** True when this build has Qt's SQL module, so the database and ODBC paths
 *  work. */
bool databaseSupported();
/** The Qt SQL drivers this installation has — what the dialog lists. */
QStringList databaseDrivers();
/** The tables in a database file, for the Select Table step. */
QStringList databaseTables(const QString &path, QString *error = nullptr);
MergeData readDatabase(const QString &path, const QString &table, QString *error = nullptr);
QStringList odbcTables(const QString &connection, QString *error = nullptr);
MergeData readOdbc(const QString &connection, const QString &table,
                   QString *error = nullptr);

/** Re-read whatever @a source names. What "the data has changed, merge again"
 *  needs, and what opening a publication with a merge list in it offers. */
MergeData reread(const DataSource &source, QString *error = nullptr);

// ------------------------------------------------------------- the fields ---

/** `«Name»` — the token a merge field is written as in text. */
QString fieldToken(const QString &field);
/** Every field named in @a text, in the order they appear, duplicates
 *  included. */
QStringList fieldsIn(const QString &text);
/** @a text with every `«Name»` replaced by record @a record's value. A field
 *  the data has not got is replaced by nothing rather than left as a token:
 *  a printed letter must not say `«Surname»`. */
QString substituteFields(const QString &text, const MergeData &data, int record);

/** The field a `merge:Name` source names, or an empty string. */
QString mergeSourceField(const QString &source);
/** The source string for a picture merge field. */
QString mergeSource(const QString &field);

} // namespace Content

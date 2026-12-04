#include "Form.h"

#include <QJsonArray>

namespace Content {
namespace {

struct Token
{
    const char *token;
    const char *name;
};

const Token kKinds[] = {
    {"none", "Not a form field"},
    {"text", "Text field"},
    {"check-box", "Check box"},
    {"radio-button", "Radio button"},
    {"combo-box", "Drop-down list"},
    {"list-box", "List box"},
    {"button", "Button"},
    {"signature", "Signature"},
};

const Token kActions[] = {
    {"none", "Nothing"},
    {"submit", "Submit the form"},
    {"reset", "Reset the form"},
};

const Token kFormats[] = {
    {"fdf", "Form Data Format"},
    {"html", "HTML form post"},
    {"pdf", "The filled-in PDF"},
};

template <int N>
QString tokenOf(int value, const Token (&table)[N])
{
    return value >= 0 && value < N ? QString::fromLatin1(table[value].token) : QString();
}

template <typename Enum, int N>
Enum fromTokenOf(const QString &token, const Token (&table)[N], bool *ok)
{
    for (int i = 0; i < N; ++i) {
        if (QLatin1String(table[i].token) == token) {
            if (ok)
                *ok = true;
            return Enum(i);
        }
    }
    if (ok)
        *ok = false;
    return Enum(0);
}

} // namespace

QString fieldKindToken(FieldKind kind)
{
    return tokenOf(int(kind), kKinds);
}

FieldKind fieldKindFromToken(const QString &token, bool *ok)
{
    return fromTokenOf<FieldKind>(token, kKinds, ok);
}

QString fieldKindName(FieldKind kind)
{
    return int(kind) >= 0 && int(kind) < 8 ? QString::fromLatin1(kKinds[int(kind)].name)
                                           : QString();
}

bool hasOptions(FieldKind kind)
{
    return kind == FieldKind::ComboBox || kind == FieldKind::ListBox;
}

QString buttonActionToken(ButtonAction action)
{
    return tokenOf(int(action), kActions);
}

ButtonAction buttonActionFromToken(const QString &token, bool *ok)
{
    return fromTokenOf<ButtonAction>(token, kActions, ok);
}

QString submitFormatToken(SubmitFormat format)
{
    return tokenOf(int(format), kFormats);
}

SubmitFormat submitFormatFromToken(const QString &token, bool *ok)
{
    return fromTokenOf<SubmitFormat>(token, kFormats, ok);
}

QJsonObject FormField::toJson() const
{
    QJsonObject o;
    if (kind == FieldKind::None)
        return o;
    o[QStringLiteral("kind")] = fieldKindToken(kind);
    if (!name.isEmpty())
        o[QStringLiteral("name")] = name;
    if (!tooltip.isEmpty())
        o[QStringLiteral("tooltip")] = tooltip;
    if (!value.isEmpty())
        o[QStringLiteral("value")] = value;
    if (!options.isEmpty())
        o[QStringLiteral("options")] = QJsonArray::fromStringList(options);
    if (required)
        o[QStringLiteral("required")] = true;
    if (readOnly)
        o[QStringLiteral("readOnly")] = true;
    if (multiline)
        o[QStringLiteral("multiline")] = true;
    if (password)
        o[QStringLiteral("password")] = true;
    if (maximumLength > 0)
        o[QStringLiteral("maximumLength")] = maximumLength;
    if (multiSelect)
        o[QStringLiteral("multiSelect")] = true;
    if (checked)
        o[QStringLiteral("checked")] = true;
    if (!exportValue.isEmpty())
        o[QStringLiteral("exportValue")] = exportValue;
    if (action != ButtonAction::None)
        o[QStringLiteral("action")] = buttonActionToken(action);
    if (!submitUrl.isEmpty())
        o[QStringLiteral("submitUrl")] = submitUrl;
    if (submitFormat != SubmitFormat::Fdf)
        o[QStringLiteral("submitFormat")] = submitFormatToken(submitFormat);
    if (!caption.isEmpty())
        o[QStringLiteral("caption")] = caption;
    return o;
}

FormField FormField::fromJson(const QJsonObject &o)
{
    FormField f;
    if (o.isEmpty())
        return f;
    f.kind = fieldKindFromToken(o.value(QStringLiteral("kind")).toString());
    f.name = o.value(QStringLiteral("name")).toString();
    f.tooltip = o.value(QStringLiteral("tooltip")).toString();
    f.value = o.value(QStringLiteral("value")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("options")).toArray())
        f.options << v.toString();
    f.required = o.value(QStringLiteral("required")).toBool();
    f.readOnly = o.value(QStringLiteral("readOnly")).toBool();
    f.multiline = o.value(QStringLiteral("multiline")).toBool();
    f.password = o.value(QStringLiteral("password")).toBool();
    f.maximumLength = o.value(QStringLiteral("maximumLength")).toInt();
    f.multiSelect = o.value(QStringLiteral("multiSelect")).toBool();
    f.checked = o.value(QStringLiteral("checked")).toBool();
    f.exportValue = o.value(QStringLiteral("exportValue")).toString();
    f.action = buttonActionFromToken(o.value(QStringLiteral("action")).toString());
    f.submitUrl = o.value(QStringLiteral("submitUrl")).toString();
    f.submitFormat = submitFormatFromToken(o.value(QStringLiteral("submitFormat")).toString());
    f.caption = o.value(QStringLiteral("caption")).toString();
    return f;
}

bool FormField::operator==(const FormField &o) const
{
    return kind == o.kind && name == o.name && tooltip == o.tooltip && value == o.value
        && options == o.options && required == o.required && readOnly == o.readOnly
        && multiline == o.multiline && password == o.password
        && maximumLength == o.maximumLength && multiSelect == o.multiSelect
        && checked == o.checked && exportValue == o.exportValue && action == o.action
        && submitUrl == o.submitUrl && submitFormat == o.submitFormat
        && caption == o.caption;
}

} // namespace Content

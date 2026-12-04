#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

// PDF form fields (parity J, "PDF forms: form fields, submit, collect data";
// `X5` ch. 10).
//
// A form field is a property of an object rather than a kind of object. That
// is X5's own model — "you can convert an existing object into a form field"
// — and it is also the only one that works: a form's text box has a fill, a
// line, a corner radius and a text style like anything else on the page, and
// making it a separate type would mean a second implementation of all of them.
//
// So `Doc::PageObject::form` is one of these, and a field with
// `Kind::None` is an ordinary object. The page draws it as whatever it is; the
// PDF writer adds an annotation over it.
namespace Content {

/** The field types `X5` ch. 10 offers. */
enum class FieldKind {
    /** Not a form field. */
    None,
    /** A line, or a paragraph, of typed text. */
    Text,
    /** On or off, on its own. */
    CheckBox,
    /** One of a group: fields sharing a name are one group, which is how PDF
     *  itself expresses it. */
    RadioButton,
    /** A drop-down list of the options. */
    ComboBox,
    /** A scrolling list of the options. */
    ListBox,
    /** A button that does something: submit, reset, or nothing. */
    Button,
    /** A place to sign. */
    Signature,
};

QString fieldKindToken(FieldKind kind);
FieldKind fieldKindFromToken(const QString &token, bool *ok = nullptr);
QString fieldKindName(FieldKind kind);
/** True for the two that take a list of options. */
bool hasOptions(FieldKind kind);

/** What a Button does when it is pressed. */
enum class ButtonAction {
    None,
    /** Send the filled-in fields to `submitUrl`. */
    Submit,
    /** Put every field back to its default. */
    Reset,
};

QString buttonActionToken(ButtonAction action);
ButtonAction buttonActionFromToken(const QString &token, bool *ok = nullptr);

/** How a submitted form travels. `X5` ch. 10's "collect data": a form can post
 *  to a web address, or produce an FDF file the author reads back. */
enum class SubmitFormat {
    /** Form Data Format — a small file the author opens. */
    Fdf,
    /** An HTML form post, which is what a web script expects. */
    Html,
    /** The whole filled-in PDF. */
    Pdf,
};

QString submitFormatToken(SubmitFormat format);
SubmitFormat submitFormatFromToken(const QString &token, bool *ok = nullptr);

struct FormField
{
    FieldKind kind = FieldKind::None;
    /** The field's name, which is what the collected data is keyed by. Fields
     *  that share a name are one field with several places to appear — which
     *  is how a radio group works and how "your name" on page 1 and page 4 can
     *  be the same answer. */
    QString name;
    /** The hint shown on hover. */
    QString tooltip;
    /** What it starts as. */
    QString value;
    /** The options, for a combo or a list. */
    QStringList options;

    bool required = false;
    bool readOnly = false;
    /** A text field that takes more than one line. */
    bool multiline = false;
    /** A text field whose characters are hidden. */
    bool password = false;
    /** How many characters a text field takes, or 0 for no limit. */
    int maximumLength = 0;
    /** A list box that takes more than one selection. */
    bool multiSelect = false;
    /** A check box or radio button that starts on. */
    bool checked = false;
    /** What this radio button's group is set to when this one is picked.
     *  Empty takes the field's own name, which is right for a two-option
     *  group and wrong for a five-option one, so the dialog fills it in. */
    QString exportValue;

    ButtonAction action = ButtonAction::None;
    QString submitUrl;
    SubmitFormat submitFormat = SubmitFormat::Fdf;
    /** The button's caption. Empty uses the object's own text. */
    QString caption;

    bool isSet() const { return kind != FieldKind::None; }

    QJsonObject toJson() const;
    static FormField fromJson(const QJsonObject &o);
    bool operator==(const FormField &o) const;
    bool operator!=(const FormField &o) const { return !(*this == o); }
};

} // namespace Content

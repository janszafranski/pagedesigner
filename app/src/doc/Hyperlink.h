#pragma once

#include <QString>
#include <QStringList>

// A hyperlink's target, as one string.
//
// `PageObject::link` has held "a `#` and a page number, or a URL" since `P1`,
// and the PDF writer has emitted link annotations from it since `P8`. UI spec
// §9.32 asks for six kinds of target rather than two, so the string grows a
// prefix per kind instead of the object growing five fields: the kind is not
// independent data, it is a reading of the target, and two fields that can
// disagree about what a link is are two fields that eventually do.
//
//     #4                     page 4
//     @<object id>           an anchor: a named object, wherever it is
//     mailto:a@b.c           an email address
//     file:/home/jan/x.pdf   a file on the machine
//     pdf:next-page          a PDF viewer action
//     https://example.com    an internet page — anything else
//
// Only the first two and the bare URL existed before; a file that holds one
// reads back as the same kind it was saved as.
namespace Doc {

enum class LinkKind {
    None,
    Page,
    Anchor,
    Internet,
    Email,
    File,
    PdfAction,
};

/** What @a link is. An empty string is `None`; anything unrecognised is an
 *  internet page, which is what a bare URL has always been. */
LinkKind linkKind(const QString &link);

/** The part after the prefix: the page number as text, the object id, the
 *  address, the path, the action token, or the whole URL. */
QString linkTarget(const QString &link);

/** @a target, of @a kind, as the stored string. */
QString makeLink(LinkKind kind, const QString &target);

/** The kind's name as §9.32's Target Kind drop-down shows it. */
QString linkKindLabel(LinkKind kind);
/** The kind's token in `.pagc` — unused by the format, which stores the whole
 *  string, and used by the tests and the Hyperlink Manager. */
QString linkKindToken(LinkKind kind);

/** §9.32's five PDF actions, as tokens. The order is the order the drop-down
 *  shows them in. */
QStringList pdfActionTokens();
/** A PDF action token's label, or an empty string for one that is not ours. */
QString pdfActionLabel(const QString &token);

/** One line describing @a link for the Hyperlink Manager and for a hint —
 *  "Page 4", "mailto:jan@example.com", "Next page". @a anchorName is used for
 *  an anchor link and may be empty. */
QString linkDescription(const QString &link, const QString &anchorName = QString());

} // namespace Doc

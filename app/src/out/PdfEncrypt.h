#pragma once

#include <QByteArray>
#include <QString>

// A password on a published PDF (JAN-1088).
//
// **AES-256, the PDF 2.0 standard security handler** (ISO 32000-2 §7.6.4,
// revision 6). Not RC4 and not AES-128: both are deprecated in PDF 2.0, and
// revision 6 is what every current reader — Okular and the rest of Poppler,
// pdf.js in Firefox, PDFium in Chrome and Qt PDF, Acrobat — opens.
//
// **Through libqpdf rather than our own cipher.** The writer in Pdf.h keeps
// every value as finished bytes, so encrypting each string and stream in
// place would mean a second serialiser and an AES of our own; qpdf is the
// reference implementation of exactly this, it is Apache-2.0, and the tests
// already use its command line as the external opinion on a file. The page
// writer makes the file in memory and qpdf writes the encrypted one, so the
// unprotected bytes never reach the disk. Optional, like jxrlib: a build
// without it greys the controls out and says which package brings them back.
//
// **Never in a PDF/X file.** ISO 15930 forbids encryption in every one of the
// five profiles, so the dialog greys it out for them and `publishPdf()`
// refuses rather than writing a file that claims a conformance it has not got.
namespace Out {

struct PdfSecurity
{
    /** Asked for before the file opens. Empty: anyone can open it. */
    QString openPassword;
    /** The owner password, which lifts the restrictions below. Empty: there
     *  are no restrictions and the three `allow` flags are not read. */
    QString permissionsPassword;
    bool allowPrinting = true;
    /** Copying text and pictures out. Screen readers are always allowed —
     *  the file may be tagged for them (JAN-1087). */
    bool allowCopying = true;
    /** Changing the file: pages, comments, content. Filling in its form
     *  fields stays allowed, because that is using the form, not editing it. */
    bool allowEditing = true;

    /** True when the file is to be encrypted at all. */
    bool isSet() const { return !openPassword.isEmpty() || !permissionsPassword.isEmpty(); }
};

/** True when this build can encrypt — when it was linked against libqpdf. */
bool pdfEncryptionSupported();
/** The sentence the dialog shows when it cannot. */
QString pdfEncryptionUnsupportedReason();

/** Write @a plain, a complete unencrypted PDF, to @a path encrypted with
 *  @a security. False, with @a error set, when qpdf cannot read @a plain or
 *  the file cannot be written. */
bool encryptPdf(const QByteArray &plain, const PdfSecurity &security, const QString &path,
                QString *error);

} // namespace Out

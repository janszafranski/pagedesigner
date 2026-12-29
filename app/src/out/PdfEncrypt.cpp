#include "PdfEncrypt.h"

#include <QSaveFile>

#ifdef PAGEDESIGNER_HAVE_QPDF
#include <qpdf/Buffer.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFWriter.hh>

#include <exception>
#endif

namespace Out {

bool pdfEncryptionSupported()
{
#ifdef PAGEDESIGNER_HAVE_QPDF
    return true;
#else
    return false;
#endif
}

QString pdfEncryptionUnsupportedReason()
{
    return QStringLiteral("This build has no PDF encryption. It needs the qpdf library: "
                          "on Arch or CachyOS sudo pacman -S qpdf, on Debian or Ubuntu "
                          "sudo apt install libqpdf-dev, then build again.");
}

bool encryptPdf(const QByteArray &plain, const PdfSecurity &security, const QString &path,
                QString *error)
{
#ifdef PAGEDESIGNER_HAVE_QPDF
    QByteArray encrypted;
    try {
        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processMemoryFile("publication", plain.constData(), size_t(plain.size()));
        QPDFWriter writer(pdf);
        writer.setOutputMemory();
        // Revision 6 takes its passwords as UTF-8 (ISO 32000-2 §7.6.4.3.3).
        const QByteArray user = security.openPassword.toUtf8();
        const bool restricted = !security.permissionsPassword.isEmpty();
        // No permissions password means nothing is restricted, so the owner
        // password may as well be the open one: it unlocks nothing more.
        const QByteArray owner = restricted ? security.permissionsPassword.toUtf8()
                                            : user;
        const bool print = !restricted || security.allowPrinting;
        const bool copy = !restricted || security.allowCopying;
        const bool edit = !restricted || security.allowEditing;
        writer.setR6EncryptionParameters(user.constData(), owner.constData(),
                                         /*allow_accessibility*/ true,
                                         /*allow_extract*/ copy,
                                         /*allow_assemble*/ edit,
                                         /*allow_annotate_and_form*/ edit,
                                         /*allow_form_filling*/ true,
                                         /*allow_modify_other*/ edit,
                                         print ? qpdf_r3p_full : qpdf_r3p_none,
                                         /*encrypt_metadata*/ true);
        writer.write();
        const std::shared_ptr<Buffer> buffer = writer.getBufferSharedPointer();
        encrypted = QByteArray(reinterpret_cast<const char *>(buffer->getBuffer()),
                               qsizetype(buffer->getSize()));
    } catch (const std::exception &e) {
        if (error)
            *error = QStringLiteral("the PDF could not be encrypted: %1")
                         .arg(QString::fromLocal8Bit(e.what()));
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(encrypted) != encrypted.size()
        || !file.commit()) {
        if (error)
            *error = QStringLiteral("%1 could not be written: %2").arg(path, file.errorString());
        return false;
    }
    return true;
#else
    Q_UNUSED(plain)
    Q_UNUSED(security)
    Q_UNUSED(path)
    if (error)
        *error = pdfEncryptionUnsupportedReason();
    return false;
#endif
}

} // namespace Out

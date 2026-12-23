#include "AiKeys.h"

#include <QHash>

#if defined(PAGEDESIGNER_HAVE_QTKEYCHAIN)
#include <QEventLoop>
#include <qt6keychain/keychain.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <wincred.h>
#endif

namespace App::AiKeys {

namespace {

// One service name for the whole application; the provider is the account.
const QString kService = QStringLiteral("just a PAGEdesigner");

bool g_memory = false;
QHash<QString, QString> &memory()
{
    static QHash<QString, QString> keys;
    return keys;
}

#if defined(PAGEDESIGNER_HAVE_QTKEYCHAIN)
// QtKeychain is asynchronous. A key is read when Generate is pressed and
// written when Options closes, both moments a person is waiting anyway, so the
// job is run to completion here rather than threading callbacks through two
// dialogs.
template <typename Job>
bool run(Job &job, QString *error)
{
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
    if (job.error() == QKeychain::NoError || job.error() == QKeychain::EntryNotFound)
        return true;
    if (error)
        *error = job.errorString();
    return false;
}
#elif defined(Q_OS_WIN)
std::wstring target(const QString &provider)
{
    return (kService + QLatin1Char('/') + provider).toStdWString();
}
#endif

} // namespace

bool available()
{
    if (g_memory)
        return true;
#if defined(PAGEDESIGNER_HAVE_QTKEYCHAIN) || defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

QString storeName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows Credential Manager");
#else
    return QStringLiteral("the system keyring");
#endif
}

QString read(const QString &provider, QString *error)
{
    if (g_memory)
        return memory().value(provider);
#if defined(PAGEDESIGNER_HAVE_QTKEYCHAIN)
    QKeychain::ReadPasswordJob job(kService);
    job.setAutoDelete(false);
    job.setKey(provider);
    if (!run(job, error))
        return {};
    return job.textData();
#elif defined(Q_OS_WIN)
    PCREDENTIALW cred = nullptr;
    const std::wstring name = target(provider);
    if (!CredReadW(name.c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
        if (GetLastError() != ERROR_NOT_FOUND && error)
            *error = QStringLiteral("Windows Credential Manager refused (error %1).")
                         .arg(GetLastError());
        return {};
    }
    const QString key = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob),
                                          int(cred->CredentialBlobSize));
    CredFree(cred);
    return key;
#else
    if (error)
        *error = QStringLiteral("This build has no keyring to read a key from.");
    Q_UNUSED(provider);
    return {};
#endif
}

bool write(const QString &provider, const QString &key, QString *error)
{
    if (g_memory) {
        if (key.isEmpty())
            memory().remove(provider);
        else
            memory().insert(provider, key);
        return true;
    }
#if defined(PAGEDESIGNER_HAVE_QTKEYCHAIN)
    if (key.isEmpty()) {
        QKeychain::DeletePasswordJob job(kService);
        job.setAutoDelete(false);
        job.setKey(provider);
        return run(job, error);
    }
    QKeychain::WritePasswordJob job(kService);
    job.setAutoDelete(false);
    job.setKey(provider);
    job.setTextData(key);
    return run(job, error);
#elif defined(Q_OS_WIN)
    const std::wstring name = target(provider);
    if (key.isEmpty()) {
        if (!CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0) && GetLastError() != ERROR_NOT_FOUND) {
            if (error)
                *error = QStringLiteral("Windows Credential Manager refused (error %1).")
                             .arg(GetLastError());
            return false;
        }
        return true;
    }
    QByteArray blob = key.toUtf8();
    CREDENTIALW cred = {};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(name.c_str());
    cred.CredentialBlobSize = DWORD(blob.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(blob.data());
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!CredWriteW(&cred, 0)) {
        if (error)
            *error = QStringLiteral("Windows Credential Manager refused (error %1).")
                         .arg(GetLastError());
        return false;
    }
    return true;
#else
    Q_UNUSED(provider);
    Q_UNUSED(key);
    if (error)
        *error = QStringLiteral("This build has no keyring to keep a key in.");
    return false;
#endif
}

bool has(const QString &provider)
{
    return !read(provider).isEmpty();
}

void useMemoryStoreForTesting(bool on)
{
    g_memory = on;
    memory().clear();
}

} // namespace App::AiKeys

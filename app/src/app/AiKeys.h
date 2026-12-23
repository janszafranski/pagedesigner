#pragma once

#include <QString>

// The API keys Create with AI sends (JAN-994). They live in the system
// keyring and nowhere else: not in the preferences file, not in a log, not in
// a hint. The preferences file is something people attach to bug reports.
//
// Three back ends, picked at build time:
//   - QtKeychain where the build found it (Linux: the Secret Service, which is
//     GNOME Keyring or KWallet; macOS: the Keychain);
//   - the Windows Credential Manager, directly, on Windows;
//   - none. Then available() is false and the AI settings say so, and the
//     only provider that works is a local one that needs no key.
namespace App::AiKeys {

/** True when this build can keep a key in a keyring at all. */
bool available();
/** The name of the store, for the settings page: "the system keyring". */
QString storeName();

/** The key saved for @a provider, or empty. @a error says why when reading
 *  failed for a reason other than there being no key. */
QString read(const QString &provider, QString *error = nullptr);
/** Save @a key for @a provider. An empty key removes it. */
bool write(const QString &provider, const QString &key, QString *error = nullptr);
bool has(const QString &provider);

/** Tests only: keep keys in memory instead of the keyring, so a test can
 *  never read or overwrite the real one. Cleared by passing false. */
void useMemoryStoreForTesting(bool on);

} // namespace App::AiKeys

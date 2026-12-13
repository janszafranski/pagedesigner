#include "Build.h"

namespace App {
namespace Build {
namespace {

/** The marker, in one place. It appears in the window title, the About box,
 *  `--version` and the `--help` banner, and the point of it is that all four
 *  agree — so it is written once and the takeover task has one line to
 *  delete, not four to find. */
QString marker()
{
    return QStringLiteral("(rebuild)");
}

} // namespace

QString plainName()
{
    return QStringLiteral("just a... PAGEdesigner");
}

QString displayName()
{
    return plainName() + QLatin1Char(' ') + marker();
}

QString variant()
{
    return QStringLiteral("C++17 and Qt 6");
}

QString versionWithVariant()
{
    return QStringLiteral(PAGEDESIGNER_VERSION) + QLatin1Char(' ') + marker();
}

} // namespace Build
} // namespace App

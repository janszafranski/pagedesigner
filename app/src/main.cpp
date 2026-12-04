#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/Fonts.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QStyleHints>

namespace {

/** The organisation and application names build the configuration and data
 *  directories, and Jan already has both on disk:
 *
 *      ~/.config-ii/justapagecreator/PAGEdesigner.conf
 *      ~/.local/share/pagecreator/
 *
 *  Renaming either would bring the application up factory-fresh with his
 *  preferences and recent files still on disk and no longer found, so they do
 *  not change. See docs/CARRY-OVER.md §4. */
void identify()
{
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("just a... PAGEdesigner"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PAGEDESIGNER_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("pagedesigner"));
}

/** A missing or malformed specification is a build fault, not a run-time
 *  condition to degrade through: the window is built out of it, so there is no
 *  window without it. Say so plainly and stop. */
bool loadSpec(QString *error)
{
    if (!Tokens::load(error))
        return false;
    if (!UiSpec::load(error))
        return false;
    return true;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    identify();

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("just a... PAGEdesigner — desktop publishing."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("A .pagc publication to open, or a Serif "
                                                ".ppp publication to import."));
    parser.process(app);

    QString error;
    if (!loadSpec(&error)) {
        QMessageBox::critical(nullptr, QStringLiteral("just a... PAGEdesigner"),
                              QStringLiteral("This build is incomplete.\n\n%1").arg(error));
        return 2;
    }

    // The bundled typefaces, before any window exists: every family drop-down
    // and the Fonts panel are filled from QFontDatabase as they are built, and
    // a face registered after that is simply not in the list
    // (app/src/app/Fonts.h).
    App::Fonts::loadBundled();

    Tokens::followPalette();
    Icons::themeChanged();

    // Follow the desktop when it changes, rather than only at start-up.
    QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app, [&app] {
        Tokens::followPalette();
        Icons::themeChanged();
        QString qssError;
        app.setStyleSheet(Tokens::stylesheet(&qssError));
    });

    QString qssError;
    const QString qss = Tokens::stylesheet(&qssError);
    if (!qssError.isEmpty())
        qWarning("%s", qPrintable(qssError));
    app.setStyleSheet(qss);
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/brand/icon.svg")));

    auto *window = new MainWindow();
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->show();

    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty())
        window->openFile(QFileInfo(files.first()).absoluteFilePath());

    return app.exec();
}

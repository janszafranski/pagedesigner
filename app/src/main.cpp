#include "IconLoader.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/Fonts.h"
#include "app/Options.h"
#include "ui/AppDialogs.h"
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
    if (!files.isEmpty()) {
        window->openFile(QFileInfo(files.first()).absoluteFilePath());
        return app.exec();
    }

    // Nothing named on the command line, so the launch sequence runs, in this
    // order and for these reasons:
    //
    //  1. **Recovery first.** A run that did not close cleanly left work
    //     behind, and offering it before anything else is opened is the only
    //     point at which the window is still empty enough to put it in.
    //  2. **Then the last session**, when the preference asks for it.
    //  3. **Then the Startup Assistant**, unless either of those found
    //     something — a person who has just recovered three publications did
    //     not ask to be shown a New Publication form.
    const bool recovered = window->offerRecovery() > 0;
    const bool reopened =
        !recovered && App::preferences().restoreLastSession && window->restoreLastSession() > 0;
    if (!recovered && !reopened) {
        window->applyWorkspaceLayout(window->workspaceLayout());
        if (App::preferences().showStartupAssistant)
            window->showStartupAssistant();
    }
    // The launch check, quietly: it says nothing when there is no update, and
    // Help ▸ Update Available is what shows the answer afterwards.
    if (App::preferences().checkForUpdatesOnLaunch)
        AppDialogs::checkForUpdates(window, /*quiet=*/true);

    return app.exec();
}

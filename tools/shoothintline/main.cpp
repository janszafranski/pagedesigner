// shoothintline — hold a rotate drag open so the Hintline can be photographed.
//
// JAN-375's whole complaint is that a readout which is only computed cannot be
// seen, so the answer to it has to be a picture of the running window with the
// angle on the Hintline — and the readout only exists while a mouse button is
// held, which makes a screenshot taken after the drag a screenshot of nothing.
// This opens the real window on whatever platform plugin it is given, selects
// an object, picks the Rotate tool, posts a real press and a run of real moves,
// and then does *not* release: the application sits in exactly the state a held
// mouse button leaves it in. Qt cannot tell the difference, and the alternative
// was to take the pointer away from Jan with `ydotool` while he is using his
// desktop.
//
// It is a tool and not a mode of the application, for `surfacedump`'s reason:
// it links `pagedesigner-core`, so the window it drags on is this build's
// window and not a transcription of one, and the shipped binary gains nothing.
//
//     shoothintline                                  # holds the drag for 60s
//     shoothintline --png /tmp/held.png --hold 10    # and grabs itself
//
// `--png` is a widget render, which is honest about the pixels and says nothing
// about the compositor; a `grim` of the same moment is the other half, and a
// Wayland client cannot find its own window to ask for one.

#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Fonts.h"
#include "doc/Publication.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPointF>
#include <QTextStream>
#include <QTimer>

using namespace Doc;

namespace {

void post(QWidget *target, QEvent::Type kind, const QPointF &at, Qt::MouseButtons buttons)
{
    QMouseEvent event(kind, at, target->mapToGlobal(at), Qt::LeftButton, buttons,
                      Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("justapagecreator"));
    QCoreApplication::setApplicationName(QStringLiteral("PAGEdesigner"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("just a... PAGEdesigner"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Hold a rotate drag open in PAGEdesigner, for a photograph of the "
                       "Hintline."));
    parser.addHelpOption();
    const QCommandLineOption holdOption(QStringLiteral("hold"),
                                        QStringLiteral("Seconds to hold the drag before "
                                                       "exiting."),
                                        QStringLiteral("seconds"), QStringLiteral("60"));
    const QCommandLineOption pngOption(QStringLiteral("png"),
                                       QStringLiteral("Also grab the window to this file once "
                                                      "the drag is held."),
                                       QStringLiteral("path"));
    parser.addOption(holdOption);
    parser.addOption(pngOption);
    parser.process(app);

    QTextStream out(stdout);
    QTextStream err(stderr);

    QString error;
    if (!Tokens::load(&error) || !UiSpec::load(&error)) {
        err << "this build is incomplete: " << error << '\n';
        return 2;
    }
    // The same four calls the application's own main() makes, so the window
    // comes up in Jan's scheme and his fonts rather than in Fusion grey. A
    // photograph of the wrong palette would not be a photograph of his
    // PAGEdesigner.
    App::Fonts::loadBundled();
    ModernStyle::install();
    app.setStyleSheet(Tokens::stylesheet());
    DesktopTheme::install();

    auto *window = new MainWindow();
    window->resize(1440, 940);
    window->show();

    QTimer::singleShot(2500, window, [&, window] {
        CanvasView *canvas = window->canvas();
        QWidget *vp = canvas->viewport();
        canvas->zoomToFitPage();
        canvas->setViewOption(QStringLiteral("snapping"), false);

        // Something to turn. A plain rectangle, big enough to read at fit
        // zoom, in the accent wash every other shape in this window is drawn
        // in.
        PageObject o;
        o.type = ObjectType::SmartShape;
        o.shapeId = QStringLiteral("rectangle");
        o.shapeParameters = Doc::Shapes::defaults(o.shapeId);
        o.box = QRectF(160, 220, 280, 160);
        o.fill = Ink::Fill::solidRgb(QColor(QStringLiteral("#e4edfb")));
        const QString id = window->publication()->addObject(o);
        canvas->setSelection({id});
        window->setTool(QStringLiteral("rotate"));
        QApplication::processEvents();

        const QString resting = window->hintText();

        // Clear of the box, so the press is a rotate and not a shear handle or
        // a grab of the pivot crosshair.
        const QPointF from = canvas->toViewport(QPointF(560, 220));
        const QPointF to = canvas->toViewport(QPointF(360, 460));
        vp->setFocus();
        post(vp, QEvent::MouseButtonPress, from, Qt::LeftButton);
        // A few steps rather than one jump: a canvas can begin its drag on the
        // second move, and a real hand never teleports either.
        for (int step = 1; step <= 5; ++step) {
            const double t = step / 5.0;
            post(vp, QEvent::MouseMove, from + (to - from) * t, Qt::LeftButton);
        }
        vp->update();
        QApplication::processEvents();

        const QString feedback = canvas->toolFeedback();
        const QString shown = window->hintText();
        if (feedback.isEmpty()) {
            err << "the drag was performed and the canvas computed no feedback\n";
            QCoreApplication::exit(1);
            return;
        }
        if (shown != feedback) {
            err << "the canvas says \"" << feedback << "\" and the Hintline says \"" << shown
                << "\" — the readout is not reaching the line\n";
            QCoreApplication::exit(1);
            return;
        }
        const QString png = parser.value(pngOption);
        if (!png.isEmpty() && !window->grab().save(png)) {
            err << "could not write " << png << '\n';
            QCoreApplication::exit(1);
            return;
        }
        // Printed for the script that is about to photograph this: it is the
        // caption, and it is also the one line that says the hand landed.
        const QLabel *bar = window->findChild<QLabel *>(QStringLiteral("hintBar"));
        out << "HELD\t" << shown << '\t' << (bar ? bar->width() : 0) << 'x'
            << (bar ? bar->height() : 0) << "\twas: " << resting << '\n';
        out.flush();
    });

    QTimer::singleShot(parser.value(holdOption).toInt() * 1000, &app, &QCoreApplication::quit);
    return app.exec();
}

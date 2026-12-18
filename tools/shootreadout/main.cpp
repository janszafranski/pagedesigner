// shootreadout — hold a drag open so the session can photograph the readout.
//
// JAN-369 asks for the sizing readout to be *shown* working on Jan's own
// desktop rather than described, and a readout only exists while a mouse button
// is held — so a screenshot taken after the drag ends is a screenshot of
// nothing. This opens the real window on whatever platform plugin it is given,
// posts a real press and a run of real moves to the canvas, and then does *not*
// release: that leaves the application sitting in exactly the state a held
// mouse button leaves it in. Qt cannot tell the difference, and the alternative
// was to take the pointer away from Jan with `ydotool` while he is using his
// desktop.
//
// `--mode move` photographs JAN-415's half: the same two edges carrying the
// box's position while it is being moved. A move needs something already on the
// canvas to move, so that box is dragged out and *released* first, and then
// picked up by its middle with the Pointer and taken somewhere with the button
// still down. `--tool` has no say in that mode: a move is a Pointer gesture
// whatever drew the thing being moved, and the scaffolding box is always a
// rectangle because a text frame's creation ends in its editor and the press
// that should pick the frame up would go there instead.
//
// It is a tool and not a mode of the application, for `surfacedump`'s reason:
// it links `pagedesigner-core`, so the window it drags on is this build's
// window and not a transcription of one, and the shipped binary gains nothing
// it would not otherwise have.
//
//     shootreadout                       # frame drag, 220x150, holds for 60s
//     shootreadout --tool pointer        # the marquee instead
//     shootreadout --mode move           # the position readout (ignores --tool)
//     shootreadout --box 300x200 --hold 20
//
// `tools/shoot-readout.py` is what drives it on Jan's Hyprland and runs `grim`;
// this program does not know where its own window is, because a Wayland client
// cannot.

#include "Hints.h"
#include "Tokens.h"
#include "UiSpec.h"
#include "app/DesktopTheme.h"
#include "app/Fonts.h"
#include "ui/CanvasView.h"
#include "ui/MainWindow.h"
#include "ui/ModernStyle.h"

#include <QAction>
#include <QApplication>
#include <QCommandLineParser>
#include <QEvent>
#include <QMouseEvent>
#include <QPoint>
#include <QPointF>
#include <QTextStream>
#include <QTimer>

namespace {

/** Room the two labels need past the box. Past this they clamp back over it,
 *  which is right at the edge of the view and makes a poor photograph. */
constexpr int kRoomRight = 130;
constexpr int kRoomBelow = 70;

void post(QWidget *target, QEvent::Type kind, const QPointF &at, Qt::MouseButtons buttons)
{
    QMouseEvent event(kind, at, target->mapToGlobal(at), Qt::LeftButton, buttons,
                      Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

/** A few steps rather than one jump: a canvas can begin its drag on the second
 *  move, and a real hand never teleports either. */
void sweep(QWidget *target, const QPointF &from, const QPointF &to)
{
    for (int step = 1; step <= 5; ++step) {
        const double t = step / 5.0;
        post(target, QEvent::MouseMove,
             QPointF(from.x() + (to.x() - from.x()) * t, from.y() + (to.y() - from.y()) * t),
             Qt::LeftButton);
    }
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
        QStringLiteral("Hold a sizing drag open in PAGEdesigner's canvas, for a screenshot."));
    parser.addHelpOption();
    const QCommandLineOption toolOption(QStringLiteral("tool"),
                                        QStringLiteral("The tool to drag with: a creation tool "
                                                       "draws a frame, \"pointer\" marquees."),
                                        QStringLiteral("id"),
                                        QStringLiteral("frame-text"));
    const QCommandLineOption boxOption(QStringLiteral("box"),
                                       QStringLiteral("The box to drag out, WxH in viewport "
                                                      "pixels, clamped to what room there is."),
                                       QStringLiteral("WxH"), QStringLiteral("220x150"));
    const QCommandLineOption holdOption(QStringLiteral("hold"),
                                        QStringLiteral("Seconds to hold the drag before "
                                                       "exiting."),
                                        QStringLiteral("seconds"), QStringLiteral("60"));
    const QCommandLineOption modeOption(QStringLiteral("mode"),
                                        QStringLiteral("Which readout to hold open: \"sizing\" "
                                                       "drags a box out, \"move\" drags one "
                                                       "about."),
                                        QStringLiteral("sizing|move"),
                                        QStringLiteral("sizing"));
    parser.addOption(toolOption);
    parser.addOption(boxOption);
    parser.addOption(holdOption);
    parser.addOption(modeOption);
    parser.process(app);

    QTextStream out(stdout);
    QTextStream err(stderr);

    QString error;
    if (!Tokens::load(&error) || !UiSpec::load(&error) || !Hints::load(&error)) {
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

    const QString mode = parser.value(modeOption);
    if (mode != QLatin1String("sizing") && mode != QLatin1String("move")) {
        err << "--mode takes sizing or move\n";
        return 2;
    }

    const QStringList size = parser.value(boxOption).split(QLatin1Char('x'));
    const int wantW = size.size() == 2 ? size.at(0).toInt() : 0;
    const int wantH = size.size() == 2 ? size.at(1).toInt() : 0;
    if (wantW < 10 || wantH < 10) {
        err << "--box takes WxH, e.g. 220x150\n";
        return 2;
    }

    auto *window = new MainWindow();
    window->resize(1440, 940);
    window->show();
    // No startup assistant, no recovery, no session restore: this is the window
    // with an empty publication in it, which is what a person has in front of
    // them the moment before they drag out their first frame.
    if (QAction *actual = window->action(QStringLiteral("view.actual-size")))
        actual->trigger();

    // Hyprland tiles a new window into whatever slot the workspace has free and
    // ignores resize(), so the drag is sized against what the canvas actually
    // got rather than against what was asked for. On a narrow slot there is no
    // room for a label beside the box, and this says so rather than quietly
    // photographing a clamped one.
    QTimer::singleShot(2500, window, [&, window] {
        CanvasView *canvas = window->canvas();
        QWidget *vp = canvas->viewport();
        const bool moving = mode == QLatin1String("move");
        // A move is always a Pointer gesture, so `--tool` picks the tool that
        // drags the box *out* — and that one may not be a textual frame.
        // Finishing a text frame's creation opens its editor
        // (`CanvasView.cpp`, the `Drag::Create` arm), and the press that should
        // then pick the frame up goes to the editor instead of starting a move,
        // so nothing is ever moved and nothing is drawn. A rectangle is the
        // plain case: created, selected, Pointer back, no editor.
        const QString drawWith = moving ? QStringLiteral("rectangle")
                                        : parser.value(toolOption);
        canvas->setTool(drawWith);
        const int margin = 24;
        // A move takes the box half its own width down and right of where it
        // was drawn, so the room it needs is one and a half boxes rather than
        // one — and the labels still have to be clear of the edge at the end of
        // the gesture, not at the start of it.
        const double span = moving ? 1.5 : 1.0;
        // Where the drag starts. A size is a length and reads the same wherever
        // the box is, but a position is reported off the rulers' own zero, so a
        // box dragged out of the viewport's top-left corner sits *left of and
        // above* the page and the readout correctly says so with two negative
        // numbers. Correct, and a confusing thing to photograph — so the move
        // starts from the page's own corner instead and the photograph shows
        // the coordinates a person would recognise.
        const QPointF origin = moving ? canvas->toViewport(QPointF(0, 0)) : QPointF(0, 0);
        const int left = qMax(margin, int(origin.x()) + margin);
        const int top = qMax(margin, int(origin.y()) + margin);
        const int w = qMin(wantW, int((vp->width() - left - kRoomRight) / span));
        const int h = qMin(wantH, int((vp->height() - top - kRoomBelow) / span));
        if (w < 40 || h < 30) {
            err << "the canvas came up " << vp->width() << "x" << vp->height()
                << ", which has no room to drag a box and read the labels beside it\n";
            QCoreApplication::exit(1);
            return;
        }
        const QPointF from(left, top);
        const QPointF to(left + w, top + h);
        vp->setFocus();
        post(vp, QEvent::MouseButtonPress, from, Qt::LeftButton);
        sweep(vp, from, to);
        if (moving) {
            // The box the move needs something to move. Releasing a creation
            // tool's drag makes the object, selects it and hands the Pointer
            // back, which is the state a person moves something from; then it
            // is picked up by its middle and taken down and right, far enough
            // that the labels are plainly somewhere new.
            post(vp, QEvent::MouseButtonRelease, to, Qt::NoButton);
            QApplication::processEvents();
            canvas->setTool(QStringLiteral("pointer"));
            const QPointF grab((from.x() + to.x()) / 2.0, (from.y() + to.y()) / 2.0);
            const QPointF taken(grab.x() + w / 2.0, grab.y() + h / 2.0);
            post(vp, QEvent::MouseButtonPress, grab, Qt::LeftButton);
            sweep(vp, grab, taken);
        }
        vp->update();
        QApplication::processEvents();
        const CanvasView::Readout r = canvas->sizingReadout();
        const bool want = moving
            ? r.kind == CanvasView::Readout::Kind::Position
            : r.kind == CanvasView::Readout::Kind::Size;
        if (r.painted != 1 || !want) {
            err << "the " << mode << " drag was performed and the canvas drew no "
                << (moving ? "position" : "size") << " readout\n";
            QCoreApplication::exit(1);
            return;
        }
        // Printed for the script that is about to photograph this: it is the
        // caption, and it is also the one line that says the hand landed.
        out << "HELD\t" << mode << '\t' << parser.value(toolOption) << '\t' << r.along
            << " along the bottom\t" << r.beside << " down the right\t" << vp->width() << "x"
            << vp->height() << '\n';
        out.flush();
    });

    QTimer::singleShot(parser.value(holdOption).toInt() * 1000, &app, &QCoreApplication::quit);
    return app.exec();
}

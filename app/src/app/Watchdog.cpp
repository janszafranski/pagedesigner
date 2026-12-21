#include "Watchdog.h"

#include <QByteArray>
#include <QString>
#include <QtGlobal>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

namespace App {
namespace Watchdog {

namespace {

// Seventy times the slowest real measurement and a fortieth of the hang it is
// for. `--screenshot window:` of an empty window takes 1.9s on this machine and
// 4.2s with Jan's valposter.ppp imported into it; the hang that opened JAN-479
// was still going at 755s when it was killed. A deadline has to be far enough
// above the first that a loaded machine cannot reach it — the box this is built
// on swaps, and a 2.7s test case has been measured at 312s there (CLAUDE.md) —
// and far enough below the second to be worth having. 300 is two and a half
// orders of magnitude clear of a real screenshot and still inside the patience
// of the agent runs and installers that call this.
constexpr double kDefaultSeconds = 300.0;

} // namespace

double deadlineSeconds()
{
    const QByteArray set = qgetenv(kVariable);
    if (set.isEmpty())
        return kDefaultSeconds;

    bool ok = false;
    const double seconds = QString::fromLocal8Bit(set).toDouble(&ok);
    if (!ok || seconds < 0) {
        std::fprintf(stderr,
                     "%s is not a number of seconds: \"%s\". Using %g.\n",
                     kVariable, set.constData(), kDefaultSeconds);
        return kDefaultSeconds;
    }
    return seconds;
}

double arm(const char *what)
{
    const double seconds = deadlineSeconds();
    if (seconds <= 0)
        return 0;

    // Detached and then forgotten. There is nothing to join: either the run
    // finishes and `exit` takes this thread with it, or the deadline passes and
    // this thread is the one doing the exiting.
    std::thread([seconds, mode = std::string(what ? what : "this run")] {
        std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
        // Said in full, because the whole fault is that a caller got nothing:
        // what was being done, how long it was given, that nothing was written,
        // where to look first, and how to change the number.
        std::fprintf(stderr,
                     "pagedesigner: %s did not finish within %g seconds and has been "
                     "stopped. Nothing was written.\n"
                     "  A one-shot run that sits still is most often a modal dialog on a "
                     "platform that cannot answer one — there is no button to press where "
                     "there is no display, so the dialog's event loop never returns "
                     "(JAN-474, JAN-479; app/src/app/Watchdog.h).\n"
                     "  %s=<seconds> changes the deadline; 0 removes it.\n",
                     mode.c_str(), seconds, kVariable);
        std::fflush(stderr);
        // `_Exit`, so nothing runs on the way out: a process that has failed to
        // reach its own deadline is not a process whose static destructors and
        // Qt teardown can be relied upon to return either. The cost is that a
        // run killed in the middle of writing its PNG leaves a short one, which
        // is a trade the default deadline makes almost unreachable and which a
        // caller reads correctly anyway — the exit status is non-zero.
        std::_Exit(kTimedOut);
    }).detach();

    return seconds;
}

} // namespace Watchdog
} // namespace App

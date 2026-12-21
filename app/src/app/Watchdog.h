#pragma once

// The deadline on a run that promised to finish.
//
// `--screenshot` is a *one-shot* mode: it opens a window, photographs it, and
// returns. Everything else this binary does from the command line either
// answers in a few lines (`--version`, `--paths`, `--write-icon`) or is a
// person sitting in front of a window, where "it has not finished" is visible
// and `Ctrl+C` is to hand. A one-shot has neither: its caller is a script, an
// installer or an agent run, and what a caller sees when it does not finish is
// nothing at all.
//
// That is not hypothetical. Measured 11 December 2026 (JAN-474, JAN-479):
//
//     pid 2873167  pagedesigner --screenshot window:/var/tmp/x.png valposter.ppp
//       ELAPSED 12:35   TIME 00:00:01   STAT S<   WCHAN x64_sys_ppoll.cold
//
// Twelve minutes of wall clock against one second of CPU, parked in `ppoll`,
// zero jiffies of movement over a six-second sample. No PNG, not one character
// of output. It was killed, not finished — and because it was launched under
// the machine-wide build guard it held that lock the whole time, so every
// build on the box queued behind a one-line error message nobody could read.
//
// **The cause of that one was a modal dialog, and it is fixed at the source**:
// `openFile` reported a failed import through `QMessageBox::warning`, which
// runs its own event loop until a button is pressed, and offscreen there is no
// button. `AppDialogs::problem` now writes to stderr where there is nobody to
// press it. The import is not a suspect and never was: `Doc::PppImport::read`
// bounds its reader at ten seconds to start and sixty to finish, so it cannot
// sit still for twelve minutes.
//
// This is here for the *next* one. `problem()` fixed one call site out of some
// seventy blocking `exec()` calls in `app/src/ui/`, and the one that hangs is
// by definition the one nobody thought was reachable from a screenshot. A
// deadline does not need to know which: whatever a one-shot is waiting for, a
// caller is better served by a non-zero exit and a sentence than by silence
// that outlasts its patience.
//
// Deliberately not a QTimer. A timer fires from an event loop, which covers a
// modal dialog — a nested loop is still a loop — and covers nothing else: a
// deadlock, a blocking read, a Qt platform plugin stuck in its own connect.
// A thread that sleeps and then leaves is answerable to none of them. It ends
// the process with `std::_Exit`, so there are no static destructors and no Qt
// teardown between the deadline and the exit; a hung process cannot be trusted
// to unwind, and the point of the deadline is that this path always completes.
namespace App {
namespace Watchdog {

/** What a run that passed its deadline exits with. 124 is what GNU `timeout`
 *  uses, which makes it legible to the scripts that would otherwise have
 *  wrapped this binary in one. */
inline constexpr int kTimedOut = 124;

/** The environment variable that sets the deadline, in seconds. Accepts a
 *  decimal, and `0` removes the deadline altogether — for a run under a
 *  debugger, where sitting still is the point.
 *
 *  Named after the option because `--screenshot` is the only mode that arms
 *  one today. A second one-shot mode wants a second name rather than a
 *  surprising reading of this one. */
inline constexpr char kVariable[] = "PAGEDESIGNER_SCREENSHOT_TIMEOUT";

/** Seconds a one-shot run gets, from @ref kVariable or the built-in default.
 *  A value that is not a number is reported on stderr and ignored, because a
 *  typo that silently removed the deadline would be the fault this unit is
 *  for, arriving by a quieter road. */
double deadlineSeconds();

/** Start the clock. @a what names the mode in the message, e.g. `--screenshot`.
 *
 *  Returns the deadline it armed, or 0 when the deadline is switched off. Call
 *  it once, as early as possible: a `QApplication` constructor is itself
 *  something that can fail to return, so this is armed from `main()` before
 *  one exists and therefore says its piece with `fprintf` rather than
 *  `QTextStream`. */
double arm(const char *what);

} // namespace Watchdog
} // namespace App

#pragma once

#include <QtCore/qglobal.h>

QT_BEGIN_NAMESPACE
struct QMetaObject; // struct, as Qt declares it: MSVC mangles the two differently
class QObject;
QT_END_NAMESPACE

/** The registration units `tst_window` is built out of.
 *
 *  One `QObject` per row, each attaching itself here at static init, grouped
 *  into a file per area of the window. There is no central list of cases.
 *
 *  That is what JAN-714 is for. Every row card used to append its case to a
 *  single `private Q_SLOTS:` list in a 14,000-line `app/tests/tst_window.cpp`,
 *  which made a file holding no logic the collection's merge choke point: PR
 *  #70 sat unmergeable for two days on that file alone, PR #75 went from clean
 *  to conflicting the moment an unrelated PR landed, and JAN-628's patch failed
 *  to apply on it outright with the pre-image blob already gone. Both of the
 *  measured conflicts were two cards inserting a declaration *at the same
 *  anchor* in that one list, so the unit that had to stop being shared is the
 *  list -- which is why a row is a class and not merely a file.
 *
 *  A file per area and a class per row, rather than a file per row: a
 *  translation unit costs memory, and this box is memory-bound (CLAUDE.md --
 *  one `cc1plus` here was measured at 998 MB), while a class costs nothing.
 *
 *  Use `PAGEDESIGNER_WINDOW_ROW_GROUP` (`WindowTest.h`) rather than naming any
 *  of this directly.
 */
namespace WindowSuite {

using Factory = QObject *(*)();

/** A row group's registration. Construct one at namespace scope; the
 *  constructor is the registration.
 *
 *  @a cases is how many test cases the class declares, written down in the
 *  file that declares them. `run` counts what `moc` actually built and refuses
 *  to run anything if the two disagree, so a case lost to a merge is a failure
 *  that names itself rather than a suite that quietly runs one fewer -- which
 *  is the half of this nobody could hand-resolve for, because picking wrong in
 *  that list dropped somebody's case and nothing said so.
 *
 *  The count is the only bookkeeping a new case costs, and it is a few lines
 *  from the case, in the same file: bumping it is part of writing the case
 *  rather than a trip to a list everyone else is editing too.
 */
struct Group
{
    Group(const char *name, int order, int cases, const QMetaObject *meta, Factory factory);
};

/** Every registered row group, in `order`, under one `QApplication`.
 *
 *  Returns the number of failures, summed, which is what `main` returns and
 *  therefore what `ctest` reads.
 *
 *  Bare names are QTestLib selectors and run only those cases. `-skip <case>`,
 *  repeatable, is this suite's own and runs everything *but* that case -- for a
 *  caller which cannot answer one of them and should not have to name the other
 *  198 to say so (JAN-915). Every other `-option` is handed to `QTest::qExec`
 *  untouched. A name no row group has is an error either way, selector or skip.
 */
int run(int argc, char *argv[]);

} // namespace WindowSuite

#include "WindowSuite.h"

#include <QByteArrayList>
#include <QMetaMethod>
#include <QMetaObject>
#include <QObject>
#include <QTest>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {

struct Registered
{
    const char *name;
    int order;
    int declared;
    const QMetaObject *meta;
    WindowSuite::Factory factory;
};

/** Constructed on first use: a row group registers at static init, and a
 *  namespace-scope container is not guaranteed to exist yet when it does. */
std::vector<Registered> &registry()
{
    static std::vector<Registered> groups;
    return groups;
}

/** QTestLib's own rule for what counts as a test case, so that the number
 *  checked below is the number `qExec` will run rather than an approximation
 *  of it: a private, void, parameterless slot that is neither one of the four
 *  fixtures nor a `_data` provider (qtestcase.cpp, `isValidSlot`).
 *
 *  `initTestCase` and `init` come from `WindowTest` rather than from the row
 *  group, and are excluded by name here exactly as they are there. */
bool isCase(const QMetaMethod &m)
{
    if (m.methodType() != QMetaMethod::Slot || m.access() != QMetaMethod::Private)
        return false;
    if (m.parameterCount() != 0 || m.returnType() != QMetaType::Void)
        return false;
    const QByteArray name = m.name();
    return !(name.isEmpty() || name.endsWith("_data") || name == "initTestCase"
             || name == "cleanupTestCase" || name == "init" || name == "cleanup");
}

/** The options QTestLib takes a separate value for (`./tst_window -help`
 *  lists them), so that the `results.txt` of `-o results.txt` is not read as a
 *  request to run a test case by that name. */
bool takesAValue(const QByteArray &arg)
{
    static const char *const withValue[] = {
        "-o",         "-eventdelay",   "-keydelay",     "-mousedelay", "-maxwarnings",
        "-repeat",    "-perfcounter",  "-minimumvalue", "-minimumtotal",
        "-iterations", "-median"};
    for (const char *option : withValue) {
        if (arg == option)
            return true;
    }
    return false;
}

QByteArrayList caseNames(const QMetaObject *meta)
{
    QByteArrayList names;
    for (int i = 0; i < meta->methodCount(); ++i) {
        const QMetaMethod m = meta->method(i);
        if (isCase(m))
            names.append(m.name());
    }
    return names;
}

} // namespace

namespace WindowSuite {

Group::Group(const char *name, int order, int cases, const QMetaObject *meta, Factory factory)
{
    registry().push_back({name, order, cases, meta, factory});
}

int run(int argc, char *argv[])
{
    std::vector<Registered> groups = registry();
    // Static initialisation order across translation units is unspecified, so
    // the order the suite runs in is said rather than inherited from it.
    std::sort(groups.begin(), groups.end(), [](const Registered &a, const Registered &b) {
        return a.order != b.order ? a.order < b.order : qstrcmp(a.name, b.name) < 0;
    });

    // The census, before anything is run: what each row group says it holds
    // against what moc built for it. A mismatch is not a warning -- the suite
    // does not know what it is supposed to hold, so it runs nothing and says
    // which group and by how much.
    int total = 0;
    bool honest = true;
    for (const Registered &g : groups) {
        const int found = int(caseNames(g.meta).size());
        total += found;
        if (found == g.declared)
            continue;
        std::fprintf(stderr,
                     "tst_window: row group \"%s\" says it has %d cases and has %d.\n"
                     "  A case was added or removed without the count beside it being "
                     "changed.\n"
                     "  See PAGEDESIGNER_WINDOW_ROW_GROUP in app/tests/window/WindowTest.h.\n",
                     g.name, g.declared, found);
        honest = false;
    }
    if (!honest) {
        std::fprintf(stderr, "tst_window: nothing run.\n");
        return 1;
    }

    // `-functions` is QTestLib's own listing of the cases, and its handler
    // exits(0) as soon as it has printed -- so with a test object per row only
    // the first group would ever be heard from, and the suite would understate
    // itself by 188 cases. It is answered here instead, in the order the groups
    // run in.
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "-functions") != 0)
            continue;
        for (const Registered &g : groups) {
            for (const QByteArray &name : caseNames(g.meta))
                std::printf("%s()\n", name.constData());
        }
        return 0;
    }

    // What was asked for, told apart from the options it was asked with. A
    // test-case name that no row group has is the error this suite exists to
    // make loud -- it is said once, here, rather than by each of the 111 groups
    // in turn.
    QByteArrayList options;
    QByteArrayList selectors;
    for (int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if (arg.startsWith('-')) {
            options.append(arg);
            if (takesAValue(arg) && i + 1 < argc)
                options.append(QByteArray(argv[++i]));
            continue;
        }
        selectors.append(arg);
    }

    QByteArrayList known;
    for (const Registered &g : groups)
        known.append(caseNames(g.meta));
    bool found = true;
    for (const QByteArray &selector : selectors) {
        if (known.contains(selector.split(':').first()))
            continue;
        std::fprintf(stderr, "tst_window: no row group has a case called \"%s\".\n",
                     selector.split(':').first().constData());
        found = false;
    }
    if (!found) {
        std::fprintf(stderr, "tst_window: %s -functions lists all %d of them.\n",
                     argv[0], int(known.size()));
        return 1;
    }

    int failures = 0;
    int ran = 0;
    for (const Registered &g : groups) {
        const QByteArrayList names = caseNames(g.meta);
        QByteArrayList args;
        args.append(QByteArray(argv[0]));
        args.append(options);
        bool mine = selectors.isEmpty();
        for (const QByteArray &selector : selectors) {
            if (!names.contains(selector.split(':').first()))
                continue;
            args.append(selector);
            mine = true;
        }
        if (!mine)
            continue;
        std::vector<char *> argvForGroup;
        for (QByteArray &a : args)
            argvForGroup.push_back(a.data());
        QObject *object = g.factory();
        failures += QTest::qExec(object, int(argvForGroup.size()), argvForGroup.data());
        delete object;
        ++ran;
    }

    std::printf("tst_window: %d cases in %d row groups; %d groups run, %d failures\n",
                total, int(groups.size()), ran, failures);
    return failures;
}

} // namespace WindowSuite

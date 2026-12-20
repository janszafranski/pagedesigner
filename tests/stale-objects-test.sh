#!/usr/bin/env bash
# stale-objects-test.sh — an object file with no recorded header dependencies
# is a header change this build tree will never see again.
#
#   ctest -R no-stale-objects
#
# Ninja records, per object, the headers the compiler reported through the
# depfile, and rebuilds that object when one of them moves. A record of
# `#deps 0 … (VALID)` says the object depends on nothing but its own `.cpp` —
# so every header it includes can change underneath it for weeks and ninja will
# report the tree up to date. There is no such translation unit in this project:
# every `.cpp` includes Qt.
#
# This is not a tidiness check. The object that is left behind is still linked,
# and if a struct in a header gained a member since it was compiled, the program
# then holds **two layouts of the same type** — the compiler cannot diagnose it
# because the two never meet in one translation unit, and the linker keeps one
# instantiation of each inline template and silently discards the other. On
# JAN-878 eight objects under `app/src/doc/` were compiled on 5 December, before
# `df8180d` added `verticalAlign` to `Doc::TextStyle`, and their
# `QList<Doc::PageObject>` won the link: `sizeof(Doc::PageObject)` was 3256
# bytes to most of the program and 3248 to the code that appended to the list,
# so the second object on a page landed eight bytes short of where every reader
# looked for it. `tst_model`, `tst_publish` and `tst_window` all crashed in the
# document destructor, which reads exactly like a use-after-free in the reorder
# path. The reorder path was correct.
#
# It survives a `git stash` and a rebuild, because what is stale is in `build/`
# and not in git — which is what made it look like a fault on `main`.
#
# Run as:  bash tests/stale-objects-test.sh <build directory>
set -euo pipefail

BUILD="${1:?usage: stale-objects-test.sh <build directory>}"

note() { printf 'no-stale-objects: %s\n' "$*"; }
fail() { printf 'no-stale-objects: %s\n' "$*" >&2; exit 1; }

# Only Ninja keeps a dependency log of its own; under any other generator the
# depfiles are the make rules themselves and there is nothing here to read.
if [ ! -f "$BUILD/.ninja_deps" ]; then
    note "no $BUILD/.ninja_deps — not a Ninja build tree, or nothing compiled yet; nothing to check"
    exit 0
fi
if ! command -v ninja >/dev/null 2>&1; then
    note "ninja is not on PATH, so the dependency log cannot be read; nothing to check"
    exit 0
fi

# `-t deps` reads the log and compiles nothing.
deps=$(ninja -C "$BUILD" -t deps)

# "target: #deps 0, deps mtime … (VALID)" — the record that says "no headers".
# A (STALE) record is fine: ninja will rebuild that object on the next build,
# which is the mechanism working rather than failing.
orphans=$(printf '%s\n' "$deps" \
    | sed -n 's/^\([^ ]*\.o\): #deps 0, .*(VALID)$/\1/p' \
    | sort)

if [ -z "$orphans" ]; then
    total=$(printf '%s\n' "$deps" | grep -c ': #deps ' || true)
    note "$total objects, every one with recorded header dependencies"
    exit 0
fi

count=$(printf '%s\n' "$orphans" | wc -l | tr -d ' ')
{
    printf 'no-stale-objects: %s object(s) in %s have no recorded header dependencies:\n' \
        "$count" "$BUILD"
    printf '  %s\n' $orphans
    cat <<EOF

Each of those was compiled against whatever the headers said at the time and
will not be rebuilt when they change, so it can disagree with the rest of the
program about the layout of a shared type (JAN-878). Delete them and build
again, which is what makes ninja record the dependencies properly:

  (cd $BUILD && rm -f $(printf '%s ' $orphans))
  bash "\$SKILLDIR/guarded-build.sh" $BUILD

If this fires on a tree you have just configured from scratch, that is a real
finding about the build and not about this test.
EOF
} >&2
exit 1

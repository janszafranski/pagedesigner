#!/usr/bin/env bash
# install-test.sh — the installer, driven end to end into a throwaway tree.
#
# The thing being tested is not "does it copy files" but **where**: an installer
# that trusts `$HOME` installs an application that comes up factory-fresh on a
# session like Jan's, and reports success while doing it (JAN-78). So every
# assertion here is about the destination.
#
#   ctest -R install
#
# Run as:  bash tests/install-test.sh <repository root> <binary dir>
set -euo pipefail

SRC="${1:?usage: install-test.sh <repository root> <binary dir>}"
BUILD="${2:?usage: install-test.sh <repository root> <binary dir>}"

fail() { printf 'install-test: %s\n' "$*" >&2; exit 1; }
ok()   { printf '  ok  %s\n' "$*"; }

[ -x "$BUILD/app/pagedesigner" ] || fail "$BUILD/app/pagedesigner is not built"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/pagedesigner-install-test.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

# The session overrides the collection's resolver reads. This is the same lever
# the installer's own --check uses to build its reference tree, and it is what
# makes this test a test of the resolver rather than of this shell.
export XDG_SESSION_PATHS_HOME="$WORK"
export XDG_SESSION_PATHS_XDG_CONFIG_HOME="$WORK/config"
export XDG_SESSION_PATHS_XDG_DATA_HOME="$WORK/share"
export XDG_SESSION_PATHS_BIN_DIR="$WORK/bin"

# And the build tree is the one ctest gave us, not `<source>/build`. Without
# this the whole test only passes from a single build directory, which is a test
# that gets ignored — two branches of this repository being built at once is the
# ordinary case (JAN-298).
export PAGEDESIGNER_BUILD_DIR="$BUILD"

# ---------------------------------------------------------------------- --help
printf '%s\n' "$(bash "$SRC/install.sh" --help)" | grep -q -- '--where' \
    || fail "--help does not mention --where"
ok "--help"

# --------------------------------------------------------------------- --where
WHERE="$(bash "$SRC/install.sh" --where)"
for what in command payload menu 'file types' icons fonts resolver; do
    printf '%s\n' "$WHERE" | grep -q "$what" || fail "--where does not name the $what"
done
# Every destination it names is inside the sandbox. A single one outside it is
# the JAN-78 bug — an install that is complete, correct, verifiable and in a
# directory the session never reads. The resolver's own path is not a
# destination and is checked separately below.
for what in command payload menu icons fonts; do
    path="$(printf '%s\n' "$WHERE" | sed -n "s|^  $what  *||p" | head -1)"
    [ -n "$path" ] || fail "--where does not say where the $what goes"
    case "$path" in
        "$WORK"/*) ;;
        *) fail "--where puts the $what at $path, outside the session it was given" ;;
    esac
done
printf '%s\n' "$WHERE" | grep -q 'source: the' || fail "--where does not say which resolver it used"
ok "--where resolves into the session it was given"

# ------------------------------------------------------- where the binary is from
# The three ways of naming the build tree, checked against --where because it is
# the one that costs nothing: the environment (set above), the flag, and the
# `<source>/build` default when neither is given.
printf '%s\n' "$WHERE" | grep -q "^  binary  *$BUILD/app/pagedesigner$" \
    || fail "--where does not take the build tree from PAGEDESIGNER_BUILD_DIR"
# Into a variable and not down a pipe: `grep -q` stops reading at the first
# match, --where still has lines to print, and with `pipefail` that SIGPIPE is
# a test that fails about one time in three for no reason at all.
printf '%s\n' "$(bash "$SRC/install.sh" --build-dir /nonexistent-build --where)" \
    | grep -q '^  binary  */nonexistent-build/app/pagedesigner$' \
    || fail "--build-dir does not override PAGEDESIGNER_BUILD_DIR"
printf '%s\n' "$(env -u PAGEDESIGNER_BUILD_DIR bash "$SRC/install.sh" --where)" \
    | grep -q "^  binary  *$SRC/build/app/pagedesigner$" \
    || fail "with neither given, the build tree is not <source>/build"
ok "the build tree is handed in, and defaults to <source>/build"

# Which resolver answered, reported and not asserted on. Whether the vendored
# copy still matches the collection's is a real question, but it is a question
# about *another checkout on this machine* and not about this installer: the
# collection is a live working tree that gets reset and branch-switched under
# us, so a `cmp` here failed `install-destinations` in under a second for
# something the installer had no part in (JAN-423). It has its own test now —
# `resolver-not-forked` — which fails under a name that says what moved.
RESOLVER="$(printf '%s\n' "$WHERE" | sed -n 's|^  resolver *||p')"
case "$RESOLVER" in
    "$SRC/tools/vendor/"*)
        printf '  --  the collection is not on this machine; the vendored resolver was used\n' ;;
    *) printf '  --  the collection'\''s resolver answered: %s\n' "$RESOLVER" ;;
esac

# -------------------------------------------------------------------- install
# Without the collection's licensed typefaces: 817 faces is a minute of
# sha256sum and it is the collection's function being tested, not this one.
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" >"$WORK/install.log" 2>&1 \
    || { cat "$WORK/install.log" >&2; fail "install failed"; }

[ -x "$WORK/bin/pagedesigner" ] || fail "the command is not at bin/pagedesigner"
[ -f "$WORK/share/applications/pagedesigner.desktop" ] || fail "no menu entry"
[ -f "$WORK/share/mime/packages/pagedesigner.xml" ] || fail "no file type"
[ -f "$WORK/share/icons/hicolor/scalable/apps/pagedesigner.svg" ] || fail "no scalable icon"
for size in 32 48 64 128 256; do
    [ -s "$WORK/share/icons/hicolor/${size}x${size}/apps/pagedesigner.png" ] \
        || fail "no ${size}px icon"
done
[ -f "$WORK/share/pagedesigner/ppp-read.py" ] || fail "the .ppp reader was not installed"
# Serif's install-tree pictures, which a `.ppp` can only name. They are in the
# repository (docs/THIRD-PARTY.md §2.2), so this is an unconditional assertion
# and every machine has to pass it the same way. Not a file count but the thing
# the lookup actually needs: the tree arrives beside the helper, which is where
# `theme_asset_roots()` looks first, and it arrives **nested** — the layout
# under the root is one directory per installed product, so a flattened copy
# would install files that resolve nothing.
[ -n "$(find "$WORK/share/pagedesigner/theme-assets" -mindepth 1 -maxdepth 1 \
             -type d -print -quit 2>/dev/null)" ] \
    || fail "Serif's install trees were not installed beside the .ppp reader"
[ -s "$WORK/share/pagedesigner/theme-assets/webplus-x8/Images/MR10005.smf" ] \
    || fail "the theme-assets tree is installed but MR10005.smf is not in it"
ok "Serif's install-tree pictures were installed beside the .ppp reader"
[ -f "$WORK/share/pagedesigner/VERSION" ] || fail "no VERSION beside the payload"
[ -f "$WORK/share/pagedesigner/bundled-fonts.txt" ] || fail "the font licence notice is missing"
faces="$(find "$WORK/share/fonts/just-a-pagedesigner" -name '*.ttf' | wc -l)"
[ "$faces" -ge 60 ] || fail "only $faces bundled typefaces were installed"
ok "install placed the command, the menu entry, the file types, $faces faces and 6 icons"

# The menu entry runs the command that was installed, by absolute path: a
# desktop launcher often has a shorter PATH than a shell.
grep -q "^Exec=$WORK/bin/pagedesigner" "$WORK/share/applications/pagedesigner.desktop" \
    || fail "the menu entry does not run the installed command by absolute path"
ok "the menu entry names the installed command"

# --- the desktop action ---------------------------------------------------
# The right-click entry on the launcher. Its `Name` is the action's own, and the
# installer used to overwrite it with the application's label — so the menu
# offered a second copy of the application's name instead of "New Publication"
# (JAN-320). Its `Exec`, unlike its `Name`, *does* have to be rewritten: it
# runs the same command, and by absolute path for the same reason as above.
#
# Read out of the action's group rather than off a line number, so that this
# says what it means if another action is added.
action_field() { # action_field <entry> <key>
    sed -n "/^\[Desktop Action NewPublication\]/,/^\[/{s/^$2=//p;}" "$1"
}
assert_action_intact() { # assert_action_intact <what was installed>
    local entry="$WORK/share/applications/pagedesigner.desktop" name runs
    name="$(action_field "$entry" Name)"
    runs="$(action_field "$entry" Exec)"
    [ "$name" = 'New Publication' ] \
        || fail "$1 labelled the desktop action \"$name\", not \"New Publication\""
    [ "$runs" = "$WORK/bin/pagedesigner" ] \
        || fail "$1 left the desktop action running \"$runs\", not the installed command"
}
assert_action_intact "the default install"
ok "the desktop action still offers \"New Publication\", running the installed command"

# --- the name collision --------------------------------------------------
# The entry is the plain name — no "rebuild" suffix or any other (JAN-1114).
grep -q '^Name=just a\.\.\. PAGEdesigner$' \
    "$WORK/share/applications/pagedesigner.desktop" \
    || fail "the default install is not labelled with the plain name"
grep -qi 'rebuild' "$WORK/share/applications/pagedesigner.desktop" \
    && fail "the default install's menu entry still says \"rebuild\""

# A Python entry under the same name, still showing. Two entries with one name
# is worse than no entry at all, so the install says so — but a plain install
# never touches another repository's file.
PY="$WORK/share/applications/pagecreator.desktop"
cat > "$PY" <<'ENTRY'
[Desktop Entry]
Type=Application
Name=just a... PAGEdesigner
Exec=pagecreator %f
ENTRY
cp "$PY" "$WORK/pagecreator.orig"
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" \
    >"$WORK/install-beside.log" 2>&1 || { cat "$WORK/install-beside.log" >&2; fail "the default install failed beside the Python entry"; }
cmp -s "$PY" "$WORK/pagecreator.orig" || fail "the default install changed the Python entry"
grep -q 'showing under the same name' "$WORK/install-beside.log" \
    || { cat "$WORK/install-beside.log" >&2; fail "the default install did not warn about the second entry"; }
ok "a default install leaves the Python entry alone, and warns that it is showing"

if PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --check \
        >"$WORK/check-collide.log" 2>&1; then
    fail "--check passed with two menu entries of the same name"
fi
grep -q 'two entries called' "$WORK/check-collide.log" \
    || { cat "$WORK/check-collide.log" >&2; fail "--check did not name the collision"; }
ok "--check notices two menu entries with one name"

# --replace *hides* the Python entry rather than deleting it: it is another
# repository's file.
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --replace \
    >"$WORK/replace.log" 2>&1 || { cat "$WORK/replace.log" >&2; fail "--replace failed"; }
grep -q '^Name=just a\.\.\. PAGEdesigner$' \
    "$WORK/share/applications/pagedesigner.desktop" \
    || fail "--replace did not write the plain name"
# The label is what used to leak into the action, so the action is checked in
# this mode too (JAN-320).
assert_action_intact "--replace"
grep -q '^NoDisplay=true$' "$PY" || fail "--replace did not hide the Python entry"
grep -q '^Exec=pagecreator' "$PY" || fail "--replace damaged the Python entry instead of hiding it"
ok "--replace hides the Python entry rather than deleting it"

# A plain install afterwards must not un-hide it — that is Jan's machine today.
cp "$PY" "$WORK/pagecreator.hidden"
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" >/dev/null 2>&1 \
    || fail "the default install failed beside a hidden Python entry"
cmp -s "$PY" "$WORK/pagecreator.hidden" || fail "the default install changed the hidden Python entry"
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --check \
    >"$WORK/check-hidden.log" 2>&1 || { cat "$WORK/check-hidden.log" >&2; fail "--check objected beside a hidden Python entry"; }
ok "a default install keeps the Python entry hidden, and --check is clean"

# --restore puts it back.
bash "$SRC/install.sh" --restore >"$WORK/restore.log" 2>&1 || fail "--restore failed"
grep -q '^NoDisplay=true$' "$PY" && fail "--restore left the Python entry hidden"
ok "--restore shows the Python entry again"
rm -f "$PY"
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" >/dev/null 2>&1

# And the installed binary agrees about where its settings go — the question
# every other check would pass without.
settings="$(QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME="$WORK/config" \
            XDG_DATA_HOME="$WORK/share" "$WORK/bin/pagedesigner" --paths \
            | sed -n 's/^settings\t//p')"
case "$settings" in
    "$WORK/config"/*) ok "the installed binary keeps its settings under the session's config root" ;;
    *) fail "the installed binary would keep settings in $settings" ;;
esac

# --------------------------------------------------------------------- --check
PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --check \
    >"$WORK/check.log" 2>&1 || { cat "$WORK/check.log" >&2; fail "--check failed on a fresh install"; }
ok "--check passes on a fresh install"

# And it notices when it should. A changed file is the whole point of comparing
# against a reference tree rather than against a list somebody maintains.
printf 'tampered\n' >> "$WORK/share/pagedesigner/VERSION"
if PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --check \
        >"$WORK/check2.log" 2>&1; then
    fail "--check passed with a tampered payload"
fi
grep -q 'VERSION is not the version in this checkout' "$WORK/check2.log" \
    || { cat "$WORK/check2.log" >&2; fail "--check did not name the tampered file"; }
ok "--check notices a changed file and names it"

# ------------------------------------------------- --check in both modes (JAN-314)
#
# A --check that built its reference in the wrong mode reported a problem
# against every `--replace` install — the mode Jan installs in — and suggested
# a fix that undid it. Both modes write the same entry since JAN-1114, and
# --check reads the mode off the Python entry this script hid; so: clean in the
# mode Jan installs in, and still loud about a genuinely stale entry in both,
# with the fix in the mode that is installed.
install_as() { # install_as [--replace]
    PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" "$@" \
        >"$WORK/install-mode.log" 2>&1 \
        || { cat "$WORK/install-mode.log" >&2; fail "install ${*:-(default)} failed"; }
}
check_as() { # check_as <log name> [--replace]
    local log="$1"; shift
    PAGEDESIGNER_COLLECTION="$WORK/no-collection" bash "$SRC/install.sh" --check "$@" \
        >"$WORK/$log" 2>&1
}
ENTRY="$WORK/share/applications/pagedesigner.desktop"

cat > "$PY" <<'ENTRY'
[Desktop Entry]
Type=Application
Name=just a... PAGEdesigner
Exec=pagecreator %f
ENTRY
# The --replace install: the one that reported a problem every time. Asked
# without the flag, --check has to work out for itself which mode is installed;
# asked with it, it has to agree.
install_as --replace
check_as check-replace.log \
    || { cat "$WORK/check-replace.log" >&2; fail "--check reported a problem against a clean --replace install"; }
check_as check-replace-spelt.log --replace \
    || { cat "$WORK/check-replace-spelt.log" >&2; fail "--check --replace reported a problem against a clean --replace install"; }
ok "--check passes on a --replace install, with and without the flag"

# And it is still loud about an entry that really is stale. Not the Name line:
# any difference at all in the file has to be caught.
printf 'X-Stale=yes\n' >> "$ENTRY"
if check_as stale-replace.log; then
    fail "--check passed with a stale menu entry on a --replace install"
fi
grep -q 'pagedesigner.desktop is not the version in this checkout' "$WORK/stale-replace.log" \
    || { cat "$WORK/stale-replace.log" >&2; fail "--check did not name the stale entry on a --replace install"; }
# The fix it offers is the mode that is installed: plain `install.sh` would not
# hide the Python entry again if it had come back.
grep -qxF "Fix it with:  bash $SRC/install.sh --replace" "$WORK/stale-replace.log" \
    || { cat "$WORK/stale-replace.log" >&2; fail "--check offered the wrong mode on a --replace install"; }
ok "--check catches a stale entry on a --replace install and says how to fix it"

# A `Name` other than the one this script writes is itself a stale entry, and
# has to be reported as one.
#
# Reinstalled first, so that the `Name` is the *only* thing wrong with the file.
# Appending a stale line and rewriting the Name together would fail for either
# reason and prove neither.
install_as --replace
sed -i '/^\[Desktop Entry\]/,/^\[/ s/^Name=.*/Name=something else entirely/' "$ENTRY"
if check_as stale-name.log; then
    fail "--check passed with a Name it never writes"
fi
ok "--check catches an entry labelled with neither name"

# The same entry, stale the same way as above, on a default install with no
# Python entry — where the fix carries no flag.
rm -f "$PY"
install_as
printf 'X-Stale=yes\n' >> "$ENTRY"
if check_as stale-default.log; then
    fail "--check passed with a stale menu entry on a default install"
fi
grep -q 'pagedesigner.desktop is not the version in this checkout' "$WORK/stale-default.log" \
    || { cat "$WORK/stale-default.log" >&2; fail "--check did not name the stale entry on a default install"; }
grep -qxF "Fix it with:  bash $SRC/install.sh" "$WORK/stale-default.log" \
    || { cat "$WORK/stale-default.log" >&2; fail "--check offered the wrong mode on a default install"; }
ok "--check catches a stale entry on a default install and says how to fix it"

# ------------------------------------------------------ a build from elsewhere
#
# The half of "is the install current" that compares the BUILD to the checkout
# rather than the install to the build (JAN-900). --check cannot see this on its
# own: its reference install runs the installer over this same binary, so a
# stale one is compared against itself and matches, and the install then stamps
# the checkout's commit onto bytes that predate it. That is how JAN-804 was
# `done` on the board with none of it on Jan's disk.
#
# Driven by the binary's mtime rather than by editing a tracked file, because
# `git status` has to stay clean and the tree has to be left exactly as found.
# The original timestamp is saved and put back, so nothing is rebuilt either.
STAMP="$WORK/exe-mtime"
touch -r "$BUILD/app/pagedesigner" "$STAMP"
touch -d '2001-01-01 00:00:00' "$BUILD/app/pagedesigner"

if PAGEDESIGNER_COLLECTION="$WORK/no-collection" \
   bash "$SRC/install.sh" >"$WORK/stale-build.log" 2>&1; then
    touch -r "$STAMP" "$BUILD/app/pagedesigner"
    fail "install accepted a binary older than the files it is built from"
fi
grep -q 'refusing to install a binary this checkout did not produce' "$WORK/stale-build.log" \
    || { cat "$WORK/stale-build.log" >&2
         touch -r "$STAMP" "$BUILD/app/pagedesigner"
         fail "install refused a stale binary without saying why"; }
ok "install refuses a binary older than the files it is built from"

if check_as stale-build-check.log; then
    touch -r "$STAMP" "$BUILD/app/pagedesigner"
    fail "--check passed against a binary older than the files it is built from"
fi
grep -q 'it is built from' "$WORK/stale-build-check.log" \
    || { cat "$WORK/stale-build-check.log" >&2
         touch -r "$STAMP" "$BUILD/app/pagedesigner"
         fail "--check did not name the stale build"; }
ok "--check counts a stale build among its problems"

# The positive control, and it is the case that matters: a script that refuses
# every install would have passed both assertions above. Same binary, original
# timestamp, nothing else changed.
touch -r "$STAMP" "$BUILD/app/pagedesigner"
install_as   # which fails the test itself if the installer still refuses
if check_as restored-build.log; then
    ok "install and --check accept the same binary with its own timestamp back"
else
    cat "$WORK/restored-build.log" >&2
    fail "--check still reports a problem once the binary's timestamp is back"
fi

# Back to a clean default install for the uninstall checks that follow.
install_as

# ----------------------------------------------------------------- --uninstall
bash "$SRC/uninstall.sh" >"$WORK/uninstall.log" 2>&1 || fail "uninstall failed"
[ ! -e "$WORK/bin/pagedesigner" ] || fail "the command is still there"
[ ! -e "$WORK/share/pagedesigner" ] || fail "the payload is still there"
[ ! -e "$WORK/share/applications/pagedesigner.desktop" ] || fail "the menu entry is still there"
[ ! -e "$WORK/share/fonts/just-a-pagedesigner" ] || fail "the bundled typefaces are still there"
ok "uninstall removed the application"

# It leaves your work alone, and says where it is. An uninstall takes the
# application away, not the publications.
mkdir -p "$WORK/config/justapagecreator"
printf '[General]\n' > "$WORK/config/justapagecreator/PAGEdesigner.conf"
bash "$SRC/uninstall.sh" >"$WORK/uninstall2.log" 2>&1 || fail "uninstall failed the second time"
[ -f "$WORK/config/justapagecreator/PAGEdesigner.conf" ] \
    || fail "uninstall threw away the settings"
grep -q 'left where they are' "$WORK/uninstall2.log" \
    || fail "uninstall does not say what it left behind"
ok "uninstall leaves the settings and says so"

printf 'install-test: every assertion passed\n'

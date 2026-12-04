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

# ---------------------------------------------------------------------- --help
bash "$SRC/install.sh" --help | grep -q -- '--where' || fail "--help does not mention --where"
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

# The vendored resolver is a fallback, not a fork. When the collection is on
# this machine the two have to be identical, or the fallback is a different
# answer waiting to be given.
RESOLVER="$(printf '%s\n' "$WHERE" | sed -n 's|^  resolver *||p')"
case "$RESOLVER" in
    "$SRC/tools/vendor/"*)
        printf '  --  the collection is not on this machine; the vendored resolver was used\n' ;;
    *)
        cmp -s "$RESOLVER" "$SRC/tools/vendor/xdg-session-paths.sh" || \
            fail "tools/vendor/xdg-session-paths.sh has drifted from $RESOLVER — re-copy it"
        ok "the vendored resolver matches the collection's" ;;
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

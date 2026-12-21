#!/usr/bin/env bash
# install.sh — just a... PAGEdesigner into the directories your session reads.
# No root.
#
#   ./install.sh              install or upgrade, as "just a... PAGEdesigner (rebuild)"
#   ./install.sh --replace     install under the plain name and take the menu
#                              entry over from the Python build
#   ./install.sh --restore     put the Python build's menu entry back
#   ./install.sh --where      print the destinations, and where each came from
#   ./install.sh --check      report whether the install matches this checkout
#                             AND whether it is where your session will find it,
#                             in the mode that is installed (--replace or not)
#   ./install.sh --force      install even when `main` holds commits this tree
#                             does not — a one-off, and recorded as one
#   ./install.sh --uninstall  remove everything this script installs
#   ./install.sh --help       this text
#
# The binary it installs comes from a build tree, which is handed to it rather
# than assumed: `--build-dir <dir>`, or `PAGEDESIGNER_BUILD_DIR` in the
# environment, defaulting to `<source>/build`. Out-of-tree builds are the normal
# thing when two branches of this repository are being built at once (JAN-298).
#
# The name. "just a... PAGEdesigner" is already in Jan's menu, pointing at the
# Python build in just-a-collection-of-apps. **Two entries with one name is
# worse than no entry at all**, so by default this one is labelled "(rebuild)"
# and the Python one is left exactly as it is. `--replace` is the other answer:
# the plain name here, and the Python entry *hidden* rather than deleted — it is
# another repository's file — so `--restore` can put it back and `pagecreator`
# still runs from a terminal either way. `--check` measures it rather than
# trusting it: whatever else is true, your menu must not offer two entries
# reading the same thing.
#
# Build first — this installs `build/app/pagedesigner`, it does not compile it:
#
#   cmake -S . -B build
#   flock /var/tmp/paperclip-build.lock cmake --build build -j2
#   ctest --test-dir build
#
# The flock and the -j2 are the machine limit, not a style: see README.md,
# "Building and installing".
#
# The destinations are resolved from the desktop **SESSION's** environment,
# never from this shell's, by the collection's own
# `tools/xdg-session-paths.sh` — found rather than copied. `tools/session-paths.sh`
# explains why that distinction is load-bearing, and JAN-78 is the five
# installers it had already bitten.
#
# The branch. This replaces the whole application and not just the change the
# branch you are on made to it, so installing from a tree that `main` has moved
# past takes other people's landed work off the machine, silently — which is
# what happened to four of the seven Python applications on 5 December, with
# nine worktrees of this fleet live at the time (JAN-368). So the tree is
# checked against `main` before anything is copied, the commit installed is
# recorded beside the payload as `.installed-from`, and `--check` reads it
# back. `tools/install-source-guard.sh` is all three, and the reasoning. The
# `cmake --install` path has the same guard, through `app/CMakeLists.txt`.
set -euo pipefail

SRC="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

log()  { printf '\033[1;36m::\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m!!\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31mxx\033[0m %s\n' "$*" >&2; exit 1; }

[ "${EUID:-$(id -u)}" -eq 0 ] && die "Run as your normal user, not root."

CHECK=0
WHERE=0
UNINSTALL=0
REPLACE=0
RESTORE=0
# The build tree. `<source>/build` is the default, not the only answer: a test
# run by ctest knows its own binary directory and nothing else does (JAN-298).
BUILD="${PAGEDESIGNER_BUILD_DIR:-$SRC/build}"
while [ "$#" -gt 0 ]; do
    case "$1" in
        --check) CHECK=1 ;;
        --where) WHERE=1 ;;
        --uninstall) UNINSTALL=1 ;;
        # One escape, shared with the other two code bases and with the
        # `cmake --install` path, which has no flags to pass: the flag sets the
        # environment variable the guard actually reads.
        --force) INSTALL_SOURCE_GUARD_FORCE=1 ;;
        --replace|--replace-pagecreator) REPLACE=1 ;;
        --restore|--restore-pagecreator) RESTORE=1 ;;
        --build-dir) [ "$#" -ge 2 ] || die "--build-dir needs a directory"; BUILD="$2"; shift ;;
        --build-dir=*) BUILD="${1#--build-dir=}" ;;
        -h|--help) sed -n '2,51p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown option: $1 (try --help)" ;;
    esac
    shift
done

# A reference build (--check) runs this same script into a throwaway tree, so
# it must not touch the real menu, the icon cache or fontconfig.
REFERENCE="${PAGEDESIGNER_REFERENCE_BUILD:-}"

# shellcheck source=tools/session-paths.sh
. "$SRC/tools/session-paths.sh"
pd_resolve_session_paths "$SRC" || exit 1

# Vendored rather than found, unlike the resolver above: the `cmake --install`
# path runs it as a command out of this source tree, and a guard that could be
# absent is not a guard. tools/test-install-guard.sh in the collection compares
# the three copies byte for byte.
# shellcheck source=tools/install-source-guard.sh
. "$SRC/tools/install-source-guard.sh"

# What this installer copies, which is what "is the tree clean" has to be asked
# of — the whole repository is the wrong scope, and an edit to `README.md` or to
# a test stamped `uncommitted changes` and had `--check` report that the
# installed files "are not necessarily that commit's" about files that provably
# were (JAN-488). The list is in packaging/installed-paths, shared with the
# `cmake --install` path; its own header is the reasoning.
#
# Absent from a stripped source tree, in which case the guard asks the whole
# tree, which is what it did before this was here.
if [ -r "$SRC/packaging/installed-paths" ]; then
    INSTALL_SOURCE_SCOPE="$(sed -e '/^[[:space:]]*#/d' -e '/^[[:space:]]*$/d' \
        "$SRC/packaging/installed-paths")"
fi

# QGuiApplication::setDesktopFileName() in app/src/main.cpp says
# "pagedesigner", so that is the stem of the entry: a compositor matches the
# running window to the file by that name, and a mismatch is a window with the
# wrong icon in its own taskbar group.
ID=pagedesigner
# Pre-release beside a Python build that is the one opening Jan's publications
# today. The parenthesis is the whole distinction, so it goes in the Name rather
# than only in the Comment, where a menu would never show it.
LABEL_PLAIN="just a... PAGEdesigner"
LABEL_REBUILD="$LABEL_PLAIN (rebuild)"
if [ "$REPLACE" = 1 ]; then
    LABEL="$LABEL_PLAIN"
else
    LABEL="$LABEL_REBUILD"
fi
BIN="$XDGS_BIN_DIR"
DATA="$XDGS_DATA_HOME/$ID"
APPS="$XDGS_DATA_HOME/applications"
MIME="$XDGS_DATA_HOME/mime"
ICONS="$XDGS_DATA_HOME/icons/hicolor"
DESKTOP="$APPS/$ID.desktop"
FONTDIR="$XDGS_DATA_HOME/fonts/just-a-pagedesigner"
# The Python build's entry, which --replace hides and --restore shows. Hidden,
# not deleted: it belongs to another repository.
PYTHON_DESKTOP="$APPS/pagecreator.desktop"
HIDDEN_BY="X-PAGEdesigner-Hidden-By=pagedesigner"
SIZES=(32 48 64 128 256)
VERSION="$(cat "$SRC/VERSION")"
EXE="$BUILD/app/$ID"

# ------------------------------------------------------- is the build this tree
#
# Which tracked files `$EXE` is older than, into $BUILD_STALE. Empty is the
# answer "the build is this checkout".
#
# Why this exists, when --check already compares every installed byte: because
# the two sentences a reader hears as one are not. `install.sh` stamps the
# CHECKOUT's commit beside the payload, while the bytes it copies are whatever
# was last compiled into $BUILD — and until JAN-900 nothing asked whether those
# were the same thing. --check is blind to it by construction: its reference
# install runs this same script over this same $EXE, so a stale binary is
# compared against itself and matches. The byte comparison can only ever answer
# "the install is what $BUILD holds"; this answers "$BUILD is what the checkout
# holds", which is the other half of the sentence. Ported from GRAPHICartist,
# where it is the second half of JAN-243.
#
# Asked of mtimes and of `git ls-files`, and the obvious alternative was
# measured first: `ninja -C build -n pagedesigner` reports the icongen and
# specgen regeneration edges and nothing else, on a build with real work
# pending and on one with none, because in a dry run ninja cannot restat what
# it did not do. A detector that always says yes is not one. `ninja -t inputs`
# lists declared inputs only; discovered header dependencies live per-output in
# .ninja_deps, so an edited `.h` would pass it.
#
# git rewrites the mtime of every file a pull, a merge or a checkout changes,
# which is exactly the event this is for — landed work the binary predates —
# and an uncommitted edit is caught for the same reason.
#
# Those four paths are what the binary embeds. `docs/` and `tools/` are
# deliberately not among them, although specgen reads docs/UI-SPEC.md and
# icongen's geometry table is tools/icongen/icons_*.cpp: what the application
# compiles in is the TRACKED `spec/*.json` and `assets/icons/` those two write,
# and both of those are in the list. A docs edit that has not been through a
# build therefore shows up here as the spec file it has not yet changed, which
# is the honest answer — and `ctest -R guides` is what asks the other direction.
#
# What it over-reports, said plainly because a guard that cries wolf gets
# ignored along with its real findings: a tracked file rewritten with identical
# content is newer without being different, and this build's own icongen and
# specgen steps rewrite spec/ and assets/icons/ on every build. They run before
# the compile, so the binary ends up the newest thing and this stays quiet —
# but configuring and regenerating WITHOUT compiling, then installing, is a
# refusal this cannot tell from a real one. The answer to it is the same
# command as the answer to a real one.
build_stale_inputs() {
    BUILD_STALE=()
    local file
    [ -f "$EXE" ] || return 0
    git -C "$SRC" rev-parse --git-dir >/dev/null 2>&1 || return 0
    while IFS= read -r file; do
        if [ "$SRC/$file" -nt "$EXE" ]; then
            BUILD_STALE+=("$file")
        fi
    done < <(git -C "$SRC" ls-files -- app spec assets VERSION)
    # An `if` and an explicit `return 0`, rather than `[ ... ] && BUILD_STALE+=`.
    # A while loop's status is its body's last command, so with the test in tail
    # position this whole function returns 1 whenever the last file compared was
    # NOT stale — which is the ordinary case — and `set -e` then kills the script
    # from a bare call, having printed nothing. Measured in GRAPHICartist on
    # 2026-12-20, before that one shipped.
    return 0
}

# The mode is part of what is installed, not only of the command line. It is the
# one thing that changes a file --check compares — the entry's `Name` — so a
# --check that always built its reference without `--replace` reported exactly
# one problem against a --replace install, every time, and offered a "fix" that
# would rename the entry back and un-take the name (JAN-314). So when --check is
# not told the mode, it reads it off the entry that is there. Only the two names
# this script writes are recognised: a third one is a stale entry and is still
# reported as one, below.
if [ "$CHECK" = 1 ] && [ "$REPLACE" = 0 ] && [ -f "$DESKTOP" ] && \
   [ "$(sed -n 's/^Name=//p' "$DESKTOP" | head -1)" = "$LABEL_PLAIN" ]; then
    REPLACE=1
    LABEL="$LABEL_PLAIN"
fi

# Ask the installed binary where it keeps its files, under the roots the
# SESSION resolves rather than this shell's. Offscreen, because QApplication
# aborts outright with no display and an installer is very often run from a
# terminal that has none.
app_paths() {
    QT_QPA_PLATFORM=offscreen \
    XDG_CONFIG_HOME="$XDGS_CONFIG_HOME" \
    XDG_DATA_HOME="$XDGS_DATA_HOME" \
        "$BIN/$ID" --paths 2>/dev/null
}
app_path_of() { app_paths | sed -n "s/^$1\\t//p"; }

# -------------------------------------------------------------------- --restore

if [ "$RESTORE" = 1 ]; then
    if [ ! -f "$PYTHON_DESKTOP" ]; then
        log "There is no Python PAGEdesigner entry at $PYTHON_DESKTOP."
        exit 0
    fi
    if ! grep -q "^$HIDDEN_BY$" "$PYTHON_DESKTOP"; then
        log "The Python PAGEdesigner entry is already showing."
        exit 0
    fi
    grep -v -e '^NoDisplay=true$' -e "^$HIDDEN_BY$" "$PYTHON_DESKTOP" > "$PYTHON_DESKTOP.tmp"
    mv "$PYTHON_DESKTOP.tmp" "$PYTHON_DESKTOP"
    chmod 644 "$PYTHON_DESKTOP"
    command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" 2>/dev/null || true
    log "The Python PAGEdesigner is back in your menu."
    log "Run ./install.sh to put this one back under its own name."
    exit 0
fi

# --------------------------------------------------------------------- --where

if [ "$WHERE" = 1 ]; then
    printf '%s %s destinations:\n' "$LABEL" "$VERSION"
    xdg_session_paths_report
    echo
    printf '  %-14s %s\n' 'command'   "$BIN/$ID"
    printf '  %-14s %s\n' 'payload'   "$DATA"
    # Which commit the payload came from, read back out of it — the one
    # question about an install that the checkout you are standing in cannot
    # answer (JAN-368).
    install_source_report "$DATA"
    printf '  %-14s %s\n' 'menu'      "$DESKTOP"
    printf '  %-14s %s\n' 'label'     "$LABEL"
    printf '  %-14s %s\n' 'file types' "$MIME/packages/$ID.xml"
    printf '  %-14s %s\n' 'icons'     "$ICONS/<size>/apps/$ID.png"
    printf '  %-14s %s\n' 'fonts'     "$FONTDIR"
    echo
    # Where the binary is taken *from*, which is the one path here that is not a
    # destination — and the one a run from an out-of-tree build has to see.
    printf '  %-14s %s\n' 'binary'    "$EXE"
    echo
    # This script writes no settings at all; the application does, through
    # QStandardPaths. Asking the installed binary is the only honest way to say
    # where they go — and it is the question JAN-78 was about.
    if [ -x "$BIN/$ID" ]; then
        printf '  %-14s %s\n' 'settings' "$(app_path_of settings)"
        printf '  %-14s %s\n' 'recovery' "$(app_path_of recovery)"
        printf '  %-14s %s\n' 'templates' "$(app_path_of templates)"
        printf '  %-14s   %s\n' '' 'from: the installed binary, asked directly'
    else
        printf '  %-14s %s\n' 'settings' "under $XDGS_CONFIG_HOME (install it and ask again)"
    fi
    echo
    printf '  %-14s %s\n' 'resolver' "$PD_RESOLVER"
    printf '  %-14s   %s\n' '' "source: the $PD_RESOLVER_SOURCE copy"
    exit 0
fi

# ----------------------------------------------------------------- --uninstall

if [ "$UNINSTALL" = 1 ]; then
    log "Removing $LABEL"
    rm -f "$BIN/$ID" "$DESKTOP" "$MIME/packages/$ID.xml"
    rm -rf "$DATA" "$FONTDIR"
    for size in "${SIZES[@]}"; do
        rm -f "$ICONS/${size}x${size}/apps/$ID.png"
    done
    rm -f "$ICONS/scalable/apps/$ID.svg"
    if [ -z "$REFERENCE" ]; then
        command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" 2>/dev/null || true
        command -v update-mime-database >/dev/null && update-mime-database "$MIME" 2>/dev/null || true
        command -v gtk-update-icon-cache >/dev/null && gtk-update-icon-cache -q -t -f "$ICONS" 2>/dev/null || true
        command -v fc-cache >/dev/null && fc-cache -f "$XDGS_DATA_HOME/fonts" >/dev/null 2>&1 || true
    fi
    # Deliberately **not** the settings, the recovery copies, the saved
    # templates or My Designs. An uninstall removes the application; it does
    # not throw away the user's work or the preferences they will want back
    # when they reinstall. Say where they are instead.
    echo
    log "Your settings, templates and designs are left where they are:"
    printf '   %s\n' "$XDGS_CONFIG_HOME/justapagecreator"
    printf '   %s\n' "$XDGS_DATA_HOME/justapagecreator"
    printf '   %s\n' "Remove them by hand if you really mean to."
    exit 0
fi

# --------------------------------------------------------------------- --check
#
# Three questions, and the third is the one that was never asked.
#
#   1. Does what is installed match this checkout? Answered by building a
#      pristine reference install into a throwaway tree and comparing it file by
#      file, so a file added to this script tomorrow is covered the day it is
#      added rather than when somebody remembers to list it here.
#   2. Is it in the directories this session reads, with nothing of this
#      application orphaned in the ones it does not?
#   3. Does the **installed binary** agree about where its settings go? Every
#      check above would pass against an application that wrote its preferences
#      into a directory nothing reads, which is the JAN-78 symptom exactly: it
#      starts, it looks right, and it silently has defaults.

if [ "$CHECK" = 1 ]; then
    STALE=()
    WORK="$(mktemp -d "${TMPDIR:-/tmp}/pagedesigner-check.XXXXXX")"
    trap 'rm -rf "$WORK"' EXIT

    # The reference install is made in the same mode as the one being checked,
    # or its menu entry carries the other `Name` and every --replace install
    # looks stale (JAN-314).
    MODE=()
    [ "$REPLACE" = 1 ] && MODE=(--replace)

    if [ ! -x "$EXE" ]; then
        STALE+=("$EXE is not built — run: flock /var/tmp/paperclip-build.lock cmake --build $BUILD -j2")
    else
        if ! PAGEDESIGNER_REFERENCE_BUILD=1 \
             PAGEDESIGNER_BUILD_DIR="$BUILD" \
             XDG_SESSION_PATHS_HOME="$WORK" \
             XDG_SESSION_PATHS_XDG_CONFIG_HOME="$WORK/config" \
             XDG_SESSION_PATHS_XDG_DATA_HOME="$WORK/share" \
             XDG_SESSION_PATHS_BIN_DIR="$WORK/bin" \
             bash "$SRC/install.sh" "${MODE[@]}" >"$WORK/log" 2>&1; then
            printf 'could not build a reference install:\n' >&2
            cat "$WORK/log" >&2
            exit 1
        fi

        # The menu entry embeds the install paths, so put the real ones back
        # before comparing. Only the entries: they are the only text files here
        # holding a path, and `sed -i` across a tree of PNGs is a way to corrupt
        # one.
        if [ -d "$WORK/share/applications" ]; then
            find "$WORK/share/applications" -type f -exec \
                sed -i "s|$WORK/bin|$BIN|g; s|$WORK/share|$XDGS_DATA_HOME|g" {} +
        fi

        compare_tree() { # compare_tree <reference dir> <live dir>
            local reference="$1" live="$2" file relative
            [ -d "$reference" ] || return 0
            while IFS= read -r -d '' file; do
                relative="${file#"$reference/"}"
                if [ ! -e "$live/$relative" ]; then
                    STALE+=("$live/$relative is missing")
                elif ! cmp -s "$file" "$live/$relative"; then
                    STALE+=("$live/$relative is not the version in this checkout")
                fi
            done < <(find "$reference" -type f -print0)
        }
        compare_tree "$WORK/share/$ID"               "$DATA"
        compare_tree "$WORK/share/applications"      "$APPS"
        compare_tree "$WORK/share/mime/packages"     "$MIME/packages"
        compare_tree "$WORK/share/icons/hicolor"     "$ICONS"
        compare_tree "$WORK/share/fonts/just-a-pagedesigner" "$FONTDIR"
        compare_tree "$WORK/bin"                     "$BIN"
    fi

    # --- the destination question -------------------------------------------
    if [ -x "$BIN/$ID" ]; then
        settings="$(app_path_of settings)"
        recovery="$(app_path_of recovery)"
        if [ -z "$settings" ]; then
            STALE+=("the installed $ID would not say where it keeps settings (--paths printed nothing)")
        else
            case "$settings" in
                "$XDGS_CONFIG_HOME"/*) ;;
                *) STALE+=("the installed $ID keeps settings in $settings, which is not under the config root your session reads ($XDGS_CONFIG_HOME)") ;;
            esac
        fi
        case "${recovery:-}" in
            '') ;;
            "$XDGS_DATA_HOME"/*) ;;
            *) STALE+=("the installed $ID keeps recovery copies in $recovery, which is not under the data root your session reads ($XDGS_DATA_HOME)") ;;
        esac
        # An install in a root the session does not read: the symptom this
        # whole script exists to make impossible.
        default_data="$XDGS_HOME/.local/share"
        if [ "$default_data" != "$XDGS_DATA_HOME" ]; then
            for orphan in "$default_data/$ID" "$default_data/applications/$ID.desktop"; do
                [ -e "$orphan" ] && \
                    STALE+=("$orphan is in a root your session does not read (it reads $XDGS_DATA_HOME)")
            done
        fi
    else
        STALE+=("the $ID command is not at $BIN/$ID")
    fi

    # --- the name collision, measured rather than remembered ----------------
    # Whatever else is true, your menu must not offer two entries reading the
    # same thing. This is the one check that is about the *other* repository's
    # file, and it is here because nothing else looks.
    if [ -f "$DESKTOP" ] && [ -f "$PYTHON_DESKTOP" ]; then
        mine="$(sed -n 's/^Name=//p' "$DESKTOP" | head -1)"
        theirs="$(sed -n 's/^Name=//p' "$PYTHON_DESKTOP" | head -1)"
        if [ "$mine" = "$theirs" ] && ! grep -q '^NoDisplay=true$' "$PYTHON_DESKTOP"; then
            STALE+=("your menu has two entries called \"$mine\" ($DESKTOP and $PYTHON_DESKTOP) — run ./install.sh, or ./install.sh --replace to take the name over")
        fi
    fi

    # --- the resolver question ----------------------------------------------
    # The negative control lives in the resolver, which is the collection's
    # file; this adds the one question that is about *this* repository — that
    # the vendored fallback has not drifted from it.
    if [ "$PD_RESOLVER_SOURCE" = "collection" ] && [ -r "$SRC/tools/vendor/xdg-session-paths.sh" ]; then
        cmp -s "$PD_RESOLVER" "$SRC/tools/vendor/xdg-session-paths.sh" || \
            STALE+=("tools/vendor/xdg-session-paths.sh has drifted from $PD_RESOLVER — re-copy it")
    fi

    # --- which commit --------------------------------------------------------
    # A divergence here is the JAN-368 symptom by itself: this payload came
    # from a branch that is not the one in front of you, so a change one of
    # them made is not on the machine. The note is the other case — an install
    # made before any of this existed — and is printed rather than counted,
    # because a --check that cries wolf gets ignored along with its real
    # findings.
    install_source_check "$SRC" "$DATA" STALE
    NOTE="$(install_source_check_note "$DATA")"

    # --- and the thing "matches this checkout" quietly leaves out -------------
    # Was the binary it compared even compiled from here. See
    # build_stale_inputs for why the comparison itself cannot see this. Counted
    # as a problem and not printed as a note, because it makes every line above
    # meaningless — the install matches a binary that is not this tree — and
    # because one command fixes it from wherever you are standing.
    build_stale_inputs
    if [ "${#BUILD_STALE[@]}" -gt 0 ]; then
        STALE+=("$EXE is older than ${#BUILD_STALE[@]} file(s) it is built from, the first being ${BUILD_STALE[0]} — so everything above compares the install against a binary that is not this checkout; build it again")
    fi

    if [ "${#STALE[@]}" -eq 0 ]; then
        printf '%s %s matches this checkout and is where your session looks:\n' "$LABEL" "$VERSION"
        xdg_session_paths_report
        printf '  %-14s %s\n' 'command'  "$BIN/$ID"
        printf '  %-14s %s\n' 'settings' "$(app_path_of settings)"
        printf '  %-14s %s\n' 'resolver' "$PD_RESOLVER ($PD_RESOLVER_SOURCE)"
        install_source_report "$DATA"
        [ -n "$NOTE" ] && printf '  %-14s %s\n' 'note' "$NOTE"
        exit 0
    fi

    printf '%s: %s problem(s)\n' "$LABEL" "${#STALE[@]}" >&2
    printf '  - %s\n' "${STALE[@]}" >&2
    [ -n "$NOTE" ] && printf '  (%s)\n' "$NOTE" >&2
    echo >&2
    xdg_session_paths_report >&2
    install_source_report "$DATA" >&2
    echo >&2
    # In the mode that is installed. Plain `install.sh` against a --replace
    # install would rename the entry to "(rebuild)" and give the name back to
    # the Python build, which is not a fix for anything (JAN-314).
    printf 'Fix it with:  bash %s/install.sh%s\n' "$SRC" "${MODE[*]:+ ${MODE[*]}}" >&2
    exit 1
fi

# -------------------------------------------------------------------- install

# Before anything is copied: is this tree one that carries `main`? Asked first
# because it is the cheapest check and the most serious failure — an install
# from a stale branch succeeds completely, and takes someone else's landed work
# with it.
#
# Not in a reference build. --check runs this same script into a throwaway tree
# from this same checkout, so the guard would reach the same verdict twice, and
# a refusal would surface as "could not build a reference install" instead of
# as the sentence the guard wrote. --check asks the ancestry question itself,
# further up.
# $DATA as well as the checkout. Shown the payload, the guard asks a second
# question: does this tree carry the commit that is already installed there?
# Topology against `main` cannot answer that one — two sibling branches each a
# single commit ahead of `main` both pass it, and installing either removes the
# other's work. Measured here on JAN-366: the installed build came from
# `jan-369-sizing-readout`, and `jan-351-hairline-scrollbars` would have taken
# the sizing readout off the machine with nothing said. That is JAN-412.
if [ -z "$REFERENCE" ]; then
    install_source_guard "$SRC" "$DATA"
fi

[ -x "$EXE" ] || die "$EXE is not built. Run:
     cmake -S $SRC -B $BUILD
     flock /var/tmp/paperclip-build.lock cmake --build $BUILD -j2
   or point this at the build tree you have:  --build-dir <dir>"

# Built, and built from HERE. The guard above compares commits; this compares
# the binary to the source it is supposed to have come from, which is the one
# thing that stops the stamp this install is about to write from being a claim
# about bytes that predate it (JAN-900).
#
# Not in a reference build: --check runs this same script over this same
# $BUILD, so the answer would be the same twice and a refusal would surface as
# "could not build a reference install" instead of as the sentence below — the
# same reasoning as the ancestry guard's, a few lines up.
if [ -z "$REFERENCE" ]; then
    build_stale_inputs
    if [ "${#BUILD_STALE[@]}" -gt 0 ]; then
        warn "$EXE is not compiled from this checkout."
        warn ""
        warn "  it is older than ${#BUILD_STALE[@]} of the files it is built from:"
        # `${BUILD_STALE[@]:0:5}` and NOT `printf ... | head -5`. `head` closes
        # the pipe at its fifth line, `printf` dies of SIGPIPE, and under
        # `set -o pipefail` the pipeline then reports 141 — which errexit takes
        # for a failure and kills this script with, on the ordinary case,
        # everything below this line unprinted. So the refusal exited 141
        # having said "it is older than 822 of the files it is built from" and
        # five filenames, and never reached the sentence that says what to do
        # or the `die` that says it is refusing. Caught the day this shipped by
        # tests/install-test.sh, whose case reads 822 stale files; five or
        # fewer never reaches the fifth line and so never fires, which is why
        # it is a bug that waits. GRAPHICartist's copy of this (JAN-243) had it
        # too and is fixed in the same breath.
        printf '%s\n' "${BUILD_STALE[@]:0:5}" | sed 's/^/      /' >&2
        if [ "${#BUILD_STALE[@]}" -gt 5 ]; then
            warn "      ...and $(( ${#BUILD_STALE[@]} - 5 )) more"
        fi
        warn ""
        warn "Installing it would stamp this commit onto a binary built before it,"
        warn "and --check would then compare that binary against itself and pass."
        warn "That is how JAN-804's Add All, Clean Design, Auto Levels and Auto"
        warn "Contrast sat off this machine for five days with the card marked done"
        warn "and every guard in the tree green (JAN-204, JAN-900)."
        warn ""
        warn "Build it first:"
        warn "  bash \"\$SKILLDIR/guarded-build.sh\" $BUILD        # see CLAUDE.md"
        die  "refusing to install a binary this checkout did not produce."
    fi
fi

if [ -z "$REFERENCE" ]; then
    printf '%s %s — installing for your session:\n' "$LABEL" "$VERSION"
    xdg_session_paths_report
    printf '  %-14s %s\n' 'resolver' "the $PD_RESOLVER_SOURCE copy"
    echo
fi

log "Installing the application"
# One file is the whole program: the specification, the 398 icons, the design
# tokens and the 64 typefaces are all compiled in, so nothing in the source
# tree is read at run time and an installed build is identical to a built one.
#
# Written beside the target and renamed over it, rather than written onto it.
# `install` opens the destination for writing, and the kernel refuses that with
# ETXTBSY while the file is being executed — so a plain `install -Dm755` here
# fails whenever the application happens to be open, which is the ordinary case
# and not an unlucky one: Jan reinstalls to look at a change, and he looks at it
# in the window he already has up. A rename inside one directory is atomic and
# only unlinks the old inode, which a running process keeps for as long as it
# needs. Measured on JAN-361, where his own window was open at install time.
install -Dm755 "$EXE" "$BIN/$ID.new-$$"
mv -f "$BIN/$ID.new-$$" "$BIN/$ID"

log "Installing the shared files"
# The banner is what just a... CREATORsuite draws this app's launcher row with,
# and it is the one piece of this install another program reads. Without it the
# collection's launcher falls back to downloading the artwork, so the row is
# blank on a machine with no network — graphicartist/install.sh has had this
# line all along and this one had never had it (JAN-316).
install -Dm644 "$SRC/assets/brand/banner.png" "$DATA/banner.png"
# The `.ppp` reader, which is a helper process rather than a second parser —
# docs/FORMATS.md §4. PppImport::helperPath() looks beside the binary's data
# first, which is here.
install -Dm755 "$SRC/tools/ppp-read.py" "$DATA/ppp-read.py"
# The `.ppack`/`.wpack` asset-pack reader, beside it and for the same reason
# (JAN-532). Asset::Packs::helperPath() looks here second, after the binary's
# own directory.
install -Dm755 "$SRC/tools/ppack-read.py" "$DATA/ppack-read.py"

# Serif's own install-tree pictures, which a `.ppp` can only name — the one
# case where a filename recovers the pixels, and the one committed exception to
# "no Serif content ships" (docs/THIRD-PARTY.md §2.2). Unconditional, like the
# helper above and unlike the licensed typefaces below: these are in the
# repository, so a tree without them is a broken checkout and the install
# should fail rather than quietly place an importer that comes in wrong.
#
# Beside the helper on purpose: `theme_asset_roots()` in ppp-read.py looks there
# first. The tree is copied whole and not flattened, because the layout under
# the root — one directory per installed product — *is* the lookup.
THEME_ASSETS="$SRC/assets/theme-assets"
[ -d "$THEME_ASSETS" ] || die "$THEME_ASSETS is missing from this checkout"
find "$THEME_ASSETS" -type f -print | while IFS= read -r asset; do
    install -Dm644 "$asset" "$DATA/theme-assets/${asset#"$THEME_ASSETS"/}"
done
log "  Serif's install-tree pictures, which a .ppp can only name"
# OFL-1.1 §2 wants the notice to travel with the faces, and the faces travel
# inside the binary — so the notice has to be readable without opening it.
install -Dm644 "$SRC/assets/fonts/README.txt" "$DATA/bundled-fonts.txt"
printf '%s\n' "$VERSION" > "$DATA/VERSION"
chmod 644 "$DATA/VERSION"
# The guides, where App::Collection::guidePath() looks for them.
for guide in manual.pdf manual.html quickstart.pdf quickstart.html; do
    [ -f "$SRC/docs/guide/$guide" ] && install -Dm644 "$SRC/docs/guide/$guide" "$DATA/$guide"
done

log "Installing the bundled typefaces"
# Into the session's font directory, so **every** program on the machine sees
# them — which is a different job from compiling them into the binary. That one
# is what makes the font picker mean the same thing before anything is
# installed; this one is what makes a `.pagc` openable in anything else.
install -d "$FONTDIR"
for face in "$SRC/assets/fonts"/*.ttf "$SRC/assets/fonts"/*.otf; do
    [ -f "$face" ] || continue
    install -Dm644 "$face" "$FONTDIR/$(basename "$face")"
done
install -Dm644 "$SRC/assets/fonts/README.txt" "$FONTDIR/README.txt"
if [ -z "$REFERENCE" ]; then
    command -v fc-cache >/dev/null && fc-cache -f "$FONTDIR" >/dev/null 2>&1 || true
fi

# Jan's own licensed typefaces — 817 of them — through the collection's shared
# function: they belong to the whole suite rather than to this application, so
# any one installer putting them in place is enough and six copies of the logic
# would be five too many. Skipped silently when the collection is not on the
# machine, because they are not in this repository.
#
# In a subshell, and with the names that function expects rather than the ones
# this script uses. Two of them differ and both matter: its `DATA` is the data
# *root* where this script's is the payload directory, and its `JACA_SELF` is
# the checkout whose `assets/fonts` it reads — which has to be the collection's
# 817 and not this repository's 64, or it would install the bundled faces a
# second time under another name.
if pd_source_install_common "$SRC"; then
    collection="$(cd -- "$(dirname -- "$PD_INSTALL_COMMON")/.." && pwd)"
    (
        JACA_SELF="$collection"
        JACA_ID="$ID"
        JACA_LABEL="$LABEL"
        JACA_REFERENCE="$REFERENCE"
        DATA="$XDGS_DATA_HOME"
        jaca_install_licensed_fonts
    ) || warn "the collection's licensed typefaces could not be installed; the 64 bundled with this application are in place either way"
fi

log "Installing the icon"
# Rasterised by the application itself, which links Qt's SVG renderer — rather
# than by whichever of rsvg-convert, inkscape or magick happens to be on the
# machine.
install -Dm644 "$SRC/assets/brand/icon.svg" "$ICONS/scalable/apps/$ID.svg"
for size in "${SIZES[@]}"; do
    install -d "$ICONS/${size}x${size}/apps"
    if ! QT_QPA_PLATFORM=offscreen "$EXE" \
            --write-icon "$size:$ICONS/${size}x${size}/apps/$ID.png" 2>/dev/null; then
        warn "could not write the ${size}px icon; the scalable one still works"
    fi
done
if [ -z "$REFERENCE" ]; then
    command -v gtk-update-icon-cache >/dev/null && \
        gtk-update-icon-cache -q -t -f "$ICONS" 2>/dev/null || true
fi

log "Installing the menu entry and the file types"
install -d "$APPS"
# The shipped entry says `Exec=pagedesigner`, which only works if the command
# directory is on PATH — and a desktop launcher often has a shorter PATH than
# your shell. The absolute path goes in, the way every other installer here
# does it — in the actions as well as the entry, which run the same command.
#
# The `Name`, unlike the command, belongs to one group, so that substitution is
# addressed to `[Desktop Entry]`. Unaddressed it rewrote the `[Desktop Action
# NewPublication]` name too, and the launcher's right-click menu offered a
# second copy of the application's own name instead of "New Publication"
# (JAN-320). Addressing the first `Name=` would do the same job on today's
# file; the group is the address because it is the actual rule, and so does not
# quietly depend on `[Desktop Entry]` coming first.
sed -e "s|^Exec=$ID|Exec=$BIN/$ID|" -e "s|^TryExec=$ID|TryExec=$BIN/$ID|" \
    -e "/^\[Desktop Entry\]/,/^\[/ s|^Name=.*|Name=$LABEL|" \
    "$SRC/packaging/$ID.desktop" > "$DESKTOP"
chmod 644 "$DESKTOP"

# --replace: take the plain name, and hide the Python build's entry rather than
# deleting it. Not in a reference build, which must not touch the real menu.
if [ "$REPLACE" = 1 ] && [ -z "$REFERENCE" ] && [ -f "$PYTHON_DESKTOP" ]; then
    if ! grep -q "^$HIDDEN_BY$" "$PYTHON_DESKTOP"; then
        log "Hiding the Python PAGEdesigner's menu entry (./install.sh --restore undoes it)"
        printf 'NoDisplay=true\n%s\n' "$HIDDEN_BY" >> "$PYTHON_DESKTOP"
    fi
fi
install -Dm644 "$SRC/packaging/$ID-mime.xml" "$MIME/packages/$ID.xml"
if [ -z "$REFERENCE" ]; then
    command -v update-mime-database    >/dev/null && update-mime-database "$MIME" 2>/dev/null || true
    command -v update-desktop-database >/dev/null && update-desktop-database "$APPS" 2>/dev/null || true
    command -v xdg-mime >/dev/null && \
        xdg-mime default "$ID.desktop" application/x-pagedesigner-publication 2>/dev/null || true
fi

# What this particular binary cannot do.
#
# Everything but Qt and zlib is optional at build time and degrades the feature
# rather than failing the build (docs/STACK.md). That is the right rule, and it
# has one cost: the loss is invisible until somebody opens a file and finds a
# grey box. So it is measured here, on the binary actually being installed,
# rather than assumed from what this machine happens to have.
#
# `ldd` and not a version check: the question is whether *this* build was linked
# against the library, which is the same question Pic::JxrDecode::isSupported()
# answers inside the program.
if [ -z "$REFERENCE" ] && command -v ldd >/dev/null; then
    LINKED="$(ldd "$BIN/$ID" 2>/dev/null || true)"
    case "$LINKED" in
        *jxrglue*) ;;
        *)  warn "this build cannot decode JPEG XR (.wdp), so a PagePlus publication"
            warn "  that uses it will place those pictures as empty frames."
            warn "  Install jxrlib and rebuild to get them:"
            warn "    Arch/CachyOS:  sudo pacman -S --needed jxrlib"
            warn "    Debian/Ubuntu: sudo apt install libjxr-dev"
            warn "    then:          cmake -S . -B build"
            warn "                   flock /var/tmp/paperclip-build.lock cmake --build build -j2" ;;
    esac
fi

if [ -z "$REFERENCE" ]; then
    # Last, and only on a run that got here: the commit these files came from,
    # written into the payload so that "what is actually on this machine" is a
    # question with an answer. A run that died above stamps nothing, which is
    # the point of it being here rather than beside the guard.
    install_source_record "$SRC" "$DATA"

    echo
    log "Done. Open \"$LABEL\" from your menu, or run: $ID"
    # `command -v pagedesigner` asks about *this* shell's PATH; what matters is
    # whether the command directory is on it, which is the same question
    # without the detour through whatever else is named pagedesigner.
    case ":$PATH:" in
        *":$BIN:"*) ;;
        *) warn "$BIN is not on your PATH yet — the menu entry still works, or run:"
           warn "  $BIN/$ID" ;;
    esac
    log "To confirm it landed where your session looks:  bash $SRC/install.sh --check"
    # The one part of the install that changes a preference, said out loud.
    # Both applications are QSettings("justapagecreator", "PAGEdesigner") and
    # share one file, but five of the keys were renamed, so the first run
    # carries those five across — once, and after copying the file beside
    # itself (app/src/app/Migrate.h). This script still writes no settings of
    # its own; it only says what the binary will do.
    log "Its first run carries your pagecreator preferences across — the"
    log "  update-check and unit choices among them — after copying"
    log "  $(app_path_of settings) beside itself."
fi

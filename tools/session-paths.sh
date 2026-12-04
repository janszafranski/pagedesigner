# shellcheck shell=bash
# session-paths.sh — find the collection's XDG resolver and source it.
#
# **This file is a finder, not a copy.** That distinction is the whole of the
# JAN-78 fix as this project was asked to make it: "`--where` and `--check`
# **reusing the collection's shared scripts** rather than copies".
#
# Why it matters, briefly. Every installer in the collection used to open with
#
#     BIN="$HOME/.local/bin"
#     DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
#
# which trusts the environment the installer happens to be started in. An
# installer here is very often run by an agent, and an agent run rewrites both
# `$HOME` and `$XDG_DATA_HOME` into a `/tmp` sandbox that is deleted when the
# run ends. The script then installed the application completely, correctly and
# verifiably into a directory that disappeared — and reported success. Jan's own
# session makes the same point without an agent: it sets
# `XDG_CONFIG_HOME=/home/jan/.config-ii`, so an installer that trusts `$HOME`
# installs an application that comes up factory-fresh with his preferences still
# on disk and no longer found.
#
# `just-a-collection-of-apps/tools/xdg-session-paths.sh` is the answer to "where
# does this user's *session* actually look", it is 347 lines of it, and it
# carries its own negative control. A second copy of that reasoning in this
# repository would be a second thing to be right, and the first time the two
# disagreed the disagreement would be silent.
#
# So: this finds it, says which copy it used, and only falls back to the
# vendored one when the collection is not on the machine at all — because an
# installer that refused to run without another checkout beside it would be a
# worse answer than a stale resolver.
#
# Sets, for the caller:
#   XDGS_*                     everything the resolver defines
#   PD_RESOLVER                the file that was sourced
#   PD_RESOLVER_SOURCE         "collection" or "vendored"

# Where the collection might be. `$PAGEDESIGNER_COLLECTION` first, so a machine
# that keeps it somewhere else can say so without editing anything.
pd_resolver_candidates() {
    local self="$1"
    [ -n "${PAGEDESIGNER_COLLECTION:-}" ] && \
        printf '%s\n' "$PAGEDESIGNER_COLLECTION/tools/xdg-session-paths.sh"
    printf '%s\n' "$self/../just-a-collection-of-apps/tools/xdg-session-paths.sh"
    printf '%s\n' "$self/../../just-a-collection-of-apps/tools/xdg-session-paths.sh"
    printf '%s\n' "$HOME/src/just-a-collection-of-apps/tools/xdg-session-paths.sh"
    printf '%s\n' "$HOME/just-a-collection-of-apps/tools/xdg-session-paths.sh"
    # And the *account's* home, which is not always `$HOME`. An agent run
    # rewrites `$HOME` into a sandbox, so looking only there is how this
    # function would end up using the vendored copy on the one machine that has
    # the collection. `getent` asks the password database, which is the same
    # move the resolver itself makes and for the same reason.
    local account
    account="$(getent passwd "$(id -un)" 2>/dev/null | cut -d: -f6)"
    if [ -n "$account" ] && [ "$account" != "$HOME" ]; then
        printf '%s\n' "$account/src/just-a-collection-of-apps/tools/xdg-session-paths.sh"
        printf '%s\n' "$account/just-a-collection-of-apps/tools/xdg-session-paths.sh"
    fi
    # The vendored fallback, last and labelled. `tools/vendor/` and not
    # `tools/` so that nobody mistakes it for ours to edit.
    printf '%s\n' "$self/tools/vendor/xdg-session-paths.sh"
}

#: pd_resolve_session_paths <repository root>
pd_resolve_session_paths() {
    local self="$1" candidate
    PD_RESOLVER=""
    PD_RESOLVER_SOURCE=""
    while IFS= read -r candidate; do
        [ -r "$candidate" ] || continue
        PD_RESOLVER="$candidate"
        case "$candidate" in
            "$self/tools/vendor/"*) PD_RESOLVER_SOURCE="vendored" ;;
            *) PD_RESOLVER_SOURCE="collection" ;;
        esac
        break
    done < <(pd_resolver_candidates "$self")

    if [ -z "$PD_RESOLVER" ]; then
        printf 'cannot find xdg-session-paths.sh — neither in the collection nor vendored.\n' >&2
        printf 'Set PAGEDESIGNER_COLLECTION to your just-a-collection-of-apps checkout.\n' >&2
        return 1
    fi

    # shellcheck source=vendor/xdg-session-paths.sh
    . "$PD_RESOLVER"
    xdg_session_paths_resolve
}

#: The collection's `install-common.sh`, when it is there. Only one function
#: from it is wanted — `jaca_install_licensed_fonts`, which puts Jan's own
#: licensed typefaces into the session font directory and is shared by the whole
#: suite, so any one installer doing it is enough. The rest of that file assumes
#: a Python application: its `--check` looks for `$APPDIR/<id>.py` and asks
#: whether the interpreter can import PySide6, which is not a question about a
#: compiled binary. So this reuses the part that is about the *machine* and
#: writes the part that is about *this application*.
pd_source_install_common() {
    local self="$1" candidate account
    account="$(getent passwd "$(id -un)" 2>/dev/null | cut -d: -f6)"
    for candidate in \
        "${PAGEDESIGNER_COLLECTION:-}/tools/install-common.sh" \
        "$self/../just-a-collection-of-apps/tools/install-common.sh" \
        "$self/../../just-a-collection-of-apps/tools/install-common.sh" \
        "$HOME/src/just-a-collection-of-apps/tools/install-common.sh" \
        "${account:+$account/src/just-a-collection-of-apps/tools/install-common.sh}"
    do
        [ -n "$candidate" ] && [ -r "$candidate" ] || continue
        # It sources the resolver beside itself and defines JACA_* helpers.
        # Sourcing it does nothing on its own; `jaca_init` is what acts, and
        # this never calls it.
        # shellcheck disable=SC1090
        . "$candidate" 2>/dev/null || return 1
        PD_INSTALL_COMMON="$candidate"
        return 0
    done
    PD_INSTALL_COMMON=""
    return 1
}

#: pd_theme_asset_source <repository root>
#:
#: A copy of Serif's install trees — the theme backgrounds, social icons and
#: placeholders a `.ppp` can only *name* — printed on stdout, or nothing.
#:
#: These are Serif's own artwork and `docs/CLEAN-ROOM.md` forbids committing
#: them, so this repository has none and the installer takes a copy off the
#: machine it is run on instead. Same shape and same reasoning as
#: `pd_source_install_common` above, including the account's real home: an agent
#: run rewrites `$HOME` into a sandbox, and looking only there is how this would
#: report "no copy" on the one machine that has one.
#:
#: Keyed on holding at least one *product* directory and not merely on
#: existing: the layout under the root is one directory per installed product,
#: so a root with nothing in it but a `README.md` would resolve nothing while
#: looking available — the half-restored-archive trap `PagePlusPack::archive()`
#: guards against the same way.
pd_theme_asset_source() {
    local self="$1" candidate account
    account="$(getent passwd "$(id -un)" 2>/dev/null | cut -d: -f6)"
    for candidate in \
        "${SERIF_THEME_ASSETS:-}" \
        "$self/assets/theme-assets" \
        "$HOME/serif-archive/theme-assets" \
        "${account:+$account/serif-archive/theme-assets}" \
        "${PAGEDESIGNER_COLLECTION:-}/assets/theme-assets" \
        "$self/../just-a-collection-of-apps/assets/theme-assets" \
        "$self/../../just-a-collection-of-apps/assets/theme-assets" \
        "$HOME/src/just-a-collection-of-apps/assets/theme-assets" \
        "${account:+$account/src/just-a-collection-of-apps/assets/theme-assets}"
    do
        [ -n "$candidate" ] && [ -d "$candidate" ] || continue
        [ -n "$(find "$candidate" -mindepth 1 -maxdepth 1 -type d -print -quit)" ] || continue
        (cd -- "$candidate" && pwd)
        return 0
    done
    return 1
}

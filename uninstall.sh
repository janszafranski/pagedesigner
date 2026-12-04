#!/usr/bin/env bash
# uninstall.sh — remove just a... PAGEdesigner from the directories your
# session reads. No root.
#
# One line, because `install.sh --uninstall` already does it and two
# implementations of "take it off again" is one more than can be kept right.
# This file exists because `uninstall.sh` is what a person looks for.
#
# It removes the application: the command, the payload, the menu entry, the
# file types, the icons and the bundled typefaces. It deliberately leaves your
# **settings, recovery copies, saved templates and designs** where they are,
# and says where that is — an uninstall takes the application away, not your
# work.
set -euo pipefail
exec bash "$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)/install.sh" --uninstall "$@"

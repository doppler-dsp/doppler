#!/bin/sh
# uv-at-pin.sh -- let any installed uv run doppler's make targets.
#
#   sh scripts/uv-at-pin.sh <python> [<PATH separator>]
#
# Prints the directory to put first on PATH, holding the uv at doppler's pin,
# or nothing when the uv on PATH will do. The Makefile runs it at parse time.
#
# Why there is a pin: uv.lock's bytes depend on the uv that writes it
# (doppler#1940), so pyproject.toml's [tool.uv] required-version names one
# version, and any other uv refuses every command that reads the project. A
# contributor's uv comes from a package manager, winget above all, which
# installs the newest. So that uv is left alone, and the pinned one is kept
# beside it in the user's cache, one directory per version, for make only.
#
# The question is put to uv itself, not answered by parsing the pin a second
# time: `uv cache dir` reads the project settings and does nothing else (5 ms),
# and only uv's refusal over the version leads to a fetch.
#
# The fetch is the installed uv's own: `uv tool install` reads no project
# settings, so it is not refused. It builds the tool's venv on a Python, and
# uv downloads one when the box has none (#3824).
# install-uv-pin.sh is for a box with no uv to ask; it runs astral's
# installer, which needs `unzip` on Windows, and Git for Windows has none.
#
# <python> runs check_uv_pin.py, which reads the pin; it may be several words.
# <PATH separator> `;` says a native Windows make reads the answer, so it is
# spelled C:/... rather than /c/...
#
# A failed fetch prints its reason and no directory. The caller goes on with
# the uv it has, which then refuses by name. So does a fetch that leaves
# anything but the pin answering, and a cache that does: an empty file runs
# as an empty script, exits 0 and says nothing, so every `uv run` recipe would
# do nothing and pass. The directory is printed only after the uv in it has
# named the pin.
#
# A failed fetch exits 1, and the Makefile exports DP_UV_PIN_FAILED for the
# rest of the top-level make: offline, a fetch costs about 13 s before uv
# gives up, and every nested make would pay it again (#3824). Set, the fetch
# is not tried, and the caller goes on as after the failure it remembers.
set -eu

python=$1 separator=${2:-:}

command -v uv >/dev/null 2>&1 || exit 0
said=$(uv cache dir 2>&1 >/dev/null) || :
case $said in
*"equired uv version"*) ;;
*) exit 0 ;;
esac

if [ -n "${DP_UV_PIN_FAILED:-}" ]; then
    echo "make: the pinned uv could not be fetched earlier in this make;" \
        "not tried again" >&2
    exit 1
fi

# shellcheck disable=SC2086 # several words: "uv run --no-project python"
pin=$($python scripts/check_uv_pin.py --print-version)
pin=$(printf %s "$pin" | tr -d '\r')

cache=${XDG_CACHE_HOME:-}
if [ -z "$cache" ] && [ -n "${LOCALAPPDATA:-}" ] &&
    command -v cygpath >/dev/null 2>&1; then
    cache=$(cygpath -u "$LOCALAPPDATA")
fi
dir=${cache:-$HOME/.cache}/doppler/uv/$pin

version_of() { "$1" --version 2>/dev/null | awk '{print $2}'; }

got=$(version_of "$dir/uv")
if [ "$got" != "$pin" ]; then
    echo "make: doppler needs uv $pin, and the uv on PATH is" \
        "$(version_of uv). Fetching $pin into $dir; yours stays as it is." >&2
    to=$dir
    if command -v cygpath >/dev/null 2>&1; then to=$(cygpath -m "$dir"); fi
    UV_VERSION=$pin
    # --reinstall: --force alone keeps a tool whose receipt is satisfied, so
    # a damaged one (an empty uv, say) would be kept as it is. --no-cache:
    # uv hard-links what it installs from its cache, so the damage is in the
    # cache too, and a reinstall from it puts the same empty file back.
    UV_TOOL_DIR=$to/tool UV_TOOL_BIN_DIR=$to \
        uv tool install -q --force --reinstall --no-cache "uv==$UV_VERSION" \
        >&2 || {
        echo "make: uv $pin could not be fetched (uv's reason is above)" >&2
        exit 1
    }
    got=$(version_of "$dir/uv")
fi

if [ "$got" != "$pin" ]; then
    echo "make: the uv fetched into $dir answers '${got:-nothing}'" \
        "to --version, not $pin, so it is not used" >&2
    exit 1
fi

if [ "$separator" = ";" ]; then dir=$(cygpath -m "$dir"); fi
printf '%s\n' "$dir"

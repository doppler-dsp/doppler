#!/bin/sh
# msvc-make-env.sh -- the MSVC developer environment, as a makefile fragment.
#
#   sh scripts/msvc-make-env.sh scripts/msvc-env.sh x64 build/msvc-env.mk
#
# The Makefile runs this on Windows when no developer environment is loaded,
# and includes OUT, so `make` from a plain PowerShell finds clang-cl, cmake,
# ninja, the SDK and the linker (#3694). Success prints nothing; a failure
# prints its one line, which the Makefile shows to a target that compiles.
#
# ENV_SCRIPT is the vendored msvc-env.sh, which writes NAME=VALUE lines to
# the file $GITHUB_ENV names. That is the runner's interface and here it is a
# temporary file, so finding Visual Studio has one implementation.
#
# Called as `sh`, not `bash`: System32 has a bash.exe, which is WSL's. So
# this file is POSIX sh, and its test runs it under any. ENV_SCRIPT is bash,
# and runs only on Windows, where `sh` is Git's: bash under that name.
set -eu

env_script=$1 arch=$2 out=$3

tmp=$(mktemp -d) new=
trap 'rm -rf "$tmp"; [ -z "$new" ] || rm -f "$new"' EXIT

: >"$tmp/env"
if ! GITHUB_ENV="$tmp/env" sh "$env_script" "$arch" >"$tmp/log" 2>&1; then
    tail -n 1 "$tmp/log"
    exit 1
fi

# A value is taken literally: `$` is doubled, `#` would start a comment, and
# the empty $(_MSVC_END) keeps a trailing backslash (VCINSTALLDIR has one)
# from continuing the line. PATH is spelled the way make spells it, since
# `Path` would be a second variable.
#
# VCPKG_ROOT is left out: it names the copy bundled with Visual Studio, which
# cannot install a port by name and would replace the caller's own.
{
    printf '_MSVC_END :=\n_MSVC_HASH := \\#\n'
    sed -n \
        -e '/^VCPKG_ROOT=/d' \
        -e 's/^[Pp][Aa][Tt][Hh]=/PATH=/' \
        -e '/^[A-Za-z_][A-Za-z0-9_]*=/!d' \
        -e 's/\$/$$/g' \
        -e 's/#/$(_MSVC_HASH)/g' \
        -e 's/^\([^=]*\)=\(.*\)$/export \1 := \2$(_MSVC_END)/p' \
        "$tmp/env"
} >"$tmp/mk"
# Replaced only when it says something new. Every make that has no developer
# environment loaded comes through here, and OUT sits in BUILD_DIR, the
# working directory of most ctests: a rewrite with the same bytes during
# `make test` is a file the run wrote, and check_test_leaks.py fails it.
if cmp -s "$tmp/mk" "$out"; then exit 0; fi
# Through a temporary file BESIDE OUT, so that the replacement is a rename:
# the system temp directory may be another filesystem (tmpfs; %TEMP% against
# a clone on another drive), where mv is a copy, and a second make including
# OUT meanwhile reads it half-written (#3826). The rename leaves it the old
# file or the new one, never a part. Only a change gets here, so a run whose
# environment did not change still writes nothing in BUILD_DIR.
dir=$(dirname "$out")
mkdir -p "$dir"
new=$(mktemp "$dir/.msvc-env.mk.XXXXXX")
cat "$tmp/mk" >"$new"
mv -f "$new" "$out"

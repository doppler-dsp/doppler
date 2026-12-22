#!/bin/sh
# build-tree-arch.sh -- refuse a build tree configured for another machine.
#
#   sh scripts/build-tree-arch.sh arm64 "this machine" build [DIR...]
#
# On Windows the x64 and the ARM64 build share build/. A tree configured for
# one keeps its compiler and its objects when make asks for the other, and
# the first sign is the linker's "machine type x64 conflicts with arm64"
# (#3857). msvc-env-check runs this before anything compiles.
#
# What a tree is for is what CMake recorded when it tried the compiler, in
# CMakeFiles/<version>/CMakeCCompiler.cmake. That is there however the tree
# was configured: by make, by hand or in a developer prompt. A directory with
# no CMakeCache.txt was never configured, and passes. One that has the cache
# and not the record says nothing, which is not agreement, so it is refused.
#
# WANT is x64, arm64 or x86; FROM says who chose it, for the message.
set -eu

want=$1 from=$2
shift 2

# CMake's two names for a machine, in vcvarsall's words.
words() {
    tr '[:upper:]' '[:lower:]' \
        | sed -e 's/^aarch64$/arm64/' -e 's/^\(x86_64\|amd64\)$/x64/'
}
want=$(printf '%s\n' "$want" | words)

rc=0 seen=
for dir in "$@"; do
    case "$seen" in *"|$dir|"*) continue ;; esac
    seen="$seen|$dir|"
    cache=$dir/CMakeCache.txt
    [ -f "$cache" ] || continue
    # An upgraded CMake leaves its older directories beside the new one.
    version=$(tr -d '\r' <"$cache" \
        | sed -n 's/^CMAKE_CACHE_M[A-Z]*_VERSION:INTERNAL=//p;
                  s/^CMAKE_CACHE_PATCH_VERSION:INTERNAL=//p' \
        | paste -s -d . -)
    record=$dir/CMakeFiles/$version/CMakeCCompiler.cmake
    got=
    if [ -f "$record" ]; then
        for name in MSVC_C_ARCHITECTURE_ID CMAKE_C_COMPILER_ARCHITECTURE_ID
        do
            [ -n "$got" ] || got=$(tr -d '\r' <"$record" \
                | sed -n "s/^set($name \"*\([^\")]*\)\"*)\$/\1/p" | words)
        done
    fi
    [ "$got" != "$want" ] || continue
    rc=1
    # A loaded developer environment decides whatever MSVC_ARCH says.
    case $from in
        MSVC_ARCH | "this machine")
            keep="pass MSVC_ARCH=$got to keep building for $got." ;;
        *) keep="use the one for $got." ;;
    esac
    if [ -n "$got" ]; then
        why="$dir/ was configured for $got, and this build is for $want"
        why="$why (from $from): remove it with 'make clean', or $keep"
    else
        why="$dir/ is configured, but $record, where CMake records what for,"
        why="$why does not say: remove it with 'make clean', and make"
        why="$why builds it again for $want (from $from)."
    fi
    echo "msvc-env-check: $why" >&2
done
exit $rc

#!/usr/bin/env bash
# package-smoke-image.sh -- runs INSIDE the package smoke's AlmaLinux image (make
# package-smoke-image), before the image is pushed: the toolchain that
# linux-package-smoke.sh needs is installed and works with no network, and the
# distro is the floor the packages claim (glibc 2.28).
set -euo pipefail
die() { echo "FAIL: $*" >&2; exit 1; }

glibc="$(getconf GNU_LIBC_VERSION)"
[ "$glibc" = "glibc 2.28" ] || die "the image is $glibc, not the 2.28 floor"
command -v pkg-config >/dev/null || die "no pkg-config"
rpm -q ftxui-devel >/dev/null || die "no ftxui-devel, for the 415 TUI's check"

work="$(mktemp -d)"
cat >"$work/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.16)
project(smoke C CXX)
add_executable(c c.c)
add_executable(cxx cxx.cc)
EOF
echo '#include <stdio.h>
int main (void) { return puts ("c") < 0; }' >"$work/c.c"
echo '#include <iostream>
int main () { std::cout << "c++\n"; }' >"$work/cxx.cc"
cmake -S "$work" -B "$work/b" -G "Unix Makefiles" >"$work/log" 2>&1 \
    && cmake --build "$work/b" >>"$work/log" 2>&1 \
    || { cat "$work/log" >&2; die "a C and C++ project did not build"; }
[ "$("$work/b/c")" = c ] && [ "$("$work/b/cxx")" = "c++" ] \
    || die "a built program did not run"
echo "package-smoke-image: OK -- $glibc, $(cc --version | sed -n 1p), offline"

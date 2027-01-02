cmake_minimum_required(VERSION 3.16)
project(doppler VERSION 0.96.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Feature-test macros go on the COMPILE LINE, never in a header (doppler#986).
#
# glibc's features.h latches the feature set on its FIRST inclusion, so a
# `#define _GNU_SOURCE` inside a header is a no-op whenever anything reached
# libc before that header did. buffer.h carried one at its own line 51 and it
# was inert in exactly that way -- measured directly: after `#include
# <stdio.h>` then `#include "buffer/buffer.h"`, `__USE_GNU` is NOT defined.
#
# It looked like it worked because CMAKE_C_EXTENSIONS defaults ON, so this
# builds as -std=gnu99 and _DEFAULT_SOURCE already declares the syscall() and
# ftruncate() buffer.h calls. Under a strict -std=c99 the same file compiles
# or does not COMPILE ACCORDING TO INCLUDE ORDER ALONE, and native/inc is
# installed wholesale -- a downstream picks its own order and its own dialect.
#
# Defined for every target here, which is the only place the ordering is
# guaranteed. `scripts/check_installed_headers.py` keeps a header from
# growing one back.
#
# Named ONCE, because it has three consumers and they drifted: this build, the
# exported target (doppler#986) and doppler.pc. The third was never given it,
# so `find_package` compiled the installed headers and `pkg-config --cflags`
# did not -- 33 of 159 of them, at a strict -std=c99 on glibc 2.28, the
# umbrella doppler.h included (doppler#1451). A .pc file cannot hold a
# generator expression, so the platform is resolved here, at configure time;
# CMAKE_SYSTEM_NAME is the TARGET system, so a cross build names the right one.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(DOPPLER_FEATURE_DEF _GNU_SOURCE)
elseif(APPLE)
    set(DOPPLER_FEATURE_DEF _DARWIN_C_SOURCE) # MAP_ANON
elseif(WIN32)
    # M_PI and friends, for the same reason and with the same ordering
    # requirement: the UCRT's <math.h> defines them only when this was set
    # before its first inclusion. Installed headers use them in inline code
    # (util's sinc, costas), so the CONSUMER needs it too, not just this
    # build.
    set(DOPPLER_FEATURE_DEF _USE_MATH_DEFINES)
else()
    set(DOPPLER_FEATURE_DEF "")
endif()
set(DOPPLER_PC_FEATURE_CFLAGS "")
if(DOPPLER_FEATURE_DEF)
    add_compile_definitions(${DOPPLER_FEATURE_DEF})
    set(DOPPLER_PC_FEATURE_CFLAGS " -D${DOPPLER_FEATURE_DEF}")
endif()

# doppler is pure C: every first-party source is C99 and the core libdoppler
# links -lm and -lpthread.  The vendored nats.c (the optional libdoppler_stream
# component's transport) is also pure C, so the whole build needs only a C
# compiler — the top-level project declares no CXX.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Always emit build/compile_commands.json so clangd/IDEs resolve include paths
# and feature-macro defines (Python, NumPy, vendored cJSON, _POSIX sources).
# Symlink it from the repo root once: `ln -s build/compile_commands.json .`
# (the file is gitignored). Without this a stale or absent DB makes clangd
# report bogus "file not found" / "unknown type" errors for those headers.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Build type — DEFAULT TO OPTIMISED, because empty means -O0, not -O2.
#
# CMake leaves CMAKE_BUILD_TYPE empty unless the caller sets one, and an empty
# type contributes NO -O flag at all: a bare `cmake -B build` — the command the
# README, CLAUDE.md and the C-API docs all document — builds the entire DSP
# library unoptimised. `make` (which passes -DCMAKE_BUILD_TYPE=$(BUILD_TYPE))
# and the release workflow were always explicit, so only the hand-typed
# configure was affected; it silently produced scalar, stack-spilled code and
# invalidated any benchmark run against it.
#
# Multi-config generators (Ninja Multi-Config, Visual Studio, Xcode) choose the
# configuration at BUILD time, so they are left alone.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING
        "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
    message(STATUS
        "CMAKE_BUILD_TYPE was not set — defaulting to Release. "
        "Configure with -DCMAKE_BUILD_TYPE=Debug for an unoptimised build.")
endif()
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
    Debug Release RelWithDebInfo MinSizeRel)

option(ENABLE_SIMD "Enable SIMD / fast-math flags" ON)

# -march policy — DISTRIBUTION SAFETY IS THE DEFAULT.
#
# A distributed wheel must run on any user's CPU, not the build host's.
# -march=native bakes in whatever ISA the build machine happened to have
# (e.g. AVX-512 on a CI runner) and then raises SIGILL ("Illegal
# instruction") on older hardware that lacks it.  So the DEFAULT build
# targets a portable baseline, and -march=native is strictly OPT-IN:
#
#   default (any build, incl. every release/wheel path):
#       x86_64  -> -march=x86-64-v2  (SSE4.2, ~2009+; the manylinux baseline)
#       other   -> compiler default  (no -march; never the host's native ISA)
#   -DDOPPLER_NATIVE=ON (local dev/bench only; see `make blazing`):
#       -march=native  — MUST NOT reach a published wheel.
#
# Correctness no longer depends on any CI tool exporting an env var: the
# safe path is the default, speed is the thing you ask for.
option(DOPPLER_NATIVE
       "Tune for the build host CPU (-march=native). Local dev/bench ONLY — never for distributed wheels." OFF)
# The GCC-style SIMD flags below are for gcc and clang. Windows builds with
# clang (GNU driver), which takes them as-is, or clang-cl, which sets MSVC and
# gets the same flags from the clang-cl block further down instead. MSVC's
# own cl.exe cannot build doppler at all (no C99 `_Complex`; dp_complex.h
# `#error`s), so there is no `/arch:` branch. No build turns AVX2 on by
# default: it would SIGILL on pre-2013 CPUs.
# Supported toolchains per platform: docs/install/source.md.
if(ENABLE_SIMD AND NOT MSVC)
    if(DOPPLER_NATIVE)
        add_compile_options(-march=native)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
            # Cap vectors at 256 bits even when -march=native enables AVX-512.
            # 256 is the x86 throughput sweet spot: it sidesteps AVX-512
            # frequency downclocking (Intel) and the double-pumped-512 penalty
            # (AMD Zen 4/5 mobile, e.g. Strix Point), where forcing 512-bit
            # vectors measured *slower* than SSE4.2 on complex-float DSP
            # kernels — while still using AVX-512's extra registers/encodings.
            add_compile_options(-mprefer-vector-width=256)
        endif()
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        # x86-64-v2 (SSE4.2) is the preferred portable baseline, but the
        # microarch-level name only exists in GCC >= 11 / Clang >= 12.
        # Older toolchains (e.g. Debian 10's GCC 8) reject it, so probe
        # and fall back to the plain x86-64 baseline, which builds
        # everywhere and is equally portable.
        include(CheckCCompilerFlag)
        check_c_compiler_flag("-march=x86-64-v2" _doppler_have_v2)
        if(_doppler_have_v2)
            add_compile_options(-march=x86-64-v2)
        else()
            add_compile_options(-march=x86-64)
        endif()
    endif()
    # -fno-finite-math-only: bare -ffast-math makes GCC emit calls to
    # glibc's __*_finite aliases (e.g. __exp_finite), removed in
    # glibc 2.31 — a wheel built in the old-glibc manylinux image
    # then fails to load (undefined symbol) on modern Linux.
    # Disabling the finite-only assumption keeps every other
    # fast-math optimisation.
    add_compile_options(-ffast-math -fno-finite-math-only)
endif()

# clang-cl gets the same numeric policy -- and on this toolchain it is not
# optional, because it decides whether the library LINKS.
#
# The block above is `NOT MSVC`, and CMake sets MSVC for clang-cl, so none of
# it ever reached a Windows build. Without a complex-range relaxation clang
# lowers `double _Complex` multiply and divide (and the float ones) to calls
# into compiler-rt -- __muldc3, __divdc3, __mulsc3 -- to get C99 Annex G's
# inf/NaN corner cases right. On POSIX libgcc or compiler-rt answers those
# calls silently. The MSVC link has neither, so lld-link stops on
# `undefined symbol: __muldc3` (correlator_core.c's `ph *= step`), after every
# object has compiled. Measured with clang-cl 22 on x86_64 and i686: either
# flag below removes all three helpers; no flag leaves all three.
#
# Spelled /clang:, because clang-cl IGNORES a bare -ffast-math with only an
# `unknown argument` warning -- lifting the line above out of its guard would
# have looked like a fix and changed nothing. And MSVC's own cl.exe would
# reject /clang:, hence the compiler-ID test.
#
# ENABLE_SIMD=OFF still needs the complex lowering inlined, or it does not
# link; -fcx-limited-range is the narrowest flag that does that, leaving the
# rest of the IEEE semantics the option exists to keep.
if(MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
    if(ENABLE_SIMD)
        add_compile_options(/clang:-ffast-math /clang:-fno-finite-math-only)
        # The x64 baseline of every other build (above). Without it the
        # compiler has only SSE2, the resampler's SSSE3 kernel is compiled
        # out, and the async DSSS pool runs at half its speed on Linux
        # (doppler#4211). The compiler's own target decides, not
        # CMAKE_SYSTEM_PROCESSOR, which names the host in a cross build.
        if(CMAKE_C_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
            add_compile_options(/clang:-march=x86-64-v2)
        endif()
    else()
        add_compile_options(/clang:-fcx-limited-range)
    endif()
endif()

# Ahead of every target and of vendor/: a Clang pass that makes wrong code is
# turned off (doppler#4318).
include(cmake/dp_clang_dfa_switch.cmake)

# The baseline is asked of the compiler, with the options set above, because
# a build without it is correct and only slow: Windows x64 shipped so until
# doppler#4211. Every configure asks, so a wheel and a C package are held to
# it as the tests are. Exempt: DOPPLER_NATIVE, whose level is the host's, and
# a compiler too old to know the level's name (above).
if(ENABLE_SIMD AND NOT DOPPLER_NATIVE
   AND NOT (DEFINED _doppler_have_v2 AND NOT _doppler_have_v2))
    include(CheckCSourceCompiles)
    get_directory_property(CMAKE_REQUIRED_FLAGS COMPILE_OPTIONS)
    string(REPLACE ";" " " CMAKE_REQUIRED_FLAGS "${CMAKE_REQUIRED_FLAGS}")
    # Asked again when the options change, not read from the cache.
    if(NOT "${CMAKE_REQUIRED_FLAGS}" STREQUAL "${DOPPLER_X64_BASELINE_FLAGS}")
        unset(DOPPLER_X64_BASELINE CACHE)
        set(DOPPLER_X64_BASELINE_FLAGS "${CMAKE_REQUIRED_FLAGS}"
            CACHE INTERNAL "The options DOPPLER_X64_BASELINE was asked with")
    endif()
    check_c_source_compiles("
#if defined(__x86_64__) || defined(_M_X64)
#if !defined(__SSSE3__) || !defined(__SSE4_2__)
#error x86-64 without the x86-64-v2 baseline
#endif
#endif
int main (void) { return 0; }" DOPPLER_X64_BASELINE)
    unset(CMAKE_REQUIRED_FLAGS)
    if(NOT DOPPLER_X64_BASELINE)
        message(FATAL_ERROR
            "doppler: this compiler builds x86-64 without SSE4.2, the "
            "x86-64-v2 baseline every released binary has (doppler#4211). "
            "Pass -march=x86-64-v2, or -DENABLE_SIMD=OFF for a build "
            "without it.")
    endif()
endif()

# A printf-family argument that does not match its conversion is undefined
# behaviour that reads right on one ABI and wrong on another: an `unsigned`
# passed to `%zu` printed the right index on Linux x86-64 (the 32-bit value
# arrives zero-extended) and garbage on Windows x64, where va_arg reads 8
# bytes (doppler#1741, the scene reader's path messages). The compiler sees
# it -- this tree compiled with no -Wformat at all, which is how it shipped.
# An ERROR, not a warning, so it cannot be read past; at adoption the tree
# had zero, so nothing needed a carve-out. One class of #1664's
# -Wall -Wextra -Werror, landed early. Every target below inherits it: the
# library, tests, examples and the Python extensions alike.
if(MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
    add_compile_options(/clang:-Werror=format)
elseif(NOT MSVC)
    add_compile_options(-Werror=format)
endif()

# GCC-style flags per target or per source file, spelled for clang-cl too:
# dp_gnu_compile_options() and dp_gnu_source_options(), in
# cmake/dp_gnu_flags.cmake.
include(cmake/dp_gnu_flags.cmake)

# A test this configuration cannot run is registered as a reported skip,
# dp_test_not_here(<name> <reason>), never left out (#3821).
include(cmake/dp_test_skip.cmake)

# ON in every configure the Makefile runs for a suite (build, pyext,
# coverage, the sanitizers, warnings-check): a tool a test needs that does
# not run -- Python, for wfmgen_flag_matrix -- then fails the configure
# instead of turning into a skip, so a make-driven job cannot pass without
# the test. OFF for a bare cmake (a package recipe, a consumer build), which
# gets the skip, with its reason (#3821).
option(DP_REQUIRE_TEST_TOOLS
       "Fail the configure when a tool a test needs does not run" OFF)

# M_PI and friends are NOT in standard C, and the UCRT is the platform that
# says so: <math.h> defines them only when _USE_MATH_DEFINES was set BEFORE it
# was first included. glibc and Apple libc expose them under their default
# feature sets, which is why this never came up until a Windows build reached
# `error: use of undeclared identifier 'M_PI'`. It is a compile definition,
# not a header #define, for the ordering reason above, and it is declared
# once, as DOPPLER_FEATURE_DEF: a consumer compiling the installed headers
# needs it as much as this build does.
if(WIN32)
    # _USE_MATH_DEFINES is DOPPLER_FEATURE_DEF on Windows (top of file), so
    # it reaches this build, the exported target and doppler.pc from one
    # declaration.
    # The MSVC CRT deprecates two classes of perfectly portable C, and says so
    # on every use: the "secure" _s alternatives (fopen, strcpy, strncpy,
    # fscanf, localtime -> fopen_s, ...) and the POSIX spellings of functions
    # it ships under an underscore (strdup, getpid, dup -> _strdup, ...).
    # Neither is a defect here -- doppler is portable C99 and the _s functions
    # are not -- but a first Windows build emitted dozens of them, burying the
    # diagnostics that were real. Silenced once, at the root, which also
    # reaches the vendored jm_bench.h without a private edit to it.
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
endif()

# Source-based code coverage (clang only) — driven by `make coverage`; see
# docs/dev/coverage.md. Instruments every first-party C object exactly once.
# Because the same <obj>_core OBJECT libraries are linked into the C tests, the
# Python .so, AND libdoppler.a (Rust), a single instrumented build lets all
# three harnesses emit .profraw that merge into one report attributed back to
# the hand-written _core.c. OFF by default and never in a release/wheel build.
option(DOPPLER_COVERAGE
       "Instrument with clang source-based coverage (dev/CI only)" OFF)
if(DOPPLER_COVERAGE)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR
            "DOPPLER_COVERAGE=ON needs clang (CMAKE_C_COMPILER_ID is "
            "${CMAKE_C_COMPILER_ID}); reconfigure with -DCMAKE_C_COMPILER=clang.")
    endif()
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate -fcoverage-mapping)
endif()

option(BUILD_PYTHON "Build Python C extensions" OFF)

# Python.h asks the linker for python3xx_d.lib as soon as _DEBUG is defined,
# and CMake's Debug defines it by picking the debug C runtime. Only a debug
# build of Python has that library, so every configuration takes the runtime
# an ordinary Python uses.
if(MSVC AND BUILD_PYTHON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

if(BUILD_PYTHON)
    find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module NumPy)
endif()

# Where built Python .so modules are placed (the importable package dir).
# Overridable so an instrumented coverage build can stage the .so into a throw-
# away package tree instead of clobbering the dev's working src/doppler/ .so.
set(PYTHON_PACKAGE_DIR "${CMAKE_SOURCE_DIR}/src/doppler"
    CACHE PATH "Destination for built Python extension modules")

# Stamp PROJECT_VERSION into doppler/version.h at configure time.
configure_file(
    native/inc/doppler/version.h.in
    ${CMAKE_BINARY_DIR}/native/inc/doppler/version.h
    @ONLY)

# Combined C library — shared + static, no Python dependency.
# Component OBJECT libraries are wired in via target_sources below.
# dp_interrupt is core, not a component: the ring buffer and the file writer
# consult the same flag as the NATS wait, and both exist in a build with no
# stream component at all. An OBJECT library rather than a plain source
# because stream_core_obj is embedded as raw objects into targets that never
# link the core archive -- test_stream_nats_core, bench_stream, wfmgen -- so
# those need the objects too, not a link edge to a library they do not use.
add_library(dp_interrupt_obj OBJECT native/src/dp_interrupt.c)
target_include_directories(dp_interrupt_obj PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
    $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/native/inc>)
set_target_properties(dp_interrupt_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
# dp_once is core for the same kind of reason (doppler#2328): the AWGN, LO
# and CCSDS components each build a table under it, so it cannot belong to
# any one of them. Folded into both libraries here, as objects; the
# components reach it through dp_once_core below.
add_library(dp_once_obj OBJECT native/src/dp_once.c)
target_include_directories(dp_once_obj PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
    $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/native/inc>)
set_target_properties(dp_once_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(doppler_lib SHARED native/src/doppler_lib.c
    $<TARGET_OBJECTS:dp_interrupt_obj> $<TARGET_OBJECTS:dp_once_obj>)
add_library(doppler_lib_static STATIC native/src/doppler_lib.c
    $<TARGET_OBJECTS:dp_interrupt_obj> $<TARGET_OBJECTS:dp_once_obj>)
# The vendored code libdoppler.a embeds (cJSON, pffft, pocketfft) is respelled
# dp__v_* after the archive is built (#1565): a consumer that links its own
# cJSON would otherwise fail at its link on duplicate definitions. GNU objcopy
# where the toolchain has one; llvm-objcopy otherwise (macOS has neither by
# default -- prefix_vendored.cmake then warns and leaves the archive as is).
if(CMAKE_OBJCOPY)
    set(DP_SYMBOL_OBJCOPY "${CMAKE_OBJCOPY}")
else()
    find_program(DP_SYMBOL_OBJCOPY NAMES llvm-objcopy)
endif()
if(NOT WIN32)
    add_custom_command(TARGET doppler_lib_static POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DARCHIVE=$<TARGET_FILE:doppler_lib_static>
            -DCOMPILE_DB=${CMAKE_BINARY_DIR}/compile_commands.json
            -DNM=${CMAKE_NM} -DAR=${CMAKE_AR} -DRANLIB=${CMAKE_RANLIB}
            -DOBJCOPY=${DP_SYMBOL_OBJCOPY}
            -P ${CMAKE_SOURCE_DIR}/cmake/prefix_vendored.cmake
        COMMENT "Respelling vendored symbols dp__v_* in libdoppler.a"
        VERBATIM)
endif()
foreach(_t doppler_lib doppler_lib_static)
    target_include_directories(${_t} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/native/inc>
        $<INSTALL_INTERFACE:include>)
    # The feature-test macro travels with the TARGET, so a downstream that
    # links doppler gets it on its own compile line without reading a note
    # (doppler#986). buffer.h is installed and calls syscall()/ftruncate();
    # it used to define _GNU_SOURCE itself, which is a no-op for any
    # translation unit that reached libc first -- so the requirement was
    # real, undocumented, and silently unmet. PUBLIC, not PRIVATE: it is the
    # CONSUMER's compile line that needs it, since the header is theirs to
    # include.
    target_compile_definitions(${_t} PUBLIC ${DOPPLER_FEATURE_DEF})
    set_target_properties(${_t} PROPERTIES OUTPUT_NAME doppler)
endforeach()
# One OUTPUT_NAME for both is unambiguous everywhere doppler ships and
# ambiguous on Windows. A SHARED library there produces `doppler.dll` PLUS an
# import library `doppler.lib`, and the STATIC library is `doppler.lib` too --
# two rules generating one path, which ninja refuses outright:
#
#     ninja: error: build.ninja:154: multiple rules generate doppler.lib
#
# On Linux and macOS the suffixes differ (`libdoppler.so` vs `libdoppler.a`),
# so the collision cannot arise and the shared name reads as deliberate. It is
# renamed only where it has to be: nothing that ships is affected, since
# Windows publishes no artifacts (.github/workflows/windows.yml builds and
# tests, non-binding), and EXPORT_NAME below is untouched, so
# `doppler::doppler` and `doppler::doppler-static` are the same on every
# platform.
if(WIN32)
    set_target_properties(doppler_lib_static PROPERTIES
                          OUTPUT_NAME doppler_static)
endif()
# Export both libs under obvious target names: `doppler::doppler` (shared) and
# `doppler::doppler-static`. Both go through install(EXPORT) below, so CMake
# generates fully relocatable imported targets (no hand-rolled paths in the
# package config). The objects each archive folds in (pocketfft, wfmcompose)
# are baked into the .a/.so via target_sources — they are NOT export-time
# dependencies, so the static lib exports cleanly; its interface deps are m
# and Threads — pocketfft is pure C99 and the networking/stream layer is split
# into the optional libdoppler_stream component.
set_target_properties(doppler_lib PROPERTIES EXPORT_NAME doppler)
# The ABI version. Without one the SONAME is the bare `libdoppler.so`, so a
# consumer linked against one minor records NEEDED libdoppler.so and an upgrade
# to the next swaps the ABI underneath it with nothing to object -- and the
# ABI does move, because the public headers expose the state structs
# (doppler#1407).
#
# MAJOR.MINOR while doppler is 0.x: every minor is honestly its own ABI, and
# a patch release must not break one. At 1.0 this becomes MAJOR, earned by an
# ABI-diff gate rather than asserted. Derived from PROJECT_VERSION, so it is
# not a version site. `abi-check` asserts the SONAME that results.
#
#   libdoppler.so -> libdoppler.so.X.Y -> libdoppler.so.X.Y.Z
#
# (Spelled X.Y.Z on purpose: this file is a version site, and a literal here is
# bumped by nothing -- `make lint-version-literals`.)
#
# Not on Windows: a DLL has no SONAME, and VERSION there only stamps the
# image header.
set(DOPPLER_SOVERSION "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
if(NOT WIN32)
    set_target_properties(doppler_lib PROPERTIES
        VERSION   ${PROJECT_VERSION}
        SOVERSION ${DOPPLER_SOVERSION})
endif()
# A shared library exports what the public headers promise and nothing else
# (doppler#1164). It used to export every symbol with external linkage --
# 1658 on Linux, among them all of vendored cJSON and PFFFT under their own
# names, so a program that linked its own cJSON had the loader bind ONE copy
# for both libraries and doppler called the program's parser
# (`make vendored-collision-check` measured it). The static archives answer
# the same collision by respelling (prefix_vendored.cmake, #1565); a shared
# library answers it by not exporting the name at all.
#
# The headers are the one declaration of "public": scripts/
# gen_public_symbols.py reads native/inc/** into cmake/public-symbols.txt
# (committed, so a tarball build needs no Python; `make lint` holds it to the
# headers), and cmake/export_list.cmake intersects that with what the
# library's own archive defines -- the same objects -- into the linker's
# export file: a version script on ELF, an -exported_symbols_list on macOS, a
# .def on Windows. `make export-check` holds the built library to the headers
# in both directions.
#
# On Windows the .def replaces WINDOWS_EXPORT_ALL_SYMBOLS. A DLL exports
# nothing unless told to (doppler's headers carry no __declspec), which is why
# that was on: without it every consumer failed on `undefined symbol:
# dp_lo_create` (package-c-smoke's first Windows run). The list says the same
# thing, minus everything that is not API. With no nm to read the archive the
# old behaviour stays, loudly.
if(CMAKE_NM)
    set(DP_EXPORT_NM "${CMAKE_NM}")
else()
    find_program(DP_EXPORT_NM NAMES llvm-nm nm)
endif()
function(dp_export_public shared static)
    if(APPLE)
        set(_fmt darwin)
        set(_ext exp)
    elseif(WIN32)
        set(_fmt def)
        set(_ext def)
    else()
        set(_fmt gnu)
        set(_ext map)
    endif()
    if(NOT DP_EXPORT_NM)
        message(WARNING "doppler: no nm -- ${shared} exports every symbol "
                        "(doppler#1164)")
        set_target_properties(${shared} PROPERTIES
            WINDOWS_EXPORT_ALL_SYMBOLS ON)
        return()
    endif()
    set(_out "${CMAKE_BINARY_DIR}/${shared}.${_ext}")
    set(_public "${CMAKE_SOURCE_DIR}/cmake/public-symbols.txt")
    add_custom_command(OUTPUT "${_out}"
        COMMAND ${CMAKE_COMMAND}
            -DARCHIVE=$<TARGET_FILE:${static}>
            -DNM=${DP_EXPORT_NM} -DPUBLIC=${_public}
            -DFORMAT=${_fmt} -DOUT=${_out}
            -P ${CMAKE_SOURCE_DIR}/cmake/export_list.cmake
        DEPENDS ${static} "${_public}"
                "${CMAKE_SOURCE_DIR}/cmake/export_list.cmake"
        COMMENT "Writing ${shared}'s export list from the public headers"
        VERBATIM)
    add_custom_target(${shared}_exports DEPENDS "${_out}")
    add_dependencies(${shared} ${shared}_exports)
    set_property(TARGET ${shared} APPEND PROPERTY LINK_DEPENDS "${_out}")
    if(_fmt STREQUAL "gnu")
        target_link_options(${shared} PRIVATE
            "LINKER:--version-script=${_out}")
    elseif(_fmt STREQUAL "darwin")
        target_link_options(${shared} PRIVATE
            "LINKER:-exported_symbols_list,${_out}")
    else()
        target_sources(${shared} PRIVATE "${_out}")
    endif()
endfunction()
dp_export_public(doppler_lib doppler_lib_static)
set_target_properties(doppler_lib_static PROPERTIES EXPORT_NAME doppler-static)
# pocketfft (pure C99) is compiled into fft_core, which is folded into both libs
# below with every other component — so no separate pocketfft target to wire here.
# The core is pure C and links -lm and -lpthread (the stream layer lives in
# the optional libdoppler_stream component below).
#
# Threads::Threads is PUBLIC on the ARCHIVE and must stay that way. A component
# that needs pthread carries it PUBLIC on its own target (wfm_compose_core
# for dp_parallel, the acq and stream cores), but every component
# is folded in here as $<TARGET_OBJECTS:...> — objects, not a link edge — and
# that drops the usage requirement on the floor. Nothing else re-stated it, so
# the archive's link interface carried no pthread and a consumer that pulled a
# pthread-using member out of libdoppler.a failed to link: on glibc < 2.34
# pthread is a separate library, so `native/examples/ccsds_link_demo` died on
# `undefined reference to pthread_once` in CI's Debian 10 job while every
# glibc >= 2.34 box linked it clean, pthread being folded into libc there.
find_package(Threads REQUIRED)

# dp_once as a link edge, for the components: awgn_core, lo_core and
# ccsds_tm_core link it PUBLIC (awgn_extra.cmake, lo_extra.cmake, ccsds_tm's
# CMakeLists), so every test, bench and extension module that links one of
# them links dp_once and the -pthread `pthread_once` needs on glibc < 2.34.
# STATIC rather than the OBJECT library itself: an object library's objects
# reach only the target that names it, not that target's consumers.
add_library(dp_once_core STATIC $<TARGET_OBJECTS:dp_once_obj>)
target_link_libraries(dp_once_core PUBLIC Threads::Threads)
set_target_properties(dp_once_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
# dp_interrupt likewise, for a component whose wait asks it: the composer's
# data sources wait for a pipe. A target that also names dp_interrupt_obj
# takes nothing from the archive.
add_library(dp_interrupt_core STATIC $<TARGET_OBJECTS:dp_interrupt_obj>)
target_link_libraries(dp_interrupt_core PUBLIC Threads::Threads)
set_target_properties(dp_interrupt_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The NATS stream layer (libdoppler_stream, doppler.stream, StreamSink) builds
# wherever the vendored nats.c does. On Windows that is an MSVC-style
# compiler: nats.c's own CMake adds `/W4 /wd4100 ...` for every WIN32 build,
# which clang-cl accepts and the GNU `clang` driver reads as file names. So
# clang-cl -- the binding, published Windows build -- gets the stream layer,
# and GNU-driver clang on Windows (windows.yml's reference leg) does not (#1575).
if(WIN32 AND NOT MSVC)
    set(DP_WITH_STREAM OFF)
else()
    set(DP_WITH_STREAM ON)
endif()
# The reason every stream test reports when it is skipped, written once.
set(DP_STREAM_OFF_WHY
    "DP_WITH_STREAM is OFF: this is Windows with the GNU clang driver, \
which cannot build the vendored nats.c (its CMake adds MSVC-style /W4 flags \
to every WIN32 build), so the NATS stream layer this test links is not \
built (#1575)")

# libm is a separate library on POSIX and part of the UCRT on Windows, where
# a bare `m` resolves to nothing and the link dies on `could not open
# 'm.lib'`. `find_library` answers WHETHER there is one; the link item is
# still the NAME `m`, never the path it found.
#
# The path is the build machine's, and doppler_lib_static's PUBLIC link
# interface is exported into the installed doppler-targets.cmake. v0.51.0
# shipped `/usr/lib64/libm.so` there -- where the manylinux container keeps it
# -- so every CMake consumer of doppler::doppler-static on Debian or Ubuntu
# failed with `No rule to make target '/usr/lib64/libm.so'`, caught by the
# post-release C smoke. v0.50.0 exported `m`. A name resolves on the
# consumer's machine; a path only on the one that built the tarball.
#
# The probe has its own cache name so a build tree configured before this
# cannot keep the old path in DP_MATH_LIBRARY's cache entry.
find_library(DP_MATH_LIBRARY_PROBE m)
if(DP_MATH_LIBRARY_PROBE)
    set(DP_MATH_LIBRARY m)
else()
    set(DP_MATH_LIBRARY "")
endif()

# PUBLIC on the SHARED library too, which is unusual and deliberate
# (doppler#1450). A shared library's own dependencies are normally PRIVATE:
# the consumer never names them. But doppler's headers DEFINE code -- every
# step() is forced inline, dp_thread.h and the ring buffer are header-only --
# so `fminf` and `pthread_join` are undefined symbols in the CONSUMER's object,
# and ld has not resolved those through a dependency's NEEDED entries since
# binutils 2.22. libm and threads are part of the link INTERFACE. Measured on
# published packages: an inline dp_agc_step() failed to link on almalinux:8 and
# debian:stable, dp_thread.h on almalinux:8 (glibc < 2.34).
target_link_libraries(doppler_lib        PUBLIC  ${DP_MATH_LIBRARY} Threads::Threads)
target_link_libraries(doppler_lib_static PUBLIC  ${DP_MATH_LIBRARY} Threads::Threads)

# The core ships weak no-op stubs for the dp_wfm_stream_sink_* symbols wfmgen
# uses (native/src/wfm/wfm_sink_stub.c, folded in via the wfmcompose subdir),
# so the core is self-contained and needs no per-platform linker flags;
# linking libdoppler_stream supplies the strong overrides.

enable_testing()

# ── Components (add_subdirectory lines appended here by just-makeit) ──────────
add_subdirectory(native/src/hbdecim)
add_subdirectory(native/src/resamp)
add_subdirectory(native/src/wfmcompose)
add_subdirectory(native/src/ccsds_tm)
add_subdirectory(native/src/ccsds_415)
add_subdirectory(native/src/conv)
add_subdirectory(native/src/rs)
add_subdirectory(native/src/bch)
add_subdirectory(native/src/ccsds_tc)
add_subdirectory(native/src/dp_live)
add_subdirectory(native/src/frame_reader)
add_subdirectory(native/src/frame)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:frame_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:frame_core>)
add_subdirectory(native/src/gold)
add_subdirectory(native/src/wfm_synth)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_dsp_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_dsp_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_synth_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_synth_core>)
add_subdirectory(native/src/pn)
add_subdirectory(native/src/mpsk_receiver)
add_subdirectory(native/src/carrier_nda)
add_subdirectory(native/src/carrier_mpsk)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:carrier_mpsk_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:carrier_mpsk_core>)
add_subdirectory(native/src/ratesync)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ratesync_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ratesync_core>)
add_subdirectory(native/src/symsync)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:symsync_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:symsync_core>)
add_subdirectory(native/src/dll)
add_subdirectory(native/src/costas)
add_subdirectory(native/src/state_filter_kalman)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:state_filter_kalman_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:state_filter_kalman_core>)
add_subdirectory(native/src/state_filter)
add_subdirectory(native/src/loop_filter)
add_subdirectory(native/src/dp_event_log)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_writer_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_writer_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_event_log_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_event_log_core>)
add_subdirectory(native/src/dp_tlm_capture)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:timing_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:timing_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_tlm_capture_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_tlm_capture_core>)
add_subdirectory(native/src/dp_tlm)
add_subdirectory(native/src/spectrogram)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:spectrogram_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:spectrogram_core>)
add_subdirectory(native/src/psd)
add_subdirectory(native/src/fft2d)
add_subdirectory(native/src/fft)
add_subdirectory(native/src/awgn)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:awgn_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:awgn_core>)
add_subdirectory(native/src/lo)
add_subdirectory(native/src/nco)
add_subdirectory(native/src/hbdecim_q15)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:hbdecim_q15_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:hbdecim_q15_core>)
add_subdirectory(native/src/farrow)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:farrow_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:farrow_core>)
add_subdirectory(native/src/RateConverter)
add_subdirectory(native/src/cic)
add_subdirectory(native/src/HalfbandDecimatorR2C)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:HalfbandDecimatorR2C_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:HalfbandDecimatorR2C_core>)
add_subdirectory(native/src/HalfbandDecimator)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:HalfbandDecimator_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:HalfbandDecimator_core>)
add_subdirectory(native/src/Resampler)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:Resampler_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:Resampler_core>)
add_subdirectory(native/src/imdmeas)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:imdmeas_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:imdmeas_core>)
add_subdirectory(native/src/nprmeas)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:nprmeas_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:nprmeas_core>)
add_subdirectory(native/src/tonemeas)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:tonemeas_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:tonemeas_core>)
add_subdirectory(native/src/dp_interrupt_guard)
add_subdirectory(native/src/interp_table)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:interp_table_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:interp_table_core>)
add_subdirectory(native/src/doppler_channel)
add_subdirectory(native/src/boxcar)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:boxcar_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:boxcar_core>)
add_subdirectory(native/src/fir)
add_subdirectory(native/src/ppe)
add_subdirectory(native/src/timing_est)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:nco_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:nco_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:timing_est_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:timing_est_core>)
add_subdirectory(native/src/dsss_burst_receiver)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dsss_burst_receiver_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dsss_burst_receiver_core>)
add_subdirectory(native/src/async_dsss_pool)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:async_dsss_pool_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:async_dsss_pool_core>)
add_subdirectory(native/src/async_dsss_receiver)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:carrier_nda_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:carrier_nda_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:frame_reader_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:frame_reader_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_tm_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_tm_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:state_filter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:state_filter_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:doppler_channel_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:doppler_channel_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:correlation_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:correlation_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:async_dsss_receiver_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:async_dsss_receiver_core>)
add_subdirectory(native/src/dsss_receiver)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:mpsk_receiver_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:mpsk_receiver_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dsss_receiver_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dsss_receiver_core>)
add_subdirectory(native/src/burst_demod)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ppe_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ppe_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_frame_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_frame_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:mpsk_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:mpsk_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:burst_demod_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:burst_demod_core>)
add_subdirectory(native/src/burst_despreader)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:burst_despreader_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:burst_despreader_core>)
add_subdirectory(native/src/despreader)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:costas_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:costas_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dll_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dll_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:loop_filter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:loop_filter_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:despreader_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:despreader_core>)
add_subdirectory(native/src/dft_matrix)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dft_matrix_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dft_matrix_core>)
add_subdirectory(native/src/lock_combine)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:lock_combine_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:lock_combine_core>)
add_subdirectory(native/src/syncword)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:syncword_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:syncword_core>)
add_subdirectory(native/src/lockdet)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:lockdet_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:lockdet_core>)
add_subdirectory(native/src/ddcr)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ddcr_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ddcr_core>)
add_subdirectory(native/src/adc)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:adc_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:adc_core>)
add_subdirectory(native/src/uq15_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:uq15_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:uq15_to_f32_core>)
add_subdirectory(native/src/f32_to_uq15)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_uq15_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_uq15_core>)
add_subdirectory(native/src/i16u64_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:i16u64_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:i16u64_to_f32_core>)
add_subdirectory(native/src/i16u32_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:i16u32_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:i16u32_to_f32_core>)
add_subdirectory(native/src/f32_to_i16u64)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_i16u64_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_i16u64_core>)
add_subdirectory(native/src/f32_to_i16u32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_i16u32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_i16u32_core>)
add_subdirectory(native/src/i32_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:i32_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:i32_to_f32_core>)
add_subdirectory(native/src/i16_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:i16_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:i16_to_f32_core>)
add_subdirectory(native/src/u8_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:u8_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:u8_to_f32_core>)
add_subdirectory(native/src/i8_to_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:i8_to_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:i8_to_f32_core>)
add_subdirectory(native/src/f32_to_i32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_i32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_i32_core>)
add_subdirectory(native/src/f32_to_i16)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_i16_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_i16_core>)
add_subdirectory(native/src/f32_to_i8)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:f32_to_i8_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:f32_to_i8_core>)
add_subdirectory(native/src/correlator)
add_subdirectory(native/src/interleaver)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:interleaver_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:interleaver_core>)
add_subdirectory(native/src/bch_codec)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:bch_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:bch_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:bch_codec_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:bch_codec_core>)
add_subdirectory(native/src/rs_codec)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:rs_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:rs_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:rs_codec_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:rs_codec_core>)
add_subdirectory(native/src/viterbi)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:viterbi_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:viterbi_core>)
add_subdirectory(native/src/conv_enc)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:conv_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:conv_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:conv_enc_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:conv_enc_core>)
add_subdirectory(native/src/i16_buffer)
add_subdirectory(native/src/f64_buffer)
add_subdirectory(native/src/f32_buffer)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_interrupt_guard_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_interrupt_guard_core>)
add_subdirectory(native/src/frame_meter)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:frame_meter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:frame_meter_core>)
add_subdirectory(native/src/ber_meter)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ber_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ber_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:snr_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:snr_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ber_meter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ber_meter_core>)
add_subdirectory(native/src/acc_q8)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acc_q8_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acc_q8_core>)
add_subdirectory(native/src/acc_q15)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acc_q15_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acc_q15_core>)
add_subdirectory(native/src/specan)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ddc_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ddc_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:lo_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:lo_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:RateConverter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:RateConverter_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:resamp_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:resamp_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:hbdecim_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:hbdecim_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:hbdecim_r2c_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:hbdecim_r2c_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:cic_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:cic_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:fir_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:fir_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:resample_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:resample_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:specan_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:specan_core>)
add_subdirectory(native/src/burst_capture)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:fft2d_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:fft2d_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:pn_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:pn_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:cvt_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:cvt_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:burst_capture_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:burst_capture_core>)
add_subdirectory(native/src/carrier_acq)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:psd_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:psd_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:detection_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:detection_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:spectral_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:spectral_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:correlator_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:correlator_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:fft_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:fft_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:carrier_acq_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:carrier_acq_core>)
add_subdirectory(native/src/acc_trace)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acc_trace_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acc_trace_core>)
add_subdirectory(native/src/acc_cf64)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acc_cf64_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acc_cf64_core>)
add_subdirectory(native/src/acc_f32)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acc_f32_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acc_f32_core>)
# The lossless capture over a dp_tlm ring is hand-written C with no binding, so
# it is declared `no_generate` (alongside buffer and stream) rather than
# registered by hand: jm owns the component region below, and a hand-added
# add_subdirectory there is dropped on the next apply -- which is exactly how
# the capture's whole C test suite went unregistered once.

# ── Modules (add_subdirectory lines appended here by just-makeit) ─────────────
add_subdirectory(native/src/wlan)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wlan_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wlan_core>)
add_subdirectory(native/src/wfm_writer)
add_subdirectory(native/src/wfm_sink)
add_subdirectory(native/src/wfm_reader)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_cjson_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_cjson_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_keywords_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_keywords_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_draw_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_draw_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_reader_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_reader_core>)
add_subdirectory(native/src/wfm_plan)
add_subdirectory(native/src/wfm_compose)
add_subdirectory(native/src/wfm)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:wfm_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:wfm_core>)
add_subdirectory(native/src/util)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:util_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:util_core>)
add_subdirectory(native/src/track)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:track_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:track_core>)
add_subdirectory(native/src/telemetry)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:telemetry_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:telemetry_core>)
add_subdirectory(native/src/spectral)
add_subdirectory(native/src/source)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:source_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:source_core>)
add_subdirectory(native/src/snr)
add_subdirectory(native/src/sample_clock)
add_subdirectory(native/src/resample)
add_subdirectory(native/src/ofdm)
add_subdirectory(native/src/mpsk)
add_subdirectory(native/src/measure)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:measure_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:measure_core>)
add_subdirectory(native/src/interrupt)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:interrupt_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:interrupt_core>)
add_subdirectory(native/src/interp)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:interp_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:interp_core>)
add_subdirectory(native/src/impairment)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:impairment_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:impairment_core>)
add_subdirectory(native/src/filter)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:filter_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:filter_core>)
add_subdirectory(native/src/estimation)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:estimation_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:estimation_core>)
add_subdirectory(native/src/dsss)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dsss_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dsss_core>)
add_subdirectory(native/src/dft)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dft_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dft_core>)
add_subdirectory(native/src/detection)
add_subdirectory(native/src/delay)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:delay_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:delay_core>)
add_subdirectory(native/src/ddc)
add_subdirectory(native/src/cvt)
add_subdirectory(native/src/correlation)
add_subdirectory(native/src/coding)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:coding_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:coding_core>)
add_subdirectory(native/src/cellular)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ofdm_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ofdm_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:gold_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:gold_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:cellular_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:cellular_core>)
add_subdirectory(native/src/ccsds)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_core>)
add_subdirectory(native/src/buffer)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:buffer_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:buffer_core>)
add_subdirectory(native/src/ber)
add_subdirectory(native/src/arith)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:arith_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:arith_core>)
add_subdirectory(native/src/analyzer)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:analyzer_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:analyzer_core>)
add_subdirectory(native/src/agc)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_tlm_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_tlm_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:agc_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:agc_core>)
add_subdirectory(native/src/acquire)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:acquire_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:acquire_core>)
add_subdirectory(native/src/accumulator)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:accumulator_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:accumulator_core>)
add_subdirectory(native/src/stream)

# ccsds_tm is a hand-owned c_dep, so jm knows its core exists (and says so
# when it reaches no library) but generates no wiring for it — that line is
# ours, and it goes HERE rather than beside
# `add_subdirectory(native/src/ccsds_tm)` because the block above is jm's
# splice region and an extra line inside it reads as drift.
#
# It has to reach both libraries: native/inc/doppler/ccsds_tm/*.h are installed
# headers, and every function they declare is out-of-line. Measured rather than
# assumed, which is the standard `status_allow` sets for the three exempted
# wfmcompose cores — `nm` over ccsds_tm_core's objects lists 13 defined `T`
# symbols against zero occurrences of the component's prefix in libdoppler.a,
# so before this
# line a C consumer could include the header and link none of it. Python was
# unaffected throughout, since the extension links each core directly, which
# is exactly why it went unnoticed until jm 0.62's wiring check.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_tm_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_tm_core>)

# ccsds_415_core for the same reason: doppler/ccsds/ccsds_415.h is installed
# and its functions are out of line, so a C consumer building at the
# 415.1-B-1 point links them from libdoppler.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_415_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_415_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_415_frame_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_415_frame_core>)

# conv_core for the same reason, and it is the stronger case: native/inc/doppler/conv
# is an installed header whose every function is out-of-line, and `ccsds_tm`
# now reaches the encoder THROUGH it -- so without this line ccsds_tm's own
# symbols resolve inside the archive and the codec they call does not.
# jm 0.62's wiring check is what named it; the line is ours.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:conv_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:conv_core>)

# rs_core, the outer code, on the same argument as conv_core: native/inc/doppler/rs
# is an installed header whose every function is out-of-line, and `ccsds_tm`
# holds only the CCSDS configuration of it -- so without this line
# dp_ccsds_tm_rs_* resolve inside the archive and the field operations do not.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:rs_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:rs_core>)

# ccsds_tc, the 231.0-B-4 tables and kernels, on the same argument: every frame
# assembler in the archive runs its kernels.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:ccsds_tc_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:ccsds_tc_core>)

# dp_live and what the async receiver shows through it: hand-written C with an
# installed header each, so a C consumer has to be able to link them.
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_live_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_live_core>)
target_sources(doppler_lib PRIVATE $<TARGET_OBJECTS:dp_live_async_dsss_core>)
target_sources(doppler_lib_static PRIVATE $<TARGET_OBJECTS:dp_live_async_dsss_core>)

# The capture's block bound is claimed from a code audit of every emit site.
# This drives a REAL object -- carrier_nda, the only unconditional per-input
# emitter -- and measures what it actually emits, so the audit is checked
# rather than believed. It belongs to no single component (it spans dp_tlm,
# the capture and a whole receiver chain), so jm emits no target for it and it
# is registered here alongside the other cross-cutting suites. It previously
# lived in native/src/dp_tlm_capture/CMakeLists.txt, which jm now owns.
add_executable(test_tlm_bound_real native/tests/test_tlm_bound_real.c)
target_link_libraries(
  test_tlm_bound_real
  PRIVATE dp_tlm_capture_core dp_tlm_core wfm_cjson_core carrier_nda_core lo_core
          loop_filter_core state_filter_core boxcar_core agc_core lockdet_core
          detection_core
          Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(test_tlm_bound_real
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_tlm_bound_real COMMAND test_tlm_bound_real)

# The detection module's free functions (marcum_q, dp_det_* sizing) live in
# module-level TUs, so jm emits no C test target for them — register the
# module-level test here (per-object tests are jm-generated in their own
# component CMakeLists).
add_executable(test_detection_core native/tests/detection/test_detection_core.c)
target_include_directories(test_detection_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_detection_core PRIVATE detection_core ${DP_MATH_LIBRARY})
target_include_directories(test_detection_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_detection_core COMMAND test_detection_core)

# The receiver example's dropped-frame rule (#2017): the example is a live
# dashboard nothing can run to completion, so its one piece of arithmetic
# lives in a header it shares with this test.
add_executable(test_receiver_seq native/tests/test_receiver_seq.c)
target_include_directories(test_receiver_seq
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/examples)
add_test(NAME test_receiver_seq COMMAND test_receiver_seq)

# util is function-only too: the EMA primitive and the saturate/square_clip
# pair are module-level, so their test is registered here for the same
# reason. It links util_core for the out-of-line definitions, though every
# assertion inlines the header copy — which is the point, since the header
# is what every C caller in the library actually compiles against.
add_executable(test_util_core native/tests/util/test_util_core.c)
target_include_directories(test_util_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_util_core PRIVATE util_core ${DP_MATH_LIBRARY})
target_include_directories(test_util_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_util_core COMMAND test_util_core)

# mpsk is function-only in the same sense: the constellation map/demap pair
# and the differential variants are module-level TUs, and the decision rule
# itself (dp_mpsk_slice, dp_mpsk_phi0, the Gray helpers) is inline in the header
# with no TU at all. jm emits no C test target, so it is registered here.
# Links mpsk_core for the out-of-line array functions; the slicer assertions
# compile the header copy, which is what mpsk_receiver and mpsk_rx_loops.h
# actually decide through.
add_executable(test_mpsk_core native/tests/mpsk/test_mpsk_core.c)
target_link_libraries(test_mpsk_core PRIVATE mpsk_core ${DP_MATH_LIBRARY})
target_include_directories(test_mpsk_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_mpsk_core COMMAND test_mpsk_core)

# snr is function-only as well — the two stateless estimators and their
# sliding-window forms are module-level TUs, so jm emits no C test target and
# the module had NO C test at all. Both estimators are called by
# test_async_dsss_receiver_core.c and by two harness headers, which exercises
# them as tools without pinning a single claim they make.
add_executable(test_snr_core native/tests/snr/test_snr_core.c)
target_link_libraries(test_snr_core PRIVATE snr_core ${DP_MATH_LIBRARY})
target_include_directories(test_snr_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_snr_core COMMAND test_snr_core)

# ber is function-only in the same sense: the theory curves, the settled
# window and the self-referenced EVM are module-level TUs (ber_meter is the
# object, and has its own generated target). ber_evm_db is the harness's
# quality metric and was likewise never asserted directly.
add_executable(test_ber_core native/tests/ber/test_ber_core.c)
target_link_libraries(test_ber_core PRIVATE ber_core detection_core mpsk_core ${DP_MATH_LIBRARY})
target_include_directories(test_ber_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_ber_core COMMAND test_ber_core)

# mpsk, ber and snr: function-only modules, so jm generates no bench target
# for them, and they are registered here by hand; `jm bench` then runs them,
# since it discovers every built bench target (just-makeit#1023). Same reason
# the EMA primitive's benchmark below is registered by hand.
# scripts/check_bench_coverage.py fails `make lint` if a tested component
# loses its benchmark, if a benchmark records nothing, or if it writes its
# JSON under a name no collector opens.
add_executable(bench_mpsk_core native/benchmarks/mpsk/bench_mpsk_core.c)
target_link_libraries(bench_mpsk_core PRIVATE mpsk_core ${DP_MATH_LIBRARY})
target_include_directories(bench_mpsk_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_ber_core native/benchmarks/ber/bench_ber_core.c)
target_link_libraries(bench_ber_core PRIVATE ber_core detection_core mpsk_core ${DP_MATH_LIBRARY})
target_include_directories(bench_ber_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_snr_core native/benchmarks/snr/bench_snr_core.c)
target_link_libraries(bench_snr_core PRIVATE snr_core ${DP_MATH_LIBRARY})
target_include_directories(bench_snr_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

# The EMA primitive's benchmark, registered here for the same reason its
# test is: util is function-only, so jm generates no bench target for it.
# It is a COMPARISON against the bodies the migrated call sites used to
# contain — the question is whether routing them through a shared inline
# cost anything, not how fast an EMA is.
add_executable(bench_util_core native/benchmarks/util/bench_util_core.c)
target_include_directories(bench_util_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_link_libraries(bench_util_core PRIVATE util_core ${DP_MATH_LIBRARY})
target_include_directories(bench_util_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)

# The ring's benchmark, registered here for the same reason util's is: the
# ring is `buffer/buffer.h`, a header rather than a jm component (the three
# `<w>_buffer` components are its Python faces and carry their own benches),
# so jm generates no target for it. HERE rather than in buffer_extra.cmake:
# jm's "compiled by no build file" check reads CMakeLists.txt only, and that
# verdict fails `jm status --check` (just-buildit/just-makeit#1432, item 4).
add_executable(bench_buffer_core
               ${CMAKE_SOURCE_DIR}/native/benchmarks/buffer/bench_buffer_core.c
               $<TARGET_OBJECTS:dp_interrupt_obj>)
find_package(Threads REQUIRED) # the two-thread row
target_link_libraries(bench_buffer_core PRIVATE Threads::Threads
                                                ${DP_MATH_LIBRARY})
target_include_directories(bench_buffer_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

# The pool's benchmark: what one dp_pool_run() costs per call.
# dp_parallel.h is a header primitive, not a jm component, so jm generates
# no target for it; registered here, in CMakeLists.txt, for the reason the
# ring's is above.
add_executable(bench_dp_parallel_core
               native/benchmarks/dp_parallel/bench_dp_parallel_core.c)
target_link_libraries(bench_dp_parallel_core PRIVATE Threads::Threads
                                                     ${DP_MATH_LIBRARY})
target_include_directories(bench_dp_parallel_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

# ── function-only modules: benchmarks jm does not generate (yet) ─────────
# arith, detection, filter, measure, resample, spectral and wfm carry their
# surface as free functions in <module>_core.c with no object of their own,
# so jm generates neither a bench source nor a bench target for them -- the
# same hole mpsk, ber, snr and util above sit in.
#
# DELETE THIS WHOLE BLOCK when the jm pin moves to a release containing
# just-buildit/just-makeit#1034, which generates these targets itself. The
# .c files stay either way: jm creates a bench source only when one is
# missing, so a filled-in benchmark survives the bump and an empty
# scaffold never lands on top of it.
#
# What happens if the block is NOT deleted depends on one more jm fix, so
# do not rely on a loud failure to remind you:
#   - without jm#1046, two add_executable calls share a name and the
#     configure dies -- loud, immediate, unmissable;
#   - with jm#1046 (in jm main, unreleased at the time of writing), jm
#     skips emitting a target the project already declares, per target,
#     and the build is silently fine with the workaround still in place.
# That fix exists BECAUSE gh-1034 collided with this very block, so the
# likely release contains both and the deletion is cleanup rather than a
# repair. Do it anyway: one place should own a target name.
#
# Written out one target at a time rather than looped, deliberately. A
# `foreach(_m ...)` is shorter and it makes the target name INVISIBLE:
# scripts/check_bench_coverage.py reads `add_executable(<name>` out of the
# CMake source to answer "can anything build this", and a name assembled
# from a loop variable is not there to be read. Measured -- the loop
# version failed rule 2 for all four of its targets while building them
# perfectly. Anything else grepping for a target has the same problem.
add_executable(bench_arith_core native/benchmarks/arith/bench_arith_core.c)
target_link_libraries(bench_arith_core PRIVATE arith_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_arith_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                               ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_detection_core native/benchmarks/detection/bench_detection_core.c)
target_link_libraries(bench_detection_core PRIVATE detection_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_detection_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_resample_core native/benchmarks/resample/bench_resample_core.c)
target_link_libraries(bench_resample_core PRIVATE resample_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_resample_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                  ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_spectral_core native/benchmarks/spectral/bench_spectral_core.c)
target_link_libraries(bench_spectral_core PRIVATE spectral_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_spectral_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                  ${CMAKE_SOURCE_DIR}/native/benchmarks)

# The three that are not self-contained, each for the reason its module
# composes rather than reimplements -- which is the doctrine working, and
# is why the link line is longer than the header suggests:
#   filter   design_lowpass is SIZED by resample's kaiser_num_taps and
#            SHAPED by spectral's kaiser_window
#   measure  measure_min_samples picks a window via spectral's
#            kaiser_beta_for_sidelobe and reads its ENBW from a PSD
#            kernel, the window the analysers apply (#2053); psd_core is
#            an OBJECT library, so its fft and acc_trace calls come too,
#            after it on the line
#   wfm      wfm_core is an OBJECT library, so every TU in it arrives
#            whether the benchmark calls it or not, and four of them
#            delegate: rrc_taps/dsss_spread to wfm_dsp_core,
#            wfm_awgn_amplitude to awgn_core, ccsds_asm_bits to
#            ccsds_tm_core, field_bits to wfm_frame_core (and the pn/gold/cvt
#            that one needs), sweep_ends to wfm_synth_core (and the
#            lo/fir/resamp that one needs). Not one of those is reimplemented here, which
#            is the whole reason the link line is longer than the header
add_executable(bench_measure_core native/benchmarks/measure/bench_measure_core.c)
target_link_libraries(bench_measure_core PRIVATE measure_core psd_core fft_core
                      acc_trace_core spectral_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_measure_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                             ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_wfm_core native/benchmarks/wfm/bench_wfm_core.c)
target_link_libraries(
  bench_wfm_core PRIVATE wfm_core wfm_dsp_core awgn_core ccsds_tm_core
                         conv_core rs_core wfm_frame_core pn_core gold_core
                         cvt_core wfm_synth_core lo_core fir_core resamp_core
                         ${DP_MATH_LIBRARY})
target_include_directories(
  bench_wfm_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                         ${CMAKE_SOURCE_DIR}/native/benchmarks)

add_executable(bench_filter_core native/benchmarks/filter/bench_filter_core.c)
target_link_libraries(bench_filter_core PRIVATE filter_core spectral_core
                                                resample_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_filter_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                            ${CMAKE_SOURCE_DIR}/native/benchmarks)

# native/tests/dp_mf_test.h supplies the down-converter suites' stimulus AND
# their verdict. Its mf_evm_db() takes a MIN over strobe alignment -- the shape
# dp_ber_test.h calls "the historic footgun", legitimate here because the loop
# is open and the strobe phase is arbitrary, but exposed to the false-PASS the
# footgun names. The self-test measures that: a stream carrying the WRONG
# sequence must read badly at every alignment the search tries.
add_executable(test_dp_mf native/tests/test_dp_mf.c)
target_link_libraries(test_dp_mf PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_mf
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_mf PRIVATE -O2)
add_test(NAME test_dp_mf COMMAND test_dp_mf)

# native/tests/dp_round_test.h is the rounding bound three tests hold two
# readings of one polyphase arm to (doppler#3462): its arithmetic and its
# wrong-arm refusal are what make those tests mean anything.
add_executable(test_dp_round native/tests/test_dp_round.c)
target_link_libraries(test_dp_round PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_round
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_round COMMAND test_dp_round)

# dp_call_independence() in native/tests/dp_chunk_inv.h: the harness that holds
# a block transform to call independence. Its red cases are the proof that the
# harness can fail: a streaming delay line must go red by itself.
add_executable(test_dp_call_independence
               native/tests/test_dp_call_independence.c)
target_link_libraries(test_dp_call_independence PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_call_independence
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_call_independence COMMAND test_dp_call_independence)

# native/inc/doppler/dp_simd.h's dp_dot_rows_f32 against a long double oracle,
# with negative controls for a wrong row and a swapped real/imaginary part.
add_executable(test_dp_simd native/tests/test_dp_simd.c)
target_link_libraries(test_dp_simd PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_simd
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_simd COMMAND test_dp_simd)

# dp_dot_rows_f32's cost per call over the bin counts the matrix DFT uses.
# Built, not run by ctest: the bench is a measurement, not a check.
add_executable(bench_dp_simd_core native/benchmarks/dp_simd/bench_dp_simd_core.c)
target_link_libraries(bench_dp_simd_core PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(bench_dp_simd_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

# native/tests/dp_dsss_test.h's captures take their noise from the shipped
# awgn (doppler#689: a hand sigma/sqrt(2) on dp_cgauss had every capture
# 3.01 dB quieter than its label). The self-test asserts the label's power,
# so a per-rail reading turns it red.
add_executable(test_dp_dsss native/tests/test_dp_dsss.c)
# dp_dsss_sync_ber() is the BER meter's sync and score (dp_ber_test.h).
target_link_libraries(test_dp_dsss PRIVATE awgn_core ber_core ber_meter_core
                                           detection_core snr_core
                                           ${DP_MATH_LIBRARY})
target_include_directories(test_dp_dsss
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_dsss PRIVATE -O2)
add_test(NAME test_dp_dsss COMMAND test_dp_dsss)

# native/tests/dp_air_test.h is the receiver's use-case scene: emitters on
# the air at any input rate (the 415.1-B-1 point's 11 MSa/s against a chip
# rate it is not a multiple of), built from the shipped synth, RateConverter,
# DopplerChannel and awgn, with the truth a measurement subtracts. Its
# self-test pins the level and the truth against those objects' own output.
add_executable(test_dp_air native/tests/test_dp_air.c)
target_link_libraries(test_dp_air PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
target_include_directories(test_dp_air
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_air PRIVATE -O2)
add_test(NAME test_dp_air COMMAND test_dp_air)

# A composed 415 scene's Es/N0 after the converter to the capture rate.
add_executable(test_scene_esn0 native/tests/test_scene_esn0.c)
target_link_libraries(test_scene_esn0 PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
target_include_directories(test_scene_esn0
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_scene_esn0 COMMAND test_scene_esn0)

# native/tests/dp_edge_test.h: the DSSS symbol clock's edges in integers,
# against Python's IEEE division.
add_executable(test_dp_edge native/tests/test_dp_edge.c)
target_link_libraries(test_dp_edge PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_edge PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                                ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_edge COMMAND test_dp_edge)

# native/tests/dp_pass_test.h's satellite pass: its closed forms, the turning
# Earth and the limits, each against an independent form.
add_executable(test_dp_pass native/tests/test_dp_pass.c)
target_link_libraries(test_dp_pass PRIVATE doppler_lib_static
                                           ${DP_MATH_LIBRARY})
target_include_directories(test_dp_pass PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                                ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_pass PRIVATE -O2)
add_test(NAME test_dp_pass COMMAND test_dp_pass)

# native/tests/dp_s415_test.h's realistic draw at the 415.1-B-1 point
# (#3359): one test per claim the draw decides, over the scene above.
add_executable(test_dp_s415_draw native/tests/test_dp_s415_draw.c)
target_link_libraries(test_dp_s415_draw PRIVATE doppler_lib_static
                                                ${DP_MATH_LIBRARY})
target_include_directories(test_dp_s415_draw
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_s415_draw PRIVATE -O2)
add_test(NAME test_dp_s415_draw COMMAND test_dp_s415_draw)

# native/tests/dp_tlm_place_test.h: where an object's telemetry says its events
# were. The self-test hands it an object with one fault at a time.
add_executable(test_dp_tlm_place native/tests/test_dp_tlm_place.c)
target_link_libraries(test_dp_tlm_place PRIVATE doppler_lib_static
                                                ${DP_MATH_LIBRARY})
target_include_directories(test_dp_tlm_place
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_tlm_place COMMAND test_dp_tlm_place)

# native/tests/dp_state_test.h is 12 lines and 31 test files call it -- the
# highest leverage per line in the family, and the only evidence most
# serializable objects have that their state interface works. Its macro pastes
# a PREFIX, so it cannot be tested against a real object without also testing
# that object; the self-test defines a fake one over the real dp_state.h
# envelope whose set_state can be switched between correct and three broken
# implementations, and reads whether the macro noticed from dp_test.h's
# counters rather than from an exit status.
#
# That is how the missing FIDELITY half was found: the macro asserted what
# set_state RETURNS and never that the restored object carries the state, so a
# set_state that validated the envelope and restored nothing passed at all 31
# sites.
# The interrupt primitive: three transports depend on it to be stoppable, so
# a regression is silent everywhere at once. Links the objects directly -- it
# tests the core primitive, not a component that embeds it.
add_executable(test_dp_interrupt native/tests/test_dp_interrupt.c
    $<TARGET_OBJECTS:dp_interrupt_obj>)
target_include_directories(test_dp_interrupt PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_dp_interrupt COMMAND test_dp_interrupt)

# dp_once and every table built under it (doppler#2328): the first AWGN, LO,
# default resampler and CCSDS frame made from eight threads at once, in a
# fresh process. Its proof is `make test-tsan`, which runs it: a plain flag
# back in a table's guard is a data race TSan names even when the outputs
# happen to agree.
add_executable(test_dp_once native/tests/test_dp_once.c)
target_include_directories(test_dp_once
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_dp_once PRIVATE doppler_lib_static Threads::Threads
                                           ${DP_MATH_LIBRARY})
add_test(NAME test_dp_once COMMAND test_dp_once)
set_tests_properties(test_dp_once PROPERTIES LABELS threaded)

# dp_thread_sleep_us under a 2 ms SIGALRM storm (doppler#2647): nanosleep
# returns early on EINTR, and the sleep must still last the time asked for.
# Skips (77) on Windows, where the header promises no minimum.
add_executable(test_dp_thread_sleep native/tests/test_dp_thread_sleep.c)
target_include_directories(test_dp_thread_sleep
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_dp_thread_sleep PRIVATE Threads::Threads)
add_test(NAME test_dp_thread_sleep COMMAND test_dp_thread_sleep)
set_tests_properties(test_dp_thread_sleep PROPERTIES SKIP_RETURN_CODE 77)

# dp_cpu_count honors the affinity mask (doppler#2679): pinned to one CPU,
# then two, the count follows. Skips (77) where fewer than two are usable.
add_executable(test_dp_cpu_count native/tests/test_dp_cpu_count.c)
target_include_directories(test_dp_cpu_count
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_dp_cpu_count PRIVATE Threads::Threads)
add_test(NAME test_dp_cpu_count COMMAND test_dp_cpu_count)
set_tests_properties(test_dp_cpu_count PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_dp_state native/tests/test_dp_state.c)
target_include_directories(test_dp_state
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_state PRIVATE -O2)
add_test(NAME test_dp_state COMMAND test_dp_state)

# dp_test.h's own output: a FAIL lands in order, after the stdout it follows,
# in a `> log 2>&1` capture (#2050). The test redirects itself, so it needs no
# shell and runs the same under ctest on every leg.
add_executable(test_dp_test_fail_order native/tests/test_dp_test_fail_order.c)
target_include_directories(test_dp_test_fail_order
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_test_fail_order COMMAND test_dp_test_fail_order)

# The floating-point policy's canary: red when -fno-finite-math-only is gone
# (see the ENABLE_SIMD block above). Built at -O2 whatever the build type,
# because clang does not fold NaN tests away at -O0 and the canary would pass
# vacuously in a Debug build.
add_executable(test_fp_policy native/tests/test_fp_policy.c)
target_include_directories(test_fp_policy
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_fp_policy PRIVATE ${DP_MATH_LIBRARY})
dp_gnu_compile_options(test_fp_policy PRIVATE -O2)
add_test(NAME test_fp_policy COMMAND test_fp_policy)

# clib_common.h's checked size product, dp_size_mul / dp_size_mul_sat: the
# one home of the `SIZE_MAX /` overflow guard (scripts/check_size_mul_sites.py
# keeps it so). Header-only and owned by no object, so it is registered
# here, and it links nothing but libm.
add_executable(test_clib_common native/tests/test_clib_common.c)
target_include_directories(test_clib_common
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_clib_common PRIVATE ${DP_MATH_LIBRARY})
add_test(NAME test_clib_common COMMAND test_clib_common)
# The aborting array allocators abort on an overflowing count: each run
# passes only by catching SIGABRT and exiting 0 from the handler.
add_test(NAME test_clib_common_xmallocn_aborts
         COMMAND test_clib_common --abort xmallocn)
add_test(NAME test_clib_common_xreallocn_aborts
         COMMAND test_clib_common --abort xreallocn)
add_test(NAME test_clib_common_xcallocn_aborts
         COMMAND test_clib_common --abort xcallocn)

# native/tests/dp_tx_test.h is the harness STIMULUS SSOT, and docs/design/
# rx-test.md section 5.4 records it as the ONE place the stimulus rule cannot
# reach: check_stimulus_sources.py requires every test, validator and example
# to source stimulus from the library, and this file IS the test layer's
# stimulus. The gate that polices everyone else is structurally blind to it,
# and has nowhere to point -- so the conventions it would have checked are
# asserted here instead.
#
# The conventions are the product, not the loop: three C copies and four
# Python ones differed only in amplitude and level convention, and since a
# TED's slope goes as A^2 two of them were measuring loop bandwidths ~16x
# apart while both read as "the RRC BPSK test".
add_executable(test_dp_tx native/tests/test_dp_tx.c)
target_link_libraries(test_dp_tx PRIVATE pn_core wfm_dsp_core ${DP_MATH_LIBRARY})
target_include_directories(test_dp_tx
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_tx PRIVATE -O2)
add_test(NAME test_dp_tx COMMAND test_dp_tx)

# native/tests/dp_sym_test.h is the truth-free symbol-quality layer five test
# files score every receiver through. It is thin -- most entries forward to
# ber_core/snr_core -- so what is load-bearing is not its arithmetic but the
# NUMBERS its docstrings state: the -1.4/-7.0/-12.9 dB scatter floors, the
# EVM ~ -(Es/N0) anchor with no factor of two, and the 2*(5/bn_t + 5/bn_c)
# settling budget. Other files write fixed thresholds against those, so a
# drift keeps them passing and changes what they mean.
#
# The Monte-Carlo half is the part a closed form cannot establish: a stream at
# uniformly random phase is generated and measured against the floor, and then
# against the `< -12.0 dB` assertion the header records as live in
# the real receiver's every-M loop until 2026-07-27 -- which a fully scattered 8PSK
# stream passes.
add_executable(test_dp_sym native/tests/test_dp_sym.c)
target_link_libraries(test_dp_sym PRIVATE ber_core detection_core snr_core mpsk_core ${DP_MATH_LIBRARY})
target_include_directories(test_dp_sym
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_sym PRIVATE -O2)
add_test(NAME test_dp_sym COMMAND test_dp_sym)

# native/tests/dp_test.h is the assertion foundation 97 C test files include.
# It is the worst place in the tree for an untested thing to sit: a DP_CHECK
# that stops recording failures does not turn the suite red, it turns it
# GREEN, and ctest reports 100%. The header replaced 90 hand-rolled CHECK
# macros in six variants -- one with its condition inverted, twenty whose
# failure gate had drifted so 75 checks printed FAIL and still exited 0 --
# and nothing had been watching the replacement.
#
# The self-test observes dp_test.h's own counters rather than its exit status,
# which is how it can assert that a check FAILS without failing itself, and it
# captures stderr so a deliberate failure never puts a fake FAIL line in a
# passing test's log.
add_executable(test_dp_test native/tests/test_dp_test.c)
# `cabs` on the component-wise-vs-magnitude assertion. gcc at -O2 folds it and
# needs no libm; the coverage build is clang at -O0 and emits the call, so the
# omission was invisible to `make test` and red only in `make coverage`.
target_link_libraries(test_dp_test PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_test
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                           ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_test PRIVATE -O2)
add_test(NAME test_dp_test COMMAND test_dp_test)

# DP_TEST_END returns, so its three exit paths cannot be tested in-process.
# Each gets a process, and CTest asserts the status. `nothing` is the one that
# matters: the zero-assertion floor is the only guard between this suite and a
# test whose body never ran reading as a pass forever, and nothing had ever
# run a zero-assertion program to check that the floor fires.
add_executable(test_dp_test_end native/tests/test_dp_test_end.c)
target_include_directories(test_dp_test_end
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                           ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_test_end PRIVATE -O2)
add_test(NAME test_dp_test_end_nothing COMMAND test_dp_test_end nothing)
add_test(NAME test_dp_test_end_fail COMMAND test_dp_test_end fail)
add_test(NAME test_dp_test_end_pass COMMAND test_dp_test_end pass)
set_tests_properties(test_dp_test_end_nothing test_dp_test_end_fail
                     PROPERTIES WILL_FAIL TRUE)

# native/tests/dp_ber_test.h is the error-rate measurement harness every
# receiver test scores through -- the settling window, the Pfa-gated alignment,
# inverse binomial sampling and the exact confidence interval. It is header-
# only and belongs to no object, so its self-test is registered here. It is
# also the instrument the other tests trust, so it is tested harder than they
# are: Monte-Carlo interval coverage, false-alarm rate of the sync detector,
# and assertions that fail if a `min over (lag, rotation)` search is ever
# reintroduced into the scoring path.
add_executable(test_dp_ber native/tests/test_dp_ber.c)
target_link_libraries(test_dp_ber PRIVATE ber_core ber_meter_core detection_core snr_core ${DP_MATH_LIBRARY})
target_include_directories(test_dp_ber
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_ber PRIVATE -O2)
add_test(NAME test_dp_ber COMMAND test_dp_ber)

# native/tests/dp_rng_test.h is the suite's ONE random source: the data bits
# every modulated test transmits and the AWGN every receiver test is scored
# under. It is the single point where one edit moves every BER, EVM and
# lock-metric number at once -- plausibly, since noise that is slightly wrong
# still looks like noise. Header-only and owned by no object, so its self-test
# is registered here alongside the other two. It pins the integer streams
# exactly and the distributions statistically; the header says why the
# Gaussians cannot be pinned bit-for-bit across libm implementations.
add_executable(test_dp_rng native/tests/test_dp_rng.c)
target_link_libraries(test_dp_rng PRIVATE ${DP_MATH_LIBRARY})
target_include_directories(test_dp_rng
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                           ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_rng PRIVATE -O2)
add_test(NAME test_dp_rng COMMAND test_dp_rng)

# native/tests/dp_thread_test.h runs one per-slot body serially and on
# dp_parallel_for() and compares the bytes: the C half of the "separate
# instances on separate threads" claim every GIL-releasing binding makes.
# Header-only and owned by no object; its self-test lives here with the rest.
add_executable(test_dp_thread native/tests/test_dp_thread.c)
target_link_libraries(test_dp_thread PRIVATE
    timing_core $<TARGET_OBJECTS:dp_interrupt_obj>
    Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(test_dp_thread
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                           ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_thread COMMAND test_dp_thread)

# native/inc/doppler/dp_interleave.h is the block-interleaving permutation, shared by
# the DP_WFM_STAGE_INTERLEAVE frame-stage kernel and the Interleaver object --
# header-only for the reason dp_crc16.h gives, so neither grows a link-line
# dependency for arithmetic. Owned by no object, so registered here. Links
# nothing.
add_executable(test_dp_interleave native/tests/test_dp_interleave.c)
target_include_directories(test_dp_interleave
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_interleave PRIVATE -O2)
add_test(NAME test_dp_interleave COMMAND test_dp_interleave)

# native/inc/doppler/dp_isotime.h formats filename-safe basic-format UTC timestamps.
# The format is NOT defined there -- it is just-runit's `iso-8601-basic`, and
# code cannot be shared between a bash library and a C one, so this test holds
# the two together with golden vectors generated by the shell helper itself.
# Header-only and owned by no object, so it is registered here. It links
# nothing: the point of a header-only kernel is that no component grows a
# link-line dependency for a formatter.
add_executable(test_dp_isotime native/tests/test_dp_isotime.c)
target_include_directories(test_dp_isotime
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_compile_options(test_dp_isotime PRIVATE -O2)
add_test(NAME test_dp_isotime COMMAND test_dp_isotime)

# native/inc/doppler/dp_hash64.h is FNV-1a 64, the one content hash: a data
# source hashes a file as it reads it, so a record can identify the file and
# a replay can refuse a different one (docs/design/frames.md,
# "Sending"). Header-only and owned by no object, so it is registered here, and
# it links nothing. The test pins the published FNV vectors and the
# incremental contract.
add_executable(test_dp_hash64 native/tests/test_dp_hash64.c)
target_include_directories(test_dp_hash64
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_hash64 PRIVATE -O2)
add_test(NAME test_dp_hash64 COMMAND test_dp_hash64)

# native/inc/doppler/dp_crc.h is the one parametric CRC (width, polynomial,
# init, reflection, final XOR) that dp_crc16.h, the FCS and the SIG-field
# check are rows of. Header-only and owned by no object, so it is registered
# here and links nothing. The test pins the catalogue's check values, zlib's
# and binascii's CRCs, the properties a CRC must have, and that the
# CRC-16-CCITT the burst frame carries did not move.
add_executable(test_dp_crc native/tests/test_dp_crc.c)
target_include_directories(test_dp_crc
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_compile_options(test_dp_crc PRIVATE -O2)
add_test(NAME test_dp_crc COMMAND test_dp_crc)

# native/inc/doppler/wfm/wfm_time.h is the BLUE timecode <-> UNIX epoch conversion,
# shared by wfm_reader and wfm_writer (separate components, so header-only)
# and belonging to no object. Its test is mostly about the judgement around
# the offset rather than the offset: a zero timecode is UNSET, not 1950, and
# a pre-1970 capture must refuse rather than wrap into a future timestamp.
add_executable(test_wfm_time native/tests/test_wfm_time.c)
target_include_directories(test_wfm_time
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_compile_options(test_wfm_time PRIVATE -O2)
add_test(NAME test_wfm_time COMMAND test_wfm_time)

# ── Hand-managed modules (not controlled by just-makeit) ─────────────────────

# ── Vendored nats.c (static, PIC) ────────────────────────────────────────────
# stream.so statically links libnats so it has no runtime dep on a libnats.so.
# TLS and NATS Streaming (STAN, which pulls protobuf-c) are OFF; JetStream and
# KV (js.c/jsm.c/kv.c) stay in.  nats.c is pure C, so it lands only in the
# libdoppler_stream tier and adds no C++ anywhere in the build.
set(_NATS_SRC "${CMAKE_SOURCE_DIR}/vendor/nats.c")
set(_NATS_BLD "${CMAKE_CURRENT_BINARY_DIR}/libnats-vendor")
# CMake's own static-library spelling: libnats_static.a on POSIX,
# nats_static.lib under clang-cl/MSVC (#1575).
set(_NATS_LIB "${_NATS_BLD}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}nats_static${CMAKE_STATIC_LIBRARY_SUFFIX}")
# The vendor's configure arguments, in ONE list: the custom command passes
# them, and the stamp below records them.
set(_NATS_CONFIGURE_ARGS
    # The PARENT's generator and compiler: CMake's default generator on
    # Windows is Visual Studio (multi-config, lib/Release/, MSVC), not the
    # Ninja + clang-cl doppler builds with (#1575).
    -G "${CMAKE_GENERATOR}"
    -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DNATS_BUILD_WITH_TLS=OFF
    -DNATS_BUILD_STREAMING=OFF
    -DNATS_BUILD_LIB_SHARED=OFF
    -DNATS_BUILD_LIB_STATIC=ON
    -DNATS_BUILD_EXAMPLES=OFF
    -DNATS_BUILD_USE_SODIUM=OFF
    -DBUILD_TESTING=OFF
    # Doppler's own hook into nats.c's configure: it appends
    # -Wno-unused-function to nats_static AFTER nats.c's WIN32 /W4, which
    # a flag passed in CMAKE_C_FLAGS cannot do (#3906). The compile
    # database is what `make nats-vendor-flags-check` reads to prove it.
    -DCMAKE_PROJECT_INCLUDE=${CMAKE_SOURCE_DIR}/cmake/nats-vendor-quiet.cmake
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)
# The compiler alone does not say what it builds for: a clang given a target
# would build the vendor for its own architecture instead.
if(CMAKE_C_COMPILER_TARGET)
    list(APPEND _NATS_CONFIGURE_ARGS
         -DCMAKE_C_COMPILER_TARGET=${CMAKE_C_COMPILER_TARGET})
endif()
# A stamp whose content is those arguments, which the command DEPENDS on.
# configure_file rewrites it only when the content changes, so a changed
# argument (or compiler) re-runs the command, explicitly, under every
# generator and CMake version. Without it the re-run rests on the generator:
# add_custom_command's docs promise command-text tracking only for Ninja (a
# command with no DEPENDS otherwise re-runs when its OUTPUT is missing).
# Measured 2026-10-09: CMake 3.31.6 with Unix Makefiles re-ran it anyway;
# CI's 3.22 and 3.28 were not measured, and a tree built before a fix must
# not keep the library the old command made.
string(REPLACE ";" "\n" _NATS_ARGS_TEXT "${_NATS_CONFIGURE_ARGS}")
configure_file(cmake/nats-vendor-args.in
               "${CMAKE_CURRENT_BINARY_DIR}/libnats-vendor.args" @ONLY)
# Configured from an EMPTY directory every time (#1936). The -D options
# override a cache, except when the cache names a different compiler: then
# CMake deletes it and re-runs configure with none of them, so
# NATS_BUILD_STREAMING falls back to ON, wants protobuf-c, and the first
# build after a compiler change fails while the second passes. The command
# runs when the library is missing or the arguments stamp changed, and
# either way nats.c is being configured anew, so wiping the directory costs
# a recompile it would mostly do anyway. remove_directory, not `-E rm`
# (3.17) or `--fresh` (3.24): the floor is 3.16. A fresh CI tree never
# exercises this, so `make nats-vendor-fresh-check` seeds the stale state on
# purpose.
add_custom_command(OUTPUT "${_NATS_LIB}"
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${_NATS_BLD}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_NATS_BLD}"
    COMMAND ${CMAKE_COMMAND} -B "${_NATS_BLD}" -S "${_NATS_SRC}"
            ${_NATS_CONFIGURE_ARGS}
    COMMAND ${CMAKE_COMMAND} --build "${_NATS_BLD}" --parallel
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libnats-vendor.args"
            "${CMAKE_SOURCE_DIR}/cmake/nats-vendor-quiet.cmake"
            "${CMAKE_SOURCE_DIR}/cmake/dp_clang_dfa_switch.cmake"
    COMMENT "Building vendored nats.c (static, PIC; TLS/STAN off)" VERBATIM)
add_custom_target(libnats_vendor DEPENDS "${_NATS_LIB}")
add_library(nats_vendor_static STATIC IMPORTED GLOBAL)
set_target_properties(nats_vendor_static PROPERTIES
    IMPORTED_LOCATION             "${_NATS_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${_NATS_SRC}/src")
add_dependencies(nats_vendor_static libnats_vendor)
# nats.c's own CMake names ws2_32 as its only extra library on Windows
# (NATS_EXTRA_LIB, TLS off). On the imported target, every link of nats gets it.
if(WIN32)
    set_property(TARGET nats_vendor_static APPEND PROPERTY
        INTERFACE_LINK_LIBRARIES ws2_32)
endif()

# ── Optional stream component (libdoppler_stream) ────────────────────────────
# The networking layer is split OUT of the core so a consumer that doesn't
# need streaming isn't forced to pull in nats.c/pthreads.  libdoppler_stream
# bundles the stream wire layer (stream_core) and the wfm stream sink
# (wfm_sink_core) and links the vendored nats.c.  It provides the strong
# dp_wfm_stream_sink_* definitions that satisfy the core's weak seam
# (native/inc/doppler/wfm/wfm_sink.h), so a C consumer that wants `--output nats://`
# (or the dp_pub_*/dp_sub_* wire layer) links `doppler::stream` alongside
# `doppler::doppler[-static]`.
# nats.c stays statically embedded — no runtime libnats.so in either the
# shared or static form.  Pure C: this component carries no C++ runtime.
# Every platform since #1575 (nats.c ships its own Windows port).
if(TARGET stream_core_obj)
    add_library(doppler_stream        SHARED
        $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:wfm_sink_core>)
    add_library(doppler_stream_static STATIC
        $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:wfm_sink_core>)
    foreach(_s doppler_stream doppler_stream_static)
        set_target_properties(${_s} PROPERTIES OUTPUT_NAME doppler_stream)
        target_include_directories(${_s} PUBLIC
            $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
            $<INSTALL_INTERFACE:include>)
    endforeach()
    # The core's rule, for the core's reason: on Windows the DLL's import
    # library and the static archive would both be doppler_stream.lib, and
    # ninja refuses two rules for one path (see doppler_lib_static above).
    if(WIN32)
        set_target_properties(doppler_stream_static PROPERTIES
                              OUTPUT_NAME doppler_stream_static)
    endif()
    set_target_properties(doppler_stream        PROPERTIES EXPORT_NAME stream)
    # Versioned with the core, for the same reason (see DOPPLER_SOVERSION).
    set_target_properties(doppler_stream PROPERTIES
        VERSION   ${PROJECT_VERSION}
        SOVERSION ${DOPPLER_SOVERSION})
    set_target_properties(doppler_stream_static PROPERTIES EXPORT_NAME stream-static)
    # An installed tree resolves its own siblings. libdoppler_stream NEEDs
    # libdoppler.so.<series> and neither said where to look, so a consumer on a
    # prefix that is on nobody's loader path (the release tarball, ~/.local)
    # found libdoppler_stream through ITS rpath but not the core one level down:
    # RUNPATH is not searched for a dependency's dependencies, and gcc on
    # Debian/Ubuntu drops a -ldoppler the consumer never calls (--as-needed), so
    # a pub/sub-only program died at start with `libdoppler.so.0.62: cannot open
    # shared object file`. $ORIGIN (@loader_path on macOS) is the library's own
    # directory, wherever the tree was extracted. Inert for a package install,
    # where the core is on the default path anyway; the static form needs none.
    if(APPLE)
        set_target_properties(doppler_stream PROPERTIES
                              INSTALL_RPATH "@loader_path")
    elseif(NOT WIN32)
        set_target_properties(doppler_stream PROPERTIES
                              INSTALL_RPATH "$ORIGIN")
    endif()
    # The stream component calls INTO the core: tlm_sink.c's dp_tlm_read
    # (telemetry_core) and stream_core.c's dp_stream_interrupt* wrappers
    # over the core's interrupt API (dp_interrupt, dp_resume, ...). The
    # SHARED form links the core PRIVATE, which keeps it self-consistent
    # (Mach-O's ld64 rejects undefined dylib symbols).
    #
    # The STATIC form must say the same thing, as an interface dependency:
    # an archive resolves nothing at ar time, so the CONSUMER's link line
    # has to put libdoppler.a AFTER libdoppler_stream.a. "Consumers link
    # both" is not enough -- linking doppler::doppler-static first and
    # doppler::stream-static second leaves every one of those symbols
    # undefined (found by example-projects/uno-q's static build). Declaring
    # the core here exports it in doppler::stream-static's
    # INTERFACE_LINK_LIBRARIES, so CMake orders it for every consumer.
    # pkg-config already had this right: `Requires: doppler` puts -ldoppler
    # after -ldoppler_stream.
    target_link_libraries(doppler_stream
        PRIVATE nats_vendor_static doppler_lib
        PUBLIC  Threads::Threads ${DP_MATH_LIBRARY})
    target_link_libraries(doppler_stream_static
        PUBLIC doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
    if(WIN32)
        # nats.c's objects are folded INTO this archive (below), so its one
        # system library is the consumer's to link: winsock (#1575).
        target_link_libraries(doppler_stream_static PUBLIC ws2_32)
    endif()
    # The core's export rule (dp_export_public above): the stream headers'
    # symbols, and not nats.c's 600-odd -- which the shared library used to
    # export under their own names, for the same collision as cJSON.
    dp_export_public(doppler_stream doppler_stream_static)
    # The static form can't embed an archive through link rules, so fold the
    # vendored libnats.a objects in (the ar-merge the core used to use) —
    # leaving the static consumer with `-ldoppler_stream` + the C runtime,
    # no -lnats.
    add_dependencies(doppler_stream        libnats_vendor)
    add_dependencies(doppler_stream_static libnats_vendor)
    add_custom_command(TARGET doppler_stream_static POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DDEST=$<TARGET_FILE:doppler_stream_static>
            -DSRC=${_NATS_LIB}
            -DAR=${CMAKE_AR}
            -DRANLIB=${CMAKE_RANLIB}
            -P ${CMAKE_SOURCE_DIR}/cmake/merge_static_libs.cmake
        COMMENT "Folding libnats.a into libdoppler_stream.a (self-contained)"
        VERBATIM)
    # After the fold: nats.c's symbols move to dp__v_* (#1565), so a program
    # that links its own nats.c alongside doppler_stream still links. Not yet
    # on Windows (COFF archives, #1577).
    if(NOT WIN32)
    add_custom_command(TARGET doppler_stream_static POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DARCHIVE=$<TARGET_FILE:doppler_stream_static>
            -DVENDOR_LIB=${_NATS_LIB}
            -DNM=${CMAKE_NM} -DAR=${CMAKE_AR} -DRANLIB=${CMAKE_RANLIB}
            -DOBJCOPY=${DP_SYMBOL_OBJCOPY}
            -P ${CMAKE_SOURCE_DIR}/cmake/prefix_vendored.cmake
        COMMENT "Respelling nats.c's symbols dp__v_* in libdoppler_stream.a"
        VERBATIM)
    endif()
endif()

# ── Optional console component (libdoppler_console) ──────────────────────────
# A screen in the terminal for a program's live values. Out of the core, like
# the stream layer above: a program that never draws gets no terminal code.
# Each choice here is the stream library's, for the reason given there.
# The full path, because jm removes a directory it doesn't declare when it is
# spelled the way its own are.
add_subdirectory(${CMAKE_SOURCE_DIR}/native/src/console)
add_library(doppler_console        SHARED
    $<TARGET_OBJECTS:console_core> $<TARGET_OBJECTS:wfm_cjson_core>)
add_library(doppler_console_static STATIC
    $<TARGET_OBJECTS:console_core> $<TARGET_OBJECTS:wfm_cjson_core>)
foreach(_s doppler_console doppler_console_static)
    set_target_properties(${_s} PROPERTIES OUTPUT_NAME doppler_console)
    target_include_directories(${_s} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
        $<INSTALL_INTERFACE:include>)
endforeach()
if(WIN32)
    set_target_properties(doppler_console_static PROPERTIES
                          OUTPUT_NAME doppler_console_static)
endif()
set_target_properties(doppler_console PROPERTIES
    EXPORT_NAME console
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${DOPPLER_SOVERSION})
set_target_properties(doppler_console_static PROPERTIES
                      EXPORT_NAME console-static)
if(APPLE)
    set_target_properties(doppler_console PROPERTIES
                          INSTALL_RPATH "@loader_path")
elseif(NOT WIN32)
    set_target_properties(doppler_console PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()
# PUBLIC, unlike the stream library's: a program that shows a live view makes
# one, and dp_live is the core's.
target_link_libraries(doppler_console
    PUBLIC doppler_lib Threads::Threads ${DP_MATH_LIBRARY})
target_link_libraries(doppler_console_static
    PUBLIC doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
dp_export_public(doppler_console doppler_console_static)
if(NOT WIN32)
    add_custom_command(TARGET doppler_console_static POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -DARCHIVE=$<TARGET_FILE:doppler_console_static>
            -DCOMPILE_DB=${CMAKE_BINARY_DIR}/compile_commands.json
            -DNM=${CMAKE_NM} -DAR=${CMAKE_AR} -DRANLIB=${CMAKE_RANLIB}
            -DOBJCOPY=${DP_SYMBOL_OBJCOPY}
            -P ${CMAKE_SOURCE_DIR}/cmake/prefix_vendored.cmake
        COMMENT "Respelling vendored symbols dp__v_* in libdoppler_console.a"
        VERBATIM)
endif()

add_subdirectory(native/examples)

# ── Install ──────────────────────────────────────────────────────────────────

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Install COMPONENTS, for the .deb/.rpm split (cmake/packaging.cmake). A plain
# `cmake --install` installs every component, so the release tarballs, the
# vcpkg port and `make package-c` see no difference. Three:
#
#   runtime  the versioned shared objects, and nothing else
#   dev      everything a BUILD needs: headers, .a, the unversioned
#            libdoppler.so dev symlink, the cmake config, the .pc files
#   tools    the wfmgen CLI (native/src/wfmcompose/CMakeLists.txt)
#
# `dev` is the default so that a new install() rule lands in the package whose
# absence is loud (a consumer fails to build) rather than in none.
set(CMAKE_INSTALL_DEFAULT_COMPONENT_NAME dev)

# RUNTIME is the Windows half: a DLL is a runtime artifact there, and without
# a RUNTIME destination CMake installs the import library (doppler.lib) and
# silently drops doppler.dll itself. No effect on Linux or macOS.
install(TARGETS doppler_lib
    EXPORT doppler-targets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT runtime
            NAMELINK_COMPONENT dev
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
# Static lib is a first-class export member → find_package gives consumers
# `doppler::doppler-static` (pure C, self-contained: -lm and -lpthread).
install(TARGETS doppler_lib_static
    EXPORT doppler-targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

# Optional stream component → `doppler::stream` / `doppler::stream-static`.
# Link it only if you need the dp_pub_*/dp_sub_*/etc. NATS wire layer.
if(TARGET doppler_stream)
    install(TARGETS doppler_stream doppler_stream_static
        EXPORT doppler-targets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT runtime
                NAMELINK_COMPONENT dev
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()

# The console component → `doppler::console` / `doppler::console-static`.
install(TARGETS doppler_console doppler_console_static
    EXPORT doppler-targets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT runtime
            NAMELINK_COMPONENT dev
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

# Under include/doppler/, not include/ itself (doppler#1408), and since
# jm's schema 8 (doppler#1546) that is where the SOURCE tree keeps them too:
# native/inc/doppler/, every include spelled "doppler/<comp>/<comp>_core.h".
# The -I that find_package and pkg-config hand out is include/ itself
# (INSTALL_INTERFACE above, Cflags in the .pc), so a consumer writes
# <doppler/lo/lo_core.h> and no component name reaches the root of anyone's
# search path. `package-c` refuses an install tree with anything else in
# include/.
install(DIRECTORY ${CMAKE_SOURCE_DIR}/native/inc/doppler/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/doppler
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp"
    # An object's internals, for the library's own sources and tests: no
    # installed header includes one (`make installed-headers-check`).
    PATTERN "*_private.h" EXCLUDE
    PATTERN "pyex_common.h" EXCLUDE)
# The configured version header, which declares dp_doppler_version(). It was
# generated into the build tree and installed nowhere, so the function was
# exported with no header a consumer could include -- and the header it was
# generated from declared it under its pre-#1565 name, `doppler_version`
# (doppler#1164).
install(FILES ${CMAKE_BINARY_DIR}/native/inc/doppler/version.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/doppler)

# The license texts travel with the code they cover. The runtime component is
# where the vendored code is compiled, so its notices are installed there,
# beside LICENSE, under the documentation directory. THIRD_PARTY_NOTICES is
# generated from vendor/components.toml (#3753).
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE ${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
    COMPONENT runtime)

install(EXPORT doppler-targets
    FILE doppler-targets.cmake
    NAMESPACE doppler::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/doppler)

# Build-tree export (#380): doppler-config.cmake is generated into the build
# tree below and includes doppler-targets.cmake from its own directory, but
# install(EXPORT) only materialises that file at install time — leaving the
# build tree a false-positive package prefix (config present, targets
# missing; any find_package pointed at build/ failed at configure). Emit the
# same export at generate time so `-DDoppler_DIR=<build>` works uninstalled.
export(EXPORT doppler-targets
    FILE "${CMAKE_CURRENT_BINARY_DIR}/doppler-targets.cmake"
    NAMESPACE doppler::)

configure_package_config_file(
    cmake/doppler-config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/doppler-config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/doppler)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/doppler-config-version.cmake"
    VERSION ${PROJECT_VERSION}
    # A 0.x minor release may change a function's arguments, and the shared
    # library's SONAME carries the minor version for the same reason.
    COMPATIBILITY SameMinorVersion)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/doppler-config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/doppler-config-version.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/doppler)

# What find_package(doppler X.Y) takes, against this build installed.
add_test(NAME find_package_version COMMAND ${CMAKE_COMMAND}
    -DBUILD_DIR=${CMAKE_BINARY_DIR}
    -DWORK=${CMAKE_BINARY_DIR}/find_package_version
    -DVERSION=${PROJECT_VERSION}
    -DGENERATOR=${CMAKE_GENERATOR}
    -DC_COMPILER=${CMAKE_C_COMPILER}
    -DC_COMPILER_TARGET=${CMAKE_C_COMPILER_TARGET}
    -DCONFIG=$<CONFIG>
    -P ${CMAKE_SOURCE_DIR}/native/tests/find_package_version_test.cmake)

# windows.h's min and max macros stay out of a C++ caller's file.
if(WIN32)
    add_test(NAME windows_h_cxx COMMAND ${CMAKE_COMMAND}
        -DINC=${CMAKE_SOURCE_DIR}/native/inc
        -DCOMPILER=${CMAKE_C_COMPILER}
        -DCOMPILER_ID=${CMAKE_C_COMPILER_ID}
        -DFRONTEND=${CMAKE_C_COMPILER_FRONTEND_VARIANT}
        -DDEFINE=${DOPPLER_FEATURE_DEF}
        -DWORK=${CMAKE_BINARY_DIR}/windows_h_cxx
        -P ${CMAKE_SOURCE_DIR}/native/tests/windows_h_cxx_test.cmake)
else()
    dp_test_not_here(windows_h_cxx
        "only Windows has windows.h, whose macros this test is about")
endif()

# From <libdir>/pkgconfig back up to the prefix, however deep the libdir is:
# `../..` for lib/ and lib64/, `../../..` for Debian's lib/<multiarch>/.
# String arithmetic -- every path component becomes `..` -- and deliberately
# not file(RELATIVE_PATH): that needs two FULL paths, and `/` is not one on
# Windows, where it stopped the configure outright.
string(REGEX REPLACE "[^/]+" ".." DOPPLER_PC_TO_PREFIX
       "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
# The .pc files are filled in when they are INSTALLED, not here: a system
# prefix (/usr, the .deb/.rpm) and a relocatable one (the tarball, ~/.local)
# want different files, and only the install knows which it is doing. See
# cmake/install_pc.cmake. Same dev component the plain install(FILES) had.
function(doppler_install_pc name)
    install(CODE "
        set(PC_NAME [[${name}.pc]])
        set(PC_TEMPLATE [[${CMAKE_CURRENT_SOURCE_DIR}/cmake/${name}.pc.in]])
        set(PC_TMPDIR [[${CMAKE_CURRENT_BINARY_DIR}/pc-install]])
        set(PC_LIBDIR [[${CMAKE_INSTALL_LIBDIR}]])
        set(PC_INCLUDEDIR [[${CMAKE_INSTALL_INCLUDEDIR}]])
        set(PC_TO_PREFIX [[${DOPPLER_PC_TO_PREFIX}]])
        set(PC_VERSION [[${PROJECT_VERSION}]])
        set(PC_FEATURE_CFLAGS [[${DOPPLER_PC_FEATURE_CFLAGS}]])
        include([[${CMAKE_CURRENT_SOURCE_DIR}/cmake/install_pc.cmake]])
    " COMPONENT dev)
endfunction()
doppler_install_pc(doppler)
if(TARGET doppler_stream)
    # One pkg-config name for the whole streaming link line:
    # `pkg-config --cflags --libs doppler_stream` (Requires: doppler).
    doppler_install_pc(doppler_stream)
endif()
doppler_install_pc(doppler_console)

# ── App ───────────────────────────────────────────────────────────
# The single-shot `wavegen` is gone: a 1-segment `wfmgen` run is byte-for-byte
# identical to it (see native/tests/wfmgen_cli_test.cmake), so the composer
# `wfmgen` (native/src/wfmcompose/) is the one CLI. See docs/dev/wfmgen/api.md.
# ── App end ───────────────────────────────────────────────────────────
# ── Validation harnesses (hand-owned, Monte-Carlo vs theory) ─────────
add_subdirectory(native/validation)
# ── Validation end ──────────────────────────────────────────────────

# ── Packaging (.deb / .rpm) ──────────────────────────────────────────
# POSIX packages only; Windows ships the zip and the vcpkg port.
if(UNIX AND NOT APPLE)
    include(cmake/packaging.cmake)
endif()

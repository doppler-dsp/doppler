# dp_gnu_flags, dp_gnu_compile_options, dp_gnu_source_options: a GCC-style
# flag spelled for whichever C driver CMake found. Included by the root
# CMakeLists.txt before any target; src/doppler/tests/test_gnu_flags.py
# drives dp_gnu_flags through `cmake -P`.
#
# The same trap, per target. A validation binary asks for its own -O3,
# -funroll-loops or -ffp-contract=off, and under clang-cl every one of those
# was an `unknown argument ignored` warning -- the binary built at the
# preset's optimisation with the default contraction, so a measurement pinned
# to `-ffp-contract=off` quietly measured something else on Windows. One
# function spells a GCC-style flag for whichever driver is running: verbatim
# for gcc and clang, behind /clang: for clang-cl. scripts/check_gnu_flags.py
# fails a target_compile_options() that names one directly.
#
# Two more things the clang-cl spelling owes, both measured with clang-cl 21
# (doppler#3694):
#
# A -W flag is NOT prefixed. clang-cl takes -W options itself, and behind
# /clang: it accepts them and then ignores them: wfm_synth_core's
# /clang:-Wno-overriding-option left `overriding '-ffast-math' option with
# '-ffp-contract=off'` printed on every Windows build, bare it is silent.
#
# A list naming -fno-fast-math also gets -fcx-limited-range, last. The tree's
# /clang:-ffast-math is what keeps clang-cl's complex multiply and divide
# inline (see the comment at it), and since clang 21 -fno-fast-math resets
# the complex range as well (clang's Driver/ToolChains/Clang.cpp, the
# OPT_fno_fast_math case: `Range = CX_None`; release/20.x leaves it). The
# validators that turn fast-math off then call __muldc3 and __divdc3, which
# the MSVC link has nothing to define: validate_loop_filter_noise_bw stopped
# a clang-cl 22 `make test` at lld-link. The flag is the one the
# ENABLE_SIMD=OFF arm uses, and it goes last because clang 21 also resets
# a range named before -fno-fast-math. gcc and clang elsewhere have libgcc
# or compiler-rt to answer the calls, so the flags there stay as written.
function(dp_gnu_flags out)
    set(_flags ${ARGN})
    if(MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
        if("-fno-fast-math" IN_LIST _flags)
            list(APPEND _flags -fcx-limited-range)
        endif()
        list(TRANSFORM _flags PREPEND "/clang:" REGEX "^-[^W]")
    endif()
    set(${out} ${_flags} PARENT_SCOPE)
endfunction()
function(dp_gnu_compile_options target scope)
    dp_gnu_flags(_flags ${ARGN})
    target_compile_options(${target} ${scope} ${_flags})
endfunction()
# The same spelling for flags one SOURCE FILE needs, in the directory that
# compiles it: `dp_gnu_source_options(SOURCES a.c b.c OPTIONS -f...)`.
function(dp_gnu_source_options)
    cmake_parse_arguments(_dp "" "" "SOURCES;OPTIONS" ${ARGN})
    dp_gnu_flags(_flags ${_dp_OPTIONS})
    set_source_files_properties(${_dp_SOURCES} PROPERTIES
        COMPILE_OPTIONS "${_flags}")
endfunction()

# The two upstream FFT cores are vendored under vendor/ (whole third-party
# sources, kept pristine): vendor/pocketfft/pocketfft_c99.c is the Reinecke
# pure-C99 core (double, libm-only) and vendor/pffft/pffft.c is Pommier's PFFFT
# (BSD/FFTPACK) — a native single-precision SIMD FFT (SSE/NEON, scalar
# fallback).  doppler's own pocketfft.c wraps both behind its small FFT API,
# routing cf32/integer-IQ through PFFFT for 5-smooth sizes and falling back to
# pocketfft otherwise.  All compiled straight into fft_core so their symbols
# travel to every consumer (fft2d, corr, psd, ...).  Still C++-free, -lm only;
# PFFFT emits only 128-bit xmm/NEON, so the portable-SIMD gate stays green.
add_library(fft_core OBJECT
    fft_core.c
    fft_wgather.c
    pocketfft.c
    ${CMAKE_SOURCE_DIR}/vendor/pocketfft/pocketfft_c99.c
    ${CMAKE_SOURCE_DIR}/vendor/pffft/pffft.c)
target_include_directories(fft_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/fft)
# The wrapper and vendored cores reference the vendored headers as
# "pffft/pffft.h" / "pocketfft/pocketfft_c99.h"; vendor/ is the root that
# resolves those prefixes (private — consumers see only the public fft_core.h).
target_include_directories(fft_core PRIVATE ${CMAKE_SOURCE_DIR}/vendor)
# pffft.c does #include "pffft.h" (unprefixed) and uses M_PI/M_SQRT2 (not in
# strict C99); give it the vendored header dir and the math-constant feature
# macro, TU-scoped so nothing else is affected and the vendored source stays
# pristine.
set_source_files_properties(${CMAKE_SOURCE_DIR}/vendor/pffft/pffft.c PROPERTIES
    INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/vendor/pffft
    COMPILE_DEFINITIONS "_USE_MATH_DEFINES;_DEFAULT_SOURCE")

# GCC makes a copy of a function for each constant argument it is called
# with, until the file has grown by 10 %. The complex passes are built three
# times in this one file (#3768), and past the limit it stopped copying the
# four-float ones per direction: 13 x 1024 CF32 rows ran 5 % slower on
# x86-64. 30 gives back every copy, at its former size, and
# `make warnings-check` fails when GCC's object lacks one. Clang makes no such
# copies, with this file or before it.
#
# GCC 10 gave the parameter that name; up to GCC 9 it is ipcp-unit-growth, and
# a name the compiler does not know is an error, not a warning. So each is
# tried and the first accepted is used. With neither, the file is built
# without it: this is speed, and must not stop a build.
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    include(CheckCCompilerFlag)
    foreach(_param ipa-cp-unit-growth ipcp-unit-growth)
        string(MAKE_C_IDENTIFIER "_doppler_have_${_param}" _have)
        check_c_compiler_flag("--param=${_param}=30" ${_have})
        if(${_have})
            set_source_files_properties(
                ${CMAKE_SOURCE_DIR}/vendor/pocketfft/pocketfft_c99.c
                PROPERTIES COMPILE_OPTIONS "--param=${_param}=30")
            break()
        endif()
    endforeach()
endif()
# execute_many multiplies its weights as it gathers, in fft_wgather.c,
# through the product dp_cmul_cf32 / _cf64 use (native/src/arith/
# cmul_elem.h): that file is compiled as cmul_cf32.c is, without -ffast-math
# and with -ffp-contract=off, so a weighted sample's bits do not depend on
# its place in the batch (#3806; the flags' reasons are arith_extra.cmake's).
# Today they change no arithmetic: the kernel is an explicit fmaf pair
# where the target has FMA and the plain expression where it has none, and
# neither leaves fast math anything to fuse or reorder (scheduling and one
# fnmadd operand form differ, the products do not).  They stay because
# they are arith's spelling for this arithmetic, and they hold if a compiler
# or a later edit to the kernel gives fast math a way in that fmaf does not.
set(_wgather_flags -fno-fast-math -ffp-contract=off)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  list(APPEND _wgather_flags -Wno-overriding-option)
endif()
dp_gnu_source_options(SOURCES fft_wgather.c OPTIONS ${_wgather_flags})
# Threads: an instance's execute_many workers are a dp_parallel.h pool.
find_package(Threads REQUIRED)
target_link_libraries(fft_core PUBLIC arith_core_static ${DP_MATH_LIBRARY} Threads::Threads)

add_executable(test_fft_core
    ${CMAKE_SOURCE_DIR}/native/tests/fft/test_fft_core.c)
target_include_directories(test_fft_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)
target_include_directories(test_fft_core
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(test_fft_core PRIVATE fft_core ${DP_MATH_LIBRARY})
# Threads for the "separate instances on separate threads" section
# (native/tests/dp_thread_test.h, #3746 item 2): the binding releases the GIL
# around every execute, and that section is the C half of the claim, run
# under `make test-tsan` as a race check too.
target_link_libraries(test_fft_core PRIVATE Threads::Threads)
add_test(NAME test_fft_core COMMAND test_fft_core)

# The float lanes (vendor/pocketfft/pocketfft_c99.c, #3746 item 8) need the
# GCC/Clang vector extension; MSVC's cl.exe has none and builds the stubs,
# leaving execute_many on its one-at-a-time path.  That path must be a
# tested configuration rather than an untested #else, so the same sources
# are built a second time with POCKETFFT_NO_VECTORS, which selects the
# stubs on any compiler, and the same test runs against them.
# The objects are test-only and never part of libdoppler; jm's wiring
# check allows exactly this target (just-makeit.toml, status_allow).
# DP_EXPECT_LANES tells the test which of the two it is holding, so a lane
# build that silently fell back is a failure too.
add_library(fft_novec_objs OBJECT
    fft_core.c
    fft_wgather.c
    pocketfft.c
    ${CMAKE_SOURCE_DIR}/vendor/pocketfft/pocketfft_c99.c
    ${CMAKE_SOURCE_DIR}/vendor/pffft/pffft.c)
target_include_directories(fft_novec_objs PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/fft)
target_include_directories(fft_novec_objs PRIVATE ${CMAKE_SOURCE_DIR}/vendor)
target_compile_definitions(fft_novec_objs PRIVATE POCKETFFT_NO_VECTORS)
target_link_libraries(fft_novec_objs PUBLIC arith_core_static ${DP_MATH_LIBRARY} Threads::Threads)
add_executable(test_fft_core_novec
    ${CMAKE_SOURCE_DIR}/native/tests/fft/test_fft_core.c)
target_include_directories(test_fft_core_novec
    PRIVATE ${CMAKE_SOURCE_DIR}/native/tests ${CMAKE_SOURCE_DIR}/native/inc)
target_compile_definitions(test_fft_core_novec PRIVATE DP_EXPECT_LANES=0)
target_link_libraries(test_fft_core_novec
    PRIVATE fft_novec_objs ${DP_MATH_LIBRARY} Threads::Threads)
add_test(NAME test_fft_core_novec COMMAND test_fft_core_novec)

# The refused allocations are the same two programs run with --refusals, and
# an entry of their own: only glibc without a sanitizer lets a test refuse one
# (native/tests/dp_alloc_inject_test.h), and elsewhere ctest has to count what
# did not run.  The header itself is asked, with this build's flags, at every
# configure; the test does not compile if it was given the other answer.
include(CheckCSourceCompiles)
unset(DP_ALLOC_INJECT_HERE CACHE)
set(CMAKE_REQUIRED_INCLUDES ${CMAKE_SOURCE_DIR}/native/tests)
check_c_source_compiles("
#include \"dp_alloc_inject_test.h\"
#ifndef DP_ALLOC_INJECT
#error no allocator injection
#endif
int main (void) { return 0; }" DP_ALLOC_INJECT_HERE)
unset(CMAKE_REQUIRED_INCLUDES)
if(DP_ALLOC_INJECT_HERE)
  target_compile_definitions(test_fft_core PRIVATE DP_EXPECT_ALLOC_INJECT=1)
  target_compile_definitions(test_fft_core_novec
      PRIVATE DP_EXPECT_ALLOC_INJECT=1)
  add_test(NAME test_fft_refusals COMMAND test_fft_core --refusals)
  add_test(NAME test_fft_refusals_novec
      COMMAND test_fft_core_novec --refusals)
else()
  target_compile_definitions(test_fft_core PRIVATE DP_EXPECT_ALLOC_INJECT=0)
  target_compile_definitions(test_fft_core_novec
      PRIVATE DP_EXPECT_ALLOC_INJECT=0)
  set(_no_inject "the test refuses allocations by overriding glibc's "
      "allocator, and this build has a sanitizer's or another C library's")
  string(CONCAT _no_inject ${_no_inject})
  dp_test_not_here(test_fft_refusals "${_no_inject}")
  dp_test_not_here(test_fft_refusals_novec "${_no_inject}")
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_definitions(test_fft_core PRIVATE DP_EXPECT_LANES=1)
else()
  target_compile_definitions(test_fft_core PRIVATE DP_EXPECT_LANES=0)
endif()

add_executable(bench_fft_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/fft/bench_fft_core.c)
target_include_directories(bench_fft_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/benchmarks)
target_include_directories(bench_fft_core
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(bench_fft_core PRIVATE fft_core ${DP_MATH_LIBRARY})

# Hand-owned (jm includes this file and never writes it, gh-1351).
#
# dp_cmul_cf32 / dp_cmul_cf64 (arith_core.h) are the library's complex
# multiply whose bits do not depend on where a sample sits (doppler#2805):
# their two files are compiled without -ffast-math and with
# -ffp-contract=off, so the compiler may vectorize the loop but keeps the
# operations the source spells out (fused only where it calls fma). The
# flags are the files' rather than a function's, because GCC documents
# `optimize` as for debugging and clang's -ffast-math ignores the
# fp-contract pragma. They follow -ffast-math, so clang notes the
# override; that is the intent.
set(_cmul_flags -fno-fast-math -ffp-contract=off)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  list(APPEND _cmul_flags -Wno-overriding-option)
endif()
dp_gnu_source_options(SOURCES cmul_cf32.c cmul_cf64.c OPTIONS ${_cmul_flags})

# arith as a link edge, for the components that multiply through it
# (wfm_synth_core, for the carrier mix). STATIC
# rather than the OBJECT library itself: an object library's objects reach
# only the target that names it, not that target's consumers (the
# dp_once_core pattern, CMakeLists.txt).
add_library(arith_core_static STATIC $<TARGET_OBJECTS:arith_core>)
set_target_properties(arith_core_static PROPERTIES
                      POSITION_INDEPENDENT_CODE ON)

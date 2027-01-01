# Included into the vendored nats.c's own configure (CMAKE_PROJECT_INCLUDE,
# passed in _NATS_CONFIGURE_ARGS in CMakeLists.txt), so doppler can change
# how nats.c is compiled without editing a vendored file (#3906).
#
# nats.c's WIN32 branch adds `/W4` with add_compile_options and has no
# counterpart to the `-Wno-unused-function` its UNIX branch carries, so
# under clang-cl the unused static NATS_FREE_STRINGS in src/mem.h warns
# once per source that includes it: 78 lines in every Windows build.
#
# ORDER is the whole fix. clang applies warning flags left to right, and
# /W4 (= -Wall -Wextra) re-enables a -Wno-unused-function placed before
# it. CMake writes CMAKE_C_FLAGS ahead of directory compile options, so
# passing the flag in CMAKE_C_FLAGS changes nothing on Windows. Appending
# it to the TARGET, after nats.c has created it, puts it after /W4. That
# needs the end of nats.c's configure, hence the deferred call.
#
# Applied on every platform, so the one path runs everywhere; on UNIX it
# repeats the flag nats.c already passes. GCC and clang have spelled it
# -Wno-unused-function for decades, so the floor's GCC 8.3 accepts it.

# Ahead of the return below: this one works in every CMake.
include("${CMAKE_CURRENT_LIST_DIR}/dp_clang_dfa_switch.cmake")

if(CMAKE_VERSION VERSION_LESS 3.19)
  # cmake_language(DEFER) is 3.19. UNIX loses nothing (nats.c passes the
  # flag itself there); on Windows the warning comes back, so say so.
  if(WIN32)
    message(STATUS "doppler: CMake ${CMAKE_VERSION} is older than 3.19; "
                   "the vendored nats.c keeps -Wunused-function (#3906)")
  endif()
  return()
endif()

function(_doppler_nats_quiet)
  # A re-vendor that renames the target must fail here, not skip quietly.
  if(NOT TARGET nats_static)
    message(FATAL_ERROR
      "doppler: no target nats_static in the vendored nats.c, so "
      "cmake/nats-vendor-quiet.cmake cannot quiet it (#3906)")
  endif()
  set_property(TARGET nats_static APPEND PROPERTY
               COMPILE_OPTIONS -Wno-unused-function)
endfunction()
cmake_language(DEFER CALL _doppler_nats_quiet)

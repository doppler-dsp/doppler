cmake_minimum_required(VERSION 3.16)
project(
  iqtools
  VERSION 0.1.0
  LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(ENABLE_SIMD
       "Enable SIMD flags (-march=native -ffast-math / /arch:AVX2 /fp:fast)"
       OFF)
if(ENABLE_SIMD)
  if(MSVC)
    add_compile_options(/arch:AVX2 /fp:fast)
  else()
    add_compile_options(-march=native -ffast-math)
  endif()
endif()

option(BUILD_PYTHON "Build Python C extensions" ON)
if(BUILD_PYTHON)
  find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module
                                           NumPy)
endif()

set(PYTHON_PACKAGE_DIR "${CMAKE_SOURCE_DIR}/src/iqtools")

# Combined C library — shared + static, no Python dependency. Component OBJECT
# libraries are wired in via target_sources below.
add_library(iqtools_lib SHARED
            native/src/iqtools_lib.c)
add_library(iqtools_lib_static STATIC
            native/src/iqtools_lib.c)
foreach(lib_target iqtools_lib
                   iqtools_lib_static)
  target_include_directories(
    ${lib_target} PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/native/inc>
                         $<INSTALL_INTERFACE:include>)
  set_target_properties(${lib_target} PROPERTIES OUTPUT_NAME
                                                 iqtools)
endforeach()

enable_testing()

# A packaged starter ships doppler beside it, so an extracted tarball builds
# with no flags, no network and no doppler checkout: `make package-example`
# installs the SDK into third_party/doppler/ and tars the two together.
#
# PREPEND rather than append, so the bundled SDK — the exact one this project
# was packaged against and tested with — wins over a stray older install. An
# explicit -Ddoppler_DIR still beats both, which is what doppler's own CI
# passes when it builds this tree from a checkout.
#
# A no-op when the directory is absent, which is the source-checkout case.
# Guarded rather than unconditional because `list(PREPEND)` on a path that
# does not exist would send find_package hunting through it on every
# configure and report the failure against the wrong prefix.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doppler")
  list(PREPEND CMAKE_PREFIX_PATH
       "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doppler")
endif()

# ── External deps
find_package(doppler REQUIRED)
set(JM_FIND_DEPENDENCIES [=[
include(CMakeFindDependencyMacro)
find_dependency(doppler)
]=])
# ── End external deps

# ── Components (add_subdirectory lines appended here by just-makeit)
# ──────────

# ── Modules (add_subdirectory lines appended here by just-makeit)
add_subdirectory(native/src/capture)
target_sources(iqtools_lib PRIVATE $<TARGET_OBJECTS:capture_core>)
target_sources(iqtools_lib_static PRIVATE $<TARGET_OBJECTS:capture_core>)
# ─────────────

# ── Hand-owned targets ───────────────────────────────────────────────────────
# Outside every just-makeit marker block, so `jm apply` leaves it alone.

# This example needs a doppler whose reader resolves a BLUE capture's centre
# frequency. Probed by SYMBOL rather than by version on purpose: a version
# floor has to name a number, and the number is wrong twice — it rots at every
# release, and it cannot be written today at all, because `main` still carries
# the version of the last release, so `VERSION_GREATER <that>` would reject the
# very build tree CI consumes.
#
# `dp_wfm_reader_get_fc` has existed for a long time, so a too-old doppler LINKS
# and then silently reports 0.0 — the example built, and only its test failed,
# at `capture_get_fc (obj) == FC`. `dp_wfm_reader_get_fc_source` arrived with the
# reader that actually reads the keyword, so its presence is the capability
# itself. Verified both ways: absent from the released 0.39.0 archive, present
# in a current build tree.
include(CheckSymbolExists)
get_target_property(_dp_inc doppler::doppler-static
                    INTERFACE_INCLUDE_DIRECTORIES)
set(CMAKE_REQUIRED_INCLUDES ${_dp_inc})
set(CMAKE_REQUIRED_LIBRARIES doppler::doppler-static)
check_symbol_exists(dp_wfm_reader_get_fc_source
                    "doppler/wfm_reader/wfm_reader_core.h" IQTOOLS_HAVE_FC_SOURCE)
unset(CMAKE_REQUIRED_INCLUDES)
unset(CMAKE_REQUIRED_LIBRARIES)
if(NOT IQTOOLS_HAVE_FC_SOURCE)
  message(FATAL_ERROR
          "This doppler is too old for iqtools: its reader cannot resolve a "
          "capture's centre frequency (no dp_wfm_reader_get_fc_source), so "
          "Capture.fc would silently read 0.0.\n"
          "  Found doppler ${doppler_VERSION} at ${doppler_DIR}.\n"
          "  Use a release that post-dates it, or build doppler from source "
          "and pass -Ddoppler_DIR=<doppler>/build.")
endif()

# The `target_sources(... $<TARGET_OBJECTS:capture_core>)` lines above add
# capture_core's OBJECT FILES to the combined library but NOT its link
# libraries — generator-expression object sources carry no usage requirements.
# Without this, libiqtools is built with undefined `dp_wfm_reader_*` symbols and
# no reference to doppler at all.
#
# Linux links a shared object with undefined symbols happily (they resolve at
# load time); macOS's linker treats them as a hard error, so this only shows up
# there. Verified both ways: before, `nm -D --undefined-only libiqtools.so`
# listed 6 `dp_wfm_reader_*` symbols and the only DT_NEEDED was libc.
target_link_libraries(iqtools_lib PUBLIC doppler::doppler-static)
target_link_libraries(iqtools_lib_static PUBLIC doppler::doppler-static)

add_subdirectory(tools)

# ── Install ──────────────────────────────────────────────────────────────────

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(
  TARGETS iqtools_lib iqtools_lib_static
  EXPORT iqtools-targets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

install(
  DIRECTORY ${CMAKE_SOURCE_DIR}/native/inc/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILES_MATCHING
  PATTERN "*.h"
  PATTERN "pyex_common.h" EXCLUDE)

install(
  EXPORT iqtools-targets
  FILE iqtools-targets.cmake
  NAMESPACE iqtools::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iqtools)

configure_package_config_file(
  cmake/iqtools-config.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/iqtools-config.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iqtools)

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/iqtools-config-version.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)

install(
  FILES
    "${CMAKE_CURRENT_BINARY_DIR}/iqtools-config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/iqtools-config-version.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/iqtools)

configure_file(cmake/iqtools.pc.in iqtools.pc @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/iqtools.pc"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

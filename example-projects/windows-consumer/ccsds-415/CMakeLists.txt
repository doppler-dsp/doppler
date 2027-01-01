cmake_minimum_required(VERSION 3.16)
project(doppler_ccsds_415 CXX)

# The async DSSS receiver at the CCSDS 415.1-B-1 point, from C++, on Windows:
# the same sources as the RPM project, linked statically against the zip of a
# doppler release. Open this folder in Visual Studio, and its presets
# do the rest. `make build` does it from an ordinary PowerShell (make.ps1).
#
# clang-cl, because doppler passes complex samples as C99 `float _Complex`,
# which MSVC's own cl.exe has not.
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "This project needs clang-cl, and CMake found "
                        "${CMAKE_CXX_COMPILER}. Pick one of the presets in "
                        "Visual Studio, or run `make build`.")
endif()

# doppler: the one CMAKE_PREFIX_PATH names, as make.ps1 does, and no other
# than that; or else the release's zip for the architecture being built,
# fetched here. A doppler somewhere on PATH is never taken, because it can be
# another version or for another architecture. install-deps.ps1 reads the
# version from this line.
# <!-- doc-version:start -->
set(DOPPLER_NEEDED 0.96.0)
# <!-- doc-version:end -->
include(FetchContent)
# Newer CMakes warn unless told which time an unpacked file gets.
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
# What an earlier configure of this build folder found can be another one.
unset(doppler_DIR CACHE)
if(CMAKE_PREFIX_PATH)
    set(where "${CMAKE_PREFIX_PATH}")
else()
    if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64")
        set(zip doppler-${DOPPLER_NEEDED}-windows-arm64.zip)
    else()
        set(zip doppler-${DOPPLER_NEEDED}-windows-x86_64.zip)
    endif()
    # -DDOPPLER_ZIP=<file> takes a zip of your own.
    if(NOT DOPPLER_ZIP)
        set(DOPPLER_ZIP https://github.com/doppler-dsp/doppler/releases/download/v${DOPPLER_NEEDED}/${zip})
    endif()
    message(STATUS "doppler comes from ${DOPPLER_ZIP}")
    FetchContent_Declare(doppler_zip URL ${DOPPLER_ZIP})
    FetchContent_MakeAvailable(doppler_zip)
    set(where "${doppler_zip_SOURCE_DIR}")
endif()
# <!-- doc-version:start -->
find_package(doppler ${DOPPLER_NEEDED} QUIET PATHS ${where} NO_DEFAULT_PATH)
# <!-- doc-version:end -->
if(NOT doppler_FOUND)
    set(seen "${doppler_CONSIDERED_VERSIONS}")
    list(REMOVE_DUPLICATES seen)
    list(JOIN seen ", " seen)
    if(NOT seen)
        message(FATAL_ERROR "There is no doppler in ${where}.")
    endif()
    message(FATAL_ERROR "The doppler in ${where} is ${seen}, and this project "
                        "needs ${DOPPLER_NEEDED}. If install-deps.ps1 put it "
                        "there, run that again; or name one of that version, "
                        "or get the project of your version.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(ccsds415_run STATIC run.cpp run.hpp scene.cpp cli.cpp report.cpp)
target_link_libraries(ccsds415_run PUBLIC doppler::doppler-static)
# Windows warns of every getenv() without it.
target_compile_definitions(ccsds415_run PRIVATE _CRT_SECURE_NO_WARNINGS)
if(doppler_VERSION VERSION_LESS_EQUAL 0.95.0)
    # doppler 0.95.0's headers bring in <windows.h> with its min and max
    # macros, which break std::max. Later ones leave them out themselves, so
    # this goes once DOPPLER_NEEDED is newer.
    target_compile_definitions(ccsds415_run PUBLIC NOMINMAX)
endif()

# utf8.manifest: --out can name a folder with any letter in it.
add_executable(ccsds415 main.cpp utf8.manifest)
target_link_libraries(ccsds415 PRIVATE ccsds415_run)

# The TUI, with FTXUI fetched as a pinned, hashed release: Windows has no
# package of it. `make tui` turns this on, so that `make run` needs no network.
option(CCSDS415_FETCH_FTXUI "Fetch FTXUI 7.0.3 and build the TUI" OFF)
if(CCSDS415_FETCH_FTXUI)
    FetchContent_Declare(ftxui
        URL https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.tar.gz
        URL_HASH SHA256=e7c62ffe19009759821b4f0f8df7f2a6fb83784c3a9f1477d81f56d3ee723c88)
    set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(ftxui)
    add_executable(ccsds415-tui tui.cpp utf8.manifest)
    target_link_libraries(ccsds415-tui PRIVATE ccsds415_run
        ftxui::component ftxui::dom ftxui::screen)
endif()

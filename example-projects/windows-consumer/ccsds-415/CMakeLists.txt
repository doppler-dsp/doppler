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

# main.cpp is the program and run.cpp the receiver. scene.cpp makes the signal,
# cli.cpp reads the options, and report.cpp prints the table.
# utf8.manifest: --out can name a folder with any letter in it.
add_executable(ccsds415 main.cpp run.cpp run.hpp scene.cpp cli.cpp report.cpp
                        utf8.manifest)
# What `make console` runs, whose paths are from its own folder.
configure_file(carriers.view carriers.view COPYONLY)
# doppler::console-static is the screen of --console. It brings
# doppler::doppler-static along, which is all a program without one needs.
target_link_libraries(ccsds415 PRIVATE doppler::console-static)
# Windows warns of every getenv() without it.
target_compile_definitions(ccsds415 PRIVATE _CRT_SECURE_NO_WARNINGS)

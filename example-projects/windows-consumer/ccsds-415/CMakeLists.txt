cmake_minimum_required(VERSION 3.16)
project(doppler_ccsds_415 CXX)

# The async DSSS receiver at the CCSDS 415.1-B-1 point, from C++, on Windows:
# the RPM project's sources (shared-files.txt), linked statically against the
# zip of a doppler release. `make build` configures this from an ordinary
# PowerShell (make.ps1); by hand, use a Developer PowerShell, Ninja and
#   -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_PREFIX_PATH=<the unpacked zip>
#
# clang-cl, because doppler passes complex samples as C99 `float _Complex`,
# which MSVC's own cl.exe has not.
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "This project needs clang-cl, and CMake found "
                        "${CMAKE_CXX_COMPILER}. Run `make build`, which "
                        "picks it.")
endif()

# The version is the one install-deps.ps1 fetches; it reads the line here.
# <!-- doc-version:start -->
set(DOPPLER_NEEDED 0.95.0)
find_package(doppler ${DOPPLER_NEEDED} QUIET)
# <!-- doc-version:end -->
# doppler accepts a newer minor release for an older one, but between two of
# them a function can gain an argument: this project takes its own only.
set(seen "${doppler_CONSIDERED_VERSIONS}")
if(doppler_FOUND)
    set(seen "${doppler_VERSION}")
endif()
list(REMOVE_DUPLICATES seen)
list(JOIN seen ", " seen)
string(REGEX MATCH "^[0-9]+[.][0-9]+[.]" needed_series "${DOPPLER_NEEDED}")
string(FIND "${seen}" "${needed_series}" at)
if(NOT seen)
    message(FATAL_ERROR "There is no doppler here. Run "
                        "`powershell -ExecutionPolicy Bypass -File "
                        "install-deps.ps1`.")
elseif(NOT doppler_FOUND OR NOT at EQUAL 0)
    message(FATAL_ERROR "The doppler here is ${seen}, and this project needs "
                        "${DOPPLER_NEEDED}. Run "
                        "`powershell -ExecutionPolicy Bypass -File "
                        "install-deps.ps1`, or get the project of your "
                        "version.")
endif()

# Beside this file first, then in the RPM project of a clone.
file(STRINGS shared-files.txt shared REGEX "^[^#]")
list(FILTER shared INCLUDE REGEX "^from ")
string(REPLACE "from " "" home "${shared}")
function(source_file out name)
    foreach(dir "${CMAKE_CURRENT_SOURCE_DIR}"
                "${CMAKE_CURRENT_SOURCE_DIR}/${home}")
        if(EXISTS "${dir}/${name}")
            set(${out} "${dir}/${name}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    message(FATAL_ERROR "${name} is missing. Get the project again with the "
                        "first commands of its README.")
endfunction()
foreach(name run report main scene_check tui)
    source_file(${name}_cpp ${name}.cpp)
endforeach()
source_file(run_hpp run.hpp)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(ccsds415_run STATIC ${run_cpp} ${report_cpp})
target_link_libraries(ccsds415_run PUBLIC doppler::doppler-static)
# Windows warns of every getenv() without it.
target_compile_definitions(ccsds415_run PRIVATE _CRT_SECURE_NO_WARNINGS)
if(doppler_VERSION VERSION_LESS_EQUAL 0.95.0)
    # doppler 0.95.0's headers bring in <windows.h> with its min and max
    # macros, which break std::max. Later ones leave them out themselves, so
    # this goes once DOPPLER_NEEDED is newer.
    target_compile_definitions(ccsds415_run PUBLIC NOMINMAX)
endif()

add_executable(ccsds415 ${main_cpp})
target_link_libraries(ccsds415 PRIVATE ccsds415_run)

# The scene's own check: `make check`, or ctest.
enable_testing()
add_executable(ccsds415-scene-check ${scene_check_cpp})
target_link_libraries(ccsds415-scene-check PRIVATE ccsds415_run)
add_test(NAME scene_esn0 COMMAND ccsds415-scene-check)

# The TUI, with FTXUI fetched as a pinned, hashed release: Windows has no
# package of it. `make tui` turns this on, so that `make run` needs no network.
option(CCSDS415_FETCH_FTXUI "Fetch FTXUI 7.0.3 and build the TUI" OFF)
if(CCSDS415_FETCH_FTXUI)
    include(FetchContent)
    FetchContent_Declare(ftxui
        URL https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.tar.gz
        URL_HASH SHA256=e7c62ffe19009759821b4f0f8df7f2a6fb83784c3a9f1477d81f56d3ee723c88)
    set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(ftxui)
    add_executable(ccsds415-tui ${tui_cpp})
    target_link_libraries(ccsds415-tui PRIVATE ccsds415_run
        ftxui::component ftxui::dom ftxui::screen)
endif()

cmake_minimum_required(VERSION 3.16)
project(doppler_ccsds_415 CXX)

# The async DSSS receiver at the CCSDS 415.1-B-1 point, from C++, linked
# statically against doppler's installed -devel RPM (/usr/lib64/libdoppler.a
# and /usr/lib64/cmake/doppler). With the RPM installed, CMake finds it with
# no path of ours; any other install works too:
#   -DCMAKE_PREFIX_PATH=/path/to/doppler-install
#
# C++17: the RPM is built on manylinux_2_28 (gcc 8.5), where C++17 is
# complete. doppler's headers are C with extern "C" guards, so a .cpp
# includes them directly, with no wrapper.
#
# Static only: doppler::doppler-static carries what the archive needs (libm,
# Threads), so the link line names nothing else.
#
# Not REQUIRED: the message below says what to do, where find_package's own
# lists the names and paths it tried. install-deps.sh reads the version here.
# <!-- doc-version:start -->
set(DOPPLER_NEEDED 0.96.0)
find_package(doppler ${DOPPLER_NEEDED} QUIET)
# <!-- doc-version:end -->
if(NOT doppler_FOUND)
    set(seen "${doppler_CONSIDERED_VERSIONS}")
    list(REMOVE_DUPLICATES seen)
    list(JOIN seen ", " seen)
    if(NOT seen)
        message(FATAL_ERROR "doppler's RPM, libdoppler-dsp-devel, is not "
                            "installed. Run `./install-deps.sh`.")
    endif()
    message(FATAL_ERROR "The installed doppler is ${seen}, and this project "
                        "needs ${DOPPLER_NEEDED}. Run `./install-deps.sh`, "
                        "or get the project of your version.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# main.cpp is the program and run.cpp the receiver. scene.cpp makes the signal,
# cli.cpp reads the options, and report.cpp prints the table.
add_executable(ccsds415 main.cpp run.cpp scene.cpp cli.cpp report.cpp)
# What `make console` runs, whose paths are from its own folder.
configure_file(carriers.view carriers.view COPYONLY)
# doppler::console-static is the screen of --console. It brings
# doppler::doppler-static along, which is all a program without one needs.
target_link_libraries(ccsds415 PRIVATE doppler::console-static)

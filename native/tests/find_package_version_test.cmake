# find_package(doppler X.Y) takes an installed X.Y and no other minor version
# (doppler#4242): a minor release may change a function's arguments.
#
# Installs this build into a folder of its own, then configures a small
# project against it once for each version asked for. A refusal has to name
# the version asked for and the one installed. WORK is kept when a check fails.
#
#   cmake -DBUILD_DIR=<build> -DWORK=<folder> -DVERSION=<x.y.z> \
#         -DGENERATOR=<name> -DC_COMPILER=<path> \
#         [-DC_COMPILER_TARGET=<triple>] [-DCONFIG=<name>] -P this
cmake_minimum_required(VERSION 3.16)

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/project")
# The install writes these two into the build. What an earlier install left is
# moved aside and back, so that its times stay too.
set(written install_manifest.txt pc-install)
foreach(name IN LISTS written)
    if(EXISTS "${BUILD_DIR}/${name}")
        file(RENAME "${BUILD_DIR}/${name}" "${WORK}/${name}")
    endif()
endforeach()
set(config_arg)
if(CONFIG)
    set(config_arg --config "${CONFIG}")
endif()
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BUILD_DIR}" --prefix
            "${WORK}/prefix" ${config_arg}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE out)
foreach(name IN LISTS written)
    file(REMOVE_RECURSE "${BUILD_DIR}/${name}")
    if(EXISTS "${WORK}/${name}")
        file(RENAME "${WORK}/${name}" "${BUILD_DIR}/${name}")
    endif()
endforeach()
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "the install failed:\n${out}")
endif()

# The compiler alone does not say what it builds for: in a cross-build it
# would take its own architecture, and fail before find_package (#4332).
set(target_arg)
if(C_COMPILER_TARGET)
    set(target_arg "-DCMAKE_C_COMPILER_TARGET=${C_COMPILER_TARGET}")
endif()

file(WRITE "${WORK}/project/CMakeLists.txt"
     "cmake_minimum_required(VERSION 3.16)\n"
     "project(t C)\n"
     "find_package(doppler \${ASK} REQUIRED)\n"
     "message(STATUS \"found doppler \${doppler_VERSION}\")\n")

function(fail)
    string(CONCAT text ${ARGN})
    message(SEND_ERROR "${text}")
    set_property(GLOBAL PROPERTY failed TRUE)
endfunction()

# Configure with `ask` (empty: no version). `installed` is the version it has
# to find, `accepted` whether it may be used.
function(check ask installed accepted)
    file(REMOVE_RECURSE "${WORK}/build")
    execute_process(
        COMMAND
            "${CMAKE_COMMAND}" -S "${WORK}/project" -B "${WORK}/build" -G
            "${GENERATOR}" "-DCMAKE_C_COMPILER=${C_COMPILER}" ${target_arg}
            "-DCMAKE_PREFIX_PATH=${WORK}/prefix"
            -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF "-DASK=${ask}"
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE out)
    if(accepted)
        if(NOT rc EQUAL 0 OR NOT out MATCHES "found doppler ${installed}")
            fail("asked for '${ask}' with ${installed} "
                 "installed: refused\n${out}")
        endif()
    elseif(rc EQUAL 0)
        fail("asked for '${ask}' with ${installed} installed: "
             "accepted")
    elseif(NOT out MATCHES "version \"${ask}\"" OR NOT out MATCHES
                                                  "version: ${installed}")
        fail("asked for '${ask}' with ${installed} installed: "
             "the refusal names not both\n${out}")
    endif()
endfunction()

string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" version "${VERSION}")
set(major "${CMAKE_MATCH_1}")
set(minor "${CMAKE_MATCH_2}")
set(patch "${CMAKE_MATCH_3}")
math(EXPR newer_minor "${minor} + 1")
math(EXPR newer_patch "${patch} + 1")

check("" "${version}" TRUE)
check("${major}.${minor}" "${version}" TRUE)
check("${version}" "${version}" TRUE)
check("${major}.${newer_minor}" "${version}" FALSE)
check("${major}.${minor}.${newer_patch}" "${version}" FALSE)
if(minor GREATER 0)
    math(EXPR older_minor "${minor} - 1")
    check("${major}.${older_minor}" "${version}" FALSE)
    check("${major}.${older_minor}.0" "${version}" FALSE)
endif()

# A newer patch release installed: this one, with its number raised.
file(GLOB_RECURSE version_file
     "${WORK}/prefix/*/doppler-config-version.cmake")
file(READ "${version_file}" text)
string(REPLACE "\"${version}\"" "\"${major}.${minor}.${newer_patch}\"" text
               "${text}")
file(WRITE "${version_file}" "${text}")
check("${version}" "${major}.${minor}.${newer_patch}" TRUE)

get_property(failed GLOBAL PROPERTY failed)
if(NOT failed)
    file(REMOVE_RECURSE "${WORK}")
endif()

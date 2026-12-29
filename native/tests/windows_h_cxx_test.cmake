# A C++ program that includes a doppler header on Windows keeps std::min and
# std::max, and may define windows.h's switches itself.
#
# Every installed header that includes <windows.h> is compiled on its own: with
# two in one file, the first would hide a fault in the second.
#
# The program declares a max and a min of its own, and no C++ library header:
# windows.h's macros break them just as they break std::max, and Microsoft's
# library refuses a clang older than it wants, as a CI image can pair them.
#
#   cmake -DINC=<native/inc> -DCOMPILER=<path> -DCOMPILER_ID=<id> \
#         -DFRONTEND=<MSVC|GNU> -DDEFINE=<what doppler's CMake target defines
#         for its users> -DWORK=<folder> -P this
cmake_minimum_required(VERSION 3.16)

# CMake names no front end for cl itself before 3.26.
if(COMPILER_ID STREQUAL "MSVC" OR FRONTEND STREQUAL "MSVC")
    set(flags /nologo /TP /EHsc /Zs)
    set(define /D)
else()
    set(flags -x c++ -fsyntax-only)
    set(define -D)
endif()
if(COMPILER_ID STREQUAL "MSVC")
    list(APPEND flags /we4005)
else()
    list(APPEND flags -Werror=macro-redefined)
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(GLOB_RECURSE headers RELATIVE "${INC}" "${INC}/*.h")
set(tried 0)
set(failed FALSE)
foreach(header IN LISTS headers)
    file(STRINGS "${INC}/${header}" line REGEX
         "^[ \t]*#[ \t]*include[ \t]*<windows\\.h>")
    if(NOT line)
        continue()
    endif()
    math(EXPR tried "${tried} + 1")
    file(WRITE "${WORK}/use.cpp"
         "#include \"${header}\"\n"
         "namespace own\n{\n"
         "int max (int a, int b);\n"
         "int min (int a, int b);\n"
         "}\n"
         "int larger (int a, int b) { return own::max (a, b); }\n"
         "int smaller (int a, int b) { return own::min (a, b); }\n")
    foreach(own IN ITEMS FALSE TRUE)
        set(switches ${define}${DEFINE})
        if(own)
            list(APPEND switches ${define}NOMINMAX ${define}WIN32_LEAN_AND_MEAN)
        endif()
        execute_process(
            COMMAND "${COMPILER}" ${flags} ${switches} "-I${INC}" use.cpp
            WORKING_DIRECTORY "${WORK}"
            RESULT_VARIABLE rc
            OUTPUT_VARIABLE out
            ERROR_VARIABLE out)
        if(NOT rc EQUAL 0)
            message(SEND_ERROR "${header}, the caller's own switches: "
                               "${own}\n${out}")
            set(failed TRUE)
        endif()
    endforeach()
endforeach()
if(tried EQUAL 0)
    message(FATAL_ERROR "no header under ${INC} includes <windows.h>")
endif()
message(STATUS "${tried} headers that include <windows.h> compiled as C++")
if(NOT failed)
    file(REMOVE_RECURSE "${WORK}")
endif()

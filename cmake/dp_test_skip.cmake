# A test that cannot run on this configuration is still REGISTERED, as a
# test ctest reports "Not Run (Skipped)" with the reason in its output -- never
# left out without a word (#3821).
#
# Every add_test() inside an if() needs dp_test_not_here() for the same name in
# the if()'s other branches, so every configuration lists the same test names
# and the difference is stated by ctest itself. `make lint-test-registration`
# (scripts/check_test_registration.py) holds that. The case this exists for:
# wfmgen_flag_matrix used to be registered only if CMake found a Python, and a
# Windows build handed an interpreter it could not run reported 204 of 204
# while the same tree with a runnable one reported 205, with that test
# failing (#3816).
#
#   dp_test_not_here(<name> <reason>)
#
# <reason> is the documentation a reader of ctest's output gets: which
# condition excludes the test on this configuration and why, not "not
# supported". It is printed after "SKIPPED (not on this configuration): ",
# which SKIP_REGULAR_EXPRESSION (CMake 3.16) turns into a skip, and the test
# carries the label `not_here`, so `ctest -L not_here -N` lists exactly the
# tests this configuration does not run.
function(dp_test_not_here name reason)
    if(NOT reason MATCHES "[a-z].* .*[a-z]")
        message(FATAL_ERROR
            "dp_test_not_here(${name}): give the reason in words -- which "
            "condition excludes the test here, and why")
    endif()
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -E echo
        "SKIPPED (not on this configuration): ${reason}")
    set_tests_properties(${name} PROPERTIES
        SKIP_REGULAR_EXPRESSION "^SKIPPED \\(not on this configuration\\)"
        LABELS not_here)
endfunction()

# Whether Python3_EXECUTABLE RUNS, into <out>: TRUE or FALSE. Finding an
# interpreter is not enough. #3816's build had a path CMake was handed and
# could not execute, so this runs it, asks for its major version and wants
# 3. find_package(Python3) runs first, so an unset Python3_EXECUTABLE is
# looked for the usual way; one set on the command line (as the Makefile
# does, from the interpreter uv resolved) is the one run.
function(dp_python3_runs out)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    set(_ok FALSE)
    if(Python3_Interpreter_FOUND)
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" -c
                "import sys; print(sys.version_info[0])"
            RESULT_VARIABLE _rc OUTPUT_VARIABLE _major ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(_rc EQUAL 0 AND _major STREQUAL "3")
            set(_ok TRUE)
        endif()
    endif()
    set(${out} ${_ok} PARENT_SCOPE)
    set(Python3_EXECUTABLE "${Python3_EXECUTABLE}" PARENT_SCOPE)
endfunction()

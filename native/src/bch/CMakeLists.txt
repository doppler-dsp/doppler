# bch — hand-owned c_dep: a BCH code that corrects one error. Its own c_dep
# for the reason `rs` and `conv` are: the code is not a standard's.

add_library(bch_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/bch/bch_core.c)
target_include_directories(bch_core PUBLIC ${CMAKE_SOURCE_DIR}/native/inc)

add_executable(test_bch_core
    ${CMAKE_SOURCE_DIR}/native/tests/bch/test_bch_core.c)
target_link_libraries(test_bch_core PRIVATE bch_core ${DP_MATH_LIBRARY})
target_include_directories(test_bch_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_bch_core COMMAND test_bch_core)

# The benchmark. Hand-registered because `bch` is a c_dep and not one of jm's
# components -- see the note in native/src/conv/CMakeLists.txt.
add_executable(bench_bch_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/bch/bench_bch_core.c)
target_link_libraries(bench_bch_core PRIVATE bch_core ${DP_MATH_LIBRARY})
target_include_directories(bench_bch_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/benchmarks)

# lock_combine -- hand-owned c_dep: one lock answer from several flags.
#
# C only until jm can bind it: the Python object has to keep every flag it was
# given alive, and jm keeps the last one (just-makeit#3116). When it can, this
# becomes a jm component and jm writes this file.

add_library(lock_combine_core OBJECT lock_combine_core.c)
target_include_directories(lock_combine_core
                           PUBLIC ${CMAKE_SOURCE_DIR}/native/inc)

add_executable(
  test_lock_combine_core
  ${CMAKE_SOURCE_DIR}/native/tests/lock_combine/test_lock_combine_core.c)
target_link_libraries(
  test_lock_combine_core PRIVATE lock_combine_core lockdet_core detection_core
                                 ${DP_MATH_LIBRARY})
target_include_directories(
  test_lock_combine_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                 ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_lock_combine_core COMMAND test_lock_combine_core)

# The C benchmark; built, but not run by ctest.
add_executable(
  bench_lock_combine_core
  ${CMAKE_SOURCE_DIR}/native/benchmarks/lock_combine/bench_lock_combine_core.c)
target_link_libraries(
  bench_lock_combine_core PRIVATE lock_combine_core lockdet_core
                                  detection_core ${DP_MATH_LIBRARY})
target_include_directories(
  bench_lock_combine_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                  ${CMAKE_SOURCE_DIR}/native/benchmarks)

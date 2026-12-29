# ccsds_tc — hand-owned c_dep: the tables of CCSDS 231.0-B-4, over the codes
# in `bch` and the randomizer in `ccsds_tm`.

add_library(ccsds_tc_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/ccsds_tc/ccsds_tc.c)
target_include_directories(ccsds_tc_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc)

# The kernels as a link edge for what assembles frames, on dp_once_core's
# pattern (the root CMakeLists): an object library's objects reach only the
# target that names it, a static one's reach that target's consumers too.
add_library(ccsds_tc_kernels STATIC
    $<TARGET_OBJECTS:ccsds_tc_core> $<TARGET_OBJECTS:bch_core>)
target_link_libraries(ccsds_tc_kernels PUBLIC dp_once_core)
set_target_properties(ccsds_tc_kernels PROPERTIES
    POSITION_INDEPENDENT_CODE ON)

add_executable(test_ccsds_tc
    ${CMAKE_SOURCE_DIR}/native/tests/ccsds_tc/test_ccsds_tc.c)
target_link_libraries(test_ccsds_tc PRIVATE
    ccsds_tc_core bch_core ccsds_tm_core conv_core rs_core wfm_frame_core
    cvt_core pn_core gold_core ${DP_MATH_LIBRARY})
target_include_directories(test_ccsds_tc PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_ccsds_tc COMMAND test_ccsds_tc)

add_executable(bench_ccsds_tc_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/ccsds_tc/bench_ccsds_tc_core.c)
target_link_libraries(bench_ccsds_tc_core PRIVATE
    ccsds_tc_core bch_core ccsds_tm_core conv_core rs_core wfm_frame_core
    cvt_core pn_core gold_core ${DP_MATH_LIBRARY})
target_include_directories(bench_ccsds_tc_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/benchmarks)

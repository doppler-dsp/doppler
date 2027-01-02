# dp_live — hand-owned c_dep: named values for a screen, in the program or in
# another one (docs/design/live-view.md).

add_library(dp_live_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/dp_live/dp_live_core.c
    ${CMAKE_SOURCE_DIR}/native/src/dp_live/dp_live_place.c)
target_include_directories(dp_live_core PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_BINARY_DIR}/native/inc)
target_link_libraries(dp_live_core PUBLIC
    wfm_cjson_core wfm_frame_core frame_reader_core timing_core)

# What a receiver shows of itself is a file of its own for each, so that the
# receiver doesn't know dp_live and dp_live knows no receiver.
add_library(dp_live_async_dsss_core OBJECT
    ${CMAKE_SOURCE_DIR}/native/src/dp_live/dp_live_async_dsss.c)
target_link_libraries(dp_live_async_dsss_core PUBLIC
    async_dsss_pool_core dp_live_core)

add_executable(test_dp_live_core
    ${CMAKE_SOURCE_DIR}/native/tests/dp_live/test_dp_live_core.c)
target_link_libraries(test_dp_live_core PRIVATE
    doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(test_dp_live_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/src/dp_live
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_live_core COMMAND test_dp_live_core)

add_executable(test_dp_live_async_dsss
    ${CMAKE_SOURCE_DIR}/native/tests/dp_live/test_dp_live_async_dsss.c)
target_link_libraries(test_dp_live_async_dsss PRIVATE
    doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(test_dp_live_async_dsss PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/src/dp_live
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_live_async_dsss COMMAND test_dp_live_async_dsss)

add_executable(bench_dp_live_core
    ${CMAKE_SOURCE_DIR}/native/benchmarks/dp_live/bench_dp_live_core.c)
target_link_libraries(bench_dp_live_core PRIVATE
    doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
target_include_directories(bench_dp_live_core PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/benchmarks)

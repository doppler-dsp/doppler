# The test drives a real AGC, an object outside the receiver that names an
# event of its own, and runs its cadences through a lossless capture.
target_link_libraries(
  test_dp_tlm_core PRIVATE agc_core dp_tlm_capture_core
                           dp_interrupt_guard_core timing_core wfm_cjson_core)

# A consumer built with DP_TLM_DISABLE. It is not linked with doppler, so a
# probe site that still calls the library fails the build.
add_executable(test_dp_tlm_disabled
               ${CMAKE_SOURCE_DIR}/native/tests/dp_tlm/test_dp_tlm_disabled.c)
target_compile_definitions(test_dp_tlm_disabled PRIVATE DP_TLM_DISABLE)
target_include_directories(test_dp_tlm_disabled
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
target_link_libraries(test_dp_tlm_disabled PRIVATE ${JM_MATH_LIBRARY})
add_test(NAME test_dp_tlm_disabled COMMAND test_dp_tlm_disabled)

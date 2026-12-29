# The math library (libm), found as a full path. A bare `m` could be mistaken
# for a target of the same name (a module called `m`). Empty where the math
# functions are part of the C library itself (Windows, macOS).
find_library(JM_MATH_LIBRARY m)
if(NOT JM_MATH_LIBRARY)
  set(JM_MATH_LIBRARY "")
endif()

# The component's C code, compiled once and linked into both its
# Python extension and the project's C library.
add_library(async_dsss_pool_core OBJECT async_dsss_pool_core.c)
target_include_directories(
  async_dsss_pool_core PUBLIC ${CMAKE_SOURCE_DIR}/native/inc
                              ${CMAKE_SOURCE_DIR}/native/inc/doppler/async_dsss_pool)
target_link_libraries(async_dsss_pool_core PUBLIC
    Threads::Threads
    wfm_dsp_core
    gold_core
    ccsds_415_core
    conv_core
    rs_core
    ccsds_415_frame_core
    dp_once_core
    async_dsss_receiver_core
    carrier_acq_core
    psd_core
    fft_core
    spectral_core
    acc_trace_core
    detection_core
    correlator_core
    fft2d_core
    dp_tlm_core
    cvt_core
    dll_core
    loop_filter_core
    lockdet_core
    lo_core
    carrier_nda_core
    state_filter_core
    boxcar_core
    ppe_core
    RateConverter_core
    resamp_core
    hbdecim_core
    cic_core
    fir_core
    resample_core
    agc_core
    mpsk_receiver_core
    ddc_core
    hbdecim_r2c_core
    ddcr_core
    ratesync_core
    symsync_core
    nco_core
    farrow_core
    timing_est_core
    pn_core
    lock_combine_core
    frame_reader_core
    ber_core
    frame_meter_core
    wfm_frame_core
    ccsds_tm_core
    doppler_channel_core
    correlation_core)
if(TARGET ${PROJECT_NAME}_lib)
  target_link_libraries(${PROJECT_NAME}_lib PRIVATE
      Threads::Threads)
  target_include_directories(${PROJECT_NAME}_lib INTERFACE
      $<$<TARGET_EXISTS:Threads::Threads>:$<TARGET_PROPERTY:Threads::Threads,INTERFACE_INCLUDE_DIRECTORIES>>)
  target_compile_definitions(${PROJECT_NAME}_lib INTERFACE
      $<$<TARGET_EXISTS:Threads::Threads>:$<TARGET_PROPERTY:Threads::Threads,INTERFACE_COMPILE_DEFINITIONS>>)
  target_compile_options(${PROJECT_NAME}_lib INTERFACE
      $<$<TARGET_EXISTS:Threads::Threads>:$<TARGET_PROPERTY:Threads::Threads,INTERFACE_COMPILE_OPTIONS>>)
endif()
if(TARGET ${PROJECT_NAME}_lib_static)
  target_link_libraries(${PROJECT_NAME}_lib_static PUBLIC
      Threads::Threads)
endif()

# The C unit test; `ctest` runs it.
add_executable(test_async_dsss_pool_core
               ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_pool/test_async_dsss_pool_core.c
               ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_pool/test_async_dsss_pool_symbols.c)
target_link_libraries(test_async_dsss_pool_core
                      PRIVATE async_dsss_pool_core Threads::Threads
    wfm_dsp_core
    gold_core
    ccsds_415_core
    conv_core
    rs_core
    ccsds_415_frame_core
    dp_once_core
    async_dsss_receiver_core
    carrier_acq_core
    psd_core
    fft_core
    spectral_core
    acc_trace_core
    detection_core
    correlator_core
    fft2d_core
    dp_tlm_core
    cvt_core
    dll_core
    loop_filter_core
    lockdet_core
    lo_core
    carrier_nda_core
    state_filter_core
    boxcar_core
    ppe_core
    RateConverter_core
    resamp_core
    hbdecim_core
    cic_core
    fir_core
    resample_core
    agc_core
    mpsk_receiver_core
    ddc_core
    hbdecim_r2c_core
    ddcr_core
    ratesync_core
    symsync_core
    nco_core
    farrow_core
    timing_est_core
    pn_core
    lock_combine_core
    frame_reader_core
    ber_core
    frame_meter_core
    wfm_frame_core
    ccsds_tm_core
    doppler_channel_core
    correlation_core
    ${JM_MATH_LIBRARY})
target_include_directories(test_async_dsss_pool_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_async_dsss_pool_core COMMAND test_async_dsss_pool_core)

# The C benchmark; built, but not run by ctest.
add_executable(
  bench_async_dsss_pool_core
  ${CMAKE_SOURCE_DIR}/native/benchmarks/async_dsss_pool/bench_async_dsss_pool_core.c)
target_link_libraries(bench_async_dsss_pool_core
                      PRIVATE async_dsss_pool_core Threads::Threads
    wfm_dsp_core
    gold_core
    ccsds_415_core
    conv_core
    rs_core
    ccsds_415_frame_core
    dp_once_core
    async_dsss_receiver_core
    carrier_acq_core
    psd_core
    fft_core
    spectral_core
    acc_trace_core
    detection_core
    correlator_core
    fft2d_core
    dp_tlm_core
    cvt_core
    dll_core
    loop_filter_core
    lockdet_core
    lo_core
    carrier_nda_core
    state_filter_core
    boxcar_core
    ppe_core
    RateConverter_core
    resamp_core
    hbdecim_core
    cic_core
    fir_core
    resample_core
    agc_core
    mpsk_receiver_core
    ddc_core
    hbdecim_r2c_core
    ddcr_core
    ratesync_core
    symsync_core
    nco_core
    farrow_core
    timing_est_core
    pn_core
    lock_combine_core
    frame_reader_core
    ber_core
    frame_meter_core
    wfm_frame_core
    ccsds_tm_core
    doppler_channel_core
    correlation_core
    ${JM_MATH_LIBRARY})
target_include_directories(
  bench_async_dsss_pool_core PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/benchmarks)

# Your own CMake for this directory goes in async_dsss_pool_extra.cmake beside this
# file: it is included here and never overwritten. This file is
# regenerated by just-makeit.
include(${CMAKE_CURRENT_LIST_DIR}/async_dsss_pool_extra.cmake OPTIONAL)

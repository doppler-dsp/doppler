# Hand-owned (jm includes this file and never writes it, gh-1351).
#
# awgn_core: the bench's searching row feeds the receiver the shipped noise
# generator, and nothing else here uses it; wfm_synth_core: the 415.1-B-1
# rows' emitter is the library's continuous DSSS synth, as the pool bench's
# on-air rows. Linked onto the bench alone: a bare `depends_on` would also
# inject their headers into the receiver's public one and link them into
# the core and every composer of it.
# timing_core: the clock that paces the bench's thread sweep (#4024).
target_link_libraries(bench_async_dsss_receiver_core PRIVATE awgn_core
                                                             wfm_synth_core
                                                             timing_core
                                                             dp_interrupt_guard_core)

# awgn_core and wfm_synth_core: the hand-over tests' specification-point
# emitter is the library's continuous DSSS synth with its code-only window,
# taken to the input rate and through a DopplerChannel, plus the shipped
# noise (_test_no_refine_hands_over_the_search_doppler). The test's alone,
# as above.
target_link_libraries(test_async_dsss_receiver_core PRIVATE awgn_core
                                                            wfm_synth_core)

# An attach that cannot allocate is DP_ERR_MEMORY and changes nothing
# (#2846). The test compiles async_dsss_receiver_core.c INTO itself, so its
# link line is the core's dependency list without async_dsss_receiver_core,
# and it renames the two calls that can fail for that translation unit only:
# dp_tlm_create (the scratch context) and dp_correlator_set_telemetry_on (the
# searcher's attach, which builds a scratch of its own). The counted
# stand-ins live in their own file, compiled with the renames undone, so
# they call the real ones. The pattern is test_correlator_regrid_failure's.
add_executable(test_adr_telemetry_oom
    ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_receiver/test_adr_telemetry_oom.c
    ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_receiver/adr_tlm_hook.c)
target_compile_definitions(test_adr_telemetry_oom PRIVATE
    dp_tlm_create=adr_test_tlm_create
    dp_correlator_set_telemetry_on=adr_test_acq_set_telemetry)
set_source_files_properties(
    ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_receiver/adr_tlm_hook.c
    PROPERTIES COMPILE_OPTIONS "-Udp_tlm_create;-Udp_correlator_set_telemetry_on")
target_link_libraries(test_adr_telemetry_oom PRIVATE
    wfm_dsp_core gold_core snr_core ber_core correlator_core fft2d_core
    fft_core detection_core dp_tlm_core cvt_core carrier_acq_core psd_core
    spectral_core acc_trace_core correlator_core dll_core
    loop_filter_core lock_combine_core lockdet_core carrier_nda_core boxcar_core ppe_core
    state_filter_core lo_core
    RateConverter_core
    resamp_core hbdecim_core cic_core fir_core resample_core agc_core
    mpsk_receiver_core ddc_core hbdecim_r2c_core ddcr_core ratesync_core
    symsync_core timing_est_core nco_core farrow_core pn_core
    doppler_channel_core
    ccsds_415_core ccsds_415_frame_core dp_once_core
    correlation_core
    frame_reader_core frame_meter_core wfm_frame_core ccsds_tm_core conv_core
    rs_core
    ${JM_MATH_LIBRARY})
target_include_directories(test_adr_telemetry_oom PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/async_dsss_receiver
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_adr_telemetry_oom COMMAND test_adr_telemetry_oom)

# native/tests on the bench's include path: its 415.1-B-1 rows run the
# receiver on the use-case scene, native/tests/dp_air_test.h, the one
# builder the tests and validators measure on, so the bench times the
# receiver on the stimulus it is certified on rather than a private copy.
target_include_directories(bench_async_dsss_receiver_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)

# The 415.1-B-1 create at every carrier of its band (doppler#3601). The
# defect it holds off is a create that never returns, so its own TIMEOUT is
# part of the test, and it is its own program so the bound is about these
# creates alone.
add_executable(test_ccsds415_band
    ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_receiver/test_ccsds415_band.c)
target_link_libraries(test_ccsds415_band PRIVATE doppler_lib_static
                                                 ${JM_MATH_LIBRARY})
target_include_directories(test_ccsds415_band PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/inc/doppler/async_dsss_receiver
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_ccsds415_band COMMAND test_ccsds415_band)
set_tests_properties(test_ccsds415_band PROPERTIES TIMEOUT 300)

# wfm_draw_core: native/tests/dp_s415_test.h draws where the emitter's signal
# starts with the composer's ranged draw (doppler#4047), so whatever builds
# that emitter needs it, at -O0 even where the start is fixed.
target_link_libraries(bench_async_dsss_receiver_core PRIVATE wfm_draw_core)
target_link_libraries(test_async_dsss_receiver_core PRIVATE wfm_draw_core)

# The frames in the symbols (doppler#4214): a program of its own, since it
# runs the receiver over the same 2 s several times.
add_executable(test_adr_frames
    ${CMAKE_SOURCE_DIR}/native/tests/async_dsss_receiver/test_adr_frames.c)
target_link_libraries(test_adr_frames PRIVATE doppler_lib_static wfm_draw_core
                                              ${JM_MATH_LIBRARY})
target_include_directories(test_adr_frames PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc
    ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_adr_frames COMMAND test_adr_frames)

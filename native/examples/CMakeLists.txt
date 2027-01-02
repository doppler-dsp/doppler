cmake_minimum_required(VERSION 3.16)

# ── Standalone DSP examples (no streaming) ────────────────────────────────────
# Link against the static library so examples are self-contained and have
# no runtime dependency on libdoppler.so / doppler.dll.

foreach(_ex nco_demo fir_demo hbdecim_demo fft_demo fft_many_demo agc_demo corr_demo cic_demo rate_converter_demo matrix_dft_demo matrix_dft_refine_demo
             ccsds_link_demo dsss_burst_receiver_demo burst_capture_demo
             wfmgen_demo wfmgen_frame_demo wfmgen_data_source_demo wfmgen_ofdm_demo framed_link_demo
             data_source_link_demo
             wfm_field_demo
             doppler_channel_profile_demo async_despread_demo
             ring_drip_feed_demo ring_chunking_demo ring_framer_demo
             ring_write_policy_demo ring_element_view_demo
             spectrogram_demo wlan_mac_demo wlan_ppdu_demo state_filter_demo
             state_filter_kalman_demo ofdm_demo crc_demo ratesync_demo
             symbol_timing_estimator_demo cellular_downlink_demo
              lock_combine_demo error_rate_demo bch_demo sync_finder_demo
              ccsds_uplink_demo chunking_demo)
    add_executable(${_ex} ${_ex}.c)
    target_include_directories(${_ex} PRIVATE
        ${CMAKE_SOURCE_DIR}/native/inc
        ${CMAKE_BINARY_DIR}/native/inc
        ${CMAKE_SOURCE_DIR}/native/tests) # dp_test.h
    target_link_libraries(${_ex} PRIVATE doppler_lib_static ${DP_MATH_LIBRARY})
    set_target_properties(${_ex} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endforeach()

# ── Threaded and streaming examples ────────────────────────────────────────
# Threads go through dp_thread.h, so the threaded examples build everywhere;
# the streaming ones need the NATS stream layer, i.e. DP_WITH_STREAM (#1575).

find_package(Threads REQUIRED)
# The pool runs its receivers and the searcher's tiles across threads
# (dp_parallel.h); glibc < 2.34 needs -lpthread on the final link.
# ring_threaded_demo is a producer thread against a blocking wait()
# (dp_thread.h); ring_backed_demo names its file in the temp directory.
foreach(_ex async_dsss_pool_demo async_dsss_receiver_lifecycle async_dsss_own_link
             delay_doppler_batch_demo delay_doppler_bank_demo
             ring_threaded_demo ring_backed_demo pool_demo live_view_demo)
    add_executable(${_ex} ${_ex}.c)
    target_include_directories(${_ex} PRIVATE
        ${CMAKE_SOURCE_DIR}/native/inc
        ${CMAKE_BINARY_DIR}/native/inc
        ${CMAKE_SOURCE_DIR}/native/tests) # dp_test.h
    target_link_libraries(${_ex} PRIVATE doppler_lib_static Threads::Threads ${DP_MATH_LIBRARY})
    set_target_properties(${_ex} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endforeach()
target_link_libraries(async_dsss_pool_demo PRIVATE doppler_console_static)
if(DP_WITH_STREAM)
    foreach(_ex transmitter receiver pipeline_demo spectrum_analyzer
                graceful_shutdown_demo spool_follow_demo
                stream_clean_stop_demo)
        add_executable(${_ex} ${_ex}.c)
        target_include_directories(${_ex} PRIVATE
            ${CMAKE_SOURCE_DIR}/native/inc
            ${CMAKE_BINARY_DIR}/native/inc)
        # libnats_static.a internally uses pthreads; glibc < 2.34 needs
        # explicit -lpthread on the final link line.
        target_link_libraries(${_ex} PRIVATE
            doppler_lib_static
            $<TARGET_OBJECTS:stream_core_obj>
            telemetry_core
            nats_vendor_static
            Threads::Threads ${DP_MATH_LIBRARY})
        set_target_properties(${_ex} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    endforeach()
    # The programs of docs/guide/interrupt.md: none ends by itself, so
    # test_stop_patterns.py runs them and stops each.
    file(GLOB _stops CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/stop/*.c)
    foreach(_stop ${_stops})
        get_filename_component(_ex ${_stop} NAME_WE)
        add_executable(stop_${_ex} ${_stop})
        target_include_directories(stop_${_ex} PRIVATE
            ${CMAKE_SOURCE_DIR}/native/inc
            ${CMAKE_BINARY_DIR}/native/inc)
        target_link_libraries(stop_${_ex} PRIVATE
            doppler_lib_static
            $<TARGET_OBJECTS:stream_core_obj>
            telemetry_core
            nats_vendor_static
            Threads::Threads ${DP_MATH_LIBRARY})
        set_target_properties(stop_${_ex} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/stop)
    endforeach()
    # deploy/docker/stream_tool.c, the KEDA producer/consumer deploy/README.md
    # documents. Its only recipe was deploy/docker/Dockerfile, which no
    # workflow builds, so it went ten weeks without compiling while every
    # gate stayed green (#2100). Built here, it fails `make build` and every
    # CI leg that builds. It links the shipped archive, doppler_stream_static
    # (nats.c folded in and respelled dp__v_*), as the Dockerfile does, so a
    # break in that merge fails here too, not only in the image. Not on
    # Windows: it is a POSIX container tool (<unistd.h>, usleep).
    if(NOT WIN32)
        add_executable(stream_tool
            ${CMAKE_SOURCE_DIR}/deploy/docker/stream_tool.c)
        target_link_libraries(stream_tool PRIVATE doppler_stream_static)
        set_target_properties(stream_tool PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/deploy)
    endif()
endif()

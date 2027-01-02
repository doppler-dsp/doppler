# stream_core_obj — C-only object library used by both the Python
# extension and the standalone streaming examples.
# nats_vendor_static provides NATS headers and the static libnats.a (the
# nats:// transport; pure C, TLS/STAN off — see the root CMakeLists).
# Every platform: nats.c ships a Windows port, threads go through dp_thread.h
# and Threads::Threads, and the wall clock through timing_core (#1575).
# tlm_sink.c is the telemetry NATS sink (stream/tlm_sink.h): stream-
# component code because it publishes through dp_pub_*. Its dp_tlm_read
# reference resolves against dp_tlm_core, which lives in the core lib
# — consumers link doppler::stream alongside the core; targets here that
# embed stream_core_obj directly link dp_tlm_core explicitly.
if(DP_WITH_STREAM) # see the root CMakeLists (#1575)

add_library(stream_core_obj OBJECT stream_core.c stream_nats.c
    tlm_sink.c)
target_include_directories(stream_core_obj PUBLIC
    ${CMAKE_SOURCE_DIR}/native/inc)
target_link_libraries(stream_core_obj PUBLIC
    nats_vendor_static)
set_target_properties(stream_core_obj PROPERTIES
    POSITION_INDEPENDENT_CODE ON)

  add_executable(bench_stream
      ${CMAKE_SOURCE_DIR}/native/benchmarks/bench_stream.c)
  target_link_libraries(bench_stream PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(bench_stream PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc)
  set_target_properties(bench_stream PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native/benchmarks")

# The wire format itself: layout, magic, BLUE codes, flag mask. No broker,
# so unlike the round-trip tests below it runs everywhere -- which is the
# point, since the layout is what a third party implements from stream.h.
# Windows included since #1575 (closes #1361).
add_executable(test_stream_wire
    ${CMAKE_SOURCE_DIR}/native/tests/test_stream_wire.c)
target_link_libraries(test_stream_wire PRIVATE
    $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
    dp_tlm_core timing_core
    nats_vendor_static
    ${DP_MATH_LIBRARY} Threads::Threads)
target_include_directories(test_stream_wire PRIVATE
    ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_stream_wire COMMAND test_stream_wire)

  add_executable(test_stream_nats_core
      ${CMAKE_SOURCE_DIR}/native/tests/stream/test_stream_nats_core.c)
  target_link_libraries(test_stream_nats_core PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  # The vendored nats headers, for the one test that must forge a frame
  # doppler's own writers cannot emit (an unparseable one). The target
  # already links nats_vendor_static; this only lets it see the header.
  target_include_directories(test_stream_nats_core PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc
      ${CMAKE_SOURCE_DIR}/native/tests
      ${CMAKE_SOURCE_DIR}/vendor/nats.c/src)
  add_test(NAME test_stream_nats_core COMMAND test_stream_nats_core)
  set_tests_properties(test_stream_nats_core PROPERTIES
      SKIP_RETURN_CODE 77)

  # Nine jobs at full speed, which only Ctrl+C ends: no ctest, because
  # src/doppler/interrupt/tests/test_ctrl_c.py starts each and presses once.
  add_executable(full_speed
      ${CMAKE_SOURCE_DIR}/native/tests/stream/full_speed.c)
  target_link_libraries(full_speed PRIVATE
      doppler_lib_static
      $<TARGET_OBJECTS:stream_core_obj>
      telemetry_core
      nats_vendor_static
      Threads::Threads ${DP_MATH_LIBRARY})
  target_include_directories(full_speed PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc
      ${CMAKE_SOURCE_DIR}/native/tests
      ${CMAKE_BINARY_DIR}/native/inc)
  set_target_properties(full_speed PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native/tests")

  # An ack racing its Pull's destroy (#2016). GNU ld and lld route
  # doppler's call to natsMsg_Ack through the test's __wrap_natsMsg_Ack,
  # which holds one ack in flight so the test can see a teardown that waits
  # for it. ld64 and link.exe have no --wrap: there the binary
  # still builds, and SKIPS (77), because without the hold it cannot fail.
  add_executable(test_stream_nats_ackrace
      ${CMAKE_SOURCE_DIR}/native/tests/test_stream_nats_ackrace.c)
  target_link_libraries(test_stream_nats_ackrace PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(test_stream_nats_ackrace PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc
      ${CMAKE_SOURCE_DIR}/vendor/nats.c/src)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(test_stream_nats_ackrace PRIVATE
        "LINKER:--wrap=natsMsg_Ack")
    target_compile_definitions(test_stream_nats_ackrace PRIVATE
        DP_TEST_HOLD_NATS_ACK=1)
  endif()
  add_test(NAME test_stream_nats_ackrace COMMAND test_stream_nats_ackrace)
  set_tests_properties(test_stream_nats_ackrace PROPERTIES
      SKIP_RETURN_CODE 77)

  # A context destroyed during another thread's call on it (#2063). The
  # receives run on every platform; the sends are held inside nats.c with
  # --wrap, as above, and print a SKIP line where the linker has none.
  add_executable(test_stream_nats_close
      ${CMAKE_SOURCE_DIR}/native/tests/stream/test_stream_nats_close.c)
  target_link_libraries(test_stream_nats_close PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(test_stream_nats_close PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc
      ${CMAKE_SOURCE_DIR}/native/tests
      ${CMAKE_SOURCE_DIR}/vendor/nats.c/src)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    foreach(fn natsConnection_Publish natsConnection_PublishRequest
               js_Publish natsConnection_FlushTimeout
               natsConnection_DrainTimeout natsSubscription_Fetch
               natsSubscription_NextMsg natsCondition_AbsoluteTimedWait)
      target_link_options(test_stream_nats_close PRIVATE
          "LINKER:--wrap=${fn}")
    endforeach()
    target_compile_definitions(test_stream_nats_close PRIVATE
        DP_TEST_HOLD_NATS_CALLS=1)
  endif()
  add_test(NAME test_stream_nats_close COMMAND test_stream_nats_close)
  set_tests_properties(test_stream_nats_close PROPERTIES
      SKIP_RETURN_CODE 77)

  # A context destroyed while the server has stopped reading and the socket
  # is full (#4122): a relay in the test stands between it and the broker.
  add_executable(test_stream_nats_stalled
      ${CMAKE_SOURCE_DIR}/native/tests/stream/test_stream_nats_stalled.c)
  target_link_libraries(test_stream_nats_stalled PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(test_stream_nats_stalled PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc
      ${CMAKE_SOURCE_DIR}/native/tests)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(test_stream_nats_stalled PRIVATE
        "LINKER:--wrap=pthread_create" "LINKER:--wrap=send")
    target_compile_definitions(test_stream_nats_stalled PRIVATE
        DP_TEST_WRAPS=1)
  endif()
  add_test(NAME test_stream_nats_stalled COMMAND test_stream_nats_stalled)
  set_tests_properties(test_stream_nats_stalled PROPERTIES
      SKIP_RETURN_CODE 77)

  # Telemetry-ring -> NATS round-trip (skips without a live broker, like
  # test_stream_nats_core).
  add_executable(test_tlm_sink
      ${CMAKE_SOURCE_DIR}/native/tests/test_tlm_sink.c)
  target_link_libraries(test_tlm_sink PRIVATE
      $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
      dp_tlm_core timing_core
      nats_vendor_static
      ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(test_tlm_sink PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc)
  add_test(NAME test_tlm_sink COMMAND test_tlm_sink)
  set_tests_properties(test_tlm_sink PROPERTIES
      SKIP_RETURN_CODE 77)

  # tlm_sink's loss accounting, transport-free (#2011): the test compiles
  # tlm_sink.c itself beside stand-in dp_pub_* functions that take or
  # refuse each publish on cue, so it needs no broker and no NATS.
  add_executable(test_tlm_sink_lost
      ${CMAKE_SOURCE_DIR}/native/tests/test_tlm_sink_lost.c
      ${CMAKE_CURRENT_SOURCE_DIR}/tlm_sink.c)
  target_link_libraries(test_tlm_sink_lost PRIVATE
      dp_tlm_core ${DP_MATH_LIBRARY} Threads::Threads)
  target_include_directories(test_tlm_sink_lost PRIVATE
      ${CMAKE_SOURCE_DIR}/native/inc ${CMAKE_SOURCE_DIR}/native/tests)
  add_test(NAME test_tlm_sink_lost COMMAND test_tlm_sink_lost)

if(BUILD_PYTHON)
    Python3_add_library(stream MODULE WITH_SOABI stream_ext.c)
    target_link_libraries(stream PRIVATE
        $<TARGET_OBJECTS:stream_core_obj> $<TARGET_OBJECTS:dp_interrupt_obj>
        dp_tlm_core timing_core
        nats_vendor_static
        Python3::NumPy
        ${DP_MATH_LIBRARY} Threads::Threads)
    target_include_directories(stream PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
    set_target_properties(stream PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${PYTHON_PACKAGE_DIR}/stream")
endif()

else() # DP_WITH_STREAM
    dp_test_not_here(test_stream_wire "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_stream_nats_core "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_stream_nats_ackrace "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_stream_nats_close "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_stream_nats_stalled "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_tlm_sink "${DP_STREAM_OFF_WHY}")
    dp_test_not_here(test_tlm_sink_lost "${DP_STREAM_OFF_WHY}")
endif() # DP_WITH_STREAM

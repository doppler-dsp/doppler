# C-level test — buffer/buffer.h is header-only (no _core.c to link). This is
# the only buffer gate on the macOS C job, which runs without BUILD_PYTHON, so
# it lives outside the guard below.
# dp_interrupt_obj: buffer.h is header-only, but its wait() now consults the
# interrupt flag, whose one definition lives in the core. These targets embed
# objects rather than linking libdoppler, so they need it named here.
add_executable(test_buffer_core
               ${CMAKE_SOURCE_DIR}/native/tests/buffer/test_buffer_core.c
               $<TARGET_OBJECTS:dp_interrupt_obj>)
target_include_directories(test_buffer_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/tests)
# Threads: the end-of-stream ordering can only be exercised with a consumer
# already spinning while the producer writes and closes.
find_package(Threads REQUIRED)
target_link_libraries(test_buffer_core PRIVATE Threads::Threads)
target_include_directories(test_buffer_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc)
add_test(NAME test_buffer_core COMMAND test_buffer_core)

# The framed face (DECLARE_DP_BUFFER_FRAMES) is header-only like the ring it
# sits on, so its test lives beside test_buffer_core for the same reason.
add_executable(test_framer_core
               ${CMAKE_SOURCE_DIR}/native/tests/buffer/test_framer_core.c
               $<TARGET_OBJECTS:dp_interrupt_obj>)
target_include_directories(test_framer_core
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_framer_core COMMAND test_framer_core)

# dp_parallel.h is header-only too (the bounded parallel-for and the
# persistent pool), so its test lives beside buffer's for the same reason:
# nothing to link, and this CMakeLists is hand-owned. Threads for real.
add_executable(test_dp_parallel
               ${CMAKE_SOURCE_DIR}/native/tests/test_dp_parallel.c)
target_link_libraries(test_dp_parallel PRIVATE Threads::Threads)
target_include_directories(test_dp_parallel
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_parallel COMMAND test_dp_parallel)

# The same header with its thread calls counted, refused or muted by macros.
# A broken pool hangs rather than fails, so this test has its own timeout.
add_executable(test_dp_parallel_faults
               ${CMAKE_SOURCE_DIR}/native/tests/test_dp_parallel_faults.c)
target_link_libraries(test_dp_parallel_faults PRIVATE Threads::Threads)
target_include_directories(test_dp_parallel_faults
                           PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
                                   ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_dp_parallel_faults COMMAND test_dp_parallel_faults)
set_tests_properties(test_dp_parallel_faults PROPERTIES TIMEOUT 60)

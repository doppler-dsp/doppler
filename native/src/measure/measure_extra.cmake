# Hand-owned (jm includes it and never overwrites it).
#
# dp_loop_bn(): the delivered noise bandwidth of any tracking loop, and its
# multisine drive. A module-level free function beside dp_coherent_freq(); it
# composes fft_core, so the object library links against it where it is used.
target_sources(measure_core PRIVATE ${CMAKE_CURRENT_LIST_DIR}/dp_loop_bn.c)

add_executable(test_loop_bn
    ${CMAKE_SOURCE_DIR}/native/tests/measure/test_loop_bn.c)
target_link_libraries(test_loop_bn PRIVATE
    measure_core
    fft_core
    spectral_core
    psd_core
    acc_trace_core
    loop_filter_core
    ${JM_MATH_LIBRARY})
target_include_directories(test_loop_bn
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
            ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_loop_bn COMMAND test_loop_bn)

# dp_loop_bn_twin() (the same source file): the known-answer test.
add_executable(test_loop_bn_twin
    ${CMAKE_SOURCE_DIR}/native/tests/measure/test_loop_bn_twin.c)
target_link_libraries(test_loop_bn_twin PRIVATE
    measure_core
    fft_core
    spectral_core
    psd_core
    acc_trace_core
    loop_filter_core
    ${JM_MATH_LIBRARY})
target_include_directories(test_loop_bn_twin
    PRIVATE ${CMAKE_SOURCE_DIR}/native/inc
            ${CMAKE_SOURCE_DIR}/native/tests)
add_test(NAME test_loop_bn_twin COMMAND test_loop_bn_twin)

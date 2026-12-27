# awgn_core: test_despreader_core's telemetry case takes the shipped noise.
# The test's alone; the Despreader does not use it.
target_link_libraries(test_despreader_core PRIVATE awgn_core)

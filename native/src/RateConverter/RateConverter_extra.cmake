# Threads for the "separate instances on separate threads" section of
# test_RateConverter_core (native/tests/dp_thread_test.h, #3746 item 2): the binding
# releases the GIL around this object's executes, and that test is the C
# half of the claim, run under `make test-tsan` as a race check too.
find_package(Threads REQUIRED)
target_link_libraries(test_RateConverter_core PRIVATE Threads::Threads)

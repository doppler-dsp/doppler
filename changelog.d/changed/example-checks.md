- **The C examples share one set of checks.** Twelve of them each defined a
    `CHECK` macro; they use `DP_REQUIRE` and its new forms from
    `native/tests/dp_test.h` now, and `make lint` refuses a new copy. An
    example that needs four or more doppler headers includes
    `doppler/doppler.h`
    ([#4136](https://github.com/doppler-dsp/doppler/issues/4136)).

- **No test picks its alignment by the fewest errors any more.** Eleven loops
    in tests and characterizations tried a range of lags and kept the best one,
    which always gives an answer, right or wrong. They detect the lag with
    `BerMeter` or `dp_ber_test.h` now and fail when it is not there, and
    `make lint` refuses a new loop of that kind
    ([#4051](https://github.com/doppler-dsp/doppler/issues/4051)).

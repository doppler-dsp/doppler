- **CF64 FFT batches are faster**, in the default build on one thread: square
    grids from 8 x 8 to 1024 x 1024 take 13 to 33% less time than in v0.91.0
    on x86-64, and 6 to 33% less than the code just before the change on
    aarch64 ([#3768](https://github.com/doppler-dsp/doppler/issues/3768)).
    A `DOPPLER_NATIVE=ON` build on x86-64 gains too when a grid is repeated,
    but some grids with a side of 800 or more are 2 to 20% slower when each
    call follows other work ([#3962](https://github.com/doppler-dsp/doppler/issues/3962)).
    A batch's last bits may now differ from a single call's, within the same
    error bound.

- **`PN(length=9)` is a whole call.** In Python the seed is 1 unless you give
    one. It was 0, which is never allowed, so leaving it out always failed. C
    does not change ([#4255](https://github.com/doppler-dsp/doppler/issues/4255)).

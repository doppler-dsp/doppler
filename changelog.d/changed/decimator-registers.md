- **Resampling down with the built-in filter is 3.4 to 3.6 times faster on
    x86-64 and 4.5 to 4.6 times on aarch64**
    ([#3970](https://github.com/doppler-dsp/doppler/issues/3970)), portable
    build, for `Resampler` and everything built on it
    ([the recorded times](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/resample/tests/validation/resamp/results.md)).
    Same filter and same timing; samples differ from 0.92.0's by float
    rounding only.

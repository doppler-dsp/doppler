- **Upsampling small blocks from Python can take about 3 µs more a call**:
    a `Resampler(2.0)` on 1,024 samples goes from 12.8 to 15.7 µs, until the
    program has freed any large array. The filter is as fast as before
    ([#4104](https://github.com/doppler-dsp/doppler/issues/4104)).

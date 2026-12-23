- **Resampling down with the built-in filter is several times faster**
    ([#3970](https://github.com/doppler-dsp/doppler/issues/3970)), for
    `Resampler` and everything built on it. Same filter and same timing;
    samples differ from 0.92.0's by float rounding only.

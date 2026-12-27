- **The rate a resampler really runs at.** `Resampler.actual_rate`
    (`dp_resamp_get_actual_rate()` in C) is the rate of `execute()`, which is
    `rate` cut to a 32-bit step. Use it to place output `k` of a long stream on
    the input: at 11 MSa/s the rate asked for can be a sample off after 6.5
    minutes. See [the resampler's design](docs/design/RESAMPLER.md)
    ([#4179](https://github.com/doppler-dsp/doppler/issues/4179)).

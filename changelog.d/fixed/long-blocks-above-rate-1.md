- **`RateConverter`, `MatchedRateConverter` and `Resampler` return all of a
    long block above rate 1.** `RateConverter(1.711).execute(x)` with 300,001
    samples returned 300,001 of the 513,302 it owed, with no error, and
    `Resampler` stopped it there too, leaving `consumed` to say
    so. Python's `execute()` now allocates what the block needs instead of
    at least 65,536 samples
    ([#2660](https://github.com/doppler-dsp/doppler/issues/2660),
    [#4104](https://github.com/doppler-dsp/doppler/issues/4104)).

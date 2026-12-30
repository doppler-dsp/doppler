- **The FFT benchmark runs in about a fortieth of the time.** The 35
    `many_cols_gather` rows time widths no caller can choose, and took 98 % of
    it. They are a sweep of their own now, `make bench-fft-gather-sweep`; the
    other 197 rows are as they were
    ([#4274](https://github.com/doppler-dsp/doppler/issues/4274)).

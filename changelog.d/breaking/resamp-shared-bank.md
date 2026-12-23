- **Default resamplers share one filter bank, computed once**
    ([#3775](https://github.com/doppler-dsp/doppler/issues/3775)): creating
    another designs no filter, with the same taps bit for bit
    (`bench_resamp_core` times one as `create[default]`). Breaking for C
    binaries built against the old header: `resamp_state_t` grew, so rebuild
    them; its `bank` is now `const`, and `bank_own` is the copy
    `dp_resamp_create_custom()` made. Saved states still load.

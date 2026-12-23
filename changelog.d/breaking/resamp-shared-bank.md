- **Default resamplers share one filter bank, computed once a process**
    ([#3775](https://github.com/doppler-dsp/doppler/issues/3775)): creating
    another takes under 1 us instead of 1.3 to 1.8 ms, with the same taps bit
    for bit. Breaking for C binaries built against the old header:
    `resamp_state_t` grew, so rebuild them; its `bank` is now `const`, and
    `bank_own` is the copy `dp_resamp_create_custom()` made. Saved states
    still load.

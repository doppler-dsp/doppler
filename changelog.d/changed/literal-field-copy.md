- **A frame's literal fields are written faster**: `dp_wfm_seq_bits()` copies
    many bits at a time, and the bits are the same. A sync marker and 1,784
    payload bits take 0.053 us instead of 0.45 on x86
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

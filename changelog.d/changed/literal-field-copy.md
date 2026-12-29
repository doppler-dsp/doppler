- **A frame's literal fields are written faster**: `dp_wfm_seq_bits()` copies
    many bits at a time, and the bits are the same
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

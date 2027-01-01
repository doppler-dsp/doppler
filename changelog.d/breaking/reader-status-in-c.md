- **C: two `Reader` functions return a status.**
    `dp_wfm_reader_get_num_samples()` writes the count through a pointer and
    returns `DP_ERR_INVALID` for a pipe whose length is not known yet, and
    `dp_wfm_reader_reset()` returns `int`. Python is unchanged.
    ([#4308](https://github.com/doppler-dsp/doppler/issues/4308))

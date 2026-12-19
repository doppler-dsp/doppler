- **A state saved by an `AsyncDsssReceiver` or `AsyncDsssPool` whose refine
    count changed is refused on restore**
    ([#3785](https://github.com/doppler-dsp/doppler/issues/3785)). The count
    no longer follows the sample rate's factors: it is 10 at the default
    `refine_max_error_db`, where a rate of 2 samples a chip had 11. A state
    saved where it was already 10, such as the CCSDS 415.1 receivers', still
    loads. `dp_dll_lookback_segments()` (C) no longer returns a divisor of
    the period.

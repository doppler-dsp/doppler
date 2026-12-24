- **`MpskReceiver.sync_locked` no longer falls in the preamble of framed BPSK.**
    The timing lock averaged every symbol, and a stretch without sign changes
    read as a shut eye. For BPSK with the DTTL detector it now looks only at the
    symbols whose sign changes, 66 a decision against a level of 0.88, and holds
    its answer where there are none
    ([#4040](https://github.com/doppler-dsp/doppler/issues/4040)).

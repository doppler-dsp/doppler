- **`RateSync(ted="dttl_inphase").locked` no longer falls in the preamble of framed BPSK.**
    The timing lock averaged every symbol, and a stretch without sign changes
    read as a shut eye. With this detector it now looks only at the symbols whose
    sign changes, 66 a decision against a level of 0.88, and holds its answer
    where there are none. `AsyncDsssReceiver`'s timing lock is the same one
    ([#4040](https://github.com/doppler-dsp/doppler/issues/4040)).

- **The MPSK and async DSSS receivers take the lock hold for BPSK.**
    `configure_hold(hold_k)` on `MpskReceiver`, `BpskReceiver` and
    `AsyncDsssReceiver` sets the threshold on the timing loop: a block whose
    decisions have fewer than `hold_k` sign transitions freezes the timing
    lock ([D9 §12 row 4](https://github.com/doppler-dsp/doppler/blob/main/docs/design/async-dsss-receiver-measurements.md)).
    The symbol path feeds the hold each carrier-corrected BPSK decision. It is
    sized for BPSK only: a nonzero threshold at M != 2 raises `ValueError`
    (the M > 2 sizing is [#3578](https://github.com/doppler-dsp/doppler/issues/3578)).
    Off by default; the threshold is state and round-trips through the blob.

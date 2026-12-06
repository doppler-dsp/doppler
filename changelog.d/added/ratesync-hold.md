- **RateSync's lock takes the hold: a block whose decisions barely change
    does not decide the lock.** `note_decision(d)` records each
    carrier-corrected decision and `configure_hold(hold_k)` sets the threshold;
    a block whose decision window has fewer than `hold_k` transitions freezes
    the lock. The count lags its block by one symbol (declared in
    [D9 §12 row 4](https://github.com/doppler-dsp/doppler/blob/main/docs/design/async-dsss-receiver-measurements.md)),
    and an owner that notes no decisions keeps today's lock. Off by default.
    The state is version 4.

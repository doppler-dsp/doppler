- **`symbol_locked` and `demod_carrier_locked` are now one test**, so they are
    always equal. It decides once a block of symbols, not on a running average,
    so both come later. With `Ccsds415Receiver` the first lock is 35 to 55 ms
    later in the median and up to 0.1 s at 4 dB Es/N0, and the release 5 to 12 ms
    ([measured](docs/design/async-dsss-receiver-measurements.md#1236-what-was-measured-2026-12-25-how-much-later-the-symbol-lock-comes)).
    The block and its counts are sized from `cn0_dbhz`. `get_sym_lock_rule()` counts blocks,
    and `lock_metric` holds its value between them. The probes `sym.num` and
    `sym.den` are the sums of the block now filling, no longer averages. A receiver given a short
    `lost_confirm_s` waits at least as long as the first lock needs ([#4040](https://github.com/doppler-dsp/doppler/issues/4040)).

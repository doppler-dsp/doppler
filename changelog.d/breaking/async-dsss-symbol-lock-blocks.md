- **`symbol_locked` and `demod_carrier_locked` are now one test**, so they are
    always equal. It decides once a block of symbols, not on a running average,
    so lock and release can come a few blocks, 10 to 40 ms, later. The block and
    its counts are sized from `cn0_dbhz`. `get_sym_lock_rule()` counts blocks,
    and `lock_metric` holds its value between them. The probes `sym.num` and
    `sym.den` are the sums of the block now filling; they were averages, so a
    plot of them changes shape without an error. A receiver given a short
    `lost_confirm_s` waits, before its first lock, as long as this lock needs to
    declare as well ([#4040](https://github.com/doppler-dsp/doppler/issues/4040)).

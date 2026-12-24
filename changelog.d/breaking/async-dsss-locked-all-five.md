- **`AsyncDsssReceiver.locked` now means all five lock flags are up**: code,
    carrier, demodulator carrier, symbol and timing. Read `symbol_locked` for
    the old meaning. `locked` holds at or above the `cn0_dbhz` the receiver was
    given, and there drops falsely at most 1 time in 1,000 over 600 s.
    `sync_locked` waits for the timing rate to settle, and `carrier_locked`
    reads 0 in a coast. Older saved state is refused (version 33)
    ([#4040](https://github.com/doppler-dsp/doppler/issues/4040),
    [#3505](https://github.com/doppler-dsp/doppler/issues/3505)).

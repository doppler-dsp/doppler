- **`AsyncDsssReceiver.locked` now means all five lock flags are up**: code,
  carrier, demodulator carrier, symbol and timing. It was the symbol detector
  alone, which is now `symbol_locked`. Read `symbol_locked` to keep the old
  meaning. `locked` holds for signals at or above the `cn0_dbhz` the receiver
  was given: a weaker one can decode while it reads 0. `sync_locked` waits for
  the timing rate to settle, and `carrier_locked` reads 0 in a coast. Saved
  state is version 30, so older state is refused
  ([#4040](https://github.com/doppler-dsp/doppler/issues/4040),
  [#3505](https://github.com/doppler-dsp/doppler/issues/3505)).

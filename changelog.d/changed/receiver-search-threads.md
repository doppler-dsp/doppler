- **`AsyncDsssReceiver` and `Ccsds415Receiver` search on up to four threads
    by default**, not on every core
    ([#4037](https://github.com/doppler-dsp/doppler/issues/4037),
    [guide](docs/guide/dsss-receivers.md)). The symbols do not change.
    `set_threads(0)` asks for every core, as before. `AsyncDsssPool` and the
    standalone `Correlator` keep their own defaults.

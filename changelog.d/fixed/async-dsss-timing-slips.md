- **`AsyncDsssReceiver` slips a symbol less often at 4 dB.** For BPSK its
    timing loop also read a rail that holds only noise; it now reads the
    in-phase rail alone.
    `RateSync` takes the detector as `ted="dttl_inphase"`
    ([guide](docs/guide/tracking-loops.md)).
    ([#3132](https://github.com/doppler-dsp/doppler/issues/3132),
    [#3598](https://github.com/doppler-dsp/doppler/issues/3598))

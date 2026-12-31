- **`Ccsds415Receiver` and `Ccsds415Pool` ask only for what varies on their
    link.** `symbol_rate` is new, `fade_hold_s` and `refine` are filled in, and
    arguments given by position have moved: name them. For other settings build
    `AsyncDsssReceiver` or `AsyncDsssPool`. In C, `sample_rate, symbol_rate`
    now follow `carrier_freq_hz`
    ([before and after](docs/guide/dsss-receivers.md#from-a-window-to-a-frame),
    [#4267](https://github.com/doppler-dsp/doppler/issues/4267)).

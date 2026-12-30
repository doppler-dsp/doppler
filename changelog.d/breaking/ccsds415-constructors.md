- **`Ccsds415Receiver` and `Ccsds415Pool` ask only for what varies on their
    link.** `fade_hold_s` and `refine` are filled in, and `symbol_rate` is
    new; `rx.fade_hold_s = 0.1` still sets the first. Arguments given by
    position have moved: name them. For any other setting build
    `AsyncDsssReceiver` or `AsyncDsssPool`. In C,
    `dp_async_dsss_receiver_create_ccsds415()`,
    `dp_async_dsss_pool_create_ccsds415()` and `dp_ccsds_415_rx()` take
    `sample_rate, symbol_rate` right after `carrier_freq_hz`, and
    `fade_hold_s` and `refine` no longer
    ([before and after](docs/guide/dsss-receivers.md#from-a-window-to-a-frame),
    [#4267](https://github.com/doppler-dsp/doppler/issues/4267)).

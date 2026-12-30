- **`Ccsds415Receiver` and `Ccsds415Pool` ask only for what varies on their
    link.** `fade_hold_s`, `refine`, `frame`, `max_errors`, `target_errors` and
    `conf` are filled in; for others build `AsyncDsssReceiver` or
    `AsyncDsssPool`. In C, `dp_async_dsss_receiver_create_ccsds415 (code, len,   fc, 0.3, true, fs, true, rs, frame, -1, 0, 0.0, &why)` is now `(code, len,   fc, fs, rs, true, &why)`, and `dp_ccsds_415_rx()` takes the same
    ([before and after](docs/guide/dsss-receivers.md#from-a-window-to-a-frame),
    [#4267](https://github.com/doppler-dsp/doppler/issues/4267)).

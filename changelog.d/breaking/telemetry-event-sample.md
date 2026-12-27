- **A telemetry record's `n` is the input sample its event fell on**, and no
    longer the index of the block it was reported in, for `Dll`, `Costas`,
    `RateSync`, `SymbolSync`, `MpskReceiver`, `Correlator`,
    `CarrierAcquisition` and `Despreader`. Code that added its own offset within
    the block has to stop. C code that steps one by hand and flushes it attaches
    with `_set_telemetry_on(…, 0)` for the block's index. Saved states of `Dll`,
    `Costas` and `SymbolSync`, and of objects holding one, are refused. See
    [the guide](docs/guide/telemetry.md#event-sample)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).

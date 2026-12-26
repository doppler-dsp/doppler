- **States saved from `StateFilter` or `Costas` by an earlier version are
    refused**, and with them those of `Despreader` and `DsssReceiver`, which
    hold a `Costas`. The third-order filter's state now has the estimate a
    coast runs on. Save the state again with this version
    ([#4144](https://github.com/doppler-dsp/doppler/issues/4144)).

- **States saved from `StateFilter`, `Costas` or `CarrierNda` by an earlier
    version are refused.** The same goes for what holds one: `Despreader`,
    `DsssReceiver`, the async DSSS receivers and `AsyncDsssPool`. A third-order
    loop's state now has the estimate a coast runs on. Save the state again
    with this version
    ([#4144](https://github.com/doppler-dsp/doppler/issues/4144),
    [#4145](https://github.com/doppler-dsp/doppler/issues/4145)).

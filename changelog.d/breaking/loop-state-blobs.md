- **States saved from `Dll` or `CarrierNda` by an earlier version are
    refused.** The same goes for what holds one: `Despreader`,
    `DsssReceiver`, the async DSSS receivers and `AsyncDsssPool`. The carrier
    loop's state now has the point it returns to after a dropout, and the code
    loop's where its code periods ended. Save the state again with this version
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).

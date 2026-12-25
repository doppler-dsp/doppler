- **States saved from `CarrierNda` by an earlier version are refused.** The
    same goes for the async DSSS receivers, which hold one: the carrier
    loop's state now has the point it returns to after a dropout. Save the
    state again with this version
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).

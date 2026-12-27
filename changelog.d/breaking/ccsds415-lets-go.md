- **`Ccsds415Receiver` lets go after 0.3 s without a signal and searches
    again by itself.** It used to stay where it was until `reset()`. In C,
    `dp_ccsds_415_rx()` sets `reacquire` whenever `fade_hold_s` is above 0.
    `fade_hold_s=0.0` gives the earlier default. A caller who passed a time
    and waited for `lost` builds an `AsyncDsssReceiver` with
    `reacquire=False`. `Ccsds415Pool` is unchanged
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

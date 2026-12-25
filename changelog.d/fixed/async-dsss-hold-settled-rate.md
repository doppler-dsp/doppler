- **`AsyncDsssReceiver` comes back from a signal that drops out for a
    second.** With `carrier_freq_hz` set it now keeps only the code rate the
    carrier gives it; without, its loop's own rate. At
    `Ccsds415Receiver`'s lowest C/N0, dropouts soon after the lock came back
    in 44 of 119 trials and now do in all, as do 1,000 of 1,000 cut 5 s in.
    Without `carrier_freq_hz`, a dropout soon after the lock is still often
    lost ([guide](docs/guide/dsss-receivers.md)). In a pool, a receiver on a strong
    signal's code sidelobe is now held until that signal ends ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)).
    Fixes [#4055](https://github.com/doppler-dsp/doppler/issues/4055) and
    [#4086](https://github.com/doppler-dsp/doppler/issues/4086).

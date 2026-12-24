- **`AsyncDsssReceiver` comes back from a signal that drops out for a
    second.** While the signal was gone it kept a code rate that was partly
    its own loop's swing or noise, and drifted off the code. It now keeps the
    rate the carrier gives it. At the lowest C/N0 `Ccsds415Receiver` is
    designed for, dropouts soon after the lock came back in 44 of 119 trials
    and now do in all 119, and those 5 s in come back in 1,000 of 1,000.
    Without `carrier_freq_hz` the receiver keeps its loop's rate, once that
    has settled ([guide](docs/guide/dsss-receivers.md)).
    In a pool, a receiver that sits on a strong signal's code sidelobe is now
    held until that signal ends, where a dropout often freed it before; in 120
    runs no pool took one by itself
    ([#3263](https://github.com/doppler-dsp/doppler/issues/3263)).
    ([#4055](https://github.com/doppler-dsp/doppler/issues/4055),
    [#4086](https://github.com/doppler-dsp/doppler/issues/4086))

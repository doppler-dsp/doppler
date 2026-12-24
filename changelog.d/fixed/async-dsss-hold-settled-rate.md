- **`AsyncDsssReceiver` comes back from a fade that starts soon after it
    locks.** It held a code rate the loop had not settled on, and ran off the
    code at over a chip a second: from random starts, 15 of 30 one-second,
    20 dB fades came back at 45 dB-Hz. All 30 do now, and a second fade soon
    after the first is covered too. In a pool, a receiver that sits on a
    strong signal's code sidelobe is now held until that signal ends, where
    a dropout often freed it before. In 120 runs no pool took one by itself
    ([guide](docs/guide/dsss-receivers.md),
    [#3263](https://github.com/doppler-dsp/doppler/issues/3263)).
    ([#4055](https://github.com/doppler-dsp/doppler/issues/4055))

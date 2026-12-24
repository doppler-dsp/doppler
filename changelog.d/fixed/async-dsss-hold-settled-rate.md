- **`AsyncDsssReceiver` comes back from a fade that starts soon after it
    locks.** It held a code rate the loop had not settled on, and ran off the
    code at over a chip a second: from random starts, 15 of 30 one-second,
    20 dB fades came back at 45 dB-Hz. All 30 do now, and a second fade soon
    after the first is covered too
    ([design](docs/design/async-dsss-receiver.md)).
    ([#4055](https://github.com/doppler-dsp/doppler/issues/4055))

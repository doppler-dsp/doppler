- **An `AsyncDsssReceiver` without `carrier_freq_hz` loses more early
    fades**: 31% of one-second fades soon after the lock come back, 42% did
    before (generic 5 Mcps link, emitter at its nominal frequency, 40 and 45
    dB-Hz). Give the carrier if you know it
    ([guide](docs/guide/dsss-receivers.md)); `Ccsds415Receiver` always does
    ([#4103](https://github.com/doppler-dsp/doppler/issues/4103)).

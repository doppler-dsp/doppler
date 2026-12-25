- **`AsyncDsssReceiver` keeps its carrier phase through a short dropout.** It
    went back to an old phase when the signal dropped, so the carrier had to
    be pulled in again on the return. After a 50 ms dropout both locks are now
    back 13 to 39 ms sooner (median, `Ccsds415Receiver` at 4 and 10 dB Es/N0).
    After 1 s there is no gain
    ([measurements](docs/design/async-dsss-receiver-measurements.md#1234-what-was-measured-2026-12-24-the-rate-a-dropout-holds)).
    Fixes [#4091](https://github.com/doppler-dsp/doppler/issues/4091).

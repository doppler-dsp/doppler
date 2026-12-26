- **`MpskReceiver` with `bn_carrier = 0` no longer registers `.car.freq` and
    `.car.nco`.** A carrier loop that is off has no frequency, and the 0 they
    carried read as no offset. Code that asks for either by name now finds none: ask
    only when the loop is on. `.car.e` and `.car.locked` are still there
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

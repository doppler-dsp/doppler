- **One call measures an error rate, or says why it cannot.**
    `BerMeter.measure(rx)` finds where the received symbols sit in what was
    sent, scores the rest and returns the rates with their intervals. With
    `esn0_db` it gives the dB lost against theory too, and `BerMeter.verdict`
    is the first reason not to believe the result. The parts behind it,
    `ber_lock_window` and `detection.det_rate_interval` among them, are bound
    as well. See [Measuring an Error Rate](docs/guide/error-rates.md)
    ([#4110](https://github.com/doppler-dsp/doppler/issues/4110)).

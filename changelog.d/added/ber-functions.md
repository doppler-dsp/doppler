- **`doppler.ber` answers more on its own.** `ber_loss_db` and
    `BerMeter.loss` give the dB a receiver loses against theory,
    `ber_confidence` an interval on counts gathered elsewhere, and
    `ber_lock_window` when every lock flag came up and whether one moved
    after that. `ber_qfunc` is bound too. `detection.det_rate_interval` is
    the interval for a fixed number of trials, such as a detection rate.
    `BerMeter.align_refusal` names the check that refused an alignment, and
    `BerMeter.marker_place()` finds the first stretch of the data that can
    fix one, past an idle pattern
    ([#4110](https://github.com/doppler-dsp/doppler/issues/4110)). See
    [Measuring an Error Rate](docs/guide/error-rates.md).

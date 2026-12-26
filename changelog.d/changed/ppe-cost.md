- **`AsyncDsssReceiver` accepts long rate searches it used to refuse.** Its
    limit on one hand-over estimate counted every chirp rate at the full
    transform length, which a long search has not needed since it is made in
    two passes. `PolynomialPhaseEstimator` now says what an estimate takes at
    most (`dp_ppe_cost()` in C), and the receiver asks it. A search of 9 to
    about 200 rates is counted higher than before, up to half as much again,
    as it can need both passes for nearly every rate
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

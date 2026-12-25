- **`PolynomialPhaseEstimator.performance()` says how long a segment you
    need.** Give it a length, an SNR and a chirp rate: it returns how often the
    estimate is wrong or refused, at most, and how close it is when right. In C
    it is `dp_ppe_performance()`, `dp_ppe_performance_design()` and
    `dp_ppe_meets()`. The async receiver sizes its hand-over with it
    ([guide](docs/guide/dsss-receivers.md),
    [#4098](https://github.com/doppler-dsp/doppler/issues/4098)).

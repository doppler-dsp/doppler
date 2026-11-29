- **The modified Cramér-Rao bound on symbol timing.**
    `doppler.estimation.timing_mcrb()` (`dp_timing_mcrb()` in C) gives the
    least variance of any unbiased timing estimate, for the rectangle and
    the root-raised cosine as the receiver samples them. The estimator's
    validator holds every row at or above it, and
    [a gallery page](docs/gallery/timing-mcrb.md) draws
    `SymbolTimingEstimator`'s error against it.

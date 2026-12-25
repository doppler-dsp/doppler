- **`PolynomialPhaseEstimator.spectrum()` gives the spectrum an estimate reads
    its peak from**, in dB over its mean, ready to draw with the threshold on
    it. In C, `dp_dll_get_code_wraps()` says where the code period ended in the
    samples of the last call, and `dp_correlator_dwell_fill()` how much of the
    search's present dwell is in ([guide](docs/guide/dsss-receivers.md),
    [#4098](https://github.com/doppler-dsp/doppler/issues/4098)).

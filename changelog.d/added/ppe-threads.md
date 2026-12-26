- **`PolynomialPhaseEstimator` takes `set_threads()`**, for a search over chirp
    rates: one thread by default, and the same estimate at any count.
    `AsyncDsssReceiver` passes its own `threads` on
    ([#4148](https://github.com/doppler-dsp/doppler/issues/4148)).

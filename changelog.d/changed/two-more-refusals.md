- **`MovingAverage` and `PolynomialPhaseEstimator` say what is wrong with an
    argument.** They raise a `ValueError` instead of a `MemoryError`. `Specan`,
    `CarrierAcquisition` and the three measures also name the arguments that
    ask for too much memory. A test now gives every class 0, -1 and a value
    too large for each number it takes
    ([#4255](https://github.com/doppler-dsp/doppler/issues/4255)).

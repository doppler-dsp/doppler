- **Thirteen constructors raise `ValueError` where they raised
    `MemoryError`**, and say what to give: `ADC`, `CIC`, `ToneMeasure`,
    `NPRMeasure`, `IMDMeasure`, `FFT`, `FFT2D`, `PN`, `Gold`, `Specan`,
    `CarrierAcquisition`, `MovingAverage` and `PolynomialPhaseEstimator`. An
    `except MemoryError` around a wrong argument has to become
    `except ValueError`
    ([#4255](https://github.com/doppler-dsp/doppler/issues/4255)).

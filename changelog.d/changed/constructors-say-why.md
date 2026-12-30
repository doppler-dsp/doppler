- **Eleven more constructors say what is wrong with an argument.** `ADC`,
    `CIC`, `ToneMeasure`, `NPRMeasure`, `IMDMeasure`, `FFT`, `FFT2D`, `PN`,
    `Gold`, `Specan` and `CarrierAcquisition` raise a `ValueError` that says
    what to give. It was a `MemoryError` without the reason; code that catches
    that has to catch `ValueError`
    ([#4255](https://github.com/doppler-dsp/doppler/issues/4255)).

- **A receding emitter's bursts decode when `DsssBurstReceiver` is given
    `carrier_hz`.** It found them and returned no bits, and lost most bursts
    with no Doppler too. `BurstDemod` also lost the last symbol at some code
    lengths and sample rates. A `carrier_hz` not above the Doppler range
    searched is now refused, and `min_gap` and `retain_span` grow by a few
    samples ([#4225](https://github.com/doppler-dsp/doppler/issues/4225)).

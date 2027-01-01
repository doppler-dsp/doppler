- **A call that could not take its whole block raises `RuntimeError`** instead
    of returning a short array: `execute()` and the steered block calls of
    `Resampler`, `RateConverter`, `DDC`, `Ddcr`, their matched forms and
    `DopplerChannel`. `RateConverter` returned an empty array when it got no
    memory for the block. [What to do then](https://doppler-dsp.github.io/doppler/guide/resampling/#if-a-block-is-lost)
    ([#4283](https://github.com/doppler-dsp/doppler/issues/4283)).

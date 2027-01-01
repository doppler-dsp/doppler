- **C programs can ask whether a block call took its whole block:**
    `dp_RateConverter_consumed()`, `dp_ddc_consumed()` and
    `dp_ddcr_consumed()` return the block's length, or 0 when input or outputs
    were lost. Keeping the count adds about 0.2 to 1.2 ns to each call
    on x86-64, whatever the block's length
    ([#4283](https://github.com/doppler-dsp/doppler/issues/4283)).

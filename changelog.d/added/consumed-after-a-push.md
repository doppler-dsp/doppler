- **A C program can ask whether a push lost anything.** After any
    `execute_ctrl_push` form, `dp_resamp_consumed()`,
    `dp_RateConverter_consumed()`, `dp_ddc_consumed()` and
    `dp_ddcr_consumed()` return 1, or 0 when an output had no room. A push
    takes up to about 0.3 ns longer
    ([#4299](https://github.com/doppler-dsp/doppler/issues/4299)).

- **The size calls of `execute_ctrl()` take the block's length and the
    control**, on `RateConverter`, `Resampler`, `DDC`, `Ddcr` and their
    matched forms; those of `execute_ctrl_push()` take the control
    ([#2660](https://github.com/doppler-dsp/doppler/issues/2660)):
    `dp_RateConverter_execute_ctrl_max_out (rc)` is now
    `dp_RateConverter_execute_ctrl_max_out (rc, x_len, ctrl)`. `Resampler`
    takes one control a sample and answers with the room at the largest: one
    high control in a block, and an `out=` has to hold the whole block at
    that rate. `DP_RESAMPLER_MAX_OUT` is removed.

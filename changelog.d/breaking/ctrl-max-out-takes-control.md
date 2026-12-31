- **The size calls of `execute_ctrl()` take the block's length and the
    control**, on `RateConverter`, `Resampler`, `DDC`, `Ddcr` and their
    matched forms, and return the room that call needs; those of
    `execute_ctrl_push()` take the control
    ([#2660](https://github.com/doppler-dsp/doppler/issues/2660)):

    ```c
    cap = dp_RateConverter_execute_ctrl_max_out (rc);              /* before */
    cap = dp_RateConverter_execute_ctrl_max_out (rc, x_len, ctrl); /* after */
    ```

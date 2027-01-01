- **`execute_max_out()` of `Ddcr` and `MatchedDdcr` takes the block's length**,
    as that of `DDC` does, and returns the room the call needs. It returned
    0, for "as long as the block"
    ([#4283](https://github.com/doppler-dsp/doppler/issues/4283)):

    ```c
    cap = dp_ddcr_execute_max_out (ddcr);        /* before: 0 */
    cap = dp_ddcr_execute_max_out (ddcr, x_len); /* after */
    ```

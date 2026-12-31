- **`execute_max_out()` of `RateConverter` and `Resampler` takes the block's
    length** and returns the room that block needs; before, it answered for
    65,536 samples whatever the block. `Resampler` and Python change the same
    way ([#2660](https://github.com/doppler-dsp/doppler/issues/2660)):

    ```c
    cap = dp_RateConverter_execute_max_out (rc);        /* before */
    cap = dp_RateConverter_execute_max_out (rc, x_len); /* after */
    ```

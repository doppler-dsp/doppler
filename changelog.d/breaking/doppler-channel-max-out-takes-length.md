- **`dp_doppler_channel_execute_max_out()` takes the block's length** and
    returns the room the next call needs; before, it answered for 65,536
    samples whatever the block. `DopplerChannel.execute_max_out()` changes the
    same way, and the macro `DP_DOPPLER_CHANNEL_MAX_BLOCK` is removed: give a
    call as many samples as you have
    ([#4271](https://github.com/doppler-dsp/doppler/issues/4271)):

    ```c
    cap = dp_doppler_channel_execute_max_out (ch);        /* before */
    cap = dp_doppler_channel_execute_max_out (ch, x_len); /* after */
    ```

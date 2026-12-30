- **`MpskReceiverR.bits_max_out()` takes the block's length** and returns the
    room `bits()` needs for it, as `MpskReceiver` does; before, it returned 0
    ([#4272](https://github.com/doppler-dsp/doppler/issues/4272)):

    ```c
    dp_mpsk_receiver_bits_real_max_out (rx);        /* before */
    dp_mpsk_receiver_bits_real_max_out (rx, x_len); /* after */
    ```

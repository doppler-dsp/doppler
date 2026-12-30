- **`DopplerChannel.execute()` returns all of a long block when the Doppler is
    negative.** At -1,000 ppm a call with 300,001 samples returned 300,001 of
    the 300,302 it owed, with no error. A block can have any length now, and
    `DP_DOPPLER_CHANNEL_MAX_BLOCK` is gone. On Windows on ARM64 the output no
    longer depends in its last bit on how the stream was cut into blocks
    ([#4271](https://github.com/doppler-dsp/doppler/issues/4271)).

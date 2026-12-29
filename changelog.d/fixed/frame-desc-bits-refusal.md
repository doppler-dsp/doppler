- **`FrameDesc.bits()` says why it has no bits.** For a frame with an open data
    field, or before `build()`, it gave an empty array and no error. Now it
    raises `ValueError`: give the data to the source, `data=`, or call
    `build()` first
    ([#4248](https://github.com/doppler-dsp/doppler/issues/4248)).

- **`FrameDesc.read_field_bits()` works before `build()`.** It was refused
    with a message about a buffer, though `read_field()` worked
    ([#4235](https://github.com/doppler-dsp/doppler/issues/4235)).

- **`dp_ccsds_tm_frame_encode()` is gone.** Call `dp_wfm_frame_assemble()` with
    `dp_ccsds_tm_frame_describe()` and `dp_ccsds_tm_frame_ops()`. The frame goes
    in as **bits, one a byte**, most significant first, not packed octets; the
    description points at them, so keep them. For a stream, give your one
    `dp_conv_enc_t` to `dp_ccsds_tm_frame_ops()`: with `NULL` every frame
    restarts the convolutional code, which nothing reports. The symbols are the
    same, and 0 still means refused with nothing written, but a coding the
    standard has not is now refused by the describe call, with -1. A frame costs
    about 1 % more, or 9 ns with no coding at all. Python never had it ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

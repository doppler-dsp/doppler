- **BCH as a stage of a frame description, with the CCSDS 231.0-B-4 uplink
    frame.** `STAGE_BCH` codes a span in place and corrects one wrong bit in
    each codeword on the way back; `check()` reports the codewords and how many
    had a bit corrected. In C, `dp_ccsds_tc_frame_describe()` writes a whole
    transmission: start sequence, CRC, the uplink's randomizer, codewords and
    tail. `FrameReader` finds and reads such frames. See
    [the guide](docs/guide/channel-coding.md#bch-one-bit-error-or-only-the-news-of-it)
    ([#4218](https://github.com/doppler-dsp/doppler/issues/4218)).

- **`FrameReader.ber()` tells the bit error rate of a live signal.** It
    compares the bits that every frame has ahead of its marker, 403 on a CCSDS
    415 link, so it needs no truth data and no setup
    ([Reading Frames](docs/guide/reading-frames.md#the-bit-error-rate),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

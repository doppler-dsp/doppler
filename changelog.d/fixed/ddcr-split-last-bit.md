- **`Ddcr` and `MatchedDdcr` give the same bits however the input is cut, on
    ARM64 too.** With a carrier set, a call whose halfband output was not a
    multiple of four rounded a sample or two differently in the last bit, and
    so did the one-sample call
    ([#1896](https://github.com/doppler-dsp/doppler/issues/1896)).

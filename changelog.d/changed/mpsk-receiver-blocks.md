- **`MpskReceiver` takes less time a sample on calls of 8 samples or more**,
    with the same output to the bit: it runs its front end by blocks up to each
    strobe. In calls of a whole buffer it takes up to 79% less on x86-64 and 7
    to 74% less on ARM64, by samples a symbol; with Clang on x86-64, complex
    input at 8 samples a symbol stays level. Calls of 1 to 3 samples take up to
    31% more, and calls of 4 from 56% less to 17% more, so hand it the samples
    you have in one call
    ([#4302](https://github.com/doppler-dsp/doppler/issues/4302)).

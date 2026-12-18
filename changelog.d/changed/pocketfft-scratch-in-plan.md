- **A short FFT no longer allocates on every call.** pocketfft's per-call
    scratch, most of the cost at 8 points and the reason an 8 x 8
    `Correlator` push ran at 225 or 415 us in one binary, is now made with
    the plan, with every output byte unchanged
    ([#3767](https://github.com/doppler-dsp/doppler/issues/3767)). A
    Bluestein (large prime) length still allocates once per transform
    ([#3769](https://github.com/doppler-dsp/doppler/issues/3769)).

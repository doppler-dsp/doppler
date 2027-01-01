- **`MpskReceiver` takes less time a sample on long calls**, with the same
    output to the bit: it runs its front end by blocks up to each strobe. Calls
    of 1 to 3 samples gain nothing, so hand it the samples you have in one call
    ([#4302](https://github.com/doppler-dsp/doppler/issues/4302)).

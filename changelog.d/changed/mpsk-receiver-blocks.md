- **`MpskReceiver` takes less time a sample on long calls**, with the same
    output to the bit: it runs its front end by blocks up to each strobe. With
    gcc on x86-64 it is 12 to 40% less from 16 samples a call on. **With Clang
    on x86-64, real input got slower in two cases**: by up to 13.4% in calls of
    1 to 3 samples, and by up to 3.5% in longer ones at 4.1 to 4.3 samples a
    symbol. Calls that short gain nothing anywhere, so hand it the samples you
    have in one call
    ([#4302](https://github.com/doppler-dsp/doppler/issues/4302)).

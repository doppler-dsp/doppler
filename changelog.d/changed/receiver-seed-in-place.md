- **`AsyncDsssReceiver` restarts its loops at a seed instead of making new
    ones.** `create()` makes them and sizes their buffers; a seed, the
    hand-over and `reset()` reset them in place, and give what a new
    receiver gives, bit for bit. What a push can still allocate is listed in
    [the design page](https://doppler-dsp.github.io/doppler/design/async-dsss-receiver/#115-nothing-grows-with-time).
    ([#3972](https://github.com/doppler-dsp/doppler/issues/3972),
    [#2504](https://github.com/doppler-dsp/doppler/issues/2504))

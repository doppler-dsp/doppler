- **An `AsyncDsssReceiver` or `AsyncDsssPool` state saved by an earlier
    version is refused.** The saved state now also holds where the last
    symbols sit on the input, which the frames to come need
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

- **An `AsyncDsssReceiver` or `AsyncDsssPool` state saved by an earlier
    version is refused.** The saved state now also holds where the last
    symbols sit on the input, the frames under way and their counts
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)), and the
    `fade_hold_s` in force. A state from a receiver built with another
    `frame` is refused too.

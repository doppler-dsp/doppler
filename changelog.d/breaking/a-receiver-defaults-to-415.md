- **`AsyncDsssReceiver` and `AsyncDsssPool` default to the CCSDS 415 link, and
    an old call can lock later without an error.** What a call leaves out was a
    signal of 55 dB-Hz; it is now 4 dB of Es/N0. Name what your link has, or
    take [the old defaults from the guide](docs/guide/dsss-receivers.md#from-a-window-to-a-frame).
    `frame` replaces `code_only_s`; in C three arguments are new at the end. If
    the frame has a gap, the timing must settle closely enough to carry over
    it: `locked` rises 0.04 to 0.13 s later at 415's rates. The symbols can
    turn over once, when the gap decides their sign: read `polarity_known`
    ([#4191](https://github.com/doppler-dsp/doppler/issues/4191),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

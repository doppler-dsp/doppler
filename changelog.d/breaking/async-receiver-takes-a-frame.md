- **`AsyncDsssReceiver` and `AsyncDsssPool` default to the CCSDS 415 link, and
    an old call can lock later without an error.** What a call leaves out was a
    strong baseband signal, `cn0_dbhz=55`; it is now a 415 link at 4 dB of
    Es/N0, which takes more signal to find. Name what your link has, or give
    [the line that restores the old defaults](docs/guide/dsss-receivers.md#from-a-window-to-a-frame).
    `frame`, the sender's description, replaces `code_only_s`; a frame that
    opens with a gap gives the symbols their sign, and they can turn over
    once, when it is decided, so read `polarity_known`. In C, `frame` takes
    the place of `code_only_s`, and `max_errors`, `target_errors` and `conf`
    are new at the end: -1, 0, 0
    ([#4191](https://github.com/doppler-dsp/doppler/issues/4191),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

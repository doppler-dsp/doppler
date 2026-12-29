- **`AsyncDsssReceiver` and `AsyncDsssPool` take a frame, and read frames**
    ([#4191](https://github.com/doppler-dsp/doppler/issues/4191),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)). `frame`, the
    sender's description, replaces `code_only_s`, and what is left out is the
    CCSDS 415 link. A frame that opens with a gap gives the symbols their
    sign: they can turn over once, when it is decided, so read
    `polarity_known`. What to write
    [instead of the old arguments](docs/guide/dsss-receivers.md#from-a-window-to-a-frame).

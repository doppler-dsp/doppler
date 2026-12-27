- **A `Ccsds415Pool`'s bits come out the right way up.** Each receiver now finds
    the sign of its symbols from the frame's code-only opening, as
    `Ccsds415Receiver` does. `status(i).polarity_known` says from when; read the
    bits once it and `locked` are 1. `ReceiverStatus` has the field too
    ([#4041](https://github.com/doppler-dsp/doppler/issues/4041)).

- **A rate on a stage that works in place is refused.** `add_stage()` with
    `emit_num` and `emit_den` on a randomizer or an interleaver was accepted,
    and `bits()` returned uninitialized memory for part of the frame. Building
    such a description now fails
    ([#4219](https://github.com/doppler-dsp/doppler/issues/4219)).

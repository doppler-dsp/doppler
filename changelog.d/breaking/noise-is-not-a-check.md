- **A frame with nothing to verify it no longer passes `check()`.** With a
    randomizer or an interleaver and neither a CRC nor an outer code,
    `FrameDesc.check()` passed any bits at all, noise included. Those two
    stages are still undone, and now count no units: `passed` is 0, `units`
    is 0, and `dp_wfm_frame_check()` returns -1. A CCSDS telemetry frame at
    depth 5 with a randomizer reports 5 units, its codewords, where it
    reported 6. `units == 0` says nothing verified the frame; `checked` counts
    the stages undone
    ([#4223](https://github.com/doppler-dsp/doppler/issues/4223)).

- **`lost_confirm_s` is now `fade_hold_s`**, in `AsyncDsssReceiver`,
    `AsyncDsssPool`, `Ccsds415Receiver` and `Ccsds415Pool`: how long the
    receiver holds on when the signal disappears. Pass the same value under
    the new name. In C the argument keeps its place, so a call compiles as it
    is, and the struct fields are `fade_hold_s` and `fade_hold_samples`
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

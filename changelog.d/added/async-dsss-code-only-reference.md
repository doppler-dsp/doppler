- **`AsyncDsssReceiver.configure_reference(window_len)` resolves the
    180 degree carrier ambiguity from the code-only window.** A 415 frame
    opens with 275 code-only symbols whose truth the receiver knows. With
    the reference on, the receiver finds that window in its own output
    (a transition count over the most recent `min(window_len, 126)`
    decisions, threshold sized by `dp_det_transition_threshold` at a
    decision error of 0.019 and a 5e-4 target), takes the polarity from the
    sign of the summed window, and flips its outputs from there on. The
    default, 0, is off, and an existing receiver is unchanged. The state
    blob is version 25 and carries the reference's ring and polarity
    ([#3580](https://github.com/doppler-dsp/doppler/issues/3580)).

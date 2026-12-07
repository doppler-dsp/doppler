- **`AsyncDsssReceiver` reads back the code-only reference.** `window_len`
    gives the window `configure_reference()` took. `polarity_known` says
    whether a window has been found, and `polarity` is the sign the outputs
    are flipped by. `configure_reference()` refuses a window when no
    transition count meets the target at its span
    ([#3580](https://github.com/doppler-dsp/doppler/issues/3580)).

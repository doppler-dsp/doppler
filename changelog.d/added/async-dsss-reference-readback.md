- **`AsyncDsssReceiver` reads back the code-only reference.** `window_len`
    gives the window `configure_reference()` took. `polarity_known` says
    whether a window has been found, and `polarity` is the sign the outputs
    are flipped by. Not every window is taken: `configure_reference()` refuses
    1, every window below 38, and 40 and 42, and the header says which
    ([#3580](https://github.com/doppler-dsp/doppler/issues/3580)).

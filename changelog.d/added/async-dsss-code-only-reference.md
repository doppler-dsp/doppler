- **`AsyncDsssReceiver.configure_reference(window_len)` resolves the
    180 degree carrier ambiguity from the code-only window.** The receiver
    finds the window in its own output and takes the polarity from it. The
    415 view turns it on by default; a directly built receiver keeps it off
    at 0. A window is refused when no transition count meets its target at
    its span; every window of 43 or more is taken. The state blob is version 25
    ([#3580](https://github.com/doppler-dsp/doppler/issues/3580)).
    The polarity is unknown until the first code-only window after lock:
    `polarity_known` reads 1 from that declaration on, and the rpm consumer
    scores and judges frames from there.

- **`AsyncDsssReceiver`'s `polarity_known` goes back to 0 when the symbol
    lock is lost.** It used to stay 1 once a window was found, although a
    signal can come back half a turn off. It is 1 again with the first
    code-only window after the lock's return. Symbols go on coming with the
    last sign, and `locked` does not wait. A state blob from before is refused
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

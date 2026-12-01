- **`wlan`'s tests compare all eight rates, and wfmgen's presets, with a
    reference chain of their own, and its report says what isn't checked.**
    Matching IEEE 802.11 isn't certified, and no page says any more that the
    default window meets the transmit mask. The library's output is
    unchanged. What is missing is in
    [#3528](https://github.com/doppler-dsp/doppler/issues/3528).

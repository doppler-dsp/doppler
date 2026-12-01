- **`wlan`'s tests compare all eight rates with a chain of their own, and
    its report says what isn't checked.** They cover the Data bits, the
    points, and the L-STF, L-LTF, SIGNAL and Data samples, with no window,
    at M = 1 and, at 100 octets, M = 2. wfmgen's eight presets, and an `ofdm`
    source with nothing set, are compared with the same chain. The documents
    used aren't IEEE's, and some only repeat its values. Matching IEEE 802.11
    isn't certified, and no page says any more that the default window meets
    the transmit mask. The library's output is unchanged. What is missing is
    in [#3528](https://github.com/doppler-dsp/doppler/issues/3528).

- **On AMD Zen 5, a native build's one-thread search is 5 to 6 % faster.**
    The search's power surface now starts on a 64-byte boundary, where
    `malloc` put it 16 bytes past one. Intel Core Ultra 7, ARM64 and the
    wheels, which are not native builds, keep their speed
    ([#4202](https://github.com/doppler-dsp/doppler/issues/4202)).

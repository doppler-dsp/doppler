- **`SymbolSync` has run about 8 % slower on ARM64 since v0.95.0, and stays so.**
    It has one loop, watched or not, so that attaching telemetry never changes
    its output, and that is what the one loop costs there
    ([#4202](https://github.com/doppler-dsp/doppler/issues/4202)).

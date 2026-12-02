- **The M-PSK receiver is back to v0.87.0's speed.** v0.88.0's paired
    resampler output moved the converter's per-sample push into a helper
    the compiler left out of line, and every input sample paid a call: the
    receiver ran 13–23% slower. The helper is inlined again, 13–17% faster
    than v0.88.0 on every receiver row, and `make abi-check` fails if
    either per-sample push body is ever left out of line
    ([#3544](https://github.com/doppler-dsp/doppler/issues/3544)).

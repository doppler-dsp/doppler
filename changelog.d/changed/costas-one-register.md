- **`Costas` runs faster at 16 samples a symbol than in v0.95.0:** 40 to 52 % in
    a native build on AMD Zen 5 and on an Intel Core Ultra 7, and 13 to 26 % on
    two ARM64 processors. The x86-64 wheels do not change. At one or two
    samples a symbol it is up to 9 % slower on ARM64. A symbol can differ from
    v0.95.0's by a rounding, about 1e-4 of the signal's level
    ([#4202](https://github.com/doppler-dsp/doppler/issues/4202)).

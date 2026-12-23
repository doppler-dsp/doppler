- **CF32 FFT batches are faster**, in the default build on one thread, each
    against the code before it:

    - Columns, 16 x 16 and 64 x 32: 12 to 14% on aarch64, 8 to 9% on x86-64.
        Only 2 or 3, of 16 to 4096 points: 4 to 23% on x86-64; its check costs
        other calls about 1 ns, 1 to 3% if short.
    - Weighted, 256 x 4096, against v0.91.1: 14% on aarch64, 11% on x86-64; a
        correlator bank 7% on aarch64, 4% on x86-64.
    - An 8 x 8 grid is 4% slower on aarch64 and 2% on x86-64 ([#3831](https://github.com/doppler-dsp/doppler/issues/3831), [#3788](https://github.com/doppler-dsp/doppler/issues/3788), [#3806](https://github.com/doppler-dsp/doppler/issues/3806)).

- **`execute_many_cf32` runs four sequences at once in float SIMD lanes**
    at every length pffft does not take, such as 2046 and 90: 64 rows or
    64 columns in about half the time
    ([#3746](https://github.com/doppler-dsp/doppler/issues/3746)). pffft
    lengths, CF64 and Bluestein lengths (a large prime factor) run as
    before. The accuracy contract is now one bound against the exact DFT
    for every FFT path: each bin within `B(n) u sum|x w|`, `B` from the
    length's factors (`B(2046) = 98`), a guarantee that inputs typically
    reach no more than 1 to 4 of. The vendored pocketfft now carries its
    license. See the [FFT guide](docs/guide/fft.md).

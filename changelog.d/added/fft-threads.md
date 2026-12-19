- **`FFT(n, sign, nthreads)` and `FFT2D(ny, nx, sign, nthreads)` use their
    threads** (C: `dp_fft_create` / `dp_fft2d_create`): `nthreads` was
    accepted and ignored. Above 1 (the default), every batch of 8 or more
    sequences, however small, is split across that many workers, created
    once with the instance; 0 is every usable processor. The output is
    byte-identical for every thread count, and a new read-only `threads`
    property says how many an instance got. When to use it is the caller's
    choice ([FFT guide](docs/guide/fft.md#workers-in-one-instance)).

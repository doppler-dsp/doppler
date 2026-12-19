- **`FFT(n, sign, nthreads)` and `FFT2D(ny, nx, sign, nthreads)` use their
    threads** (C: `dp_fft_create` / `dp_fft2d_create`): `nthreads` was
    accepted and ignored. A batched call (`execute_many_cf32` / `_cf64`,
    and each of FFT2D's two passes) now splits its sequences across that
    many workers, created once with the instance; `nthreads=0` is every
    usable processor, and the default stays 1. The output is byte-identical
    for every thread count, and a batch too small to repay the hand-off runs
    on the caller. A new read-only `threads` property says how many workers
    an instance got ([FFT guide](docs/guide/fft.md#workers-in-one-instance)).

- **`FFT.execute_many_cf32` / `execute_many_cf64` transform every row or
    column of a 2-D array in one call**, each zero-padded to the plan's
    length, with optional per-sample `weights` and an `out=` buffer
    ([#3746](https://github.com/doppler-dsp/doppler/issues/3746)). A NumPy
    view (a band of columns, a transpose, a reversed axis) is read where it
    lies, without a copy. In C, `dp_fft_execute_many_cf32` / `_cf64` take
    element strides for input and output. See the
    [FFT guide](docs/guide/fft.md).

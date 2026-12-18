- **`dp_pocketfft_plan_2d`, `dp_pocketfft_execute_2d` and
    `dp_pocketfft_execute_2d_cf32` are gone**, with the transpose and
    column-gather code behind them: `FFT2D` no longer uses them. They were
    backend entry points; call `dp_fft2d_create` and
    `dp_fft2d_execute_cf64` / `_cf32` instead
    ([#3746](https://github.com/doppler-dsp/doppler/issues/3746)).

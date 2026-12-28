- **A refused allocation in the float FFT setup crashed `dp_fft_create`; it
    now falls back.** Vendored pffft used its setup's two allocations
    unchecked, so at a pffft length (a 5-smooth multiple of 16) a refused
    one wrote through NULL; the two checks are backported from the
    maintained fork, and the plan now takes the lane path or pocketfft's
    ([#4209](https://github.com/doppler-dsp/doppler/issues/4209)).

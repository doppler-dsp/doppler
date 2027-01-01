- **`RateSync`, the half-band decimators and the interpolator take less time a
    sample on long calls**, with the same output to the bit: `RateSync` 27 to
    34% less at 4 samples a symbol on x86-64 and 12 to 15% on ARM64, and 41 to
    55% less at 8 on either. `RateConverter`, `DDC` and `Ddcr` gain where they
    use these stages. Pushing one sample a call through a half-band,
    `execute_ctrl_push()` on `DDC` and `Ddcr`, takes 5 to 15% more
    ([#4295](https://github.com/doppler-dsp/doppler/issues/4295)).

- **On x86-64 the half-band decimators and the interpolator take less time a
    sample on long calls**, with the same output to the bit. `RateSync` also runs
    the stages ahead of its loop by blocks, on every processor, and
    `RateConverter`, `DDC` and `Ddcr` gain where they use these stages
    ([#4295](https://github.com/doppler-dsp/doppler/issues/4295)).

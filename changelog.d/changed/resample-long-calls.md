- **On x86-64 the half-band decimators and the interpolator take less time a
    sample on long calls**, with the same output to the bit. `RateSync` also runs
    the stages ahead of its loop by blocks, on every processor, and
    `RateConverter`, `DDC` and `Ddcr` gain where they use these stages:
    a `DDC` at a quarter of the rate takes 0.42 to 0.65 of its time. **Calls of
    1 to 4 samples into a half-band got slower there**, by up to 28%, and
    `execute_ctrl_push()` by up to 15.9%: hand over more samples a call.
    With Clang, `AsyncDsssReceiver`'s slowest push, the one that ends a search
    dwell, takes up to 4.1% longer at 2.8 GHz in the portable build
    ([#4295](https://github.com/doppler-dsp/doppler/issues/4295)).

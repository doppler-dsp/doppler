- **`FFT`, `FFT2D` and `RateConverter` executes release the GIL**, so
    independent instances on separate Python threads run in parallel
    ([#3746](https://github.com/doppler-dsp/doppler/issues/3746)). Sharing ONE
    instance between threads, which the GIL used to serialize, is now a data
    race: use one instance per thread
    ([just-makeit#3073](https://github.com/just-buildit/just-makeit/issues/3073)).
    `FFT.execute_ci16`/`execute_ci8` stubs now read `(iq, /)`: positional-only,
    which is how the method was always called.

- **`Dll` takes less time a sample.** The last bits of its output can differ
    from the release before: at half-chip spacing the early and late taps read
    the code replica at most `sf / 2^30` away from where they did (1e-6 at
    1,023 chips), and a sample's products can round differently. Results still
    do not depend on how the stream is split
    ([#3971](https://github.com/doppler-dsp/doppler/issues/3971)).

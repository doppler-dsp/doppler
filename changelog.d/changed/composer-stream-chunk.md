- **`Composer.stream()` gives chunks of 65,536 samples, not 4,096.** With
    `realtime` and no `block`, a chunk is 0.1 s of signal, at most 65,536
    samples. Pass `block=4096` for the old size
    ([#4268](https://github.com/doppler-dsp/doppler/issues/4268)).

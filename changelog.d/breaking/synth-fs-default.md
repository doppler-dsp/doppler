- **A `Synth` with no `fs` runs at 1.0, and a frequency past half the rate is
    refused** ([#3592](https://github.com/doppler-dsp/doppler/issues/3592)). The
    default was 1e6 on a `Synth` and 1.0 everywhere else, so a frequency in Hz
    with no `fs` could land at 0 Hz without a word. Before:
    `tone(freq=2e5)`. Now: `tone(freq=2e5, fs=1e6)`. The refusal holds on every
    way to samples, `rotate()`, `wfmgen` and saved scenes included
    ([guide](docs/guide/wfmgen/scenes.md)).

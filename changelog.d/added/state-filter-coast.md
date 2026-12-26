- **`StateFilter` carries a drifting frequency through a fade.** `mark()` a
    good estimate and `coast()` without a signal: at 1.2 kHz/s for half a
    second, a kept frequency ends 600 Hz off and the coast within a few.
    `coast_noise()` and `coast_lag()` size it, `seed()` starts a loop.
    See
    [the guide](docs/guide/tracking-loops.md#when-the-signal-goes-away)
    ([#4144](https://github.com/doppler-dsp/doppler/issues/4144)).

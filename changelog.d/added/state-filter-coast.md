- **`StateFilter` carries a drifting frequency through a fade.** `mark()` a
    good estimate and `coast()` without a signal: at 1.2 kHz/s for half a
    second, a kept frequency ends 600 Hz off and the coast within a few.
    `coast_noise()` and `coast_lag()` size it, `seed()` starts a loop. A bare
    `step()` costs 1.5 ns more on x86-64 (0.8 to 2.3 ns) and 0.1 ns on ARM;
    the loops built on it run as fast as before. See
    [the guide](docs/guide/tracking-loops.md#when-the-signal-goes-away)
    ([#4144](https://github.com/doppler-dsp/doppler/issues/4144)).

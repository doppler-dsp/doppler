- **`StateFilter` comes back from a fade without spoiling its rate.**
    `step_held()` pulls in on the rate a coast kept. The averaged rate now
    starts as the plain mean of the rates found since `seed()`, so a wrong
    seeded rate does not stay in it, and `coast()` puts back the average as
    the mark had it. With the coast, a bare `step()` takes 1.3 ns more
    than in 0.94.0 on x86-64 and 0.2 ns on ARM; the loops built on it run as
    fast as before. See
    [the guide](docs/guide/tracking-loops.md#when-the-signal-goes-away)
    ([#4145](https://github.com/doppler-dsp/doppler/issues/4145)).

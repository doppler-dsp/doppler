- **`StateFilter` comes back from a fade without spoiling its rate.**
    `step_held()` pulls in on the rate a coast kept. The averaged rate now
    starts as the plain mean of the rates found since `seed()`, so a wrong
    seeded rate does not stay in it. On ARM a bare `step()` takes 1.55 ns, from
    1.49, and `KalmanStateFilter`'s 8.8 ns, from 8.3; x86-64 and the loops
    built on either are no slower. See
    [the guide](docs/guide/tracking-loops.md#when-the-signal-goes-away)
    ([#4145](https://github.com/doppler-dsp/doppler/issues/4145)).

- **Random bytes and whole numbers for test data.** `random_bytes(n, seed)`
    and `random_ints(n, low, high, seed)` in `doppler.util`, and
    `dp_random_bytes()` and `dp_random_ints()` in C, give the same data for a
    seed in either language on every machine
    ([Random test data](docs/guide/test-data.md);
    [#4240](https://github.com/doppler-dsp/doppler/issues/4240)).

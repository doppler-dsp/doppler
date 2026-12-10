- **A benchmark row that runs more than one thread names it, `threads=<N|all>`.**
    Eleven rows that spelled it otherwise, or not at all, are renamed:
    correlator's `_t4`/`_t8` searches and `_all` maps, the delay-Doppler map
    on every core (C and Python), the ring buffer's two-thread row, and the
    receiver's search row, threaded by the continuous search's default. Each gets a row
    entry in `benchmarks/renames.toml`, which now takes one row as well as a
    family, so its history and label carry over. `make lint`
    (`lint-bench-threads`) refuses a benchmark that can run threads and
    declares no row
    ([#3671](https://github.com/doppler-dsp/doppler/issues/3671)).

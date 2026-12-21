- **A pull request's benchmark rows are held to their labels, families and
    group counts**: a Python row's unit is read from its bench's source, a
    label for a row no bench emits is refused, every bench unit must have a
    page family in lint, and each CI leg checks its suite's share of
    `benchmarks/groups.toml`, which `make bench-groups-rows` rewrites from an
    untimed listing
    ([#3807](https://github.com/doppler-dsp/doppler/issues/3807),
    [#3766](https://github.com/doppler-dsp/doppler/issues/3766)).

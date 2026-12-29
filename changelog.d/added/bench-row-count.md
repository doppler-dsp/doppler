- **`make lint` counts each benchmark group's rows.** It counts the lines of
    `labels.toml` and `.labels-exempt` and compares them with `groups.toml`,
    so two branches that raise one count alike no longer merge into a total
    that is short. See
    [the benchmark page](docs/dev/contributing/benchmarking.md).

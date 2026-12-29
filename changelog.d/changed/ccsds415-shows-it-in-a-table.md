- **The 415 project's output is short enough to read.** `make run` prints one
    table with a column per carrier and says what each failed check expected and
    got; `--verbose` adds the other figures, and the build is quiet unless it
    fails. `make tui` draws the signal, a live constellation and the frames in 78
    columns, with the C/N0 the receiver measures while it tracks.
    ([The project](docs/example-projects/rpm-consumer/ccsds-415.md))

- **`Reader` reads from a pipe**: `Reader("-")` is standard input, and a named
    pipe's path works too. Before, a BLUE or CSV stream gave no samples, a raw one
    lost its first 512 bytes, and `read_follow()` never ended. `read(n)` waits for
    all `n` samples or the end, `read_follow(n)` gives what has arrived, and
    Ctrl+C ends either, also while the sender keeps sending. A pipe that breaks
    raises. See
    [Reading from a pipe](https://doppler-dsp.github.io/doppler/latest/guide/wfm-io/reading/#reading-from-a-pipe).
    ([#4308](https://github.com/doppler-dsp/doppler/issues/4308))

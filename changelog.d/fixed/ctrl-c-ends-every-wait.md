- **One Ctrl+C ends every doppler call that waits**, with `KeyboardInterrupt`
    within a second: a receive, a send to a server that stopped reading, opening
    a connection, a ring's `wait()`, `read_follow()`, a paced loop, a
    `Writer` whose named pipe nobody reads, and `wfmgen` waiting for data on its
    standard input or for the reader of a named pipe. It needs no `Interrupt`.
    Before, most of them went on, some for ever. What it does not cut short:
    [Stopping a Run](https://doppler-dsp.github.io/doppler/guide/interrupt/)
    ([#4269](https://github.com/doppler-dsp/doppler/issues/4269)).

- **One Ctrl+C ends a Python program that then calls `send_eos()`, `flush()` or
    `drain()` in a `finally`.** With a server that had stopped reading they waited
    for good. Together with `close()` they have one second now. `flush()` and
    `drain()` also keep their own time limits then, in C too
    ([#4330](https://github.com/doppler-dsp/doppler/issues/4330)).

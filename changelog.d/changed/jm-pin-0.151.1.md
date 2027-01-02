- **just-makeit pin 0.150.0 → 0.151.1.** It writes the check for lost input
    into the bindings, the `OSError` of a short write with the system's reason
    and the file's name, and keeps the first error when closing fails too
    ([#4283](https://github.com/doppler-dsp/doppler/issues/4283),
    [#4322](https://github.com/doppler-dsp/doppler/issues/4322)).

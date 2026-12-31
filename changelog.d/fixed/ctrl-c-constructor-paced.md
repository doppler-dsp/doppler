- **One Ctrl+C ends a constructor that waits**, `StreamSink(...)` for its server
    or `Reader(...)` for a pipe's writer, with `KeyboardInterrupt`. A stop from
    code ends `Composer.stream(realtime=...)`, which ran on, and `realtime=1.0`
    warns again that it is a rate, not a factor
    ([#4268](https://github.com/doppler-dsp/doppler/issues/4268)).

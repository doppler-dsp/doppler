- **`Writer.write()` raises `OSError` when it can't write everything**, with
    `errno`, the file's name and how many samples the file holds. It returned a
    smaller number, which a program had to compare. A path that can't be opened
    raises the matching error, `FileNotFoundError` for a missing folder. In C
    `write()`, `flush()`, `close()` and `create()` leave the cause in `errno`,
    and the new `dp_wfm_writer_error()` says what is left of the capture
    ([#4322](https://github.com/doppler-dsp/doppler/issues/4322)).

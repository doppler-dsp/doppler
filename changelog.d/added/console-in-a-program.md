- **A C or C++ receiver program can have a screen in its own terminal.**
    `dp_console_start()`, `dp_console_wait()` and `dp_console_stop()` show lock,
    C/N0, Doppler, frame counts, the last frame and a list of whole frames in
    hexadecimal, for one receiver or a pool, on Linux, macOS and Windows, with
    two screens ready made and a text file for your own. It is a library of its own, `doppler::console`, which depends on
    nothing but doppler.
    [How to use it](docs/guide/console.md)
    ([#4303](https://github.com/doppler-dsp/doppler/issues/4303)).

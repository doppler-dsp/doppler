- **The 11 `*_private.h` headers are no longer installed.** They hold an
    object's internals, no public header includes one, and the shared library
    exports nothing they declare
    ([#4099](https://github.com/doppler-dsp/doppler/issues/4099)).

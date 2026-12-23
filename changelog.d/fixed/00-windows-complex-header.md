- **The example C programs meant for Windows include a header that works
    there**, `doppler/dp_complex.h`: MSVC's `<complex.h>` has no `crealf`,
    `cimagf` or `cabsf` for `_Complex float`. The C install page says which
    to include, and `make lint` holds the examples and the library to it
    ([#3803](https://github.com/doppler-dsp/doppler/issues/3803),
    [#3874](https://github.com/doppler-dsp/doppler/issues/3874)).

- **`drain()` no longer reports success when it lost the end of a stream.** The
    connection closed after 30 s, whatever `timeout_ms` was, or when it broke,
    and `drain()` took the closing for success. It asks the server first now,
    and raises. So does `flush()` after a break that lost what was on its way
    ([#4324](https://github.com/doppler-dsp/doppler/issues/4324)).

- **`close()` from another thread ends a `send()`, `flush()` or `drain()` that
    waits for the server**, within about 100 ms, as it ends a `recv()`. While
    the server hung or was gone they went on for up to 10 s, or for good. The
    call raises, and what it was sending may not have arrived. In C the call
    returns `DP_ERR_CLOSED`
    ([#4320](https://github.com/doppler-dsp/doppler/issues/4320)).

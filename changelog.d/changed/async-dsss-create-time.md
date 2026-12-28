- **Creating an `AsyncDsssReceiver` takes about 45 ms longer.** At
    415.1-B-1's rates on x86, one receiver takes 131 ms at 2.2 GHz (it was 86)
    and 137 ms at 2.8 GHz (it was 92), and a pool of ten takes 1.2 s (it was
    0.7). `create()` works out its lock settings twice: once as an early
    check, and again when the carrier loop's settings are final. A running
    receiver is not affected, nor are `reset()` and the setters
    ([#4200](https://github.com/doppler-dsp/doppler/issues/4200)).

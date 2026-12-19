- [Threads](docs/guide/threads.md), a guide to splitting work across threads:
    from how much work a thread pays, measured on three machines, when to run a
    thread a lane and when to set `nthreads`, how many samples to push to
    `AsyncDsssPool` at once, and the C pool by example
    (`native/examples/pool_demo.c`). The measurement is repeated for every
    release, and a release without it is refused. The
    [FFT guide](docs/guide/fft.md) gains a window that slides a row at a time
    ([#3787](https://github.com/doppler-dsp/doppler/issues/3787)).

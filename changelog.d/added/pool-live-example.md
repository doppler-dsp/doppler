- **A pool on a live stream, as a program to copy.** `async_dsss_pool_live`,
    in Python and C, writes ten emitters' samples at their real rate on one
    thread and feeds a pool of ten receivers on another. It prints the pool's
    average against real time and the buffer it needed.
    `make bench-pool-keepup` prints the same margins over carriers, sample
    rates and threads
    ([#3359](https://github.com/doppler-dsp/doppler/issues/3359)).

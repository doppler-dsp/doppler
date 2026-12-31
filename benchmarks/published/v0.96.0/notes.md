Some rows cannot be compared with v0.95.0's, and the library is not the
reason. Both versions were run in turn again on this kernel:

- **`FFT2D`, 1,024 x 1,024 on 4 threads and on all**: the benchmark program
    does more before these rows than it did. With the old program the library
    takes as long as v0.95.0
    ([#4287](https://github.com/doppler-dsp/doppler/issues/4287)).
- **`FFT2D`, 128 x 1,024 on 4 threads and on all, and the three buffer rows
    `write_some_view+peek_view`**: v0.95.0 is as slow on today's kernel. Its
    own set was taken on `7.4.0-1`, this one on `7.4.0-6`.

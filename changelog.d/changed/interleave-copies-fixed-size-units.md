- **The block interleaver copies its 1-, 4- and 8-byte units without a call
    into libc.** `interleaver::bit-1x8k` drops from 13.0 to 1.7 µs per
    8192-bit block, and the interleaver's benchmark rows no longer read a
    different speed per process; their published numbers step down at
    v0.90.0 for this reason
    ([#3653](https://github.com/doppler-dsp/doppler/issues/3653)).

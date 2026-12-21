- **`execute_many` runs 2 or 3 packed CF32 columns one at a time on
    x86-64**, the way a caller's loop does: 4 to 23% faster from 16 to
    4096 points, with the same output bytes. aarch64 keeps the batch, which
    was already faster there. The check costs a call that does not take
    it about 1 ns, 1 to 3% of the shortest batches
    ([#3788](https://github.com/doppler-dsp/doppler/issues/3788)).

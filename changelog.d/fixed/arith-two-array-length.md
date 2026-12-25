- **`add`, `sub` and `mul` in `doppler.arith` (`_q15` and `_q8`) return the
    shorter input's length.** A longer first array used to bring back elements
    nobody computed: lengths 8 and 3 returned 8 values, 5 of them
    uninitialized
    ([#3749](https://github.com/doppler-dsp/doppler/issues/3749)).

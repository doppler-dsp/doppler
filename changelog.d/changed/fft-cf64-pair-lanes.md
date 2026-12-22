- **CF64 FFT batches run two sequences at a time**: on one thread `FFT2D`
    CF64 grids from 8 x 8 to 1024 x 1024 take 0.59 to 0.94 of the time.
    A batch's last bits may now differ from `execute_cf64`'s on the same
    sequence, within the same error bound; they still do not depend on the
    batch size or a sequence's place in it
    ([#3768](https://github.com/doppler-dsp/doppler/issues/3768)).

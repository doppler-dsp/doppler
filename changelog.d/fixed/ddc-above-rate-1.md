- **`DDC` and `MatchedDDC` return all of a block above rate 1.**
    `DDC(0, 1.711).execute(x)` with 300,001 samples returned 300,001 of the
    513,302 it owed, with no error. `execute_max_out()` now answers for the
    rate, so below 1 it asks for less room than the input's length.
    `execute_ctrl()` still stops at the input's length
    ([#4104](https://github.com/doppler-dsp/doppler/issues/4104)).

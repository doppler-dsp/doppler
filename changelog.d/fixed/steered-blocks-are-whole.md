- **`execute_ctrl()` returns all of a block whose control lifts the rate
    above 1.** `RateConverter`, `DDC`, `Ddcr` and their matched forms stopped
    at the input's length and lost the rest with no error; `Resampler`
    stopped at 65,536 samples or the input's length, if larger. An `out=`
    shorter than `execute_ctrl_max_out()` raises `ValueError` before any
    input is taken ([#2660](https://github.com/doppler-dsp/doppler/issues/2660)).

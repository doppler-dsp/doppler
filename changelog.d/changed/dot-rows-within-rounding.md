- **`dp_dot_rows_f32()` promises a row alone and in a batch to agree within
    rounding, no longer to the bit**, and states the bound. It is compiled by
    your compiler with your options, and with Clang 23 and `-ffast-math` the
    last bits of a lone row differ. A program that compares the two with `==`
    should compare within the bound. The function is the same, and no result
    of doppler's changed
    ([#4318](https://github.com/doppler-dsp/doppler/issues/4318)).

- **Every public C name starts with `dp_` or `DP_`.** Macros, types, enum
    values and inline functions are renamed: `CF32` is `DP_CF32`, for example.
    `syncword_hit_t` is `dp_syncword_result_t`, and `DECLARE_DP_BUFFER` is
    `DP_DECLARE_BUFFER`.
    The Python API is unchanged.
    [Moving to the prefixed C names](docs/guide/c-names.md) changes a program
    with one script, and [`scripts/prefix-names.txt`](scripts/prefix-names.txt)
    is the whole table
    ([#4099](https://github.com/doppler-dsp/doppler/issues/4099)).

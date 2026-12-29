- **`dp_ccsds_tm_frame_decode()` is gone**, with `dp_ccsds_tm_frame_rx_t`. Call
    `dp_wfm_frame_check()` with `dp_ccsds_tm_frame_describe()` and
    `dp_ccsds_tm_frame_ops()`. **It repairs your bits in place**: copy them
    first if you need them as received. Read the field `"frame"` with
    `dp_wfm_frame_desc_field_bits()`: bits, one a byte, not packed octets.
    Without a Reed-Solomon code the check returns -1, "nothing verifies it",
    which is no error; the old call returned the length. A frame reader only
    counts a bad frame, where the old call returned it. Python never had it
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

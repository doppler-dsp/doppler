- **`doppler.wfm.Ccsds415Frame` is one CCSDS 415.1-B-1 period from Python
    (#3312).** It holds the description the C function builds, so `bits(data)`,
    `crc_ok()`, `check()` and the field reads use one layout, and a source takes
    it as `frame=`. In C: `dp_frame_create_ccsds415()` and
    `dp_frame_bits_data()`.

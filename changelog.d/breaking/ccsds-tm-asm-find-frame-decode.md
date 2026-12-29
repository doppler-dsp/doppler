- **`dp_ccsds_tm_asm_find()` is gone**, with `dp_ccsds_tm_asm_hit_t`. For a
    stream of decoded bits take a frame reader (`dp_frame_reader_create()`): it
    finds the marker in either polarity and gives out each good frame. For the
    marker alone, `dp_syncword_search()` takes the bits
    `dp_ccsds_tm_asm_bits()` gives. Python never had it
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

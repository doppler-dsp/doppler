- **`dp_ccsds_tm_asm_find()` and `dp_ccsds_tm_frame_decode()` are gone**, with
    `dp_ccsds_tm_asm_hit_t` and `dp_ccsds_tm_frame_rx_t`. For a stream of
    decoded bits take a frame reader (`dp_frame_reader_create()`): it finds the
    marker in either polarity and gives out each good frame. For one frame you
    have already placed, `dp_wfm_frame_check()` with
    `dp_ccsds_tm_frame_describe()` undoes the randomizer and the Reed-Solomon
    code and counts the repairs. For the marker alone, `dp_syncword_search()`
    takes the bits `dp_ccsds_tm_asm_bits()` gives. Python never had either
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).

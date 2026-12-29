- **A frame description can hold its own length.**
    `FrameDesc.set_count("length", "version", "fecf", unit_bits=8, offset=-1)`
    makes a field the count of others. It is filled when the frame is built,
    ahead of a CRC that covers it. The CCSDS 415.1-B-1 description uses it, and
    its bits are the same as before. A scene file says it with `count_first`,
    `count_fields`, `count_unit` and `count_offset`
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

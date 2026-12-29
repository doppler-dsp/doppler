- **`DsssBurstReceiver`'s `frame_valid` is the frame's own `check()`.** It was
    0 for a good frame whose CRC is under a randomizer, for one a
    Reed-Solomon code had repaired, and for any frame with a code and no CRC,
    and the receiver then searched inside that burst again. A frame that
    nothing checks is still not valid
    ([#4226](https://github.com/doppler-dsp/doppler/issues/4226)).

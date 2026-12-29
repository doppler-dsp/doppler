- **How many errors a marker may have when every offset is searched.**
    `dp_syncword_stream_errors()` reads the marker itself, so one that repeats
    gets less than its length allows, and a run is refused.
    `dp_syncword_marker_errors()` picks the tolerance for you: the
    fewest errors at which a marker is found as surely as the CCSDS one
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

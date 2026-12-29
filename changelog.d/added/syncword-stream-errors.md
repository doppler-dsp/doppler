- **How many errors a marker may have when every offset is searched.**
    `dp_syncword_stream_errors()` reads the marker itself, so one that repeats
    gets less than its length allows, and a run is refused
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).

- **`close()` of a `Publisher` waits until the server has everything that was
    sent**, for as long as data is moving, and warns with a `RuntimeWarning` if
    that cannot be had. Ctrl+C leaves it one second, unless the program
    caught it and went on. On a slow link it lost the end of the stream without
    a word, with no Ctrl+C at all: 15 to 31 % of 8 MiB at 10 Mbit/s. In C,
    `dp_pub_destroy()` and the other destroys wait too, and return
    `DP_ERR_TIMEOUT`, or `DP_ERR_INTERRUPTED` at a stop.
    `dp_wfm_stream_sink_close()` and `dp_tlm_sink_close()` return an `int` now
    and report the same. A `StreamSink` waits as well, but does not warn yet
    ([#4324](https://github.com/doppler-dsp/doppler/issues/4324)).

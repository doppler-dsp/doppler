- **`dp_ratesync_loop_set_filter_telemetry()` is removed.** The loop filter's
    `.prop` and `.integ` are now always among `RateSync`'s probes, eight in
    all, and among those of a receiver holding one. Drop the call; the names
    stay under the prefix of the timing loop
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).

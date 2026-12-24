- **`RateSync`'s saved state keeps its lock's configuration**
    ([#2083](https://github.com/doppler-dsp/doppler/issues/2083)). A restored
    `RateSync` went back to the default thresholds, counts and block length;
    it now has the ones `configure_lock_raw()` set.

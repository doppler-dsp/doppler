- **`dp_carrier_nda_start_share()` says whether a third-order loop can start
    from an estimate.** Give it the rate and the frequency error the loop is
    not told; up to 1 it pulls in. `dp_carrier_nda_max_norm_rate()` gives the
    steepest rate a second-order loop can follow. Both are C only
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).

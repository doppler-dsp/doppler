- **`LoopFilter.noise_bandwidth(k, delay)` gives the noise bandwidth a loop of
    detector gain `k` and delay `delay` delivers.** The discrete loop's own
    transfer function integrated over 0 to 1/2, in `bn`'s units: a little above
    `bn` at `k = 1`; `(2k + 1)/3 bn` is the closed form at zeta 0.707. Behind
    it, `dp_loop_filter_delivered_bandwidth()` (C) takes `bn` and `zeta`.

- **`dp_loop_filter_noise_bandwidth()` gives the noise bandwidth a loop of
    detector gain `k` and delay `delay` delivers.** The discrete loop's own
    transfer function integrated over 0 to 1/2 (the loop `bn` promises at
    `k = 1`; `(2k + 1)/3 bn` is the closed form at zeta 0.707), agreeing with
    the loop's impulse response to 1e-4. C only for now (#3563).

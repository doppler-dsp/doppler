- **`dp_loop_bn_twin()` measures the delivered noise bandwidth of any timing
    loop from a noisy loop and its noiseless twin.** `Bn T = var(d) /   (2 S_d(0))` from the timing difference alone, with its 95% interval, the
    plateau flag and (given the open-pair readings) the loop's gain `k_pair`;
    the known-answer test recovers the exact loop within 1.6%
    (`validate_loop_enbw --kat`). No Python binding yet (the free-function
    declaration takes scalars only).

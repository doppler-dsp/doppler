- **`doppler.cellular.Gold3gpp(c_init)` is 3GPP's pseudo-random sequence
    `c(n)`** (TS 36.211 7.2, TS 38.211 5.2.1): a view of `Gold` with the
    standard's two length-31 registers and the first 1600 outputs
    discarded, so `generate()` starts at `c(0)` and `reset()` returns there
    (C: `dp_cellular_gold_create`). Every `c_init` the standard allows is
    accepted, 0 included; a `Gold` restores a register held at zero by a
    zero seed from its own state blob.

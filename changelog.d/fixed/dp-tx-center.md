- **Test harnesses ask `dp_tx_center()` where a symbol is centered.**
    `dp_tx_test.h` said every pulse is centered at its timing origin. For
    the rectangle (NRZ), that origin is the leading edge, and the center
    is `(sps * rate - 1) / 2` samples later. The helper is the one home
    for this: two harnesses had carried their own correction, and now
    call it, with byte-identical results (#3473).

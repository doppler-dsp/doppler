- **The 415 symbol rate is an argument, and `DP_CCSDS_415_SYM` is now
    `DP_CCSDS_415_SYM_TEST`.** 3,000 symbols a second is the rate the 415
    receiver is tested at, not a number of the standard. In C,
    `dp_ccsds_415_point()`, `dp_ccsds_415_cn0()`, `dp_ccsds415_point()` and
    `dp_ccsds415_cn0()` take `symbol_rate` last, and the macro is
    `DP_CCSDS_415_RX_FC_MIN (symbol_rate)`; give `DP_CCSDS_415_SYM_TEST` for
    what you had. In Python the argument is optional
    ([#4220](https://github.com/doppler-dsp/doppler/issues/4220)).
